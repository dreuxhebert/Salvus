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

    // Not wired up yet: these do nothing until each flap and jet exists as its own part.
    std::array<double, 4> flaps{};        // -1..1 of full travel: aft left, aft right, front left, front right
    std::array<bool, 12> shipJets{};      // 4 pods of 3
    std::array<bool, 12> capsuleJets{};
    std::array<bool, 4> shipPodClosed{}, capsulePodClosed{};  // for now a stage's pods only close all together

    // One-shot. Holding them true is harmless.
    std::array<bool, 5> chutes{};         // 0-1 drogues, 2-4 mains
    bool boosterPurge = false, shipPurge = false;  // not wired up yet
    bool separateStage = false, separateCapsule = false, legs = false;
    bool dumpPropellant = false;          // valve, open while true

    // Stand-in for the flaps and jets above, filled in by the mixer only: one combined
    // twist per vehicle, and tilting escape engines. Goes away once they are separate parts.
    struct Lumped {
        bool on = false;
        Vec3 torque[2];                   // N m wanted in total, by Seat
        std::array<double, 4> escapeTiltX{}, escapeTiltZ{};
    } lumped;
};

struct EngineGauge { double chamberPressure = 0; bool running = false, failed = false; };  // 0..1 of rated; failed = its own computer shut it down
struct TankGauge { double level = 0, pressure = 0; };                      // 0..1, Pa
struct Gauges {
    std::array<EngineGauge, 9> booster{};
    std::array<EngineGauge, 3> shipMain{};
    std::array<EngineGauge, 4> shipBackup{};
    std::array<TankGauge, 2> boosterTanks{}, shipTanks{};                  // oxygen, methane
    double boosterBayTemp = 288, shipBayTemp = 288;                        // K
    double cabinPressure = 1;                                              // 1 = full
    // Position, velocity, attitude and spin stay on Body until gauge noise is added.
};

}  // namespace salvus
