#pragma once
#include "../src/phone_ui.hpp"
#include <cassert>
namespace fixtureui {
using namespace phoneui;
struct alignas(8) Obj {
  unsigned char bytes[200]{};
  template <class T> void put(U offset, T value) {
    std::memcpy(bytes + offset, &value, sizeof(value));
  }
  void type(Obj &k, U hash) {
    k.put(24, hash);
    put(0, &k);
  }
  void list(U field, Obj &list, Obj &store, Obj &item) {
    put(8 + field, &list);
    list.put(8, &store);
    list.put(16, 1u);
    store.put(8, 1u);
    store.put(12, 1u);
    store.put(40, &item);
  }
};
inline Obj h, w, g, gs, wr, t, thread, tl, ts, ml, ms, m, part, pl, ps, rem, rl,
    rs, k[10];
inline void start() {
  h.type(k[0], 0x910d6a0f);
  w.type(k[1], 0xcba665b2);
  h.list(0x28, g, gs, wr);
  wr.type(k[2], 0x3300f2b0);
  t.type(k[3], 0x5e564f80);
  wr.put(8, &t);
  t.put(8, 0xde4c1007u);
  t.put(12, 77u);
  t.put(24, 0x101u);
  h.put(8 + 0x40, 1u);
  h.put(8 + 0x90, 1u);
  h.put(8 + 0x44, 77u);
  h.list(0x30, rl, rs, rem);
  rem.type(k[4], 0x3233d6b0);
  rem.put(8, 10u);
  rem.put(16, 77u);
  rem.put(32, 78u);
  w.put(16, 0xe6d50fccu);
  w.put(0x30, 1u);
  w.list(0x30, tl, ts, thread);
  thread.type(k[5], 0xe6aaee78);
  thread.put(8, 0x020f180bu);
  thread.put(12, 77u);
  thread.put(8 + 0x3e, 1u);
  w.list(0x40, ml, ms, m);
  m.type(k[6], 0x01085bc9);
  m.put(16, 1u);
  m.put(24, 77u);
  m.list(0, pl, ps, part);
  part.type(k[7], 0x13a29d96);
  P a[] = {Home, P(&h)}, b[] = {Chat, P(&w)};
  observe(Register, a, 2, nullptr);
  observe(Register, b, 2, nullptr);
}
} // namespace fixtureui
