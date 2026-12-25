// Runs once per frame on the game thread: finds the player's character, hides its meshes and draws the avatar in their place.
#include "app.h"
#include "ue.h"
#include <chrono>
#include <windows.h>
using ue::Object;
namespace {
const wchar_t* const kParts[] = {L"Body", L"Hands", L"Feet", L"Head", L"Neck", L"Hair", L"Mesh"};
struct Tex { Object *color[SHEER_STEPS] = {}, *normal = nullptr, *orm = nullptr; int steps = 0; std::string fabric; };
struct Upload { Baked b; Tex t; size_t next = 0; };
struct Mat { Object* mid = nullptr; bool lit = true; WetLook last{-1, -1, -1, -1, -1}; int step = -1; };
struct Session {
    ue::Handle pawn; std::vector<Object*> parts; Object *src = nullptr, *pmc = nullptr; std::vector<SourceBone> bones; std::vector<ue::Name> names;
    Avatar av; std::shared_ptr<const LoadedAvatar> from; std::vector<Mat> mats; std::vector<SkinnedSection> skin; std::vector<Xform> pose;
    bool hidden = false, visible = true, head = false, bound = false; int fpType = -1; double carry = 0, scale = 0;
};
struct Tangent { V3 x; bool flip; char pad[7]; }; static_assert(sizeof(Tangent) == 32);
struct UV { double u, v; };
Session S; std::shared_ptr<const LoadedAvatar> texOwner; std::vector<Tex> tex; std::deque<Upload> uploads;
Object *gameInstance = nullptr; bool ready = false, dead = false, guard = false; int failures = 0, ticks = 0, good = 0; double msSum = 0; int msN = 0;
std::map<std::wstring, Object*> materials; double lastT = 0;

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::wstring guardFile() { return app.dir + L"\\starting.tmp"; }
void clearGuard() { if (guard) { DeleteFileW(guardFile().c_str()); guard = false; } }
uint8_t u8(Object* o, const wchar_t* fn, uint8_t def = 0) { if (!o || !ue::has(o, fn)) return def; struct { uint8_t v; } p{def}; return ue::call(o, fn, p).v; }

const ue::Name& pn(const wchar_t* n) { static std::map<std::wstring, ue::Name> c; auto i = c.find(n); if (i == c.end()) i = c.emplace(n, ue::name(n)).first; return i->second; }
void setTex(Object* m, const wchar_t* n, Object* t) { if (!t) return; struct { ue::Name n; Object* t; } p{pn(n), t}; ue::callRaw(m, L"SetTextureParameterValue", &p, sizeof p); }
void setNum(Object* m, const wchar_t* n, double v) { struct { ue::Name n; float v; } p{pn(n), (float)v}; ue::callRaw(m, L"SetScalarParameterValue", &p, sizeof p); }
void setCol(Object* m, const wchar_t* n, double r, double g, double b, double a = 1) { struct { ue::Name n; float c[4]; } p{pn(n), {(float)r, (float)g, (float)b, (float)a}}; ue::callRaw(m, L"SetVectorParameterValue", &p, sizeof p); }
Object* getTex(Object* m, const wchar_t* n) { struct { ue::Name n; Object* t; } p{pn(n), nullptr}; return ue::call(m, L"K2_GetTextureParameterValue", p).t; }

Object* importTexture(const std::vector<uint8_t>& png) {
    struct { Object* ctx; ue::Array<uint8_t> b; Object* r; } p{gameInstance, png, nullptr};
    Object* t = ue::call(ue::cdo(L"/Script/Engine.Default__KismetRenderingLibrary"), L"ImportBufferAsTexture2D", p).r;
    if (t) ue::root(t, true); else logf("the game refused a texture"); return t;
}
void release(Tex& t) { for (auto*& c : t.color) { ue::root(c, false); c = nullptr; } ue::root(t.normal, false); ue::root(t.orm, false); t = {}; }

Object* material(const std::wstring& path) {
    auto i = materials.find(path); if (i != materials.end()) return i->second; auto dot = path.rfind(L'/');
    Object* m = ue::load(path + L"." + path.substr(dot + 1)); if (m) ue::root(m, true); logf("material %s: %s", utf8(path).c_str(), m ? "found" : "missing"); return materials[path] = m;
}
Object* makeMid(int slot, Object* parent) { struct { int i; Object* src; ue::Name n; Object* r; } p{slot, parent, {}, nullptr}; return ue::call(S.pmc, L"CreateDynamicMaterialInstance", p).r; }

void applyMaterial(int s) {
    auto& M = S.av.m.materials[S.av.m.sections[s].material]; const Fabric& f = *S.av.fab[s]; Tex& t = tex[s]; Mat& m = S.mats[s]; m = {};
    std::wstring kind = M.alpha ? L"Mask" : L"Opaque";
    for (const wchar_t* fam : {f.sheen > .04 ? L"Sheen" : L"Default", L"Default"}) if (Object* p = material(L"/InterchangeAssets/gltf/MaterialInstances/MI_" + std::wstring(fam) + L"_" + kind + L"_DS")) {
        m.mid = makeMid(s, p); if (m.mid && getTex(m.mid, L"BaseColorTexture")) break;
        logf("material %ls has no BaseColorTexture input", fam); m.mid = nullptr;
    }
    if (m.mid) {
        setTex(m.mid, L"NormalTexture", t.normal); setTex(m.mid, L"MetallicRoughnessTexture", t.orm); setTex(m.mid, L"OcclusionTexture", t.orm);
        setNum(m.mid, L"MetallicFactor", f.metallic); setNum(m.mid, L"OcclusionStrength", 1); setNum(m.mid, L"SheenRoughnessFactor", .45); if (M.alpha) setNum(m.mid, L"AlphaCutoff", M.alpha == 1 ? M.cutoff : .5);
    } else {  // always present in Unreal games: unlit, but the avatar still shows and still darkens when wet
        m.lit = false; Object* p = material(L"/Engine/EngineMaterials/Widget3DPassThrough_" + std::wstring(M.alpha ? L"Masked" : L"Opaque")); if (!p) p = material(L"/Engine/EngineMaterials/Widget3DPassThrough"); if (p) m.mid = makeMid(s, p);
        if (!m.mid) throw ue::Error("no usable material in this version of the game");
        setNum(m.mid, L"OpacityFromTexture", 1);
    }
}
void updateMaterials(bool sheer) {
    for (size_t s = 0; s < S.mats.size(); s++) {
        Mat& m = S.mats[s]; Tex& t = tex[s]; const Fabric& f = *S.av.fab[s]; auto& c = S.av.m.materials[S.av.m.sections[s].material].color; WetLook l = wetLook(f, S.av.wetness()[s], sheer);
        auto diff = [](double a, double b) { return std::fabs(a - b) > .004; };
        if (diff(l.tint, m.last.tint)) { m.last.tint = l.tint; setCol(m.mid, m.lit ? L"BaseColorFactor" : L"TintColorAndOpacity", c[0] * l.tint, c[1] * l.tint, c[2] * l.tint, 1); }
        if (m.lit) {
            if (diff(l.rough, m.last.rough)) { m.last.rough = l.rough; setNum(m.mid, L"RoughnessFactor", l.rough); }
            if (diff(l.sheen, m.last.sheen)) { m.last.sheen = l.sheen; double k = l.sheen * .5; setCol(m.mid, L"SheenColorFactor", k, k, k); }
            if (diff(l.normal, m.last.normal)) { m.last.normal = l.normal; setNum(m.mid, L"NormalScale", l.normal); }
        }
        double want = t.steps > 1 && f.sheerWet > 0 ? l.sheer / f.sheerWet * (t.steps - 1) : 0; int step = m.step; if (step < 0 || std::fabs(want - step) > .65) step = std::clamp((int)std::lround(want), 0, std::max(0, t.steps - 1));  // dead band stops flicker between steps
        if (step != m.step) { m.step = step; setTex(m.mid, m.lit ? L"BaseColorTexture" : L"SlateUI", t.color[step]); }
    }
}
void showOriginal(bool on) {
    for (auto* c : S.parts) for (auto fn : {L"SetRenderInMainPass", L"SetRenderInDepthPass", L"SetCastShadow", L"SetVisibleInRayTracing"}) if (ue::has(c, fn)) ue::setBool(c, fn, on);
    S.hidden = !on;
}
void showAvatar(bool on) { if (S.pmc && S.visible != on) { ue::setBool2(S.pmc, L"SetVisibility", on, false); S.visible = on; } }
void teardown() { if (S.hidden) showOriginal(true); showAvatar(false); S.bound = false; S.from = nullptr; }

bool readSkeleton(Object* comp, std::vector<SourceBone>& out, std::vector<ue::Name>& names) {
    struct { Object* r; } a{}; if (!comp || !ue::has(comp, L"GetSkeletalMeshAsset") || !ue::call(comp, L"GetSkeletalMeshAsset", a).r) return false;
    struct { int n; } c{}; int n = ue::call(comp, L"GetNumBones", c).n; if (n < 10 || n > 4000) return false; std::map<std::pair<uint32_t, uint32_t>, int> at; out.clear(); names.clear();
    for (int i = 0; i < n; i++) {
        struct { int i; ue::Name r; } b{i, {}}; ue::Name nm = ue::call(comp, L"GetBoneName", b).r; struct { ue::Name n, r; } p{nm, {}}; ue::Name pa = ue::call(comp, L"GetParentBone", p).r;
        struct { int i; ue::Transform r; } x{i, {}}; Xform l = ue::call(comp, L"GetRefPoseTransform", x).r.x(); auto it = at.find({pa.a, pa.b}); int parent = it == at.end() ? -1 : it->second;
        if (parent >= 0) { Xform& P = out[parent].ref; l = {qnorm(P.q * l.q), P.apply(l.p), {P.s.x * l.s.x, P.s.y * l.s.y, P.s.z * l.s.z}}; }
        at[{nm.a, nm.b}] = i; out.push_back({ue::str(nm), parent, l}); names.push_back(nm);
    }
    return true;
}
double characterHeight() {
    auto map = Avatar::mapSource(S.bones); double head = S.bones[map["head"]].ref.p.z, top = 0; Object* h = ue::objProp(S.pawn.o, L"Head"); struct { Object* r; } a{};
    if (h) if (Object* m = ue::call(h, L"GetSkeletalMeshAsset", a).r; m && ue::has(m, L"GetImportedBounds")) { struct { V3 o, e; double r; } b{}; b = ue::call(m, L"GetImportedBounds", b); top = b.o.z + b.e.z; }
    double r = top > head ? std::clamp(top, head + 14, head + 26) : head + 19; logf("character height %.1f cm (head joint %.1f, head mesh top %.1f)", r, head, top); return r;
}
void newPawn(Object* pawn) {
    S = {}; S.pawn = ue::Handle(pawn); size_t best = 0; const wchar_t* chosen = L"";
    for (auto p : kParts) if (Object* c = ue::objProp(pawn, p)) {
        S.parts.push_back(c); std::vector<SourceBone> b; std::vector<ue::Name> n; if (!readSkeleton(c, b, n)) continue;
        size_t k = Avatar::mapSource(b).size(); if (k > best) { best = k; S.src = c; S.bones = b; S.names = n; chosen = p; }
    }
    logf("player character found: %zu mesh parts, using the %ls skeleton (%zu bones, %zu recognised)", S.parts.size(), chosen, S.bones.size(), best);
}
void createComponent() {
    Object* cls = ue::find(L"/Script/ProceduralMeshComponent.ProceduralMeshComponent"); if (!cls) throw ue::Error("this version of the game has no ProceduralMeshComponent");
    struct { Object* c; uint8_t manual; ue::Transform t; uint8_t deferred; Object* r; } p{cls, 1, {}, 0, nullptr}; static_assert(sizeof p == 128); S.pmc = ue::call(S.pawn.o, L"AddComponentByClass", p).r; if (!S.pmc) throw ue::Error("could not add the avatar to the character");
    struct { Object* parent; ue::Name sock; uint8_t l, r, s, weld, ret; } q{S.src, {}, 2, 2, 2, 0, 0}; ue::callRaw(S.pmc, L"K2_AttachToComponent", &q, sizeof q);
    ue::setBool(S.pmc, L"SetCollisionEnabled", false); ue::setBool(S.pmc, L"SetVisibleInRayTracing", false);  // rebuilding ray tracing data every frame is too slow
}
void sendMesh(bool create) {
    static std::vector<Tangent> tan; static std::vector<UV> uv;
    for (size_t s = 0; s < S.skin.size(); s++) {
        auto& k = S.skin[s]; auto& sec = S.av.m.sections[s]; tan.resize(k.pos.size()); for (size_t i = 0; i < tan.size(); i++) { tan[i].x = k.tan[i]; tan[i].flip = dot(cross(k.nrm[i], k.tan[i]), k.bitan[i]) < 0; }
        if (create) {
            uv.resize(k.pos.size()); for (size_t i = 0; i < uv.size(); i++) uv[i] = {sec.verts[i].u, sec.verts[i].v};
            struct { int i; ue::Array<V3> p; ue::Array<int> t; ue::Array<V3> n; ue::Array<UV> uv; ue::Array<uint32_t> c; ue::Array<Tangent> tan; uint8_t col; } a{(int)s, k.pos, sec.tris, k.nrm, uv, {}, tan, 0}; static_assert(sizeof a == 112); ue::callRaw(S.pmc, L"CreateMeshSection", &a, sizeof a);
        } else { struct { int i; ue::Array<V3> p, n; ue::Array<UV> uv; ue::Array<uint32_t> c; ue::Array<Tangent> tan; } a{(int)s, k.pos, k.nrm, {}, {}, tan}; static_assert(sizeof a == 88); ue::callRaw(S.pmc, L"UpdateMeshSection", &a, sizeof a); }
    }
}
Water readWater() {
    Water w; auto in = [&](const wchar_t* t) { Object* c = ue::objProp(S.pawn.o, t); return c && u8(c, L"IsInWater"); }; bool body = in(L"VolumeTracker"), head = in(L"VolumeTrackerHead"), feet = in(L"VolumeTrackerFeet"); w.inWater = body || head || feet; if (!w.inWater) return w;
    struct { ue::Transform r; } t{}; V3 at = ue::call(S.src, L"K2_GetComponentToWorld", t).r.x().p; struct { V3 r; } l{}; Object* c = ue::objProp(S.pawn.o, body ? L"VolumeTracker" : head ? L"VolumeTrackerHead" : L"VolumeTrackerFeet"); bool ok = c && ue::has(c, L"GetWaterLine"); if (ok) l = ue::call(c, L"GetWaterLine", l);
    // The reported water line is only trusted where it agrees with which trackers are under water.
    double h = l.r.z - at.z; if (head) w.surfaceZ = ok && h > 60 ? l.r.z : 1e18; else w.surfaceZ = ok && h > 0 && h < 200 ? l.r.z : at.z + (body ? 100 : 30); return w;
}
void takeBaked(const std::shared_ptr<const LoadedAvatar>& want) {
    if (texOwner != want) { if (S.pmc) teardown(); for (auto& t : tex) release(t); for (auto& u : uploads) release(u.t); uploads.clear(); tex.assign(want ? want->sec.size() : 0, {}); texOwner = want; }
    { std::lock_guard l(app.mu); while (!app.baked.empty()) { if (app.baked.front().av == want) uploads.push_back({std::move(app.baked.front()), {}, 0}); app.baked.pop_front(); } }
    if (uploads.empty()) return;
    Upload& u = uploads.front(); size_t n = u.b.color.size();  // one image per frame keeps the game smooth
    if (u.next < n) u.t.color[u.next] = importTexture(u.b.color[u.next]); else if (u.next == n) u.t.normal = importTexture(u.b.normal); else u.t.orm = importTexture(u.b.orm);
    if (++u.next < n + 2) return;
    int s = u.b.section; Tex old = tex[s]; u.t.steps = (int)n; u.t.fabric = u.b.fabric; tex[s] = u.t; uploads.pop_front();
    if (S.bound) { std::vector<std::string> ids; for (auto& t : tex) ids.push_back(t.fabric); S.av.setFabrics(ids); applyMaterial(s); }
    release(old);
}
void tick() {
    double t = now(), dt = std::min(t - lastT, .25); lastT = t; ticks++;
    Config cfg; std::shared_ptr<const LoadedAvatar> owner, want; { std::lock_guard l(app.mu); cfg = app.cfg; owner = app.loaded; } if (cfg.enabled) want = owner;  // textures stay loaded while switched off
    if (!gameInstance) { if (ticks % 30 != 1) return; gameInstance = ue::findFirst(L"GameInstance"); if (!gameInstance) return; }
    struct { Object* c; int i; Object* r; } pc{gameInstance, 0, nullptr}; Object* gs = ue::cdo(L"/Script/Engine.Default__GameplayStatics"); Object* ctl = ue::call(gs, L"GetPlayerController", pc).r;
    struct { Object* r; } ch{}; Object* pawn = ctl && ue::has(ctl, L"GetSN2PlayerCharacter") ? ue::call(ctl, L"GetSN2PlayerCharacter", ch).r : nullptr;
    if (!pawn) { if (S.pawn.o) logf("player character left"); S = {}; app.setStatus(want ? "Avatar ready. It appears when you load into the world." : "Waiting for you to load into the world."); return; }
    if (!S.pawn.same(pawn)) newPawn(pawn);
    if (!S.src) { if (ticks % 60 == 0) { newPawn(pawn); } app.setStatus("Waiting for the character to finish loading."); return; }
    if (!want && S.bound) teardown();
    takeBaked(owner);
    if (!want) { app.setStatus(cfg.enabled ? "Showing the normal character. Choose an avatar to replace it." : "Avatar switched off."); clearGuard(); return; }
    bool all = !tex.empty(); size_t have = 0; for (auto& x : tex) { if (!x.steps) all = false; else have++; } if (!all) { app.setStatus("Preparing materials: " + std::to_string(have) + " of " + std::to_string(tex.size())); return; }

    if (!S.bound || S.scale != cfg.heightScale) {
        if (!guard) { writeFile(guardFile(), "If this file is still here at startup, the last session ended while the avatar was being created.\n"); guard = true; good = 0; }
        S.av = {}; S.av.m = want->model; std::string why; if (!S.av.bind(S.bones, characterHeight() * cfg.heightScale, why)) { for (auto& b : S.bones) logf("  bone: %s", b.name.c_str()); throw ue::Error(why); }
        std::vector<std::string> ids; for (auto& x : tex) ids.push_back(x.fabric); S.av.setFabrics(ids); S.scale = cfg.heightScale; S.pose.assign(S.bones.size(), {}); S.carry = 1; S.from = want;
        if (!S.pmc) createComponent(); else ue::call0(S.pmc, L"ClearAllMeshSections");
        S.bound = false;
    }
    bool create = !S.bound; S.carry += dt; if (!create && cfg.rate && S.carry < 1.0 / cfg.rate - .003) return; double step = std::min(S.carry, .1); S.carry = 0; double t0 = now();
    struct { Object* c; uint8_t r; } pa{gameInstance, 0}; if (ue::call(gs, L"IsGamePaused", pa).r) step = 0;
    S.av.physicsAmount = cfg.physics; S.av.matchHands = cfg.matchHands; S.av.blinkOn = cfg.blink; S.av.dryRate = cfg.drying;
    for (int b : S.av.sourceBones()) { struct { ue::Name n; uint8_t space; ue::Transform r; } p{S.names[b], 2, {}}; static_assert(sizeof p == 112); S.pose[b] = ue::call(S.src, L"GetSocketTransform", p).r.x(); }
    struct { ue::Transform r; } w{}; Xform world = ue::call(S.src, L"K2_GetComponentToWorld", w).r.x();
    S.av.update(S.pose, world, readWater(), step); S.head = u8(pawn, L"GetCurrentPlayerPerspective", 1) == 0; S.av.skin(S.skin, S.head); sendMesh(create);
    if (create) { S.mats.assign(S.skin.size(), {}); for (size_t s = 0; s < S.skin.size(); s++) applyMaterial((int)s); S.bound = true; logf("avatar created: %zu parts", S.skin.size()); }
    updateMaterials(cfg.sheer);
    if (!S.hidden || ticks % 60 == 0) showOriginal(false);     // the game may turn parts back on when equipment changes
    bool vis = false; for (auto p : {L"Body", L"Hands"}) vis |= u8(ue::objProp(pawn, p), L"IsVisible", 1) != 0; showAvatar(vis);
    if (auto* f = static_cast<uint8_t*>(ue::prop(ue::objProp(pawn, L"Hands"), L"FirstPersonPrimitiveType")); f && *f != S.fpType && *f < 3 && ue::has(S.pmc, L"SetFirstPersonPrimitiveType")) { S.fpType = *f; struct { uint8_t v; } p{*f}; ue::callRaw(S.pmc, L"SetFirstPersonPrimitiveType", &p, 1); }
    msSum += now() - t0; if (++msN == 600) { logf("average cost %.2f ms per update", msSum / msN * 1000); }
    if (++good == 300) { clearGuard(); failures = 0; }
    if (ticks % 30 == 0) { double a = 0; for (double x : S.av.wetness()) a = std::max(a, x); char b[96]; snprintf(b, sizeof b, "Avatar active.  Wetness %d%%", (int)std::lround(a * 100)); app.setStatus(b); }
}
void pollKey() {
    static bool down = false; bool d = (GetAsyncKeyState(VK_F8) & 0x8000) != 0; if (d && !down) { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); if (pid == GetCurrentProcessId()) openUi(); } down = d;
}
}
void gameTick() {
    static bool started = false;
    if (!started) {
        started = true; { std::lock_guard l(app.mu); loadConfig(); } logf("VRoid Avatar for Subnautica 2, version 1.0.0");
        if (GetFileAttributesW(guardFile().c_str()) != INVALID_FILE_ATTRIBUTES) { DeleteFileW(guardFile().c_str()); app.safeMode = true; std::lock_guard l(app.mu); app.cfg.enabled = false; logf("the last session ended while the avatar was being created, starting switched off"); }
        startWorker(); startUi(); std::string why; ready = ue::init(why); if (!ready) { dead = true; logf("cannot run: %s", why.c_str()); app.setStatus("Cannot run: " + why); }
    }
    pollKey(); if (dead) return;
    try { tick(); } catch (std::exception& e) {
        logf("problem: %s", e.what()); app.setStatus(std::string("Problem: ") + e.what());
        try { if (S.pawn.o) teardown(); } catch (std::exception& x) { logf("while restoring: %s", x.what()); }
        clearGuard(); if (++failures >= 3) { dead = true; logf("stopped after repeated problems; the normal character is shown"); app.setStatus(std::string("Stopped: ") + e.what() + ". See VRoidAvatar.log."); }
    }
}
