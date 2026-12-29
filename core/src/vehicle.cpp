#include "salvus/vehicle.hpp"

namespace salvus {

const char* name(ModuleKind k) {
    switch (k) {
        case ModuleKind::Booster: return "Booster";
        case ModuleKind::Ship: return "Ship";
        case ModuleKind::Capsule: return "Capsule";
    }
    return "";
}

double Module::cg() const {
    // Propellant settles at the bottom of the tank, so the cg drops as it burns.
    const double fill = propCapacity > 0 ? prop / propCapacity : 0;
    const double propCg = tankBase + 0.5 * fill * (tankTop - tankBase);
    return ((dryMass + rcsProp) * dryCg + prop * propCg) / mass();
}

void Body::updateMassProperties() {
    mass = 0;
    double moment = 0, base = 0;
    for (const Module& m : modules) {
        mass += m.mass();
        moment += m.mass() * (base + m.cg());
        base += m.length;
    }
    cg = moment / mass;
    inertiaSide = inertiaRoll = 0;
    base = 0;
    for (const Module& m : modules) {
        const double r2 = m.radius * m.radius;
        const double fill = m.propCapacity > 0 ? m.prop / m.propCapacity : 0;
        const double propLen = fill * (m.tankTop - m.tankBase);
        const double dry = m.dryMass + m.rcsProp;
        const double dDry = base + m.dryCg - cg;
        const double dProp = base + m.tankBase + 0.5 * propLen - cg;
        inertiaSide += dry * ((3 * r2 + m.length * m.length) / 12 + dDry * dDry);
        inertiaSide += m.prop * ((3 * r2 + propLen * propLen) / 12 + dProp * dProp);
        inertiaRoll += dry * r2 * 0.8 + m.prop * r2 * 0.25;  // liquid barely follows a roll
        base += m.length;
    }
}

Module makeBooster() {
    Module m;
    m.kind = ModuleKind::Booster;
    m.length = 44; m.radius = 3;
    m.dryMass = 35000; m.dryCg = 17;
    m.prop = m.propCapacity = 600000; m.tankBase = 5; m.tankTop = 39;
    Engine e;
    e.thrustVac = 1350000; e.thrustSea = 1220000; e.ispVac = 345;
    e.maxGimbal = 8 * kDeg;
    m.engines.push_back(e);  // centre
    for (int i = 0; i < 8; ++i) {
        // Opposite engines sit next to each other in the list, so lighting the first n
        // always gives a roughly balanced pattern.
        const double a = ((i / 2) + (i % 2) * 4) * kPi / 4;
        e.pos = {2.1 * std::cos(a), 0, 2.1 * std::sin(a)};
        m.engines.push_back(e);
    }
    m.finArea = 34; m.finY = 3;
    m.rcsTorque = 300000; m.rcsProp = 600;
    return m;
}

Module makeShip() {
    Module m;
    m.kind = ModuleKind::Ship;
    m.length = 22; m.radius = 3;
    m.dryMass = 18000; m.dryCg = 9.5;
    m.prop = m.propCapacity = 130000; m.tankBase = 2.5; m.tankTop = 15;
    Engine e;
    e.thrustVac = 400000; e.thrustSea = 330000; e.ispVac = 365;
    e.maxGimbal = 14 * kDeg;
    for (double x : {0.0, 1.7, -1.7}) { e.pos = {x, 0, 0}; m.engines.push_back(e); }
    // Four landing thrusters on their own feed lines: the backup if the mains die.
    Engine l;
    l.group = EngineGroup::Landing;
    l.thrustVac = 185000; l.thrustSea = 170000; l.ispVac = 305;
    l.minThrottle = 0.2; l.maxGimbal = 12 * kDeg;
    for (int i : {0, 2, 1, 3}) {
        const double a = kPi / 4 + i * kPi / 2;
        l.pos = {2.6 * std::cos(a), 0.6, 2.6 * std::sin(a)};
        m.engines.push_back(l);
    }
    m.finArea = 26; m.finY = 2.5;
    m.flapArea = 48; m.flapArm = 10;
    m.rcsTorque = 420000; m.rcsProp = 1200;
    m.hasShield = m.hasLegs = true;
    return m;
}

Module makeCapsule() {
    Module m;
    m.kind = ModuleKind::Capsule;
    m.length = 4.6; m.radius = 2.2;
    m.dryMass = 8800; m.dryCg = 1.35;
    m.prop = m.propCapacity = 1500; m.tankBase = 0.4; m.tankTop = 1.2;
    Engine e;
    e.group = EngineGroup::Abort;
    e.thrustVac = 190000; e.thrustSea = 175000; e.ispVac = 290;
    e.minThrottle = 0.2; e.maxGimbal = 12 * kDeg;
    for (int i : {0, 2, 1, 3}) {
        const double a = i * kPi / 2;
        e.pos = {2.0 * std::cos(a), 0.5, 2.0 * std::sin(a)};
        m.engines.push_back(e);
    }
    m.rcsTorque = 45000; m.rcsProp = 200;
    m.hasShield = true;
    for (int i = 0; i < 2; ++i) m.chutes.push_back({false, 26, 16000});
    for (int i = 0; i < 3; ++i) m.chutes.push_back({true, 900, 2800});
    return m;
}

}  // namespace salvus
