#include "cabin.hpp"

#include <algorithm>
#include <cstdio>

namespace salvus {
namespace {

const char* const kRoles[] = {"COMMANDER", "PILOT", "ENGINEER", "SPECIALIST", "SALVUS"};
const Color kInk{238, 241, 245, 255}, kDim{150, 164, 178, 255}, kAi{84, 190, 255, 255};
const Vec3 kCentre = kDisplayAt[2].at;                // middle of the centre display
constexpr Vec3 kHook{0.66, 1.16, -0.98};              // where the toy hangs

std::string print(const char* f, double a) { char b[96]; std::snprintf(b, sizeof b, f, a); return b; }
Vec3 faceOf(int who) { return kSeats[size_t(who)] + Vec3{0, 0.60, -0.10}; }

}  // namespace

void Cabin::load(Texture2D logo) {
    logo_ = logo;
    people_.load();
    room_.load();
    cockpit.load();
    screens_ = LoadRenderTexture(Room::kTexW, Room::kTexH);
    GenTextureMipmaps(&screens_.texture);
    SetTextureFilter(screens_.texture, TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(screens_.texture, TEXTURE_FILTER_ANISOTROPIC_8X);
    printed_ = false;
    reset();
}

// ---- What the crew says ------------------------------------------------------------------------

void Cabin::reset() {
    lines_.clear();
    known_ = {};
    cockpit.reset();
    clock_ = 0; lastTime_ = -1;
    alarm_ = plasma_ = rattle_ = thump_ = 0; lamps_ = 1;
    weight_ = {0, 0, 1};
    toyAt_ = {0.66, 0.86, -1.0}; toySpeed_ = {}; toyTurn_ = {}; toySpin_ = 0;
    jobs_.fill({});
    satDown_ = -100;
    closer_ = -1; leaned_ = 0;
    for (int i = 0; i < CrewModels::kPeople; ++i) {
        Person& p = crew_[size_t(i)];
        p = Person{};
        p.seat = kSeats[size_t(i)];
        p.clock = i * 3.1;
        for (int k = 0; k < 2; ++k) p.hand[k] = {p.seat + Vec3{(k ? 1 : -1) * 0.125, 0.155, -0.26}, {k ? -0.25 : 0.25, -0.05, -1}, {0, -1, 0}, false};
        p.settle();
    }
}

// Lines wait their turn. A heavy one pushes aside everything that is not as important.
void Cabin::say(Speaker who, const std::string& text, int weight) {
    if (weight > 1) while (lines_.size() > 1 || (!lines_.empty() && lines_.front().start < 0)) lines_.pop_back();
    if (weight > 1 && !lines_.empty() && lines_.front().start >= 0) lines_.front().end = std::min(lines_.front().end, clock_ + 0.1);
    if (weight < 1 && !lines_.empty()) return;             // small talk only when it is quiet
    if (lines_.size() > 4) return;
    lines_.push_back({who, text, -1, 1.1 + 0.046 * double(text.size())});     // `end` is a length until it starts
}

const Cabin::Line* Cabin::speaking() const {
    return !lines_.empty() && lines_.front().start >= 0 && clock_ >= lines_.front().start ? &lines_.front() : nullptr;
}

namespace {
// Reading an alarm out loud: who does it, and in which words. Only what the display says.
struct Spoken { Cabin::Speaker who; const char* text; int read; };
Spoken spoken(AlarmId id) {
    using C = Cabin;
    const auto r = [](Read x) { return int(x); };
    switch (id) {
        case AlarmId::Fire: return {C::Engineer, "Engine bay is hot. %.0f degrees.", r(Read::ShipBayTemp)};
        case AlarmId::CabinFalling: return {C::Specialist, "Cabin pressure is falling. %.1f.", r(Read::CabinPressure)};
        case AlarmId::CabinLow: return {C::Specialist, "Cabin pressure is low! %.0f.", r(Read::CabinPressure)};
        case AlarmId::AirSupplyFalling: return {C::Specialist, "Air supply is down to %.0f kilos.", r(Read::AirSupply)};
        case AlarmId::AirFlowHigh: return {C::Specialist, "We're using too much air. Why?", -1};
        case AlarmId::SuitLow: return {C::Specialist, "Suit oxygen, %.0f minutes left.", r(Read::SuitOxygen)};
        case AlarmId::CabinHot: return {C::Specialist, "It's getting hot in here. %.0f degrees.", r(Read::CabinTemp)};
        case AlarmId::ShipOxygenFalling: return {C::Pilot, "Oxygen is going down. %.1f percent.", r(Read::ShipOxygen)};
        case AlarmId::ShipMethaneFalling: return {C::Pilot, "Methane is going down. %.1f percent.", r(Read::ShipMethane)};
        case AlarmId::ShipOxygenPressure: return {C::Pilot, "Oxygen tank pressure is low. %.0f.", r(Read::ShipOxygenPressure)};
        case AlarmId::ShipMethanePressure: return {C::Pilot, "Methane tank pressure is low. %.0f.", r(Read::ShipMethanePressure)};
        case AlarmId::BoosterOxygen: return {C::Pilot, "Booster oxygen, %.0f percent.", r(Read::BoosterOxygen)};
        case AlarmId::BoosterEngine: return {C::Pilot, "We lost a booster engine.", -1};
        case AlarmId::EngineFailed: return {C::Pilot, "Engine failure light.", -1};
        case AlarmId::BusA: return {C::Engineer, "Bus A is dropping. %.1f volts.", r(Read::VoltsA)};
        case AlarmId::BusB: return {C::Engineer, "Bus B is dropping. %.1f volts.", r(Read::VoltsB)};
        case AlarmId::BatteryLow: return {C::Engineer, "Capsule battery, %.0f percent.", r(Read::Battery)};
        case AlarmId::Computer1: return {C::Engineer, "Computer one just dropped out.", -1};
        case AlarmId::Computer2: return {C::Engineer, "Computer two just dropped out.", -1};
        case AlarmId::Computer3: return {C::Engineer, "The backup computer is out.", -1};
        case AlarmId::NoComputer: return {C::Commander, "No computers. Nobody is flying this thing.", -1};
        case AlarmId::CoolantAFalling: return {C::Engineer, "Loop A coolant is falling. %.0f percent.", r(Read::CoolantA)};
        case AlarmId::CoolantBFalling: return {C::Engineer, "Loop B coolant is falling. %.0f percent.", r(Read::CoolantB)};
        case AlarmId::ElectronicsHot: return {C::Engineer, "Electronics are heating up. %.0f degrees.", r(Read::BayElectronics)};
        case AlarmId::SpinHigh: return {C::Pilot, "We're spinning.", -1};
        case AlarmId::SpinCreeping: return {C::Pilot, "Something keeps turning us.", -1};
        case AlarmId::ThrusterFuelFalling: return {C::Pilot, "Thruster fuel is going down. %.0f percent.", r(Read::ThrusterFuel)};
        case AlarmId::SensorsDisagree: return {C::Engineer, "Two sensors don't agree. Which one is right?", -1};
        case AlarmId::SignalLost: return {C::Engineer, "I just lost some readings.", -1};
        case AlarmId::ShieldHot: return {C::Specialist, "It's hot behind the heat shield. %.0f degrees.", r(Read::ShieldTemp)};
        case AlarmId::ChuteCircuit: return {C::Specialist, "I have a parachute circuit light.", -1};
        case AlarmId::StageStuck: return {C::Pilot, "The stages didn't split!", -1};
        case AlarmId::Count: break;
    }
    return {C::Commander, "New alarm.", -1};
}
}  // namespace

void Cabin::listen(const Sim& sim, const Autopilot& pilot) {
    const double t = sim.time();
    const Panel& panel = sim.panel();
    const Emergency& e = pilot.emergency();
    const Body* home = sim.crewBody();
    const Body* stack = sim.stack();
    const bool aboard = home && home == stack;             // the capsule still sits on the ship
    const bool ai = inCharge == Flier::Salvus;
    const bool well = sim.outcome().crewHealth > 0.05 && sim.outcome().crew != CrewFate::Lost;
    auto count = [](int n) { static const char* const w[] = {"No", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"}; return std::string(w[std::clamp(n, 0, 9)]); };
    for (; known_.log < panel.log().size(); ++known_.log) if (panel.log()[known_.log].time > t - 1) follow(panel.log()[known_.log]);
    if (!well) { lines_.clear(); return; }

    for (; known_.events < sim.events().size(); ++known_.events) {
        const Event& v = sim.events()[known_.events];
        if (v.secret || v.time < t - 3) continue;          // nobody on board knows about those
        if (v.type == EventType::Liftoff) say(Commander, "Liftoff.");
        if (v.type == EventType::ChuteTorn && !aboard) say(Engineer, "A parachute just tore!");
        if (v.type == EventType::StagingFailed) say(Pilot, "The booster is still attached!", 2);
    }
    if (panel.jolt() >= 0 && panel.jolt() != known_.jolt) {
        known_.jolt = panel.jolt();
        if (t - known_.jolt < 3) {
            thump_ = std::max(thump_, 0.25 + 0.75 * panel.joltSize());
            if (panel.joltSize() > 0.5) say(Pilot, "What was that?!", 2); else say(Specialist, "Did you hear that?", 2);
            say(Commander, panel.joltSize() > 0.5 ? "I felt it. Check your screens." : "Something knocked. Check your screens.");
        }
    }
    if (aboard && stack->has(ModuleKind::Booster)) {
        // Reading the gauges out loud while the decision is being made
        if (e.active && !known_.emergency) { known_.emergency = true; known_.lost = 0; }
        if (e.active && e.lost > known_.lost) {
            say(Pilot, count(e.lost) + (e.lost == 1 ? " engine" : " engines") + " out, " + std::to_string(e.engines) + " still running.");
            known_.lost = e.lost;
        }
        if (e.active && e.fire && !known_.fire) say(Engineer, "Engine bay is hot, " + print("%.0f degrees.", e.bayTemp - 273));
        if (e.active && e.leak && !known_.leak) say(Specialist, e.emptyIn < 600 ? "Oxygen is dropping fast. " + print("Empty in %.0f seconds.", e.emptyIn) : "Oxygen is dropping faster than it should.");
        if (e.active && e.lift < 1 && !known_.weak) { known_.weak = true; say(Pilot, "We can't hold our own weight."); }
        if (e.active && e.choice == Plan::Judge && !known_.thinking && t - e.start > 1.2) {
            known_.thinking = true;
            if (ai) say(Specialist, "What do we do, Salvus?"); else say(Commander, "Everyone keep reading. I need the numbers.");
        }
        if (known_.fire && !e.fire && e.active) say(Engineer, "The bay is cooling down.");
        if (e.active && e.thinAir && !known_.thin && e.choice == Plan::HoldThenSplit) { known_.thin = true; say(Pilot, "The air is thin enough now."); }
        known_.fire = e.fire; known_.leak = known_.leak || e.leak;
    } else if (aboard) {
        if (known_.booster && sim.scenario().start == StartPoint::Pad) say(Engineer, "We're clear of the booster.");
        known_.booster = false;
        if (pilot.phase() == Phase::Orbit && !known_.orbit) { known_.orbit = true; say(Specialist, "Would you look at that.", 0); }
    }
    // New alarms, the worst first. The crew only gets to a few of them; the display has them all.
    for (Level level : {Level::Emergency, Level::Warning, Level::Caution}) for (const Alert& a : panel.alarms()) {
        if (a.level != level || !a.active || known_.alerts[size_t(a.id)] || t - a.since < 0.5) continue;
        known_.alerts[size_t(a.id)] = true;
        if (known_.emergency && e.active && (a.id == AlarmId::Fire || a.id == AlarmId::BoosterEngine || a.id == AlarmId::BoosterOxygen)) continue;   // said above
        const Spoken s = spoken(a.id);
        say(s.who, s.read < 0 ? s.text : print(s.text, sim.panel().reading(a.id == AlarmId::Fire && stack && stack->has(ModuleKind::Booster) ? Read::BoosterBayTemp : Read(s.read)).value), level == Level::Emergency ? 2 : 1);
    }
    if (home->heatFlux > 120000 && !known_.plasma) { known_.plasma = true; say(Specialist, "Fire outside the windows. That's just the air.", 0); }

    if (pilot.decisionTime() > 0 && pilot.decisionTime() != known_.decision) {
        known_.decision = pilot.decisionTime();
        const bool fresh = t - known_.decision < 5;
        if (fresh && inCharge != Flier::You) say(ai ? Salvus : Commander, pilot.decision(), 2);   // whoever flies decides for themselves
        if (fresh && ai && (e.active || pilot.capsulePhase() == CapsulePhase::Escape)) say(Commander, "Copy, Salvus.");
    }
    if (const CapsulePhase c = pilot.capsulePhase(); c != known_.capsule) {
        known_.capsule = c;
        if (c == CapsulePhase::Drogues) say(Pilot, "Small parachutes are out.");
        if (c == CapsulePhase::Mains) say(Pilot, "Main parachutes open. Hang on.");
    }
    if (home->atRest() && !known_.landed && sim.outcome().crew != CrewFate::Lost) {
        known_.landed = true;
        say(Commander, "We're down. Is everyone okay?", 2);
        say(Pilot, sim.outcome().crewHealth > 0.9 ? "All good here." : "Bruised, but still here.");
    }
}

// ---- What the crew does --------------------------------------------------------------------------

int Cabin::nearest(Vec3 at) const {
    int best = 0;
    for (int i = 1; i < CrewModels::kPeople; ++i) if (std::abs(kSeats[size_t(i)].x - at.x) < std::abs(kSeats[size_t(best)].x - at.x)) best = i;
    return best;
}

void Cabin::reach(int who, Vec3 at, Vec3 out, bool grip, double length) {
    const double off = at.x - kSeats[size_t(who)].x;
    jobs_[size_t(who)] = {at, out, clock_, length, grip, off > 0.02 || (who == Commander && off > -0.02) ? 1 : 0};
}

void Cabin::follow(const Action& a) {
    if (a.who == Who::Computer || a.who == Who::Salvus) return;           // nobody's hand
    if (a.who == Who::You && sitting_) return;                            // click() has sent it already
    const auto knob = [&](auto is) { for (const KnobInfo& k : kKnobs) if (is(k)) return &k; return (const KnobInfo*)nullptr; };
    const KnobInfo* k = nullptr;
    if (a.what == Action::Flipped) k = knob([&](const KnobInfo& i) { return i.does == KnobInfo::Flips && i.flips == a.flip; });
    if (a.what == Action::Acknowledged) k = knob([](const KnobInfo& i) { return i.does == KnobInfo::Acknowledges; });
    if (a.what == Action::Silenced) k = knob([](const KnobInfo& i) { return i.does == KnobInfo::Silences; });
    if (k) { reach(a.who == Who::You ? seat_ : nearest(k->mount.at), k->mount.out(0, 0, 0.02), k->mount.rot.rotate({0, 0, 1}), k->kind == KnobInfo::Handle, k->kind == KnobInfo::Handle ? 1.6 : 0.9); return; }
    const Mount& m = kDisplayAt[2];                                        // touched on the centre display
    if (std::min(clock_ - jobs_[Commander].start, clock_ - jobs_[Pilot].start) < 0.6) return;      // one hand is enough
    reach(clock_ > jobs_[Commander].start + 4 ? Commander : Pilot, m.out(0.05, 0.12, 0.004), m.rot.rotate({0, 0, 1}));
}

void Cabin::act(const Sim& sim, const Autopilot& pilot, double dt) {
    const Body& home = *sim.crewBody();
    const Panel& panel = sim.panel();
    const Emergency& e = pilot.emergency();
    const bool aboard = &home == sim.stack(), boosting = aboard && home.has(ModuleKind::Booster), ai = inCharge == Flier::Salvus;
    const double health = sim.outcome().crewHealth, load = length(weight_), alt = planet::altitude(home.pos);
    const bool flying = home.active();
    const bool escaping = pilot.capsulePhase() == CapsulePhase::Escape;
    bool alarmed = false;
    for (const Alert& a : panel.alarms()) alarmed |= a.active && a.level <= Level::Warning;
    const bool fighting = e.active || escaping || alarmed, bracing = (e.active && boosting) || escaping || panel.ringing();
    const Line* line = speaking();

    for (int i = 0; i < CrewModels::kPeople; ++i) {
        Person& p = crew_[size_t(i)];
        const Vec3 at = kSeats[size_t(i)];
        p.limp = health < 0.35 || sim.outcome().crew == CrewFate::Lost ? 1 : 0;
        const bool falling = !aboard && flying && alt < 4000 && length(home.vel - planet::airVelocity(home.pos)) > 70;
        p.tension = clamp((fighting || falling ? 0.75 : 0) + 0.10 * (load - 2.0) + 0.25 * plasma_ + (1 - health) * 0.6, 0, 1);
        p.lean = fighting && load < 3 ? 0.10 : 0;

        // Hands: resting on the lap, holding on when it gets rough
        for (int k = 0; k < 2; ++k) {
            const double s = k ? 1 : -1;
            const bool grip = load > 2.2 || bracing || rattle_ > 0.45;
            p.hand[k] = grip ? Reach{at + Vec3{s * 0.292, 0.090, -0.23}, {0, -0.12, -1}, {0, -1, 0}, false}
                             : Reach{at + Vec3{s * 0.125, 0.155, -0.26}, {-s * 0.25, -0.05, -1}, {0, -1, 0}, false};
        }
        if (i <= Pilot && !ai && flying) p.hand[1] = {at + Vec3{0.292, 0.128, -0.292}, {-0.55, -0.15, -0.8}, {-0.8, 0.1, 0.5}, false};      // on the stick

        // Eyes: mostly the displays, sometimes a window or each other
        const double beat = std::fmod(p.clock * 0.29 + i * 0.37, 1.0);
        const int own = i == Commander ? 1 : i == Pilot ? 3 : i == Engineer ? 4 : 0;
        Vec3 look = kDisplayAt[size_t(own)].out(0, beat < 0.3 ? 0.12 : -0.10);
        if (beat > 0.55) look = kCentre;
        if (!fighting && beat > 0.80) {
            const double a = kWindows[i == Pilot ? 1 : i == Commander ? 2 : i == Engineer ? 0 : 3];
            look = i > Pilot || (int(p.clock * 0.29 + i * 0.37) & 1) ? wallAt(a, kWindowZ) : faceOf(i ^ 1);
        }
        if (plasma_ > 0.3 && beat > 0.4 && i >= Pilot) look = wallAt(kWindows[i == Engineer ? 0 : i == Specialist ? 3 : 1], kWindowZ);
        if (line && line->who != i) {      // look at whoever speaks, Salvus being the centre display
            if (line->who == Salvus) look = kCentre;
            else if (clock_ - line->start < 1.3 + 0.2 * i || beat < 0.35) look = faceOf(line->who);
        }
        if (line && line->who == i && fighting) look = beat > 0.5 ? kCentre : faceOf(i ^ 1);
        p.lookAt = look;
    }

    // Reaching for something: `lift` is how far the finger is off it
    auto touch = [&](int who, int side, const Vec3& at, const Vec3& out, bool grip, double lift) {
        Person& p = crew_[size_t(who)];
        const Vec3 shoulder = kSeats[size_t(who)] + Vec3{(side ? 1 : -1) * 0.2, 0.41, 0}, to = at + out * lift;
        const Vec3 d = normalize(to - shoulder);
        p.hand[side] = grip ? Reach{to + Vec3{0, 0.012, 0.03}, normalize(d + Vec3{0, 0.1, 0}), {0, -1, -0.15}, false}
                            : Reach{to, normalize(d - out * 0.5), normalize(Vec3{0, -1, 0.4}), true};
        if (load < 4 && !(sitting_ && who == seat_)) p.lean = std::max(p.lean, grip ? 0.10 : 0.17);
    };
    auto knobFor = [&](Switch s) -> const Mount& { for (const KnobInfo& k : kKnobs) if (k.does == KnobInfo::Flips && k.flips == s) return k.mount; return kDisplayAt[2]; };
    auto hover = [&](int who, int side, Switch s, bool grip = false) {
        if (sitting_ && who == seat_) return;             // your own hands do what you tell them
        const Mount& m = knobFor(s);
        touch(who, side, m.out(0, 0, 0.02), m.rot.rotate({0, 0, 1}), grip, grip ? 0.01 : 0.035);
    };
    // The hand is on its way before the decision falls, because whoever reads the gauges can see it coming
    if (!ai && crew_[Commander].limp < 1) {
        if (boosting && home.status == BodyStatus::Flying) hover(Commander, 1, Switch::Escape, true);      // guarding the way out
        if (e.active && e.fire && !e.purged) hover(Commander, 0, Switch::BoosterBottle);
        if (e.active && e.choice == Plan::HoldThenSplit && e.air < 6 * Autopilot::kThinAir) hover(Pilot, 0, Switch::SplitStage);
        if (!aboard && flying && pilot.capsulePhase() == CapsulePhase::Coast && alt < 12000) hover(Pilot, 0, Switch::Drogues);
        if (pilot.capsulePhase() == CapsulePhase::Drogues && alt < 3500) hover(Pilot, 0, Switch::Mains);
        for (int i = 0; i < CrewModels::kPeople; ++i) {
            const Job& j = jobs_[size_t(i)];
            const double since = clock_ - j.start;
            if (since < j.length) touch(i, j.side, j.at, j.out, j.grip, j.grip ? 0.055 * smoothstep(0, 0.2, since) : since < 0.55 * j.length ? 0.0 : 0.03);
        }
        // Pointing at the reading they are talking about
        if (line && fighting && line->who == Engineer && clock_ - line->start < 1.8 && load < 3.5 && !(sitting_ && seat_ == Engineer) && clock_ - jobs_[Engineer].start > 1)
            touch(Engineer, 0, kDisplayAt[3].out(0.12, 0.05), kDisplayAt[3].rot.rotate({0, 0, 1}), false, 0.03);
    }
    if (sitting_) crew_[size_t(seat_)].lean = 0;
    for (Person& p : crew_) p.update(dt, p.limp > 0 && load < 0.1 ? Vec3{} : weight_);
}

bool Cabin::available(const Sim& sim) const {
    const Body* b = sim.crewBody();
    return b && b->status != BodyStatus::Destroyed && b->has(ModuleKind::Capsule);
}

void Cabin::update(const Sim& sim, const Autopilot& pilot, double dt) {
    if (!available(sim)) { lines_.clear(); return; }
    clock_ += dt;
    cockpit.update(sim, dt, inCharge != Flier::You);
    const Body& home = *sim.crewBody();
    // What they feel, turned into the room's axes, pushes the other way
    const Vec3 felt = !home.active() || home.status == BodyStatus::Clamped ? home.rot.unrotate(normalize(home.pos)) : home.felt;
    weight_ += (kRoomToBody.unrotate(-felt) - weight_) * (1 - std::exp(-dt * 14));
    double burning = 0;
    for (const Module& m : home.modules) for (const Engine& e : m.engines) burning += e.throttle * e.thrustVac;
    const double push = clamp(burning / home.mass / 45, 0, 1);
    const double air = clamp(home.dynamicPressure / 32000, 0, 1);
    const double to = home.active() ? clamp(0.32 * push + 0.55 * air + (pilot.capsulePhase() == CapsulePhase::Escape && push > 0.1 ? 0.5 : 0), 0, 1) : 0;
    rattle_ += (to - rattle_) * (1 - std::exp(-dt * 5));
    thump_ *= std::exp(-dt * 3.2);

    const bool late = lastTime_ < 0 && sim.time() > 3;      // looking in for the first time in the middle of a flight
    listen(sim, pilot);
    if (late) { lines_.clear(); jobs_.fill({}); }
    lastTime_ = sim.time();
    if (!lines_.empty() && lines_.front().start >= 0 && clock_ > lines_.front().end) lines_.pop_front();
    if (!lines_.empty() && lines_.front().start < 0) { Line& l = lines_.front(); l.start = clock_ + 0.15; l.end += l.start; }
    act(sim, pilot, dt);
    leaned_ += ((closer_ >= 0 ? 1.0 : 0.0) - leaned_) * (1 - std::exp(-dt * 7));

    // Red light while an emergency lasts, stronger until somebody has seen it
    bool danger = pilot.capsulePhase() == CapsulePhase::Escape, unseen = false;
    for (const Alert& a : sim.panel().alarms()) if (a.active && a.level == Level::Emergency) { danger = true; unseen |= !a.acknowledged; }
    const double pulse = std::pow(0.5 + 0.5 * std::sin(clock_ * 2 * kPi * 0.9), 1.5);
    alarm_ += ((danger ? (unseen ? 0.25 + 0.75 * pulse : 0.10 + 0.22 * pulse) : 0) - alarm_) * (1 - std::exp(-dt * 12));
    const double power = sim.panel().powered(0) || sim.panel().powered(1) ? 1 : 0.30;     // on the battery
    const double wanted = power * (cockpit.brightLamps ? 1.0 : 0.30) * (danger && unseen ? 0.45 : home.atRest() ? 1.0 : 0.85);
    lamps_ += (wanted - lamps_) * (1 - std::exp(-dt * 3));
    plasma_ += (clamp((home.heatFlux - 60000) / 350000, 0, 1) - plasma_) * (1 - std::exp(-dt * 2));

    // The toy on its thread
    const int parts = std::max(1, int(std::ceil(dt / 0.005)));
    for (int i = 0; i < parts && dt > 0; ++i) {
        const double h = dt / parts;
        toySpeed_ += (weight_ * planet::kG0 - toySpeed_ * 0.55) * h;
        toyAt_ += toySpeed_ * h;
        const Vec3 d = toyAt_ - kHook;
        const double l = length(d);
        constexpr double kThread = 0.27;
        if (l > kThread) {
            const Vec3 n = d / l;
            toyAt_ = kHook + n * kThread;
            if (const double out = dot(toySpeed_, n); out > 0) toySpeed_ -= n * (out * 1.12);
        }
        const double most = wallRadius(toyAt_.z) - 0.10, r = std::hypot(toyAt_.x, toyAt_.y);
        if (r > most) { const Vec3 n{toyAt_.x / r, toyAt_.y / r, 0}; toyAt_ -= n * (r - most); toySpeed_ -= n * (1.4 * std::max(0.0, dot(toySpeed_, n))); }
    }
    toySpin_ += dt * (0.25 + 0.4 * length(toySpeed_));
    const Quat hang = lookAlong(normalize(kHook - toyAt_), Vec3{std::sin(toySpin_), 0.1, std::cos(toySpin_)});
    toyTurn_ = nlerp(toyTurn_, hang, 1 - std::exp(-dt * 6 * std::min(1.0, 0.15 + length(weight_))));
}

// ---- Looking at it ----------------------------------------------------------------------------------

namespace {
struct Angle { const char* name; Vec3 from, to; double fov; };
const Angle kAngles[] = {
    {"Cabin: the crew", {0.0, 1.08, -1.05}, {0.0, 0.41, 0.0}, 64},
    {"Cabin: over their shoulders", {0.0, 1.05, 0.10}, {0.0, 0.37, -0.78}, 62},
    {"Cabin: the controls", {-0.66, 0.66, -0.34}, {-0.06, 0.24, -0.74}, 54},
    {"Cabin: commander", {-0.02, 0.76, -0.74}, {-0.36, 0.53, 0.0}, 46},
    {"Cabin: pilot", {0.05, 0.76, -0.74}, {0.37, 0.53, 0.0}, 46},
    {"Cabin: from the hatch", {-1.30, 1.00, -0.86}, {0.18, 0.34, -0.14}, 58},
    {"Cabin: window", {0.24, 0.80, -0.42}, {0.76, 1.46, -1.22}, 60}};
}  // namespace

void Cabin::takeSeat(int who) {
    seat_ = std::clamp(who, 0, CrewModels::kPeople - 1);
    headYaw_ = headPitch_ = 0; headZoom_ = 1;
    closer_ = -1; leaned_ = 0;
    satDown_ = clock_;
}
void Cabin::nextAngle() {
    if (sitting_) { takeSeat((seat_ + 1) % CrewModels::kPeople); return; }
    angle_ = (angle_ + 1) % int(std::size(kAngles)); yaw_ = pitch_ = 0; zoom_ = 1;
}
const char* Cabin::angleName() const { return sitting_ ? kRoles[seat_] : kAngles[angle_].name; }
void Cabin::look(double dx, double dy) {
    if (sitting_) {
        if (closer_ >= 0 && std::abs(dx) + std::abs(dy) > 0) { headYaw_ = clamp(headYaw_ + dx * 0.4, -0.5, 0.5); headPitch_ = clamp(headPitch_ + dy * 0.4, -0.4, 0.4); return; }
        headYaw_ = clamp(headYaw_ + dx * headZoom_, -2.0, 2.0); headPitch_ = clamp(headPitch_ + dy * headZoom_, -0.8, 1.35);
        return;
    }
    yaw_ = clamp(yaw_ + dx * zoom_, -1.5, 1.5); pitch_ = clamp(pitch_ + dy * zoom_, -0.9, 0.9);
}
void Cabin::zoom(double f) { double& z = sitting_ ? headZoom_ : zoom_; z = clamp(z * f, sitting_ ? 0.30 : 0.45, 1.25); }

void Cabin::lean(const Cockpit::Spot& s) {
    if (s.kind == Cockpit::Spot::Nothing) { leanBack(); return; }
    headYaw_ = headPitch_ = 0; headZoom_ = 1;
    if (s.kind == Cockpit::Spot::Knob) {
        const Mount& m = kKnobs[size_t(s.index)].mount;
        closer_ = 5 + s.index;
        leanTo_ = m.at;
        leanAt_ = m.out(0, -0.045, 0.36);
    } else {
        const Mount& m = kDisplayAt[size_t(s.index)];
        closer_ = s.index;
        leanTo_ = m.out(0, -0.012);
        leanAt_ = m.out(0, -0.004, 0.455);
    }
}

Pose Cabin::pose(const Sim& sim, double blend) const {
    const Body& b = *sim.crewBody();
    const Pose p = Scene::poseOf(sim, b, blend);
    const double base = b.baseOf(b.find(ModuleKind::Capsule));
    return {p.pos + p.rot.rotate({0, base + kFloor - b.cg, 0}), p.rot * kRoomToBody};
}

Cabin::Eye Cabin::eye() const {
    auto noise = [&](double f, double s) { return std::sin(clock_ * f + s) * 0.6 + std::sin(clock_ * f * 1.7 + s * 3) * 0.4; };
    if (!sitting_) {
        // Bolted to the wall, so it shakes with the ship
        const Angle& a = kAngles[angle_];
        const Vec3 ahead = normalize(a.to - a.from), side = normalize(cross(ahead, {0, 1, 0}));
        Vec3 dir = axisAngle({0, 1, 0}, yaw_).rotate(axisAngle(side, pitch_).rotate(ahead));
        const double amount = 0.0042 * rattle_ + 0.010 * thump_;
        dir = normalize(dir + side * (amount * noise(67, 0)) + Vec3{0, amount * noise(73, 1), 0});
        return {a.from + Vec3{noise(59, 2), noise(63, 4), 0} * (0.0012 * rattle_ + 0.003 * thump_), dir, {0, 1, 0}, a.fov * zoom_};
    }
    // Through the visor. A neck takes the edge off the shaking, but not off a hard knock.
    const Person& p = crew_[size_t(seat_)];
    const Vec3 home = kSeats[size_t(seat_)] + kEyes + p.sway * 0.5;
    const Vec3 ahead0{kSeats[size_t(seat_)].x, 0.335, kDisplayAt[size_t(seat_ <= Pilot ? 2 : seat_ == Engineer ? 4 : 0)].at.z};
    const double k = smoothstep(0, 1, leaned_);
    const Vec3 at = lerp(home, leanAt_, k * (leaned_ > 0.001 ? 1 : 0));
    const Vec3 level = normalize(ahead0 - home), close = normalize(leanTo_ - leanAt_ + Vec3{0, 0, -1e-6});
    const Vec3 ahead = normalize(lerp(level, close, k)), side = normalize(cross(ahead, {0, 1, 0}));
    Vec3 dir = axisAngle({0, 1, 0}, headYaw_).rotate(axisAngle(side, headPitch_).rotate(ahead));
    const double breath = 0.0016 * std::sin(clock_ * 1.7), amount = 0.0022 * rattle_ + 0.012 * thump_;
    dir = normalize(dir + side * (amount * noise(41, 0)) + Vec3{0, amount * noise(47, 1) + breath * 0.5, 0});
    const Vec3 shake = Vec3{noise(37, 2), noise(43, 4) , 0} * (0.0010 * rattle_ + 0.004 * thump_) + Vec3{0, breath, 0};
    const Vec3 up = axisAngle(dir, p.sway.x * 1.2 * (1 - k)).rotate({0, 1, 0});
    return {at + shake, dir, up, lerp(64.0, 62.0, k) * headZoom_};
}

View Cabin::view(const Sim& sim, double blend) const {
    const Pose room = pose(sim, blend);
    const Eye e = eye();
    View v;
    v.pos = room.pos + room.rot.rotate(e.at);
    v.forward = room.rot.rotate(e.ahead);
    v.up = room.rot.rotate(e.up);
    v.fov = e.fov;
    v.ear = Ear::Cabin;
    return v;
}

Cockpit::Spot Cabin::aim(double x, double y, double aspect) const {
    if (!sitting_) return {};
    const Eye e = eye();
    const Vec3 right = normalize(cross(e.ahead, e.up)), up = cross(right, e.ahead);
    const double tall = std::tan(e.fov * kDeg / 2);
    return cockpit.aim(e.at, normalize(e.ahead + right * ((x * 2 - 1) * tall * aspect) + up * ((1 - y * 2) * tall)));
}

bool Cabin::click(Sim& sim, const Cockpit::Spot& s) {
    if (!sitting_ || s.kind == Cockpit::Spot::Nothing) return false;
    const bool done = cockpit.click(sim, s);
    const Mount& m = s.kind == Cockpit::Spot::Knob ? kKnobs[size_t(s.index)].mount : kDisplayAt[size_t(s.index)];
    const bool handle = s.kind == Cockpit::Spot::Knob && kKnobs[size_t(s.index)].kind == KnobInfo::Handle;
    if (std::abs(s.where.x - kSeats[size_t(seat_)].x) < 0.62) reach(seat_, s.where, m.rot.rotate({0, 0, 1}), handle, 0.7);
    return done;
}

void Cabin::build(const Sim& sim, double blend, Frame& f) {
    const Pose room = pose(sim, blend);
    Interior& in = f.inside;
    in.on = true;
    in.pos = room.pos;
    in.rot = room.rot;
    in.screens = screens_.texture.id;
    in.alarm = alarm_;
    in.lamps = lamps_;
    in.plasma = plasma_;
    for (int i = 0; i < kDisplays; ++i) {
        const Mount& m = kDisplayAt[size_t(i)];
        in.screen[i] = {m.at, m.rot.rotate({kDisplayW, 0, 0}), m.rot.rotate({0, kDisplayH, 0}), cockpit.lit(sim.panel(), i) ? lerp(Vec3{0.36, 0.50, 0.62}, Vec3{0.62, 0.42, 0.38}, alarm_) : Vec3{}};
    }
    cockpit.dress(room_, sim);
    room_.build(in);
    const Vec3 top = toyAt_ + toyTurn_.rotate({0, 0.058, 0}), up = kHook - top;
    in.items.push_back({&room_.toy, toyAt_, toyTurn_, 0, true});
    in.items.push_back({&room_.thread, top, lookAlong(normalize(up), anyPerpendicular(normalize(up))), 0, false});
    in.items.back().stretch = float(length(up));
    for (int i = 0; i < CrewModels::kPeople; ++i) people_.add(crew_[size_t(i)], i, rattle_, sitting_ && i == seat_, in);

    // Smoke and spray stay outside
    std::erase_if(f.puffs, [&](const Puff& p) { return length(p.pos - f.view.pos) < 3.5 + p.size + length(p.streak); });

    // The sharp shadow map only has to cover the room
    f.shadowCentre = room.pos + room.rot.rotate({0, 0, -0.85});
    f.shadowRadius = 2.7;
}

// ---- On the screen ------------------------------------------------------------------------------------------

void Cabin::drawScreens(Hud& hud, const Sim& sim, const Autopilot& pilot, const Player::Guide* guide, Texture2D feed) {
    if (!available(sim) || (printed_ && !cockpit.due(clock_))) return;
    const int w = hud.width, h = hud.height;
    hud.width = 1920; hud.height = 1080;                    // so that text sizes are in pixels
    BeginTextureMode(screens_);
    if (!printed_) { ClearBackground(BLACK); room_.drawWords(hud, logo_); printed_ = true; }
    cockpit.draw(hud, sim, pilot, guide, feed, logo_);
    EndTextureMode();
    GenTextureMipmaps(&screens_.texture);
    hud.width = w; hud.height = h;
}

void Cabin::drawSeat(Hud& hud, const Sim& sim, Vector2 mouse, bool pointer) const {
    const float u = float(hud.height) / 1080.0f, w = float(hud.width), h = float(hud.height);
    // Whose seat this is, for a moment
    const float a = float(1 - smoothstep(5, 7, clock_ - satDown_));
    if (a > 0 && !speaking()) {
        const std::string who = std::string(kRoles[seat_]) + "'S SEAT";
        hud.text(who, w / 2, h - 118 * u, 40, Fade(kInk, a), true, 0.5f);
        hud.text("Click screens and switches.  Drag to look.  Right-click to lean in.  Wheel zooms.  K for the next seat. V to go outside", w / 2, h - 68 * u, 26, Fade(kDim, a), false, 0.5f);
    }
    const std::string s = pointer ? cockpit.hint(sim, cockpit.hovered()) : "";
    if (s.empty()) return;
    const float wide = MeasureTextEx(hud.font(true), s.c_str(), 26 * u, 0.78f * u).x + 28 * u, x = clamp(mouse.x + 22 * u, 8 * u, w - wide - 8 * u), y = std::min(mouse.y + 26 * u, h - 50 * u);
    DrawRectangleRounded({x, y, wide, 40 * u}, 0.18f, 6, Fade(Color{8, 12, 18, 255}, 0.88f));
    hud.text(s, x + 14 * u, y + 6 * u, 26, kInk, true);
}

void Cabin::drawTalk(Hud& hud) const {
    const float u = float(hud.height) / 1080.0f, w = float(hud.width);
    const Line* l = speaking();
    if (!l) return;
    const float a = float(clamp(std::min((clock_ - l->start) / 0.12, (l->end - clock_) / 0.25), 0, 1));
    const Color who = l->who == Salvus ? kAi : l->who == Commander ? Color{255, 206, 96, 255} : Color{150, 226, 184, 255};
    const float wide = 1120 * u, tall = hud.paragraph(l->text, 0, 0, 36, wide, BLANK, true), y = float(hud.height) - (sitting_ ? 34 : inCharge == Flier::You ? 400 : 236) * u - tall;
    DrawRectangleRounded({w / 2 - wide / 2 - 28 * u, y - 44 * u, wide + 56 * u, tall + 60 * u}, 0.10f, 8, Fade(Color{8, 12, 18, 255}, 0.70f * a));
    hud.text(kRoles[l->who], w / 2, y - 36 * u, 24, Fade(who, a), true, 0.5f);
    hud.paragraph(l->text, w / 2, y - 4 * u, 36, wide, Fade(kInk, a), true, 0.5f);
}

}  // namespace salvus
