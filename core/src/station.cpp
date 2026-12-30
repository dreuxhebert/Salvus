// The space station: its orbit, its port, and everything that can touch.
#include "salvus/station.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {

namespace station {

const std::vector<Part>& parts() {
    static const std::vector<Part> list = {
        {{-30, 0, 0}, {23.6, 0, 0}, 2.2},             // the row of modules, port at the front end
        {{-6, 0, -11}, {-6, 0, 11}, 2.2},           // laboratories left and right
        {{-14, 0, 0}, {-14, 9, 0}, 2.2},            // up to the truss
        {{-14, 10.5, -44}, {-14, 10.5, 44}, 2.4},   // the truss that carries the wings
    };
    return list;
}

double rate() {
    const double r = planet::kRadius + kAltitude;
    return std::sqrt(planet::pull(r) / (r * r * r));
}

namespace {
// lookAlong wants the +Y and +Z axes
void face(Station& s) { const Vec3 up = normalize(s.pos), ahead = normalize(reject(s.vel, up)); s.rot = lookAlong(up, cross(ahead, up)); }
}  // namespace

Station later(Station s, double time) {
    coast(s.pos, s.vel, time, 1e30);
    face(s);
    return s;
}

Relative look(const Station& s, const Body& b) {
    Relative out;
    const Vec3 nose = b.pos + b.rot.rotate({0, b.totalLength() - b.cg, 0});
    const Vec3 noseSpeed = b.vel + b.rot.rotate(cross(b.spin, Vec3{0, b.totalLength() - b.cg, 0}));
    const Vec3 turning = s.turning();
    const Vec3 gap = nose - s.pos;
    const Vec3 at = s.rot.unrotate(gap) - kPort, v = s.rot.unrotate(noseSpeed - s.vel - cross(turning, gap));
    out.range = length(at);
    out.rate = out.range > 1e-6 ? dot(at, v) / out.range : v.x;
    out.ahead = at.x;
    out.right = -at.z;
    out.up = at.y;
    out.speed = {-v.z, v.y, v.x};
    // Square on: nose at the port, belly to the planet
    const Vec3 y = s.rot.unrotate(b.rot.rotate({0, 1, 0})), z = s.rot.unrotate(b.rot.rotate({0, 0, 1}));
    out.pitch = std::atan2(y.y, std::hypot(y.x, y.z));
    out.yaw = std::atan2(-y.z, -y.x);
    const Vec3 level = normalize(cross(y, Vec3{0, 1, 0}), Vec3{0, 0, -1});     // to the pilot's right, level
    const Vec3 over = cross(level, y);
    out.roll = std::atan2(dot(-z, level), dot(-z, over));
    const Vec3 w = b.spin - b.rot.unrotate(turning);
    out.spin = {-w.x, w.z, w.y};
    return out;
}

}  // namespace station

// ---- The station in the simulation ---------------------------------------------------------

namespace {
using namespace station;
constexpr double kInsertion = 0.3445;           // rad the ship has gone round the planet from the pad when it reaches orbit
constexpr double kInsertionTime = 520;          // s, when that is
constexpr double kRingReach = 0.35;             // m the ring stands out
constexpr double kPullTime = 480, kHookTime = 270;    // s to pull the ship in with the ring, and to turn the hooks
constexpr double kSpring = 0.12;                // m/s the springs between the two hatches give a leaving ship
constexpr double kUnloading = 5 * 3600;         // s to carry two tonnes over
}  // namespace

// Real launches to a station happen at one exact second: when the base turns through the
// station's orbit, with the station the right distance ahead. The countdown is set to that, so
// here the station is put where it has to be. How far ahead differs from flight to flight.
void Sim::placeStation(uint64_t seed) {
    Rng luck(seed ^ 0x57A7ull);
    station_ = {};
    const Vec3 pad = planet::toInertial({}, 8);
    const Vec3 above = normalize(pad), east = normalize(reject(planet::airVelocity(pad), above));
    const double low = planet::kRadius + 220000, slow = rate(), fast = std::sqrt(planet::pull(low) / (low * low * low));
    const double half = planet::kRadius + 0.5 * (220000 + kAltitude - 10000);
    const double climb = kPi * std::sqrt(half * half * half / planet::pull(half));         // s from one orbit up to the other
    const double wait = luck.range(1700, 3300);                                      // s in the low orbit first
    const double lead = kPi - slow * climb + 70000 / (planet::kRadius + kAltitude) + (fast - slow) * wait;
    const double a = kInsertion + lead - slow * kInsertionTime;
    planet::roundOrbit(above * std::cos(a) + east * std::sin(a), east * std::cos(a) - above * std::sin(a), planet::kRadius + kAltitude, station_.pos, station_.vel);
    stationTime_ = 0;
    moveStation(0);
}

// It falls like everything else. What the thin air takes away the station makes up for by itself.
void Sim::moveStation(double t) {
    station_ = later(station_, t - stationTime_);
    stationTime_ = t;
}

// ---- Touching ---------------------------------------------------------------------------------

namespace {
// Closest points of two line pieces
void closest(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, Vec3& onFirst, Vec3& onSecond) {
    const Vec3 u = b - a, v = d - c, w = a - c;
    const double uu = dot(u, u), uv = dot(u, v), vv = dot(v, v), uw = dot(u, w), vw = dot(v, w), det = uu * vv - uv * uv;
    double s = det > 1e-9 ? clamp((uv * vw - vv * uw) / det, 0, 1) : 0;
    const double t = vv > 1e-9 ? clamp((uv * s + vw) / vv, 0, 1) : 0;
    s = uu > 1e-9 ? clamp((uv * t - uw) / uu, 0, 1) : 0;
    onFirst = a + u * s;
    onSecond = c + v * t;
}
}  // namespace

void Sim::meetStation(Body& b) {
    const Vec3 gap = b.pos - station_.pos;
    if (dot(gap, gap) > 150.0 * 150.0) return;
    const bool whole = b.has(ModuleKind::Ship) && b.has(ModuleKind::Capsule);
    const Vec3 turning = station_.turning();
    auto bump = [&](const Vec3& where, const Vec3& away, double bounce) {
        const Vec3 arm = where - b.pos;
        const Vec3 v = b.vel + cross(b.rot.rotate(b.spin), arm) - station_.vel - cross(turning, where - station_.pos);
        const double into = -dot(v, away);
        if (into <= 0) return 0.0;
        const Vec3 turn = cross(arm, away);
        const double push = (1 + bounce) * into / (1 / b.mass + 1 / kMass + dot(turn, turn) / b.inertiaSide);
        b.vel += away * (push / b.mass);
        b.spin += b.rot.unrotate(turn) * (push / b.inertiaSide);
        ++station_.bumps;
        bumped_ = time_;
        return into;
    };
    auto hurt = [&](double speed, Module& m) {
        if (speed < 0.25) return;
        station_.hull = std::max(0.0, station_.hull - 0.10 * guesses_[Guess::StationHarm] * std::pow(speed, 1.5));
        m.hull -= 0.07 * std::pow(speed, 1.5);
        if (m.kind == ModuleKind::Capsule && speed > 1.5) { systems_.cabinHole += 2e-6 * speed * speed; systems_.holeAt = int(Spot::Hatch); }
        emit(EventType::Damage, b, format("The ship ran into the station at %.1f m/s", speed));
        if (speed > 6) m.hull = 0;
    };

    if (whole) {
        const Relative r = station::look(station_, b);
        const double off = std::hypot(r.right, r.up), reach = station_.ring * kRingReach;
        if (r.ahead <= reach && r.ahead > -1.5 && off < 1.6 && std::hypot(r.pitch, r.yaw) < 0.6) {
            const double into = -r.speed.z, slide = std::hypot(r.speed.x, r.speed.y);
            const bool ready = station_.ring > 0.98 && pressed(Switch::NoseCover);
            const bool fits = off <= kMostOff && slide <= kMostSlide && into >= kSlowest && into <= kFastest && std::hypot(r.pitch, r.yaw) <= kMostTilt &&
                              std::abs(r.roll) <= kMostTilt && std::hypot(r.spin.x, r.spin.y) <= kMostTurn && std::abs(r.spin.z) <= kMostTurn;
            if (ready && fits) {
                station_.link = Link::Captured;
                station_.linkedAt = time_;
                b.status = BodyStatus::Docked;
                emit(EventType::Captured, b, format("Contact and capture at %.2f m/s", into));
                holdDocked(b, time_ + kStep);
                return;
            }
            const Vec3 nose = b.pos + b.rot.rotate({0, b.totalLength() - b.cg, 0});
            const double speed = bump(nose, station_.rot.rotate({1, 0, 0}), 0.45);
            if (speed > 0) {
                emit(EventType::Contact, b, format("Contact at %.2f m/s, but the latches do not catch", speed));
                hurt(speed, b.modules.back());
            }
            return;
        }
    }
    // Anything else that touches is a collision
    const double length_ = b.totalLength();
    const Vec3 tail = station_.rot.unrotate(b.pos + b.rot.rotate({0, -b.cg + 2, 0}) - station_.pos);
    const Vec3 neck = station_.rot.unrotate(b.pos + b.rot.rotate({0, std::max(2.0, length_ - (whole ? 5.0 : 1.0)) - b.cg, 0}) - station_.pos);
    const Vec3 tip = station_.rot.unrotate(b.pos + b.rot.rotate({0, length_ - 1.3 - b.cg, 0}) - station_.pos);
    for (const Part& p : parts()) for (int half = 0; half < 2; ++half) {
        Vec3 mine, theirs;
        closest(half ? neck : tail, half ? tip : neck, p.a, p.b, mine, theirs);
        const Vec3 between = mine - theirs;
        const double radius = half ? 1.2 : b.modules[0].radius, deep = radius + p.radius - length(between);
        if (deep <= 0) continue;
        const Vec3 away = station_.rot.rotate(normalize(between, {1, 0, 0}));
        const double speed = bump(station_.pos + station_.rot.rotate(theirs) + away * p.radius, away, 0.2);
        b.pos += away * deep;
        hurt(speed, half ? b.modules.back() : b.modules[0]);
    }
}

// ---- Docked ---------------------------------------------------------------------------------------

void Sim::holdDocked(Body& b, double t) {
    moveStation(t);
    b.updateMassProperties();
    b.rot = station_.rot * lookAlong({-1, 0, 0}, {0, -1, 0});
    const Vec3 nose = kPort + Vec3{station_.ring * kRingReach, 0, 0};
    const Vec3 at = station_.rot.rotate(nose + Vec3{b.totalLength() - b.cg, 0, 0}), turning = station_.turning();
    b.pos = station_.pos + at;
    b.vel = station_.vel + cross(turning, at);
    b.spin = b.rot.unrotate(turning);
    b.felt = {};
    b.gLoad = b.dynamicPressure = b.heatFlux = b.angleOfAttack = b.mach = 0;
    // Engines and thrusters stay shut, except for what is stuck or torn
    Vec3 force, torque;
    runEngines(b, kNobody, force, torque);
}

void Sim::letGo(Body& b) {
    b.vel += station_.rot.rotate({1, 0, 0}) * kSpring;
    b.status = BodyStatus::Flying;
    b.prevPos = b.pos; b.prevRot = b.rot;
    station_.link = Link::Free;
    station_.linkedAt = time_;
    station_.tight = false;
    emit(EventType::Undocked, b, "Undocked");
    strikeDuring(Stage::Leaving);
}

void Sim::updateLink(Body& b) {
    Station& s = station_;
    const bool closed = pressed(Switch::DockingHooks), out = pressed(Switch::DockingRing);
    if (s.link == Link::Captured) {
        if (!out) s.ring = std::max(0.0, s.ring - kStep / kPullTime);       // the ring folds in and takes the ship along
        s.hooks = closed && s.ring <= 0 ? std::min(1.0, s.hooks + kStep / kHookTime) : std::max(0.0, s.hooks - kStep / kHookTime);
        if (s.hooks >= 1) {
            s.link = Link::Hooked;
            s.linkedAt = time_;
            emit(EventType::HooksClosed, b, "All twelve hooks are closed. Docked");
        }
    } else if (s.link == Link::Hooked) {
        if (!closed && !s.hatchOpen) s.hooks -= kStep / kHookTime;
        else s.hooks = std::min(1.0, s.hooks + kStep / kHookTime);
        if (s.hooks <= 0) { s.hooks = 0; letGo(b); return; }
    }
    const bool open = pressed(Switch::Hatch) && s.tight && s.link == Link::Hooked;
    if (open != s.hatchOpen) {
        s.hatchOpen = open;
        if (open) strikeDuring(Stage::Visiting);
        emit(open ? EventType::HatchOpen : EventType::HatchShut, b, open ? "Hatch open" : "Hatch shut");
    }
    if (s.hatchOpen && s.unloaded < 1) {
        // Nobody carries boxes while an alarm sounds
        if (!panel_.ringing_) {
            s.unloaded += kStep / kUnloading;
            b.modules[size_t(b.find(ModuleKind::Ship))].dryMass -= kSupplies * kStep / kUnloading;
        }
        if (s.unloaded >= 1) { s.unloaded = 1; emit(EventType::Unloaded, b, "The last of the supplies is on the station"); }
    }
}

void Sim::shelter(Who who) {
    if (!station_.hatchOpen || station_.crewInside) return;
    press(Switch::Hatch, false, who);
    station_.hatchOpen = false;
    station_.crewInside = true;
    if (const Body* b = crewBody()) emit(EventType::HatchShut, *b, "The crew is on the station, and the hatch is shut");
}

}  // namespace salvus
