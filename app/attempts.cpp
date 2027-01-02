#include "attempts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include "salvus/design.hpp"

namespace salvus {
namespace {
constexpr double kHold = 3.5;                          // s to look at the result before the next save
constexpr int kSmoking = 10;                           // rockets with smoke of their own: the nearest
constexpr Color kGood{98, 225, 140, 255}, kBad{255, 92, 80, 255}, kAir{255, 255, 255, 255}, kText{240, 243, 247, 255}, kDim{184, 193, 204, 255};
const Vec3 kPad = planet::kLandingSite;

Vec3 v3(const float* p) { return {p[0], p[1], p[2]}; }

// 1234567 -> "1,234,567"
std::string commas(double v) {
    std::string s = std::to_string((long long)std::llround(v));
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return s;
}
std::string trained(double seconds) {
    char s[48];
    if (seconds < 5400) std::snprintf(s, sizeof s, "%.0f min of training", seconds / 60);
    else std::snprintf(s, sizeof s, "%.1f hours of training", seconds / 3600);
    return s;
}
}  // namespace

bool Attempts::load(const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "Could not open " + path; return false; }
    auto read = [&](void* to, size_t bytes) { in.read(static_cast<char*>(to), std::streamsize(bytes)); return bool(in); };
    char magic[16];
    int32_t head[3];
    float gap = 0;
    const bool known = read(magic, 16) && !std::memcmp(magic, "SALVUS-ATTEMPTS1", 16) && read(head, sizeof head) && read(&gap, 4);
    if (!known || head[0] < 1 || head[0] > 1000 || head[1] < 1 || head[1] > 1000 || head[2] != int(sizeof(Pose) / 4) || !(gap > 0.01f && gap < 10)) {
        error = path + " is not a recording that this version can show. Make a new one with train/watch_all.py";
        return false;
    }
    std::vector<Round> all;
    for (int r = 0; r < head[0]; ++r) {
        Round o;
        double d[3];
        int32_t moments = 0;
        bool ok = read(d, sizeof d) && read(&moments, 4) && moments >= 2 && moments < 20000;
        if (ok) {
            o.decisions = d[0]; o.flown = d[1]; o.seconds = d[2]; o.moments = moments;
            o.ends.resize(size_t(head[1]));
            ok = read(o.ends.data(), o.ends.size() * sizeof(End));
        }
        if (ok) { o.poses.resize(size_t(moments) * size_t(head[1])); ok = read(o.poses.data(), o.poses.size() * sizeof(Pose)); }
        if (!ok) { error = path + " is cut off. Make a new one with train/watch_all.py"; return false; }
        for (const End& e : o.ends) { o.landed += e.landed > 0.5f; o.last = std::max(o.last, double(e.time)); }
        all.push_back(std::move(o));
    }
    rounds_ = std::move(all);
    rockets_ = head[1];
    gap_ = gap;
    model_ = {};
    model_.modules = {salvus::build(landingBooster())};
    if (!far_.vertexCount && IsWindowReady()) {
        const Paint white{{222, 222, 222, 255}, 0.0f, 0.34f, kHull}, black{{24, 24, 25, 255}, 0.05f, 0.40f, kHull};
        MeshBuilder b;
        b.revolve({{2.9f, 0.35f}, {3.14f, 0.35f}, {3.16f, 3.2f}, {3.0f, 4.2f}}, black, {}, 20);
        b.revolve({{3.0f, 4.2f}, {3.0f, 39.6f}}, white, {}, 20);
        b.revolve({{3.02f, 39.6f}, {3.02f, 44.0f}, {2.8f, 44.0f}, {0, 43.0f}}, black, {}, 20);
        b.revolve({{0, 0.9f}, {3.0f, 0.9f}}, black, {}, 20);
        for (int i = 0; i < 4; ++i) { const double a = kPi / 4 + i * kPi / 2; const Vec3 out{std::cos(a), 0, std::sin(a)}; b.wing({{0, 0.3, 9.6, 0.62}, {3.2, -0.55, 2.3, 0.30}}, out * 2.95, out, black); }
        far_ = b.upload();
        b.box({1.25, 0, 0}, {1.25, 1.0, 0.09}, black);
        fin_ = b.upload();
    }
    return true;
}

double Attempts::length() const { double s = 0; for (const Round& r : rounds_) s += r.last + kHold; return s; }

void Attempts::go(int round) {
    round_ = clamp(round, 0, int(rounds_.size()) - 1);
    ++number_;
    time_ = 0;
    smoke_.clear(); blasts_.clear(); events_.clear();
    legs_.assign(size_t(rockets_), 0);
    over_.assign(size_t(rockets_), false);
    blast_ = 0;
    cut_ = true;
    best_ = 0;
    for (int i = 0; i < rockets_; ++i) if (now().ends[size_t(i)].score > now().ends[size_t(best_)].score) best_ = i;
    place();
}

// Between two moments it follows the curve that fits both places and both speeds
Body Attempts::at(const Round& r, int rocket, double time) const {
    const End& e = r.ends[size_t(rocket)];
    const double t = clamp(time, 0, double(e.time));
    const int last = r.moments - 1, i = std::min(int(t / gap_), last - 1);
    const Pose &a = r.poses[size_t(i) * size_t(rockets_) + size_t(rocket)], &b = r.poses[size_t(i + 1) * size_t(rockets_) + size_t(rocket)];
    const double h = std::max(1e-3, std::min(double(i + 1) * gap_, double(e.time)) - i * double(gap_)), k = clamp((t - i * double(gap_)) / h, 0, 1);
    const Vec3 p0 = v3(a.pos), p1 = v3(b.pos), v0 = v3(a.vel) * h, v1 = (b.state == 1 ? Vec3{} : v3(b.vel)) * h;
    const double k2 = k * k, k3 = k2 * k;
    Body o = model_;
    o.id = rocket + 1;
    o.pos = p0 * (2 * k3 - 3 * k2 + 1) + v0 * (k3 - 2 * k2 + k) + p1 * (3 * k2 - 2 * k3) + v1 * (k3 - k2);
    o.vel = lerp(v3(a.vel), v3(b.vel), k);
    o.rot = normalize(nlerp(Quat{a.rot[3], a.rot[0], a.rot[1], a.rot[2]}, Quat{b.rot[3], b.rot[0], b.rot[1], b.rot[2]}, k));
    o.cg = lerp(double(a.cg), double(b.cg), k);
    Module& m = o.modules[0];
    for (size_t n = 0; n < std::min<size_t>(9, m.engines.size()); ++n) m.engines[n].throttle = lerp(double(a.engines[n]), double(b.engines[n]), k);
    for (Engine& n : m.engines) { n.gimbalX = lerp(double(a.bell[0]), double(b.bell[0]), k); n.gimbalZ = lerp(double(a.bell[1]), double(b.bell[1]), k); }
    for (size_t n = 0; n < std::min<size_t>(4, m.vanes.size()); ++n) m.vanes[n].deflection = lerp(double(a.fins[n]), double(b.fins[n]), k);
    m.legsDeployed = a.legs > 0.5f;
    m.fire = a.fire;
    m.prop = a.fuel;
    o.status = BodyStatus::Flying;
    if (time >= e.time) {
        o.status = b.state == 2 || e.landed < 0.5f ? BodyStatus::Destroyed : BodyStatus::Landed;
        for (Engine& n : m.engines) n.throttle = 0;
        if (o.status == BodyStatus::Landed) o.vel = {};
    }
    return o;
}
Vec3 Attempts::where(int rocket, double time) const { return at(now(), rocket, time).pos + kPad; }

// Puts all rockets where they are now
void Attempts::place() {
    bodies_.resize(size_t(rockets_));
    spots_.resize(size_t(rockets_));
    const Quat g = planet::groundRotation(time_);
    for (int i = 0; i < rockets_; ++i) {
        Body b = at(now(), i, time_);
        spots_[size_t(i)] = b.pos + kPad;
        b.pos = planet::toInertial(spots_[size_t(i)], time_);
        b.vel = planet::airVelocity(b.pos) + g.rotate(b.vel);
        b.rot = normalize(g * b.rot);
        b.prevPos = b.pos; b.prevRot = b.rot;
        bodies_[size_t(i)] = std::move(b);
    }
}

void Attempts::pass(double real) {
    if (!on_ || paused_) return;
    const double dt = real * speed_;
    clock_ += dt;
    time_ += dt;
    if (time_ > now().last + kHold && round_ + 1 < int(rounds_.size())) { go(round_ + 1); return; }
    place();
    for (int i = 0; i < rockets_; ++i) {
        const size_t n = size_t(i);
        const Body& b = bodies_[n];
        legs_[n] = clamp(legs_[n] + (b.modules[0].legsDeployed ? dt / 1.6 : -dt), 0, 1);
        if (over_[n] || time_ < now().ends[n].time) continue;
        over_[n] = true;
        const bool stands = b.status == BodyStatus::Landed;
        Event e;
        e.time = time_;
        e.type = stands ? EventType::Touchdown : EventType::Explosion;
        e.pos = spots_[n] - Vec3{0, stands ? b.cg : 0.6 * b.cg, 0};
        e.vel = stands ? Vec3{} : Vec3{0, 2, 0};
        e.size = 7e8;
        events_.push_back(e);
        blasts_.burst(e, clamp(14.0 / rockets_, 0.12, 1));        // a hundred full explosions would be too much for any computer
        if (!stands) { blast_ = std::max(blast_, 0.2); blastAt_ = e.pos; }
    }
    blast_ *= std::exp(-dt * 1.7);
    // Smoke for those the camera sees best
    std::vector<std::pair<double, size_t>> order;
    for (size_t i = 0; i < bodies_.size(); ++i) if (bodies_[i].active()) order.push_back({salvus::length(spots_[i] - view_.pos), i});
    std::sort(order.begin(), order.end());
    near_.clear();
    for (size_t i = 0; i < std::min<size_t>(kSmoking, order.size()); ++i) near_.push_back(bodies_[order[i].second]);
    Seen s = seen();
    s.bodies = &near_;
    smoke_.update(dt);
    smoke_.follow(s, dt);
    blasts_.update(dt);
}

Seen Attempts::seen() const {
    Seen s;
    s.bodies = &bodies_; s.events = &events_; s.time = time_;
    s.pad = {1e7, 0, 0};                       // nothing here starts from a launch mount
    s.wet = 1e9;
    return s;
}

void Attempts::keys(const std::function<bool(int)>& hit) {
    if (hit(KEY_SPACE)) paused_ = !paused_;
    if (hit(KEY_RIGHT) && round_ + 1 < int(rounds_.size())) go(round_ + 1);
    if (hit(KEY_LEFT)) go(time_ > 2 ? round_ : round_ - 1);
    if (hit(KEY_R)) go(0);
    if (hit(KEY_PERIOD)) speed_ = std::min(4.0, speed_ * 2);
    if (hit(KEY_COMMA)) speed_ = std::max(0.125, speed_ / 2);
    const Eye was = eye;
    for (int i = 0; i < int(Eye::Count); ++i) if (hit(KEY_ONE + i)) eye = Eye(i);
    if (hit(KEY_V)) eye = Eye((int(eye) + 1) % int(Eye::Count));
    cut_ = cut_ || was != eye;
}

// ---- The picture -----------------------------------------------------------------------------------

void Attempts::build(Scene& scene, double dt, Frame& f) {
    // Look at the middle of them all, and stand back far enough to see most of them
    Vec3 middle;
    for (const Vec3& p : spots_) middle += p;
    middle = middle / double(rockets_);
    if (eye == Eye::Ride) middle = spots_[size_t(best_)];
    double spread = 0;
    for (const Vec3& p : spots_) spread += dot(p - middle, p - middle);
    spread = std::sqrt(spread / rockets_);
    const double wanted = eye == Eye::Ride ? 75 : clamp(140 + 1.9 * spread, 190, 1500);
    if (cut_) { size_ = wanted; focus_ = middle; }
    else { size_ += (wanted - size_) * std::min(1.0, dt * 1.4); focus_ += (middle - focus_) * (eye == Eye::Ride ? 1.0 : std::min(1.0, dt * 9)); }
    cut_ = false;
    View v;
    const Vec3 aim = focus_ + Vec3{0, eye == Eye::Around ? -0.06 * size_ : 4, 0};       // leaves room for the numbers below
    if (eye == Eye::Ground) {
        v.pos = kPad + Vec3{-150, 3, 175};
        const double d = salvus::length(aim - v.pos);
        v.forward = (aim - v.pos) / d;
        v.fov = clamp(2 * std::atan(0.62 * size_ / d) / kDeg * zoom_, 6, 75);
    } else {
        const double yaw = yaw_ + 0.5 * std::sin(0.05 * clock_), d = size_ * zoom_;
        v.pos = aim + Vec3{std::cos(pitch_) * std::sin(yaw), std::sin(pitch_), -std::cos(pitch_) * std::cos(yaw)} * d;
        v.pos.y = std::max(v.pos.y, 2.0);
        v.forward = normalize(aim - v.pos);
        v.fov = 45;
    }
    view_ = v;
    f.view = v;
    f.time = time_;
    f.base = kPad;
    scene.place(v, f);
    f.wind = {0, -1, 0};
    f.shadowCentre = {focus_.x, std::min(focus_.y, 60.0), focus_.z};
    f.shadowRadius = clamp(size_ * 0.6, 60, 260);

    double brightest = 0;
    for (int i = 0; i < rockets_; ++i) {
        const size_t n = size_t(i);
        const Body& b = bodies_[n];
        const Vec3 foot = spots_[n] - Vec3{0, spots_[n].y, 0};
        if (b.status == BodyStatus::Destroyed) {               // a burnt spot where it came down
            if (spots_[n].y > 120) continue;
            DrawItem d;
            d.mesh = &scene.models().ball;
            d.pos = foot;
            const double r = 5.5 + 1.5 * std::sin(i * 2.4);
            d.scale = {r, 0.12, r};
            d.tint = {0.015, 0.013, 0.012}; d.tinted = 0.97;
            d.castsShadow = false;
            f.items.push_back(d);
            continue;
        }
        const Module& m = b.modules[0];
        const Quat rot = normalize(planet::groundRotation(time_).conj() * b.rot);
        auto at = [&](const Vec3& q) { return spots_[n] + rot.rotate(q - Vec3{0, b.cg, 0}); };
        const double away = salvus::length(spots_[n] - v.pos) * v.fov / 45;
        const bool close = away < 190;
        DrawItem d;
        d.mesh = close ? &scene.models().booster : &far_;
        d.pos = at({});
        d.rot = rot;
        d.soot = 0.45;
        f.items.push_back(d);
        if (away < 900) {
            DrawItem part = d;
            part.soot = 0;
            part.mesh = &scene.models().shipLeg;
            const double s = smoothstep(0, 1, legs_[n]);
            if (s > 0.01 || close) for (int k = 0; k < 4; ++k) {              // folded up along the hull, swinging down and out
                const double a = k * kPi / 2;
                part.pos = at({2.95 * std::cos(a), 1.55, 2.95 * std::sin(a)});
                part.rot = rot * axisAngle({0, 1, 0}, -a) * axisAngle({0, 0, 1}, -lerp(1, 146, s) * kDeg);
                f.items.push_back(part);
            }
            part.mesh = &fin_;
            for (const Vane& w : m.vanes) {
                part.pos = at({2.95 * std::cos(w.angle), w.y, 2.95 * std::sin(w.angle)});
                part.rot = rot * axisAngle({0, 1, 0}, -w.angle) * axisAngle({1, 0, 0}, w.deflection * Vane::kTravel);
                f.items.push_back(part);
            }
        }
        const Engine& e0 = m.engines[0];
        const Quat swing = axisAngle({1, 0, 0}, e0.gimbalZ) * axisAngle({0, 0, 1}, -e0.gimbalX);
        if (close) for (const Engine& e : m.engines) {
            DrawItem bell;
            bell.mesh = &scene.models().boosterBell;
            bell.pos = at({e.pos.x, 1, e.pos.z}) + (rot * swing).rotate({0, -1.35, 0});
            bell.rot = rot * swing;
            bell.throttle = e.throttle;
            f.items.push_back(bell);
        }
        PlumeItem p;
        double power = 0;
        for (const Engine& e : m.engines) if (e.throttle > 0.02) { p.jets.push_back({float(e.pos.x), 0, float(e.pos.z), float(e.throttle)}); power += e.throttle; }
        if (p.jets.empty()) continue;
        p.pos = at({0, -0.35, 0});
        p.rot = rot * swing;
        p.size = 0.62;
        p.length = 16 + 16.5 * std::sqrt(power);
        const double high = std::max(0.0, p.pos.y);
        if (high < p.length) p.ground = high;
        f.plumes.push_back(p);
        const double near = 1 + away / 200, light = power / (near * near);
        if (light > brightest) {
            brightest = light;
            f.firePos = p.pos + p.rot.rotate({0, -p.length * 0.22, 0});
            f.fireColor = Vec3{1.0, 0.58, 0.28} * (power * 0.384 * 6000);
        }
    }
    if (blast_ > 0.05) { f.firePos = blastAt_; f.fireColor = Vec3{1.0, 0.6, 0.28} * (blast_ * 400000); }
    smoke_.collect(f, 0, &scene.models().panel, &scene.models().rock, &scene.models().tile);
    blasts_.collect(f, 0, &scene.models().panel, &scene.models().rock, &scene.models().tile);
}

Rectangle Attempts::bar(int i, const Hud& hud) const {
    const float u = float(hud.height) / 1080, n = float(rounds_.size()), wide = std::min(1000 * u, float(hud.width) * 0.55f), each = std::min(wide / n, 92 * u);
    return {float(hud.width) / 2 - each * n / 2 + each * float(i), float(hud.height) - 156 * u, each, 112 * u};
}
void Attempts::click(Vector2 at, const Hud& hud) {
    for (int i = 0; i < int(rounds_.size()); ++i) if (CheckCollisionPointRec(at, bar(i, hud))) { go(i); return; }
}

void Attempts::draw(Hud& hud, bool words) {
    const float u = float(hud.height) / 1080, W = float(hud.width), H = float(hud.height);
    // The path of every rocket so far: white in the air, green once it stands, red once it is gone
    const Vec3 right = normalize(cross(view_.forward, view_.up)), up = cross(right, view_.forward);
    const double tall = std::tan(view_.fov * kDeg / 2), wide = tall * W / H;
    auto screen = [&](const Vec3& p, Vector2& o) {
        const Vec3 d = p - view_.pos;
        const double z = dot(d, view_.forward);
        if (z < 2) return false;
        o = {float(W / 2 * (1 + dot(d, right) / (z * wide))), float(H / 2 * (1 - dot(d, up) / (z * tall)))};
        return std::abs(o.x) < 20 * W && std::abs(o.y) < 20 * H;
    };
    const Round& r = now();
    for (int i = 0; i < rockets_; ++i) {
        const End& e = r.ends[size_t(i)];
        const double until = std::min(time_, double(e.time));
        const bool done = time_ >= e.time;
        const Color c = !done ? kAir : e.landed > 0.5f ? kGood : kBad;
        const float alpha = !done ? 0.20f : e.landed > 0.5f ? 0.55f : 0.30f;
        Vector2 a{}, b{};
        bool had = screen(v3(r.poses[size_t(i)].pos) + kPad, a);
        for (int k = 1;; ++k) {
            const double t = k * double(gap_);
            const bool last = t >= until;
            const Vec3 p = last ? spots_[size_t(i)] : v3(r.poses[size_t(k) * size_t(rockets_) + size_t(i)].pos) + kPad;
            const bool has = screen(p, b);
            if (had && has) DrawLineEx(a, b, 1.8f * u, Fade(c, alpha));
            a = b; had = has;
            if (last) break;
        }
    }
    if (!words) return;

    int stand = 0, gone = 0;
    for (int i = 0; i < rockets_; ++i) if (over_[size_t(i)]) ++(r.ends[size_t(i)].landed > 0.5f ? stand : gone);
    const float left = 48 * u;
    hud.text(r.decisions < 1 ? "Its very first tries" : "After " + commas(r.flown) + " practice landings", left, 38 * u, 54, kText, true);
    hud.text(r.decisions < 1 ? "It has learned nothing yet" : trained(r.seconds), left, 98 * u, 30, kDim);
    auto count = [&](float y, int n, const char* what, Color c) {
        hud.text(std::to_string(n), W - 190 * u, y * u, 54, c, true, 1);
        hud.text(what, W - 176 * u, (y + 18) * u, 30, kText);
    };
    count(36, stand, "landed", kGood);
    count(94, gone, "crashed", kBad);
    count(152, rockets_ - stand - gone, "in the air", kText);
    if (paused_ || speed_ != 1) { char s[24]; std::snprintf(s, sizeof s, "%gx speed", speed_); hud.text(paused_ ? "PAUSED" : s, left, 138 * u, 26, kDim, true); }

    // How many landed from each save: fills up as they are shown
    for (int i = 0; i < int(rounds_.size()); ++i) {
        const Rectangle a = bar(i, hud);
        const float pad = std::min(6 * u, a.width * 0.12f), full = a.height - 34 * u;
        const bool current = i == round_;
        const float share = i < round_ ? float(rounds_[size_t(i)].landed) / float(rockets_) : current ? float(stand) / float(rockets_) : 0;
        DrawRectangleRec({a.x + pad, a.y, a.width - 2 * pad, full}, Fade(BLACK, current ? 0.50f : 0.32f));
        DrawRectangleRec({a.x + pad, a.y + full * (1 - share), a.width - 2 * pad, full * share}, Fade(kGood, current ? 1.0f : 0.65f));
        if (current) DrawRectangleLinesEx({a.x + pad, a.y, a.width - 2 * pad, full}, 2 * u, kText);
        if (i <= round_) hud.text(std::to_string(int(std::lround(share * 100))) + "%", a.x + a.width / 2, a.y + full + 4 * u, a.width > 60 * u ? 26.0f : 18.0f, current ? kText : kDim, current, 0.5f);
    }
    hud.text("Landed, from its first save to its newest", W / 2, H - 42 * u, 22, kDim, false, 0.5f);
}

}  // namespace salvus
