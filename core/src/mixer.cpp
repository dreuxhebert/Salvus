#include "salvus/mixer.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {

Vec3 controlTorque(const Body& b, const Command& cmd) {
    // Turn at a rate proportional to the pointing error (capped), and ask for whatever
    // torque gets the spin there.
    // With an engine out on one side the others push at an angle, so aim the push, not the nose.
    const Vec3 y{0, 1, 0};
    const double skew = angleBetween(b.thrustAxis, y);
    const Quat trim = skew > 1e-4 ? axisAngle(normalize(cross(b.thrustAxis, y)), skew) : Quat{};
    const Quat want = lookAlong(cmd.nose, cmd.belly) * trim;
    Quat e = b.rot.conj() * want;
    if (e.w < 0) e = {-e.w, -e.x, -e.y, -e.z};
    const Vec3 v{e.x, e.y, e.z};
    const double s = length(v);
    const double angle = 2 * std::atan2(s, e.w);
    Vec3 rate = s > 1e-9 ? v / s * std::min(angle * 0.9, cmd.maxRate) : Vec3{};
    const double gain = 2.2;
    Vec3 t = (rate - b.spin) * gain;
    t = {t.x * b.inertiaSide, t.y * b.inertiaRoll, t.z * b.inertiaSide};
    return t;
}

}  // namespace

void mixSwitches(const Command (&command)[2], Controls& out) {
    const Command &stack = command[kStack], &capsule = command[kCapsule];
    out.separateStage = stack.separateStage;
    out.separateCapsule = stack.separateCapsule;
    out.legs = stack.legs;
    out.dumpPropellant = stack.dumpPropellant;
    out.shipPodClosed.fill(stack.isolateRcs);
    out.capsulePodClosed.fill(capsule.isolateRcs);
    for (size_t i = 0; i < out.chutes.size(); ++i) out.chutes[i] = i < 2 ? capsule.drogues : capsule.mains;
}

void mixFlight(const Body& b, const Command* cmd, Rng& rng, Controls& out) {
    const double pressure = planet::atmosphere(planet::altitude(b.pos)).pressure;
    const Module& m = b.modules[0];

    // The flight computer lives in the ship while it is attached, else in the capsule.
    double avionics = 1;
    for (const Module& c : b.modules) if (c.kind != ModuleKind::Booster) { avionics = c.avionics; break; }

    Vec3 want;
    if (cmd && b.status == BodyStatus::Flying) {
        want = controlTorque(b, *cmd);
        want -= b.disturbance * avionics;  // healthy gyros cancel wind loads
        if (avionics < 0.95) {
            const double noise = (1 - avionics) * 0.5;
            want.x += b.inertiaSide * noise * rng.range(-1, 1);
            want.z += b.inertiaSide * noise * rng.range(-1, 1);
        }
    }
    out.lumped.on = true;
    if (cmd) out.lumped.torque[b.has(ModuleKind::Ship) ? kStack : kCapsule] = want;

    // Which engines are allowed, and how many are needed for the thrust asked for.
    std::vector<int> usable;
    double demand = 0;
    if (cmd && m.prop > 0) {
        for (int pass = 0; pass < 3; ++pass)
            for (size_t i = 0; i < m.engines.size(); ++i) {
                const Engine& e = m.engines[i];
                const bool allowed = e.group == EngineGroup::Main ? cmd->useMain
                                   : e.group == EngineGroup::Landing ? cmd->useLanding : cmd->useAbort;
                if (int(e.group) == pass && allowed && e.usable()) usable.push_back(int(i));
            }
        demand = std::max(0.0, cmd->thrust);
    }
    size_t count = 0;
    if (demand > 1000) {
        auto offset = [&](size_t n) {
            Vec3 s;
            for (size_t i = 0; i < n; ++i) s += Vec3{m.engines[usable[i]].pos.x, 0, m.engines[usable[i]].pos.z} * m.engines[usable[i]].maxThrust(pressure);
            return length(s);
        };
        double most = 0;
        while (count < usable.size() && most < demand) most += m.engines[usable[count++]].maxThrust(pressure);
        // Light extra engines if that makes the pattern better balanced and they can throttle low enough.
        for (size_t n = count + 1; n <= usable.size(); ++n) {
            double least = 0;
            for (size_t i = 0; i < n; ++i) least += m.engines[usable[i]].maxThrust(pressure) * m.engines[usable[i]].minThrottle;
            if (least <= demand && offset(n) < offset(count) * 0.6) { count = n; break; }
        }
    }
    double available = 0;
    for (size_t i = 0; i < count; ++i) available += m.engines[usable[i]].maxThrust(pressure);
    std::vector<double> throttle(m.engines.size(), 0.0);
    for (size_t i = 0; i < count; ++i)
        throttle[size_t(usable[i])] = clamp(demand / std::max(available, 1.0), m.engines[size_t(usable[i])].minThrottle, 1.0);

    // Swing the bells to make the torque we want, given the thrust one step from now. For a
    // force (Fx, Fz) at -d below the cg the torque is (-d Fz, 0, d Fx).
    Push push;
    for (size_t i = 0; i < m.engines.size(); ++i)
        push.add(m.engines[i], b.cg, nextThrottle(m, m.engines[i], throttle[i]) * m.engines[i].maxThrust(pressure));
    const Vec3 need = want - push.offTorque;
    const double fx = push.steerable > 1 ? need.z / push.steerable : 0;   // sine of the angle needed
    const double fz = push.steerable > 1 ? -need.x / push.steerable : 0;
    const double roll = push.ring > 1 ? clamp(need.y / push.ring, -0.03, 0.03) : 0;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        const Engine& e = m.engines[i];
        const double x = clamp(fx + roll * e.pos.z, -e.maxGimbal, e.maxGimbal);
        const double z = clamp(fz - roll * e.pos.x, -e.maxGimbal, e.maxGimbal);
        if (EngineControl* slot = engineSlot(out, m.kind, i)) *slot = {throttle[i], x, z};
        else {
            out.escape[2 * i] = out.escape[2 * i + 1] = throttle[i];  // a pair drives one engine for now
            out.lumped.escapeTiltX[i] = x;
            out.lumped.escapeTiltZ[i] = z;
        }
    }
}

}  // namespace salvus
