// A stand-in for the game's skeleton: Epic-mannequin names, A-pose, arbitrary bone axes.
#pragma once
#include "../src/core/avatar.h"
#include <cstring>
struct Rig {
    std::vector<SourceBone> b; std::map<std::string, int> id;
    int add(const std::string& n, const std::string& p, V3 pos) {
        int i = (int)b.size(); Quat q = qnorm({std::sin(i * 1.7), std::cos(i * 2.3), std::sin(i * .9 + 1), std::cos(i * .7)});
        b.push_back({n, p.empty() ? -1 : id.at(p), {q, pos}}); id[n] = i; return i;
    }
    Rig() {
        add("root", "", {}); add("pelvis", "root", {0, 0, 97}); add("spine_01", "pelvis", {0, 1, 100}); add("spine_02", "spine_01", {0, 1.5, 107}); add("spine_03", "spine_02", {0, 1, 116}); add("spine_04", "spine_03", {0, 0, 127}); add("spine_05", "spine_04", {0, -2, 141});
        add("neck_01", "spine_05", {0, -3, 151}); add("neck_02", "neck_01", {0, -2, 156}); add("head", "neck_02", {0, -1, 161});
        for (int s : {1, -1}) {
            std::string e = s > 0 ? "_l" : "_r"; auto P = [&](double x, double y, double z) { return V3{x * s, y, z}; };
            add("clavicle" + e, "spine_05", P(2, 0, 147)); add("upperarm" + e, "clavicle" + e, P(17, -2, 146)); add("lowerarm" + e, "upperarm" + e, P(36, -3, 126)); add("lowerarm_twist_01" + e, "lowerarm" + e, P(44, 0, 118)); add("hand" + e, "lowerarm" + e, P(52, 3, 109));
            V3 h = P(52, 3, 109), d = norm(P(.62, .22, -.75)), across = norm(cross(d, P(.75, 0, .62)) * -1.0 * s); if (across.y > 0) across = -across;  // index side faces forward
            const char* f[4] = {"index", "middle", "ring", "pinky"};
            for (int k = 0; k < 4; k++) { V3 q = h + d * 9 + across * (k * 2.0 - 3); std::string par = "hand" + e; for (int j = 1; j <= 3; j++) { std::string nm = std::string(f[k]) + "_0" + char('0' + j) + e; add(nm, par, q); par = nm; q += d * 3.4; } }
            V3 t = h + d * 2 - across * 3; V3 td = norm(d - across * .7); std::string par = "hand" + e; for (int j = 1; j <= 3; j++) { std::string nm = std::string("thumb_0") + char('0' + j) + e; add(nm, par, t); par = nm; t += td * 3.6; }
            add("thigh" + e, "pelvis", P(10, 0, 93)); add("calf" + e, "thigh" + e, P(12, 0, 50)); add("foot" + e, "calf" + e, P(14, -4, 9)); add("ball" + e, "foot" + e, P(15.5, 11, 2.5));
        }
    }
    // rot: component-space rotation added at each named bone, on top of its parent's motion.
    std::vector<Xform> pose(const std::map<std::string, Quat>& rot, V3 pelvis = {}) const {
        std::vector<Xform> o(b.size()); std::vector<Quat> d(b.size());
        for (size_t i = 0; i < b.size(); i++) { int p = b[i].parent; Quat r; if (auto k = rot.find(b[i].name); k != rot.end()) r = k->second; d[i] = p >= 0 ? d[p] * r : r;
            o[i].p = p >= 0 ? o[p].p + d[p].rot(b[i].ref.p - b[p].ref.p) : b[i].ref.p; if (b[i].name == "pelvis") o[i].p += pelvis; o[i].q = qnorm(d[i] * b[i].ref.q); }
        return o;
    }
};
inline std::map<std::string, Quat> walkPose(double t) {
    V3 X{1, 0, 0}; double s = std::sin(t * 6), c = std::cos(t * 6);
    return {{"thigh_l", axisAngle(X, .5 * s)}, {"thigh_r", axisAngle(X, -.5 * s)}, {"calf_l", axisAngle(X, -.45 * (1 - c))}, {"calf_r", axisAngle(X, -.45 * (1 + c))}, {"upperarm_l", axisAngle({0, 1, 0}, .5) * axisAngle(X, -.4 * s)}, {"upperarm_r", axisAngle({0, 1, 0}, -.5) * axisAngle(X, .4 * s)}, {"lowerarm_l", axisAngle(X, .5)}, {"lowerarm_r", axisAngle(X, .5)}, {"spine_02", axisAngle({0, 0, 1}, .1 * s)}};
}
inline std::map<std::string, Quat> swimPose(double t) {
    V3 X{1, 0, 0}; double s = std::sin(t * 5);
    return {{"pelvis", axisAngle(X, -1.25)}, {"thigh_l", axisAngle(X, .3 * s)}, {"thigh_r", axisAngle(X, -.3 * s)}, {"calf_l", axisAngle(X, -.3 - .2 * s)}, {"calf_r", axisAngle(X, -.3 + .2 * s)}, {"upperarm_l", axisAngle({0, 1, 0}, -.9)}, {"upperarm_r", axisAngle({0, 1, 0}, .9)}, {"neck_01", axisAngle(X, .5)}, {"head", axisAngle(X, .3)}};
}
