#include "voyage_view.hpp"

#include <algorithm>
#include <cstdio>
#include "player.hpp"
#include "salvus/planet.hpp"

namespace salvus {
namespace {
const Color kText{238, 241, 245, 255}, kDim{204, 212, 222, 255}, kAccent{255, 126, 44, 255}, kBad{255, 76, 60, 255}, kPanel{8, 12, 18, 130};

std::string print(const char* f, double a, double b = 0) {
    char s[160];
    std::snprintf(s, sizeof s, f, a, b);
    return s;
}
std::string distance(double m) {
    if (m < 10000) return print("%.0f m", m);
    if (m < 1e6) return print("%.1f km", m / 1e3);
    if (m < 1e9) return print("%.0f thousand km", m / 1e6);
    return print("%.1f million km", m / 1e9);
}
std::string span(double s) {
    if (s < 3600) return print("%.0f min %02.0f s", std::floor(s / 60), std::floor(std::fmod(s, 60)));
    if (s < 2 * 86400) return print("%.0f h %02.0f min", std::floor(s / 3600), std::floor(std::fmod(s, 3600) / 60));
    if (s < 900 * 86400.0) return print("%.0f days", s / 86400);
    return print("%.1f years", s / 86400 / 365.25);
}
Paint paint(int r, int g, int b, float metal, float rough, Surface s = kPlain) {
    return {Color{(unsigned char)r, (unsigned char)g, (unsigned char)b, 255}, metal, rough, s};
}
}  // namespace

void VoyageView::load() {
    const Paint white = paint(226, 226, 222, 0, 0.45f), dark = paint(34, 36, 40, 0.3f, 0.5f), metal = paint(150, 152, 156, 0.9f, 0.35f),
                gold = paint(214, 160, 70, 0.9f, 0.32f, kFoil), black = paint(14, 15, 18, 0.1f, 0.35f), glass = paint(10, 14, 30, 0.2f, 0.12f),
                red = paint(170, 40, 30, 0, 0.5f);
    {   // Rover: origin on the ground between the wheels, +Z ahead
        MeshBuilder b;
        b.box({0, 0.98, -0.05}, {0.62, 0.17, 0.95}, gold);
        b.box({0, 1.17, -0.05}, {0.66, 0.03, 1.00}, white);
        for (int i = -2; i <= 2; ++i) for (int k = 0; k < 3; ++k) b.box({i * 0.255, 1.215, 0.55 - k * 0.42}, {0.118, 0.008, 0.19}, glass);   // solar cells
        b.box({0, 1.12, -1.18}, {0.26, 0.24, 0.24}, dark);                          // power unit with its fins
        for (int i = -4; i <= 4; ++i) b.box({i * 0.06, 1.12, -1.18}, {0.008, 0.29, 0.29}, metal);
        for (double s : {1.0, -1.0}) {                                               // rocker and bogie arms
            b.tube({s * 0.66, 0.95, 0.05}, {s * 0.80, 0.52, 1.05}, 0.038, metal, 10);
            b.tube({s * 0.66, 0.95, 0.05}, {s * 0.80, 0.66, -0.55}, 0.038, metal, 10);
            b.tube({s * 0.80, 0.66, -0.55}, {s * 0.80, 0.45, 0.0}, 0.034, metal, 10);
            b.tube({s * 0.80, 0.66, -0.55}, {s * 0.80, 0.45, -1.05}, 0.034, metal, 10);
            b.sphere({s * 0.66, 0.95, 0.05}, 0.075, dark, 10);
            for (double z : {1.05, 0.0, -1.05}) b.tube({s * 0.80, z > 0.5 ? 0.52 : 0.45, z}, {s * 0.80, 0.27, z}, 0.03, metal, 8);
            b.box({s * 0.5, 0.94, 0.93}, {0.07, 0.05, 0.03}, dark);                  // lamps
            b.sphere({s * 0.5, 0.94, 0.965}, 0.042, paint(255, 244, 220, 0, 0.2f, kLamp), 10);
        }
        // Folded arm in front with a drill
        b.tube({0.40, 0.98, 0.92}, {0.46, 1.10, 1.42}, 0.042, white, 12);
        b.tube({0.46, 1.10, 1.42}, {-0.10, 0.94, 1.52}, 0.036, white, 12);
        b.sphere({0.46, 1.10, 1.42}, 0.065, dark, 10);
        b.box({-0.16, 0.90, 1.52}, {0.09, 0.12, 0.08}, metal);
        b.tube({-0.16, 0.78, 1.52}, {-0.16, 0.62, 1.52}, 0.022, dark, 8);
        // Dish and whip aerials, a small flag plate
        b.tube({-0.44, 1.18, -0.55}, {-0.44, 1.52, -0.55}, 0.02, metal, 8);
        b.revolve({{0.0f, 0.0f}, {0.10f, 0.012f}, {0.18f, 0.04f}, {0.235f, 0.08f}, {0.235f, 0.092f}, {0.0f, 0.02f}}, white, {-0.44, 1.52, -0.55}, 28);
        b.tube({0.5, 1.18, -0.75}, {0.5, 2.0, -0.82}, 0.006, dark, 6);
        roverBody_ = b.upload();
    }
    {   // Mast with camera head, turns by itself
        MeshBuilder b;
        b.tube({0, 0, 0}, {0, 0.86, 0}, 0.032, white, 12);
        b.sphere({0, 0.06, 0}, 0.06, dark, 10);
        b.box({0, 0.95, 0.02}, {0.21, 0.085, 0.11}, white);
        for (double x : {-0.12, 0.12}) { b.tube({x, 0.95, 0.10}, {x, 0.95, 0.165}, 0.045, dark, 16); b.sphere({x, 0.95, 0.150}, 0.036, glass, 12); }
        b.box({0, 1.055, 0.0}, {0.05, 0.03, 0.05}, red);
        mast_ = b.upload();
    }
    {   // Wheel: 0.27 m radius, axle along X, with grousers
        MeshBuilder b;
        const int n = 40;
        for (int i = 0; i < n; ++i) {
            const double a0 = 2 * kPi * i / n, a1 = 2 * kPi * (i + 1) / n;
            const auto rim = [](double x, double a, double r) { return Vec3{x, std::cos(a) * r, std::sin(a) * r}; };
            b.quad(rim(-0.13, a0, 0.255), rim(0.13, a0, 0.255), rim(0.13, a1, 0.255), rim(-0.13, a1, 0.255), metal);
            b.quad(rim(-0.13, a1, 0.235), rim(0.13, a1, 0.235), rim(0.13, a0, 0.235), rim(-0.13, a0, 0.235), dark);
            if (i % 2 == 0) {
                const Vec3 c = rim(0, a0, 0.263), out = normalize(c), side{1, 0, 0}, along = cross(side, out);
                const Vec3 p = c + along * 0.008, m = c - along * 0.008;
                b.quad(p - side * 0.13 + out * 0.012, p + side * 0.13 + out * 0.012, m + side * 0.13 + out * 0.012, m - side * 0.13 + out * 0.012, metal);
                b.quad(p - side * 0.13 - out * 0.01, p + side * 0.13 - out * 0.01, p + side * 0.13 + out * 0.012, p - side * 0.13 + out * 0.012, metal);
                b.quad(m + side * 0.13 - out * 0.01, m - side * 0.13 - out * 0.01, m - side * 0.13 + out * 0.012, m + side * 0.13 + out * 0.012, metal);
            }
        }
        for (int i = 0; i < 6; ++i) { const double a = kPi * i / 3; b.tube({0, 0, 0}, {0, std::cos(a) * 0.24, std::sin(a) * 0.24}, 0.012, metal, 6); }
        b.tube({-0.07, 0, 0}, {0.07, 0, 0}, 0.06, dark, 14);
        wheel_ = b.upload();
    }
    {   // Helicopter for thin air: +Y up
        MeshBuilder b;
        b.box({0, 0.0, 0}, {0.13, 0.10, 0.17}, gold);
        b.box({0, -0.02, 0.18}, {0.07, 0.05, 0.02}, dark);
        b.sphere({0, -0.02, 0.20}, 0.032, glass, 10);
        b.tube({0, 0.1, 0}, {0, 0.56, 0}, 0.02, dark, 10);
        for (int i = 0; i < 4; ++i) { const double a = kPi / 4 + i * kPi / 2; b.tube({0.1 * std::cos(a), 0.02, 0.12 * std::sin(a)}, {0.46 * std::cos(a), -0.31, 0.46 * std::sin(a)}, 0.012, black, 8); b.sphere({0.46 * std::cos(a), -0.31, 0.46 * std::sin(a)}, 0.025, black, 8); }
        b.box({0, 0.60, 0}, {0.20, 0.006, 0.10}, glass);
        droneBody_ = b.upload();
    }
    {
        MeshBuilder b;
        for (double s : {1.0, -1.0}) {
            b.quad({s * 0.05, 0.012, -0.03 * s}, {s * 0.95, 0.004, -0.035 * s}, {s * 0.95, 0.010, 0.035 * s}, {s * 0.05, 0.026, 0.05 * s}, black);
            b.quad({s * 0.80, 0.0065, -0.0352 * s}, {s * 0.95, 0.0045, -0.0352 * s}, {s * 0.95, 0.0106, 0.0352 * s}, {s * 0.80, 0.0126, 0.0372 * s}, red);
        }
        b.tube({0, -0.02, 0}, {0, 0.05, 0}, 0.045, metal, 14);
        blade_ = b.upload();
    }
    {   // Jet drone for places without air: tank, frame and four nozzles
        MeshBuilder b;
        b.sphere({0, 0.02, 0}, 0.19, gold, 18);
        b.box({0, 0.24, 0}, {0.16, 0.035, 0.16}, white);
        b.box({0, 0.285, 0}, {0.13, 0.008, 0.13}, glass);
        b.sphere({0, 0.06, 0.20}, 0.045, glass, 12);
        for (int i = 0; i < 4; ++i) {
            const double a = kPi / 4 + i * kPi / 2, c = std::cos(a), s = std::sin(a);
            b.tube({0.12 * c, 0.10, 0.12 * s}, {0.44 * c, 0.10, 0.44 * s}, 0.018, metal, 8);
            b.revolve({{0.018f, 0.09f}, {0.03f, 0.05f}, {0.05f, -0.03f}}, dark, {0.44 * c, 0.02, 0.44 * s}, 16);
            b.tube({0.30 * c, 0.10, 0.30 * s}, {0.52 * c, -0.31, 0.52 * s}, 0.011, metal, 8);
            b.revolve({{0.0f, 0.02f}, {0.06f, 0.0f}, {0.0f, -0.01f}}, metal, {0.52 * c, -0.31, 0.52 * s}, 12);
        }
        jetDrone_ = b.upload();
    }
    for (int i = 0; i < 3; ++i) {
        MeshBuilder b;
        b.sphere({}, 1, paint(150, 146, 140, 0, 1, kStone), 26, 0.42 + 0.08 * i, uint64_t(40 + i));
        stones_[i] = b.upload();
    }
}

void VoyageView::start(const Destination& d) {
    trip_.byHand = false;
    trip_.reset(d);
    ground_.begin(d.world);
    grains_.clear();
    on_ = jump_ = true;
    fast_ = false;
    faster_ = 1; clock_ = blown_ = spill_ = shake_ = 0;
    yaw_ = 0.7; pitch_ = 0.16; zoom_ = 1; turned_ = 100;
    eye = Eye::Auto;
}
void VoyageView::stop() { on_ = false; ground_.end(); }

// ---- time ------------------------------------------------------------------------------------

double VoyageView::autoWarp() const {
    const double free = trip_.coasting(), since = trip_.notes().empty() ? 1e9 : trip_.time() - trip_.notes().back().time;
    const double trip = trip_.arrival() - trip_.time() + trip_.elapsed();
    switch (trip_.leg()) {
        case Leg::Waiting: return 5;
        case Leg::Cruise: {
            // The whole way in about 40 seconds, slower near both ends
            const World c = trip_.centre();
            const double r = length(trip_.ship().pos), v = std::max(100.0, length(trip_.ship().vel));
            const double scene = c == World::Sun ? 1e30 : 0.16 * r / v;     // the view should not change faster than this
            return clamp(std::min({trip / 38, scene, std::max(2.0, free * 0.8)}), 2, 1e9);
        }
        case Leg::Past: {
            const double r = length(trip_.ship().pos), v = std::max(100.0, length(trip_.ship().vel));
            return clamp(0.07 * r / v, 1, 1e8);
        }
        case Leg::Orbit: return clamp(free * 0.35, 1, 120);
        case Leg::Depart: return since < 4 ? 1 : 8;
        case Leg::Arrive: return trip_.throttle() > 0 ? 6 : 10;
        case Leg::Lower: return 5;
        case Leg::Correct: return 6;
        case Leg::Entry: {
            const double h = trip_.altitude();
            if (trip_.destination().world == World::Mars) return h > 135000 ? 50 : h > 80000 ? 12 : h > 15000 ? 6 : 2;
            return h > 30000 ? 50 : 16;
        }
        case Leg::Brake: return trip_.height() > 2500 ? 5 : 2;
        default: return 1;
    }
}

void VoyageView::pass(double dt) {
    clock_ += dt; turned_ += dt;
    const bool hands = trip_.byHand && trip_.leg() >= Leg::Entry;
    warp_ = (hands ? 1 : autoWarp()) * faster_ * (fast_ && !hands ? 4 : 1);
    // Do not run past the start of something worth watching
    double left = dt * warp_;
    while (left > 1e-9) {
        const double s = std::min(left, trip_.coasting() > 60 ? left : 0.5);
        const Leg was = trip_.leg();
        trip_.advance(s);
        left -= s;
        if (trip_.leg() != was) { fast_ = false; break; }
    }
    if (trip_.leg() == Leg::Down && !trip_.rover().out && trip_.time() - trip_.notes().back().time > 9) trip_.sendRobots();
    dust(std::min(dt, 0.1) * std::min(warp_, 2.0));
    ground_.ready();
}

void VoyageView::runTo(Leg l, double after) {
    for (int i = 0; i < 4000000 && trip_.leg() != l && trip_.leg() < Leg::Down; ++i) trip_.advance(std::max(0.02, trip_.coasting() * 0.5));
    for (double s = 0; s < after; s += 0.1) {
        if (trip_.leg() == Leg::Down && !trip_.rover().out && s > 9) trip_.sendRobots();
        trip_.advance(0.1);
        if (trip_.leg() >= Leg::Brake) dust(0.1);
    }
    ground_.finish();
    jump_ = true;
}

void VoyageView::keys(const std::function<bool(int)>& hit, bool byHand, double dt) {
    trip_.byHand = byHand;
    if (byHand && !handing_ && trip_.leg() >= Leg::Entry) trip_.stick.throttle = trip_.throttle();     // take over smoothly
    handing_ = byHand;
    auto axis = [](int plus, int minus) { return double(IsKeyDown(plus)) - double(IsKeyDown(minus)); };
    const bool down = trip_.leg() == Leg::Down;
    trip_.input = {};
    trip_.stick.pitch = trip_.stick.yaw = trip_.stick.roll = 0;
    if (hit(KEY_U) && down) { if (!trip_.rover().out) trip_.sendRobots(); trip_.driving = 1; eye = Eye::Rover; }
    if (hit(KEY_J) && down && trip_.rover().out) {
        trip_.driving = (trip_.driving + 1) % 3;
        eye = trip_.driving == 1 ? Eye::Rover : trip_.driving == 2 ? Eye::Drone : Eye::Third;
    }
    if (down && trip_.driving) {
        trip_.input.drive = axis(KEY_W, KEY_S);
        trip_.input.turn = axis(KEY_A, KEY_D);
        trip_.input.climb = axis(KEY_LEFT_SHIFT, KEY_LEFT_CONTROL);
        trip_.input.slide = axis(KEY_Q, KEY_E);
    } else if (byHand) {
        trip_.stick.pitch = axis(KEY_W, KEY_S);
        trip_.stick.yaw = axis(KEY_D, KEY_A);
        trip_.stick.roll = axis(KEY_Q, KEY_E);
        trip_.stick.throttle = clamp(trip_.stick.throttle + axis(KEY_LEFT_SHIFT, KEY_LEFT_CONTROL) * dt * 0.6, 0, 1);
        if (hit(KEY_X)) trip_.stick.throttle = 0;
        if (hit(KEY_Z)) trip_.stick.throttle = 1;
    }
    if (hit(KEY_F)) fast_ = !fast_;
    if (hit(KEY_PERIOD)) faster_ = std::min(16.0, faster_ * 2);
    if (hit(KEY_COMMA)) faster_ = std::max(0.125, faster_ / 2);
    const std::pair<int, Eye> views[] = {{KEY_ONE, Eye::Third}, {KEY_TWO, Eye::Down}, {KEY_THREE, Eye::Up}, {KEY_FOUR, Eye::Ground}, {KEY_FIVE, Eye::Rover}, {KEY_SIX, Eye::Drone}, {KEY_ZERO, Eye::Auto}};
    for (const auto& [key, e] : views) if (hit(key)) { eye = e; jump_ = true; zoom_ = 1; }
}

// ---- dust --------------------------------------------------------------------------------------

void VoyageView::puff(const Vec3& at, const Vec3& vel, double size, double grow, double life, double alpha) {
    if (grains_.size() < 1500) grains_.push_back({at, vel, size, grow, 0, life, alpha, rng_.range(0.75, 1.0)});
}
void VoyageView::dust(double dt) {
    const World w = trip_.centre();
    const bool air = w == World::Mars;
    if (!trip_.hasSite()) return;
    const double g = info(w).mu / std::pow(info(w).radius, 2);
    // Engines near the ground. Without air it flies off flat and straight; in air it billows.
    const double h = trip_.height(), power = trip_.throttle() * (trip_.leg() == Leg::Land || trip_.byHand ? 1 : 0);
    if (h < 55 && power > 0.02 && trip_.leg() < Leg::Down) {
        const Vec3 p = trip_.toSite(trip_.ship().pos, trip_.time());
        const double k = power * smoothstep(55, 4, h);
        blown_ = std::min(1.0, blown_ + dt * k * 0.6);
        spill_ += dt * k * (air ? 190 : 260);
        for (; spill_ > 1; spill_ -= 1) {
            const double a = rng_.range(0, 2 * kPi), r = rng_.range(2, 7);
            Vec3 at{p.x + r * std::cos(a), 0, p.z + r * std::sin(a)};
            at.y = groundHeight(w, at.x, at.z, 1) + 0.25;
            const double v = air ? rng_.range(14, 34) : rng_.range(30, 95), up = air ? rng_.range(0.5, 5) : v * rng_.range(0.01, 0.10);
            puff(at, {std::cos(a) * v, up, std::sin(a) * v}, air ? 1.0 : 0.7, air ? 4.2 : 2.4, air ? rng_.range(3, 7) : rng_.range(0.8, 2.2), (air ? 0.34 : 0.22) * k);
        }
    }
    // Wheels
    const Rover& r = trip_.rover();
    if (r.out) {
        const Vec3 moved = r.pos - lastTrack_;
        const bool fresh = length(moved) > 5;
        if (fresh) lastTrack_ = r.pos;
        const int n = fresh ? 0 : int(std::hypot(moved.x, moved.z) / 0.10);
        const Vec3 f = r.rot.rotate({0, 0, 1}), l = r.rot.rotate({1, 0, 0});
        for (int i = 1; i <= n; ++i) if (r.grounded) for (double s : {1.0, -1.0}) ground_.mark(lastTrack_ + moved * (double(i) / n) + l * (s * 0.80), 0.15);
        if (n) lastTrack_ = r.pos;
        const double fast = std::abs(r.speed);
        if (r.grounded && fast > 0.8 && rng_.chance(std::min(1.0, dt * fast * 14))) {
            const double s = rng_.chance(0.5) ? 1 : -1;
            const Vec3 at = r.pos + l * (s * 0.8) - f * (1.1 * (r.speed > 0 ? 1 : -1)) + Vec3{0, 0.12, 0};
            puff(at, f * (-r.speed * rng_.range(0.15, 0.5)) + Vec3{rng_.range(-0.3, 0.3), rng_.range(0.3, 1.0) * std::min(fast / 3, 2.0), rng_.range(-0.3, 0.3)}, 0.12, air ? 0.5 : 0.18, air ? 2.6 : 1.4, air ? 0.16 : 0.20);
        }
        ground_.look(trip_.driving == 2 || eye == Eye::Drone ? trip_.drone().pos : r.pos);
    }
    const Drone& d = trip_.drone();
    if (d.out && d.flying) {
        const double floor = groundHeight(w, d.pos.x, d.pos.z, 0.5), above = d.pos.y - floor;
        if (above < 3 && rng_.chance(dt * 30 * (1 - above / 3))) {
            const double a = rng_.range(0, 2 * kPi);
            puff({d.pos.x + std::cos(a) * 0.6, floor + 0.1, d.pos.z + std::sin(a) * 0.6}, {std::cos(a) * 3, 0.4, std::sin(a) * 3}, 0.2, 0.8, 1.5, 0.12);
        }
    }
    for (Grain& p : grains_) {
        p.age += dt;
        if (air) { p.vel = p.vel * std::exp(-dt * 1.1) + Vec3{1.5, 0.15, 0.6} * (dt * 0.6); }
        else p.vel.y -= g * dt;
        p.pos += p.vel * dt;
        p.size += p.grow * dt * (air ? std::exp(-p.age * 0.35) : 1);
    }
    grains_.erase(std::remove_if(grains_.begin(), grains_.end(), [](const Grain& p) { return p.age > p.life; }), grains_.end());
}

// ---- camera ------------------------------------------------------------------------------------------

VoyageView::Eye VoyageView::current() const {
    Eye e = eye;
    if (e == Eye::Auto) {
        const double t = std::fmod(clock_, 26);
        switch (trip_.leg()) {
            case Leg::Brake: e = trip_.height() < 1200 ? Eye::Down : Eye::Third; break;
            case Leg::Land: e = trip_.height() < 75 ? Eye::Ground : trip_.height() < 170 ? Eye::Down : Eye::Third; break;
            case Leg::Down: e = trip_.driving == 2 ? Eye::Drone : trip_.driving == 1 ? Eye::Rover : !trip_.rover().out ? Eye::Ground : t < 11 ? Eye::Rover : t < 19 ? Eye::Drone : Eye::Third; break;
            default: e = Eye::Third;
        }
    }
    if ((e == Eye::Rover || e == Eye::Drone) && !trip_.rover().out) e = Eye::Third;
    if (e == Eye::Ground && !trip_.hasSite()) e = Eye::Third;
    return e;
}

void VoyageView::place(double dt) {
    const Eye e = current();
    if (e != last_) { jump_ = true; if (eye == Eye::Auto && last_ != Eye::Count) turned_ = 100; }
    last_ = e;
    const Voyage& v = trip_;
    const Body& s = v.ship();
    const World w = v.centre();
    const Quat q = v.siteRotation(v.time());
    const Vec3 ship = v.toSite(s.pos, v.time());
    const Quat rot = q.conj() * s.rot;
    const Vec3 up = normalize(ship + Vec3{0, info(w).radius, 0}), sun = q.unrotate(v.sun());
    const double long_ = s.totalLength();
    auto level = [&](Vec3 p, double least) {        // never under the ground
        if (v.hasSite() && std::hypot(p.x, p.z) < 60000) p.y = std::max(p.y, groundHeight(w, p.x, p.z, 0.4) + least);
        return p;
    };
    view_.up = up;
    view_.fov = 45;
    view_.lamp = 0;
    view_.ear = Ear::Outside;
    const double ease = jump_ ? 1 : 1 - std::exp(-dt * 5);
    const double drift = turned_ > 6 && eye == Eye::Auto ? clock_ * 0.035 : 0;
    auto around = [&](const Vec3& middle, double far, double yaw, double pitch) {
        // Measured from the side the Sun lights
        const Vec3 lit = normalize(reject(sun, up), anyPerpendicular(up)), side = cross(up, lit);
        const Vec3 dir = (lit * std::cos(yaw) + side * std::sin(yaw)) * std::cos(pitch) + up * std::sin(pitch);
        return middle + dir * far;
    };
    if (e == Eye::Third) {
        const bool deep = !v.hasSite() || v.altitude() > 90000;
        double pitch = pitch_, far = long_ * (deep ? 1.9 : 2.1) * zoom_;
        double yaw = yaw_ + drift;
        if (deep && turned_ > 6) {                  // keep the world in the picture behind the ship
            pitch = 0.42;
            // Lines the camera, the ship and the destination up while cruising in the last stretch
            // Line the camera, the ship and the biggest thing in the sky up: home, then the Sun, then the destination
            const World goal = v.destination().world;
            if (v.leg() == Leg::Cruise || v.leg() == Leg::Past || v.leg() == Leg::Correct || v.leg() == Leg::Arrive) {
                const Vec3 here = worldPosition(w, v.time()) + s.pos;
                auto look = [&](World o) { return worldPosition(o, v.time()) - here; };
                auto big = [&](World o) { return info(o).radius / length(look(o)); };
                World star = big(goal) > big(World::Earth) ? goal : World::Earth;
                if (big(star) < 0.004) star = World::Sun;
                if (star != subject_) { subject_ = star; jump_ = true; }
                const Vec3 to = normalize(q.unrotate(look(star))), north = normalize(reject(q.unrotate(pole(star)), to), anyPerpendicular(to)), right = cross(to, north);
                const double size = std::asin(std::min(1.0, big(star))), hand = dot(sun, right) > 0 ? 1 : -1;
                const Vec3 back = normalize(-to + right * (hand * 0.50) + north * 0.14);
                const Vec3 at = back * far;
                const double e2 = jump_ ? 1 : ease;
                camera_ = normalize(lerp(camera_, at, e2), at) * far;
                view_.pos = ship + camera_;
                // The bigger it is, the more it may fill the picture
                const double k = lerp(0.50, 0.30, smoothstep(0.1, 0.9, size));
                view_.forward = normalize(normalize(-camera_) * (1 - k) + to * k);
                view_.up = north;
                return;
            }
        }
        const Vec3 at = around({}, far, yaw, pitch);
        camera_ = normalize(lerp(camera_, at, ease), at) * lerp(length(camera_), far, ease);
        view_.pos = level(ship + camera_, 1.2);
        view_.forward = normalize(ship - view_.pos);
        if (std::abs(dot(view_.forward, up)) > 0.98) view_.up = normalize(rot.rotate({0, 1, 0}));
        return;
    }
    if (e == Eye::Down || e == Eye::Up) {           // bolted to the hull
        const double sign = e == Eye::Down ? -1 : 1;
        const Vec3 at{1.9, e == Eye::Down ? 17.5 : 4.0, 4.3}, look = normalize(Vec3{-0.10, sign, -0.10 + 0.05 * (1 - zoom_)});
        const double base = s.modules.size() > 2 ? s.modules[0].length : 0;
        view_.pos = level(ship + rot.rotate(at + Vec3{0, base - s.cg, 0}), 0.5);
        view_.forward = rot.rotate(look);
        view_.up = rot.rotate({0, 0, 1});
        view_.fov = 78;
        view_.ear = Ear::Hull;
        return;
    }
    if (e == Eye::Ground) {                         // a camera left on the ground beside the landing
        const Vec3 lit = normalize(Vec3{sun.x, 0, sun.z}), side{lit.z, 0, -lit.x};
        const double a = yaw_ - 0.7;
        const Vec3 mid = v.leg() == Leg::Down ? ship : Vec3{0, groundHeight(w, 0, 0), 0};
        Vec3 dir = normalize(lit * 0.75 + side * 0.8);
        dir = axisAngle({0, 1, 0}, a).rotate(dir);
        const Vec3 aim = ship + Vec3{0, v.leg() == Leg::Down ? 1.0 : 0.0, 0};
        view_.pos = level(Vec3{mid.x, 0, mid.z} + dir * (62 * zoom_), 1.5 + 30 * std::max(0.0, pitch_ - 0.16));
        // Keep some ground in the picture for as long as it fits
        const double high = std::max(0.0, v.leg() == Leg::Down ? 0.0 : v.height()), far = std::hypot(aim.x - view_.pos.x, aim.z - view_.pos.z);
        const double top = std::atan2(high + 34, far), bottom = high < 130 ? -0.13 : std::atan2(high - 40, far);
        const double middle = (top + bottom) / 2;
        view_.forward = normalize(normalize(Vec3{aim.x - view_.pos.x, 0, aim.z - view_.pos.z}) * std::cos(middle) + Vec3{0, std::sin(middle), 0});
        view_.up = {0, 1, 0};
        view_.fov = clamp((top - bottom) / kDeg * 1.08, 14, 85);
        return;
    }
    const bool drone = e == Eye::Drone;
    const Vec3 at = drone ? v.drone().pos : v.rover().pos + Vec3{0, 1.0, 0};
    const double heading = drone ? v.drone().heading : v.rover().heading;
    const bool driven = v.driving == (drone ? 2 : 1);
    double yaw = heading + kPi + (yaw_ - 0.7), pitch = drone ? 0.16 + (pitch_ - 0.16) : 0.22 + (pitch_ - 0.16);
    if (!driven) { yaw = std::atan2(sun.x, sun.z) + 0.85 + (yaw_ - 0.7) + 0.05 * clock_; if (drone) pitch = -0.02 + pitch_ * 0.4; }
    const double far = (drone ? (driven ? 4.2 : 3.6) : driven ? 6.2 : 6.8) * zoom_;
    const Vec3 offset = Vec3{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * far;
    camera_ = jump_ ? offset : lerp(camera_, offset, 1 - std::exp(-dt * 3.5));
    view_.pos = level(at + camera_, drone ? 0.3 : 0.35);
    view_.forward = normalize(at + Vec3{0, driven ? 0.6 : 0.1, 0} - view_.pos);
    view_.up = {0, 1, 0};
    view_.fov = 52;
}

// ---- picture --------------------------------------------------------------------------------------------

void VoyageView::robots(Frame& f) {
    const World w = trip_.centre();
    const Rover& r = trip_.rover();
    if (r.out) {
        DrawItem d;
        d.mesh = &roverBody_;
        d.pos = r.pos; d.rot = r.rot;
        d.lamp = 1.2;
        f.items.push_back(d);
        d.mesh = &mast_;
        d.pos = r.pos + r.rot.rotate({-0.38, 1.18, 0.72});
        d.rot = r.rot * axisAngle({0, 1, 0}, 0.8 * std::sin(clock_ * 0.4) + 0.5 * std::sin(clock_ * 0.17));
        f.items.push_back(d);
        d.mesh = &wheel_;
        for (int i = 0; i < 6; ++i) {
            const double s = i < 3 ? 1 : -1, z = (1 - i % 3) * Rover::kBase;
            d.pos = r.pos + r.rot.rotate({s * 0.93, 0.27 + r.wheel[i], z});
            const double turn = i % 3 == 0 ? r.steer * 0.45 : i % 3 == 2 ? -r.steer * 0.45 : 0;
            d.rot = r.rot * axisAngle({0, 1, 0}, turn) * axisAngle({1, 0, 0}, std::fmod(r.rolled / 0.27, 2 * kPi));
            f.items.push_back(d);
        }
    }
    const Drone& q = trip_.drone();
    if (q.out) {
        DrawItem d;
        d.pos = q.pos; d.rot = q.rot;
        d.mesh = w == World::Mars ? &droneBody_ : &jetDrone_;
        f.items.push_back(d);
        if (w == World::Mars) {
            d.mesh = &blade_;
            for (int k = 0; k < 2; ++k) for (int smear = 0; smear < (q.flying ? 3 : 1); ++smear) {
                d.pos = q.pos + q.rot.rotate({0, 0.34 + 0.13 * k, 0});
                d.rot = q.rot * axisAngle({0, 1, 0}, std::fmod((k ? -1 : 1) * q.spin * 4 + smear * 0.16 + k, 2 * kPi));
                f.items.push_back(d);
            }
        } else if (q.flying) {
            PlumeItem p;
            p.pos = q.pos; p.rot = q.rot;
            const double wave = 0.12 + 0.10 * q.power;
            for (int i = 0; i < 4; ++i) { const double a = kPi / 4 + i * kPi / 2; p.jets.push_back({float(0.44 * std::cos(a)), 0, float(0.44 * std::sin(a)), float(wave)}); }
            p.size = 0.035; p.length = 1.1; p.spread = 0.6;
            f.plumes.push_back(p);
        }
    }
}

void VoyageView::build(Scene& scene, double dt, Frame& f) {
    place(dt);
    jump_ = false;
    const Voyage& v = trip_;
    const World w = v.centre();
    const Quat q = v.siteRotation(v.time());
    const Vec3 ship = v.toSite(v.ship().pos, v.time());
    f.view = view_;
    f.time = clock_ + 100;
    f.sun = q.unrotate(v.sun());
    f.shadowCentre = ship;
    f.shadowRadius = 48;

    const planet::Air air = worldAir(w, v.altitude());
    const Vec3 wind = q.unrotate(v.surfaceVelocity());
    f.wind = normalize(wind, {0, -1, 0});
    const double pressure = air.pressure / planet::kSeaLevelPressure;
    if (v.leg() != Leg::Lost) scene.show(v.ship(), {ship, q.conj() * v.ship().rot}, pressure, v.legs(), wind, f);
    if (v.boosterGone() && length(v.spent().pos - v.ship().pos) < 60000)
        scene.show(v.spent(), {v.toSite(v.spent().pos, v.time()), q.conj() * v.spent().rot}, pressure, 0, wind, f);

    // Light and shake from the engines
    double brightest = 0;
    for (PlumeItem& p : f.plumes) {
        double power = 0;
        for (const Vector4& j : p.jets) power += j.w * p.size * p.size;
        if (v.hasSite() && v.height() < 80) p.ground = std::max(1.0, v.height() + 1);
        if (power <= brightest) continue;
        brightest = power;
        f.firePos = p.pos + p.rot.rotate({0, -std::min(p.length * 0.22, p.ground * 0.6), 0});
        f.fireColor = Vec3{1.0, 0.58, 0.28} * (power * lerp(6000, 1500, p.spread));
    }
    if (brightest < 0.01 && w != World::Sun && dot(f.sun, normalize(ship + Vec3{0, info(w).radius, 0})) < -0.05 && v.altitude() < info(w).radius) {
        f.firePos = view_.pos;                      // on the night side the crew lights the hull
        f.fireColor = Vec3{1.0, 0.95, 0.86} * (0.6 * std::pow(length(view_.pos - ship), 2));
    }
    else if (brightest < 0.01 && v.leg() >= Leg::Cruise && v.leg() != Leg::Down && !(w == World::Earth && v.altitude() < 9e7)) {
        f.firePos = view_.pos;                      // a little light from our side, as a film crew would add
        f.fireColor = Vec3{0.80, 0.88, 1.0} * ((v.leg() == Leg::Past || v.leg() == Leg::Cruise ? 0.9 : 0.3) * std::pow(length(view_.pos - ship), 2));
    }
    shake_ = 0;
    if (v.hasSite() && v.altitude() < 30000 && std::hypot(view_.pos.x, view_.pos.z) < 60000) {
        // Loose rocks, only the ones near enough to see
        for (const Boulder& b : boulders(w)) {
            const double far = std::hypot(b.x - view_.pos.x, b.z - view_.pos.z) + std::abs(view_.pos.y) * 0.5;
            if (far > b.size * 420 || v.altitude() > 4000) continue;
            DrawItem d;
            d.mesh = &stones_[b.shape];
            d.pos = {b.x, groundHeight(w, b.x, b.z, 0) + b.size * 0.16, b.z};
            d.rot = axisAngle({0, 1, 0}, b.turn) * axisAngle({1, 0, 0}, b.turn * 0.3);
            d.scale = Vec3{0.62, 0.42, 0.52} * b.size;
            f.items.push_back(d);
        }
        robots(f);
        const Eye e = current();
        if (e == Eye::Rover || e == Eye::Drone) {
            f.shadowCentre = e == Eye::Rover ? v.rover().pos : v.drone().pos;
            f.shadowRadius = 26;
        } else if (v.leg() == Leg::Down) { f.shadowCentre = ship + Vec3{0, -6, 0}; f.shadowRadius = 60; }
    }

    // The world we are at, or the Earth's own sky while close to home
    if (w == World::Earth && v.altitude() < 9e7) { f.sun = q.unrotate(v.sun()); return; }
    Planetscape& p = f.world;
    p.on = true;
    p.kind = int(w);
    p.radius = info(w).radius;
    p.axes = q.conj() * worldRotation(w, v.time());
    p.fromSky = q.conj();
    p.exposure = 0.40;
    if (w == World::Mars) {
        p.betaR = {2e-7, 3e-7, 6e-7};
        p.betaO = {0.2e-5, 0.7e-5, 1.5e-5};
        p.betaM = lerp(2.4e-5, 0.8e-5, smoothstep(8000, 90000, length(view_.pos + Vec3{0, p.radius, 0}) - p.radius));   // clearer seen from above
        p.airHeight = 10500; p.airTop = 95000;
        p.dustTint = {1.0, 0.70, 0.44};
        p.ambient = Vec3{0.62, 0.42, 0.27};
        p.ground = {0.44, 0.24, 0.13};
        p.exposure = lerp(0.52, 0.42, smoothstep(5000, 80000, v.altitude()));
    } else {
        p.ground = {0.14, 0.137, 0.13};
        if (w == World::Moon) p.exposure = lerp(0.62, 0.50, smoothstep(5000, 90000, v.altitude()));
        if (w == World::Sun) { p.radius = 6.957e8; p.exposure = 0.42; }
    }
    if (v.hasSite()) {
        ground_.ready();
        p.terrain = ground_.terrain(); p.tracks = ground_.tracks();
        p.top = ground_.top(); p.low = ground_.low();
        p.focus = ground_.focus(); p.tracksAt = ground_.tracksAt();
        const Vec3 at = v.leg() == Leg::Down ? v.ship().groundPos : ship;
        p.ship = {at.x, at.z, blown_};
    }
    const Vec3 here = worldPosition(w, v.time());
    for (int i = 0; i < kWorlds; ++i) {
        const World o = World(i);
        const bool solid = info(w).landable || w == World::Mercury;
        if (o == w && o != World::Sun && solid && v.altitude() < 5 * info(w).radius) continue;      // drawn as the ground
        Planetscape::Globe g;
        g.middle = o == w ? Vec3{0, -info(w).radius, 0} : q.unrotate(worldPosition(o, v.time()) - here) - Vec3{0, info(w).radius, 0};
        g.radius = info(o).radius;
        g.kind = i;
        g.axes = q.conj() * worldRotation(o, v.time());
        p.globes.push_back(g);
    }
    if (v.hasSite()) {
        for (const Grain& g : grains_) {
            Puff s;
            s.pos = g.pos;
            s.size = float(g.size);
            s.alpha = float(g.alpha * smoothstep(0, 0.15, g.age) * (1 - smoothstep(0.35, 1.0, g.age / g.life)));
            s.heat = 0;
            s.seed = float(std::fmod(g.shade * 97.0, 1.0));
            s.shade = float((w == World::Mars ? 0.62 : 0.34) * g.shade);
            f.puffs.push_back(s);
        }
    }
}

// ---- words and map ------------------------------------------------------------------------------------------

void VoyageView::map(Hud& hud) const {
    const float u = float(hud.height) / 1080, size = 330 * u, x0 = float(hud.width) - size - 40 * u, y0 = float(hud.height) - size - 44 * u;
    const World goal = trip_.destination().world;
    const bool moon = goal == World::Moon;
    const double t = trip_.time();
    const Vec3 middle = moon ? worldPosition(World::Earth, t) : Vec3{};
    double reach = moon ? 4.3e8 : 1.6e11;
    if (!moon) reach = std::max(reach, length(worldPosition(goal, t)) * 1.08);
    DrawRectangleRec({x0, y0, size, size}, kPanel);
    auto at = [&](const Vec3& p) { return Vector2{x0 + size / 2 + float((p.x - middle.x) / reach) * size * 0.47f, y0 + size / 2 - float((p.y - middle.y) / reach) * size * 0.47f}; };
    auto inside = [&](Vector2 p) { return p.x > x0 && p.x < x0 + size && p.y > y0 && p.y < y0 + size; };
    auto ring = [&](World w, double year, Color c) {
        Vector2 last{};
        for (int i = 0; i <= 90; ++i) {
            const double s = t + year * i / 90;
            const Vector2 p = at(moon ? worldPosition(w, s) - worldPosition(World::Earth, s) + middle : worldPosition(w, s));
            if (i && inside(p) && inside(last)) DrawLineEx(last, p, 1.2f * u, c);
            last = p;
        }
    };
    if (moon) ring(World::Moon, 27.32 * 86400, Fade(WHITE, 0.22f));
    else for (int i = 1; i < kWorlds; ++i) if (World(i) != World::Moon) {
        const double a = length(worldPosition(World(i), t));
        if (a < reach * 1.1 && (a > reach * 0.12 || World(i) == goal || World(i) == World::Earth)) ring(World(i), 2 * kPi * std::sqrt(a * a * a / info(World::Sun).mu), Fade(WHITE, World(i) == goal ? 0.42f : 0.16f));
    }
    const auto& trail = trip_.trail();
    Vector2 last{};
    for (size_t i = 0; i < trail.size(); ++i) {
        const Vec3 p = trail[i] + middle;
        const Vector2 q = at(p);
        if (i && inside(q) && inside(last)) DrawLineEx(last, q, 2.4f * u, kAccent);
        last = q;
    }
    static const Color colors[] = {{255, 214, 120, 255}, {170, 160, 150, 255}, {240, 214, 160, 255}, {110, 170, 255, 255}, {210, 210, 210, 255}, {255, 120, 80, 255}, {226, 180, 140, 255}, {230, 205, 150, 255}, {160, 225, 230, 255}, {90, 130, 255, 255}};
    for (int i = 0; i < kWorlds; ++i) {
        const World w = World(i);
        if (moon ? w != World::Earth && w != World::Moon : w == World::Moon) continue;
        const Vector2 p = at(worldPosition(w, t));
        if (p.x < x0 || p.x > x0 + size || p.y < y0 || p.y > y0 + size) continue;
        DrawCircleV(p, (i == 0 ? 6.0f : i >= 6 ? 5.0f : 4.0f) * u, colors[i]);
        if (w == goal || w == World::Earth) hud.text(info(w).name, p.x + 9 * u, p.y - 11 * u, 21, kText);
    }
    const Vector2 s = at(worldPosition(trip_.centre(), t) + trip_.ship().pos);
    DrawCircleLines(int(s.x), int(s.y), 8 * u, WHITE);
}

void VoyageView::draw(Hud& hud, bool byHand, bool paused) {
    const float u = float(hud.height) / 1080, left = 48 * u;
    const Voyage& v = trip_;
    const bool down = v.leg() == Leg::Down;
    const std::string where = std::string(v.destination().title);
    hud.text(where, left, 40 * u, 46, kText, true);
    hud.text(std::string(name(v.leg())) + "   " + dateOf(v.time()), left, 92 * u, 28, kDim);
    const std::string pace = paused ? "PAUSED" : warp_ >= 86400 ? print("%.1f days a second", warp_ / 86400) : warp_ >= 3600 ? print("%.1f hours a second", warp_ / 3600) : warp_ > 1.01 ? print("%.0fx speed", warp_) : "";
    if (!pace.empty()) hud.text(pace, left, 126 * u, 26, kAccent, true);

    // What just happened
    if (!v.notes().empty()) {
        const Voyage::Note& n = v.notes().back();
        const double age = (v.time() - n.time) / std::max(1.0, warp_ * 0.8);
        if (age < 7 && !n.text.empty()) hud.text(n.text, float(hud.width) / 2, 60 * u, 40, Fade(kText, float(1 - smoothstep(5.5, 7, age))), true, 0.5f);
    }
    float y = float(hud.height) - 300 * u;
    auto row = [&](const char* label, const std::string& value, Color c = kText) {
        hud.text(label, left + 18 * u, y, 25, kDim);
        hud.text(value, left + 400 * u, y - 2 * u, 30, c, true, 1);
        y += 38 * u;
    };
    const bool driving = down && v.driving;
    DrawRectangleRec({left, y - 16 * u, 420 * u, (driving ? 5.4f : 6.0f) * 38 * u + 22 * u}, kPanel);
    if (driving && v.driving == 1) {
        const Rover& r = v.rover();
        row("Rover speed", print("%.1f m/s", std::abs(r.speed)));
        row("Driven", print("%.0f m", r.travelled));
        row("Battery", print("%.0f%%", r.battery * 100));
        row("Samples", print("%.0f", r.samples));
        row("Wheels", r.grounded ? "On the ground" : "In the air", r.grounded ? kText : kAccent);
    } else if (driving) {
        const Drone& d = v.drone();
        row("Drone speed", print("%.1f m/s", length(d.vel)));
        row("Height", print("%.1f m", d.pos.y - groundHeight(v.centre(), d.pos.x, d.pos.z)));
        row("From the ship", print("%.0f m", length(d.pos - v.ship().groundPos)));
        row("Push", print("%.0f%%", d.power * 60));
        row("Battery", print("%.0f%%", d.battery * 100));
    } else {
        const Vec3 at = v.surfaceVelocity(), up = normalize(v.ship().pos);
        const bool near = v.hasSite();
        const World goal = v.destination().world;
        const double gone = length(worldPosition(v.centre(), v.time()) + v.ship().pos - worldPosition(goal, v.time())) - info(goal).radius;
        if (near) row("Height", distance(std::max(0.0, v.height())));
        else row((std::string("To ") + info(goal).name).c_str(), distance(gone));
        const double speed = length(at);
        row("Speed", speed > 1500 ? print("%.1f km/s", speed / 1000) : print("%.0f m/s", speed));
        if (near) row("Coming down", print("%.1f m/s", std::max(0.0, -dot(at, up))), !down && v.height() < 150 && -dot(at, up) > 5 + v.height() * 0.25 ? kBad : kText);
        else row("Next", v.coasting() < 1e9 && v.coasting() > 0 ? span(v.coasting()) : "Now");
        row("Engines", v.throttle() > 0.01 ? print("%.0f%%", v.throttle() * 100) : "Off", v.throttle() > 0.01 ? kAccent : kText);
        row("Fuel for", print("%.0f m/s", v.deltaV()));
        row("Under way", span(v.elapsed()));
    }
    if (v.coasting() > 3600 || (!v.hasSite() && v.leg() != Leg::Depart && v.leg() != Leg::Waiting)) map(hud);

    if (v.leg() == Leg::Lost) {
        hud.text("SHIP LOST", float(hud.width) / 2, 400 * u, 90, kBad, true, 0.5f);
        hud.text(v.verdict() + " Press R to try again.", float(hud.width) / 2, 500 * u, 36, kText, false, 0.5f);
    }
    std::string help;
    if (driving) help = v.driving == 1 ? "W S drive   A D steer   J next: drone   0 film view" : "W S forward and back   A D turn   Q E sideways   Shift up   Ctrl down   J leave";
    else if (down) help = v.rover().out ? "U drive the rover   J switch robot   1-6 cameras" : "U send out the rover and the drone";
    else if (byHand && v.leg() >= Leg::Entry) help = "W S pitch   A D yaw   Q E roll   Shift Ctrl throttle   X cut   Z full   Y crew flies";
    else help = "F faster   1-4 cameras   0 film view   Y fly it yourself";
    hud.text(help, float(hud.width) / 2, float(hud.height) - 52 * u, 24, Fade(kDim, 0.9f), false, 0.5f);

    if (byHand && v.leg() >= Leg::Entry && v.leg() < Leg::Down) {        // where to point, and the way we slide
        const Quat q = v.siteRotation(v.time());
        const Vec3 p = v.toSite(v.ship().pos, v.time()), vel = q.unrotate(v.surfaceVelocity()), nose = q.unrotate(v.ship().rot.rotate({0, 1, 0}));
        const float cx = float(hud.width) / 2, cy = float(hud.height) - 210 * u, r = 110 * u;
        DrawCircleV({cx, cy}, r, kPanel);
        DrawCircleLines(int(cx), int(cy), r, Fade(WHITE, 0.4f));
        DrawLineEx({cx - r, cy}, {cx + r, cy}, 1, Fade(WHITE, 0.2f));
        DrawLineEx({cx, cy - r}, {cx, cy + r}, 1, Fade(WHITE, 0.2f));
        const Vec3 look = normalize(Vec3{view_.forward.x, 0, view_.forward.z}), side = cross(look, {0, 1, 0});
        auto dot2 = [&](const Vec3& d, double full, Color c, float s) {
            const double a = dot(d, side) / full, b = dot(d, look) / full, l = std::max(1.0, std::hypot(a, b));
            DrawCircleV({cx + float(a / l) * r, cy - float(b / l) * r}, s * u, c);
        };
        dot2(nose, 0.6, WHITE, 9);
        dot2(vel, std::max(20.0, length(vel) * 0.8), kAccent, 7);
        dot2(-p, std::max(200.0, length(p)), Color{122, 222, 160, 255}, 6);
        hud.text("white nose   orange drift   green site", cx, cy + r + 6 * u, 20, kDim, false, 0.5f);
    }
}

}  // namespace salvus
