#include "hall.hpp"

#include <algorithm>
#include <cmath>

namespace salvus {
namespace {
const Paint kSheet{{186, 190, 195, 255}, 0.1f, 0.55f, kCladding}, kSheetLow{{74, 84, 96, 255}, 0.1f, 0.55f, kCladding}, kRoofing{{120, 124, 130, 255}, 0.1f, 0.7f, kCladding};
const Paint kBeam{{92, 100, 110, 255}, 0.25f, 0.55f, kSteelwork}, kYellowSteel{{222, 166, 30, 255}, 0.05f, 0.5f, kSteelwork}, kOrange{{204, 92, 28, 255}, 0.05f, 0.5f, kSteelwork};
const Paint kConcreteFloor{{104, 107, 110, 255}, 0, 0.30f, kConcrete}, kApron{{126, 123, 117, 255}, 0, 0.9f, kConcrete}, kLineYellow{{216, 170, 34, 255}, 0, 0.55f, kPlain}, kLineWhite{{214, 216, 218, 255}, 0, 0.55f, kPlain};
const Paint kDark{{42, 45, 50, 255}, 0.4f, 0.5f, kPlain}, kSteel{{176, 180, 186, 255}, 0.9f, 0.35f, kPlain}, kGrate{{104, 108, 114, 255}, 0.6f, 0.6f, kPlain}, kRubber{{20, 20, 22, 255}, 0, 0.9f, kPlain};
const Paint kLampGlass{{255, 244, 226, 255}, 0, 0.4f, kLamp}, kRedPaint{{176, 36, 30, 255}, 0.05f, 0.45f, kPlain}, kBluePaint{{42, 82, 134, 255}, 0.05f, 0.45f, kPlain}, kCrate{{208, 210, 212, 255}, 0.05f, 0.5f, kPlain}, kWood{{150, 112, 72, 255}, 0, 0.85f, kPlain};

Vec3 ring(double a, double r, double y) { return {r * std::cos(a), y, r * std::sin(a)}; }
void drop(Mesh& m) { if (m.vertexCount) UnloadMesh(m); m = {}; }

// A flat ring painted on the floor
void band(MeshBuilder& b, double r, double w, double y, const Paint& p) {
    for (int i = 0; i < 72; ++i) { const double a = i * kPi / 36, c = (i + 1) * kPi / 36; b.quad(ring(a, r, y), ring(c, r, y), ring(c, r + w, y), ring(a, r + w, y), p); }
}
void strip(MeshBuilder& b, double x0, double z0, double x1, double z1, double y, const Paint& p) { b.quad({x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}, p); }

// One wall along `way`, from a to b: columns, sheets, a band of windows high up. A hole from da to db, dh high
struct Side { Vec3 from, way, in; double length, height; double da = 0, db = 0, dh = 0; };
void wall(MeshBuilder& b, const Side& s) {
    const double yaw = std::abs(s.way.x) > 0.5 ? 0 : kPi / 2, low = std::min(3.2, s.height * 0.12), sill = s.height * 0.74, top = sill + std::min(3.0, s.height * 0.08);
    auto sheet = [&](double a, double c, double y0, double y1, const Paint& p) { if (c - a > 0.05 && y1 - y0 > 0.05) b.box(s.from + s.way * ((a + c) / 2) - s.in * 0.2 + Vec3{0, (y0 + y1) / 2, 0}, {(c - a) / 2, (y1 - y0) / 2, 0.12}, p, yaw); };
    auto run = [&](double a, double c, double from) {
        sheet(a, c, from, std::max(from, low), kSheetLow); sheet(a, c, std::max(from, low), std::max(from, sill), kSheet); sheet(a, c, std::max(from, top), s.height, kSheet);
    };
    if (s.dh > 0) { run(0, s.da, 0); run(s.da, s.db, s.dh); run(s.db, s.length, 0); } else run(0, s.length, 0);
    const double step = std::max(6.0, s.height * 0.2);
    const int n = std::max(2, int(std::round(s.length / step)));
    for (int i = 0; i <= n; ++i) {
        const double at = s.length * i / n;
        if (s.dh > 0 && at > s.da - 0.3 && at < s.db + 0.3) continue;
        const Vec3 p = s.from + s.way * at + s.in * 0.35;
        const double w = 0.16 + s.height * 0.004;
        b.box(p + Vec3{0, s.height / 2, 0}, {w, s.height / 2, 0.06}, kBeam, yaw); b.box(p + s.in * (w * 2) + Vec3{0, s.height / 2, 0}, {w, s.height / 2, 0.06}, kBeam, yaw);
        b.box(p + s.in * w + Vec3{0, s.height / 2, 0}, {0.05, s.height / 2, w}, kBeam, yaw);
    }
    for (int i = 0; i < n * 4; ++i) { const double at = s.length * (i + 0.5) / (n * 4); if (s.dh > top && at > s.da && at < s.db) continue; b.box(s.from + s.way * at - s.in * 0.15 + Vec3{0, (sill + top) / 2, 0}, {0.05, (top - sill) / 2, 0.08}, kBeam, yaw); }
    for (double y : {low, s.height * 0.42, sill, top}) for (const auto& [a, c] : {std::pair{0.0, s.dh > y ? s.da : s.length}, std::pair{s.dh > y ? s.db : s.length, s.length}}) if (c - a > 0.1) b.box(s.from + s.way * ((a + c) / 2) + s.in * 0.05 + Vec3{0, y, 0}, {(c - a) / 2, 0.11, 0.1}, kBeam, yaw);
    // The rail the crane runs on
    b.box(s.from + s.way * (s.length / 2) + s.in * 0.9 + Vec3{0, s.height - 5.2, 0}, {s.length / 2, 0.35, 0.25}, kYellowSteel, yaw);
}
}  // namespace

void Hall::fit(double top, double widest, double foot, double body, double mount) {
    // The building comes in sizes, each a quarter larger, so it does not change with every part
    double need = 20;
    while (need < top) need *= 1.28;
    double around = 2.5;
    while (around < widest) around *= 1.4;
    if (need > top_ * 1.001 || need < top_ * 0.6 || around != wide_) {
        if (need < top_ && need * 1.3 > top_) need = top_;
        top_ = need; wide_ = around;
        H_ = need * 1.2 + 11;
        x1_ = 11 + need * 0.42 + around; z0_ = -(12 + need * 0.38 + around);
        x0_ = -(26 + need * 3.0); z1_ = 26 + need * 2.6;
        doorA_ = -2 - need * 0.06; doorB_ = 12 + need * 0.52; doorH_ = std::min(H_ - 8, need * 0.98 + 5);
        walls();
        reach_ = -1;
    }
    double steps = 3;
    while (steps * 5.2 + 1 < std::max(top, 14.0)) ++steps;
    if (reach_ != wide_ || tall_ != steps) { reach_ = wide_; tall_ = steps; tower(); }
    if (std::abs(foot - foot_) > 0.02 || std::abs(body - body_) > 0.02 || std::abs(mount - mount_) > 0.04) { foot_ = foot; body_ = body; mount_ = mount; stand(); }
}

void Hall::walls() {
    for (Mesh* m : {&floor_, &north_, &east_, &south_, &west_, &roof_, &gear_, &bridge_, &hook_}) drop(*m);
    MeshBuilder b;
    const double y = kFloor, far = 60 + top_ * 0.6;
    // Slabs, so the joints show, and the yard around the building
    const double slab = std::max(6.0, top_ * 0.2);
    b.box({(x0_ + x1_) / 2, -0.55, (z0_ + z1_) / 2}, {(x1_ - x0_) / 2 + far, 0.6, (z1_ - z0_) / 2 + far}, kApron);
    for (double x = x0_; x < x1_ - 0.1; x += slab) for (double z = z0_; z < z1_ - 0.1; z += slab) {
        const double c = std::min(x1_, x + slab) - 0.02, d = std::min(z1_, z + slab) - 0.02;
        b.quad({x, y, z}, {x, y, d}, {c, y, d}, {c, y, z}, kConcreteFloor);
    }
    const double r = wide_ + 3.6;
    band(b, r, 0.16, y + 0.012, kLineYellow);
    band(b, r + 0.4, 0.05, y + 0.012, kLineYellow);
    for (int i = 0; i < 24; ++i) { const double a = i * kPi / 12; b.quad(ring(a, r + 0.55, y + 0.012), ring(a + 0.05, r + 0.55, y + 0.012), ring(a + 0.05, r + 1.0, y + 0.012), ring(a, r + 1.0, y + 0.012), kLineYellow); }
    const double lane = r + 3;                                            // a way for the forklift, along the walls
    for (double off : {0.0, 4.0}) { strip(b, x0_ + 4, z0_ + 4 + off, x1_ - 4, z0_ + 4.12 + off, y + 0.012, kLineWhite); strip(b, x1_ - 4.12 - off, z0_ + 4, x1_ - 4 - off, z1_ - 4, y + 0.012, kLineWhite); }
    for (double z : {doorA_ + 1.2, doorB_ - 1.3}) strip(b, lane, z, x1_ + 30, z + 0.12, y + 0.012, kLineYellow);
    b.quad({x1_ - 1, y + 0.01, doorA_}, {x1_ - 1, y + 0.01, doorB_}, {x1_ + 6, 0.06, doorB_}, {x1_ + 6, 0.06, doorA_}, kApron);
    floor_ = b.upload();

    wall(b, {{x0_, 0, z0_}, {1, 0, 0}, {0, 0, 1}, x1_ - x0_, H_});
    b.sign({std::min(x1_ - top_ * 0.30, x1_ - 9), H_ * 0.56, z0_ + 0.12}, {1, 0, 0}, {0, 1, 0}, std::max(1.8, top_ * 0.075), kLogo);
    north_ = b.upload();
    wall(b, {{x1_, 0, z0_}, {0, 0, 1}, {-1, 0, 0}, z1_ - z0_, H_, doorA_ - z0_, doorB_ - z0_, doorH_});
    // The door leaves, slid to the sides, and their frame
    const double leaf = (doorB_ - doorA_) / 4;
    for (int s = 0; s < 2; ++s) for (int k = 0; k < 2; ++k) {
        const double z = s ? doorB_ + leaf * 0.5 : doorA_ - leaf * 0.5, x = x1_ - 1.5 - 0.35 * k;
        b.box({x, doorH_ / 2, z + (s ? 1 : -1) * 0.25 * k}, {0.12, doorH_ / 2, leaf * 0.5}, Paint{{210, 128, 40, 255}, 0.05f, 0.5f, kCladding});
        for (int q = 0; q <= 4; ++q) b.box({x - 0.16, doorH_ * q / 4 + (q == 0 ? 0.1 : q == 4 ? -0.1 : 0), z + (s ? 1 : -1) * 0.25 * k}, {0.05, 0.1, leaf * 0.5}, kBeam);
    }
    b.box({x1_ - 1.3, doorH_ + 0.35, (doorA_ + doorB_) / 2}, {0.8, 0.4, (doorB_ - doorA_) / 2 + leaf}, kYellowSteel);
    for (double z : {doorA_, doorB_}) for (int k = 0; k < int(doorH_ / 1.2); ++k) b.box({x1_ - 0.45, 0.6 + k * 1.2, z}, {0.5, 0.3, 0.28}, k % 2 ? kLineYellow : kDark);
    east_ = b.upload();
    wall(b, {{x0_, 0, z1_}, {1, 0, 0}, {0, 0, -1}, x1_ - x0_, H_});
    south_ = b.upload();
    wall(b, {{x0_, 0, z0_}, {0, 0, 1}, {1, 0, 0}, z1_ - z0_, H_});
    west_ = b.upload();

    // Roof: sheets on trusses, and rows of lamps
    b.box({(x0_ + x1_) / 2, H_ + 0.2, (z0_ + z1_) / 2}, {(x1_ - x0_) / 2, 0.15, (z1_ - z0_) / 2}, kRoofing);
    const double span = z1_ - z0_, gap = std::max(7.0, top_ * 0.26), deep = 1.2 + top_ * 0.03;
    for (double x = x1_ - gap * 0.5; x > std::max(x0_, -top_ * 1.6); x -= gap) {
        for (double h : {0.0, deep}) b.box({x, H_ - 0.2 - h, (z0_ + z1_) / 2}, {0.12, 0.12, span / 2}, kBeam);
        const int n = int(span / (deep * 1.6));
        for (int i = 0; i < n; ++i) { const double z = z0_ + span * i / n, e = span / n; b.tube({x, H_ - 0.2 - deep, z}, {x, H_ - 0.2, z + e / 2}, 0.07, kBeam, 4); b.tube({x, H_ - 0.2, z + e / 2}, {x, H_ - 0.2 - deep, z + e}, 0.07, kBeam, 4); }
        for (double z = z0_ + gap * 0.5; z < z1_; z += gap) {
            b.box({x - gap * 0.5, H_ - deep - 0.35, z}, {0.28 + top_ * 0.004, 0.10, 1.3 + top_ * 0.012}, kDark);
            b.box({x - gap * 0.5, H_ - deep - 0.47, z}, {0.22 + top_ * 0.004, 0.02, 1.2 + top_ * 0.012}, kLampGlass);
        }
    }
    roof_ = b.upload();

    // ---- what stands around
    auto crate = [&](Vec3 at, Vec3 half, double yaw, const Paint& p) {
        b.box(at + Vec3{0, half.y + 0.12 + y, 0}, half, p, yaw);
        const Vec3 u{std::cos(yaw), 0, std::sin(yaw)}, w{-std::sin(yaw), 0, std::cos(yaw)};
        for (double k : {-0.9, 0.0, 0.9}) for (double s : {-1.0, 1.0}) b.box(at + u * (k * half.x) + w * (s * (half.z + 0.02)) + Vec3{0, half.y + 0.12 + y, 0}, {0.05, half.y, 0.02}, kDark, yaw);
        for (double k : {-0.7, 0.7}) b.box(at + u * (k * half.x) + Vec3{0, 0.06 + y, 0}, {0.09, 0.06, half.z}, kRubber, yaw);
    };
    // A tank waiting on its cradles along the north wall, with bare metal and open ribs
    const double R = std::min(2.6, 1.2 + top_ * 0.02), L = 5 + top_ * 0.12, bx = x1_ - 10 - top_ * 0.06 - L / 2, bz = z0_ + 5.4 + R + 3.2;
    b.place({bx, y + R + 0.7, bz}, axisAngle({0, 0, 1}, kPi / 2));
    b.revolve({{0, float(-L / 2 - R * 0.55)}, {float(R * 0.5), float(-L / 2 - R * 0.48)}, {float(R * 0.85), float(-L / 2 - R * 0.28)}, {float(R), float(-L / 2)}, {float(R), float(L / 2)}, {float(R * 0.85), float(L / 2 + R * 0.28)}, {float(R * 0.5), float(L / 2 + R * 0.48)}, {0, float(L / 2 + R * 0.55)}}, Paint{{214, 218, 222, 255}, 0.92f, 0.28f, kHull}, {}, 56, true);
    b.place();
    for (double s : {-0.32, 0.32}) { b.box({bx + s * L, y + 0.35, bz}, {0.35, 0.35, R * 0.85}, kOrange); for (double q : {-1.0, 1.0}) b.box({bx + s * L, y + 0.9, bz + q * R * 0.72}, {0.35, 0.5, 0.14}, kOrange); }
    // Shelves with boxes and small tanks
    for (int k = 0; k < 4; ++k) {
        const Vec3 at{x1_ - 14 - top_ * 0.2 - L - k * 3.4, y, z0_ + 1.9};
        for (double sx : {-1.5, 1.5}) for (double sz : {-0.5, 0.5}) b.box(at + Vec3{sx, 1.7, sz}, {0.05, 1.7, 0.05}, kBluePaint);
        for (int q = 0; q < 4; ++q) {
            b.box(at + Vec3{0, 0.25 + q * 0.95, 0}, {1.55, 0.04, 0.55}, kYellowSteel);
            for (int j = 0; j < 4; ++j) { const int pick = (k * 7 + q * 5 + j * 3) % 6; if (pick == 5) continue; b.box(at + Vec3{-1.1 + j * 0.74, 0.29 + q * 0.95 + 0.14 + 0.05 * pick, 0}, {0.28, 0.14 + 0.05 * pick, 0.36}, pick == 1 ? kBluePaint : pick == 2 ? kRedPaint : pick == 3 ? kWood : kCrate); }
        }
    }
    crate({x1_ - 6.5, 0, z0_ + 11}, {1.2, 0.8, 0.9}, 0.2, kCrate); crate({x1_ - 6.7, 1.75, z0_ + 11}, {0.8, 0.45, 0.6}, 0.4, kDark);
    crate({x1_ - 5.6, 0, z0_ + 14.2}, {0.9, 0.6, 0.8}, -0.2, kWood);
    const double q = r + 3.2;
    crate({-q * 0.55, 0, -q * 1.15}, {1.1, 0.6, 0.8}, 0.5, kWood);
    // Tool wagons, a work bench and a welding set near the stand
    for (const auto& [a, c] : {std::pair{1.15, 0}, std::pair{2.55, 1}}) {
        const Vec3 at = ring(a, q, y);
        b.box(at + Vec3{0, 0.55, 0}, {0.45, 0.42, 0.28}, c ? kBluePaint : kRedPaint, -a);
        for (int k = 0; k < 4; ++k) b.box(at + Vec3{0, 0.26 + k * 0.19, 0} - ring(a, 0.29, 0), {0.01, 0.012, 0.22}, kSteel, -a);
        b.box(at + Vec3{0, 0.99, 0}, {0.48, 0.02, 0.31}, kDark, -a);
    }
    const Vec3 bench = ring(0.55, q + 1.5, y);
    b.box(bench + Vec3{0, 0.9, 0}, {1.3, 0.05, 0.5}, kWood, 0.9);
    for (double sx : {-1.1, 1.1}) for (double sz : {-0.4, 0.4}) b.box(bench + axisAngle({0, 1, 0}, -0.9).rotate({sx, 0.45, sz}), {0.05, 0.45, 0.05}, kDark, 0.9);
    b.box(bench + Vec3{0.2, 1.05, 0.1}, {0.25, 0.1, 0.16}, kSteel, 0.5);
    // Lamps on wheels that light the rocket from below
    for (double a : {3.35, 0.2}) {
        const Vec3 at = ring(a, r + 5.5, y), in = -ring(a, 1, 0), side{-in.z, 0, in.x};
        for (int k = 0; k < 3; ++k) b.tube(at + Vec3{0, 0.7, 0}, at + ring(a + k * 2.1, 0.7, 0), 0.03, kDark, 6);
        b.tube(at + Vec3{0, 0.6, 0}, at + Vec3{0, 3.0, 0}, 0.035, kDark, 6);
        for (double s : {-0.3, 0.3}) { b.box(at + side * s + Vec3{0, 3.05, 0}, {0.10, 0.18, 0.24}, kDark, -a); b.box(at + side * s + in * 0.115 + Vec3{0, 3.05, 0}, {0.01, 0.14, 0.2}, kLampGlass, -a); }
    }
    // Hoses across the floor
    for (int k = 0; k < 3; ++k) {
        std::vector<Vec3> run;
        for (int i = 0; i <= 22; ++i) { const double t = i / 22.0; run.push_back({lerp(-wide_ - 1, -wide_ - 7 - k, t), y + 0.05, lerp(-1.5 - k * 0.5, z0_ + 2, t) + 1.2 * std::sin(t * 8 + k)}); }
        b.pipe(run, 0.045, k == 1 ? kOrange : kRubber, 6);
    }
    for (double z : {doorA_ + 0.6, doorB_ - 0.6}) for (int k = 0; k < 4; ++k) { const Vec3 at{x1_ - 5.0 - k * 2.2, y, z}; b.box(at + Vec3{0, 0.02, 0}, {0.19, 0.02, 0.19}, kRubber); b.tube(at, at + Vec3{0, 0.7, 0}, 0.13, Paint{{236, 96, 24, 255}, 0, 0.7f, kPlain}, 12, 0.02); }
    gear_ = b.upload();

    // The crane: a double girder across the hall. The cab and the drums ride on it
    const double gy = H_ - 5.2 + 0.95, w = 0.9 + top_ * 0.008;
    for (double s : {-w, w}) { b.box({s, gy, (z0_ + z1_) / 2}, {0.22, 0.55 + top_ * 0.004, span / 2 - 1}, kYellowSteel); for (int k = 0; k < int(span / 9); ++k) b.box({s, gy, z0_ + 5 + k * 9}, {0.235, 0.6, 0.06}, kDark); }
    b.box({0, gy + 0.9, 0}, {w + 0.4, 0.3, 1.2}, kDark);
    b.tube({-w * 0.8, gy + 1.5, 0}, {w * 0.8, gy + 1.5, 0}, 0.42, kSteel, 18);
    b.box({w + 0.9, gy - 1.6, 3.4}, {0.8, 0.95, 1.0}, kYellowSteel); b.box({w + 0.9, gy - 1.4, 3.4}, {0.82, 0.5, 0.8}, Paint{{16, 22, 30, 255}, 0, 0.08f, kGlass});
    bridge_ = b.upload();
    // The hook, its eye at the origin
    b.box({0, 0.75, 0}, {0.34, 0.42, 0.16}, kYellowSteel); b.box({0, 0.75, 0}, {0.345, 0.08, 0.165}, kDark);
    for (double s : {-0.2, 0.2}) b.tube({s, 0.95, -0.2}, {s, 0.95, 0.2}, 0.26, kDark, 18);
    std::vector<Vec3> bend;
    for (int i = 0; i <= 12; ++i) { const double a = kPi * 0.5 - i * 0.36; bend.push_back({0.19 * std::cos(a), 0.10 + 0.19 * std::sin(a), 0}); }
    b.tube({0, 0.35, 0}, bend[0], 0.055, kSteel, 10);
    b.pipe(bend, 0.055, kSteel, 10);
    hook_ = b.upload();

    // ---- people
    using Job = HomeScene::Job;
    auto facing = [](Vec3 from, Vec3 to) { return std::atan2(to.x - from.x, to.z - from.z) / kDeg; };
    auto put = [&](Job j, Vec3 at, Vec3 to, int look, double offset) { at.y = y; crew_.push_back({j, at, facing(at, to), look, {}, 1.35, offset}); };
    crew_.clear();
    const Vec3 mid{};
    put(Job::Tablet, ring(2.86, r + 1.7, 0), mid, 0, 0);
    put(Job::Point, ring(3.02, r + 2.1, 0), mid, 3, 1);
    put(Job::Lean, ring(1.18, q - 0.75, 0), ring(1.15, q, 0), 1, 0.5);
    put(Job::Talk, ring(0.72, r + 2.4, 0), ring(0.6, r + 3, 0), 2, 2);
    put(Job::Talk, ring(0.55, r + 2.9, 0), ring(0.72, r + 2.4, 0), 1, 0);
    put(Job::Tablet, {bx - L * 0.2, 0, bz + R + 1.1}, {bx, 0, bz}, 2, 3);
    put(Job::Weld, {bx + L * 0.28, 0, bz + R + 0.85}, {bx + L * 0.28, 0, bz}, 1, 0);
    put(Job::Lean, {x1_ - 15.6 - top_ * 0.2 - L, 0, z0_ + 3.1}, {x1_ - 15.6 - top_ * 0.2 - L, 0, z0_}, 0, 1.4);
    put(Job::Guide, {x1_ - 6, 0, doorA_ + 2.2}, {0, 0, 0}, 0, 0);
    auto walk = [&](std::vector<Vec3> path, int look, double speed, double offset) { for (Vec3& p : path) p.y = y; crew_.push_back({Job::Walk, {}, 0, look, std::move(path), speed, offset}); };
    walk({{x1_ - 6, 0, z0_ + 6}, {x1_ - 6, 0, doorB_ + 2}, {x1_ - 7, 0, doorB_ + 3}, {x1_ - 8, 0, z0_ + 7}}, 3, 1.3, 5);
    walk({{-q - 6, 0, z0_ + 6}, {x1_ - 9, 0, z0_ + 6}, {x1_ - 9, 0, z0_ + 7}, {-q - 6, 0, z0_ + 7.4}}, 2, 1.2, 20);
    walk({{q + 1, 0, q}, {q + 2, 0, -q * 0.4}, {q + 4, 0, -q * 0.4}, {q + 4, 0, q}}, 0, 1.35, 11);
}

void Hall::stand() {                    // a round table on legs that lets the engine bells hang free
    drop(stand_);
    MeshBuilder b;
    const double R = foot_, top = mount_ - kFloor, y = kFloor, rim = R + 0.55 + 0.12 * R, deep = 0.35 + 0.07 * R;
    b.place({0, y, 0});
    b.revolve({{float(R * 0.96), float(top - deep)}, {float(rim), float(top - deep)}, {float(rim), float(top - 0.05)}, {float(rim - 0.05), float(top)}, {float(R * 0.96), float(top)}, {float(R * 0.96), float(top - deep)}}, kOrange, {}, 72);
    const int legs = R > 4 ? 8 : 6;
    for (int i = 0; i < legs; ++i) {
        const double a = (i + 0.5) * 2 * kPi / legs, c = a + 2 * kPi / legs, foot = rim + 0.5 + 0.08 * R, w = 0.12 + 0.035 * R;
        b.tube(ring(a, foot, 0.1), ring(a, rim - w, top - deep), w, kOrange, 10);
        b.tube(ring(a, foot, top * 0.16), ring(c, foot, top * 0.16), w * 0.45, kOrange, 6);
        b.tube(ring(a, foot, top * 0.16), ring(c, rim - w, top - deep - 0.1), w * 0.35, kOrange, 6);
        b.box(ring(a, foot, 0.05), {0.3 + 0.05 * R, 0.05, 0.3 + 0.05 * R}, kDark, -a);
        b.box(ring(a, R + 0.16, top + 0.12), {0.12, 0.13, 0.1 + 0.03 * R}, kDark, -a);
    }
    if (R > body_) for (int i = 0; i < 4; ++i) { const double a = (i + 0.5) * kPi / 2; b.box(ring(a, (R + body_) / 2 + 0.2, top - 0.16), {(R - body_) / 2 + 0.3, 0.16, 0.14 + 0.02 * R}, kOrange, -a); }
    b.place();
    stand_ = b.upload();
}

void Hall::tower() {                    // north of the rocket: floors every 5.2 m that reach round it
    drop(tower_);
    climbers_.clear();
    MeshBuilder b;
    const double w = 4.4, step = 5.2, y = kFloor, H = tall_ * step + 1.2, gap = wide_ + 1.1;
    towerAt_ = -(gap + 1.6 + w / 2);
    const Vec3 at{0, y, towerAt_};
    b.truss(at, H, w, int(tall_) * 2, 0.10 + H * 0.0008, kYellowSteel);
    for (int k = 1; k <= int(tall_); ++k) {
        const double h = y + k * step, front = towerAt_ + w / 2;
        b.box({0, h, towerAt_}, {w / 2 + 0.9, 0.05, w / 2 + 0.5}, kGrate);
        railing(b, {0, h + 0.05, towerAt_ - 0.1}, w / 2 + 0.85, w / 2 + 0.4);
        // The floor in front has a round cut for the rocket
        const int n = 16;
        for (int i = 0; i < n; ++i) {
            const double x = -w / 2 - 0.9 + (w + 1.8) * (i + 0.5) / n, half = (w + 1.8) / n / 2, end = std::abs(x) < gap ? -std::sqrt(gap * gap - x * x) : -0.4;
            const double stop = std::min(end, front + 2.6 + wide_ * 0.4);
            if (stop > front) b.box({x, h, (front + stop) / 2}, {half, 0.05, (stop - front) / 2}, kGrate);
        }
        for (double s : {-1.0, 1.0}) b.tube({s * (w / 2 + 0.85), h, front}, {s * (w / 2 + 0.85), h - 1.6, front - 1.2}, 0.05, kYellowSteel, 5);
        // Stairs, one flight each side
        const double s = k % 2 ? 1 : -1;
        for (int i = 0; i < 16; ++i) { const double t = (i + 0.5) / 16; b.box({s * (w / 2 + 1.5), h - step + step * t, towerAt_ - (w / 2) + w * t}, {0.45, 0.025, 0.16}, kGrate); }
        for (double o : {1.05, 1.95}) { b.tube({s * (w / 2 + o), h - step, towerAt_ - w / 2}, {s * (w / 2 + o), h, towerAt_ + w / 2}, 0.05, kYellowSteel, 5); b.tube({s * (w / 2 + o), h - step + 1, towerAt_ - w / 2}, {s * (w / 2 + o), h + 1, towerAt_ + w / 2}, 0.025, kYellowSteel, 5); }
        b.box({s * -1.2, h - 0.12, front + 0.4}, {0.6, 0.05, 0.08}, kLampGlass);
        using Job = HomeScene::Job;
        const double stood = h + 0.05;
        if (k % 2 == 1 && climbers_.size() < 9) climbers_.push_back({k % 4 == 1 ? Job::Lean : Job::Tablet, {k % 4 == 1 ? 1.6 : -1.7, stood, front + 0.7}, k % 4 == 1 ? -14.0 : 20.0, k % 4, {}, 1, k * 1.3});
        if (k % 3 == 2 && climbers_.size() < 9) climbers_.push_back({Job::Point, {1.9, stood, front - 0.4}, -15, (k + 1) % 4, {}, 1, k * 0.7});
    }
    b.box({0, y + H + 0.1, towerAt_}, {0.3, 0.1, 0.3}, Paint{{255, 60, 40, 255}, 0, 0.5f, kLamp});
    tower_ = b.upload();
}

void Hall::build(const HomeScene& people, const Vec3& hook, bool carrying, Frame& f) const {
    const Vec3 eye = f.view.pos - kAt;
    f.hall.on = true; f.hall.at = kAt; f.hall.height = H_;
    f.hall.x0 = x0_; f.hall.x1 = x1_; f.hall.z0 = z0_; f.hall.z1 = z1_;
    f.hall.doorA = doorA_; f.hall.doorB = doorB_; f.hall.doorH = doorH_;
    f.hall.lampGap = std::max(7.0, top_ * 0.26);
    DrawItem d;
    d.pos = kAt;
    d.lamp = 1;
    auto put = [&](const Mesh& m, bool shades) { d.mesh = &m; d.castsShadow = shades; f.items.push_back(d); };
    put(floor_, false);
    if (eye.z > z0_ + 1) put(north_, false);
    if (eye.x < x1_ - 1) put(east_, false);
    if (eye.z < z1_ - 1) put(south_, false);
    if (eye.x > x0_ + 1) put(west_, false);
    if (eye.y < H_ - 1) { put(roof_, false); d.pos = kAt + Vec3{hook.x, 0, 0}; put(bridge_, false); d.pos = kAt; }
    put(gear_, true);
    if (eye.z > towerAt_ - 4) put(tower_, true);
    put(stand_, true);
    // Hook and cable. The mast of a tube one metre long is stretched to the crane
    d.pos = kAt + hook;
    put(hook_, true);
    static const Mesh cable = [] { MeshBuilder b; for (double s : {-0.18, 0.18}) for (double z : {-0.07, 0.07}) b.tube({s, 0, z}, {s, 1, z}, 0.022, kDark, 6); return b.upload(); }();
    d.pos = kAt + hook + Vec3{0, 1.1, 0};
    d.scale = {1, std::max(0.1, H_ - 4.2 - hook.y - 1.1), 1};
    put(cable, false);
    d.scale = {1, 1, 1};
    (void)carrying;

    people.people(crew_, clock_, kAt, f);
    if (eye.z > towerAt_ - 4) people.people(climbers_, clock_, kAt, f);
    const double t = std::fmod(clock_ + 3, 30.0), s = t < 12 ? smoothstep(0, 12, t) : t < 15 ? 1 : t < 27 ? 1 - smoothstep(15, 27, t) : 0;
    people.forklift(kAt + lerp(Vec3{x1_ - 6, kFloor, doorB_ - 4}, Vec3{x1_ - 6, kFloor, z0_ + 9 + top_ * 0.1}, s), kPi / 2, f);
}

}  // namespace salvus
