#include "models.hpp"

#include <cstring>
#include "salvus/planet.hpp"

namespace salvus {
namespace {
const Paint kWhite{{208, 210, 213, 255}, 0.0f, 0.38f, kHull};
const Paint kCharcoal{{38, 41, 47, 255}, 0.1f, 0.45f, kHull};
const Paint kOrange{{235, 96, 26, 255}, 0.0f, 0.4f, kHull};
const Paint kSteel{{150, 152, 156, 255}, 0.9f, 0.32f, kPlain};
const Paint kDarkSteel{{62, 64, 68, 255}, 0.85f, 0.42f, kPlain};
const Paint kBellPaint{{104, 92, 84, 255}, 0.95f, 0.28f, kBell};
const Paint kTilePaint{{40, 41, 44, 255}, 0.0f, 0.6f, kTiles};
const Paint kGantry{{128, 62, 44, 255}, 0.2f, 0.65f, kConcrete};
const Paint kGrey{{140, 142, 145, 255}, 0.1f, 0.7f, kConcrete};
const Paint kBuilding{{172, 175, 178, 255}, 0.0f, 0.7f, kConcrete};

Vec3 ring(double angle, double r, double y) { return {r * std::cos(angle), y, r * std::sin(angle)}; }
}  // namespace

void MeshBuilder::vertex(Vec3 p, Vec3 n, double u, double v, const Paint& k) {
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
    b.revolve(out, kBellPaint, {}, 28, true);
    std::vector<Vector2> in(out.rbegin(), out.rend());
    for (Vector2& v : in) v.x *= 0.94f;
    b.revolve(in, kBellPaint, {}, 28, true);
    b.revolve({{exit * 0.94f, 0}, {exit * 1.03f, 0.0f}, {exit * 1.03f, 0.10f}, {exit * 0.97f, 0.12f}}, kDarkSteel, {}, 28);
    b.revolve({{exit * 0.36f, len}, {exit * 0.42f, len + 0.25f}, {exit * 0.42f, len + 0.8f}, {0, len + 0.8f}}, kDarkSteel, {}, 16);
    return b.upload();
}

Mesh boosterMesh() {
    MeshBuilder b;
    // Engine skirt
    b.revolve({{2.95f, 0.4f}, {3.16f, 0.4f}, {3.16f, 3.4f}, {3.0f, 4.2f}}, kCharcoal);
    b.revolve({{0, 1.4f}, {2.95f, 1.4f}}, kDarkSteel);
    b.revolve({{2.95f, 1.4f}, {2.95f, 0.4f}}, kDarkSteel);
    // Tank sections
    b.revolve({{3.0f, 4.2f}, {3.0f, 19.0f}}, kWhite, {}, 72);
    b.revolve({{3.0f, 19.0f}, {3.03f, 19.05f}, {3.03f, 19.75f}, {3.0f, 19.8f}}, kOrange, {}, 72);
    b.revolve({{3.0f, 19.8f}, {3.0f, 39.6f}}, kWhite, {}, 72);
    b.revolve({{3.0f, 39.6f}, {3.03f, 39.65f}, {3.03f, 40.0f}, {3.0f, 40.05f}}, kOrange, {}, 72);
    // Interstage, open at the top
    b.revolve({{3.0f, 40.05f}, {3.0f, 44.0f}, {2.9f, 44.0f}}, kCharcoal, {}, 72);
    b.revolve({{2.9f, 44.0f}, {2.9f, 40.3f}, {0, 41.4f}}, kDarkSteel, {}, 48);
    for (int i = 0; i < 12; ++i) {
        const double a = i * kPi / 6;
        b.box(ring(a, 3.02, 42.0), {0.05, 1.7, 0.09}, kDarkSteel, a);
    }
    // Fins: four, swept, with a contrasting tip
    for (int i = 0; i < 4; ++i) {
        const double a = kPi / 4 + i * kPi / 2;
        const Vec3 out = ring(a, 1, 0);
        b.plate({{0, 0.5f}, {3.3f, -0.6f}, {3.3f, 1.9f}, {0.7f, 7.6f}, {0, 8.6f}}, out * 2.95, {0, 1, 0}, out, 0.42, kCharcoal);
        b.plate({{3.3f, -0.6f}, {4.0f, -0.85f}, {4.0f, 0.75f}, {3.3f, 1.9f}}, out * 2.95, {0, 1, 0}, out, 0.30, kOrange);
    }
    // Pipe raceways and small details
    for (double a : {0.0, kPi}) {
        b.box(ring(a, 3.08, 22.5), {0.16, 17.0, 0.32}, kCharcoal, a);
        for (double y : {8.0, 14.0, 26.0, 32.0, 38.0}) b.box(ring(a, 3.12, y), {0.2, 0.18, 0.46}, kDarkSteel, a);
    }
    for (int i = 0; i < 4; ++i) {
        const double a = i * kPi / 2 + 0.4;
        b.box(ring(a, 3.05, 38.4), {0.14, 0.5, 0.35}, kDarkSteel, a);  // attitude thrusters
    }
    // Lettering: a curved sheet just off the hull, mapped to the decal texture, on two sides
    Paint text = kWhite;
    text.surface = kLettering;
    for (double centre : {kPi / 2, -kPi / 2}) {
        const double span = 0.62, y0 = 21.0, y1 = 38.5;
        const int n = 12;
        for (int i = 0; i < n; ++i) {
            const double a0 = centre - span + 2 * span * i / n, a1 = centre - span + 2 * span * (i + 1) / n;
            const float u0 = 1 - float(i) / n, u1 = 1 - float(i + 1) / n;
            const Vec3 p[4] = {ring(a0, 3.012, y0), ring(a0, 3.012, y1), ring(a1, 3.012, y1), ring(a1, 3.012, y0)};
            const float uv[4][2] = {{u0, 1}, {u0, 0}, {u1, 0}, {u1, 1}};
            for (int k : {0, 1, 2, 0, 2, 3}) {
                const double a = k == 0 || k == 1 ? a0 : a1;
                b.vertexAt(p[k], ring(a, 1, 0), uv[k][0], uv[k][1], text);
            }
        }
    }
    return b.upload();
}

Mesh shipMesh() {
    MeshBuilder b;
    Paint hull = kWhite;
    hull.surface = kShipHull;
    b.revolve({{0, 1.0f}, {2.9f, 1.0f}}, kDarkSteel);
    b.revolve({{2.9f, 1.0f}, {2.9f, 0.05f}, {3.0f, 0.0f}}, kDarkSteel);
    b.revolve({{3.0f, 0.0f}, {3.0f, 17.2f}}, hull, {}, 72);
    // Shoulder narrowing to the capsule
    std::vector<Vector2> shoulder;
    for (int i = 0; i <= 10; ++i) {
        const float t = i / 10.0f;
        shoulder.push_back({3.0f - 0.78f * (t * t * (3 - 2 * t)), 17.2f + 4.8f * t});
    }
    b.revolve(shoulder, hull, {}, 72, true);
    b.revolve({{2.22f, 22.0f}, {0, 22.0f}}, kDarkSteel);
    b.revolve({{3.0f, 15.6f}, {3.025f, 15.65f}, {3.025f, 16.0f}, {3.0f, 16.05f}}, kOrange, {}, 72);
    // Delta wings low, canards high. Both sit slightly to the belly side.
    for (double s : {1.0, -1.0}) {
        const Vec3 out{s, 0, 0};
        b.plate({{0, 0.2f}, {4.6f, 0.2f}, {4.6f, 2.4f}, {1.5f, 9.4f}, {0, 11.0f}}, {s * 2.72, 0, 0.55}, {0, 1, 0}, out, 0.55, kTilePaint);
        b.plate({{4.55f, 0.1f}, {4.85f, 0.1f}, {4.85f, 2.3f}, {4.55f, 2.6f}}, {s * 2.72, 0, 0.55}, {0, 1, 0}, out, 0.6, kOrange);
        b.plate({{0, 14.0f}, {2.7f, 14.1f}, {2.7f, 15.2f}, {0, 18.2f}}, {s * 2.75, 0, 0.5}, {0, 1, 0}, out, 0.40, kTilePaint);
        b.tube({s * 2.95, 0.4, 0.55}, {s * 2.95, 10.4, 0.55}, 0.28, kDarkSteel, 10);
        b.tube({s * 2.95, 14.0, 0.5}, {s * 2.95, 17.6, 0.5}, 0.22, kDarkSteel, 10);
    }
    // Landing-thruster pods
    for (int i = 0; i < 4; ++i) {
        const double a = kPi / 4 + i * kPi / 2;
        b.box(ring(a, 2.95, 1.5), {0.28, 1.2, 0.62}, kCharcoal, a);
    }
    // Service panel and cargo door outline on the back
    b.box({0, 9.0, -3.0}, {1.25, 3.0, 0.06}, kSteel);
    b.box({0, 9.0, -3.05}, {1.15, 2.9, 0.05}, kWhite);
    for (int i = 0; i < 4; ++i) {
        const double a = i * kPi / 2 - 0.5;
        b.box(ring(a, 2.7, 18.6), {0.1, 0.35, 0.3}, kDarkSteel, a);
    }
    return b.upload();
}

Mesh capsuleMesh() {
    MeshBuilder b;
    b.revolve({{2.2f, 0.35f}, {2.24f, 0.6f}, {2.12f, 1.1f}}, kCharcoal, {}, 64, true);
    b.revolve({{2.12f, 1.1f}, {1.32f, 3.3f}}, kWhite, {}, 64);
    b.revolve({{1.32f, 3.3f}, {1.30f, 3.34f}, {1.18f, 3.65f}}, kOrange, {}, 64);
    std::vector<Vector2> nose;
    for (int i = 0; i <= 12; ++i) {
        const float t = i / 12.0f;
        nose.push_back({1.18f * std::sqrt(std::max(0.0f, 1 - t * t)), 3.65f + 0.95f * t});
    }
    b.revolve(nose, kWhite, {}, 48, true);
    // Windows
    const double slope = std::atan2(2.12 - 1.32, 2.2);
    for (double a : {kPi / 2 - 1.15, kPi / 2 - 0.45, kPi / 2 + 0.45, kPi / 2 + 1.15}) {
        for (double face : {-1.0, 1.0}) {
            const double ang = face > 0 ? a : a + kPi;
            const Vec3 out = ring(ang, std::cos(slope), std::sin(slope)), side = ring(ang + kPi / 2, 1, 0), up = cross(side, out) * -1;
            const Vec3 c = ring(ang, 1.665, 2.35);
            Paint glass{{255, 214, 150, 255}, 0.0f, 0.08f, kWindow};
            const Vec3 u = dot(up, {0, 1, 0}) > 0 ? up : -up;
            const Vec3 q = c + out * 0.03;
            const Vec3 v[4] = {q - side * 0.22 - u * 0.30, q - side * 0.17 + u * 0.30, q + side * 0.17 + u * 0.30, q + side * 0.22 - u * 0.30};
            const Vec3 w = c + out * 0.015;
            b.quad(w - side * 0.30 - u * 0.38, w - side * 0.25 + u * 0.38, w + side * 0.25 + u * 0.38, w + side * 0.30 - u * 0.38, kDarkSteel);
            b.quad(v[0], v[1], v[2], v[3], glass);
        }
    }
    // Escape motors
    for (int i = 0; i < 4; ++i) {
        const double a = i * kPi / 2;
        b.tube(ring(a, 2.05, 0.45), ring(a, 1.72, 2.1), 0.30, kCharcoal, 14, 0.18);
    }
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
    const Paint a{{236, 92, 24, 255}, 0, 0.9f, kPlain}, c{{240, 238, 232, 255}, 0, 0.9f, kPlain};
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

Mesh siteMesh() {
    MeshBuilder b;
    const Paint lamp{{255, 214, 160, 255}, 0, 0.5f, kLamp}, beacon{{255, 40, 24, 255}, 0, 0.5f, kLamp};
    // Launch mount: a ring on six legs over a flame deflector
    for (int i = 0; i < 6; ++i) {
        const double a = kPi / 6 + i * kPi / 3;
        b.tube(ring(a, 8.5, 0), ring(a, 5.2, 4.7), 0.75, kGrey, 12);
        b.tube(ring(a, 8.5, 0), ring(a, 8.5, 0.6), 1.5, kGrey, 12);
    }
    b.revolve({{3.7f, 4.6f}, {5.9f, 4.6f}, {5.9f, 6.0f}, {3.7f, 6.0f}, {3.7f, 4.6f}}, kDarkSteel, {}, 48);
    b.revolve({{4.6f, 0.0f}, {0.0f, 3.0f}}, kDarkSteel, {}, 24);
    for (int i = 0; i < 4; ++i) {
        const double a = kPi / 4 + i * kPi / 2;
        b.box(ring(a, 4.0, 6.5), {0.7, 0.5, 0.35}, kDarkSteel, a);  // hold-down clamps
    }
    // Service tower
    const Vec3 tower{-17, 0, 0};
    b.box(tower + Vec3{0, 1, 0}, {6.5, 1, 6.5}, kGrey);
    b.truss(tower + Vec3{0, 2, 0}, 84, 8.5, 14, 0.34, kGantry);
    b.box(tower + Vec3{0, 43, 0}, {1.5, 41, 1.5}, kGrey);
    for (int i = 1; i <= 7; ++i) b.box(tower + Vec3{0, 2.0 + 12 * i, 0}, {4.4, 0.14, 4.4}, kDarkSteel);
    for (int i = 0; i < 7; ++i) for (double s : {-1.0, 1.0}) b.box(tower + Vec3{4.35, 8.0 + 12 * i, s * 4.35}, {0.16, 0.16, 0.16}, lamp);
    b.box(tower + Vec3{0, 87.5, 0}, {4.6, 1.3, 4.6}, kGantry);
    b.tube(tower + Vec3{0, 88, 0}, tower + Vec3{0, 104, 0}, 0.22, kGrey, 8, 0.05);
    b.box(tower + Vec3{0, 104.2, 0}, {0.35, 0.35, 0.35}, beacon);
    // Fixed umbilical arms, stopping just short of the hull
    for (double y : {14.0, 32.0, 53.0}) {
        for (double z : {-0.9, 0.9}) {
            b.tube(tower + Vec3{4.2, y, z}, {-4.6, y, z}, 0.16, kGantry, 6);
            b.tube(tower + Vec3{4.2, y + 1.8, z}, {-4.6, y + 1.8, z}, 0.16, kGantry, 6);
            for (int k = 0; k < 4; ++k) b.tube({-12.6 + 2 * k, y + (k % 2) * 1.8, z}, {-10.6 + 2 * k, y + (1 - k % 2) * 1.8, z}, 0.09, kGantry, 5);
        }
        b.box({-4.4, y + 0.9, 0}, {0.35, 1.2, 1.3}, kDarkSteel);
        b.tube(tower + Vec3{4.2, y + 0.9, 0}, {-4.4, y + 0.9, 0}, 0.34, kSteel, 10);
    }
    // Lightning masts
    for (Vec3 at : {Vec3{38, 0, 38}, Vec3{38, 0, -38}, Vec3{-48, 0, 30}, Vec3{-48, 0, -30}}) {
        b.truss(at, 78, 2.6, 26, 0.13, kGrey);
        b.tube(at + Vec3{0, 78, 0}, at + Vec3{0, 112, 0}, 0.3, kBuilding, 10, 0.06);
        b.box(at + Vec3{0, 78.4, 0}, {0.3, 0.3, 0.3}, beacon);
    }
    // Floodlights
    for (Vec3 at : {Vec3{52, 0, 0}, Vec3{0, 0, 54}, Vec3{0, 0, -54}}) {
        b.truss(at, 22, 1.6, 8, 0.1, kGrey);
        for (int k = -1; k <= 1; ++k) b.box(at + Vec3{at.z != 0 ? k * 1.1 : 0, 22.6, at.x != 0 ? k * 1.1 : 0}, {0.45, 0.35, 0.45}, lamp);
    }
    // Tank farm
    const Vec3 farm{-140, 0, 95};
    for (int i = 0; i < 5; ++i) {
        const Vec3 at = farm + Vec3{-32.0 + i * 15, 0, -14};
        b.revolve({{5.2f, 0}, {5.2f, 22}, {4.6f, 24.2f}, {2.6f, 25.6f}, {0, 26}}, i % 2 ? kBuilding : Paint{{205, 208, 212, 255}, 0.85f, 0.3f, kHull}, at, 40);
        b.tube(at + Vec3{5.4, 0, 0}, at + Vec3{5.4, 25, 0}, 0.2, kDarkSteel, 6);
    }
    for (int i = 0; i < 3; ++i) {
        const Vec3 at = farm + Vec3{-24.0 + i * 24, 9.5, 17};
        b.sphere(at, 7.2, kBuilding, 20);
        for (int k = 0; k < 8; ++k) b.tube(at + ring(k * kPi / 4, 6.6, -9.5), at + ring(k * kPi / 4, 7.0, 0), 0.28, kGrey, 6);
    }
    for (double z : {-3.0, -1.5, 0.0}) b.tube(farm + Vec3{44, 1.2, z}, {-12, 1.2, 12 + z}, 0.38, kSteel, 8);
    // Assembly hall and offices
    const Vec3 hall{-370, 0, -215};
    b.box(hall + Vec3{0, 42, 0}, {34, 42, 28}, kBuilding);
    b.box(hall + Vec3{34.2, 36, 0}, {0.4, 34, 9}, kDarkSteel);
    b.box(hall + Vec3{0, 84.6, 0}, {35, 0.8, 29}, kDarkSteel);
    b.box(hall + Vec3{0, 74, 28.2}, {34.2, 2.2, 0.3}, {{235, 96, 26, 255}, 0, 0.6f, kPlain});
    b.box(hall + Vec3{34.3, 74, 0}, {0.3, 2.2, 28.2}, {{235, 96, 26, 255}, 0, 0.6f, kPlain});
    b.box(hall + Vec3{-4, 9, 48}, {40, 9, 18}, kBuilding);
    b.box(hall + Vec3{92, 7, -10}, {30, 7, 16}, kBuilding);
    for (int i = 0; i < 8; ++i) b.box(hall + Vec3{66.0 + i * 7, 8, 6.2}, {2.2, 1.4, 0.2}, {{255, 214, 150, 255}, 0, 0.1f, kWindow});
    // Control building looking at the pad
    const Vec3 control{-560, 0, 300};
    b.box(control + Vec3{0, 5, 0}, {22, 5, 12}, kBuilding);
    b.box(control + Vec3{6, 13, 0}, {10, 3, 9}, kBuilding);
    b.box(control + Vec3{16.1, 13, 0}, {0.2, 1.3, 8}, {{255, 214, 150, 255}, 0, 0.1f, kWindow});
    // Water tower
    const Vec3 water{70, 0, -85};
    for (int k = 0; k < 6; ++k) b.tube(water + ring(k * kPi / 3, 6.5, 0), water + ring(k * kPi / 3, 4.2, 38), 0.4, kGrey, 8);
    b.revolve({{0, 36}, {5.5f, 39}, {6.4f, 43}, {6.4f, 49}, {4.8f, 53}, {0, 55}}, kBuilding, water, 40, true);
    b.tube(water, water + Vec3{0, 37, 0}, 0.9, kGrey, 12);
    // Lights around the landing pad
    for (int i = 0; i < 16; ++i) {
        const Vec3 at = planet::kLandingSite + ring(i * kPi / 8, 47, 0);
        b.box(at + Vec3{0, 0.3, 0}, {0.3, 0.3, 0.3}, lamp);
    }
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

void Models::load() {
    booster = boosterMesh();
    ship = shipMesh();
    capsule = capsuleMesh();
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
    ground = siteMesh();
    arm = armMesh();
    b.sphere({}, 1, kWhite, 28);
    ball = b.upload();
}

}  // namespace salvus
