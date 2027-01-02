#include "particles.hpp"

namespace salvus {
namespace {
double density(const Vec3& p) { return planet::atmosphere(length(p + Vec3{0, planet::kRadius, 0}) - planet::kRadius).density / 1.225; }
Vec3 upOf(const Vec3& p) { return normalize(p + Vec3{0, planet::kRadius, 0}); }
double altitudeOf(const Vec3& p) { return length(p + Vec3{0, planet::kRadius, 0}) - planet::kRadius; }
}  // namespace

void Particles::update(double dt) {
    clock_ += dt;
    for (Particle& p : list_) {
        p.age += float(dt);
        const Vec3 up = upOf(p.pos);
        p.vel *= std::exp(-double(p.drag) * dt);
        p.vel += up * ((p.spark ? -9.8 : double(p.rise)) * dt);
        if (p.swirl > 0) {      // slow eddies, bigger than the puffs, so neighbours move together
            const Vec3 q = p.pos * (1.6 / (p.size1 + 8));
            const double t = p.seed * 0.9 + clock_ * 0.25;
            p.vel += Vec3{std::sin(q.y * 1.7 + q.z + t) + std::sin(q.z * 2.3 - t), std::sin(q.z * 1.3 + q.x * 1.9 + t) * 0.8, std::sin(q.x * 1.5 + q.y * 2.1 - t) + std::sin(q.x * 2.6 + t)} * (p.swirl * dt);
        }
        p.pos += p.vel * dt;
        const double h = altitudeOf(p.pos);
        if (p.spark ? h < 0.1 : h < p.size0 * 0.3 && dot(p.vel, up) < 0) {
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
        if (w.smoke > 0 && air > 0.01) for (int n = int(dt * clamp(length(w.vel) / (w.size * 1.3 + 0.2), 60, 260) * w.smoke * std::max(0.0, 1 - w.age / 9.0) + rng_.uniform()); n > 0; --n) {
            Particle p;
            p.pos = w.pos - w.vel * (dt * rng_.uniform()); p.vel = w.vel * 0.12 + rng_.direction() * 1.2;
            p.life = random(1.6, 4.5); p.size0 = w.size * float(random(0.6, 1.1)); p.size1 = w.size * 3.6f; p.swirl = 1.5f;
            p.alpha = 0.55f; p.heat = w.age < 3.5 ? 0.95f : 0.0f; p.cool = 0.5f; p.shade = 0.16f; p.clean = 0.5f; p.seed = random(0, 1); p.drag = 1.2f;
            add(p);
        }
    }
    std::erase_if(wrecks_, [](const Wreck& w) { return w.age > 40; });
}

void Particles::follow(const Seen& flight, double dt) {
    const double t = flight.time;
    const Quat g = planet::groundRotation(t);
    for (const Body& b : *flight.bodies) {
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
            const bool landing = dot(vel, up) < -1;      // sinking into its own smoke: finer and thinner
            const double spacing = landing ? 1.6 + 0.02 * speed : 4 + 24 * std::min(1.0, speed / 700);
            int n = int(std::min(9.0, speed * dt / spacing + rng_.uniform()));
            if (alt > 60) for (int i = 0; i < n; ++i) {
                Particle p;
                const double back = rng_.uniform();
                p.pos = tail + out * (34 * power + 6) - vel * (dt * back) + rng_.direction() * (2.2 * power);
                p.vel = out * (60 * power) + vel * 0.04 + rng_.direction() * 3;
                p.life = landing ? random(2, 6) : random(14, 30); p.size0 = float(3.6 * power + 1.0); p.size1 = float((15 + 30 * (1 - air)) * power + 3);
                p.alpha = float((landing ? 0.10 : 0.62) * std::sqrt(air) * std::min(1.0, power + 0.2)); p.seed = random(0, 1); p.drag = 1.1f; p.shade = 0.92f; p.swirl = 2.2f;
                p.heat = 0.42f; p.cool = 0.5f;
                add(p);
            }
            // Ground cloud: exhaust turns and rolls outwards
            const double reach = 95 * power + 12;
            const double height = std::max(0.0, dot(tail - pos, up) + alt);
            if (height < reach && dot(out, up) < -0.5) {
                const double strength = 1 - height / reach;
                const bool pad = std::hypot(tail.x - flight.pad.x, tail.z - flight.pad.z) < 70, big = power > 0.6;
                n = int(dt * (big ? 330 : 70) * strength * (0.35 + power) + rng_.uniform());
                const Vec3 e1 = anyPerpendicular(up), e2 = cross(up, e1);
                for (int i = 0; i < n; ++i) {
                    const double a = rng_.range(0, 2 * kPi);
                    Vec3 dir = e1 * std::cos(a) + e2 * std::sin(a);
                    // At the pad the flame deflector sends most of it east and west.
                    if (pad) dir = normalize(Vec3{(dir.x > 0 ? 1.0 : -1.0), 0, dir.z * (rng_.chance(0.15) ? 1.1 : 0.40)});
                    Particle p;
                    const double fast = rng_.uniform();
                    p.pos = tail - up * (height - 2) + dir * (rng_.range(4, 13) * (0.4 + power)) + up * rng_.range(0, 3);
                    p.vel = dir * ((22 + 95 * fast) * (0.3 + power)) + up * rng_.range(0, 12);
                    p.life = big ? random(9, 24) : random(3, 8); p.size0 = float(2.5 + 3.5 * power); p.size1 = float(random(12, 34) * (0.3 + power));
                    p.alpha = float(0.50 * strength + 0.22); p.seed = random(0, 1); p.drag = big ? 0.95f : 1.2f; p.rise = float(rng_.range(0.6, 2.6)); p.swirl = 5.0f;
                    p.shade = big ? random(0.86, 0.98) : 0.62f; p.clean = big ? random(0.55, 1.0) : 0.15f;   // steam with dust in it
                    p.heat = pad ? random(0.1, 0.75) : 0.2f; p.cool = 0.35f;
                    add(p);
                }
                if (pad && big) for (n = int(dt * 60 * strength + rng_.uniform()); n > 0; --n) {
                    Particle p;
                    const Vec3 dir = normalize(Vec3{rng_.range(-1, 1), rng_.range(0.05, 0.7), rng_.range(-0.6, 0.6)});
                    p.spark = true; p.pos = tail - up * (height - 3) + dir * 5; p.vel = dir * rng_.range(25, 85);
                    p.life = random(0.4, 1.5); p.size0 = p.size1 = 0.05f; p.heat = random(0.4, 1.0); p.drag = 0.6f;
                    add(p);
                }
            }
        }

        const int shipAt = b.find(ModuleKind::Ship);
        if (b.status == BodyStatus::Clamped || ((b.has(ModuleKind::Booster) || m.kind == ModuleKind::Stage) && alt < 60 && speed < 12)) {
            // Cold tanks breathing on the pad, and water poured on the mount before ignition
            for (const Seen::Vent& v : flight.vents) for (int n = int(dt * 16 + rng_.uniform()); n > 0; --n) {
                const double a = v.angle + rng_.range(-0.12, 0.12);
                Particle p;
                const Vec3 o{std::cos(a), 0, std::sin(a)};
                p.pos = pos + rot.rotate(o * (v.radius + 0.1) + Vec3{0, v.y - b.cg, 0});
                p.vel = vel * 0.8 + rot.rotate(o) * rng_.range(3, 7) + Vec3{1.6, -1.2, 0.8};
                p.life = random(2, 4.5); p.size0 = 0.35f; p.size1 = random(2.2, 4.5); p.alpha = 0.32f; p.shade = 1; p.seed = random(0, 1); p.drag = 0.9f; p.rise = -0.7f; p.swirl = 1.6f;
                add(p);
            }
            if (t > flight.wet && speed < 5) for (int n = int(dt * 90 + rng_.uniform()); n > 0; --n) {
                const double a = rng_.range(0, 2 * kPi);
                Particle p;
                const Vec3 o{std::cos(a), 0, std::sin(a)};
                p.pos = flight.pad + o * flight.mountRadius + Vec3{0, flight.mountHeight, 0}; p.vel = o * rng_.range(-4, 5) + Vec3{0, rng_.range(-1, 3), 0};
                p.life = random(1, 2.6); p.size0 = 0.6f; p.size1 = random(2.5, 6); p.alpha = 0.30f; p.shade = 1; p.seed = random(0, 1); p.rise = -4; p.drag = 0.7f; p.swirl = 2;
                add(p);
            }
        }
        // Going through the speed of sound squeezes a cloud out of damp air
        if (b.mach > 0.90 && b.mach < 1.16 && air > 0.25 && b.active()) {
            const double k = std::sin(kPi * (b.mach - 0.90) / 0.26);
            const double shoulder = shipAt >= 0 ? b.baseOf(shipAt) + 17.5 : b.totalLength() * 0.7;
            for (int n = int(dt * 1500 * k + rng_.uniform()); n > 0; --n) {
                const double a = rng_.range(0, 2 * kPi), back = std::pow(rng_.uniform(), 0.7);
                const bool low = rng_.chance(0.35);
                const double y = (low ? 2.3 * m.radius : shoulder) - back * 3 * m.radius, r = m.radius * (0.97 + back * (low ? 1.07 : 1.53));
                Particle p;
                p.pos = pos + rot.rotate({r * std::cos(a), y - b.cg, r * std::sin(a)});
                p.vel = vel * 0.96 + rng_.direction() * 2;
                p.life = random(0.07, 0.20); p.size0 = 0.9f; p.size1 = random(1.6, 2.8); p.alpha = float(0.26 * k * (1 - back * 0.6)); p.shade = 1; p.seed = random(0, 1); p.drag = 0;
                add(p);
            }
        }

        double base = 0;
        for (const Module& k : b.modules) {
            // Fire licking up from the base of the burning part
            if (k.fire > 0.02 && air > 0.003) {
                const int n = int(dt * (60 + 200 * k.fire) + rng_.uniform());
                for (int i = 0; i < n; ++i) {
                    const double a = rng_.range(0, 2 * kPi), y = base + rng_.range(0.5, 3 + 14 * k.fire);
                    Particle p;
                    p.pos = pos + rot.rotate({k.radius * std::cos(a), y - b.cg, k.radius * std::sin(a)});
                    p.vel = vel * 0.82 + rng_.direction() * 4;
                    p.life = random(0.8, 3.6); p.size0 = 0.8f; p.size1 = random(3, 9);
                    p.heat = random(0.8, 1.15); p.cool = random(0.25, 0.7); p.alpha = 0.7f; p.shade = 0.07f; p.clean = 0.4f; p.seed = random(0, 1); p.drag = 1.4f; p.swirl = 3;
                    add(p);
                }
            }
            // and a long black smear behind it that shows from far away
            if (k.fire > 0.05 && air > 0.003) for (int i = int(dt * (70 + 160 * k.fire) + rng_.uniform()); i > 0; --i) {
                const double angle = rng_.range(0, 2 * kPi), back = rng_.uniform();
                Particle p;
                p.pos = pos + rot.rotate({k.radius * 1.2 * std::cos(angle), base + rng_.range(-3, 6) - b.cg, k.radius * 1.2 * std::sin(angle)}) - vel * (dt * back * 0.14);
                p.vel = vel * 0.86 + rot.rotate({std::cos(angle), 0, std::sin(angle)}) * rng_.range(4, 16) + rng_.direction() * 5;
                p.life = random(2, 6); p.size0 = 2.2f; p.size1 = random(12, 26);
                p.heat = random(0.3, 0.9); p.cool = random(0.15, 0.5); p.alpha = 0.8f; p.shade = 0.05f; p.clean = 0.4f; p.seed = random(0, 1); p.drag = 0.9f; p.swirl = 3;
                add(p);
            }
            // Leaking propellant: a cold white jet
            if (k.leak > 0 && k.prop > 0) {
                const Vec3 dir = rot.rotate(k.leakDir);
                const double big = std::min(1.0, k.leak / 1000);   // a torn tank pours, a crack hisses
                const bool space = air <= 0.003;           // nothing holds it together: a thin fan that spreads and is gone
                const int n = int(dt * (70 + 230 * big) * (space ? 0.8 : 1) + rng_.uniform());
                for (int i = 0; i < n; ++i) {
                    Particle p;
                    p.pos = pos + rot.rotate(k.leakPoint + Vec3{0, base - b.cg, 0});
                    p.vel = vel * (air > 0.003 ? lerp(0.90, 0.96, big) : 1.0) + dir * rng_.range(14, 40) * (1 + 1.6 * big) + rng_.direction() * (air > 0.003 ? 3 : 10);
                    p.life = space ? random(0.4, 1.3) : random(0.8, 2.4); p.size0 = space ? 0.12f : 0.3f; p.size1 = float((3 + std::sqrt(k.leak) * 0.35) * (air > 0.003 ? 1 : 1.8));
                    p.alpha = float(air > 0.003 ? 0.30 + 0.25 * big : 0.035 + 0.06 * big); p.seed = random(0, 1); p.drag = float(1.5 * std::min(1.0, air * 3)); p.shade = 1.0f;
                    add(p);
                }
            }
            base += k.length;
        }
        // Re-entry wake
        if (b.heatFlux > 60000) {
            const double hot = std::min(1.0, b.heatFlux / 420000);
            const int n = int(dt * 1500 * (0.3 + 0.7 * hot) + rng_.uniform());
            const Vec3 back = -normalize(vel);
            for (int i = 0; i < n; ++i) {
                // Glowing gas wraps round the hull and streams off behind, drawn as wide soft streaks
                Particle p;
                const double a = rng_.range(0, 2 * kPi), y = rng_.range(0, b.totalLength()), r = m.radius * rng_.range(0.85, 1.25);
                p.spark = true; p.carry = vel;
                p.pos = pos + rot.rotate({r * std::cos(a), y - b.cg, r * std::sin(a)}) + back * rng_.range(3, 9);
                p.vel = vel + back * rng_.range(60, 230) + rng_.direction() * 4;
                p.life = random(0.12, 0.65); p.size0 = float(random(0.10, 0.32) * m.radius); p.size1 = p.size0;
                p.heat = random(0.0, 0.55); p.alpha = float(0.05 * hot); p.drag = 0;
                add(p);
            }
            for (int i = int(dt * 60 * hot + rng_.uniform()); i > 0; --i) {
                Particle p;
                p.spark = true; p.carry = vel;
                p.pos = pos + rot.rotate({rng_.range(-m.radius, m.radius), rng_.range(-b.cg, b.totalLength() - b.cg), 0}); p.vel = vel + back * rng_.range(120, 320) + rng_.direction() * 8;
                p.life = random(0.2, 0.9); p.size0 = p.size1 = 0.05f; p.heat = random(0.3, 0.8); p.drag = 0;
                add(p);
            }
        }
    }
}

void Particles::follow(const Sim& sim, double dt) {
    follow(Seen::of(sim), dt);
    const double t = sim.time();
    const Quat g = planet::groundRotation(t);
    if (sim.controls.dumpPropellant) for (const Body& b : sim.bodies()) {
        if (!b.active() || !b.has(ModuleKind::Ship) || b.modules[0].prop <= 0) continue;
        const Quat rot = g.conj() * b.rot;
        const Vec3 pos = planet::toGround(b.pos, t), vel = g.unrotate(b.vel - planet::airVelocity(b.pos));
        Particle p;
        p.pos = pos + rot.rotate({0, 1 - b.cg, -3.1}); p.vel = vel * 0.95 + rot.rotate({0, -6, -24}) + rng_.direction() * 3;
        p.life = 2.2f; p.size0 = 0.6f; p.size1 = 9; p.alpha = density(pos) > 0.003 ? 0.3f : 0.05f; p.seed = random(0, 1); p.shade = 1; p.drag = 0.8f;
        add(p);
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

void Particles::burst(const Event& e, double share) {
    const double air = density(e.pos);
    const bool thick = air > 0.01;
    const Vec3 up = upOf(e.pos), carry = e.vel * (thick ? 0.75 : 1.0);
    struct Cloud { int n; double speed, size, life, heat, cool, shade, alpha, rise = 0, hollow = 0; };
    auto some = [&](int n) { return share >= 1 ? n : int(std::ceil(n * share)); };
    auto cloud = [&](const Cloud& c) {
        for (int i = 0; i < some(c.n); ++i) {
            Particle p;
            const Vec3 d = rng_.direction();
            const double r = lerp(std::cbrt(rng_.uniform()), 1.0, c.hollow);
            p.pos = e.pos + d * (c.size * 0.35 * r);
            p.vel = carry + d * (c.speed * r * rng_.range(0.8, 1.15));
            p.life = random(c.life * 0.5, c.life * 1.3) * (share < 1 ? 0.45f : 1.0f); p.size0 = float(c.size * random(0.22, 0.42)); p.size1 = float(c.size * random(0.7, 1.4));
            p.heat = float(c.heat * random(0.8, 1.15)); p.cool = float(c.cool * random(0.5, 1.4)); p.alpha = float(c.alpha);
            p.shade = float(c.shade * random(0.7, 1.3)); p.clean = 0.5f; p.seed = random(0, 1); p.swirl = thick ? float(c.speed * 0.10) : 0;
            p.drag = float(0.15 + 2.1 * std::min(1.0, air * 2)); p.rise = air > 0.05 ? float(c.rise) : 0;
            add(p);
        }
    };
    auto sparks = [&](int n, double speed, double life) {
        for (int i = 0; i < some(n); ++i) {
            Particle p;
            p.spark = true; p.carry = carry;
            p.pos = e.pos; p.vel = carry + rng_.direction() * (speed * std::pow(rng_.uniform(), 0.6));
            p.life = random(life * 0.3, life); p.size0 = p.size1 = float(0.05 + speed * 0.0006); p.heat = random(0.35, 1.0); p.drag = float(0.05 + 0.9 * std::min(1.0, air));
            add(p);
        }
    };
    auto scatter = [&](int n, double speed, double size) {
        for (int i = 0; i < some(n); ++i) {
            Wreck w;
            const Vec3 d = rng_.direction();
            w.pos = e.pos + d * 3; w.vel = e.vel * (thick ? 0.9 : 1.0) + d * random(speed * 0.2, speed); w.axis = rng_.direction();
            w.spin = random(1, 9); w.size = float(size * random(0.3, 1.2)); w.smoke = rng_.chance(0.5) ? 1.0f : 0.0f;
            wrecks_.push_back(w);
        }
    };
    switch (e.type) {
        case EventType::Explosion: {
            const double s = clamp(std::cbrt(e.size / 2e10), 0.12, 2.2);   // 1 for about 50 t of propellant
            if (thick) {
                cloud({int(90 + 170 * s), 95 * s + 18, 30 * s + 5, 3.2, 1.25, 1.5 + 0.8 * s, 0.10, 0.85, 4});     // fireball
                cloud({int(60 + 110 * s), 62 * s + 10, 42 * s + 6, 13, 0.85, 1.9 + s, 0.12, 0.70, 7});            // soot that outlives it
                cloud({int(30 + 40 * s), 190 * s + 40, 13 * s + 2, 1.1, 1.0, 0.5, 0.3, 0.35, 0, 1});              // fingers flung out ahead
                cloud({70, 330, 9 * s + 3, 0.42, 0, 0.1, 1.0, float(0.16 * std::min(1.0, air * 3)), 0, 1});        // shock wave in damp air
            } else {   // nothing to hold it together: a shell of light that thins out
                cloud({int(120 + 160 * s), 260 * s + 60, 26 * s + 5, 2.4, 1.2, 0.7, 0.55, 0.30, 0, 0.8});
                cloud({int(60 + 60 * s), 90 * s + 20, 26 * s + 5, 2.0, 1.25, 0.9, 0.2, 0.6});
            }
            sparks(int(160 + 320 * s), 230 * s + 50, thick ? 2.6 : 4.5);
            scatter(int(26 + 46 * s), 140 * s + 25, 1.8);
            break;
        }
        case EventType::Impact:
            if (e.secret) {          // a grain: a flash, and a spray of bright dust that is gone at once
                cloud({26, 70, 1.3, 0.45, 1.3, 0.2, 0.15, 0.9});
                sparks(150, 260, 0.9);
                break;
            }
            cloud({60, 42, 5.5, 1.3, 1.25, 0.5, 0.25, 0.8});
            cloud({26, 16, 7, 4, 0.5, 0.5, 0.25, 0.5});
            sparks(240, 150, 1.8);
            scatter(16, 60, 0.6);
            break;
        case EventType::Damage:
            if (e.size > 0 && !e.secret) { cloud({44, 30, 7, 1.5, 1.2, 0.6, 0.16, 0.8}); sparks(120, 90, 1.4); scatter(8, 40, 0.5); }
            break;
        case EventType::Breakup:
            cloud({60, 50, 10, 3, 1.0, 0.7, 0.4, 0.6}); sparks(200, 120, 2.2); scatter(26, 70, 1.4);
            break;
        case EventType::Staging:
        case EventType::CapsuleSeparation:
            cloud({80, 22, 5, 1.7, 0, 0.1, 1.0, 0.30, 0, 0.7});
            sparks(40, 26, 1.6);
            break;
        case EventType::Splashdown:
            for (int i = 0; i < 260; ++i) {
                Particle p;
                const Vec3 d = normalize(reject(rng_.direction(), up));
                p.pos = e.pos + d * rng_.range(1, 4); p.vel = d * rng_.range(2, 12) + up * rng_.range(3, 18);
                p.life = random(1.2, 3.2); p.size0 = 0.5f; p.size1 = random(1.6, 4.5); p.alpha = 0.5f; p.shade = 1; p.rise = -9; p.drag = 0.4f; p.seed = random(0, 1);
                add(p);
            }
            break;
        case EventType::Touchdown:
            cloud({60, 14, 8, 5, 0, 0.1, 0.62, 0.35});
            break;
        default: break;
    }
}

void Particles::shed(const Vec3& pos, const Vec3& vel, const Vec3& out, double spread, int count) {
    for (int i = 0; i < count; ++i) {
        Wreck w;
        w.tile = true;
        w.pos = pos + reject(rng_.direction(), out) * (spread * std::sqrt(rng_.uniform())) + out * 0.15;
        w.vel = vel + out * rng_.range(1.0, 5.0) + rng_.direction() * 1.2;
        w.axis = rng_.direction(); w.spin = random(1, 8); w.size = rng_.chance(0.6) ? 0.21f : random(0.07, 0.17);
        wrecks_.push_back(w);
    }
}

void Particles::collect(Frame& f, double lag, const Mesh* panel, const Mesh* rock, const Mesh* tile) const {
    f.puffs.reserve(f.puffs.size() + list_.size());
    for (const Particle& p : list_) {
        const float k = p.age / p.life;
        Puff q;
        q.pos = p.pos - p.vel * lag;
        if (p.spark) {
            q.streak = (p.vel - p.carry) * 0.022 + Vec3{0, 0.02, 0};
            q.size = p.size0; q.heat = p.heat * (1 - k * 0.7f); q.alpha = p.alpha * (1 - k) * (1 - k);
            f.puffs.push_back(q);
            continue;
        }
        q.size = p.size0 + (p.size1 - p.size0) * std::sqrt(k);
        q.alpha = p.alpha * std::min(1.0f, p.age * 8 + 0.2f) * (1 - k) * (1 - k * 0.4f);
        const float cold = p.age / (p.cool > 0 ? p.cool : p.life * 0.45f);
        q.heat = cold < 1 ? p.heat * std::pow(1 - cold, 0.7f) : 0;
        q.seed = p.seed + p.age * 0.035f;   // the shape boils as it ages
        q.shade = p.shade;
        q.clean = p.clean;
        f.puffs.push_back(q);
    }
    for (const Wreck& w : wrecks_) {
        DrawItem d;
        d.mesh = w.rock ? rock : w.tile ? tile : panel;
        d.pos = w.pos - w.vel * lag;
        d.rot = axisAngle(w.axis, w.angle);
        d.scale = {w.size, w.tile ? w.size : w.size * 1.4, w.size};
        d.soot = w.tile ? 0 : 0.8;
        d.heat = w.tile ? 288 : 288 + 1100 * std::max(0.0, 1.0 - w.age / 5.0);
        d.castsShadow = false;
        f.items.push_back(d);
    }
}

}  // namespace salvus
