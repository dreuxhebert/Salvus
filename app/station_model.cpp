// The space station, built in code like everything else. Where its big parts are has to match
// station::parts() in the core, which is what a ship can bump into.
#include "models.hpp"
#include "salvus/station.hpp"

namespace salvus {
namespace {
const Paint kCloth{{214, 212, 204, 255}, 0.0f, 0.62f, kQuilt};          // the quilt that stops small grains
const Paint kBare{{168, 170, 174, 255}, 0.75f, 0.38f, kPlain};
const Paint kDark{{46, 48, 52, 255}, 0.4f, 0.5f, kPlain};
const Paint kBlackMatt{{16, 16, 17, 255}, 0.0f, 0.8f, kPlain};
const Paint kWhitePlain{{226, 226, 224, 255}, 0.0f, 0.5f, kPlain};
const Paint kRail{{206, 172, 70, 255}, 0.2f, 0.5f, kPlain};
const Paint kGold{{196, 140, 56, 255}, 0.75f, 0.35f, kFoil};
const Paint kCells{{26, 30, 58, 255}, 0.15f, 0.22f, kSolar};
const Paint kBack{{176, 120, 62, 255}, 0.0f, 0.55f, kSolar};
const Paint kRadiator{{232, 234, 236, 255}, 0.0f, 0.35f, kPlain};
const Paint kPane{{255, 214, 150, 255}, 0.0f, 0.08f, kWindow};
const Paint kLight{{255, 240, 214, 255}, 0.0f, 0.5f, kLamp};
const Paint kRed{{255, 40, 24, 255}, 0.0f, 0.5f, kLamp}, kGreen{{40, 255, 90, 255}, 0.0f, 0.5f, kLamp};

Vec3 ring(double angle, double r, double y) { return {r * std::cos(angle), y, r * std::sin(angle)}; }
// Build along +Y, and have it stand on `at` pointing `way`
void stand(MeshBuilder& b, const Vec3& at, const Vec3& way) { b.place(at, lookAlong(way, anyPerpendicular(way))); }

// A pressurised module `len` long, with end cones, handrails and a belt of equipment
void module(MeshBuilder& b, const Vec3& from, const Vec3& way, double len, float r, int seed) {
    stand(b, from, way);
    const float l = float(len), cone = 0.55f, neck = 1.25f;
    b.revolve({{0, 0}, {neck, 0}}, kBare, {}, 40);
    b.revolve({{neck, 0}, {neck, 0.18f}, {r - 0.10f, cone}}, kBare, {}, 56);
    b.revolve({{r - 0.10f, cone}, {r, cone + 0.04f}, {r, l - cone - 0.04f}, {r - 0.10f, l - cone}}, kCloth, {}, 72);
    b.revolve({{r - 0.10f, l - cone}, {neck, l - 0.18f}, {neck, l}, {0, l}}, kBare, {}, 56);
    for (float y : {cone + 0.25f, l * 0.5f, l - cone - 0.25f}) b.revolve({{r, y - 0.06f}, {r + 0.05f, y - 0.05f}, {r + 0.05f, y + 0.05f}, {r, y + 0.06f}}, kBare, {}, 56);
    Rng g{uint64_t(seed)};
    // Handrails along the whole length, for whoever works outside
    for (int k = 0; k < 4; ++k) {
        const double a = kPi / 4 + k * kPi / 2 + 0.12;
        for (double y = 1.0; y + 1.3 < len - 0.8; y += 1.6) {
            b.tube(ring(a, r + 0.13, y), ring(a, r + 0.13, y + 1.25), 0.022, kRail, 6);
            for (double e : {0.06, 1.19}) b.tube(ring(a, r - 0.02, y + e), ring(a, r + 0.13, y + e), 0.018, kRail, 5);
        }
    }
    // Boxes, cable runs and fixtures
    for (int k = 0; k < int(len * 1.6); ++k) {
        const double a = g.range(0, 2 * kPi), y = g.range(1.0, len - 1.0);
        b.box(ring(a, r + 0.06, y), {g.range(0.05, 0.12), g.range(0.10, 0.34), g.range(0.08, 0.30)}, g.chance(0.3) ? kGold : g.chance(0.5) ? kWhitePlain : kBare, a);
    }
    for (int k = 0; k < 3; ++k) { const double a = g.range(0, 2 * kPi); b.tube(ring(a, r + 0.03, 0.7), ring(a, r + 0.03, len - 0.7), 0.035, kDark, 6); }
    b.place();
}

// The collar between two modules
void collar(MeshBuilder& b, const Vec3& at, const Vec3& way, double len) {
    stand(b, at, way);
    b.revolve({{1.30f, 0}, {1.30f, float(len)}}, kDark, {}, 40);
    for (int k = 0; k < 16; ++k) b.box(ring(k * kPi / 8, 1.34, len / 2), {0.05, len * 0.42, 0.08}, kBare, k * kPi / 8);
    b.place();
}

void porthole(MeshBuilder& b, const Vec3& at, const Vec3& out, double r) {
    stand(b, at, out);
    b.revolve({{0, 0.05f}, {float(r), 0.05f}}, kPane, {}, 24);
    b.revolve({{float(r), 0.05f}, {float(r) * 1.05f, 0.10f}, {float(r) * 1.35f, 0.08f}, {float(r) * 1.4f, 0}}, kBare, {}, 24);
    b.place();
}

// What a pilot looks at for the last twenty metres: tunnel, soft ring, three petals leaning in, and the cross
void port(MeshBuilder& b) {
    const double x = station::kPort.x;
    stand(b, {23.4, 0, 0}, {1, 0, 0});
    const float end = float(x - 23.4);
    b.revolve({{1.75f, 0}, {1.72f, 0.5f}, {1.02f, 1.75f}, {0.98f, end - 0.12f}}, kBlackMatt, {}, 64);
    b.revolve({{0.98f, end - 0.12f}, {0.96f, end}, {0.64f, end}, {0.62f, end - 0.45f}}, kBare, {}, 64);
    // Twelve hooks round the ring
    for (int k = 0; k < 12; ++k) b.box(ring(k * kPi / 6 + 0.26, 0.80, end + 0.005), {0.07, 0.015, 0.035}, kDark, k * kPi / 6 + 0.26);
    for (int k = 0; k < 3; ++k) {
        const double a = k * 2 * kPi / 3 + kPi / 6;
        const Vec3 l = ring(a - 0.34, 0.66, end), r = ring(a + 0.34, 0.66, end), t0 = ring(a - 0.16, 0.50, end + 0.24), t1 = ring(a + 0.16, 0.50, end + 0.24);
        b.quad(l, t0, t1, r, kBare);
        b.quad(r * 0.97 + Vec3{0, end * 0.03, 0}, t1 * 0.97 + Vec3{0, end * 0.03, 0}, t0 * 0.97 + Vec3{0, end * 0.03, 0}, l * 0.97 + Vec3{0, end * 0.03, 0}, kBare);
    }
    // Lights that show the way in, and two white floods
    for (double a : {0.0, kPi}) b.sphere(ring(a + 0.4, 1.12, end - 0.5), 0.05, kLight, 8);
    b.place();
    // Navigation lights: red on the left, green on the right as a pilot on board sees them
    b.sphere({22.4, 0, -2.28}, 0.07, kRed, 8);
    b.sphere({22.4, 0, 2.28}, 0.07, kGreen, 8);
}

// Four white panels on a boom, folded out like an accordion
void radiator(MeshBuilder& b, const Vec3& at, const Vec3& way, const Vec3& across, int panels) {
    const Vec3 up = normalize(cross(way, across));
    for (int k = 0; k < panels; ++k) {
        const Vec3 mid = at + way * (1.4 + k * 2.75) + up * (k % 2 ? 0.05 : -0.05);
        for (double side : {1.0, -1.0}) {
            const Vec3 u = up * (0.03 * side), l = way * 1.32, w = across * 1.6;
            b.quad(mid + u - l - w, mid + u + l - w, mid + u + l + w, mid + u - l + w, kRadiator);
        }
        for (double e : {-1.6, 0.0, 1.6}) b.tube(mid - way * 1.34 + across * e, mid + way * 1.34 + across * e, 0.045, kBare, 6);
    }
    b.tube(at, at + way * 1.0, 0.12, kBare, 8);
}

// One wing: a mast with a blanket of cells on each side, `len` long
void wing(MeshBuilder& b, const Vec3& root, const Vec3& way, double len) {
    const Vec3 across{0, 0, 1}, face{0, 1, 0};           // the side with the cells is up
    b.tube(root - way * 1.2, root + way * 1.2, 0.42, kBare, 14);
    // Lattice mast
    for (double s : {-0.28, 0.28}) for (double u : {-0.28, 0.28}) b.tube(root + across * s + face * u, root + way * len + across * s + face * u, 0.035, kBare, 5);
    for (double y = 1; y < len - 0.6; y += 1.1) {
        b.tube(root + way * y + across * 0.28 + face * 0.28, root + way * (y + 1.1) - across * 0.28 + face * 0.28, 0.022, kBare, 4);
        b.tube(root + way * y - across * 0.28 - face * 0.28, root + way * (y + 1.1) + across * 0.28 - face * 0.28, 0.022, kBare, 4);
    }
    for (double side : {1.0, -1.0}) {
        const Vec3 in = across * (0.55 * side), out = across * (5.15 * side);
        for (double y : {1.0, len}) b.tube(root + way * y + in * 0.5, root + way * y + out, 0.11, kBare, 8);
        const Vec3 q[4] = {root + way * 1.1 + in, root + way * 1.1 + out, root + way * (len - 0.1) + out, root + way * (len - 0.1) + in};
        const double uv[4][2] = {{0, 0}, {4.6, 0}, {4.6, len}, {0, len}};
        for (double f : {1.0, -1.0}) for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k] + face * (0.012 * f), face * f, uv[k][0], uv[k][1], f > 0 ? kCells : kBack);
    }
}

// A lattice girder along Z
void girder(MeshBuilder& b, double z0, double z1, double w) {
    const Vec3 mid{-14, 10.5, 0};
    const int bays = int(std::lround((z1 - z0) / 2.2));
    b.place(mid + Vec3{0, 0, z0}, lookAlong({0, 0, 1}, {1, 0, 0}));
    b.truss({}, z1 - z0, w, bays, 0.07, kBare);
    b.place();
}
}  // namespace

void Models::loadStation() {
    MeshBuilder b;
    // The row of modules from tail to port
    module(b, {-30, 0, 0}, {1, 0, 0}, 10.6, 2.1f, 3);
    collar(b, {-19.4, 0, 0}, {1, 0, 0}, 0.8);
    module(b, {-18.6, 0, 0}, {1, 0, 0}, 8.4, 2.2f, 4);
    collar(b, {-10.2, 0, 0}, {1, 0, 0}, 0.8);
    module(b, {-9.4, 0, 0}, {1, 0, 0}, 7.0, 2.2f, 5);
    collar(b, {-2.4, 0, 0}, {1, 0, 0}, 0.8);
    module(b, {-1.6, 0, 0}, {1, 0, 0}, 15.6, 2.2f, 6);
    collar(b, {14.0, 0, 0}, {1, 0, 0}, 0.8);
    module(b, {14.8, 0, 0}, {1, 0, 0}, 8.8, 2.2f, 7);
    // Laboratories left and right of the second node, and the way up to the truss
    for (double s : {1.0, -1.0}) {
        collar(b, {-6, 0, 2.0 * s}, {0, 0, s}, 0.7);
        module(b, {-6, 0, 2.7 * s}, {0, 0, s}, 9.3, 2.1f, s > 0 ? 8 : 9);
        porthole(b, {-6 + 2.08, 0.3, 8.0 * s}, {1, 0, 0}, 0.25);
        porthole(b, {-6 + 2.08, 0.3, 5.2 * s}, {1, 0, 0}, 0.25);
    }
    module(b, {-14, 2.0, 0}, {0, 1, 0}, 6.4, 1.9f, 10);
    for (double x : {-15.0, -13.0}) for (double z : {-1.0, 1.0}) b.tube({x, 8.0, z}, {x, 9.4, z}, 0.1, kBare, 8);
    // A dome of windows on the underside, facing the planet
    stand(b, {-6, -2.05, 0}, {0, -1, 0});
    b.revolve({{1.45f, 0}, {1.45f, 0.7f}, {0.85f, 1.35f}, {0, 1.35f}}, kBare, {}, 6);
    b.revolve({{0.62f, 1.37f}, {0, 1.37f}}, kPane, {}, 24);
    for (int k = 0; k < 6; ++k) {
        const double a = k * kPi / 3 + kPi / 6;
        const Vec3 out = normalize(ring(a, 0.65, 0) + Vec3{0, 0.52, 0}), side = ring(a + kPi / 2, 1, 0), up = normalize(cross(side, out));
        const Vec3 c = ring(a, 1.02, 1.02) + out * 0.03;
        b.quad(c - side * 0.42 - up * 0.26, c - side * 0.42 + up * 0.26, c + side * 0.42 + up * 0.26, c + side * 0.42 - up * 0.26, kPane);
    }
    b.place();
    for (double x : {4.0, 8.5}) for (double s : {1.0, -1.0}) porthole(b, {x, 0.5, 2.14 * s}, {0, 0.22, s}, 0.22);
    porthole(b, {19.0, 0.4, 2.16}, {0, 0.18, 1}, 0.22);
    porthole(b, {19.0, 0.4, -2.16}, {0, 0.18, -1}, 0.22);
    port(b);

    // The truss, white boxes on it, and the radiators behind it
    girder(b, -20, 20, 3.0);
    girder(b, -44, -21.2, 2.4);
    girder(b, 21.2, 44, 2.4);
    for (double s : {1.0, -1.0}) {
        stand(b, {-14, 10.5, 20.0 * s}, {0, 0, s});
        b.revolve({{0, 0}, {1.75f, 0}, {1.75f, 0.9f}, {1.3f, 1.2f}, {0, 1.2f}}, kBare, {}, 48);       // the joint that follows the sun
        b.place();
    }
    Rng g(77);
    for (int k = 0; k < 26; ++k) {
        const double z = g.range(-18, 18), s = g.chance(0.5) ? 1 : -1;
        b.box({-14 + 1.6 * s, 10.5 + g.range(-0.9, 0.9), z}, {0.25, g.range(0.3, 0.7), g.range(0.3, 0.9)}, g.chance(0.35) ? kGold : kWhitePlain);
    }
    for (double z : {-9.0, 0.0, 9.0}) for (double d : {-1.75, 1.75}) radiator(b, {-15.6, 10.2, z + d * 0.98}, normalize(Vec3{-1, -0.35, 0}), {0, 0, 1}, 5);
    // The crane, parked along the truss
    b.pipe({{-11.8, 9.6, 5}, {-10.6, 11.4, 5}, {-9.8, 13.4, 11}, {-10.4, 10.9, 17}, {-10.6, 9.8, 17.3}}, 0.19, kWhitePlain, 12);
    for (const Vec3& j : {Vec3{-10.6, 11.4, 5}, Vec3{-9.8, 13.4, 11}, Vec3{-10.4, 10.9, 17}}) b.sphere(j, 0.32, kBare, 10);
    // Dishes and aerials
    for (double z : {-3.2, 3.2}) {
        b.tube({-14, 12.0, z}, {-14, 14.6, z}, 0.07, kBare, 6);
        stand(b, {-14, 14.6, z}, normalize(Vec3{0.3, 1, z * 0.05}));
        b.revolve({{0, 0}, {0.5f, 0.09f}, {0.9f, 0.32f}, {0.86f, 0.33f}, {0.45f, 0.12f}, {0, 0.05f}}, kWhitePlain, {}, 32, true);
        b.tube({0, 0, 0}, {0, 0.55, 0}, 0.02, kDark, 5);
        b.place();
    }
    b.sign({7.2, 0.0, 2.26}, {1, 0, 0}, {0, 1, 0}, 0.8, kLogo);
    b.sign({7.2, 0.0, -2.26}, {-1, 0, 0}, {0, 1, 0}, 0.8, kLogo);
    station = b.upload();

    // The wings turn round the truss, so their own middle is on it
    for (double z : {-41.0, -27.0, 27.0, 41.0}) for (double s : {1.0, -1.0}) wing(b, {1.2 * s, 0, z}, {s, 0, 0}, 33);
    stationWings = b.upload();

    // The hatch at the end of the tunnel, with the cross that has to stand still in the middle of the picture
    stand(b, {station::kPort.x - 0.45, 0, 0}, {1, 0, 0});
    b.revolve({{0, 0}, {0.62f, 0}}, kWhitePlain, {}, 40);
    b.revolve({{0, 0.012f}, {0.30f, 0.012f}}, kBlackMatt, {}, 40);
    for (const Vec3& half : {Vec3{0.23, 0.004, 0.022}, Vec3{0.022, 0.004, 0.23}}) b.box({0, 0.018, 0}, half, kWhitePlain);
    // The small cross stands on a stalk: seen from the side it leaves the middle of the big one
    b.tube({0, 0, 0}, {0, 0.30, 0}, 0.010, kDark, 8);
    for (const Vec3& half : {Vec3{0.11, 0.004, 0.013}, Vec3{0.013, 0.004, 0.11}}) b.box({0, 0.305, 0}, half, kRed);
    b.place();
    stationHatch = b.upload();

    // On the ship: the cap over its own ring, and the ring
    std::vector<Vector2> dome, inner;
    for (int i = 0; i <= 14; ++i) {
        const float t = std::sin(float(i) / 14 * float(kPi) / 2), r = std::cbrt(std::max(0.0f, 1 - t * t * t));    // blunt enough for what is under it
        dome.push_back({1.16f * r, 0.95f * t});
        inner.push_back({1.12f * r, 0.91f * t});
    }
    const Paint white{{222, 222, 222, 255}, 0.0f, 0.34f, kHull};
    const Vec3 hinge{0, 0, 1.20};           // seen from the hinge, on the side of the pilot's head
    b.revolve(dome, white, hinge, 64, true);
    b.revolve(inner, kDark, hinge, 40, true);
    b.revolve({{1.16f, 0}, {1.12f, 0}}, kBare, hinge, 64);
    b.tube(hinge + Vec3{0, 0.85, 0}, hinge + Vec3{0, 1.01, 0}, 0.34, kDark, 24, 0.28);
    b.box({0, 0, 0}, {0.35, 0.07, 0.07}, kBare);
    noseCap = b.upload();
    // The end of the tunnel at y = 0, ring and petals above it
    b.revolve({{0.80f, -0.02f}, {0.80f, 0.06f}, {0.64f, 0.06f}, {0.64f, -0.02f}}, kBare, {}, 48);
    for (int k = 0; k < 3; ++k) {
        const double a = k * 2 * kPi / 3 - kPi / 6;
        const Vec3 l = ring(a - 0.34, 0.66, 0.05), r = ring(a + 0.34, 0.66, 0.05), t0 = ring(a - 0.16, 0.52, 0.25), t1 = ring(a + 0.16, 0.52, 0.25);
        b.quad(l, t0, t1, r, kBare);
        b.quad(r * 0.98, t1 * 0.98, t0 * 0.98, l * 0.98, kBare);
    }
    for (int k = 0; k < 6; ++k) b.tube(ring(k * kPi / 3, 0.60, -0.75), ring(k * kPi / 3 + 0.5 * (k % 2 ? 1 : -1), 0.70, 0), 0.022, kBare, 6);
    dockRing = b.upload();
}

}  // namespace salvus
