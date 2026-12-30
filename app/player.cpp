#include "player.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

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
    const double slack = trip_ ? 0.008 : 0.03;
    auto key = [&](double d) { return d > slack ? 1.0 : d < -slack ? -1.0 : 0.0; };
    if (g.steer) {
        s.yaw = key(g.aim.x - g.nose.x);
        s.pitch = key(g.aim.y - g.nose.y);
        if (g.aim.z < 0 && s.yaw == 0 && s.pitch == 0) s.pitch = 1;   // straight behind: any way round will do
    }
    const double gap = g.wanted - g.throttle;
    if (g.throttle > 0 && std::abs(gap) > 0.05) s.throttle = gap > 0 ? 1 : -1;
    s.step = g.ready;
    if (trip_) {
        s.roll = key(g.tilt.z);
        s.right = key(hint_.x); s.up = key(hint_.y);
        if (g.wanted <= 0 && g.throttle > 0) s.cut = true;
        else if (g.thrusters) s.throttle = key(hint_.z);
        else if (g.wanted > 0 && g.throttle <= 0 && g.off < 5 * kDeg) s.throttle = 1;
    } else if (manual_) {
        if (g.wanted > 0 && g.throttle <= 0) { if (g.off < (phase_ == Phase::Landing ? 60 : 15) * kDeg) s.throttle = 1; }
        else if (g.wanted <= 0 && g.throttle > 0) s.cut = true;
    }
    return s;
}

Vec3 Player::toDial(const Vec3& d, const Vec3& nose) const {
    const Vec3 side = normalize(reject(right_, nose), anyPerpendicular(nose)), over = cross(side, nose);
    return {dot(d, side), dot(d, over), dot(d, nose)};
}

void Player::fly(Sim& sim, Autopilot& crew, const Stick& hands) {
    Stick stick = hands;
    if (!sim.awake()) { stick = {}; stick.pace = hands.pace; }           // passed out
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
            // Before the flip it is where the nose lies, or the keys would mean nothing when that is sideways
            if (crew.phase() == Phase::Landing && length(reject(nose, up)) > 0.3) ahead_ = reject(nose, up);
            phase_ = crew.phase();
            roll_ = 0;
        }
        ahead_ = normalize(reject(ahead_, up), normalize(cross(planet::spinVector(), b->pos)));
        right_ = cross(ahead_, up);
        const bool wasTrip = std::exchange(trip_, trip(crew));
        if (trip_) {
            // To the station the keys go by the pilot's seat, not by the horizon
            if (!wasTrip) belly_ = b->rot.rotate({0, 0, 1});
            right_ = b->rot.rotate({-1, 0, 0});
            const Burn& burn = crew.burn();
            const bool far = length(b->pos - sim.station()->pos) > 2000;
            // Once the engines have done theirs, the same keys work the thrusters for the rest
            const bool rest = burn.burning && throttle_ <= 0 && dot(crew.burnLeft(), burn.direction) < 1;
            thrusters_ = !(far && burn.engines && !burn.name.empty() && !burn.over && !rest);
        } else thrusters_ = false;

        // Steering: the stick moves the aim, and the flight computer holds the nose there,
        // measured from the horizon, so that nothing drifts on the way round the planet.
        if (length(up_) > 0.5) for (Vec3* v : {&aim_, &belly_}) *v = normalize(*v + cross(cross(up_, up), *v));
        up_ = up;
        const Vec3 side = normalize(reject(right_, aim_), anyPerpendicular(aim_)), over = cross(side, aim_);
        const bool pushed = stick.pitch != 0 || stick.yaw != 0;
        // Next to the station a tap moves the nose by a hair, and a long push gets faster: every start costs fuel
        turning_ = pushed || stick.roll != 0 ? turning_ + h : 0;
        const double rate = phase_ == Phase::Landing ? 0.7 : trip_ ? (thrusters_ ? std::min(0.03, 0.003 + 0.008 * turning_) : 0.08) : 0.21;
        if (pushed) aim_ = normalize(aim_ + (over * stick.pitch + side * stick.yaw) * (rate * h));
        else if (autosteer) { aim_ = advice.nose; belly_ = advice.belly; }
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

        const bool small = thrusters_ && throttle_ <= 0;
        if (!small) throttle_ = clamp(throttle_ + stick.throttle * 0.7 * h, 0, 1);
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
        if (trip_) {
            belly_ = axisAngle(aim_, stick.roll * rate * h).rotate(normalize(reject(belly_, aim_), anyPerpendicular(aim_)));
            c.belly = belly_;
            c.maxRate = !thrusters_ ? 0.05 : autosteer ? advice.maxRate : clamp(2 * rate, 0.01, 0.05);
            c.fine = true;
            c.follow = autosteer && !pushed ? advice.follow : cross(b->pos, b->vel) / dot(b->pos, b->pos);
            // On or off, like the real ones: how long the key is down is what counts
            const Vec3 push{stick.right, stick.up, small ? stick.throttle : 0};
            c.shove = b->rot.rotate({-push.x, push.z, -push.y});
            // Pushing the floating propellant to the bottom of its tanks is the computer's job on real ships too
            if (!thrusters_ && throttle_ <= 0 && length(c.shove) == 0) c.shove = advice.shove;
            crew.show({push, {stick.pitch, stick.yaw, stick.roll}, true});
        }
        c.thrust = throttle_ * mostPush(*b, c);
        if (safety) c.thrust = std::min(c.thrust, b->mass * planet::kG0 * 4);
        c.isolateRcs = old.isolateRcs || advice.isolateRcs;
        c.legs = legs_;
        c.dumpPropellant = advice.dumpPropellant;                  // too heavy to land: the computer sees to it

        // A burn that was typed in is flown by the computer. A hand on the throttle takes it back.
        if (stick.cut || (stick.throttle != 0 && sim.nav().burning)) sim.stopBurn(Who::You);
        if (sim.flyLoaded(c)) {
            throttle_ = 0;
            if (sim.nav().engines) { aim_ = c.nose; belly_ = c.belly; }
        }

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
    const Duty* due = nullptr;
    for (const Duty& d : sim.duties()) if (d.open() && (!due || d.due < due->due)) due = &d;
    if (due) {
        g.late = t > due->due;
        g.due = due->title + (g.late ? ", overdue" : print(", due in %.0f min", std::ceil((due->due - t) / 60)));
    }
    if (trip_ && b) {        // which way the crew's hands would push now
        const Vec3 v = b->rot.unrotate(advice.shove);
        hint_ = {-v.x, -v.z, v.y};
    }
    manual_ = sim.station() != nullptr;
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
        case Step::Shelter: sim.shelter(Who::You); crew.record(sim, "You brought everybody over to the station and shut the hatch."); break;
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
    if (b->status == BodyStatus::Docked) {
        std::string why;
        const Station& s = *sim.station();
        return s.hatchOpen ? offer(Step::Shelter, "Everybody stays on the station", !crew.fitForHome(sim, *b, why)) : Step::None;
    }
    if (splitting_) return Step::None;
    if (b->has(ModuleKind::Booster)) {
        if (e.active && e.fire && !m.purged) return offer(Step::Bottle, "Use the fire bottle", true);
        const bool dry = std::min(sim.gauges().boosterTanks[0].level, sim.gauges().boosterTanks[1].level) < 0.004;
        if (e.active) return offer(Step::Split, "Split the ship off", e.thinAir || dry);
        return offer(Step::Split, "Drop the empty booster", dry || a.separateStage);
    }
    if (sim.gauges().shipBayTemp > 450 && !m.purged) return offer(Step::Bottle, "Use the fire bottle", true);
    if (!legs_ && phase_ != Phase::ShipBurn && planet::altitude(b->pos) < 5000 && dot(through(*b), b->pos) < 0) return offer(Step::Legs, "Fold out the legs", true);
    if (sim.station()) return Step::None;           // the throttle is a lever, not a button
    if (a.thrust > 0 && throttle_ <= 0) {
        // Not before the nose is round: a burn the wrong way costs dearly.
        return offer(Step::Light, "Light the engines", angleBetween(b->rot.rotate({0, 1, 0}), a.nose) < (phase_ == Phase::Landing ? 60 : 15) * kDeg);
    }
    if (a.thrust <= 0 && throttle_ > 0) return offer(Step::Cut, "Cut the engines", true);
    return Step::None;
}

// Out there nobody offers the next step. The numbers are here, and what they mean. The rest is up to the hands.
void Player::explainTrip(const Sim& sim, const Autopilot& crew, const Body& b, Guide& g) const {
    const double t = sim.time();
    const Station& s = *sim.station();
    auto pilots = [&](const Vec3& inertial) { const Vec3 v = b.rot.unrotate(inertial); return Vec3{-v.x, -v.z, v.y}; };
    auto spoken = [](double seconds) { char c[32]; const int n = int(std::max(0.0, seconds)); std::snprintf(c, sizeof c, "%d:%02d", n / 60, n % 60); return std::string(c); };
    g.thrusters = thrusters_;
    if (s.link != Link::Free) {
        g.steer = false;
        g.title = "Docked";
        const Panel& p = sim.panel();
        if (s.link == Link::Captured) g.text = s.ring > 0 ? "The latches hold. The timeline says what comes next: pull the ring in, hooks, leak check." : s.hooks < 1 ? "Now close the hooks." : "";
        else if (s.crewInside) g.text = "Everybody is on the station and the hatch is shut.";
        else if (!s.tight) g.text = p.check(Check::Seal).running ? "The seal is being checked. That takes an hour and a quarter. Fast forward with F." : "Twelve hooks hold. Check the seal before anybody opens a hatch, and read what it says: 2 kPa an hour is the limit.";
        else if (!s.hatchOpen) g.text = s.unloaded < 1 ? "The seal is tight. Open the hatch." : "Hatch shut. Nose cover open, lights on, then open the hooks to leave.";
        else if (s.unloaded < 1) g.text = "The supplies go over. Fast forward with F.";
        else g.text = t < crew.undockAt() ? "All delivered. The base comes under the orbit in " + spoken((crew.undockAt() - t) / 60) + " hours. Fast forward with F, then test thrusters, engines and shield."
                                          : "Time to go. Test thrusters, engines and shield, shut the hatch, then open the hooks.";
        return;
    }
    const Burn& burn = crew.burn();
    g.burn = !burn.name.empty() && !burn.over && (burn.burning || t > burn.time - 150);
    if (g.burn) {
        g.left = pilots(crew.burnLeft());
        const double most = mostPush(b, crew.advice(kStack));
        const Nav& nav = sim.nav();
        g.title = burn.name + " burn";
        if (nav.loaded && !nav.over) {
            g.text = nav.burning ? print("The computer is burning, %.2f m/s to go. X stops it.", length(nav.left))
                   : nav.enabled ? "Enabled. It starts by itself in " + spoken(nav.time - t) + ". X stops it."
                   : (nav.turning || !nav.engines ? "Loaded, starts in " : "Loaded. Now TURN on the BURN page. Starts in ") + spoken(nav.time - t) + ". ENABLE in the last 15 seconds, or nothing happens.";
            if (nav.engines) { g.aim = toDial(nav.direction, b.rot.rotate({0, 1, 0})); g.off = angleBetween(b.rot.rotate({0, 1, 0}), nav.direction); }
            return;
        }
        if (burn.engines) {
            g.aim = toDial(burn.direction, b.rot.rotate({0, 1, 0}));
            g.off = angleBetween(b.rot.rotate({0, 1, 0}), burn.direction);
        }
        if (!burn.burning && t < burn.time - 60 && sim.pad().name == burn.name)
            g.text = "In " + spoken(burn.time - t) + ". Type control's numbers in on the BURN page and LOAD, or fly it by hand: nose on the ring, " + print("%.1f m/s.", burn.wanted);
        else if (!burn.burning && t < burn.time)
            g.text = burn.engines ? "In " + spoken(burn.time - t) + ". Nose on the ring first. " + print("Then %.1f m/s with the engines: Shift opens the throttle, X cuts.", burn.wanted)
                                  : "In " + spoken(burn.time - t) + print(". Only %.2f m/s, so use the thrusters.", burn.wanted);
        else if (burn.engines && g.left.z > 2 && throttle_ <= 0 && b.modules[0].settled < 0.8) g.text = "The propellant floats in its tanks. The thrusters push it to the bottom first, that takes 20 seconds. Keep the nose on the ring.";
        else if (burn.engines && g.left.z > 2) g.text = print("%.1f m/s to go. ", g.left.z) + (g.left.z < 6 * most / b.mass ? "Throttle down now and be ready to cut." : "Keep the nose on the ring.");
        else g.text = "Engines off. Bring what is left to zero with the thrusters: Shift and Ctrl ahead and back, arrow keys sideways.";
        return;
    }
    const Goal& goal = crew.goal();
    const Relative& at = sim.seenPort();
    if (!goal.on && crew.phase() == Phase::Departing) {
        g.title = "Drifting away";
        g.text = "Leave the engines off until the station is 1,500 m away. Their flame would hit it. Nose cover shut and ring in for the way home.";
        return;
    }
    if (!goal.on) {
        g.title = "Catching up";
        if (throttle_ > 0) g.warning = "The engines are still running: X cuts them";
        const std::string next = burn.name.empty() || burn.over || burn.time < t ? "The computer works out the next burn. " : "Next: " + burn.name + " in " + spoken(burn.time - t) + print(", %.1f m/s. ", burn.wanted);
        const double far = length(s.pos - b.pos) / 1000;
        g.text = print("The station is %.0f km away. ", far) + next + (crew.phase() == Phase::Approach ? "Keep the nose on the station from here on. Fast forward with F." : "A lower orbit is a faster one, so the gap closes by itself. Fast forward with F.");
        return;
    }
    // Close by. Everything as the pilot sees it out of the window
    const auto port = [&](const Vec3& v) { return s.rot.rotate({v.z, v.y, -v.x}); };          // right, up, ahead of the port -> inertial
    g.near = true;
    g.away = pilots(port(goal.at - Vec3{at.right, at.up, at.ahead}));
    g.speed = pilots(port(at.speed));
    g.facing = std::hypot(at.pitch, at.yaw) < 60 * kDeg;
    if (g.facing) g.tilt = {-at.pitch, -at.yaw, -at.roll};           // roll means nothing while the nose points up at it
    g.within = goal.within; g.slower = goal.slower;
    const bool there = length(g.away) < goal.within, still = length(g.speed) < goal.slower;
    const Poll* poll = crew.polls().empty() ? nullptr : &crew.polls().back();
    const bool go = poll && poll->go, asked = poll && poll->answered < 0;
    const double last = station::kFastest;
    switch (crew.phase()) {
        case Phase::Hold:
            g.title = there && still ? "Hold it there" : there ? "Stop here" : "Fly to the hold point";
            g.text = there && still ? (asked ? "Control is asking around. Do not drift." : "Steady. Control wants to see it stand still first.")
                                    : print("Be within %.1f m ", goal.within) + print("and slower than %.2f m/s. Short taps: nothing slows you down but you.", goal.slower);
            break;
        case Phase::Approach:
            g.title = "Round to the front";
            g.text = "A quarter circle from below to 220 m in front of the port. Half a metre a second is plenty, and keep the nose on the station.";
            break;
        case Phase::FinalApproach:
            g.title = goal.at.z > 1 ? "Straight in" : "The last metres";
            g.text = goal.at.z > 1 ? "Down the middle to 20 m, no faster than 0.4 m/s. Nose cover open, ring out and lights on by now."
                                   : print("Under 10 cm off the line, less than 4 degrees off square, and between 0.03 and %.2f m/s. Outside that it bounces.", last);
            if (goal.at.z < 1 && !go) g.text = "Wait for the go.";
            break;
        case Phase::Departing: g.title = "Backing away"; g.text = "Straight out to 200 m, less than half a metre a second near the port."; break;
        default: g.title = "Near the station"; break;
    }
    const double limit = std::max(0.12, 0.02 * at.ahead);
    if (at.ahead < 150 && at.ahead > 0 && -at.speed.z > limit * 1.3 && crew.phase() != Phase::Departing) g.warning = print("Too fast: %.2f m/s", -at.speed.z) + print(", should be %.2f", limit);
    else if (at.ahead < 40 && !sim.panel().isOn(Switch::NoseCover)) g.warning = "The nose cover is shut";
    else if (at.ahead < 40 && s.ring < 0.98) g.warning = "The docking ring is not out";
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
    if (trip(crew)) { explainTrip(sim, crew, *b, g); return; }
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
            const double left = std::sqrt(planet::pull(length(b->pos)) / length(b->pos)) - length(reject(b->vel, up));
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
                    g.text = "The panel says " + worst->text + ". Take a seat with K, open the alarm's procedure and find out what is behind it. A gauge can lie.";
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
