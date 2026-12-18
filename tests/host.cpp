// In-process ViceHook stand-in for a hidden test. No real title or saved game.
#define VICEHOOK_BUILDING
#include "natives.h"
static HWND mockWindow() { return nullptr; }
static DWORD mockOwner(HWND, DWORD *p) {
    *p = GetCurrentProcessId();
    return *p;
}
static BOOL mockClient(HWND, RECT *p) {
    *p = RECT{0, 0, 5120, 1440};
    return TRUE;
}
#define GetForegroundWindow mockWindow
#define GetWindowThreadProcessId mockOwner
#define GetClientRect mockClient
#include "../src/plugin.cpp"
#ifndef VICEPHONE_VISE_FIXTURE
extern "C" int VISE_CALL vise_core_get_gameui_api(void *, uint32_t) { return 0; }
#endif
#include <cstdlib>
#include <cstring>

static KeyboardHandler keys;
static void (*run)();
static unsigned char *base;
static unsigned char mgr[80], vtableData[80], hud[80];
static unsigned long long record[2];
static unsigned long long key;
static uint64_t args[10], ret[16];
static unsigned nargs;
static bool paired, done;
static unsigned char pixels[720 * 720];
static unsigned frame, opens;
static bool ringing;
static int tile, depth;
#ifdef VICEPHONE_VISE_FIXTURE
extern "C" __declspec(dllimport) void fixture(int tile, unsigned call, int home);
static bool answered;
#endif
static DWORD gridReadyAt;
static bool mockPrompts;
// Exercise the plugin's guarded screen observation with synthetic menu objects.
// The first screen is the app grid, the second is an app or any of its submenus.
static void mockMenu(bool app, bool oldBuild = false) {
    auto address = reinterpret_cast<uintptr_t>(base);
    auto tk = address + 0x01000000;
    auto ui = address + 0x02000000;
    auto table = ui + 0x100;
    auto row = ui + 0x200;
    auto set = [](uintptr_t p, uintptr_t v) { memcpy(reinterpret_cast<void *>(p), &v, sizeof(v)); };
    auto word = [](uintptr_t p, unsigned v) { memcpy(reinterpret_cast<void *>(p), &v, sizeof(v)); };
    set(address + 0x619e1a0, tk + (oldBuild ? 0x43060 : 0x43220));
    word(tk, 0x5a4d);
    const unsigned char codeview[] = {82,83,68,83,34,85,30,143,180,125,125,101,76,76,68,32,80,68,66,46,1,0,0,0};
    const unsigned char updated[] = {82,83,68,83,93,46,51,152,98,56,205,46,76,76,68,32,80,68,66,46,1,0,0,0};
    memcpy(reinterpret_cast<void *>(tk + (oldBuild ? 0x28c594 : 0x28d64c)),
           oldBuild ? codeview : updated, sizeof(codeview));
    set(tk + (oldBuild ? 0x291c58 : 0x292c70), ui);
    set(ui, address + 0x619e180);
    word(ui + 0x5c, 1);
    set(ui + 0x60, table);
    set(table, row);
    word(row + 0x2c, 1);
    set(row + 0x30, row + 0x50);
    set(row + 0x50, row + 0x80);
    set(row + 0x80, row + 0x100);
    set(row + 0x100, address + (app ? 0x6102220 : 0x6101110));
}
static void line(const char *txt) {
    FILE *f = fopen("events.txt", "a");
    fprintf(f, "%s\n", txt);
    fclose(f);
}
VH_API void logLine(const char *text) { line(text); }
VH_API void showNotification(const char *) {}
VH_API uint32_t getGameVersion() { return Build; }
VH_API void *getGameBase() { return base; }
VH_API void scriptRegister(HMODULE, void (*main)()) { run = main; }
VH_API void scriptUnregister(HMODULE) {}
VH_API void keyboardHandlerRegister(KeyboardHandler h) { keys = h; }
VH_API void keyboardHandlerUnregister(KeyboardHandler) {}
VH_API void drawText(const char *, float, float, float, uint32_t, int) {}
VH_API void drawRect(float x, float y, float w, float h, uint32_t col) {
    if (done || (col != 0xffffffff && col != 0x080618ff))
        return;
    if (col == 0xffffffff)
        paired = true;
    for (int i = std::lround((y - .24f) * 1440); i < std::lround((y + h - .24f) * 1440); ++i)
        for (int j = std::lround((x - .5f) * 5120) + 360; j < std::lround((x + w - .5f) * 5120) + 360; ++j)
            if (i >= 0 && j >= 0 && i < 720 && j < 720)
                pixels[i * 720 + j] = col & 255 ? col >> 24 : 0;
}
VH_API void nativeInit(uint64_t id) {
    key = id;
    nargs = 0;
}
VH_API void nativePush64(uint64_t v) { args[nargs++] = v; }
VH_API BOOL nativeExists(uint64_t) { return TRUE; }
VH_API uint64_t *nativeCall() {
    memset(ret, 0, sizeof(ret));
    switch (key) {
    case 0x6471F11FF69D8A77ull:
    case 0xE5D157829F6B52FEull:
        ret[0] = 1;
        break;
    case 0x3D4E6E6637D30DF7ull:
        ret[0] = 18;
        break;
    case 0x6DEF2C9A2589560Cull:
        ret[0] = GetFileAttributesW(L"alternate")!=INVALID_FILE_ATTRIBUTES ? 0x6B13B6B43F959856ull : 0xFBF1DAE41545B75Dull;
        break;
    case 0x47DC2440B1E9DDCEull:
        ret[0] = 42;
        break;
    case 0x6C660BB25792A0F9ull: {
        Vector3 v{180, 45, 0};
        memcpy(ret, &v, 16);
        break;
    }
    case 0x91D0AAF83DCF226Aull:
        ret[0] = std::bit_cast<unsigned>(317.f);
        break;
    case 0x5ACC207E04945AEFull:
        ret[0] = std::bit_cast<unsigned>(18.6f);
        break;
    case 0x3954A11BDFD4E440ull:
        ret[0] = 1;
        break;
    case 0x3C0878C4D64CF2F8ull: {
        Vector3 v{930, 1390, 0};
        if (GetFileAttributesW(L"move") != INVALID_FILE_ATTRIBUTES)
            v.x += 800;
        memcpy(ret, &v, 16);
        break;
    }
    case ControlNative: {
        if (nargs == 3 && !args[0] && args[2] == std::bit_cast<unsigned>(1.f)) {
            // Simulate one key edge per pulse, including a real grid and app back-stack.
            static unsigned lastFrame, lastKey;
            auto &index = tile;
            const bool edge = args[1] != lastKey || frame - lastFrame > 1;
            lastKey = unsigned(args[1]);
            lastFrame = frame;
            if (edge) {
                if (ringing && lastKey == 0x4cf871d0) {
                    ringing = false;
#ifdef VICEPHONE_VISE_FIXTURE
                    answered = true;
#endif
                    hud[58] = 0;
                    line("CALL PICKED UP");
                } else if (lastKey == Inputs[Open]) {
                    ++opens;
                    gridReadyAt = GetTickCount() + (opens == 1 ? 2280 : 2660);
                    hud[58] = 2;
                    index = depth = 0;
                    line("OPEN");
                } else if (lastKey == 0x59e9dc49) {
                    line(hud[58] == 2 ? "RESPOND OPEN" : "RESPOND CLOSED");
                } else if (lastKey == Inputs[Accept]) {
                    line("ACCEPT");
                } else if (lastKey == Inputs[Decline]) {
                    line("DECLINE");
                } else if (hud[58] != 2) {
                    line("ERROR: menu input while closed");
                } else if (gridReadyAt) {
                    line("ERROR: input before phone animation finished");
                } else if (lastKey == Inputs[Back]) {
                    line("BACK");
                    if (depth) {
                        if (!--depth) { mockMenu(false); line("GRID"); }
                    } else {
                        hud[58] = 0;
                        line("CLOSED");
                    }
                } else if (lastKey == 0xfbd7b3e6) {
                    line(depth ? "OPTIONS" : "REMINDERS");
                    mockMenu(true);
                    ++depth;
                } else if (lastKey == 0xd596cfb0) {
                    if (!depth) line("ERROR: Y at grid");
                    line("EXTRA");
                    // Snapmatic may have no Y action. Acknowledgement still succeeds.
                } else if (lastKey == 0xcbd5b26e || lastKey == 0x110ad1d2) {
                    if (!depth) line("ERROR: tab at grid");
                    line(lastKey == 0xcbd5b26e ? "TAB LEFT" : "TAB RIGHT");
                } else if (lastKey == Inputs[Select]) {
                    line("SELECT");
                    if (!depth++) {
                        mockMenu(true);
                        char buf[64];
                        std::snprintf(buf, sizeof(buf), "APP %d", index);
                        line(buf);
                    }
                } else if (lastKey == Inputs[Photo]) {
                    line(index == 2 && depth ? "PHOTO" : "ERROR: wrong camera");
                } else if (lastKey == Inputs[Up]) {
                    line("UP");
                    if (!depth && index >= 4) index -= 4;
                } else if (lastKey == Inputs[Down]) {
                    line("DOWN");
                    if (!depth && index < 6) index += 4;
                } else if (lastKey == Inputs[Left]) {
                    line("LEFT");
                    if (!depth && index % 4) --index;
                } else if (lastKey == Inputs[Right]) {
                    line("RIGHT");
                    if (!depth && index % 4 < 3 && index < 9) ++index;
                }
            }
            ret[0] = 1;
        }
        break;
    }
    }
    return ret;
}
static whatup::Slot *testSlots;
static void fakePhone(){
    using namespace whatup;
    const auto addr=reinterpret_cast<Addr>(base);
    auto heap=addr+0x04000000;
    auto table=addr+0x03000000;
    auto array=heap+0x480000;
    auto klass=table+0x200;
    auto slot=table+0x400;
    auto write=[](Addr at,auto val){std::memcpy(reinterpret_cast<void*>(at),&val,sizeof(val));};
    write(addr+profile::heap_base,heap);
    write(addr+profile::tables,table);
    write(table,Tables{7,Count});
    write(heap+0x200000-8,Owner{klass,7,0,array});
    write(klass+16,OwnerClass);
    write(slot+16,SlotClass);
    write(array,Header{addr+profile::array_type,Count,Count,sizeof(whatup::Slot),0,slot});
    testSlots=reinterpret_cast<whatup::Slot*>(array+sizeof(Header));
    for(unsigned i=10;i<24;i++)testSlots[20+i]={i,1};
    testSlots[100]={1,1};
}
VH_API void scriptWait(DWORD) {
    if (GetFileAttributesW(L"mine")!=INVALID_FILE_ATTRIBUTES && DeleteFileW(L"mine"))
        testSlots[104]={5,1};
    if (GetFileAttributesW(L"add")!=INVALID_FILE_ATTRIBUTES && DeleteFileW(L"add"))
        testSlots[101]={2,1};
    if (GetFileAttributesW(L"read")!=INVALID_FILE_ATTRIBUTES && DeleteFileW(L"read"))
        testSlots[101].status=2;
    if (GetFileAttributesW(L"rollback")!=INVALID_FILE_ATTRIBUTES && DeleteFileW(L"rollback"))
        testSlots[101]={};
    if (GetFileAttributesW(L"more")!=INVALID_FILE_ATTRIBUTES && DeleteFileW(L"more")){
        testSlots[102]={3,1};testSlots[103]={4,1};
    }

    if (!frame++ && !cells)
        keys(VK_HOME, 1, 0, FALSE, TRUE, FALSE, FALSE);
    if (GetFileAttributesW(L"ring") != INVALID_FILE_ATTRIBUTES && DeleteFileW(L"ring")) {
        ringing = true;
        hud[58] = 2;
        line("INCOMING CALL");
    }
    if (gridReadyAt && LONG(GetTickCount() - gridReadyAt) >= 0) {
        gridReadyAt = 0;
        if (opens == 1 && mockPrompts) {
            FILE *hint = fopen("truekeys.log", "a");
            fprintf(hint, "keycaps: prompt (foot) icons [1058] -> [1058]\nkeycaps: prompt (foot) icons [1017] -> [1017]\n");
            fclose(hint);
            line("MENU PROMPTS");
        } else line("GRID WITHOUT PROMPTS");
    }
#ifdef VICEPHONE_VISE_FIXTURE
    if (GetFileAttributesW(L"endcall") != INVALID_FILE_ATTRIBUTES && DeleteFileW(L"endcall")) {
        answered = ringing = false;
        hud[58] = 0;
    }
    fixture(tile, ringing ? 1 : answered ? 2 : 0, !depth && !gridReadyAt && hud[58] == 2 && !ringing);
#endif
    if (paired && !done) {
        FILE *file = fopen("screen.pgm", "wb");
        fprintf(file, "P5\n720 720\n255\n");
        fwrite(pixels, 1, sizeof(pixels), file);
        fclose(file);
        done = true;
    }
    if (frame > 4 && (!cells || GetFileAttributesW(L"stop") != INVALID_FILE_ATTRIBUTES || frame > 13500)) {
        closeLink();
        if (mockPrompts) DeleteFileW(L"truekeys.log");
        line("test host exited");
        ExitProcess(0);
    }
    Sleep(20);
}
int main() {
    base = (unsigned char *)VirtualAlloc(nullptr, 0xc000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    *(uintptr_t *)(base + 0x999abd8) = (uintptr_t)mgr;
    *(uintptr_t *)(mgr + 32) = (uintptr_t)record;
    *(uint16_t *)(mgr + 40) = 1;
    record[0] = 0xc44a10d7;
    record[1] = (uintptr_t)hud;
    *(uintptr_t *)hud = (uintptr_t)vtableData;
    *(uintptr_t *)(vtableData + 40) = (uintptr_t)base + 0x4df8430;
    // Never touch an existing log. Remove our temporary file on exit.
    if (GetFileAttributesW(L"truekeys.log") == INVALID_FILE_ATTRIBUTES) {
        if (FILE *f = fopen("truekeys.log", "w")) {
            mockPrompts = true;
            fclose(f);
        }
    }
    image = reinterpret_cast<uintptr_t>(base);
    mockMenu(false, true);
    if (menuSystems() != image + 0x1000000 + 0x291c58) return 2;
    mockMenu(false);
    if (menuSystems() != image + 0x1000000 + 0x292c70) return 3;
    base[0x1000000 + 0x28d64c + 4] ^= 1;
    if (menuSystems()) return 4;
    mockMenu(false);
    image = 0;
    fakePhone();
    DllMain(nullptr, DLL_PROCESS_ATTACH, nullptr);
    run();
    return 1;
}
