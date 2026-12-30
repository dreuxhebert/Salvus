#include "player.hpp"

#include <algorithm>
#include <cstdio>

namespace salvus {
namespace {
constexpr double kAskAgain = 3;      // s to press a second time

std::string print(const char* f, double a) {
    char b[160];
    std::snprintf(b, sizeof b, f, a);
    return b;
}
double mostPush(const Body& b, const Command& c) {
    const double pressure = planet::atmosphere(planet::altitude(b.pos)).pressure;
    double all = 0;
    for (const Engine& e : b.modules[0].engines)
        if (e.group == EngineGroup::Main ? c.useMain : e.group == EngineGroup::Landing && c.useLanding) all += e.maxThrust(pressure);
    return all;
}
bool burning(const Body& b) {
    for (const Engine& e : b.modules[0].engines) if (e.throttle > 0.1) return true;
    return false;
}
Vec3 through(const Body& b) { return b.vel - planet::airVelocity(b.pos); }
// Turns `from` towards `to` by at most `most` radians.
Vec3 swing(const Vec3& from, const Vec3& to, double most) {
    const double a = angleBetween(from, to);
    if (a <= most) return to;
    return axisAngle(normalize(cross(from, to), anyPerpendicular(from)), most).rotate(from);
}
}  // namespace

const char* name(Flier f) {
    switch (f) {
        case Flier::Crew: return "The crew flies";
        case Flier::You: return "You fly";
        case Flier::Salvus: return "Salvus AI flies";
    }
    return "";
}

void Player::reset() {
    const bool a = autosteer, s = safety;
    *this = Player{};
    autosteer = a;
    safety = s;
}

void Player::take(const Sim& sim) {
    reset();
    if (const Body* b = sim.stack()) {
        aim_ = b->rot.rotate({0, 1, 0});
        // Carry on with the push it has now
        const Command& c = sim.command[kStack];
        const double most = mostPush(*b, c);
        throttle_ = most > 0 ? clamp(c.thrust / most, 0, 1) : 0;
        for (const Module& m : b->modules) legs_ = legs_ || m.legsDeployed;
    }
    if (const Body* c = sim.capsule()) {
        capsuleFree_ = true;
        for (const Parachute& p : c->modules[0].chutes) (p.main ? mains_ : drogues_) |= p.deployed;
    }
    phase_ = Phase::Lost;    // work out the directions on the first step
}

bool Player::waiting(const Sim& sim) const {
    const Body* b = sim.stack();
    return b && b->status == BodyStatus::Clamped && throttle_ <= 0;
}

Stick Player::demo() const {
    const Guide& g = guide_;
    Stick s;
    auto key = [](double d) { return d > 0.03 ? 1.0 : d < -0.03 ? -1.0 : 0.0; };
    if (g.steer) {
        s.yaw = key(g.aim.x - g.nose.x);
        s.pitch = key(g.aim.y - g.nose.y);
        if (g.aim.z < 0 && s.yaw == 0 && s.pitch == 0) s.pitch = 1;   // straight behind: any way round will do
    }
    const double gap = g.wanted - g.throttle;
    if (g.throttle > 0 && std::abs(gap) > 0.05) s.throttle = gap > 0 ? 1 : -1;
    s.step = g.ready;
    return s;
}

Vec3 Player::toDial(const Vec3& d, const Vec3& nose) const {
    const Vec3 side = normalize(reject(right_, nose), anyPerpendicular(nose)), over = cross(side, nose);
    return {dot(d, side), dot(d, over), dot(d, nose)};
}

void Player::fly(Sim& sim, Autopilot& crew, const Stick& stick) {
    crew.advise(sim);
    const Command advice = crew.advice(kStack);
    const double t = sim.time(), h = Sim::kStep / std::max(1.0, stick.pace);
    Command& c = sim.command[kStack];
    const Body* b = sim.stack();

    if (b && b->active() && !sim.capsule()) {
        const Vec3 up = normalize(b->pos), wind = through(*b), nose = b->rot.rotate({0, 1, 0});
        if (crew.phase() != phase_) {
            // Ahead is east at first and the way it travels in orbit, and stays put in between,
            // so that a key never changes its meaning in the middle of a turn.
            if (phase_ == Phase::Lost || crew.phase() == Phase::ShipBurn || crew.phase() == Phase::Orbit || crew.phase() == Phase::Countdown)
                ahead_ = reject(b->vel, up);
            phase_ = crew.phase();
            roll_ = 0;
        }
        ahead_ = normalize(reject(ahead_, up), normalize(cross(planet::spinVector(), b->pos)));
        right_ = cross(ahead_, up);

        // Steering: the stick moves the aim, and the flight computer holds the nose there,
        // measured from the horizon, so that nothing drifts on the way round the planet.
        if (length(up_) > 0.5) aim_ = normalize(aim_ + cross(cross(up_, up), aim_));
        up_ = up;
        const Vec3 side = normalize(reject(right_, aim_), anyPerpendicular(aim_)), over = cross(side, aim_);
        const double rate = phase_ == Phase::Landing ? 0.7 : 0.21;
        const bool pushed = stick.pitch != 0 || stick.yaw != 0;
        if (pushed) aim_ = normalize(aim_ + (over * stick.pitch + side * stick.yaw) * (rate * h));
        else if (autosteer) aim_ = advice.nose;
        if (pushed) aim_ = swing(nose, aim_, 35 * kDeg);           // not further ahead than it can follow
        if (b->status == BodyStatus::Clamped) aim_ = up;
        roll_ += stick.roll * 0.4 * h;
        held_ = false;
        const bool climbing = b->has(ModuleKind::Booster) || (phase_ != Phase::Entry && phase_ != Phase::Landing && dot(wind, up) > 0);
        if (safety && climbing && b->dynamicPressure > 1500) {
            const double tank = clamp(sim.gauges().boosterTanks[0].pressure / 250000, 0, 1);
            const double most = std::min(60.0, (b->has(ModuleKind::Booster) ? lerp(50000, 130000, tank) : 300000) / b->dynamicPressure) * kDeg;
            const Vec3 v = normalize(wind);
            if (angleBetween(v, aim_) > most) { aim_ = swing(v, aim_, most); held_ = pushed; }
        }

        throttle_ = clamp(throttle_ + stick.throttle * 0.7 * h, 0, 1);
        if (stick.full) throttle_ = 1;
        if (stick.cut) throttle_ = 0;

        legs_ = legs_ || sim.panel().isOn(Switch::Legs);         // pressed on the flight deck
        const Command old = c;
        c = {};
        c.useMain = advice.useMain;
        c.useLanding = advice.useLanding;
        c.nose = aim_;
        // The computer keeps the belly where it belongs; the roll keys add to that.
        c.belly = axisAngle(aim_, roll_).rotate(normalize(reject(advice.belly, aim_), anyPerpendicular(aim_)));
        c.maxRate = std::max(advice.maxRate, 0.2);
        c.thrust = throttle_ * mostPush(*b, c);
        if (safety) c.thrust = std::min(c.thrust, b->mass * planet::kG0 * 4);
        c.isolateRcs = old.isolateRcs || advice.isolateRcs;
        c.legs = legs_;
        c.dumpPropellant = advice.dumpPropellant;                  // too heavy to land: the computer sees to it

        if (splitting_) {
            throttle_ = c.thrust = 0;
            if (!b->has(ModuleKind::Booster)) splitting_ = false;
            else if (!burning(*b) || t - splitAt_ > 3) c.separateStage = true;
            if (sim.stagingJammed() && c.separateStage) splitting_ = false;
        }
    } else if (b && b->active()) {
        c = advice;                              // nobody aboard: the ship's computer tries to bring it home
    }
    if (const Body* cap = sim.capsule(); cap && cap->active()) {
        capsuleFree_ = true;
        // The escape burn, the way down from orbit and the shield first are automatic on real
        // capsules too. The parachutes are up to the person.
        Command& k = sim.command[kCapsule];
        k = crew.advice(kCapsule);
        drogues_ = drogues_ || sim.panel().isOn(Switch::Drogues);
        mains_ = mains_ || sim.panel().isOn(Switch::Mains);
        k.drogues = drogues_;
        k.mains = mains_;
    }

    // Steps and escape
    Guide g;
    const Step s = next(sim, crew, g);
    bool done = false;                         // the rocket reacts on the next step
    if (stick.step && s != Step::None) {
        if (g.ready || t - askedStep_ < kAskAgain * std::max(1.0, stick.pace)) { askedStep_ = -100; act(sim, crew, s); done = true; }
        else askedStep_ = t;
    }
    if (stick.escape && b && b->active() && b->has(ModuleKind::Capsule) && !sim.capsule()) {
        if (crew.wouldEscape() || crew.emergency().active || t - askedEscape_ < kAskAgain) {
            askedEscape_ = -100;
            c.separateCapsule = true;
            throttle_ = 0;
            crew.record(sim, "You sent the crew off in the capsule.");
        } else askedEscape_ = t;
    }
    g = {};
    next(sim, crew, g);
    explain(sim, crew, g);
    if (done) g.ready = false;
    if (t - askedStep_ < kAskAgain) g.warning = "It is early for that. Press Enter again to do it anyway.";
    if (t - askedEscape_ < kAskAgain) g.warning = "Really leave the ship? Press Backspace again.";
    guide_ = g;
}

void Player::act(Sim& sim, Autopilot& crew, Step s) {
    switch (s) {
        case Step::None: break;
        case Step::Light: throttle_ = clamp(guide_.wanted, 0.3, 1); if (sim.stack() && sim.stack()->status == BodyStatus::Clamped) throttle_ = 1; break;
        case Step::Cut: throttle_ = 0; break;
        case Step::Bottle:
            if (const Body* b = sim.stack()) (b->has(ModuleKind::Booster) ? sim.controls.boosterPurge : sim.controls.shipPurge) = true;
            crew.record(sim, "You used the fire bottle.");
            break;
        case Step::Split: splitting_ = true; splitAt_ = sim.time(); crew.record(sim, "You split the ship from the booster."); break;
        case Step::Legs: legs_ = true; break;
        case Step::Drogues: drogues_ = true; break;
        case Step::Mains: mains_ = true; break;
    }
}

Player::Step Player::next(const Sim& sim, const Autopilot& crew, Guide& g) const {
    auto offer = [&](Step s, const std::string& label, bool ready) { g.step = label; g.ready = ready; return s; };
    if (const Body* cap = sim.capsule()) {
        if (!cap->active()) return Step::None;
        const Command& a = crew.advice(kCapsule);
        const bool thick = planet::altitude(cap->pos) < 60000;
        if (!drogues_ && thick) return offer(Step::Drogues, "Open the small parachutes", a.drogues);
        if (drogues_ && !mains_) return offer(Step::Mains, "Open the main parachutes", cap->dynamicPressure < 2300);
        return Step::None;
    }
    const Body* b = sim.stack();
    if (!b || !b->active()) return Step::None;
    const Command& a = crew.advice(kStack);
    const Emergency& e = crew.emergency();
    if (b->status == BodyStatus::Clamped) return throttle_ > 0 ? Step::None : offer(Step::Light, "Light the engines", true);
    const Module& m = b->modules[0];
    if (splitting_) return Step::None;
    if (b->has(ModuleKind::Booster)) {
        if (e.active && e.fire && !m.purged) return offer(Step::Bottle, "Use the fire bottle", true);
        const bool dry = std::min(sim.gauges().boosterTanks[0].level, sim.gauges().boosterTanks[1].level) < 0.004;
        if (e.active) return offer(Step::Split, "Split the ship off", e.thinAir || dry);
        return offer(Step::Split, "Drop the empty booster", dry || a.separateStage);
    }
    if (sim.gauges().shipBayTemp > 450 && !m.purged) return offer(Step::Bottle, "Use the fire bottle", true);
    if (!legs_ && phase_ != Phase::ShipBurn && planet::altitude(b->pos) < 5000 && dot(through(*b), b->pos) < 0) return offer(Step::Legs, "Fold out the legs", true);
    if (a.thrust > 0 && throttle_ <= 0) {
        // Not before the nose is round: a burn the wrong way costs dearly.
        return offer(Step::Light, "Light the engines", angleBetween(b->rot.rotate({0, 1, 0}), a.nose) < (phase_ == Phase::Landing ? 60 : 15) * kDeg);
    }
    if (a.thrust <= 0 && throttle_ > 0) return offer(Step::Cut, "Cut the engines", true);
    return Step::None;
}

void Player::explain(const Sim& sim, const Autopilot& crew, Guide& g) const {
    g.escape = crew.wouldEscape();
    if (const Body* cap = sim.capsule()) {
        if (!cap->active()) return;
        const double alt = planet::altitude(cap->pos);
        if (crew.capsulePhase() == CapsulePhase::Escape) { g.title = "Getting clear"; g.text = "The escape engines fire by themselves."; }
        else if (crew.capsulePhase() == CapsulePhase::Deorbit) { g.title = "Braking out of orbit"; g.text = "The capsule turns round and slows down by itself."; }
        else if (!drogues_) {
            g.title = "Falling, shield first";
            g.text = alt > 60000 ? "The heat shield does the work now. Parachutes come below 7.5 km."
                   : g.ready ? "Slow and low enough. Open the small parachutes now." : "Wait for the small parachutes: too fast, and the air tears them off.";
        } else if (!mains_) { g.title = "On the small parachutes"; g.text = g.ready ? "Slow enough for the main parachutes. Open them now." : "Let them slow you down first."; }
        else { g.title = "On the main parachutes"; g.text = "Nothing left to do but look out of the window. F goes faster."; }
        if (alt < 1500 && !mains_) g.warning = "Main parachutes, now!";
        return;
    }
    const Body* b = sim.stack();
    if (!b || !b->active()) return;
    const Command& a = crew.advice(kStack);
    const Emergency& e = crew.emergency();
    const Vec3 nose = b->rot.rotate({0, 1, 0}), up = normalize(b->pos), wind = through(*b);
    const double alt = planet::altitude(b->pos), most = mostPush(*b, a);
    g.steer = b->status == BodyStatus::Flying;
    g.nose = toDial(aim_, nose);
    g.aim = toDial(a.nose, nose);
    g.off = angleBetween(nose, a.nose);
    g.throttle = throttle_;
    g.wanted = most > 0 ? clamp(a.thrust / most, 0, 1) : 0;

    if (splitting_) { g.title = "Letting go"; g.text = "Engines off first, or the booster would run into the ship."; return; }
    switch (crew.phase()) {
        case Phase::Countdown:
            g.title = "On the pad";
            g.text = throttle_ > 0 ? "Engines are building up push. The clamps let go by themselves."
                                   : "You have the controls. The clock waits for you.";
            break;
        case Phase::Ascent:
            if (e.active) {
                g.title = "The booster is hit";
                g.text = e.fire && !b->modules[0].purged ? "Fire in the engine bay. The bottle is the first thing to try."
                       : e.thinAir ? "The air is thin enough. Split off now and fly the ship home."
                       : "Your call: leave in the capsule now, or hold on until the air is thin and save the ship too.";
            } else if (alt < 500) { g.title = "Straight up"; g.text = "Clear the tower. Keep the cross on the ring."; }
            else if (b->dynamicPressure > 25000) { g.title = "Hardest part of the climb"; g.text = "The air pushes hardest here. Small, slow turns only."; }
            else if (g.ready) { g.title = "The booster is empty"; g.text = "Drop it, then light the ship's own engines."; }
            else { g.title = "Leaning over"; g.text = "Follow the ring as it moves. Orbit is mostly sideways speed, not height."; }
            break;
        case Phase::ShipBurn: {
            const double left = std::sqrt(planet::kMu / length(b->pos)) - length(reject(b->vel, up));
            g.title = "Building up speed for orbit";
            g.text = left > 0 ? print("%.0f km/h to go. ", left * 3.6) + (left < 300 ? "Ease off the throttle and get ready to cut." : "Stay on the ring at full power.") : "Fast enough. Cut the engines.";
            break;
        }
        case Phase::Orbit:
            g.title = "In orbit";
            if (g.escape) {
                g.title = "The ship cannot bring you home";
                g.text = "Leave in the capsule: pull the yellow handle, or press Backspace twice.";
                break;
            }
            if (sim.scenario().strike && throttle_ <= 0) {
                const Panel& p = sim.panel();
                const Alert* worst = nullptr;
                for (const Alert& x : p.alarms()) if (!worst || x.level < worst->level) worst = &x;
                if (worst) {
                    g.title = "Something is wrong";
                    g.text = "The panel says " + worst->text + ". Take a seat with K, open the alarm's checklist and find out what is behind it. A gauge can lie.";
                    break;
                }
                if (p.jolt() >= 0 && sim.time() - p.jolt() < 90) {
                    g.title = "What was that?";
                    g.text = "A knock went through the ship. Take a seat with K and look at the gauges before you do anything.";
                    break;
                }
            }
            g.text = throttle_ > 0 ? "You made it. Cut the engines before you go too high." : "You are falling round the planet. Turn to the ring, tail first, and fast forward with F until it is time to go home.";
            break;
        case Phase::Deorbit:
            g.title = "Time to go home";
            g.text = crew.diverted() ? "No time to wait for the base. Burn tail first and come down where the path ends."
                                     : "Burn tail first to slow down. Cut the engines when the step says so and the path ends at the base.";
            break;
        case Phase::Return:
            g.title = "Turning back";
            g.text = "Follow the ring and the throttle mark. They bend the path back to the base.";
            break;
        case Phase::Entry:
            if (alt > 90000) { g.title = "Falling towards the air"; g.text = "Lie on your belly, shield to the wind. Fast forward with F."; }
            else if (alt > 30000) { g.title = "Through the fire"; g.text = "Hold the ring: the tilt lifts you, and that keeps it gentle and on course."; }
            else { g.title = "Belly flop"; g.text = "Falling flat like a skydiver. The ring steers you to the pad. Get ready for the flip."; }
            break;
        case Phase::Landing: {
            const double height = std::max(0.0, alt - b->cg - 2.5);
            g.title = "Flip and land";
            g.text = g.off > 40 * kDeg ? "Swing the nose up to the ring, engines lit." : "Keep the throttle on the mark and the cross on the ring.";
            const double brake = clamp(0.62 * most / b->mass - planet::kG0, 0.8, 16);
            g.sink = -dot(wind, up);
            g.sinkWanted = std::sqrt(2 * brake * std::max(0.0, height - 2)) * 0.94 + 1.2;
            break;
        }
        default: break;
    }
    if (crew.wouldEscape()) g.warning = "The crew would leave now: Backspace";
    else if (held_) g.warning = "The air is too thick to turn further";
}

}  // namespace salvus
