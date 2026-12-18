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
