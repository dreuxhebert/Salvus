// The hit in orbit. A grain a few millimetres to a few centimetres across, faster than any
// radar on board could warn of, goes in one side and sprays through whatever lies behind it.
#include "salvus/sim.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {
constexpr double kEarliest = 240, kLatest = 2700;     // s after reaching orbit
constexpr double kApproach = 13500, kDocking = 17200; // the same on the way to the station: until it is near, and until the ship is there
constexpr double kWarning = 3;                        // s before the hit in which the outside camera can turn. Nobody on board gets it

// Where things sit in the ship, metres from its base. Tanks, engines and thrusters have their
// places in vehicle.cpp.
struct Part { Harm::Kind kind; int which; Vec3 at; double size; };
const Part kInShip[] = {
    {Harm::FuelCell, 0, {1.7, 13.4, 1.1}, 0.55}, {Harm::FuelCell, 1, {-1.7, 13.4, -1.1}, 0.55},
    {Harm::Bus, 0, {1.2, 14.8, -1.3}, 0.45}, {Harm::Bus, 1, {-1.2, 14.8, 1.3}, 0.45},
    {Harm::Computer, 0, {1.0, 16.3, 1.5}, 0.4}, {Harm::Computer, 1, {-1.0, 16.3, -1.5}, 0.4},
    {Harm::Harness, 0, {2.4, 12.5, 0.9}, 0.3}, {Harm::Harness, 0, {2.4, 17.5, 0.9}, 0.3}, {Harm::Harness, 0, {2.4, 7.0, 0.9}, 0.3},
    {Harm::Harness, 1, {-2.4, 12.5, -0.9}, 0.3}, {Harm::Harness, 1, {-2.4, 17.5, -0.9}, 0.3}, {Harm::Harness, 1, {-2.4, 7.0, -0.9}, 0.3},
    {Harm::AirBottle, 0, {0, 18.6, -1.4}, 0.5},
    {Harm::EngineLine, 0, {0, 1.6, 0}, 0.4}, {Harm::EngineLine, 1, {1.7, 1.6, 0}, 0.4}, {Harm::EngineLine, 2, {-1.7, 1.6, 0}, 0.4},
    {Harm::PodLine, 0, {2.7, 17.6, 0}, 0.35}, {Harm::PodLine, 1, {-2.7, 17.6, 0}, 0.35},
    {Harm::PodLine, 2, {2.8, 2.0, 0}, 0.35}, {Harm::PodLine, 3, {-2.8, 2.0, 0}, 0.35}};
const Part kInCapsule[] = {
    {Harm::Battery, 0, {0.8, 0.5, 0.9}, 0.4}, {Harm::Computer, 2, {-0.9, 1.0, -0.8}, 0.35},
    {Harm::Chute, 0, {0, 4.0, 0}, 0.7}, {Harm::CapsuleTank, 0, {-0.9, 0.5, 0.8}, 0.4},
    {Harm::Person, 0, {-0.45, 2.3, 0.2}, 0.35}, {Harm::Person, 1, {0.45, 2.3, 0.2}, 0.35},
    {Harm::Person, 2, {-0.9, 1.5, 0.2}, 0.35}, {Harm::Person, 3, {0.9, 1.5, 0.2}, 0.35}};

// The clear hole a fast grain punches in a thin wall is wider than the grain itself.
double holeAcross(double size, double speed) { return std::min(0.045, size * (1.5 + 0.12 * speed / 1000)); }

const Read kWired[] = {Read::ShipOxygen, Read::ShipMethane, Read::ShipOxygenPressure, Read::ShipMethanePressure, Read::ShipBayTemp,
                       Read::SpinX, Read::SpinY, Read::SpinZ, Read::BayElectronics, Read::ShieldTemp,
                       // only a ship that goes to a station has these
                       Read::Range, Read::RangeRate, Read::OffsetRight, Read::OffsetUp};
int wires(bool docks) { return int(std::size(kWired)) - (docks ? 0 : 4); }

// How far off a knocked sensor reads. Docking sensors span kilometres, but metres are what hurts.
double wrongBy(Read r, double share) {
    switch (r) {
        case Read::Range: return share * 60;
        case Read::RangeRate: return share * 1.5;
        case Read::OffsetRight: case Read::OffsetUp: return share * 12;
        default: return share * (info(r).high - info(r).low);
    }
}
}  // namespace

std::vector<Harm> Sim::trace(const Body& b, const Hazard& grain, const Vec3& from, Rng& rng) const {
    std::vector<Harm> out;
    const int mi = b.find(grain.target);
    if (mi < 0) return out;
    const Module& m = b.modules[size_t(mi)];
    const bool capsule = m.kind == ModuleKind::Capsule;
    const double hole = holeAcross(grain.size, grain.speed) * guesses_[Guess::HoleSize];
    const Vec3 side{std::cos(grain.azimuth), 0, std::sin(grain.azimuth)};
    const double taper = capsule ? lerp(1.0, 0.45, grain.height) : 1;
    const Vec3 entry = side * (m.radius * taper) + Vec3{0, grain.height * m.length, 0};
    const Vec3 way = b.rot.unrotate(from) * -1.0;      // direction of flight, body frame
    // How far the spray still breaks things. Liquid in between stops nearly all of it.
    double reach = (1.6 + grain.size * 1000 * 0.45) * guesses_[Guess::SprayDepth];
    auto add = [&](Harm::Kind k, int which, double size, const Vec3& at) { out.push_back({k, which, size, at}); };

    if (!capsule) {
        const double y = entry.y;
        for (int i = 0; i < 2; ++i) {
            const salvus::Tank& t = m.tanks[size_t(i)];
            if (y > t.base - 0.2 && y < t.base + t.height + 0.2) {
                // The shock in the liquid can split the wall of a tank that a large grain enters
                const bool burst = grain.size > 0.010 && rng.chance(guesses_[Guess::TankBurst]);
                add(Harm::Tank, i, burst ? rng.range(0.10, 0.28) : hole * 0.8, entry);
                reach = std::min(reach, 0.6);
            }
        }
        if (side.z > 0.25) add(Harm::Shield, 0, clamp(grain.size * 1000 * rng.range(0.012, 0.045), 0.02, 0.75), entry);
        // Radiators: thin pipes in the skin along both sides
        if (std::abs(side.x) > 0.55 && y > 11 && y < 20 && rng.chance(0.55)) add(Harm::Coolant, side.x > 0 ? 0 : 1, 0.0003 + grain.size * rng.range(0.03, 0.4), entry);
    } else {
        add(Harm::Cabin, 0, hole * 0.6, entry);
    }

    auto spray = [&](const Vec3& at, double size) {
        const Vec3 to = at - entry;
        const double along = dot(to, way);
        if (along < -size) return 0.0;
        const double off = std::max(0.0, length(to - way * along) - size);
        const double wide = 0.12 + guesses_[Guess::SprayWidth] * std::max(0.0, along);
        return std::exp(-off * off / (wide * wide)) * std::exp(-std::max(0.0, along) / reach);
    };
    auto parts = [&](const Part* list, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            const Part& p = list[i];
            const double k = spray(p.at, p.size);
            if (!rng.chance(k)) continue;
            Harm h{p.kind, p.which, rng.range(0.3, 1.0) * k, p.at};
            switch (p.kind) {
                case Harm::Computer: if (rng.chance(0.5)) h.kind = Harm::ComputerHung; break;
                case Harm::EngineLine: h.size = std::pow(10.0, rng.range(-1.0, 0.45)); break;                 // kg/s
                case Harm::PodLine: h.size = std::pow(10.0, rng.range(-1.7, -0.4)); break;
                case Harm::AirBottle: h.size = std::pow(10.0, rng.range(-2.7, -1.2)); break;
                case Harm::Person: h.size = rng.range(0.08, 0.55); break;
                case Harm::Battery: h.size = rng.range(0.2, 0.8); break;
                default: break;
            }
            out.push_back(h);
        }
    };
    if (capsule) {
        parts(kInCapsule, std::size(kInCapsule));
        // Two of the five parachute circuits run together
        std::vector<Harm> more;
        for (Harm& h : out) if (h.kind == Harm::Chute) { h.which = rng.index(5); if (rng.chance(0.5)) more.push_back({Harm::Chute, rng.index(5), 1, h.at}); }
        out.insert(out.end(), more.begin(), more.end());
    } else {
        parts(kInShip, std::size(kInShip));
        for (size_t i = 0; i < m.engines.size(); ++i) {
            const Vec3 at = m.engines[i].pos + Vec3{0, i < 3 ? -0.6 : 0.2, 0};
            if (rng.chance(spray(at, i < 3 ? 0.7 : 0.4))) add(rng.chance(0.35) ? Harm::EngineCrack : Harm::Engine, int(i), rng.range(2, 14), at);
        }
        for (int pod = 0; pod < 4; ++pod) {
            const Vec3 at = m.jets[size_t(pod) * 3].pos;
            if (!rng.chance(spray(at, 0.6))) continue;
            const double luck = rng.uniform();
            add(luck < 0.45 ? Harm::JetStuck : luck < 0.75 ? Harm::PodDead : Harm::PodLine, pod, std::pow(10.0, rng.range(-1.7, -0.4)), at);
        }
    }
    // The shock also upsets a sensor now and then that the spray never touched
    if (rng.chance(out.empty() ? std::min(1.0, 1.4 * guesses_[Guess::SensorUpset]) : guesses_[Guess::SensorUpset])) add(Harm::Sensor, rng.index(wires(scenario_.station)), rng.uniform(), entry);
    return out;
}

// Where and when, decided as soon as the ship is in orbit. Most of space is empty and most hits
// break nothing: keep drawing until one matters, except now and then.
void Sim::drawStrike() {
    const Body* b = stack();
    if (!b) return;
    const bool harmless = luck_.chance(0.06);
    const Vec3 up = normalize(b->pos), ahead = normalize(b->vel);
    for (int tries = 0; tries < 200; ++tries) {
        Hazard g;
        const bool rock = luck_.chance(0.3);          // natural, else something people left up there
        g.type = rock ? HazardType::Meteoroid : HazardType::OrbitalDebris;
        g.target = luck_.chance(b->has(ModuleKind::Capsule) ? 0.36 : 0) ? ModuleKind::Capsule : ModuleKind::Ship;
        g.speed = rock ? luck_.range(12000, 35000) : luck_.range(6000, 14000);
        // Debris goes round like the ship does and comes from ahead, level. Rocks come from anywhere above.
        Vec3 from;
        if (rock) { do from = luck_.direction(); while (dot(from, up) < -0.2); }
        else from = normalize(ahead * luck_.range(0.2, 1) + cross(ahead, up) * luck_.range(-1, 1) + up * luck_.range(-0.12, 0.12));
        const Vec3 local = b->rot.unrotate(from);
        const double facing = std::hypot(local.x, local.z);
        if (facing < 0.25) continue;                  // straight on the nose or the engine bells
        g.azimuth = std::atan2(local.z, local.x) + std::asin(luck_.range(-0.9, 0.9));
        g.height = g.target == ModuleKind::Capsule ? luck_.range(0.12, 0.92) : luck_.range(0.01, 0.99);
        // Only grains that get through the wall make a story. Up there each size is about eight times as rare as
        // the one half as wide (NASA's ORDEM and MEM models), so most are only just big enough.
        // Which wall is hit is a choice of this mission: by the odds alone it would nearly always be the bare ship.
        const double grain = rock ? 2500 : 2800, slant = std::acos(clamp(dot(local, Vec3{std::cos(g.azimuth), 0, std::sin(g.azimuth)}), 0, 1));
        const double through = b->modules[size_t(b->find(g.target))].wall.stops(grain, g.speed, slant);
        g.size = std::min(0.05, through * std::pow(1 - luck_.uniform(), -1.0 / 3));
        g.mass = grain * kPi / 6 * std::pow(g.size, 3);
        Rng dice(luck_.next());
        const std::vector<Harm> harm = trace(*b, g, from, dice);
        const bool matters = std::any_of(harm.begin(), harm.end(), [](const Harm& h) { return h.kind != Harm::Sensor && (h.kind != Harm::Shield || h.size > 0.12); });
        if (matters == harmless && tries < 199) continue;
        grain_ = g;
        grainFrom_ = local;                           // the ship keeps its attitude to the horizon until then
        grainHarm_ = harm;
        break;
    }
    if (!scenario_.station) { strikeAt_ = time_ + luck_.range(kEarliest, kLatest); return; }
    // A visit to the station takes a day. Most grains hit on the way there, some at the docked
    // ship and some on the way home. Those two wait until the time comes.
    const double when = luck_.uniform();
    strikeStage_ = when < 0.74 ? Stage::Coming : when < 0.84 ? Stage::Visiting : Stage::Leaving;
    if (strikeStage_ == Stage::Coming) strikeAt_ = time_ + luck_.range(kEarliest, luck_.chance(0.6) ? kApproach : kDocking);
}

void Sim::strikeDuring(Stage s) {
    if (strikeStage_ != s || strikeAt_ < 1e17 || spared_ || grain_.size <= 0) return;
    strikeStage_ = Stage::Coming;
    strikeAt_ = time_ + (s == Stage::Visiting ? luck_.range(900, 45000) : luck_.range(60, 6500));
}

void Sim::launchStrike() {
    Body* body = nullptr;
    for (Body& b : bodies_) if (b.active() && b.has(grain_.target)) body = &b;
    if (!body || planet::altitude(body->pos) < 130000) { strikeAt_ = 1e18; return; }
    const int mi = body->find(grain_.target);
    const Module& m = body->modules[size_t(mi)];
    Incoming in;
    in.hazard = grain_;
    in.bodyId = body->id;
    in.module = mi;
    in.impactTime = strikeAt_;
    in.radius = grain_.size / 2;
    const double taper = m.kind == ModuleKind::Capsule ? lerp(1.0, 0.45, grain_.height) : 1;
    in.point = Vec3{std::cos(grain_.azimuth), 0, std::sin(grain_.azimuth)} * (m.radius * taper) + Vec3{0, body->baseOf(mi) + grain_.height * m.length, 0};
    in.closing = body->rot.rotate(grainFrom_) * -grain_.speed;
    incoming_.push_back(in);
    strikeAt_ = 1e18;
}

void Sim::pierce(Body& b, const Incoming& in) {
    const Hazard& g = in.hazard;
    const double energy = 0.5 * g.mass * g.speed * g.speed;
    emit(EventType::Impact, b, std::string(g.type == HazardType::Meteoroid ? "A grain of rock" : "A piece of old debris") +
         format(", %.0f mm across at %.0f km/s, goes through the ", g.size * 1000, g.speed / 1000) + (g.target == ModuleKind::Capsule ? "capsule" : "ship"), energy);
    events_.back().secret = true;
    events_.back().pos = planet::toGround(b.pos + b.rot.rotate(in.point - Vec3{0, b.cg, 0}), time_);
    const Vec3 push = b.rot.unrotate(in.closing) * (g.mass * 3);
    if (b.status != BodyStatus::Docked) b.vel += b.rot.rotate(push) / b.mass;
    const Vec3 L = cross(in.point - Vec3{0, b.cg, 0}, push);
    if (b.status != BodyStatus::Docked) b.spin += {L.x / b.inertiaSide, L.y / b.inertiaRoll, L.z / b.inertiaSide};

    // What the crew hears. A small one at the far end can go unnoticed.
    const double size = clamp(std::log10(std::max(energy, 1.0) / 1000) / 3.5, 0.02, 1);
    const double away = std::max(0.0, b.totalLength() - 2 - in.point.y);
    const double heard = size * std::exp(-away / 16) * luck_.range(0.7, 1.3);
    if (g.target == ModuleKind::Capsule || heard > 0.13) { panel_.jolt_ = time_; panel_.joltSize_ = clamp(heard, 0.05, 1); }
    for (const Harm& h : grainHarm_) harm(b, h);
    if (grainHarm_.empty()) damageDone_.push_back("It missed everything that matters.");
}

void Sim::harm(Body& b, const Harm& h) {
    const int mi = b.find(grain_.target);
    if (mi < 0) return;
    Module& m = b.modules[size_t(mi)];
    Systems& y = systems_;
    const size_t w = size_t(h.which);
    const char ab = h.which ? 'B' : 'A';
    std::string say;
    auto breakSensor = [&](Read r, size_t channel) {
        if (info(r).channels < 2) channel = 0;
        const double luck = luck_.uniform();
        const double off = wrongBy(r, luck_.range(0.05, 0.2)) * (luck_.chance(0.5) ? 1 : -1);
        y.sensors[size_t(r)][channel] = luck < 0.35 ? Systems::SensorFault{Systems::Dead, 0} : luck < 0.6 ? Systems::SensorFault{Systems::Stuck, 0}
                                      : luck < 0.85 ? Systems::SensorFault{Systems::Biased, off} : Systems::SensorFault{Systems::Noisy, std::abs(off)};
    };
    switch (h.kind) {
        case Harm::Tank: {
            salvus::Tank& t = m.tanks[w];
            t.hole += kPi / 4 * h.size * h.size;
            t.holePoint = {h.at.x, clamp(h.at.y, t.base, t.base + t.height), h.at.z};
            t.holeDir = normalize(Vec3{h.at.x, 0, h.at.z}, {1, 0, 0});
            say = (h.size > 0.09 ? format("%.0f cm tear in the ", h.size * 100) : format("%.0f mm hole in the ", h.size * 1000)) + (h.which ? "methane tank" : "oxygen tank");
            break;
        }
        case Harm::Engine: m.engines[w].health = 0; say = std::string(w < 3 ? "Main" : "Backup") + format(" engine %.0f dead", double(w < 3 ? w + 1 : w - 2)); break;
        case Harm::EngineCrack: y.crack[w] = h.size; say = std::string(w < 3 ? "Main" : "Backup") + format(" engine %.0f cracked: it lights, then fails", double(w < 3 ? w + 1 : w - 2)); break;
        case Harm::EngineLine: y.engineLeak[w] = h.size; m.engines[w].health = 0; say = format("Fuel line of main engine %.0f cut, %.1f kg/s", double(w + 1), h.size); break;
        case Harm::FuelCell: y.cellBroken[w] = true; say = std::string("Fuel cell ") + ab + " dead"; break;
        case Harm::Bus: y.shorted[w] = true; say = std::string("Bus ") + ab + " shorted"; break;
        case Harm::Computer: y.computerBroken[w] = true; say = w == 2 ? "Backup computer dead" : format("Computer %.0f dead", double(w + 1)); break;
        case Harm::ComputerHung: y.computerHung[w] = true; say = w == 2 ? "Backup computer upset" : format("Computer %.0f upset, a restart would do", double(w + 1)); break;
        case Harm::Harness: {
            const int n = 2 + luck_.index(4);
            for (int i = 0; i < n; ++i) breakSensor(kWired[luck_.index(wires(scenario_.station))], w);
            say = std::string("Sensor cable ") + ab + " torn, several readings wrong";
            break;
        }
        case Harm::Sensor: breakSensor(kWired[w], size_t(luck_.index(2))); say = std::string("Sensor knocked out: ") + info(kWired[w]).label; break;
        case Harm::Coolant: y.coolantLeak[w] = h.size; say = std::string("Coolant loop ") + ab + " leaking"; break;
        case Harm::AirBottle: y.airLeak = h.size; say = "The ship's air bottle leaks"; break;
        case Harm::JetStuck: m.jets[w * 3 + size_t(luck_.index(3))].stuck = true; say = std::string("Thruster stuck open in group ") + char('A' + h.which); break;
        case Harm::PodDead: for (size_t i = 0; i < m.jets.size(); ++i) if (podOf(i) == w) m.jets[i].health = 0; say = std::string("Thruster group ") + char('A' + h.which) + " dead"; break;
        case Harm::PodLine: y.podLeak[w] = h.size; say = std::string("Fuel line to thruster group ") + char('A' + h.which) + " cut"; break;
        case Harm::Shield: m.shield = std::max(0.0, m.shield - h.size); say = format("Heat shield: %.0f%% of its strength gone", h.size * 100); break;
        case Harm::Cabin: {
            y.cabinHole += kPi / 4 * h.size * h.size;
            const bool front = h.at.z < 0, left = h.at.x > 0;
            y.holeAt = int(h.at.y > 3.2 ? Spot::Hatch : front ? (left ? Spot::Pilot : Spot::Commander) : left ? Spot::Engineer : Spot::Specialist);
            say = format("%.0f mm hole in the cabin wall", h.size * 1000);
            break;
        }
        case Harm::Battery: y.battery *= 1 - h.size; y.batteryLeak = luck_.chance(0.4) ? 1.0 / 5400 : 0; say = "Capsule battery damaged"; break;
        case Harm::Chute: if (!m.chutes[w].working) return; m.chutes[w].working = false; say = std::string(m.chutes[w].main ? "Main" : "Small") + " parachute circuit cut"; break;
        case Harm::CapsuleTank: { salvus::Tank& t = m.tanks[0]; t.hole += 3e-7; t.holePoint = h.at; t.holeDir = {h.at.x, 0, h.at.z}; t.holeDir = normalize(t.holeDir, {1, 0, 0}); say = "Escape engine tank leaking"; break; }
        case Harm::Person: outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - h.size * 0.5); say = "One of the crew hit by splinters"; break;
    }
    damageDone_.push_back(say);
    emit(EventType::Damage, b, say);
    events_.back().secret = true;
}

}  // namespace salvus
