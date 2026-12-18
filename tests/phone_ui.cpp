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
