#include "ui_fixture.hpp"
int main() {
  using namespace fixtureui;
  start();
  Memory mem{[](P p, void *out, size_t n) {
    std::memcpy(out, (void *)p, n);
    return true;
  }};
  Grid grid1;
  assert(grid(mem, P(&h), grid1) && grid1.data[0] == 1 && grid1.enabled == 1 &&
         grid1.unread == 1);
  // Unlocking apps changes both table lengths. Cover all slots and reject
  // an oversized snapshot before any access to a seventeenth entry.
  {
    Obj rows[16]{}, icons[16]{};
    for (U i = 0; i < 16; ++i) {
      rows[i].type(k[2], 0x3300f2b0);
      rows[i].put(8, &icons[i]);
      icons[i].type(k[3], 0x5e564f80);
      icons[i].put(8, 100u + i);
      icons[i].put(12, 200u + i);
      icons[i].put(24, 0x101u);
      gs.put(40 + i * 8, &rows[i]);
    }
    for (U n : {10u, 12u, 16u, 17u, 12u, 10u}) {
      g.put(16, n);gs.put(8, n);gs.put(12, n);
      h.put(0x4c, 199u + n);
      Grid expanded{};
      assert(grid(mem, P(&h), expanded) == (n <= 16));
      if (n > 16) continue;
      assert(expanded.data[0] == n && expanded.data[1] == n);
      assert(expanded.data[1+n] == 99+n && expanded.data[17+n] == 199+n);
      assert(expanded.enabled == (1u << n)-1 && expanded.unread == expanded.enabled);
    }
    h.list(0x28, g, gs, wr);
    h.put(0x4c, 77u);
  }
  assert(!activeGrid(mem, P(&h), grid1)); // WhatUp still active
  Obj stale{};
  chat.store(P(&stale)); // destroyed without Unregister
  assert(activeGrid(mem, P(&h), grid1) && grid1.data[1] == 1);
  h.put(8 + 0x40, 0u);
  assert(!activeGrid(mem, P(&h), grid1)); // no input during transition
  h.put(8 + 0x40, 1u);
  Memory switching{[](P p, void *out, size_t n) {
    if (p == P(&t) + 8) chat.store(P(&w));
    std::memcpy(out, (void *)p, n);
    return true;
  }};
  assert(!activeGrid(switching, P(&h), grid1));
  assert(chat.load() == P(&w));
  // The actual home object stays interactive behind WhatUp, even if the
  // registration callback points to an old, cleared object after collection.
  Obj delegate{}, owner{}, stack{}, data{}, ctrl{}, pinned{}, pwrap{}, pstore{},
      pList{}, wrap{}, classes[5]{};
  h.put(0x18, &delegate);
  delegate.type(classes[0], 0xccda825f);
  delegate.put(0x28, &owner);
  owner.type(classes[1], 0x8b9612cb);
  owner.list(0x10, stack, data, h);
  stack.type(classes[2], 0xceba3979);
  stack.put(16, 2u);
  data.put(8, 2u);data.put(12, 2u);data.put(48, &w);
  chat.store(P(&stale));
  auto pages = screen(mem, P(&h));
  assert(pages.depth == 2 && pages.top == P(&w));
  assert(!activeGrid(mem, P(&h), grid1, pages));
  ctrl.type(classes[3], 0x0d85e541);
  ctrl.put(0x68, &w);ctrl.put(8, 0x020f180bu);
  w.put(16, ListPage);w.put(0x30, 1u);
  wrap.type(k[2], 0x3300f2b0);wrap.put(8, &thread);ts.put(40, &wrap);
  pinned.type(k[5], 0xe6aaee78);pinned.put(8, 272u);
  pwrap.type(k[2], 0x3300f2b0);pwrap.put(8, &pinned);
  w.list(0x38, pList, pstore, pwrap);
  auto view = conversation(mem, P(&w), P(&ctrl));
  assert(view.page == ListPage && view.count == 2 && view.ids[0] == 272 &&
         view.ids[1] == view.focus && view.focus == 0x020f180bu);
  pinned.put(8, view.focus);
  assert(!conversation(mem, P(&w), P(&ctrl)).page);
  ctrl.put(8, 123u);
  assert(!conversation(mem, P(&w), P(&ctrl)).page);
  w.put(16, ThreadPage);
  assert(conversation(mem, P(&w), P(&ctrl)).page == ThreadPage);
  ctrl.put(0x68, &stale);
  assert(!conversation(mem, P(&w), P(&ctrl)).page);
  // Reproduce the live sequence. WhatUp stays registered at depth two
  // after Back, even with its list ID and controller still cached.
  chat.store(P(&w));
  w.put(16, ListPage);
  assert(screen(mem, P(&h)).app());
  assert(!activeGrid(mem, P(&h), grid1, screen(mem, P(&h))));
  w.put(0x30, 0u);
  auto returned = screen(mem, P(&h));
  assert(returned.top == P(&h) && returned.depth == 1);
  assert(activeGrid(mem, P(&h), grid1, returned));
  assert(activeGrid(mem, P(&h), grid1)); // fallback without registry
  Obj other{};
  other.type(classes[4], 0xabcdef01);
  data.put(56, &other);
  data.put(8, 3u);data.put(12, 3u);stack.put(16, 3u);
  assert(screen(mem, P(&h)).top == P(&other));
  assert(!activeGrid(mem, P(&h), grid1, screen(mem, P(&h))));
  // News and WhatUp both remain registered after returning to the grid.
  other.type(classes[4], 0xc6704f89);
  other.put(12, 0x6eaf6b7du);
  other.put(16, 0x2b4d6de9u);
  other.put(0x18, &delegate);
  assert(screen(mem, P(&h)).app()); // no matching icon
  t.put(8, 0x6eaf6b7du);
  other.put(0x30, 1u);
  assert(screen(mem, P(&h)).top == P(&other));
  other.put(0x30, 0u);
  assert(screen(mem, P(&h)).depth == 1);
  assert(activeGrid(mem, P(&h), grid1, screen(mem, P(&h))));
  w.put(0x30, 1u);
  assert(screen(mem, P(&h)).top == P(&w)); // reopen under cached News
  w.put(0x30, 0u);
  stack.put(16, 2u);
  // A disabled Camera replaces the icon label with the same status text
  // as any other unavailable app. Neither slot nor app ID alone suffices.
  Obj homeCtrl{}, homeClass{};
  homeCtrl.type(homeClass, 0xa2f94e85);
  homeCtrl.put(0x70, &h);
  // Back from Fitness changes controller focus but leaves its model and
  // non-boolean payload unchanged. Reopening WhatUp must select its model
  // even when a closed Fitness model follows it in the registry.
  stack.put(16, 3u);
  h.put(12, 0x0b4a69c4u);
  homeCtrl.put(12, 0x0b4a69c4u);
  homeCtrl.put(0x10, &owner);
  other.type(classes[4], 0x60377c13);
  other.put(12, 0x00945ad8u);
  other.put(0x30, 0xe5fc11cdu);
  t.put(8, 0x00945ad8u);
  homeCtrl.put(0xb8, 0x00945ad8u);
  auto current = [&] { return screen(mem, P(&h), P(&homeCtrl)); };
  homeCtrl.put(8, 0x100u);
  assert(current().top == P(&other) && current().app());
  assert(!activeGrid(mem, P(&h), grid1, current(), P(&homeCtrl)));
  homeCtrl.put(8, 0x101u);
  assert(current().top == P(&h) && current().depth == 1);
  assert(activeGrid(mem, P(&h), grid1, current(), P(&homeCtrl)));
  homeCtrl.put(0x10, &stale);
  assert(current().app()); // stale controller cannot restore the grid
  homeCtrl.put(0x10, &owner);
  homeCtrl.put(8, 0x102u);
  assert(current().app());
  homeCtrl.put(8, 0x100u);
  homeCtrl.put(0xb8, 0xde4c1007u);
  w.put(12, 0xde4c1007u);
  w.put(0x30, 1u);
  assert(current().top == P(&w) && current().depth == 2);
  w.put(0x30, 0u);
  homeCtrl.put(0xb8, 0x590c3b27u);
  assert(current().app() && !current().top); // registering
  other.type(classes[4], 0x09d28e26);
  other.put(12, 0x590c3b27u);
  other.put(0x30, 1u);
  assert(current().top == P(&other)); // still in Snapmatic after Options
  other.put(0x30, 0u);
  homeCtrl.put(8, 0x101u);
  assert(current().top == P(&h));
  stack.put(16, 2u);
  homeCtrl.put(0xbc, 0u);
  homeCtrl.put(0xc0, 0x25584db6u);
  t.put(8, 0x25584db6u);
  h.put(0x4c, 0x29a913f4u);
  assert(!grid(mem, P(&h), grid1, P(&homeCtrl))); // enabled icon
  t.put(25, uint8_t(0));
  assert(!grid(mem, P(&h), grid1));
  assert(activeGrid(mem, P(&h), grid1, screen(mem, P(&h)), P(&homeCtrl)));
  assert(grid1.data[1] == 1 && !grid1.enabled);
  homeCtrl.put(0xbc, 32u);
  assert(!grid(mem, P(&h), grid1, P(&homeCtrl)));
  homeCtrl.put(0xbc, 0u);
  homeCtrl.put(0xc0, 0x6eaf6b7du);
  assert(!grid(mem, P(&h), grid1, P(&homeCtrl)));
  homeCtrl.put(0xc0, 0x25584db6u);
  homeCtrl.put(0x70, &w);
  assert(!grid(mem, P(&h), grid1, P(&homeCtrl)));
  h.put(0x4c, 77u);
  t.put(8, 0xde4c1007u);
  t.put(25, uint8_t(1));
  stack.put(16, 2u);
  w.put(0x30, 1u);
  assert(screen(mem, P(&h)).app());
  stack.put(16, 1u);
  chat.store(P(&w));
  assert(activeGrid(mem, P(&h), grid1, screen(mem, P(&h))));
  stack.put(16, 2u);
  pList.put(16, 0u);
  w.put(16, ThreadPage);
  h.put(8 + 0x44, 78u);
  assert(!grid(mem, P(&h), grid1));
  Reader ui;
  assert(ui.update(1, 1, mem) && !ui.current.hasReminders);
  assert(ui.update(500, 1, mem) && ui.current.hasReminders &&
         ui.current.reminders.count == 1);
  assert(ui.current.threads.rows[0].info == 1 &&
         ui.current.messages.rows[0].info == 2);
  thread.put(8 + 0x3e, 0u);
  assert(!ui.update(1000, 1, mem) && ui.current.threads.rows[0].info == 1);
  assert(ui.update(1500, 1, mem) && ui.current.threads.rows[0].info == 0);
  P a = P(&h), b = P(&w);
  observe(Unregister, &a, 1, nullptr);
  observe(Unregister, &b, 1, nullptr);
  assert(!home && !chat);
  assert(ui.update(2000, 2, mem) && !ui.current.hasReminders &&
         !ui.current.threads.count);
}
