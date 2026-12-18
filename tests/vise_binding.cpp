#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
using DWORD = uint32_t;
using HMODULE = void *;
static void *GetModuleHandleW(const wchar_t *) { return nullptr; }
static void *GetProcAddress(void *, const char *) { return nullptr; }
static void logLine(const char *) {}
#include "../src/vise.hpp"
static_assert(offsetof(vise_gameui_api_v1, phone_grid_snapshot) == 600);
static_assert(offsetof(vise_gameui_api_v1, phone_home_apps) == 560);
static bool busy = false;
static uint32_t versionSize = 568;
static int query(void *out, uint32_t cap) {
  auto &api = *static_cast<vise_gameui_api_v1 *>(out);
  assert(cap >= versionSize);
  api.size = versionSize;
  api.version = 1;
  api.available = 1;
  api.ctx = &api;
  api.status = [](void *, const char **s) -> vise_status_t {
    *s = "phone=ready;phone_call_screen=ready;phone_grid_v1=ready";
    return VISE_OK;
  };
  api.phone_is_open = [](void *, int32_t *s) -> vise_status_t {
    *s = 1;
    return VISE_OK;
  };
  api.phone_home_apps = [](void *,
                           vise_gameui_phone_home_v1 *) -> vise_status_t {
    assert(false);
    return VISE_ERR_UNAVAILABLE;
  };
  api.phone_screen_state = [](void *,
                              vise_gameui_phone_state_v1 *s) -> vise_status_t {
    s->home_active = 1;
    s->home_fill_active = busy;
    return VISE_OK;
  };
  api.phone_grid_snapshot = [](void *,
                               vise_gameui_phone_grid_v1 *s) -> vise_status_t {
    assert(!busy);
    s->count = 1;
    s->inputs_enabled = 1;
    s->focused_index = 0;
    s->tiles[0].app_id = 42;
    s->tiles[0].enabled = 1;
    s->tiles[0].notification_visible = 1;
    return VISE_OK;
  };
  api.phone_call_state = [](void *,
                            vise_gameui_phone_call_info_t *s) -> vise_status_t {
    s->screen_registered = 1;
    return VISE_OK;
  };
  return 1;
}
int main() {
  companion::Vise v;
  v.bind(query);
  assert(!v.readGrid && !v.lifecycle);
  versionSize = 608;
  v.bind(query);
  assert(v.readGrid && !v.lifecycle);
  versionSize = sizeof(v.api);
  v.bind(query);
  assert(v.readGrid && v.lifecycle);
  busy = true;
  v.sample(1);
  assert(v.blocked && !v.state.grid[0]);
  busy = false;
  v.sample(300);
  assert(v.state.call == companion::Ringing);
  assert(v.state.grid[2] == 42 && v.state.enabled == 1 && v.state.unread == 1);
  v.bind(nullptr);
  v.sample(301);
  assert(!v.readGrid && !v.lifecycle && !v.state.home);
}
