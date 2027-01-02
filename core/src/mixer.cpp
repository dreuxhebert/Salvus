#include "salvus/mixer.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {

// Torque divided by inertia: every axis then counts for what it does.
Vec3 perInertia(const Body& b, const Vec3& t) { return {t.x / b.inertiaSide, t.y / b.inertiaRoll, t.z / b.inertiaSide}; }

// The flaps, seen from the centre of mass, and what a small move of each would do.
struct FlapSet {
    const Module* ship = nullptr;
    double base = 0, rho = 0;
    Vec3 v;                       // through the air, body frame
    Vec3 gain[4];                 // rad/s^2 per unit of deflection
    bool steering = false;        // belly to the wind, so they can steer

    explicit FlapSet(const Body& b) {
        const int i = b.find(ModuleKind::Ship);
        if (i < 0) return;
        ship = &b.modules[size_t(i)];
        base = b.baseOf(i) - b.cg;
        rho = planet::atmosphere(planet::altitude(b.pos)).density;
        v = b.rot.unrotate(airspeed(b));
        steering = b.dynamicPressure > 1 && std::hypot(v.x, v.z) > 0.5 * std::abs(v.y);
        for (size_t k = 0; steering && k < ship->flaps.size(); ++k) {
            const Flap& f = ship->flaps[k];
            if (f.jammed || f.health <= 0) continue;
            Vec3 force, up, down;
            // Over a wide step: a plate square to the wind feels no difference from a small one.
            const double hi = std::min(1.0, f.deflection + 0.4), lo = std::max(-1.0, f.deflection - 0.4);
            addFlapLoad(f, hi, base, v, b.spin, rho, force, up);
            addFlapLoad(f, lo, base, v, b.spin, rho, force, down);
            gain[k] = perInertia(b, up - down) / (hi - lo);
        }
    }
};

// The steering fins of a booster that falls engines first.
struct VaneSet {
    const Module* m = nullptr;
    Vec3 gain[4];
    explicit VaneSet(const Body& b) {
        if (b.modules[0].vanes.empty() || b.dynamicPressure < 30) return;
        m = &b.modules[0];
        const double rho = planet::atmosphere(planet::altitude(b.pos)).density;
        const Vec3 v = b.rot.unrotate(airspeed(b));
        for (size_t k = 0; k < 4; ++k) {
            const Vane& f = m->vanes[k];
            if (f.jammed) continue;
            Vec3 force, up, down;
            addVaneLoad(f, std::min(1.0, f.deflection + 0.3), -b.cg, v, b.spin, rho, force, up);
            addVaneLoad(f, std::max(-1.0, f.deflection - 0.3), -b.cg, v, b.spin, rho, force, down);
            gain[k] = perInertia(b, up - down) / (std::min(1.0, f.deflection + 0.3) - std::max(-1.0, f.deflection - 0.3));
        }
    }
};

// Hardest the vehicle can be turned right now about each body axis, rad/s^2.
Vec3 authority(const Body& b, const FlapSet& flaps, const VaneSet& vanes, double pressure) {
    Vec3 t;
    const Module& m = b.modules[0];
    for (const Engine& e : m.engines) {
        const double T = e.throttle * e.maxThrust(pressure);
        if (e.maxGimbal > 0) {
            const double side = e.gimbalJammed ? 0 : 0.5 * T * std::sin(e.maxGimbal) * std::abs(b.cg - e.pos.y);
            t += {side, T * std::hypot(e.pos.x, e.pos.z) * 0.03, side};
        } else {
            t += {T * std::abs(e.pos.z) * 0.4, 0, T * std::abs(e.pos.x) * 0.4};
        }
    }
    double base = -b.cg;
    for (const Module& c : b.modules) {
        const bool idle = c.kind == ModuleKind::Capsule && b.modules.size() > 1;
        for (size_t i = 0; i < std::min<size_t>(12, c.jets.size()) && !idle; ++i) {
            const Jet& j = c.jets[i];
            if (j.health < 0.5 || c.podClosed[podOf(i)] || c.rcsProp <= 0) continue;
            const Vec3 one = cross(j.pos + Vec3{0, base, 0}, j.push * j.thrust);
            t += Vec3{std::abs(one.x), std::abs(one.y), std::abs(one.z)} * 0.5;
        }
        base += c.length;
    }
    Vec3 a = perInertia(b, t);
    for (const Vec3& g : vanes.gain) a += Vec3{std::abs(g.x), std::abs(g.y), std::abs(g.z)} * 0.4;
    for (const Vec3& g : flaps.gain) a += Vec3{std::abs(g.x), std::abs(g.y), std::abs(g.z)} * 0.4;
    return a;
}

// In free flight every push of the jets costs fuel and nothing slows a turn down. So let the ship
// drift inside a small window, and at its edge give the shortest push that sends it back.
Vec3 fineTorque(const Body& b, const Vec3& off, const Vec3& fastest, const Vec3& follow) {
    constexpr double kWindow = 0.3 * kDeg, kDrift = 0.06 * kDeg, kEase = 0.2;       // rad, rad/s, 1/s
    const Vec3 turn = b.spin - b.rot.unrotate(follow);
    auto axis = [&](double angle, double most, double spin) {
        const double beyond = std::max(0.0, std::abs(angle) - kWindow);
        const double rate = std::copysign(std::min(beyond * kEase, std::abs(most)), angle);
        if (beyond <= 0 && std::abs(spin) < kDrift) return 0.0;
        return (rate - spin) / Sim::kStep;
    };
    return {axis(off.x, fastest.x, turn.x) * b.inertiaSide, axis(off.y, fastest.y, turn.y) * b.inertiaRoll,
            axis(off.z, fastest.z, turn.z) * b.inertiaSide};
}

// The bells take time to swing back, and the turn keeps growing until they have. So judge the turn
// by what it will be then. `jerk` is how fast swinging them changes the push, rad/s^3.
Vec3 spinToCome(const Body& b, double pressure, double& jerk) {
    double x = 0, z = 0;
    jerk = 0;
    for (const Engine& e : b.modules[0].engines) {
        if (e.maxGimbal <= 0 || e.gimbalJammed) continue;
        const double arm = e.throttle * e.maxThrust(pressure) * (b.cg - e.pos.y) / b.inertiaSide;
        x -= arm * e.gimbalZ;
        z += arm * e.gimbalX;
        jerk += std::abs(arm) * e.swing;
    }
    if (jerk < 1e-6) return b.spin;
    return b.spin + Vec3{x * std::abs(x), 0, z * std::abs(z)} / (2 * jerk);
}

Vec3 controlTorque(const Body& b, const Command& cmd, const Vec3& limit, double pressure) {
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
    // Flaps move slowly. Correcting faster than they can follow only makes the ship swing.
    bool burning = false;
    for (const Engine& e : b.modules[0].engines) burning = burning || e.throttle > 0;
    double jerk = 0;
    const Vec3 spin = spinToCome(b, pressure, jerk);
    Vec3 rate;
    if (s > 1e-9) {
        // Never turn faster than the parts can stop again in the angle that is left.
        const Vec3 axis = v / s;
        const double brake = 1 / std::max({std::abs(axis.x) / std::max(limit.x, 1e-6), std::abs(axis.y) / std::max(limit.y, 1e-6),
                                           std::abs(axis.z) / std::max(limit.z, 1e-6)});
        rate = axis * std::min({angle * 0.9, cmd.maxRate, std::sqrt(brake * angle)});
        if (jerk > 1e-6) rate = rate * std::min(1.0, 0.7 * std::cbrt(jerk * angle * angle) / std::max(length(rate), 1e-9));
        if (cmd.fine && !burning) return fineTorque(b, axis * angle, axis * std::min(cmd.maxRate, std::sqrt(0.3 * brake * angle)), cmd.follow);
    }
    const double gain = burning ? 2.2 : 1.1;
    Vec3 t = (rate - spin) * gain;
    t = {t.x * b.inertiaSide, t.y * b.inertiaRoll, t.z * b.inertiaSide};
    return t;
}

// ---- Engines --------------------------------------------------------------------------

// Which engines to burn. Starting one takes seconds, so whatever burns keeps burning while
// it can meet the demand, and as many as possible share the work.
std::vector<bool> chooseEngines(const Module& m, const Command& cmd, double demand, double pressure) {
    const size_t n = m.engines.size();
    // Leave out the ones to avoid, as long as there are others
    unsigned shun = 0;
    for (size_t i = 0; i < n; ++i) if (m.engines[i].ready() && !(cmd.avoid >> i & 1)) shun = cmd.avoid;
    std::vector<bool> chosen(n, false);
    std::vector<size_t> usable;
    double most = 0, least = 0, all = 0;
    for (size_t i = 0; i < n; ++i) {
        const Engine& e = m.engines[i];
        const bool allowed = e.group == EngineGroup::Main ? cmd.useMain : e.group == EngineGroup::Landing ? cmd.useLanding : cmd.useAbort;
        if (!allowed || !e.ready() || (shun >> i & 1)) continue;
        usable.push_back(i);
        const double T = e.maxThrust(pressure);
        all += T;
        if (e.throttleCmd <= 0) continue;
        chosen[i] = true;
        most += T;
        least += T * e.minThrottle;
    }
    if (most > 0 && (demand <= most * 1.001 || most >= all) && demand >= least * 0.85) return chosen;

    unsigned best = 0;
    double bestCost = 1e30;
    for (unsigned set = 1; set < (1u << usable.size()); ++set) {
        double hi = 0, lo = 0, cost = 0;
        Vec3 offset;
        for (size_t k = 0; k < usable.size(); ++k) if (set >> k & 1) {
            const Engine& e = m.engines[usable[k]];
            const double T = e.maxThrust(pressure);
            hi += T;
            lo += T * e.minThrottle;
            offset += Vec3{e.pos.x, 0, e.pos.z} * T;
            cost -= e.throttleCmd > 0 ? 0.15 : 0.1;
        }
        cost += 20 * std::max(0.0, demand - hi) / all + 20 * std::max(0.0, lo - demand) / all + 3 * length(offset) / (hi * m.radius);
        if (cost < bestCost) { bestCost = cost; best = set; }
    }
    std::fill(chosen.begin(), chosen.end(), false);
    for (size_t k = 0; k < usable.size(); ++k) chosen[usable[k]] = best >> k & 1;
    return chosen;
}

// Fixed nozzles steer by pushing unevenly. Finds throttles t = a + b x + c z that give the
// wanted torque, and gives up total push rather than steering when an engine tops out.
void throttleSteer(const Module& m, const Vec3& want, double pressure, std::vector<double>& throttle) {
    double sum = 0, xx = 0, zz = 0, x0 = 0, z0 = 0, tx = 0, tz = 0;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        if (throttle[i] <= 0) continue;
        const Engine& e = m.engines[i];
        const double T = e.maxThrust(pressure);
        sum += T; x0 += T * e.pos.x; z0 += T * e.pos.z;
        xx += T * e.pos.x * e.pos.x; zz += T * e.pos.z * e.pos.z;
        tx -= throttle[i] * T * e.pos.z;
        tz += throttle[i] * T * e.pos.x;
    }
    if (sum <= 0 || xx <= 0 || zz <= 0) return;
    const double mx = x0 / sum, mz = z0 / sum;
    const double bx = (want.z - tz) / std::max(xx - sum * mx * mx, 1.0), bz = -(want.x - tx) / std::max(zz - sum * mz * mz, 1.0);
    double top = 0;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        if (throttle[i] <= 0) continue;
        throttle[i] += bx * (m.engines[i].pos.x - mx) + bz * (m.engines[i].pos.z - mz);
        top = std::max(top, throttle[i]);
    }
    for (size_t i = 0; i < m.engines.size(); ++i)
        if (throttle[i] != 0) throttle[i] = clamp(throttle[i] - std::max(0.0, top - 1), m.engines[i].minThrottle, 1.0);
}

// ---- Flaps ----------------------------------------------------------------------------

// Damped least squares, again without the ones that ran out of travel.
void solveMoves(const Vec3 (&gain)[4], const double (&now)[4], bool (&free)[4], Vec3& need, double (&move)[4]) {
    for (int pass = 0; pass < 3; ++pass) {
        const double damp = 4e-6;
        double A[3][3] = {{damp, 0, 0}, {0, damp, 0}, {0, 0, damp}};
        for (size_t i = 0; i < 4; ++i) if (free[i]) {
            const double g[3] = {gain[i].x, gain[i].y, gain[i].z};
            for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) A[r][c] += g[r] * g[c];
        }
        const Vec3 r0{A[0][0], A[0][1], A[0][2]}, r1{A[1][0], A[1][1], A[1][2]}, r2{A[2][0], A[2][1], A[2][2]};
        const double det = dot(r0, cross(r1, r2));
        const Vec3 y = (cross(r1, r2) * need.x + cross(r2, r0) * need.y + cross(r0, r1) * need.z) / det;
        bool stopped = false;
        for (size_t i = 0; i < 4; ++i) if (free[i]) {
            const double to = now[i] + move[i] + dot(gain[i], y), held = clamp(to, -1, 1);
            need -= gain[i] * (held - now[i] - move[i]);
            move[i] = held - now[i];
            if (held != to) { free[i] = false; stopped = true; }
        }
        if (!stopped) break;
    }
}

// Moves the flaps to add `need` (rad/s^2) and returns what they cannot do.
Vec3 steerFlaps(const FlapSet& set, Vec3 need, Controls& out) {
    if (!set.ship) return need;
    if (!set.steering) {
        // Flying along its length the ship wants its feathers at the back, like an arrow.
        const bool alone = set.base < 0 && set.ship->flaps.size() == 4;
        const double tail = alone && set.v.y > 0 ? 1 : -1, nose = alone && set.v.y < 0 ? 1 : -1;
        out.flaps = {tail, tail, nose, nose};
        return need;
    }
    double move[4] = {}, now[4] = {};
    bool free[4] = {};
    for (size_t i = 0; i < 4; ++i) {
        now[i] = set.ship->flaps[i].deflection;
        free[i] = length(set.gain[i]) > 0;
        if (free[i]) move[i] = -0.1 * now[i];                 // drift to the middle when it costs nothing
        need -= set.gain[i] * move[i];
    }
    solveMoves(set.gain, now, free, need, move);
    // They all turn at the same speed. Shorten the moves together, or the ones that arrive
    // first would throw the ship about while the others are still on their way.
    double longest = 0;
    for (double d : move) longest = std::max(longest, std::abs(d));
    const double share = std::min(1.0, Flap::kRate / Flap::kTravel * Sim::kStep / std::max(longest, 1e-9));
    for (size_t i = 0; i < 4; ++i) out.flaps[i] = now[i] + move[i] * share;
    return need;
}

Vec3 steerVanes(const VaneSet& set, Vec3 need, Controls& out) {
    if (!set.m) { out.vanes = {}; return need; }
    double move[4] = {}, now[4] = {};
    bool free[4] = {};
    for (size_t i = 0; i < 4; ++i) { now[i] = set.m->vanes[i].deflection; free[i] = length(set.gain[i]) > 0; }
    solveMoves(set.gain, now, free, need, move);
    for (size_t i = 0; i < 4; ++i) out.vanes[i] = now[i] + move[i];
    return need;
}

// ---- Jets -------------------------------------------------------------------------------

// On or off is all a jet knows. Take the single jet or pair that helps most, until none does.
// `need` is rad/s^2 about each axis and `shove` m/s^2 along it. Without a shove the jets that only
// push along the hull stay quiet: they turn the ship so badly that they would burn fuel for nothing.
// Where the turning ones push the ship does not matter then.
void steerJets(const Body& b, const Module& m, double base, Vec3 need, Vec3 shove, bool still, bool* fire) {
    constexpr double kArm = 8;                 // m: this much shove counts as much as one rad/s^2
    std::array<Vec3, 20> kick, slide{};
    std::vector<size_t> ready;
    const double y0 = base - b.cg;
    const bool asked = length(shove) > 0, shoving = still || asked;
    shove = shove / kArm;
    for (size_t i = 0; i < m.jets.size() && (asked || i < 12); ++i) {
        const Jet& j = m.jets[i];
        kick[i] = perInertia(b, cross(j.pos + Vec3{0, y0, 0}, j.push * j.thrust));
        if (shoving) slide[i] = j.push * (j.thrust / b.mass / kArm);
        if (j.health >= 0.5 && !m.podClosed[podOf(i)] && !j.stuck && m.rcsProp > 0) ready.push_back(i);
    }
    while (!ready.empty()) {
        double best = 0;
        size_t a = 0, c = 0;
        bool found = false;
        for (size_t p = 0; p < ready.size(); ++p) for (size_t q = p; q < ready.size(); ++q) {
            const Vec3 push = kick[ready[p]] + (q == p ? Vec3{} : kick[ready[q]]);
            const Vec3 move = slide[ready[p]] + (q == p ? Vec3{} : slide[ready[q]]);
            // less than about half a push is not worth one
            const double help = 2 * (dot(need, push) + dot(shove, move)) - 1.2 * (dot(push, push) + dot(move, move));
            if (help > best) { best = help; a = p; c = q; found = true; }
        }
        if (!found) return;
        for (size_t k : {a, c}) if (!fire[ready[k]]) { fire[ready[k]] = true; need -= kick[ready[k]]; shove -= slide[ready[k]]; }
        ready.erase(ready.begin() + long(c));
        if (a != c) ready.erase(ready.begin() + long(a));
    }
}

}  // namespace

void mixSwitches(const Command (&command)[2], Controls& out) {
    const Command &stack = command[kStack], &capsule = command[kCapsule];
    out.separateStage = stack.separateStage;
    out.separateCapsule = stack.separateCapsule;
    out.legs = stack.legs;
    out.dumpPropellant = stack.dumpPropellant;
    for (size_t i = 0; i < out.chutes.size(); ++i) out.chutes[i] = i < 2 ? capsule.drogues : capsule.mains;
}

void mixFlight(const Body& b, const Command* cmd, Rng& rng, Controls& out) {
    const double pressure = planet::atmosphere(planet::altitude(b.pos)).pressure;
    const Module& m = b.modules[0];

    // The flight computer lives in the ship while it is attached, else in the capsule.
    double avionics = 1;
    for (const Module& c : b.modules) if (c.kind != ModuleKind::Booster) { avionics = c.avionics; break; }

    const FlapSet flaps(b);
    const VaneSet vanes(b);
    Vec3 want;
    if (cmd && b.status == BodyStatus::Flying) {
        want = controlTorque(b, *cmd, authority(b, flaps, vanes, pressure), pressure);
        want -= b.disturbance * avionics;  // healthy gyros cancel wind loads
        if (avionics < 0.95) {
            const double noise = (1 - avionics) * 0.5;
            want.x += b.inertiaSide * noise * rng.range(-1, 1);
            want.z += b.inertiaSide * noise * rng.range(-1, 1);
        }
    }

    std::vector<double> throttle(m.engines.size(), 0.0);
    if (cmd && m.fed() && cmd->thrust > 1000) {
        const std::vector<bool> chosen = chooseEngines(m, *cmd, cmd->thrust, pressure);
        double available = 0;
        for (size_t i = 0; i < m.engines.size(); ++i) if (chosen[i]) available += m.engines[i].maxThrust(pressure);
        for (size_t i = 0; i < m.engines.size(); ++i)
            if (chosen[i]) throttle[i] = clamp(cmd->thrust / std::max(available, 1.0), m.engines[i].minThrottle, 1.0);
    }
    if (m.kind == ModuleKind::Capsule) throttleSteer(m, want, pressure, throttle);

    // Swing the bells to make the torque we want, given the thrust one step from now. For a
    // force (Fx, Fz) at -d below the cg the torque is (-d Fz, 0, d Fx).
    Push push;
    std::vector<double> soon(m.engines.size());
    for (size_t i = 0; i < m.engines.size(); ++i) {
        soon[i] = nextThrottle(m, m.engines[i], throttle[i]) * m.engines[i].maxThrust(pressure);
        push.add(m.engines[i], b.cg, soon[i]);
    }
    const Vec3 need = want - push.offTorque;
    const double fx = push.steerable > 1 ? need.z / push.steerable : 0;   // sine of the angle needed
    const double fz = push.steerable > 1 ? -need.x / push.steerable : 0;
    const double roll = push.ring > 1 ? clamp(need.y / push.ring, -0.03, 0.03) : 0;
    Vec3 left = want;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        const Engine& e = m.engines[i];
        double x = e.gimbalX, z = e.gimbalZ;
        if (EngineControl* slot = engineSlot(out, m.kind, i)) {
            *slot = {throttle[i], clamp(fx + roll * e.pos.z, -e.maxGimbal, e.maxGimbal), clamp(fz - roll * e.pos.x, -e.maxGimbal, e.maxGimbal)};
            if (!e.gimbalJammed) { x = slot->gimbalX; z = slot->gimbalZ; }
        } else {
            out.escape[i] = throttle[i];
        }
        left -= cross(e.pos + Vec3{0, -b.cg, 0}, Vec3{soon[i] * std::sin(x), soon[i], soon[i] * std::sin(z)});
    }

    // What the engines cannot do goes to the flaps, and the rest to the jets.
    const bool flying = cmd && b.status == BodyStatus::Flying;
    Vec3 rest = perInertia(b, left);
    if (flying) rest = steerFlaps(flaps, rest, out);
    if (flying) rest = steerVanes(vanes, rest, out);
    // In thick air the flaps do it. A jet that jumps in while they are still on their way only burns fuel
    if (flaps.steering || vanes.m) {
        const double leave = 0.03 * clamp(b.dynamicPressure / 1000, 0, 1);
        for (double* r : {&rest.x, &rest.y, &rest.z}) *r -= clamp(*r, -leave, leave);
    }
    double base = 0;
    for (const Module& c : b.modules) {
        const bool ship = c.kind == ModuleKind::Ship;
        if (!c.jets.empty() && cmd) {
            auto& closed = ship ? out.shipPodClosed : out.capsulePodClosed;
            for (size_t i = 0; i < c.jets.size(); ++i) if (cmd->isolateRcs && c.jets[i].stuck) closed[podOf(i)] = true;
            bool fire[20] = {};
            // The capsule's own jets stay quiet until it flies alone.
            Vec3 shove = ship && flying ? b.rot.unrotate(cmd->shove) : Vec3{};
            // Main engines wanted while the propellant floats: a push forward first, or they would not light
            if (ship && flying && &c == &m && cmd->thrust > 1000 && cmd->useMain && c.settled < 0.6 &&
                std::none_of(c.engines.begin(), c.engines.end(), [](const Engine& e) { return e.throttle > 0.05; })) shove = {0, 0.045, 0};
            if (flying && (ship || b.modules.size() == 1)) steerJets(b, c, base, rest, shove, ship && cmd->fine, fire);
            if (c.kind == ModuleKind::Booster) std::copy(fire, fire + 12, out.boosterJets.begin());
            else if (ship) std::copy(fire, fire + 20, out.shipJets.begin());
            else std::copy(fire, fire + 12, out.capsuleJets.begin());
        }
        base += c.length;
    }
}

}  // namespace salvus
