#include "rocket_model.hpp"

#include <algorithm>
#include <cmath>

namespace salvus {
using namespace rocket;
namespace {

const Paint kWhite{{232, 234, 236, 255}, 0.05f, 0.34f, kHull}, kBlack{{24, 25, 28, 255}, 0.1f, 0.36f, kHull};
const Paint kIce{{232, 234, 236, 255}, 0.05f, 0.34f, kColdTank}, kFoam{{222, 212, 188, 255}, 0, 0.95f, kConcrete};
const Paint kSteel{{190, 192, 196, 255}, 0.9f, 0.35f, kPlain}, kDark{{58, 60, 64, 255}, 0.7f, 0.45f, kPlain}, kGrey{{140, 142, 145, 255}, 0.1f, 0.7f, kSteelwork};
const Paint kGantry{{88, 94, 102, 255}, 0.25f, 0.55f, kSteelwork}, kSlab{{158, 153, 144, 255}, 0, 0.85f, kConcrete}, kWall{{196, 199, 203, 255}, 0.15f, 0.5f, kCladding};
const Paint kDarkWall{{58, 63, 71, 255}, 0.2f, 0.5f, kCladding}, kGold{{222, 170, 74, 255}, 0.95f, 0.30f, kFoil}, kCells{{18, 26, 58, 255}, 0.1f, 0.25f, kSolar};
const Paint kPaneGlow{{255, 214, 150, 255}, 0, 0.08f, kWindow}, kLampOn{{255, 214, 160, 255}, 0, 0.5f, kLamp}, kRed{{255, 60, 40, 255}, 0, 0.5f, kLamp};
const Paint kEdge{{206, 66, 48, 255}, 0, 0.6f, kPlain}, kShieldPaint{{74, 56, 44, 255}, 0, 0.9f, kConcrete}, kSeat{{40, 44, 52, 255}, 0, 0.8f, kPlain};
constexpr double kDome = 0.7071;             // height of a tank end over its radius, as in the calculation

Vec3 ring(double a, double r, double y) { return {r * std::cos(a), y, r * std::sin(a)}; }
Color rgb(unsigned c) { return {(unsigned char)(c >> 16 & 255), (unsigned char)(c >> 8 & 255), (unsigned char)(c & 255), 255}; }

// An outline (radius, y) spun from angle a0 to a1, smooth
void spin(MeshBuilder& b, const std::vector<Vector2>& o, const Paint& p, double a0 = 0, double a1 = 2 * kPi, bool smooth = true) {
    double wide = 0.1;
    for (const Vector2& v : o) wide = std::max(wide, double(v.x));
    const int sides = std::max(6, int((a1 - a0) / (2 * kPi) * clamp(26 + wide * 14, 28, 110)));
    const double seams = std::max(1.0, std::round(2 * kPi * wide / 3.14)) * 3.14 / (2 * kPi);      // panels that meet up all the way round
    for (size_t i = 0; i + 1 < o.size(); ++i) {
        auto slope = [&](size_t s) { const double dr = o[s + 1].x - o[s].x, dy = o[s + 1].y - o[s].y, l = std::max(1e-9, std::hypot(dr, dy)); return Vec3{dy / l, -dr / l, 0}; };
        Vec3 n0 = slope(i), n1 = n0;
        if (smooth && i > 0) n0 = normalize(n0 + slope(i - 1));
        if (smooth && i + 2 < o.size()) n1 = normalize(n1 + slope(i + 1));
        for (int s = 0; s < sides; ++s) {
            const double t0 = lerp(a0, a1, double(s) / sides), t1 = lerp(a0, a1, double(s + 1) / sides);
            auto put = [&](double t, const Vector2& v, const Vec3& n) { b.vertexAt(ring(t, v.x, v.y), ring(t, n.x, n.y), t * seams, v.y, p); };
            put(t0, o[i], n0); put(t0, o[i + 1], n1); put(t1, o[i + 1], n1);
            put(t0, o[i], n0); put(t1, o[i + 1], n1); put(t1, o[i], n0);
        }
    }
}
std::vector<Vector2> dome(double R, double y, double way, double top = 0) {     // a tank end, from its edge at y to its middle
    std::vector<Vector2> o;
    for (int i = 0; i <= 12; ++i) { const double a = kPi / 2 * i / 12; o.push_back({float(std::max(top, R * std::cos(a))), float(y + way * R * kDome * std::sin(a))}); }
    return o;
}
// The outside of a part, from its lower to its upper end
std::vector<Vector2> outline(const Part& p, double R, double top) {
    const double L = p.L;
    std::vector<Vector2> o;
    if (const auto side = sideOf(p); !side.empty()) {
        for (const auto& [y, r] : side) o.push_back({float(r), float(y)});
    } else if (p.kind == Kind::Nose) {              // the shape with the least drag for its length
        const double low = L * 0.22;
        o.push_back({float(R), 0});
        for (int i = 0; i <= 22; ++i) {
            const double x = 1 - std::pow(double(i) / 22, 0.8), th = std::acos(1 - 2 * x);
            o.push_back({float(R * std::sqrt(std::max(0.0, th - std::sin(2 * th) / 2) / kPi)), float(low + (L - low) * (1 - x))});
        }
    } else if (p.kind == Kind::Capsule) {
        const double h = L * 0.10;
        o = {{float(R * 0.97), float(L * 0.04)}, {float(R), float(h * 0.7)}, {float(R * 0.995), float(h)}, {float(lerp(R, top, 0.92)), float(L * 0.90)}, {float(top * 0.98), float(L * 0.95)}, {float(top * 0.80), float(L)}};
    } else {
        const int n = std::max(1, int(L / 6));
        for (int i = 0; i <= n; ++i) o.push_back({float(lerp(R, top, double(i) / n)), float(L * i / n)});
    }
    return o;
}
double radiusAt(const std::vector<Vector2>& o, double y) {
    for (size_t i = 0; i + 1 < o.size(); ++i) if (y <= o[i + 1].y) { const double k = clamp((y - o[i].y) / std::max(1e-6f, o[i + 1].y - o[i].y), 0, 1); return lerp(o[i].x, o[i + 1].x, k); }
    return o.empty() ? 1 : o.back().x;
}
void slab(MeshBuilder& b, double r, double y, const Paint& p, double hole = 0) { spin(b, {{float(r), float(y)}, {float(hole), float(y)}}, p); }
void hoop(MeshBuilder& b, double r, double y, double h, double out, const Paint& p, double a0 = 0, double a1 = 2 * kPi) {
    spin(b, {{float(r), float(y - h)}, {float(r + out), float(y - h * 0.6)}, {float(r + out), float(y + h * 0.6)}, {float(r), float(y + h)}}, p, a0, a1, false);
}
bool metal(const Material& m) { return m.kind != "Composite" && !m.made; }

}  // namespace

Vec3 RocketModel::color(double ratio) {          // of what the wall can take over what it carries
    const Vec3 bad{0.70, 0.045, 0.03}, warn{0.78, 0.36, 0.02}, good{0.06, 0.42, 0.13}, calm{0.10, 0.22, 0.34};
    if (ratio < 1) return bad;
    if (ratio < 1.3) return lerp(bad, warn, smoothstep(1, 1.12, ratio));
    if (ratio < 2.2) return lerp(warn, good, smoothstep(1.3, 1.39, ratio));
    return lerp(good, calm, smoothstep(2.2, 8, ratio));
}

const RocketModel::Bell& RocketModel::bell(const rocket::Engine& e) const {
    const std::pair<int, int> key{int(std::lround(e.d * 100)), int(std::lround(e.len * 100))};
    auto it = bells_.find(key);
    if (it != bells_.end()) return it->second;
    if (bells_.size() > 60) { for (auto& [k, v] : bells_) UnloadMesh(v.mesh); bells_.clear(); }     // somebody has been dragging a slider
    Bell b;
    b.scale = std::max(0.03, std::min(e.d / 2 / 0.66, e.len * 0.55 / 0.9));      // the pump on top takes no more than about half
    b.mesh = bellMesh(float(e.d / 2 / b.scale), float(std::max(0.2, e.len / b.scale - 0.9)));
    return bells_[key] = b;
}

void RocketModel::build(Piece& q, const Rocket& r) {
    for (Mesh* m : {&q.hull, &q.open, &q.extras, &q.guts}) { if (m->vertexCount) UnloadMesh(*m); *m = {}; }
    const Part& p = q.part;
    const bool drawn = !p.shape.empty();
    const double R = drawn ? std::max(0.02, q.low) : p.d / 2, L = p.L, top = q.top;
    const Material& mat = materialOf(r, p.wall.mat);
    const Paint bare{rgb(mat.color), metal(mat) ? 0.92f : 0.0f, metal(mat) ? 0.30f : 0.38f, kHull};
    const bool tank = p.kind == Kind::Tank;
    const Paint paint = tank ? (p.foam ? kFoam : p.fluid == Fluid::Oxygen || p.fluid == Fluid::Methane ? kIce : kWhite)
                      : p.kind == Kind::Capsule || p.kind == Kind::Nose || p.kind == Kind::Ring ? kWhite : kBlack;
    const Paint skin = q.painted ? paint : tank && p.foam ? kFoam : bare;
    const std::vector<Vector2> out = outline(p, R, top);
    const double c0 = 0.52 * kPi, c1 = 1.48 * kPi;            // what is left when it is cut open. The gap faces along +x
    MeshBuilder b;

    // ---- the hull, whole
    spin(b, out, skin);
    if (tank) { spin(b, dome(R * 0.985, 0.02, 1), bare); spin(b, dome(top * 0.985, L - 0.02, 0.98), bare); }
    if (p.kind == Kind::Engines) slab(b, R * 0.985, L * 0.30, q.painted ? kDark : bare);
    if (p.kind == Kind::Capsule) spin(b, {{0, float(-R * 0.13)}, {float(R * 0.4), float(-R * 0.115)}, {float(R * 0.75), float(-R * 0.055)}, {float(R * 0.95), float(L * 0.015)}, {float(R * 0.985), float(L * 0.05)}}, kShieldPaint);
    q.hull = b.upload();

    // ---- the hull, cut open
    const Paint wall = p.foam ? kFoam : bare;
    const double thick = std::max(0.045, R * 0.022);
    std::vector<Vector2> in;
    for (auto v = out.rbegin(); v != out.rend(); ++v) in.push_back({float(std::max(0.0, v->x - thick)), v->y});
    Paint lining = bare;
    lining.surface = kPlain;
    spin(b, out, wall, c0, c1);
    spin(b, in, lining, c0, c1);
    for (double a : {c0, c1}) for (size_t i = 0; i + 1 < out.size(); ++i) {
        const double x0 = out[i].x, x1 = out[i + 1].x;
        b.quad(ring(a, x0, out[i].y), ring(a, x1, out[i + 1].y), ring(a, std::max(0.0, x1 - thick), out[i + 1].y), ring(a, std::max(0.0, x0 - thick), out[i].y), kEdge);
    }
    if (p.wall.build == Build::Ribbed && p.kind != Kind::Capsule) {       // drawn coarser than they are, or nobody would see them
        const int up = std::min(44, std::max(10, int(kPi * R / 0.45)));
        for (int i = 0; i <= up; ++i) { const double a = lerp(c0, c1, double(i) / up); if (!drawn) b.tube(ring(a, R - thick, L * 0.01), ring(a, top - thick, L * 0.99), 0.014 + 0.004 * R, lining, 4); else for (size_t k = 0; k + 1 < out.size(); ++k) b.tube(ring(a, std::max(0.0, out[k].x - thick), out[k].y), ring(a, std::max(0.0, out[k + 1].x - thick), out[k + 1].y), 0.014 + 0.004 * R, lining, 4); }
        const int across = std::max(1, std::min(24, int(L / 1.1)));
        for (int k = 1; k <= across; ++k) { const double y = L * k / (across + 1), rr = radiusAt(out, y) - thick; hoop(b, rr - 0.05 - 0.01 * R, y, 0.03, 0.05, lining, c0, c1); }
    }
    if (tank) for (int e = 0; e < 2; ++e) {
        const double rr = (e ? top : R) - thick;
        std::vector<Vector2> d = dome(rr, e ? L : 0, e ? -1 : 1);
        if (e == 0) for (Vector2& v : d) v.y = float(rr * kDome) - v.y;       // the lower end bulges down inside the skirt
        else for (Vector2& v : d) v.y = float(L - rr * kDome) + (float(L) - v.y);
        spin(b, d, lining, c0, c1);
        for (Vector2& v : d) v.x *= 0.985f;
        spin(b, d, lining, c0, c1);
        for (double a : {c0, c1}) for (size_t i = 0; i + 1 < d.size(); ++i) b.quad(ring(a, d[i].x, d[i].y), ring(a, d[i + 1].x, d[i + 1].y), ring(a, d[i + 1].x, d[i + 1].y - thick * 0.7), ring(a, d[i].x, d[i].y - thick * 0.7), kEdge);
    }
    if (tank && q.level > 0.004 && L > (R + top) * kDome) {   // the liquid in it
        Paint wet{rgb(info(p.fluid).color), 0.0f, 0.07f, kPlain};
        wet.color.r = (unsigned char)(wet.color.r * 0.72); wet.color.g = (unsigned char)(wet.color.g * 0.72); wet.color.b = (unsigned char)(wet.color.b * 0.72);
        const double rr = R - thick * 1.6, low = rr * kDome, high = L - top * kDome, end = lerp(low * 0.3, high + top * kDome * 0.9, q.level);
        std::vector<Vector2> body;
        for (int i = 12; i >= 0; --i) { const double a = kPi / 2 * i / 12, y = low * (1 - std::sin(a)); if (y < end) body.push_back({float(rr * std::cos(a)), float(y)}); }
        if (end > low && drawn) for (double y = low; y < std::min(end, high); y += L / 40) body.push_back({float(std::max(0.0, radiusAt(out, y) - thick * 1.6)), float(y)});
        if (end > low) body.push_back({float(drawn ? std::max(0.0, radiusAt(out, std::min(end, high)) - thick * 1.6) : rr), float(std::min(end, high))});
        if (end > high) for (int i = 1; i <= 10; ++i) { const double y = lerp(high, end, i / 10.0), s = (y - high) / (top * kDome); body.push_back({float((top - thick * 1.6) * std::sqrt(std::max(0.0, 1 - s * s))), float(y)}); }
        const double e0 = c0 + 0.02, e1 = c1 - 0.02;
        spin(b, body, wet, e0, e1);
        const double edge = body.empty() ? 0 : body.back().x;
        spin(b, {{float(edge), float(end)}, {0, float(end)}}, wet, e0, e1);
        for (double a : {e0, e1}) for (size_t i = 0; i + 1 < body.size(); ++i) b.quad(ring(a, body[i].x, body[i].y), ring(a, body[i + 1].x, body[i + 1].y), {0, body[i + 1].y, 0}, {0, body[i].y, 0}, wet);
    }
    if (p.kind == Kind::Engines) spin(b, {{float(R - thick), float(L * 0.30)}, {0, float(L * 0.30)}}, kDark, c0, c1);
    if (p.kind == Kind::Capsule) { spin(b, {{0, float(-R * 0.13)}, {float(R * 0.4), float(-R * 0.115)}, {float(R * 0.75), float(-R * 0.055)}, {float(R * 0.95), float(L * 0.015)}, {float(R * 0.985), float(L * 0.05)}}, kShieldPaint, c0, c1); spin(b, {{float(R * 0.93), float(L * 0.14)}, {0, float(L * 0.14)}}, kGrey, c0, c1); }
    q.open = b.upload();

    // ---- what is bolted to the outside
    if (p.kind != Kind::Nose && p.kind != Kind::Capsule) {
        hoop(b, R, 0.0, 0.05 + 0.008 * R, 0.015 + 0.006 * R, q.painted ? kDark : bare);
        hoop(b, top, L, 0.05 + 0.008 * R, 0.015 + 0.006 * R, q.painted ? kDark : bare);
    }
    if (tank && !drawn && std::abs(top - R) < 0.02) {                   // cables and the pressure pipe run past the tanks in a duct
        const double w = clamp(0.06 * R, 0.06, 0.3);
        b.box(ring(0.72, R + w * 0.4, L / 2), {w * 0.6, L / 2, w}, q.painted ? kBlack : kGrey, -0.72);
        b.tube(ring(2.55, R + w * 0.35, 0), ring(2.55, R + w * 0.35, L), w * 0.35, kSteel, 8);
    }
    if (q.logo && q.painted && !drawn) {
        const double h = std::min(L * 0.72, 2.1 * p.d * kLogo.aspect * 0.42);
        for (double a : {-0.75, -0.75 + kPi}) b.hullSign(a, R + 0.012, L / 2, h, kLogo, true);
    }
    if (p.kind == Kind::Capsule) {
        const double lean = std::atan2(R - top, L * 0.8), s = R / 2.2;
        for (double a : {0.35, 1.05, -0.35, -1.05, kPi - 0.35, kPi + 0.35, kPi - 1.05, kPi + 1.05}) {       // windows
            const Vec3 o1 = ring(a, std::cos(lean), std::sin(lean)), side = ring(a + kPi / 2, 1, 0), c = ring(a, radiusAt(out, L * 0.58), L * 0.58);
            Vec3 u = cross(side, o1);
            if (u.y < 0) u = -u;
            const Vec3 w = c + o1 * 0.015, g = c + o1 * 0.03;
            b.quad(w - side * (0.32 * s) - u * (0.42 * s), w - side * (0.26 * s) + u * (0.42 * s), w + side * (0.26 * s) + u * (0.42 * s), w + side * (0.32 * s) - u * (0.42 * s), kBlack);
            b.quad(g - side * (0.21 * s) - u * (0.30 * s), g - side * (0.17 * s) + u * (0.30 * s), g + side * (0.17 * s) + u * (0.30 * s), g + side * (0.21 * s) - u * (0.30 * s), kPaneGlow);
        }
        spin(b, {{float(top * 0.62), float(L)}, {float(top * 0.60), float(L * 1.05)}, {float(top * 0.48), float(L * 1.05)}, {float(top * 0.46), float(L * 0.99)}, {0, float(L * 0.99)}}, kSteel, 0, 2 * kPi, false);
        if (p.escapePush > 0) for (int k = 0; k < 4; ++k) {   // the escape engines
            const double a = kPi / 4 + k * kPi / 2, w = 0.12 * R;
            b.tube(ring(a, R * 0.95, L * 0.10), ring(a, radiusAt(out, L * 0.42) * 0.97, L * 0.42), w, kBlack, 16, w * 0.8);
            b.tube(ring(a, radiusAt(out, L * 0.42) * 0.97, L * 0.42), ring(a, radiusAt(out, L * 0.6) * 0.95, L * 0.6), w * 0.8, kBlack, 16, w * 0.1);
            b.tube(ring(a, R * 0.95, L * 0.10), ring(a, R * 0.97, L * 0.055), w * 0.6, kDark, 14, w * 0.85);
        }
    }
    if (p.kind == Kind::Nose && q.painted) b.hullSign(-0.75, R + 0.012, L * 0.11, std::min(L * 0.13, R * 0.7), kMark, false);
    if (p.kind == Kind::Bay) {
        b.box(ring(-0.75, (R + top) / 2, L / 2), {0.03, std::min(0.42, L * 0.36), std::min(0.36, R * 0.3)}, kDark, 0.75);
        for (double a : {0.4, 2.0, 3.6, 5.1}) { b.tube(ring(a, R + 0.02, L * 0.75), ring(a, R + 0.13, L * 0.75), 0.05, kGrey, 8); b.sphere(ring(a, R + 0.14, L * 0.75), 0.09, kWhite, 6); }
    }
    if (p.kind == Kind::Separator) {                          // the line it parts along, and the small rockets that pull the lower half away
        hoop(b, top, L * 0.96, 0.05, 0.03 + 0.006 * R, kSteel);
        for (int k = 0; k < 4; ++k) { const double a = kPi / 4 + k * kPi / 2, rr = radiusAt(out, L * 0.4), w = clamp(0.05 * R, 0.05, 0.25); b.tube(ring(a, rr + w * 0.6, L * 0.22), ring(a, rr + w * 0.6, L * 0.62), w, kGrey, 12); b.tube(ring(a, rr + w * 0.6, L * 0.62), ring(a, rr + w * 1.2, L * 0.62 + w * 2.2), w * 0.5, kDark, 10, w); }
    }
    if (p.fins.n > 0) {
        const Material& fm = materialOf(r, p.fins.mat);
        const Paint fp = q.painted ? kBlack : Paint{rgb(fm.color), metal(fm) ? 0.92f : 0.0f, 0.32f, kPlain};
        for (int k = 0; k < int(p.fins.n); ++k) {
            const double a = 2 * kPi * (k + 0.5) / p.fins.n, t = std::max(0.02, p.fins.t / 1000);
            b.wing({{-0.05, 0, p.fins.root, t * 1.3}, {p.fins.span, 0, p.fins.tip, t}}, ring(a, R, L * 0.02), ring(a, 1, 0), fp);
        }
    }
    if (p.jets.n > 0) {
        const Thruster& t = thrusterOf(p);
        for (int k = 0; k < int(p.jets.n); ++k) {
            const double a = 2 * kPi * (k + 0.5) / p.jets.n, w = std::max(0.03, t.d / 2);
            if (p.jets.down) {
                const double y = L * 0.3;
                b.tube(ring(a, R + w, y), ring(a, R + w, y + t.len * 0.45), w * 0.42, kSteel, 10);
                b.tube(ring(a, R + w, y), ring(a, R + w, y - t.len * 0.55), w * 0.35, kDark, 12, w);
                b.box(ring(a, R + w * 0.4, y + t.len * 0.25), {w * 0.5, w * 0.4, w * 0.4}, kGrey, -a);
            } else {
                b.box(ring(a, radiusAt(out, L / 2) + 0.03, L / 2), {0.05, w * 1.5, w * 1.5}, q.painted ? kDark : kGrey, -a);
                b.tube(ring(a, radiusAt(out, L / 2) + 0.05, L / 2), ring(a, radiusAt(out, L / 2) + 0.06 + std::min(0.35, t.len * 0.4), L / 2), w * 0.4, kSteel, 12, w);
            }
        }
    }
    b.box({0, L / 2, 0}, {0.001, 0.001, 0.001}, kDark);       // never quite empty
    q.extras = b.upload();

    // ---- what shows when it is open
    if (p.kind == Kind::Engines) {                            // the frame that carries the push, and the feed pipes
        const double y = L * 0.62;
        for (int k = 0; k < 4; ++k) { const double a = k * kPi / 4; b.tube(ring(a, R * 0.95, y), ring(a + kPi, R * 0.95, y), 0.05 * R + 0.03, kGrey, 6); }
        for (int k = 0; k < 8; ++k) { const double a = k * kPi / 4; b.tube(ring(a, R * 0.94, L * 0.97), ring(a, R * 0.35, y), 0.03 * R + 0.02, kGrey, 6); }
        b.tube({0, y, 0}, {0, L, 0}, 0.12 * R, kSteel, 14);
    } else if (p.kind == Kind::Bay) {
        const int n = clamp(int(2 * kPi * R / 1.4), 3, 14);
        for (int k = 0; k < n; ++k) { const double a = 2 * kPi * k / n; b.box(ring(a, R * 0.70, L * 0.46), {R * 0.13, L * (k % 3 ? 0.24 : 0.34), std::min(0.5, R * 0.2)}, k % 4 == 1 ? kGold : k % 2 ? kWall : kDark, -a); }
        slab(b, R * 0.96, L * 0.09, kGrey);
    } else if (p.kind == Kind::Nose && p.cargo > 0) {         // a satellite, as big as its weight asks for at 90 kg/m3
        const double w = std::min(R * 0.62, std::cbrt(p.cargo / 90) * 0.42), h = std::min(L * 0.30, w * 1.35), y = h + L * 0.06;
        b.tube({0, 0, 0}, {0, y - h, 0}, R * 0.6, kDark, 24, w * 0.8);
        b.box({0, y, 0}, {w, h, w}, kGold);
        for (double s : {-1.0, 1.0}) for (int k = 0; k < 3; ++k) b.box({s * (w + 0.05 + 0.07 * k), y, 0}, {0.02, h * 0.92, w * 0.8}, kCells);
        b.tube({0, y + h, 0}, {0, y + h * 1.25, 0}, w * 0.6, kWhite, 28, w * 0.08);
    } else if (p.kind == Kind::Capsule) {
        const double s = R / 2.2;
        for (int k = 0; k < std::min(10, int(p.crew)); ++k) {     // seats on their backs, feet up
            const double x = (k % 4 - (std::min(4.0, p.crew) - 1) / 2.0) * 0.72 * s, y = L * (0.24 + 0.26 * (k / 4)), z = -0.1 * s;
            b.box({x, y, z}, {0.24 * s, 0.05 * s, 0.42 * s}, kSeat); b.box({x, y + 0.20 * s, z + 0.44 * s}, {0.24 * s, 0.22 * s, 0.05 * s}, kSeat);
            b.box({x, y + 0.14 * s, z - 0.10 * s}, {0.15 * s, 0.09 * s, 0.28 * s}, kWhite); b.sphere({x, y + 0.14 * s, z - 0.46 * s}, 0.14 * s, kWhite, 8);
        }
        for (int k = 0; k < 6; ++k) b.sphere(ring(k * kPi / 3, R * 0.62, L * 0.09), 0.2 * s, kGold, 8);
        b.box({0, L * 0.72, 0}, {0.7 * s, 0.05, 0.3 * s}, kDark);
    } else if (tank) {
        b.tube({0, 0, 0}, {0, L * 0.02 + 0.05, 0}, 0.07 * R + 0.02, kSteel, 12);
    }
    b.box({0, L / 2, 0}, {0.001, 0.001, 0.001}, kDark);
    q.guts = b.upload();
    q.made = true;
}

void RocketModel::make(const Rocket& design, const Report& given, bool pad) {
    Rocket r = design;
    report_ = given;
    sides_ = TestFlight::spread(r, report_);
    const Report& report = report_;
    const size_t main = design.parts.size();
    const size_t n = r.parts.size();
    while (pieces_.size() > n) { for (Mesh* m : {&pieces_.back().hull, &pieces_.back().open, &pieces_.back().extras, &pieces_.back().guts}) if (m->vertexCount) UnloadMesh(*m); pieces_.pop_back(); }
    pieces_.resize(n);
    int longest = -1;
    for (size_t i = 0; i < main; ++i) if (r.parts[i].kind == Kind::Tank && (longest < 0 || r.parts[i].L * r.parts[i].d > r.parts[size_t(longest)].L * r.parts[size_t(longest)].d)) longest = int(i);
    motors_.clear();
    for (size_t i = 0; i < n; ++i) {
        const Built& o = report.parts[i];
        Piece& q = pieces_[i];
        const bool painted = look_ != Look::Bare, logo = int(i) == longest;
        const double level = o.cap > 0 ? o.prop / o.cap : 0;
        const Material *a = &materialOf(r, r.parts[i].wall.mat);
        if (!q.made || !(q.part == r.parts[i]) || q.top != o.top || q.low != o.low || q.painted != painted || q.logo != logo || std::abs(q.level - level) > 1e-6 || a->made) {
            q.part = r.parts[i]; q.top = o.top; q.low = o.low; q.painted = painted; q.logo = logo; q.level = level;
            build(q, r);
        }
        q.y0 = o.y0; q.y1 = o.y1;
        if (o.hasEngine && i < main) for (int k = 0; k < int(r.parts[i].n); ++k) {
            TestFlight::Motor m;
            const Vec3 at = seat(int(r.parts[i].n), o.e.d, r.parts[i].d, k);
            m.part = int(i); m.pos = {at.x, o.y0 + r.parts[i].L * 0.35 - o.e.len, at.z};
            motors_.push_back(m);
        }
    }

    for (const TestFlight::Side& s : sides_) for (const TestFlight::Motor& m : TestFlight::engines(r, report, s)) motors_.push_back(m);
    // The struts that hold the branches, slanted like the ones that are weighed
    for (Mesh& m : struts_) if (m.vertexCount) UnloadMesh(m);
    struts_.assign(sides_.size(), {});
    for (size_t k = 0; k < sides_.size(); ++k) {
        const TestFlight::Side& s = sides_[k];
        const Branch& br = r.branches[size_t(s.branch)];
        const Built& topmost = report.parts[size_t(s.first)];
        MeshBuilder b;
        double wide = 0;
        for (int i = s.first; i <= s.last; ++i) wide = std::max(wide, report.parts[size_t(i)].R);
        const int each = int(std::min(12.0, br.join.n));
        const double thick = clamp(std::sqrt(br.join.area * 1e-4 / kPi) * 1.6, 0.02, 0.4), slant = std::max(0.1, br.gap);
        const Vec3 along = normalize(cross(s.up, s.in));
        for (double h : {0.08, 0.86}) for (int z = 0; z < each; ++z) {
            const double side = each > 1 ? (double(z) / (each - 1) - 0.5) * wide * 0.9 : 0, y = topmost.y1 * h;
            const Vec3 from = s.foot + s.up * y + along * side + s.in * (std::sqrt(std::max(0.0, wide * wide - side * side)) * 0.93), to = s.foot + s.up * (y + slant * (z % 2 ? 1 : -0.4)) + along * (side * 0.8) + s.in * (wide + br.gap + 0.12 * wide);
            b.tube(from, to, thick, kSteel, 8);
            b.sphere(from, thick * 1.5, kDark, 6);
        }
        b.box(s.foot, {0.001, 0.001, 0.001}, kDark);
        struts_[k] = b.upload();
    }

    // The pad: a table as wide as the rocket, and a tower with an arm to every tank and the crew
    mount_ = mountHeight(report);
    const double body = main ? r.parts[main - 1].d / 2 : 2;
    stand_ = body;
    for (const TestFlight::Motor& m : motors_) if (m.part == int(main) - 1) stand_ = std::max(stand_, std::hypot(m.pos.x, m.pos.z) + report.parts[size_t(m.part)].e.d / 2 + 0.1);
    double outer = 0;                                          // boosters that reach down to the table need room too
    for (const TestFlight::Side& s : sides_) {
        double wide = 0;
        for (int i = s.first; i <= s.last; ++i) wide = std::max(wide, report.parts[size_t(i)].wide);
        const double far = std::hypot(s.foot.x, s.foot.z) + wide;
        outer = std::max(outer, far);
        if (s.foot.y < 1.5) stand_ = std::max(stand_, far + 0.15);
    }
    if (stand_ < body + 0.25) stand_ = body;
    if (!pad) return;
    const double R = stand_, height = std::max(8.0, report.height);
    double widest = std::max(R, outer);
    for (const Part& p : r.parts) widest = std::max(widest, p.d / 2);
    std::vector<double> at;
    for (size_t i = 0; i < main; ++i) if (r.parts[i].kind == Kind::Tank || (r.parts[i].kind == Kind::Capsule && r.parts[i].crew > 0)) {
        const double y = mount_ + (r.parts[i].kind == Kind::Tank ? report.parts[i].y1 - r.parts[i].L * 0.12 : report.parts[i].y0 + r.parts[i].L * 0.55);
        if (at.empty() || std::abs(at.back() - y) > 3.2) at.push_back(y);
    }
    const double H = std::max(18.0, (mount_ + height) * 0.97);
    if (std::abs(R - padR_) < 0.02 && std::abs(H - tower_) < 0.6 && std::abs(mount_ - padH_) < 0.05 && at.size() == armsAt_.size() && pad_.vertexCount) return;
    if (pad_.vertexCount) UnloadMesh(pad_);
    if (arms_.vertexCount) UnloadMesh(arms_);
    padR_ = R; padH_ = mount_; tower_ = H; armsAt_ = at;
    MeshBuilder b;
    const double top = mount_, hole = R * 0.985, rim = R + 1.6 + 0.45 * R, deep = 0.7 + 0.14 * R;
    b.revolve({{float(hole), float(top - deep)}, {float(rim), float(top - deep)}, {float(rim + 0.25), float(top - deep + 0.25)}, {float(rim + 0.25), float(top - 0.3)}, {float(rim), float(top)}, {float(hole + 0.02), float(top)}, {float(hole), float(top - deep)}}, kSlab, {}, 48);
    const int legs = R > 6 ? 8 : R > 2.5 ? 6 : 4;
    for (int i = 0; i < legs; ++i) {
        const double a = (i + 0.5) * 2 * kPi / legs, w = 0.22 + 0.10 * R;
        b.box(ring(a, rim - w, (top - deep) / 2), {w, (top - deep) / 2 + 0.2, w}, kSlab, -a);
        b.tube(ring(a, rim + 1.2 + 0.2 * R, 0), ring(a, rim - 0.2, top - deep), 0.10 + 0.05 * R, kGantry, 8);
        b.box(ring(a, R + 0.25 + 0.06 * R, top + 0.16 + 0.05 * R), {0.14 + 0.05 * R, 0.18 + 0.06 * R, 0.10 + 0.04 * R}, kDark, -a);       // clamps
    }
    if (R > body) for (int i = 0; i < 4; ++i) { const double a = (i + 0.5) * kPi / 2; b.box(ring(a, (R + body) / 2 + 0.3, top - 0.18), {(R - body) / 2 + 0.4, 0.18, 0.16 + 0.03 * R}, kGantry, -a); }     // beams in to the hull
    const double wedge = std::max(0.8, (top - deep) * 0.45);                                    // splits the flame east and west
    for (double s : {1.0, -1.0}) {
        b.quad({0, wedge, -R}, {0, wedge, R}, {s * R * 1.5, 0.05, R}, {s * R * 1.5, 0.05, -R}, kDark);
        b.triangle({0, wedge, s * R}, {-R * 1.5, 0, s * R}, {R * 1.5, 0, s * R}, kSlab);
        b.box({0, (top - deep) * 0.4, s * (rim + 2.2)}, {rim * 1.6, (top - deep) * 0.4, 0.35}, kSlab);
        b.pipe({{s * (rim + 14), 0.6, 12}, {s * (rim + 4), 0.6, rim * 0.9}, {s * (rim + 0.6), top - 0.4, 0.5}}, 0.22 + 0.03 * R, kSteel, 10);
    }
    for (int k = 0; k < 16; ++k) { const double a = k * kPi / 8; b.tube(ring(a, rim * 0.96, top), ring(a, (hole + rim) / 2, top + 0.35), 0.07 + 0.012 * R, kSteel, 6); }
    // Tower
    const double w = clamp(3.4 + H * 0.035, 3.6, 8);
    reach_ = std::max(rim, widest) + 3.2 + w / 2;
    const Vec3 tower{-reach_, 0, 0};
    b.box(tower + Vec3{0, 0.5, 0}, {w * 0.75, 0.5, w * 0.75}, kSlab);
    const int bays = std::max(3, int(H / 6));
    b.truss(tower + Vec3{0, 1, 0}, H, w, bays, 0.14 + H * 0.0018, kGantry);
    b.box(tower + Vec3{-w * 0.16, H / 2, w * 0.16}, {w * 0.18, H / 2, w * 0.18}, kDarkWall);
    for (double z : {-0.32, -0.24}) b.tube(tower + Vec3{w * 0.42, 1, w * z}, tower + Vec3{w * 0.42, H, w * z}, 0.10, kSteel, 6);
    for (double y = 12; y < H - 3; y += 12) { b.box(tower + Vec3{0, y, 0}, {w * 0.56, 0.08, w * 0.56}, kDark); railing(b, tower + Vec3{0, y + 0.08, 0}, w * 0.55, w * 0.55); }
    for (double y = 7; y < H; y += 8) for (double s : {-1.0, 1.0}) b.box(tower + Vec3{w * 0.52, y, s * w * 0.52}, {0.08, 0.35, 0.08}, kLampOn);
    b.box(tower + Vec3{0, H + 1.4, 0}, {w * 0.56, 0.4, w * 0.56}, kDark);
    railing(b, tower + Vec3{0, H + 1.8, 0}, w * 0.55, w * 0.55);
    b.tube(tower + Vec3{-w * 0.4, H, -w * 0.4}, tower + Vec3{-w * 0.4, H + 12, -w * 0.4}, 0.12, kGrey, 6, 0.04);
    b.box(tower + Vec3{-w * 0.4, H + 12.1, -w * 0.4}, {0.22, 0.22, 0.22}, kRed);
    pad_ = b.upload();
    // The arms swing about the corner of the tower
    for (double y : at) {
        const size_t part = [&] { size_t best = 0; double d = 1e9; for (size_t i = 0; i < main; ++i) { const double m = std::abs(mount_ + (report.parts[i].y0 + report.parts[i].y1) / 2 - y) - r.parts[i].L / 2; if (m < d) { d = m; best = i; } } return best; }();
        const double len = reach_ - w / 2 - r.parts[part].d / 2 - 0.12;
        const bool crew = r.parts[part].kind == Kind::Capsule;
        if (crew) { b.box({len / 2, y, 0}, {len / 2, 1.15, 0.85}, kWall); b.box({len / 2, y + 0.25, 0.87}, {len / 2 - 0.3, 0.32, 0.03}, kPaneGlow); b.box({len / 2, y + 0.25, -0.87}, {len / 2 - 0.3, 0.32, 0.03}, kPaneGlow); }
        else {
            for (double z : {-0.5, 0.5}) for (double h : {0.0, 1.0}) b.tube({0, y + h, z}, {len, y + h * 0.7, z * 0.8}, 0.08, kGantry, 6);
            const int k = std::max(2, int(len / 1.4));
            for (int i = 0; i < k; ++i) for (double z : {-0.5, 0.5}) b.tube({len * i / k, y, z}, {len * (i + 1) / k, y + 0.95, z}, 0.045, kGantry, 5);
            b.sagging({0, y - 0.3, 0}, {len, y + 0.2, 0}, 0.8, 0.11, kDark);
            b.box({len - 0.1, y + 0.35, 0}, {0.16, 0.5, 0.45}, kDark);
        }
    }
    b.box({0, 1, 0}, {0.01, 0.01, 0.01}, kDark);
    arms_ = b.upload();
    if (!mast_.vaoId) {
        b.box({0, 0.35, 0}, {2, 0.5, 2}, kSlab);
        b.truss({}, 96, 2.6, 22, 0.11, kGantry);
        b.tube({0, 96, 0}, {0, 118, 0}, 0.24, kWhite, 10, 0.1);
        b.box({0, 118.2, 0}, {0.25, 0.25, 0.25}, kRed);
        mast_ = b.upload();
    }
    reach_ -= w / 2;
}

void RocketModel::addPad(Frame& f, double away) const {
    DrawItem d;
    d.pos = kPad;
    d.lamp = 0.25 + 1.2 * (1 - smoothstep(0.02, 0.35, f.sun.y));
    d.mesh = &pad_;
    f.items.push_back(d);
    d.mesh = &arms_;
    d.pos = kPad + Vec3{-reach_, 0, 0};
    d.rot = axisAngle({0, 1, 0}, -smoothstep(0, 1, away) * 108 * kDeg);
    f.items.push_back(d);
    // Lightning masts. One that stands in the way of the camera is left out
    d.mesh = &mast_;
    d.rot = {};
    const Vec3 eye = f.view.pos - kPad, flat{eye.x, 0, eye.z};
    const double far = std::max(1.0, length(flat));
    for (int k = 0; k < 3; ++k) {
        const Vec3 at = ring(0.55 + k * 2 * kPi / 3 + 0.6, 58, 0);
        const double along = dot(at, flat) / far, aside = length(at - flat * (along / far));
        if (eye.y < 200 && along > 0 && along < far + 5 && aside < 4 + 0.22 * (far - along)) continue;
        d.pos = kPad + at;
        f.items.push_back(d);
    }
}

void RocketModel::add(Frame& f, const Pose& pose, double origin, int first, int last, const std::vector<TestFlight::Motor>& motors, double cut, const Touch& touch, const std::vector<TestFlight::Side>* sides) const {
    const bool open = look_ == Look::Inside;
    auto part = [&](const Pose& pose, double origin, int i, double cut) {
        const Piece& p = pieces_[size_t(i)];
        DrawItem d;
        d.pos = pose.pos + pose.rot.rotate({0, p.y0 - origin, 0});
        d.rot = pose.rot;
        if (touch) touch(i, d);
        if (d.scale.x <= 0) return;
        d.mesh = &p.extras;
        f.items.push_back(d);
        if (open) {
            d.mesh = &p.guts;
            f.items.push_back(d);
            d.rot = pose.rot * axisAngle({0, 1, 0}, -cut);
            d.mesh = &p.open;
        } else d.mesh = &p.hull;
        f.items.push_back(d);
    };
    for (int i = std::max(0, first); i <= last && i < int(pieces_.size()); ++i) part(pose, origin, i, cut);
    if (sides) for (const TestFlight::Side& s : *sides) if (s.last < int(pieces_.size())) {
        const Quat turn = fromTo({0, 1, 0}, s.up);
        const Pose own{pose.pos + pose.rot.rotate(s.foot - Vec3{0, origin, 0}), pose.rot * turn};
        for (int i = s.first; i <= s.last; ++i) part(own, 0, i, cut);
        for (size_t k = 0; k < sides_.size(); ++k) if (sides_[k].first == s.first && struts_[k].vertexCount) {
            DrawItem d;
            d.pos = pose.pos + pose.rot.rotate({0, -origin, 0}); d.rot = pose.rot; d.mesh = &struts_[k];
            if (touch) touch(s.first, d);
            f.items.push_back(d);
        }
    }
    for (const TestFlight::Motor& m : motors) {
        if ((m.side < 0 && (m.part < first || m.part > last)) || size_t(m.part) >= report_.parts.size()) continue;
        const rocket::Engine& e = report_.parts[size_t(m.part)].e;
        const int many = std::max(1, e.chambers);              // nozzles that share one set of pumps
        rocket::Engine one = e;
        if (many > 1) one.d = e.d * (many == 2 ? 0.47 : 0.41);
        const Bell& b = bell(one);
        const Quat swing = fromTo({0, 1, 0}, m.up) * axisAngle({1, 0, 0}, m.leanZ) * axisAngle({0, 0, 1}, -m.leanX);
        const Vec3 pivot = m.pos + m.up * e.len;
        DrawItem d;
        d.pos = pose.pos + pose.rot.rotate(pivot - Vec3{0, origin, 0}) + (pose.rot * swing).rotate({0, -e.len, 0});
        d.rot = pose.rot * swing;
        d.mesh = &b.mesh;
        if (touch) touch(m.part, d);
        if (d.scale.x <= 0) continue;
        d.scale = Vec3{b.scale, b.scale, b.scale};
        d.soot = m.dead ? 1 : 0;
        d.heat = 288; d.frost = 0; d.throttle = m.throttle;
        const Vec3 middle = d.pos;
        for (int k = 0; k < many; ++k) {
            if (many > 1) d.pos = middle + d.rot.rotate(ring((k + 0.5) * 2 * kPi / many, (e.d - one.d) / 2, 0));
            f.items.push_back(d);
        }
    }
}

std::vector<Seen::Vent> RocketModel::vents() const {
    std::vector<Seen::Vent> v;
    for (size_t i = 0; i < (sides_.empty() ? pieces_.size() : size_t(sides_[0].first)); ++i) {
        const Piece& p = pieces_[i];
        if (p.part.kind == Kind::Tank && p.part.fluid != Fluid::Kerosene && p.level > 0 && v.size() < 6) v.push_back({p.y1 - p.part.L * 0.1, 1.9 + 1.7 * double(i), p.top});
    }
    return v;
}

// ---- The place itself -----------------------------------------------------------------------------

void Models::loadBeach() {
    MeshBuilder b;
    b.place(kPad + Vec3{0, -0.15, 0});
    for (Vec3 at : {Vec3{60, 0, 48}, Vec3{60, 0, -48}, Vec3{-64, 0, 56}, Vec3{-64, 0, -56}}) {        // floodlights, where common.glsl has them
        b.box(at + Vec3{0, 0.4, 0}, {1.4, 0.4, 1.4}, kSlab);
        b.truss(at, 23, 1.5, 8, 0.07, kGantry);
        const double turn = std::atan2(at.z, -at.x);
        b.box(at + Vec3{0, 24, 0}, {0.3, 1.5, 2.6}, kDark, turn);
        for (int i = -2; i <= 2; ++i) for (int k = 0; k < 2; ++k) b.box(at + Vec3{0, 23.3 + 1.3 * k, 0} + axisAngle({0, 1, 0}, turn).rotate(Vec3{0.32, 0, i * 1.0}), {0.08, 0.45, 0.38}, kLampOn, turn);
    }
    // Tanks, pumps and the hut
    const Paint cold{{212, 215, 219, 255}, 0.1f, 0.35f, kColdTank};
    for (int i = 0; i < 3; ++i) {
        const Vec3 at{-86, 0, -26.0 + i * 13};
        b.revolve({{4.2f, 0}, {4.2f, 1}, {3.9f, 1}, {3.9f, 15}, {3.6f, 16.4f}, {2.6f, 17.6f}, {1.2f, 18.2f}, {0, 18.3f}}, cold, at, 40, true);
        for (float y : {5.0f, 10.0f}) b.revolve({{3.9f, y}, {4.0f, y + 0.05f}, {4.0f, y + 0.25f}, {3.9f, y + 0.3f}}, kGrey, at, 40);
        b.pipe({at + Vec3{4.0, 1.2, 0}, {-70, 1.2, at.z}, {-70, 1.2, 0}}, 0.18, kSteel);
        railing(b, at + Vec3{0, 17.8, 0}, 1.2, 1.2);
    }
    for (double z : {-0.5, 0.5}) b.tube({-70, 1.2, z}, {-14, 1.2, z}, 0.22, kSteel, 10);
    for (int k = 0; k < 9; ++k) b.box({-68.0 + k * 6.5, 0.6, 0}, {0.15, 0.6, 1.1}, kGantry);
    const Vec3 bulb{-52, 0, -62};
    for (int k = 0; k < 6; ++k) b.tube(bulb + ring(k * kPi / 3, 4.6, 0), bulb + ring(k * kPi / 3, 3.2, 26), 0.28, kWhite, 10);
    std::vector<Vector2> round;
    for (int i = 0; i <= 16; ++i) { const double a = -kPi / 2 + kPi * i / 16; round.push_back({float(5.2 * std::cos(a)), float(31 + 6 * std::sin(a))}); }
    b.revolve(round, kWhite, bulb, 48, true);
    b.tube(bulb, bulb + Vec3{0, 26, 0}, 0.7, kWhite, 14);
    const Vec3 hut{-92, 0, 44};
    b.box(hut + Vec3{0, 3.2, 0}, {9, 3.2, 6}, kWall);
    b.box(hut + Vec3{0.1, 4.2, 0}, {9, 0.8, 6.1}, {{14, 18, 24, 255}, 0, 0.08f, kGlass});
    b.box(hut + Vec3{0, 6.6, 0}, {9.6, 0.25, 6.6}, kDark);
    b.sign(hut + Vec3{9.12, 2.1, 0}, {0, 0, -1}, {0, 1, 0}, 1.3, kLogo);
    b.tube(hut + Vec3{-5, 6.6, -3}, hut + Vec3{-5, 14, -3}, 0.1, kGrey, 6);
    b.box({-70, 2.4, 78}, {14, 2.4, 0.5}, kSlab, 0.5);        // the name of the place
    b.sign(Vec3{-70, 2.4, 78} + axisAngle({0, 1, 0}, 0.5).rotate({0, 0, -0.54}), axisAngle({0, 1, 0}, 0.5).rotate({-1, 0, 0}), {0, 1, 0}, 3.2, kLogo);
    vehicle(b, {-60, 0, 34}, 0.4, Wheels::Truck, {214, 216, 218, 255});
    vehicle(b, {-66, 0, 26}, 0.1, Wheels::Tanker, {200, 204, 208, 255});
    vehicle(b, {-80, 0, 50}, 1.5, Wheels::Car, {40, 66, 104, 255});
    vehicle(b, {-80, 0, 46}, 1.6, Wheels::Car, {190, 192, 195, 255});
    // Fence, open to the road and down to the beach
    for (int i = 0; i < 120; ++i) {
        const double a = i * kPi / 60;
        if (std::abs(std::remainder(a - (kPi - 0.107), 2 * kPi)) < 0.09) continue;
        const Vec3 p = ring(a, 94, 0), q = ring(a + kPi / 60, 94, 0);
        b.tube(p, p + Vec3{0, 2.2, 0}, 0.06, kGrey, 5);
        for (double y : {0.3, 1.2, 2.1}) b.tube(p + Vec3{0, y, 0}, q + Vec3{0, y, 0}, 0.022, kGrey, 3);
    }
    b.place();
    beach = b.upload();
}

}  // namespace salvus
