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
        {"air-flow", "Air going in", "g/s", Page::Cabin, 1, 0, 60, 1},
        {"air-supply", "Air supply", "kg", Page::Cabin, 1, 0, 40, 1},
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

const CheckInfo& info(Check c) {
    static const CheckInfo table[] = {
        {"engines", "Test the engines", "Wakes each engine's controller without lighting it.", Page::Engines, 40},
        {"thrusters", "Test the thrusters", "A short puff from every group, one after the other.", Page::Thrusters, 45},
        {"shield", "Look at the heat shield", "Runs the hull camera slowly along the tiles.", Page::Shield, 180},
        {"find-hole", "Search for a leak in the cabin", "One of the crew floats along the walls with a leak detector.", Page::Cabin, 240},
        {"patch", "Patch the hole", "Sealant and a patch, pressed on by hand. Find the hole first.", Page::Cabin, 150},
        {"chutes", "Test the parachute circuits", "Sends a tiny current through each release. Nothing opens.", Page::Chutes, 25},
        {"sensors", "Compare the sensors", "Every pair of sensors against each other and against what makes sense.", Page::Alarms, 30},
        {"seal", "Check the docking seal", "Lets a little air between the two hatches and watches whether it stays.", Page::Docking, 900}};
    static_assert(std::size(table) == size_t(Check::Count));
    return table[size_t(c)];
}

// ---- Checklists -----------------------------------------------------------------------------

namespace {
Step ask(Ask what, const char* text, Page p, int yes, int no, double wait = 0) { Step s; s.kind = Step::Question; s.ask = what; s.text = text; s.page = p; s.yes = yes; s.no = no; s.wait = wait; return s; }
Step flip(const char* text, Switch f, bool on, int next) { Step s; s.kind = Step::Flip; s.text = text; s.page = info(f).page; s.flip = f; s.on = on; s.yes = next; return s; }
Step test(const char* text, Check c, int next) { Step s; s.kind = Step::Test; s.text = text; s.page = info(c).page; s.test = c; s.yes = next; return s; }
Step end(const char* text, Page p = Page::Alarms) { Step s; s.text = text; s.page = p; return s; }

std::vector<Checklist> writeBook() {
    std::vector<Checklist> all(size_t(AlarmId::Count), Checklist{"Keep watching", {end("There is no procedure for this. Watch the reading and compare it with others.")}});
    auto put = [&](AlarmId id, const char* title, std::vector<Step> steps) { all[size_t(id)] = {title, std::move(steps)}; };
    constexpr Page A = Page::Alarms, C = Page::Cabin, P = Page::Power, K = Page::Cooling, T = Page::Tanks, J = Page::Thrusters, E = Page::Engines;

    put(AlarmId::Fire, "Engine bay hot", {
        ask(Ask::BothBaysHot, "Do both temperature sensors agree?", E, 1, 5),
        ask(Ask::BoosterAttached, "Is the booster still attached?", Page::Flight, 2, 3),
        flip("Fire the booster bottle", Switch::BoosterBottle, true, 4),
        flip("Fire the ship bottle", Switch::ShipBottle, true, 4),
        ask(Ask::BayCooling, "After 10 seconds, is it cooling down?", E, 6, 7, 10),
        end("One sensor alone is not a fire. Watch the engines for one that drops out.", E),
        end("Fire out. It can come back, so keep engines low.", E),
        end("The fire is not out. Leave the stage, or leave the ship.", Page::Flight)});
    const std::vector<Step> cabin = {
        flip("Seal visors and suits", Switch::SuitsSealed, true, 1),
        ask(Ask::BothCabinFalling, "Do both cabin pressure sensors show it falling?", C, 2, 6),
        ask(Ask::AirFlowHigh, "Is more air going in than the usual 0.2 g/s?", C, 3, 6),
        test("Search for the hole", Check::FindHole, 4),
        test("Patch it", Check::PatchHole, 5),
        ask(Ask::CabinHolds, "Does the pressure hold now?", C, 7, 8, 60),
        end("Probably a bad sensor. Pick the other one and keep the suits sealed for a while.", C),
        end("The cabin holds. Come home at the next pass.", C),
        end("The leak goes on. Work out how long air and suits last, and come home before that.", C)};
    put(AlarmId::CabinFalling, "Cabin pressure falling", cabin);
    put(AlarmId::CabinLow, "Cabin pressure low", cabin);
    put(AlarmId::AirFlowHigh, "Cabin uses too much air", {
        ask(Ask::AirSupplyFalling, "Is the air supply going down too?", C, 1, 2),
        test("Air is getting out somewhere. Search for the hole", Check::FindHole, 3),
        end("Flow without loss is a bad flow sensor.", C),
        test("Patch it", Check::PatchHole, 4),
        end("Watch the flow. It should drop back to 0.2 g/s.", C)});
    put(AlarmId::AirSupplyFalling, "Air supply low", {
        flip("Seal visors and suits", Switch::SuitsSealed, true, 1),
        ask(Ask::MuchAirGoingIn, "Is a lot of air still going into the cabin?", C, 2, 3),
        flip("Shut the cabin air and keep the rest for later", Switch::CabinAir, false, 3),
        end("Suits last about two hours. Be on the ground before that.", C)});
    put(AlarmId::SuitLow, "Suit oxygen low", {end("Come down now, wherever that is.", C)});
    auto tank = [&](Ask both, Switch gas) {
        return std::vector<Step>{
            test("Compare the sensors", Check::Sensors, 1),
            ask(both, "Do both level sensors show it falling?", T, 2, 7),
            ask(Ask::EnginesOff, "Are all engines off?", E, 3, 8),
            ask(Ask::TanksFallAlike, "Does the other tank fall just as fast?", T, 4, 5),
            test("Then it may go out through an engine. Test the engines, and turn off one that fails", Check::Engines, 6),
            flip("Shut the pressure gas to that tank", gas, false, 6),
            end("The loss gets slower, not zero. Landing the ship takes 6% in both tanks. Below that, come home in the capsule. Open the gas again five minutes before the main engines.", T),
            end("Two sensors that disagree: one of them is wrong. Trust the one that fits what the engines used.", T),
            end("Engines empty the tanks. Compare again when they are off.", T)};
    };
    put(AlarmId::ShipOxygenFalling, "Oxygen falling", tank(Ask::BothOxygenFalling, Switch::OxygenGas));
    put(AlarmId::ShipMethaneFalling, "Methane falling", tank(Ask::BothMethaneFalling, Switch::MethaneGas));
    put(AlarmId::ShipOxygenPressure, "Oxygen tank pressure low", {
        ask(Ask::OxygenGasOpen, "Is the pressure gas to the oxygen tank open?", T, 1, 2),
        ask(Ask::OxygenFalling, "Is the oxygen level falling as well?", T, 3, 4),
        flip("Open it before the main engines are needed", Switch::OxygenGas, true, 4),
        end("Losing both: follow OXYGEN FALLING.", T),
        end("Pressure without loss does no harm until the engines light.", T)});
    put(AlarmId::ShipMethanePressure, "Methane tank pressure low", {
        ask(Ask::MethaneGasOpen, "Is the pressure gas to the methane tank open?", T, 1, 2),
        ask(Ask::MethaneFalling, "Is the methane level falling as well?", T, 3, 4),
        flip("Open it before the main engines are needed", Switch::MethaneGas, true, 4),
        end("Losing both: follow METHANE FALLING.", T),
        end("Pressure without loss does no harm until the engines light.", T)});
    put(AlarmId::BoosterEngine, "Booster engine out", {
        ask(Ask::BayHot, "Is the bay hot as well?", E, 1, 2),
        end("Follow ENGINE BAY HOT first.", E),
        end("Eight engines still reach orbit if the loss comes late. The others burn longer.", E)});
    std::vector<Step> engines;
    static const char* const failed[] = {"Has main engine 1 failed?", "Has main engine 2 failed?", "Has main engine 3 failed?", "Has backup engine 1 failed?",
                                         "Has backup engine 2 failed?", "Has backup engine 3 failed?", "Has backup engine 4 failed?"};
    for (int i = 0; i < 7; ++i) {
        engines.push_back(ask(Ask(int(Ask::Engine1Failed) + i), failed[i], E, 2 * i + 1, 2 * i + 2));
        engines.push_back(flip("Turn it off. That also shuts its fuel line", Switch(int(Switch::Main1) + i), false, 2 * i + 2));
    }
    engines.push_back(ask(Ask::TwoMainsWork, "Do two of the three main engines still work?", E, 15, 16));
    engines.push_back(end("Two are enough to come home and land.", E));
    engines.push_back(end("The four backup engines can do it. Do not wait for more to fail.", E));
    put(AlarmId::EngineFailed, "Engine failed", engines);
    auto bus = [&](Switch cell, const char* off, Ask shorted, Ask idle) {
        return std::vector<Step>{
            ask(shorted, "Is the voltage below 10, or the current far above 150?", P, 1, 3),
            flip(off, cell, false, 2),
            end("That side has a short. Do NOT join the buses: it would take the good one down too. Use the other side's computer and pump.", P),
            ask(idle, "Is the fuel cell on and giving 0 amps?", P, 4, 5),
            flip("The bus is healthy but has no source. Join the buses", Switch::BusTie, true, 5),
            end("Watch both voltages. One cell can carry both, a little low.", P)};
    };
    put(AlarmId::BusA, "Bus A voltage low", bus(Switch::FuelCellA, "Turn fuel cell A off", Ask::BusAShort, Ask::CellAIdle));
    put(AlarmId::BusB, "Bus B voltage low", bus(Switch::FuelCellB, "Turn fuel cell B off", Ask::BusBShort, Ask::CellBIdle));
    put(AlarmId::BatteryLow, "Capsule battery low", {
        ask(Ask::AnyBusAlive, "Is any bus alive?", P, 1, 2),
        flip("Turn the battery off and save it for the way down", Switch::CapsuleBattery, false, 3),
        flip("Turn the power saver on", Switch::PowerSaver, true, 3),
        end("The capsule needs 20% for its parachutes and computer.", P)});
    auto brain = [&](Ask low, Switch computer) {
        return std::vector<Step>{
        ask(low, "Is its bus voltage low as well?", P, 1, 2),
        end("The computer is fine, its power is not. Follow that alarm first.", P),
        ask(Ask::Above60, "Is the electronics bay above 60 C?", K, 3, 4),
        end("It shut down from heat. Cool the bay first: follow ELECTRONICS HOT.", K),
        flip("Turn it off for a few seconds", computer, false, 5),
        flip("Turn it on again. Once. It needs 20 seconds to start", computer, true, 6),
        end("If it fails again, leave it off. One computer is enough to fly.", P)};
    };
    put(AlarmId::Computer1, "Computer 1 failed", brain(Ask::BusALow, Switch::Computer1));
    put(AlarmId::Computer2, "Computer 2 failed", brain(Ask::BusBLow, Switch::Computer2));
    put(AlarmId::Computer3, "Backup computer failed", {
        flip("Turn it off for a few seconds", Switch::Computer3, false, 1),
        flip("Turn it on again. Once. It needs 20 seconds to start", Switch::Computer3, true, 2),
        end("The capsule cannot steer without it. If it stays dead, come home in the ship.", P)});
    put(AlarmId::NoComputer, "No flight computer", {
        flip("Turn the capsule battery on", Switch::CapsuleBattery, true, 1),
        flip("Turn the backup computer on", Switch::Computer3, true, 2),
        end("Nothing steers until one is running.", P)});
    auto loop = [&](Switch valve, Switch pump, const char* v, const char* p) {
        return std::vector<Step>{flip(v, valve, false, 1), flip(p, pump, false, 2), flip("Turn the power saver on", Switch::PowerSaver, true, 3),
                                 end("One loop can cool a ship in power saver. Watch the electronics bay.", K)};
    };
    put(AlarmId::CoolantAFalling, "Loop A coolant falling", loop(Switch::CoolantValveA, Switch::PumpA, "Shut the loop A valve", "Turn the loop A pump off"));
    put(AlarmId::CoolantBFalling, "Loop B coolant falling", loop(Switch::CoolantValveB, Switch::PumpB, "Shut the loop B valve", "Turn the loop B pump off"));
    put(AlarmId::ElectronicsHot, "Electronics hot", {
        flip("Turn the power saver on", Switch::PowerSaver, true, 1),
        ask(Ask::PumpsFine, "Are both pumps running with coolant above 30%?", K, 2, 3),
        end("Then the sensor may be wrong. Pick the other one.", K),
        ask(Ask::StillHeating, "Is it still getting hotter after two minutes?", K, 4, 5, 120),
        end("Computers shut down at 70 C. Come home before that, or leave in the capsule, which cools itself.", K),
        end("It levels off. Come home at the next pass.", K)});
    // Shut the groups one at a time until it stops. Every group takes three steps, starting at `first`.
    auto oneByOne = [&](std::vector<Step>& steps, Ask stopped, const char* question, double wait) {
        static const char* const shut[] = {"Shut thruster group A", "Shut thruster group B", "Shut thruster group C", "Shut thruster group D"};
        const int first = int(steps.size()), leave = first + 12;
        for (int i = 0; i < 4; ++i) {
            const Switch pod = Switch(int(Switch::PodA) + i);
            steps.push_back(flip(shut[i], pod, false, first + 3 * i + 1));
            steps.push_back(ask(stopped, question, J, leave, first + 3 * i + 2, wait));
            steps.push_back(flip("Not that one. Open it again", pod, true, i < 3 ? first + 3 * i + 3 : leave + 1));
        }
        steps.push_back(end("Leave that group shut. Three groups can still turn the ship.", J));
        steps.push_back(end("None of the groups. Something else is pushing or leaking. Look for a tank that is losing.", T));
    };
    std::vector<Step> spin = {
        ask(Ask::ThrustersBusy, "Are the thrusters firing a lot?", J, 3, 1),
        ask(Ask::BothGyrosTurn, "Do both gyros show the turn?", Page::Flight, 3, 2),
        end("One gyro alone: the ship is not turning. Pick the other sensor.", Page::Flight)};
    oneByOne(spin, Ask::PushStopped, "Did the push stop?", 25);
    put(AlarmId::SpinHigh, "Spinning", spin);
    put(AlarmId::SpinCreeping, "Something is turning the ship", spin);
    std::vector<Step> losing = {
        ask(Ask::ThrustersBusy, "Are the thrusters firing a lot?", J, 1, 2),
        end("Then they are working against something. Follow the spin checklist.", J)};
    oneByOne(losing, Ask::FuelStopped, "Has it stopped falling? Give it two minutes", 125);
    put(AlarmId::ThrusterFuelFalling, "Thruster fuel falling", losing);
    put(AlarmId::SensorsDisagree, "Sensors disagree", {
        test("Compare the sensors", Check::Sensors, 1),
        end("Pick the sensor that makes sense, on the page it belongs to.", A)});
    put(AlarmId::SignalLost, "Signals lost", {
        ask(Ask::SeveralLost, "Did several go at the same time?", A, 1, 2),
        end("One cause is likelier than many. See what they share: a bus, or a place in the ship.", P),
        end("Use the other sensor.", A)});
    put(AlarmId::ShieldHot, "Hot behind the heat shield", {
        ask(Ask::InTheAir, "Are you in the air already?", Page::Shield, 1, 2),
        end("Hold the ship steady, belly to the wind. If it climbs past 250 C, leave in the capsule as soon as the air lets you.", Page::Shield),
        test("Look at the heat shield", Check::Shield, 3),
        end("With tiles missing, come home in the capsule. It has its own shield.", Page::Shield)});
    put(AlarmId::ChuteCircuit, "Parachute circuit", {
        test("Test the parachute circuits", Check::Chutes, 1),
        ask(Ask::TwoMainChutes, "Are two of the three large ones good?", Page::Chutes, 2, 3),
        end("Two are enough. It lands harder.", Page::Chutes),
        end("Try to land in the ship.", Page::Flight)});
    put(AlarmId::StageStuck, "Stages did not split", {
        flip("Use the backup release", Switch::BackupSplit, true, 1),
        ask(Ask::FreeOfBooster, "Are you free of the booster?", Page::Flight, 2, 3),
        end("Carry on to orbit.", Page::Flight),
        end("Leave in the capsule.", Page::Flight)});
    constexpr Page D = Page::Docking;
    put(AlarmId::ClosingFast, "Closing too fast", {
        ask(Ask::PortSensorsAgree, "Do both docking sensors show the same range and rate?", D, 2, 1),
        test("Compare the sensors", Check::Sensors, 3),
        end("Push back until the rate is a hundredth of the range or less. Inside 20 m never faster than 0.1 m/s.", D),
        end("Hold where you are. Fly on when you know which sensor is right.", D)});
    put(AlarmId::OffCorridor, "Outside the approach corridor", {
        ask(Ask::PortSensorsAgree, "Do both docking sensors show the same offsets?", D, 2, 1),
        test("Compare the sensors", Check::Sensors, 3),
        end("Stop closing. Slide back to the middle first, then go on.", D),
        end("Hold where you are. Fly on when you know which sensor is right.", D)});
    put(AlarmId::NotCaught, "No capture", {
        ask(Ask::NoseCoverOpen, "Is the nose cover open?", D, 2, 1),
        flip("Open the nose cover", Switch::NoseCover, true, 2),
        ask(Ask::RingOut, "Is the docking ring out?", D, 4, 3),
        flip("Reach out with the docking ring. It takes 30 seconds", Switch::DockingRing, true, 4),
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

const Alert* Panel::alarm(AlarmId id) const {
    for (const Alert& a : alarms_) if (a.id == id) return &a;
    return nullptr;
}

}  // namespace salvus
