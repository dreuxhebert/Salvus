// Engines, flaps and steering jets: what each does with its own setting.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {
namespace {
constexpr double kMainsNeed = 150000;   // Pa in the ship's tanks, or the main engines' pumps run dry
}

double nextThrottle(const Module& m, const Engine& e, double wanted) {
    const double h = Sim::kStep;
    if (!e.usable() || !m.fed()) return std::max(0.0, e.throttle - 12 * h);
    if (wanted <= 0) return approach(e.throttle, 0, 2.2 * h);
    // Turbopumps take their time. The backup thrusters and escape engines are fed by tank
    // pressure alone, so they only wait for a valve.
    if (e.group == EngineGroup::Abort) return approach(e.throttle, wanted, h / 0.15);
    if (e.group == EngineGroup::Landing) return approach(e.throttle, wanted, h / 0.5);
    const bool starting = e.starting || e.throttle < 0.01;
    return approach(e.throttle, wanted, h / (starting ? e.startTime : e.throttleTime));
}

void Push::add(const Engine& e, double cg, double T) {
    total += T;
    const Vec3 arm = e.pos + Vec3{0, -cg, 0};
    offTorque += cross(arm, Vec3{0, T, 0});
    if (e.maxGimbal <= 0) return;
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

    // Spool, burn propellant, add up thrust with the bells straight.
    double burned = 0;
    Push push;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        Engine& e = m.engines[i];
        const EngineControl* slot = engineSlot(controls, m.kind, i);
        double wanted = seat == kNobody ? 0 : slot ? slot->throttle : controls.escape[i];
        if (m.kind != ModuleKind::Capsule) {
            const int first = int(m.kind == ModuleKind::Booster ? Switch::Booster1 : Switch::Main1);
            if (!pressed(Switch(first + int(i)))) wanted = 0;
            if (scenario_.landing && m.tankPressure() * Tank::kPressure < kMainsNeed) wanted = 0;
            if (scenario_.strike && m.kind == ModuleKind::Ship && e.group == EngineGroup::Main && m.tankPressure() * Tank::kPressure < kMainsNeed) wanted = 0;
            // Their pumps would swallow gas. The backups and the thrusters drink from bladders
            if (scenario_.strike && m.kind == ModuleKind::Ship && e.group == EngineGroup::Main && e.throttle < 0.01 && m.settled < 0.5) wanted = 0;
        }
        if (!e.ready()) wanted = 0;
        e.throttleCmd = wanted > 0 && e.usable() && m.fed() ? clamp(wanted, e.minThrottle, 1.0) : 0;
        const bool wasOn = e.throttle > 0.05;
        if (e.throttleCmd <= 0) e.starting = false;
        else if (e.throttle < 0.01) {
            if (!e.starting && e.lights > 0) --e.lights;
            // Now and then a healthy one does not light
            if (!e.starting && scenario_.strike && !spared_ && luck_.chance(guesses_[Guess::EngineWear])) { e.health = 0; e.throttleCmd = 0; }
            e.starting = e.usable();
        }
        e.throttle = nextThrottle(m, e, e.throttleCmd);
        if (e.throttle >= e.throttleCmd) e.starting = false;
        if (!wasOn && e.throttle > 0.05 && push.total == 0 && push.steerable == 0) emit(EventType::Ignition, b, "", e.thrustVac);
        burned += e.massFlow() * kStep;
        push.add(e, b.cg, e.throttle * e.maxThrust(pressure));
    }
    m.burn(burned);

    // Holding steady against lopsided thrust takes a constant bell angle. Work out where the
    // total push then points, so that the pilot can aim the push rather than the nose.
    b.thrustAxis = {0, 1, 0};
    if (push.total > 1000) {
        const double sx = push.steerable > 1 ? clamp(-push.offTorque.z / push.steerable, -0.24, 0.24) : 0;
        const double sz = push.steerable > 1 ? clamp(push.offTorque.x / push.steerable, -0.24, 0.24) : 0;
        b.thrustAxis = normalize(Vec3{sx * push.free + push.jammed.x, push.total, sz * push.free + push.jammed.z});
    }

    // Swing the bells.
    for (size_t i = 0; i < m.engines.size(); ++i) {
        Engine& e = m.engines[i];
        const double T = e.throttle * e.maxThrust(pressure);
        const EngineControl* slot = engineSlot(controls, m.kind, i);
        if (slot && !e.gimbalJammed && seat != kNobody) {
            const double lim = e.maxGimbal, swing = e.swing * kStep;
            e.gimbalX = approach(e.gimbalX, clamp(slot->gimbalX, -lim, lim), swing);
            e.gimbalZ = approach(e.gimbalZ, clamp(slot->gimbalZ, -lim, lim), swing);
        }
        if (T <= 0) continue;
        const Vec3 f{T * std::sin(e.gimbalX), T * std::cos(e.gimbalX) * std::cos(e.gimbalZ), T * std::sin(e.gimbalZ)};
        force += f;
        torque += cross(e.pos + Vec3{0, -b.cg, 0}, f);
    }

    // Flaps turn at their own speed; the air does the rest. Jets are on or off.
    double base = -b.cg;
    for (Module& c : b.modules) {
        for (size_t i = 0; i < c.flaps.size(); ++i) {
            Flap& f = c.flaps[i];
            if (!f.jammed && seat != kNobody)
                f.deflection = approach(f.deflection, clamp(controls.flaps[i], -1, 1), Flap::kRate / Flap::kTravel * kStep);
        }
        for (size_t i = 0; i < c.vanes.size(); ++i) {
            Vane& f = c.vanes[i];
            if (!f.jammed && seat != kNobody) f.deflection = approach(f.deflection, clamp(controls.vanes[i], -1, 1), Vane::kRate / Vane::kTravel * kStep);
        }
        const bool ship = c.kind == ModuleKind::Ship, home = c.kind == ModuleKind::Booster;
        if (!c.jets.empty() && !home) {
            c.podClosed = ship ? controls.shipPodClosed : controls.capsulePodClosed;
            for (size_t p = 0; p < 4; ++p) c.podClosed[p] = c.podClosed[p] || !pressed(Switch(int(ship ? Switch::PodA : Switch::CapsulePod1) + int(p)));
            // A cut line spills, and what streams out pushes a little
            for (size_t p = 0; ship && p < 4; ++p) {
                if (systems_.podLeak[p] <= 0 || c.podClosed[p] || c.rcsProp <= 0) continue;
                c.rcsProp = std::max(0.0, c.rcsProp - systems_.podLeak[p] * kStep);
                const Vec3 at = c.jets[p * 3].pos, f = Vec3{0, 0, 1} * (systems_.podLeak[p] * 400);
                force += f;
                torque += cross(at + Vec3{0, base, 0}, f);
            }
        }
        for (size_t i = 0; i < c.jets.size(); ++i) {
            Jet& j = c.jets[i];
            const bool asked = seat != kNobody && (home ? controls.boosterJets[i] : ship ? controls.shipJets[i] : controls.capsuleJets[i]);
            j.firing = (asked || j.stuck) && j.health >= 0.5 && !c.podClosed[podOf(i)] && c.rcsProp > 0;
            if (!j.firing) continue;
            c.rcsProp = std::max(0.0, c.rcsProp - j.thrust / (j.isp * planet::kG0) * kStep);
            if (ship && asked) jetsUsed_ += j.thrust / (j.isp * planet::kG0) * kStep / 12;
            force += j.push * j.thrust;
            torque += cross(j.pos + Vec3{0, base, 0}, j.push * j.thrust);
        }
        base += c.length;
    }
}

void addFlapLoad(const Flap& f, double deflection, double base, const Vec3& v, const Vec3& spin, double rho, Vec3& F, Vec3& T) {
    const double fold = f.fold() + Flap::kTravel * (f.deflection - deflection);
    const double c = std::cos(fold), s = std::sin(fold);
    const Vec3 arm = f.hinge + Vec3{f.side * f.reach * c, base, -f.reach * s};
    const Vec3 normal{f.side * s, 0, c};   // out of the face that meets the wind belly first
    const Vec3 local = v + cross(spin, arm);
    const double into = dot(local, normal);
    // Lift slope along the hull, plate drag across it.
    const Vec3 push = normal * (-0.5 * rho * f.area * f.health * (2.6 * std::abs(local.y) + 1.1 * std::hypot(local.x, local.z)) * into);
    F += push;
    T += cross(arm, push);
}

void addVaneLoad(const Vane& f, double deflection, double base, const Vec3& v, const Vec3& spin, double rho, Vec3& F, Vec3& T) {
    const double turn = deflection * Vane::kTravel, c = std::cos(f.angle), s = std::sin(f.angle);
    const Vec3 arm{f.out * c, base + f.y, f.out * s};
    const Vec3 normal = Vec3{-s, 0, c} * std::cos(turn) + Vec3{0, std::sin(turn), 0};
    const Vec3 local = v + cross(spin, arm);
    const Vec3 push = normal * (-0.5 * rho * f.area * f.health * (2.6 * std::abs(local.y) + 1.1 * std::hypot(local.x, local.z)) * dot(local, normal));
    F += push;
    T += cross(arm, push);
}

}  // namespace salvus
