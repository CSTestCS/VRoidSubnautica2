// Loads the mock UE4SS.dll, then runs the shipped Scripts/main.lua in real Lua 5.4 and plays a scripted session.
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
#include <windows.h>
#include <cstdio>
#include <functional>
#include <string>
static void (*set_)(const char*, double); static void (*step_)(double); static double (*get_)(const char*); static const char* (*problem_)(int); static void (*shot_)(const char*, double, double);
static lua_State* L; static int cb = LUA_NOREF, bad = 0;
static void frames(int n) { for (int i = 0; i < n; i++) { step_(1 / 60.0); lua_rawgeti(L, LUA_REGISTRYINDEX, cb); if (lua_pcall(L, 0, 0, 0)) { printf("lua: %s\n", lua_tostring(L, -1)); lua_pop(L, 1); bad++; } Sleep(16); } }
static bool until(const std::function<bool()>& f, int sec) { for (int i = 0; i < sec * 20; i++) { if (f()) return true; frames(3); } return f(); }
static void check(const char* what, bool ok, double v = 0) { printf("%s  %s  (%.3f)\n", ok ? "ok  " : "FAIL", what, v); fflush(stdout); if (!ok) bad++; }
static void put(const std::string& p, const std::string& s) { FILE* f = fopen(p.c_str(), "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
int main(int c, char** v) {
    HMODULE h = LoadLibraryA("UE4SS.dll"); if (!h) { puts("no mock"); return 1; }
#define G(f, n) f = reinterpret_cast<decltype(f)>(reinterpret_cast<void*>(GetProcAddress(h, n)))
    G(set_, "mock_set"); G(step_, "mock_step"); G(get_, "mock_get"); G(problem_, "mock_problem"); G(shot_, "mock_shot");
    std::string mode = c > 1 ? v[1] : "full", av = c > 2 ? v[2] : "", mod = "ue4ss\\Mods\\VRoidAvatar\\"; auto cfg = [&](const std::string& extra) { put(mod + "settings.json", "{\"avatar\":\"" + av + "\"" + extra + "}"); };
    DeleteFileA((mod + "settings.json").c_str()); DeleteFileA((mod + "starting.tmp").c_str());
    if (mode == "nogltf") set_("gltf", 0);
    if (mode == "guard") put(mod + "starting.tmp", "x");
    if (mode != "empty" && mode != "ui") cfg(mode == "full" ? ",\"rate\":0,\"texture\":512,\"drying\":4,\"fabrics\":{\"" + av + "\":{}}" : ",\"texture\":512");
    L = luaL_newstate(); luaL_openlibs(L); lua_pushboolean(L, 1); lua_setglobal(L, "EngineTickAvailable");
    lua_pushcfunction(L, [](lua_State* s) { lua_pushvalue(s, 2); cb = luaL_ref(s, LUA_REGISTRYINDEX); lua_pushinteger(s, 1); return 1; }); lua_setglobal(L, "LoopInGameThreadAfterFrames");
    if (luaL_dofile(L, (mod + "Scripts\\main.lua").c_str())) { printf("lua: %s\n", lua_tostring(L, -1)); return 1; } check("main.lua loaded the DLL", cb != LUA_NOREF); if (cb == LUA_NOREF) return 1;
    auto up = [&] { return get_("sections") > 0 && get_("original") == 0; };
    frames(5); set_("boot", 1); frames(60); set_("world", 1);
    if (mode == "empty") { frames(300); check("no avatar chosen: normal character stays", get_("original") == 7); check("nothing added", get_("component") == 0); if (c > 3) Sleep(atoi(v[3]) * 1000); }
    else if (mode == "badfile") { frames(240); check("broken avatar: normal character stays", get_("original") == 7 && get_("component") == 0); }
    else if (mode == "guard") { frames(240); check("after a crash the mod starts switched off", get_("original") == 7 && get_("component") == 0); }
    else if (mode == "ui") { auto cfgText = [&] { std::string r; FILE* f = fopen((mod + "settings.json").c_str(), "rb"); char b[4096]; if (f) { r.assign(b, fread(b, 1, 4096, f)); fclose(f); } return r; };
        // Drives the settings window with the same messages mouse clicks produce.
        frames(60); HWND w = FindWindowW(L"VRoidAvatarWindow", nullptr); check("window opens by itself the first time", w && IsWindowVisible(w)); SendMessageW(w, WM_CLOSE, 0, 0); check("closing hides it", !IsWindowVisible(w)); check("and it is remembered", !cfgText().empty());
        HWND game = CreateWindowExW(0, L"STATIC", L"game", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 1280, 800, nullptr, nullptr, nullptr, nullptr); SetForegroundWindow(game); frames(10); keybd_event(VK_F8, 0, 0, 0); frames(3); keybd_event(VK_F8, 0, KEYEVENTF_KEYUP, 0); frames(20); check("F8 opens the window", IsWindowVisible(w));
        auto sel = [&](HWND p, int id, int i, UINT set, int note) { HWND q = GetDlgItem(p, id); SendMessageW(q, set, i, 0); SendMessageW(p, WM_COMMAND, MAKEWPARAM(id, note), (LPARAM)q); }; 
        sel(w, 100, 1, LB_SETCURSEL, LBN_SELCHANGE); check("picking an avatar shows it", until(up, 60)); frames(30); HWND pane = FindWindowExW(w, nullptr, L"VRoidPane", nullptr); int combos = 0; while (GetDlgItem(pane, 1000 + combos)) combos++; check("one material choice per texture", combos == get_("sections"), combos);
        double before = get_("call:ImportBufferAsTexture2D"); sel(pane, 1000 + combos - 1, 25, CB_SETCURSEL, CBN_SELCHANGE); check("changing a material saves it", cfgText().find("\"metal\"") != std::string::npos); check("and re-bakes just that texture", until([&] { return get_("call:ImportBufferAsTexture2D") >= before + 3; }, 20), get_("call:ImportBufferAsTexture2D") - before); frames(30); check("still showing", up()); check("metal reached the material", get_("num:MetallicFactor") > 0);
        printf("SHOT\n"); fflush(stdout); frames(150); SendMessageW(GetDlgItem(w, 104), BM_CLICK, 0, 0); frames(10); check("switching off restores the character", get_("original") == 7 && !get_("shown")); SendMessageW(GetDlgItem(w, 104), BM_CLICK, 0, 0); check("switching on brings it back", until(up, 10) && get_("shown"));
        sel(w, 108, 0, CB_SETCURSEL, CBN_SELCHANGE); frames(10); check("height setting works", get_("top") < 178, get_("top")); sel(w, 111, 1, CB_SETCURSEL, CBN_SELCHANGE); frames(30); check("texture detail reloads", until(up, 60)); sel(w, 100, 0, LB_SETCURSEL, LBN_SELCHANGE); frames(60); check("choosing the normal character", get_("original") == 7 && !get_("shown")); check("textures released", get_("textures") == 0, get_("textures"));
        SendMessageW(w, WM_CLOSE, 0, 0); check("closing hides the window", !IsWindowVisible(w)); }
    else {
        check("normal character shown while loading", get_("original") == 7); double t0 = GetTickCount(); check("avatar appears", until(up, 90), (GetTickCount() - t0) / 1000); frames(60);
        check("attached and visible", get_("component") == 1 && get_("shown") == 1); check("height matches character (179.5 to top of head mesh)", get_("top") > 178 && get_("top") < 190, get_("top")); check("feet on the floor", std::abs(get_("low")) < 2.5, get_("low"));
        if (mode == "nogltf") { check("fallback material used", get_("mat:Widget3DPassThrough") > 0); shot_("nogltf.png", .4, 200); }
        else {
            check("lit material used for everything", get_("mat:gltf") == get_("sections")); double rough = get_("num:RoughnessFactor"), tint = get_("col:BaseColorFactor"); shot_("dry.png", .4, 200);
            set_("mode", 1); frames(60); shot_("walk.png", .6, 200); set_("mode", 2); set_("water", 500); frames(120); shot_("swim.png", 1.57, 230); check("wet: shinier", get_("num:RoughnessFactor") < rough - .1, get_("num:RoughnessFactor")); check("wet: darker", get_("col:BaseColorFactor") < tint - .05, get_("col:BaseColorFactor"));
            set_("mode", 0); set_("water", -1); frames(120); shot_("wet.png", .4, 200); double w = get_("num:RoughnessFactor"); set_("third", 0); frames(5); check("first person hides the head", get_("fp") == 1); shot_("first.png", .4, 200); set_("third", 1); frames(5); check("third person type restored", get_("fp") == 0);
            set_("visible", 0); frames(3); check("hides when the game hides the character", get_("shown") == 0); set_("visible", 1); frames(3); check("shows again", get_("shown") == 1);
            set_("gc", 0); set_("respawn", 1); check("survives respawn and garbage collection", until(up, 20)); set_("world", 0); frames(30); set_("gc", 0); set_("world", 1); check("survives leaving and re-entering the world", until(up, 20));
            frames(1500); double d = get_("num:RoughnessFactor"); check("dries off", d > w + .1, d); double tx = get_("textures"); frames(120); check("no texture build-up", get_("textures") == tx, tx);
            set_("break", 1); frames(20); check("changed game function: normal character restored", get_("original") == 7 && get_("shown") == 0);
        }
    }
    check("no text memory leaked", get_("leaks") == 0, get_("leaks")); for (int i = 0; i < get_("problems"); i++) { printf("FAIL  %s\n", problem_(i)); bad++; } printf("%s: %s\n", mode.c_str(), bad ? "FAILED" : "all passed"); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad ? 1 : 0);
}
