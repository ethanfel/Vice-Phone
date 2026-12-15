// Test-only stand-in linked to VISE's real offline Game UI implementation.
// Provide a synthetic home, never inspect a running game or load this in it.
#include <vise/game_ui_runtime.hpp>
#include <cstring>

namespace {
vise::core::GameUiRuntime runtime;
struct Block {
    unsigned char bytes[192]{};
    template<class T> void put(unsigned offset, T value) {
        std::memcpy(bytes + offset, &value, sizeof(value));
    }
};
Block home, list, items, wrapper[10], tileInfo[10], wrapperClass, tileClass;
}
extern "C" __declspec(dllexport) void fixture(int tile, unsigned call, int visible) {
    if (!runtime.api.ctx) {
        runtime.phone_ready = true;
        runtime.thread_ready = []() noexcept { return true; };
        constexpr char status[] = "phone=ready; phone_call_screen=ready; phone_grid_v1=ready";
        std::memcpy(runtime.status_text.data(), status, sizeof(status));
        vise::core::make_game_ui_api(runtime);
        wrapperClass.put(0x18, 0x3300F2B0u);
        tileClass.put(0x18, 0x5E564F80u);
        home.put(0x28, &list);
        list.put(8, &items);
        list.put(16, 10u);
        items.put(8, 10u);
        items.put(12, 10u);
        home.put(0x40, 1u);
        home.put(0x90, 1u);
        for (unsigned i = 0; i < 10; ++i) {
            items.put(0x28 + i * 8, &wrapper[i]);
            wrapper[i].put(0, &wrapperClass);
            wrapper[i].put(8, &tileInfo[i]);
            tileInfo[i].put(0, &tileClass);
            tileInfo[i].put(8, i + 100);
            tileInfo[i].put(12, i + 200);
            tileInfo[i].put(24, uint8_t(i == 0));
            tileInfo[i].put(25, uint8_t(1));
        }
    }
    home.put(0x44, tile + 200);
    home.put(0x9c, tile);
    runtime.phone_home = visible ? reinterpret_cast<uintptr_t>(&home) : 0;
    runtime.phone_call_screen = call ? 1 : 0;
    runtime.phone_call_live_on_call = call == 2;
}
extern "C" __declspec(dllexport) int VISE_CALL vise_core_get_gameui_api(void *out, uint32_t size) {
    if (size != sizeof(runtime.api) || !runtime.api.ctx) return 0;
    std::memcpy(out, &runtime.api, size);
    return 1;
}
