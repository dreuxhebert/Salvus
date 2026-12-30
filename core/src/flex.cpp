// A rocket is no stone: the liquid swings in its tanks, the hull bends, and in weightlessness the
// propellant floats away from the pipes. Sloshing after NASA SP-106 (the first wave in a round tank as
// a weight on a spring), settling after the rule of a few free falls through the tank.
#include "internal.hpp"

namespace salvus {
namespace {
constexpr double kWave = 1.841;                        // first zero of the slope of the Bessel function J1

struct Swing { double heavy, high, rate; };            // kg that moves, m above the tank floor, rad/s
Swing swingOf(const Tank& t, double radius, double weight) {
    const double x = kWave * std::max(0.02, t.depth()) / radius, th = std::tanh(x);
    return {0.836 * t.mass * th / x, t.depth() * (1 - 2 / x * std::tanh(x / 2)), std::sqrt(kWave * weight / radius * th)};
}
}  // namespace

// `felt` is what an accelerometer at the centre of mass reads, m/s^2, and `turning` rad/s^2. Both in body axes.
void Sim::updateSwing(Body& b, const Vec3& felt, const Vec3& turning) {
    b.sloshForce = b.sloshTorque = {};
    if (!scenario_.strike || b.status != BodyStatus::Flying) return;
    double base = -b.cg;
    for (Module& m : b.modules) {
        // Falling belly first the liquid lies along the hull, and the little there is for the landing sits in tanks of its own
        const bool upright = felt.y > 0.3 && felt.y > 1.5 * std::hypot(felt.x, felt.z);
        for (Tank& t : m.tanks) {
            if (t.capacity <= 0 || m.kind == ModuleKind::Capsule || !upright || t.level() < 0.05) { t.slosh = {}; continue; }
            const Swing s = swingOf(t, m.radius, felt.y);
            const double arm = base + t.base + s.high, drag = 2 * guesses_[Guess::SloshDamping] * s.rate;
            const double ax = felt.x - turning.z * arm, az = felt.z + turning.x * arm;       // of the tank, at the height of the wave
            const double gx = -s.rate * s.rate * t.slosh.x - drag * t.slosh.vx - ax, gz = -s.rate * s.rate * t.slosh.z - drag * t.slosh.vz - az;
            t.slosh.vx += gx * kStep; t.slosh.vz += gz * kStep;
            t.slosh.x += t.slosh.vx * kStep; t.slosh.z += t.slosh.vz * kStep;
            // The wave breaks against the wall before it gets this far
            const double out = std::hypot(t.slosh.x, t.slosh.z), most = 0.3 * m.radius;
            if (out > most) { const double k = most / out; t.slosh.x *= k; t.slosh.z *= k; t.slosh.vx *= k; t.slosh.vz *= k; }
            // The rest of the sum already counts this liquid as if it were frozen to the tank
            const Vec3 f{-s.heavy * gx, 0, -s.heavy * gz};
            b.sloshForce += f;
            b.sloshTorque += cross(Vec3{0, arm, 0}, f) + Vec3{t.slosh.z, 0, -t.slosh.x} * (s.heavy * felt.y);
        }
        base += m.length;
    }
}

// The load from the side reaches the frame through its springiness: a sudden gust hits up to twice as hard as a slow one.
void Sim::updateBend(Body& b) {
    const Vec3 v = b.rot.unrotate(airspeed(b));
    const double speed = length(v);
    const Vec3 load = speed > 1 ? Vec3{v.x, 0, v.z} * (b.dynamicPressure / speed) : Vec3{};
    if (!b.has(ModuleKind::Booster) || b.modules.size() < 2) { b.bend = load; b.bendSpeed = {}; return; }
    const double w = 2 * kPi * guesses_[Guess::BendRate];
    b.bendSpeed += ((load - b.bend) * (w * w) - b.bendSpeed * (2 * 0.01 * w)) * kStep;
    b.bend += b.bendSpeed * kStep;
}

// Warmth boils a little off all day long; without weight what is left floats about in the tank.
void Sim::updateStore(Body& b, Module& m) {
    if (!scenario_.strike || m.kind != ModuleKind::Ship) return;
    if (planet::altitude(b.pos) > 100000) for (size_t i = 0; i < 2; ++i) {
        Tank& t = m.tanks[i];
        if (t.mass <= 0) continue;
        const double skin = 2 * kPi * m.radius * (t.height + m.radius), heat = i ? 510000 : 213000;    // m^2, J/kg to boil methane, oxygen
        const double gone = std::min(t.mass, guesses_[Guess::HeatLeak] * skin / heat * kStep);
        t.mass -= gone;
        t.boiled += gone;
    }
    const double push = b.status == BodyStatus::Flying ? b.felt.y * planet::kG0 : 0;
    if (b.dynamicPressure > 100 || b.status == BodyStatus::Clamped) m.settled = 1;       // the landing tanks are always full
    else if (push < 0.004) m.settled = std::max(0.0, m.settled - kStep / 40);
    else {
        double fall = 0;
        for (const Tank& t : m.tanks) fall = std::max(fall, t.height - t.depth());
        m.settled = std::min(1.0, m.settled + kStep / (guesses_[Guess::SettleTime] * 2 * std::sqrt(2 * (fall + 0.3) / push)));
    }
}

}  // namespace salvus
