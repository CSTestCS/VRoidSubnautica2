// Thin, checked access to Unreal's reflection system through functions exported by UE4SS.dll.
// Every call goes through ProcessEvent (the same path Blueprints use) and every parameter block is
// size-checked against the running game first, so a game update that changes a function makes the
// mod stop with a log line instead of corrupting memory.
#pragma once
#include "../core/math3.h"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
namespace ue {
struct Object; struct Function; struct Class;
struct Error : std::runtime_error { using runtime_error::runtime_error; };
struct Name { uint32_t a = 0, b = 0; bool operator==(const Name& o) const { return a == o.a && b == o.b; } };
template <class T> struct Array { T* data = nullptr; int32_t num = 0, max = 0; Array() = default; Array(const std::vector<T>& v) : data(const_cast<T*>(v.data())), num((int)v.size()), max((int)v.size()) {} };
struct alignas(16) Transform { double q[4] = {0, 0, 0, 1}, t[4] = {}, s[4] = {1, 1, 1, 0}; Xform x() const { return {{q[0], q[1], q[2], q[3]}, {t[0], t[1], t[2]}, {s[0], s[1], s[2]}}; } };
static_assert(sizeof(Transform) == 96 && sizeof(V3) == 24);

bool init(std::string& why);                                   // resolves the UE4SS exports
Object* find(const wchar_t* path);                             // by full path, null if absent
Object* findFirst(const wchar_t* cls);
bool has(Object* o, const wchar_t* fn);
void callRaw(Object* o, const wchar_t* fn, void* p, size_t size);
template <class P> P call(Object* o, const wchar_t* fn, P p = {}) { callRaw(o, fn, &p, sizeof(P)); return p; }
void call0(Object* o, const wchar_t* fn);
void* prop(Object* o, const wchar_t* name);                    // pointer to a property's value, null if absent
Object* objProp(Object* o, const wchar_t* name);
void root(Object* o, bool on);
Name name(const std::wstring& s);
std::string str(Name n);
Object* load(const std::wstring& path);                        // synchronous asset load, null if missing
struct Handle {                                                // notices when an object was destroyed and its memory reused
    Object* o = nullptr; int index = 0; Name n;
    Handle() = default; explicit Handle(Object* p); bool same(Object* p) const;
};
inline Object* cdo(const wchar_t* path) { Object* o = find(path); if (!o) throw Error("a required engine library is missing from this game version"); return o; }
void setBool(Object* o, const wchar_t* fn, bool v);
void setBool2(Object* o, const wchar_t* fn, bool a, bool b);
}
