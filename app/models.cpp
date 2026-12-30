#include "models.hpp"

#include <cstring>
#include <utility>
#include "salvus/planet.hpp"

namespace salvus {
namespace {
const Paint kWhite{{222, 222, 222, 255}, 0.0f, 0.34f, kHull};
const Paint kTank{{222, 222, 222, 255}, 0.0f, 0.34f, kColdTank};
const Paint kBlack{{24, 24, 25, 255}, 0.05f, 0.40f, kHull};
const Paint kOrange{{244, 112, 24, 255}, 0.0f, 0.36f, kHull};
const Paint kSteel{{150, 152, 156, 255}, 0.9f, 0.32f, kPlain};
const Paint kDarkSteel{{62, 64, 68, 255}, 0.85f, 0.42f, kPlain};
const Paint kBellPaint{{128, 112, 100, 255}, 0.95f, 0.26f, kBell};
const Paint kTilePaint{{40, 41, 44, 255}, 0.0f, 0.6f, kTiles};
const Paint kGantry{{88, 94, 102, 255}, 0.25f, 0.55f, kSteelwork};
const Paint kAccent{{232, 108, 28, 255}, 0.1f, 0.5f, kSteelwork};
const Paint kGrey{{140, 142, 145, 255}, 0.1f, 0.7f, kSteelwork};
const Paint kConcretePaint{{158, 153, 144, 255}, 0.0f, 0.85f, kConcrete};
const Paint kBuilding{{196, 199, 203, 255}, 0.15f, 0.5f, kCladding};
const Paint kDarkWall{{58, 63, 71, 255}, 0.2f, 0.5f, kCladding};
const Paint kPlainWhite{{205, 207, 210, 255}, 0.1f, 0.45f, kSteelwork};
const Paint kDarkGlass{{14, 18, 24, 255}, 0.0f, 0.08f, kGlass};

Vec3 ring(double angle, double r, double y) { return {r * std::cos(angle), y, r * std::sin(angle)}; }
}  // namespace

void MeshBuilder::vertex(Vec3 p, Vec3 n, double u, double v, const Paint& k) {
    p = at_ + turn_.rotate(p);
    n = turn_.rotate(n);
    pos_.insert(pos_.end(), {float(p.x), float(p.y), float(p.z)});
    normal_.insert(normal_.end(), {float(n.x), float(n.y), float(n.z)});
    uv_.insert(uv_.end(), {float(u), float(v)});
    uv2_.insert(uv2_.end(), {k.metal, k.rough});
    color_.insert(color_.end(), {k.color.r, k.color.g, k.color.b, (unsigned char)k.surface});
}

void MeshBuilder::triangle(Vec3 a, Vec3 b, Vec3 c, const Paint& p) {
    const Vec3 n = normalize(cross(b - a, c - a));
    vertex(a, n, a.x + a.z, a.y, p); vertex(b, n, b.x + b.z, b.y, p); vertex(c, n, c.x + c.z, c.y, p);
}
void MeshBuilder::quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, const Paint& p) {
    triangle(a, b, c, p);
    triangle(a, c, d, p);
}

void MeshBuilder::revolve(const std::vector<Vector2>& o, const Paint& p, Vec3 origin, int sides, bool smooth) {
    for (size_t i = 0; i + 1 < o.size(); ++i) {
        auto slope = [&](size_t s) {  // outward normal of segment s in (r, y)
            const double dr = o[s + 1].x - o[s].x, dy = o[s + 1].y - o[s].y, l = std::max(1e-9, std::hypot(dr, dy));
            return Vec3{dy / l, -dr / l, 0};
        };
        Vec3 n0 = slope(i), n1 = n0;
        if (smooth && i > 0) n0 = normalize(n0 + slope(i - 1));
        if (smooth && i + 2 < o.size()) n1 = normalize(n1 + slope(i + 1));
        for (int s = 0; s < sides; ++s) {
            const double a0 = 2 * kPi * s / sides, a1 = 2 * kPi * (s + 1) / sides;
            const double u0 = a0 * 3, u1 = a1 * 3;  // metres around a 3 m radius hull
            const Vec3 p00 = origin + ring(a0, o[i].x, o[i].y), p10 = origin + ring(a1, o[i].x, o[i].y);
            const Vec3 p01 = origin + ring(a0, o[i + 1].x, o[i + 1].y), p11 = origin + ring(a1, o[i + 1].x, o[i + 1].y);
            const Vec3 n00 = ring(a0, n0.x, n0.y), n10 = ring(a1, n0.x, n0.y), n01 = ring(a0, n1.x, n1.y), n11 = ring(a1, n1.x, n1.y);
            vertex(p00, n00, u0, o[i].y, p); vertex(p01, n01, u0, o[i + 1].y, p); vertex(p11, n11, u1, o[i + 1].y, p);
            vertex(p00, n00, u0, o[i].y, p); vertex(p11, n11, u1, o[i + 1].y, p); vertex(p10, n10, u1, o[i].y, p);
        }
    }
}

void MeshBuilder::tube(Vec3 a, Vec3 b, double radius, const Paint& p, int sides, double radiusEnd) {
    if (radiusEnd < 0) radiusEnd = radius;
    const Vec3 d = normalize(b - a), x = anyPerpendicular(d), z = cross(d, x);
    const double len = length(b - a);
    for (int s = 0; s < sides; ++s) {
        const double a0 = 2 * kPi * s / sides, a1 = 2 * kPi * (s + 1) / sides;
        const Vec3 n0 = x * std::cos(a0) + z * std::sin(a0), n1 = x * std::cos(a1) + z * std::sin(a1);
        const Vec3 p0 = a + n0 * radius, p1 = a + n1 * radius, q0 = b + n0 * radiusEnd, q1 = b + n1 * radiusEnd;
        vertex(p0, n0, a0, 0, p); vertex(p1, n1, a1, 0, p); vertex(q1, n1, a1, len, p);
        vertex(p0, n0, a0, 0, p); vertex(q1, n1, a1, len, p); vertex(q0, n0, a0, len, p);
        triangle(b, q0, q1, p);
        triangle(a, p1, p0, p);
    }
}

void MeshBuilder::box(Vec3 c, Vec3 h, const Paint& p, double yaw) {
    const double cy = std::cos(yaw), sy = std::sin(yaw);
    auto at = [&](double x, double y, double z) { return c + Vec3{x * h.x * cy - z * h.z * sy, y * h.y, x * h.x * sy + z * h.z * cy}; };
    quad(at(1, -1, -1), at(1, 1, -1), at(1, 1, 1), at(1, -1, 1), p);
    quad(at(-1, -1, 1), at(-1, 1, 1), at(-1, 1, -1), at(-1, -1, -1), p);
    quad(at(-1, 1, -1), at(-1, 1, 1), at(1, 1, 1), at(1, 1, -1), p);
    quad(at(-1, -1, 1), at(-1, -1, -1), at(1, -1, -1), at(1, -1, 1), p);
    quad(at(-1, -1, 1), at(1, -1, 1), at(1, 1, 1), at(-1, 1, 1), p);
    quad(at(1, -1, -1), at(-1, -1, -1), at(-1, 1, -1), at(1, 1, -1), p);
}

void MeshBuilder::plate(const std::vector<Vector2>& o, Vec3 origin, Vec3 along, Vec3 out, double thick, const Paint& p) {
    const Vec3 n = normalize(cross(out, along));
    Vector2 mid{0, 0};
    for (const Vector2& v : o) { mid.x += v.x / o.size(); mid.y += v.y / o.size(); }
    for (double side : {1.0, -1.0}) {
        // The faces are shrunk a little, which gives thin leading edges.
        auto face = [&](const Vector2& v) {
            const double x = mid.x + (v.x - mid.x) * 0.9, y = mid.y + (v.y - mid.y) * 0.94;
            return origin + out * x + along * y + n * (side * thick * 0.5);
        };
        auto edge = [&](const Vector2& v) { return origin + out * v.x + along * v.y; };
        for (size_t i = 0; i < o.size(); ++i) {
            const Vector2 &a = o[i], &b = o[(i + 1) % o.size()];
            const Vec3 m = origin + out * mid.x + along * mid.y + n * (side * thick * 0.5);
            Vec3 fa = face(a), fb = face(b), ea = edge(a), eb = edge(b);
            // Wind each triangle so that it faces this side.
            if (dot(cross(fa - m, fb - m), n * side) < 0) { std::swap(fa, fb); std::swap(ea, eb); }
            triangle(m, fa, fb, p);
            quad(fa, ea, eb, fb, p);
        }
    }
}

void MeshBuilder::wing(const std::vector<Slice>& s, Vec3 origin, Vec3 out, const Paint& p) {
    const Vec3 up{0, 1, 0}, n = normalize(cross(out, up));
    constexpr int kSteps = 14;
    auto foil = [](double t) { return 2.6 * (0.2969 * std::sqrt(t) - 0.126 * t - 0.3516 * t * t + 0.2843 * t * t * t - 0.1036 * t * t * t * t); };
    auto at = [&](const Slice& k, int i, double side) {
        const double t = std::pow(double(i) / kSteps, 1.7);   // crowd points at the leading edge
        return origin + out * k.out + up * lerp(k.top, k.bottom, t) + n * (side * 0.5 * k.thick * foil(t));
    };
    for (size_t j = 0; j + 1 < s.size(); ++j) for (int i = 0; i < kSteps; ++i) for (double side : {1.0, -1.0}) {
        auto normal = [&](const Slice& k, const Slice& other, int q) {
            const Vec3 along = at(k, std::min(q + 1, kSteps), side) - at(k, std::max(q - 1, 0), side);
            const Vec3 across = at(other, q, side) - at(k, q, side);
            Vec3 v = normalize(cross(along, across), n * side);
            if (dot(v, n * side) < 0) v = -v;
            return q == 0 ? normalize(up + n * (side * 0.6)) : v;
        };
        const Vec3 a = at(s[j], i, side), b = at(s[j], i + 1, side), c = at(s[j + 1], i + 1, side), d = at(s[j + 1], i, side);
        const Vec3 na = normal(s[j], s[j + 1], i), nb = normal(s[j], s[j + 1], i + 1), nc = normal(s[j + 1], s[j], i + 1), nd = normal(s[j + 1], s[j], i);
        auto put = [&](Vec3 v, Vec3 m) { vertex(v, m, dot(v, out), v.y, p); };
        put(a, na); put(b, nb); put(c, nc); put(a, na); put(c, nc); put(d, nd);
    }
    const Slice& tip = s.back();
    for (int i = 0; i < kSteps; ++i) quad(at(tip, i, 1), at(tip, i + 1, 1), at(tip, i + 1, -1), at(tip, i, -1), p);
}

void MeshBuilder::pipe(const std::vector<Vec3>& pts, double radius, const Paint& p, int sides) {
    for (size_t i = 0; i + 1 < pts.size(); ++i) tube(pts[i], pts[i + 1], radius, p, sides);
}
void MeshBuilder::sagging(Vec3 a, Vec3 b, double sag, double radius, const Paint& p) {
    std::vector<Vec3> pts;
    for (int i = 0; i <= 12; ++i) { const double t = i / 12.0; pts.push_back(lerp(a, b, t) + Vec3{0, -4 * sag * t * (1 - t), 0}); }
    pipe(pts, radius, p, 6);
}

void MeshBuilder::sign(Vec3 centre, Vec3 right, Vec3 up, double height, const LogoPart& part) {
    const Vec3 n = cross(right, up), x = right * (height * part.aspect / 2), y = up * (height / 2);
    const Vec3 q[4] = {centre - x - y, centre + x - y, centre + x + y, centre - x + y};
    const float uv[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    Paint p = kWhite;
    p.surface = kLettering;
    for (int k : {0, 1, 2, 0, 2, 3}) vertex(q[k], n, part.u + part.w * uv[k][0], part.v + part.h * uv[k][1], p);
}

void MeshBuilder::hullSign(double centre, double radius, double y, double height, const LogoPart& part, bool up) {
    Paint p = kWhite;
    p.surface = kLettering;
    const double span = height * (up ? 1 / part.aspect : part.aspect) / radius;   // angle it covers
    const int n = 20;
    for (int i = 0; i < n; ++i) {
        // Seen from outside, the angle grows from right to left
        const double t0 = double(i) / n, t1 = double(i + 1) / n, a0 = centre + span * (0.5 - t0), a1 = centre + span * (0.5 - t1);
        auto put = [&](double a, double t, double h) {
            const double u = up ? h : t, v = up ? t : 1 - h;
            vertex(ring(a, radius, y + (h - 0.5) * height), ring(a, 1, 0), part.u + part.w * u, part.v + part.h * v, p);
        };
        put(a0, t0, 0); put(a1, t1, 0); put(a1, t1, 1);
        put(a0, t0, 0); put(a1, t1, 1); put(a0, t0, 1);
    }
}

void MeshBuilder::sphere(Vec3 c, double radius, const Paint& p, int rings, double lumps, uint64_t seed) {
    const int sides = rings * 2;
    std::vector<Vec3> pts;
    for (int i = 0; i <= rings; ++i) for (int j = 0; j < sides; ++j) {
        const double t = kPi * i / rings, a = 2 * kPi * j / sides;
        const Vec3 d{std::sin(t) * std::cos(a), std::cos(t), std::sin(t) * std::sin(a)};
        double r = radius;
        if (lumps > 0) {
            Rng g(seed);
            for (int k = 0; k < 14; ++k) { const Vec3 w = g.direction(); r += radius * lumps * g.range(-1, 1) * smoothstep(0.35, 0.95, dot(w, d)); }
        }
        pts.push_back(d * r);
    }
    auto at = [&](int i, int j) { return pts[size_t(i * sides + (j % sides))]; };
    for (int i = 0; i < rings; ++i) for (int j = 0; j < sides; ++j) {
        const Vec3 v[4] = {at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j)};
        if (lumps > 0) { quad(c + v[0], c + v[1], c + v[2], c + v[3], p); continue; }
        for (int k : {0, 1, 2, 0, 2, 3}) vertex(c + v[k], normalize(v[k]), v[k].x, v[k].y, p);
    }
}

void MeshBuilder::truss(Vec3 base, double height, double width, int bays, double beam, const Paint& p) {
    const double w = width / 2, dy = height / bays;
    const Vec3 legs[4] = {{-w, 0, -w}, {w, 0, -w}, {w, 0, w}, {-w, 0, w}};
    for (const Vec3& l : legs) tube(base + l, base + l + Vec3{0, height, 0}, beam, p, 6);
    for (int i = 0; i < bays; ++i) for (int s = 0; s < 4; ++s) {
        const Vec3 a = base + legs[s] + Vec3{0, i * dy, 0}, b = base + legs[(s + 1) % 4] + Vec3{0, i * dy, 0};
        const Vec3 up{0, dy, 0};
        tube(a + up, b + up, beam * 0.6, p, 5);
        tube(i % 2 ? a : b, (i % 2 ? b : a) + up, beam * 0.45, p, 5);
    }
}

Mesh MeshBuilder::upload() {
    Mesh m{};
    m.vertexCount = int(pos_.size() / 3);
    m.triangleCount = m.vertexCount / 3;
    auto copy = [](auto& v) {
        void* p = MemAlloc((unsigned int)(v.size() * sizeof(v[0])));
        std::memcpy(p, v.data(), v.size() * sizeof(v[0]));
        return p;
    };
    m.vertices = (float*)copy(pos_);
    m.normals = (float*)copy(normal_);
    m.texcoords = (float*)copy(uv_);
    m.texcoords2 = (float*)copy(uv2_);
    m.colors = (unsigned char*)copy(color_);
    UploadMesh(&m, false);
    *this = {};
    return m;
}

namespace {

std::vector<Vector2> bellOutline(float exit, float length) {
    // Inside and outside, so you can look up into it. y = 0 at the exit plane, hung from above.
    std::vector<Vector2> o;
    for (int i = 0; i <= 10; ++i) {
        const float t = i / 10.0f;
        o.push_back({exit * (0.30f + 0.70f * std::sqrt(1 - t) * (1 - 0.12f * t)), t * length});
    }
    return o;
}

Mesh bell(float exit, float len) {
    MeshBuilder b;
    std::vector<Vector2> out = bellOutline(exit, len);
    b.revolve(out, kBellPaint, {}, 40, true);
    std::vector<Vector2> in(out.rbegin(), out.rend());
    for (Vector2& v : in) v.x *= 0.94f;
    b.revolve(in, kBellPaint, {}, 40, true);
    b.revolve({{exit * 0.94f, 0}, {exit * 1.04f, 0.0f}, {exit * 1.04f, 0.09f}, {exit * 0.97f, 0.11f}}, kDarkSteel, {}, 40);
    // Stiffening hoops and the coolant manifold
    for (int i : {3, 5, 7}) {
        const Vector2 o = out[size_t(i)];
        b.revolve({{o.x, o.y - 0.03f}, {o.x + 0.035f, o.y - 0.015f}, {o.x + 0.035f, o.y + 0.015f}, {o.x, o.y + 0.03f}}, kDarkSteel, {}, 32);
    }
    b.revolve({{exit * 0.30f, len}, {exit * 0.44f, len + 0.05f}, {exit * 0.46f, len + 0.18f}, {exit * 0.34f, len + 0.28f}, {exit * 0.42f, len + 0.4f}, {exit * 0.42f, len + 0.9f}, {0, len + 0.9f}}, kSteel, {}, 24, true);
    // Turbopump and its plumbing
    const double r = exit;
    b.tube({r * 0.75, len + 0.1, 0}, {r * 0.75, len + 0.75, 0}, r * 0.22, kDarkSteel, 14);
    b.tube({-r * 0.62, len + 0.2, r * 0.2}, {-r * 0.62, len + 0.8, r * 0.2}, r * 0.15, kSteel, 12);
    b.pipe({{r * 0.75, len + 0.15, 0}, {r * 0.95, len * 0.75, 0}, {r * 0.80, len * 0.55, 0}}, r * 0.08, kSteel);
    b.pipe({{-r * 0.62, len + 0.3, r * 0.2}, {-r * 0.4, len + 0.5, r * 0.5}, {0, len + 0.3, r * 0.45}}, r * 0.07, kSteel);
    return b.upload();
}

// A patch of paint wrapped round the hull
void hullPatch(MeshBuilder& b, double a0, double a1, double radius, double y0, double y1, const Paint& p) {
    const int n = std::max(1, int((a1 - a0) / 0.09));
    for (int i = 0; i < n; ++i) {
        const double u = lerp(a0, a1, double(i) / n), v = lerp(a0, a1, double(i + 1) / n);
        const Vec3 q[4] = {ring(u, radius, y0), ring(u, radius, y1), ring(v, radius, y1), ring(v, radius, y0)};
        for (int k : {0, 1, 2, 0, 2, 3}) { const double a = k < 2 ? u : v; b.vertexAt(q[k], ring(a, 1, 0), a * 3, q[k].y, p); }
    }
}

Mesh boosterMesh() {
    MeshBuilder b;
    // Engine skirt with a fairing over each outer engine
    b.revolve({{2.98f, 0.35f}, {3.14f, 0.35f}, {3.16f, 0.6f}, {3.16f, 3.2f}, {3.0f, 4.2f}}, kBlack, {}, 72);
    b.revolve({{0, 1.4f}, {2.95f, 1.4f}}, kDarkSteel, {}, 48);
    b.revolve({{2.95f, 1.4f}, {2.95f, 0.35f}}, kDarkSteel, {}, 48);
    for (int i = 0; i < 8; ++i) {
        const double a = i * kPi / 4 + kPi / 8;
        b.tube(ring(a, 3.10, 0.45), ring(a, 3.0, 4.4), 0.20, kBlack, 12, 0.10);
    }
    b.revolve({{3.165f, 0.62f}, {3.175f, 0.62f}, {3.175f, 0.86f}, {3.165f, 0.86f}}, kBlack, {}, 72);
    // Tank sections; frost gathers on the lower one, which holds the cold propellant
    b.revolve({{3.0f, 4.2f}, {3.0f, 17.6f}}, kTank, {}, 96);
    b.revolve({{3.0f, 17.6f}, {3.0f, 21.0f}}, kWhite, {}, 96);
    b.revolve({{3.0f, 21.0f}, {3.0f, 39.6f}}, kTank, {}, 96);
    b.revolve({{3.0f, 39.6f}, {3.04f, 39.63f}, {3.04f, 40.02f}, {3.0f, 40.05f}}, kBlack, {}, 96);
    // Interstage, open at the top
    b.revolve({{3.0f, 40.05f}, {3.0f, 44.0f}, {2.9f, 44.0f}}, kBlack, {}, 96);
    b.revolve({{2.9f, 44.0f}, {2.9f, 40.3f}, {0, 41.4f}}, kDarkSteel, {}, 48);
    for (int i = 0; i < 48; ++i) b.box(ring(i * kPi / 24, 3.02, 42.0), {0.045, 1.75, 0.05}, kBlack, i * kPi / 24);
    for (int i = 0; i < 8; ++i) b.box(ring(i * kPi / 4 + 0.2, 3.04, 43.7), {0.08, 0.2, 0.22}, kSteel, i * kPi / 4 + 0.2);       // latches
    // Fins: four, swept, with a contrasting tip
    for (int i = 0; i < 4; ++i) {
        const double a = kPi / 4 + i * kPi / 2;
        const Vec3 out = ring(a, 1, 0);
        b.wing({{0, 0.3, 9.6, 0.62}, {0.6, 0.15, 8.0, 0.55}, {3.2, -0.55, 2.3, 0.30}}, out * 2.95, out, kBlack);
        b.wing({{3.2, -0.55, 2.3, 0.30}, {4.0, -0.80, 0.85, 0.16}}, out * 2.95, out, kWhite);
        b.tube(out * 2.98 + Vec3{0, 0.3, 0}, out * 2.98 + Vec3{0, 9.4, 0}, 0.34, kBlack, 14, 0.12);
    }
    // Pipe raceways and small details
    for (double a : {kPi / 2, -kPi / 2}) {
        b.box(ring(a, 3.08, 22.5), {0.16, 17.0, 0.30}, kBlack, a);
        b.wing({{0, 39.4, 41.0, 0.60}, {0.24, 39.4, 40.2, 0.55}}, ring(a, 3.0, 0), ring(a, 1, 0), kBlack);
        for (double y = 6.5; y < 39; y += 2.6) b.box(ring(a, 3.10, y), {0.17, 0.07, 0.40}, kDarkSteel, a);
        b.tube(ring(a + 0.16, 3.05, 5), ring(a + 0.16, 3.05, 39), 0.055, kSteel, 6);
        b.tube(ring(a - 0.16, 3.05, 5), ring(a - 0.16, 3.05, 39), 0.04, kSteel, 6);
    }
    for (int i = 0; i < 4; ++i) {
        const double a = i * kPi / 2 + 0.55;
        b.box(ring(a + 0.4, 3.02, 9.0), {0.05, 0.28, 0.22}, kSteel, a + 0.4);          // vents
    }
    // Roll marks: a checker round the top of the skirt
    for (int i = 0; i < 16; ++i) hullPatch(b, i * kPi / 8, (i + 0.5) * kPi / 8, 3.006, i % 2 ? 4.9 : 5.7, i % 2 ? 5.7 : 6.5, kBlack);
    for (double side : {0.0, kPi}) b.hullSign(side, 3.012, 23.2, 27.5, kLogo, true);
    return b.upload();
}

// The steering-jet pods, with a nozzle opposite each push
void jetPods(MeshBuilder& b, const Module& m, double size) {
    for (size_t i = 0; i < std::min<size_t>(12, m.jets.size()); i += 3) {
        const Vec3 pod = m.jets[i].pos;
        const double a = std::atan2(pod.z, pod.x);
        b.box(pod - ring(a, size * 1.2, 0), {size * 1.4, size * 2.4, size * 2.0}, kDarkSteel, a);
        for (size_t k = i; k < i + 3; ++k) {
            const Vec3 out = m.jets[k].push * -size;
            b.tube(pod + out * 0.4, pod + out * 2.6, size * 0.45, kBellPaint, 12, size * 0.8);
        }
    }
}

// One flap, hinged at x = z = 0, spread out to the +X or -X side
Mesh flapMesh(bool front, double s) {
    MeshBuilder b;
    const Vec3 out{s, 0, 0};
    if (front) {
        b.wing({{0, 13.95, 18.0, 0.44}, {0.35, 13.95, 17.4, 0.42}, {2.25, 14.0, 15.6, 0.20}}, {}, out, kTilePaint);
        b.wing({{2.25, 14.0, 15.6, 0.20}, {2.5, 14.0, 15.2, 0.10}}, {}, out, kWhite);
    } else {
        b.wing({{0, 0.85, 11.6, 0.60}, {0.45, 0.85, 10.3, 0.58}, {1.35, 0.85, 9.0, 0.52}, {4.25, 0.85, 3.7, 0.28}}, {}, out, kTilePaint);
        b.wing({{4.25, 0.85, 3.7, 0.28}, {4.6, 0.80, 2.9, 0.14}}, {}, out, kWhite);
    }
    return b.upload();
}

Mesh shipMesh() {
    MeshBuilder b;
    Paint hull = kWhite;
    hull.surface = kShipHull;
    b.revolve({{0, 1.0f}, {2.9f, 1.0f}}, kDarkSteel, {}, 48);
    b.revolve({{2.9f, 1.0f}, {2.9f, 0.05f}, {3.0f, 0.0f}}, kDarkSteel, {}, 48);
    b.revolve({{3.0f, 0.0f}, {3.0f, 17.2f}}, hull, {}, 96);
    // Shoulder narrowing to the capsule
    std::vector<Vector2> shoulder;
    for (int i = 0; i <= 14; ++i) {
        const float t = i / 14.0f;
        shoulder.push_back({3.0f - 0.78f * (t * t * (3 - 2 * t)), 17.2f + 4.8f * t});
    }
    b.revolve(shoulder, hull, {}, 96, true);
    b.revolve({{2.22f, 22.0f}, {0, 22.0f}}, kDarkSteel);
    for (float y : {15.6f, 1.2f}) b.revolve({{3.0f, y}, {3.025f, y + 0.03f}, {3.025f, y + 0.35f}, {3.0f, y + 0.38f}}, y > 5 ? kBlack : kBlack, {}, 96);
    // Hinge fairings; the flaps themselves are separate and turn about these
    for (double s : {1.0, -1.0}) {
        b.tube({s * 2.93, 0.8, 0.55}, {s * 2.93, 11.7, 0.55}, 0.34, kDarkSteel, 16, 0.14);
        b.tube({s * 2.93, 13.8, 0.5}, {s * 2.93, 18.1, 0.5}, 0.26, kDarkSteel, 16, 0.10);
        b.box({s * 1.25, 9.0, -2.78}, {0.10, 6.4, 0.10}, kDarkSteel);                  // bay door hinges
    }
    // Landing-thruster pods
    for (int i = 0; i < 4; ++i) {
        const double a = kPi / 4 + i * kPi / 2;
        b.tube(ring(a, 2.98, 0.35), ring(a, 2.98, 2.3), 0.52, kBlack, 18);
        b.tube(ring(a, 2.98, 2.3), ring(a, 2.86, 3.7), 0.52, kBlack, 18, 0.05);
    }
    // Cargo bay doors on the back
    b.box({0, 9.0, -2.97}, {1.18, 6.2, 0.06}, kDarkSteel);
    for (double x : {-0.585, 0.585}) for (double y : {4.95, 9.0, 13.05}) b.box({x, y, -3.02}, {0.55, 1.95, 0.05}, kWhite);
    jetPods(b, makeShip(), 0.12);
    b.sphere({0, 17.9, -2.9}, 0.30, kPlainWhite, 12);                                    // antenna
    b.tube({0.8, 17.0, -2.85}, {0.8, 17.6, -3.3}, 0.03, kSteel, 6);
    for (double a : {-kPi / 2 - 0.92, -kPi / 2 + 0.92}) b.hullSign(a, 3.012, 12.6, 2.9, kMark, false);
    return b.upload();
}

Mesh capsuleMesh() {
    MeshBuilder b;
    b.revolve({{2.2f, 0.35f}, {2.25f, 0.5f}, {2.24f, 0.65f}, {2.12f, 1.1f}}, kBlack, {}, 80, true);
    b.revolve({{2.12f, 1.1f}, {1.32f, 3.3f}}, kWhite, {}, 80);
    b.revolve({{2.13f, 1.1f}, {2.135f, 1.12f}, {2.085f, 1.26f}, {2.06f, 1.27f}}, kBlack, {}, 80);
    b.revolve({{1.32f, 3.3f}, {1.34f, 3.33f}, {1.20f, 3.68f}, {1.16f, 3.70f}}, kBlack, {}, 80);
    // The tunnel to the docking ring. A cap covers it for most of the flight
    b.revolve({{1.16f, 3.70f}, {0.92f, 3.74f}, {0.84f, 4.38f}, {0.80f, 4.46f}, {0.68f, 4.46f}, {0.66f, 3.95f}, {0, 3.95f}}, kSteel, {}, 56);
    b.revolve({{0, 3.965f}, {0.5f, 3.965f}}, kDarkSteel, {}, 32);
    for (double a : {0.5, kPi - 0.5}) b.tube(ring(a, 0.98, 3.75), ring(a, 0.98, 3.90), 0.09, kPlainWhite, 12);          // docking lights
    // Windows, set back in dark frames
    const double slope = std::atan2(2.12 - 1.32, 2.2);
    for (double a : {kPi / 2 - 1.15, kPi / 2 - 0.45, kPi / 2 + 0.45, kPi / 2 + 1.15}) {
        for (double face : {-1.0, 1.0}) {
            const double ang = face > 0 ? a : a + kPi;
            const Vec3 out = ring(ang, std::cos(slope), std::sin(slope)), side = ring(ang + kPi / 2, 1, 0), up = cross(side, out) * -1;
            const Vec3 c = ring(ang, 1.665, 2.35);
            Paint glass{{255, 214, 150, 255}, 0.0f, 0.08f, kWindow};
            const Vec3 u = dot(up, {0, 1, 0}) > 0 ? up : -up;
            const Vec3 q = c + out * 0.03, w = c + out * 0.015;
            b.quad(w - side * 0.32 - u * 0.40, w - side * 0.27 + u * 0.40, w + side * 0.27 + u * 0.40, w + side * 0.32 - u * 0.40, kBlack);
            b.quad(q - side * 0.21 - u * 0.29, q - side * 0.17 + u * 0.29, q + side * 0.17 + u * 0.29, q + side * 0.21 - u * 0.29, glass);
        }
    }
    // Hatch with a handle, on the side the walkway meets
    const Vec3 hc = ring(kPi + 0.0, 1.70, 2.25), ho = ring(kPi, std::cos(slope), std::sin(slope)), hs{0, 0, 1};
    const Vec3 hu = normalize(Vec3{0, 1, 0} - ho * ho.y);
    b.quad(hc + ho * 0.02 - hs * 0.46 - hu * 0.72, hc + ho * 0.02 - hs * 0.40 + hu * 0.72, hc + ho * 0.02 + hs * 0.40 + hu * 0.72, hc + ho * 0.02 + hs * 0.46 - hu * 0.72, kDarkSteel);
    b.quad(hc + ho * 0.03 - hs * 0.42 - hu * 0.68, hc + ho * 0.03 - hs * 0.36 + hu * 0.68, hc + ho * 0.03 + hs * 0.36 + hu * 0.68, hc + ho * 0.03 + hs * 0.42 - hu * 0.68, kWhite);
    // Four housings with a pair of escape engines in each, and steering jets between them
    for (const Engine& e : makeCapsule().engines) {
        const double a = std::atan2(e.pos.z, e.pos.x);
        b.tube(ring(a, 2.06, 0.42), ring(a, 1.80, 1.75), 0.27, kBlack, 20, 0.22);
        b.tube(ring(a, 1.80, 1.75), ring(a, 1.62, 2.45), 0.22, kBlack, 20, 0.03);
        b.tube(ring(a, 2.06, 0.42), ring(a, 2.09, 0.24), 0.16, kBellPaint, 16, 0.23);
    }
    jetPods(b, makeCapsule(), 0.07);
    return b.upload();
}

Mesh legMesh() {
    MeshBuilder b;
    b.tube({0, 0, 0}, {0, 4.6, 0}, 0.20, kDarkSteel, 10, 0.15);
    b.tube({0.35, 0.2, 0}, {0.05, 3.8, 0}, 0.10, kSteel, 8);
    b.tube({-0.35, 0.2, 0}, {-0.05, 3.8, 0}, 0.10, kSteel, 8);
    b.tube({0, 4.55, 0}, {0, 4.75, 0}, 0.62, kDarkSteel, 16, 0.5);
    return b.upload();
}

Mesh canopyMesh() {
    MeshBuilder b;
    const int gores = 24, rings = 8;
    const Paint a{{26, 26, 28, 255}, 0, 0.9f, kPlain}, c{{240, 240, 240, 255}, 0, 0.9f, kPlain};
    auto at = [&](int g, int r) {
        const double t = double(r) / rings * 1.45, ang = 2 * kPi * g / gores;
        const double puff = 1.0;
        return ring(ang, puff * std::sin(t + 0.12), 0.62 * std::cos(t + 0.12));
    };
    for (int g = 0; g < gores; ++g) for (int r = 0; r < rings; ++r) {
        const Paint& p = (g % 4 < 2) != (r == 5) ? a : c;
        // Bulge the middle of each gore
        const Vec3 m0 = lerp(at(g, r), at(g + 1, r), 0.5) * 1.035, m1 = lerp(at(g, r + 1), at(g + 1, r + 1), 0.5) * 1.035;
        b.quad(at(g, r), at(g, r + 1), m1, m0, p);
        b.quad(m0, m1, at(g + 1, r + 1), at(g + 1, r), p);
        b.quad(m0, m1, at(g, r + 1), at(g, r), p);
        b.quad(at(g + 1, r), at(g + 1, r + 1), m1, m0, p);
    }
    return b.upload();
}

Mesh linesMesh() {
    MeshBuilder b;
    for (int g = 0; g < 24; g += 2) b.tube(ring(2 * kPi * g / 24, 1.0, 0.0), {0, -3, 0}, 0.006, {{210, 205, 195, 255}, 0, 0.9f, kPlain}, 3);
    return b.upload();
}

const Paint kWarmLamp{{255, 214, 160, 255}, 0, 0.5f, kLamp}, kBeacon{{255, 40, 24, 255}, 0, 0.5f, kLamp};

}  // namespace

void railing(MeshBuilder& b, Vec3 c, double hx, double hz) {
    const Vec3 k[4] = {{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}};
    for (int i = 0; i < 4; ++i) {
        const Vec3 p = c + k[i], q = c + k[(i + 1) % 4];
        for (double y : {0.55, 1.1}) b.tube(p + Vec3{0, y, 0}, q + Vec3{0, y, 0}, 0.035, kGantry, 4);
        for (int s = 0; s < 5; ++s) { const Vec3 m = lerp(p, q, s / 5.0); b.tube(m, m + Vec3{0, 1.1, 0}, 0.035, kGantry, 4); }
    }
}
void vehicle(MeshBuilder& b, Vec3 at, double yaw, Wheels kind, Color c) {
    const Paint body{c, 0.2f, 0.35f, kPlain}, tyre{{18, 18, 20, 255}, 0, 0.9f, kPlain}, glass = {{20, 26, 32, 255}, 0, 0.1f, kPlain};
    const Vec3 f{std::cos(yaw), 0, std::sin(yaw)}, s{-std::sin(yaw), 0, std::cos(yaw)};
    auto put = [&](double x, double y, double z, Vec3 h, const Paint& p) { b.box(at + f * x + s * z + Vec3{0, y, 0}, h, p, yaw); };
    const double len = kind == Wheels::Car ? 2.2 : 4.6, wide = kind == Wheels::Car ? 0.92 : 1.25, wheel = kind == Wheels::Car ? 0.34 : 0.52;
    if (kind == Wheels::Car) { put(0, 0.75, 0, {2.2, 0.38, 0.92}, body); put(-0.2, 1.28, 0, {1.15, 0.28, 0.80}, glass); put(-0.2, 1.56, 0, {1.0, 0.05, 0.74}, body); }
    else {
        put(3.4, 1.75, 0, {1.15, 1.1, 1.2}, body); put(4.3, 2.15, 0, {0.28, 0.45, 1.1}, glass);
        if (kind == Wheels::Truck) put(-1.3, 2.0, 0, {3.3, 1.35, 1.25}, kPlainWhite);
        else b.tube(at + f * -4.4 + Vec3{0, 2.0, 0}, at + f * 1.8 + Vec3{0, 2.0, 0}, 1.15, kSteel, 20);
        put(-0.4, 0.75, 0, {4.4, 0.18, 1.1}, tyre);
    }
    for (double x : {-0.62, 0.62}) for (double z : {-1.0, 1.0})
        b.tube(at + f * (x * len) + s * (z * wide) + Vec3{0, wheel, 0}, at + f * (x * len) + s * (z * (wide - 0.25)) + Vec3{0, wheel, 0}, wheel, tyre, 14);
}

namespace {

// A big block with its front turned to `yaw` (0 faces south) and the logo across it
void hallWithSign(MeshBuilder& b, Vec3 at, double yaw, Vec3 half, double signHeight) {
    const Vec3 right{std::cos(yaw), 0, std::sin(yaw)}, front{-std::sin(yaw), 0, std::cos(yaw)}, up{0, 1, 0};
    auto put = [&](double x, double y, double z, Vec3 h, const Paint& p) { b.box(at + right * x + up * y + front * z, h, p, yaw); };
    put(0, half.y, 0, half, kBuilding);
    put(0, 3, 0, {half.x + 0.25, 3, half.z + 0.25}, kDarkWall);
    put(0, half.y * 2 - 1.6, 0, {half.x + 0.25, 1.8, half.z + 0.25}, kDarkWall);
    put(0, half.y * 2 + 0.4, 0, {half.x + 0.7, 0.4, half.z + 0.7}, kDarkSteel);
    for (int k = 0; k < 4; ++k) put(half.x * (-0.7 + 0.45 * k), half.y * 2 + 2, k % 2 ? 4 : -5, {3.2, 1.6, 2.4}, kGrey);
    const double door = half.y * 0.46;
    for (double x : {-0.62, 0.0, 0.62}) {                                  // roller doors with lamps over them
        put(half.x * x, door, half.z + 0.2, {half.x * 0.22, door, 0.3}, kDarkWall);
        for (int k = 1; k < 7; ++k) put(half.x * x, door * 2 * k / 7, half.z + 0.55, {half.x * 0.22, 0.12, 0.1}, kGrey);
        put(half.x * x, door * 2 + 1.3, half.z + 0.5, {2.2, 0.3, 0.4}, kWarmLamp);
    }
    b.sign(at + up * (half.y * 1.44) + front * (half.z + 0.12), right, up, signHeight, kLogo);
}
void officeTower(MeshBuilder& b, Vec3 at, double yaw, Vec3 half) {
    const Vec3 right{std::cos(yaw), 0, std::sin(yaw)}, front{-std::sin(yaw), 0, std::cos(yaw)}, up{0, 1, 0};
    auto put = [&](double x, double y, double z, Vec3 h, const Paint& p) { b.box(at + right * x + up * y + front * z, h, p, yaw); };
    put(0, half.y, 0, half, kDarkGlass);
    for (double y = 0; y < half.y * 2; y += 4) put(0, y + 0.45, 0, {half.x + 0.3, 0.45, half.z + 0.3}, kPlainWhite);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) put(x * half.x, half.y, z * half.z, {0.7, half.y, 0.7}, kPlainWhite);
    put(0, half.y * 2 + 6, 0, {half.x + 0.3, 6, half.z + 0.3}, kPlainWhite);     // crown carrying the mark
    b.sign(at + up * (half.y * 2 + 6) + front * (half.z + 0.42), right, up, 9.6, kMark);
    b.sign(at + up * (half.y * 2 + 6) + right * (half.x + 0.42), -front, up, 9.6, kMark);
    b.tube(at + up * (half.y * 2 + 12), at + up * (half.y * 2 + 26), 0.25, kGrey, 8, 0.05);
    b.box(at + up * (half.y * 2 + 26), {0.35, 0.35, 0.35}, kBeacon);
}

Mesh siteMesh() {
    MeshBuilder b;
    // Launch mount: a heavy concrete table with a hole through it over a flame deflector
    for (int i = 0; i < 4; ++i) {
        const double a = kPi / 4 + i * kPi / 2;
        const Vec3 o = ring(a, 1, 0);
        b.box(o * 8.1 + Vec3{0, 1.9, 0}, {1.5, 1.9, 1.5}, kConcretePaint, a);
        b.tube(o * 9.4 + Vec3{0, 0, 0}, o * 6.4 + Vec3{0, 4.2, 0}, 0.55, kGantry, 12);
        b.box(ring(a, 4.0, 6.45), {0.75, 0.55, 0.40}, kDarkSteel, a);                   // hold-down clamps
        b.box(ring(a, 4.9, 6.35), {0.35, 0.9, 0.55}, kAccent, a);
    }
    b.revolve({{3.75f, 3.8f}, {9.6f, 3.8f}, {9.9f, 4.1f}, {9.9f, 5.0f}, {9.4f, 5.3f}, {5.9f, 5.3f}}, kConcretePaint, {}, 8);
    b.revolve({{3.75f, 3.8f}, {5.9f, 5.3f}, {5.9f, 6.0f}, {3.7f, 6.0f}, {3.7f, 3.8f}}, kDarkSteel, {}, 48);
    for (double s : {1.0, -1.0}) {                                                      // wedge that splits the flame
        b.quad({0, 3.4, -4.6}, {0, 3.4, 4.6}, {s * 6.5, 0.05, 4.6}, {s * 6.5, 0.05, -4.6}, kDarkSteel);
        b.triangle({0, 3.4, s * 4.6}, {-6.5, 0, s * 4.6}, {6.5, 0, s * 4.6}, kConcretePaint);
        b.box({0, 1.6, s * 11.5}, {15, 1.6, 0.5}, kConcretePaint);                      // blast walls
        // Water that quietens the launch
        b.pipe({{s * 26, 0.9, 17}, {s * 13, 0.9, 13}, {s * 11.5, 4.5, 6}, {s * 9.6, 5.7, 2}}, 0.42, kSteel, 12);
        for (int k = 0; k < 4; ++k) b.tube(ring(s * (0.35 + k * 0.42) + (s < 0 ? kPi : 0), 6.2, 5.9), ring(s * (0.35 + k * 0.42) + (s < 0 ? kPi : 0), 5.0, 6.7), 0.16, kSteel, 8);
    }
    // Service tower
    const Vec3 tower{-17, 0, 0};
    b.box(tower + Vec3{0, 1, 0}, {6.8, 1, 6.8}, kConcretePaint);
    b.truss(tower + Vec3{0, 2, 0}, 84, 8.6, 14, 0.36, kGantry);
    b.box(tower + Vec3{-1.6, 43, 1.6}, {1.5, 41, 1.5}, kDarkWall);                      // lift shaft
    b.box(tower + Vec3{-3.1, 43, -2.6}, {0.7, 41, 0.35}, kPlainWhite);                  // cable tray
    for (double z : {-3.2, -2.7, -2.2}) b.tube(tower + Vec3{3.3, 2, z}, tower + Vec3{3.3, 80, z}, 0.16, z < -3 ? kAccent : kSteel, 8);
    for (int i = 1; i <= 7; ++i) {
        const Vec3 deck = tower + Vec3{0, 2.0 + 12 * i, 0};
        b.box(deck, {4.9, 0.12, 4.9}, kDarkSteel);
        railing(b, deck + Vec3{0, 0.1, 0}, 4.85, 4.85);
    }
    for (int i = 0; i < 14; ++i) {                                                      // stairs
        const double y = 2.1 + 6 * i, z = i % 2 ? 1 : -1;
        const Vec3 p = tower + Vec3{1.2, y, -z * 3.4}, q = tower + Vec3{1.2, y + 6, z * 3.4};
        for (double x : {0.0, 1.0}) b.tube(p + Vec3{x, 0, 0}, q + Vec3{x, 0, 0}, 0.09, kGantry, 5);
        for (int k = 1; k < 16; ++k) b.box(lerp(p, q, k / 16.0) + Vec3{0.5, 0, 0}, {0.5, 0.03, 0.14}, kDarkSteel);
        b.box(q + Vec3{0.5, 0, z * 0.5}, {0.6, 0.06, 0.6}, kDarkSteel);
    }
    for (int i = 0; i < 14; ++i) for (double s : {-1.0, 1.0}) {
        b.box(tower + Vec3{4.45, 7.4 + 6 * i, s * 4.45}, {0.10, 0.45, 0.10}, kWarmLamp);
        if (i % 2) b.box(tower + Vec3{-4.45, 7.4 + 6 * i, s * 4.45}, {0.10, 0.45, 0.10}, kWarmLamp);
    }
    b.box(tower + Vec3{0, 87.2, 0}, {5.0, 1.1, 5.0}, kAccent);
    railing(b, tower + Vec3{0, 88.3, 0}, 4.9, 4.9);
    b.box(tower + Vec3{-2.2, 90.2, 1.8}, {1.9, 1.9, 2.0}, kDarkWall);
    // Crane on top
    b.tube(tower + Vec3{1.5, 88, -1}, tower + Vec3{1.5, 95, -1}, 0.7, kAccent, 14);
    const Vec3 jib = tower + Vec3{1.5, 95, -1}, dir = normalize(Vec3{0.45, 0.16, -0.9});
    for (double s : {-0.6, 0.6}) b.tube(jib + Vec3{s, 0, 0} - dir * 6, jib + Vec3{s, 0, 0} + dir * 23, 0.12, kAccent, 6);
    b.tube(jib + Vec3{0, 1.2, 0} - dir * 5, jib + Vec3{0, 1.2, 0} + dir * 21, 0.12, kAccent, 6);
    for (int k = -5; k < 22; ++k) { b.tube(jib + dir * k + Vec3{k % 2 ? 0.6 : -0.6, 0, 0}, jib + dir * (k + 1) + Vec3{0, 1.2, 0}, 0.05, kAccent, 4); b.tube(jib + dir * k + Vec3{0, 1.2, 0}, jib + dir * (k + 1) + Vec3{k % 2 ? 0.6 : -0.6, 0, 0}, 0.05, kAccent, 4); }
    b.box(jib - dir * 5.5, {1.1, 0.9, 1.0}, kConcretePaint);
    b.tube(jib + dir * 21, jib + dir * 21 - Vec3{0, 9, 0}, 0.04, kDarkSteel, 4);
    b.tube(tower + Vec3{-3.6, 88, -3.6}, tower + Vec3{-3.6, 108, -3.6}, 0.20, kGrey, 8, 0.05);
    b.box(tower + Vec3{-3.6, 108.2, -3.6}, {0.35, 0.35, 0.35}, kBeacon);
    // Umbilical arms, stopping just short of the hull, with slack hoses
    for (double y : {14.0, 32.0, 53.0}) {
        for (double z : {-0.9, 0.9}) {
            for (double h : {0.0, 1.8}) b.tube(tower + Vec3{4.2, y + h, z}, {-4.6, y + h, z}, 0.15, kGantry, 6);
            for (int k = 0; k < 4; ++k) b.tube({-12.6 + 2 * k, y + (k % 2) * 1.8, z}, {-10.6 + 2 * k, y + (1 - k % 2) * 1.8, z}, 0.08, kGantry, 5);
        }
        for (int k = 0; k < 5; ++k) b.box({-12.0 + 1.7 * k, y + 0.05, 0}, {0.75, 0.04, 0.85}, kDarkSteel);
        b.box({-4.45, y + 0.9, 0}, {0.35, 1.25, 1.3}, kAccent);
        b.tube(tower + Vec3{4.2, y + 0.9, 0.3}, {-4.4, y + 0.9, 0.3}, 0.30, kSteel, 12);
        for (double z : {-0.5, 0.0, 0.5}) b.sagging(tower + Vec3{4.3, y - 0.3, z}, {-3.2, y + 0.4, z * 0.6}, 1.5 + std::abs(z), 0.09, z == 0 ? kAccent : Paint{{26, 26, 28, 255}, 0, 0.7f, kPlain});
    }
    // Lightning masts, joined by wires
    const Vec3 masts[4] = {{38, 0, 38}, {38, 0, -38}, {-48, 0, -30}, {-48, 0, 30}};
    for (int i = 0; i < 4; ++i) {
        const Vec3 at = masts[i];
        b.box(at + Vec3{0, 0.6, 0}, {2.2, 0.6, 2.2}, kConcretePaint);
        b.truss(at, 78, 2.6, 26, 0.13, kGrey);
        b.tube(at + Vec3{0, 78, 0}, at + Vec3{0, 112, 0}, 0.3, kPlainWhite, 10, 0.06);
        for (double y : {78.4, 40.0}) b.box(at + Vec3{y > 50 ? 0 : 1.4, y, 0}, {0.3, 0.3, 0.3}, kBeacon);
        b.sagging(at + Vec3{0, 111, 0}, masts[(i + 1) % 4] + Vec3{0, 111, 0}, 5, 0.035, kDarkSteel);
    }
    // Floodlights; the light itself is floodLight() in common.glsl
    for (Vec3 at : {Vec3{60, 0, 48}, Vec3{60, 0, -48}, Vec3{-64, 0, 56}, Vec3{-64, 0, -56}}) {
        b.truss(at, 22, 1.6, 8, 0.1, kGrey);
        const double yaw = std::atan2(-at.z, -at.x);
        const Vec3 side{-std::sin(yaw), 0, std::cos(yaw)}, front{std::cos(yaw), 0, std::sin(yaw)};
        b.box(at + Vec3{0, 23.4, 0}, {0.25, 1.5, 2.6}, kDarkSteel, yaw);
        for (int k = -1; k <= 1; ++k) for (int r = 0; r < 2; ++r) b.box(at + side * (k * 1.6) + front * 0.35 + Vec3{0, 22.8 + r * 1.3, 0}, {0.10, 0.42, 0.55}, kWarmLamp, yaw);
    }
    // Tank farm
    const Vec3 farm{-140, 0, 95};
    const Paint cryo{{212, 215, 219, 255}, 0.1f, 0.35f, kColdTank};
    for (int i = 0; i < 5; ++i) {
        const Vec3 at = farm + Vec3{-32.0 + i * 15, 0, -14};
        b.revolve({{5.5f, 0}, {5.5f, 1.0f}, {5.2f, 1.0f}}, kConcretePaint, at, 32);
        b.revolve({{5.2f, 1}, {5.2f, 22}, {5.0f, 23.4f}, {4.4f, 24.6f}, {3.2f, 25.5f}, {1.6f, 25.95f}, {0, 26}}, cryo, at, 48, true);
        for (float y : {7.0f, 14.0f, 21.0f}) b.revolve({{5.2f, y}, {5.32f, y + 0.05f}, {5.32f, y + 0.30f}, {5.2f, y + 0.35f}}, y == 14.0f ? kOrange : kGrey, at, 48);
        for (double z : {-0.3, 0.3}) b.tube(at + Vec3{z, 0, -5.55}, at + Vec3{z, 25, -5.0}, 0.05, kGantry, 5);
        for (int k = 0; k < 40; ++k) b.tube(at + Vec3{-0.3, 1 + k * 0.6, -5.5}, at + Vec3{0.3, 1 + k * 0.6, -5.5}, 0.03, kGantry, 4);
        b.pipe({at + Vec3{5.6, 25, 0}, at + Vec3{5.8, 1.6, 0}, at + Vec3{5.8, 1.6, 9}}, 0.22, kSteel);
        railing(b, at + Vec3{0, 25.6, 0}, 1.6, 1.6);
    }
    for (int i = 0; i < 3; ++i) {
        const Vec3 at = farm + Vec3{-24.0 + i * 24, 9.5, 17};
        b.sphere(at, 7.2, {{214, 216, 219, 255}, 0.05f, 0.35f, kPlain}, 36);
        b.revolve({{7.2f, -0.25f}, {7.4f, -0.2f}, {7.4f, 0.2f}, {7.2f, 0.25f}}, kGrey, at, 64);
        for (int k = 0; k < 10; ++k) {
            const double a = k * kPi / 5;
            b.tube(at + ring(a, 7.1, -9.5), at + ring(a, 7.1, 0.2), 0.26, kGrey, 10);
            b.tube(at + ring(a, 7.1, -8.5), at + ring(a + kPi / 5, 7.1, -2), 0.07, kGrey, 5);
        }
        railing(b, at + Vec3{0, 7.1, 0}, 1.3, 1.3);
    }
    for (double z : {-3.0, -1.5, 0.0}) b.tube(farm + Vec3{44, 1.6, z}, {-12, 1.6, 12 + z}, z == 0 ? 0.42 : 0.30, z == -1.5 ? kPlainWhite : kSteel, 12);
    for (int k = 0; k < 14; ++k) { const Vec3 at = lerp(farm + Vec3{44, 0, -1.5}, Vec3{-12, 0, 10.5}, k / 13.0); b.box(at + Vec3{0, 0.6, 0}, {0.18, 0.6, 2.2}, kGantry); }
    for (int k = 0; k < 4; ++k) b.box(farm + Vec3{-36.0 + 24 * k, 1.7, 30}, {4.5, 1.7, 2.4}, k % 2 ? kDarkWall : kBuilding);
    // Assembly hall
    const Vec3 hall{-370, 0, -215};
    b.box(hall + Vec3{0, 42, 0}, {34, 42, 28}, kBuilding);
    b.box(hall + Vec3{0, 80.4, 0}, {34.25, 4.2, 28.25}, kDarkWall);
    b.box(hall + Vec3{0, 5, 0}, {34.25, 5, 28.25}, kDarkWall);
    b.box(hall + Vec3{0, 75.4, 0}, {34.4, 0.7, 28.4}, Paint{{240, 100, 30, 255}, 0, 0.6f, kPlain});
    b.box(hall + Vec3{0, 84.9, 0}, {34.8, 0.4, 28.8}, kDarkSteel);
    b.box(hall + Vec3{34.3, 35, 0}, {0.5, 35, 10}, kDarkWall);                         // the big door
    for (int k = 0; k < 8; ++k) b.box(hall + Vec3{34.9, 4.4 + k * 8.75, 0}, {0.15, 0.25, 10}, kGrey);
    for (double s : {-1.0, 1.0}) { b.box(hall + Vec3{34.9, 35, s * 10.4}, {0.6, 35.5, 0.5}, kAccent); b.box(hall + Vec3{35.2, 71.5, s * 14}, {0.3, 0.4, 1.2}, kWarmLamp); }
    b.sign(hall + Vec3{0, 58, 28.35}, {1, 0, 0}, {0, 1, 0}, 10, kLogo);
    for (double z : {-19.5, 19.5}) b.sign(hall + Vec3{34.35, 58, z}, {0, 0, -1}, {0, 1, 0}, 14, kMark);
    for (int k = 0; k < 5; ++k) b.box(hall + Vec3{-26.0 + k * 13, 86.4, k % 2 ? -12.0 : 10.0}, {3, 1.4, 2.4}, kGrey);
    b.box(hall + Vec3{-4, 9, 48}, {40, 9, 18}, kBuilding);
    b.box(hall + Vec3{-4, 12, 66.15}, {36, 1.6, 0.2}, kDarkGlass);
    b.box(hall + Vec3{-4, 5, 66.15}, {36, 1.6, 0.2}, kDarkGlass);
    b.box(hall + Vec3{-4, 18.3, 48}, {40.4, 0.3, 18.4}, kDarkSteel);
    // Integration building and offices, north of the pad. Their yard is painted in sky.fs.
    hallWithSign(b, {4, 0, -236}, 0.22, {46, 30, 24}, 13);
    officeTower(b, {84, 0, -232}, 0.10, {13, 24, 12});
    // Arched hangars
    for (int i = 0; i < 3; ++i) {
        const Vec3 at = hall + Vec3{78.0 + i * 34, 0, -14};
        const int n = 16;
        for (int k = 0; k < n; ++k) {
            const double a0 = kPi * k / n, a1 = kPi * (k + 1) / n;
            auto arch = [&](double a, double z) { return at + Vec3{-14.5 * std::cos(a), 13.5 * std::pow(std::sin(a), 0.8), z}; };
            b.quad(arch(a0, -24), arch(a1, -24), arch(a1, 24), arch(a0, 24), i == 1 ? kDarkWall : kBuilding);
            for (double z : {-24.0, 24.0}) b.triangle(at + Vec3{0, 0, z}, arch(a0, z), arch(a1, z), kBuilding);
        }
        b.box(at + Vec3{0, 4.6, 24.1}, {8.5, 4.6, 0.15}, kDarkWall);
        b.box(at + Vec3{0, 10.4, 24.3}, {1.6, 0.25, 0.2}, kWarmLamp);
    }
    // Control building looking at the pad
    const Vec3 control{-560, 0, 300};
    b.box(control + Vec3{0, 5, 0}, {22, 5, 12}, kPlainWhite);
    for (double y : {3.0, 7.2}) b.box(control + Vec3{0.1, y, 0}, {22.0, 1.1, 12.1}, kDarkGlass);
    b.box(control + Vec3{0, 10.3, 0}, {23, 0.35, 13}, kDarkSteel);
    b.box(control + Vec3{6, 13.6, 0}, {10, 3.2, 9}, kDarkWall);
    b.box(control + Vec3{6.3, 14.2, 0}, {10.0, 1.3, 9.1}, kDarkGlass);
    b.box(control + Vec3{6, 17.1, 0}, {11, 0.3, 10}, kDarkSteel);
    b.sign(control + Vec3{-13.4, 5.1, -12.25}, {-1, 0, 0}, {0, 1, 0}, 1.7, kLogo);
    // Tracking dishes
    for (Vec3 at : {Vec3{-600, 0, 262}, Vec3{-612, 0, 330}}) {
        b.tube(at, at + Vec3{0, 7, 0}, 1.4, kPlainWhite, 16, 0.8);
        const Vec3 look = normalize(Vec3{0.75, 0.55, -0.35}), e1 = anyPerpendicular(look), e2 = cross(look, e1), c = at + Vec3{0, 8.5, 0};
        for (int k = 0; k < 5; ++k) for (int j = 0; j < 28; ++j) {
            auto dish = [&](int r, int q) { const double R = r * 1.3, a = 2 * kPi * q / 28; return c + e1 * (R * std::cos(a)) + e2 * (R * std::sin(a)) + look * (R * R * 0.055); };
            b.quad(dish(k, j), dish(k + 1, j), dish(k + 1, j + 1), dish(k, j + 1), kPlainWhite);
        }
        for (int k = 0; k < 3; ++k) b.tube(c + (e1 * std::cos(k * 2.094) + e2 * std::sin(k * 2.094)) * 5 + look * 1.4, c + look * 5, 0.07, kGrey, 5);
        b.box(c + look * 5, {0.4, 0.4, 0.4}, kDarkSteel);
    }
    // Water tower
    const Vec3 water{70, 0, -85};
    for (int k = 0; k < 6; ++k) {
        b.tube(water + ring(k * kPi / 3, 6.5, 0), water + ring(k * kPi / 3, 4.4, 39), 0.4, kPlainWhite, 12);
        for (int j = 0; j < 3; ++j) b.tube(water + ring(k * kPi / 3, 6.5 - 0.7 * j, 13.0 * j + 0.5), water + ring((k + 1) * kPi / 3, 5.8 - 0.7 * j, 13.0 * j + 13), 0.09, kGrey, 5);
    }
    std::vector<Vector2> bulb;
    for (int i = 0; i <= 18; ++i) { const double a = -kPi / 2 + kPi * i / 18; bulb.push_back({float(7.4 * std::cos(a)), float(46 + 8.6 * std::sin(a))}); }
    b.revolve(bulb, {{222, 224, 226, 255}, 0.05f, 0.35f, kPlain}, water, 56, true);
    b.revolve({{7.42f, 45.2f}, {7.5f, 45.3f}, {7.5f, 46.7f}, {7.42f, 46.8f}}, kOrange, water, 56);
    b.tube(water, water + Vec3{0, 39, 0}, 1.0, kPlainWhite, 16);
    b.box(water + Vec3{0, 55, 0}, {0.3, 0.4, 0.3}, kBeacon);
    // Fence round the ring road, street lamps and parked vehicles
    for (int i = 0; i < 180; ++i) {
        const double a = i * kPi / 90;
        if (std::abs(std::remainder(a - std::atan2(-120.0, -330.0), 2 * kPi)) < 0.08 || std::abs(a - 1.5 * kPi) < 0.08) continue;   // gates
        const Vec3 p = ring(a, 140, 0), q = ring(a + kPi / 90, 140, 0);
        b.tube(p, p + Vec3{0, 2.4, 0}, 0.06, kGrey, 5);
        for (double y : {0.3, 1.2, 2.2}) b.tube(p + Vec3{0, y, 0}, q + Vec3{0, y, 0}, 0.022, kGrey, 3);
    }
    auto lamps = [&](Vec3 p, Vec3 q, double off) {
        const Vec3 d = normalize(q - p), s = Vec3{-d.z, 0, d.x} * off;
        for (double t = 25; t < length(q - p); t += 45) {
            const Vec3 at = p + d * t + s;
            b.tube(at, at + Vec3{0, 8, 0}, 0.09, kGrey, 6);
            b.tube(at + Vec3{0, 8, 0}, at + Vec3{0, 8.4, 0} - s * 0.22, 0.07, kGrey, 5);
            b.box(at + Vec3{0, 8.35, 0} - s * 0.24, {0.35, 0.06, 0.2}, kWarmLamp);
        }
    };
    lamps({-110, 0, -40}, {-330, 0, -120}, 9);
    lamps({-330, 0, -120}, {-560, 0, 330}, 8);
    lamps({-560, 0, 330}, {-800, 0, 562}, 8);
    lamps({-330, 0, -120}, {-1000, 0, -160}, 9);
    Rng rng(41);
    const Color paints[] = {{190, 192, 195, 255}, {32, 34, 38, 255}, {120, 24, 20, 255}, {28, 52, 92, 255}, {214, 214, 210, 255}, {84, 90, 96, 255}};
    for (int i = 0; i < 20; ++i) if (rng.chance(0.75)) vehicle(b, {-575.5 + 3 * i, 0, i % 2 ? 254.0 : 270.0}, kPi / 2, Wheels::Car, paints[rng.index(6)]);
    vehicle(b, {-52, 0, 44}, 0.4, Wheels::Truck, {214, 216, 218, 255});
    vehicle(b, {-41, 0, 52}, 0.2, Wheels::Tanker, {226, 88, 24, 255});
    vehicle(b, {-92, 0, 78}, 1.2, Wheels::Tanker, {214, 216, 218, 255});
    vehicle(b, {-206, 0, -80}, 0.35, Wheels::Truck, {226, 88, 24, 255});
    vehicle(b, {-60, 0, 56}, 2.0, Wheels::Car, {190, 192, 195, 255});
    for (int i = 0; i < 7; ++i) b.box({-272.0 + i * 7, 1.3 + (i % 3 == 1 ? 2.6 : 0), -238}, {3.0, 1.3, 1.25}, i % 2 ? kDarkWall : Paint{{196, 84, 30, 255}, 0.1f, 0.5f, kCladding});
    for (int i = 0; i < 7; ++i) if (i % 3 == 1) b.box({-272.0 + i * 7, 1.3, -238}, {3.0, 1.3, 1.25}, kBuilding);
    // Lights around the landing pad
    for (int i = 0; i < 24; ++i) {
        const Vec3 at = planet::kLandingSite + ring(i * kPi / 12, 47, 0);
        b.box(at + Vec3{0, 0.3, 0}, {0.3, 0.3, 0.3}, i % 2 ? kWarmLamp : kBeacon);
    }
    return b.upload();
}

// ---- plants ----
double segment(double x, double z, double ax, double az, double bx, double bz) {
    const double px = x - ax, pz = z - az, dx = bx - ax, dz = bz - az, t = clamp((px * dx + pz * dz) / (dx * dx + dz * dz), 0, 1);
    return std::hypot(px - dx * t, pz - dz * t);
}
// Distance to open water in the tidal pools. Same ovals as lagoon() in sky.fs.
double lagoon(double x, double z) {
    auto oval = [&](double cx, double cz, double hx, double hz) { return (std::hypot((x - cx) / hx, (z - cz) / hz) - 1) * std::min(hx, hz); };
    return std::min({oval(10, 395, 400, 170), oval(560, -260, 230, 380), oval(610, 250, 120, 330), oval(-120, -620, 520, 170)});
}
// Metres of free natural ground around a point; negative on anything built.
double freeGround(double x, double z) {
    double d = std::hypot(x, z) - 150;
    d = std::min(d, std::hypot(x + 900, z - 650) - 100);
    d = std::min(d, std::max(std::abs(x - 25) - 100, std::abs(z + 215) - 75));
    auto box = [&](double cx, double cz, double hx, double hz) { return std::max(std::abs(x - cx) - hx, std::abs(z - cz) - hz); };
    d = std::min({d, box(-330, -210, 175, 115), box(-545, 300, 78, 48), box(-140, 95, 60, 45)});
    d = std::min({d, segment(x, z, 0, 0, -330, -120) - 13, segment(x, z, -330, -120, -1500, -190) - 13, segment(x, z, -330, -120, -560, 330) - 12,
                  segment(x, z, -560, 330, -870, 630) - 12});
    return std::min(d, planet::shorelineX(z) - x - 28);
}

Mesh plantsMesh(bool beach) {
    MeshBuilder b;
    Rng rng(7);
    auto leafy = [&](double r, double g, double bl) { const double k = rng.range(0.75, 1.25); return Paint{{(unsigned char)(r * k), (unsigned char)(g * k), (unsigned char)(bl * k), 255}, 0, 0.9f, kFoliage}; };
    auto bush = [&](Vec3 at, double size, const Paint& p) {
        const int rings = size > 1.6 ? 5 : 4, sides = rings * 2 - 1;
        std::vector<Vec3> v;
        for (int i = 0; i <= rings; ++i) for (int j = 0; j < sides; ++j) {
            const double t = kPi * 0.62 * i / rings, a = 2 * kPi * (j + 0.5 * (i % 2)) / sides, r = size * rng.range(0.78, 1.2);
            v.push_back(at + Vec3{r * std::sin(t) * std::cos(a) * 1.25, r * std::cos(t) * 0.85 + size * 0.25, r * std::sin(t) * std::sin(a) * 1.25});
        }
        const Vec3 c = at;
        for (int i = 0; i < rings; ++i) for (int j = 0; j < sides; ++j) {
            const Vec3 q[4] = {v[size_t(i * sides + j)], v[size_t(i * sides + (j + 1) % sides)], v[size_t((i + 1) * sides + (j + 1) % sides)], v[size_t((i + 1) * sides + j)]};
            for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k], normalize(q[k] - c), 0, 0, p);
        }
    };
    const Paint bark{{112, 92, 70, 255}, 0, 0.9f, kConcrete};
    auto palm = [&](Vec3 at) {
        const double h = rng.range(6, 12), lean = rng.range(0.2, 1.8), dir = rng.range(0, 2 * kPi);
        Vec3 p = at;
        for (int i = 1; i <= 5; ++i) {
            const double t = i / 5.0;
            const Vec3 q = at + Vec3{std::cos(dir) * lean * t * t, h * t, std::sin(dir) * lean * t * t};
            b.tube(p, q, 0.24 - 0.02 * i, bark, 7, 0.22 - 0.02 * i);
            p = q;
        }
        const Paint leaf = leafy(58, 70, 32);
        const int n = 11 + rng.index(4);
        for (int k = 0; k < n; ++k) {
            const double a = 2 * kPi * k / n + rng.range(-0.2, 0.2), rise = rng.range(-0.1, 0.9), len = rng.range(2.6, 3.8);
            const Vec3 f{std::cos(a), 0, std::sin(a)}, s{-std::sin(a), 0, std::cos(a)};
            auto spine = [&](double t) { return p + f * (len * t) + Vec3{0, len * (rise * t - 1.05 * t * t), 0}; };
            for (int i = 0; i < 5; ++i) {
                const double t0 = i / 5.0, t1 = (i + 1) / 5.0;
                const double w0 = 0.52 * std::sin(kPi * std::min(1.0, 0.12 + t0 * 0.88)), w1 = i == 4 ? 0.0 : 0.52 * std::sin(kPi * std::min(1.0, 0.12 + t1 * 0.88));
                for (double e : {-1.0, 1.0}) {
                    const Vec3 q[4] = {spine(t0), spine(t0) + s * (e * w0) - Vec3{0, w0 * 0.55, 0}, spine(t1) + s * (e * w1) - Vec3{0, w1 * 0.55, 0}, spine(t1)};
                    const Vec3 m = normalize(Vec3{0, 1, 0} + s * (e * 0.5) + f * t0 * 0.5);
                    for (int v : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[v], m, 0, 0, leaf);
                }
            }
        }
    };
    if (beach) {           // around the rocket builder's pad: dune grass, scrub and a few palms
        const Vec3 pad{600, 0, -1500};
        auto room = [&](double x, double z) {
            return std::min({std::hypot(x - pad.x, z - pad.z) - 100, segment(x, z, 600, -1500, -800, -1350) - 11, segment(x, z, -800, -1350, -900, -158) - 11, planet::shorelineX(z) - x - 26});
        };
        for (int i = 0, made = 0; i < 60000 && made < 4200; ++i) {
            const double r = 95 + 640 * std::pow(rng.uniform(), 0.9), a = rng.range(0, 2 * kPi), x = pad.x + r * std::cos(a), z = pad.z + r * std::sin(a);
            if (room(x, z) < 3 || std::hypot(x + 60, z - 60) < 1500 || 0.5 + 0.5 * std::sin(x * 0.021 + std::sin(z * 0.013)) * std::sin(z * 0.019) < rng.range(0.2, 0.9)) continue;
            bush({x, 0, z}, rng.range(0.4, 1.1) * (rng.chance(0.2) ? 2.0 : 1), rng.chance(0.65) ? leafy(48, 58, 29) : leafy(82, 77, 44));
            ++made;
        }
        for (int i = 0, made = 0; i < 4000 && made < 90; ++i) {
            const double r = rng.range(125, 420), a = rng.range(0, 2 * kPi), x = pad.x + r * std::cos(a), z = pad.z + r * std::sin(a);
            if (room(x, z) < 6 || (x > pad.x - 40 && z < pad.z)) continue;            // free sight from the sea side
            const int n = 1 + rng.index(3);
            for (int k = 0; k < n; ++k) { palm({x + rng.range(-4, 4), 0, z + rng.range(-4, 4)}); ++made; }
        }
        for (int i = 0; i < 14000; ++i) {
            const double r = 96 + 130 * rng.uniform(), a = rng.range(0, 2 * kPi), x = pad.x + r * std::cos(a), z = pad.z + r * std::sin(a), h = rng.range(0.2, 0.75), k = rng.range(0.75, 1.2);
            if (room(x, z) < 0) continue;
            const Paint p{{(unsigned char)(124 * k), (unsigned char)(116 * k), (unsigned char)(58 * k), 255}, 0, 0.9f, kPlain};
            for (int j = 0; j < 4; ++j) {
                const double t = rng.range(0, 2 * kPi), w = 0.02 + 0.012 * h;
                const Vec3 s{std::cos(t) * w, 0, std::sin(t) * w}, at{x + rng.range(-0.15, 0.15), 0, z + rng.range(-0.15, 0.15)}, top = at + Vec3{rng.range(-0.4, 0.4) * h, h, rng.range(-0.4, 0.4) * h};
                for (const Vec3& v : {at - s, at + s, top}) b.vertexAt(v, normalize(Vec3{rng.range(-0.4, 0.4), 1, rng.range(-0.4, 0.4)}), 0, 0, p);
            }
        }
        return b.upload();
    }
    // Scrub in drifts: thick in some places, bare in others
    auto drift = [](double x, double z) { return 0.5 + 0.5 * std::sin(x * 0.013 + 1.3 * std::sin(z * 0.009)) * std::sin(z * 0.017 + 1.1 * std::sin(x * 0.011)); };
    for (int i = 0, made = 0; i < 120000 && made < 8500; ++i) {
        const double r = 150 + 1350 * std::pow(rng.uniform(), 0.8), a = rng.range(0, 2 * kPi), x = r * std::cos(a) - 60, z = r * std::sin(a) + 60;
        const double room = std::min(freeGround(x, z), lagoon(x, z) - 22);
        if (room < 3 || drift(x, z) < rng.range(0.15, 0.95)) continue;
        const double size = rng.range(0.5, 1.2) * (rng.chance(0.25) ? 2.1 : 1);
        const Paint green = rng.chance(0.7) ? leafy(46, 56, 28) : leafy(76, 72, 42);
        ++made;
        if (segment(x, z, -800, -1350, -900, -158) > 9) bush({x, 0, z}, size, green);       // the road to the other pad
    }
    for (int i = 0, made = 0; i < 9000 && made < 330; ++i) {
        const double x = rng.range(-1000, 1050), z = rng.range(-900, 1000), room = std::min(freeGround(x, z), lagoon(x, z) - 24);
        if (room < 4 || room > 70 || drift(x + 300, z) < rng.range(0.3, 1.0)) continue;
        if (segment(x, z, -240, 640, 0, 0) < 45 || segment(x, z, -250, 620, -250, 680) < 60) continue;   // sight lines of the cameras
        const int n = 1 + rng.index(3);
        for (int k = 0; k < n; ++k) { palm({x + rng.range(-4, 4), 0, z + rng.range(-4, 4)}); ++made; }
    }
    // Grass and reeds, thick only where the ground cameras stand
    auto tufts = [&](Vec3 centre, double radius, int count) {
        for (int i = 0; i < count; ++i) {
            const double r = radius * std::pow(rng.uniform(), 0.75), a = rng.range(0, 2 * kPi), x = centre.x + r * std::cos(a), z = centre.z + r * std::sin(a);
            const double pool = lagoon(x, z);
            if (freeGround(x, z) < 0 || pool < 3) continue;
            const double h = (pool < 24 ? rng.range(0.4, 1.3) : rng.range(0.18, 0.55));
            const double k = rng.range(0.75, 1.2);
            const Paint p{{(unsigned char)(112 * k), (unsigned char)(108 * k), (unsigned char)(50 * k), 255}, 0, 0.9f, kPlain};
            for (int j = 0; j < 5; ++j) {
                const double t = rng.range(0, 2 * kPi), w = 0.018 + 0.012 * h;
                const Vec3 s{std::cos(t) * w, 0, std::sin(t) * w}, at{x + rng.range(-0.12, 0.12), 0, z + rng.range(-0.12, 0.12)};
                const Vec3 bend{rng.range(-0.45, 0.45) * h, h * rng.range(0.7, 1.0), rng.range(-0.45, 0.45) * h}, up = normalize(Vec3{rng.range(-0.4, 0.4), 1, rng.range(-0.4, 0.4)});
                const Vec3 mid = at + Vec3{bend.x * 0.3, bend.y * 0.55, bend.z * 0.3};
                for (const Vec3& v : {at - s, at + s, mid + s * 0.8, at - s, mid + s * 0.8, mid - s * 0.8, mid - s * 0.8, mid + s * 0.8, at + bend}) b.vertexAt(v, up, 0, 0, p);
            }
        }
    };
    tufts({-240, 0, 560}, 60, 9000);
    tufts({-430, 0, 575}, 60, 3500);
    return b.upload();
}

Mesh armMesh() {
    // Crew access arm: a closed walkway. Hinge at the origin, reaching along +X.
    MeshBuilder b;
    b.box({5.6, 0, 0}, {5.6, 1.5, 1.2}, kBuilding);
    b.box({5.6, 0.3, 1.22}, {5.2, 0.45, 0.04}, {{255, 214, 150, 255}, 0, 0.1f, kWindow});
    b.box({5.6, 0.3, -1.22}, {5.2, 0.45, 0.04}, {{255, 214, 150, 255}, 0, 0.1f, kWindow});
    b.box({11.4, 0, 0}, {0.8, 1.7, 1.5}, kDarkSteel);
    for (double z : {-1.1, 1.1}) b.tube({0, 4.5, z}, {9.5, 1.4, z}, 0.12, kGantry, 6);
    return b.upload();
}

}  // namespace

Mesh bellMesh(float exit, float length) { return bell(exit, length); }

void Models::load() {
    booster = boosterMesh();
    ship = shipMesh();
    capsule = capsuleMesh();
    for (int i = 0; i < 4; ++i) flaps[i] = flapMesh(i > 1, i % 2 ? -1 : 1);
    MeshBuilder b;
    b.revolve({{0, 0.0f}, {0.9f, 0.03f}, {1.6f, 0.12f}, {2.05f, 0.24f}, {2.2f, 0.35f}}, kTilePaint, {}, 64, true);
    capsuleShield = b.upload();
    shipLeg = legMesh();
    boosterBell = bell(0.66f, 1.35f);
    shipBell = bell(0.80f, 1.75f);
    landingBell = bell(0.34f, 0.7f);
    canopy = canopyMesh();
    lines = linesMesh();
    b.sphere({}, 1, {{70, 62, 56, 255}, 0.1f, 0.9f, kConcrete}, 14, 0.22, 5);
    rock = b.upload();
    b.plate({{-1, -0.7f}, {0.8f, -1}, {1, 0.5f}, {-0.3f, 0.9f}}, {}, {0, 1, 0}, {1, 0, 0}, 0.12, kWhite);
    panel = b.upload();
    Paint back{{214, 176, 150, 255}, 0.0f, 0.7f, kPlain}, face{{50, 51, 56, 255}, 0.0f, 0.6f, kPlain};     // glue on one side
    b.tube({0, -0.13, 0}, {0, 0.13, 0}, 1, face, 6);
    b.revolve({{0.9f, -0.14f}, {0, -0.14f}}, back, {}, 6);
    tile = b.upload();
    ground = siteMesh();
    arm = armMesh();
    plants = plantsMesh(false);
    beachPlants = plantsMesh(true);
    loadBeach();
    b.sphere({}, 1, kWhite, 28);
    ball = b.upload();
    loadStation();
}

}  // namespace salvus
