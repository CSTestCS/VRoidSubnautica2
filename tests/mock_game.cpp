// A stand-in for the game + UE4SS.dll. Exports the same C++ symbols the mod uses, backed by a tiny object
// system whose parameter layouts come from the real game's reflection dump. Lets the shipped DLL and
// main.lua run unmodified without the game.
#include "render.h"
#include <windows.h>
#include <set>
#include <array>
struct Name { uint32_t a = 0, b = 0; };
#define EXPORT extern "C" __declspec(dllexport)
// Unreal's object header must sit at fixed offsets, so objects are allocated as header + side table.
using Soft = uint32_t[3]; struct Head { void* vt; uint32_t flags; int index; void* cls; Name name; uint64_t outer; }; static_assert(offsetof(Head, cls) == 0x10);
struct Info { std::string type; std::map<std::string, void*> props; bool rooted = false; std::map<std::string, Head*> tex; std::map<std::string, float> num; std::map<std::string, std::array<float, 4>> col; Bitmap bmp; std::string path; std::map<int, Head*> mats; std::map<std::string, int> flag; };
static std::map<Head*, Info> objs; static std::vector<std::string> names{"None"}; static std::map<std::string, void*> classes; static int nextIndex = 1;
static uint32_t nameId(const std::string& s) { for (size_t i = 0; i < names.size(); i++) if (names[i] == s) return (uint32_t)i; names.push_back(s); return (uint32_t)names.size() - 1; }
static Head* obj(const std::string& type) { auto* h = (Head*)calloc(1, 0x400); h->index = nextIndex++; auto& c = classes[type]; if (!c) c = malloc(16); h->cls = c; h->name = {nameId(type + "_" + std::to_string(h->index)), 0}; objs[h].type = type; return h; }
// ---- world
static const std::map<std::string, std::string> kParent = {{"SN2PlayerCharacter", "SN2BaseCharacter"}, {"SN2BaseCharacter", "Actor"}, {"SkeletalMeshComponent", "SkinnedMeshComponent"}, {"SkinnedMeshComponent", "PrimitiveComponent"}, {"ProceduralMeshComponent", "PrimitiveComponent"}, {"PrimitiveComponent", "SceneComponent"}};
#include "game_functions.inc"
struct Fn { std::string cls, name; uint16_t size; std::map<std::string, int> at; }; static std::vector<Fn*> fns;
struct Section { std::vector<V3> p, n, tx; std::vector<char> flip; std::vector<int> t; std::vector<double> uv; };
static std::map<int, Section> mesh; static std::vector<std::string> problems; static std::map<std::string, long> calls;
static Rig rig; static std::vector<Xform> pose; static Xform world; static Head *gi, *ctl, *pawn, *pmc, *skel, *lib; static bool paused, bodyWater, headWater, feetWater, thirdPerson = true, bodyVisible = true, glitf = true; static double waterZ = 0; static int allocs = 0;
static void fail(const std::string& s) { if (problems.size() < 30) problems.push_back(s); }
static void init() {
    if (lib) return; for (auto& r : kReal) { auto* f = new Fn{r.cls, r.fn, (uint16_t)r.size, {}}; std::string p = r.params, k; size_t i = 0; while (i < p.size()) { size_t e = p.find('=', i), s = p.find(' ', e); if (s == std::string::npos) s = p.size(); f->at[p.substr(i, e - i)] = std::stoi(p.substr(e + 1, s - e - 1)); i = s + 1; } fns.push_back(f); }
    lib = obj("GameplayStatics"); pose = rig.pose({}); skel = obj("SkeletalMesh"); world.p = {100, 200, 300};
}
static void spawn() { pawn = obj("SN2PlayerCharacter"); pmc = nullptr; mesh.clear(); for (auto p : {"Mesh", "Body", "Hands", "Feet", "Head", "Neck", "Hair"}) { auto* c = obj("SkeletalMeshComponent"); objs[pawn].props[p] = c; } for (auto p : {"VolumeTracker", "VolumeTrackerHead", "VolumeTrackerFeet"}) objs[pawn].props[p] = obj("VolumeTrackerComponent"); }
static std::string ws(const wchar_t* w) { std::string s; for (; *w; w++) s += (char)*w; return s; }
static Fn* getFn(Head* o, const wchar_t* w) { std::string n = ws(w), c = objs.at(o).type; if (c == "MaterialInstance") return nullptr; if (c.rfind("Kismet", 0) == 0) {} for (;;) { for (auto* f : fns) if (f->cls == c && f->name == n) return f; auto p = kParent.find(c); if (p == kParent.end()) return nullptr; c = p->second; } }
template <class T> struct Arr { T* d; int n, m; std::vector<T> v() const { return {d, d + n}; } };
struct Tr { double q[4], t[4], s[4]; }; static Tr tr(const Xform& x) { return {{x.q.x, x.q.y, x.q.z, x.q.w}, {x.p.x, x.p.y, x.p.z, 0}, {x.s.x, x.s.y, x.s.z, 0}}; } struct Tan { V3 x; bool f; char pad[7]; };
static void processEvent(Head* o, Fn* f, uint8_t* P) {
    calls[f->name]++; if (!objs.count(o)) return fail("call on dead object: " + f->name); Info& I = objs[o]; auto at = [&](const char* n) { auto i = f->at.find(n); if (i == f->at.end()) { fail(f->name + " has no param " + n); return P; } return P + i->second; };
#define IN(T, n) (*(T*)at(n))
#define RET(T) (*(T*)at("ReturnValue"))
    const std::string& n = f->name; auto nm = [&](const char* p) { return names.at(IN(Name, p).a); };
    if (n == "GetPlayerController") { if (IN(Head*, "WorldContextObject") != gi) fail("bad world context"); RET(Head*) = ctl; }
    else if (n == "IsGamePaused") RET(bool) = paused; else if (n == "GetSN2PlayerCharacter") RET(Head*) = pawn; else if (n == "GetCurrentPlayerPerspective") RET(uint8_t) = thirdPerson;
    else if (n == "GetSkeletalMeshAsset") RET(Head*) = skel; else if (n == "GetNumBones") RET(int) = (int)rig.b.size(); else if (n == "GetBoneName") RET(Name) = {nameId(rig.b.at(IN(int, "BoneIndex")).name), 0};
    else if (n == "GetParentBone") { int p = rig.b[rig.id.at(nm("BoneName"))].parent; RET(Name) = {p < 0 ? 0 : nameId(rig.b[p].name), 0}; }
    else if (n == "GetRefPoseTransform") { auto& b = rig.b.at(IN(int, "BoneIndex")); Xform x = b.ref; if (b.parent >= 0) { auto& p = rig.b[b.parent].ref; x = {p.q.inv() * b.ref.q, p.unapply(b.ref.p)}; } RET(Tr) = tr(x); }
    else if (n == "GetSocketTransform") { if (IN(uint8_t, "TransformSpace") != 2) fail("wrong space"); RET(Tr) = tr(pose[rig.id.at(nm("InSocketName"))]); } else if (n == "K2_GetComponentToWorld") RET(Tr) = tr(world);
    else if (n == "IsVisible") RET(bool) = bodyVisible; else if (n == "SetVisibility") I.flag["visible"] = IN(bool, "bNewVisibility"); else if (n == "K2_AttachToComponent") { I.flag["attached"] = 1; if (IN(uint8_t, "ScaleRule") != 2 || IN(uint8_t, "bWeldSimulatedBodies")) fail("attach rules"); }
    else if (n == "GetImportedBounds") { struct { V3 o, e; double r; } b{{0, 0, 168}, {8, 10, 11.5}, 20}; memcpy(at("ReturnValue"), &b, 56); }
    else if (n == "AddComponentByClass") { if (pmc) fail("second component on one character"); pmc = obj("ProceduralMeshComponent"); objs[pmc].flag["visible"] = 1; auto t = IN(Tr, "RelativeTransform"); if (t.q[3] != 1 || t.s[0] != 1) fail("transform not identity"); RET(Head*) = pmc; }
    else if (n.rfind("SetRenderIn", 0) == 0 || n == "SetCastShadow" || n == "SetVisibleInRayTracing" || n == "SetCollisionEnabled" || n == "SetFirstPersonPrimitiveType") I.flag[n] = P[0];
    else if (n == "CreateDynamicMaterialInstance") { auto* m = obj("MaterialInstanceDynamic"); auto* s = IN(Head*, "SourceMaterial"); objs[m].path = objs.at(s).path; objs[m].tex = objs[s].tex; objs[o].mats[IN(int, "ElementIndex")] = m; RET(Head*) = m; }
    else if (n == "CreateMeshSection" || n == "UpdateMeshSection") {
        bool c = n[0] == 'C'; int i = IN(int, "SectionIndex"); Section& s = mesh[i]; auto p = IN(Arr<V3>, "Vertices").v(); if (!c && p.size() != s.p.size()) fail("vertex count changed"); s.p = p; s.n = IN(Arr<V3>, "Normals").v(); s.tx.clear(); s.flip.clear(); for (auto& t : IN(Arr<Tan>, "Tangents").v()) { s.tx.push_back(t.x); s.flip.push_back(t.f); }
        if (c) { s.t = IN(Arr<int>, "Triangles").v(); auto u = IN(Arr<double>, "UV0"); s.uv.assign(u.d, u.d + u.n * 2); for (int t : s.t) if (t < 0 || t >= (int)p.size()) fail("bad index"); if (IN(bool, "bCreateCollision")) fail("collision on"); }
        if (s.n.size() != p.size() || s.tx.size() != p.size() || s.uv.size() != p.size() * 2) fail("array sizes"); for (auto& v : p) if (!(std::fabs(v.x) < 1000 && std::fabs(v.y) < 1000 && std::fabs(v.z) < 1000)) { fail("vertex out of range"); break; } }
    else if (n == "ClearAllMeshSections") mesh.clear();
    else if (n == "IsInWater") { auto& pr = objs[pawn].props; RET(bool) = o == pr["VolumeTrackerHead"] ? headWater : o == pr["VolumeTrackerFeet"] ? feetWater : bodyWater; } else if (n == "GetWaterLine") RET(V3) = {0, 0, waterZ};
    else if (n == "ImportBufferAsTexture2D") { auto b = IN(Arr<uint8_t>, "Buffer").v(); auto* t = obj("Texture2D"); if (!decodeImage(b, 8192, objs[t].bmp)) fail("texture did not decode"); RET(Head*) = t; }
    else if (n == "Conv_StringToName") { auto a = IN(Arr<wchar_t>, "InString"); if (a.d[a.n - 1]) fail("string not terminated"); RET(Name) = {nameId(ws(a.d)), 0}; }
    else if (n == "Conv_NameToString") { std::string s = nm("InName"); auto* w = (wchar_t*)malloc((s.size() + 1) * 2); allocs++; for (size_t i = 0; i <= s.size(); i++) w[i] = s.c_str()[i]; RET(Arr<wchar_t>) = {w, (int)s.size() + 1, (int)s.size() + 1}; }
    else if (n == "MakeSoftObjectPath") { memset(at("ReturnValue"), 0, 32); RET(uint32_t) = nameId(ws(IN(Arr<wchar_t>, "PathString").d)); } else if (n == "Conv_SoftObjPathToSoftObjRef") { memset(at("ReturnValue"), 0, 40); RET(Soft)[2] = IN(uint32_t, "SoftObjectPath"); }
    else if (n == "LoadAsset_Blocking") { std::string p = names.at(IN(Soft, "Asset")[2]); Head* m = nullptr; bool g = p.find("/InterchangeAssets/gltf/MaterialInstances/MI_") == 0; if ((g && glitf) || p.find("Widget3DPassThrough_") != std::string::npos) { m = obj("MaterialInstance"); objs[m].path = p; auto* d = obj("Texture2D"); if (g) for (auto t : {"BaseColorTexture", "NormalTexture", "MetallicRoughnessTexture", "OcclusionTexture"}) objs[m].tex[t] = d; } RET(Head*) = m; }
    else if (n == "SetTextureParameterValue") { auto* t = IN(Head*, "Value"); if (!objs.count(t)) fail("dead texture"); else I.tex[nm("ParameterName")] = t; } else if (n == "SetScalarParameterValue") I.num[nm("ParameterName")] = IN(float, "Value"); else if (n == "SetVectorParameterValue") memcpy(I.col[nm("ParameterName")].data(), at("Value"), 16);
    else if (n == "K2_GetTextureParameterValue") { auto i = I.tex.find(nm("ParameterName")); RET(Head*) = i == I.tex.end() ? nullptr : i->second; } else fail("unhandled " + n);
}
static Head* findPath(void*, const wchar_t* w, bool, bool) { std::string p = ws(w); if (p == "/Script/ProceduralMeshComponent.ProceduralMeshComponent") return skel; static std::map<std::string, Head*> c; auto i = p.find("Default__"); if (i == std::string::npos) return nullptr; auto& o = c[p]; if (!o) o = obj(p.substr(i + 9)); return o; }
static Head* findFirst(const wchar_t*) { return gi; }
static void* getValue(Head* o, const wchar_t* w) { auto& I = objs.at(o); std::string n = ws(w); if (n == "FirstPersonPrimitiveType") { static uint8_t v; v = thirdPerson ? 0 : 1; return &v; } auto i = I.props.find(n); return i == I.props.end() ? nullptr : &i->second; }
static uint16_t& parms(Fn* f) { return f->size; } static void rootOn(Head* o) { if (!objs.count(o)) fail("root dead"); objs[o].rooted = true; } static void rootOff(Head* o) { objs[o].rooted = false; } static void fr(void* p) { allocs--; free(p); } static bool yes() { return true; }
// Exports get their real mangled names from tests/mock.def.
EXPORT void m_pe(Head* o, Fn* f, uint8_t* p) { processEvent(o, f, p); } EXPORT Head* m_find(void* c, const wchar_t* p, bool a, bool b) { init(); return findPath(c, p, a, b); } EXPORT Head* m_first(const wchar_t* c) { return findFirst(c); } EXPORT Fn* m_fn(Head* o, const wchar_t* n) { return getFn(o, n); }
EXPORT void* m_val(Head* o, const wchar_t* n) { return getValue(o, n); } EXPORT uint16_t* m_size(Fn* f) { return &parms(f); } EXPORT void m_root(Head* o) { rootOn(o); } EXPORT void m_unroot(Head* o) { rootOff(o); } EXPORT void m_free(void* p) { fr(p); } EXPORT bool m_avail() { return yes(); }

// ---- controls used by the harness
static double gt = 0; static int gmode = 0;
EXPORT void mock_set(const char* k, double v) {
    init(); std::string s = k; if (s == "world") { if (v) { if (!gi) gi = obj("GameInstance"); ctl = obj("SN2PlayerController"); spawn(); } else { pawn = nullptr; } } else if (s == "boot") gi = obj("GameInstance"); else if (s == "respawn") { for (auto& [n, c] : objs[pawn].props) objs.erase((Head*)c); objs.erase(pmc); objs.erase(pawn); spawn(); }
    else if (s == "mode") gmode = (int)v; else if (s == "water") { bodyWater = v > 60; headWater = v > 150; feetWater = v > 0; waterZ = world.p.z + v; } else if (s == "paused") paused = v; else if (s == "third") thirdPerson = v; else if (s == "gltf") glitf = v; else if (s == "visible") bodyVisible = v; else if (s == "break") { for (auto* f : fns) if (f->name == "UpdateMeshSection") f->size = 200; }
    else if (s == "gc") { std::set<Head*> live; auto mark = [&](auto&& self, Head* h) -> void { if (!h || !objs.count(h) || !live.insert(h).second) return; for (auto& [k, t] : objs[h].tex) self(self, t); for (auto& [k, t] : objs[h].mats) self(self, t); for (auto& [k, t] : objs[h].props) self(self, (Head*)t); }; for (auto& [h, i] : objs) if (i.rooted || (i.type != "Texture2D" && i.type != "MaterialInstanceDynamic" && i.type != "MaterialInstance")) mark(mark, h); std::erase_if(objs, [&](auto& e) { return !live.count(e.first); }); }
}
EXPORT void mock_step(double dt) { gt += dt; init(); if (gmode == 1) { pose = rig.pose(walkPose(gt)); world.p.y += 150 * dt; } else if (gmode == 2) { pose = rig.pose(swimPose(gt)); world.p.y += 250 * dt; } else pose = rig.pose({}); }
EXPORT double mock_get(const char* k) {
    std::string s = k; if (s == "sections") return (double)mesh.size(); if (s == "problems") return (double)problems.size(); if (s == "leaks") return allocs; if (s == "component") return pmc && objs[pmc].flag["attached"]; if (s == "shown") return pmc && objs[pmc].flag["visible"]; if (s == "fp") return pmc ? objs[pmc].flag["SetFirstPersonPrimitiveType"] : -1;
    if (s == "original") { int n = 0; for (auto& [k, c] : objs[pawn].props) if (objs[(Head*)c].type == "SkeletalMeshComponent") { auto& f = objs[(Head*)c].flag; if (!f.count("SetRenderInMainPass") || f["SetRenderInMainPass"]) n++; } return n; } if (s == "textures") { int n = 0; for (auto& [h, i] : objs) n += i.type == "Texture2D" && i.rooted; return n; }
    if (s == "top" || s == "low" || s == "backZ" ) { double hi = -1e9, lo = 1e9; for (auto& [i, m] : mesh) for (auto& p : m.p) { hi = std::max(hi, p.z); lo = std::min(lo, p.z); } return s == "top" ? hi : lo; }
    if (s.rfind("num:", 0) == 0 || s.rfind("col:", 0) == 0) { double t = 0; int n = 0; if (pmc) for (auto& [i, m] : objs[pmc].mats) { auto& I = objs[m]; if (s[0] == 'n' ? I.num.count(s.substr(4)) : I.col.count(s.substr(4))) { t += s[0] == 'n' ? I.num[s.substr(4)] : I.col[s.substr(4)][0]; n++; } } return n ? t / n : -1; }
    if (s.rfind("mat:", 0) == 0) { int n = 0; if (pmc) for (auto& [i, m] : objs[pmc].mats) n += objs[m].path.find(s.substr(4)) != std::string::npos; return n; } if (s.rfind("call:", 0) == 0) return (double)calls[s.substr(5)]; if (s == "hands") return pmc ? 0 : 0; return -1;
}
EXPORT const char* mock_problem(int i) { return problems[i].c_str(); }
EXPORT void mock_shot(const char* path, double yaw, double cm) {  // draws exactly what the mod sent to the engine
    Canvas cv(700, 900, world.apply({0, 0, 90}), yaw, cm); auto unlin = [](Bitmap b) { for (size_t i = 0; i < b.px.size(); i++) if (i % 4 != 3) b.px[i] = (uint8_t)std::lround(std::pow(b.px[i] / 255.0, 2.2) * 255); return b; };
    if (pmc) for (auto& [i, m] : mesh) { Info& I = objs[objs[pmc].mats[i]]; VrmSection s; s.material = 0; s.tris = m.t; s.verts.resize(m.p.size()); SkinnedSection k; k.pos = m.p; k.nrm = m.n; k.tan = m.tx; for (size_t v = 0; v < m.p.size(); v++) { s.verts[v].u = (float)m.uv[v * 2]; s.verts[v].v = (float)m.uv[v * 2 + 1]; k.bitan.push_back(cross(m.n[v], m.tx[v]) * (m.flip[v] ? -1 : 1)); }
        bool lit = I.path.find("gltf") != std::string::npos; auto T = [&](const char* n) { auto j = I.tex.find(n); return j == I.tex.end() || !objs.count(j->second) ? Bitmap{} : objs[j->second].bmp; }; Mat M; M.color = T(lit ? "BaseColorTexture" : "SlateUI"); M.normal = unlin(T("NormalTexture")); M.orm = unlin(T("MetallicRoughnessTexture")); auto& c = I.col[lit ? "BaseColorFactor" : "TintColorAndOpacity"]; for (int e = 0; e < 3; e++) M.tint[e] = c[e]; M.rough = lit ? I.num["RoughnessFactor"] : 1; M.metal = I.num["MetallicFactor"]; M.sheen = I.col["SheenColorFactor"][0] * 2; M.nscale = I.num["NormalScale"]; M.cutoff = I.num.count("AlphaCutoff") ? I.num["AlphaCutoff"] : .5; M.alpha = I.path.find("Mask") != std::string::npos; cv.draw(s, k, M, world); }
    save(cv.b, path);
}
