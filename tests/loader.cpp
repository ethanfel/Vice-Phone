// Validate the packaged ASI, its real DLL imports, startup, loopback helper and unload.
// This file builds as a dummy ViceHook.dll, only in a private test directory.
#define VICEHOOK_BUILDING
#include "main.h"
#include <cstdio>
static void (*run)();
static KeyboardHandler keys;
static void *gameFiber,*hostFiber;
static bool unregistered;
VH_API void logLine(const char*){}
VH_API void showNotification(const char*){}
VH_API uint32_t getGameVersion(){return 1794606036;}
VH_API void* getGameBase(){return nullptr;}
VH_API void scriptRegister(HMODULE,void(*main)()){run=main;}
VH_API void scriptUnregister(HMODULE){unregistered=true;}
VH_API void keyboardHandlerRegister(KeyboardHandler h){keys=h;}
VH_API void keyboardHandlerUnregister(KeyboardHandler){keys=nullptr;}
VH_API void drawText(const char*,float,float,float,uint32_t,int){}
VH_API void drawRect(float,float,float,float,uint32_t){}
VH_API void nativeInit(uint64_t){}
VH_API void nativePush64(uint64_t){}
VH_API BOOL nativeExists(uint64_t){return TRUE;}
VH_API uint64_t* nativeCall(){static uint64_t ret[16];return ret;}
VH_API void scriptWait(DWORD){SwitchToFiber(hostFiber);}
static void WINAPI fiber(void*){run();}
static bool page() {return GetFileAttributesW(L"VicePhone\\Pair.html")!=INVALID_FILE_ATTRIBUTES;}
VH_API int check(){
    hostFiber=ConvertThreadToFiber(nullptr);
    gameFiber=CreateFiber(0,fiber,nullptr);
    auto module=LoadLibraryW(L"VicePhone.asi");
    if(!module||!keys||!run||page())return 1;
    SwitchToFiber(gameFiber);
    keys(VK_HOME,1,0,FALSE,TRUE,FALSE,FALSE);
    for(int i=0;i<100&&!page();++i){SwitchToFiber(gameFiber);Sleep(50);}
    if(!page())return 2;
    Sleep(200);DeleteFiber(gameFiber);
    if(!FreeLibrary(module)||keys||!unregistered)return 3;
    for(int i=0;i<100&&page();++i)Sleep(50);
    return page()?4:0;
}
