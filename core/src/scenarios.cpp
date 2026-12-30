#include "salvus/sim.hpp"

namespace salvus {

const char* name(HazardType t) {
    switch (t) {
        case HazardType::Meteoroid: return "Meteoroid strike";
        case HazardType::OrbitalDebris: return "Orbital debris strike";
        case HazardType::EngineFailure: return "Engine failure";
        case HazardType::EngineExplosion: return "Engine explosion";
        case HazardType::TankLeak: return "Tank leak";
        case HazardType::Fire: return "Fire";
        case HazardType::GimbalJam: return "Steering jam";
        case HazardType::FinLoss: return "Control surface loss";
        case HazardType::StuckThruster: return "Stuck thruster";
        case HazardType::StagingJam: return "Stages will not separate";
        case HazardType::ShieldDamage: return "Heat shield damage";
        case HazardType::CabinLeak: return "Cabin leak";
        case HazardType::ParachuteFault: return "Parachute fault";
        case HazardType::LandingGearFault: return "Landing leg fault";
        case HazardType::AvionicsFault: return "Flight computer fault";
        case HazardType::Count: break;
    }
    return "";
}
const char* name(ShipFate f) {
    switch (f) {
        case ShipFate::Flying: return "In flight";
        case ShipFate::Recovered: return "Recovered";
        case ShipFate::Damaged: return "Recovered, damaged";
        case ShipFate::Lost: return "Lost";
        case ShipFate::Docked: return "At the station";
    }
    return "";
}
const char* name(CrewFate f) {
    switch (f) {
        case CrewFate::Flying: return "In flight";
        case CrewFate::Safe: return "Safe";
        case CrewFate::Injured: return "Alive, injured";
        case CrewFate::Lost: return "Lost";
    }
    return "";
}

const std::vector<Scenario>& scenarios() {
    using H = HazardType;
    using M = ModuleKind;
    const StartPoint pad = StartPoint::Pad, orbit = StartPoint::Orbit;
    static const std::vector<Scenario> list = {
        {"station", "Station delivery", "Four people and two tonnes of supplies for the space station.", pad, {}, true, true, true},
        {"orbit-strike", "First flight", "Launch, once round the planet, and home. That is the plan.", pad, {}, false, true},
        {"nominal", "A good day", "Launch, one orbit, and home again.", pad, {}},
        {"meteor-ascent", "Struck on the way up", "A space rock tears open the booster a minute after launch.", pad,
         {{H::Meteoroid, 62, 0.75, M::Booster, 0.12, 0.8, 20, 500, 0.25, 0, 3, true}}},
        {"engine-out", "Engines out", "Three booster engines quit just after liftoff.", pad,
         {{H::EngineFailure, 28, 0.33, M::Booster, 0, 0}}},
        {"booster-fire", "Fire in the engine bay", "A booster engine blows up and starts a fire.", pad,
         {{H::EngineExplosion, 45, 0.9, M::Booster, 0, 0}, {H::Fire, 45.5, 0.5, M::Booster, 0, 1}}},
        {"upper-leak", "Losing propellant", "The ship springs a leak soon after staging.", pad,
         {{H::TankLeak, 205, 0.45, M::Ship, 0.4, 1.0}}},
        {"no-staging", "Stuck together", "The stages refuse to separate.", pad,
         {{H::StagingJam, 0, 1, M::Booster, 0, 0}}},
        {"debris-orbit", "Hit in orbit", "Orbital debris rips into the ship.", orbit,
         {{H::OrbitalDebris, 40, 0.6, M::Ship, 0.45, 1.2}}},
        {"shield-orbit", "Holed heat shield", "Debris tears open the heat shield before entry.", orbit,
         {{H::ShieldDamage, 60, 0.75, M::Ship, 0.5, 1.57}}},
        {"dead-mains", "No main engines", "The main engines die in orbit. Only the landing thrusters are left.", orbit,
         {{H::EngineFailure, 30, 1.0, M::Ship, 0, 0}}},
        {"tumble", "Tumbling", "A thruster jams open in orbit and spins the ship up.", orbit,
         {{H::StuckThruster, 30, 1.0, M::Ship, 0, 0}}},
        {"cabin-leak", "Losing air", "The cabin is holed. The clock is running.", orbit,
         {{H::CabinLeak, 40, 0.15, M::Capsule, 0.5, 0}}},
    };
    return list;
}

const Scenario* findScenario(const std::string& id) {
    for (const Scenario& s : scenarios()) if (s.id == id) return &s;
    return nullptr;
}

Scenario randomScenario(uint64_t seed) {
    Rng rng(seed * 7919 + 17);
    Scenario s;
    s.id = "random";
    s.title = "Surprise";
    s.summary = "Something will go wrong. Nobody knows what.";
    s.start = rng.chance(0.65) ? StartPoint::Pad : StartPoint::Orbit;
    const bool pad = s.start == StartPoint::Pad;
    const int count = rng.chance(0.3) ? 2 : 1;
    double when = pad ? rng.range(12, 480) : rng.range(20, 900);
    for (int i = 0; i < count; ++i) {
        Hazard h;
        h.type = HazardType(rng.index(int(HazardType::Count)));
        if (!pad && h.type == HazardType::StagingJam) h.type = HazardType::OrbitalDebris;
        if (pad && h.type == HazardType::OrbitalDebris && when < 400) h.type = HazardType::Meteoroid;
        h.time = h.type == HazardType::StagingJam ? 0 : when;
        h.severity = rng.range(0.1, 1.0);
        const double pick = rng.uniform();
        // Hits follow size: the booster is the biggest target while it is there.
        h.target = pad && when < 160 && pick < 0.6 ? ModuleKind::Booster : pick < 0.88 ? ModuleKind::Ship : ModuleKind::Capsule;
        h.height = rng.range(0.03, 0.97);
        h.azimuth = rng.range(0, 2 * kPi);
        s.hazards.push_back(h);
        when += rng.range(2, 120);
    }
    return s;
}

}  // namespace salvus
