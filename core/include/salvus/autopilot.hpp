// The hand-written pilot. It flies the mission and reacts to failures with fixed
// rules. It is not the AI: it is the opponent the AI will have to beat, and it
// drives the sim through exactly the same Command struct an AI would use.
#pragma once
#include "salvus/sim.hpp"

namespace salvus {

enum class Phase {
    Countdown, Ascent, ShipBurn, Orbit, Deorbit, Return, Entry, Landing, Down, Lost
};
const char* name(Phase p);

enum class CapsulePhase { Attached, Escape, Coast, Deorbit, Drogues, Mains, Down };
const char* name(CapsulePhase p);

// What to do about a wounded booster. Judge decides from the gauges. The others always do
// the same thing, so the choices can be compared. CarryOn is a pilot who never reacts.
enum class Plan { Judge, CarryOn, Escape, HoldThenSplit, SplitNow };
const char* name(Plan p);
bool parsePlan(const std::string& id, Plan& out);  // judge, carry-on, escape, hold or split

// What the pilot has pieced together about a booster in trouble, from the gauges alone.
struct Emergency {
    bool active = false;        // from the first bad reading until the crew or ship is clear
    double start = 0, end = -1; // mission seconds, end < 0 while it lasts
    int engines = 0, lost = 0;  // still good, failed
    bool leak = false, fire = false, purged = false;
    double bayTemp = 288;       // K
    double oxygen = 1;          // tank level, 0..1
    double emptyIn = 1e9;       // s until the tank is dry at this rate
    double lift = 0;            // full push over weight: below 1 it cannot climb
    double air = 0;             // dynamic pressure, Pa
    bool thinAir = false;       // safe to split
    Plan choice = Plan::Judge;  // Judge while still making up its mind
};

struct Decision { double time = 0; std::string text; };

// The ending in words: what decided it, and when.
struct Verdict {
    std::string title, reason;
    std::vector<Decision> moments;  // the turning points, oldest first
};

class Autopilot {
public:
    static constexpr double kThinAir = 1000;    // Pa, below this the stages come apart cleanly
    static constexpr double kLaunchTime = 8.0;  // seconds of countdown

    void reset() { const Plan keep = plan; *this = Autopilot{}; plan = keep; }
    void update(Sim& sim);  // call once per Sim::step, before it
    // The same, while a person flies: works out what it would do now, whatever they did so far.
    // Leaves the sim's commands as they are. update() can take over again at any moment.
    void advise(Sim& sim);
    const Command& advice(Seat seat) const { return advice_[seat]; }
    bool wouldEscape() const { return wouldEscape_; }     // it would have the crew leave the ship
    void record(const Sim& sim, const std::string& text) { decisions_.push_back({sim.time(), text}); }  // what the person did

    Phase phase() const { return phase_; }
    CapsulePhase capsulePhase() const { return capsulePhase_; }
    const std::string& decision() const { return decision_; }  // latest judgement call, in words
    double decisionTime() const { return decisionTime_; }
    const std::vector<Decision>& decisions() const { return decisions_; }
    const Emergency& emergency() const { return emergency_; }
    Verdict explain(const Sim& sim) const;      // once the flight is over

    Plan plan = Plan::Judge;                    // kept by reset()

private:
    void flyStack(Sim& sim, const Body& b, Command& c);
    void flyCapsule(Sim& sim, const Body& b, Command& c);
    void watch(Sim& sim, const Body& b, Command& c);     // decides who to save and how
    void readBooster(const Sim& sim, const Body& b);     // gauges into emergency_
    void endEmergency(const Sim& sim);
    void handleBooster(Sim& sim, const Body& b, Command& c);
    void abandon(const Sim& sim, const Body& b, Command& c, const std::string& why);
    void land(const Sim& sim, const Body& b, Command& c);
    void glide(const Sim& sim, const Body& b, Command& c);
    void aimEntry(const Body& b, double t);
    void decide(const Sim& sim, const std::string& text);
    void catchUp(const Sim& sim);              // make the phase fit what the rocket is really doing
    void enter(const Sim& sim, Phase p) { phase_ = p; phaseStart_ = nextPredict_ = sim.time(); }

    Phase phase_ = Phase::Countdown;
    CapsulePhase capsulePhase_ = CapsulePhase::Attached;
    std::string decision_ = "All systems go";
    double decisionTime_ = 0, phaseStart_ = 0, capsuleStart_ = 0;
    double spinning_ = 0;              // seconds out of control
    double shipHot_ = 0;               // seconds the ship's engine bay has read too hot
    double nextPredict_ = 0;
    double lastMiss_ = 0;
    Impact impact_;
    Vec3 lift_{1, 0, 0};
    Vec3 approach_;                 // which way the nose points for the flip, chosen on the way down
    Vec3 escapeDir_{0, 1, 0};
    double steer_ = 0;                 // nose tilt during the glide, rad
    double entryLift_ = 0.28;          // upward lift, as a share of drag, that should reach the base from orbit
    bool fromOrbit_ = false;           // coming down from orbit, so fast that lift does the steering
    bool abandoned_ = false;           // capsule told to leave
    bool urgent_ = false;              // come down now, never mind where
    double holdPitch_ = 0;

    Command advice_[2];
    bool wouldEscape_ = false;

    std::vector<Decision> decisions_;
    Emergency emergency_;
    double lastLevel_ = -1, drain_ = 0;  // oxygen gauge, and how fast it falls per second
    double excess_ = 0;                  // the part of that the engines do not explain
    double peakTemp_ = 0, purgeTime_ = -1;
    double leakFor_ = 0;                 // seconds the numbers have not added up
    double crewLost_ = -1;               // when, if it happened
    bool cutoff_ = false;                // booster engines told to stop, ready to split
    bool givenUp_ = false;               // the crew is off and nobody flies the rest
    double cutoffTime_ = 0;
};

}  // namespace salvus
