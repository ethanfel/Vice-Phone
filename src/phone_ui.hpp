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
constexpr U ChatType = 0xcba665b2;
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
// Series 1.0.2.1: home remains interactive under an app. Its delegate links
// to the phone's current page stack, including objects moved by the script GC.
struct Screen {
  P top{};
  U depth{};
  bool app() const { return depth > 1; }
  bool operator==(const Screen &) const = default;
};
// The registry retains the WhatUp object after Back. Its page ID may
// still be ListPage. Only ignore it on a confirmed zero activity byte.
// Missing data, an unknown subpage or a missing cursor are not an exit.
inline bool inactiveChat(Memory m, P w) {
  uint8_t active{};
  return m.type(w) == ChatType && m.get(w + 0x30, active) && active == 0;
}
inline bool homeControllerMatches(Memory m, P c, P h) {
  P model{};
  return h && m.type(c) == 0xa2f94e85 && m.get(c + 0x70, model) && model == h;
}
// The app registry retains closed models. The home controller, in contrast,
// loses input focus for the entire time an app or its submenus are open.
// Validate its owner and identity before trusting this build-specific flag.
enum class GridFocus { Unknown, Icons, App };
inline GridFocus gridFocus(Memory m, P c, P h, P owner) {
  P parent{};
  U id{}, modelId{};
  uint16_t flags{}, after{};
  uint8_t input{}, shown{};
  if (!homeControllerMatches(m, c, h) || !m.get(c + 0x10, parent) ||
      parent != owner || !m.get(c + 12, id) || !id ||
      !m.get(h + 12, modelId) || modelId != id ||
      !m.get(c + 8, flags) || (flags != 0x100 && flags != 0x101) ||
      !m.get(h + 0x48, input) || input != 1 ||
      !m.get(h + 0x98, shown) || shown != 1 ||
      !m.get(c + 8, after) || after != flags || home.load() != h)
    return GridFocus::Unknown;
  return flags == 0x101 ? GridFocus::Icons : GridFocus::App;
}
inline Screen screen(Memory m, P h, P controller = 0) {
  P delegate{}, owner{}, list{};
  if (!h || m.type(h) != 0x910d6a0f || !m.get(h + 0x18, delegate) ||
      m.type(delegate) != 0xccda825f || !m.get(delegate + 0x28, owner) ||
      m.type(owner) != 0x8b9612cb || !m.get(owner + 0x18, list) ||
      m.type(list) != 0xceba3979)
    return {};
  const auto focus = gridFocus(m, controller, h, owner);
  U opened{};
  if (focus == GridFocus::App) m.get(controller + 0xb8, opened);
  Screen s{};
  // Fallback while locating the controller. Only these observed models
  // use the byte at +0x30 for activity. Fitness stores unrelated data there.
  std::array<U, 16> ids{};
  bool checked = false, valid = false;
  auto inactive = [&](P p) {
    if (inactiveChat(m, p)) return true;
    P link{}, parent{};
    U id{};
    uint8_t active{};
    const U type = m.type(p);
    if ((type != 0xc6704f89 && type != 0x09d28e26) ||
        !m.get(p + 0x30, active) || active ||
        !m.get(p + 12, id) || !id || !m.get(p + 0x18, link) ||
        m.type(link) != 0xccda825f || !m.get(link + 0x28, parent) ||
        parent != owner) return false;
    if (!checked) {
      checked = true;
      valid = m.list(h + 0x30, ids.size(), [&](P wrap, U i) {
        P tile{};
        return m.type(wrap) == 0x3300f2b0 && m.get(wrap + 8, tile) &&
               m.type(tile) == 0x5e564f80 && m.get(tile + 8, ids[i]) && ids[i];
      });
    }
    return valid && std::find(ids.begin(), ids.end(), id) != ids.end() &&
           m.get(p + 0x30, active) && !active;
  };
  if (!m.list(owner + 0x18, 16, [&](P p, U i) {
        if (!i) {
          if (p != h) return false;
          s = {h, 1};
        } else if (focus == GridFocus::App) {
          // A cached model after the open app must not replace its identity.
          U id{};
          if (opened && m.get(p + 12, id) && id == opened && m.type(p))
            s = {p, 2};
        } else if (focus == GridFocus::Unknown && !inactive(p)) {
          s = {p, s.depth + 1};
        }
        return true;
      }) || home.load() != h || !s.depth || !m.type(s.top))
    return {};
  // Keep the grid blocked even while an app is still registering.
  if (focus == GridFocus::App && !s.app()) return {0, 2};
  return s;
}
inline P unwrap(Memory m, P p) {
  if (m.type(p) != 0x3300f2b0) return p;
  P object{};
  return m.get(p + 8, object) && Memory::pointer(object) ? object : 0;
}
constexpr U ListPage = 0x85aaee7d, ThreadPage = 0xe6d50fcc;
struct Conversation {
  U page{}, focus{}, count{};
  std::array<U, 28> ids{};
};
inline bool chatPage(Memory m, P w, U &page) {
  uint8_t active{};
  return m.type(w) == ChatType && m.get(w + 0x30, active) && active == 1 &&
         m.get(w + 16, page) && (page == ListPage || page == ThreadPage);
}
inline bool highlight(Memory m, P controller, P w, U &id) {
  P model{};
  return m.type(controller) == 0x0d85e541 && m.get(controller + 0x68, model) &&
         model == w && m.get(controller + 8, id) && id;
}
inline Conversation conversation(Memory m, P w, P controller) {
  Conversation data{};
  if (!chatPage(m, w, data.page) || !highlight(m, controller, w, data.focus)) return {};
  // The pinned rows and the normal inbox are independent, ordered lists.
  bool found = false;
  if (data.page == ListPage) {
    for (U offset : {0x40u, 0x38u}) {
      if (!m.list(w + offset, data.ids.size(), [&](P wrap, U) {
        P row = unwrap(m, wrap);
        U key{};
        if (m.type(row) != 0xe6aaee78 || !m.get(row + 8, key) || !key ||
            data.count == data.ids.size()) return false;
        for (U i = 0; i < data.count; ++i)
          if (data.ids[i] == key) return false;
        data.ids[data.count++] = key;
        found |= key == data.focus;
        return true;
      })) return {};
    }
    if (!found) return {};
  }
  U page{}, id{};
  if (!chatPage(m, w, page) || page != data.page ||
      !highlight(m, controller, w, id) || id != data.focus) return {};
  return data;
}

struct Grid {
  std::array<U, 34> data{};
  U enabled{}, unread{};
};
// An unavailable icon replaces the highlighted label with a status message.
// The home controller retains both the zero-based slot and the app ID.
constexpr U Unavailable = 0x29a913f4;
inline bool grid(Memory mem, P h, Grid &out, P controller = 0) {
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
                }))
    return false;
  if (!g.data[1]) {
    struct Focus { U slot, id; } a{}, b{};
    if (label != Unavailable || !homeControllerMatches(mem, controller, h) ||
        !mem.get(controller + 0xbc, a) || a.slot >= g.data[0] ||
        g.data[2 + a.slot] != a.id || (g.enabled & (1u << a.slot)) ||
        !mem.get(controller + 0xbc, b) || a.slot != b.slot || a.id != b.id)
      return false;
    g.data[1] = a.slot + 1;
  }
  if (!mem.get(h + 8 + 0x44, after) || label != after ||
      home.load() != h)
    return false;
  out = g;
  return true;
}
// WhatUp can disappear without unregistering its old object. A nonzero
// registration alone must not hide a validated, interactive home screen.
inline bool activeGrid(Memory mem, P h, Grid &out, Screen stack = {},
                       P controller = 0) {
  if (stack.app()) return false;
  if (stack.depth == 1) return stack.top == h && grid(mem, h, out, controller);
  const P w = chat.load();
  if (!h || (w && mem.type(w) == ChatType && !inactiveChat(mem, w)))
    return false;
  Grid candidate{};
  if (!grid(mem, h, candidate, controller) || chat.load() != w ||
      (w && mem.type(w) == ChatType && !inactiveChat(mem, w)))
    return false;
  out = candidate;
  return true;
}

// Fixed PC-only extension after the saved order. No game pointers cross it.
struct Row {
  U key{}, label{}, info{};
  bool operator==(const Row &) const = default;
};
template <size_t N> struct Rows {
  U count{};
  std::array<Row, N> rows{};
  bool operator==(const Rows &) const = default;
  void merge(Row row) {
    if (!row.key)
      return;
    for (U i = 0; i < count; ++i)
      if (rows[i].key == row.key) {
        rows[i] = row;
        return;
      }
    if (count == N) {
      std::rotate(rows.begin(), rows.begin() + 1, rows.end());
      --count;
    }
    rows[count++] = row;
  }
};
struct Book {
  Rows<96> threads;
  Rows<128> messages;
  Rows<32> reminders;
  bool hasReminders{};
  bool operator==(const Book &) const = default;
};
struct Reader {
  Book current{}, last{};
  U owner{}, due{};
  bool valid{};
  bool reset() {
    bool had = owner != 0;
    owner = due = 0;
    valid = false;
    current = {};
    last = {};
    return had;
  }
  bool update(U tick, U who, Memory mem) {
    bool change = owner != who;
    if (change) {
      reset();
      owner = who;
    }
    if (!who || (due && int32_t(tick - due) < 0))
      return change;
    due = tick + 450;
    Book next = current;
    P h = home.load();
    const auto stack = screen(mem, h);
    const P w = stack.depth ? stack.top : chat.load();
    auto currentChat = [&]() {
      return stack.depth ? screen(mem, h) == stack : chat.load() == w;
    };
    if (h && mem.type(h) == 0x910d6a0f) {
      Rows<32> list{};
      if (mem.list(h + 8 + 0x30, 32,
                   [&](P p, U) {
                     Row row{};
                     p = unwrap(mem, p);
                     if (mem.type(p) != 0x3233d6b0 ||
                         !mem.get(p + 8, row.key) ||
                         !mem.get(p + 16, row.label) ||
                         !mem.get(p + 32, row.info) ||
                         (!row.label && !row.info))
                       return false;
                     list.rows[list.count++] = row;
                     return true;
                   }) &&
          home.load() == h) {
        next.reminders = list;
        next.hasReminders = true;
      }
    }
    if (w && mem.type(w) == ChatType) {
      U page{};
      mem.get(w + 16, page);
      Rows<96> threads{};
      auto collect = [&](U offset) {
        return mem.list(w + offset, 96,
                   [&](P p, U) {
                     Row row{};
                     uint8_t unread{};
                     p = unwrap(mem, p);
                     if (mem.type(p) != 0xe6aaee78 ||
                         !mem.get(p + 8, row.key) ||
                         !mem.get(p + 12, row.label) ||
                         !mem.get(p + 8 + 0x3e, unread) || unread > 1 ||
                         !row.key)
                       return false;
                     row.info = unread;
                     threads.merge(row);
                     return true;
                   });
      };
      P pins{};
      if (collect(0x38) && mem.get(w + 0x40, pins) && (!pins || collect(0x40)) &&
          threads.count && currentChat())
        next.threads = threads;
      Rows<128> details{};
      if (page == 0xe6d50fcc &&
          mem.list(w + 8 + 0x40, 512,
                   [&](P p, U) {
                     Row row{};
                     p = unwrap(mem, p);
                     if (mem.type(p) != 0x01085bc9)
                       return true; // separators and other page items
                     if (!mem.get(p + 16, row.key) || !row.key ||
                         !mem.get(p + 24, row.label))
                       return false;
                     if (!mem.list(p + 8, 16, [&](P part, U) {
                           switch (mem.type(unwrap(mem, part))) {
                           case 0x05e39ad4:
                             row.info |= 1;
                             break;
                           case 0x13a29d96:
                             row.info |= 2;
                             break;
                           }
                           return true;
                         }))
                       return false;
                     details.merge(row);
                     return true;
                   }) &&
          currentChat())
        for (U i = 0; i < details.count; i++)
          next.messages.merge(details.rows[i]);
    }
    // Ignore partially populated lists, including the first frames of WhatUp.
    if (valid && next == last && next != current) {
      current = next;
      change = true;
    }
    last = next;
    valid = true;
    return change;
  }
};
} // namespace phoneui
