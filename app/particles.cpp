#include "particles.hpp"

namespace salvus {
namespace {
double density(const Vec3& p) { return planet::atmosphere(length(p + Vec3{0, planet::kRadius, 0}) - planet::kRadius).density / 1.225; }
Vec3 upOf(const Vec3& p) { return normalize(p + Vec3{0, planet::kRadius, 0}); }
double altitudeOf(const Vec3& p) { return length(p + Vec3{0, planet::kRadius, 0}) - planet::kRadius; }
}  // namespace

void Particles::update(double dt) {
    for (Particle& p : list_) {
        p.age += float(dt);
        const Vec3 up = upOf(p.pos);
        p.vel *= std::exp(-double(p.drag) * dt);
        p.vel += up * (double(p.rise) * dt);
        p.pos += p.vel * dt;
        const double h = altitudeOf(p.pos);
        if (h < p.size0 * 0.3 && dot(p.vel, up) < 0) {
            p.vel = reject(p.vel, up) * 0.99;
            p.pos += up * (p.size0 * 0.3 - h);
        }
    }
    std::erase_if(list_, [](const Particle& p) { return p.age > p.life; });
    for (Wreck& w : wrecks_) {
        const Vec3 up = upOf(w.pos);
        const double air = density(w.pos);
        w.age += float(dt);
        w.vel += up * (-9.8 * dt);
        w.vel *= std::exp(-(0.02 + 0.0016 * length(w.vel)) * air * dt);
        w.pos += w.vel * dt;
        w.angle += float(w.spin * dt);
        if (altitudeOf(w.pos) < 0) { w.vel = {}; w.spin = 0; w.age += float(dt * 6); }
        if (w.smoke > 0 && rng_.chance(dt * 22 * w.smoke) && air > 0.01) {
            Particle p;
            p.pos = w.pos; p.vel = w.vel * 0.1 + rng_.direction() * 1.5;
            p.life = random(2, 5); p.size0 = w.size * 0.8f; p.size1 = w.size * 4;
            p.alpha = 0.5f; p.heat = w.age < 2.5 ? 0.7f : 0.0f; p.shade = 0.2f; p.seed = random(0, 1); p.drag = 1.2f;
            add(p);
        }
    }
    std::erase_if(wrecks_, [](const Wreck& w) { return w.age > 40; });
}

void Particles::follow(const Sim& sim, double dt) {
    const double t = sim.time();
    const Quat g = planet::groundRotation(t);
    for (const Body& b : sim.bodies()) {
        if (!b.active()) continue;
        const Vec3 pos = planet::toGround(b.pos, t);
        const Vec3 vel = g.unrotate(b.vel - planet::airVelocity(b.pos));
        const Quat rot = g.conj() * b.rot;
        const double air = density(pos), alt = altitudeOf(pos), speed = length(vel);
        const Vec3 up = upOf(pos);

        // Engine exhaust
        const Module& m = b.modules[0];
        double thrust = 0;
        for (const Engine& e : m.engines) thrust += e.throttle * e.thrustVac;
        const Vec3 tail = pos + rot.rotate({0, -b.cg - 1, 0}), out = rot.rotate({0, -1, 0});
        const double power = std::sqrt(thrust / 12e6);
        if (thrust > 1000 && air > 0.004) {
            // Trail: enough puffs to join up at any speed
            const double spacing = 5 + 26 * std::min(1.0, speed / 700);
            int n = int(std::min(6.0, speed * dt / spacing + rng_.uniform()));
            if (alt > 60) for (int i = 0; i < n; ++i) {
                Particle p;
                const double back = rng_.uniform();
                p.pos = tail + out * (28 * power + 6) - vel * (dt * back) + rng_.direction() * (2.5 * power);
                p.vel = out * (60 * power) + vel * 0.04 + rng_.direction() * 3;
                p.life = random(9, 20); p.size0 = float(4.0 * power + 1.0); p.size1 = float((16 + 26 * (1 - air)) * power + 3);
                p.alpha = float(0.34 * std::sqrt(air) * std::min(1.0, power + 0.2)); p.seed = random(0, 1); p.drag = 1.1f; p.shade = 0.88f;
                p.heat = 0.25f;
                add(p);
            }
            // Ground cloud: exhaust turns and rolls outwards
            const double reach = 85 * power + 12;
            const double height = std::max(0.0, dot(tail - pos, up) + alt);
            if (height < reach && dot(out, up) < -0.5) {
                const double strength = 1 - height / reach;
                n = int(dt * (power > 0.6 ? 120 : 40) * strength * (0.35 + power) + rng_.uniform());
                for (int i = 0; i < n; ++i) {
                    const double a = rng_.range(0, 2 * kPi);
                    const Vec3 e1 = anyPerpendicular(up), e2 = cross(up, e1);
                    Vec3 dir = e1 * std::cos(a) + e2 * std::sin(a);
                    // At the pad the flame trench sends most of it east and west.
                    const bool pad = std::hypot(tail.x, tail.z) < 70;
                    if (pad) dir = normalize(Vec3{dir.x > 0 ? 1.0 : -1.0, 0, dir.z * 0.42});
                    Particle p;
                    p.pos = tail - up * (height - 2) + dir * rng_.range(3, 12) * (0.4 + power);
                    p.vel = dir * (rng_.range(30, 105) * (0.3 + power)) + up * rng_.range(0, 9);
                    p.life = power > 0.6 ? random(7, 18) : random(3, 7); p.size0 = float(3 + 4 * power); p.size1 = float(random(14, 34) * (0.3 + power));
                    p.alpha = float(0.42 * strength + 0.10); p.seed = random(0, 1); p.drag = 0.85f; p.rise = 0.9f; p.shade = power < 0.5 ? 0.66f : 0.9f;
                    p.heat = random(0, 0.35);
                    add(p);
                }
            }
        }

        double base = 0;
        for (const Module& k : b.modules) {
            // Fire licking up from the base of the burning part
            if (k.fire > 0.02 && air > 0.003) {
                const int n = int(dt * (30 + 110 * k.fire) + rng_.uniform());
                for (int i = 0; i < n; ++i) {
                    const double a = rng_.range(0, 2 * kPi), y = base + rng_.range(0.5, 3 + 14 * k.fire);
                    Particle p;
                    p.pos = pos + rot.rotate({k.radius * std::cos(a), y - b.cg, k.radius * std::sin(a)}) + vel * (dt * rng_.uniform());
                    p.vel = vel * 0.82 + rng_.direction() * 4;
                    p.life = random(0.5, 2.8); p.size0 = 1.0f; p.size1 = random(3, 8);
                    p.heat = random(0.5, 1.0); p.alpha = 0.65f; p.shade = 0.10f; p.seed = random(0, 1); p.drag = 1.4f;
                    add(p);
                }
            }
            // Leaking propellant: a cold white jet
            if (k.leak > 0 && k.prop > 0) {
                const Vec3 dir = rot.rotate(k.leakDir);
                const int n = int(dt * 70 + rng_.uniform());
                for (int i = 0; i < n; ++i) {
                    Particle p;
                    p.pos = pos + rot.rotate(k.leakPoint + Vec3{0, base - b.cg, 0}) + vel * (dt * rng_.uniform());
                    p.vel = vel * (air > 0.003 ? 0.9 : 1.0) + dir * rng_.range(14, 40) + rng_.direction() * (air > 0.003 ? 3 : 7);
                    p.life = random(0.8, 2.4); p.size0 = 0.3f; p.size1 = float((3 + std::sqrt(k.leak) * 0.35) * (air > 0.003 ? 1 : 1.8));
                    p.alpha = air > 0.003 ? 0.30f : 0.09f; p.seed = random(0, 1); p.drag = float(1.5 * std::min(1.0, air * 3)); p.shade = 1.0f;
                    add(p);
                }
            }
            base += k.length;
        }
        // Re-entry wake
        if (b.heatFlux > 60000) {
            const double hot = std::min(1.0, b.heatFlux / 420000);
            const int n = int(dt * 260 * hot + rng_.uniform());
            for (int i = 0; i < n; ++i) {
                Particle p;
                p.pos = pos + rot.rotate({rng_.range(-3, 3), rng_.range(-b.cg, b.totalLength() - b.cg), rng_.range(-3, 0)});
                p.vel = vel * (1 - rng_.range(0.006, 0.03)) + rng_.direction() * 8;
                p.life = random(0.3, 1.1); p.size0 = 1.4f; p.size1 = random(3, 7);
                p.heat = float(0.4 + 0.5 * hot); p.alpha = float(0.30 * hot); p.shade = 0.4f; p.seed = random(0, 1); p.drag = 0;
                add(p);
            }
        }
        if (sim.command[kStack].dumpPropellant && b.has(ModuleKind::Ship) && m.prop > 0) {
            Particle p;
            p.pos = pos + rot.rotate({0, 1 - b.cg, -3.1}); p.vel = vel * 0.95 + rot.rotate({0, -6, -24}) + rng_.direction() * 3;
            p.life = 2.2f; p.size0 = 0.6f; p.size1 = 9; p.alpha = air > 0.003 ? 0.3f : 0.05f; p.seed = random(0, 1); p.shade = 1; p.drag = 0.8f;
            add(p);
        }
    }
    // Meteors burn on the way in
    for (const Incoming& in : sim.incoming()) {
        for (const Body& b : sim.bodies()) {
            if (b.id != in.bodyId) continue;
            const double left = in.impactTime - t;
            const Vec3 rel = g.unrotate(in.closing);
            const Vec3 at = planet::toGround(b.pos, t) + (g.conj() * b.rot).rotate(in.point - Vec3{0, b.cg, 0}) - rel * left;
            const Vec3 bv = g.unrotate(b.vel - planet::airVelocity(b.pos));
            const double air = density(at);
            if (air < 0.0005) continue;
            for (int i = 0; i < 26; ++i) {
                Particle p;
                p.pos = at - rel * (dt * i / 26.0); p.vel = bv + rel * 0.02 + rng_.direction() * 5;
                p.life = random(0.5, 2.2); p.size0 = float(2.2 + in.radius * 6); p.size1 = p.size0 * 2.6f;
                p.heat = random(0.6, 1.0); p.alpha = 0.5f; p.shade = 0.35f; p.seed = random(0, 1); p.drag = 1;
                add(p);
            }
        }
    }
}

void Particles::burst(const Event& e) {
    const double air = density(e.pos);
    const Vec3 up = upOf(e.pos);
    auto cloud = [&](int n, double speed, double size, double life, double heat, double shade, double alpha) {
        for (int i = 0; i < n; ++i) {
            Particle p;
            const Vec3 d = rng_.direction();
            const double r = std::cbrt(rng_.uniform());
            p.pos = e.pos + d * (size * 0.4 * r);
            p.vel = e.vel * (air > 0.01 ? 0.75 : 1.0) + d * (speed * r);
            p.life = random(life * 0.5, life * 1.3); p.size0 = float(size * random(0.25, 0.5)); p.size1 = float(size * random(0.8, 1.6));
            p.heat = float(heat * random(0.7, 1.1)); p.alpha = float(alpha); p.shade = float(shade * random(0.7, 1.2)); p.seed = random(0, 1);
            p.drag = float(0.2 + 1.6 * std::min(1.0, air * 2)); p.rise = air > 0.05 ? 3.0f : 0;
            add(p);
        }
    };
    auto scatter = [&](int n, double speed, double size) {
        for (int i = 0; i < n; ++i) {
            Wreck w;
            const Vec3 d = rng_.direction();
            w.pos = e.pos + d * 3; w.vel = e.vel + d * random(speed * 0.2, speed); w.axis = rng_.direction();
            w.spin = random(1, 9); w.size = float(size * random(0.3, 1.2)); w.smoke = rng_.chance(0.45) ? 1.0f : 0.0f;
            wrecks_.push_back(w);
        }
    };
    switch (e.type) {
        case EventType::Explosion: {
            const double k = std::cbrt(e.size / 2e10);   // 1 for about 50 t of propellant
            const double s = clamp(k, 0.12, 2.2);
            cloud(int(60 + 90 * s), 75 * s + 15, 34 * s + 6, 3.0, 1.0, 0.25, 0.8);
            cloud(int(50 + 60 * s), 45 * s + 8, 48 * s + 8, 10, 0.4, 0.18, 0.55);
            scatter(int(20 + 40 * s), 130 * s + 25, 1.8);
            break;
        }
        case EventType::Impact:
            cloud(26, 28, 5, 1.0, 1.0, 0.3, 0.7);
            scatter(10, 60, 0.5);
            break;
        case EventType::Damage:
            if (e.size > 0) { cloud(30, 25, 7, 1.2, 1.0, 0.2, 0.8); scatter(8, 40, 0.5); }
            break;
        case EventType::Staging:
        case EventType::CapsuleSeparation:
            cloud(26, 14, 4.5, 1.6, 0, 1.0, 0.35);
            break;
        case EventType::Splashdown:
            for (int i = 0; i < 90; ++i) {
                Particle p;
                const Vec3 d = normalize(reject(rng_.direction(), up));
                p.pos = e.pos + d * rng_.range(1, 4); p.vel = d * rng_.range(2, 10) + up * rng_.range(4, 15);
                p.life = random(1.2, 3); p.size0 = 0.8f; p.size1 = random(2, 5); p.alpha = 0.5f; p.shade = 1; p.rise = -9; p.drag = 0.4f; p.seed = random(0, 1);
                add(p);
            }
            break;
        case EventType::Touchdown:
            cloud(40, 14, 8, 4, 0, 0.6, 0.35);
            break;
        default: break;
    }
}

void Particles::collect(Frame& f, const Mesh* panel, const Mesh* rock) const {
    f.puffs.reserve(f.puffs.size() + list_.size());
    for (const Particle& p : list_) {
        const float k = p.age / p.life;
        Puff q;
        q.pos = p.pos;
        q.size = p.size0 + (p.size1 - p.size0) * std::sqrt(k);
        q.alpha = p.alpha * std::min(1.0f, p.age * 8 + 0.2f) * (1 - k) * (1 - k * 0.4f);
        q.heat = p.heat * std::max(0.0f, 1 - k * 2.2f);
        q.seed = p.seed;
        q.r = (unsigned char)(255 * clamp(p.shade, 0, 1));
        q.g = (unsigned char)(255 * clamp(p.shade * 0.985, 0, 1));
        q.b = (unsigned char)(255 * clamp(p.shade * 0.965, 0, 1));
        f.puffs.push_back(q);
    }
    for (const Wreck& w : wrecks_) {
        DrawItem d;
        d.mesh = w.rock ? rock : panel;
        d.pos = w.pos;
        d.rot = axisAngle(w.axis, w.angle);
        d.scale = {w.size, w.size * 1.4, w.size};
        d.soot = 0.8;
        d.heat = 288 + 1100 * std::max(0.0, 1.0 - w.age / 5.0);
        d.castsShadow = false;
        f.items.push_back(d);
    }
}

}  // namespace salvus
