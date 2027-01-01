// The numbers of the rocket itself, all in one place. See design.hpp for what the builder will do with them.
#include "salvus/design.hpp"

namespace salvus {
namespace {

ModuleDesign booster() {
    ModuleDesign d;
    d.kind = ModuleKind::Booster;
    d.length = 44; d.radius = 3;
    d.dryMass = 35600; d.dryCg = 17;                               // typed in. Falcon 9's, with much the same fuel, is about 25600
    d.tankBase = 5; d.tankGap = 5;
    d.oxygen = 469565; d.methane = 130435;                         // 3.6 to 1 by weight
    d.wall = {"steel 301, full hard", 0.0040, 7900, 965, 390, 5000};
    d.limits.bendFull = 300000 * kDeg; d.limits.bendFlat = 100000 * kDeg;
    d.limits.side = 60000;
    d.limits.skinLimit = 1150; d.limits.skinHeat = 18000;          // 4 mm of steel: 0.004 * 7900 * 570
    Engine e;
    e.thrustVac = 1350000; e.thrustSea = 1220000; e.ispVac = 345;
    e.maxGimbal = 8 * kDeg;
    d.engines.push_back(e);                                        // centre
    for (int i = 0; i < 8; ++i) {
        // Opposite engines sit next to each other in the list, so lighting the first n
        // always gives a roughly balanced pattern.
        const double a = ((i / 2) + (i % 2) * 4) * kPi / 4;
        e.pos = {2.1 * std::cos(a), 0, 2.1 * std::sin(a)};
        d.engines.push_back(e);
    }
    d.finArea = 34; d.finY = 3;
    return d;
}

ModuleDesign ship() {
    ModuleDesign d;
    d.kind = ModuleKind::Ship;
    d.length = 22; d.radius = 3;
    d.dryMass = 18000; d.dryCg = 9.5;
    d.tankBase = 2.5; d.tankGap = 3;
    d.oxygen = 101739; d.methane = 28261;
    d.wall = {"steel 301, full hard", 0.0040, 7900, 965, 390, 5000};      // bare: a shield over all of it would weigh about 1.8 t
    d.limits.bendFull = 300000 * kDeg; d.limits.bendFlat = 100000 * kDeg;
    d.limits.side = 60000;                                         // built to fall belly first
    d.limits.skinLimit = 1150; d.limits.skinHeat = 18000;
    d.limits.legSpeed = 6;
    Engine e;
    e.thrustVac = 400000; e.thrustSea = 330000; e.ispVac = 365;
    e.maxGimbal = 14 * kDeg;
    for (double x : {0.0, 1.7, -1.7}) { e.pos = {x, 0, 0}; d.engines.push_back(e); }
    // Four landing thrusters on their own feed lines: the backup if the mains die.
    Engine l;
    l.group = EngineGroup::Landing;
    l.thrustVac = 185000; l.thrustSea = 170000; l.ispVac = 305;
    l.minThrottle = 0.2; l.maxGimbal = 12 * kDeg;
    for (int i : {0, 2, 1, 3}) {
        const double a = kPi / 4 + i * kPi / 2;
        l.pos = {2.6 * std::cos(a), 0.6, 2.6 * std::sin(a)};
        d.engines.push_back(l);
    }
    // Areas and places are those of the 3D model.
    d.flaps = {{{2.95, 4.5, 0.55}, 1, 1.7, 30}, {{-2.95, 4.5, 0.55}, -1, 1.7, 30},
               {{2.95, 15.9, 0.5}, 1, 1.0, 6.5}, {{-2.95, 15.9, 0.5}, -1, 1.0, 6.5}};
    // Pods front left, front right, aft left, aft right, just clear of the flaps. Each pushes to
    // the belly, to the back and inwards, so any three pods can still turn the ship every way.
    for (double y : {18.9, 0.4}) for (double s : {1.0, -1.0}) {
        const Vec3 pod{s * (y > 9 ? 2.9 : 3.1), y, 0};
        for (const Vec3& push : {Vec3{0, 0, 1}, Vec3{0, 0, -1}, Vec3{-s, 0, 0}}) d.jets.push_back({pod, push, 2000});
    }
    // One jet ahead and one back in each pod, a little outwards of the others, to dock with.
    for (double y : {18.9, 0.4}) for (double s : {1.0, -1.0}) for (double way : {1.0, -1.0})
        d.jets.push_back({{s * (y > 9 ? 2.9 : 3.1), y + way * -0.2, 0}, {0, way, 0}, 2000});
    d.thrusterFuel = 1200;
    d.hasShield = d.hasLegs = true;
    return d;
}

ModuleDesign capsule() {
    ModuleDesign d;
    d.kind = ModuleKind::Capsule;
    d.length = 4.6; d.radius = 2.2;
    d.dryMass = 8800; d.dryCg = 1.35;
    d.tankBase = 0.4;
    d.oxygen = 1500;                                               // ready mixed
    // Like Dragon: a pressure hull with a light outer shell around it, which breaks up what comes in
    d.wall = {"aluminium 2219-T87", 0.0035, 2850, 393, 130, 5100, 1.8, 0.0012, 0.10, 2710};
    d.limits.side = 200000;
    d.limits.skinLimit = 1150; d.limits.skinHeat = 18000;
    Engine e;
    e.group = EngineGroup::Abort;
    e.thrustVac = 76000; e.thrustSea = 70000; e.ispVac = 290;
    e.minThrottle = 0.2;
    // Four pairs round the base with fixed nozzles. Opposite pairs follow each other.
    for (int i : {0, 2, 1, 3}) for (double turn : {-0.14, 0.14}) {
        const double a = i * kPi / 2 + turn;
        e.pos = {2.0 * std::cos(a), 0.5, 2.0 * std::sin(a)};
        d.engines.push_back(e);
    }
    // Pods between the escape engines. Each pushes both ways round and downwards.
    for (int i = 0; i < 4; ++i) {
        const double a = kPi / 4 + i * kPi / 2;
        const Vec3 pod{2.03 * std::cos(a), 1.6, 2.03 * std::sin(a)}, round{-std::sin(a), 0, std::cos(a)};
        for (const Vec3& push : {round, -round, Vec3{0, -1, 0}}) d.jets.push_back({pod, push, 400});
    }
    d.thrusterFuel = 200;
    d.hasShield = true;
    for (int i = 0; i < 2; ++i) d.chutes.push_back({false, 26, 16000});
    for (int i = 0; i < 3; ++i) d.chutes.push_back({true, 900, 2800});
    return d;
}

}  // namespace

const Design& salvusDesign() {
    static const Design d = [] { Design x; x.booster = booster(); x.ship = ship(); x.capsule = capsule(); return x; }();
    return d;
}

// The same booster as in every launch, with the gear it lands with. The typed in empty weight stays: it is already 10 t
// above that of Falcon 9, which carries its legs, fins and gas bottles in its 25.6 t.
const ModuleDesign& landingBooster() {
    static const ModuleDesign d = [] {
        ModuleDesign x = booster();
        for (Engine& e : x.engines) e.lights = 2;                  // igniter fluid for two more starts each, as Falcon 9 has left after turning back
        // Four fins at the top, as on New Glenn, which like this booster has fixed ones at the bottom. They have to
        // outweigh those, or it would swap ends
        for (int i = 0; i < 4; ++i) x.vanes.push_back({kPi / 4 + i * kPi / 2, 40.5, 4.2, 9});
        // Cold nitrogen, for where the air is too thin for fins
        for (int i = 0; i < 4; ++i) {
            const double a = i * kPi / 2;
            const Vec3 out{std::cos(a), 0, std::sin(a)}, round{-std::sin(a), 0, std::cos(a)}, pod = out * 3.0 + Vec3{0, 42.5, 0};
            for (const Vec3& push : {round, -round, -out}) { Jet j{pod, push, 1500}; j.isp = 70; x.jets.push_back(j); }
        }
        x.thrusterFuel = 600;
        x.hasLegs = true;
        x.limits.legSpeed = 6;
        return x;
    }();
    return d;
}

// A guess only stands in for what nobody has calculated
Module build(const ModuleDesign& d, const Guesses& g) {
    auto guessed = [&](const Figure& f, Guess by) { return f.calculated ? f.value : f.value * g[by]; };
    Module m;
    m.kind = d.kind;
    m.length = d.length; m.radius = d.radius;
    m.dryMass = guessed(d.dryMass, Guess::DryWeight); m.dryCg = d.dryCg;
    m.setTanks(d.tankBase, d.oxygen, d.methane, d.tankGap);
    m.engines = d.engines;
    for (Engine& e : m.engines) {
        e.ispVac *= g[Guess::EngineEfficiency];
        e.startTime = g[Guess::EngineStart];
        e.throttleTime = g[Guess::ThrottleTime];
        e.swing = g[Guess::GimbalRate] * kDeg;
    }
    m.chutes = d.chutes;
    m.flaps = d.flaps;
    m.vanes = d.vanes;
    m.jets = d.jets;
    m.finArea = d.finArea; m.finY = d.finY;
    m.rcsProp = d.thrusterFuel;
    m.hasShield = d.hasShield; m.hasLegs = d.hasLegs;
    m.wall = d.wall;
    m.limits.bendFull = guessed(d.limits.bendFull, Guess::BendStrength);
    m.limits.bendFlat = guessed(d.limits.bendFlat, Guess::BendStrength);
    m.limits.side = guessed(d.limits.side, Guess::SideStrength);
    m.limits.skinLimit = d.limits.skinLimit.calculated ? d.limits.skinLimit.value : d.limits.skinLimit.value * g[Guess::HullHeatLimit] / info(Guess::HullHeatLimit).value;
    m.limits.skinHeat = d.limits.skinHeat;
    if (d.hasLegs) m.limits.legSpeed = d.limits.legSpeed.calculated ? d.limits.legSpeed.value : g[Guess::LegSpeed];
    return m;
}

Module makeBooster() { return build(salvusDesign().booster); }
Module makeShip() { return build(salvusDesign().ship); }
Module makeCapsule() { return build(salvusDesign().capsule); }

}  // namespace salvus
