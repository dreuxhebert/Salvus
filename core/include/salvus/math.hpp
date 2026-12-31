// Small double-precision math kit. The physics never touches floats: at orbital
// distances a float can only resolve about half a metre.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace salvus {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(double s) { x *= s; y *= s; z *= s; return *this; }
};
inline Vec3 operator*(double s, const Vec3& v) { return v * s; }
inline double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(const Vec3& v, const Vec3& fallback = {0, 1, 0}) {
    const double l = length(v);
    return l > 1e-12 ? v / l : fallback;
}
// Part of v perpendicular to the unit vector n.
inline Vec3 reject(const Vec3& v, const Vec3& n) { return v - n * dot(v, n); }
inline Vec3 anyPerpendicular(const Vec3& n) {
    return normalize(std::abs(n.x) < 0.8 ? cross(n, {1, 0, 0}) : cross(n, {0, 0, 1}));
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, double t) { return a + (b - a) * t; }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double smoothstep(double a, double b, double x) {
    const double t = clamp((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}
inline double angleBetween(const Vec3& a, const Vec3& b) {
    return std::atan2(length(cross(a, b)), dot(a, b));
}

struct Quat {
    double w = 1, x = 0, y = 0, z = 0;
    Quat operator*(const Quat& o) const {
        return {w * o.w - x * o.x - y * o.y - z * o.z, w * o.x + x * o.w + y * o.z - z * o.y,
                w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w};
    }
    Quat conj() const { return {w, -x, -y, -z}; }
    Vec3 rotate(const Vec3& v) const {
        const Vec3 u{x, y, z};
        const Vec3 t = cross(u, v) * 2.0;
        return v + t * w + cross(u, t);
    }
    Vec3 unrotate(const Vec3& v) const { return conj().rotate(v); }
};
inline Quat normalize(const Quat& q) {
    const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return {q.w / l, q.x / l, q.y / l, q.z / l};
}
inline Quat axisAngle(const Vec3& axis, double angle) {
    const double s = std::sin(angle * 0.5);
    return {std::cos(angle * 0.5), axis.x * s, axis.y * s, axis.z * s};
}
inline Quat nlerp(const Quat& a, Quat b, double t) {
    if (a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z < 0) b = {-b.w, -b.x, -b.y, -b.z};
    return normalize(Quat{lerp(a.w, b.w, t), lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)});
}
// The shortest turn that brings unit vector a to unit vector b.
inline Quat fromTo(const Vec3& a, const Vec3& b) {
    const double d = dot(a, b);
    if (d < -0.999999) return axisAngle(anyPerpendicular(a), kPi);
    const Vec3 c = cross(a, b);
    return normalize(Quat{1 + d, c.x, c.y, c.z});
}
// Orientation whose +Y axis is `nose` and whose +Z axis is as close to `belly` as possible.
inline Quat lookAlong(const Vec3& nose, const Vec3& belly) {
    const Vec3 Y = normalize(nose);
    const Vec3 Z = normalize(reject(belly, Y), anyPerpendicular(Y));
    const Vec3 X = cross(Y, Z);
    const double tr = X.x + Y.y + Z.z;
    Quat q;
    if (tr > 0) {
        const double s = std::sqrt(tr + 1.0) * 2;
        q = {0.25 * s, (Y.z - Z.y) / s, (Z.x - X.z) / s, (X.y - Y.x) / s};
    } else if (X.x > Y.y && X.x > Z.z) {
        const double s = std::sqrt(1.0 + X.x - Y.y - Z.z) * 2;
        q = {(Y.z - Z.y) / s, 0.25 * s, (Y.x + X.y) / s, (Z.x + X.z) / s};
    } else if (Y.y > Z.z) {
        const double s = std::sqrt(1.0 + Y.y - X.x - Z.z) * 2;
        q = {(Z.x - X.z) / s, (Y.x + X.y) / s, 0.25 * s, (Z.y + Y.z) / s};
    } else {
        const double s = std::sqrt(1.0 + Z.z - X.x - Y.y) * 2;
        q = {(X.y - Y.x) / s, (Z.x + X.z) / s, (Z.y + Y.z) / s, 0.25 * s};
    }
    return normalize(q);
}

// splitmix64: tiny, and gives the same sequence on every compiler and OS, which
// std::uniform_real_distribution does not promise. Replays depend on that.
struct Rng {
    uint64_t state = 1;
    explicit Rng(uint64_t seed = 1) : state(seed) {}
    uint64_t next() {
        uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double uniform() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
    double range(double a, double b) { return a + (b - a) * uniform(); }
    int index(int n) { return int(uniform() * n); }
    bool chance(double p) { return uniform() < p; }
    Vec3 direction() {
        const double y = range(-1, 1), a = range(0, 2 * kPi), r = std::sqrt(1 - y * y);
        return {r * std::cos(a), y, r * std::sin(a)};
    }
};

}  // namespace salvus
