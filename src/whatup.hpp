#pragma once
// Local read-only WhatUp test, Series 1.0.2.1. Layout definitions from VISE's
// text_messages.hpp (see LICENSES/VISE.txt). No game functions or writes.
#include "whatup_profile.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <utility>
namespace whatup {
using Addr = uint64_t;
using Word = uint32_t;
constexpr size_t Count = 5280;
struct Slot {
  Word id, status;
};
using Slots = std::array<Slot, Count>;
static_assert(sizeof(Slots) == 42240);
struct Batch {
  Word size{};
  std::array<Word, 4> ids{};
};
struct Diff {
  Slots old{};
  Slots last{};
  unsigned stability = 0;
  void reset() { stability = 0; }
  bool ready() const { return stability >= 3; }
  Batch observe(const Slots &now) {
    Batch added{};
    if (!stability) {
      old = last = now;
      stability = 1;
      return {};
    }
    bool stable = true, discontinuity = false;
    for (size_t i = 0; i < Count; i++) {
      const auto v = now[i].id;
      if (v != last[i].id)
        stable = false;
      if (old[i].id == v)
        continue;
      if (old[i].id || added.size == added.ids.size()) {
        discontinuity = true;
        break;
      }
      added.ids[added.size++] = v;
    }
    if (discontinuity || !ready()) {
      stability = (!discontinuity && stable) ? std::min(stability + 1, 3u) : 1u;
      old = last = now;
      return {};
    }
    // Require two matching observations before announcing a new slot.
    // Changes to only read flags, replacements and removals stay silent.
    last = now;
    if (!stable)
      return {};
    old = now;
    return added;
  }
};
constexpr Addr SlotClass = 0xe9d21738e920cf31ULL,
               OwnerClass = 0x01822f87b44ada98ULL;
constexpr Addr HeapSpan = 0x1000000, Step = 256 * 1024;
struct Owner {
  Addr klass;
  Word version, pad;
  Addr array;
};
struct Header {
  Addr klass;
  Word count, capacity;
  Addr size, flags, element;
};
struct Tables {
  Word version, slots;
};
static_assert(sizeof(Owner) == 24 && sizeof(Header) == 40);
inline bool valid(Addr p) { return p >= 65536 && p < (1ULL << 47) && !(p & 7); }
struct Reader {
  Addr heap{}, tables{}, offset{}, found{}, owner{}, array{};
  Word version{}, retry{}, due{};
  bool paused{}, scheduled{};
  std::array<unsigned char, Step + sizeof(Owner)> page{};
  Slots now{};
  Diff diff{};
  unsigned checked{};
  const char *status = "off";
  void clear() {
    offset = found = owner = array = 0;
    paused = scheduled = false;
    diff.reset();
  }
  void reset() {
    clear();
    heap = tables = 0;
    status = "off";
  }
  void pause(Word tick, const char *why) {
    clear();
    paused = true;
    retry = tick + 4000;
    status = why;
  }
  bool inside(Addr p, size_t bytes) const {
    return valid(p) && p >= heap && p - heap <= HeapSpan - bytes;
  }
  // read is confined to this game's own documented phone structures.
  template <class Read>
  bool verify(Addr at, Addr image, Read &read, Addr &out) {
    Owner obj{};
    Header head{};
    Addr ownerType{}, slotType{};
    if (!inside(at, sizeof(obj)) || !read(at, &obj, sizeof(obj)) ||
        obj.version != version || !valid(obj.klass) ||
        !inside(obj.array, sizeof(Header) + sizeof(Slots)) ||
        !read(obj.array, &head, sizeof(head)) ||
        head.klass != image + profile::array_type ||
        head.size != sizeof(Slot) || head.count != Count ||
        head.capacity < Count || !valid(head.element) ||
        !read(obj.klass + 16, &ownerType, 8) || ownerType != OwnerClass ||
        !read(head.element + 16, &slotType, 8) || slotType != SlotClass)
      return false;
    out = obj.array;
    return true;
  }
  template <class Read> Batch sample(Word tick, Addr image, Read &&read) {
    if (!valid(image)) {
      reset();
      return {};
    }
    if (paused && int32_t(tick - retry) < 0)
      return {};
    paused = false;
    if (scheduled && int32_t(tick - due) < 0)
      return {};
    scheduled = false;
    Addr base{}, root{};
    Tables info{};
    if (!read(image + profile::heap_base, &base, 8) || !valid(base) ||
        !read(image + profile::tables, &root, 8) || !valid(root) ||
        !read(root, &info, sizeof(info)) || info.slots != Count) {
      pause(tick, "waiting for phone tables");
      return {};
    }
    if (base != heap || root != tables || info.version != version) {
      clear();
      heap = base;
      tables = root;
      version = info.version;
    }
    if (!owner) {
      status = "locating phone data";
      // Walk one bounded portion per telemetry tick only while locating
      // the owner. Overlap the last 16 bytes to cover split headers.
      const auto len =
          std::min<Addr>(HeapSpan - offset, Step + sizeof(Owner) - 8);
      size_t usable = len;
      if (!read(heap + offset, page.data(), len)) {
        // VISE limits this heap to its contiguous readable prefix.
        // Retry a partial last page in small aligned reads.
        usable = 0;
        while (usable < len) {
          const size_t n = std::min<size_t>(
              4096 - ((heap + offset + usable) & 4095), len - usable);
          if (!read(heap + offset + usable, page.data() + usable, n))
            break;
          usable += n;
        }
      }
      for (size_t j = 0; j + sizeof(Owner) <= usable && j < Step; j += 8) {
        Owner cand{};
        std::memcpy(&cand, page.data() + j, sizeof(cand));
        if (cand.version != version || !valid(cand.klass) ||
            !inside(cand.array, sizeof(Header) + sizeof(Slots)))
          continue;
        Addr candidate{};
        if (!verify(heap + offset + j, image, read, candidate))
          continue;
        if (found) {
          pause(tick, "ambiguous phone data");
          return {};
        }
        found = heap + offset + j;
        array = candidate;
      }
      offset += Step;
      if (offset < HeapSpan && usable == len)
        return {};
      if (!found) {
        pause(tick, "waiting for saved messages");
        return {};
      }
      owner = found;
    }
    Addr before{}, after{};
    if (!verify(owner, image, read, before) || before != array ||
        !read(array + sizeof(Header), now.data(), sizeof(now)) ||
        !verify(owner, image, read, after) || after != before) {
      pause(tick, "message list changed");
      return {};
    }
    scheduled = true;
    due = tick + 500;
    checked = 0;
    for (const auto &s : now)
      checked += s.id != 0;
    if (!checked) {
      diff.reset();
      status = "empty message list";
      return {};
    }
    auto changes = diff.observe(now);
    status = diff.ready() ? "watching" : "confirming baseline";
    return changes;
  }
};
} // namespace whatup
