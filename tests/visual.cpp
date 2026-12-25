// visual <avatar.vrm> <out-prefix> : renders reference, walk, swim and wet states.
#include "render.h"
int main(int c, char** v) {
    if (c < 3) return 2;
    Avatar A; if (!loadVrm(slurp(v[1]), A.m)) { puts(A.m.error.c_str()); return 1; }
    std::vector<std::string> ids; for (auto& s : A.m.sections) ids.push_back(guessFabric(A.m.materials[s.material].name));
    for (int i = 3; i < c; i++) { std::string a = v[i]; auto e = a.find('='); for (size_t s = 0; s < ids.size(); s++) if (A.m.materials[A.m.sections[s].material].name.find(a.substr(0, e)) != std::string::npos) ids[s] = a.substr(e + 1); }
    Rig rig; std::string why; if (!A.bind(rig.b, 180, why)) { puts(why.c_str()); return 1; } A.setFabrics(ids);
    float skin[3] = {.75f, .5f, .4f}; std::vector<Mat> base(A.m.sections.size()); std::vector<Bitmap> mask(base.size()); std::vector<std::thread> th;
    for (size_t s = 0; s < base.size(); s++) th.emplace_back([&, s] { auto& M = A.m.materials[A.m.sections[s].material]; auto& o = base[s]; if (M.baseTex >= 0) decodeImage(A.m.images[M.baseTex].bytes, 1024, o.color); Bitmap n; if (M.normalTex >= 0) decodeImage(A.m.images[M.normalTex].bytes, 1024, n);
        bakeSurface(*A.fab[s], &n, 1024, texelDensity(A.m.sections[s], 1024), o.normal, o.orm); mask[s] = limbMask(A.m, A.m.sections[s], 512); o.cutoff = M.cutoff; o.alpha = M.alpha; }); for (auto& t : th) t.join();
    auto shot = [&](V3 cen, double yaw, double cm, const Xform& W, int px = 520, int py = 900) {
        std::vector<SkinnedSection> sk; A.skin(sk, false); Canvas cv(px, py, W.apply(cen), yaw, cm);
        for (size_t s = 0; s < base.size(); s++) { WetLook l = wetLook(*A.fab[s], A.wetness()[s], true); Mat m = base[s]; if (l.sheer > .01) m.color = bakeSheer(m.color, mask[s], skin, l.sheer); for (int e = 0; e < 3; e++) m.tint[e] = l.tint; m.rough = l.rough; m.metal = A.fab[s]->metallic; m.sheen = l.sheen; m.nscale = l.normal; cv.draw(A.m.sections[s], sk[s], m, W); }
        return cv.b; };
    Xform W; W.p = {5000, -3000, 200}; Water dry, wet; wet.inWater = true; wet.surfaceZ = 1e6; std::string o = v[2]; V3 mid{0, 0, 90};
    auto run = [&](double sec, const Water& w, auto pose, V3 vel) { for (double t = 0; t < sec; t += 1 / 60.) { W.p += vel * (1 / 60.); A.update(pose(t), W, w, 1 / 60.); } };
    auto ref = [&](double) { return rig.pose({}); };
    run(1.5, dry, ref, {}); auto a = shot(mid, 0, 200, W), a2 = shot(mid, 1.5708, 200, W); run(.8, dry, [&](double t) { return rig.pose(walkPose(t)); }, {0, 150, 0}); auto b = shot(mid, .6, 200, W);
    save(beside({a, a2, b}), o + "_pose.png");
    A.reset(); run(2, wet, [&](double t) { return rig.pose(swimPose(t)); }, {0, 250, 0}); auto e = shot(mid, 1.5708, 230, W, 900); run(4, wet, ref, {}); auto f = shot(mid, 0, 200, W);
    save(beside({e, f}), o + "_swim.png");
    run(3, dry, ref, {}); auto g = shot(mid, 0, 200, W); auto g2 = shot({0, 0, 145}, .5, 75, W); A.reset(); save(beside({a, g, g2}), o + "_wet.png");
    double err = 0; for (int k = 0; k < 2; k++) err = std::max(err, len(A.bonePos(k ? "rightHand" : "leftHand") - rig.b[rig.id[k ? "hand_r" : "hand_l"]].ref.p)); printf("hand error %.2fcm  height %.1f\n", err, A.m.height);
}
