#pragma once
// Series 1.0.2.1 only. Layout references: kerosene.gg/research/handbook/phone/
// and VISE 0.7.1 game_ui.cpp. Native callbacks run on multiple worker threads.
// They only retain registration handles. Never dereference a script pointer
// there. Copy and validate short-lived UI records on our normal script tick.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
namespace phoneui {
using U = uint32_t;
using P = uint64_t;
constexpr P Register = 0xa6f162820ac173a1ULL,
            Unregister = 0x74ec2c525d399f5cULL;
constexpr U Home = 0x5af9e133, Chat = 0xface6fbe, Call = 0xdd4396c6;
inline std::atomic<P> home{}, chat{}, call{};
inline void observe(P id, const P *args, int n, const P *) {
  if (!args)
    return;
  if (id == Register && n >= 2) {
    switch (U(args[0])) {
    case Home:
      home.store(args[1]);
      break;
    case Chat:
      chat.store(args[1]);
      break;
    case Call:
      call.store(args[1]);
      break;
    }
  } else if (id == Unregister && n >= 1) {
    for (auto *slot : {&home, &chat, &call}) {
      auto p = args[0];
      slot->compare_exchange_strong(p, 0);
    }
  }
}
using Read = bool (*)(P, void *, size_t);
struct Memory {
  Read read;
  static bool pointer(P p) {
    return p >= 65536 && p < (1ULL << 47) && !(p & 7);
  }
  template <class T> bool get(P p, T &v) const {
    return p >= 65536 && p < (1ULL << 47) - sizeof(v) && read(p, &v, sizeof(v));
  }
  U type(P p) const {
    P k{};
    U t{};
    return pointer(p) && get(p, k) && pointer(k) && get(k + 24, t) ? t : 0;
  }
  struct List {
    P data;
    U count, changes;
    bool operator==(const List &) const = default;
  };
  template <class Fn> bool list(P field, U max, Fn each) const {
    P l{}, end{};
    List a{}, b{};
    if (!get(field, l) || !pointer(l) || !get(l + 8, a) || a.count > max)
      return false;
    if (a.count) {
      U len{}, cap{};
      if (!pointer(a.data) || !get(a.data + 8, len) || !get(a.data + 12, cap) ||
          a.count > len || len > cap || cap > 16384)
        return false;
      for (U i = 0; i < a.count; ++i) {
        P item{};
        if (!get(a.data + 40 + i * 8, item) || !pointer(item) || !each(item, i))
          return false;
      }
    }
    return get(l + 8, b) && a == b && get(field, end) && l == end;
  }
};
struct Grid {
  std::array<U, 34> data{};
  U enabled{}, unread{};
};
inline bool grid(Memory mem, P h, Grid &out) {
  if (mem.type(h) != 0x910d6a0f)
    return false;
  uint8_t input{}, shown{};
  U label{}, after{};
  if (!mem.get(h + 8 + 0x40, input) || input != 1 ||
      !mem.get(h + 8 + 0x90, shown) || shown != 1 ||
      !mem.get(h + 8 + 0x44, label) || !label)
    return false;
  Grid g{};
  if (!mem.list(h + 8 + 0x28, 16,
                [&](P wrap, U i) {
                  P tile{};
                  uint8_t on{}, dot{};
                  if (mem.type(wrap) != 0x3300f2b0 ||
                      !mem.get(wrap + 8, tile) ||
                      mem.type(tile) != 0x5e564f80 ||
                      !mem.get(tile + 8, g.data[2 + i]) ||
                      !mem.get(tile + 12, g.data[18 + i]) ||
                      !mem.get(tile + 24, dot) || !mem.get(tile + 25, on) ||
                      dot > 1 || on > 1 || !g.data[2 + i])
                    return false;
                  if (label == g.data[18 + i]) {
                    if (g.data[1])
                      return false;
                    g.data[1] = i + 1;
                  }
                  g.enabled |= U(on) << i;
                  g.unread |= U(dot) << i;
                  g.data[0]++;
                  return true;
                }) ||
      !g.data[1] || !mem.get(h + 8 + 0x44, after) || label != after ||
      home.load() != h)
    return false;
  out = g;
  return true;
}
// Fixed PC-only extension after the saved order. No game pointers cross it.
} // namespace phoneui
