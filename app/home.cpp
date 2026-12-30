#include "home.hpp"

namespace salvus {
namespace {
const Paint kWhiteSuit{{206, 207, 208, 255}, 0, 0.85f, kPlain}, kBlackSuit{{34, 36, 40, 255}, 0, 0.85f, kPlain};
const Paint kVest{{196, 226, 40, 255}, 0, 0.8f, kPlain}, kStripe{{226, 228, 230, 255}, 0.1f, 0.35f, kPlain};
const Paint kBoot{{22, 21, 20, 255}, 0, 0.8f, kPlain}, kGlove{{44, 44, 46, 255}, 0, 0.9f, kPlain};
const Paint kHelmet{{232, 232, 232, 255}, 0, 0.25f, kPlain}, kBlackHelmet{{26, 26, 28, 255}, 0, 0.25f, kPlain};
const Paint kMetal{{150, 152, 156, 255}, 0.9f, 0.35f, kPlain}, kDark{{44, 46, 50, 255}, 0.3f, 0.5f, kPlain}, kRubber{{18, 18, 20, 255}, 0, 0.9f, kPlain};
const Paint kCrate{{214, 215, 216, 255}, 0.05f, 0.5f, kPlain}, kScreen{{150, 200, 255, 255}, 0, 0.2f, kWindow}, kLampOn{{255, 214, 160, 255}, 0, 0.5f, kLamp};
const Paint kCone{{236, 96, 24, 255}, 0, 0.7f, kPlain}, kYellow{{232, 178, 24, 255}, 0.05f, 0.45f, kPlain};

constexpr double kHip = 0.92, kThigh = 0.44, kShin = 0.44, kShoulder = 1.43, kUpperArm = 0.29;

struct Slab { double y, wide, deep; };     // half sizes of an oval cross-section
void loft(MeshBuilder& b, const std::vector<Slab>& s, const Paint& p, Vec3 at = {}, double grow = 0) {
    constexpr int kSides = 16;
    auto point = [&](const Slab& k, int j) { const double a = 2 * kPi * j / kSides; return at + Vec3{(k.wide + grow) * std::cos(a), k.y, (k.deep + grow) * std::sin(a)}; };
    for (size_t i = 0; i + 1 < s.size(); ++i) for (int j = 0; j < kSides; ++j) {
        auto normal = [&](size_t k, int q) {
            const size_t lo = k > 0 ? k - 1 : 0, hi = std::min(k + 1, s.size() - 1);
            const double a = 2 * kPi * q / kSides, dy = std::max(1e-6, s[hi].y - s[lo].y), dw = (s[hi].wide - s[lo].wide) / dy;
            return normalize(Vec3{std::cos(a) / std::max(0.02, s[k].wide), 0, std::sin(a) / std::max(0.02, s[k].deep)}) - Vec3{0, clamp(dw, -3, 3), 0};
        };
        const Vec3 q[4] = {point(s[i], j), point(s[i + 1], j), point(s[i + 1], j + 1), point(s[i], j + 1)};
        const Vec3 n[4] = {normal(i, j), normal(i + 1, j), normal(i + 1, j + 1), normal(i, j + 1)};
        for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k], normalize(n[k]), q[k].x, q[k].y, p);
    }
}
// Part of a limb hanging from the origin
void limb(MeshBuilder& b, double len, double top, double bottom, const Paint& p) {
    b.tube({0, 0, 0}, {0, -len, 0}, top, p, 12, bottom);
    b.sphere({}, top, p, 8);
    b.sphere({0, -len, 0}, bottom, p, 8);
}

Mesh bodyMesh(const Paint& suit, const Paint& helmet, Color skin, bool vest) {
    MeshBuilder b;
    const std::vector<Slab> torso{{0.84, 0.13, 0.10}, {0.90, 0.17, 0.115}, {1.02, 0.155, 0.105}, {1.16, 0.165, 0.11}, {1.32, 0.195, 0.12}, {1.42, 0.185, 0.105}, {1.48, 0.11, 0.08}, {1.52, 0.06, 0.06}};
    loft(b, torso, suit);
    if (vest) {
        loft(b, {{1.00, 0.158, 0.108}, {1.16, 0.165, 0.11}, {1.32, 0.195, 0.12}, {1.42, 0.185, 0.105}, {1.475, 0.12, 0.085}}, kVest, {}, 0.016);
        for (double y : {1.08, 1.22}) loft(b, {{y, 0.163 + (y - 1.08) * 0.08, 0.11}, {y + 0.045, 0.166 + (y - 1.08) * 0.08, 0.111}}, kStripe, {}, 0.021);
    }
    b.box({0, 0.93, 0}, {0.176, 0.022, 0.121}, kBoot);                                     // belt
    b.box({0.15, 0.90, 0.09}, {0.035, 0.07, 0.03}, kBoot);                                  // radio
    const Paint face{skin, 0, 0.6f, kPlain};
    b.tube({0, 1.49, 0}, {0, 1.58, 0.01}, 0.052, face, 12);
    loft(b, {{1.54, 0.035, 0.05}, {1.565, 0.058, 0.082}, {1.62, 0.074, 0.098}, {1.68, 0.080, 0.104}, {1.74, 0.074, 0.098}}, face, {0, 0, 0.012});
    b.box({0, 1.672, 0.108}, {0.066, 0.018, 0.012}, kBoot);                                 // safety glasses
    b.box({0, 1.635, 0.118}, {0.012, 0.020, 0.012}, face);
    loft(b, {{1.685, 0.108, 0.130}, {1.73, 0.107, 0.129}, {1.78, 0.088, 0.108}, {1.812, 0.052, 0.066}, {1.822, 0.004, 0.005}}, helmet);
    b.box({0, 1.692, 0.135}, {0.085, 0.008, 0.045}, helmet);                                // peak
    return b.upload();
}

Mesh gearMesh() {
    MeshBuilder b;
    Rng rng(12);
    auto cone = [&](double x, double z) {
        b.box({x, 0.02, z}, {0.19, 0.02, 0.19}, kRubber);
        b.tube({x, 0.04, z}, {x, 0.36, z}, 0.13, kCone, 14, 0.075);
        b.tube({x, 0.36, z}, {x, 0.50, z}, 0.075, kStripe, 14, 0.05);
        b.tube({x, 0.50, z}, {x, 0.70, z}, 0.05, kCone, 14, 0.02);
    };
    auto crate = [&](Vec3 at, Vec3 half, double yaw, bool black) {
        const Paint& p = black ? kDark : kCrate;
        b.box(at + Vec3{0, half.y + 0.1, 0}, half, p, yaw);
        const Vec3 r{std::cos(yaw), 0, std::sin(yaw)}, f{-std::sin(yaw), 0, std::cos(yaw)};
        for (double x : {-0.85, 0.0, 0.85}) for (double s : {-1.0, 1.0}) b.box(at + r * (x * half.x) + f * (s * (half.z + 0.02)) + Vec3{0, half.y + 0.1, 0}, {0.05, half.y, 0.02}, black ? kMetal : kDark, yaw);
        for (double x : {-0.7, 0.7}) b.box(at + r * (x * half.x) + Vec3{0, 0.05, 0}, {0.09, 0.05, half.z}, kRubber, yaw);
        if (!black) b.sign(at + r * (half.x * 0.42) + f * (half.z + 0.045) + Vec3{0, half.y + 0.1, 0}, r, {0, 1, 0}, half.y * 1.2, kMark);
    };
    // Portable flood lamp on a trailer
    auto lampCart = [&](Vec3 at, double yaw) {
        const Vec3 r{std::cos(yaw), 0, std::sin(yaw)}, f{-std::sin(yaw), 0, std::cos(yaw)};
        b.box(at + Vec3{0, 0.85, 0}, {1.05, 0.45, 0.62}, kYellow, yaw);
        b.box(at + Vec3{0, 0.36, 0}, {1.25, 0.06, 0.66}, kDark, yaw);
        for (double s : {-1.0, 1.0}) b.tube(at + f * (s * 0.62) + Vec3{0, 0.32, 0}, at + f * (s * 0.82) + Vec3{0, 0.32, 0}, 0.32, kRubber, 16);
        b.tube(at + r * -0.8 + Vec3{0, 1.2, 0}, at + r * -0.8 + Vec3{0, 6.2, 0}, 0.06, kMetal, 8);
        b.box(at + r * -0.8 + Vec3{0, 6.2, 0}, {0.9, 0.04, 0.04}, kMetal, yaw);
        for (double x : {-0.65, -0.2, 0.25, 0.7}) {
            b.box(at + r * (x - 0.8) + Vec3{0, 6.42, 0}, {0.19, 0.17, 0.09}, kDark, yaw);
            b.box(at + r * (x - 0.8) + f * 0.10 + Vec3{0, 6.42, 0}, {0.15, 0.13, 0.01}, kLampOn, yaw);
        }
    };
    crate({26.8, 0, 79}, {1.3, 0.75, 0.8}, 0.25, false);
    crate({27.1, 1.6, 79}, {0.9, 0.42, 0.6}, 0.45, true);
    crate({29.9, 0, 77.5}, {1.0, 0.62, 0.75}, -0.2, true);
    crate({-9, 0, 47}, {1.5, 0.9, 0.9}, 0.15, false);
    crate({-5.4, 0, 45.6}, {1.2, 0.7, 0.8}, -0.3, false);
    crate({14.5, 0, 34}, {1.6, 0.9, 1.0}, 0.1, true);
    crate({24, 0, 27}, {1.6, 1.0, 1.0}, -0.15, false);
    lampCart({21.5, 0, 52}, 2.6);
    lampCart({-14, 0, 38}, 0.5);
    for (int i = 0; i < 7; ++i) cone(1.5 + i * 2.6, 58.5 - i * 0.35);
    for (int i = 0; i < 5; ++i) cone(20 + i * 2.2, 37 + i * 0.5);
    // Welding job: a length of pipe on trestles
    for (double x : {7.6, 10.4}) for (double s : {-1.0, 1.0}) { b.tube({x, 0.72, 74}, {x + 0.05, 0, 74 + s * 0.42}, 0.035, kDark, 8); b.tube({x, 0.72, 74}, {x - 0.25, 0, 74 + s * 0.42}, 0.035, kDark, 8); }
    b.tube({6.6, 0.92, 74}, {11.4, 0.92, 74}, 0.20, kMetal, 24);
    for (double x : {6.6, 8.95, 11.4}) b.tube({x - 0.05, 0.92, 74}, {x + 0.05, 0.92, 74}, 0.30, kMetal, 24);
    b.box({12.6, 0.42, 73.2}, {0.42, 0.36, 0.28}, kDark, 0.4);                                // welder
    b.sagging({12.4, 0.5, 73.3}, {9.4, 0.05, 74.7}, 0.2, 0.02, kRubber);
    for (double s : {0.0, 0.32}) { b.tube({13.5 + s, 0, 74.4}, {13.5 + s, 1.25, 74.4}, 0.13, s > 0 ? kCrate : kDark, 14); b.sphere({13.5 + s, 1.25, 74.4}, 0.13, s > 0 ? kCrate : kDark, 8); }
    // Hoses and cables across the concrete
    for (int k = 0; k < 4; ++k) {
        std::vector<Vec3> run;
        for (int i = 0; i <= 26; ++i) { const double t = i / 26.0; run.push_back({lerp(15 + k * 0.5, 5.0 + k * 0.7, t) + 1.6 * std::sin(t * 7 + k * 0.4), 0.06, lerp(48, 13, t)}); }
        b.pipe(run, k == 1 ? 0.07 : 0.045, k == 1 ? kCrate : kRubber, 8);
    }
    // Boom lift reaching up to the hull
    b.box({13, 0.95, 15}, {1.9, 0.38, 1.05}, kDark, 0.85);
    for (double x : {-1.3, 1.3}) for (double z : {-1.05, 1.05}) {
        const Vec3 c = Vec3{13, 0.55, 15} + Vec3{std::cos(0.85), 0, std::sin(0.85)} * x + Vec3{-std::sin(0.85), 0, std::cos(0.85)} * z;
        const Vec3 s = Vec3{-std::sin(0.85), 0, std::cos(0.85)} * 0.2;
        b.tube(c - s, c + s, 0.55, kRubber, 18);
    }
    b.box({13, 1.9, 15}, {1.2, 0.6, 0.8}, kCrate, 0.85);
    const Vec3 elbow{17, 10.5, 19.4}, basket{4.6, 17.2, 5.6};
    b.tube({13.4, 2.3, 15.4}, elbow, 0.24, kCrate, 12);
    b.tube(elbow, basket + Vec3{0.8, 0.2, 0.9}, 0.19, kCrate, 12, 0.13);
    b.sphere(elbow, 0.32, kDark, 10);
    b.box(basket, {1.1, 0.06, 0.6}, kDark, -0.75);
    for (double y : {0.55, 1.1}) for (int i = 0; i < 4; ++i) {
        const double a = -0.75;
        const Vec3 r{std::cos(a), 0, std::sin(a)}, f{-std::sin(a), 0, std::cos(a)};
        const Vec3 c[4] = {r * -1.1 - f * 0.6, r * 1.1 - f * 0.6, r * 1.1 + f * 0.6, r * -1.1 + f * 0.6};
        b.tube(basket + c[i] + Vec3{0, y, 0}, basket + c[(i + 1) % 4] + Vec3{0, y, 0}, 0.03, kYellow, 6);
        b.tube(basket + c[i], basket + c[i] + Vec3{0, 1.1, 0}, 0.03, kYellow, 6);
    }
    vehicle(b, {37, 0, 52}, 2.75, Wheels::Truck, {222, 222, 222, 255});
    vehicle(b, {-3, 0, 29}, 0.15, Wheels::Car, {222, 222, 222, 255});
    return b.upload();
}

Mesh forkliftMesh() {      // front towards +X
    MeshBuilder b;
    b.box({-0.35, 0.85, 0}, {0.95, 0.38, 0.58}, kYellow);
    b.box({-1.15, 0.95, 0}, {0.28, 0.52, 0.56}, kDark);
    for (double x : {-0.95, 0.55}) for (double s : {-1.0, 1.0}) b.tube({x, 0.36, s * 0.42}, {x, 0.36, s * 0.68}, 0.36, kRubber, 18);
    for (double x : {-0.85, 0.5}) for (double s : {-0.5, 0.5}) b.tube({x, 1.2, s}, {x * 0.75, 2.15, s}, 0.035, kDark, 6);
    b.box({-0.12, 2.17, 0}, {0.62, 0.03, 0.55}, kDark);
    b.box({-0.45, 1.35, 0}, {0.22, 0.10, 0.24}, kRubber);
    for (double s : {-0.32, 0.32}) { b.tube({0.98, 0.15, s}, {0.98, 2.4, s}, 0.055, kDark, 6); b.box({1.55, 0.42, s}, {0.55, 0.025, 0.07}, kMetal); }
    b.box({1.02, 0.75, 0}, {0.03, 0.35, 0.45}, kDark);
    b.box({1.65, 0.98, 0}, {0.55, 0.52, 0.62}, kCrate);
    for (double s : {-1.0, 1.0}) b.sign({1.65, 0.98, s * 0.63}, {s, 0, 0}, {0, 1, 0}, 0.7, kMark);
    b.box({-0.1, 2.25, 0}, {0.06, 0.06, 0.06}, kLampOn);
    return b.upload();
}

Quat yawed(double a) { return axisAngle({0, 1, 0}, a); }
Quat forward(double a) { return axisAngle({1, 0, 0}, -a); }       // swings something hanging down towards +Z
}  // namespace

void HomeScene::load() {
    body_[0] = bodyMesh(kBlackSuit, kHelmet, {198, 150, 118, 255}, true);
    body_[1] = bodyMesh(kWhiteSuit, kBlackHelmet, {112, 76, 54, 255}, false);
    body_[2] = bodyMesh(kBlackSuit, kHelmet, {142, 98, 70, 255}, true);
    body_[3] = bodyMesh(kWhiteSuit, kHelmet, {222, 178, 150, 255}, false);
    for (int k = 0; k < 2; ++k) {
        const Paint& suit = k ? kBlackSuit : kWhiteSuit;
        MeshBuilder b;
        limb(b, kThigh, 0.086, 0.062, suit);
        thigh_[k] = b.upload();
        limb(b, kShin - 0.08, 0.062, 0.048, suit);
        b.tube({0, -kShin + 0.13, 0}, {0, -kShin + 0.02, 0}, 0.056, kBoot, 12, 0.052);
        b.box({0, -kShin + 0.0, 0.05}, {0.046, 0.04, 0.125}, kBoot);
        shin_[k] = b.upload();
        limb(b, kUpperArm, 0.060, 0.046, suit);
        upperArm_[k] = b.upload();
        limb(b, 0.22, 0.046, 0.034, suit);
        b.sphere({0, -0.27, 0}, 0.044, kGlove, 8);
        b.box({0, -0.31, 0.008}, {0.018, 0.045, 0.034}, kGlove);
        forearm_[k] = b.upload();
    }
    MeshBuilder b;
    b.box({}, {0.13, 0.008, 0.09}, kBoot);
    b.box({0, 0.010, 0}, {0.118, 0.002, 0.078}, kScreen);
    tablet_ = b.upload();
    b.tube({0, -0.30, 0}, {0, -0.40, 0}, 0.018, kBoot, 8);
    b.tube({0, -0.40, 0}, {0, -0.74, 0}, 0.024, Paint{{255, 96, 40, 255}, 0, 0.5f, kLamp}, 10);
    wand_ = b.upload();
    gear_ = gearMesh();
    forklift_ = forkliftMesh();

    crew_ = {
        // Close to the camera
        {Job::Tablet, {19.6, 0, 83.6}, 172, 0},
        {Job::Point, {21.0, 0, 83.1}, 200, 3},
        {Job::Weld, {9.0, 0, 74.95}, 180, 1},
        {Job::Tablet, {11.9, 0, 75.8}, 236, 2},
        {Job::Walk, {}, 0, 3, {{1, 0, 80}, {23, 0, 80}, {25, 0, 68}, {3, 0, 66}}, 1.35, 9},
        {Job::Walk, {}, 0, 2, {{1, 0, 81}, {23, 0, 81}, {25, 0, 69}, {3, 0, 67}}, 1.35, 8.3},
        // Around the trucks and crates
        {Job::Guide, {24.5, 0, 50.5}, 262, 0},
        {Job::Talk, {-6.4, 0, 48.5}, 60, 1},
        {Job::Talk, {-5.0, 0, 49.2}, 240, 2, {}, 1, 2.2},
        {Job::Tablet, {-7.4, 0, 50.0}, 130, 3},
        {Job::Lean, {16.6, 0, 35.6}, 200, 2},
        {Job::Talk, {31.4, 0, 53.6}, 100, 0, {}, 1, 1.1},
        {Job::Walk, {}, 0, 1, {{18, 0, 31}, {-8, 0, 33}, {-9, 0, 40}, {17, 0, 43}}, 1.3, 20},
        {Job::Walk, {}, 0, 0, {{26, 0, 45}, {28, 0, 24}, {20, 0, 22}, {19, 0, 40}}, 1.45, 5},
        {Job::Walk, {}, 0, 3, {{-2, 0, 24}, {12, 0, 25}, {13, 0, 21}, {0, 0, 19}}, 1.2, 2},
        {Job::Point, {6.4, 0, 22.5}, 190, 0, {}, 1, 3},
        {Job::Talk, {7.7, 0, 22.0}, 230, 1, {}, 1, 4},
        // On the lift, the launch mount and the tower
        {Job::Lean, {4.4, 17.26, 5.4}, 222, 3},
        {Job::Tablet, {2.4, 5.3, 7.6}, 200, 2},
        {Job::Lean, {-3.1, 5.3, 7.4}, 160, 1, {}, 1, 1.7},
        {Job::Walk, {}, 0, 0, {{-20, 14.12, 4.3}, {-13.5, 14.12, 4.3}, {-13.5, 14.12, 4.0}, {-20, 14.12, 4.0}}, 0.8, 1},
        {Job::Tablet, {-14.6, 26.12, 4.2}, 40, 2},
        {Job::Lean, {-13.0, 38.12, 4.1}, 90, 3},
    };
}

void HomeScene::addWorker(const Worker& w, double clock, const Vec3& shift, Frame& f) const {
    Pose p;
    Vec3 at = w.at;
    double yaw = w.facing * kDeg;
    const double t = clock + w.offset;
    switch (w.job) {
        case Job::Walk: {
            double around = 0;
            const size_t n = w.path.size();
            for (size_t i = 0; i < n; ++i) around += length(w.path[(i + 1) % n] - w.path[i]);
            auto place = [&](double s) {
                s = std::fmod(s, around);
                for (size_t i = 0; i < n; ++i) {
                    const Vec3 a = w.path[i], b = w.path[(i + 1) % n];
                    const double l = length(b - a);
                    if (s <= l) return lerp(a, b, s / l);
                    s -= l;
                }
                return w.path[0];
            };
            const double s = (clock + 1000) * w.speed + w.offset;
            // Cut the corners: average a stretch of the path, and look along it
            at = (place(s - 0.6) + place(s - 0.2) + place(s + 0.2) + place(s + 0.6)) * 0.25;
            const Vec3 d = place(s + 0.7) - place(s - 0.7);
            yaw = std::atan2(d.x, d.z);
            const double stride = s * kPi / 0.74;
            for (int k = 0; k < 2; ++k) {
                const double a = stride + k * kPi;
                p.hip[k] = 0.10 + 0.42 * std::sin(a);
                p.knee[k] = 0.12 + 0.80 * std::pow(std::max(0.0, std::cos(a)), 1.5);
                p.shoulder[k] = -0.38 * std::sin(a);
                p.elbow[k] = 0.35;
            }
            p.lean = 0.04;
            p.drop = 0.022 + 0.018 * std::cos(2 * stride);
            break;
        }
        case Job::Tablet:
            for (int k = 0; k < 2; ++k) { p.shoulder[k] = 0.42; p.elbow[k] = 1.30; p.spread[k] = -0.12; }
            p.elbow[1] += 0.10 * std::max(0.0, std::sin(t * 2.1)) * std::sin(t * 9);      // tapping
            p.lean = 0.03 * std::sin(t * 0.6);
            p.hip[1] = 0.10; p.knee[1] = 0.14;
            break;
        case Job::Talk: {
            const double g = smoothstep(-0.1, 0.6, std::sin(t * 0.55));
            p.shoulder[0] = 0.10 + g * (0.45 + 0.16 * std::sin(t * 2.6));
            p.elbow[0] = 0.25 + g * (1.05 + 0.25 * std::sin(t * 3.4));
            p.shoulder[1] = 0.05 + g * 0.25; p.elbow[1] = 0.25 + g * (0.9 + 0.2 * std::sin(t * 2.9 + 1));
            p.lean = 0.025 * std::sin(t * 0.8);
            p.hip[0] = 0.08; p.knee[0] = 0.10;
            break;
        }
        case Job::Point: {
            const double g = smoothstep(-0.5, 0.1, std::sin(t * 0.42));
            p.shoulder[0] = lerp(0.05, 2.0 + 0.05 * std::sin(t * 1.9), g); p.elbow[0] = lerp(0.3, 0.12, g);
            p.shoulder[1] = -0.35; p.spread[1] = 0.55; p.elbow[1] = 1.35;               // hand on the hip
            p.lean = -0.04 * g;
            break;
        }
        case Job::Weld:                                                                   // down on one knee
            p.drop = 0.44; p.hip[0] = 1.45; p.knee[0] = 1.45; p.hip[1] = -0.05; p.knee[1] = 1.50;
            p.lean = 0.32;
            for (int k = 0; k < 2; ++k) { p.shoulder[k] = 0.75 + 0.02 * std::sin(t * 3 + k); p.elbow[k] = 0.85; p.spread[k] = -0.18; }
            break;
        case Job::Guide:
            for (int k = 0; k < 2; ++k) { p.shoulder[k] = 2.35 + 0.42 * std::sin(t * 2.6); p.elbow[k] = 0.40 + 0.25 * std::sin(t * 2.6 + 0.6); p.spread[k] = 0.42; }
            break;
        case Job::Lean:                                                                   // both hands on the job
            for (int k = 0; k < 2; ++k) { p.shoulder[k] = 1.05 + 0.10 * std::sin(t * 1.7 + k * 2.4); p.elbow[k] = 0.55 + 0.16 * std::sin(t * 2.3 + k * 1.9); }
            p.lean = 0.12; p.hip[0] = 0.24; p.knee[0] = 0.22; p.hip[1] = -0.12;
            break;
    }
    at += shift;
    const Quat root = yawed(yaw), torso = root * forward(-p.lean);     // tips the top forward
    const Vec3 hips = at + Vec3{0, kHip - p.drop, 0};
    auto put = [&](const Mesh& m, Vec3 pos, Quat rot) {
        DrawItem d;
        d.mesh = &m; d.pos = pos; d.rot = rot;
        f.items.push_back(d);
    };
    auto onTorso = [&](Vec3 v) { return hips + torso.rotate(v - Vec3{0, kHip, 0}); };
    const int suit = w.look % 2 == 0 ? 1 : 0;
    put(body_[w.look], onTorso({}), torso);
    for (int k = 0; k < 2; ++k) {
        const double side = k ? 1 : -1;
        const Quat leg = root * forward(p.hip[k]);
        const Vec3 top = hips + root.rotate({side * 0.095, 0, 0});
        put(thigh_[suit], top, leg);
        put(shin_[suit], top + leg.rotate({0, -kThigh, 0}), leg * forward(-p.knee[k]));
        const Quat arm = torso * axisAngle({0, 0, 1}, side * p.spread[k]) * forward(p.shoulder[k]);
        const Vec3 joint = onTorso({side * 0.225, kShoulder - 0.03, 0}), elbow = joint + arm.rotate({0, -kUpperArm, 0});
        const Quat fore = arm * forward(p.elbow[k]);
        put(upperArm_[suit], joint, arm);
        put(forearm_[suit], elbow, fore);
        if (w.job == Job::Guide) put(wand_, elbow, fore);
    }
    if (w.job == Job::Tablet) put(tablet_, onTorso({0, 1.20, 0.40}), torso * forward(-0.55));
    if (w.job == Job::Weld && std::sin(t * 0.9) + 0.4 * std::sin(t * 2.3) > -0.2) {
        const Vec3 tip = at + root.rotate({0, 1.10, 0.88});
        Rng r(uint64_t(clock * 30) + 5);
        Puff glow;
        glow.pos = tip; glow.streak = {0, 0.09, 0}; glow.size = 0.09f; glow.alpha = float(r.range(0.6, 1.0)); glow.heat = 1;
        f.firePos = tip + Vec3{0, 0.25, 0};
        f.fireColor = Vec3{0.75, 0.88, 1.0} * r.range(4, 9);
        f.puffs.push_back(glow);
        for (int i = 0; i < 34; ++i) {       // each spark flies its own arc, over and over
            Rng s(uint64_t(i) * 977 + 3);
            const double life = s.range(0.25, 0.65), age = std::fmod(clock + s.range(0, 1), life);
            const Vec3 v{s.range(-1.6, 1.6), s.range(0.2, 2.6), s.range(-1.2, 1.4)}, now = v + Vec3{0, -9.8 * age, 0};
            Puff q;
            q.pos = tip + v * age + Vec3{0, -4.9 * age * age, 0};
            if (q.pos.y < 0.02) continue;
            q.streak = now * 0.014; q.size = 0.006f; q.heat = float(1 - 0.6 * age / life); q.alpha = float(1 - age / life);
            f.puffs.push_back(q);
        }
    }
}

void HomeScene::forklift(const Vec3& at, double yaw, Frame& f) const {
    DrawItem d;
    d.mesh = &forklift_; d.pos = at; d.rot = yawed(yaw);
    f.items.push_back(d);
}

void HomeScene::addForklift(Frame& f) const {
    // Fetch, pause, back up, pause
    const double t = std::fmod(clock_ + 3, 26.0);
    const double s = t < 10 ? smoothstep(0, 10, t) : t < 13 ? 1 : t < 23 ? 1 - smoothstep(13, 23, t) : 0;
    DrawItem d;
    d.mesh = &forklift_;
    d.pos = lerp({-6, 0, 54.5}, {20, 0, 50.5}, s);
    d.rot = yawed(std::atan2(4.0, 26.0));
    f.items.push_back(d);
}

void HomeScene::build(Frame& f) const {
    DrawItem g;
    g.mesh = &gear_;
    f.items.push_back(g);
    addForklift(f);
    people(crew_, clock_, {}, f);
    // Sharper shadows where the crew is
    f.shadowCentre = {4, 26, 34};
    f.shadowRadius = 74;
}

View HomeScene::view() const {
    View v;
    const double a = clock_ * 0.045;
    v.pos = {19.5 + 2.6 * std::sin(a), 2.5 + 0.35 * std::sin(a * 0.7), 96 + 0.8 * std::cos(a)};
    const double bearing = -20.5 * kDeg, rise = 14.0 * kDeg;
    v.forward = {std::sin(bearing) * std::cos(rise), std::sin(rise), -std::cos(bearing) * std::cos(rise)};
    v.fov = 50;
    return v;
}

}  // namespace salvus
