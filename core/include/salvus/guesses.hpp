// Numbers nobody can look up. Each has the value used on a normal flight and the range the true one
// probably lies in, so that an AI can be trained on all of them instead of on one lucky number.
//
//   Scenario s = *findScenario("station");
//   s.vary = true;                              every flight draws its own set from its seed
//   s.guesses[Guess::SprayWidth] = 0.4;         or set one by hand
//
// A number with a source does not belong here. When somebody finds the source for one, take it out.
#pragma once
#include <array>
#include <cstddef>
#include "salvus/math.hpp"

namespace salvus {

enum class Guess {
    // The rocket. The builder will replace the first four by sums over real parts and materials
    DryWeight, BendStrength, SideStrength, HullHeatLimit, LegSpeed,
    EngineEfficiency, EngineStart, ThrottleTime, GimbalRate, EngineWear, SettleTime,
    BareHeat, TileHeat, HeatLeak, SloshDamping, BendRate,
    // Air
    NoseDrag, SideDrag, FlapForce, Gusts,
    // The hit in orbit
    HoleSize, SprayWidth, SprayDepth, TankBurst, SensorUpset,
    // Fire and explosions
    FireToEngine, FireToTanks, BottleWorks, ThrownClear, BlastHarm,
    // People and their machines
    FatalForce, PatchHolds, RightSensor, BatteryLife, ShortedCell, ElectronicsLimit,
    // Knowing where it is, and touching the station
    NavError, PortError, StationHarm,
    // A booster coming home engines first
    EntryPressure,
    Count
};

struct GuessInfo {
    const char* id; const char* unit;                // unit "x": a factor on what the code works out
    double value, low, high;
    const char* about;
};
const GuessInfo& info(Guess g);

struct Guesses {
    std::array<double, size_t(Guess::Count)> value;
    Guesses();                                       // the usual values
    static Guesses draw(uint64_t seed);              // anywhere in the ranges
    double operator[](Guess g) const { return value[size_t(g)]; }
    double& operator[](Guess g) { return value[size_t(g)]; }
};

}  // namespace salvus
