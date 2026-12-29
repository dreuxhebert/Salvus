// Hits, leaks, fire, explosions and breaking up.
#include "salvus/sim.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {
constexpr double kStructuralLimitStack = 11000;   // Pa of sideways air pressure, booster attached
constexpr double kStructuralLimitShip = 60000;
constexpr double kStructuralLimitCapsule = 200000;
}

void Sim::updateDamage(Body& b) {
    if (b.status != BodyStatus::Flying) return;
    const double airDensity = planet::atmosphere(planet::altitude(b.pos)).density;

    double weakest = 1;
    for (Module& m : b.modules) {
        weakest = std::min(weakest, m.hull);
        if (m.leak > 0) {
            m.prop = std::max(0.0, m.prop - m.leak * kStep);
            // Fire needs fuel and either air or a running engine to feed it.
            if (m.fire > 0) m.fire += (airDensity > 0.01 ? 0.03 : -0.03) * kStep;
        } else if (m.fire > 0) {
            m.fire -= 0.004 * kStep;
        }
        if (m.prop <= 0) m.fire = std::min(m.fire, 0.1);
        m.fire = clamp(m.fire, 0, 1);
        m.hull -= m.fire * 0.028 * kStep;
        if (m.cabinLeak > 0) m.cabinPressure = std::max(0.0, m.cabinPressure - m.cabinLeak * kStep);
        if (controls.dumpPropellant && m.kind == ModuleKind::Ship) m.prop = std::max(0.0, m.prop - 1400 * kStep);
        if (m.kind == ModuleKind::Ship && controls.legs && !m.legsDeployed) m.legsDeployed = true;
    }
    for (const Module& m : b.modules) {
        if (m.hull > 0) continue;
        if (m.kind == ModuleKind::Capsule) explode(b, "Capsule destroyed");
        else if (m.prop > 0.01 * m.propCapacity) explode(b, std::string(name(m.kind)) + " exploded");
        else breakUp(b);
        return;
    }

    const double sideways = b.dynamicPressure * std::abs(std::sin(b.angleOfAttack));
    double limit = b.has(ModuleKind::Booster) ? kStructuralLimitStack
                 : b.has(ModuleKind::Ship) ? kStructuralLimitShip : kStructuralLimitCapsule;
    limit *= 0.35 + 0.65 * weakest;
    if (b.has(ModuleKind::Booster) && b.modules.size() == 1) limit *= 5;  // short and nearly empty
    if (sideways > limit) {
        b.overload += kStep * sideways / limit;
        if (b.overload > 0.4) breakUp(b);
    } else {
        b.overload = std::max(0.0, b.overload - kStep);
    }
}

void Sim::inject(Hazard h) {
    const bool projectile = h.type == HazardType::Meteoroid || h.type == HazardType::OrbitalDebris;
    if (!projectile) { apply(h); return; }

    // Pick the body that has the target, or anything still flying.
    Body* body = nullptr;
    for (Body& b : bodies_) if (b.active() && b.has(h.target)) body = &b;
    if (!body) for (Body& b : bodies_) if (b.active() && (b.has(ModuleKind::Ship) || b.has(ModuleKind::Capsule))) { body = &b; break; }
    if (!body) return;
    int mi = body->find(h.target);
    if (mi < 0) mi = 0;
    const Module& m = body->modules[mi];

    Incoming in;
    in.hazard = h;
    in.bodyId = body->id;
    in.module = mi;
    const Vec3 out{std::cos(h.azimuth), 0, std::sin(h.azimuth)};
    in.point = out * m.radius + Vec3{0, body->baseOf(mi) + clamp(h.height, 0.02, 0.98) * m.length, 0};
    const double warning = h.type == HazardType::Meteoroid ? 3.0 : 2.0;
    in.impactTime = time_ + warning;
    const Vec3 up = normalize(body->pos);
    Vec3 from = body->rot.rotate(out) + rng_.direction() * 0.5;
    if (h.type == HazardType::Meteoroid) from += up * 0.9;
    // Nothing arrives through the planet.
    if (dot(from, up) < 0.05) from += up * (0.05 - dot(from, up));
    const double speed = h.type == HazardType::Meteoroid ? rng_.range(1500, 4000) : rng_.range(6000, 12000);
    in.closing = normalize(from) * -speed;
    const double energy = std::pow(10.0, 5.2 + 2.4 * h.severity);
    in.radius = std::cbrt(2 * energy / (speed * speed) / 3000 * 0.75 / kPi);
    incoming_.push_back(in);
    emit(EventType::Note, *body, h.type == HazardType::Meteoroid ? "Meteoroid on collision course" : "Debris on collision course");
}

void Sim::hit(Body& b, int mi, const Vec3& point, double energy, const Vec3& closing) {
    Module& m = b.modules[mi];
    const double reach = 0.9 * std::cbrt(energy / 1e6);  // m, how far the damage spreads
    const Vec3 local = point - Vec3{0, b.baseOf(mi), 0};
    emit(EventType::Impact, b, std::string(name(m.kind)) + format(" hit, %.1f MJ", energy / 1e6), energy);
    events_.back().pos = planet::toGround(b.pos + b.rot.rotate(point - Vec3{0, b.cg, 0}), time_);

    // The knock. Fast debris splashes, so it delivers several times its own momentum.
    const double speed = length(closing);
    const Vec3 push = b.rot.unrotate(closing / speed) * (2 * energy / speed * 3.0);
    if (b.status == BodyStatus::Flying) {
        b.vel += b.rot.rotate(push) / b.mass;
        const Vec3 L = cross(point - Vec3{0, b.cg, 0}, push);
        b.spin += {L.x / b.inertiaSide, L.y / b.inertiaRoll, L.z / b.inertiaSide};
    }

    auto harm = [&](double distance) {
        return std::exp(-(distance * distance) / (reach * reach)) * rng_.range(0.7, 1.4);
    };
    auto say = [&](const std::string& s) { emit(EventType::Damage, b, s); };

    m.hull -= 0.18 * std::pow(energy / 1e7, 0.7) * rng_.range(0.7, 1.4);
    int dead = 0;
    for (Engine& e : m.engines) {
        const bool ok = e.usable();
        // The bells hang below the module, so engines catch hits near the base.
        e.health -= harm(std::max(0.0, length(e.pos - local) - 1.0));
        if (ok && !e.usable()) ++dead;
        else if (ok && e.health < 0.8 && rng_.chance(0.5)) e.gimbalJammed = true;
    }
    if (dead) say(format(dead > 1 ? "%.0f engines lost" : "%.0f engine lost", dead));
    if (m.propCapacity > 0 && local.y > m.tankBase - reach && local.y < m.tankTop + reach && m.prop > 0) {
        m.leak += 90 * reach * reach * rng_.range(0.4, 1.3) * (m.kind == ModuleKind::Capsule ? 0.05 : 1);
        m.leakPoint = local;
        m.leakDir = normalize(Vec3{local.x, 0, local.z});
        say(std::string(name(m.kind)) + format(" tank leaking %.0f kg/s", m.leak));
        if (rng_.chance(0.35)) { m.fire = std::max(m.fire, 0.15); say(std::string(name(m.kind)) + " on fire"); }
    }
    if (dead && m.fire <= 0 && rng_.chance(0.3)) { m.fire = 0.12; say(std::string(name(m.kind)) + " engine bay on fire"); }
    if (m.finArea > 0 && std::abs(local.y - m.finY) < 4 + reach) {
        const double before = m.fins;
        m.fins = std::max(0.0, m.fins - 0.6 * harm(std::max(0.0, std::abs(local.y - m.finY) - 3)));
        if (before - m.fins > 0.1) say("Control surfaces damaged");
    }
    for (size_t i = 0; i < m.flaps.size(); ++i) {
        Flap& f = m.flaps[i];
        const double before = f.health;
        f.health = std::max(0.0, f.health - harm(std::max(0.0, length(f.hinge + Vec3{f.side * f.reach, 0, 0} - local) - 2.5)));
        if (before - f.health < 0.1) continue;
        f.jammed = f.jammed || rng_.chance(0.3);
        say(flapName(i) + (f.health <= 0 ? " flap torn off" : f.jammed ? " flap jammed" : " flap damaged"));
    }
    if (m.hasShield) {
        const double facing = m.kind == ModuleKind::Capsule ? 1 - local.y / m.length : normalize(Vec3{local.x, 0, local.z}).z;
        if (facing > 0.1) {
            m.shield = std::max(0.0, m.shield - facing * std::min(0.9, 0.16 * reach * reach * rng_.range(0.6, 1.4)));
            if (m.shield < 0.95) say(format("Heat shield down to %.0f%%", m.shield * 100));
        }
    }
    if (m.hasLegs && local.y < 4) m.legs = std::max(0.0, m.legs - harm(local.y));
    for (size_t pod = 0; pod * 3 < m.jets.size(); ++pod) {
        if (harm(std::max(0.0, length(m.jets[pod * 3].pos - local) - 0.5)) < 0.5) continue;
        for (size_t i = pod * 3; i < pod * 3 + 3; ++i) m.jets[i].health = 0;
        say("Steering jets lost");
    }
    if (rng_.chance(0.08 * reach)) { m.avionics *= 0.4; say("Flight computer damaged"); }
    if (m.kind == ModuleKind::Capsule) {
        m.cabinLeak += 0.012 * reach * rng_.range(0.4, 1.5);
        outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - 0.12 * reach * rng_.range(0.2, 1.4));
        say("Cabin losing pressure");
        for (Parachute& c : m.chutes) if (rng_.chance(0.2 * reach)) c.working = false;
    }
}

void Sim::apply(const Hazard& h) {
    if (h.type == HazardType::StagingJam) { stagingJammed_ = true; return; }  // found out later
    Body* body = nullptr;
    int mi = -1;
    ModuleKind target = h.target;
    if (h.type == HazardType::ParachuteFault || h.type == HazardType::CabinLeak) target = ModuleKind::Capsule;
    if (h.type == HazardType::LandingGearFault || h.type == HazardType::AvionicsFault) target = ModuleKind::Ship;
    if (h.type == HazardType::StuckThruster && target == ModuleKind::Booster) target = ModuleKind::Ship;  // it has no jets
    for (Body& b : bodies_) if (b.active() && b.has(target)) { body = &b; mi = b.find(target); }
    if (!body) for (Body& b : bodies_) if (b.active() && b.has(ModuleKind::Ship)) { body = &b; mi = 0; }
    if (!body) return;
    // A propulsion fault only makes sense in the stage that is firing.
    if (h.type == HazardType::EngineFailure || h.type == HazardType::EngineExplosion || h.type == HazardType::GimbalJam) mi = 0;
    Module& m = body->modules[mi];
    const std::string who = name(m.kind);
    auto say = [&](const std::string& s, double size = 0) { emit(EventType::Damage, *body, s, size); };
    const int n = int(m.engines.size());

    switch (h.type) {
        case HazardType::EngineFailure: {
            int mains = 0;
            for (const Engine& e : m.engines) mains += e.group == EngineGroup::Main;
            const int pool = mains > 0 ? mains : n;  // mains come first in the list
            const int kill = std::max(1, int(std::lround(h.severity * pool)));
            int left = kill;
            for (int tries = 0; left > 0 && tries < 100; ++tries) {
                Engine& e = m.engines[size_t(rng_.index(pool))];
                if (e.usable()) { e.health = 0; --left; }
            }
            say(who + format(kill > 1 ? ": %.0f engines shut down" : ": %.0f engine shut down", kill));
            break;
        }
        case HazardType::EngineExplosion: {
            const Vec3 at = m.engines[size_t(rng_.index(n))].pos;
            int dead = 0;
            for (Engine& e : m.engines) if (length(e.pos - at) < 0.8 + 2.0 * h.severity) { e.health = 0; ++dead; }
            m.hull -= 0.1 + 0.3 * h.severity * rng_.uniform();
            if (rng_.chance(0.3 + 0.6 * h.severity)) { m.fire = 0.2; m.leak += 60 * h.severity; m.leakPoint = at; m.leakDir = {0, -1, 0}; }
            say(who + format(": engine blew up, %.0f lost", dead), 2e6);
            break;
        }
        case HazardType::TankLeak: {
            m.leak += lerp(30, 500, h.severity) * (m.kind == ModuleKind::Capsule ? 0.02 : 1);
            m.leakDir = {std::cos(h.azimuth), 0, std::sin(h.azimuth)};
            m.leakPoint = m.leakDir * m.radius + Vec3{0, lerp(m.tankBase, m.tankTop, h.height), 0};
            say(who + format(" tank leaking %.0f kg/s", m.leak));
            break;
        }
        case HazardType::Fire:
            m.fire = std::max(m.fire, 0.15 + 0.4 * h.severity);
            m.leak += 15; m.leakDir = {std::cos(h.azimuth), 0, std::sin(h.azimuth)};
            m.leakPoint = m.leakDir * m.radius + Vec3{0, 2, 0};
            say(who + " on fire");
            break;
        case HazardType::GimbalJam: {
            int jammed = 0;
            for (Engine& e : m.engines) if (rng_.chance(0.25 + 0.75 * h.severity)) {
                e.gimbalJammed = true; ++jammed;
                e.gimbalX = rng_.range(-1, 1) * e.maxGimbal * 0.5;
                e.gimbalZ = rng_.range(-1, 1) * e.maxGimbal * 0.5;
            }
            say(who + format(": steering jammed on %.0f engines", jammed));
            break;
        }
        case HazardType::FinLoss:
            if (m.flaps.empty()) {
                m.fins = std::max(0.0, m.fins - 0.3 - 0.7 * h.severity);
                say(who + format(" fins down to %.0f%%", m.fins * 100));
            } else {
                const size_t i = size_t(rng_.index(int(m.flaps.size())));
                m.flaps[i].health = std::max(0.0, m.flaps[i].health - 0.3 - 0.7 * h.severity);
                m.flaps[i].jammed = rng_.chance(0.5);
                say(flapName(i) + format(m.flaps[i].jammed ? " flap jammed, %.0f%% of it left" : " flap down to %.0f%%", m.flaps[i].health * 100));
            }
            break;
        case HazardType::StuckThruster:
            if (m.jets.empty()) break;
            m.jets[size_t(rng_.index(int(m.jets.size())))].stuck = true;
            say(who + ": attitude thruster stuck open");
            break;
        case HazardType::ShieldDamage:
            m.shield = std::max(0.0, m.shield - 0.15 - 0.75 * h.severity);
            say(who + format(" heat shield down to %.0f%%", m.shield * 100));
            break;
        case HazardType::CabinLeak:
            m.cabinLeak += lerp(0.0005, 0.02, h.severity);
            say("Cabin losing pressure");
            break;
        case HazardType::ParachuteFault: {
            int bad = 0;
            for (Parachute& c : m.chutes) if (rng_.chance(0.2 + 0.6 * h.severity)) { c.working = false; ++bad; }
            say(format("%.0f of 5 parachutes will not open", bad));
            break;
        }
        case HazardType::LandingGearFault:
            m.legs = std::max(0.0, 1 - 0.4 - 0.6 * h.severity);
            say("Landing legs damaged");
            break;
        case HazardType::AvionicsFault:
            m.avionics = clamp(1 - 0.3 - 0.6 * h.severity, 0.1, 1);
            say("Flight computer degraded");
            break;
        default: break;
    }
}

void Sim::blast(const Vec3& pos, double propellant, int skipId) {
    // Hopkinson scaling: the danger radius grows with the cube root of the charge.
    const double tnt = std::min(propellant, 120000.0) * 0.1 + 5;
    const double radius = 2.0 * std::cbrt(tnt);
    for (size_t i = 0; i < bodies_.size(); ++i) {
        Body& b = bodies_[i];
        if (b.id == skipId || !b.active()) continue;
        const double harm = std::pow(radius / std::max(1.0, length(b.pos - pos)), 3.0);
        if (harm < 0.03) continue;
        for (Module& m : b.modules) m.hull -= harm;
        b.spin += rng_.direction() * std::min(harm, 1.0);
        emit(EventType::Damage, b, std::string(name(b.modules.back().kind)) + " caught by the blast");
    }
}

void Sim::explode(Body& b, const std::string& why) {
    double prop = 0;
    for (const Module& m : b.modules) prop += m.prop;
    emit(EventType::Explosion, b, why, 1e6 + prop * 4e5);
    b.status = BodyStatus::Destroyed;
    const Vec3 pos = b.pos;
    const int id = b.id;
    const int cap = b.find(ModuleKind::Capsule);
    if (cap > 0) {
        // The capsule is the strongest part. Now and then it is thrown clear in one piece.
        if (rng_.chance(0.25)) {
            Body c;
            c.id = nextId_++;
            c.modules = {b.modules[cap]};
            Module& m = c.modules[0];
            m.hull = std::min(m.hull, rng_.range(0.25, 0.7));
            if (rng_.chance(0.4)) m.chutes[size_t(rng_.index(5))].working = false;
            c.updateMassProperties();
            c.pos = b.pos + b.rot.rotate({0, b.baseOf(cap) + c.cg - b.cg, 0});
            c.vel = b.vel + b.rot.rotate({0, 45, 0}) + rng_.direction() * 15;
            c.rot = b.rot;
            c.spin = rng_.direction() * rng_.range(0.5, 2.5);
            c.prevPos = c.pos; c.prevRot = c.rot;
            outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - rng_.range(0.1, 0.5));
            bodies_.push_back(c);  // `b` may dangle from here on
            emit(EventType::Note, bodies_.back(), "Capsule thrown clear of the explosion");
            blast(pos, prop * 0.02, bodies_.back().id);
            return;
        }
        outcome_.crewHealth = 0;
    } else if (cap == 0) {
        outcome_.crewHealth = 0;
    }
    blast(pos, prop, id);
}

void Sim::breakUp(Body& b) {
    emit(EventType::Breakup, b, std::string(name(b.modules.front().kind)) + " broke apart", 5e5);
    explode(b, "Vehicle lost");
}

}  // namespace salvus
