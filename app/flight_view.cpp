#include "flight_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include "raymath.h"

namespace salvus {
using namespace rocket;
using namespace look;
namespace {
constexpr double kStep = TestFlight::kStep;
constexpr int kSpeeds[] = {0, 1, 3, 10, 30};
double heightOf(const Vec3& p) { return length(p + Vec3{0, planet::kRadius, 0}) - planet::kRadius; }
Vec3 upOf(const Vec3& p) { return normalize(p + Vec3{0, planet::kRadius, 0}); }
Vec3 flameColor(Fluid f) {                     // against the flame the other flights draw
    switch (f) {
        case Fluid::Kerosene: return {1.35, 1.15, 0.80};      // bright with glowing soot
        case Fluid::Hydrogen: return {0.20, 0.34, 0.85};      // water vapour: hardly there, pale blue
        default: return {1, 1, 1.05};
    }
}
std::string clockText(double t) {
    char s[32];
    const int a = int(std::floor(std::abs(t) + (t < 0 ? 0.999 : 0)));
    std::snprintf(s, sizeof s, "T%c%d:%02d", t < 0 ? '-' : '+', a / 60, a % 60);
    return s;
}
// Up to nine jets stand in for any number of them: each takes the middle of the ones nearest to it
std::vector<Vector4> gather(const std::vector<Vector4>& all, double& grow) {
    grow = 1;
    if (all.size() <= 9) return all;
    std::vector<Vector4> mid{all[0]};
    while (mid.size() < 9) {
        size_t far = 0; float most = -1;
        for (size_t i = 0; i < all.size(); ++i) { float d = 1e9f; for (const Vector4& m : mid) d = std::min(d, std::hypot(all[i].x - m.x, all[i].z - m.z)); if (d > most) { most = d; far = i; } }
        mid.push_back(all[far]);
    }
    for (int round = 0; round < 6; ++round) {
        std::vector<Vector4> sum(9, Vector4{0, 0, 0, 0});
        std::vector<int> n(9, 0);
        for (const Vector4& a : all) {
            size_t best = 0; float d = 1e9f;
            for (size_t k = 0; k < 9; ++k) if (const float q = std::hypot(a.x - mid[k].x, a.z - mid[k].z); q < d) { d = q; best = k; }
            sum[best].x += a.x; sum[best].z += a.z; sum[best].w += a.w; ++n[best];
        }
        for (size_t k = 0; k < 9; ++k) if (n[k]) mid[k] = {sum[k].x / float(n[k]), 0, sum[k].z / float(n[k]), sum[k].w / float(n[k])};
    }
    grow = std::sqrt(double(all.size()) / 9);
    return mid;
}
}  // namespace

void FlightView::start(const Rocket& r, const Report& report, uint64_t seed, const RocketModel& model) {
    ++number_;
    flight_ = std::make_unique<TestFlight>(r, report, seed);
    // The same flight once ahead, to know when to slow down for something worth seeing
    marks_.clear(); drops_.clear();
    TestFlight ahead(r, report, seed);
    double left = 6;
    while (ahead.time() < 2400 && left > 0) { ahead.step(); if (ahead.ending().over) left -= kStep; }
    for (const Event& e : ahead.events()) if (!e.text.empty()) { marks_.push_back(e.time); if (e.type == EventType::Staging) drops_.push_back(e.time - TestFlight::kCountdown); }
    endsAt_ = ahead.ending().over ? ahead.ending().time : 1e9;
    if (ahead.ending().over) marks_.push_back(endsAt_ + TestFlight::kCountdown);
    owed_ = over_ = blast_ = 0; seen_ = 0; paused_ = false; speed_ = 0; said_.clear(); saidAt_ = -100;
    particles_.clear();
    vents_ = model.vents();
    mount_ = model.mount();
    rim_ = (r.parts.empty() ? 2 : r.parts.back().d / 2) * 1.45 + 1.6;
    watch_ = 0; viewed_ = -1; size_ = 0; jump_ = {}; ghost_ = kPad;
    eye = Eye::Auto; last_ = {Eye::Count, 0}; yaw_ = 3.72; pitch_ = 0.12; zoom_ = 1;
}

double FlightView::warp() const {
    if (!flight_) return 1;
    if (speed_) return kSpeeds[speed_];
    const double t = flight_->time(), T = flight_->clock();
    const int s = flight_->steered();
    if (s < 0 || T < 16) return 1;
    const double h = planet::altitude(flight_->bodies()[size_t(s)].pos);
    if (flight_->ending().over) return !flight_->ending().ok && over_ > 9 && flight_->pieces()[size_t(s)].home && h > 60 ? (h > 9000 ? 20 : 10) : 1;
    double w = h < 14000 ? 2 : h < 60000 ? 5 : 16;
    for (double m : marks_) { if (m > t) { w = std::min(w, std::max(1.0, (m - t - 2) / 1.6)); break; } if (t - m < 4) w = 1; }
    return w;
}

void FlightView::pass(double dt) {
    clock_ += dt;
    if (!flight_ || paused_) return;
    if (flight_->ending().over) over_ += dt;
    owed_ += dt * warp();
    while (owed_ >= kStep) {
        flight_->step();
        owed_ -= kStep;
        for (; seen_ < flight_->events().size(); ++seen_) {
            const Event& e = flight_->events()[seen_];
            particles_.burst(e);
            if (e.type == EventType::Explosion) { blastPos_ = e.pos; blast_ = std::min(1.0, std::cbrt(e.size / 2e10)); }
            if (!e.text.empty()) { said_ = e.text; saidAt_ = clock_; }
        }
        follow(kStep);
        blast_ *= std::exp(-kStep * 1.7);
        particles_.update(kStep);
        particles_.follow(seen(), kStep);
        for (const TestFlight::Piece& p : flight_->pieces()) if (p.fuse >= 0) owed_ = std::min(owed_, 0.5);      // no rushing past a blast
    }
}
// Which piece to look at: the one that is still flying, then whatever is left of it
void FlightView::follow(double dt) {
    const auto& bodies = flight_->bodies();
    int next = flight_->steered();
    if (next < 0) {
        next = watch_;
        if (bodies[watched()].status == BodyStatus::Destroyed) {
            double near = 4000;
            for (size_t i = 0; i < bodies.size(); ++i) {
                const double d = length(bodies[i].pos - planet::toInertial(ghost_, flight_->time()));
                if (bodies[i].status != BodyStatus::Destroyed && d < near) { near = d; next = int(i); }
            }
        }
    }
    watch_ = next;
    const Body& b = bodies[watched()];
    if (b.status != BodyStatus::Destroyed) {
        ghost_ = planet::toGround(b.pos, flight_->time());
        ghostVel_ = planet::groundRotation(flight_->time()).conj().rotate(b.vel - planet::airVelocity(b.pos)) * 0.75;
    } else {                                                // nothing left: go on with the fire, which the air slows down
        const double air = planet::atmosphere(heightOf(ghost_)).density / 1.225;
        ghostVel_ *= std::exp(-(0.15 + 2.1 * std::min(1.0, air * 2)) * dt);
        ghost_ += ghostVel_ * dt;
    }
}
void FlightView::runTo(double T) { while (flight_ && flight_->clock() < T && !flight_->ending().over) { owed_ = 0; const int was = speed_; speed_ = 1; pass(kStep * 1.001); speed_ = was; } }

Seen FlightView::seen() const {
    Seen s;
    s.bodies = &flight_->bodies(); s.events = &flight_->events(); s.time = flight_->time();
    s.pad = kPad; s.mountHeight = mount_ + 0.2; s.mountRadius = rim_; s.wet = TestFlight::kCountdown - 5;
    s.vents = vents_;
    s.lost = flight_->ending().over && !flight_->ending().ok;
    return s;
}

void FlightView::look(double dx, double dy) {
    if (eye == Eye::Auto || eye == Eye::Pad) eye = Eye::Follow;
    yaw_ -= dx; pitch_ = clamp(pitch_ + dy, -1.4, 1.5);
}
void FlightView::keys(const std::function<bool(int)>& hit) {
    if (hit(KEY_SPACE)) paused_ = !paused_;
    if (hit(KEY_F)) speed_ = (speed_ + 1) % int(std::size(kSpeeds));
    if (hit(KEY_V) || hit(KEY_TAB)) eye = Eye((int(eye) + 1) % int(Eye::Count));
    if (hit(KEY_ONE)) eye = Eye::Auto;
    if (hit(KEY_TWO)) eye = Eye::Follow;
    if (hit(KEY_THREE)) eye = Eye::Pad;
    if (hit(KEY_FOUR)) eye = Eye::Onboard;
    if (hit(KEY_X)) loads_ = !loads_;
}

Pose FlightView::poseOf(size_t i) const {
    const Body& b = flight_->bodies()[i];
    const double blend = clamp(owed_ / kStep, 0, 1), t = flight_->time() - kStep * (1 - blend);
    return {planet::toGround(lerp(b.prevPos, b.pos, blend), t), normalize(planet::groundRotation(t).conj() * nlerp(b.prevRot, b.rot, blend))};
}

FlightView::Shot FlightView::current() const {
    if (eye != Eye::Auto) return {eye, 0};
    const double T = flight_->clock();
    if (flight_->ending().over && !flight_->ending().ok) return flight_->ending().time < 25 && over_ < 4 ? Shot{Eye::Pad, 2} : Shot{Eye::Follow, 9};       // from far enough away to see it happen
    if (T < -4.2) return {Eye::Follow, 1};
    if (T < 1.2) return {Eye::Pad, 1};                     // close to the engines
    if (T < 15) return {Eye::Pad, 0};
    for (double d : drops_) if (T > d - 4 && T < d + 2.4) return {Eye::Onboard, 1};
    return {Eye::Follow, 2};
}

View FlightView::camera(double dt) {
    const Shot shot = current();
    const bool cut = shot.eye != last_.eye || shot.variant != last_.variant;
    last_ = shot;
    const size_t at = watched();
    const TestFlight::Piece& p = flight_->pieces()[at];
    const Body& b = flight_->bodies()[at];
    const Report& R = flight_->report();
    const Pose pose = poseOf(at);
    const double base = R.parts[size_t(p.last)].y0, len = R.parts[size_t(p.first)].y1 - base;
    const Vec3 real = b.status == BodyStatus::Destroyed ? ghost_ : pose.pos + pose.rot.rotate({0, len / 2 - b.cg, 0});
    // From one piece to the next without a jerk
    if (viewed_ >= 0 && viewed_ != watch_) { jump_ = length(seenAt_ - real) < 400 ? seenAt_ - real : Vec3{}; }
    viewed_ = watch_;
    jump_ *= std::exp(-dt * 2.2);
    const Vec3 mid = real + jump_, up = upOf(mid);
    seenAt_ = mid;
    View v;
    v.up = up;
    const Vec3 north = normalize(reject(Vec3{0, 0, -1}, up), {1, 0, 0}), east = cross(north, up);
    if (shot.eye == Eye::Onboard) {
        // Bolted to the hull, looking back along it
        const bool below = shot.variant == 1;
        const int host = below ? p.last : p.first;
        int i = host;
        while (i > p.first && below && R.parts[size_t(i)].stage == R.parts[size_t(p.last)].stage) --i;      // on the stage above the one that is about to go
        const Built& o = R.parts[size_t(i)];
        const double a = 0.9, y = lerp(o.y0, o.y1, below ? 0.35 : 0.2), r = o.R + 0.35 + o.R * 0.18;
        const Vec3 out{std::cos(a), 0, std::sin(a)};
        v.pos = pose.pos + pose.rot.rotate(out * r + Vec3{0, y - base - b.cg, 0});
        v.forward = normalize(pose.rot.rotate(Vec3{0, -1, 0} - out * 0.16));
        v.up = pose.rot.rotate(out);
        v.fov = clamp(78 / zoom_, 20, 100);
        v.ear = Ear::Hull;
    } else if (shot.eye == Eye::Pad) {
        const double tall = R.height + mount_;
        // South of the pad: the wind blows the smoke the other way, and the sea is behind the rocket
        const Vec3 stand = shot.variant == 1 ? kPad + Vec3{0.10, 0, 0.995} * (rim_ * 2.2 + 34) + Vec3{0, 5, 0} : shot.variant == 2 ? kPad + Vec3{-0.45, 0, 0.893} * std::max(460.0, tall * 7) + Vec3{0, 26, 0} : kPad + Vec3{-0.28, 0, 0.96} * std::max(125.0, tall * 2.5) + Vec3{0, 3, 0};
        const Vec3 target = shot.variant == 1 ? pose.pos + pose.rot.rotate({0, -b.cg + len * 0.10, 0}) : mid;
        const double d = std::max(1.0, length(target - stand));
        v.pos = stand;
        v.forward = (target - stand) / d;
        v.up = {0, 1, 0};
        v.fov = shot.variant == 1 ? 50 : clamp(2 * std::atan(len * (shot.variant == 0 && flight_->clock() < 6 ? 0.95 : 0.8) / d) / kDeg, 0.8, 58) / zoom_;
        if (shot.variant == 2) v.fov = clamp(2 * std::atan(tall * 1.5 / d) / kDeg, 6, 60);
        v.fov = clamp(v.fov, 0.4, 75);
    } else {
        const double drift = eye == Eye::Auto ? 0.3 * std::sin(clock_ * 0.05) : 0;
        const double T = flight_->clock();
        double yaw = yaw_ + drift, pitch = pitch_;
        if (shot.variant == 1) { yaw = 3.72 + drift; pitch = 0.10; }
        if (eye == Eye::Auto && T > 0) yaw -= 1.15 * smoothstep(50, 110, T);        // from the shore round to the sunny side
        double wanted = std::max(len, 9 * b.modules[0].radius);
        if (shot.variant == 9 && !p.home) wanted = std::max(wanted, 60.0);      // room for the fire
        size_ = cut || size_ <= 0 ? wanted : size_ + (wanted - size_) * std::min(1.0, dt * 1.6);
        const double size = size_;
        double d = size * (p.home ? 3.4 : 1.65) * zoom_ * (T > 0 && !p.home ? 1.15 : 1.0) + 4;
        if (p.chute > 0.1) d = std::max(d, 95 * zoom_);
        const Vec3 aim = p.chute > 0.1 ? mid + up * 22 : mid;
        const Vec3 dir = east * (std::cos(pitch) * std::sin(yaw)) + north * (std::cos(pitch) * std::cos(yaw)) + up * std::sin(pitch);
        v.pos = aim + dir * d;
        const double low = heightOf(v.pos);
        if (low < 1.6) v.pos += upOf(v.pos) * (1.6 - low);
        v.forward = normalize(aim - v.pos);
        // Above the card that says how it ended
        if (flight_->ending().over) v.forward = normalize(v.forward - normalize(reject(up, v.forward)) * (0.11 * smoothstep(0.5, 3, over_)));
        v.fov = 42;
    }
    const double k = shake_ * (shot.eye == Eye::Onboard ? 0.5 : 1.0);
    if (k > 0.002) {                                       // the ground and the camera tremble
        const double q = clock_;
        v.forward = normalize(v.forward + normalize(cross(v.forward, v.up)) * (0.0032 * k * (std::sin(q * 61) + std::sin(q * 97 + 1)) * v.fov / 45) + v.up * (0.0036 * k * (std::sin(q * 71 + 2) + std::sin(q * 113)) * v.fov / 45));
    }
    return v;
}

void FlightView::flames(Frame& f) const {
    const auto& pieces = flight_->pieces();
    const Report& R = flight_->report();
    for (size_t i = 0; i < pieces.size(); ++i) {
        const TestFlight::Piece& p = pieces[i];
        const Body& b = flight_->bodies()[i];
        if (b.status == BodyStatus::Destroyed) continue;
        const Pose pose = poseOf(i);
        const double origin = R.parts[size_t(p.last)].y0 + b.cg, pressure = planet::atmosphere(heightOf(pose.pos)).pressure / planet::kSeaLevelPressure;
        const double spread = clamp(1 - std::pow(pressure, 0.22), 0, 1);
        auto at = [&](const Vec3& q) { return pose.pos + pose.rot.rotate(q - Vec3{0, origin, 0} - p.off); };
        std::vector<std::pair<int, const TestFlight::Side*>> bays;
        for (int part = p.first; part <= p.last; ++part) bays.push_back({part, nullptr});
        for (const TestFlight::Side& s : p.sides) for (int part = s.first; part <= s.last; ++part) bays.push_back({part, &s});
        for (const auto& [part, side] : bays) {                 // one flame for each engine bay
            const Vec3 foot = side ? Vec3{side->foot.x, 0, side->foot.z} : Vec3{};
            std::vector<Vector4> jets;
            double lx = 0, lz = 0, thrust = 0, y = 0;
            int leaning = 0;
            const rocket::Engine& e = R.parts[size_t(part)].e;
            for (const TestFlight::Motor& m : p.motors) if (m.part == part && m.throttle > 0.02) {
                jets.push_back({float(m.pos.x - foot.x), 0, float(m.pos.z - foot.z), float(m.throttle)});
                thrust += m.throttle * e.vac; y = m.pos.y;
                if (!m.fixed) { lx += m.leanX; lz += m.leanZ; ++leaning; }
            }
            if (jets.empty()) continue;
            if (leaning) { lx /= leaning; lz /= leaning; }
            double grow = 1;
            PlumeItem q;
            q.jets = gather(jets, grow);
            q.size = e.d / 2 * 0.95 * grow;
            q.spread = spread;
            q.length = (14 * std::min(q.size, 2.0) / 0.62 + 49.5 * std::sqrt(thrust / 12.2e6)) * (1 + 1.3 * spread);
            q.rot = pose.rot * (side ? fromTo({0, 1, 0}, side->up) : Quat{}) * axisAngle({1, 0, 0}, lz) * axisAngle({0, 0, 1}, -lx);
            q.pos = at(foot + Vec3{0, y, 0});
            q.color = flameColor(e.fuel);
            f.plumes.push_back(q);
        }
        // Thrusters: those that push it up together, the others one by one
        std::vector<Vector4> down;
        double y = 0, size = 0.1;
        int shown = 0;
        for (const TestFlight::Puffer& j : p.jets) {
            if (j.use < 0.04) continue;
            const Thruster& t = thrusterOf(flight_->rocket().parts[size_t(j.part)]);
            if (j.push.y > 0.5) { down.push_back({float(j.pos.x), 0, float(j.pos.z), float(j.use)}); y = j.pos.y - t.len / 2; size = t.d / 2; continue; }
            if (++shown > 28) continue;
            PlumeItem q;
            q.size = std::max(0.05, t.d / 2);
            q.pos = at(j.pos - j.push * (q.size * 2.2 + 0.1));
            q.rot = lookAlong(pose.rot.rotate(j.push), pose.rot.rotate(anyPerpendicular(j.push)));
            q.jets = {{0, 0, 0, float(0.12 + 0.35 * j.use)}};
            q.spread = 0.35 + 0.35 * clamp(1 - pressure, 0, 1);
            q.length = q.size * 24;
            q.color = {0.6, 0.75, 1.1};
            f.plumes.push_back(q);
        }
        if (!down.empty()) {
            double grow = 1;
            PlumeItem q;
            q.jets = gather(down, grow);
            for (Vector4& j : q.jets) j.w *= 0.5f;
            q.size = size * grow; q.pos = at({0, y, 0}); q.rot = pose.rot; q.spread = spread; q.length = size * 34 * (1 + spread); q.color = {0.6, 0.75, 1.1};
            f.plumes.push_back(q);
        }
        if (p.retro > 0) for (int part = p.first; part <= p.last; ++part) if (flight_->rocket().parts[size_t(part)].kind == Kind::Separator) {
            const Built& o = R.parts[size_t(part)];
            const double L = o.y1 - o.y0, w = clamp(0.05 * o.R, 0.05, 0.25);
            PlumeItem q;
            q.rot = pose.rot * axisAngle({1, 0, 0}, kPi);
            q.pos = at({0, o.y0 + L * 0.62 + w * 2.2, 0});
            for (int k = 0; k < 4; ++k) { const double a = kPi / 4 + k * kPi / 2, r = lerp(o.R, o.top, 0.4) + w * 1.2; q.jets.push_back({float(r * std::cos(a)), 0, float(-r * std::sin(a)), 0.8f}); }
            q.size = w; q.spread = spread; q.length = w * 60;
            f.plumes.push_back(q);
            break;
        }
        if (p.escape > 0) {
            const Part& c = flight_->rocket().parts[size_t(p.first)];
            PlumeItem q;
            q.rot = pose.rot;
            q.pos = at({0, R.parts[size_t(p.first)].y0 + c.L * 0.05, 0});
            for (int k = 0; k < 4; ++k) { const double a = kPi / 4 + k * kPi / 2; q.jets.push_back({float(c.d / 2 * std::cos(a)), 0, float(c.d / 2 * std::sin(a)), 1}); }
            q.size = 0.1 * c.d / 2; q.spread = spread; q.length = 18 * std::sqrt(c.escapePush / 560) * (1 + spread);
            f.plumes.push_back(q);
        }
    }
}

void FlightView::chutes(const Scene& scene, Frame& f) const {
    for (size_t i = 0; i < flight_->pieces().size(); ++i) {
        const TestFlight::Piece& p = flight_->pieces()[i];
        const Body& b = flight_->bodies()[i];
        if (p.chute <= 0 || !b.active()) continue;
        const Pose pose = poseOf(i);
        const Part& c = flight_->rocket().parts[size_t(p.first)];
        const Vec3 wind = planet::groundRotation(flight_->time()).unrotate(b.vel - planet::airVelocity(b.pos));
        const Vec3 back = normalize(-wind, upOf(pose.pos)), e1 = anyPerpendicular(back), e2 = cross(back, e1);
        const int n = std::max(1, int(c.chutes));
        for (int k = 0; k < n; ++k) {
            const double a = 2 * kPi * k / n + 0.4, full = c.chuteD * 0.36;
            const double r = full * (0.12 + 0.88 * p.chute * (0.97 + 0.03 * std::sin(flight_->time() * 3 + k)));
            const Vec3 lean = normalize(back + (e1 * std::cos(a) + e2 * std::sin(a)) * (n > 1 ? 0.13 * std::sqrt(double(n)) * 1.6 * p.chute : 0.0));
            const double line = full * 3;
            DrawItem d;
            const Vec3 top = pose.pos + pose.rot.rotate({0, c.L - b.cg, 0});
            d.pos = top + lean * line; d.rot = lookAlong(lean, e1);
            d.mesh = &scene.models().canopy; d.scale = {r, r * lerp(2.2, 1.0, p.chute), r};
            f.items.push_back(d);
            d.mesh = &scene.models().lines; d.scale = {r, line / 3, r};
            f.items.push_back(d);
        }
    }
}

void FlightView::build(Scene& scene, RocketModel& model, double dt, Frame& f) {
    f.view = camera(dt);
    f.base = kPad;
    const double blend = clamp(owed_ / kStep, 0, 1);
    f.time = flight_->time() - kStep * (1 - blend);
    scene.place(f.view, f);
    const double camAlt = heightOf(f.view.pos);
    const Report& R = flight_->report();
    const size_t main = size_t(std::max(0, flight_->steered()));
    if (heightOf(f.view.pos) < 60000) model.addPad(f, smoothstep(-7.5, -3.5, flight_->clock()));
    for (size_t i = 0; i < flight_->pieces().size(); ++i) {
        const TestFlight::Piece& p = flight_->pieces()[i];
        const Body& b = flight_->bodies()[i];
        if (b.status == BodyStatus::Destroyed) continue;
        const Pose pose = poseOf(i);
        if (i == main) {
            f.wind = normalize(planet::groundRotation(f.time).unrotate(b.vel - planet::airVelocity(b.pos)));
            f.shadowCentre = pose.pos;
            f.shadowRadius = std::max(30.0, b.modules[0].length * 0.62);
        }
        const double glow = b.heatFlux > 60000 && b.active() ? clamp((b.heatFlux - 60000) / 420000, 0, 1) : 0;
        const double warm = 1 - smoothstep(60, 300, flight_->clock());
        model.add(f, {pose.pos - pose.rot.rotate(p.off), pose.rot}, R.parts[size_t(p.last)].y0 + b.cg, p.first, p.last, p.motors, 0, [&](int part, DrawItem& d) {
            const Part& q = flight_->rocket().parts[size_t(part)];
            const Built& o = R.parts[size_t(part)];
            d.heat = flight_->heat(part);
            d.plasma = std::pow(glow, 1.3) * 1.4;
            if (q.kind == Kind::Tank && q.fluid != Fluid::Kerosene && o.cap > 0) d.frost = smoothstep(0.02, 0.25, flight_->fuel(part) / o.cap) * warm;
            if (q.kind == Kind::Engines && o.stage == 1) d.soot = 0.6 * smoothstep(0, 120, flight_->clock());
            const double strain = flight_->strain(part);
            if (loads_) { d.tint = RocketModel::color(1 / std::max(0.05, strain)); d.tinted = 0.85; }
            else if (flight_->ending().part == part && flight_->ending().over && !flight_->ending().ok) { d.tint = {0.7, 0.05, 0.03}; d.tinted = 0.35; }
        }, &p.sides);
    }
    flames(f);
    chutes(scene, f);
    double brightest = 0;
    for (const PlumeItem& p : f.plumes) {
        double power = 0;
        for (const Vector4& j : p.jets) power += double(j.w) * p.size * p.size;
        power *= (p.color.x + p.color.y) / 2;
        if (power <= brightest) continue;
        brightest = power;
        f.firePos = p.pos + p.rot.rotate({0, -p.length * 0.22, 0});
        f.fireColor = Vec3{1.0 * p.color.x, 0.58 * p.color.y, 0.28 * p.color.z} * (std::min(power, 9.0) * lerp(6000, 900, p.spread) * (0.94 + 0.06 * std::sin(f.time * 61) * std::sin(f.time * 37)));
    }
    if (blast_ > 0.02) { f.firePos = blastPos_; f.fireColor = Vec3{1.0, 0.6, 0.28} * (blast_ * 400000); }
    if (camAlt < 600 && length(f.shadowCentre - kPad) < 260) { const double tall = R.height + mount_; f.shadowCentre = kPad + Vec3{0, tall * 0.45, 0}; f.shadowRadius = std::max(34.0, tall * 0.75); }
    if (f.view.ear == Ear::Hull) f.shadowCentre = f.view.pos + f.view.forward * 20;
    shake_ = brightest > 0 ? clamp(std::min(brightest, 9.0) / 3.6 * 90 / (length(f.firePos - f.view.pos) + 60), 0, 1.2) * std::min(1.0, planet::atmosphere(camAlt).density + 0.08) : 0;
    shake_ = std::min(1.6, shake_ + blast_ * clamp(600 / (length(blastPos_ - f.view.pos) + 100), 0, 1.5));
    if (paused_) shake_ = 0;
    particles_.collect(f, kStep * (1 - blend), &scene.models().panel, &scene.models().rock, &scene.models().tile);
}

// ---- Words and numbers -----------------------------------------------------------------------------

FlightView::Wish FlightView::draw(Ui& ui) {
    const TestFlight& F = *flight_;
    const Report& R = F.report();
    const int s = F.steered();
    const size_t at = watched();
    const Body& b = F.bodies()[at];
    const TestFlight::Piece& p = F.pieces()[at];
    Wish wish = Wish::None;
    const float W = ui.width();

    // Top left: where it is
    const Ui::Box left{24, 24, 352, 306};
    ui.area(left); ui.rect(left, kPanel, 10);
    ui.text(ui.cut(F.rocket().name, 23, 310), 44, 38, 23, kDim);
    ui.text(clockText(F.clock()), 44, 60, 56, kText, true);
    const Vec3 v = b.vel - planet::airVelocity(b.pos);
    const double h = std::max(0.0, planet::altitude(b.pos) - (p.home ? 0 : mount_ + b.cg)), speed = b.status == BodyStatus::Clamped || b.atRest() ? 0 : h > 60000 ? length(b.vel) : length(v);
    auto row = [&](float y, const char* name, const std::string& value, const std::string& more, const char* hint, Color c = kText) {
        ui.text(name, 44, y + 3, 21, kDim);
        ui.text(value, 236, y, 26, c, true, 1);
        ui.text(more, 246, y + 4, 19, kFaint);
        ui.hint({40, y, 330, 30}, hint);
    };
    row(128, "Height", h < 9995 ? whole(h) + " m" : tenth(h / 1000) + " km", h > 100000 ? "space" : "", "How far up it is. Space starts at about 100 km.");
    row(162, "Speed", whole(speed * 3.6) + " km/h", whole(speed) + " m/s", "To stay up there it has to go sideways at about 28,000 km/h, 7.8 km every second. Most of the fuel goes into that, not into height.");
    row(196, "Push felt", tenth(std::max(0.0, b.gLoad)) + " g", "", "What the crew feels. 1 g is normal weight, at 4 g everybody weighs four times as much.");
    row(230, "Air push", tenth(b.dynamicPressure / 1000) + " kPa", b.mach > 0.2 && h < 60000 ? "Mach " + tenth(b.mach) : "", "How hard the air presses against the front. It is worst about a minute after liftoff, then the air gets thin.");
    double most = 0;
    int hard = -1;
    for (int k = p.first; k <= p.last; ++k) if (F.strain(k) > most) { most = F.strain(k); hard = k; }
    for (const TestFlight::Side& a : p.sides) for (int k = a.first; k <= a.last; ++k) if (F.strain(k) > most) { most = F.strain(k); hard = k; }
    const Color sc = most > 0.92 ? kBad : most > 0.72 ? kWarn : kGood;
    ui.text(hard >= 0 ? ui.cut("Works hardest: " + F.rocket().parts[size_t(hard)].name, 19, 250) : "Walls", 44, 268, 19, kDim);
    ui.text(whole(std::min(9.99, most) * 100) + "%", 356, 267, 20, sc, true, 1);
    ui.rect({44, 296, 312, 7}, kLine, 3);
    ui.rect({44, 296, float(312 * clamp(most, 0, 1)), 7}, sc, 3);
    ui.hint({40, 264, 330, 44}, "The wall that is closest to giving way, and how much of its strength it is using. At 100% it breaks.");

    // Top right: stages
    float y = 24;
    const float rx = W - 24 - 300;
    const int stages = int(R.stages.size());
    const Ui::Box right{rx, y, 300, float(22 + stages * 78)};
    ui.area(right); ui.rect(right, kPanel, 10);
    for (int n = stages - 1; n >= 0; --n) {
        double have = 0, full = 0;
        int runs = 0, all = 0;
        bool gone = true;
        for (size_t i = 0; i < R.parts.size(); ++i) if (R.parts[i].stage == n + 1) { have += F.fuel(int(i)); full += R.parts[i].prop; if (s >= 0 && int(i) >= p.first && int(i) <= p.last) gone = false; }
        for (const TestFlight::Piece& q : F.pieces()) for (const TestFlight::Motor& m : q.motors) if (R.parts[size_t(m.part)].stage == n + 1) { ++all; runs += m.throttle > 0.02; }
        const bool active = n == F.stage() && !gone;
        ui.text("Stage " + std::to_string(n + 1), rx + 20, y + 14, 22, gone ? kFaint : kText, active);
        ui.text(gone ? (F.ending().over && !F.ending().ok ? "lost" : "dropped") : runs ? std::to_string(runs) + " of " + std::to_string(all) + " engines on" : all ? "engines off" : "", rx + 280, y + 16, 19, runs && !gone ? kWarn : kFaint, false, 1);
        ui.rect({rx + 20, y + 46, 260, 9}, kLine, 4);
        if (full > 0) ui.rect({rx + 20, y + 46, float(260 * clamp(have / full, 0, 1)), 9}, gone ? kFaint : active ? kBlue : Color{140, 150, 162, 255}, 4);
        ui.text(full > 0 ? weight(have) + " of fuel and oxygen" : "", rx + 20, y + 60, 17, kFaint);
        y += 78;
    }

    // What just happened
    const double ago = clock_ - saidAt_;
    if (!said_.empty() && ago < 4.5 && !F.ending().over) {
        const float a = float(smoothstep(0, 0.25, ago) * (1 - smoothstep(3.7, 4.5, ago))), wide = ui.wide(said_, 34, true);
        ui.rect({W / 2 - wide / 2 - 26, 40, wide + 52, 58}, Fade(kPanel, 0.88f * a), 10);
        ui.text(said_, W / 2, 50, 34, Fade(kText, a), true, 0.5f);
    }

    // Controls
    const float cw = 1010, cx = W / 2 - cw / 2, cy = 1080 - 78;
    const Ui::Box bar{cx, cy, cw, 56};
    ui.area(bar); ui.rect(bar, kPanel, 10);
    if (ui.button({cx + 8, cy + 8, 96, 40}, paused_ ? "Play" : "Pause")) paused_ = !paused_;
    ui.hint({cx + 8, cy + 8, 96, 40}, "Space");
    speed_ = ui.choice({cx + 112, cy + 8, 300, 40}, {"Auto", "1x", "3x", "10x", "30x"}, speed_);
    ui.hint({cx + 112, cy + 8, 300, 40}, "How fast time passes. Auto slows down for everything worth seeing. F switches.");
    eye = Eye(ui.choice({cx + 420, cy + 8, 330, 40}, {"Auto", "Follow", "Ground", "On board"}, int(eye)));
    ui.hint({cx + 420, cy + 8, 330, 40}, "Where you watch from. Drag to look around, scroll to zoom. V switches.");
    if (ui.button({cx + 758, cy + 8, 90, 40}, "Loads", loads_ ? Ui::Style::Main : Ui::Style::Plain)) loads_ = !loads_;
    ui.hint({cx + 758, cy + 8, 90, 40}, "Paint every part by how hard it is working: blue and green have room to spare, amber is close, red breaks.");
    if (ui.button({cx + 856, cy + 8, 146, 40}, "Back to building")) wish = Wish::Back;

    // How it ended
    if (F.ending().over && over_ > (F.ending().ok ? 0.8 : 2.4)) {
        const TestFlight::Ending& e = F.ending();
        const float w = 640, x = W / 2 - w / 2;
        const float th = ui.paragraph(e.text, 0, 0, 23, w - 64, BLANK), chh = e.crew.empty() ? 0 : ui.paragraph(e.crew, 0, 0, 23, w - 64, BLANK) + 14;
        const Ui::Box card{x, 0, w, 88 + th + chh + 84};
        const Ui::Box c{x, 1080 - 104 - card.h, w, card.h};
        ui.area(c); ui.rect(c, kPanel, 12);
        ui.rect({c.x, c.y, 6, c.h}, e.ok ? kGood : kBad, 3);
        ui.text(ui.cut(e.title, 38, w - 60, true), c.x + 32, c.y + 24, 38, e.ok ? kGood : kText, true);
        ui.paragraph(e.text, c.x + 32, c.y + 74, 23, w - 64, kText);
        if (!e.crew.empty()) ui.paragraph(e.crew, c.x + 32, c.y + 88 + th, 23, w - 64, kDim);
        float bx = c.x + 32;
        const float by = c.y + c.h - 62;
        if (!e.ok && e.part >= 0) { if (ui.button({bx, by, 190, 44}, e.fix.what != Fix::None ? label(e.fix.what) : "Show me the part", Ui::Style::Main)) wish = Wish::Fix; bx += 202; }
        if (ui.button({bx, by, 130, 44}, "Fly again", e.ok ? Ui::Style::Main : Ui::Style::Plain)) wish = Wish::Again;
        if (ui.button({bx + 142, by, 180, 44}, "Back to building")) wish = Wish::Back;
    }
    return wish;
}

}  // namespace salvus
