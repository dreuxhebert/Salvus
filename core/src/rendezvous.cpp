// Catching the station, docking with it, and leaving again. The plan follows the one real crew
// ships use today: circle below to catch up, climb in two steps to orbits just under the station's,
// stop 400 m below it, fly round to 220 m in front of the port, stop once more at 20 m, and touch
// at less than walking pace. Every stop needs a go.
#include <algorithm>
#include "internal.hpp"
#include "salvus/autopilot.hpp"

namespace salvus {
namespace {
constexpr double kFirstBelow = 10000, kFirstBehind = 70000;      // m, where the climb ends
constexpr double kSecondBelow = 2500, kSecondBehind = 15000;
constexpr double kTransferAt = 45000, kApproachAt = 7500;        // m behind the station when those burns are due
constexpr double kBelow = 400, kAheadOfPort = 220, kShortOf = 20;    // m, the three stops
constexpr double kDragArea = 90;                                 // Cd * A along the way, nose or tail first
constexpr double kJetsOnly = 4;                                  // m/s: smaller burns are left to the thrusters

double whim(double t, int salt) {
    Rng r(uint64_t(t * 50) * 6007 + uint64_t(salt) * 98321 + 11);
    r.next();
    return r.uniform();
}

// Fly on without engines, for `time` seconds.
void coast(Vec3& r, Vec3& v, double time, double mass) {
    const int n = std::max(1, int(std::ceil(std::abs(time) / 20)));
    const double h = time / n;
    auto pull = [&](const Vec3& p, const Vec3& u) {
        const Vec3 wind = u - planet::airVelocity(p);
        return planet::gravity(p) - wind * (0.5 * planet::atmosphere(planet::altitude(p)).density * kDragArea / mass * length(wind));
    };
    for (int i = 0; i < n; ++i) {
        const Vec3 a1 = pull(r, v), v2 = v + a1 * (h / 2), a2 = pull(r + v * (h / 2), v2), v3 = v + a2 * (h / 2),
                   a3 = pull(r + v2 * (h / 2), v3), v4 = v + a3 * h, a4 = pull(r + v3 * h, v4);
        r += (v + 2 * v2 + 2 * v3 + v4) * (h / 6);
        v += (a1 + 2 * a2 + 2 * a3 + a4) * (h / 6);
    }
}

// The station some time from now. It keeps to its round orbit.
Station later(Station s, double time) {
    const Quat turn = axisAngle(s.rot.rotate({0, 0, -1}), station::rate() * time);
    s.pos = turn.rotate(s.pos);
    s.vel = turn.rotate(s.vel);
    s.rot = normalize(turn * s.rot);
    return s;
}
}  // namespace

Autopilot::Near Autopilot::nearStation(const Station& s, const Vec3& pos, const Vec3& vel) {
    const Vec3 ahead = s.rot.rotate({1, 0, 0}), up = s.rot.rotate({0, 1, 0}), right = s.rot.rotate({0, 0, 1});
    const double R = length(s.pos), r = length(pos);
    const Vec3 out = pos / r, along = normalize(cross(out, right));
    return {{std::atan2(dot(pos, ahead), dot(pos, up)) * R, r - R, dot(pos, right)},
            {(dot(vel, along) / r - station::rate()) * R, dot(vel, out), dot(vel, right)}};
}

void Autopilot::go(const Sim& sim, Leg leg, Phase phase) {
    trip_.leg = leg;
    trip_.since = sim.time();
    trip_.corrected = trip_.planned = false;
    trip_.nextPlan = 0;
    trip_.steadyFor = 0;
    trip_.pulseEnd = {};
    if (phase_ != phase) enter(sim, phase);
}

// The change of speed that brings a ship from here to `target` (seen from the station) at `arrive`.
// Hill's equations give the correction, a flight in the head shows how much is still missing.
Vec3 Autopilot::aimAt(const Sim& sim, Vec3 pos, Vec3 vel, double t, double arrive, const Vec3& target, Vec3* speedThere) const {
    const double T = arrive - t, n = station::rate(), s = std::sin(n * T), c = std::cos(n * T), mass = sim.seen(kStack)->mass;
    const Station there = later(*sim.station(), arrive - sim.time());
    // (along, up) reached per m/s given (along, up)
    const double xx = 4 * s / n - 3 * T, xy = 2 / n * (c - 1), yx = 2 / n * (1 - c), yy = s / n, det = xx * yy - xy * yx;
    const Vec3 start = vel, right = there.rot.rotate({0, 0, 1}), up = normalize(pos), along = normalize(cross(up, right));
    for (int i = 0; i < 6; ++i) {
        Vec3 p = pos, v = vel;
        coast(p, v, T, mass);
        const Near end = nearStation(there, p, v);
        if (speedThere) *speedThere = end.vel;
        const Vec3 miss = target - end.pos;
        if (length(miss) < 0.5) break;
        const double a = (miss.x * yy - miss.y * xy) / det, u = (miss.y * xx - miss.x * yx) / det;
        const double side = std::abs(s) > 0.15 ? miss.z * n / s : 0;       // half way round nothing can be done about that
        const double k = std::min(1.0, 150 / std::max(1.0, std::hypot(a, u)));
        vel += (along * a + up * u + right * clamp(side, -30, 30)) * k;
    }
    return vel - start;
}

// ---- Burns -------------------------------------------------------------------------------------

void Autopilot::planBurn(const Sim& sim, const Body& b, const std::string& name, double when, const Vec3& speed) {
    (void)sim;
    burn_ = {};
    burn_.name = name;
    burn_.wanted = length(speed);
    burn_.direction = normalize(speed);
    burn_.engines = burn_.wanted > kJetsOnly;
    const double push = burn_.engines ? (burn_.wanted > 25 ? 200000 : 80000) : 8000;
    burn_.time = when - 0.5 * burn_.wanted * b.mass / push;
    trip_.left = speed;
    trip_.cutAt = 0;
    trip_.planned = true;
}

// Turn, light, watch the accelerometer, cut, and tidy up the rest with the thrusters.
bool Autopilot::flyBurn(const Sim& sim, const Body& b, Command& c) {
    const double t = sim.time();
    if (burn_.over) return true;
    if (burn_.engines && t > burn_.time - 150) {
        c.nose = burn_.direction;
        c.follow = {};
    }
    if (t < burn_.time) return false;
    const Vec3 nose = b.rot.rotate({0, 1, 0});
    if (!burn_.burning) {
        if (burn_.engines && angleBetween(nose, burn_.direction) > 3 * kDeg && t < burn_.time + 60) return false;
        burn_.burning = true;
    }
    trip_.left -= b.rot.rotate(b.felt) * (planet::kG0 * Sim::kStep);
    burn_.done = burn_.wanted - dot(trip_.left, burn_.direction);
    const double rest = dot(trip_.left, burn_.direction);
    if (burn_.engines && trip_.cutAt == 0) {
        const Module& ship = b.modules[0];
        double mains = 0, backups = 0, burning = 0;
        for (const Engine& e : ship.engines) {
            (e.group == EngineGroup::Main ? mains : backups) += e.maxThrust(0);
            burning += 0.5 * e.throttle * e.throttle * e.maxThrust(0) / 2.2;        // what still comes after the cut
        }
        const bool big = burn_.wanted > 25;
        c.useMain = (big && mains > 0) || backups <= 0;
        c.useLanding = !c.useMain;
        c.thrust = clamp(b.mass * rest / 5, c.useMain ? 170000 : 76000, c.useMain ? 500000 : 200000);
        if (rest <= burning / b.mass || t > burn_.time + 400) trip_.cutAt = t;
    }
    if (burn_.engines && trip_.cutAt == 0) return false;
    c.thrust = 0;
    if (burn_.engines && t < trip_.cutAt + 2) return false;
    const bool enough = length(trip_.left) < 0.012 || t > (burn_.engines ? trip_.cutAt + 60 : burn_.time + 400);
    if (!enough) c.shove = normalize(trip_.left) * std::min(0.3, length(trip_.left) / Sim::kStep);
    burn_.over = enough;
    burn_.burning = !enough;
    return enough;
}

// A person did not fly the burn, or not well enough to go on from. Plan it again from where the ship is now.
void Autopilot::burnMissed(const Sim& sim, const Trip& before, Phase phase) {
    trip_ = before;
    phase_ = phase;
    trip_.planned = false;
    trip_.nextPlan = 0;
    burn_ = {};
    switch (trip_.leg) {
        case Leg::WaitBoost: trip_.corrected = false; break;
        case Leg::Climb: case Leg::Transfer: case Leg::Approach:
            if (!trip_.corrected) trip_.corrected = true;                  // the small one half way: the next burn makes up for it
            else trip_.arrive = sim.time() + 200;
            break;
        case Leg::Clear: if (const Body* b = sim.seen(kStack)) depart(sim, *b); break;
        default: break;
    }
}

// The long climb can start at any moment, but only one of them is cheap. Fly it in the head for
// many starting times and take the one that needs the least fuel.
void Autopilot::planBoost(const Sim& sim, const Body& b) {
    const double t = sim.time(), n = station::rate(), climb = 0.47 * 2 * kPi / n * 0.985;
    double best = 1e18, when = 0;
    Vec3 pos = b.pos, vel = b.vel, change;
    double at = t + 240;
    coast(pos, vel, 240, b.mass);
    const Near now = nearStation(later(*sim.station(), 240), pos, vel);
    // Along the orbit the gap closes by so much a second. Only look around the time when it is right.
    const double closing = std::max(50.0, now.vel.x), wanted = -(climb * 1.5 * n * 0.5 * (-now.pos.y + kFirstBelow) + kFirstBehind);
    double behind = now.pos.x;
    if (behind > 0) behind -= 2 * kPi * length(sim.station()->pos);
    const double guess = std::max(0.0, (wanted - behind) / closing - 500);
    coast(pos, vel, guess, b.mass);
    at += guess;
    for (int i = 0; i < 26; ++i) {
        Vec3 there;
        const Vec3 dv = aimAt(sim, pos, vel, at, at + climb, {-kFirstBehind, -kFirstBelow, 0}, &there);
        const double cost = length(dv) + std::hypot(there.x - 1.5 * n * kFirstBelow, there.y);
        if (cost < best) { best = cost; when = at; change = dv; }
        coast(pos, vel, 40, b.mass);
        at += 40;
    }
    trip_.arrive = when + climb;
    planBurn(sim, b, "Boost", when, change);
}

// ---- Hands on the sticks ---------------------------------------------------------------------------

// Fly the nose with a wanted speed against the port: x right, y up, z away from it. The thrusters are
// on or off, so this is done in short pushes. By hand it takes a look at the gauges, a moment, and a push
// that is never quite the right length.
void Autopilot::slide(const Sim& sim, const Body& b, Command& c, const Vec3& wanted, bool byHand) {
    const double t = sim.time();
    const Relative& at = sim.seenPort();
    const Station& s = *sim.station();
    // Speed of the ship's middle: turning swings the nose, and pushing against that would be a waste
    const double arm = b.totalLength() - b.cg;
    const Vec3 nose = Vec3{0, 1, 0};
    const Vec3 swing = s.rot.unrotate(b.rot.rotate(cross(b.spin, nose * arm)) - cross(s.rot.rotate({0, 0, -station::rate()}), b.rot.rotate(nose * arm)));
    const Vec3 speed{at.speed.x + swing.z, at.speed.y - swing.y, at.speed.z - swing.x};
    const Vec3 off = wanted - speed;
    const Vec3 need = b.rot.unrotate(s.rot.rotate({off.z, off.y, -off.x}));       // ship's axes
    const Vec3 most{2 * 2000 / b.mass, 4 * 2000 / b.mass, 4 * 2000 / b.mass};        // m/s^2 each way
    double* const end[3] = {&trip_.pulseEnd.x, &trip_.pulseEnd.y, &trip_.pulseEnd.z};
    double* const way[3] = {&trip_.pulse.x, &trip_.pulse.y, &trip_.pulse.z};
    const double miss[3] = {need.x, need.y, need.z}, reach[3] = {most.x, most.y, most.z};
    if (t >= trip_.nextStick) {
        trip_.nextStick = t + (byHand ? 1.2 + 1.6 * whim(t, 1) : 1.0);
        int worst = 0;
        for (int i = 1; i < 3; ++i) if (std::abs(miss[i]) > std::abs(miss[worst])) worst = i;
        for (int i = 0; i < 3; ++i) {
            if (std::abs(miss[i]) < (byHand ? 0.007 : 0.014) || (byHand && i != worst && std::abs(miss[i]) < 0.03)) continue;
            const double share = byHand ? 0.7 + 0.45 * whim(t, 2 + i) : 0.9;
            *end[i] = t + std::min(byHand ? 1.0 : 0.9, share * std::abs(miss[i]) / reach[i]);
            *way[i] = miss[i] > 0 ? reach[i] : -reach[i];
        }
    }
    const Vec3 push{t < trip_.pulseEnd.x ? trip_.pulse.x : 0, t < trip_.pulseEnd.y ? trip_.pulse.y : 0, t < trip_.pulseEnd.z ? trip_.pulse.z : 0};
    c.shove = b.rot.rotate(push);
    auto sign = [](double v) { return v > 0 ? 1.0 : v < 0 ? -1.0 : 0.0; };
    sticks_.push = {-sign(push.x), -sign(push.z), sign(push.y)};
    sticks_.byHand = byHand;
    if (byHand) {
        auto lean = [](double angle) { return std::abs(angle) < 0.25 * kDeg ? 0.0 : clamp(angle / (2 * kDeg), -1, 1); };
        sticks_.turn = {lean(-at.pitch), lean(-at.yaw), lean(-at.roll)};
    }
}

// ---- Go or no go --------------------------------------------------------------------------------------

bool Autopilot::fit(const Sim& sim, Gate g, std::string& why) const {
    const Panel& p = sim.panel();
    auto now = [&](Read r) { return p.reading(r).value; };
    int pods = 0, engines = 0;
    for (int i = 0; i < 4; ++i) pods += p.pod(i) == State::On;
    for (int i = 9; i < 16; ++i) engines += p.engine(i) != State::Failed;
    const int computers = (p.computer(0) == State::On) + (p.computer(1) == State::On);
    if (g == Gate::Hatch) { why = p.check(Check::Seal).result; return sim.station()->tight; }
    if (g == Gate::Undock || g == Gate::Deorbit) return fitForHome(sim, *sim.seen(kStack), why);
    if (now(Read::ShipBayTemp) > 180 && !p.disagree(Read::ShipBayTemp)) { why = "The engine bay is hot."; return false; }
    if (pods < 3) { why = "Fewer than three thruster groups answer, so the ship could not stop or turn for certain."; return false; }
    if (!computers) { why = "No computer in the ship is running."; return false; }
    if (g == Gate::Rendezvous) {
        if (!engines) { why = "No engine answers."; return false; }
        why = "Engines, thrusters and computers are good.";
        return true;
    }
    if (now(Read::ThrusterFuel) < 20) { why = "There is too little thruster fuel to stop and back away."; return false; }
    if (std::max(sim.falling(Read::ShipOxygen), sim.falling(Read::ShipMethane)) > 0.25) { why = "A tank is losing too much. The jet from the leak would push the ship about next to the station."; return false; }
    if (g == Gate::Approach) { why = "The ship can stop and turn, and it has the fuel for it."; return true; }
    int eyes = 0;
    for (int c = 0; c < 2; ++c) eyes += p.reading(Read::Range, c).health == Health::Good && p.reading(Read::OffsetRight, c).health == Health::Good;
    if (!eyes) { why = "Neither docking sensor sees the port."; return false; }
    if (p.disagree(Read::Range) || p.disagree(Read::RangeRate) || p.disagree(Read::OffsetRight) || p.disagree(Read::OffsetUp)) {
        bool sorted = true;
        for (Read r : {Read::Range, Read::RangeRate, Read::OffsetRight, Read::OffsetUp}) sorted = sorted && (!p.disagree(r) || p.source(r) >= 0);
        if (!sorted) { why = "The two docking sensors tell different stories."; return false; }
    }
    why = g == Gate::KeepOut ? "The ship sees the port and answers to every push." : "Lined up, slow and steady.";
    return true;
}

int Autopilot::ask(const Sim& sim, Gate g) {
    const double t = sim.time();
    Poll* last = polls_.empty() ? nullptr : &polls_.back();
    if (!last || last->gate != g || (last->answered >= 0 && !last->go && t - last->answered > 90)) {
        polls_.push_back({g, t, -1, false, ""});
        return 0;
    }
    if (last->answered >= 0) return last->go ? 1 : -1;
    // Nobody gives a go while a checklist is open
    if (t - last->asked < 14 + 22 * whim(last->asked, 7) || (!jobs_.empty() && g != Gate::Rendezvous && t - last->asked < 1500)) return 0;
    last->go = fit(sim, g, last->reason);
    last->answered = t;
    return last->go ? 1 : -1;
}

// ---- The flight itself -----------------------------------------------------------------------------------

void Autopilot::flyStation(Sim& sim, const Body& b, Command& c) {
    const double t = sim.time(), n = station::rate();
    const Station& s = *sim.station();
    const Vec3 up = normalize(b.pos), ahead = normalize(reject(b.vel, up));
    const Near at = nearStation(s, b.pos, b.vel);
    const Relative& port = sim.seenPort();
    Trip& trip = trip_;
    goal_ = {};
    c.thrust = 0;
    c.nose = ahead;
    c.belly = -up;
    c.maxRate = 0.03;
    c.fine = true;
    c.follow = s.rot.rotate({0, 0, -n});

    auto level = [&](double below) { return Vec3{1.5 * n * below, 0, 0}; };        // speed that stays on a round orbit that much lower
    // Close in, the nose stays on the station, and the feet towards where it came from. From below
    // that ends the right way up in front of the port.
    const Vec3 toStation = normalize(s.pos - b.pos);
    auto watch = [&] {
        const Vec3 way = s.pos - b.pos;
        c.nose = toStation;
        c.belly = cross(s.rot.rotate({0, 0, 1}), toStation);
        c.follow = cross(way, s.vel - b.vel) / dot(way, way);
    };
    // Face the port squarely, belly to the planet
    auto square = [&] { c.nose = s.rot.rotate({-1, 0, 0}); c.belly = s.rot.rotate({0, -1, 0}); };
    // Fly to a point given as the port sees it: x right, y up, z out in front
    auto flyTo = [&](const Vec3& point, double fastest, double pull, bool hand) {
        const Vec3 d = point - Vec3{port.right, port.up, port.ahead};
        slide(sim, b, c, normalize(d, {}) * std::min(fastest, length(d) * pull), hand);
        return length(d);
    };
    // A new alarm on the way in: stop where the ship is and sort it out first
    const bool stop = !jobs_.empty() && uneasy_ > 0 && !(trip.leg == Leg::Last && port.ahead < 6);
    const bool docking = phase_ == Phase::Hold || phase_ == Phase::FinalApproach || (phase_ == Phase::Approach && trip.leg != Leg::Approach);
    if (hands_ && docking) for (Switch k : {Switch::NoseCover, Switch::DockingLights}) if (!sim.panel().isOn(k)) sim.press(k, true, Who::Crew);

    switch (trip.leg) {
        case Leg::WaitBoost:
            if (t - trip.since < 60) break;
            if (!trip.planned || (t < burn_.time - 300 && t >= trip.nextPlan)) { planBoost(sim, b); trip.nextPlan = t + 900; }
            if (t > burn_.time - 700) {
                const int go_ = ask(sim, Gate::Rendezvous);
                if (go_ != 1 && t > burn_.time - 100) break;
            }
            if (t > burn_.time - 20 && !trip.corrected && !burn_.burning) {
                trip.corrected = true;
                const double middle = burn_.time + 0.5 * burn_.wanted * b.mass / 200000;
                Vec3 p = b.pos, v = b.vel;
                coast(p, v, middle - t, b.mass);
                planBurn(sim, b, "Boost", middle, aimAt(sim, p, v, middle, trip.arrive, {-kFirstBehind, -kFirstBelow, 0}));
            }
            if (flyBurn(sim, b, c)) go(sim, Leg::Climb, Phase::Rendezvous);
            break;

        case Leg::Climb: case Leg::Transfer: case Leg::Approach: {
            // On the way up. One small correction, then the burn that ends it
            const bool first = trip.leg == Leg::Climb, last = trip.leg == Leg::Approach;
            const Vec3 target = first ? Vec3{-kFirstBehind, -kFirstBelow, 0} : last ? Vec3{0, -kBelow, 0} : Vec3{-kSecondBehind, -kSecondBelow, 0};
            const double half = trip.since + 0.55 * (trip.arrive - trip.since);
            if (last && length(at.pos) < 2500) watch();
            if (!trip.corrected) {
                if (!trip.planned && t > half - 200) {
                    Vec3 p = b.pos, v = b.vel;
                    coast(p, v, half - t, b.mass);
                    const Vec3 dv = aimAt(sim, p, v, half, trip.arrive, target);
                    if (length(dv) < 0.03) { trip.corrected = true; break; }
                    planBurn(sim, b, "Midcourse", half, dv);
                }
                if (trip.planned && flyBurn(sim, b, c)) { trip.corrected = true; trip.planned = false; }
                break;
            }
            if (last) {
                // Arriving 400 m below: from here on it is all thrusters
                if (length(at.pos - target) < 260 || t > trip.arrive) go(sim, Leg::Below, Phase::Hold);
                break;
            }
            const double below = first ? kFirstBelow : kSecondBelow;
            const char* const name = first ? "Close" : "Coelliptic";
            if (!trip.planned && t > trip.arrive - 260) {
                Vec3 p = b.pos, v = b.vel;
                coast(p, v, trip.arrive - t, b.mass);
                const Station there = later(s, trip.arrive - t);
                const Near end = nearStation(there, p, v);
                const Vec3 out = normalize(p), right = there.rot.rotate({0, 0, 1}), d = level(-end.pos.y) - end.vel;
                planBurn(sim, b, name, trip.arrive, normalize(cross(out, right)) * d.x + out * d.y + right * d.z);
            }
            (void)below;
            if (trip.planned && flyBurn(sim, b, c)) go(sim, first ? Leg::WaitTransfer : Leg::WaitApproach, Phase::Rendezvous);
            break;
        }

        case Leg::WaitTransfer: case Leg::WaitApproach: {
            const bool first = trip.leg == Leg::WaitTransfer;
            const double where = first ? -kTransferAt : -kApproachAt, wait = (where - at.pos.x) / std::max(0.5, at.vel.x);
            const Vec3 target = first ? Vec3{-kSecondBehind, -kSecondBelow, 0} : Vec3{0, -kBelow, 0};
            const double takes = first ? 2650 : 2500;
            if (!first && wait < 600 && !trip.planned && ask(sim, Gate::Approach) != 1) {
                if (wait < 200 && !trip.toldWait) { trip.toldWait = true; decide(sim, "No go for the approach yet. The ship stays on its lower orbit."); }
                break;
            }
            if (!trip.planned && wait < 240) {
                Vec3 p = b.pos, v = b.vel;
                const double when = t + std::max(wait, 30.0);
                coast(p, v, when - t, b.mass);
                trip.arrive = when + takes;
                planBurn(sim, b, first ? "Transfer" : "Approach", when, aimAt(sim, p, v, when, trip.arrive, target));
            }
            if (trip.planned && flyBurn(sim, b, c)) go(sim, first ? Leg::Transfer : Leg::Approach, first ? Phase::Rendezvous : Phase::Approach);
            break;
        }

        case Leg::Below: {
            watch();
            goal_ = {true, {0, -kBelow, -station::kPort.x}, 12, 0.15};
            const double off = flyTo(goal_.at, 1.2, 0.012, false);
            trip.steadyFor = off < goal_.within && length(port.speed) < goal_.slower ? trip.steadyFor + Sim::kStep : 0;
            if (trip.steadyFor > 60 && ask(sim, Gate::KeepOut) == 1) go(sim, Leg::Around, Phase::Approach);
            break;
        }

        case Leg::Around: {
            // A quarter circle from below to the front, nose always on the station
            goal_ = {true, {0, 0, kAheadOfPort}, 6, 0.6};
            const Vec3 middle{0, 0, -station::kPort.x};
            const Vec3 out = Vec3{port.right, port.up, port.ahead} - middle;
            const double angle = std::atan2(out.z, -out.y), far = std::hypot(out.y, out.z);         // 0 below, a quarter turn in front
            const double wanted = lerp(kBelow, kAheadOfPort + station::kPort.x, clamp(angle / (kPi / 2), 0, 1));
            const double left = kPi / 2 - angle, v = clamp(left * far * 0.012, 0.08, 0.65);
            const Vec3 ring{0, std::sin(angle), std::cos(angle)}, away{0, -std::cos(angle), std::sin(angle)};
            Vec3 want = ring * v + away * clamp((wanted - far) * 0.012, -0.4, 0.4);
            want.x = clamp(-port.right * 0.012, -0.3, 0.3);
            watch();
            slide(sim, b, c, stop ? Vec3{} : want, false);
            if (left * far < 6) go(sim, Leg::Ahead, Phase::Hold);
            break;
        }

        case Leg::Ahead: {
            square();
            if (hands_ && !sim.panel().isOn(Switch::DockingRing)) sim.press(Switch::DockingRing, true, Who::Crew);
            goal_ = {true, {0, 0, kAheadOfPort}, 5, 0.10};
            const double off = flyTo(goal_.at, 0.4, 0.015, false);
            trip.steadyFor = off < goal_.within && length(port.speed) < goal_.slower ? trip.steadyFor + Sim::kStep : 0;
            if (trip.steadyFor > 45) { decide(sim, "The pilot takes the sticks for the last 200 metres."); go(sim, Leg::In, Phase::FinalApproach); }
            break;
        }

        case Leg::In: case Leg::Last: {
            square();
            const bool last = trip.leg == Leg::Last;
            const double d = port.ahead;
            goal_ = {true, {0, 0, last ? 0 : kShortOf}, 0.8, 0.05};
            const double speed = last ? (d > 5 ? 0.12 : 0.075) : clamp((d - kShortOf) * 0.02, 0.05, 0.40);
            const double hurry = last ? 0.12 : 0.03, most = last ? 0.03 : 0.15;
            slide(sim, b, c, {clamp(-port.right * hurry, -most, most), clamp(-port.up * hurry, -most, most), stop ? 0 : -speed}, true);
            if (!last) { if (d < kShortOf + 0.8) go(sim, Leg::Short, Phase::Hold); break; }
            // Not good enough: back off while there is still room
            const double off = std::hypot(port.right, port.up);
            const bool poor = (d < 3 && off > 0.09 + 0.05 * d) || (d < 1.2 && std::hypot(port.pitch, port.yaw) > 3 * kDeg) || (d < 15 && off > 0.6 + 0.08 * d);
            if (poor || sim.station()->bumps > trip.tries) {
                trip.tries = std::max(trip.tries, sim.station()->bumps);
                decide(sim, sim.station()->bumps ? "The latches did not catch. Backing out to 20 metres for another try." : "Not lined up well enough. Backing out to 20 metres for another try.");
                go(sim, Leg::BackOut, Phase::FinalApproach);
            }
            break;
        }

        case Leg::Short: case Leg::BackOut: {
            square();
            goal_ = {true, {0, 0, kShortOf}, 0.8, 0.05};
            const double off = flyTo(goal_.at, 0.2, 0.04, true);
            const bool calm = off < goal_.within && std::hypot(port.right, port.up) < 0.15 && length(port.speed) < goal_.slower && std::hypot(port.pitch, port.yaw) < 1.5 * kDeg;
            trip.steadyFor = calm ? trip.steadyFor + Sim::kStep : std::max(0.0, trip.steadyFor - Sim::kStep);
            if (trip.leg == Leg::BackOut) { if (off < 1) go(sim, Leg::Short, Phase::Hold); break; }
            if (trip.steadyFor > 25 && ask(sim, Gate::Docking) == 1) go(sim, Leg::Last, Phase::FinalApproach);
            break;
        }

        case Leg::Secure: case Leg::Visit:      // docked: secure() sees to it
            if (b.status == BodyStatus::Flying) go(sim, Leg::Leave, Phase::Departing);
            break;

        case Leg::Leave: {
            // Straight out along the axis, then up and over
            square();
            goal_ = {true, {0, 0, 200}, 20, 1};
            slide(sim, b, c, {clamp(-port.right * 0.02, -0.1, 0.1), clamp(-port.up * 0.02, -0.1, 0.1), port.ahead < 30 ? 0.2 : 0.5}, true);
            if (port.ahead > 200) depart(sim, b);
            break;
        }
        case Leg::Clear: {
            c.nose = s.rot.rotate({-1, 0, 0});
            const bool done = flyBurn(sim, b, c);
            if (hands_) for (Switch k : {Switch::DockingRing, Switch::NoseCover, Switch::DockingLights}) if (sim.panel().isOn(k)) sim.press(k, false, Who::Crew);
            // The engines have no business near the station
            if (done && length(at.pos) > 1500) {
                trip.leg = Leg::Free;
                lastMiss_ = 0;
                enter(sim, Phase::Orbit);
            }
            break;
        }
        case Leg::Free: enter(sim, Phase::Orbit); break;
    }

    if (b.status == BodyStatus::Docked && trip.leg != Leg::Secure && trip.leg != Leg::Visit) {
        decide(sim, "Contact and capture. The latches hold.");
        go(sim, Leg::Secure, Phase::Docked);
    }
    if (b.status == BodyStatus::Docked) { c.shove = {}; sticks_ = {}; secure(sim); }
}

// Away from the station so that the ship cannot drift back into it. From in front it climbs over the
// top and falls behind, from below it runs ahead underneath.
void Autopilot::depart(const Sim& sim, const Body& b) {
    const Vec3 up = normalize(b.pos), ahead = normalize(reject(b.vel, up));
    const bool below = nearStation(*sim.station(), b.pos, b.vel).pos.y < -100;
    go(sim, Leg::Clear, Phase::Departing);
    planBurn(sim, b, "Departure", sim.time() + 10, (below ? ahead * -1.2 - up * 0.4 : ahead * 1.2 + up * 0.6) * (urgent_ || uneasy_ > 0 ? 2.0 : 1.0));
}

// Docked: pull in, close the hooks, check the seal, open up, unload. Later the same backwards.
void Autopilot::secure(Sim& sim) {
    const double t = sim.time();
    const Station& s = *sim.station();
    const Panel& p = sim.panel();
    if (s.crewInside) return;
    auto set = [&](Switch k, bool on) { if (hands_ && p.isOn(k) != on) sim.press(k, on, Who::Crew); };
    if (trip_.leg == Leg::Secure) {
        if (t - trip_.since < 20) return;
        set(Switch::DockingRing, false);
        if (s.ring > 0) return;
        set(Switch::DockingHooks, true);
        if (s.link != Link::Hooked) return;
        if (hands_ && !p.check(Check::Seal).done && !p.check(Check::Seal).running) sim.run(Check::Seal, Who::Crew);
        if (!s.tight || ask(sim, Gate::Hatch) != 1) return;
        set(Switch::Hatch, true);
        if (!s.hatchOpen) return;
        trip_.leg = Leg::Visit;
        trip_.since = t;
        // Home when the base comes round under the orbit again, an hour and a half of free flight before that
        const double home = nextPass(sim, t + 7 * 3600);
        trip_.undockAt = home - kGoHome;
        decide(sim, format("Hatch open. Unloading starts, and the way home opens in %.0f hours, when the base comes round under this orbit again.", (trip_.undockAt - t) / 3600));
        return;
    }
    if (t < trip_.undockAt) return;
    if (s.hatchOpen) {
        // Before anybody lets go of a safe place, every part that has to work on the way down is tested
        for (Check k : {Check::Thrusters, Check::Engines, Check::Shield}) {
            const CheckState& test = p.check(k);
            if (test.done && test.ends > trip_.undockAt) continue;
            if (hands_ && !test.running) sim.run(k, Who::Crew);
            return;
        }
        const int answer = ask(sim, Gate::Undock);
        if (answer == 1) set(Switch::Hatch, false);
        if (answer < 0 && hands_ && plan != Plan::CarryOn) {
            decide(sim, polls_.back().reason + " Nobody goes home in this ship. The crew stays on the station and waits for another one.");
            sim.shelter(Who::Crew);
        }
        return;
    }
    if (phase_ == Phase::Docked) { enter(sim, Phase::Undocking); return; }
    if (t - phaseStart_ < 240) return;
    set(Switch::NoseCover, true);
    set(Switch::DockingLights, true);
    set(Switch::DockingHooks, false);
}

// The next time after `from` that a ship on the station's orbit comes over the base, close enough to glide there.
double Autopilot::nextPass(const Sim& sim, double from, double* aside) const {
    const Station& s = *sim.station();
    for (double t = from; t < from + 40 * 3600; t += 20) {
        const Station a = later(s, t - sim.time()), z = later(s, t + 20 - sim.time());
        const Vec3 one = normalize(planet::toInertial(planet::kLandingSite, t)), two = normalize(planet::toInertial(planet::kLandingSite, t + 20));
        const double before = dot(one, a.rot.rotate({1, 0, 0})), after = dot(two, z.rot.rotate({1, 0, 0}));
        if (!(before > 0 && after <= 0) || dot(one, a.pos) < 0) continue;
        const double off = std::asin(dot(one, a.rot.rotate({0, 0, 1}))) * planet::kRadius;
        if (std::abs(off) > kMostAside) continue;
        if (aside) *aside = off;
        return t;
    }
    return from + 24 * 3600;
}

}  // namespace salvus
