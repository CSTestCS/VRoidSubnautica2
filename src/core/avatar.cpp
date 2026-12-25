#include "avatar.h"
#include <cstdlib>

static std::string low(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

// Finds humanoid bones in the game's skeleton by name. Handles Epic mannequin naming plus common alternatives.
std::map<std::string, int> Avatar::mapSource(const std::vector<SourceBone>& s) {
    std::map<std::string, int> r; std::map<std::string, int> by;
    for (int i = 0; i < (int)s.size(); i++) by.emplace(low(s[i].name), i);
    auto pick = [&](const std::string& out, std::initializer_list<std::string> names) { for (auto& n : names) if (auto i = by.find(n); i != by.end()) { r[out] = i->second; return; } };
    pick("hips", {"pelvis", "hips", "hip", "mixamorig:hips"}); pick("head", {"head", "mixamorig:head"}); pick("neck", {"neck_01", "neck", "neck1", "neck_1", "mixamorig:neck"});
    std::vector<int> sp;
    for (auto n : {"spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "spine_06"}) if (by.count(n)) sp.push_back(by[n]);
    if (sp.empty()) for (auto n : {"spine", "spine1", "spine2", "spine3", "chest", "upperchest"}) if (by.count(n)) sp.push_back(by[n]);
    if (int n = (int)sp.size()) { r["upperChest"] = sp[n - 1]; r["chest"] = sp[std::max(0, (int)std::ceil(n * 2 / 3.0) - 1)]; r["spine"] = sp[std::max(0, (int)std::ceil(n / 3.0) - 1)]; }
    for (std::string side : {"left", "right"}) {
        std::string a = side == "left" ? "_l" : "_r", b = side;
        pick(side + "Shoulder", {"clavicle" + a, b + "shoulder", "shoulder" + a}); pick(side + "UpperArm", {"upperarm" + a, "upper_arm" + a, b + "upperarm", b + "arm"});
        pick(side + "LowerArm", {"lowerarm" + a, "lower_arm" + a, "forearm" + a, b + "lowerarm", b + "forearm"}); pick(side + "Hand", {"hand" + a, b + "hand", "wrist" + a});
        pick(side + "UpperLeg", {"thigh" + a, "upperleg" + a, b + "upleg", b + "upperleg"}); pick(side + "LowerLeg", {"calf" + a, "shin" + a, "lowerleg" + a, b + "leg", b + "lowerleg"});
        pick(side + "Foot", {"foot" + a, b + "foot", "ankle" + a}); pick(side + "Toes", {"ball" + a, "toe" + a, "toes" + a, b + "toebase", b + "toes"});
        const char* v[5] = {"Thumb", "Index", "Middle", "Ring", "Little"}; const char* u[5] = {"thumb", "index", "middle", "ring", "pinky"};
        for (int f = 0; f < 5; f++) for (int k = 1; k <= 3; k++) {
            std::string seg = f == 0 ? (k == 1 ? "Metacarpal" : k == 2 ? "Proximal" : "Distal") : (k == 1 ? "Proximal" : k == 2 ? "Intermediate" : "Distal"), num = std::to_string(k);
            pick(side + v[f] + seg, {std::string(u[f]) + "_0" + num + a, std::string(u[f]) + "_" + num + a, std::string(u[f]) + "0" + num + a, b + "hand" + u[f] + num});
        }
    }
    return r;
}

static V3 fingerDir(const std::map<std::string, int>& h, const std::string& s, const std::function<V3(int)>& pos, V3& across) {
    auto g = [&](const char* n) { auto i = h.find(s + n); return i == h.end() ? -1 : i->second; };
    int hand = g("Hand"), mid = g("MiddleProximal"), idx = g("IndexProximal"), lit = g("LittleProximal");
    if (mid < 0) mid = idx;
    if (hand < 0 || mid < 0 || idx < 0 || lit < 0) return {0, 0, 0};
    across = pos(lit) - pos(idx); return pos(mid) - pos(hand);
}

bool Avatar::bind(const std::vector<SourceBone>& src, double target, std::string& why) {
    srcOf = mapSource(src);
    for (auto n : {"hips", "head", "leftUpperArm", "leftLowerArm", "leftHand", "rightUpperArm", "rightLowerArm", "rightHand", "leftUpperLeg", "leftLowerLeg", "leftFoot", "rightUpperLeg", "rightLowerLeg", "rightFoot"})
        if (!srcOf.count(n)) { why = std::string("could not find the game character's ") + n + " bone"; return false; }
    if (target > 30 && target < 400) m.scale(target / m.height);
    size_t n = m.bones.size(); drive.assign(n, -1); align.assign(n, {}); P.assign(n, {}); Q.assign(n, {}); headBone.assign(n, 0); needed.clear();
    srcRef.clear(); for (auto& b : src) srcRef.push_back(b.ref);
    // If the avatar has fewer spine joints than usual, its last one takes over from the missing ones.
    bool uc = m.human.count("upperChest"), ch = m.human.count("chest");
    for (auto& [name, b] : m.human) { std::string k = name; if (!uc && ch && k == "chest") k = "upperChest"; if (!uc && !ch && k == "spine") k = "upperChest"; if (auto i = srcOf.find(k); i != srcOf.end()) { drive[b] = i->second; needed.push_back(i->second); } }
    std::sort(needed.begin(), needed.end()); needed.erase(std::unique(needed.begin(), needed.end()), needed.end());

    // Rest poses differ (VRM stands in a T, the game rig usually in an A). For each limb segment, find the
    // rotation that lines the avatar's rest direction up with the game's reference direction.
    std::function<V3(int)> vp = [&](int b) { return m.bones[b].pos; }, sp = [&](int b) { return src[b].ref.p; };
    auto chain = [&](std::vector<std::string> names, Quat A) {
        for (size_t k = 0; k < names.size(); k++) {
            auto vi = m.human.find(names[k]); auto si = srcOf.find(names[k]); if (vi == m.human.end() || si == srcOf.end()) continue;
            if (k + 1 < names.size()) { auto vn = m.human.find(names[k + 1]); auto sn = srcOf.find(names[k + 1]);
                if (vn != m.human.end() && sn != srcOf.end()) A = swing(A.rot(vp(vn->second) - vp(vi->second)), sp(sn->second) - sp(si->second)) * A; }
            align[vi->second] = A;
        }
        return A;
    };
    for (std::string s : {"left", "right"}) {
        Quat A = chain({s + "UpperArm", s + "LowerArm", s + "Hand"}, {});
        V3 av, as; V3 fv = fingerDir(m.human, s, vp, av), fs = fingerDir(srcOf, s, sp, as);
        if (len(fv) > 0 && len(fs) > 0) {  // full hand frame, so palms face the right way; half the twist goes into the forearm
            Quat H = basis(fs, as) * basis(fv, av).inv(); align[m.human[s + "Hand"]] = H;
            Quat d = H * A.inv(); V3 ax = norm(sp(srcOf[s + "Hand"]) - sp(srcOf[s + "LowerArm"])); double p = dot({d.x, d.y, d.z}, ax); Quat tw = qnorm({ax.x * p, ax.y * p, ax.z * p, d.w});
            align[m.human[s + "LowerArm"]] = nlerp({}, tw, .5) * align[m.human[s + "LowerArm"]]; A = H;
        }
        for (std::string f : {"Index", "Middle", "Ring", "Little"}) chain({s + f + "Proximal", s + f + "Intermediate", s + f + "Distal"}, A);
        chain({s + "ThumbMetacarpal", s + "ThumbProximal", s + "ThumbDistal"}, A);
        chain({s + "UpperLeg", s + "LowerLeg", s + "Foot"}, {}); align[m.human[s + "Foot"]] = {};  // feet stay flat
    }
    double sh = src[srcOf["hips"]].ref.p.z, vh = m.bones[m.human["hips"]].pos.z; hipScale = sh > 1 ? vh / sh : 1;

    springOf.assign(n, -1); for (size_t i = 0; i < m.springs.size(); i++) springOf[m.springs[i].bone] = (int)i;
    for (size_t b = 0; b < n; b++) headBone[b] = (int)b == m.human["head"] || (m.bones[b].parent >= 0 && headBone[m.bones[b].parent]);
    constraintOf.assign(n, -1); for (size_t i = 0; i < m.constraints.size(); i++) constraintOf[m.constraints[i].bone] = (int)i;
    buildBody(); sim.assign(m.springs.size(), {});
    // Each physics bone behaves like the material it moves most.
    std::vector<std::map<int, double>> vote(n); centre.assign(m.sections.size(), {});
    for (size_t s = 0; s < m.sections.size(); s++) for (auto& v : m.sections[s].verts) for (int k = 0; k < 4; k++) if (v.w[k] > 0) vote[v.bone[k]][(int)s] += v.w[k];
    for (size_t i = 0; i < m.springs.size(); i++) for (int b = m.springs[i].bone; b >= 0 && sim[i].section < 0; b = m.springs[i].child == b ? -1 : m.springs[i].child) { double best = 0; for (auto& [s, w] : vote[b]) if (w > best) best = w, sim[i].section = s; }
    for (size_t i = 0; i < m.springs.size(); i++) if (sim[i].section < 0) if (int p = m.bones[m.springs[i].bone].parent; p >= 0 && springOf[p] >= 0) sim[i].section = sim[springOf[p]].section;
    wet.assign(m.sections.size(), 0); soak = film = wet; if (fab.size() != m.sections.size()) fab.assign(m.sections.size(), &fabric("cotton"));

    tangents.clear(); bitangents.clear();
    for (auto& s : m.sections) {
        std::vector<V3> T(s.verts.size()), B(s.verts.size());
        for (size_t t = 0; t < s.tris.size(); t += 3) {
            auto &a = s.verts[s.tris[t]], &b = s.verts[s.tris[t + 1]], &c = s.verts[s.tris[t + 2]]; V3 e1 = b.pos - a.pos, e2 = c.pos - a.pos;
            double u1 = b.u - a.u, v1 = b.v - a.v, u2 = c.u - a.u, v2 = c.v - a.v, d = u1 * v2 - u2 * v1; if (std::fabs(d) < 1e-14) continue;
            V3 tt = (e1 * v2 - e2 * v1) * (1 / d), bb = (e2 * u1 - e1 * u2) * (1 / d); for (int e = 0; e < 3; e++) { T[s.tris[t + e]] += norm(tt); B[s.tris[t + e]] += norm(bb); }
        }
        for (size_t i = 0; i < T.size(); i++) { V3 nn = s.verts[i].nrm; V3 t = norm(T[i] - nn * dot(nn, T[i]), norm(cross(nn, {0.3, 0.9, 0.1}))); V3 b = cross(nn, t); if (dot(b, B[i]) < 0) b = -b; T[i] = t; B[i] = b; }
        tangents.push_back(std::move(T)); bitangents.push_back(std::move(B));
    }
    fresh = true; return true;
}
void Avatar::setFabrics(const std::vector<std::string>& ids) { fab.clear(); for (size_t s = 0; s < m.sections.size(); s++) fab.push_back(&fabric(s < ids.size() ? ids[s] : "cotton")); }

// Two-bone IK: the avatar keeps its own arm length but its wrist lands where the game's wrist is,
// so held tools, ladders and vehicle controls line up.
void Avatar::ik(const char* side) {
    std::string s = side; int u = m.human[s + "UpperArm"], l = m.human[s + "LowerArm"], h = m.human[s + "Hand"]; if (drive[h] < 0) return;
    V3 a = P[u], goal = target_[s == "right"], d = goal - a; double A = len(P[l] - a), B = len(P[h] - P[l]), D = std::clamp(len(d), std::fabs(A - B) + .1, (A + B) * .998);
    V3 dirn = norm(d), pole = P[l] - a; pole = norm(pole - dirn * dot(pole, dirn), norm(cross(dirn, {0, 0, 1}), {0, -1, 0}));
    double ca = std::clamp((A * A + D * D - B * B) / (2 * A * D), -1.0, 1.0); V3 elbow = a + dirn * (A * ca) + pole * (A * std::sqrt(1 - ca * ca)), wrist = a + dirn * D;
    Quat r1 = swing(P[l] - a, elbow - a); V3 fore = r1.rot(P[h] - P[l]); Quat r2 = swing(fore, wrist - elbow);
    Q[u] = r1 * Q[u]; Q[l] = r2 * r1 * Q[l];
}
void Avatar::pose() {
    // Helper bones (VRM 1.0 constraints) read humanoid joints that may come later in the list, hence two passes.
    for (int pass = 0; pass < (m.constraints.empty() ? 1 : 2); pass++) for (size_t b = 0; b < m.bones.size(); b++) {
        int p = m.bones[b].parent; if (p < 0) continue;
        if ((int)b != m.human["hips"]) P[b] = P[p] + Q[p].rot(m.bones[b].pos - m.bones[p].pos);
        if (drive[b] >= 0) continue;
        Q[b] = Q[p]; if (constraintOf[b] < 0) continue;
        const VrmConstraint& c = m.constraints[constraintOf[b]]; int sp = m.bones[c.source].parent; Quat d = sp >= 0 ? Q[sp].inv() * Q[c.source] : Q[c.source];
        if (c.kind == 2) Q[b] = nlerp(Q[p], swing(Q[p].rot(c.axis), P[c.source] - P[b]) * Q[p], c.weight);
        else Q[b] = Q[p] * nlerp({}, c.kind == 1 ? swing(c.axis, d.rot(c.axis)).inv() * d : d, c.weight);
    }
}
// VRoid avatars often have no torso colliders. Measure the torso and lay capsules along it so that
// heavy wet hair drapes over shoulders and chest instead of sinking in.
void Avatar::buildBody() {
    body.clear(); struct Slice { int bone; V3 c; double half, r; }; std::vector<Slice> sl;
    for (auto n : {"hips", "spine", "chest", "upperChest", "neck"}) {
        auto h = m.human.find(n); if (h == m.human.end()) continue; V3 o = m.bones[h->second].pos; bool neck = std::string(n) == "neck"; if (std::string(n) == "upperChest" || (std::string(n) == "chest" && !m.human.count("upperChest"))) o.z += 4;
        std::vector<double> xs, front, back;
        for (auto& s : m.sections) { std::string mat = low(m.materials[s.material].name); if (mat.find("hair") != std::string::npos || (neck && mat.find("skin") == std::string::npos)) continue;
            for (auto& v : s.verts) if (std::fabs(v.pos.z - o.z) < 4) { bool torso = false; for (int k = 0; k < 4; k++) if (v.w[k] > .3) for (auto t : {"hips", "spine", "chest", "upperChest", "neck"}) if (auto q = m.human.find(t); q != m.human.end() && q->second == v.bone[k]) torso = true; if (!torso) continue; xs.push_back(std::fabs(v.pos.x)); (v.pos.y > o.y ? front : back).push_back(v.pos.y); } }
        if (xs.size() < 6 || front.empty() || back.empty()) continue;
        auto pct = [](std::vector<double>& v, double p) { std::sort(v.begin(), v.end()); return v[(size_t)((v.size() - 1) * p)]; };
        double f = pct(front, .85), b = pct(back, .15), w = pct(xs, .9), r = std::clamp((f - b) / 2, 3.0, 16.0); sl.push_back({h->second, {0, (f + b) / 2, o.z}, std::max(0.0, w - r), r});
    }
    for (size_t i = 0; i + 1 < sl.size(); i++) for (int k = -1; k <= 1; k++) body.push_back({sl[i].bone, sl[i].c + V3{sl[i].half * k, 0, 0}, sl[i + 1].c + V3{sl[i + 1].half * k, 0, 0}, std::min(sl[i].r, sl[i + 1].r)});
    if (!sl.empty()) for (auto sd : {"left", "right"}) { int u = m.human[std::string(sd) + "UpperArm"], l = m.human[std::string(sd) + "LowerArm"]; body.push_back({sl.back().bone, {0, m.bones[u].pos.y, m.bones[u].pos.z}, m.bones[u].pos, 5}); body.push_back({u, m.bones[u].pos, m.bones[l].pos, 4}); }
    bodyR.assign(m.springs.size(), std::vector<double>(body.size()));
    for (size_t i = 0; i < m.springs.size(); i++) for (size_t c = 0; c < body.size(); c++) {  // never push something that already rests closer than that
        V3 tip = m.bones[m.springs[i].bone].pos + m.springs[i].tail, ab = body[c].b - body[c].a; double t = std::clamp(dot(tip - body[c].a, ab) / std::max(1e-9, dot(ab, ab)), 0.0, 1.0); bodyR[i][c] = std::min(body[c].r, len(tip - body[c].a - ab * t) - .2); if (body[c].bone >= 0 && bodyR[i][c] < 1) bodyR[i][c] = 0;
    }
    for (auto& c : body) { c.a = c.a - m.bones[c.bone].pos; c.b = c.b - m.bones[c.bone].pos; }
}

void Avatar::update(const std::vector<Xform>& src, const Xform& W, const Water& water, double dt) {
    dt = std::clamp(dt, 0.0, 0.1); time += dt;
    int hips = m.human["hips"]; const Xform& hs = src[drive[hips]]; const Xform& hr = srcRef[drive[hips]];
    P[0] = {}; Q[0] = {};
    // Everything above the hips (the root) just follows the component.
    for (size_t b = 0; b < m.bones.size(); b++) {
        int p = m.bones[b].parent;
        if (drive[b] >= 0) Q[b] = qnorm(src[drive[b]].q * srcRef[drive[b]].q.inv()) * align[b]; else Q[b] = p >= 0 ? Q[p] : Quat{};
        if ((int)b == hips) P[b] = m.bones[b].pos + (hs.p - hr.p) * hipScale; else P[b] = p >= 0 ? P[p] + Q[p].rot(m.bones[b].pos - m.bones[p].pos) : m.bones[b].pos;
    }
    if (matchHands) {
        for (int k = 0; k < 2; k++) target_[k] = src[drive[m.human[k ? "rightHand" : "leftHand"]]].p;
        ik("left"); ik("right");
    }
    pose();

    // ---- wetness of every section, from how much of it is under the surface
    for (size_t s = 0; s < m.sections.size(); s++) {
        const auto& V = m.sections[s].verts; int under = 0, cnt = 0; size_t step = std::max<size_t>(1, V.size() / 24);
        for (size_t i = 0; i < V.size(); i += step, cnt++) { int b = V[i].bone[0]; V3 p = W.apply(P[b] + Q[b].rot(V[i].pos - m.bones[b].pos)); if (water.inWater && p.z < water.surfaceZ) under++; }
        double f = cnt ? (double)under / cnt : 0; const Fabric& F = *fab[s];
        if (f > 0) { soak[s] += (std::max(f, soak[s]) - soak[s]) * (1 - std::exp(-dt / .9)); film[s] += (std::max(f, film[s]) - film[s]) * (1 - std::exp(-dt / .08)); }
        if (f < .999) { film[s] *= std::exp(-dt * (1 - f) * dryRate / 7); soak[s] *= std::exp(-dt * (1 - f) * dryRate * 2.3 / F.dryTime); if (soak[s] < .004) soak[s] = 0; if (film[s] < .004) film[s] = 0; }
        wet[s] = std::max(soak[s], film[s] * .55);
    }

    // ---- hair and cloth, simulated in world space so swimming and turning drag them along
    if (len(W.p - lastWorld.p) > 300) fresh = true;  // teleport, respawn
    lastWorld = W;
    const double g = 980; int steps = std::clamp((int)std::ceil(dt * 120), 1, 12); double h = dt / steps;
    std::vector<V3> ca(m.colliders.size()), cb(m.colliders.size());
    for (size_t i = 0; i < ca.size(); i++) { auto& c = m.colliders[i]; ca[i] = W.apply(P[c.bone] + Q[c.bone].rot(c.a)); cb[i] = W.apply(P[c.bone] + Q[c.bone].rot(c.b)); }
    std::vector<V3> ba(body.size()), bb(body.size()); for (size_t i = 0; i < body.size(); i++) { auto& c = body[i]; ba[i] = W.apply(P[c.bone] + Q[c.bone].rot(c.a)); bb[i] = W.apply(P[c.bone] + Q[c.bone].rot(c.b)); }
    for (size_t i = 0; i < m.springs.size(); i++) {
        const VrmSpring& s = m.springs[i]; Sim& z = sim[i]; int p = m.bones[s.bone].parent; if (p < 0) p = s.bone;
        V3 root = W.apply(P[p] + Q[p].rot(m.bones[s.bone].pos - m.bones[p].pos)); V3 rest = W.q.rot(Q[p].rot(s.tail)); double L = len(rest); rest = norm(rest);
        if (fresh) { z.tip = root + rest * L; z.vel = {}; z.root = root; }
        V3 rootVel = dt > 0 ? (root - z.root) * (1 / dt) : V3{}; z.root = root;
        const Fabric& F = z.section >= 0 ? *fab[z.section] : fabric("hair");
        bool sub = water.inWater && z.tip.z < water.surfaceZ;
        if (sub) { z.absorbed += (1 - z.absorbed) * (1 - std::exp(-dt / 1.2)); z.film = 1; } else { z.film *= std::exp(-dt * dryRate / 6); z.absorbed *= std::exp(-dt * dryRate * 2.3 / F.dryTime); }
        // Mass per gram of dry fibre. Out of water it carries absorbed plus clinging water; under water it
        // must push aside its own volume (added mass) while absorbed water is weightless.
        double carried = F.absorb * z.absorbed + .35 * z.film * std::min(1.0, F.absorb * 3), wetAmt = clamp01(std::max(z.absorbed, z.film * .5)) * std::min(1.0, F.absorb * 3);
        double mass = sub ? 1 + F.absorb + 1 / F.density : 1 + carried;
        double grav = sub ? g * (1 - 1 / F.density) / mass : s.gravity * 6000 * (1 - wetAmt) + g * wetAmt * (1 + .35 * carried);
        V3 gdir = lerp(s.gravityDir, {0, 0, -1}, sub ? 1 : wetAmt); gdir = norm(gdir, {0, 0, -1});
        double soft = sub ? .22 : 1 - .6 * wetAmt;                    // wet fibres go limp, water carries the rest
        V3 acc = gdir * grav + rest * (s.stiffness * 6000 * F.stiff * soft / mass);
        // The styled shape already includes gravity while upright, so dry parts only feel the change when the body leans.
        if (!sub) acc += (V3{0, 0, -1} - W.q.rot(Q[p].rot({0, 0, -1}))) * (g * .35 * (1 - wetAmt));
        double airDamp = -std::log(std::max(.02, 1 - std::min(s.drag, .98))) * 60, wind = airDamp * (1 - .85 * wetAmt) / mass, inner = airDamp * .4 * wetAmt;  // soaked strands clump: more weight, less surface for the wind
        V3 flow = water.current;
        if (sub) { double t = time * .7; V3 q = z.tip * .013; flow += V3{std::sin(q.z * 1.7 + t) + .5 * std::sin(q.y * 3.1 - t * 1.6), std::cos(q.x * 1.9 - t * .8) + .5 * std::sin(q.z * 2.7 + t * 1.3), .6 * std::sin(q.x * 1.3 + q.y * 1.1 + t * .9)} * 7; }
        for (int k = 0; k < steps; k++) {
            z.vel += acc * h;
            if (sub) { V3 rel = z.vel - flow; double c = F.drag * (3.5 + .10 * len(rel)); z.vel = flow + rel * (1 / (1 + c * h)); } else z.vel = rootVel + (z.vel * std::exp(-wind * h) - rootVel) * std::exp(-inner * h);
            double sp = len(z.vel); if (sp > 2500) z.vel = z.vel * (2500 / sp);
            V3 next = z.tip + z.vel * h;
            next = root + norm(next - root, rest) * L;
            auto push = [&](V3 a, V3 b, double r) {
                V3 ab = b - a; double t = dot(ab, ab) > 1e-9 ? std::clamp(dot(next - a, ab) / dot(ab, ab), 0.0, 1.0) : 0; V3 q = a + ab * t, d = next - q;
                if (dot(d, d) < r * r) next = root + norm(q + norm(d, rest) * r - root, rest) * L;
            };
            for (int c : s.colliders) if (m.colliders[c].radius > 0) push(ca[c], cb[c], m.colliders[c].radius + s.radius);
            for (size_t c = 0; c < body.size(); c++) if (bodyR[i][c] > 0) push(ba[c], bb[c], bodyR[i][c]);
            if (h > 0) z.vel = (next - z.tip) * (1 / h);
            z.tip = next;
        }
        V3 d = physicsAmount <= 0 ? rest : norm(z.tip - root, rest);
        Q[s.bone] = qnorm(W.q.inv() * swing(rest, d) * W.q * Q[p]); P[s.bone] = W.unapply(root);
        for (size_t b = s.bone + 1; b < m.bones.size(); b++) {  // carry children along (bones are ordered parent first)
            int q = m.bones[b].parent; if (q >= s.bone && q >= 0) { if (springOf[b] < 0 && drive[b] < 0 && constraintOf[b] < 0) Q[b] = Q[q]; if (drive[b] < 0) P[b] = P[q] + Q[q].rot(m.bones[b].pos - m.bones[q].pos); }
        }
    }
    fresh = false;
    blinkT -= dt; if (blinkT < 0) blinkT = 2 + 4.0 * std::rand() / RAND_MAX; blinkW = blinkT < .16 ? std::sin(blinkT / .16 * 3.14159265) : 0;
}

void Avatar::skin(std::vector<SkinnedSection>& out, bool hideHead) const {
    out.resize(m.sections.size()); size_t n = m.bones.size(); struct R { double m[12]; }; std::vector<R> R9(n);
    for (size_t b = 0; b < n; b++) { V3 x = Q[b].rot({1, 0, 0}), y = Q[b].rot({0, 1, 0}), z = Q[b].rot({0, 0, 1}), t = P[b] - Q[b].rot(m.bones[b].pos); R9[b] = {{x.x, y.x, z.x, t.x, x.y, y.y, z.y, t.y, x.z, y.z, z.z, t.z}}; }
    V3 neck = P[m.human.at("head")] + Q[m.human.at("head")].rot({0, -4, -2});
    for (size_t s = 0; s < m.sections.size(); s++) {
        const auto& V = m.sections[s].verts; auto& o = out[s]; o.pos.resize(V.size()); o.nrm.resize(V.size()); o.tan.resize(V.size()); o.bitan.resize(V.size());
        std::vector<V3> mor; if (blinkOn && blinkW > 0) for (auto& d : m.blink) if (d.section == (int)s) { if (mor.empty()) mor.resize(V.size()); mor[d.vertex] = d.d * blinkW; }
        for (size_t i = 0; i < V.size(); i++) {
            const VrmVertex& v = V[i]; double M[12] = {}; double hw = 0;
            for (int k = 0; k < 4; k++) if (v.w[k] > 0) { const double* a = R9[v.bone[k]].m; for (int e = 0; e < 12; e++) M[e] += a[e] * v.w[k]; if (headBone[v.bone[k]]) hw += v.w[k]; }
            V3 p = mor.empty() ? v.pos : v.pos + mor[i]; auto D = [&](V3 q) { return V3{M[0] * q.x + M[1] * q.y + M[2] * q.z, M[4] * q.x + M[5] * q.y + M[6] * q.z, M[8] * q.x + M[9] * q.y + M[10] * q.z}; };
            o.pos[i] = hideHead && hw > .5 ? neck : D(p) + V3{M[3], M[7], M[11]};
            o.nrm[i] = norm(D(v.nrm)); o.tan[i] = norm(D(tangents[s][i])); o.bitan[i] = norm(D(bitangents[s][i]));
        }
    }
}
