// Tiny software renderer used only to look at results without the game.
#pragma once
#include "rig.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>
struct Mat { Bitmap color, normal, orm; double tint[3], rough, metal, sheen, nscale, cutoff; int alpha; };
struct Canvas {
    int w, h; std::vector<float> z; Bitmap b; double scale; V3 eyeX, eyeY, eyeZ, centre;
    Canvas(int W, int H, V3 c, double yaw, double cmHigh) : w(W), h(H), z((size_t)W * H, -1e9f), centre(c) {
        b.w = W; b.h = H; b.px.assign((size_t)W * H * 4, 255); for (int i = 0; i < W * H; i++) { double t = (double)(i / W) / H; b.px[i * 4] = (uint8_t)(120 - 40 * t); b.px[i * 4 + 1] = (uint8_t)(150 - 40 * t); b.px[i * 4 + 2] = (uint8_t)(165 - 40 * t); }
        scale = H / cmHigh; eyeZ = {std::sin(yaw), std::cos(yaw), 0}; eyeY = {0, 0, 1}; eyeX = {-std::cos(yaw), std::sin(yaw), 0};  // eyeZ points at the camera
    }
    static double lin(double c) { return std::pow(c, 2.2); }
    void draw(const VrmSection& s, const SkinnedSection& k, const Mat& M, const Xform& W) {
        V3 L[3] = {norm(eyeZ * .7 + eyeX * -.5 + eyeY * .8), norm(eyeZ * -.6 + eyeX * .8 + eyeY * .5), norm(eyeZ * 1 + eyeX * .6 + eyeY * .1)}; double I[3] = {2.6, 1.6, .7};
        for (size_t t = 0; t < s.tris.size(); t += 3) {
            V3 p[3]; for (int e = 0; e < 3; e++) { V3 q = W.apply(k.pos[s.tris[t + e]]) - centre; p[e] = {dot(q, eyeX) * scale + w / 2.0, h / 2.0 - dot(q, eyeY) * scale, dot(q, eyeZ)}; }
            double ar = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y); if (std::fabs(ar) < 1e-9) continue;
            int x0 = std::max(0, (int)std::min({p[0].x, p[1].x, p[2].x})), x1 = std::min(w - 1, (int)std::max({p[0].x, p[1].x, p[2].x}) + 1), y0 = std::max(0, (int)std::min({p[0].y, p[1].y, p[2].y})), y1 = std::min(h - 1, (int)std::max({p[0].y, p[1].y, p[2].y}) + 1);
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
                double a = ((p[1].x - x) * (p[2].y - y) - (p[2].x - x) * (p[1].y - y)) / ar, c = ((p[2].x - x) * (p[0].y - y) - (p[0].x - x) * (p[2].y - y)) / ar, d = 1 - a - c; if (a < 0 || c < 0 || d < 0) continue;
                double zz = a * p[0].z + c * p[1].z + d * p[2].z; size_t i = (size_t)y * w + x; if (zz <= z[i]) continue;
                double f[3] = {a, c, d}, u = 0, v = 0; V3 N, T, B; for (int e = 0; e < 3; e++) { int q = s.tris[t + e]; u += s.verts[q].u * f[e]; v += s.verts[q].v * f[e]; N += k.nrm[q] * f[e]; T += k.tan[q] * f[e]; B += k.bitan[q] * f[e]; }
                u -= std::floor(u); v -= std::floor(v); auto tex = [&](const Bitmap& m) -> const uint8_t* { return &m.px[((size_t)std::min(m.h - 1, (int)(v * m.h)) * m.w + std::min(m.w - 1, (int)(u * m.w))) * 4]; };
                double al[3] = {1, 1, 1}, A = 1; if (M.color.w) { auto q = tex(M.color); for (int e = 0; e < 3; e++) al[e] = lin(q[e] / 255.0); A = q[3] / 255.0; } if (M.alpha && A < M.cutoff) continue;
                double ro = M.rough, oc = 1; if (M.normal.w) { auto q = tex(M.normal); N = T * ((q[0] / 127.5 - 1) * M.nscale) + B * ((q[1] / 127.5 - 1) * M.nscale) + N * (q[2] / 127.5 - 1); } if (M.orm.w) { auto q = tex(M.orm); ro *= q[1] / 255.0; oc = q[0] / 255.0; }
                N = norm(W.q.rot(N)); if (dot(N, eyeZ) < 0) N = N + eyeZ * (-2 * dot(N, eyeZ)); z[i] = (float)zz; double nv = std::max(.05, dot(N, eyeZ)), a2 = std::pow(std::max(.05, ro), 4); double out[3];
                for (int e = 0; e < 3; e++) { double base = al[e] * M.tint[e], f0 = .04 + (base - .04) * M.metal, dif = base * (1 - M.metal); double fr = f0 + (1 - f0) * std::pow(1 - nv, 5) * (1 - ro); out[e] = (dif * .45 + fr * .5) * oc + M.sheen * .25 * std::pow(1 - nv, 3) * (.3 + base);
                    for (int l = 0; l < 3; l++) { double nl = std::max(0.0, dot(N, L[l])); V3 H = norm(L[l] + eyeZ); double nh = std::max(0.0, dot(N, H)), dd = nh * nh * (a2 - 1) + 1, D = a2 / (3.1416 * dd * dd), kk = (ro + 1) * (ro + 1) / 8, G = 1 / ((nl * (1 - kk) + kk) * (nv * (1 - kk) + kk) * 4); out[e] += nl * I[l] * (dif / 3.1416 + D * G * (f0 + (1 - f0) * std::pow(1 - std::max(0.0, dot(H, eyeZ)), 5))); }
                    b.px[i * 4 + e] = (uint8_t)(255 * std::pow(clamp01(out[e] / (1 + out[e] * .25)), 1 / 2.2)); }
            }
        }
    }
};
inline std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
inline void save(const Bitmap& b, const std::string& p) { auto d = encodePng(b); std::ofstream(p, std::ios::binary).write((char*)d.data(), d.size()); }
inline Bitmap beside(const std::vector<Bitmap>& v) { Bitmap o; o.h = v[0].h; for (auto& b : v) o.w += b.w; o.px.resize((size_t)o.w * o.h * 4); int x = 0; for (auto& b : v) { for (int y = 0; y < o.h; y++) memcpy(&o.px[((size_t)y * o.w + x) * 4], &b.px[(size_t)y * b.w * 4], b.w * 4); x += b.w; } return o; }
