#include "salvus/sim.hpp"

#include <cstdio>

namespace salvus {
namespace {

constexpr double kStructuralLimitStack = 11000;   // Pa of sideways air pressure, booster attached
constexpr double kStructuralLimitShip = 60000;
constexpr double kStructuralLimitCapsule = 200000;
constexpr double kSkinLimit = 1150;               // K

std::string format(const char* f, double a, double b = 0) {
    char s[160];
    std::snprintf(s, sizeof s, f, a, b);
    return s;
}

double approach(double v, double target, double maxStep) {
    return v + clamp(target - v, -maxStep, maxStep);
}

}  // namespace

double Outcome::score() const {
    double s = 60.0 * crewHealth;
    if (ship == ShipFate::Recovered) s += 40;
    if (ship == ShipFate::Damaged) s += 25;
    return s;
}

// ---- Setup ---------------------------------------------------------------------

void Sim::reset(const Scenario& scenario, uint64_t seed) {
    scenario_ = scenario;
    rng_ = Rng(seed);
    time_ = 0;
    nextId_ = 1;
    stagingJammed_ = stagingTried_ = false;
    bodies_.clear(); incoming_.clear(); events_.clear();
    pending_ = scenario.hazards;
    outcome_ = {};
    command[0] = command[1] = {};

    Body b;
    b.id = nextId_++;
    if (scenario.start == StartPoint::Pad) {
        b.modules = {makeBooster(), makeShip(), makeCapsule()};
        b.status = BodyStatus::Clamped;
        b.updateMassProperties();
        b.groundPos = {0, b.cg + 6.0, 0};  // sits on the launch mount
        b.groundRot = lookAlong({0, 1, 0}, {-1, 0, 0});
        b.pos = planet::toInertial(b.groundPos, 0);
        b.vel = planet::airVelocity(b.pos);
        b.rot = b.groundRot;
    } else {
        b.modules = {makeShip(), makeCapsule()};
        b.modules[0].prop = 14000;
        b.updateMassProperties();
        // A circular orbit whose ground track passes over the base a while from now.
        const double arrival = rng_.range(4300, 5000);
        const double r = planet::kRadius + 220000;
        const double rate = std::sqrt(planet::kMu / (r * r * r));
        const Quat later = planet::groundRotation(arrival);
        const Vec3 over = later.rotate({0, 1, 0}), east = later.rotate({1, 0, 0});
        const Vec3 up = axisAngle(cross(over, east), -rate * arrival).rotate(over);
        const Vec3 ahead = cross(cross(over, east), up);
        b.pos = up * r;
        b.vel = ahead * (rate * r);
        b.rot = lookAlong(ahead, -up);
    }
    b.prevPos = b.pos;
    b.prevRot = b.rot;
    bodies_.push_back(b);
}

const Body* Sim::stack() const {
    for (const Body& b : bodies_) if (b.has(ModuleKind::Ship) && b.status != BodyStatus::Destroyed) return &b;
    return nullptr;
}
const Body* Sim::capsule() const {
    for (const Body& b : bodies_)
        if (b.has(ModuleKind::Capsule) && b.modules.size() == 1 && b.status != BodyStatus::Destroyed) return &b;
    return nullptr;
}
const Body* Sim::crewBody() const {
    for (const Body& b : bodies_) if (b.has(ModuleKind::Capsule) && b.status != BodyStatus::Destroyed) return &b;
    return nullptr;
}
Body* Sim::findById(int id) {
    for (Body& b : bodies_) if (b.id == id) return &b;
    return nullptr;
}

void Sim::emit(EventType type, const Body& b, const std::string& text, double size) {
    Event e;
    e.time = time_;
    e.type = type;
    e.pos = planet::toGround(b.pos, time_);
    e.vel = planet::groundRotation(time_).unrotate(b.vel - planet::airVelocity(b.pos));
    e.size = size;
    e.text = text;
    events_.push_back(e);
}

// ---- Main loop -------------------------------------------------------------------

void Sim::step() {
    handleSwitches();

    for (size_t i = 0; i < pending_.size();) {
        if (time_ >= pending_[i].time) {
            const Hazard h = pending_[i];
            pending_.erase(pending_.begin() + long(i));
            inject(h);
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < incoming_.size();) {
        if (time_ >= incoming_[i].impactTime) {
            const Incoming in = incoming_[i];
            incoming_.erase(incoming_.begin() + long(i));
            Body* b = findById(in.bodyId);
            if (b && b->status != BodyStatus::Destroyed && in.module < int(b->modules.size())) {
                const double energy = std::pow(10.0, 5.2 + 2.4 * in.hazard.severity);
                hit(*b, in.module, in.point, energy, in.closing);
            }
        } else {
            ++i;
        }
    }

    // Bodies can be added while stepping (a capsule thrown clear), so index, don't iterate.
    for (size_t i = 0; i < bodies_.size(); ++i) {
        const bool isCapsule = bodies_[i].modules.size() == 1 && bodies_[i].has(ModuleKind::Capsule);
        const Command* cmd = bodies_[i].has(ModuleKind::Ship) ? &command[kStack]
                           : isCapsule ? &command[kCapsule] : nullptr;
        bodies_[i].prevPos = bodies_[i].pos;
        bodies_[i].prevRot = bodies_[i].rot;
        if (bodies_[i].status == BodyStatus::Destroyed) continue;
        if (bodies_[i].atRest()) {
            bodies_[i].pos = planet::toInertial(bodies_[i].groundPos, time_ + kStep);
            bodies_[i].vel = planet::airVelocity(bodies_[i].pos);
            bodies_[i].rot = planet::groundRotation(time_ + kStep) * bodies_[i].groundRot;
            continue;
        }
        stepBody(bodies_[i], cmd);
        if (bodies_[i].has(ModuleKind::Capsule)) updateCrew(bodies_[i]);
        updateHeat(bodies_[i]);
        updateDamage(bodies_[i]);
        if (bodies_[i].status == BodyStatus::Flying) checkGround(bodies_[i]);
    }
    time_ += kStep;
    updateOutcome();
}

void Sim::stepBody(Body& b, const Command* cmd) {
    b.updateMassProperties();
    Vec3 force, torque;  // body frame, constant over the step
    runEngines(b, cmd, force, torque);

    if (b.status == BodyStatus::Clamped) {
        // The clamps let go once the engines are pulling more than the weight.
        if (force.y < b.mass * planet::kG0 * 1.08) {
            b.pos = planet::toInertial(b.groundPos, time_ + kStep);
            b.vel = planet::airVelocity(b.pos);
            b.rot = planet::groundRotation(time_ + kStep) * b.groundRot;
            return;
        }
        b.status = BodyStatus::Flying;
        emit(EventType::Liftoff, b, "Liftoff");
    }

    // Leaks push the vehicle sideways: 60 m/s is a pressurised tank venting.
    double base = 0;
    for (Module& m : b.modules) {
        if (m.leak > 0 && m.prop > 0) {
            const Vec3 f = m.leakDir * (-60.0 * m.leak);
            const Vec3 arm = m.leakPoint + Vec3{0, base - b.cg, 0};
            force += f;
            torque += cross(arm, f);
        }
        torque += m.stuckRcs * m.rcs;
        base += m.length;
    }

    // Parachutes open over a few seconds and tear if opened too fast.
    double chuteArea = 0;
    for (Module& m : b.modules) for (Parachute& c : m.chutes) {
        if (!c.deployed || !c.working) continue;
        c.inflation = std::min(1.0, c.inflation + kStep / (c.main ? 5.0 : 1.5));
        if (b.dynamicPressure > c.maxPressure && c.inflation > 0.15) {
            c.working = false;
            emit(EventType::ChuteTorn, b, c.main ? "Main parachute torn off" : "Drogue parachute torn off");
            continue;
        }
        chuteArea += c.dragArea * (0.03 + 0.97 * c.inflation * c.inflation);
    }
    const double chuteArm = b.totalLength() - b.cg;

    struct Rate { Vec3 v, a, alpha; Quat dq; };
    auto derivative = [&](const Vec3& pos, const Vec3& vel, const Quat& rot, const Vec3& spin) {
        Load air = airLoads(b, pos, vel, rot, spin);
        if (chuteArea > 0) {
            const Vec3 wind = vel - planet::airVelocity(pos);
            const double rho = planet::atmosphere(planet::altitude(pos)).density;
            const Vec3 pull = wind * (-0.5 * rho * chuteArea * length(wind));
            air.force += pull;
            // Lines go slack rather than jerk, so the turning moment is softened.
            air.torque += cross(Vec3{0, chuteArm, 0}, rot.unrotate(pull)) * 0.35 - spin * (b.inertiaSide * 0.8);
        }
        const Vec3 total = torque + air.torque;
        const Vec3 I{b.inertiaSide, b.inertiaRoll, b.inertiaSide};
        const Vec3 gyro = cross(spin, Vec3{I.x * spin.x, I.y * spin.y, I.z * spin.z});
        const Quat half = rot * Quat{0, spin.x * 0.5, spin.y * 0.5, spin.z * 0.5};
        return Rate{vel, (rot.rotate(force) + air.force) / b.mass + planet::gravity(pos),
                    {(total.x - gyro.x) / I.x, (total.y - gyro.y) / I.y, (total.z - gyro.z) / I.z}, half};
    };
    auto advance = [](const Quat& q, const Quat& d, double h) {
        return normalize(Quat{q.w + d.w * h, q.x + d.x * h, q.y + d.y * h, q.z + d.z * h});
    };

    // Classic fourth-order Runge-Kutta.
    const double h = kStep;
    const Vec3 p0 = b.pos, v0 = b.vel, w0 = b.spin;
    const Quat q0 = b.rot;
    const Rate k1 = derivative(p0, v0, q0, w0);
    const Rate k2 = derivative(p0 + k1.v * (h / 2), v0 + k1.a * (h / 2), advance(q0, k1.dq, h / 2), w0 + k1.alpha * (h / 2));
    const Rate k3 = derivative(p0 + k2.v * (h / 2), v0 + k2.a * (h / 2), advance(q0, k2.dq, h / 2), w0 + k2.alpha * (h / 2));
    const Rate k4 = derivative(p0 + k3.v * h, v0 + k3.a * h, advance(q0, k3.dq, h), w0 + k3.alpha * h);
    b.pos = p0 + (k1.v + 2 * k2.v + 2 * k3.v + k4.v) * (h / 6);
    b.vel = v0 + (k1.a + 2 * k2.a + 2 * k3.a + k4.a) * (h / 6);
    b.spin = w0 + (k1.alpha + 2 * k2.alpha + 2 * k3.alpha + k4.alpha) * (h / 6);
    const Quat dq{(k1.dq.w + 2 * k2.dq.w + 2 * k3.dq.w + k4.dq.w) / 6, (k1.dq.x + 2 * k2.dq.x + 2 * k3.dq.x + k4.dq.x) / 6,
                  (k1.dq.y + 2 * k2.dq.y + 2 * k3.dq.y + k4.dq.y) / 6, (k1.dq.z + 2 * k2.dq.z + 2 * k3.dq.z + k4.dq.z) / 6};
    b.rot = advance(q0, dq, h);

    // Instruments
    const Vec3 wind = b.vel - planet::airVelocity(b.pos);
    const planet::Air air = planet::atmosphere(planet::altitude(b.pos));
    const double speed = length(wind);
    b.dynamicPressure = 0.5 * air.density * speed * speed;
    b.mach = speed / air.soundSpeed;
    b.angleOfAttack = speed > 1 ? angleBetween(b.rot.rotate({0, 1, 0}), wind) : 0;
    b.gLoad = length(k1.a - planet::gravity(p0)) / planet::kG0;
    b.disturbance = airLoads(b, b.pos, b.vel, b.rot, b.spin).torque;
}

// ---- Engines and attitude control ---------------------------------------------------

Vec3 Sim::controlTorque(const Body& b, const Command& cmd) const {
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

void Sim::runEngines(Body& b, const Command* cmd, Vec3& force, Vec3& torque) {
    const double pressure = planet::atmosphere(planet::altitude(b.pos)).pressure;
    const int bottom = 0;
    Module& m = b.modules[bottom];

    // The flight computer lives in the ship while it is attached, else in the capsule.
    double avionics = 1;
    for (const Module& c : b.modules) if (c.kind != ModuleKind::Booster) { avionics = c.avionics; break; }

    Vec3 want;
    if (cmd && b.status == BodyStatus::Flying) {
        want = controlTorque(b, *cmd);
        want -= b.disturbance * avionics;  // healthy gyros cancel wind loads
        if (avionics < 0.95) {
            const double noise = (1 - avionics) * 0.5;
            want.x += b.inertiaSide * noise * rng_.range(-1, 1);
            want.z += b.inertiaSide * noise * rng_.range(-1, 1);
        }
    }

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
    for (Engine& e : m.engines) e.throttleCmd = 0;
    for (size_t i = 0; i < count; ++i) {
        Engine& e = m.engines[usable[i]];
        e.throttleCmd = clamp(demand / std::max(available, 1.0), e.minThrottle, 1.0);
    }

    // Spool, burn propellant, add up thrust with the bells straight.
    double burned = 0, total = 0, steerable = 0, ring = 0, free = 0;
    Vec3 offTorque, jammedPush;
    for (Engine& e : m.engines) {
        const bool wasOn = e.throttle > 0.05;
        if (!e.usable() || m.prop <= 0) e.throttleCmd = 0;
        e.throttle = approach(e.throttle, e.throttleCmd, kStep * (e.group == EngineGroup::Abort ? 8.0 : 2.2));
        if (m.prop <= 0 || !e.usable()) e.throttle = std::max(0.0, e.throttle - kStep * 10);
        if (!wasOn && e.throttle > 0.05 && total == 0 && steerable == 0) emit(EventType::Ignition, b, "", e.thrustVac);
        burned += e.massFlow() * kStep;
        const double T = e.throttle * e.maxThrust(pressure);
        total += T;
        const Vec3 arm = e.pos + Vec3{0, -b.cg, 0};
        offTorque += cross(arm, Vec3{0, T, 0});
        if (e.gimbalJammed) {
            const Vec3 push{T * std::sin(e.gimbalX), 0, T * std::sin(e.gimbalZ)};
            offTorque += cross(arm, push);
            jammedPush += push;
        } else { free += T; steerable += T * (b.cg - e.pos.y); ring += T * (e.pos.x * e.pos.x + e.pos.z * e.pos.z); }
    }
    m.prop = std::max(0.0, m.prop - burned);

    // Holding steady against lopsided thrust takes a constant bell angle. Work out where the
    // total push then points, so that the pilot can aim the push rather than the nose.
    b.thrustAxis = {0, 1, 0};
    if (total > 1000) {
        const double sx = steerable > 1 ? clamp(-offTorque.z / steerable, -0.24, 0.24) : 0;
        const double sz = steerable > 1 ? clamp(offTorque.x / steerable, -0.24, 0.24) : 0;
        b.thrustAxis = normalize(Vec3{sx * free + jammedPush.x, total, sz * free + jammedPush.z});
    }

    // Swing the bells to make the torque we want. For a force (Fx, Fz) at -d below the cg
    // the torque is (-d Fz, 0, d Fx).
    const Vec3 need = want - offTorque;
    const double fx = steerable > 1 ? need.z / steerable : 0;   // sine of the angle needed
    const double fz = steerable > 1 ? -need.x / steerable : 0;
    const double roll = ring > 1 ? clamp(need.y / ring, -0.03, 0.03) : 0;
    Vec3 got;
    for (Engine& e : m.engines) {
        const double T = e.throttle * e.maxThrust(pressure);
        if (!e.gimbalJammed) {
            const double lim = e.maxGimbal;
            const double slew = 0.7 * kStep;  // 40 degrees per second
            e.gimbalX = approach(e.gimbalX, clamp(fx + roll * e.pos.z, -lim, lim), slew);
            e.gimbalZ = approach(e.gimbalZ, clamp(fz - roll * e.pos.x, -lim, lim), slew);
        }
        if (T <= 0) continue;
        const Vec3 f{T * std::sin(e.gimbalX), T * std::cos(e.gimbalX) * std::cos(e.gimbalZ), T * std::sin(e.gimbalZ)};
        force += f;
        got += cross(e.pos + Vec3{0, -b.cg, 0}, f);
    }
    torque += got;

    // Whatever is left goes to the flaps, then the cold-gas thrusters.
    if (!cmd || b.status != BodyStatus::Flying) return;
    Vec3 left = want - got;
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

// ---- Air ----------------------------------------------------------------------------

Sim::Load Sim::airLoads(const Body& b, const Vec3& pos, const Vec3& vel, const Quat& rot, const Vec3& spin) const {
    Load out;
    const double alt = planet::altitude(pos);
    if (alt > 160000) return out;  // too thin to matter over one flight
    const planet::Air air = planet::atmosphere(alt);
    const Vec3 v = rot.unrotate(vel - planet::airVelocity(pos));
    const double speed = length(v);
    if (speed < 0.01) return out;
    const double rho = air.density, mach = speed / air.soundSpeed;
    Vec3 F, T;

    // Drag along the axis. Wave drag peaks just past Mach 1.
    const Module& top = b.modules.back();
    const Module& wide = b.modules.front();
    const double area = kPi * wide.radius * wide.radius;
    double cd = 0.25 + 0.35 * std::exp(-(mach - 1.15) * (mach - 1.15) / 0.12) + (mach > 1.15 ? 0.12 : 0);
    if (v.y < 0) cd = b.modules.size() == 1 && top.kind == ModuleKind::Capsule ? 1.35 : 1.05;
    F.y -= 0.5 * rho * cd * area * std::abs(v.y) * v.y;

    // Sideways flow, sliced so that spinning vehicles are damped naturally.
    double base = 0;
    for (const Module& m : b.modules) {
        const double cross2d = m.kind == ModuleKind::Capsule ? 0.8 : 1.15;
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
            const Vec3 f = side * (-0.5 * rho * m.finArea * m.fins * (2.6 * std::abs(local.y) + 1.1 * length(side)));
            F += f;
            T += cross(arm, f);
            T.y -= 0.5 * rho * speed * m.finArea * m.fins * 9 * spin.y;
        }
        base += m.length;
    }
    // Lift on the nose. This is what makes rockets want to swap ends.
    if (v.y > 0) {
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
    const Vec3 wind = b.vel - planet::airVelocity(b.pos);
    const double speed = length(wind);
    const double rho = planet::atmosphere(planet::altitude(b.pos)).density;
    // Sutton-Graves stagnation heating for a blunt body in air.
    b.heatFlux = 1.7415e-4 * std::sqrt(rho / 3.0) * speed * speed * speed;
    const Vec3 dir = b.rot.unrotate(normalize(wind));
    const int ship = b.find(ModuleKind::Ship);
    for (Module& m : b.modules) {
        double align = -1, health = 0;
        if (ship >= 0 && m.kind != ModuleKind::Booster) { align = dir.z; health = b.modules[ship].shield; }
        else if (m.kind == ModuleKind::Capsule) { align = -dir.y; health = m.shield; }
        const double covered = smoothstep(0.15, 0.6, align) * std::min(1.0, health * 1.15);
        const double in = b.heatFlux * lerp(0.55, 0.02, covered);
        const double T = m.skinTemp;
        const double sink = 5.67e-8 * 0.85 * (T * T * T * T - 288.0 * 288 * 288 * 288) +
                            (T - 288) * 40 * std::min(rho, 1.2);
        m.skinTemp = clamp(T + (in - sink) / 18000 * kStep, 100, 4000);
        if (m.skinTemp > kSkinLimit) m.hull -= (m.skinTemp - kSkinLimit) / kSkinLimit * 0.2 * kStep;
    }
}

// ---- Damage ---------------------------------------------------------------------------

void Sim::updateDamage(Body& b) {
    if (b.status != BodyStatus::Flying) return;
    const double airDensity = planet::atmosphere(planet::altitude(b.pos)).density;
    const Command& cmd = command[b.has(ModuleKind::Ship) ? kStack : kCapsule];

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
        if (cmd.isolateRcs && length(m.stuckRcs) > 0) { m.stuckRcs = {}; m.rcs *= 0.5; }
        if (cmd.dumpPropellant && m.kind == ModuleKind::Ship) m.prop = std::max(0.0, m.prop - 1400 * kStep);
        if (m.kind == ModuleKind::Ship && cmd.legs && !m.legsDeployed) m.legsDeployed = true;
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

void Sim::updateCrew(const Body& b) {
    if (outcome_.crewHealth <= 0) return;
    const Module& c = b.modules[b.find(ModuleKind::Capsule)];
    double harm = 0;
    if (b.gLoad > 12) harm += (b.gLoad - 12) * 0.01;  // lying on their backs, 12 g is survivable
    if (c.cabinPressure < 0.35) harm += 1.0 / 3600;  // suits buy some time
    if (c.skinTemp > 1000) harm += (c.skinTemp - 1000) / 1000 * 0.2;
    outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - harm * kStep);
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
    if (m.hasShield) {
        const double facing = m.kind == ModuleKind::Capsule ? 1 - local.y / m.length : normalize(Vec3{local.x, 0, local.z}).z;
        if (facing > 0.1) {
            m.shield = std::max(0.0, m.shield - facing * std::min(0.9, 0.16 * reach * reach * rng_.range(0.6, 1.4)));
            if (m.shield < 0.95) say(format("Heat shield down to %.0f%%", m.shield * 100));
        }
    }
    if (m.hasLegs && local.y < 4) m.legs = std::max(0.0, m.legs - harm(local.y));
    if (rng_.chance(0.15 * reach)) { m.rcs *= 0.4; say("Attitude thrusters damaged"); }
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
            m.fins = std::max(0.0, m.fins - 0.3 - 0.7 * h.severity);
            say(who + format(" control surfaces down to %.0f%%", m.fins * 100));
            break;
        case HazardType::StuckThruster:
            m.stuckRcs = Vec3{rng_.range(-1, 1), rng_.range(-0.3, 0.3), rng_.range(-1, 1)} * (m.rcsTorque * (0.5 + h.severity));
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

// ---- Separation -------------------------------------------------------------------------

int Sim::split(int index, int firstModule, double pushSpeed) {
    Body& low = bodies_[size_t(index)];
    Body top;
    top.id = nextId_++;
    top.modules.assign(low.modules.begin() + firstModule, low.modules.end());
    const double topBase = low.baseOf(firstModule), oldCg = low.cg;
    const Vec3 oldPos = low.pos, oldVel = low.vel;
    low.modules.erase(low.modules.begin() + firstModule, low.modules.end());
    low.updateMassProperties();
    top.updateMassProperties();
    const Vec3 axis = low.rot.rotate({0, 1, 0});
    const Vec3 worldSpin = low.rot.rotate(low.spin);
    const Vec3 dLow = axis * (low.cg - oldCg), dTop = axis * (topBase + top.cg - oldCg);
    const double total = low.mass + top.mass;
    low.pos = oldPos + dLow;
    top.pos = oldPos + dTop;
    low.vel = oldVel + cross(worldSpin, dLow) - axis * (pushSpeed * top.mass / total);
    top.vel = oldVel + cross(worldSpin, dTop) + axis * (pushSpeed * low.mass / total);
    top.rot = low.rot;
    top.spin = low.spin;
    top.status = BodyStatus::Flying;
    low.prevPos = low.pos; top.prevPos = top.pos;
    low.prevRot = top.prevRot = top.rot;
    top.gLoad = low.gLoad; top.dynamicPressure = low.dynamicPressure;
    bodies_.push_back(top);
    return int(bodies_.size()) - 1;
}

void Sim::handleSwitches() {
    Command& s = command[kStack];
    if (s.separateCapsule) {
        for (size_t i = 0; i < bodies_.size(); ++i) {
            const int cap = bodies_[i].find(ModuleKind::Capsule);
            if (cap <= 0 || !bodies_[i].active()) continue;
            const int top = split(int(i), cap, 3.0);
            emit(EventType::CapsuleSeparation, bodies_[size_t(top)], "Capsule away");
            break;
        }
    }
    if (s.separateStage) {
        for (size_t i = 0; i < bodies_.size(); ++i) {
            if (!bodies_[i].has(ModuleKind::Booster) || !bodies_[i].has(ModuleKind::Ship) || bodies_[i].status != BodyStatus::Flying) continue;
            if (stagingJammed_) {
                if (!stagingTried_) emit(EventType::StagingFailed, bodies_[i], "Stage separation failed");
                stagingTried_ = true;
                break;
            }
            const int top = split(int(i), 1, 4.0);
            emit(EventType::Staging, bodies_[size_t(top)], "Stage separation");
            break;
        }
    }
    s.separateCapsule = s.separateStage = false;
    for (Body& b : bodies_) {
        if (b.modules.size() != 1 || !b.has(ModuleKind::Capsule) || b.status != BodyStatus::Flying) continue;
        const Command& c = command[kCapsule];
        bool openedMain = false, openedDrogue = false;
        for (Parachute& p : b.modules[0].chutes) {
            if (p.deployed || !p.working || !(p.main ? c.mains : c.drogues)) continue;
            p.deployed = true;
            (p.main ? openedMain : openedDrogue) = true;
        }
        if (openedMain) emit(EventType::ChuteOpen, b, "Main parachutes out");
        if (openedDrogue) emit(EventType::ChuteOpen, b, "Drogue parachutes out");
    }
}

// ---- Coming home ---------------------------------------------------------------------------

void Sim::checkGround(Body& b) {
    if (planet::altitude(b.pos) > 200) return;
    const Vec3 g = planet::toGround(b.pos, time_ + kStep);
    const Quat rot = planet::groundRotation(time_ + kStep).conj() * b.rot;
    const Vec3 up = normalize(g + Vec3{0, planet::kRadius, 0});
    // Lowest corner of the stack
    double lowest = 1e9, base = 0;
    for (const Module& m : b.modules) {
        const double legs = m.kind == ModuleKind::Ship && m.legsDeployed && base == 0 ? 2.5 : 0;
        const Vec3 axis = rot.rotate({0, 1, 0});
        const double tilt = std::sqrt(std::max(0.0, 1 - dot(axis, up) * dot(axis, up)));
        for (double y : {base - legs, base + m.length}) {
            const Vec3 c = g + axis * (y - b.cg);
            lowest = std::min(lowest, length(c + Vec3{0, planet::kRadius, 0}) - planet::kRadius - tilt * m.radius);
        }
        base += m.length;
    }
    if (lowest > 0) return;

    const Vec3 v = planet::groundRotation(time_ + kStep).unrotate(b.vel - planet::airVelocity(b.pos));
    const double down = -dot(v, up), slide = length(reject(v, up)), speed = length(v);
    const double tilt = angleBetween(rot.rotate({0, 1, 0}), up);
    const bool water = planet::isWater(g);
    const int cap = b.find(ModuleKind::Capsule), ship = b.find(ModuleKind::Ship);

    auto hurtCrew = [&](double safe, double fatal) {
        if (cap < 0) return;
        const double x = clamp((speed - safe) / (fatal - safe), 0, 1);
        outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - x * std::sqrt(x));
    };
    auto rest = [&](BodyStatus s) {
        b.status = s;
        b.groundPos = g - up * lowest;
        b.groundRot = rot;
        b.spin = {};
        b.pos = planet::toInertial(b.groundPos, time_ + kStep);
        b.vel = planet::airVelocity(b.pos);
        for (Module& m : b.modules) for (Engine& e : m.engines) e.throttle = 0;
        b.dynamicPressure = b.heatFlux = b.angleOfAttack = b.mach = 0;
        b.gLoad = 1;
    };

    if (b.modules.size() == 1 && cap == 0) {
        hurtCrew(water ? 10.5 : 9.5, water ? 32 : 24);
        if (speed > (water ? 40 : 30)) { explode(b, "Capsule hit the surface"); return; }
        rest(water ? BodyStatus::Floating : BodyStatus::Landed);
        // It bobs upright in water and settles on its shield on land.
        b.groundRot = lookAlong(up, rot.rotate({0, 0, 1}));
        b.groundPos = up * (planet::kRadius + b.cg - (water ? 0.9 : 0)) - Vec3{0, planet::kRadius, 0};
        emit(water ? EventType::Splashdown : EventType::Touchdown, b, format(water ? "Capsule splashdown at %.1f m/s" : "Capsule touchdown at %.1f m/s", speed));
        return;
    }
    if (ship == 0) {
        Module& m = b.modules[0];
        const bool upright = tilt < 14 * kDeg;
        if (water) {
            if (down < 9 && slide < 8 && tilt < 30 * kDeg) {
                hurtCrew(9, 24);
                rest(BodyStatus::Floating);
                emit(EventType::Splashdown, b, format("Ship ditched at %.1f m/s", speed));
                return;
            }
        } else if (m.legsDeployed && upright && down < 10 && slide < 5) {
            const double firm = std::max(down / 5.0, slide / 3.0) + (1 - m.legs) * 0.6;
            if (firm > 1.0) m.hull = std::max(0.05, m.hull - 0.35 * firm);
            if (firm < 2.0 && !(m.legs < 0.35 && rng_.chance(0.7))) {
                hurtCrew(10, 24);
                rest(BodyStatus::Landed);
                emit(EventType::Touchdown, b, format("Ship touchdown at %.1f m/s", speed));
                return;
            }
            // Legs gave way: it topples. Slow enough that the cabin may hold.
            if (cap >= 0) outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - 0.35);
        }
        emit(EventType::Crash, b, format("Ship crashed at %.0f m/s", speed), 1e6);
        explode(b, "Ship destroyed");
        return;
    }
    emit(EventType::Crash, b, std::string(name(b.modules[0].kind)) + format(" hit the surface at %.0f m/s", speed), 1e6);
    explode(b, std::string(name(b.modules[0].kind)) + " destroyed");
}

void Sim::updateOutcome() {
    if (outcome_.finished) return;
    const Body *s = stack(), *c = crewBody();
    if (!s) outcome_.ship = ShipFate::Lost;
    else if (s->status == BodyStatus::Floating) outcome_.ship = ShipFate::Lost;  // salt water ruins it
    else if (s->status == BodyStatus::Landed) {
        const Module& m = s->modules[size_t(s->find(ModuleKind::Ship))];
        bool clean = m.hull > 0.7 && m.legs > 0.6 && m.shield > 0.7;
        for (const Engine& e : m.engines) clean = clean && e.usable();
        outcome_.ship = clean ? ShipFate::Recovered : ShipFate::Damaged;
    }
    if (!c || outcome_.crewHealth <= 0) { outcome_.crew = CrewFate::Lost; outcome_.crewHealth = 0; }
    else if (c->atRest()) outcome_.crew = outcome_.crewHealth > 0.75 ? CrewFate::Safe : CrewFate::Injured;
    const bool crewDown = !c || c->atRest();
    // Crew home, ship still circling with no way down: call it.
    if (s && crewDown && outcome_.ship == ShipFate::Flying && planet::altitude(s->pos) > 120000 &&
        orbitOf(s->pos, s->vel).perigee > 110000 && (s->modules[0].prop <= 0 || time_ > 9000)) outcome_.ship = ShipFate::Lost;
    outcome_.finished = outcome_.ship != ShipFate::Flying && crewDown;
}

// ---- For the learning agent --------------------------------------------------------------------

void Sim::observe(float out[kObservationSize]) const {
    int n = 0;
    auto put = [&](double v) { if (n < kObservationSize) out[n++] = float(clamp(v, -10, 10)); };
    for (const Body* b : {stack(), capsule()}) {
        if (!b) { for (int i = 0; i < 24; ++i) put(0); continue; }
        const Vec3 up = normalize(b->pos);
        const Vec3 wind = b->vel - planet::airVelocity(b->pos);
        const Vec3 nose = b->rot.rotate({0, 1, 0});
        const Orbit o = orbitOf(b->pos, b->vel);
        const Module& m = b->modules[0];
        const Vec3 site = planet::toGround(b->pos, time_) - planet::kLandingSite;
        double engines = 0, fire = 0, hull = 1, leak = 0;
        for (const Engine& e : m.engines) engines += e.usable() ? 1.0 / double(m.engines.size()) : 0;
        for (const Module& x : b->modules) { fire = std::max(fire, x.fire); hull = std::min(hull, x.hull); leak += x.leak; }
        put(1);
        put(std::log10(1 + std::max(0.0, planet::altitude(b->pos))) / 5);
        put(dot(wind, up) / 1000); put(length(reject(wind, up)) / 8000);
        put(dot(nose, up)); put(dot(nose, normalize(wind)));
        put(b->spin.x); put(b->spin.y); put(b->spin.z);
        put(b->dynamicPressure / 35000); put(b->gLoad / 10); put(b->heatFlux / 5e5);
        put(site.x / 1e5); put(site.z / 1e5); put(std::tanh(o.perigee / 2e5));
        put(double(b->modules.size()) / 3);
        put(m.propCapacity > 0 ? m.prop / m.propCapacity : 0);
        put(engines); put(hull); put(fire); put(leak / 500); put(m.shield); put(m.rcs * m.fins);
        put(outcome_.crewHealth);
    }
}

// ---- Orbit helpers --------------------------------------------------------------------------------

Orbit orbitOf(const Vec3& r, const Vec3& v) {
    const double rl = length(r), energy = dot(v, v) / 2 - planet::kMu / rl;
    const Vec3 h = cross(r, v);
    const double e = std::sqrt(std::max(0.0, 1 + 2 * energy * dot(h, h) / (planet::kMu * planet::kMu)));
    const double p = dot(h, h) / planet::kMu;
    return {p / (1 + e) - planet::kRadius, e < 0.999 ? p / (1 - e) - planet::kRadius : 1e12};
}

Impact predictImpact(Vec3 r, Vec3 v, double t, double mass, double dragArea) {
    auto accel = [&](const Vec3& p, const Vec3& u) {
        Vec3 a = planet::gravity(p);
        const double alt = planet::altitude(p);
        if (alt < 150000) {
            const Vec3 wind = u - planet::airVelocity(p);
            a -= wind * (0.5 * planet::atmosphere(alt).density * dragArea / mass * length(wind));
        }
        return a;
    };
    const double t0 = t;
    for (int i = 0; i < 6000; ++i) {
        const double alt = planet::altitude(r);
        if (alt <= 0) return {planet::toGround(r, t), t - t0, true};
        const double h = alt > 130000 ? 8.0 : alt > 1500 ? 1.0 : 0.25;
        const Vec3 a = accel(r, v);
        const Vec3 vm = v + a * (h / 2), rm = r + v * (h / 2);
        r += vm * h;
        v += accel(rm, vm) * h;
        t += h;
    }
    return {};
}

}  // namespace salvus
