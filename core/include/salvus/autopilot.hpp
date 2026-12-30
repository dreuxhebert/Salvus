// The hand-written pilot. It flies the mission and reacts to failures with fixed
// rules. It is not the AI: it is the opponent the AI will have to beat, and it
// drives the sim through exactly the same Command struct an AI would use.
#pragma once
#include "salvus/sim.hpp"

namespace salvus {

enum class Phase {
    Countdown, Ascent, ShipBurn,
    // To the station and away again: circling below to catch up, the burns that raise the orbit to it,
    // the last kilometres, waiting at a hold point, straight in along the port's axis
    Phasing, Rendezvous, Approach, Hold, FinalApproach, Docked, Undocking, Departing,
    Orbit, Deorbit, Return, Entry, Landing, Down, Lost
};
const char* name(Phase p);

enum class CapsulePhase { Attached, Escape, Coast, Deorbit, Drogues, Mains, Down };
const char* name(CapsulePhase p);

// What to do about a wounded booster. Judge decides from the gauges. The others always do
// the same thing, so the choices can be compared. CarryOn is a pilot who never reacts.
// After a hit in orbit: Escape leaves in the capsule at the first alarm, SplitNow heads down in
// the ship at the first alarm, and HoldThenSplit works the book but always waits for the base.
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

// The next burn, as the flight computer worked it out and the crew reads it back.
struct Burn {
    std::string name;           // empty: none planned
    double time = 0;            // mission seconds of the start
    double wanted = 0, done = 0;    // m/s
    Vec3 direction;             // inertial
    bool engines = false;       // the ship's engines, else the steering jets
    bool burning = false, over = false;
};

// Points where nobody goes on without a go. Decided here from the panel; radio and screens only tell it.
enum class Gate { Rendezvous, Approach, KeepOut, Docking, Hatch, Undock, Deorbit };
const char* name(Gate g);
struct Poll {
    Gate gate{};
    double asked = 0, answered = -1;    // mission seconds, answered < 0 while everybody thinks
    bool go = false;
    std::string reason;                 // in words, from readings only
};

// What the hands on the sticks do right now, -1..1 along the pilot's own right, up and ahead.
struct Sticks {
    Vec3 push;                  // left hand: slide right, up, ahead
    Vec3 turn;                  // right hand: pitch up, yaw right, roll clockwise
    bool byHand = false;        // the pilot flies, not the computer
};

// Where the ship should be brought to near the station, as the port sees it: x right, y up, z out in front.
struct Goal {
    bool on = false;
    Vec3 at;
    double within = 0, slower = 0;      // m and m/s that count as there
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
    double flipHeight() const { return flipHeight_; }   // where the landing burn begins, m
    bool diverted() const { return divert_; }   // comes down away from the base
    const Burn& burn() const { return burn_; }
    const std::vector<Poll>& polls() const { return polls_; }   // oldest first
    const Sticks& sticks() const { return sticks_; }
    void show(const Sticks& hands) { sticks_ = hands; }         // while a person flies: what their hands do
    const Goal& goal() const { return goal_; }
    const Vec3& burnLeft() const { return trip_.left; }         // m/s of burn() still to come, inertial
    // What comes after the work that is due now, as far as anybody can tell, soonest first
    struct Later { double time = 0; std::string title; };
    std::vector<Later> outlook(const Sim& sim) const;
    double undockAt() const { return trip_.undockAt; }          // mission seconds, huge until that is planned
    bool fitForHome(const Sim& sim, const Body& b, std::string& why) const;     // would the ship bring everybody home and land?
    Verdict explain(const Sim& sim) const;      // once the flight is over

    Plan plan = Plan::Judge;                    // kept by reset()
    bool shareWork = false;             // while a person flies, the crew still does the checklists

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
    void aimEntry(const Sim& sim, const Body& b, double t);
    void decide(const Sim& sim, const std::string& text);
    void catchUp(const Sim& sim);              // make the phase fit what the rocket is really doing
    // To the station, in rendezvous.cpp. The crew knows where both ships are the way real ones do, from
    // satellite navigation. From the last kilometre on it flies by what the docking sensors say.
    enum class Leg {
        WaitBoost, Climb, WaitTransfer, Transfer, WaitApproach, Approach,       // burns and the coasts between them
        Below, Around, Ahead, In, Short, Last, BackOut,                         // hold points and the ways between them
        Secure, Visit, Leave, Clear, Free                                       // docked, and away again
    };
    struct Trip {
        Leg leg = Leg::WaitBoost;
        double since = 0;                  // mission seconds this leg began
        double arrive = 0;                 // when the coast ends
        Vec3 left;                         // m/s the burn still has to give, inertial
        bool corrected = false, planned = false;
        double nextPlan = 0, cutAt = 0;
        double nextStick = 0;              // when the pilot looks at the gauges again
        Vec3 pulse, pulseEnd;              // m/s^2 along the ship's axes, and until when for each
        double steadyFor = 0;
        int tries = 0;
        double undockAt = 1e18;
        bool toldWait = false;
        double nextLook = 0;               // when they weigh it up again
        double unfit = 0;                  // s the ship has not been fit to go near the station
        double settledAt = -1;             // when they last talked about what is broken, and went on
    };
    static constexpr double kGoHome = 2.1 * 3600;       // s from undocking to the pass over the base
    struct Near { Vec3 pos, vel; };        // m along the orbit, up, to the right, measured from the station round the planet
    static Near nearStation(const Station& s, const Vec3& pos, const Vec3& vel);
    void flyStation(Sim& sim, const Body& b, Command& c);
    void go(const Sim& sim, Leg leg, Phase phase);
    void planBurn(Sim& sim, const Body& b, const std::string& name, double when, const Vec3& speed, bool firm = true);     // `firm`: control reads it up
    bool flyBurn(Sim& sim, const Body& b, Command& c);
    void enterBurn(Sim& sim);                                  // the crew types it in, checks it and lets it start
    void planHome(Sim& sim, const Body& b);                    // the deorbit burn that ends at the base
    Vec3 aimAt(const Sim& sim, Vec3 pos, Vec3 vel, double t, double arrive, const Vec3& target, Vec3* speedThere = nullptr) const;
    void planBoost(Sim& sim, const Body& b);
    void slide(const Sim& sim, const Body& b, Command& c, const Vec3& wanted, bool byHand);
    // Is it still wise? In choices.cpp
    void judgeStation(Sim& sim, const Body& b, Command& c);
    void judgeVisit(Sim& sim);
    int lastOnes(const Sim& sim, std::string& what) const;     // how many things have no spare left
    double dockAt(const Sim& sim) const;                       // mission seconds of the first touch, if all goes well
    void depart(Sim& sim, const Body& b);
    void burnMissed(Sim& sim, const Trip& before, Phase phase);
    void turnBack(Sim& sim, const Body& b, const std::string& why);
    bool travelling() const { return phase_ >= Phase::Phasing && phase_ <= Phase::Departing; }
    bool circling() const { return travelling() || phase_ == Phase::Orbit; }
    bool atPort() const { return phase_ == Phase::Docked || phase_ == Phase::Undocking; }
    int ask(const Sim& sim, Gate g);       // 1 go, 0 still waiting for the answer, -1 no go
    bool fit(const Sim& sim, Gate g, std::string& why) const;
    bool portDoubt(const Sim& sim) const;
    void secure(Sim& sim);
    double asideAt(const Body& b, double t) const;
    double passHome(const Body& b, double next, double descent) const;
    double nextPass(const Sim& sim, double from, double* aside = nullptr) const;

    // Trouble in orbit, in procedures.cpp. The crew reads the panel, works through the book step by
    // step like people do, and works out how long everything lasts. It never sees a cause.
    struct Job { AlarmId id; int step = 0; double ready = 0; bool asked = false; int listened = 0; };
    void workThePanel(Sim& sim);
    static int loudest(const Panel& p);
    // The timeline, in timeline.cpp
    void keepTime(Sim& sim);               // control: what is due when
    void workDuties(Sim& sim);             // the crew: do it
    const Duty* duty(const Sim& sim, Work w) const;            // the last one of its kind
    bool undone(const Sim& sim, Work w) const;
    void judgeOrbit(Sim& sim, const Body& b, Command& c);
    bool answer(const Sim& sim, Ask a) const;
    // Mission seconds by which the crew must be on the way down, or safe on the station
    double lastsUntil(const Sim& sim, std::string& what, bool toStation = false) const;
    struct Pass { Impact hit; double miss = 0, start = 1e18; };     // a burn now, how far it falls short of the base, when to burn instead
    Pass lookHome(const Sim& sim, const Body& b, double t) const;
    Vec3 siteUp() const;
    Verdict explainStrike(const Sim& sim) const;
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

    // Where it comes down: the base, or land under the path when there is no time to wait for that
    Vec3 site_ = planet::kLandingSite;
    double flipHeight_ = 700;
    bool waited_ = false;               // close to the ground, until the ship stopped sliding
    bool divert_ = false;
    double homeAt_ = 1e18;             // mission seconds of the next chance to head for the base
    bool hands_ = true;                // may press switches. False while a person flies
    bool flying_ = true;               // has the sticks and the flight computer. False while a person flies
    std::array<int, size_t(Work::Count)> posted_{};    // the last duty of each kind, 0 none yet
    Leg wasLeg_ = Leg::WaitBoost;
    double nextRound_ = 1e18;
    int round_ = 0;
    double typeAt_ = 0;                // when the crew gets round to entering the burn
    std::vector<Job> jobs_;
    std::array<double, size_t(AlarmId::Count)> workedAt_{};
    double busyUntil_ = 0;             // reading and pressing takes time
    double uneasy_ = -1;               // when they first knew that something is wrong
    AlarmId firstAlarm_ = AlarmId::Count;
    int nextCheck_ = 0;
    double sorted_ = -1;               // the last comparison of sensors they acted on
    double heldAt_ = 0, pickedAt_ = 0; // when the nose last was where it should be, and when they last picked a gyro
    double starsAt_ = -1e9;            // a look at the stars, to compare the gyros with
    Quat stars_;
    double nextJudge_ = 0;
    Switch trial_ = Switch::Count;     // the thruster group that is shut to see whether it was the one
    std::string shortOf_;              // what runs out first, once they have said so

    Trip trip_;
    Burn burn_;
    std::vector<Poll> polls_;
    Sticks sticks_;
    Goal goal_;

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
