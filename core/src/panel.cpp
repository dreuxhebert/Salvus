// Names, units, limits and checklists of the flight deck. What the sensors really say is
// worked out in sensors.cpp.
#include "salvus/panel.hpp"

#include <cmath>
#include <iterator>

namespace salvus {

const char* name(Page p) {
    static const char* names[] = {"Flight", "Alarms", "Engines", "Tanks", "Power", "Cooling", "Cabin", "Thrusters", "Shield", "Parachutes", "Docking"};
    return names[int(p) % int(Page::Count)];
}
const char* name(State s) {
    switch (s) {
        case State::Off: return "OFF";
        case State::On: return "ON";
        case State::Starting: return "START";
        case State::Failed: return "FAIL";
        case State::Unknown: return "NO DATA";
        case State::NotTested: return "NOT TESTED";
    }
    return "";
}

const ReadInfo& info(Read r) {
    static const ReadInfo table[] = {
        {"altitude", "Altitude", "km", Page::Flight, 1, 0, 1000, 1},
        {"speed", "Speed", "m/s", Page::Flight, 1, 0, 12000, 0},
        {"climb", "Climb rate", "m/s", Page::Flight, 1, -3000, 3000, 1},
        {"g", "G-force", "g", Page::Flight, 1, 0, 20, 2},
        {"spin-x", "Pitch rate", "deg/s", Page::Flight, 2, -40, 40, 2},
        {"spin-y", "Roll rate", "deg/s", Page::Flight, 2, -40, 40, 2},
        {"spin-z", "Yaw rate", "deg/s", Page::Flight, 2, -40, 40, 2},
        {"orbit-low", "Low point", "km", Page::Flight, 1, -7000, 5000, 0},
        {"orbit-high", "High point", "km", Page::Flight, 1, -7000, 5000, 0},
        {"air", "Air pressure on hull", "kPa", Page::Flight, 1, 0, 100, 1},

        {"booster-oxygen", "Booster oxygen", "%", Page::Tanks, 2, 0, 105, 1},
        {"booster-methane", "Booster methane", "%", Page::Tanks, 2, 0, 105, 1},
        {"booster-oxygen-pressure", "Booster oxygen pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"booster-methane-pressure", "Booster methane pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"booster-bay", "Booster engine bay", "C", Page::Engines, 2, -100, 1100, 0},
        {"ship-oxygen", "Oxygen", "%", Page::Tanks, 2, 0, 105, 2},
        {"ship-methane", "Methane", "%", Page::Tanks, 2, 0, 105, 2},
        {"ship-oxygen-pressure", "Oxygen pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"ship-methane-pressure", "Methane pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"ship-bay", "Ship engine bay", "C", Page::Engines, 2, -100, 1100, 0},
        {"thruster-fuel", "Thruster fuel", "%", Page::Thrusters, 1, 0, 105, 1},
        {"capsule-fuel", "Escape engine fuel", "%", Page::Engines, 1, 0, 105, 1},
        {"capsule-thruster-fuel", "Capsule thruster fuel", "%", Page::Thrusters, 1, 0, 105, 1},

        {"volts-a", "Bus A", "V", Page::Power, 1, 0, 40, 1},
        {"volts-b", "Bus B", "V", Page::Power, 1, 0, 40, 1},
        {"amps-a", "Fuel cell A", "A", Page::Power, 1, 0, 400, 0},
        {"amps-b", "Fuel cell B", "A", Page::Power, 1, 0, 400, 0},
        {"battery", "Capsule battery", "%", Page::Power, 1, 0, 105, 0},

        {"coolant-a", "Loop A coolant", "%", Page::Cooling, 1, 0, 105, 1},
        {"coolant-b", "Loop B coolant", "%", Page::Cooling, 1, 0, 105, 1},
        {"electronics", "Electronics bay", "C", Page::Cooling, 2, -50, 120, 1},

        {"cabin-pressure", "Cabin pressure", "kPa", Page::Cabin, 2, 0, 140, 1},
        {"cabin-temp", "Cabin temperature", "C", Page::Cabin, 1, -40, 80, 1},
        {"air-flow", "Air going in", "g/s", Page::Cabin, 1, 0, 60, 2},
        {"air-supply", "Air supply", "kg", Page::Cabin, 1, 0, 40, 1},
        {"carbon-dioxide", "Carbon dioxide", "kPa", Page::Cabin, 1, 0, 12, 2},
        {"suit-pressure", "Suit pressure", "kPa", Page::Cabin, 1, 0, 140, 0},
        {"suit-oxygen", "Suit oxygen", "min", Page::Cabin, 1, 0, 240, 0},

        {"shield-temp", "Behind the shield", "C", Page::Shield, 2, -150, 600, 0},
        {"hull-temp", "Hull", "C", Page::Shield, 1, -150, 1800, 0},

        {"range", "Range", "m", Page::Docking, 2, 0, 200000, 1},
        {"range-rate", "Range rate", "m/s", Page::Docking, 2, -100, 100, 2},
        {"offset-right", "Right of the axis", "m", Page::Docking, 2, -500, 500, 2},
        {"offset-up", "Above the axis", "m", Page::Docking, 2, -500, 500, 2},
        {"angle-pitch", "Pitch off", "deg", Page::Docking, 1, -180, 180, 1},
        {"angle-yaw", "Yaw off", "deg", Page::Docking, 1, -180, 180, 1},
        {"angle-roll", "Roll off", "deg", Page::Docking, 1, -180, 180, 1}};
    static_assert(std::size(table) == size_t(Read::Count));
    return table[size_t(r)];
}

const SwitchInfo& info(Switch s) {
    constexpr Page E = Page::Engines, T = Page::Tanks, J = Page::Thrusters, P = Page::Power, K = Page::Cooling, C = Page::Cabin;
    static const SwitchInfo table[] = {
        {"booster-1", "Booster engine 1", "ARMED", "OFF", E, false, false}, {"booster-2", "Booster engine 2", "ARMED", "OFF", E, false, false},
        {"booster-3", "Booster engine 3", "ARMED", "OFF", E, false, false}, {"booster-4", "Booster engine 4", "ARMED", "OFF", E, false, false},
        {"booster-5", "Booster engine 5", "ARMED", "OFF", E, false, false}, {"booster-6", "Booster engine 6", "ARMED", "OFF", E, false, false},
        {"booster-7", "Booster engine 7", "ARMED", "OFF", E, false, false}, {"booster-8", "Booster engine 8", "ARMED", "OFF", E, false, false},
        {"booster-9", "Booster engine 9", "ARMED", "OFF", E, false, false},
        {"main-1", "Main engine 1", "ARMED", "OFF", E, false, false}, {"main-2", "Main engine 2", "ARMED", "OFF", E, false, false}, {"main-3", "Main engine 3", "ARMED", "OFF", E, false, false},
        {"backup-1", "Backup engine 1", "ARMED", "OFF", E, false, false}, {"backup-2", "Backup engine 2", "ARMED", "OFF", E, false, false},
        {"backup-3", "Backup engine 3", "ARMED", "OFF", E, false, false}, {"backup-4", "Backup engine 4", "ARMED", "OFF", E, false, false},
        {"booster-bottle", "Booster fire bottle", "FIRED", "READY", E, true, true},
        {"ship-bottle", "Ship fire bottle", "FIRED", "READY", E, true, true},
        {"oxygen-gas", "Oxygen tank gas", "OPEN", "SHUT", T, false, false},
        {"methane-gas", "Methane tank gas", "OPEN", "SHUT", T, false, false},
        {"dump-fuel", "Dump fuel", "DUMPING", "SHUT", T, true, false},
        {"pod-a", "Thruster group A", "OPEN", "SHUT", J, false, false}, {"pod-b", "Thruster group B", "OPEN", "SHUT", J, false, false},
        {"pod-c", "Thruster group C", "OPEN", "SHUT", J, false, false}, {"pod-d", "Thruster group D", "OPEN", "SHUT", J, false, false},
        {"capsule-pod-1", "Capsule thrusters 1", "OPEN", "SHUT", J, false, false}, {"capsule-pod-2", "Capsule thrusters 2", "OPEN", "SHUT", J, false, false},
        {"capsule-pod-3", "Capsule thrusters 3", "OPEN", "SHUT", J, false, false}, {"capsule-pod-4", "Capsule thrusters 4", "OPEN", "SHUT", J, false, false},
        {"fuel-cell-a", "Fuel cell A", "ON", "OFF", P, false, false}, {"fuel-cell-b", "Fuel cell B", "ON", "OFF", P, false, false},
        {"bus-tie", "Join bus A and B", "JOINED", "APART", P, true, false},
        {"capsule-battery", "Capsule battery", "ON", "OFF", P, false, false},
        {"computer-1", "Computer 1", "ON", "OFF", P, false, false}, {"computer-2", "Computer 2", "ON", "OFF", P, false, false},
        {"computer-3", "Backup computer", "ON", "OFF", P, false, false},
        {"power-saver", "Power saver", "ON", "OFF", P, false, false},
        {"pump-a", "Loop A pump", "ON", "OFF", K, false, false}, {"pump-b", "Loop B pump", "ON", "OFF", K, false, false},
        {"valve-a", "Loop A valve", "OPEN", "SHUT", K, false, false}, {"valve-b", "Loop B valve", "OPEN", "SHUT", K, false, false},
        {"cabin-air", "Cabin air supply", "OPEN", "SHUT", C, false, false},
        {"suits", "Visors and suits", "SEALED", "OPEN", C, false, false},
        {"nose-cover", "Nose cover", "OPEN", "SHUT", Page::Docking, false, false},
        {"docking-ring", "Docking ring", "OUT", "FOLDED", Page::Docking, false, false},
        {"docking-hooks", "Docking hooks", "CLOSED", "OPEN", Page::Docking, true, false},
        {"hatch", "Hatch", "OPEN", "SHUT", Page::Docking, true, false},
        {"docking-lights", "Docking lights", "ON", "OFF", Page::Docking, false, false},
        {"split", "Split stages", "DONE", "READY", Page::Flight, true, true},
        {"backup-split", "Backup release", "DONE", "READY", Page::Flight, true, true},
        {"escape", "Escape", "DONE", "READY", Page::Flight, true, true},
        {"drogues", "Small parachutes", "OUT", "PACKED", Page::Chutes, true, true},
        {"mains", "Main parachutes", "OUT", "PACKED", Page::Chutes, true, true},
        {"legs", "Landing legs", "OUT", "FOLDED", Page::Flight, true, true},
        {"home-now", "Come home now", "NOW", "NEXT PASS", Page::Flight, true, false}};
    static_assert(std::size(table) == size_t(Switch::Count));
    return table[size_t(s)];
}

const char* name(Spot s) {
    static const char* names[] = {"the forward hatch", "the commander's side", "the pilot's side", "the engineer's side", "the specialist's side"};
    return names[size_t(s) % size_t(kSpots)];
}

const CheckInfo& info(Check c) {
    static const CheckInfo table[] = {
        {"engines", "Test the engines", "Wakes each engine's controller without lighting it.", Page::Engines, 40},
        {"thrusters", "Test the thrusters", "A short puff from every group, one after the other.", Page::Thrusters, 45},
        {"shield", "Look at the heat shield", "Runs the hull camera slowly along the tiles.", Page::Shield, 180},
        {"find-hole", "Listen for a leak", "One of the crew holds a leak detector to the wall there. It hears escaping air as a hiss.", Page::Cabin, 45},
        {"patch", "Put a patch on", "Clean, sealant, press by hand, let it set. Only good at the right place.", Page::Cabin, 150},
        {"chutes", "Test the parachute circuits", "Sends a tiny current through each release. Nothing opens.", Page::Chutes, 25},
        {"sensors", "Compare the sensors", "Every pair of sensors against each other, and against what the computer's model of the ship expects.", Page::Alarms, 30},
        {"seal", "Check the docking seal", "Lets a little air between the two hatches and watches whether it stays.", Page::Docking, 4500}};
    static_assert(std::size(table) == size_t(Check::Count));
    return table[size_t(c)];
}

// ---- Checklists -----------------------------------------------------------------------------

namespace {
// `yes` and `no` are what the readings may show, each with its limits, and where the page goes on from there
Step look(Ask what, const char* text, Page p, const char* ifYes, int yes, const char* ifNo, int no, double wait = 0) {
    Step s; s.kind = Step::Decide; s.ask = what; s.text = text; s.page = p; s.yes = yes; s.no = no; s.ifYes = ifYes; s.ifNo = ifNo; s.wait = wait; return s;
}
Step flip(const char* text, Switch f, bool on, int next) { Step s; s.kind = Step::Flip; s.text = text; s.page = info(f).page; s.flip = f; s.on = on; s.yes = next; return s; }
Step test(const char* text, Check c, int next) { Step s; s.kind = Step::Test; s.text = text; s.page = info(c).page; s.test = c; s.yes = next; return s; }
Step end(const char* text, Page p = Page::Alarms) { Step s; s.text = text; s.page = p; return s; }

// The limits in these texts are the ones the crew works with, see Autopilot::answer in procedures.cpp. Keep them the same.
std::vector<Checklist> writeBook() {
    std::vector<Checklist> all(size_t(AlarmId::Count), Checklist{"Keep watching", {end("No procedure for this one. Watch the reading and compare it with others.")}});
    auto put = [&](AlarmId id, const char* title, std::vector<Step> steps) { all[size_t(id)] = {title, std::move(steps)}; };
    constexpr Page A = Page::Alarms, C = Page::Cabin, P = Page::Power, K = Page::Cooling, T = Page::Tanks, J = Page::Thrusters, E = Page::Engines, F = Page::Flight;

    put(AlarmId::Fire, "Engine bay hot", {
        look(Ask::BothBaysHot, "Compare the two bay temperature sensors", E, "Within 35 C of each other", 1, "Further apart: one of them is wrong", 5),
        look(Ask::BoosterAttached, "Read the tanks of the booster", T, "Numbers: it is still attached", 2, "Dashes: the ship is alone", 3),
        flip("Fire the booster bottle", Switch::BoosterBottle, true, 4),
        flip("Fire the ship bottle", Switch::ShipBottle, true, 4),
        look(Ask::BayCooling, "Watch the bay temperature for 10 seconds", E, "Going down", 6, "Steady or going up", 7, 10),
        end("No fire. Watch the engines for one that drops out.", E),
        end("Fire out. It can come back: keep engines low.", E),
        end("The fire is not out. Leave the stage, or leave the ship.", F)});
    const std::vector<Step> cabin = {
        flip("Visors and suits SEALED. They take 45 seconds to get tight", Switch::SuitsSealed, true, 1),
        look(Ask::BothCabinFalling, "Watch both cabin pressure sensors", C, "Both fall 0.15 kPa a minute or more, or both are under 95", 2, "One falls and the other stays", 8),
        look(Ask::AirFlowHigh, "Read the air going in. Normal is under 0.1 g/s", C, "Over 0.7 g/s: air is getting out", 3, "0.7 g/s or less", 8),
        look(Ask::TimeToSearch, "Work out the time left: air supply, divided by what it loses in a minute", C, "Over 10 minutes: search", 4, "10 minutes or less: do not search", 10),
        test("Listen at all five places with the leak detector. Go round twice if nothing stands out", Check::FindHole, 5),
        look(Ask::PlaceStandsOut, "Compare the five places", C, "One is louder than all others by 6 dB or more", 6, "Nothing stands out", 10),
        test("Put a patch on at the loudest place. Clean, press, let it set", Check::PatchHole, 7),
        look(Ask::CabinHolds, "Watch the cabin for 60 seconds", C, "Air going in under 0.7 g/s and pressure over 90", 9, "Still over 0.7 g/s: wrong place, or not tight", 3, 60),
        end("Probably a bad sensor. Pick the other one and keep the suits sealed for a while.", C),
        end("The cabin holds. Write the pressure down every few minutes.", C),
        end("The leak goes on. Work out how long air and suits last. Be in the station or on the ground before that.", C)};
    put(AlarmId::CabinFalling, "Cabin pressure falling", cabin);
    put(AlarmId::CabinLow, "Cabin pressure low", cabin);
    put(AlarmId::AirFlowHigh, "Cabin uses too much air", {
        look(Ask::AirSupplyFalling, "Watch the air supply for two minutes", C, "Loses more than 0.02 kg a minute, or the hatch to the station is open", 1, "Holds: the flow sensor is wrong", 2),
        test("Listen at all five places with the leak detector. Go round twice if nothing stands out", Check::FindHole, 3),
        end("Flow without loss. Nothing to repair.", C),
        look(Ask::PlaceStandsOut, "Compare the five places", C, "One is louder than all others by 6 dB or more", 4, "Nothing stands out", 7),
        test("Put a patch on at the loudest place. Clean, press, let it set", Check::PatchHole, 5),
        look(Ask::CabinHolds, "Watch the cabin for 60 seconds", C, "Air going in under 0.7 g/s and pressure over 90", 6, "Still over 0.7 g/s: wrong place, or not tight", 1, 60),
        end("The cabin holds. Write the pressure down every few minutes.", C),
        end("Work out how long the air lasts: supply, divided by the loss. Be in the station or on the ground before that.", C)});
    put(AlarmId::AirStale, "Carbon dioxide high", {
        look(Ask::AnyBusAlive, "The filter needs its fans. Read both bus voltages", P, "One or both over 20 V: the fans turn", 2, "Both dead: no fans", 1),
        flip("Capsule battery ON. It runs the fans too", Switch::CapsuleBattery, true, 2),
        look(Ask::VeryStale, "Read the carbon dioxide. Normal is 0.3 kPa", C, "Over 2 kPa: heads ache, thinking gets slow", 3, "2 kPa or less", 4),
        flip("Visors and suits SEALED", Switch::SuitsSealed, true, 4),
        end("It takes hours to climb and most of an hour to clear. Over 4 kPa nobody stays awake for long.", C)});
    put(AlarmId::AirSupplyFalling, "Air supply low", {
        flip("Visors and suits SEALED. They take 45 seconds to get tight", Switch::SuitsSealed, true, 1),
        look(Ask::MuchAirGoingIn, "Read the air going into the cabin", C, "Over 3 g/s: it feeds a leak", 2, "3 g/s or less", 3),
        flip("Cabin air supply SHUT. Keep the rest for the suits", Switch::CabinAir, false, 3),
        end("Suits last about two hours on their own. Be on the ground before that.", C)});
    put(AlarmId::SuitLow, "Suit oxygen low", {end("Come down now, wherever that is.", C)});
    auto tank = [&](Ask both, Switch gas, const char* what) {
        return std::vector<Step>{
            test("Compare the sensors", Check::Sensors, 1),
            look(both, what, T, "Both fall 0.006 % a minute or more, and agree within 1.2 %", 2, "One falls and the other stays", 7),
            look(Ask::EnginesOff, "Are engines using it? Read the engine states", E, "All engines off", 3, "One or more running", 8),
            look(Ask::TanksFallAlike, "Compare how fast oxygen and methane fall", T, "Both fall, neither twice as fast as the other", 4, "Only this one falls", 5),
            test("Both together go out through an engine. Run the engine test, and turn off one that fails", Check::Engines, 6),
            flip("Tank gas SHUT. Less push behind the leak", gas, false, 6),
            end("The loss gets slower, not zero. Minutes left = (level - 6) / loss per minute. Landing takes 6 % in both tanks. Open the gas again five minutes before the main engines.", T),
            end("One of the two is wrong. Believe the one that fits what the engines used.", T),
            end("Engines empty the tanks. Compare again when they are off.", T)};
    };
    put(AlarmId::ShipOxygenFalling, "Oxygen falling", tank(Ask::BothOxygenFalling, Switch::OxygenGas, "Watch both oxygen level sensors for two minutes"));
    put(AlarmId::ShipMethaneFalling, "Methane falling", tank(Ask::BothMethaneFalling, Switch::MethaneGas, "Watch both methane level sensors for two minutes"));
    auto press = [&](Ask open, Ask falling, Switch gas, const char* valve, const char* level, const char* both) {
        return std::vector<Step>{
            look(open, valve, T, "OPEN", 1, "SHUT", 2),
            look(falling, level, T, "Falls 0.01 % a minute or more", 3, "Holds", 4),
            flip("Tank gas OPEN, before the main engines are needed", gas, true, 4),
            end(both, T),
            end("Pressure without loss does no harm until the engines light.", T)};
    };
    put(AlarmId::ShipOxygenPressure, "Oxygen tank pressure low", press(Ask::OxygenGasOpen, Ask::OxygenFalling, Switch::OxygenGas, "Read the oxygen tank gas valve", "Watch the oxygen level for two minutes", "Losing both: go to OXYGEN FALLING."));
    put(AlarmId::ShipMethanePressure, "Methane tank pressure low", press(Ask::MethaneGasOpen, Ask::MethaneFalling, Switch::MethaneGas, "Read the methane tank gas valve", "Watch the methane level for two minutes", "Losing both: go to METHANE FALLING."));
    put(AlarmId::BoosterEngine, "Booster engine out", {
        look(Ask::BayHot, "Read the engine bay temperature", E, "Over 180 C", 1, "180 C or less", 2),
        end("Go to ENGINE BAY HOT first.", E),
        end("Eight engines still reach orbit if the loss comes late. The others burn longer.", E)});
    std::vector<Step> engines;
    static const char* const failed[] = {"Read main engine 1", "Read main engine 2", "Read main engine 3", "Read backup engine 1", "Read backup engine 2", "Read backup engine 3", "Read backup engine 4"};
    static const char* const off[] = {"Main engine 1 OFF. That also shuts its fuel line", "Main engine 2 OFF. That also shuts its fuel line", "Main engine 3 OFF. That also shuts its fuel line",
                                      "Backup engine 1 OFF", "Backup engine 2 OFF", "Backup engine 3 OFF", "Backup engine 4 OFF"};
    for (int i = 0; i < 7; ++i) {
        engines.push_back(look(Ask(int(Ask::Engine1Failed) + i), failed[i], E, "FAIL", 2 * i + 1, "Anything else", 2 * i + 2));
        engines.push_back(flip(off[i], Switch(int(Switch::Main1) + i), false, 2 * i + 2));
    }
    engines.push_back(look(Ask::TwoMainsWork, "Count the main engines that are left", E, "Two or three", 15, "One or none", 16));
    engines.push_back(end("Two are enough to come home and land.", E));
    engines.push_back(end("The four backup engines can do it. Do not wait for more to fail.", E));
    put(AlarmId::EngineFailed, "Engine failed", engines);
    auto bus = [&](Switch cell, const char* off, Ask shorted, Ask idle) {
        return std::vector<Step>{
            look(shorted, "Read voltage and current of that side. Normal is 28 V and about 68 A", P, "Under 10 V and over 150 A: a short", 1, "Anything else", 3),
            flip(off, cell, false, 2),
            end("Do NOT join the buses: the short would take the good side down too. Use the other side's computer and pump.", P),
            look(idle, "Read the fuel cell", P, "ON, and under 3 A: it gives nothing", 4, "OFF, or 3 A and more", 5),
            flip("The bus is good but has no source. JOIN the buses", Switch::BusTie, true, 5),
            end("Watch both voltages. One cell can carry both sides, a little low.", P)};
    };
    put(AlarmId::BusA, "Bus A voltage low", bus(Switch::FuelCellA, "Fuel cell A OFF", Ask::BusAShort, Ask::CellAIdle));
    put(AlarmId::BusB, "Bus B voltage low", bus(Switch::FuelCellB, "Fuel cell B OFF", Ask::BusBShort, Ask::CellBIdle));
    put(AlarmId::BatteryLow, "Capsule battery low", {
        look(Ask::AnyBusAlive, "Read both bus voltages", P, "One or both over 20 V", 1, "Both dead", 2),
        flip("Capsule battery OFF. Save it for the way down", Switch::CapsuleBattery, false, 3),
        flip("Power saver ON", Switch::PowerSaver, true, 3),
        end("The capsule needs 20 % for its parachutes and computer.", P)});
    auto brain = [&](Ask low, Switch computer) {
        return std::vector<Step>{
        look(low, "Read the voltage of its bus", P, "Under 24 V", 1, "24 V or more", 2),
        end("The computer is fine, its power is not. Go to that alarm first.", P),
        look(Ask::Above60, "Read the electronics bay temperature", K, "Over 60 C", 3, "60 C or less", 4),
        end("It shut down from heat. Cool the bay first: go to ELECTRONICS HOT.", K),
        flip("Computer OFF. Leave it off for 5 seconds", computer, false, 5),
        flip("Computer ON again, once. It starts in 20 seconds", computer, true, 6),
        end("If it fails again, leave it off. One computer is enough to fly.", P)};
    };
    put(AlarmId::Computer1, "Computer 1 failed", brain(Ask::BusALow, Switch::Computer1));
    put(AlarmId::Computer2, "Computer 2 failed", brain(Ask::BusBLow, Switch::Computer2));
    put(AlarmId::Computer3, "Backup computer failed", {
        flip("Backup computer OFF. Leave it off for 5 seconds", Switch::Computer3, false, 1),
        flip("Backup computer ON again, once. It starts in 20 seconds", Switch::Computer3, true, 2),
        end("The capsule cannot steer without it. If it stays dead, come home in the ship.", P)});
    put(AlarmId::NoComputer, "No flight computer", {
        flip("Capsule battery ON", Switch::CapsuleBattery, true, 1),
        flip("Backup computer ON", Switch::Computer3, true, 2),
        end("Nothing steers until one is running.", P)});
    auto loop = [&](Switch valve, Switch pump, const char* v, const char* p) {
        return std::vector<Step>{flip(v, valve, false, 1), flip(p, pump, false, 2), flip("Power saver ON", Switch::PowerSaver, true, 3),
                                 end("One loop can cool a ship in power saver. Watch the electronics bay: normal is 25 C.", K)};
    };
    put(AlarmId::CoolantAFalling, "Loop A coolant falling", loop(Switch::CoolantValveA, Switch::PumpA, "Loop A valve SHUT", "Loop A pump OFF"));
    put(AlarmId::CoolantBFalling, "Loop B coolant falling", loop(Switch::CoolantValveB, Switch::PumpB, "Loop B valve SHUT", "Loop B pump OFF"));
    put(AlarmId::ElectronicsHot, "Electronics hot", {
        flip("Power saver ON", Switch::PowerSaver, true, 1),
        look(Ask::PumpsFine, "Read both pumps, both coolant levels and both buses", K, "All ON, over 30 %, over 20 V", 2, "One of them is not", 3),
        end("Cooling works, so the sensor may be wrong. Compare the two and pick one.", K),
        look(Ask::StillHeating, "Watch the bay temperature for two minutes", K, "Climbs 0.1 C a minute or more", 4, "Holds or falls", 5, 120),
        end("Computers stop at 70 C. Minutes left = (70 - temperature) / climb per minute. Be home before that, or leave in the capsule, which cools itself.", K),
        end("It levels off. Go on, and read it every few minutes.", K)});
    // Shut the groups one at a time until it stops. Every group takes three steps, starting at `first`.
    auto oneByOne = [&](std::vector<Step>& steps, Ask stopped, const char* watch, const char* good, const char* bad, double wait) {
        static const char* const shut[] = {"Thruster group A SHUT", "Thruster group B SHUT", "Thruster group C SHUT", "Thruster group D SHUT"};
        static const char* const open[] = {"Group A OPEN again", "Group B OPEN again", "Group C OPEN again", "Group D OPEN again"};
        const int first = int(steps.size()), leave = first + 12;
        for (int i = 0; i < 4; ++i) {
            const Switch pod = Switch(int(Switch::PodA) + i);
            steps.push_back(flip(shut[i], pod, false, first + 3 * i + 1));
            steps.push_back(look(stopped, watch, J, good, leave, bad, first + 3 * i + 2, wait));
            steps.push_back(flip(open[i], pod, true, i < 3 ? first + 3 * i + 3 : leave + 1));
        }
        steps.push_back(end("Leave that group shut. Three groups can still turn the ship.", J));
        steps.push_back(end("None of the groups. Something else is pushing or leaking: look for a tank that is losing.", T));
    };
    std::vector<Step> spin = {
        look(Ask::ThrustersBusy, "Read how much the thruster groups are firing", J, "One or more over 45 %", 3, "All under 45 %", 1),
        look(Ask::BothGyrosTurn, "Compare the two gyros on each axis", F, "They agree within 0.12 deg/s", 3, "They differ", 2),
        end("The ship is not turning, one gyro says so. Pick the other one.", F)};
    oneByOne(spin, Ask::PushStopped, "Watch the thrusters for 25 seconds", "All groups under 45 %", "Still over 45 %", 25);
    put(AlarmId::SpinHigh, "Spinning", spin);
    put(AlarmId::SpinCreeping, "Something is turning the ship", spin);
    std::vector<Step> losing = {
        look(Ask::ThrustersBusy, "Read how much the thruster groups are firing", J, "One or more over 45 %", 1, "All under 45 %", 2),
        end("They work against something. Go to the spin checklist.", J)};
    oneByOne(losing, Ask::FuelStopped, "Watch the thruster fuel for two minutes", "Loses less than 0.05 % a minute", "Still falling", 125);
    put(AlarmId::ThrusterFuelFalling, "Thruster fuel falling", losing);
    put(AlarmId::SensorsDisagree, "Sensors disagree", {
        test("Compare the sensors. The computer adds what its model of the ship expects", Check::Sensors, 1),
        end("On the page of each pair: pick the sensor that fits the model and the other gauges. The model can be wrong too.", A)});
    put(AlarmId::SignalLost, "Signals lost", {
        look(Ask::SeveralLost, "Count the readings that show dashes", A, "More than one, at the same time", 1, "One", 2),
        end("One cause is likelier than many. See what they share: a bus, or a place in the ship.", P),
        end("Use the other sensor.", A)});
    put(AlarmId::ShieldHot, "Hot behind the heat shield", {
        look(Ask::InTheAir, "Read the air pressure on the hull", F, "Over 0.05 kPa: in the air", 1, "0.05 kPa or less", 2),
        end("Hold the ship steady, belly to the wind. If it climbs past 250 C, leave in the capsule as soon as the air lets you.", Page::Shield),
        test("Look at the heat shield with the hull camera", Check::Shield, 3),
        end("With tiles missing, come home in the capsule. It has its own shield.", Page::Shield)});
    put(AlarmId::ChuteCircuit, "Parachute circuit", {
        test("Test the parachute circuits", Check::Chutes, 1),
        look(Ask::TwoMainChutes, "Count the large ones that answer", Page::Chutes, "Two or three", 2, "One or none", 3),
        end("Two are enough. It lands harder.", Page::Chutes),
        end("Try to land in the ship.", F)});
    put(AlarmId::StageStuck, "Stages did not split", {
        flip("Backup release", Switch::BackupSplit, true, 1),
        look(Ask::FreeOfBooster, "Read the booster's tanks", T, "Dashes: it is gone", 2, "Still a reading", 3),
        end("Go on to orbit.", F),
        end("Leave in the capsule.", F)});
    constexpr Page D = Page::Docking;
    put(AlarmId::ClosingFast, "Closing too fast", {
        look(Ask::PortSensorsAgree, "Compare the two docking sensors", D, "Range and rate agree", 2, "They tell different stories", 1),
        test("Compare the sensors", Check::Sensors, 3),
        end("Push back until the rate is a hundredth of the range or less. Inside 20 m never faster than 0.1 m/s.", D),
        end("Hold where you are. Fly on when you know which sensor is right.", D)});
    put(AlarmId::OffCorridor, "Outside the approach corridor", {
        look(Ask::PortSensorsAgree, "Compare the two docking sensors", D, "The offsets agree", 2, "They tell different stories", 1),
        test("Compare the sensors", Check::Sensors, 3),
        end("Stop closing. Slide back to the middle first, then go on.", D),
        end("Hold where you are. Fly on when you know which sensor is right.", D)});
    put(AlarmId::NotCaught, "No capture", {
        look(Ask::NoseCoverOpen, "Read the nose cover", D, "OPEN", 2, "SHUT", 1),
        flip("Nose cover OPEN", Switch::NoseCover, true, 2),
        look(Ask::RingOut, "Read the docking ring", D, "OUT", 4, "FOLDED", 3),
        flip("Docking ring OUT. It takes 30 seconds", Switch::DockingRing, true, 4),
        end("Back out to 20 m and stop. Try again inside 10 cm and 4 degrees, at 0.05 to 0.10 m/s.", D)});
    return all;
}
}  // namespace

const Checklist& checklist(AlarmId id) {
    static const std::vector<Checklist> book = writeBook();
    return book[size_t(id)];
}

// ---- Panel --------------------------------------------------------------------------------------

Reading Panel::reading(Read r) const {
    const auto& c = channels_[size_t(r)];
    if (info(r).channels < 2) return c[0];
    const int chosen = source_[size_t(r)];
    if (chosen >= 0) return c[size_t(chosen)];
    return c[0].health == Health::Good || c[1].health != Health::Good ? c[0] : c[1];
}

bool Panel::disagree(Read r) const {
    if (info(r).channels < 2) return false;
    const auto& c = channels_[size_t(r)];
    if (c[0].health != Health::Good || c[1].health != Health::Good) return false;
    const double span = info(r).high - info(r).low;
    if (r >= Read::Range && r <= Read::AngleRoll) {      // both docking sensors see the port from 8 km in, the closer the better
        const double far = std::min(reading(Read::Range, 0).value, reading(Read::Range, 1).value);
        if (far > 8000) return false;
        if (r <= Read::OffsetUp) {
            const double size = std::max(std::abs(c[0].value), std::abs(c[1].value));
            return std::abs(c[0].value - c[1].value) > (r == Read::RangeRate ? 0.04 + 1.5e-4 * far : 0.25 + 1e-3 * far) + 0.03 * size;
        }
    }
    // Two good gyros agree to a hair, and the computer steers by them
    if (r >= Read::SpinX && r <= Read::SpinZ) return std::abs(c[0].value - c[1].value) > 0.12;
    return std::abs(c[0].value - c[1].value) > (r == Read::ShipOxygen || r == Read::ShipMethane ? 0.012 : 0.03) * span;
}

int Panel::closer(Read r) const { return std::abs(channels_[size_t(r)][0].value - expected(r)) <= std::abs(channels_[size_t(r)][1].value - expected(r)) ? 0 : 1; }

const Alert* Panel::alarm(AlarmId id) const {
    for (const Alert& a : alarms_) if (a.id == id) return &a;
    return nullptr;
}

}  // namespace salvus
