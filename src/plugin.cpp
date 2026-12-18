// Vice Phone / VISE 0.8 and its ViceHook compatibility layer. All calls to the game run on its script fiber.
// Phone visibility layout and action IDs from FiveNine/truekeys (see NOTICE.md).
#include "natives.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <string>
#include <array>
#include "vise.hpp"
#include "whatup.hpp"
#include "phone_ui.hpp"

extern "C" int VISE_CALL vise_core_get_gameui_api(void *, uint32_t);

namespace {
constexpr uint32_t Build = 1794606036, Magic = 0x31504856;
// Only publish the stable in-game IDs and game order, never save files or text.
constexpr unsigned History = 256, Order = History + whatup::Count, OrderLimit = 4096;
constexpr unsigned Meta=Order+OrderLimit, Bytes=4*(Meta+256*3);
static phoneui::Reader ui;
static bool watching, gridSeen, uiBusy;
static uint32_t pendingCall;
static bool wasTalking;
struct ViseInbox {
    whatup::Diff diff{};
    uint32_t due{};
    bool active{};
    void reset(){diff.reset();due=0;active=false;}
};
static ViseInbox backupInbox;
enum Slot {
    Signature,
    Stop,
    Sequence,
    Hour,
    Minute,
    Flags,
    X,
    Y,
    Heading,
    Speed,
    WX,
    WY,
    Ack,
    Result,
    SampleTime,
    Version,
    Action,
    CommandTime,
    Request,
    Status,
    Size,
    PairPage = 21,
    Resume = 22,
    MenuControls = 23,
    Screen = 24,
    CallScreen = 25,
    ViseHome = 26,
    GridData = 27,
    GridAvailable = 61,
    EnabledTiles = 62,
    UnreadTiles = 63,
    QR = 64
};
static_assert(GridData + 34 <= GridAvailable && UnreadTiles < QR);
// Pairing QR occupies slots 64..165 at most. Keep test IDs in a separate range.
static_assert(QR+(57*57+31)/32 < 192);
static whatup::Reader observer;
static uint32_t watchSession, watchEvent, bookRevision;
static unsigned character;
static uint32_t nextModel;
static bool readPhone(uint64_t a, void* out, size_t n) {
    SIZE_T bytes=0;
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(a),
                             out,n,&bytes) && bytes==n;
}
// Same 64-bit model keys as ViceHook's model_key. The generated Hash
// wrapper truncates this native to 32 bits.
static unsigned activePhone(Ped ped) {
    constexpr uint64_t modelKey=0x6DEF2C9A2589560Cull;
    if (!ped.valid() || !nativeExists(modelKey)) return 0;
    const auto model=vh::invoke<uint64_t>(modelKey,ped);
    if (model==0xFBF1DAE41545B75Dull) return 0x072b3ff4;
    if (model==0x6B13B6B43F959856ull) return 0xd058819f;
    return 0;
}
static companion::Vise vise;
static HMODULE selfModule;
enum Flag { Player = 1, Waypoint = 2, Writable = 4, Focus = 8, Phone = 16, Driving = 32, Known = 64 };
enum Command : unsigned { None, Open, Up, Down, Left, Right, Select, Back, Accept, Decline, Respond,
                          Photo, Reminders, Answer, TabLeft, TabRight, Extra, Options, GridSelect };
// TrueKeys names use the lowercase JOAAT hash of input_<action>.
constexpr Hash inputHash(const char *name) {
    uint32_t hash = 0;
    for (; *name; ++name) {
        hash += static_cast<unsigned char>(*name);
        hash += hash << 10;
        hash ^= hash >> 6;
    }
    hash += hash << 3;
    hash ^= hash >> 11;
    return hash + (hash << 15);
}
constexpr Hash Inputs[] = {0,          0x4cf871d0, 0x911cb09e, 0x4403f97f, 0xad7fcc5b, 0x65f9ec5b,
                           0x43dbf61f, 0x308588e6, 0x085e9ac1, 0xed3bb0ff, 0x59e9dc49, 0x1f65ae1c,
                           0xfbd7b3e6, 0x4cf871d0,
                           inputHash("input_game_menu_tab_left"), inputHash("input_game_menu_tab_right"),
                           inputHash("input_game_menu_extra_option"), inputHash("input_game_menu_option"),
                           inputHash("input_game_menu_accept")};
static_assert(Inputs[Photo] == inputHash("input_viewfinder_take_photo"));
static_assert(Inputs[Options] == Inputs[Reminders] && Inputs[Select] == inputHash("input_game_menu_accept"));
static_assert(Inputs[Answer] == Inputs[Open] && Inputs[Answer] != Inputs[Respond]);
constexpr uint64_t ControlNative = 0x045C4FA1175DA798ull;
static HANDLE mapping, child;
static LONG *cells;
static bool toggle, forgetPhone, writable, supported, traceRequested;
static DWORD traceStarted;
static unsigned lastStatus, ack, result, active;
static DWORD lastSample, actionStart;
static uintptr_t image;
static std::wstring directory;
static unsigned readSlot(int i) { return InterlockedCompareExchange(cells + i, 0, 0); }
static void put(int i, unsigned v) { InterlockedExchange(cells + i, LONG(v)); }
static void putFloat(int i, float f) { put(i, std::bit_cast<unsigned>(f)); }
static void notice(const char *line) {
    showNotification(line);
    logLine(line);
}

static void resetScreen();
static void closeLink() {
    observer.reset(); watchSession=watchEvent=0;
    backupInbox.reset();ui.reset();
    gridSeen=wasTalking=uiBusy=false;pendingCall=character=nextModel=0;
    resetScreen();
    if (cells) {
        put(Stop, 1);
        UnmapViewOfFile(cells);
        cells = nullptr;
    }
    if (child)
        CloseHandle(child);
    if (mapping)
        CloseHandle(mapping);
    child = mapping = nullptr;
    lastStatus = active = ack = result = lastSample = traceStarted = 0;
    traceRequested = false;
    vise = {};
}

static void launch(bool resume = false) {
    const auto config = directory + L"VicePhone.ini";
    writable =
        GetPrivateProfileIntW(L"Phone", L"Controls", 1, config.c_str()) != 0 && nativeExists(ControlNative);
    wchar_t bind[48]{};
    GetPrivateProfileStringW(L"Phone", L"Bind", L"auto", bind, 48, config.c_str());
    if (std::wstring(bind) != L"auto" && wcsspn(bind, L"0123456789.") != wcslen(bind)) {
        notice("Vice Phone: check Bind in VicePhone.ini");
        return;
    }
    const auto port = GetPrivateProfileIntW(L"Phone", L"Port", 17890, config.c_str());
    const auto pid = GetCurrentProcessId();
    auto name = L"Local\\VicePhone-" + std::to_wstring(pid) + L"-" + std::to_wstring(GetTickCount64());
    mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, Bytes, name.c_str());
    if (mapping && GetLastError() != ERROR_ALREADY_EXISTS)
        cells = static_cast<LONG *>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, Bytes));
    if (!cells) {
        closeLink();
        notice("Vice Phone: shared link unavailable");
        return;
    }
    put(Signature, Magic);
    put(211,1);
    put(204,3); // WhatUp reader protocol
    put(Version, Build);
    put(Resume, resume);
    put(MenuControls, 2);
    put(PairPage, GetPrivateProfileIntW(L"Phone", L"PairPage", 0, config.c_str()) != 0);
    const auto path = directory + L"Bridge.exe";
    auto cmd = L"\"" + path + L"\" " + name + L" " + std::to_wstring(pid) + L" " + bind + L" " +
               std::to_wstring(port);
    // The working directory can be the launcher's bin folder or the game folder.
    // The bridge uses a fresh pair of menu prompts as an optional readiness signal.
    for (const wchar_t *relative : {L"..\\truekeys\\game\\truekeys.log", L"truekeys.log"}) {
        wchar_t full[4096]{};
        DWORD n = GetFullPathNameW(relative, 4096, full, nullptr);
        if (n && n < 4096 && GetFileAttributesW(full) != INVALID_FILE_ATTRIBUTES) {
            cmd += L" \"";
            cmd += full;
            cmd += L"\"";
            logLine("Vice Phone: TrueKeys menu timing available");
            break;
        }
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        directory.c_str(), &si, &process)) {
        closeLink();
        notice("Vice Phone: could not start VicePhone/Bridge.exe");
        return;
    }
    child = process.hProcess;
    CloseHandle(process.hThread);
    logLine("Vice Phone: started companion");
}

static bool ptr(uintptr_t v) { return v >= 65536 && v < (1ull << 47) && !(v & 7); }
template <class T> static bool load(uintptr_t at, T &out) {
    SIZE_T n = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void *>(at), &out, sizeof(out),
                             &n) &&
           n == sizeof(out);
}
// Read only the published HUD component. Fail closed on a different layout or during a scene change.
static unsigned hudFlags() {
    if (!ptr(image))
        return 0;
    uintptr_t manager{};
    struct Index {
        uintptr_t table;
        uint16_t count;
    } index{};
    if (!load(image + 0x999abd8, manager) || !ptr(manager) || !load(manager + 32, index) ||
        !ptr(index.table) || !index.count || index.count > 4096)
        return 0;
    unsigned lo = 0, hi = index.count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        struct Entry {
            uint32_t hash, pad;
            uintptr_t value;
        } item{};
        if (!load(index.table + 16 * mid, item))
            return 0;
        if (item.hash < 0xc44a10d7)
            lo = mid + 1;
        else if (item.hash > 0xc44a10d7)
            hi = mid;
        else {
            struct Component {
                uintptr_t vt;
                unsigned char unused[44];
                uint32_t bits;
                uint16_t hide;
                uint8_t mode;
            } c{};
            uintptr_t state{};
            if (!ptr(item.value) || !load(item.value, c) || !ptr(c.vt) || !load(c.vt + 40, state) ||
                state != image + 0x4df8430)
                return 0;
            return Known | ((c.mode == 2 && !c.hide && (c.bits & 3) != 1) ? Phone : 0);
        }
    }
    return 0;
}

static unsigned phoneFlags() {
    // Registration can outlive a transition. A confirmed grid is strongest,
    // then the current HUD. Use VISE home as a fallback for an unknown HUD.
    if (vise.state.grid[0]) return Known | Phone;
    const unsigned hud = hudFlags();
    if ((hud & Known) || !vise.state.home) return hud;
    return vise.state.home == 2 ? Known | Phone : Known;
}

// Optional feedback for known TrueKeys builds. Their menu.rs keeps 16 UI systems
// in SYSTEMS. Check the callback and exact CodeView ID before using its layout.
// No hooks are installed, and no UI pointers or contents leave the plugin.
static uintptr_t menuSystems() {
    uintptr_t cb{};
    if (!load(image + 0x0619e1a0, cb) || !ptr(cb)) return 0;
    struct Layout {
        uintptr_t callback, codeview, systems;
        std::array<unsigned char, 24> id;
    };
    static constexpr Layout layouts[] = {
        {0x43060,0x28c594,0x291c58,
         {0x52,0x53,0x44,0x53,0x22,0x55,0x1e,0x8f,0xb4,0x7d,0x7d,0x65,
          0x4c,0x4c,0x44,0x20,0x50,0x44,0x42,0x2e,0x01,0x00,0x00,0x00}},
        {0x43220,0x28d64c,0x292c70,
         {0x52,0x53,0x44,0x53,0x5d,0x2e,0x33,0x98,0x62,0x38,0xcd,0x2e,
          0x4c,0x4c,0x44,0x20,0x50,0x44,0x42,0x2e,0x01,0x00,0x00,0x00}},
    };
    for (const auto &layout : layouts) {
        if (cb <= layout.callback) continue;
        const auto tk = cb - layout.callback;
        std::array<unsigned char, 24> actual{};
        uint16_t mz{};
        if (!(tk & 0xffff) && load(tk, mz) && mz == 0x5a4d &&
            load(tk + layout.codeview, actual) && actual == layout.id)
            return tk + layout.systems;
    }
    return 0;
}

// Compare the stack that was visible just before the app shortcut with the
// current top screen. Ignore row selection, labels and transient addresses.
struct MenuTop {
    uint32_t depth{}, count{}, node{}, widget{}, children{};
    bool operator==(const MenuTop &) const = default;
};
using MenuStack = std::array<MenuTop, 16>;
static bool readScreens(uintptr_t systems, MenuStack &out) {
    std::array<uintptr_t, 16> roots{};
    if (!systems || !load(systems, roots)) return false;
    unsigned valid = 0;
    for (size_t i = 0; i < roots.size(); ++i) {
        uintptr_t ui = roots[i], vt{}, table{}, entry{}, screens{}, wrapper{}, node{}, holder{}, widget{};
        if (!ptr(ui) || !load(ui, vt) || vt != image + 0x0619e180) continue;
        MenuTop &s = out[i];
        ++valid;
        if (!load(ui + 0x5c, s.depth) || s.depth > 64) return false;
        if (!s.depth) continue;
        if (!load(ui + 0x60, table) || !ptr(table) ||
            !load(table + 8 * (s.depth - 1), entry) || !ptr(entry) ||
            !load(entry + 0x2c, s.count) || s.count > 64) return false;
        if (!s.count) continue;
        if (!load(entry + 0x30, screens) || !ptr(screens) ||
            !load(screens, wrapper) || !ptr(wrapper) || !load(wrapper, node) || !ptr(node) ||
            !load(node, vt) || vt < image || vt - image >= 0xc000000) return false;
        s.node = uint32_t(vt - image);
        if (load(node + 0x30, holder) && ptr(holder) && load(holder + 0x10, widget) &&
            ptr(widget) && load(widget, vt) && vt >= image && vt - image < 0xc000000) {
            s.widget = uint32_t(vt - image);
            if (!load(widget + 0x16c, s.children) || s.children > 4096) return false;
        }
    }
    return valid != 0;
}
struct GridWatch {
    MenuStack home{};
    uintptr_t systems{};
    unsigned changed{}, previous{}, stable{}, report{};
    DWORD started{};
};
static GridWatch watch;
static void resetScreen() { watch = {}; }
static void rememberGrid(DWORD now) {
    resetScreen();
    const auto systems = menuSystems();
    if (readScreens(systems, watch.home)) {
        watch.systems = systems;
        watch.started = now;
        logLine("Vice Phone: monitoring the app grid");
    } else if (!vise.readGrid) {
        logLine("Vice Phone: menu feedback unavailable, manual grid return");
    }
}
static unsigned screenState(DWORD now, unsigned flags) {
    if (!(flags & Phone)) resetScreen();
    if (!watch.systems || !(flags & Focus)) return 0;
    MenuStack current{};
    if (!readScreens(watch.systems, current)) {
        watch.stable = 0;
        return 0;
    }
    unsigned mask = 0;
    for (size_t i = 0; i < current.size(); ++i)
        if (current[i] != watch.home[i]) mask |= 1u << i;
    // Track only the UI system(s) that changed when the app actually opened.
    // No evidence of a change means unknown, even if the input was accepted.
    if (!watch.changed && now - watch.started > 1800) {
        resetScreen();
        return 0;
    }
    if (watch.changed) mask &= watch.changed;
    if (mask != watch.previous) {
        watch.previous = mask;
        watch.stable = 0;
    }
    if (++watch.stable < 3) return 0;
    if (!watch.changed) {
        if (!mask || now - watch.started < 350) return 0;
        watch.changed = mask;
    }
    const unsigned report = mask ? 1 : 2;
    if (watch.report != report)
        logLine(mask ? "Vice Phone: app screen detected" : "Vice Phone: grid restored");
    watch.report = report;
    return report;
}

// An explicit 45 second trace can correlate an unknown notification panel with
// a HUD visibility transition. No memory dumps, names or positions are logged.
static void traceHud(DWORD now) {
    constexpr unsigned maxItems = 512;
    struct Entry {
        uint32_t hash, pad;
        uintptr_t value;
    };
    static std::array<uint32_t, maxItems> last{};
    static unsigned count;
    if (traceRequested) {
        traceRequested = false;
        traceStarted = now;
        count = 0;
        notice("Vice Phone: tracing HUD visibility for 45 seconds");
    }
    if (!traceStarted)
        return;
    if (now - traceStarted >= 45000) {
        traceStarted = 0;
        notice("Vice Phone: HUD trace finished");
        return;
    }
    uintptr_t manager{};
    struct Index {
        uintptr_t table;
        uint16_t count;
    } index{};
    if (!ptr(image) || !load(image + 0x999abd8, manager) || !ptr(manager) || !load(manager + 32, index) ||
        !ptr(index.table) || !index.count || index.count > maxItems)
        return;
    std::array<Entry, maxItems> entries{};
    SIZE_T size = index.count * sizeof(Entry), n = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void *>(index.table), entries.data(),
                           size, &n) ||
        n != size)
        return;
    std::array<uint32_t, maxItems> visible{};
    unsigned seen = 0;
    for (unsigned i = 0; i < index.count; i++) {
        struct Info {
            uint32_t flags;
            uint16_t hide;
            uint8_t mode;
        } info{};
        if (ptr(entries[i].value) && load(entries[i].value + 52, info) && info.mode == 2 && !info.hide &&
            (info.flags & 3) != 1)
            visible[seen++] = entries[i].hash;
    }
    auto delta = [&](const auto &a, unsigned na, const auto &b, unsigned nb, char marker) {
        for (unsigned i = 0; i < na; i++)
            if (std::find(b.begin(), b.begin() + nb, a[i]) == b.begin() + nb) {
                char message[100];
                std::snprintf(message, sizeof(message), "Vice Phone HUD t=%lu %c%08x", now - traceStarted,
                              marker, a[i]);
                logLine(message);
            }
    };
    delta(visible, seen, last, count, '+');
    delta(last, count, visible, seen, '-');
    count = seen;
    last = visible;
}
static bool foreground() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
static unsigned flags;
static bool position(Vector3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::abs(v.x) < 100000 && std::abs(v.y) < 100000;
}
#include "lens.hpp"
// The order array is optional. Only trust the canonical list class and
// its element type, and keep an invalid order from hiding valid messages.
static unsigned copyOrder() {
    using namespace whatup;
    Addr data{}, type{}, after{};
    Header head{};
    if (!observer.inside(observer.owner,32) ||
        !readPhone(observer.owner+24,&data,8) ||
        !observer.inside(data,sizeof(head)) || !readPhone(data,&head,sizeof(head)) ||
        head.klass!=image+profile::array_type || head.size!=4 ||
        head.count>OrderLimit || head.capacity<head.count || !valid(head.element) ||
        !readPhone(head.element+16,&type,8) || type!=0x6692B2969DBE7167ull ||
        !observer.inside(data,sizeof(head)+head.count*4)) return 0;
    static std::array<Word,OrderLimit> values;
    if (!readPhone(data+sizeof(head),values.data(),head.count*4) ||
        !readPhone(observer.owner+24,&after,8) || after!=data) return 0;
    unsigned n=0;
    for (; n<head.count && values[n]; ++n) put(Order+n,values[n]);
    return n;
}
static void attachWatchers() {
    using Watch = BOOL (*)(uint64_t, decltype(&phoneui::observe));
    auto module = GetModuleHandleW(L"ViceHook.dll");
    auto watch = module ? std::bit_cast<Watch>(GetProcAddress(module, "nativeWatch")) : nullptr;
    watching =
        watch && watch(phoneui::Unregister, phoneui::observe) && watch(phoneui::Register, phoneui::observe);
    logLine(watching ? "Vice Phone: UI observation available"
                     : "Vice Phone: UI observation unavailable, using fallback");
}
static phoneui::Screen phoneScreen;
static phoneui::Conversation threadView;
struct ControllerLookup {
    uintptr_t model{}, cached{}, heap{}, offset{};
    DWORD retry{};
    // Only while looking for a new controller, process one chunk per sample.
    // The UI can move. Match the exact active model and validate on every use.
    template <class Match>
    uintptr_t find(DWORD now, phoneui::Memory m, uintptr_t w, size_t field, Match matches) {
        if (w != model) { *this = {}; model = w; }
        if (!w) return 0;
        if (cached && matches(m, cached, w)) return cached;
        if (retry && int32_t(now - retry) < 0) return 0;
        uintptr_t start{};
        if (!m.get(image + whatup::profile::heap_base, start) || !phoneui::Memory::pointer(start)) return 0;
        if (heap != start || cached) { heap = start; offset = cached = 0; }
        constexpr size_t Chunk = 512 * 1024;
        static std::array<uintptr_t, Chunk / 8> chunk;
        // Script controllers are often allocated near their model. Start
        // there and wrap once, keeping the same one-chunk budget per tick.
        const auto first = w >= start && w - start < whatup::HeapSpan
                               ? (w - start) / Chunk * Chunk : 0;
        const auto address = start + (first + offset) % whatup::HeapSpan;
        offset += Chunk;
        if (offset >= whatup::HeapSpan) { offset = 0; retry = now + 1500; }
        if (!m.read(address, chunk.data(), Chunk)) return 0;
        for (size_t i = 0; i < chunk.size(); ++i) {
            if (chunk[i] != w || address - start + i * 8 < field) continue;
            const auto candidate = address + i * 8 - field;
            if (matches(m, candidate, w)) return cached = candidate;
        }
        return 0;
    }
};
static ControllerLookup controller, homeController;
static void sampleUI(DWORD now) {
    phoneScreen = {};
    threadView = {};
    uiBusy = vise.blocked;
    if (!watching)
        return;
    phoneui::Memory mem{readPhone};
    auto h = phoneui::home.load();
    uintptr_t cursor{};
    uint8_t shown{};
    if (!uiBusy && h && mem.type(h) == 0x910d6a0f && mem.get(h + 0x98, shown) && shown == 1)
        cursor = homeController.find(now, mem, h, 0x70, phoneui::homeControllerMatches);
    phoneScreen = phoneui::screen(mem, h, cursor);
    if (phoneScreen.app()) {
        vise.state.grid = {};
        vise.state.enabled = vise.state.unread = 0;
        if (!uiBusy && readSlot(192) && mem.type(phoneScreen.top) == phoneui::ChatType) {
            const auto w = phoneScreen.top;
            const auto c = controller.find(now, mem, w, 0x68, [](auto m, auto c, auto w) {
                uint32_t id{};
                return phoneui::highlight(m, c, w, id);
            });
            if (c) threadView = phoneui::conversation(mem, w, c);
        }
    } else if (!vise.state.grid[0] && !uiBusy && vise.state.home != 1) {
        // VISE returns no focus for an unavailable label. Recover only from
        // a validated live controller, never during a fill or a closed phone.
        phoneui::Grid grid{};
        if (phoneui::activeGrid(mem, h, grid, phoneScreen, cursor)) {
            vise.state.grid = grid.data;
            vise.state.enabled = grid.enabled;
            vise.state.unread = grid.unread;
            vise.state.home = 2;
            if (!gridSeen)
                logLine("Vice Phone: confirmed native phone grid");
            gridSeen = true;
        }
    }
    if (vise.state.call != companion::Unknown)
        return;
    auto c = phoneui::call.load();
    uint8_t on{};
    if (!c || mem.type(c) != 0x15d17818 || !mem.get(c + 8 + 0x50, on) || on > 1 ||
        c != phoneui::call.load()) {
        pendingCall = 0;
        wasTalking = false;
        return;
    }
    if (on) {
        wasTalking = true;
        vise.state.call = companion::Connected;
    } else if (!wasTalking) {
        if (!pendingCall)
            pendingCall = now;
        if (now - pendingCall >= 250)
            vise.state.call = companion::Ringing;
    }
}
// Only ask VISE for its full heap scan after a failed direct lookup.
// Keep the usual incremental search and 500ms diff on the normal path.
static whatup::Batch fallbackMessages(DWORD now, whatup::Batch batch) {
    static std::array<vise_gameui_phone_message_v1, whatup::Count> rows{};
    auto &diff = backupInbox.diff;
    auto &next = backupInbox.due;
    static whatup::Slots snapshot{};
    auto &fallback = backupInbox.active;
    if (!character || observer.owner || !vise.messages) {
        backupInbox.reset();
        return batch;
    }
    if (!observer.paused && !fallback)
        return batch;
    if (!next || int32_t(now - next) >= 0) {
        next = now + 4000;
        uint32_t n = 0;
        bool ok = vise.messages(vise.api.ctx, rows.data(), uint32_t(rows.size()), &n) == VISE_OK && n &&
                  n <= rows.size();
        snapshot = {};
        for (unsigned i = 0; ok && i < n; ++i) {
            auto r = rows[i];
            ok = r.slot < rows.size() && r.message_hash && r.thread_hash && !snapshot[r.slot].id;
            if (ok)
                snapshot[r.slot] = {r.message_hash, r.state};
        }
        if (ok) {
            if (!fallback)
                logLine("Vice Phone: using VISE message slots");
            batch = diff.observe(snapshot);
            fallback = true;
        } else {
            diff.reset();
            fallback = false;
        }
    }

    return batch;
}
static void publishMeta() {
    auto copy = [](const auto &list, unsigned slot, unsigned start) {
        put(slot, list.count);
        for (unsigned i = 0; i < list.count; ++i) {
            auto row = list.rows[i];
            put(start++, row.key);
            put(start++, row.label);
            put(start++, row.info);
        }
    };
    copy(ui.current.threads, 205, Meta);
    copy(ui.current.messages, 206, Meta + 96 * 3);
    copy(ui.current.reminders, 207, Meta + (96 + 128) * 3);
    put(208, ui.current.hasReminders);
}
static const whatup::Diff &inboxDiff() { return backupInbox.active ? backupInbox.diff : observer.diff; }
static void publishBook(bool refresh) {
    if (!inboxDiff().ready() || !character) {
        put(200, 0);
        put(201, 0);
        return;
    }
    if (!refresh && readSlot(200) && readSlot(201) == character)
        return;
    unsigned n = 0;
    for (auto slot : inboxDiff().old)
        if (slot.id)
            put(History + n++, slot.id);
    publishMeta();
    put(201, character);
    put(202, n);
    put(203, copyOrder());
    if (!++bookRevision)
        ++bookRevision;
    put(200, bookRevision);
}
static void sample(DWORD now) {
    Ped me = PLAYER::PLAYER_PED_ID();
    Vehicle car = me.valid() ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : Vehicle{};
    const Entity mover = car.valid() ? car : me;
    const auto p = mover.valid() ? ENTITY::GET_ENTITY_COORDS(mover, FALSE) : Vector3{};
    auto h = mover.valid() ? ENTITY::GET_ENTITY_HEADING(mover) : 0.f;
    auto s = mover.valid() ? ENTITY::GET_ENTITY_SPEED(mover) : 0.f;
    bool waypoint = HUD::IS_WAYPOINT_ACTIVE();
    const auto dest = waypoint ? MAP::_GET_WAYPOINT_COORDS() : Vector3{};
    const int hour = CLOCK::GET_CLOCK_HOURS(), minute = CLOCK::GET_CLOCK_MINUTES();
    const auto was = flags;
    const auto oldCall = vise.state.call;
    vise.probe(now, vise_core_get_gameui_api);
    vise.sample(now);
    sampleUI(now);
    if (oldCall != vise.state.call) {
        const char *names[] = {"unavailable", "idle", "ringing", "connected"};
        char line[80];
        std::snprintf(line, sizeof(line), "Vice Phone: call screen %s", names[vise.state.call]);
        logLine(line);
    }
    flags = phoneFlags();
    if (mover.valid() && position(p) && std::isfinite(h) && std::isfinite(s))
        flags |= Player;
    if (waypoint && position(dest))
        flags |= Waypoint;
    if (writable)
        flags |= Writable;
    if (foreground())
        flags |= Focus;
    if (car.valid())
        flags |= Driving;
    if ((was ^ flags) & (Phone | Known))
        logLine(!(flags & Known)  ? "Vice Phone: HUD unavailable"
                : (flags & Phone) ? "Vice Phone: HUD open"
                                  : "Vice Phone: HUD closed");
    const bool resumeSampling = !lastSample || DWORD(now - lastSample) > 1800;
    const auto request = readSlot(192);
    if (request != watchSession) {
        observer.reset();
        backupInbox.reset();
        ui.reset();
        watchSession = request;
        watchEvent = 0;
    }
    whatup::Batch news{};
    bool uiChange = false;
    if (request && (flags & Player) && !resumeSampling) {
        const auto previous = observer.status;
        if (!nextModel || int32_t(now - nextModel) >= 0) {
            auto next = activePhone(me);
            if (character && character != next) {
                ui.reset();
                backupInbox.reset();
                observer.reset();
                phoneui::home.store(0);
                phoneui::chat.store(0);
                phoneui::call.store(0);
                gridSeen = false;
            }
            character = next;
            nextModel = now + 500;
        }
        news = observer.sample(now, image, readPhone);
        const bool switching = backupInbox.active;
        news = fallbackMessages(now, news);
        uiChange = switching != backupInbox.active;
        if (watching && inboxDiff().ready() && character) {
            uiChange = ui.update(now, character, {readPhone}) || uiChange;
            if (uiChange) {
                char msg[150];
                std::snprintf(
                    msg, sizeof(msg), "Vice Phone: UI sync (%u threads, %u message details, %u reminders)",
                    ui.current.threads.count, ui.current.messages.count, ui.current.reminders.count);
                logLine(msg);
            }
        } else
            ui.reset();
        if (std::strcmp(previous, observer.status) != 0 || news.size) {
            char report[128];
            std::snprintf(report, sizeof(report), "Vice Phone WhatUp: %s (%u filled, %u added)",
                          observer.status, observer.checked, news.size);
            logLine(report);
        }
    } else {
        observer.reset();
        ui.reset();
        backupInbox.reset();
        character = 0;
        nextModel = 0;
    }
    InterlockedIncrement(cells + Sequence);
    publishBook(news.size != 0 || uiChange);
    put(209, uiBusy);
    put(210, watching);
    if (request != readSlot(193)) {
        put(194, 0);
        put(195, 0);
        for (unsigned i = 0; i < 4; i++)
            put(196 + i, 0);
    }
    put(193, request);
    if (news.size) {
        for (unsigned i = 0; i < 4; i++)
            put(196 + i, news.ids[i]);
        put(195,news.size);put(194,++watchEvent);
    }
    put(Hour, hour);
    put(Minute, minute);
    put(Flags, flags);
    const auto menu = screenState(now, flags);
    put(Screen, phoneScreen.app() ? 1 : vise.state.grid[0] ? 2 : menu);
    put(223, phoneScreen.depth);
    put(224, threadView.page);
    put(225, threadView.focus);
    put(226, threadView.count);
    for (unsigned i = 0; i < threadView.count; ++i) put(227 + i, threadView.ids[i]);
    put(CallScreen, vise.state.call);
    put(ViseHome, vise.state.home);
    put(GridAvailable, (vise.readGrid||gridSeen) ? 1 : 0);
    put(EnabledTiles, vise.state.enabled);
    put(UnreadTiles, vise.state.unread);
    put(GridData, vise.state.grid[0]);
    if (vise.state.grid[0]) {
        for (size_t i = 1; i < vise.state.grid.size(); ++i)
            put(GridData + i, vise.state.grid[i]);
    }
    putFloat(X, p.x);
    putFloat(Y, p.y);
    putFloat(Heading, h);
    putFloat(Speed, s);
    putFloat(WX, dest.x);
    putFloat(WY, dest.y);
    if (ack != readSlot(Ack) && result) {
        // Only record the input receipt. A native success cannot confirm a UI transition.
        constexpr const char *names[] = {"none", "open", "up", "down", "left", "right", "select",
                                         "back", "notification-accept", "notification-reject", "respond", "photo",
                                         "reminders", "answer-phone", "tab-left", "tab-right", "extra", "options",
                                         "grid-select"};
        static_assert(std::size(names) == std::size(Inputs));
        const auto action = readSlot(Action);
        char message[128];
        std::snprintf(message, sizeof(message), "Vice Phone: input=%s result=%s hud=%s",
                      action < std::size(names) ? names[action] : "invalid",
                      result == 1 ? "sent" : result == 2 ? "unavailable" : "declined",
                      !(flags & Known) ? "unknown" : flags & Phone ? "open" : "closed");
        logLine(message);
    }
    put(Ack, ack);
    put(Result, result);
    put(SampleTime, now);
    InterlockedIncrement(cells + Sequence);
    lastSample = now;
    if (traceRequested || traceStarted)
        traceHud(now);
}

static bool allowed(unsigned action) {
    if (!writable || !(flags & Player) || !foreground() || !action || action >= std::size(Inputs))
        return false;
    // Incoming calls and notification prompts can arrive before the full phone HUD opens.
    if (action == Answer && vise.state.call != companion::Unknown)
        return vise.state.call == companion::Ringing;
    if(uiBusy && action!=Answer && action!=Decline)return false;
    if (action == GridSelect && (vise.readGrid||gridSeen)) {
        if (phoneui::screen({readPhone}, phoneui::home.load(), homeController.cached).app()) return false;
        const unsigned focus = vise.state.grid[1];
        if (!focus || !(vise.state.enabled & (1u << (focus - 1)))) return false;
    }
    if (action == Answer || action == Accept || action == Decline)
        return true;
    unsigned hud = phoneFlags();
    if (action == Photo) return !lens::handle && !vise.state.grid[0] && ((hud & Phone) || readSlot(222)==1);
    if (action == Open)
        return !(hud & Phone);
    return (hud & Phone) != 0;
}

// Recheck on the script thread at dispatch, even if the player just moved
// the selection on the PC between telemetry samples.
static bool matchesThread(unsigned action) {
    const unsigned expected = readSlot(255);
    if (!expected) return true;
    if (action != Up && action != Down && action != Back && action != Select) return false;
    phoneui::Memory m{readPhone};
    const auto stack = phoneui::screen(m, phoneui::home.load(), homeController.cached);
    unsigned page{}, id{};
    return stack.app() && stack == phoneScreen && (flags & Phone) &&
           phoneui::chatPage(m, stack.top, page) &&
           page == (action == Back ? phoneui::ThreadPage : phoneui::ListPage) &&
           phoneui::highlight(m, controller.cached, stack.top, id) && id == expected;
}
static void commands(DWORD now) {
    if (readSlot(Status) != 2) {
        active = None;
        return;
    }
    const unsigned req = readSlot(Request);
    if (req != ack) {
        const unsigned action = readSlot(Action);
        result = 2; // expired or unavailable
        if (!active && now - readSlot(CommandTime) < 350 && allowed(action) && matchesThread(action)) {
            if (action == GridSelect || action == Reminders) rememberGrid(now);
            // A quick Back can land before the app-opening animation has
            // settled. Keep the two matching non-home samples we already
            // observed. A return still needs three stable home samples.
            if (action == Back && watch.systems && !watch.changed &&
                watch.previous && watch.stable >= 2 && now - watch.started <= 1800)
                watch.changed = watch.previous;
            actionStart = now;
            active = action;
            result = 0;
        }
        ack = req;
    }
    if (active) {
        if (now - actionStart >= 75 || !allowed(active))
            active = None;
        else if (PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, Inputs[active], 1.f))
            result = 1;
        else if (!result)
            result = 3;
    }
}

static void pairing() {
    const unsigned n = readSlot(Size);
    if (n < 21 || n > 57)
        return;
    RECT rect{};
    float aspect = 9.f / 16;
    if (GetClientRect(GetForegroundWindow(), &rect) && rect.right > 0 && rect.bottom > 0)
        aspect = std::clamp(float(rect.bottom) / rect.right, .18f, 1.f);
    float dy = .38f / (n + 8), dx = dy * aspect, x = .5f - .19f * aspect, y = .30f;
    drawRect(.5f - .25f * aspect, .206f, .5f * aspect, .588f, 0x15132bfa);
    drawText("VICE PHONE", .5f, .233f, .037f, 0xffcf9cff, 1);
    drawRect(x, y, dx * (n + 8), dy * (n + 8), 0xffffffff);
    auto dark = [](unsigned i) { return (readSlot(QR + i / 32) >> (i % 32)) & 1; };
    for (unsigned r = 0; r < n; r++)
        for (unsigned c = 0; c < n;) {
            if (!dark(r * n + c)) {
                ++c;
                continue;
            }
            unsigned first = c++;
            while (c < n && dark(r * n + c))
                ++c;
            drawRect(x + (first + 4) * dx, y + (r + 4) * dy, (c - first) * dx, dy, 0x080618ff);
        }
    drawText("Scan in Vice Phone on Wi-Fi", .5f, .698f, .022f, 0xffffffff, 1);
    drawText("Alt + Home to switch off", .5f, .735f, .017f, 0xd4cde8ff, 1);
}

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL alt, BOOL wasDown, BOOL up) {
    if (alt && key == VK_HOME && !up && !wasDown) {
        if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
            forgetPhone = true;
        else
            toggle = true;
    }
    if (alt && key == VK_END && !up && !wasDown && cells && readSlot(Status) == 2)
        traceRequested = true;
}

static std::wstring moduleFolder(HMODULE module) {
    wchar_t name[2048]{};
    DWORD len = GetModuleFileNameW(module, name, std::size(name));
    if (!len || len >= std::size(name)) return {};
    std::wstring path(name, len);
    return path.substr(0, path.find_last_of(L"\\/") + 1);
}
static std::wstring companionFolder() {
    // VISE can shadow-copy the ASI or put its compatibility DLL at the root.
    const auto core = GetModuleHandleW(L"vise_core.dll");
    const std::wstring choices[]{core ? moduleFolder(core) : L"", moduleFolder(selfModule),
                                  moduleFolder(GetModuleHandleW(L"ViceHook.dll"))};
    for (unsigned i = 0; i < std::size(choices); ++i) {
        if (choices[i].empty()) continue;
        auto folder = choices[i] + (i == 0 ? L"plugins\\VicePhone\\" : L"VicePhone\\");
        auto attributes = GetFileAttributesW((folder + L"Bridge.exe").c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
            return folder;
    }
    return {};
}
static void scriptMain() {
    directory = companionFolder();
    supported = !directory.empty() && getGameVersion() == Build;
    if (!supported)
        notice(directory.empty() ? "Vice Phone disabled: missing VicePhone/Bridge.exe"
                                 : "Vice Phone disabled: requires Series 1.0.2.1");
    else {
        image = reinterpret_cast<uintptr_t>(getGameBase());
        vise.probe(GetTickCount(), vise_core_get_gameui_api);
        attachWatchers();
        const bool paired = GetFileAttributesW((directory + L"Paired.key").c_str()) != INVALID_FILE_ATTRIBUTES;
        if (paired && GetPrivateProfileIntW(L"Phone", L"AutoStart", 1, (directory + L"VicePhone.ini").c_str()))
            launch(true);
        else
            notice("Vice Phone ready   /   Alt + Home to pair");
    }
    for (;;) {
        if (forgetPhone && supported) {
            toggle = forgetPhone = false;
            lens::release();closeLink();
            if (DeleteFileW((directory + L"Paired.key").c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND)
                notice("Vice Phone forgotten   /   Alt + Home to pair");
            else
                notice("Vice Phone off   /   Could not remove Paired.key");
        }
        if (toggle && supported) {
            toggle = false;
            if (cells) {
                lens::release();closeLink();
                notice("Vice Phone off");
            } else
                launch();
        }
        if (cells) {
            unsigned status = readSlot(Status);
            if ((status == 3 || status == 4 || status == 6) || WaitForSingleObject(child, 0) != WAIT_TIMEOUT) {
                notice(status == 3   ? "Vice Phone: check LAN address and port in VicePhone.ini"
                       : status == 4 ? "Vice Phone: pairing expired"
                       : status == 6 ? "Vice Phone: invalid pairing   /   Alt + Home to pair"
                                     : "Vice Phone: bridge closed");
                lens::release();closeLink();
            } else {
                if (status != lastStatus) {
                    if (status == 2)
                        notice("Vice Phone connected");
                    if (lastStatus == 2)
                        notice("Vice Phone disconnected");
                    lastStatus = status;
                }
                if (status == 1 && foreground())
                    pairing();
                if (status == 2) {
                    DWORD now = GetTickCount();
                    if (!lastSample || now - lastSample >= 100)
                        sample(now);
                    lens::tick(now);
                    commands(now);
                } else {
                    lens::release();
                    active = None;
                    ack = readSlot(Request);
                    result = 2;
                    lastSample = 0;
                }
            }
        }
        WAIT(0);
    }
}
} // namespace

BOOL APIENTRY DllMain(HMODULE m, DWORD event, LPVOID) {
    if (event == DLL_PROCESS_ATTACH) {
        selfModule = m;
        scriptRegister(m, scriptMain);
        keyboardHandlerRegister(onKey);
    }
    if (event == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        closeLink();
        scriptUnregister(m);
    }
    return TRUE;
}
