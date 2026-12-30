// What is due when, what has been written down, and burns that are typed in, checked and enabled.
// The first half belongs to the ship, whoever flies it. The second half is the crew and mission
// control: they draw up the timeline, and the crew works through it with the same steps as a person.
#include <algorithm>
#include "internal.hpp"
#include "salvus/autopilot.hpp"

namespace salvus {
namespace {
double whim(double t, int salt) {
    Rng r(uint64_t(t * 50) * 5003 + uint64_t(salt) * 90007 + 17);
    r.next();
    return r.uniform();
}
struct Axes { Vec3 ahead, up, right; };
Axes axesOf(const Vec3& pos, const Vec3& vel) {
    const Vec3 up = normalize(pos), ahead = normalize(reject(vel, up));
    return {ahead, up, cross(ahead, up)};
}
double roundTo(double v, int digits) { const double k = std::pow(10, digits); return std::round(v * k) / k; }
}  // namespace

// Ahead, up and right of the ship at that time, as inertial directions.
static Axes axesAt(const Body& b, double now, double when) {
    Vec3 p = b.pos, v = b.vel;
    if (when > now) coast(p, v, std::min(when - now, 20000.0), b.mass);
    return axesOf(p, v);
}

// How hard the ship pushes in a burn with `rest` m/s to go
double burnPush(double mass, double rest, bool big, bool mains) { return clamp(mass * rest / 5, mains ? 170000 : 76000, mains && big ? 500000 : 200000); }

// Two jets push the floating propellant to the bottom of its tanks before the main engines may start
constexpr double kSettlePush = 0.045, kSettled = 0.85;                                  // m/s^2, share

// The push of a burn that is running. True once it has given all it should.
bool pushBurn(const Body& b, double t, const BurnNumbers& n, const Vec3& direction, const Vec3& left, double& cutAt, Command& c, double enough) {
    const double rest = dot(left, direction);
    if (n.engines && cutAt == 0) {
        double mains = 0, backups = 0, burning = 0;
        for (const Engine& e : b.modules[0].engines) {
            (e.group == EngineGroup::Main ? mains : backups) += e.maxThrust(0);
            burning += 0.5 * e.throttle * e.throttle * e.maxThrust(0) / 2.2;        // what still comes after the cut
        }
        const bool big = n.total > 25;
        c.useMain = (big && mains > 0) || backups <= 0;
        c.useLanding = !c.useMain;
        if (c.useMain && burning == 0 && b.modules[0].settled < kSettled) { c.shove = direction * kSettlePush; return false; }
        c.thrust = burnPush(b.mass, rest, big, c.useMain);
        if (rest <= burning / b.mass || t > n.time + 400) cutAt = t;
    }
    if (n.engines && cutAt == 0) return false;
    c.thrust = 0;
    if (n.engines && t < cutAt + 2) return false;
    if (length(left) < enough || t > (n.engines ? cutAt + 60 : n.time + 400)) return true;
    c.shove = normalize(left) * std::min(0.3, length(left) / Sim::kStep);
    return false;
}

// ---- Burns -------------------------------------------------------------------------------------------

BurnNumbers Sim::workOut(double time, const Vec3& speed) const {
    BurnNumbers n;
    n.time = time;
    n.speed = speed;
    n.total = length(speed);
    n.engines = n.total > kJetsOnly;
    const Body* b = seen(kStack);
    if (!b) return n;
    Vec3 p = b->pos, v = b->vel;
    if (time > time_) coast(p, v, std::min(time - time_, 20000.0), b->mass);
    const Axes a = axesOf(p, v);
    const Orbit o = orbitOf(p, v + a.ahead * speed.x + a.up * speed.y + a.right * speed.z);
    n.low = o.perigee / 1000;
    n.high = o.apogee / 1000;
    if (!n.engines) n.lasts = n.total * b->mass / 8000;
    else {
        double mains = 0;
        for (const Engine& e : b->modules[0].engines) if (e.group == EngineGroup::Main) mains += e.maxThrust(0);
        const bool big = n.total > 25;
        n.lasts = big && mains > 0 ? 1.5 + kSettleTime : 1.5;                                   // the engines need a moment
        for (double rest = n.total; rest > 0 && n.lasts < 400; n.lasts += 0.1) rest -= burnPush(b->mass, rest, big, big && mains > 0) / b->mass * 0.1;
    }
    return n;
}

void Sim::readUp(Pad pad) {
    pad.number = pad_.number + 1;
    pad.read = time_;
    pad.time = time_ - clock(time_) + std::round(clock(pad.time));        // whole seconds and hundredths, to be copied by hand
    for (double* v : {&pad.speed.x, &pad.speed.y, &pad.speed.z}) *v = roundTo(*v, 2) + 0.0;
    static_cast<BurnNumbers&>(pad) = workOut(pad.time, pad.speed);
    pad_ = pad;
}

void Sim::load(double time, const Vec3& speed, Who who) {
    const Body* b = seen(kStack);
    if (nav_.burning || !b || b->status != BodyStatus::Flying) return;
    nav_ = {};
    static_cast<BurnNumbers&>(nav_) = workOut(time, speed);
    const Axes a = axesAt(*b, time_, time);
    nav_.left = a.ahead * speed.x + a.up * speed.y + a.right * speed.z;
    nav_.direction = normalize(nav_.left, a.ahead);
    nav_.loaded = true;
    Action did;
    did.time = time_; did.who = who; did.what = Action::Loaded;
    panel_.log_.push_back(did);
}

void Sim::turnToBurn(Who who) {
    if (!nav_.loaded || nav_.over || nav_.turning) return;
    nav_.turning = true;
    Action did;
    did.time = time_; did.who = who; did.what = Action::Turned;
    panel_.log_.push_back(did);
}

bool Sim::enable(Who who) {
    if (!nav_.loaded || nav_.over || nav_.enabled || time_ < nav_.time - kEnableAhead) return false;
    nav_.enabled = nav_.turning = true;
    Action did;
    did.time = time_; did.who = who; did.what = Action::Enabled;
    panel_.log_.push_back(did);
    return true;
}

void Sim::stopBurn(Who who) {
    if (!nav_.loaded) return;
    if (nav_.burning) { nav_.burning = false; nav_.over = nav_.stopped = true; } else nav_ = {};
    Action did;
    did.time = time_; did.who = who; did.what = Action::Stopped;
    panel_.log_.push_back(did);
}

bool Sim::matches() const {
    const Vec3 off = nav_.speed - pad_.speed;
    return pad_.number > 0 && nav_.loaded && std::abs(nav_.time - pad_.time) < 0.6 && std::max({std::abs(off.x), std::abs(off.y), std::abs(off.z)}) < 0.006;
}

bool Sim::flyLoaded(Command& c) {
    const Body* b = seen(kStack);
    if (!b || !nav_.loaded || nav_.over) return false;
    if (nav_.turning && nav_.engines) { c.nose = nav_.direction; c.follow = {}; }
    if (!nav_.enabled || time_ < nav_.time) return nav_.turning && nav_.engines;
    if (!nav_.burning) {
        if (nav_.engines && angleBetween(b->rot.rotate({0, 1, 0}), nav_.direction) > 3 * kDeg && time_ < nav_.time + 60) return true;
        nav_.burning = true;
    }
    if (pushBurn(*b, time_, nav_, nav_.direction, nav_.left, nav_.cutAt, c)) { nav_.over = true; nav_.burning = false; }
    return true;
}

// The accelerometers count what every push adds, also one that is flown by hand
void Sim::updateNav() {
    if (!nav_.loaded) return;
    const Body* b = stack();
    if (!b || b->status != BodyStatus::Flying) { nav_ = {}; return; }
    if (!nav_.over && (nav_.burning || time_ > nav_.time)) {
        const Vec3 push = b->rot.rotate(b->felt) * (planet::kG0 * kStep);
        nav_.left -= push + cross(drift_.tilt, push);        // as far as it knows which way it points
    }
}

// ---- The timeline -----------------------------------------------------------------------------------

int Sim::post(Work w, const std::string& title, double due) {
    Duty d;
    d.id = int(duties_.size()) + 1;
    d.work = w;
    d.title = title;
    d.opens = time_;
    d.due = due;
    d.ticks.assign(routine(w).steps.size(), -1);
    duties_.push_back(std::move(d));
    return duties_.back().id;
}
void Sim::drop(int id) {
    if (id < 1 || id > int(duties_.size()) || !duties_[size_t(id - 1)].open()) return;
    duties_[size_t(id - 1)].dropped = true;
    duties_[size_t(id - 1)].ended = time_;
}
void Sim::finish(int id, Who who) {
    if (id < 1 || id > int(duties_.size()) || !duties_[size_t(id - 1)].open()) return;
    Duty& d = duties_[size_t(id - 1)];
    d.done = d.ended = time_;
    d.by = who;
}

void Sim::note(Read r, double value, Who who) {
    Note n{time_, r, value, who, true};
    // Written down wrong? Control reads the same gauges
    for (int c = 0; c < info(r).channels; ++c) {
        const Reading now = panel_.reading(r, c);
        n.odd = n.odd && now.health != Health::Dead && std::abs(now.value - value) > std::max(0.015 * std::abs(now.value), 2 * std::pow(10, -info(r).digits));
    }
    notes_.push_back(n);
    Action did;
    did.time = time_; did.who = who; did.what = Action::Noted; did.page = info(r).page;
    panel_.log_.push_back(did);
}

void Sim::updateDuties() {
    for (Duty& d : duties_) {
        if (!d.open()) continue;
        const std::vector<Step>& steps = routine(d.work).steps;
        bool all = d.work != Work::Burn;
        for (size_t i = 0; i < steps.size(); ++i) {
            const Step& s = steps[i];
            if (s.kind == Step::Decide || s.kind == Step::End) continue;
            if (d.ticks[i] < 0) {
                bool done = false;
                switch (s.kind) {
                    case Step::Flip:               // the slow ones count when they have arrived
                        done = pressed(s.flip) == s.on && (s.flip != Switch::DockingRing || std::abs(station_.ring - (s.on ? 1 : 0)) < 0.001) &&
                               (s.flip != Switch::DockingHooks || (s.on ? station_.link == Link::Hooked : station_.link == Link::Free));
                        break;
                    case Step::Test:               // a seal that leaks has to be tried again
                        done = panel_.check(s.test).done && panel_.check(s.test).ends >= d.opens && (s.test != Check::Seal || station_.tight);
                        break;
                    case Step::Log: for (size_t k = notes_.size(); k-- > 0 && notes_[k].time >= d.opens;) done = done || (notes_[k].read == s.read && !notes_[k].odd); break;
                    case Step::Load: done = matches(); break;
                    case Step::Turn: done = matches() && (nav_.turning || !nav_.engines); break;
                    case Step::Enable: done = matches() && nav_.enabled; break;
                    default: break;
                }
                if (done) d.ticks[i] = time_;
            }
            all = all && d.ticks[i] >= 0;
        }
        if (all) finish(d.id, panel_.log_.empty() ? Who::Crew : panel_.log_.back().who);
    }
}

// ---- Routines ------------------------------------------------------------------------------------------

namespace {
Step log(Read r, double low, double high, const char* text, int next) {
    Step s; s.kind = Step::Log; s.text = text; s.page = info(r).page; s.read = r; s.low = low; s.high = high; s.yes = next; return s;
}
Step flip(const char* text, Switch f, bool on, int next) { Step s; s.kind = Step::Flip; s.text = text; s.page = info(f).page; s.flip = f; s.on = on; s.yes = next; return s; }
Step test(const char* text, Check c, int next) { Step s; s.kind = Step::Test; s.text = text; s.page = info(c).page; s.test = c; s.yes = next; return s; }
Step burn(Step::Kind k, const char* text, int next) { Step s; s.kind = k; s.text = text; s.page = Page::Flight; s.yes = next; return s; }
Step end(const char* text) { Step s; s.text = text; return s; }

std::vector<Checklist> writeRoutines() {
    std::vector<Checklist> all;
    all.resize(size_t(Work::Count));
    auto put = [&](Work w, const char* title, std::vector<Step> steps) { all[size_t(w)] = {title, std::move(steps)}; };
    put(Work::Orbit, "Check the orbit", {
        log(Read::OrbitLow, 200, 230, "Write down the low point", 1),
        log(Read::OrbitHigh, 205, 245, "Write down the high point", 2),
        end("Low point under 180 km: the air brakes the ship. Tell control at once and use the next burn to go up.")});
    put(Work::Thrusters, "Thruster test", {
        log(Read::ThrusterFuel, 85, 100, "Write down the thruster fuel before the test", 1),
        test("Run the thruster test. Watch all twelve lamps light in turn", Check::Thrusters, 2),
        end("A group that does not push: shut it and tell control. With fewer than three the ship does not leave the parking orbit.")});
    put(Work::Engines, "Engine test", {
        test("Run the engine test", Check::Engines, 1),
        log(Read::ShipOxygenPressure, 280, 320, "Write down the oxygen tank pressure", 2),
        log(Read::ShipMethanePressure, 280, 320, "Write down the methane tank pressure", 3),
        end("An engine that does not answer: turn it off. Two mains, or the four backups, can fly every burn.")});
    put(Work::Power, "Power and cooling check", {
        log(Read::VoltsA, 26, 30, "Write down the voltage of bus A", 1),
        log(Read::VoltsB, 26, 30, "Write down the voltage of bus B", 2),
        log(Read::BayElectronics, 18, 35, "Write down the electronics bay temperature", 3),
        end("Compare with the last round. A slow change shows here long before an alarm.")});
    put(Work::Cabin, "Cabin air check", {
        log(Read::CabinPressure, 98, 104, "Write down the cabin pressure", 1),
        log(Read::CabinAirFlow, 0, 0.5, "Write down the air going in", 2),
        log(Read::AirSupply, 22, 28, "Write down the air supply left", 3),
        end("Four people use about 0.14 kg an hour. More than that, and air is getting out somewhere.")});
    put(Work::Fuel, "Tank and fuel check", {
        log(Read::ShipOxygen, 9, 100, "Write down the oxygen level", 1),
        log(Read::ShipMethane, 9, 100, "Write down the methane level", 2),
        log(Read::ThrusterFuel, 45, 100, "Write down the thruster fuel", 3),
        end("With the engines off only a little boils away, under 2% a day. Landing takes 6% of each.")});
    put(Work::Burn, "Burn", {
        burn(Step::Load, "Type in the numbers control has read up, compare every line, then LOAD", 1),
        burn(Step::Turn, "Turn to the burn 2 minutes 30 before the start. A burn on thrusters needs no turn", 2),
        burn(Step::Enable, "Nose within 3 degrees, engines armed: ENABLE in the last 15 seconds", 3),
        end("Watch the speed to go count down. STOP if the nose swings more than 5 degrees off, an engine drops out or it does not stop by itself at zero.")});
    put(Work::PortSensors, "Compare the docking sensors", {
        log(Read::Range, 0, 1000, "Write down the range", 1),
        test("Compare the sensors", Check::Sensors, 2),
        end("Two sensors apart by more than 0.25 m or 0.04 m/s: pick the one that fits the model, on the docking page. Do not go inside 200 m on a guess.")});
    put(Work::PortSetup, "Get ready to dock", {
        flip("Open the nose cover", Switch::NoseCover, true, 1),
        flip("Docking lights on", Switch::DockingLights, true, 2),
        flip("Reach out with the docking ring. 30 seconds", Switch::DockingRing, true, 3),
        end("Inside 20 m: under 10 cm off the line, under 4 degrees off square, 0.05 to 0.10 m/s.")});
    put(Work::PullIn, "Pull in and check the seal", {
        flip("Pull the docking ring in. 8 minutes", Switch::DockingRing, false, 1),
        flip("Close the hooks. 4 and a half minutes", Switch::DockingHooks, true, 2),
        test("Start the leak check between the hatches. 75 minutes", Check::Seal, 3),
        end("Up to 2 kPa an hour is good. More: leave the hatch shut and run the check again.")});
    put(Work::Hatch, "Open the hatch", {
        log(Read::CabinPressure, 98, 104, "Write down the cabin pressure. The station has 101.3", 1),
        flip("On control's go: open the hatch", Switch::Hatch, true, 2),
        end("Both cabins share their air now. A leak in one is a leak in both.")});
    put(Work::BeforeUndocking, "Tests before undocking", {
        test("Run the thruster test", Check::Thrusters, 1),
        test("Run the engine test", Check::Engines, 2),
        test("Look at the heat shield", Check::Shield, 3),
        end("Three thruster groups, two mains or four backups, and a shield without a hole. Less than that: stay on the station.")});
    put(Work::Undock, "Undock", {
        flip("Shut the hatch", Switch::Hatch, false, 1),
        flip("Nose cover open", Switch::NoseCover, true, 2),
        flip("Docking lights on", Switch::DockingLights, true, 3),
        flip("Open the hooks. Springs push the ship off", Switch::DockingHooks, false, 4),
        end("Back out along the line to 200 m, no faster than 0.2 m/s inside 30 m.")});
    put(Work::Stow, "Stow the docking gear", {
        flip("Pull the docking ring in", Switch::DockingRing, false, 1),
        flip("Shut the nose cover", Switch::NoseCover, false, 2),
        flip("Docking lights off", Switch::DockingLights, false, 3),
        end("The parachutes sit under that cover. An open one burns.")});
    put(Work::WayHome, "Get ready for the way home", {
        log(Read::ShipOxygen, 8, 100, "Write down the oxygen level", 1),
        log(Read::ShipMethane, 8, 100, "Write down the methane level", 2),
        log(Read::ThrusterFuel, 20, 100, "Write down the thruster fuel", 3),
        flip("Oxygen tank gas open", Switch::OxygenGas, true, 4),
        flip("Methane tank gas open", Switch::MethaneGas, true, 5),
        test("Test the parachute circuits", Check::Chutes, 6),
        end("Under 6% in a tank there is no landing. Come down in the capsule instead.")});
    return all;
}
}  // namespace

const Checklist& routine(Work w) {
    static const std::vector<Checklist> all = writeRoutines();
    return all[size_t(w)];
}

// ---- The crew's day ----------------------------------------------------------------------------------------

const Duty* Autopilot::duty(const Sim& sim, Work w) const {
    const int id = posted_[size_t(w)];
    return id > 0 && id <= int(sim.duties().size()) ? &sim.duties()[size_t(id - 1)] : nullptr;
}
bool Autopilot::undone(const Sim& sim, Work w) const {
    const Duty* d = duty(sim, w);
    return !d || d->open();
}

void Autopilot::keepTime(Sim& sim) {
    const double t = sim.time();
    const auto post = [&](Work w, const char* title, double due) {
        if (const Duty* d = duty(sim, w)) sim.drop(d->id);
        posted_[size_t(w)] = sim.post(w, title, due);
    };
    const auto dropAll = [&] { for (int id : posted_) sim.drop(id); };
    if (sim.capsule() || !sim.stack() || sim.outcome().finished || phase_ >= Phase::Entry || sim.station()->crewInside) { dropAll(); return; }
    if (phase_ < Phase::Phasing) return;
    // Turned back: what belonged to the way there is no longer needed
    if (trip_.leg != wasLeg_) {
        if (trip_.leg >= Leg::Leave || trip_.leg == Leg::Free)
            for (Work w : {Work::Orbit, Work::Thrusters, Work::Engines, Work::PortSensors, Work::PortSetup, Work::PullIn, Work::Hatch}) if (const Duty* d = duty(sim, w)) sim.drop(d->id);
        wasLeg_ = trip_.leg;
    }
    const auto first = [&](Work w) { return posted_[size_t(w)] == 0; };
    const double here = t - trip_.since;
    switch (trip_.leg) {
        case Leg::WaitBoost:
            if (first(Work::Orbit) && here > 20) { post(Work::Orbit, "Check the orbit", t + 600); nextRound_ = t + 1500; }
            if (first(Work::Thrusters) && here > 90) {
                const double due = trip_.planned ? std::max(t + 420, burn_.time - 1000) : t + 900;
                post(Work::Thrusters, "Thruster test", std::min(due, t + 1200));
                post(Work::Engines, "Engine test", std::min(due, t + 1500));
            }
            break;
        case Leg::Below: if (first(Work::PortSensors)) post(Work::PortSensors, "Compare the docking sensors", t + 900); break;
        case Leg::Ahead: if (first(Work::PortSetup)) post(Work::PortSetup, "Get ready to dock", t + 900); break;
        case Leg::Secure:
            if (first(Work::PullIn)) post(Work::PullIn, "Pull in and check the seal", t + 6300);
            if (first(Work::Hatch) && sim.station()->tight) post(Work::Hatch, "Open the hatch", t + 1500);
            nextRound_ = t + 3600;
            break;
        case Leg::Visit:
            if (t >= trip_.undockAt && first(Work::BeforeUndocking) && sim.station()->hatchOpen) post(Work::BeforeUndocking, "Tests before undocking", t + 1800);
            if (first(Work::Undock) && !polls_.empty() && polls_.back().gate == Gate::Undock && polls_.back().go) post(Work::Undock, "Undock", t + 1500);
            break;
        case Leg::Clear: case Leg::Free:
            if (first(Work::Stow) && !first(Work::PortSetup) && sim.panel().isOn(Switch::NoseCover)) post(Work::Stow, "Stow the docking gear", t + 1200);
            if (phase_ == Phase::Orbit && first(Work::WayHome) && !urgent_ && !divert_ && homeAt_ < 1e17 && homeAt_ - t < 4200 && homeAt_ - t > 900)
                post(Work::WayHome, "Get ready for the way home", homeAt_ - 600);
            break;
        default: break;
    }
    // A round of the screens every now and then, but not next to a burn
    const bool coasting = trip_.leg <= Leg::Approach || trip_.leg == Leg::Free || (trip_.leg == Leg::Visit && t < trip_.undockAt - 1800);
    const double burn = burn_.name.empty() || burn_.over ? 1e9 : burn_.time - t, homeward = phase_ == Phase::Orbit ? homeAt_ - t : 1e9;
    if (coasting && t >= nextRound_ && std::min(burn, homeward) > 1200 && !urgent_ && jobs_.empty()) {
        static const std::pair<Work, const char*> rounds[] = {{Work::Cabin, "Cabin air check"}, {Work::Power, "Power and cooling check"}, {Work::Fuel, "Tank and fuel check"}};
        const auto& [w, title] = rounds[round_++ % 3];
        post(w, title, t + 1200);
        nextRound_ = t + (trip_.leg == Leg::Visit ? 3 * 3600 : 2700);
    }
}

std::vector<Autopilot::Later> Autopilot::outlook(const Sim& sim) const {
    std::vector<Later> all;
    const double t = sim.time();
    auto add = [&](double when, const std::string& what) { if (when > t && when < t + 60 * 3600) all.push_back({when, what}); };
    if (!sim.station() || phase_ < Phase::Phasing || phase_ > Phase::Orbit) return all;
    const bool pending = !burn_.name.empty() && !burn_.over && sim.pad().name != burn_.name;
    if (pending) add(burn_.time, burn_.name + " burn");
    switch (trip_.leg) {
        case Leg::Climb: if (sim.pad().name != "Close") add(trip_.arrive, "Close burn"); break;
        case Leg::Transfer: if (sim.pad().name != "Coelliptic") add(trip_.arrive, "Coelliptic burn"); break;
        case Leg::Approach: add(trip_.arrive, "Hold 400 m below the station"); break;
        default: break;
    }
    if (trip_.leg < Leg::Secure) add(dockAt(sim), "Docking");
    if (nextRound_ < 1e17 && trip_.leg != Leg::Secure) add(nextRound_, std::array{"Cabin air check", "Power and cooling check", "Tank and fuel check"}[size_t(round_ % 3)]);
    if (trip_.leg == Leg::Visit) { add(trip_.undockAt, "Tests before undocking"); add(trip_.undockAt + kGoHome, "Deorbit burn"); }
    if (phase_ == Phase::Orbit && !trip_.planned && homeAt_ < 1e17) add(homeAt_, "Deorbit burn");
    std::sort(all.begin(), all.end(), [](const Later& a, const Later& b) { return a.time < b.time; });
    return all;
}

void Autopilot::workDuties(Sim& sim) {
    const double t = sim.time();
    if (!hands_ || t < busyUntil_ || !jobs_.empty()) return;
    const Duty* next = nullptr;
    for (const Duty& d : sim.duties()) {
        if (!d.open() || d.work == Work::Burn || t - d.opens < 15 + 60 * whim(d.opens, d.id)) continue;
        if (!next || d.due < next->due) next = &d;
    }
    if (!next) return;
    const std::vector<Step>& steps = routine(next->work).steps;
    for (size_t i = 0; i < steps.size(); ++i) {
        const Step& s = steps[i];
        if (s.kind == Step::Decide || s.kind == Step::End || next->ticks[i] >= 0) continue;
        busyUntil_ = t + 4 + 5 * whim(t, int(i));
        // What waits for a go, or for the step before it, is done where that is known
        const bool led = next->work == Work::PullIn || next->work == Work::BeforeUndocking || next->work == Work::Undock || next->work == Work::PortSetup || next->work == Work::Stow;
        if (led || (s.kind == Step::Flip && s.flip == Switch::Hatch)) return;
        switch (s.kind) {
            case Step::Flip: sim.press(s.flip, s.on, Who::Crew); break;
            case Step::Test: if (!sim.panel().check(s.test).running) { sim.look(s.page, Who::Crew); sim.run(s.test, Who::Crew); } break;
            case Step::Log: sim.look(s.page, Who::Crew); sim.note(s.read, roundTo(sim.panel().reading(s.read).value, info(s.read).digits), Who::Crew); break;
            default: break;
        }
        return;
    }
}

}  // namespace salvus
