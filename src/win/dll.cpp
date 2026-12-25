#include "app.h"
#include <windows.h>
HMODULE gModule;
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) { gModule = h; DisableThreadLibraryCalls(h); wchar_t p[4096]; DWORD n = GetModuleFileNameW(h, p, 4096); std::wstring s(p, n); app.dir = s.substr(0, s.find_last_of(L"\\/")); }
    return TRUE;
}
// Called by Scripts/main.lua. Has the signature of a Lua C function but never touches the Lua state.
extern "C" __declspec(dllexport) int vroid_tick(void*) { gameTick(); return 0; }
