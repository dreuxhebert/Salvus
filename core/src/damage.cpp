// Hits, leaks, fire, explosions and breaking up.
#include "salvus/sim.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {
constexpr double kRelight = 1.0 / 80;             // per second, for a well-fed fire that was put out
constexpr double kBoiling = 100000;               // Pa a leaking tank keeps while cold liquid boils inside

Tank* nearestTank(Module& m, double y, double reach) {
    Tank* best = nullptr;
    for (Tank& t : m.tanks) {
        if (t.capacity <= 0) continue;
        const double away = std::max({0.0, t.base - y, y - t.base - t.height});
        if (away < reach) { reach = away; best = &t; }
        if (away == 0) break;
    }
    return best;
}

void puncture(Tank& t, double across, Vec3 at) {
    at.y = clamp(at.y, t.base, t.base + t.height);
    if (t.hole <= 0 || at.y < t.holePoint.y) { t.holePoint = at; t.holeDir = normalize(Vec3{at.x, 0, at.z}, {1, 0, 0}); }
    t.hole += kPi / 4 * across * across;
}
}  // namespace

void Sim::updateDamage(Body& b) {
    if (b.status != BodyStatus::Flying && b.status != BodyStatus::Docked) return;

    double weakest = 1;
    for (Module& m : b.modules) {
        weakest = std::min(weakest, m.hull);
        updateTanks(b, m);
        updateFire(b, m);
        if (scenario_.strike) starveEngines(m, m.kind == ModuleKind::Ship);
        if (m.cabinLeak > 0) m.cabinPressure = std::max(0.0, m.cabinPressure - m.cabinLeak * kStep);
        if ((controls.dumpPropellant || pressed(Switch::DumpFuel)) && m.kind == ModuleKind::Ship) m.burn(1400 * kStep);
        if (m.hasLegs && (controls.legs || pressed(Switch::Legs)) && !m.legsDeployed) { m.legsDeployed = true; flipped(Switch::Legs); }
    }
    for (const Module& m : b.modules) {
        if (m.hull > 0) continue;
        if (m.kind == ModuleKind::Capsule) explode(b, "Capsule destroyed");
        else if (m.prop > 0.01 * m.propCapacity) explode(b, std::string(name(m.kind)) + " exploded");
        else breakUp(b);
        return;
    }

    const double sideways = length(b.bend);
    double pressure = 1;
    for (const Module& m : b.modules) if (m.kind != ModuleKind::Capsule) pressure = std::min(pressure, m.tankPressure());
    // The lowest stage carries it all. A tank stiffens like a full drink can, so losing pressure loses most of the strength.
    const Limits& built = b.modules[0].limits;
    double limit = b.has(ModuleKind::Booster) ? lerp(built.bendFlat, built.bendFull, pressure)
                 : b.has(ModuleKind::Ship) ? built.side * lerp(0.5, 1.0, pressure) : built.side;
    limit *= 0.35 + 0.65 * weakest;
    if (b.has(ModuleKind::Booster) && b.modules.size() == 1) limit *= 5;  // short and nearly empty
    if (sideways > limit) {
        b.overload += kStep * sideways / limit;
        if (b.overload > 0.4) breakUp(b);
    } else {
        b.overload = std::max(0.0, b.overload - kStep);
    }
}

// Holes drain the tanks and let the pressure out; running engines feed gas back in.
void Sim::updateTanks(Body& b, Module& m) {
    const double outside = planet::atmosphere(planet::altitude(b.pos)).pressure;
    const double push = std::max(0.0, b.felt.y) * planet::kG0;  // what the liquid weighs against the tank floor
    const double area = kPi * m.radius * m.radius;
    double burning = 0;
    for (const Engine& e : m.engines) burning += e.massFlow();

    m.leak = 0;
    m.leakPoint = {};
    m.leakDir = {0, -1, 0};
    double worst = 0;
    for (Tank& t : m.tanks) {
        if (t.capacity <= 0) continue;
        t.leak = t.jet = 0;
        double gasOut = 0;  // m^3/s
        const double head = t.base + t.depth() - t.holePoint.y;
        // Without weight the liquid clings to every wall, so any hole spits liquid and gas by turns.
        const bool adrift = scenario_.strike && push < 0.05;
        if (adrift && t.hole > 0 && t.mass > 0) {
            const double drive = std::max(0.0, t.pressure - outside), wet = 0.45;
            t.leak = std::min(wet * 0.6 * t.hole * std::sqrt(2 * t.density * drive), t.mass / kStep);
            t.jet = t.leak * std::sqrt(2 * drive / t.density);
            t.mass -= t.leak * kStep;
            gasOut = (1 - wet) * 0.6 * t.hole * 200;
        } else if (t.hole > 0 && t.mass > 0 && head > 0) {
            const double drive = std::max(0.0, t.pressure - outside + t.density * push * head);
            t.leak = std::min(0.6 * t.hole * std::sqrt(2 * t.density * drive), t.mass / kStep);
            t.jet = t.leak * std::sqrt(2 * drive / t.density);
            t.mass -= t.leak * kStep;
        } else if (t.hole > 0 && t.pressure > outside) {
            gasOut = 0.6 * t.hole * 200;  // choked flow, about 200 m/s for cold gas
            t.jet = std::max(0.0, t.hole * (1.2 * t.pressure - outside));
        }
        const double used = burning * t.capacity / m.propCapacity / t.density;
        const double room = area * t.height * (1.03 - t.level());
        const bool gas = m.kind != ModuleKind::Ship || pressed(&t == &m.tanks[1] ? Switch::MethaneGas : Switch::OxygenGas);
        const double in = gas ? Tank::kPressure * (1.3 * used + 0.3) : 0, out = t.pressure * (used + t.leak / t.density + gasOut);
        const double floor = std::max(outside, t.mass > 0 ? kBoiling : 0.0);
        t.pressure = clamp(t.pressure + (in - out) / room * kStep, std::min(floor, Tank::kPressure), Tank::kPressure);
        m.leak += t.leak;
        if (t.leak > worst) { worst = t.leak; m.leakPoint = t.holePoint; m.leakDir = t.holeDir; }
    }
    updateStore(b, m);
    const double spill = m.fed() ? 6 * m.brokenLines : 0;
    m.burn(spill * kStep);  // also brings the total up to date
    m.leak += spill;
}

void Sim::ignite(Body& b, Module& m, double size, const std::string& what) {
    if (m.fire <= 0) {
        m.fuse = rng_.range(22, 52) * guesses_[Guess::FireToTanks];
        m.nextEngine = rng_.range(8, 20) * guesses_[Guess::FireToEngine];
        emit(EventType::Damage, b, what);
    }
    m.fire = std::max(m.fire, size);
}

// A fire is as big as what feeds it: fuel spilling into the bay, and air or spilled oxygen.
void Sim::updateFire(Body& b, Module& m) {
    const bool purge = m.kind == ModuleKind::Booster ? controls.boosterPurge || pressed(Switch::BoosterBottle)
                     : m.kind == ModuleKind::Ship && (controls.shipPurge || pressed(Switch::ShipBottle));
    if (purge && !m.purged) {
        m.purged = true;
        flipped(m.kind == ModuleKind::Booster ? Switch::BoosterBottle : Switch::ShipBottle);
        if (m.fire <= 0) {
            emit(EventType::Note, b, std::string(name(m.kind)) + " fire bottle used");
        } else if (rng_.chance(guesses_[Guess::BottleWorks])) {
            m.fire = 0;
            m.smouldering = true;
            emit(EventType::Note, b, std::string(name(m.kind)) + " fire is out");
        } else {
            const double bought = rng_.range(10, 20);
            m.fire *= 0.3;
            m.fuse += bought;
            m.nextEngine += bought;
            emit(EventType::Note, b, std::string(name(m.kind)) + " fire is smaller but still burning");
        }
    }
    m.bayTemp += (288 + 900 * m.fire - m.bayTemp) * kStep / 3;  // the probe takes a few seconds to warm up
    if (m.fire <= 0 && !m.smouldering) return;

    double throttle = 0;
    for (const Engine& e : m.engines) throttle += e.throttle / double(m.engines.size());
    const double lines = m.fed() ? m.brokenLines : 0;
    const double fuel = 0.35 * lines * (0.6 + 0.4 * throttle) + m.tanks[1].leak / 100;
    const double air = planet::atmosphere(planet::altitude(b.pos)).density;
    const double oxygen = air / 0.1 + std::min(0.6, m.tanks[0].leak / 500 + 0.15 * lines);
    const double feed = std::min(fuel, 1.0) * std::min(oxygen, 1.0);
    if (m.fire <= 0) {
        // The gas from the bottle blows away while hot metal and leaking propellant stay.
        if (!rng_.chance(feed * kRelight * kStep)) return;
        m.smouldering = false;
        m.fire = 0.3;
        emit(EventType::Damage, b, std::string(name(m.kind)) + " fire is back");
    }
    m.fire = approach(m.fire, feed, 0.04 * kStep);
    if (m.fire <= 0) {
        emit(EventType::Note, b, std::string(name(m.kind)) + " fire burned out");
        return;
    }

    const double burned = std::min(1.0, m.fire * 1.25) * kStep;
    m.hull -= 0.01 * burned;
    m.nextEngine -= burned;
    if (m.nextEngine <= 0) {
        m.nextEngine = rng_.range(8, 20) * guesses_[Guess::FireToEngine];
        std::vector<Engine*> running;
        for (Engine& e : m.engines) if (e.usable()) running.push_back(&e);
        if (!running.empty()) {
            running[size_t(rng_.index(int(running.size())))]->health = 0;
            m.brokenLines += 0.3;
            emit(EventType::Damage, b, std::string(name(m.kind)) + format(": fire took out an engine, %.0f left", double(running.size() - 1)));
        }
    }
    m.fuse -= burned;
    if (m.fuse <= 0) m.hull = 0;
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
    const bool known = h.mass > 0 && h.speed > 0;
    // Nothing arrives through the planet.
    if (dot(from, up) < 0.05) from += up * (0.05 - dot(from, up));
    double speed = h.type == HazardType::Meteoroid ? rng_.range(1500, 4000) : rng_.range(6000, 12000);
    if (known) speed = h.speed;
    in.closing = normalize(from) * -speed;
    const double energy = known ? 0.5 * h.mass * speed * speed : std::pow(10.0, 5.2 + 2.4 * h.severity);
    in.radius = std::cbrt(2 * energy / (speed * speed) / 3000 * 0.75 / kPi);
    incoming_.push_back(in);
    emit(EventType::Note, *body, h.type == HazardType::Meteoroid ? "Meteoroid on collision course" : "Debris on collision course");
}

void Sim::hit(Body& b, const Incoming& in) {
    if (in.hazard.grain()) { pierce(b, in); return; }
    const int mi = in.module;
    const Vec3 point = in.point, closing = in.closing;
    const Hazard& h = in.hazard;
    const bool known = h.mass > 0 && h.speed > 0;  // the mission spells out the damage to engines and tanks
    const double energy = known ? 0.5 * h.mass * h.speed * h.speed : std::pow(10.0, 5.2 + 2.4 * h.severity);
    Module& m = b.modules[mi];
    const double reach = 0.9 * std::cbrt(energy / 1e6);  // m, how far the damage spreads
    const Vec3 local = point - Vec3{0, b.baseOf(mi), 0};
    emit(EventType::Impact, b, std::string(name(m.kind)) + format(" hit, %.1f MJ", energy / 1e6), energy);
    events_.back().pos = planet::toGround(b.pos + b.rot.rotate(point - Vec3{0, b.cg, 0}), time_);

    // The knock. Fast debris splashes, so it delivers several times its own momentum.
    const double speed = length(closing);
    const Vec3 push = b.rot.unrotate(closing / speed) * (2 * energy / speed * (speed > 1000 ? 3.0 : 1.0));
    if (b.status == BodyStatus::Flying) {
        b.vel += b.rot.rotate(push) / b.mass;
        const Vec3 L = cross(point - Vec3{0, b.cg, 0}, push);
        b.spin += {L.x / b.inertiaSide, L.y / b.inertiaRoll, L.z / b.inertiaSide};
    }

    auto harm = [&](double distance) {
        return std::exp(-(distance * distance) / (reach * reach)) * rng_.range(0.7, 1.4);
    };
    auto say = [&](const std::string& s) { emit(EventType::Damage, b, s); };

    m.hull -= 0.18 * guesses_[Guess::BlastHarm] * std::pow(energy / 1e7, 0.7) * rng_.range(0.7, 1.4);
    int dead = 0;
    if (known) {
        for (; dead < h.enginesLost; ++dead) {
            Engine* nearest = nullptr;
            for (Engine& e : m.engines)
                if (e.usable() && (!nearest || length(e.pos - local) < length(nearest->pos - local))) nearest = &e;
            if (!nearest) break;
            nearest->health = 0;
        }
    } else for (Engine& e : m.engines) {
        const bool ok = e.usable();
        // The bells hang below the module, so engines catch hits near the base.
        e.health -= harm(std::max(0.0, length(e.pos - local) - 1.0));
        if (ok && !e.usable()) ++dead;
        else if (ok && e.health < 0.8 && rng_.chance(0.5)) e.gimbalJammed = true;
    }
    if (dead) say(format(dead > 1 ? "%.0f engines lost" : "%.0f engine lost", dead));
    m.brokenLines += dead;
    double across = known ? h.hole : std::min(0.35, 0.25 * std::cbrt(energy / 2.4e6) * rng_.range(0.7, 1.2));
    if (m.kind == ModuleKind::Capsule) across *= 0.1;  // small tanks behind the cabin wall
    bool fuelOut = false;
    if (Tank* t = nearestTank(m, local.y, known ? 1e9 : reach); t && across > 0) {
        puncture(*t, across, local);
        if (rng_.chance(0.1)) t->gaugeStuck = true;
        fuelOut = t == &m.tanks[1];
        say(std::string(name(m.kind)) + (m.kind == ModuleKind::Capsule ? " tank" : fuelOut ? " methane tank" : " oxygen tank") + format(" torn open, %.0f cm hole", across * 100));
    }
    if (known ? h.startsFire : (dead && rng_.chance(0.4)) || (fuelOut && rng_.chance(0.35)))
        ignite(b, m, 0.3, std::string(name(m.kind)) + " engine bay on fire");
    if (m.finArea > 0 && std::abs(local.y - m.finY) < 4 + reach) {
        const double before = m.fins;
        m.fins = std::max(0.0, m.fins - 0.6 * harm(std::max(0.0, std::abs(local.y - m.finY) - 3)));
        if (before - m.fins > 0.1) say("Control surfaces damaged");
    }
    for (Vane& f : m.vanes) {
        const Vec3 at{f.out * std::cos(f.angle), f.y, f.out * std::sin(f.angle)};
        const double before = f.health;
        f.health = std::max(0.0, f.health - harm(std::max(0.0, length(at - local) - 1.5)));
        if (before - f.health < 0.1) continue;
        f.jammed = f.jammed || rng_.chance(0.3);
        say("Steering fin damaged");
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
    for (size_t pod = 0; pod < 4 && !m.jets.empty(); ++pod) {
        if (harm(std::max(0.0, length(m.jets[pod * 3].pos - local) - 0.5)) < 0.5) continue;
        for (size_t i = 0; i < m.jets.size(); ++i) if (podOf(i) == pod) m.jets[i].health = 0;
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
    if (scenario_.landing) target = ModuleKind::Booster;
    else if (h.type == HazardType::ParachuteFault || h.type == HazardType::CabinLeak) target = ModuleKind::Capsule;
    if (!scenario_.landing && (h.type == HazardType::LandingGearFault || h.type == HazardType::AvionicsFault)) target = ModuleKind::Ship;
    if (h.type == HazardType::StuckThruster && target == ModuleKind::Booster && !scenario_.landing) target = ModuleKind::Ship;  // it has no jets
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
            m.brokenLines += dead;
            say(who + format(": engine blew up, %.0f lost", dead), 2e6);
            if (rng_.chance(0.3 + 0.6 * h.severity)) ignite(*body, m, 0.2, who + " engine bay on fire");
            break;
        }
        case HazardType::TankLeak: {
            const Tank& last = m.tanks[m.tanks[1].capacity > 0 ? 1 : 0];
            const double y = lerp(m.tanks[0].base, last.base + last.height, h.height);
            const double across = (h.hole > 0 ? h.hole : lerp(0.04, 0.18, h.severity)) * (m.kind == ModuleKind::Capsule ? 0.1 : 1);
            puncture(*nearestTank(m, y, 1e9), across, Vec3{std::cos(h.azimuth), 0, std::sin(h.azimuth)} * m.radius + Vec3{0, y, 0});
            say(who + format(" tank leaking through a %.0f cm hole", across * 100));
            break;
        }
        case HazardType::Fire:
            m.brokenLines += 2;
            ignite(*body, m, 0.15 + 0.4 * h.severity, who + " on fire");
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
            if (!m.vanes.empty()) {
                Vane& f = m.vanes[size_t(rng_.index(int(m.vanes.size())))];
                if (rng_.chance(0.5)) { f.jammed = true; say(who + ": a steering fin is stuck"); }
                else { f.health = std::max(0.0, f.health - 0.3 - 0.7 * h.severity); say(who + format(": %.0f%% of a steering fin left", f.health * 100)); }
            } else if (m.flaps.empty()) {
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
            m.jets[size_t(rng_.index(12))].stuck = true;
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
    const bool docked = b.status == BodyStatus::Docked, empty = station_.crewInside;
    b.status = BodyStatus::Destroyed;
    const Vec3 pos = b.pos;
    const int id = b.id;
    const int cap = b.find(ModuleKind::Capsule);
    if (scenario_.station) {
        const double away = std::max(1.0, length(pos - station_.pos));
        if (away < 1000) station_.hull = std::max(0.0, station_.hull - (docked ? 0.7 : std::min(0.7, 1500 / (away * away))));
        if (docked) station_.link = Link::Free;
    }
    if (docked && !empty) outcome_.crewHealth = 0;      // nothing throws the capsule clear of a station
    else if (cap > 0 && !empty) {
        // The capsule is the strongest part. Challenger's cabin and the 2015 cargo
        // capsule both came out of the breakup whole.
        if (rng_.chance(guesses_[Guess::ThrownClear])) {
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
    } else if (cap == 0 && !empty) {
        outcome_.crewHealth = 0;
    }
    blast(pos, prop, id);
}

void Sim::breakUp(Body& b) {
    // The spent booster coming down is part of the plan, not a loss
    const bool spent = scenario_.strike && !scenario_.landing && b.modules.size() == 1 && b.modules.front().kind == ModuleKind::Booster;
    emit(EventType::Breakup, b, spent ? std::string("The empty booster breaks up as it falls back") : std::string(name(b.modules.front().kind)) + " broke apart", 5e5);
    explode(b, spent ? "" : "Vehicle lost");
}

}  // namespace salvus
