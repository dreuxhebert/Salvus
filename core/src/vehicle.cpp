#include "salvus/vehicle.hpp"

#include "salvus/planet.hpp"

namespace salvus {

const char* name(ModuleKind k) {
    switch (k) {
        case ModuleKind::Booster: return "Booster";
        case ModuleKind::Ship: return "Ship";
        case ModuleKind::Capsule: return "Capsule";
        case ModuleKind::Stage: return "Stage";
    }
    return "";
}

double Module::flapHealth() const {
    if (flaps.empty()) return fins;
    double sum = 0, all = 0;
    for (const Flap& f : flaps) { sum += f.jammed ? 0 : f.area * f.health; all += f.area; }
    return sum / all;
}

double Module::jetHealth() const {
    if (jets.empty()) return 1;
    int good = 0;
    for (size_t i = 0; i < jets.size(); ++i) good += jets[i].health >= 0.5 && !podClosed[podOf(i)];
    return double(good) / double(jets.size());
}

bool Module::jetStuck() const {
    for (size_t i = 0; i < jets.size(); ++i)
        if (jets[i].stuck && jets[i].health >= 0.5 && !podClosed[podOf(i)] && rcsProp > 0) return true;
    return false;
}

double Module::cg() const {
    // Propellant settles at the bottom of its tank, so the cg moves as it burns.
    double moment = (dryMass + rcsProp) * dryCg;
    for (const Tank& t : tanks) moment += t.mass * (t.base + 0.5 * t.depth());
    return moment / mass();
}

void Module::setTanks(double base, double oxygen, double methane, double gap) {
    const double area = kPi * radius * radius;
    tanks = {};
    tanks[0].density = methane > 0 ? 1141 : 1200;
    tanks[1].density = 422;
    tanks[0].capacity = oxygen;
    tanks[1].capacity = methane;
    for (Tank& t : tanks) {
        t.base = base;
        t.height = t.capacity / (t.density * area);
        base += t.height + gap;
    }
    propCapacity = oxygen + methane;
    fill(propCapacity);
}

void Module::fill(double kg) {
    prop = 0;
    for (Tank& t : tanks) prop += t.mass = clamp(kg / propCapacity, 0, 1) * t.capacity;
}

void Module::burn(double kg) {
    prop = 0;
    for (Tank& t : tanks) {
        if (t.capacity > 0) t.mass = std::max(0.0, t.mass - kg * t.capacity / propCapacity);
        prop += t.mass;
    }
}

double Module::usable() const {
    double least = 1;
    for (const Tank& t : tanks) if (t.capacity > 0) least = std::min(least, t.level());
    return least * propCapacity;
}

bool Module::fed() const {
    for (const Tank& t : tanks) if (t.capacity > 0 && t.mass <= 0) return false;
    return propCapacity > 0;
}

double Module::tankPressure() const {
    double p = 1;
    for (const Tank& t : tanks) if (t.capacity > 0) p = std::min(p, t.pressure / Tank::kPressure);
    return p;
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
        const double dry = m.dryMass + m.rcsProp;
        const double dDry = base + m.dryCg - cg;
        inertiaSide += dry * ((3 * r2 + m.length * m.length) / 12 + dDry * dDry);
        for (const Tank& t : m.tanks) {
            const double d = base + t.base + 0.5 * t.depth() - cg;
            inertiaSide += t.mass * ((3 * r2 + t.depth() * t.depth()) / 12 + d * d);
        }
        inertiaRoll += dry * r2 * 0.8 + m.prop * r2 * 0.25;  // liquid barely follows a roll
        base += m.length;
    }
}

Vec3 airspeed(const Body& b) { return b.vel - planet::airVelocity(b.pos) - b.wind; }

// A cylinder across the flow at the size and speed of a rocket, where the air clings to the back of it
// (0.7). Past the speed of sound that ends: wind tunnel values, NASA report NTRS 19770008057 and Hoerner.
double sideDrag(double mach, double slow) {
    static const double at[] = {0.4, 0.6, 0.8, 1.0, 1.2, 2.0, 2.9, 5.0, 8.0}, cd[] = {0.7, 0.95, 1.4, 1.75, 1.62, 1.42, 1.35, 1.25, 1.2};
    if (mach <= at[0]) return slow;
    int i = 0;
    while (i < 7 && mach > at[i + 1]) ++i;
    const double v = lerp(cd[i], cd[i + 1], clamp((mach - at[i]) / (at[i + 1] - at[i]), 0, 1));
    return v + (slow - 0.7) * (1 - smoothstep(0.4, 1.0, mach));
}

// ---- Grains against walls --------------------------------------------------------------------

namespace {
constexpr double kInch2 = 6.895;       // MPa in a thousand pounds per square inch
// One plate on its own: the crater NASA measured in aluminium (Cour-Palais), deepest a grain can dig and still
// be held by a wall `k` times as thick. Used for steel as well, through its hardness and weight.
double single(const Wall& w, double grain, double v) {
    const double deep = w.thickness * 100 / w.k;
    return std::pow(deep / (5.24 * std::pow(w.hardness, -0.25) * std::sqrt(grain / w.density) * std::pow(v * 1000 / w.sound, 2.0 / 3)), 18.0 / 19);
}
}  // namespace

// NASA's equations for a plate in front of a wall (Christiansen, "Meteoroid/Debris Shielding"): slower than
// 3 km/s the grain stays whole, faster than 7 it arrives as a cloud. In between, a straight line.
double Wall::stops(double grainDensity, double speed, double slant) const {
    const double v = speed / 1000 * std::max(0.05, std::cos(slant)), grain = grainDensity / 1000, across = std::max(0.05, std::cos(slant));
    if (bumper <= 0) return 0.01 * single(*this, grainDensity, v);
    const double wall = thickness * 100, plate = bumper * 100, room = gap * 100, strong = yield / kInch2, front = bumperDensity / 1000;
    auto slow = [&](double u) {
        return std::pow((wall * std::sqrt(strong / 40) + plate) / (0.6 * std::pow(across, 5.0 / 3) * std::sqrt(grain) * std::pow(u / across, 2.0 / 3)), 18.0 / 19);
    };
    auto fast = [&](double u) {
        return 3.918 * std::pow(wall, 2.0 / 3) * std::pow(grain, -1.0 / 3) * std::pow(front, -1.0 / 9) * std::pow(u, -2.0 / 3) * std::cbrt(room) * std::cbrt(strong / 70);
    };
    return 0.01 * (v <= 3 ? slow(std::max(v, 0.3)) : v >= 7 ? fast(v) : lerp(slow(3), fast(7), (v - 3) / 4));
}

}  // namespace salvus
