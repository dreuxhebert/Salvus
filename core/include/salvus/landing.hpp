// A damaged booster on its way home. It falls back to the base engines first, steers with four fins, cold gas
// and its engines, and has to stop on its legs. It cannot hover: even one engine at its lowest pushes harder
// than the nearly empty booster weighs.
//
// This is the first thing the AI learns. The same flight can be flown by the AI, by LandingPilot (fixed rules,
// the one to beat) or by both after each other. Everybody reads the same gauges and nobody sees the damage itself.
#pragma once
#include <array>
#include <cstdint>
#include "salvus/sim.hpp"

namespace salvus {

// One flight, drawn from its seed: how it comes in, the wind, every guess, and what is broken. `trouble` is the
// share of flights with damage. About a third of it is there from the start, the rest happens on the way.
Scenario landingScenario(uint64_t seed, double trouble = 0.8);

// What a pilot asks for: where to point the nose, and how hard to push.
struct LandingOrder {
    Vec3 nose{0, 1, 0};        // x east, y up, z south
    double push = 0;           // g, 0 = engines off
};

struct LandingScore {
    bool landed = false;       // on its legs
    double total = 0;          // 0..100
    double standing = 0, onTarget = 0, soft = 0, reusable = 0, crash = 0;     // what it is made of
};

class LandingFlight {
public:
    static constexpr int kActions = 3;             // lean east, lean south, push. Each -1..1
    static constexpr int kObservation = 128;       // gauges only. The last ones are spare, for other rockets later
    static constexpr int kTruth = 48;              // what is really going on: to judge a flight while training, never to fly it
    static constexpr int kStepsEach = 10;          // simulation steps between two decisions: 5 decisions a second

    explicit LandingFlight(uint64_t seed = 1, double trouble = 0.8) { reset(seed, trouble); }
    void reset(uint64_t seed, double trouble = 0.8);
    void act(const float action[kActions]);        // the AI's way in: numbers into an order, then one decision long
    void fly(const LandingOrder& order);           // the same for anybody who thinks in directions
    bool over() const { return sim_.outcome().finished; }

    void observe(float out[kObservation]) const;
    void truth(float out[kTruth]) const;
    double promise() const;                        // -1..0, how good things look right now. Only for hints while learning
    LandingScore score() const;

    const Sim& sim() const { return sim_; }

    // What the flight computer knows, x east, y up, z south from the middle of the landing pad
    struct Known {
        Vec3 pos, vel, air;                        // m, m/s over the ground, and through the air
        Vec3 nose, back;                           // where it points, and the way back along its path
        Vec3 falls;                                // where it would come down without engines
        double height = 0;                         // m from the legs to the ground
        double mass = 0, fuel = 0;                 // kg
        double strongest = 0, weakest = 0;         // N at the ground: all good engines, and the least that flies straight
        double stopPush = 0;                       // g it takes from now on to stop at the ground
        double lost = 0;                           // kg/s that go missing beside what the engines burn
        int engines = 0;                           // that answer
    };
    const Known& known() const { return known_; }
    double mostLean() const;                       // rad off the way back that the hull can take

private:
    void look();
    Sim sim_;
    Known known_;
    std::array<float, kActions> last_{};
    double lastFuel_ = 0;
    bool burning_ = false;
};

// Fixed rules, in the way such landings are usually explained. The opponent.
class LandingPilot {
public:
    LandingOrder decide(const LandingFlight& flight);
private:
    static constexpr double kAirPush = 48000;      // Pa
    bool entry_ = false, slowed_ = false, lit_ = false;
};

// The rules fly until the booster is `from` metres up. Practice for the last part without waiting for the first.
void flyDownTo(LandingFlight& flight, double from);

}  // namespace salvus
