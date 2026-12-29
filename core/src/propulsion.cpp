// Engines, and the steering that is left over for flaps and jets.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {

double nextThrottle(const Module& m, const Engine& e, double wanted) {
    const bool dead = !e.usable() || m.prop <= 0;
    double t = approach(e.throttle, dead ? 0 : wanted, Sim::kStep * (e.group == EngineGroup::Abort ? 8.0 : 2.2));
    if (dead) t = std::max(0.0, t - Sim::kStep * 10);
    return t;
}

void Push::add(const Engine& e, double cg, double T) {
    total += T;
    const Vec3 arm = e.pos + Vec3{0, -cg, 0};
    offTorque += cross(arm, Vec3{0, T, 0});
    if (e.gimbalJammed) {
        const Vec3 push{T * std::sin(e.gimbalX), 0, T * std::sin(e.gimbalZ)};
        offTorque += cross(arm, push);
        jammed += push;
    } else {
        free += T;
        steerable += T * (cg - e.pos.y);
        ring += T * (e.pos.x * e.pos.x + e.pos.z * e.pos.z);
    }
}

void Sim::runEngines(Body& b, int seat, Vec3& force, Vec3& torque) {
    const double pressure = planet::atmosphere(planet::altitude(b.pos)).pressure;
    Module& m = b.modules[0];  // only the bottom stage can fire
    const Controls::Lumped& lumped = controls.lumped;

    // Spool, burn propellant, add up thrust with the bells straight.
    double burned = 0;
    Push push;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        Engine& e = m.engines[i];
        const EngineControl* slot = engineSlot(controls, m.kind, i);
        const double wanted = seat == kNobody ? 0 : slot ? slot->throttle : controls.escape[2 * i];
        e.throttleCmd = wanted > 0 && e.usable() && m.prop > 0 ? clamp(wanted, e.minThrottle, 1.0) : 0;
        const bool wasOn = e.throttle > 0.05;
        e.throttle = nextThrottle(m, e, e.throttleCmd);
        if (!wasOn && e.throttle > 0.05 && push.total == 0 && push.steerable == 0) emit(EventType::Ignition, b, "", e.thrustVac);
        burned += e.massFlow() * kStep;
        push.add(e, b.cg, e.throttle * e.maxThrust(pressure));
    }
    m.prop = std::max(0.0, m.prop - burned);

    // Holding steady against lopsided thrust takes a constant bell angle. Work out where the
    // total push then points, so that the pilot can aim the push rather than the nose.
    b.thrustAxis = {0, 1, 0};
    if (push.total > 1000) {
        const double sx = push.steerable > 1 ? clamp(-push.offTorque.z / push.steerable, -0.24, 0.24) : 0;
        const double sz = push.steerable > 1 ? clamp(push.offTorque.x / push.steerable, -0.24, 0.24) : 0;
        b.thrustAxis = normalize(Vec3{sx * push.free + push.jammed.x, push.total, sz * push.free + push.jammed.z});
    }

    // Swing the bells.
    Vec3 got;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        Engine& e = m.engines[i];
        const double T = e.throttle * e.maxThrust(pressure);
        if (!e.gimbalJammed) {
            const EngineControl* slot = engineSlot(controls, m.kind, i);
            const double lim = e.maxGimbal;
            const double slew = 0.7 * kStep;  // 40 degrees per second
            e.gimbalX = approach(e.gimbalX, clamp(slot ? slot->gimbalX : lumped.escapeTiltX[i], -lim, lim), slew);
            e.gimbalZ = approach(e.gimbalZ, clamp(slot ? slot->gimbalZ : lumped.escapeTiltZ[i], -lim, lim), slew);
        }
        if (T <= 0) continue;
        const Vec3 f{T * std::sin(e.gimbalX), T * std::cos(e.gimbalX) * std::cos(e.gimbalZ), T * std::sin(e.gimbalZ)};
        force += f;
        got += cross(e.pos + Vec3{0, -b.cg, 0}, f);
    }
    torque += got;

    // Whatever is left goes to the flaps, then the cold-gas thrusters.
    if (seat == kNobody || !lumped.on || b.status != BodyStatus::Flying) return;
    Vec3 left = lumped.torque[seat] - got;
    for (Module& c : b.modules) {
        const double flap = c.fins * c.flapArea * c.flapArm * b.dynamicPressure * 1.3;
        const Vec3 f{clamp(left.x, -flap, flap), clamp(left.y, -flap * 0.2, flap * 0.2), clamp(left.z, -flap, flap)};
        torque += f;
        left -= f;
        if (c.rcsProp <= 0 || c.rcs <= 0) continue;
        const double lim = c.rcsTorque * c.rcs;
        // The capsule's own thrusters stay quiet until it flies alone.
        if (c.kind == ModuleKind::Capsule && b.modules.size() > 1) continue;
        Vec3 r{clamp(left.x, -lim, lim), clamp(left.y, -lim * 0.4, lim * 0.4), clamp(left.z, -lim, lim)};
        if (length(r) < lim * 0.004) r = {};
        c.rcsProp = std::max(0.0, c.rcsProp - length(r) / c.rcsTorque * 6.0 * kStep);
        torque += r;
        left -= r;
    }
}

}  // namespace salvus
