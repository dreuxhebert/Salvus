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

class Autopilot {
public:
    static constexpr double kLaunchTime = 8.0;  // seconds of countdown

    void reset() { *this = Autopilot{}; }
    void update(Sim& sim);  // call once per Sim::step, before it

    Phase phase() const { return phase_; }
    CapsulePhase capsulePhase() const { return capsulePhase_; }
    const std::string& decision() const { return decision_; }  // latest judgement call, in words
    double decisionTime() const { return decisionTime_; }

private:
    void flyStack(Sim& sim, const Body& b, Command& c);
    void flyCapsule(Sim& sim, const Body& b, Command& c);
    void watch(Sim& sim, const Body& b, Command& c);     // decides who to save and how
    void land(const Sim& sim, const Body& b, Command& c);
    void glide(const Sim& sim, const Body& b, Command& c);
    void decide(const Sim& sim, const std::string& text);
    void enter(const Sim& sim, Phase p) { phase_ = p; phaseStart_ = nextPredict_ = sim.time(); }

    Phase phase_ = Phase::Countdown;
    CapsulePhase capsulePhase_ = CapsulePhase::Attached;
    std::string decision_ = "All systems go";
    double decisionTime_ = 0, phaseStart_ = 0, capsuleStart_ = 0;
    double spinning_ = 0;              // seconds out of control
    double nextPredict_ = 0;
    double lastMiss_ = 0;
    Impact impact_;
    Vec3 lift_{1, 0, 0};
    Vec3 approach_;                 // which way the nose points for the flip, chosen on the way down
    Vec3 escapeDir_{0, 1, 0};
    double steer_ = 0;                 // nose tilt during the glide, rad
    bool abandoned_ = false;           // capsule told to leave
    bool urgent_ = false;              // come down now, never mind where
    double holdPitch_ = 0;
};

}  // namespace salvus
