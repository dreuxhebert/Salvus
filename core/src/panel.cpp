// Names, units, limits and checklists of the flight deck. What the sensors really say is
// worked out in sensors.cpp.
#include "salvus/panel.hpp"

#include <cmath>
#include <iterator>

namespace salvus {

const char* name(Page p) {
    static const char* names[] = {"Flight", "Alarms", "Engines", "Tanks", "Power", "Cooling", "Cabin", "Thrusters", "Shield", "Parachutes"};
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

        {"booster-oxygen", "Booster oxygen", "%", Page::Tanks, 2, 0, 100, 1},
        {"booster-methane", "Booster methane", "%", Page::Tanks, 2, 0, 100, 1},
        {"booster-oxygen-pressure", "Booster oxygen pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"booster-methane-pressure", "Booster methane pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"booster-bay", "Booster engine bay", "C", Page::Engines, 2, -100, 1100, 0},
        {"ship-oxygen", "Oxygen", "%", Page::Tanks, 2, 0, 100, 2},
        {"ship-methane", "Methane", "%", Page::Tanks, 2, 0, 100, 2},
        {"ship-oxygen-pressure", "Oxygen pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"ship-methane-pressure", "Methane pressure", "kPa", Page::Tanks, 2, 0, 500, 0},
        {"ship-bay", "Ship engine bay", "C", Page::Engines, 2, -100, 1100, 0},
        {"thruster-fuel", "Thruster fuel", "%", Page::Thrusters, 1, 0, 100, 1},
        {"capsule-fuel", "Escape engine fuel", "%", Page::Engines, 1, 0, 100, 1},
        {"capsule-thruster-fuel", "Capsule thruster fuel", "%", Page::Thrusters, 1, 0, 100, 1},

        {"volts-a", "Bus A", "V", Page::Power, 1, 0, 40, 1},
        {"volts-b", "Bus B", "V", Page::Power, 1, 0, 40, 1},
        {"amps-a", "Fuel cell A", "A", Page::Power, 1, 0, 400, 0},
        {"amps-b", "Fuel cell B", "A", Page::Power, 1, 0, 400, 0},
        {"battery", "Capsule battery", "%", Page::Power, 1, 0, 100, 0},

        {"coolant-a", "Loop A coolant", "%", Page::Cooling, 1, 0, 100, 1},
        {"coolant-b", "Loop B coolant", "%", Page::Cooling, 1, 0, 100, 1},
        {"electronics", "Electronics bay", "C", Page::Cooling, 2, -50, 120, 1},

        {"cabin-pressure", "Cabin pressure", "kPa", Page::Cabin, 2, 0, 140, 1},
        {"cabin-temp", "Cabin temperature", "C", Page::Cabin, 1, -40, 80, 1},
        {"air-flow", "Air going in", "g/s", Page::Cabin, 1, 0, 60, 1},
        {"air-supply", "Air supply", "kg", Page::Cabin, 1, 0, 40, 1},
        {"suit-pressure", "Suit pressure", "kPa", Page::Cabin, 1, 0, 140, 0},
        {"suit-oxygen", "Suit oxygen", "min", Page::Cabin, 1, 0, 240, 0},

        {"shield-temp", "Behind the shield", "C", Page::Shield, 2, -150, 600, 0},
        {"hull-temp", "Hull", "C", Page::Shield, 1, -150, 1800, 0}};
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
        {"sensors", "Compare the sensors", "Every pair of sensors against each other and against what makes sense.", Page::Alarms, 30}};
    static_assert(std::size(table) == size_t(Check::Count));
    return table[size_t(c)];
}

// ---- Checklists -----------------------------------------------------------------------------

namespace {
Step ask(const char* text, Page p, int yes, int no) { Step s; s.kind = Step::Question; s.text = text; s.page = p; s.yes = yes; s.no = no; return s; }
Step flip(const char* text, Switch f, bool on, int next) { Step s; s.kind = Step::Flip; s.text = text; s.page = info(f).page; s.flip = f; s.on = on; s.yes = next; return s; }
Step test(const char* text, Check c, int next) { Step s; s.kind = Step::Test; s.text = text; s.page = info(c).page; s.test = c; s.yes = next; return s; }
Step wait(const char* text, Page p, int next) { Step s; s.kind = Step::Wait; s.text = text; s.page = p; s.yes = next; return s; }
Step end(const char* text, Page p = Page::Alarms) { Step s; s.text = text; s.page = p; return s; }

std::vector<Checklist> writeBook() {
    std::vector<Checklist> all(size_t(AlarmId::Count), Checklist{"Keep watching", {end("There is no procedure for this. Watch the reading and compare it with others.")}});
    auto put = [&](AlarmId id, const char* title, std::vector<Step> steps) { all[size_t(id)] = {title, std::move(steps)}; };
    constexpr Page A = Page::Alarms, C = Page::Cabin, P = Page::Power, K = Page::Cooling, T = Page::Tanks, J = Page::Thrusters, E = Page::Engines;

    put(AlarmId::Fire, "Engine bay hot", {
        ask("Do both temperature sensors agree?", E, 1, 5),
        ask("Is the booster still attached?", Page::Flight, 2, 3),
        flip("Fire the booster bottle", Switch::BoosterBottle, true, 4),
        flip("Fire the ship bottle", Switch::ShipBottle, true, 4),
        ask("After 10 seconds, is it cooling down?", E, 6, 7),
        end("One sensor alone is not a fire. Watch the engines for one that drops out.", E),
        end("Fire out. It can come back, so keep engines low.", E),
        end("The fire is not out. Leave the stage, or leave the ship.", Page::Flight)});
    const std::vector<Step> cabin = {
        flip("Seal visors and suits", Switch::SuitsSealed, true, 1),
        ask("Do both cabin pressure sensors show it falling?", C, 2, 6),
        ask("Is more air going in than the usual 0.2 g/s?", C, 3, 6),
        test("Search for the hole", Check::FindHole, 4),
        test("Patch it", Check::PatchHole, 5),
        ask("Does the pressure hold now?", C, 7, 8),
        end("Probably a bad sensor. Pick the other one and keep the suits sealed for a while.", C),
        end("The cabin holds. Come home at the next pass.", C),
        end("The leak goes on. Work out how long air and suits last, and come home before that.", C)};
    put(AlarmId::CabinFalling, "Cabin pressure falling", cabin);
    put(AlarmId::CabinLow, "Cabin pressure low", cabin);
    put(AlarmId::AirFlowHigh, "Cabin uses too much air", {
        ask("Is the air supply going down too?", C, 1, 2),
        test("Air is getting out somewhere. Search for the hole", Check::FindHole, 3),
        end("Flow without loss is a bad flow sensor.", C),
        test("Patch it", Check::PatchHole, 4),
        end("Watch the flow. It should drop back to 0.2 g/s.", C)});
    put(AlarmId::AirSupplyFalling, "Air supply low", {
        flip("Seal visors and suits", Switch::SuitsSealed, true, 1),
        ask("Is a lot of air still going into the cabin?", C, 2, 3),
        flip("Shut the cabin air and keep the rest for later", Switch::CabinAir, false, 3),
        end("Suits last about two hours. Be on the ground before that.", C)});
    put(AlarmId::SuitLow, "Suit oxygen low", {end("Come down now, wherever that is.", C)});
    const std::vector<Step> tank = {
        test("Compare the sensors", Check::Sensors, 1),
        ask("Do both level sensors show it falling?", T, 2, 5),
        ask("Are all engines off?", E, 3, 6),
        flip("Shut the pressure gas to that tank", Switch::OxygenGas, false, 4),
        end("The loss gets slower, not zero. Landing the ship takes 6% in both tanks. Below that, come home in the capsule. Open the gas again before lighting the main engines.", T),
        end("Two sensors that disagree: one of them is wrong. Trust the one that fits what the engines used.", T),
        end("Engines empty the tanks. Compare again when they are off.", T)};
    put(AlarmId::ShipOxygenFalling, "Oxygen falling", tank);
    std::vector<Step> methane = tank;
    methane[3].flip = Switch::MethaneGas;
    put(AlarmId::ShipMethaneFalling, "Methane falling", methane);
    put(AlarmId::ShipOxygenPressure, "Oxygen tank pressure low", {
        ask("Is the pressure gas to the oxygen tank open?", T, 1, 2),
        ask("Is the oxygen level falling as well?", T, 3, 4),
        flip("Open it before the main engines are needed", Switch::OxygenGas, true, 4),
        end("Losing both: follow OXYGEN FALLING.", T),
        end("Pressure without loss does no harm until the engines light.", T)});
    put(AlarmId::ShipMethanePressure, "Methane tank pressure low", {
        ask("Is the pressure gas to the methane tank open?", T, 1, 2),
        ask("Is the methane level falling as well?", T, 3, 4),
        flip("Open it before the main engines are needed", Switch::MethaneGas, true, 4),
        end("Losing both: follow METHANE FALLING.", T),
        end("Pressure without loss does no harm until the engines light.", T)});
    put(AlarmId::BoosterEngine, "Booster engine out", {
        ask("Is the bay hot as well?", E, 1, 2),
        end("Follow ENGINE BAY HOT first.", E),
        end("Eight engines still reach orbit if the loss comes late. The others burn longer.", E)});
    put(AlarmId::EngineFailed, "Engine failed", {
        ask("Do two of the three main engines still work?", E, 1, 2),
        end("Two are enough to come home and land.", E),
        end("The four backup engines can do it. Do not wait for more to fail.", E)});
    auto bus = [&](Switch cell, const char* off) {
        return std::vector<Step>{
            ask("Is the voltage below 10, or the current far above 150?", P, 1, 3),
            flip(off, cell, false, 2),
            end("That side has a short. Do NOT join the buses: it would take the good one down too. Use the other side's computer and pump.", P),
            ask("Is the fuel cell on and giving 0 amps?", P, 4, 5),
            flip("The bus is healthy but has no source. Join the buses", Switch::BusTie, true, 5),
            end("Watch both voltages. One cell can carry both, a little low.", P)};
    };
    put(AlarmId::BusA, "Bus A voltage low", bus(Switch::FuelCellA, "Turn fuel cell A off"));
    put(AlarmId::BusB, "Bus B voltage low", bus(Switch::FuelCellB, "Turn fuel cell B off"));
    put(AlarmId::BatteryLow, "Capsule battery low", {
        ask("Is any bus alive?", P, 1, 2),
        flip("Turn the battery off and save it for the way down", Switch::CapsuleBattery, false, 3),
        flip("Turn the power saver on", Switch::PowerSaver, true, 3),
        end("The capsule needs 20% for its parachutes and computer.", P)});
    const std::vector<Step> brain = {
        ask("Is its bus voltage low as well?", P, 1, 2),
        end("The computer is fine, its power is not. Follow that alarm first.", P),
        ask("Is the electronics bay above 60 C?", K, 3, 4),
        end("It shut down from heat. Cool the bay first: follow ELECTRONICS HOT.", K),
        end("Turn it off, wait five seconds and turn it on again. Once. If it fails again, leave it off.", P)};
    put(AlarmId::Computer1, "Computer 1 failed", brain);
    put(AlarmId::Computer2, "Computer 2 failed", brain);
    put(AlarmId::Computer3, "Backup computer failed", brain);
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
        ask("Are both pumps running with coolant above 30%?", K, 2, 3),
        end("Then the sensor may be wrong. Pick the other one.", K),
        ask("Is it still getting hotter after two minutes?", K, 4, 5),
        end("Computers shut down at 70 C. Come home before that, or leave in the capsule, which cools itself.", K),
        end("It levels off. Come home at the next pass.", K)});
    const std::vector<Step> spin = {
        ask("Do both gyros show the turn?", Page::Flight, 1, 5),
        ask("Is thruster fuel going down?", J, 2, 6),
        flip("Shut thruster group A", Switch::PodA, false, 3),
        ask("Did the push stop?", J, 4, 7),
        end("Leave that group shut. Three groups can still turn the ship.", J),
        end("One gyro alone: the ship is not turning. Pick the other sensor.", Page::Flight),
        end("Something else is pushing. Look for a tank that is losing.", T),
        flip("Not that one. Open A again", Switch::PodA, true, 8),
        end("Try B, then C, then D, one at a time.", J)};
    put(AlarmId::SpinHigh, "Spinning", spin);
    put(AlarmId::SpinCreeping, "Something is turning the ship", spin);
    put(AlarmId::ThrusterFuelFalling, "Thruster fuel falling", {
        ask("Are the thrusters firing a lot?", J, 1, 2),
        end("Then they are working against something. Follow the spin checklist.", J),
        flip("A line is losing. Shut group A", Switch::PodA, false, 3),
        ask("Has it stopped falling?", J, 4, 5),
        end("Leave that group shut.", J),
        flip("Not that one. Open A again", Switch::PodA, true, 6),
        end("Try B, then C, then D, one at a time.", J)});
    put(AlarmId::SensorsDisagree, "Sensors disagree", {
        test("Compare the sensors", Check::Sensors, 1),
        end("Pick the sensor that makes sense, on the page it belongs to.", A)});
    put(AlarmId::SignalLost, "Signals lost", {
        ask("Did several go at the same time?", A, 1, 2),
        end("One cause is likelier than many. See what they share: a bus, or a place in the ship.", P),
        end("Use the other sensor.", A)});
    put(AlarmId::ShieldHot, "Hot behind the heat shield", {
        ask("Are you in the air already?", Page::Shield, 1, 2),
        end("Hold the ship steady, belly to the wind. If it climbs past 250 C, leave in the capsule as soon as the air lets you.", Page::Shield),
        test("Look at the heat shield", Check::Shield, 3),
        end("With tiles missing, come home in the capsule. It has its own shield.", Page::Shield)});
    put(AlarmId::ChuteCircuit, "Parachute circuit", {
        test("Test the parachute circuits", Check::Chutes, 1),
        ask("Are two of the three large ones good?", Page::Chutes, 2, 3),
        end("Two are enough. It lands harder.", Page::Chutes),
        end("Try to land in the ship.", Page::Flight)});
    put(AlarmId::StageStuck, "Stages did not split", {
        flip("Use the backup release", Switch::BackupSplit, true, 1),
        ask("Are you free of the booster?", Page::Flight, 2, 3),
        end("Carry on to orbit.", Page::Flight),
        end("Leave in the capsule.", Page::Flight)});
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
    return std::abs(c[0].value - c[1].value) > (r == Read::ShipOxygen || r == Read::ShipMethane ? 0.012 : 0.03) * span;
}

const Alarm* Panel::alarm(AlarmId id) const {
    for (const Alarm& a : alarms_) if (a.id == id) return &a;
    return nullptr;
}

}  // namespace salvus
