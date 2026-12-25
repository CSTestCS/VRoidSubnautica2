#include "ue.h"
#include "log.h"
#include <map>
#include <windows.h>
namespace ue {
static void (*pProcessEvent)(Object*, Function*, void*);
static Object* (*pFindPath)(Class*, const wchar_t*, bool, bool);
static Object* (*pFindFirst)(const wchar_t*);
static Function* (*pGetFn)(Object*, const wchar_t*);
static void* (*pGetValue)(Object*, const wchar_t*);
static uint16_t& (*pParmsSize)(Function*);
static void (*pRoot)(Object*); static void (*pUnroot)(Object*); static void (*pFree)(void*);

bool init(std::string& why) {
    HMODULE h = GetModuleHandleW(L"UE4SS.dll"); if (!h) { why = "UE4SS.dll is not loaded"; return false; }
    auto get = [&](auto& f, const char* n) { f = reinterpret_cast<std::decay_t<decltype(f)>>(reinterpret_cast<void*>(GetProcAddress(h, n))); if (!f && why.empty()) why = std::string("this UE4SS version lacks ") + n; };
    get(pProcessEvent, "?ProcessEvent@UObject@Unreal@RC@@QEAAXPEAVUFunction@23@PEAX@Z");
    get(pFindPath, "?StaticFindObjectByPath@FUObjectHashTables@Unreal@RC@@SAPEAVUObject@23@PEAVUClass@23@PEB_W_N2@Z");
    get(pFindFirst, "?FindFirstOf@UObjectGlobals@Unreal@RC@@YAPEAVUObject@23@PEB_W@Z");
    get(pGetFn, "?GetFunctionByNameInChain@UObject@Unreal@RC@@QEAAPEAVUFunction@23@PEB_W@Z");
    get(pGetValue, "?GetValuePtrByPropertyNameInChain@UObject@Unreal@RC@@QEAAPEAXPEB_W@Z");
    get(pParmsSize, "?GetParmsSize@UFunction@Unreal@RC@@QEAAAEAGXZ");
    get(pRoot, "?SetRootSet@UObject@Unreal@RC@@QEAAXXZ"); get(pUnroot, "?ClearRootSet@UObject@Unreal@RC@@QEAAXXZ"); get(pFree, "?Free@FMemory@Unreal@RC@@SAXPEAX@Z");
    if (!why.empty()) return false;
    if (auto ok = reinterpret_cast<bool (*)()>(reinterpret_cast<void*>(GetProcAddress(h, "?IsProcessEventAvailable@UE4SSRuntime@RC@@SA_NXZ"))); ok && !ok()) { why = "UE4SS could not hook this version of the game (ProcessEvent not found)"; return false; }
    return true;
}
Object* find(const wchar_t* path) {
    static std::map<std::wstring, Object*> cache;               // only used for classes and library defaults, which live forever
    if (auto i = cache.find(path); i != cache.end()) return i->second;
    Object* o = pFindPath(nullptr, path, false, true); if (!o) o = pFindPath(nullptr, path, false, false);
    if (o) cache[path] = o;
    return o;
}
Object* findFirst(const wchar_t* c) { return pFindFirst(c); }
static std::string narrow(const wchar_t* s) { std::string r; for (; *s; s++) r += *s < 128 ? (char)*s : '?'; return r; }
static Function* fn(Object* o, const wchar_t* n) {
    static std::map<std::pair<void*, std::wstring>, Function*> cache; if (!o) return nullptr;
    void* cls = *reinterpret_cast<void**>(reinterpret_cast<char*>(o) + 0x10); auto key = std::make_pair(cls, std::wstring(n));
    if (auto i = cache.find(key); i != cache.end()) return i->second;
    return cache[key] = pGetFn(o, n);
}
bool has(Object* o, const wchar_t* n) { return fn(o, n) != nullptr; }
void callRaw(Object* o, const wchar_t* n, void* p, size_t size) {
    if (!o) throw Error("no object to call " + narrow(n) + " on");
    Function* f = fn(o, n); if (!f) throw Error("the game no longer has " + narrow(n));
    size_t want = pParmsSize(f);                                 // C++ pads structs to 8/16 bytes, reflection does not
    if (want > size || size - want >= 16) throw Error("the game changed " + narrow(n) + " (" + std::to_string(want) + " bytes, expected " + std::to_string(size) + ")");
    pProcessEvent(o, f, p);
}
void call0(Object* o, const wchar_t* n) { char none[16] = {}; callRaw(o, n, none, 0); }
void* prop(Object* o, const wchar_t* n) { return o ? pGetValue(o, n) : nullptr; }
Object* objProp(Object* o, const wchar_t* n) { auto p = static_cast<Object**>(prop(o, n)); return p ? *p : nullptr; }
void root(Object* o, bool on) { if (o) (on ? pRoot : pUnroot)(o); }
Name name(const std::wstring& s) {
    struct { Array<wchar_t> s; Name r; } p; std::wstring c = s; p.s.data = c.data(); p.s.num = p.s.max = (int)c.size() + 1;
    return call(cdo(L"/Script/Engine.Default__KismetStringLibrary"), L"Conv_StringToName", p).r;
}
std::string str(Name n) {
    struct { Name n; Array<wchar_t> r; } p; p.n = n; p = call(cdo(L"/Script/Engine.Default__KismetStringLibrary"), L"Conv_NameToString", p);
    std::string s = p.r.data && p.r.num > 0 ? narrow(p.r.data) : ""; if (p.r.data) pFree(p.r.data); return s;
}
Object* load(const std::wstring& path) {
    Object* k = cdo(L"/Script/Engine.Default__KismetSystemLibrary"); std::wstring c = path;
    struct { Array<wchar_t> s; uint64_t r[4]; } a{}; a.s.data = c.data(); a.s.num = a.s.max = (int)c.size() + 1; a = call(k, L"MakeSoftObjectPath", a);
    struct { uint64_t p[4], r[5]; } b{}; for (int i = 0; i < 4; i++) b.p[i] = a.r[i]; b = call(k, L"Conv_SoftObjPathToSoftObjRef", b);
    struct { uint64_t p[5]; Object* r; } d{}; for (int i = 0; i < 5; i++) d.p[i] = b.r[i]; return call(k, L"LoadAsset_Blocking", d).r;
}
static int idx(Object* o) { return *reinterpret_cast<int*>(reinterpret_cast<char*>(o) + 0xC); }
static Name nm(Object* o) { return *reinterpret_cast<Name*>(reinterpret_cast<char*>(o) + 0x18); }
Handle::Handle(Object* p) : o(p) { if (p) { index = idx(p); n = nm(p); } }
bool Handle::same(Object* p) const { return p && p == o && idx(p) == index && nm(p) == n; }
void setBool(Object* o, const wchar_t* f, bool v) { struct { uint8_t b; } p{v}; callRaw(o, f, &p, 1); }
void setBool2(Object* o, const wchar_t* f, bool a, bool b) { struct { uint8_t a, b; } p{a, b}; callRaw(o, f, &p, 2); }
}
