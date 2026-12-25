// Small math library. All avatar data is stored in Unreal component space:
// centimetres, X = character's left, Y = forward, Z = up (left handed).
#pragma once
#include <algorithm>
#include <cmath>
struct V3 {
    double x = 0, y = 0, z = 0;
    V3 operator+(V3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    V3 operator-(V3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    V3 operator*(double s) const { return {x * s, y * s, z * s}; }
    V3 operator-() const { return {-x, -y, -z}; }
    V3& operator+=(V3 b) { x += b.x; y += b.y; z += b.z; return *this; }
};
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a, V3 fallback = {0, 0, 1}) { double l = len(a); return l > 1e-9 ? a * (1 / l) : fallback; }
inline V3 lerp(V3 a, V3 b, double t) { return a + (b - a) * t; }
inline double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
inline double smooth01(double v) { v = clamp01(v); return v * v * (3 - 2 * v); }

struct Quat {
    double x = 0, y = 0, z = 0, w = 1;
    // (a*b) rotates by b first, then a.
    Quat operator*(Quat b) const {
        return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
                w * b.z + x * b.y - y * b.x + z * b.w, w * b.w - x * b.x - y * b.y - z * b.z};
    }
    Quat inv() const { return {-x, -y, -z, w}; }
    V3 rot(V3 v) const { V3 q{x, y, z}; V3 t = cross(q, v) * 2; return v + t * w + cross(q, t); }
};
inline Quat qnorm(Quat q) {
    double l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-9)) return {};
    return {q.x / l, q.y / l, q.z / l, q.w / l};
}
inline Quat axisAngle(V3 axis, double a) { axis = norm(axis); double s = std::sin(a / 2); return {axis.x * s, axis.y * s, axis.z * s, std::cos(a / 2)}; }
// Shortest rotation taking direction a to direction b.
inline Quat swing(V3 a, V3 b) {
    a = norm(a); b = norm(b);
    double d = dot(a, b);
    if (d < -0.999999) return axisAngle(norm(cross(std::fabs(a.x) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0}, a)), 3.14159265358979);
    V3 c = cross(a, b);
    return qnorm({c.x, c.y, c.z, 1 + d});
}
inline Quat nlerp(Quat a, Quat b, double t) {
    double s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t;
    return qnorm({a.x * (1 - t) + b.x * s, a.y * (1 - t) + b.y * s, a.z * (1 - t) + b.z * s, a.w * (1 - t) + b.w * s});
}
// Rotation whose columns are the orthonormal basis (f, s, f x s).
inline Quat basis(V3 f, V3 side) {
    f = norm(f); V3 u = norm(cross(f, side)); V3 s = cross(u, f);
    double m00 = f.x, m10 = f.y, m20 = f.z, m01 = s.x, m11 = s.y, m21 = s.z, m02 = u.x, m12 = u.y, m22 = u.z;
    double tr = m00 + m11 + m22; Quat q;
    if (tr > 0) { double S = std::sqrt(tr + 1) * 2; q = {(m21 - m12) / S, (m02 - m20) / S, (m10 - m01) / S, S / 4}; }
    else if (m00 > m11 && m00 > m22) { double S = std::sqrt(1 + m00 - m11 - m22) * 2; q = {S / 4, (m01 + m10) / S, (m02 + m20) / S, (m21 - m12) / S}; }
    else if (m11 > m22) { double S = std::sqrt(1 + m11 - m00 - m22) * 2; q = {(m01 + m10) / S, S / 4, (m12 + m21) / S, (m02 - m20) / S}; }
    else { double S = std::sqrt(1 + m22 - m00 - m11) * 2; q = {(m02 + m20) / S, (m12 + m21) / S, S / 4, (m10 - m01) / S}; }
    return qnorm(q);
}
struct Xform { Quat q; V3 p; V3 s{1, 1, 1};
    V3 apply(V3 v) const { return p + q.rot({v.x * s.x, v.y * s.y, v.z * s.z}); }
    V3 unapply(V3 v) const { V3 r = q.inv().rot(v - p); return {r.x / s.x, r.y / s.y, r.z / s.z}; }
};
