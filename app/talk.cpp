#include "talk.hpp"

#include <algorithm>
#include <cstdio>

namespace salvus {
namespace {
using V = Voice;
constexpr size_t kRemember = 40;

std::string print(const char* f, double a) { char b[160]; std::snprintf(b, sizeof b, f, a); return b; }
std::string print(const char* f, double a, double c) { char b[160]; std::snprintf(b, sizeof b, f, a, c); return b; }
std::string count(int n) { static const char* const w[] = {"No", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"}; return w[std::clamp(n, 0, 9)]; }

// Reading an alarm out loud: who does it, and in which words. Only what the display says.
struct Spoken { V who; const char* text; int read; };
Spoken spoken(AlarmId id) {
    const auto r = [](Read x) { return int(x); };
    switch (id) {
        case AlarmId::Fire: return {V::Engineer, "Engine bay is hot. %.0f degrees.", r(Read::ShipBayTemp)};
        case AlarmId::CabinFalling: return {V::Specialist, "Cabin pressure is falling. %.1f.", r(Read::CabinPressure)};
        case AlarmId::CabinLow: return {V::Specialist, "Cabin pressure is low! %.0f.", r(Read::CabinPressure)};
        case AlarmId::AirSupplyFalling: return {V::Specialist, "Air supply is down to %.0f kilos.", r(Read::AirSupply)};
        case AlarmId::AirFlowHigh: return {V::Specialist, "We're using too much air. Why?", -1};
        case AlarmId::SuitLow: return {V::Specialist, "Suit oxygen, %.0f minutes left.", r(Read::SuitOxygen)};
        case AlarmId::CabinHot: return {V::Specialist, "It's getting hot in here. %.0f degrees.", r(Read::CabinTemp)};
        case AlarmId::ShipOxygenFalling: return {V::Pilot, "Oxygen is going down. %.1f percent.", r(Read::ShipOxygen)};
        case AlarmId::ShipMethaneFalling: return {V::Pilot, "Methane is going down. %.1f percent.", r(Read::ShipMethane)};
        case AlarmId::ShipOxygenPressure: return {V::Pilot, "Oxygen tank pressure is low. %.0f.", r(Read::ShipOxygenPressure)};
        case AlarmId::ShipMethanePressure: return {V::Pilot, "Methane tank pressure is low. %.0f.", r(Read::ShipMethanePressure)};
        case AlarmId::BoosterOxygen: return {V::Pilot, "Booster oxygen, %.0f percent.", r(Read::BoosterOxygen)};
        case AlarmId::BoosterEngine: return {V::Pilot, "We lost a booster engine.", -1};
        case AlarmId::EngineFailed: return {V::Pilot, "Engine failure light.", -1};
        case AlarmId::BusA: return {V::Engineer, "Bus A is dropping. %.1f volts.", r(Read::VoltsA)};
        case AlarmId::BusB: return {V::Engineer, "Bus B is dropping. %.1f volts.", r(Read::VoltsB)};
        case AlarmId::BatteryLow: return {V::Engineer, "Capsule battery, %.0f percent.", r(Read::Battery)};
        case AlarmId::Computer1: return {V::Engineer, "Computer one just dropped out.", -1};
        case AlarmId::Computer2: return {V::Engineer, "Computer two just dropped out.", -1};
        case AlarmId::Computer3: return {V::Engineer, "The backup computer is out.", -1};
        case AlarmId::NoComputer: return {V::Commander, "No computers. Nobody is flying this thing.", -1};
        case AlarmId::CoolantAFalling: return {V::Engineer, "Loop A coolant is falling. %.0f percent.", r(Read::CoolantA)};
        case AlarmId::CoolantBFalling: return {V::Engineer, "Loop B coolant is falling. %.0f percent.", r(Read::CoolantB)};
        case AlarmId::ElectronicsHot: return {V::Engineer, "Electronics are heating up. %.0f degrees.", r(Read::BayElectronics)};
        case AlarmId::SpinHigh: return {V::Pilot, "We're spinning.", -1};
        case AlarmId::SpinCreeping: return {V::Pilot, "Something keeps turning us.", -1};
        case AlarmId::ThrusterFuelFalling: return {V::Pilot, "Thruster fuel is going down. %.0f percent.", r(Read::ThrusterFuel)};
        case AlarmId::SensorsDisagree: return {V::Engineer, "Two sensors don't agree. Which one is right?", -1};
        case AlarmId::SignalLost: return {V::Engineer, "I just lost some readings.", -1};
        case AlarmId::ShieldHot: return {V::Specialist, "It's hot behind the heat shield. %.0f degrees.", r(Read::ShieldTemp)};
        case AlarmId::ChuteCircuit: return {V::Specialist, "I have a parachute circuit light.", -1};
        case AlarmId::StageStuck: return {V::Pilot, "The stages didn't split!", -1};
        default: break;
    }
    return {V::Commander, "New alarm.", -1};
}

// The same alarm in the words of a report to the ground
const char* reported(AlarmId id) {
    switch (id) {
        case AlarmId::Fire: return "The engine bay reads hot.";
        case AlarmId::CabinFalling: case AlarmId::CabinLow: return "We're losing cabin pressure.";
        case AlarmId::AirSupplyFalling: return "Our air supply is going down.";
        case AlarmId::AirFlowHigh: return "The cabin is using too much air.";
        case AlarmId::SuitLow: return "Suit oxygen is getting low.";
        case AlarmId::CabinHot: return "The cabin is heating up.";
        case AlarmId::ShipOxygenFalling: return "We're losing oxygen from the main tank.";
        case AlarmId::ShipMethaneFalling: return "We're losing methane.";
        case AlarmId::ShipOxygenPressure: case AlarmId::ShipMethanePressure: return "Tank pressure is low.";
        case AlarmId::EngineFailed: return "We have an engine failure light.";
        case AlarmId::BusA: return "Power bus A is dropping.";
        case AlarmId::BusB: return "Power bus B is dropping.";
        case AlarmId::BatteryLow: return "The capsule battery is low.";
        case AlarmId::Computer1: case AlarmId::Computer2: case AlarmId::Computer3: return "We lost a computer.";
        case AlarmId::NoComputer: return "All computers are down.";
        case AlarmId::CoolantAFalling: case AlarmId::CoolantBFalling: return "We're losing coolant.";
        case AlarmId::ElectronicsHot: return "The electronics are running hot.";
        case AlarmId::SpinHigh: return "We're spinning.";
        case AlarmId::SpinCreeping: return "Something keeps turning the ship.";
        case AlarmId::ThrusterFuelFalling: return "Thruster fuel is going down.";
        case AlarmId::SensorsDisagree: return "We have two sensors that don't agree.";
        case AlarmId::SignalLost: return "We lost several readings at once.";
        case AlarmId::ShieldHot: return "It's getting hot behind the heat shield.";
        case AlarmId::ChuteCircuit: return "We have a parachute circuit light.";
        default: return "We have a new alarm.";
    }
}
}  // namespace

const char* name(Voice v) {
    static const char* const names[] = {"COMMANDER", "PILOT", "ENGINEER", "SPECIALIST", "SALVUS", "MISSION CONTROL", "STATION"};
    return names[size_t(v) % std::size(names)];
}

// ---- Taking turns ---------------------------------------------------------------------------------

void Talk::reset() { *this = Talk{}; }

// Different words for the same thing, never the same twice in a row
std::string Talk::pick(std::initializer_list<const char*> words) { return *(words.begin() + picks_++ % int(words.size())); }

// Conversations wait their turn. A heavy one pushes aside everything that is not as important.
void Talk::talk(std::vector<Turn> turns, int weight, double patience) {
    const bool speaking = !queue_.empty() && queue_.front().line.start >= 0;
    if (weight < 1 && !queue_.empty()) return;                 // small talk only when it is quiet
    if (weight > 1) {
        for (size_t i = queue_.size(); i-- > (speaking ? 1u : 0u);) if (queue_[i].weight < weight) queue_.erase(queue_.begin() + long(i));
        if (speaking && queue_.front().weight < weight) queue_.front().line.end = std::min(queue_.front().line.end, clock_ + 0.1);
    }
    if (queue_.size() > 7) return;
    const int talk = nextTalk_++;
    for (Turn& t : turns) {
        if (!aboard(t.who)) t.radio = true;
        const double gap = t.gap >= 0 ? t.gap : &t == turns.data() ? 0.2 : t.radio ? 1.1 : 0.3;        // the signal goes by way of a satellite
        Line l{t.who, std::move(t.text), t.radio};
        l.end = 1.1 + 0.050 * double(l.text.size());           // a length until it starts
        queue_.push_back({std::move(l), gap, weight, talk, now_ + patience});
    }
}

const Talk::Line* Talk::speaking() const {
    return !queue_.empty() && queue_.front().line.start >= 0 && clock_ >= queue_.front().line.start ? &queue_.front().line : nullptr;
}

void Talk::update(const Sim& sim, const Autopilot& pilot, Flier inCharge, double dt) {
    clock_ += dt;
    now_ = sim.time();
    link(sim, dt);
    const bool late = lastTime_ < 0 && now_ > 3;               // joining in the middle of a flight
    listenIn(sim, pilot, inCharge);
    if (late) queue_.clear();
    lastTime_ = now_;

    if (!queue_.empty() && queue_.front().line.start >= 0 && clock_ > queue_.front().line.end) {
        const int talk = queue_.front().talk;
        queue_.pop_front();
        quietSince_ = clock_;
        for (Queued& q : queue_) if (q.talk == talk) q.expires = 1e18;             // once begun, a conversation is finished
    }
    while (!queue_.empty() && queue_.front().line.start < 0 && (now_ > queue_.front().expires || (queue_.front().line.radio && !linked_))) queue_.pop_front();
    if (!queue_.empty() && queue_.front().line.start < 0) {
        Queued& q = queue_.front();
        q.line.start = std::max(clock_, quietSince_) + q.gap;
        q.line.end += q.line.start;
        q.line.id = nextId_++;
        q.line.time = now_;
        if (q.line.radio) { heard_.push_back(q.line); if (heard_.size() > kRemember) heard_.pop_front(); }
    }
}

void Talk::link(const Sim& sim, double dt) {
    const Body* home = sim.crewBody();
    double want = home ? 1 - smoothstep(90000, 220000, home->heatFlux) : 0;       // glowing air lets no signal through
    const Panel& p = sim.panel();
    const bool power = p.powered(0) || p.powered(1) || !p.ship() || (p.isOn(Switch::CapsuleBattery) && p.reading(Read::Battery).value > 1);
    if (!power) want = 0;
    signal_ += (want - signal_) * (1 - std::exp(-dt * 2));
    const bool was = linked_;
    linked_ = linked_ ? want > 0.15 : want > 0.6;
    if (was && !linked_) lostAt_ = now_;
}

void Talk::listenIn(const Sim& sim, const Autopilot& pilot, Flier inCharge) {
    const Body* home = sim.crewBody();
    if (!home || home->status == BodyStatus::Destroyed || sim.outcome().crewHealth <= 0.05 || sim.outcome().crew == CrewFate::Lost) {
        // Nobody answers any more
        for (size_t i = queue_.size(); i-- > 0;) if (aboard(queue_[i].line.who)) queue_.erase(queue_.begin() + long(i));
        if (known_.unanswered == 0) { known_.unanswered = 1; lostAt_ = clock_; }
        linked_ = true;
        if (known_.unanswered < 4 && clock_ - lostAt_ > 5 + 9 * (known_.unanswered - 1)) {
            ++known_.unanswered;
            call(V::Control, known_.unanswered == 2 ? "Salvus, Control. We lost your signal. Do you read?" : known_.unanswered == 3 ? "Salvus, Control. Comm check." : "Salvus, Control.");
        }
        return;
    }
    cabin(sim, pilot, inCharge == Flier::Salvus, inCharge == Flier::You);
    if (sim.scenario().strike) {            // the finished mission. The older ones have no radio
        ascent(sim, pilot);
        trouble(sim, pilot);
        homeward(sim, pilot);
    }
    known_.phase = pilot.phase();
    known_.capsule = pilot.capsulePhase();
}

// ---- Among the crew -----------------------------------------------------------------------------------

void Talk::cabin(const Sim& sim, const Autopilot& pilot, bool ai, bool byHand) {
    const double t = now_;
    const Panel& panel = sim.panel();
    const Emergency& e = pilot.emergency();
    const Body* home = sim.crewBody();
    const Body* stack = sim.stack();
    const bool onShip = home == stack;                     // the capsule still sits on the ship

    for (; known_.events < sim.events().size(); ++known_.events) {
        const Event& v = sim.events()[known_.events];
        if (v.secret || v.time < t - 3) continue;          // nobody on board knows about those
        if (v.type == EventType::Liftoff) { say(V::Commander, "Liftoff."); known_.liftoff = v.time; }
        if (v.type == EventType::ChuteTorn && !onShip) say(V::Engineer, "A parachute just tore!");
        if (v.type == EventType::StagingFailed) say(V::Pilot, "The booster is still attached!", 2);
    }
    if (panel.jolt() >= 0 && panel.jolt() != known_.jolt) {
        known_.jolt = panel.jolt();
        if (t - known_.jolt < 3) {
            const bool hard = panel.joltSize() > 0.5;
            talk({{hard ? V::Pilot : V::Specialist, false, hard ? "What was that?!" : "Did you hear that?"},
                  {V::Commander, false, hard ? "I felt it. Check your screens." : "Something knocked. Check your screens."}}, 2);
            if (sim.scenario().strike) {
                const bool alarmed = !panel.alarms().empty();
                talk({{V::Commander, true, hard ? "Control, Salvus. Something just shook the ship. Do you see anything?" : "Control, Salvus. We heard a knock on the hull. Do you see anything?"},
                      {V::Control, true, alarmed ? "Salvus, Control. We see an alarm, but not what caused it. Read us your screens." : "Salvus, Control. Nothing on our side yet. Keep watching your numbers, we do the same."}});
            }
        }
    }
    if (onShip && stack->has(ModuleKind::Booster)) {
        // Reading the gauges out loud while the decision is being made
        if (e.active && !known_.emergency) { known_.emergency = true; known_.lost = 0; }
        if (e.active && e.lost > known_.lost) {
            say(V::Pilot, count(e.lost) + (e.lost == 1 ? " engine" : " engines") + " out, " + std::to_string(e.engines) + " still running.");
            known_.lost = e.lost;
        }
        if (e.active && e.fire && !known_.fire) say(V::Engineer, print("Engine bay is hot, %.0f degrees.", e.bayTemp - 273));
        if (e.active && e.leak && !known_.leak) say(V::Specialist, e.emptyIn < 600 ? print("Oxygen is dropping fast. Empty in %.0f seconds.", e.emptyIn) : "Oxygen is dropping faster than it should.");
        if (e.active && e.lift < 1 && !known_.weak) { known_.weak = true; say(V::Pilot, "We can't hold our own weight."); }
        if (e.active && e.choice == Plan::Judge && !known_.thinking && t - e.start > 1.2) {
            known_.thinking = true;
            if (ai) say(V::Specialist, "What do we do, Salvus?"); else say(V::Commander, "Everyone keep reading. I need the numbers.");
        }
        if (known_.fire && !e.fire && e.active) say(V::Engineer, "The bay is cooling down.");
        if (e.active && e.thinAir && !known_.thin && e.choice == Plan::HoldThenSplit) { known_.thin = true; say(V::Pilot, "The air is thin enough now."); }
        known_.fire = e.fire; known_.leak = known_.leak || e.leak;
    } else if (onShip) {
        if (known_.booster && sim.scenario().start == StartPoint::Pad) say(V::Engineer, "We're clear of the booster.");
        known_.booster = false;
        if (pilot.phase() == Phase::Orbit && t - known_.liftoff > 700 && once("view")) say(V::Specialist, "Would you look at that.", 0);
    }
    // New alarms, the worst first. The crew only gets to a few of them; the display has them all.
    for (Level level : {Level::Emergency, Level::Warning, Level::Caution}) for (const Alert& a : panel.alarms()) {
        if (a.level != level || !a.active || known_.alerts[size_t(a.id)] || t - a.since < 0.5) continue;
        known_.alerts[size_t(a.id)] = true;
        if (known_.emergency && e.active && (a.id == AlarmId::Fire || a.id == AlarmId::BoosterEngine || a.id == AlarmId::BoosterOxygen)) continue;   // said above
        const Spoken s = spoken(a.id);
        say(s.who, s.read < 0 ? s.text : print(s.text, panel.reading(a.id == AlarmId::Fire && stack && stack->has(ModuleKind::Booster) ? Read::BoosterBayTemp : Read(s.read)).value), level == Level::Emergency ? 2 : 1);
    }
    if (home->heatFlux > 120000 && once("glow")) say(V::Specialist, "Fire outside the windows. That's just the air.", 0);

    if (pilot.decisionTime() > 0 && pilot.decisionTime() != known_.decision) {
        known_.decision = pilot.decisionTime();
        const bool fresh = t - known_.decision < 5;
        if (fresh && !byHand) {                            // whoever flies decides for themselves
            std::vector<Turn> turns{{ai ? V::Salvus : V::Commander, false, pilot.decision()}};
            if (ai && (e.active || pilot.capsulePhase() == CapsulePhase::Escape)) turns.push_back({V::Commander, false, "Copy, Salvus."});
            talk(std::move(turns), 2);
        }
    }
    if (const CapsulePhase c = pilot.capsulePhase(); c != known_.capsule) {
        if (c == CapsulePhase::Drogues) say(V::Pilot, "Small parachutes are out.");
        if (c == CapsulePhase::Mains) say(V::Pilot, "Main parachutes open. Hang on.");
    }
    if (home->atRest() && once("down")) {
        talk({{V::Commander, false, "We're down. Is everyone okay?"}, {V::Pilot, false, sim.outcome().crewHealth > 0.9 ? "All good here." : "Bruised, but still here."}}, 2);
        if (sim.scenario().strike) talk({{V::Commander, true, "Control, Salvus. We are on the ground."}, {V::Control, true, "Salvus, Control. Copy, you're down. Welcome home. The recovery team is on its way."}}, 1, 90);
    }
}

// ---- With the ground --------------------------------------------------------------------------------------

void Talk::ascent(const Sim& sim, const Autopilot& pilot) {
    const Panel& p = sim.panel();
    const Body* stack = sim.stack();
    if (!stack || stack != sim.crewBody()) return;
    auto now = [&](Read r) { return p.reading(r).value; };
    const double up = known_.liftoff >= 0 ? now_ - known_.liftoff : -1;
    const bool boosting = stack->has(ModuleKind::Booster), trouble = pilot.emergency().active || !p.alarms().empty();
    if (pilot.phase() == Phase::Countdown && now_ > 0.4 && now_ < 3 && once("go"))
        talk({{V::Control, true, "Salvus, Control. All stations are go. You are go for launch."}, {V::Commander, true, "Go for launch.", 0.5}});
    if (up < 0) return;
    if (boosting && !trouble) {
        if (up > 8 && up < 20 && once("tower")) talk({{V::Control, true, "Salvus, tower clear."}, {V::Commander, true, "Tower clear.", 0.5}});
        if (up > 20 && up < 45 && once("roll")) say(V::Pilot, "She's rolling onto her heading.");
        const double press = now(Read::AirPressure);
        if (press > 27 && once("max")) say(V::Pilot, "Throttling back. Maximum air pressure.");
        if (press < 22 && up > 60 && said_.count("max") && once("past max")) talk({{V::Pilot, false, "Through it. Throttle up."}, {V::Control, true, "Salvus, Control. You are go at throttle up.", 0.8}, {V::Commander, true, "Go at throttle up.", 0.7}});
        if (now(Read::BoosterOxygen) < 12 && up > 60 && once("staging")) talk({{V::Control, true, "Salvus, Control. You are go for staging."}, {V::Commander, true, "Go for staging.", 0.6}});
    }
    if (!boosting && pilot.phase() == Phase::ShipBurn) {
        int lit = 0;
        for (int i = 9; i < 12; ++i) lit += p.engine(i) == State::On;
        if (lit && once("lit")) {
            talk({{V::Pilot, true, "Control, Salvus. Good separation. " + count(lit) + (lit == 1 ? " engine running." : " engines running.")}, {V::Control, true, "Salvus, Control. Copy. We see the same."}});
        }
        if (now(Read::Speed) > 5000 && !trouble && once("trajectory")) talk({{V::Control, true, "Salvus, Control. Your path looks good. Go for orbit."}, {V::Commander, true, "Copy, go for orbit."}});
    }
    if (pilot.phase() == Phase::Orbit && known_.phase == Phase::ShipBurn && once("orbit")) {
        const double low = now(Read::OrbitLow), high = now(Read::OrbitHigh);
        talk({{V::Commander, true, "Control, Salvus. Engines are off. We are in orbit."},
              {V::Control, true, print("Salvus, Control. Copy, engines off. We see an orbit of %.0f by %.0f kilometers.", low, high)},
              {V::Commander, true, "Copy. Same numbers here."}}, 1, 90);
    }
}

void Talk::trouble(const Sim& sim, const Autopilot& pilot) {
    const Panel& p = sim.panel();
    const bool climbing = pilot.phase() <= Phase::ShipBurn;
    if (climbing || sim.crewBody()->atRest()) return;
    // The first alarm is reported at once. Later ones together, not each on its own.
    for (const Alert& a : p.alarms()) {
        const std::string key = "told " + std::to_string(int(a.id));
        if (!a.active || a.level > Level::Caution || now_ - a.since < 5 || said_.count(key)) continue;
        if (now_ - lastReport_ < 40) break;
        lastReport_ = now_;
        // The two cabin alarms are one report, and so on: what sounds the same is not said twice
        for (const Alert& b : p.alarms()) if (std::string(reported(b.id)) == reported(a.id)) once("told " + std::to_string(int(b.id)));
        const Spoken s = spoken(a.id);
        const bool alone = s.read >= 0 && info(Read(s.read)).channels > 1 && p.disagree(Read(s.read));
        const std::string answer = alone ? "Salvus, Control. Copy. Only one of your two sensors says so. Compare them before you touch anything."
                                 : said_.count("first") ? pick({"Salvus, Control. Copy, we see it too.", "Salvus, Control. Understood. Same on our screens.", "Salvus, Control. Copy. We're working on it down here as well."})
                                 : "Salvus, Control. Copy, we see it. We don't know the cause. Go to your checklist.";
        once("first");
        talk({{V::Commander, true, std::string("Control, Salvus. ") + reported(a.id)}, {V::Control, true, answer}}, 1, 60);
        break;
    }
    // What a search or a test found goes down to the ground, in the words of the display
    for (int i = 0; i < int(Check::Count); ++i) {
        const CheckState& c = p.check(Check(i));
        if (!c.done || c.ends == known_.checks[size_t(i)]) continue;
        known_.checks[size_t(i)] = c.ends;
        if (now_ - c.ends > 10 || c.result.empty()) continue;
        talk({{V::Engineer, true, "Control, Salvus. " + c.result}, {V::Control, true, pick({"Salvus, Control. Copy that.", "Salvus, Control. Good, thank you.", "Salvus, Control. Copy, we have it."})}}, 1, 40);
    }
    if (pilot.diverted() && once("divert")) call(V::Control, "Salvus, Control. Copy, you're coming down early. Recovery teams are moving to where you will land.");
}

void Talk::homeward(const Sim& sim, const Autopilot& pilot) {
    const Panel& p = sim.panel();
    const Body* home = sim.crewBody();
    const Phase f = pilot.phase();
    if (f == Phase::Deorbit && known_.phase != f && once("deorbit"))
        talk({{V::Control, true, "Salvus, Control. You are go for the deorbit burn."}, {V::Commander, true, "Go for the deorbit burn. Engines on.", 0.7}});
    if (f == Phase::Entry && known_.phase == Phase::Deorbit && once("burned"))
        talk({{V::Pilot, true, print("Control, Salvus. Burn complete. Low point %.0f.", p.reading(Read::OrbitLow).value)},
              {V::Control, true, "Salvus, Control. Good burn. We will lose you in the heat for some minutes. Talk to you on the other side."}}, 1, 120);
    // Glowing air round the ship: no radio
    if (!linked_ && home->heatFlux > 60000 && once("blackout")) say(V::Commander, "We've lost the radio. That's normal in here.", 0);
    if (linked_ && lostAt_ > 0 && home->heatFlux < 60000 && !home->atRest() && once("back"))
        talk({{V::Control, true, "Salvus, Control. Comm check."}, {V::Commander, true, "Control, Salvus. We hear you. We're through."}, {V::Control, true, "Good to hear your voice, Salvus."}}, 1, 90);
    if (const CapsulePhase c = pilot.capsulePhase(); c != known_.capsule) {
        if (c == CapsulePhase::Escape) call(V::Commander, "Control, Salvus. We are leaving the ship. All four in the capsule.", 2);
        if (c == CapsulePhase::Mains) talk({{V::Commander, true, "Control, Salvus. Main parachutes are open."}, {V::Control, true, "Salvus, Control. We see them. Beautiful."}});
    }
    if (f == Phase::Landing && known_.phase != f && once("landing")) call(V::Pilot, "Control, Salvus. Landing burn.", 1);
}

}  // namespace salvus
