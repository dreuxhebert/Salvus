// The flight deck: everything the people (or the AI) on board can read and touch. It only knows
// what the sensors say. Nothing in here ever names the real cause of a problem.
//
//   sim.panel().reading(Read::CabinPressure)      what the screens show
//   sim.panel().alarms()                          what is ringing, newest first
//   sim.panel().checklist(alarm id)               what the book says to do about it
//   sim.press(Switch::FuelCellA, false, Who::You) turn something off, whoever is flying
//
// The tables behind info() carry names, units, limits and pages, so a screen can draw itself.
#pragma once
#include <array>
#include <string>
#include <vector>
#include "salvus/math.hpp"

namespace salvus {

enum class Page { Flight, Alarms, Engines, Tanks, Power, Cooling, Cabin, Thrusters, Shield, Chutes, Docking, Count };
const char* name(Page p);

// ---- Readings ---------------------------------------------------------------------------

enum class Read {
    // Flight
    Altitude, Speed, ClimbRate, GForce, SpinX, SpinY, SpinZ, OrbitLow, OrbitHigh, AirPressure,
    // Tanks of the stage that is flying, the booster's while it is there
    BoosterOxygen, BoosterMethane, BoosterOxygenPressure, BoosterMethanePressure, BoosterBayTemp,
    ShipOxygen, ShipMethane, ShipOxygenPressure, ShipMethanePressure, ShipBayTemp,
    ThrusterFuel, CapsuleFuel, CapsuleThrusterFuel,
    // Power: two fuel cells, each feeding a bus, and the capsule's own battery
    VoltsA, VoltsB, AmpsA, AmpsB, Battery,
    // Cooling: two loops of coolant that carry the electronics' heat outside
    CoolantA, CoolantB, BayElectronics,
    // Cabin
    CabinPressure, CabinTemp, CabinAirFlow, AirSupply, SuitPressure, SuitOxygen,
    // Skin
    ShieldTemp, HullTemp,
    // Docking: the nose against the station's port. Two sensors, a radar and a laser
    Range, RangeRate, OffsetRight, OffsetUp, AnglePitch, AngleYaw, AngleRoll,
    Count
};
enum class Health { Good, OffScale, Dead };       // Dead: no signal, the value is the last one seen
struct Reading { double value = 0; Health health = Health::Good; };
struct ReadInfo {
    const char* id; const char* label; const char* unit;
    Page page;
    int channels;                                  // separate sensors for the same thing, 1 to 2
    double low, high;                              // ends of the scale
    int digits;                                    // after the point
};
const ReadInfo& info(Read r);

// A part that reports a state instead of a number.
enum class State { Off, On, Starting, Failed, Unknown, NotTested };
const char* name(State s);

// ---- Alarms ------------------------------------------------------------------------------

enum class Level { Emergency, Warning, Caution, Advisory };
enum class AlarmId {
    Fire, CabinFalling, CabinLow,                                            // emergencies
    AirSupplyFalling, AirFlowHigh, SuitLow, CabinHot,
    ShipOxygenFalling, ShipMethaneFalling, ShipOxygenPressure, ShipMethanePressure,
    BoosterOxygen, BoosterEngine, EngineFailed,
    BusA, BusB, BatteryLow, Computer1, Computer2, Computer3, NoComputer,
    CoolantAFalling, CoolantBFalling, ElectronicsHot,
    SpinHigh, SpinCreeping, ThrusterFuelFalling,
    SensorsDisagree, SignalLost, ShieldHot, ChuteCircuit, StageStuck,
    ClosingFast, OffCorridor, NotCaught,                                     // docking
    Count
};
struct Alert {
    AlarmId id{};
    Level level = Level::Caution;
    std::string text;                              // SHORT, IN CAPITALS, a sign and never a cause
    Page page = Page::Alarms;
    double since = 0;                              // mission seconds
    bool active = true;                            // still out of limits; false = it came back by itself
    bool acknowledged = false;
};

// ---- Checklists ----------------------------------------------------------------------------

enum class Switch;
enum class Check;
// What a question asks, for a crew or an AI that works through the book by itself.
enum class Ask {
    None, BothBaysHot, BayHot, BayCooling, BoosterAttached,
    BothCabinFalling, AirFlowHigh, CabinHolds, AirSupplyFalling, MuchAirGoingIn,
    BothOxygenFalling, BothMethaneFalling, TanksFallAlike, EnginesOff, OxygenGasOpen, MethaneGasOpen, OxygenFalling, MethaneFalling,
    TwoMainsWork, Engine1Failed, Engine2Failed, Engine3Failed, Engine4Failed, Engine5Failed, Engine6Failed, Engine7Failed,   // three mains, four backups
    BusAShort, BusBShort, CellAIdle, CellBIdle, AnyBusAlive, BusALow, BusBLow, Above60, PumpsFine, StillHeating,
    BothGyrosTurn, ThrusterFuelFalling, ThrustersBusy, PushStopped, FuelStopped,
    SeveralLost, InTheAir, TwoMainChutes, FreeOfBooster,
    PortSensorsAgree, NoseCoverOpen, RingOut
};
struct Step {
    enum Kind { Question, Flip, Test, Wait, End } kind = End;
    std::string text;
    Page page = Page::Alarms;                      // the page that shows what the step is about
    Switch flip{}; bool on = false;                // Flip: what to set
    Check test{};                                  // Test: what to start
    int yes = -1, no = -1;                         // the next step. Flip, Test and Wait go on to `yes`
    Ask ask = Ask::None;                           // Question: what is asked
    double wait = 0;                               // Question: s to watch the gauges before answering
};
struct Checklist { std::string title; std::vector<Step> steps; };
const Checklist& checklist(AlarmId id);            // may have a single step that says to keep watching

// ---- Switches --------------------------------------------------------------------------------

// Everything stays the way it was last set. On means: running, open, connected or armed.
enum class Switch {
    // Engines. Off keeps the engine shut whatever the autopilot wants. On lets it run.
    Booster1, Booster2, Booster3, Booster4, Booster5, Booster6, Booster7, Booster8, Booster9,
    Main1, Main2, Main3, Backup1, Backup2, Backup3, Backup4,
    BoosterBottle, ShipBottle,                     // the fire bottles, once each
    OxygenGas, MethaneGas,                         // pressure gas into the ship's tanks. Off: a leak slows down, the main engines starve
    DumpFuel,
    PodA, PodB, PodC, PodD,                        // the ship's thruster groups: front left, front right, aft left, aft right
    CapsulePod1, CapsulePod2, CapsulePod3, CapsulePod4,
    FuelCellA, FuelCellB, BusTie, CapsuleBattery,
    Computer1, Computer2, Computer3, PowerSaver,   // 3 is the backup, in the capsule
    PumpA, PumpB, CoolantValveA, CoolantValveB,
    CabinAir, SuitsSealed,
    NoseCover, DockingRing, DockingHooks, Hatch, DockingLights,                 // On: cover open, ring out, hooks closed, hatch open
    // One-shot. They cannot be taken back.
    SplitStage, BackupSplit, Escape, Drogues, Mains, Legs,
    ComeHomeNow,                                   // the flight program for home: at once, wherever that ends. Off: at the next pass over the base
    Count
};
struct SwitchInfo {
    const char* id; const char* label;
    const char* on; const char* off;               // words for the two positions
    Page page;
    bool guarded;                                  // under a cover: ask before flipping
    bool once;                                     // a button, not a toggle
};
const SwitchInfo& info(Switch s);

// ---- Tests: finding out costs time -----------------------------------------------------------

enum class Check { Engines, Thrusters, Shield, FindHole, PatchHole, Chutes, Sensors, Seal, Count };
struct CheckInfo { const char* id; const char* label; const char* about; Page page; double seconds; };
const CheckInfo& info(Check c);
struct CheckState {
    bool running = false, done = false;
    double started = 0, ends = 0;
    std::string result;                            // what was seen, in words
};

// ---- Who did what, so that hands and voices can follow -----------------------------------------

enum class Who { Computer, Crew, You, Salvus };
struct Action {
    double time = 0;
    Who who = Who::Crew;
    enum What { Flipped, Tested, Acknowledged, Looked, Silenced } what = Flipped;
    Switch flip{}; bool on = false;
    Check test{};
    Page page = Page::Flight;                      // where it happened. Looked: the page that was opened
};

class Panel {
public:
    // The sensor the crew chose, or the better one by default. With `channel` 0 or 1: that sensor.
    Reading reading(Read r) const;
    Reading reading(Read r, int channel) const { return channels_[size_t(r)][size_t(channel)]; }
    int source(Read r) const { return source_[size_t(r)]; }               // -1 automatic, else the channel
    void setSource(Read r, int channel) { source_[size_t(r)] = channel; }
    bool disagree(Read r) const;

    State engine(int i) const { return engines_[size_t(i)]; }             // booster 0-8, mains 9-11, backups 12-15
    State computer(int i) const { return computers_[size_t(i)]; }
    State chute(int i) const { return chutes_[size_t(i)]; }               // 0-1 small, 2-4 large
    bool jet(int i) const { return jets_[size_t(i)]; }                    // the ship's 20, order as in Controls: firing now
    State pod(int i) const { return !isOn(Switch(int(Switch::PodA) + i)) ? State::Off : podFailed_[size_t(i)] ? State::Failed : State::On; }   // the ship's thruster groups, as far as anybody knows
    bool powered(int bus) const { return powered_[size_t(bus)]; }         // screens on that bus are lit. Left and centre on A, right on B; the battery keeps the centre one alive
    bool ship() const { return ship_; }                                    // the ship is still attached

    const std::vector<Alert>& alarms() const { return alarms_; }          // newest first
    const Alert* alarm(AlarmId id) const;                                  // null when it is not in the list
    bool ringing() const { return ringing_; }                              // the master alarm sounds
    Level loudest() const { return loudest_; }                             // which tone

    double jolt() const { return jolt_; }                                  // when a knock was last heard or felt, < 0 never. Small ones go unnoticed
    double joltSize() const { return joltSize_; }                          // 0..1
    double shieldSeen() const { return shieldSeen_; }                      // share of the heat shield that looked good on camera, < 0 not looked yet

    int suspect(Read r) const { return suspect_[size_t(r)]; }             // the sensor that looked wrong in the last comparison, -1 neither
    bool isOn(Switch s) const { return switches_[size_t(s)]; }
    const CheckState& check(Check c) const { return checks_[size_t(c)]; }
    const std::vector<Action>& log() const { return log_; }

private:
    friend class Sim;
    std::array<std::array<Reading, 2>, size_t(Read::Count)> channels_{};
    std::array<int, size_t(Read::Count)> source_{}, suspect_{};
    std::array<State, 16> engines_{};
    std::array<State, 3> computers_{};
    std::array<State, 5> chutes_{};
    std::array<bool, 20> jets_{};
    std::array<bool, 4> podFailed_{};
    std::array<bool, 2> powered_{true, true};
    bool ship_ = true;
    std::vector<Alert> alarms_;
    std::array<double, size_t(AlarmId::Count)> pendingSince_{};
    bool ringing_ = false;
    Level loudest_ = Level::Advisory;
    std::array<bool, size_t(Switch::Count)> switches_{};
    std::array<CheckState, size_t(Check::Count)> checks_{};
    std::vector<Action> log_;
    double jolt_ = -1, joltSize_ = 0, shieldSeen_ = -1;
};

}  // namespace salvus
