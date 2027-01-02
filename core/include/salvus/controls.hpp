// Every part of the rocket a pilot can command, and what the gauges say back.
#pragma once
#include <array>
#include "salvus/math.hpp"

namespace salvus {

struct EngineControl {
    double throttle = 0;              // 0 = off, else clamped to [minThrottle, 1]
    double gimbalX = 0, gimbalZ = 0;  // rad wanted, clamped to the engine's limit
};

struct Controls {
    // Same order as Module::engines. A part that is broken or gone ignores its command.
    std::array<EngineControl, 9> booster{};
    std::array<EngineControl, 3> shipMain{};
    std::array<EngineControl, 4> shipBackup{};
    std::array<double, 8> escape{};       // throttle only; pairs are 0-1, 2-3, 4-5, 6-7

    std::array<double, 4> flaps{};        // -1 folded back .. 1 spread out: aft left, aft right, front left, front right
    std::array<double, 4> vanes{};        // -1..1, steering fins of a booster on its way home
    std::array<bool, 12> boosterJets{};   // its cold gas thrusters
    std::array<bool, 20> shipJets{};      // 4 pods of 3 that turn the ship, then ahead and back for each pod
    std::array<bool, 12> capsuleJets{};
    std::array<bool, 4> shipPodClosed{}, capsulePodClosed{};  // fuel valve per pod: a closed pod is dead, stuck jets included

    // One-shot. Holding them true is harmless.
    std::array<bool, 5> chutes{};         // 0-1 drogues, 2-4 mains
    bool boosterPurge = false, shipPurge = false;
    bool separateStage = false, separateCapsule = false, legs = false;
    bool dumpPropellant = false;          // valve, open while true
};

struct EngineGauge { double chamberPressure = 0; bool running = false, failed = false; };  // 0..1 of rated; failed = its own computer shut it down
struct TankGauge { double level = 0, pressure = 0; };                      // 0..1, Pa
struct Gauges {
    std::array<EngineGauge, 9> booster{};
    std::array<EngineGauge, 3> shipMain{};
    std::array<EngineGauge, 4> shipBackup{};
    std::array<EngineGauge, 8> escape{};
    std::array<double, 4> flaps{};                                         // where each flap really is, -1..1
    std::array<double, 4> vanes{};
    std::array<bool, 20> shipJets{}, capsuleJets{}, boosterJets{};                        // really firing, commanded or not
    std::array<TankGauge, 2> boosterTanks{}, shipTanks{};                  // oxygen, methane
    double boosterBayTemp = 288, shipBayTemp = 288;                        // K
    double cabinPressure = 1;                                              // 1 = full
    // Position, velocity, attitude and spin stay on Body until gauge noise is added.
};

}  // namespace salvus
