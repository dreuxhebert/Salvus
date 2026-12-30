#include "salvus/autopilot.hpp"

#include <algorithm>
#include <cctype>
#include "internal.hpp"

namespace salvus {
namespace {

constexpr double kTargetAltitude = 220000;
constexpr double kLandingPropellant = 7000; // kg to keep for the landing burn
constexpr double kFlipReach = 110;         // m the ship slides while it flips upright to land
constexpr double kMaxSteer = 24 * kDeg;
constexpr double kFlatLead = 6 * kDeg;
// Coming down from orbit the ship holds itself up on lift, like every crewed ship that comes
// back gently. The middle value leaves room to stretch or shorten the glide.
constexpr double kEntryLift = 0.28, kLeastLift = 0.12, kMostLift = 0.42;

double maxThrust(const Module& m, EngineGroup g, double pressure) {
    double t = 0;
    for (const Engine& e : m.engines) if (e.group == g) t += e.maxThrust(pressure);
    return t;
}
// Which way to push to end up in the station's plane: along it, and gently back towards it.
Vec3 inPlane(const Station& s, const Body& b) {
    const Vec3 right = s.rot.rotate({0, 0, 1}), up = normalize(b.pos);
    const double off = dot(b.pos, right), drift = dot(b.vel, right);
    return normalize(cross(up, right) - right * clamp((drift + off / 120) / 400, -0.12, 0.12));
}
// Velocity change left in a module's tanks for a vehicle of the given total mass.
double deltaV(const Module& m, double totalMass, double isp) {
    return isp * planet::kG0 * std::log(totalMass / std::max(1.0, totalMass - m.prop));
}

constexpr double kHotBay = 450;             // K in the engine bay: something is burning
constexpr double kReadTime = 1.5;           // s to take in the gauges before acting on them

// What an engine is rated for. Whether it still works is for the gauges to say.
double ratedThrust(const Engine& e, double pressure) {
    return e.thrustVac - (e.thrustVac - e.thrustSea) * pressure / planet::kSeaLevelPressure;
}
std::string count(int n) {
    static const char* words[] = {"No", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"};
    return words[std::clamp(n, 0, 9)];
}
std::string lower(std::string s) {
    if (!s.empty()) s[0] = char(std::tolower((unsigned char)s[0]));
    return s;
}
std::string seconds(double t) { return std::to_string(std::max(1, int(std::lround(t)))) + (std::lround(t) <= 1 ? " second" : " seconds"); }

}  // namespace

// Speed to take off so that the low point of the orbit comes down to about the ground.
double burnDown(const Body& b) {
    const double r = length(b.pos), low = planet::kRadius - 6000;
    return std::max(20.0, length(reject(b.vel, b.pos / r)) - std::sqrt(2 * planet::pull(0.5 * (r + low)) * low / (r * (r + low))));
}

const char* name(Plan p) {
    switch (p) {
        case Plan::Judge: return "Deciding";
        case Plan::CarryOn: return "Carry on";
        case Plan::Escape: return "Escape now";
        case Plan::HoldThenSplit: return "Hold on, then split";
        case Plan::SplitNow: return "Split now";
    }
    return "";
}
bool parsePlan(const std::string& id, Plan& out) {
    static const char* ids[] = {"judge", "carry-on", "escape", "hold", "split"};
    for (int i = 0; i < 5; ++i) if (id == ids[i]) { out = Plan(i); return true; }
    return false;
}

const char* name(Phase p) {
    switch (p) {
        case Phase::Countdown: return "Countdown";
        case Phase::Ascent: return "Ascent";
        case Phase::ShipBurn: return "Second stage";
        case Phase::Phasing: return "Catching up";
        case Phase::Rendezvous: return "Rendezvous";
        case Phase::Approach: return "Approach";
        case Phase::Hold: return "Holding";
        case Phase::FinalApproach: return "Final approach";
        case Phase::Docked: return "Docked";
        case Phase::Undocking: return "Undocking";
        case Phase::Departing: return "Leaving the station";
        case Phase::Orbit: return "In orbit";
        case Phase::Deorbit: return "Deorbit burn";
        case Phase::Return: return "Return burn";
        case Phase::Entry: return "Entry and glide";
        case Phase::Landing: return "Landing burn";
        case Phase::Down: return "Down";
        case Phase::Lost: return "Ship lost";
    }
    return "";
}
const char* name(Gate g) {
    static const char* names[] = {"rendezvous", "approach", "the keep-out zone", "docking", "opening the hatch", "undocking", "the way home"};
    return names[int(g)];
}
const char* name(CapsulePhase p) {
    switch (p) {
        case CapsulePhase::Attached: return "Attached";
        case CapsulePhase::Escape: return "Escape burn";
        case CapsulePhase::Coast: return "Coasting";
        case CapsulePhase::Deorbit: return "Deorbit burn";
        case CapsulePhase::Drogues: return "Drogue parachutes";
        case CapsulePhase::Mains: return "Main parachutes";
        case CapsulePhase::Down: return "Down";
    }
    return "";
}

void Autopilot::decide(const Sim& sim, const std::string& text) {
    if (text == decision_) return;
    decision_ = text;
    decisionTime_ = sim.time();
    decisions_.push_back({decisionTime_, text});
}

void Autopilot::update(Sim& sim) {
    if (phase_ == Phase::Countdown && sim.scenario().start == StartPoint::Orbit) enter(sim, Phase::Orbit);
    if (sim.scenario().strike) workThePanel(sim);
    if (const Body* s = sim.seen(kStack)) {
        if (s->atRest()) phase_ = Phase::Down;
        else {
            readBooster(sim, *s);
            // A pilot who carries on has not noticed anything.
            if (plan != Plan::CarryOn || !s->has(ModuleKind::Booster)) watch(sim, *s, sim.command[kStack]);
            else if (emergency_.active) emergency_.choice = Plan::CarryOn;
            flyStack(sim, *s, sim.command[kStack]);
        }
    } else {
        phase_ = Phase::Lost;
        endEmergency(sim);
    }
    if (sim.station()) { keepTime(sim); workDuties(sim); }
    if (crewLost_ < 0 && sim.outcome().crew == CrewFate::Lost) crewLost_ = sim.time();
    if (const Body* c = sim.seen(kCapsule)) {
        if (c->atRest()) capsulePhase_ = CapsulePhase::Down;
        // Thrown clear with nobody reacting: nothing tells the parachutes to open.
        else if (plan == Plan::CarryOn && emergency_.start > 0 && !abandoned_) capsulePhase_ = CapsulePhase::Coast;
        else flyCapsule(sim, *c, sim.command[kCapsule]);
    }
}

// ---- Advising a person at the controls ---------------------------------------------

void Autopilot::catchUp(const Sim& sim) {
    if (const Body* c = sim.capsule()) {
        if (!abandoned_) {
            if (emergency_.active) { emergency_.choice = Plan::Escape; endEmergency(sim); }
            abandoned_ = true;
            const Body* s = sim.stack();
            givenUp_ = s && s->has(ModuleKind::Booster) && s->dynamicPressure > 5000;
            capsulePhase_ = CapsulePhase::Escape;
            capsuleStart_ = sim.time();
            const Vec3 up = normalize(c->pos), nose = c->rot.rotate({0, 1, 0});
            const Vec3 east = normalize(cross(planet::spinVector(), c->pos));
            escapeDir_ = planet::altitude(c->pos) < 20000 ? normalize(nose + up * 1.2 + east * 0.25) : nose;
        }
    }
    const Body* s = sim.stack();
    if (!s || s->atRest()) return;
    const double alt = planet::altitude(s->pos), perigee = orbitOf(s->pos, s->vel).perigee;
    if (s->status == BodyStatus::Clamped) { phase_ = Phase::Countdown; return; }
    if (s->has(ModuleKind::Booster)) { phase_ = Phase::Ascent; return; }
    if (phase_ == Phase::Ascent || phase_ == Phase::Countdown) {
        const bool hurt = emergency_.active;
        if (hurt) emergency_.choice = emergency_.thinAir ? Plan::HoldThenSplit : Plan::SplitNow;
        endEmergency(sim);
        enter(sim, hurt ? Phase::Return : Phase::ShipBurn);
    }
    if (travelling()) {
        // Docked, or on the way down, whatever the plan was
        if (s->status == BodyStatus::Docked || perigee > 100000) return;
        trip_.leg = Leg::Free;
        enter(sim, Phase::Orbit);
    } else if (s->status == BodyStatus::Docked) { trip_.leg = Leg::Secure; trip_.since = sim.time(); enter(sim, Phase::Docked); return; }
    if (perigee > 120000 && phase_ != Phase::Orbit && phase_ != Phase::Deorbit && phase_ != Phase::ShipBurn) enter(sim, Phase::Orbit);
    const bool entered = trip_.planned && burn_.name == "Deorbit";
    if (phase_ == Phase::Deorbit && perigee > 150000 && sim.time() - phaseStart_ > 60 && (!entered || sim.time() > burn_.time + 160)) { lastMiss_ = 0; trip_.planned = false; enter(sim, Phase::Orbit); }  // missed it: next time round
    if (phase_ == Phase::Orbit && perigee < 100000) { fromOrbit_ = true; enter(sim, Phase::Entry); }
    if (phase_ == Phase::Landing && alt > 6000) enter(sim, Phase::Entry);
}

void Autopilot::advise(Sim& sim) {
    const Command held[2] = {sim.command[kStack], sim.command[kCapsule]};
    const bool purges[2] = {sim.controls.boosterPurge, sim.controls.shipPurge};
    catchUp(sim);
    const Emergency before = emergency_;
    const Trip trip = trip_;
    const Phase phase = phase_;
    const bool burnt = burn_.over, free = sim.capsule() != nullptr;
    sim.command[kStack] = sim.command[kCapsule] = {};
    hands_ = shareWork;
    flying_ = false;
    update(sim);
    hands_ = flying_ = true;
    advice_[kStack] = sim.command[kStack];
    advice_[kCapsule] = sim.command[kCapsule];
    sim.command[kStack] = held[kStack];
    sim.command[kCapsule] = held[kCapsule];
    sim.controls.boosterPurge = purges[0];
    sim.controls.shipPurge = purges[1];

    if (burn_.over && !burnt && length(trip_.left) > std::max(0.5, 0.15 * burn_.wanted)) burnMissed(sim, trip, phase);

    // It believes that its own orders were carried out. Take back what has not happened.
    const Body* s = sim.stack();
    wouldEscape_ = s && !free && s->active() && s->has(ModuleKind::Capsule) && (abandoned_ || (emergency_.active && emergency_.choice == Plan::Escape));
    if (free || !s) return;
    if (abandoned_) { abandoned_ = givenUp_ = false; capsulePhase_ = CapsulePhase::Attached; }
    if (!s->has(ModuleKind::Booster)) return;
    if (before.active && !emergency_.active) {
        emergency_.active = true;
        emergency_.start = before.start;
        emergency_.end = -1;
    }
    if (!s->modules[0].purged) { emergency_.purged = false; purgeTime_ = -1; }
}

// ---- Judgement ---------------------------------------------------------------------

void Autopilot::abandon(const Sim& sim, const Body& b, Command& c, const std::string& why) {
    if (abandoned_ || !b.has(ModuleKind::Capsule) || b.status == BodyStatus::Docked) return;
    // Without its computer the capsule cannot turn its shield to the wind.
    const Panel& p = sim.panel();
    if (sim.scenario().strike && p.computer(2) != State::On && (p.computer(0) == State::On || p.computer(1) == State::On)) {
        decide(sim, "The capsule's computer is dead, so the crew stays with the ship.");
        return;
    }
    abandoned_ = true;
    c.separateCapsule = true;
    capsulePhase_ = CapsulePhase::Escape;
    capsuleStart_ = sim.time();
    const Vec3 up = normalize(b.pos);
    const Vec3 east = normalize(cross(planet::spinVector(), b.pos));
    // Away from the ship; near the ground, also up and out to sea.
    const Vec3 nose = b.rot.rotate({0, 1, 0});
    escapeDir_ = planet::altitude(b.pos) < 20000 ? normalize(nose + up * 1.2 + east * 0.25) : nose;
    // An escape shuts the booster down so that it cannot chase the capsule. In thick air the
    // open nose and dead engines finish off whatever is left behind.
    givenUp_ = b.has(ModuleKind::Booster) && b.dynamicPressure > 5000;
    if (b.has(ModuleKind::Booster)) emergency_.choice = Plan::Escape;
    endEmergency(sim);
    decide(sim, why);
}

void Autopilot::endEmergency(const Sim& sim) {
    if (emergency_.active) emergency_.end = sim.time();
    emergency_.active = false;
}

// Works out what is wrong with the booster from its gauges, never from the damage itself.
void Autopilot::readBooster(const Sim& sim, const Body& b) {
    Emergency& e = emergency_;
    if (!b.has(ModuleKind::Booster) || b.status != BodyStatus::Flying) { endEmergency(sim); return; }
    const Gauges& g = sim.gauges();
    const Module& booster = b.modules[0];
    const double pressure = planet::atmosphere(planet::altitude(b.pos)).pressure;

    e.engines = e.lost = 0;
    double push = 0, burn = 0;
    for (size_t i = 0; i < g.booster.size(); ++i) {
        const Engine& engine = booster.engines[i];
        burn += g.booster[i].chamberPressure * engine.thrustVac / (engine.ispVac * planet::kG0);
        if (g.booster[i].failed) { ++e.lost; continue; }
        ++e.engines;
        push += ratedThrust(engine, pressure);
    }
    e.lift = push / (b.mass * planet::kG0);
    e.air = b.dynamicPressure;
    e.thinAir = e.air < kThinAir && planet::altitude(b.pos) > 15000;

    // A tank that empties faster than the engines drink has a hole in it.
    e.oxygen = g.boosterTanks[0].level;
    const double drunk = burn / booster.propCapacity;
    if (lastLevel_ < 0) { lastLevel_ = e.oxygen; drain_ = drunk; }
    const double fell = (lastLevel_ - e.oxygen) / Sim::kStep, smooth = Sim::kStep / 0.8;
    lastLevel_ = e.oxygen;
    drain_ += (fell - drain_) * smooth;
    excess_ += (fell - drunk - excess_) * smooth;
    leakFor_ = excess_ > 1.2e-4 ? leakFor_ + Sim::kStep : 0;
    if (leakFor_ > 1.0) e.leak = true;
    e.emptyIn = drain_ > 1e-6 ? e.oxygen / drain_ : 1e9;

    e.bayTemp = g.boosterBayTemp;
    peakTemp_ = std::max(peakTemp_, e.bayTemp);
    e.fire = e.bayTemp > kHotBay;

    if (!e.active && !abandoned_ && phase_ == Phase::Ascent && (e.lost || e.leak || e.fire)) {
        e.active = true;
        e.start = sim.time();
    }
}

// The booster is hurt and everyone is still on it. The capsule can leave at once and lose
// the ship; or the ship can wait for thin air and split off, if the booster lasts that long.
void Autopilot::handleBooster(Sim& sim, const Body& b, Command& c) {
    Emergency& e = emergency_;
    const double t = sim.time(), since = t - e.start;
    const std::string alive = lower(count(e.engines)) + (e.engines == 1 ? " engine" : " engines");
    auto split = [&](const std::string& why) {
        c.separateStage = true;
        c.thrust = 0;
        decide(sim, why);
        enter(sim, Phase::Return);
        endEmergency(sim);
    };
    // Swinging side-on in thick air is what tears rockets apart, sooner with a soft tank.
    // Tests of the real thing abort on angle and spin too, before anything breaks.
    const double limit = lerp(100000, 200000, clamp(sim.gauges().boosterTanks[0].pressure / 250000, 0, 1));
    if (e.air * b.angleOfAttack / kDeg > limit) { abandon(sim, b, c, "The rocket is swinging side-on in thick air, so the crew is leaving now."); return; }
    if (!e.active || since < kReadTime) return;

    // Every plan starts by fighting the fire: the bottle costs nothing to use.
    if (e.fire && !e.purged) {
        e.purged = true;
        purgeTime_ = t;
        sim.controls.boosterPurge = true;
        if (plan == Plan::Judge && e.choice == Plan::Judge)
            decide(sim, count(e.lost) + (e.lost == 1 ? " engine is" : " engines are") + " out and the engine bay is burning, so the fire bottle goes in first.");
    }

    if (e.choice == Plan::Judge) {
        if (plan == Plan::Escape) { abandon(sim, b, c, "The booster is hit and burning, so the crew is leaving now."); return; }
        if (plan == Plan::SplitNow) { e.choice = plan; split("The booster is hit, so the ship breaks away at once."); return; }
        if (plan == Plan::HoldThenSplit) {
            e.choice = plan;
            decide(sim, "The booster still climbs on " + alive + ", so everyone stays on until the air is thin.");
        } else if (e.lift < 1.0 && !e.thinAir) {
            abandon(sim, b, c, "Only " + alive + " still work and that cannot hold the rocket up, so the crew is leaving.");
            return;
        } else if (e.purged) {
            // The gauge lags, so give the bottle a few seconds to show.
            if (e.fire && t - purgeTime_ > 7) { abandon(sim, b, c, "The fire bottle did not stop the fire, so the crew is leaving now."); return; }
            if (!e.fire && t - purgeTime_ > 3) {
                e.choice = Plan::HoldThenSplit;
                decide(sim, "The fire is out and " + alive + " still climb, so everyone stays on until the air is thin.");
            }
        } else if (since > 6) {
            // No fire. A slow leak or a dead engine is no reason to throw the flight away.
            const bool lasts = e.emptyIn > 45;
            e.choice = lasts ? Plan::CarryOn : Plan::HoldThenSplit;
            decide(sim, lasts ? "There is no fire and " + alive + " still climb, so the flight goes on."
                              : "There is no fire but the oxygen is draining, so the ship will split off in thin air.");
        }
    }
    // A fire that starts late reopens the question.
    if (e.choice == Plan::CarryOn && e.fire && e.oxygen > 0.04) e.choice = Plan::Judge;

    if (e.choice == Plan::HoldThenSplit) {
        const bool fading = e.lift < 0.95 && e.air > 4 * kThinAir && dot(b.vel, normalize(b.pos)) < 250;
        if (plan == Plan::Judge && e.fire && t - purgeTime_ > 7 && !e.thinAir) { abandon(sim, b, c, "The fire is back and the air is still too thick to split, so the crew is leaving now."); return; }
        if (fading) { abandon(sim, b, c, "Too few engines are left to reach thin air, so the crew is leaving now."); return; }
        const bool dry = e.oxygen < 0.004, spent = e.lift < 0.95 && e.air < 4 * kThinAir;
        if (!cutoff_ && (e.thinAir || dry || spent)) { cutoff_ = true; cutoffTime_ = t; }
        // Engines off first, or the booster would push straight back into the ship.
        bool quiet = true;
        for (const EngineGauge& x : sim.gauges().booster) quiet = quiet && x.chamberPressure < 0.1;
        if (cutoff_ && (quiet || t - cutoffTime_ > 3)) split(e.thinAir ? "The air is thin enough to split cleanly, so the ship leaves the booster and turns back."
                                            : "The booster has nothing left to give, so the ship leaves it and turns back.");
    } else if (e.choice == Plan::CarryOn && e.lift < 1.02 && e.oxygen > 0.02 && planet::altitude(b.pos) > 1500) {
        split("The booster can no longer climb, so the ship breaks away and turns back.");
    }
}

void Autopilot::watch(Sim& sim, const Body& b, Command& c) {
    if (b.status == BodyStatus::Clamped) return;
    const int shipIndex = b.find(ModuleKind::Ship);
    const Module& ship = b.modules[size_t(shipIndex)];
    const bool boosting = b.has(ModuleKind::Booster);
    const bool crewAboard = b.has(ModuleKind::Capsule);
    const double alt = planet::altitude(b.pos);
    const Orbit orbit = orbitOf(b.pos, b.vel);

    bool stuck = false;
    for (const Module& m : b.modules) stuck = stuck || m.jetStuck();
    if (stuck && length(b.spin) > 0.03) { c.isolateRcs = true; decide(sim, "Shutting off the stuck thruster"); }

    // A fire on the ship gets the bottle first. If that doesn't do it, nobody waits to see how long it lasts.
    const bool strike = sim.scenario().strike;
    const bool hot = strike ? sim.panel().reading(Read::ShipBayTemp).value > kHotBay - 273 && !sim.panel().disagree(Read::ShipBayTemp) && !boosting
                            : sim.gauges().shipBayTemp > kHotBay;
    shipHot_ = hot ? shipHot_ + Sim::kStep : 0;
    if (shipHot_ > 0) sim.controls.shipPurge = true;
    double hull = 1;
    for (const Module& m : b.modules) {
        if (m.kind == ModuleKind::Booster) continue;  // handleBooster() reads its gauges instead
        hull = std::min(hull, m.hull);
    }
    spinning_ = length(b.spin) > 0.9 ? spinning_ + Sim::kStep : std::max(0.0, spinning_ - Sim::kStep);

    auto abandon = [&](const std::string& why) { this->abandon(sim, b, c, why); };

    const double inTanks = strike ? std::min(sim.panel().reading(Read::ShipOxygen).value, sim.panel().reading(Read::ShipMethane).value) / 100
                                  : std::min(sim.gauges().shipTanks[0].level, sim.gauges().shipTanks[1].level);
    if (crewAboard && !abandoned_) {
        const bool landing = phase_ == Phase::Landing;
        if (shipHot_ > 7) abandon("Fire is spreading: getting the crew off");
        else if (hull < 0.3) abandon("Hull is failing: getting the crew off");
        else if (spinning_ > 2.5) abandon("Tumbling out of control: getting the crew off");
        else if (!boosting && orbit.perigee > 90000 && !(travelling() && trip_.leg >= Leg::Approach) && inTanks < 0.0015) abandon("Stranded in orbit: crew takes the capsule home");
        // Nothing left to point the ship with, or to push the floating propellant to the engines
        else if (strike && phase_ == Phase::Deorbit && orbit.perigee > 90000 && sim.time() - phaseStart_ > 900 && sim.panel().reading(Read::ThrusterFuel).value < 0.5) abandon("Stranded in orbit: crew takes the capsule home");
        else if (phase_ == Phase::Ascent && alt < 50000 && dot(b.vel, normalize(b.pos)) < (alt < 3000 ? -4 : -25)) abandon("Falling back: getting the crew off");
        else if (!landing && !boosting && phase_ != Phase::ShipBurn && phase_ != Phase::Orbit && phase_ != Phase::Return && alt < 9000 && alt > 2500) {
            // Last calm moment: would the ship land safely?
            const double p = planet::kSeaLevelPressure;
            const double thrust = std::max(maxThrust(ship, EngineGroup::Main, p), maxThrust(ship, EngineGroup::Landing, p));
            const Vec3 g = planet::toGround(b.pos, sim.time());
            if (thrust < b.mass * planet::kG0 * 1.3) abandon("Not enough thrust to land: crew takes the parachutes");
            else if (strike ? ship.usable() < 3600 : ship.prop < 2200) abandon("Not enough propellant to land: crew takes the parachutes");
            else if (ship.legs < 0.4) abandon("Landing legs are gone: crew takes the parachutes");
            else if (planet::isWater(g) && length(g - site_) > 6000) abandon("Coming down at sea: crew takes the parachutes");
            // A sick computer wastes thruster fuel, and the flaps alone cannot hold it steady.
            else if (ship.avionics < (ship.rcsProp > 0 ? 0.35 : 0.7)) abandon("Cannot trust the flight computer to land: crew takes the parachutes");
        }
        // Just before the air gets thick. The capsule has its own heat shield.
        else if (phase_ == Phase::Entry && alt > 85000 && alt < 125000 && length(b.vel) > 3000) {
            if (ship.shield < 0.55) abandon("Heat shield will not hold: crew rides the capsule down");
            else if (strike && ship.usable() < 4500) abandon("Too little propellant for the landing: crew rides the capsule down");
            else if (ship.prop < 2200) abandon("Tanks are empty, no way to land: crew rides the capsule down");
            else if (ship.flapHealth() < 0.4) abandon("Not enough control for entry: crew rides the capsule down");
        }
    }

    if (boosting && phase_ == Phase::Ascent && !abandoned_) handleBooster(sim, b, c);

    // In orbit or on the way up: is it still worth carrying on?
    if (strike) { if (plan != Plan::CarryOn) judgeOrbit(sim, b, c); }
    else if (phase_ == Phase::Orbit && !urgent_) {
        double air = 1;
        if (crewAboard) air = b.modules.back().cabinPressure;
        if (air < 0.6) { urgent_ = true; decide(sim, "Cabin is losing air: coming down right now"); }
        else if (ship.leak > 0 && ship.prop < 6000 + ship.leak * 45) { urgent_ = true; decide(sim, "Propellant is draining: coming down while we can"); }
        else if (ship.shield < 0.55 && crewAboard && orbit.perigee > 100000) decide(sim, "Heat shield is holed: crew will ride the capsule down");
    }
    if (phase_ == Phase::ShipBurn) {
        const double isp = 350;
        const double r = length(b.pos);
        const double vs = dot(b.vel, b.pos) / r;
        const double vh = std::sqrt(std::max(0.0, dot(b.vel, b.vel) - vs * vs));
        const double need = std::sqrt(planet::pull(r) / r) - vh;
        const double leakLoss = ship.leak > 0 ? ship.leak / (ship.leak + 330.0) : 0;
        const double have = deltaV(ship, b.mass, isp) * (1 - leakLoss);
        const double thrust = maxThrust(ship, EngineGroup::Main, 0) + maxThrust(ship, EngineGroup::Landing, 0);
        const double sinking = thrust / b.mass < planet::kG0 * (1 - vh * vh / (planet::pull(r) / r)) * 0.75;
        if (need > 300 && (have < need * 1.06 + 150 || sinking > 0)) {
            // Turning round costs roughly the speed we have, twice over.
            const double home = (vh - 465) * 1.6 + 500;
            decide(sim, have > home ? "Cannot reach orbit: turning back to base" : "Cannot reach orbit or base: coming down at sea");
            enter(sim, Phase::Return);
        }
    }
}

// ---- Flying the stack ------------------------------------------------------------------

void Autopilot::flyStack(Sim& sim, const Body& b, Command& c) {
    const double t = sim.time(), alt = planet::altitude(b.pos);
    const Vec3 up = normalize(b.pos);
    const Vec3 wind = airspeed(b);        // with the forecast wind: nobody on board can measure the real one
    const double pressure = planet::atmosphere(alt).pressure;
    const double r = length(b.pos), vs = dot(b.vel, up);
    const Vec3 horizontal = reject(b.vel, up);
    const double vh = length(horizontal);
    const Module& first = b.modules[0];

    c.useMain = true;
    c.useLanding = c.useAbort = false;
    c.maxRate = 0.12;
    c.shove = {};
    c.fine = false;
    c.follow = {};
    sticks_ = {};
    if (givenUp_ && b.has(ModuleKind::Booster)) {
        c.thrust = 0;
        c.nose = b.rot.rotate({0, 1, 0});
        return;
    }

    switch (phase_) {
        case Phase::Countdown:
            c.nose = up;
            c.belly = b.rot.rotate({0, 0, 1});
            c.thrust = 0;
            if (t >= kLaunchTime - 2.0) c.thrust = maxThrust(first, EngineGroup::Main, pressure);
            if (b.status == BodyStatus::Flying) enter(sim, Phase::Ascent);
            break;

        case Phase::Ascent: {
            // To the station: stay in the plane it goes round in. Else straight east.
            const Vec3 east = sim.station() ? inPlane(*sim.station(), b) : normalize(cross(planet::spinVector(), b.pos));
            // Tip over as the air thins, but never point far from where we are going
            // while the air is thick: that is what tears rockets apart.
            const double f = clamp((alt - 400) / 34000, 0, 1);
            double pitch = 84 * kDeg * std::pow(f, 0.85);
            // With engines out there may be little thrust to spare: hold the nose high
            // enough to keep climbing until the ship can take over.
            const double full = emergency_.lift * b.mass * planet::kG0;
            const double lift = b.mass * planet::kG0 * (alt < 45000 ? 1.3 : 0.9) / std::max(full, 1.0);
            pitch = std::min(pitch, std::acos(clamp(lift, 0.0, 1.0)));
            Vec3 nose = up * std::cos(pitch) + east * std::sin(pitch);
            if (b.dynamicPressure > 3000) {
                const Vec3 v = normalize(wind);
                const double a = angleBetween(v, nose), lim = lerp(6.0, 2.5, clamp(b.dynamicPressure / 30000, 0, 1)) * kDeg;
                if (a > lim) nose = normalize(lerp(v, nose, lim / a));
            }
            const bool holding = emergency_.active && emergency_.choice != Plan::CarryOn;
            // Hurt: go straight up, or lean back towards the base, as far as the side load allows.
            // It is the quickest way out of thick air and leaves the ship close enough to get home.
            if (holding) {
                const Vec3 v = normalize(wind);
                const Vec3 aim = normalize(up - normalize(reject(wind, up)) * 0.5);
                const double a = angleBetween(v, aim), lim = std::min(25.0, 70000 / std::max(b.dynamicPressure, 1.0)) * kDeg;
                nose = a > lim ? normalize(lerp(v, aim, lim / a)) : aim;
            }
            c.nose = nose;
            // Roll as it climbs, so that the belly ends up underneath: the side that can take the
            // wind if the ship has to turn back.
            c.belly = axisAngle(up, kPi * smoothstep(500, 6000, alt)).rotate(-east);
            double thrust = full;
            if (b.dynamicPressure > 27000) thrust *= lerp(1.0, 0.65, clamp((b.dynamicPressure - 27000) / 8000, 0, 1));
            thrust = std::min(thrust, b.mass * planet::kG0 * 4.0);  // keep it to 4 g
            // Hurt in thick air: ease off to spare the hull and starve the fire, but keep climbing.
            if (holding && b.dynamicPressure > 26000) thrust = std::min(thrust, b.mass * planet::kG0 * 1.25);
            c.thrust = cutoff_ ? 0 : thrust;
            if (cutoff_) break;
            if (std::min(sim.gauges().boosterTanks[0].level, sim.gauges().boosterTanks[1].level) < 0.004) {
                c.thrust = 0;
                if (first.engines[0].throttle < 0.1) {
                    c.separateStage = true;
                    if (sim.stagingJammed()) {
                        if (!abandoned_ && b.has(ModuleKind::Capsule)) {
                            abandoned_ = true;
                            c.separateCapsule = true;
                            capsulePhase_ = CapsulePhase::Escape;
                            capsuleStart_ = t;
                            escapeDir_ = b.rot.rotate({0, 1, 0});
                            decide(sim, "Stages will not separate: getting the crew off");
                        }
                    } else {
                        enter(sim, Phase::ShipBurn);
                    }
                }
            }
            break;
        }

        case Phase::ShipBurn: {
            const Vec3 east = sim.station() ? inPlane(*sim.station(), b) : normalize(reject(horizontal, up));
            const double full = maxThrust(first, EngineGroup::Main, 0);
            c.useLanding = full < 600000;
            double avail = full + (c.useLanding ? maxThrust(first, EngineGroup::Landing, 0) : 0);
            if (t - phaseStart_ < 2.0) { c.thrust = 0; c.nose = b.rot.rotate({0, 1, 0}); break; }
            const double target = std::sqrt(planet::pull(planet::kRadius + kTargetAltitude) / (planet::kRadius + kTargetAltitude));
            const double remaining = target - vh;
            avail = std::min(avail, b.mass * planet::kG0 * 4.0);
            const double accel = std::max(0.1, avail / b.mass);
            // Exhaust velocity makes the burn shorter than remaining / accel.
            const double ve = 3580;
            const double tgo = std::max(1.0, ve / accel * (1 - std::exp(-std::max(0.0, remaining) / ve)));
            if (tgo > 12) {
                const double T = tgo * 1.08;
                const double climb = 6 * (kTargetAltitude - alt - vs * T) / (T * T) + 2 * vs / T;
                const double weight = planet::pull(r) / (r * r) - vh * vh / r;
                holdPitch_ = std::asin(clamp((climb + weight) / accel, -0.5, 0.82));
            } else {
                const double weight = planet::pull(r) / (r * r) - vh * vh / r;
                holdPitch_ = std::asin(clamp((weight - vs * 0.12) / accel, -0.4, 0.4));
            }
            c.nose = east * std::cos(holdPitch_) + up * std::sin(holdPitch_);
            c.belly = -up;
            c.thrust = remaining < accel * 1.5 ? std::max(avail * 0.15, b.mass * remaining / 1.5) : avail;
            const Orbit o = orbitOf(b.pos, b.vel);
            if (remaining <= 0.5 || (o.perigee > kTargetAltitude - (sim.station() ? 6000 : 25000))) {
                c.thrust = 0;
                decide(sim, "Orbit reached");
                if (sim.station()) go(sim, Leg::WaitBoost, Phase::Phasing);
                else enter(sim, Phase::Orbit);
            }
            break;
        }

        case Phase::Phasing: case Phase::Rendezvous: case Phase::Approach: case Phase::Hold: case Phase::FinalApproach:
        case Phase::Docked: case Phase::Undocking: case Phase::Departing:
            flyStation(sim, b, c);
            break;

        case Phase::Orbit: {
            c.thrust = 0;
            c.nose = -normalize(horizontal);
            c.belly = -up;
            c.maxRate = 0.06;
            if (sim.station()) { c.maxRate = 0.03; c.fine = true; c.follow = cross(b.pos, b.vel) / dot(b.pos, b.pos); }
            // Home from the station is a burn like any other: read up, typed in, checked, enabled
            const bool entered = trip_.planned && burn_.name == "Deorbit";
            if (entered && !urgent_ && !divert_) {
                homeAt_ = burn_.time;
                if (t > burn_.time - 150) { decide(sim, "Heading home"); enter(sim, Phase::Deorbit); }
                else flyBurn(sim, b, c);
                break;
            }
            if (sim.station() && !urgent_ && !divert_ && homeAt_ - t < 700 && homeAt_ - t > 200) { planHome(sim, b); if (trip_.planned) break; }
            if (t < nextPredict_) break;
            nextPredict_ = t + 1.0;
            const Pass pass = lookHome(sim, b, t);
            if (!pass.hit.valid) break;
            impact_ = pass.hit;
            // Looking ahead is expensive, so only do it often when the moment is close.
            const double ahead = pass.miss > 0 ? pass.miss : pass.miss + 2 * kPi * planet::kRadius;
            nextPredict_ = t + clamp(ahead / 7300 * 0.4, 1.0, 60.0);
            if (!divert_) homeAt_ = pass.start;
            const bool close = divert_ || std::abs(asideAt(b, t + pass.hit.time)) < kMostAside;
            const bool crossed = lastMiss_ > 0 && pass.miss <= 0 && lastMiss_ - pass.miss < 200000 && close;
            lastMiss_ = pass.miss;
            const bool settled = dot(b.rot.rotate({0, 1, 0}), c.nose) > 0.98;
            if (urgent_ || crossed) {
                if (!urgent_ || settled) {
                    if (!urgent_) decide(sim, "Heading home");
                    enter(sim, Phase::Deorbit);
                }
            }
            break;
        }

        case Phase::Deorbit: {
            c.nose = -normalize(horizontal);
            c.belly = -up;
            const double full = maxThrust(first, EngineGroup::Main, 0);
            if (!urgent_ && trip_.planned && burn_.name == "Deorbit" && full + maxThrust(first, EngineGroup::Landing, 0) > 0) {
                c.thrust = 0;
                if (!flyBurn(sim, b, c)) break;
                if (orbitOf(b.pos, b.vel).perigee < 100000) { trip_.planned = false; c.thrust = 0; fromOrbit_ = true; enter(sim, Phase::Entry); }
                else if (flying_) trip_.planned = false;            // it stopped short: the old way does the rest
                break;
            }
            c.useLanding = full <= 0;
            c.thrust = std::max(full * 0.35, c.useLanding ? maxThrust(first, EngineGroup::Landing, 0) : 0.0);
            if (t >= nextPredict_) {
                nextPredict_ = t + 0.2;
                impact_ = predictImpact(b.pos, b.vel, t, b.mass, kFalling, kEntryLift, &sim.weather());
            }
            const Orbit o = orbitOf(b.pos, b.vel);
            bool done = o.perigee < (urgent_ ? -60000 : -320000);
            if (!urgent_ && impact_.valid && o.perigee < 60000) {
                const Vec3 centre{0, planet::kRadius, 0};
                const Vec3 a = normalize(impact_.pos + centre), s = normalize(site_ + centre);
                const Vec3 track = planet::groundRotation(t).unrotate(normalize(cross(b.pos, b.vel)));
                done = done || dot(cross(a, s), track) >= 0;  // no longer overshooting
            }
            if (done || first.prop < 2500) { c.thrust = 0; fromOrbit_ = true; enter(sim, Phase::Entry); }
            if (c.useLanding && maxThrust(first, EngineGroup::Landing, 0) <= 0 && !abandoned_ && b.has(ModuleKind::Capsule)) {
                abandoned_ = true;
                c.separateCapsule = true;
                capsulePhase_ = CapsulePhase::Escape;
                capsuleStart_ = t;
                escapeDir_ = -normalize(horizontal);
                decide(sim, "No engines left to come down: crew takes the capsule");
            }
            break;
        }

        case Phase::Return: {
            // Aim the unpowered fall at the landing site: push along the miss.
            const double fullMain = maxThrust(first, EngineGroup::Main, pressure);
            const double fullLanding = maxThrust(first, EngineGroup::Landing, pressure);
            c.useLanding = fullMain < b.mass * planet::kG0 * 1.3;
            const double avail = std::min(fullMain + (c.useLanding ? fullLanding : 0.0), b.mass * planet::kG0 * 3.5);
            if (b.has(ModuleKind::Booster)) break;
            if (t >= nextPredict_) {
                nextPredict_ = t + 0.2;
                impact_ = predictImpact(b.pos, b.vel, t, 32000, kFalling, 0, &sim.weather());
            }
            const Vec3 here = planet::toGround(b.pos, t);
            Vec3 miss = (impact_.valid ? site_ - impact_.pos : site_ - here);
            miss.y = 0;
            const Vec3 missWorld = reject(planet::groundRotation(t).rotate(miss), up);
            const double fall = std::max(25.0, impact_.time);
            const double needed = length(missWorld) / fall;
            // Stay high enough to have time to turn round and get light.
            const double floorAlt = 14000 + std::max(0.0, first.prop - 25000) * 0.12;
            double lift = clamp((floorAlt - alt) / 8000 - vs / 220, -0.2, 2.5);
            if (b.mass > 90000 && alt < 45000) lift = std::max(lift, 1.6);
            c.nose = normalize(normalize(missWorld) * clamp(needed / 60, 0.05, 1) + up * lift);
            if (b.dynamicPressure > 1500) {
                const Vec3 v = normalize(wind);
                const double a = angleBetween(v, c.nose), q = b.dynamicPressure;
                const double lim = (q > 6000 ? lerp(25.0, 5.0, clamp((q - 6000) / 9000, 0, 1)) : lerp(90.0, 25.0, (q - 1500) / 4500)) * kDeg;
                if (a > lim && vs > 0) c.nose = normalize(lerp(v, c.nose, lim / a));
            }
            c.belly = needed > 15 ? -missWorld : b.rot.rotate({0, 0, 1});
            c.maxRate = 0.3;
            const bool heavy = first.prop > kLandingPropellant + 3000;
            const bool pointed = dot(b.rot.rotate({0, 1, 0}), c.nose) > 0.9;
            c.thrust = pointed || alt < 5000 ? avail : avail * 0.3;
            if (needed < 25 && lift < 0.4) c.thrust = std::max(avail * 0.12, b.mass * needed);
            // Nose first in thick air the ship wants to swap ends. Only the engines hold it.
            if (b.dynamicPressure > 3000 && vs > 0) c.thrust = std::max(c.thrust, avail * 0.42);
            c.dumpPropellant = heavy && alt > 2500 && (needed < 250 || first.prop > 60000);
            const bool onTarget = needed < 4 && lift < 0.4 && !heavy;
            if (onTarget || first.prop < kLandingPropellant * 0.6 || (vs < 0 && alt < 3500 && !heavy)) {
                c.thrust = 0;
                c.dumpPropellant = false;
                enter(sim, Phase::Entry);
            }
            break;
        }

        case Phase::Entry:
            glide(sim, b, c);
            break;
        case Phase::Landing:
            land(sim, b, c);
            break;
        case Phase::Down:
        case Phase::Lost:
            c.thrust = 0;
            break;
    }
}

// How far to the side of this orbit the base will be, in metres.
double Autopilot::asideAt(const Body& b, double t) const {
    const Vec3 base = normalize(planet::toInertial(site_, t));
    return std::asin(dot(base, normalize(cross(b.pos, b.vel)))) * planet::kRadius;
}

// The base turns with the planet, the orbit does not. Only some passes come close enough to glide over.
double Autopilot::passHome(const Body& b, double next, double descent) const {
    const Orbit o = orbitOf(b.pos, b.vel);
    const double a = planet::kRadius + 0.5 * (o.perigee + o.apogee), round = 2 * kPi / (std::sqrt(planet::pull(a) / (a * a * a)) - length(planet::spinVector()));
    for (int i = 0; i < 20; ++i) if (std::abs(asideAt(b, next + i * round + descent)) < kMostAside) return next + i * round;
    return next + 20 * round;
}

// Where would a burn right now end, and how long until one would end at the base?
Autopilot::Pass Autopilot::lookHome(const Sim& sim, const Body& b, double t) const {
    const Vec3 along = normalize(reject(b.vel, normalize(b.pos)));
    Pass p;
    p.hit = predictImpact(b.pos, b.vel - along * burnDown(b), t, b.mass, kFalling, kEntryLift, &sim.weather());
    if (!p.hit.valid) return p;
    const Vec3 centre{0, planet::kRadius, 0};
    const Vec3 a = normalize(p.hit.pos + centre), s = normalize(site_ + centre);
    const Vec3 track = planet::groundRotation(t).unrotate(normalize(cross(b.pos, b.vel)));
    // Positive while a burn now would fall short of the base
    p.miss = std::atan2(dot(cross(a, s), track), dot(a, s)) * planet::kRadius;
    p.start = passHome(b, t + (p.miss > 0 ? p.miss : p.miss + 2 * kPi * planet::kRadius) / 7300, p.hit.time);
    return p;
}

// Belly to the wind. Tilting the nose into the airflow makes lift, which steers.
void Autopilot::planHome(Sim& sim, const Body& b) {
    const double t = sim.time();
    Body there = b;
    double when = homeAt_;
    Pass pass;
    for (int i = 0; i < 5; ++i) {
        there.pos = b.pos; there.vel = b.vel;
        coast(there.pos, there.vel, when - t, b.mass);
        pass = lookHome(sim, there, when);
        if (!pass.hit.valid || std::abs(pass.miss) > 3e6) return;
        when += pass.miss / 7300;
        if (when < t + 120) return;
    }
    const Vec3 along = normalize(reject(there.vel, normalize(there.pos)));
    planBurn(sim, b, "Deorbit", when, along * -burnDown(there));
}

void Autopilot::glide(const Sim& sim, const Body& b, Command& c) {
    const double t = sim.time(), alt = planet::altitude(b.pos);
    const Vec3 up = normalize(b.pos);
    const Vec3 wind = airspeed(b);
    const Vec3 v = normalize(wind);
    const Module& ship = b.modules[0];
    c.thrust = 0;
    c.maxRate = 0.18;  // the flaps are strong but slow, so turn gently
    // Both levels have to agree that there is too much: one stuck gauge must not empty the tanks
    double spare = ship.prop;
    if (sim.scenario().strike) {
        const Panel& p = sim.panel();
        spare = std::min(spare, std::min(p.reading(Read::ShipOxygen).value, p.reading(Read::ShipMethane).value) / 100 * (ship.tanks[0].capacity + ship.tanks[1].capacity));
    }
    c.dumpPropellant = spare > kLandingPropellant + 4000 && alt < 60000;

    if (t >= nextPredict_) {
        nextPredict_ = t + (alt > 20000 ? 1.0 : 0.25);
        const bool fast = fromOrbit_ && length(wind) > kFastEntry;
        impact_ = predictImpact(b.pos, b.vel, t, b.mass, kFalling, fast ? entryLift_ : 0, &sim.weather());
        if (fast) aimEntry(sim, b, t);
        else if (impact_.valid) {
            Vec3 miss = site_ - impact_.pos;
            // The landing flip burns sideways before it burns up. Leave room for that.
            // Settle on one heading for that, or the aim would circle round with the nose.
            if (alt < 12000 && length(approach_) < 0.5) {
                // In line with the wind near the ground, nose or tail to it: low down the ship can only steer along its length
                const Vec3 blows = reject(fromLocal(b.pos, sim.weather().forecast(800, t)), up), nose = b.rot.rotate({0, 1, 0});
                approach_ = normalize(reject(planet::groundRotation(t).unrotate(length(blows) < 3 ? nose : dot(blows, nose) > 0 ? blows : -blows), siteUp()));
            }
            miss -= approach_ * kFlipReach;
            miss = divert_ ? reject(miss, siteUp()) : Vec3{miss.x, 0, miss.z};
            const bool reachable = length(miss) < 400000;
            // Split the miss into along-track and cross-track. Along-track is steered by
            // lift in the vertical plane, which also works while still flying level.
            const Vec3 world = planet::groundRotation(t).rotate(miss);
            const Vec3 flat = reject(wind, up);
            Vec3 liftWant;
            if (length(flat) > 3) {
                const Vec3 h = normalize(flat), n = normalize(reject(up, v)), side = cross(h, up);
                liftWant = n * dot(world, h) + side * dot(world, side);
            } else {
                liftWant = reject(world, v);
            }
            const double time = std::max(8.0, impact_.time);
            const double drag = std::max(0.5, b.dynamicPressure * kFalling.at(b.mach) / b.mass);
            // High up, lift bends the path; low down, drag eats sideways speed as fast as
            // lift makes it. The two terms cover the two cases.
            const double e = length(liftWant);
            steer_ = std::min(std::atan(4.0 * e * (3.0 / (time * time * drag) + 1.0 / (time * std::max(30.0, length(wind))))), kMaxSteer);
            // Out of range, or digging in too hard: hold the nose up instead. That stretches
            // the entry out and keeps the braking gentle.
            const bool harsh = b.has(ModuleKind::Capsule) && b.gLoad > 5 && alt > 25000 && dot(liftWant, up) < 0;
            if ((!reachable || harsh) && length(wind) > 1500) {
                liftWant = normalize(reject(up, v));
                steer_ = 16 * kDeg;
            }
            steer_ *= clamp((alt - flipHeight_) / 700, 0, 1);  // level off before the flip
            if (length(liftWant) > 0.5) lift_ = normalize(liftWant);
        }
    }
    // Pointing along +L with a tilt equals pointing along -L with the opposite tilt.
    const Vec3 nose = b.rot.rotate({0, 1, 0});
    Vec3 axis = normalize(reject(lift_, v), anyPerpendicular(v));
    // Turning the whole ship to face a tiny miss is not worth it.
    if (std::abs(steer_) < 3 * kDeg) axis = normalize(reject(nose, v), axis);
    double tilt = steer_;
    if (alt < 3500 && length(approach_) > 0.5) {
        const Vec3 ahead = normalize(reject(planet::groundRotation(t).rotate(approach_), v), axis);
        tilt *= dot(axis, ahead);
        axis = ahead;
    }
    if (b.dynamicPressure < 20) {
        // No air yet: get into position, belly down the flight path, nose up.
        axis = normalize(reject(up, v), anyPerpendicular(v));
        tilt = 0;
    }
    if (dot(axis, nose) < 0) { axis = -axis; tilt = -tilt; }
    // Until the ship has turned to face that way, lift would push it somewhere else.
    tilt *= dot(axis, normalize(reject(nose, v), axis));
    // Turn flat to the wind a little at a time. Asked for too much, the flaps roll the ship, and the
    // wind on its side then holds it where it is.
    const Vec3 now = normalize(reject(nose, v), axis);
    if (const double turn = angleBetween(now, axis); alt < 30000 && turn > kFlatLead) axis = axisAngle(normalize(cross(now, axis), v), kFlatLead).rotate(now);
    c.nose = axis * std::cos(tilt) + v * std::sin(tilt);
    c.belly = v;

    // Time to flip upright and light the engines?
    const double p = planet::kSeaLevelPressure;
    const double main = maxThrust(ship, EngineGroup::Main, p), backup = maxThrust(ship, EngineGroup::Landing, p);
    const double thrust = std::max(main, backup) * 0.7;
    const double speed = -dot(wind, up);
    const double brake = std::max(1.0, thrust / b.mass - planet::kG0);
    double wait = 7;
    for (const Engine& e : ship.engines) if (e.group == EngineGroup::Main) { wait += e.startTime - 2 + 0.5 * (e.throttleTime - 3.3); break; }
    flipHeight_ = clamp(speed * wait + speed * speed / (2 * brake) + 60, 250.0, 5000.0);
    if (alt < flipHeight_) enter(sim, Phase::Landing);
}

// From orbital speed: how much lift reaches the base? Fly the rest of the entry in the head
// twice, with the present lift and a little more, and correct from the difference.
void Autopilot::aimEntry(const Sim& sim, const Body& b, double t) {
    const Vec3 up = normalize(b.pos), v = normalize(airspeed(b));
    const Vec3 ahead = normalize(reject(v, up)), side = cross(ahead, up);
    double aside = 0;
    if (impact_.valid) {
        const Vec3 centre{0, planet::kRadius, 0};
        const Quat g = planet::groundRotation(t);
        // Distances along the ground, measured round the planet from here
        auto along = [&](const Vec3& ground) {
            const Vec3 p = normalize(g.rotate(ground + centre));
            return std::atan2(dot(p, ahead), dot(p, up)) * planet::kRadius;
        };
        auto across = [&](const Vec3& ground) { return dot(g.rotate(ground + centre), side); };
        const double miss = along(site_) - along(impact_.pos);
        aside = across(site_) - across(impact_.pos);
        const Impact more = predictImpact(b.pos, b.vel, t, b.mass, kFalling, entryLift_ + 0.04, &sim.weather());
        const double gain = more.valid ? (along(more.pos) - along(impact_.pos)) / 0.04 : 0;
        if (gain > 1000) entryLift_ += clamp(miss / gain, -0.02, 0.02);
    }
    entryLift_ = clamp(entryLift_, kLeastLift, kMostLift);
    // Digging in too hard: more lift, whatever it does to the aim.
    const double up1 = b.gLoad > 3.2 ? kMostLift : entryLift_;
    // Sideways lift adds speed in step with the speed drag takes away, mostly in the last minutes.
    const double speed = length(airspeed(b));
    const double sideways = clamp(aside / (speed * clamp(impact_.time * 0.4, 20, 100)), -0.25, 0.25);
    const Vec3 want = normalize(reject(up, v)) * up1 + side * sideways;
    steer_ = std::min(std::atan(length(want)), kMaxSteer);
    lift_ = normalize(want);
}

void Autopilot::land(const Sim& sim, const Body& b, Command& c) {
    const double t = sim.time();
    const Vec3 up = normalize(b.pos);
    const Module& ship = b.modules[0];
    const double p = planet::kSeaLevelPressure;
    const double main = maxThrust(ship, EngineGroup::Main, p), backup = maxThrust(ship, EngineGroup::Landing, p);
    c.useMain = main > b.mass * planet::kG0 * 1.25 || main > backup;
    c.useLanding = !c.useMain || main < b.mass * planet::kG0 * 1.6;
    const double avail = (c.useMain ? main : 0) + (c.useLanding ? backup : 0);

    const Vec3 vel = b.vel - planet::airVelocity(b.pos);  // relative to the ground below
    const double height = std::max(0.0, planet::altitude(b.pos) - b.cg - 2.5);
    const Vec3 miss = reject(planet::toInertial(site_, t) - b.pos, up);
    const Vec3 slide = reject(vel, up);

    // Follow the speed profile of a constant, comfortable braking burn.
    const double brake = clamp(0.62 * avail / b.mass - planet::kG0, 0.8, 16);
    // The last metres more softly: engines need a second to throttle down
    double lag = 3.3, slow = 1;
    for (const Engine& e : ship.engines) if (e.group == EngineGroup::Main) { lag = e.throttleTime; slow = std::max(1.0, std::sqrt(15 * kDeg / e.swing)); break; }
    const double soft = std::min(brake, 3.5 * std::min(1.0, 3.3 / lag)), low = std::min(std::max(0.0, height - 3), 14.0);
    double wantDown = std::sqrt(2 * soft * low + 2 * brake * std::max(0.0, height - 17)) * 0.94 + 1.1;
    // Never set down sliding fast: wait just above the ground until it stands still, wherever that is,
    // and then come down the rest slowly
    const double sliding = height < 40 ? smoothstep(1.2, 3, length(slide)) : 0;
    if (height < 25 && length(slide) > 3.5) waited_ = true;
    if (waited_) wantDown = std::min(wantDown, lerp(1 + 0.2 * height, std::max(0.0, (height - 8) * 0.4), sliding));
    const double down = -dot(vel, up);
    // Close to the ground, count on what the engines will still do before they answer. Otherwise the
    // ship stops too high, and drops the last metres.
    const double along = waited_ ? 0 : height > 17 ? brake : height > 3 ? soft : 0;   // how hard the profile brakes here
    double pushing = 0;
    for (const Engine& e : ship.engines) pushing += e.throttle * e.maxThrust(p);
    const double off = height > 17 ? 0 : pushing / b.mass - planet::kG0 - along * 0.88;
    const double comes = off * std::abs(off) * lag * b.mass / (2 * std::max(avail, 1.0));
    double climb = (down - comes - wantDown) * 1.6;
    if (down > wantDown * 0.85) climb += along * 0.88;
    const double vertical = planet::kG0 + climb;

    // Slow bells: correct a drift more gently, or the ship swings from side to side
    const double tgo = std::max(2.2, 2 * height / std::max(down, 3.0));
    // Drift towards the pad, but never faster than a gentle lean can stop again in time.
    // Too far away: just null the drift.
    const double reachable = length(miss) > 600 || waited_ ? 0 : 1;
    const Vec3 drift = normalize(miss) * (reachable / (slow * slow * slow) * std::min(length(miss) / (0.55 * tgo), 0.6 * tgo));
    Vec3 push = (drift - slide) * (3.6 / tgo);
    const double limit = std::max(vertical, 3.0) * std::tan(lerp(5.0, 16.0 / slow, clamp((height - 12) / 28, 0, 1)) * kDeg);
    if (length(push) > limit) push = normalize(push) * limit;

    const Vec3 a = push + up * std::max(vertical, 3.0);
    c.nose = normalize(a);
    // Swing straight up without rolling. Lying flat, "keep the belly where it is" has no answer.
    const Vec3 now = b.rot.rotate({0, 1, 0});
    c.belly = axisAngle(normalize(cross(now, c.nose), anyPerpendicular(now)), angleBetween(now, c.nose)).rotate(b.rot.rotate({0, 0, 1}));
    c.maxRate = 0.7;
    const double facing = dot(b.rot.rotate({0, 1, 0}), c.nose);
    // Keep every engine lit until nearly down: they steer, and a restart takes two seconds.
    const bool falling = facing < 0.85 || (height > 25 && down > wantDown * 0.5);
    const bool upright = dot(b.rot.rotate({0, 1, 0}), up) > 0.8;           // leaning the wrong way is no reason not to brake
    c.thrust = clamp(facing > 0.85 || upright ? length(a) * b.mass : 0, avail * (falling ? 0.42 : 0.08), avail);
    c.legs = true;
    c.dumpPropellant = false;
}

// ---- Flying the capsule --------------------------------------------------------------------

void Autopilot::flyCapsule(Sim& sim, const Body& b, Command& c) {
    const double t = sim.time(), alt = planet::altitude(b.pos);
    const Vec3 up = normalize(b.pos);
    const Vec3 wind = airspeed(b);
    const double vs = dot(wind, up);
    const Module& m = b.modules[0];
    const double pressure = planet::atmosphere(alt).pressure;
    const Orbit o = orbitOf(b.pos, b.vel);
    auto go = [&](CapsulePhase p) { capsulePhase_ = p; capsuleStart_ = t; };
    if (capsulePhase_ == CapsulePhase::Attached) go(CapsulePhase::Coast);  // thrown clear by a blast

    c.useAbort = true;
    c.thrust = 0;
    c.belly = b.rot.rotate({0, 0, 1});
    c.maxRate = 0.6;
    c.nose = normalize(-wind, up);  // shield first
    if (m.jetStuck()) c.isolateRcs = true;

    switch (capsulePhase_) {
        case CapsulePhase::Escape: {
            const bool orbital = o.perigee > 90000;
            c.nose = escapeDir_;
            const double burn = orbital ? 0.8 : alt > 60000 ? 1.5 : 4.0;
            c.thrust = maxThrust(m, EngineGroup::Abort, pressure);
            if (t - capsuleStart_ > burn || m.prop <= 0) go(orbital ? CapsulePhase::Deorbit : CapsulePhase::Coast);
            break;
        }
        case CapsulePhase::Deorbit: {
            c.nose = -normalize(reject(b.vel, up));
            if (dot(b.rot.rotate({0, 1, 0}), c.nose) > 0.97) c.thrust = maxThrust(m, EngineGroup::Abort, 0) * 0.3;
            if (o.perigee < 20000 || m.prop <= 0) go(CapsulePhase::Coast);
            break;
        }
        case CapsulePhase::Coast:
            if (o.perigee > 90000 && m.prop > 100) { go(CapsulePhase::Deorbit); break; }
            // Low aborts have no time to be picky; high ones wait for thicker air.
            if (vs < 5 && alt < 7500 && b.dynamicPressure < 14500) go(CapsulePhase::Drogues);
            break;
        case CapsulePhase::Drogues: {
            c.drogues = true;
            int drogues = 0;
            for (const Parachute& p : m.chutes) drogues += !p.main && p.working;
            const bool slow = b.dynamicPressure < 2300;
            // At 1,800 m like Dragon, or as soon as the small ones have had time to work after an escape low down
            if (alt < 1800 || (slow && alt < 4000 && t - capsuleStart_ > 60) || (drogues == 0 && b.dynamicPressure < 2700)) go(CapsulePhase::Mains);
            break;
        }
        case CapsulePhase::Mains:
            c.mains = true;
            break;
        case CapsulePhase::Attached:
        case CapsulePhase::Down:
            break;
    }
}

// ---- Afterwards ------------------------------------------------------------------------

Verdict Autopilot::explain(const Sim& sim) const {
    if (sim.scenario().strike) return explainStrike(sim);
    const Outcome& o = sim.outcome();
    Verdict v;
    const bool crewLost = o.crew == CrewFate::Lost, shipHome = o.ship == ShipFate::Recovered || o.ship == ShipFate::Damaged;
    v.title = crewLost ? (shipHome ? "Crew lost" : "Crew and ship lost") : shipHome ? "Everyone home, ship and all" : "Crew saved, ship lost";

    double hit = -1, split = -1, escape = -1;
    const Event* fatal = nullptr;    // the last disaster up to the moment the crew died, or up to the end
    for (const Event& e : sim.events()) {
        if (e.type == EventType::Impact && hit < 0) hit = e.time;
        if (e.type == EventType::Staging) split = e.time;
        if (e.type == EventType::CapsuleSeparation) escape = e.time;
        const bool disaster = e.type == EventType::Explosion || e.type == EventType::Breakup || e.type == EventType::Crash;
        if (disaster && (crewLost_ < 0 || e.time <= crewLost_ + 0.1) && !(fatal && fatal->time == e.time)) fatal = &e;
        if (e.type == EventType::Impact || disaster || e.type == EventType::Splashdown || e.type == EventType::Touchdown || e.type == EventType::StagingFailed || e.type == EventType::ChuteTorn)
            if (v.moments.empty() || e.time - v.moments.back().time > 0.2) v.moments.push_back({e.time, e.text});
    }
    v.moments.insert(v.moments.end(), decisions_.begin(), decisions_.end());
    std::stable_sort(v.moments.begin(), v.moments.end(), [](const Decision& a, const Decision& b) { return a.time < b.time; });

    // Counted from the hit, which is the clock that mattered.
    const double from = hit >= 0 ? hit : emergency_.start;
    const std::string mark = hit >= 0 ? " after the hit" : " after the trouble started";
    if (crewLost) {
        if (fatal && from > 0) v.reason = fatal->text + " " + seconds(fatal->time - from) + mark + (escape >= 0 && escape < fatal->time ? "." : ", with the crew still aboard.");
        else v.reason = fatal ? fatal->text + "." : "The crew did not survive the forces of the flight.";
    } else if (from <= 0) {
        v.reason = escape >= 0 ? "The crew left in the capsule and came down on parachutes." : "Nothing went badly wrong.";
    } else if (shipHome) {
        v.reason = split >= from && emergency_.choice == Plan::HoldThenSplit
                       ? "Holding on for " + seconds(split - from) + " got the ship to thin air, where it could split off cleanly."
                 : split >= from && emergency_.choice == Plan::SplitNow ? "The ship broke away " + seconds(split - from) + mark + " and got clear of the booster."
                       : "The damage was small enough to fly with.";
    } else if (escape >= from) {
        v.reason = split >= from && split < escape ? "The ship got away from the booster but could not land, so the crew came home by parachute."
                                                   : "Leaving in the capsule " + seconds(escape - from) + mark + " got the crew clear of the booster.";
    } else {
        v.reason = "The capsule was thrown clear when the rocket came apart.";
    }
    return v;
}

}  // namespace salvus
