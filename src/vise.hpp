#pragma once
#include <game_ui.hpp>
#include <array>
#include <bit>
#include <cstring>

// Optional VISE 0.6 Game UI service. A standard ViceHook install has no
// vise_core.dll and keeps the original HUD/TrueKeys behavior.
namespace companion {
enum Call : uint32_t { Unknown, Idle, Ringing, Connected };
struct State {
    Call call{};
    unsigned home{}; // 0 unavailable, 1 not registered, 2 registered
    std::array<uint32_t, 34> grid{}; // count, one-based focus, 16 IDs and 16 label keys
    uint32_t enabled{}, unread{};
};
using Query = int(VISE_CALL *)(void *, uint32_t);
using Grid = decltype(vise_gameui_api_v1::phone_grid_snapshot);
struct Vise {
    vise_gameui_api_v1 api{};
    Grid readGrid{};
    bool phoneReady{}, callReady{}, pending{}, wasConnected{};
    DWORD lastProbe{}, pendingAt{};
    HMODULE core{};
    State state{};

    void bind(Query query) {
        api = {};
        phoneReady = callReady = false;
        readGrid = nullptr;
        if (!query || !query(&api, sizeof(api)) || api.version != VISE_GAMEUI_API_VERSION ||
            !api.available || !api.ctx || api.size < offsetof(vise_gameui_api_v1, phone_is_open)
                + sizeof(api.phone_is_open) || !api.status) return;
        const char *status = nullptr;
        if (api.status(api.ctx, &status) != VISE_OK || !status) return;
        phoneReady = api.phone_is_open && std::strstr(status, "phone=ready");
        callReady = api.size >= offsetof(vise_gameui_api_v1, phone_call_state)
                + sizeof(api.phone_call_state) && api.phone_call_state &&
                std::strstr(status, "phone_call_screen=ready");
        // Stock 0.6.0 has a shorter table. A future entry at this offset
        // must advertise the same contract before it is safe to call.
        if (phoneReady && api.size >= offsetof(vise_gameui_api_v1, phone_grid_snapshot)
              + sizeof(api.phone_grid_snapshot) && std::strstr(status, "phone_grid_v1=ready"))
            readGrid = api.phone_grid_snapshot;
    }

    void probe(DWORD now) {
        if (lastProbe && now - lastProbe < 2000) return;
        lastProbe = now;
        auto oldCore = core;
        const bool phone = phoneReady, calls = callReady, grid = readGrid != nullptr;
        core = GetModuleHandleW(L"vise_core.dll");
        if (!core && !oldCore) return;
        bind(core ? std::bit_cast<Query>(GetProcAddress(core, "vise_core_get_gameui_api")) : nullptr);
        if (core != oldCore || phone != phoneReady || calls != callReady || grid != bool(readGrid)) {
            char line[128];
            std::snprintf(line, sizeof(line), "Vice Phone: VISE home=%d calls=%d grid=%d",
                          int(phoneReady), int(callReady), int(readGrid != nullptr));
            logLine(line);
        }
    }

    Call readCall(DWORD now) {
        vise_gameui_phone_call_info_t info{};
        info.size = sizeof(info);
        if (callReady && api.phone_call_state(api.ctx, &info) == VISE_OK &&
            info.size >= offsetof(vise_gameui_phone_call_info_t, is_on_call) + sizeof(info.is_on_call)) {
            // 'state' is for mod-authored overrides. Stock calls are observed
            // via screen registration and the live connected flag.
            if (!info.screen_registered || info.active_id || info.applied) {
                pending = wasConnected = false;
                return Idle;
            }
            if (info.is_on_call) {
                pending = false;
                wasConnected = true;
                return Connected;
            }
            // The screen can linger after hang-up. Don't ring again on teardown.
            if (wasConnected) return Idle;
            if (!pending) {
                pending = true;
                pendingAt = now;
            }
            // Let an initial registration settle before ringing the handset.
            return now - pendingAt >= 250 ? Ringing : Idle;
        }
        pending = wasConnected = false;
        return Unknown;
    }

    void sample(DWORD now) {
        state = {};
        state.call = readCall(now);
        int32_t open = 0;
        if (!phoneReady || api.phone_is_open(api.ctx, &open) != VISE_OK) return;
        state.home = open ? 2 : 1;
        if (!open || !readGrid) return;
        vise_gameui_phone_grid_v1 grid{};
        grid.size = sizeof(grid);
        if (readGrid(api.ctx, &grid) != VISE_OK || grid.size < sizeof(grid) ||
            !grid.inputs_enabled || !grid.count || grid.count > 16 || grid.focused_index < 0 ||
            uint32_t(grid.focused_index) >= grid.count) return;
        state.grid[0] = grid.count;
        state.grid[1] = uint32_t(grid.focused_index) + 1;
        for (unsigned i = 0; i < grid.count; ++i) {
            const auto &tile = grid.tiles[i];
            state.grid[2 + i] = tile.app_id;
            state.grid[18 + i] = tile.label_hash;
            if (tile.enabled) state.enabled |= 1u << i;
            if (tile.notification_visible) state.unread |= 1u << i;
        }
    }
};
}
