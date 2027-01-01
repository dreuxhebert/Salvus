// Air loads and heating.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {

double noseDrag(double mach) { return 0.25 + 0.35 * std::exp(-(mach - 1.15) * (mach - 1.15) / 0.12) + (mach > 1.15 ? 0.12 : 0); }

Sim::Load Sim::airLoads(const Body& b, const Vec3& pos, const Vec3& vel, const Quat& rot, const Vec3& spin) const {
    Load out;
    const double alt = planet::altitude(pos);
    if (alt > 160000) return out;  // too thin to matter over one flight
    const planet::Air air = planet::atmosphere(alt);
    const Vec3 v = rot.unrotate(vel - planet::airVelocity(pos) - b.wind);
    const double speed = length(v);
    if (speed < 0.01) return out;
    const double rho = air.density * b.thick, mach = speed / air.soundSpeed;
    Vec3 F, T;

    // Drag along the axis.
    const Module& top = b.modules.back();
    const Module& wide = b.modules.front();
    const double area = kPi * wide.radius * wide.radius;
    double cd = noseDrag(mach);
    // A capsule on its own is blunt from every side.
    if (b.modules.size() == 1 && top.kind == ModuleKind::Capsule) cd = 0.5 + 0.35 * smoothstep(0.7, 1.2, mach);
    cd *= 1 - 0.7 * b.drafting;
    if (v.y < 0) cd = b.modules.size() == 1 && top.kind == ModuleKind::Capsule ? 1.35 : 1.05;
    if (v.y > 0) cd *= guesses_[Guess::NoseDrag];
    F.y -= 0.5 * rho * cd * area * std::abs(v.y) * v.y;

    // Sideways flow, sliced so that spinning vehicles are damped naturally.
    double base = 0;
    const double round = sideDrag(std::hypot(v.x, v.z) / air.soundSpeed, guesses_[Guess::SideDrag]), plates = guesses_[Guess::FlapForce];
    for (const Module& m : b.modules) {
        const double cross2d = m.kind == ModuleKind::Capsule ? 0.7 * round : round;      // it narrows towards the tip
        for (int s = 0; s < 3; ++s) {
            const Vec3 arm{0, base + m.length * (s + 0.5) / 3 - b.cg, 0};
            const Vec3 local = v + cross(spin, arm);
            const Vec3 side{local.x, 0, local.z};
            const Vec3 f = side * (-0.5 * rho * cross2d * 2 * m.radius * m.length / 3 * length(side));
            F += f;
            T += cross(arm, f);
        }
        if (m.finArea > 0 && m.fins > 0) {
            const Vec3 arm{0, base + m.finY - b.cg, 0};
            const Vec3 local = v + cross(spin, arm);
            const Vec3 side{local.x, 0, local.z};
            const Vec3 f = side * (-0.5 * rho * plates * m.finArea * m.fins * (2.6 * std::abs(local.y) + 1.1 * length(side)));
            F += f;
            T += cross(arm, f);
            T.y -= 0.5 * rho * speed * m.finArea * m.fins * 9 * spin.y;
        }
        addFlapLoads(m, base - b.cg, v, spin, rho * plates, F, T);
        for (const Vane& f : m.vanes) addVaneLoad(f, f.deflection, base - b.cg, v, spin, rho * plates, F, T);
        base += m.length;
    }
    // Lift on the nose. This is what makes rockets want to swap ends. A capsule is too stubby for it.
    if (v.y > 0 && !(b.modules.size() == 1 && top.kind == ModuleKind::Capsule)) {
        const Vec3 arm{0, base - 1.5 - b.cg, 0};
        const Vec3 f = Vec3{v.x, 0, v.z} * (-rho * area * v.y);
        F += f;
        T += cross(arm, f);
    }
    out.force = rot.rotate(F);
    out.torque = T;
    return out;
}

void Sim::updateHeat(Body& b) {
    const Vec3 wind = airspeed(b);
    const double speed = length(wind);
    const double rho = planet::atmosphere(planet::altitude(b.pos)).density * b.thick;
    // Sutton-Graves stagnation heating for a blunt body in air.
    b.heatFlux = 1.7415e-4 * std::sqrt(rho / 3.0) * speed * speed * speed;
    const Vec3 dir = b.rot.unrotate(normalize(wind));
    const int ship = b.find(ModuleKind::Ship);
    for (Module& m : b.modules) {
        double align = -1, health = 0;
        if (ship >= 0 && m.kind != ModuleKind::Booster) { align = dir.z; health = b.modules[ship].shield; }
        else if (m.kind == ModuleKind::Capsule) { align = -dir.y; health = m.shield; }
        const double covered = smoothstep(0.15, 0.6, align) * std::min(1.0, health * 1.15);
        const double in = b.heatFlux * lerp(guesses_[Guess::BareHeat], guesses_[Guess::TileHeat], covered);
        const double T = m.skinTemp;
        const double sink = 5.67e-8 * 0.85 * (T * T * T * T - 288.0 * 288 * 288 * 288) +
                            (T - 288) * 40 * std::min(rho, 1.2);
        m.skinTemp = clamp(T + (in - sink) / m.limits.skinHeat * kStep, 100, 4000);
        if (const double most = m.limits.skinLimit; m.skinTemp > most) m.hull -= (m.skinTemp - most) / most * 0.2 * kStep;
    }
}

}  // namespace salvus
