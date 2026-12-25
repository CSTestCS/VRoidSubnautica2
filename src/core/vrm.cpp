#include "vrm.h"
#include "nlohmann/json.hpp"
#include <cstring>
#include <functional>
#include <unordered_map>
#include <unordered_set>
using nlohmann::json;

namespace {
struct M4 { double m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; };  // column major
M4 mul(const M4& a, const M4& b) {
    M4 r;
    for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) { double s = 0; for (int k = 0; k < 4; k++) s += a.m[k * 4 + i] * b.m[c * 4 + k]; r.m[c * 4 + i] = s; }
    return r;
}
V3 point(const M4& a, V3 v) { return {a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z + a.m[12], a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z + a.m[13], a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z + a.m[14]}; }
V3 dir(const M4& a, V3 v) { return point(a, v) - V3{a.m[12], a.m[13], a.m[14]}; }

double num(const json& j, const char* k, double d) { auto i = j.find(k); return i != j.end() && i->is_number() ? i->get<double>() : d; }
int idx(const json& j, const char* k) { auto i = j.find(k); return i != j.end() && i->is_number_integer() ? i->get<int>() : -1; }
std::string str(const json& j, const char* k) { auto i = j.find(k); return i != j.end() && i->is_string() ? i->get<std::string>() : ""; }
const json& arr(const json& j, const char* k) { static const json e = json::array(); auto i = j.find(k); return i != j.end() && i->is_array() ? *i : e; }
const json& obj(const json& j, const char* k) { static const json e = json::object(); auto i = j.find(k); return i != j.end() && i->is_object() ? *i : e; }

struct Glb {
    json j; const uint8_t* bin = nullptr; size_t binLen = 0;
    const uint8_t* view(int i, size_t off, size_t need, int* stride = nullptr) const {
        const json& v = j.at("bufferViews").at(i);
        size_t start = (size_t)num(v, "byteOffset", 0), length = (size_t)num(v, "byteLength", 0);
        if (start > binLen || length > binLen - start || off > length || need > length - off) throw std::runtime_error("damaged file (buffer out of range)");
        if (stride) *stride = (int)num(v, "byteStride", 0);
        return bin + start + off;
    }
    static double comp(const uint8_t* p, int type, bool nrm) {
        switch (type) {
            case 5126: { float f; memcpy(&f, p, 4); return f; }
            case 5125: { uint32_t f; memcpy(&f, p, 4); return f; }
            case 5123: { uint16_t f; memcpy(&f, p, 2); return nrm ? f / 65535.0 : f; }
            case 5122: { int16_t f; memcpy(&f, p, 2); return nrm ? std::max(f / 32767.0, -1.0) : f; }
            case 5121: return nrm ? *p / 255.0 : *p;
            case 5120: return nrm ? std::max((int8_t)*p / 127.0, -1.0) : (int8_t)*p;
        }
        throw std::runtime_error("unsupported accessor type");
    }
    static int size(int t) { return t == 5126 || t == 5125 ? 4 : t == 5123 || t == 5122 ? 2 : 1; }
    std::vector<double> read(int acc, int& n) const {
        const json& a = j.at("accessors").at(acc);
        std::string t = str(a, "type"); n = t == "SCALAR" ? 1 : t == "VEC2" ? 2 : t == "VEC3" ? 3 : t == "VEC4" ? 4 : 16;
        size_t count = a.at("count").get<size_t>(); int ct = a.at("componentType"), cs = size(ct); bool nr = a.value("normalized", false);
        if (count > 20000000) throw std::runtime_error("damaged file (accessor too large)");
        std::vector<double> o(count * n);
        if (a.contains("bufferView") && count) {
            int bv = a["bufferView"], stride; size_t off = (size_t)num(a, "byteOffset", 0);
            view(bv, off, (size_t)cs * n, &stride); if (!stride) stride = cs * n;
            const uint8_t* p = view(bv, off, (count - 1) * stride + (size_t)cs * n);
            for (size_t i = 0; i < count; i++) for (int c = 0; c < n; c++) o[i * n + c] = comp(p + i * stride + c * cs, ct, nr);
        }
        if (a.contains("sparse")) {
            const json& s = a["sparse"]; size_t sc = s.at("count"); const json &si = s.at("indices"), &sv = s.at("values");
            int it = si.at("componentType"), is = size(it);
            const uint8_t* ip = view(si.at("bufferView"), (size_t)num(si, "byteOffset", 0), sc * is);
            const uint8_t* vp = view(sv.at("bufferView"), (size_t)num(sv, "byteOffset", 0), sc * n * cs);
            for (size_t i = 0; i < sc; i++) { size_t k = (size_t)comp(ip + i * is, it, false); if (k < count) for (int c = 0; c < n; c++) o[k * n + c] = comp(vp + (i * n + c) * cs, ct, nr); }
        }
        return o;
    }
};
std::string lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }
}  // namespace

void VrmModel::scale(double s) {
    for (auto& b : bones) b.pos = b.pos * s;
    for (auto& c : sections) for (auto& v : c.verts) v.pos = v.pos * s;
    for (auto& c : colliders) { c.a = c.a * s; c.b = c.b * s; c.radius *= s; }
    for (auto& c : springs) { c.tail = c.tail * s; c.radius *= s; }
    for (auto& m : blink) m.d = m.d * s;
    height *= s;
}

static void load(const std::vector<uint8_t>& f, VrmModel& M) {
    auto u32 = [&](size_t o) { uint32_t v; if (o + 4 > f.size()) throw std::runtime_error("file is truncated"); memcpy(&v, &f[o], 4); return v; };
    if (f.size() < 20 || memcmp(f.data(), "glTF", 4)) throw std::runtime_error("this is not a .vrm file");
    Glb g;
    for (size_t o = 12; o + 8 <= f.size();) {
        size_t n = u32(o); uint32_t t = u32(o + 4); o += 8;
        if (n > f.size() - o) throw std::runtime_error("file is truncated");
        if (t == 0x4E4F534A) g.j = json::parse(f.begin() + o, f.begin() + o + n);
        else if (t == 0x004E4942) { g.bin = &f[o]; g.binLen = n; }
        o += n + (4 - n % 4) % 4;
    }
    const json& J = g.j; const json& ext = obj(J, "extensions");
    M.vrm1 = ext.contains("VRMC_vrm");
    if (!M.vrm1 && !ext.contains("VRM")) throw std::runtime_error("this file has no VRM avatar data - export it from VRoid Studio as VRM");
    const json& V = M.vrm1 ? ext["VRMC_vrm"] : ext["VRM"];
    M.title = str(obj(V, "meta"), M.vrm1 ? "name" : "title");
    M.author = M.vrm1 ? (arr(obj(V, "meta"), "authors").empty() ? "" : arr(obj(V, "meta"), "authors")[0].get<std::string>()) : str(obj(V, "meta"), "author");

    // glTF (right handed, Y up, metres) -> Unreal component space. VRM 0.x faces -Z, VRM 1.0 faces +Z.
    double sg = M.vrm1 ? 1 : -1;
    auto P = [&](V3 v) { return V3{v.x * sg * 100, v.z * sg * 100, v.y * 100}; };
    auto D = [&](V3 v) { return V3{v.x * sg, v.z * sg, v.y}; };

    // ---- nodes, re-ordered so parents come first
    const json& nodes = arr(J, "nodes"); int N = (int)nodes.size();
    std::vector<int> par(N, -1), order, map(N, -1); std::vector<M4> world(N);
    for (int i = 0; i < N; i++) for (auto& c : arr(nodes[i], "children")) { int k = c; if (k >= 0 && k < N) par[k] = i; }
    std::vector<std::vector<int>> kids(N); for (int i = 0; i < N; i++) if (par[i] >= 0) kids[par[i]].push_back(i);
    for (int i = 0; i < N; i++) if (par[i] < 0) order.push_back(i);
    for (size_t i = 0; i < order.size(); i++) for (int k : kids[order[i]]) order.push_back(k);
    for (int i : order) {
        const json& n = nodes[i]; M4 l;
        if (n.contains("matrix")) for (int k = 0; k < 16; k++) l.m[k] = n["matrix"][k];
        else {
            double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
            if (n.contains("translation")) for (int k = 0; k < 3; k++) t[k] = n["translation"][k];
            if (n.contains("rotation")) for (int k = 0; k < 4; k++) q[k] = n["rotation"][k];
            if (n.contains("scale")) for (int k = 0; k < 3; k++) s[k] = n["scale"][k];
            Quat Q = qnorm({q[0], q[1], q[2], q[3]}); V3 ax[3] = {Q.rot({s[0], 0, 0}), Q.rot({0, s[1], 0}), Q.rot({0, 0, s[2]})};
            for (int k = 0; k < 3; k++) { l.m[k * 4] = ax[k].x; l.m[k * 4 + 1] = ax[k].y; l.m[k * 4 + 2] = ax[k].z; }
            l.m[12] = t[0]; l.m[13] = t[1]; l.m[14] = t[2];
        }
        world[i] = par[i] >= 0 ? mul(world[par[i]], l) : l;
        map[i] = (int)M.bones.size(); VrmBone b; b.name = str(n, "name"); b.parent = par[i] >= 0 ? map[par[i]] : -1;
        b.pos = P(point(world[i], {})); M.bones.push_back(b);
    }

    // ---- humanoid
    auto human = [&](std::string n, int node) { if (node >= 0 && node < N) M.human[n] = map[node]; };
    if (M.vrm1) for (auto& [k, v] : obj(obj(V, "humanoid"), "humanBones").items()) human(k, idx(v, "node"));
    else for (auto& b : arr(obj(V, "humanoid"), "humanBones")) {
        std::string n = str(b, "bone");
        for (const char* s : {"left", "right"}) {  // 0.x and 1.0 name the thumb joints differently
            if (n == std::string(s) + "ThumbProximal") { n = std::string(s) + "ThumbMetacarpal"; break; }
            if (n == std::string(s) + "ThumbIntermediate") { n = std::string(s) + "ThumbProximal"; break; }
        }
        human(n, idx(b, "node"));
    }
    for (const char* need : {"hips", "spine", "head", "leftUpperArm", "leftLowerArm", "leftHand", "rightUpperArm", "rightLowerArm", "rightHand", "leftUpperLeg", "leftLowerLeg", "leftFoot", "rightUpperLeg", "rightLowerLeg", "rightFoot"})
        if (!M.human.count(need)) throw std::runtime_error(std::string("avatar skeleton is missing the ") + need + " bone");

    // ---- images & materials
    for (auto& im : arr(J, "images")) {
        VrmImage o; o.name = str(im, "name"); int bv = idx(im, "bufferView");
        if (bv >= 0) { size_t n = J.at("bufferViews").at(bv).at("byteLength"); const uint8_t* p = g.view(bv, 0, n); o.bytes.assign(p, p + n); }
        M.images.push_back(std::move(o));
    }
    auto tex = [&](const json& t) { int i = idx(t, "index"); const json& T = arr(J, "textures"); if (i < 0 || i >= (int)T.size()) return -1; int s = idx(T[i], "source"); return s < (int)M.images.size() ? s : -1; };
    for (auto& m : arr(J, "materials")) {
        VrmMaterial o; o.name = str(m, "name"); const json& pbr = obj(m, "pbrMetallicRoughness");
        o.baseTex = tex(obj(pbr, "baseColorTexture")); o.normalTex = tex(obj(m, "normalTexture"));
        auto& c = arr(pbr, "baseColorFactor"); for (int k = 0; k < 4 && k < (int)c.size(); k++) o.color[k] = c[k];
        o.cutoff = (float)num(m, "alphaCutoff", 0.5); std::string a = str(m, "alphaMode"); o.alpha = a == "MASK" ? 1 : a == "BLEND" ? 2 : 0;
        o.doubleSided = m.value("doubleSided", false);
        M.materials.push_back(o);
    }
    if (!M.vrm1) {  // 0.x keeps authoritative MToon data on the side
        const json& mp = arr(V, "materialProperties"); const json& T = arr(J, "textures");
        for (size_t i = 0; i < mp.size() && i < M.materials.size(); i++) {
            auto src = [&](const char* k) { int t = idx(obj(mp[i], "textureProperties"), k); return t >= 0 && t < (int)T.size() ? idx(T[t], "source") : -1; };
            if (int t = src("_MainTex"); t >= 0) M.materials[i].baseTex = t;
            if (int t = src("_BumpMap"); t >= 0) M.materials[i].normalTex = t;
        }
    }
    if (M.materials.empty()) M.materials.push_back({});

    // ---- blink morph bindings: (gltf mesh, target) -> weight
    std::map<std::pair<int, int>, double> blink;
    if (M.vrm1) for (auto& b : arr(obj(obj(obj(V, "expressions"), "preset"), "blink"), "morphTargetBinds")) { int n = idx(b, "node"); if (n >= 0 && n < N) blink[{idx(nodes[n], "mesh"), idx(b, "index")}] = num(b, "weight", 1); }
    else for (auto& grp : arr(obj(V, "blendShapeMaster"), "blendShapeGroups")) if (lower(str(grp, "presetName")) == "blink")
        for (auto& b : arr(grp, "binds")) blink[{idx(b, "mesh"), idx(b, "index")}] = num(b, "weight", 100) / 100;

    // ---- meshes: bake to the rest pose, merge per material, drop unused vertices
    std::map<int, int> sec;
    for (int ni : order) {
        const json& n = nodes[ni]; int mi = idx(n, "mesh"), si = idx(n, "skin"); if (mi < 0) continue;
        std::vector<int> joints; std::vector<M4> skin;
        if (si >= 0) {
            const json& s = J.at("skins").at(si); for (auto& k : arr(s, "joints")) joints.push_back(k.get<int>());
            std::vector<double> ibm; int nn = 16; if (s.contains("inverseBindMatrices")) ibm = g.read(s["inverseBindMatrices"], nn);
            for (size_t k = 0; k < joints.size(); k++) { M4 b; if (ibm.size() >= (k + 1) * 16) std::copy_n(&ibm[k * 16], 16, b.m); skin.push_back(mul(world.at(joints[k]), b)); }
        }
        for (auto& pr : arr(J.at("meshes").at(mi), "primitives")) {
            if (num(pr, "mode", 4) != 4) continue;
            const json& at = pr.at("attributes"); int c = 3, c2 = 2, c4 = 4;
            auto pos = g.read(at.at("POSITION"), c); size_t vc = pos.size() / 3;
            std::vector<double> nr, uv, jt, wt; std::vector<double> ix;
            if (at.contains("NORMAL")) nr = g.read(at["NORMAL"], c);
            if (at.contains("TEXCOORD_0")) uv = g.read(at["TEXCOORD_0"], c2);
            if (si >= 0 && at.contains("JOINTS_0") && at.contains("WEIGHTS_0")) { jt = g.read(at["JOINTS_0"], c4); wt = g.read(at["WEIGHTS_0"], c4); }
            if (pr.contains("indices")) { int one; ix = g.read(pr["indices"], one); } else for (size_t k = 0; k < vc; k++) ix.push_back((double)k);
            int mat = std::max(0, idx(pr, "material")); if (mat >= (int)M.materials.size()) mat = 0;
            if (!sec.count(mat)) { sec[mat] = (int)M.sections.size(); M.sections.push_back({mat, {}, {}}); }
            int S = sec[mat]; VrmSection& out = M.sections[S]; std::vector<int> remap(vc, -1);
            for (size_t k = 0; k + 2 < ix.size(); k += 3) {
                int t[3];
                for (int e = 0; e < 3; e++) {
                    size_t vi = (size_t)ix[k + e]; if (vi >= vc) throw std::runtime_error("damaged file (bad index)");
                    if (remap[vi] < 0) {
                        VrmVertex v{}; V3 p0{pos[vi * 3], pos[vi * 3 + 1], pos[vi * 3 + 2]}, n0 = nr.size() >= vi * 3 + 3 ? V3{nr[vi * 3], nr[vi * 3 + 1], nr[vi * 3 + 2]} : V3{0, 1, 0};
                        if (uv.size() >= vi * 2 + 2) { v.u = (float)uv[vi * 2]; v.v = (float)uv[vi * 2 + 1]; }
                        double sum = 0; if (wt.size() >= vi * 4 + 4) for (int q = 0; q < 4; q++) if (jt[vi * 4 + q] < joints.size()) sum += wt[vi * 4 + q];
                        if (sum > 1e-6) {
                            V3 p1, n1;
                            for (int q = 0; q < 4; q++) { int jj = (int)jt[vi * 4 + q]; double w = wt[vi * 4 + q] / sum; if (jj >= (int)joints.size() || w <= 0) continue;
                                p1 += point(skin[jj], p0) * w; n1 += dir(skin[jj], n0) * w; v.bone[q] = map[joints[jj]]; v.w[q] = (float)w; }
                            p0 = p1; n0 = n1;
                        } else { p0 = point(world[ni], p0); n0 = dir(world[ni], n0); v.bone[0] = map[ni]; v.w[0] = 1; }
                        v.pos = P(p0); v.nrm = norm(D(n0)); remap[vi] = (int)out.verts.size(); out.verts.push_back(v);
                    }
                    t[e] = remap[vi];
                }
                // Swapping two axes flips handedness, which is exactly Unreal's opposite winding convention.
                if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2]) out.tris.insert(out.tris.end(), t, t + 3);
            }
            const json& tg = arr(pr, "targets");
            for (int k = 0; k < (int)tg.size(); k++) if (auto b = blink.find({mi, k}); b != blink.end() && tg[k].contains("POSITION")) {
                auto d = g.read(tg[k]["POSITION"], c);
                for (size_t vi = 0; vi < vc && vi * 3 + 2 < d.size(); vi++) if (remap[vi] >= 0) { V3 dv{d[vi * 3], d[vi * 3 + 1], d[vi * 3 + 2]}; if (len(dv) > 1e-6) M.blink.push_back({S, remap[vi], P(dv) * b->second}); }
            }
        }
    }
    if (M.sections.empty()) throw std::runtime_error("avatar contains no meshes");

    // ---- make every section manifold: Unreal's dynamic mesh rejects a third triangle on an edge
    for (size_t S = 0; S < M.sections.size(); S++) {
        auto& s = M.sections[S]; std::unordered_map<uint64_t, int> edges; std::unordered_multimap<int, int> dup;
        for (size_t t = 0; t < s.tris.size(); t += 3) {
            auto key = [&](int e) { uint64_t a = s.tris[t + e], b = s.tris[t + (e + 1) % 3]; return a < b ? a << 32 | b : b << 32 | a; };
            bool bad = false; for (int e = 0; e < 3; e++) if (edges[key(e)] >= 2) bad = true;
            if (bad) for (int e = 0; e < 3; e++) { int o = s.tris[t + e]; s.tris[t + e] = (int)s.verts.size(); dup.emplace(o, (int)s.verts.size()); VrmVertex c = s.verts[o]; s.verts.push_back(c); }
            for (int e = 0; e < 3; e++) edges[key(e)]++;
        }
        size_t nb = M.blink.size();
        for (size_t i = 0; i < nb; i++) if (M.blink[i].section == (int)S) { auto r = dup.equal_range(M.blink[i].vertex); V3 d = M.blink[i].d; for (auto it = r.first; it != r.second; ++it) M.blink.push_back({(int)S, it->second, d}); }
    }

    // ---- bone rest rotations are baked away, so local offsets are rotated into model space once here
    auto local = [&](int node, V3 v) { V3 o = point(world[node], {}); return P(point(world[node], v)) - P(o); };
    auto rad = [&](int node, double r) { return r * 100 * std::max(1e-3, len(dir(world[node], {1, 0, 0}))); };

    std::unordered_set<int> humanNodes; for (auto& [k, b] : M.human) humanNodes.insert(b);
    auto addSpring = [&](int n, int child, double st, double gp, V3 gd, double dr, double r, const std::vector<int>& cols, const std::string& nm) {
        VrmSpring s; s.bone = map[n]; s.child = child >= 0 ? map[child] : -1;
        if (humanNodes.count(s.bone)) return;
        for (auto& e : M.springs) if (e.bone == s.bone) return;
        if (child >= 0) s.tail = M.bones[s.child].pos - M.bones[s.bone].pos;
        else { int p = par[n]; V3 d = p >= 0 ? M.bones[s.bone].pos - M.bones[map[p]].pos : V3{0, 0, -1}; s.tail = norm(d, {0, 0, -1}) * 7; }
        if (len(s.tail) < 0.01) return;
        s.stiffness = st; s.gravity = gp; s.gravityDir = norm(D(gd), {0, 0, -1}); s.drag = clamp01(dr); s.radius = r; s.colliders = cols; s.group = nm; M.springs.push_back(s);
    };
    for (int i : order) {
        const json& c = obj(obj(obj(nodes[i], "extensions"), "VRMC_node_constraint"), "constraint");
        const char* kinds[3] = {"rotation", "roll", "aim"};
        for (int k = 0; k < 3; k++) if (c.contains(kinds[k])) {
            const json& o = c[kinds[k]]; int src = idx(o, "source"); if (src < 0 || src >= N || humanNodes.count(map[i])) continue;
            std::string a = str(o, k == 1 ? "rollAxis" : "aimAxis"); double sgn = a.rfind("Negative", 0) == 0 ? -1 : 1; char ax = a.empty() ? 'X' : a.back();
            M.constraints.push_back({map[i], map[src], k, norm(D(dir(world[i], V3{ax == 'X' ? sgn : 0, ax == 'Y' ? sgn : 0, ax == 'Z' ? sgn : 0}))), num(o, "weight", 1)});
        }
    }
    if (M.vrm1) {
        const json& sb = obj(ext, "VRMC_springBone");
        for (auto& c : arr(sb, "colliders")) {
            int n = idx(c, "node"); bool cap = obj(c, "shape").contains("capsule"); const json& sh = obj(obj(c, "shape"), cap ? "capsule" : "sphere");
            auto v = [&](const char* k) { auto& a = arr(sh, k); return a.size() == 3 ? V3{a[0], a[1], a[2]} : V3{}; };
            if (n < 0 || n >= N) { M.colliders.push_back({0, {}, {}, 0}); continue; }
            V3 a = local(n, v("offset")), b = cap ? local(n, v("tail")) : a; M.colliders.push_back({map[n], a, b, rad(n, num(sh, "radius", 0))});
        }
        for (auto& sp : arr(sb, "springs")) {
            std::vector<int> cols; const json& G = arr(sb, "colliderGroups");
            for (auto& gi : arr(sp, "colliderGroups")) if (gi.get<int>() >= 0 && gi.get<int>() < (int)G.size()) for (auto& c : arr(G[gi.get<int>()], "colliders")) if (c.get<int>() >= 0 && c.get<int>() < (int)M.colliders.size()) cols.push_back(c);
            const json& js = arr(sp, "joints");
            for (size_t k = 0; k + 1 < js.size(); k++) {
                int n = idx(js[k], "node"), c = idx(js[k + 1], "node"); if (n < 0 || c < 0 || n >= N || c >= N) continue;
                auto& gd = arr(js[k], "gravityDir"); V3 d = gd.size() == 3 ? V3{gd[0], gd[1], gd[2]} : V3{0, -1, 0};
                addSpring(n, c, num(js[k], "stiffness", 1), num(js[k], "gravityPower", 0), d, num(js[k], "dragForce", 0.5), rad(n, num(js[k], "hitRadius", 0)), cols, str(sp, "name"));
            }
        }
    } else {
        const json& sa = obj(V, "secondaryAnimation"); std::vector<std::vector<int>> groups;
        auto vec = [](const json& o) { return V3{num(o, "x", 0), num(o, "y", 0), -num(o, "z", 0)}; };  // stored in Unity's axes
        for (auto& cg : arr(sa, "colliderGroups")) {
            groups.emplace_back(); int n = idx(cg, "node"); if (n < 0 || n >= N) continue;
            for (auto& c : arr(cg, "colliders")) { V3 a = local(n, vec(obj(c, "offset"))); groups.back().push_back((int)M.colliders.size()); M.colliders.push_back({map[n], a, a, rad(n, num(c, "radius", 0))}); }
        }
        for (auto& bg : arr(sa, "boneGroups")) {
            std::vector<int> cols; for (auto& gi : arr(bg, "colliderGroups")) if (gi.get<int>() >= 0 && gi.get<int>() < (int)groups.size()) for (int c : groups[gi.get<int>()]) cols.push_back(c);
            V3 gd = vec(obj(bg, "gravityDir")); if (len(gd) < 1e-6) gd = {0, -1, 0};
            std::function<void(int)> walk = [&](int n) {
                addSpring(n, kids[n].empty() ? -1 : kids[n][0], num(bg, "stiffiness", 1), num(bg, "gravityPower", 0), gd, num(bg, "dragForce", 0.4), rad(n, num(bg, "hitRadius", 0.02)), cols, str(bg, "comment"));
                for (int k : kids[n]) walk(k);
            };
            for (auto& b : arr(bg, "bones")) if (b.get<int>() >= 0 && b.get<int>() < N) walk(b);
        }
    }
    std::sort(M.springs.begin(), M.springs.end(), [](const VrmSpring& a, const VrmSpring& b) { return a.bone < b.bone; });

    // ---- put the soles on the floor and measure height without hair
    double top = -1e9, floor = 1e9, topAll = -1e9;
    for (auto& s : M.sections) { bool hair = lower(M.materials[s.material].name).find("hair") != std::string::npos;
        for (auto& v : s.verts) { floor = std::min(floor, v.pos.z); topAll = std::max(topAll, v.pos.z); if (!hair) top = std::max(top, v.pos.z); } }
    double head = M.bones[M.human["head"]].pos.z; if (top < head + 5) top = topAll;
    for (auto& s : M.sections) for (auto& v : s.verts) v.pos.z -= floor;
    for (auto& b : M.bones) b.pos.z -= floor;
    M.height = top - floor;
    if (!(M.height > 1)) throw std::runtime_error("avatar has no measurable height");
}
bool loadVrm(const std::vector<uint8_t>& f, VrmModel& out) {
    try { VrmModel m; load(f, m); out = std::move(m); return true; }
    catch (std::exception& e) { out = {}; out.error = e.what(); return false; }
}
