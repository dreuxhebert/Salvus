#include "talk.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace salvus {
namespace {
using V = Voice;
constexpr size_t kRemember = 40;

std::string print(const char* f, double a) { char b[160]; std::snprintf(b, sizeof b, f, a); return b; }
std::string print(const char* f, double a, double c) { char b[160]; std::snprintf(b, sizeof b, f, a, c); return b; }
std::string count(int n) { static const char* const w[] = {"No", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"}; return w[std::clamp(n, 0, 9)]; }

// Reading an alarm out loud: who does it, and in which words. Only what the display says.
struct Spoken { V who; const char* text; int read; };
Spoken spoken(AlarmId id) {
    const auto r = [](Read x) { return int(x); };
    switch (id) {
        case AlarmId::Fire: return {V::Engineer, "Engine bay is hot. %.0f degrees.", r(Read::ShipBayTemp)};
        case AlarmId::CabinFalling: return {V::Specialist, "Cabin pressure is falling. %.1f.", r(Read::CabinPressure)};
        case AlarmId::CabinLow: return {V::Specialist, "Cabin pressure is low! %.0f.", r(Read::CabinPressure)};
        case AlarmId::AirSupplyFalling: return {V::Specialist, "Air supply is down to %.0f kilos.", r(Read::AirSupply)};
        case AlarmId::AirFlowHigh: return {V::Specialist, "We're using too much air. Why?", -1};
        case AlarmId::AirStale: return {V::Specialist, "The air is getting stale. Carbon dioxide is up.", -1};
        case AlarmId::SuitLow: return {V::Specialist, "Suit oxygen, %.0f minutes left.", r(Read::SuitOxygen)};
        case AlarmId::CabinHot: return {V::Specialist, "It's getting hot in here. %.0f degrees.", r(Read::CabinTemp)};
        case AlarmId::ShipOxygenFalling: return {V::Pilot, "Oxygen is going down. %.1f percent.", r(Read::ShipOxygen)};
        case AlarmId::ShipMethaneFalling: return {V::Pilot, "Methane is going down. %.1f percent.", r(Read::ShipMethane)};
        case AlarmId::ShipOxygenPressure: return {V::Pilot, "Oxygen tank pressure is low. %.0f.", r(Read::ShipOxygenPressure)};
        case AlarmId::ShipMethanePressure: return {V::Pilot, "Methane tank pressure is low. %.0f.", r(Read::ShipMethanePressure)};
        case AlarmId::BoosterOxygen: return {V::Pilot, "Booster oxygen, %.0f percent.", r(Read::BoosterOxygen)};
        case AlarmId::BoosterEngine: return {V::Pilot, "We lost a booster engine.", -1};
        case AlarmId::EngineFailed: return {V::Pilot, "Engine failure light.", -1};
        case AlarmId::BusA: return {V::Engineer, "Bus A is dropping. %.1f volts.", r(Read::VoltsA)};
        case AlarmId::BusB: return {V::Engineer, "Bus B is dropping. %.1f volts.", r(Read::VoltsB)};
        case AlarmId::BatteryLow: return {V::Engineer, "Capsule battery, %.0f percent.", r(Read::Battery)};
        case AlarmId::Computer1: return {V::Engineer, "Computer one just dropped out.", -1};
        case AlarmId::Computer2: return {V::Engineer, "Computer two just dropped out.", -1};
        case AlarmId::Computer3: return {V::Engineer, "The backup computer is out.", -1};
        case AlarmId::NoComputer: return {V::Commander, "No computers. Nobody is flying this thing.", -1};
        case AlarmId::CoolantAFalling: return {V::Engineer, "Loop A coolant is falling. %.0f percent.", r(Read::CoolantA)};
        case AlarmId::CoolantBFalling: return {V::Engineer, "Loop B coolant is falling. %.0f percent.", r(Read::CoolantB)};
        case AlarmId::ElectronicsHot: return {V::Engineer, "Electronics are heating up. %.0f degrees.", r(Read::BayElectronics)};
        case AlarmId::SpinHigh: return {V::Pilot, "We're spinning.", -1};
        case AlarmId::SpinCreeping: return {V::Pilot, "Something keeps turning us.", -1};
        case AlarmId::ThrusterFuelFalling: return {V::Pilot, "Thruster fuel is going down. %.0f percent.", r(Read::ThrusterFuel)};
        case AlarmId::SensorsDisagree: return {V::Engineer, "Two sensors don't agree. Which one is right?", -1};
        case AlarmId::SignalLost: return {V::Engineer, "I just lost some readings.", -1};
        case AlarmId::ShieldHot: return {V::Specialist, "It's hot behind the heat shield. %.0f degrees.", r(Read::ShieldTemp)};
        case AlarmId::ChuteCircuit: return {V::Specialist, "I have a parachute circuit light.", -1};
        case AlarmId::StageStuck: return {V::Pilot, "The stages didn't split!", -1};
        case AlarmId::ClosingFast: return {V::Engineer, "Too fast! Closing at %.2f.", r(Read::RangeRate)};
        case AlarmId::OffCorridor: return {V::Engineer, "We're outside the corridor.", -1};
        case AlarmId::NotCaught: return {V::Pilot, "The latches didn't catch.", -1};
        case AlarmId::Count: break;
    }
    return {V::Commander, "New alarm.", -1};
}

// The same alarm in the words of a report to the ground
const char* reported(AlarmId id) {
    switch (id) {
        case AlarmId::Fire: return "The engine bay reads hot.";
        case AlarmId::CabinFalling: case AlarmId::CabinLow: return "We're losing cabin pressure.";
        case AlarmId::AirSupplyFalling: return "Our air supply is going down.";
        case AlarmId::AirFlowHigh: return "The cabin is using too much air.";
        case AlarmId::AirStale: return "The air in the cabin is getting stale.";
        case AlarmId::SuitLow: return "Suit oxygen is getting low.";
        case AlarmId::CabinHot: return "The cabin is heating up.";
        case AlarmId::ShipOxygenFalling: return "We're losing oxygen from the main tank.";
        case AlarmId::ShipMethaneFalling: return "We're losing methane.";
        case AlarmId::ShipOxygenPressure: case AlarmId::ShipMethanePressure: return "Tank pressure is low.";
        case AlarmId::EngineFailed: return "We have an engine failure light.";
        case AlarmId::BusA: return "Power bus A is dropping.";
        case AlarmId::BusB: return "Power bus B is dropping.";
        case AlarmId::BatteryLow: return "The capsule battery is low.";
        case AlarmId::Computer1: case AlarmId::Computer2: case AlarmId::Computer3: return "We lost a computer.";
        case AlarmId::NoComputer: return "All computers are down.";
        case AlarmId::CoolantAFalling: case AlarmId::CoolantBFalling: return "We're losing coolant.";
        case AlarmId::ElectronicsHot: return "The electronics are running hot.";
        case AlarmId::SpinHigh: return "We're spinning.";
        case AlarmId::SpinCreeping: return "Something keeps turning the ship.";
        case AlarmId::ThrusterFuelFalling: return "Thruster fuel is going down.";
        case AlarmId::SensorsDisagree: return "We have two sensors that don't agree.";
        case AlarmId::SignalLost: return "We lost several readings at once.";
        case AlarmId::ShieldHot: return "It's getting hot behind the heat shield.";
        case AlarmId::ChuteCircuit: return "We have a parachute circuit light.";
        case AlarmId::ClosingFast: return "We're coming in too fast.";
        case AlarmId::OffCorridor: return "We've drifted out of the corridor.";
        case AlarmId::NotCaught: return "We touched, but the latches did not catch.";
        default: return "We have a new alarm.";
    }
}

// The autopilot writes down a decision as the log would. This is how the commander says it. Empty: others say it
std::string aloud(std::string s) {
    for (const char* told : {"Orbit reached", "Contact and capture", "Hatch open"}) if (s.starts_with(told)) return "";
    static const std::pair<const char*, const char*> words[] = {
        {"The pilot takes the sticks for", "Pilot, the sticks are yours for"},
        {"The crew takes", "We take"}, {"The crew leaves", "We leave"}, {"The crew stays", "We stay"}, {"the crew stays", "we stay"}, {"the crew is", "we are"}, {"The crew is", "We are"},
        {"crew takes", "we take"}, {"crew rides", "we ride"}, {"crew will ride", "we will ride"}, {"getting the crew off", "we're getting off"},
        {" and shuts the hatch", " and shut the hatch"}, {" and leaves the ship", " and leave the ship"}, {" and waits for", " and wait for"}, {"we are leaving now", "we're leaving now"},
        {"metres", "meters"}, {" min,", " minutes,"}, {" min.", " minutes."}, {": ", ". "}};
    for (const auto& [from, to] : words) for (size_t at; (at = s.find(from)) != std::string::npos;) s.replace(at, std::strlen(from), to);
    for (size_t i = 0; i < s.size(); ++i) if (i == 0 || (i > 1 && s[i - 2] == '.' && s[i - 1] == ' ')) s[i] = char(std::toupper(s[i]));
    if (!s.empty() && s.back() != '.' && s.back() != '!' && s.back() != '?') s += '.';
    return s;
}

// What a test found, read out with a stop after each item
std::string readOut(Check c, std::string s) {
    for (size_t at; c == Check::Seal && (at = s.find(" kPa")) != std::string::npos;) s.replace(at, 4, " kilopascals");
    if (c == Check::Sensors || c == Check::Thrusters)
        for (const auto& [from, to] : {std::pair{": ", ". "}, {", or", " or"}, {" one,", " one"}, {", ", ". "}, {" and more", ". And more"}}) for (size_t at; (at = s.find(from)) != std::string::npos;) s.replace(at, std::strlen(from), to);
    return s;
}

// Every point where control has to say go: what the crew asks, and what the answer is about
struct PollWords { const char* ask; const char* what; };
// The work on the timeline, as the crew reports it and as control asks for it
struct WorkWords { const char* done; const char* late; };
const WorkWords kWork[] = {
    {"Orbit check is done.", "We're still waiting for your orbit check."}, {"", "We're still waiting for the thruster test."}, {"", "We're still waiting for the engine test."},
    {"Power and cooling check is done.", "We're still waiting for the power and cooling check."}, {"Cabin air check is done.", "We're still waiting for the cabin air check."}, {"Tank and fuel check is done.", "We're still waiting for the tank and fuel check."},
    {"", ""}, {"", "We're still waiting for you to compare the docking sensors."}, {"Docking gear is ready.", "The docking gear should be ready by now."},
    {"", "The leak check should be done by now."}, {"", "The station is waiting for you to open the hatch."}, {"", "We're still waiting for the tests before undocking."},
    {"", "You should have undocked by now."}, {"Docking gear is stowed.", "Your docking gear is still out. Stow it."}, {"We're ready for the way home.", "You should be ready for the way home by now."}};
static_assert(std::size(kWork) == size_t(Work::Count));

// Numbers for a burn, the way they are read up: start, three speeds, how long
std::string numbers(const Sim& sim, const Pad& pad) {
    const int at = int(std::lround(std::max(0.0, sim.clock(pad.time))));
    const int lasts = int(std::lround(std::max(1.0, pad.lasts)));
    auto many = [](int n) { return n == 1 ? "" : "s"; };
    char b[240];
    std::snprintf(b, sizeof b, "Start at %d hour%s, %d minute%s, %d second%s. Ahead %.2f. Up %.2f. Right %.2f. It lasts %d second%s.", at / 3600, many(at / 3600), at / 60 % 60, many(at / 60 % 60), at % 60, many(at % 60),
                  pad.speed.x, pad.speed.y, pad.speed.z, lasts, many(lasts));
    std::string s = b;
    for (size_t p; (p = s.find("-0.00")) != std::string::npos;) s.erase(p, 1);
    return s;
}

const PollWords kPolls[] = {
    {"Control, Salvus. Ready to leave the parking orbit.", "to climb to the station"}, {"Control, Salvus. Ready for the approach.", "for the approach"},
    {"Control, Salvus. Holding. Ready to come inside two hundred meters.", "to enter the keep out zone"}, {"Control, Salvus. Holding at twenty meters. Ready to dock.", "for docking"},
    {"Control, Salvus. Ready to open the hatch.", "to open the hatch"}, {"Control, Salvus. All aboard, hatch is shut. Ready to undock.", "for undocking"},
    {"Control, Salvus. Ready for the deorbit burn.", "for the deorbit burn"}};
}  // namespace

const char* name(Voice v) {
    static const char* const names[] = {"COMMANDER", "PILOT", "ENGINEER", "SPECIALIST", "SALVUS", "MISSION CONTROL", "STATION"};
    return names[size_t(v) % std::size(names)];
}

std::vector<std::string> Talk::phrases(const std::string& text) {
    std::vector<std::string> out;
    std::string part;
    auto flush = [&](bool number) {
        const size_t a = part.find_first_not_of(" ,"), b = part.find_last_not_of(" ,");
        if (a != std::string::npos && part.find_first_not_of(" ,.!?:;") != std::string::npos) out.push_back(part.substr(a, b - a + 1) + (number ? "," : ""));     // the comma keeps the voice up
        part.clear();
    };
    auto digit = [&](size_t i) { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
    auto below100 = [&](int n) {
        static const char* const small[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
        static const char* const tens[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
        if (n < 20) { out.push_back(small[n]); return; }
        out.push_back(tens[n / 10]);
        if (n % 10) out.push_back(small[n % 10]);
    };
    for (size_t i = 0; i < text.size();) {
        const bool minus = text[i] == '-' && digit(i + 1) && (i == 0 || text[i - 1] == ' ');
        if (digit(i) || minus) {
            flush(true);
            if (minus) { out.push_back("minus"); ++i; }
            size_t k = i;
            while (digit(k)) ++k;
            const int n = k - i < 7 ? std::stoi(text.substr(i, k - i)) : 0;
            if (n >= 1000) { if (n >= 100000) { below100(n / 100000); out.push_back("hundred"); } if (n / 1000 % 100 || n < 100000) below100(n / 1000 % 100); out.push_back("thousand"); }
            if (n % 1000 >= 100) { below100(n % 1000 / 100); out.push_back("hundred"); }
            if (n % 100 || n == 0) below100(n % 100);
            i = k;
            if (text[i] == '.' && digit(i + 1)) { out.push_back("point"); for (++i; digit(i); ++i) below100(text[i] - '0'); }
            continue;
        }
        part += text[i];
        const bool stop = (text[i] == '.' || text[i] == '!' || text[i] == '?') && (i + 1 == text.size() || text[i + 1] == ' ');
        ++i;
        if (stop) flush(false);
    }
    flush(false);
    return out;
}

std::vector<std::pair<Voice, std::string>> Talk::rehearsal() {
    std::vector<std::pair<Voice, std::string>> all;
    const std::string everyNumber = "0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 30 40 50 60 70 80 90 100 1000 -1.0";
    for (int v = 0; v < int(Voice::Count); ++v) if (Voice(v) != Voice::Salvus) all.push_back({Voice(v), everyNumber});
    for (int i = 0; i < int(AlarmId::Count); ++i) {
        const Spoken s = spoken(AlarmId(i));
        all.push_back({s.who, s.read < 0 ? s.text : print(s.text, 1)});
        all.push_back({Voice::Commander, std::string("Control, Salvus. ") + reported(AlarmId(i))});
    }
    // The answers to every request
    for (const PollWords& w : kPolls) {
        all.push_back({Voice::Commander, w.ask});
        for (const char* no : {"", "no "}) all.push_back({Voice::Control, std::string("You are ") + no + "go " + w.what + "."});
        all.push_back({Voice::Commander, std::string("Go ") + w.what + "."});
    }
    for (const char* s : {"Salvus, Control. Hold where you are.", "Salvus, Control. Copy, a little short. We'll make up for it in the next one.", "Salvus, Control. Copy, a little long. We'll take it out in the next one.",
                          "Salvus, Control. Copy. Only one of your two sensors says so. Compare them before you touch anything.", "Salvus, Control. Copy, you're coming down early. Recovery teams are moving to where you will land.",
                          "Salvus, Control. We lost your signal. Do you read? Salvus, Control. Comm check.", "Salvus, Control. Copy. You're safe there. We'll work out your ride home.",
                          "Salvus, Control. We see them. Beautiful.", "Salvus, Control. Copy, capsule only. Rescue teams are on their way to you.", "Salvus, Control. Copy, you're down. Welcome home. The recovery team is on its way."}) all.push_back({Voice::Control, s});
    for (const char* s : {"Copy. No go. We're holding.", "Control, Salvus. We are leaving the ship. All four in the capsule.", "Control, Salvus. All four of us are on the station. The hatch is shut behind us.", "Control, Salvus. Main parachutes are open.", "Control, Salvus. We are on the ground."})
        all.push_back({Voice::Commander, s});
    for (const char* s : {"Contact. No capture. Backing off.", "Stopped. Off the line! A little off, correcting. On the line.", "Bruised, but still here.", "All good here.", "The booster is still attached!",
                          "Small parachutes are out.", "Main parachutes open. Hang on.", "Thrusters on. Engines on."}) all.push_back({Voice::Pilot, s});
    all.push_back({Voice::Engineer, "A parachute just tore!"});
    for (int i = 0; i < int(Read::Count); ++i) all.push_back({Voice::Engineer, info(Read(i)).label + std::string(".")});
    all.push_back({Voice::Engineer, readOut(Check::Sensors, "These pairs differ: Range and more.")});
    all.push_back({Voice::Engineer, readOut(Check::Sensors, "Every pair agrees.")});
    for (const WorkWords& w : kWork) {
        if (*w.done) all.push_back({Voice::Commander, std::string("Control, Salvus. ") + w.done});
        if (*w.late) all.push_back({Voice::Control, std::string("Salvus, Control. ") + w.late});
    }
    for (const char* name : {"Boost", "Midcourse", "Climb", "Close", "Coelliptic", "Transfer", "Approach", "Departure", "Deorbit"}) {
        for (const char* s : {"Start at 1 hour, 1 minute, 1 second. Ahead -1.0. Up 1.0. Right 1.0. It lasts 1 second.", "Start at 2 hours, 2 minutes, 2 seconds. Ahead -1.0. Up 1.0. Right 1.0. It lasts 2 seconds."}) {
            const std::string said = std::string("Numbers for the ") + name + " burn. " + s;
            all.push_back({Voice::Control, "Salvus, Control. " + said});
            all.push_back({Voice::Pilot, "Copy. " + said});
        }
        for (const char* on : {"Engines on.", "Thrusters on."}) all.push_back({Voice::Pilot, std::string(name) + " burn. " + on});
    }
    for (const char* s : {"Salvus, Control. We see your numbers in the computer. They match ours.", "Salvus, Control. Stop. Your numbers do not match ours. Check every line before you enable.", "Salvus, Control. One minute to the burn, and we see nothing in your computer.",
                          "Salvus, Control. That number is not what we see. Read the gauge again.", "Salvus, Control. Copy, thank you.", "Salvus, Control. Copy. That took a while. Keep an eye on the timeline.",
                          "Salvus, Control. That is too much. Leave the hatch shut and run the check again.", "Salvus, Control. Copy, burn stopped. Tell us what you see.", "Salvus, Control. We saw no burn. We'll work out new numbers."}) all.push_back({Voice::Control, s});
    for (const char* s : {"Control, Salvus. Leak check is done. 5.0 kilopascals an hour lost between the hatches.", "The hooks are not closed, so there is nothing to seal."}) all.push_back({Voice::Engineer, s});
    for (const char* group : {"A", "B", "C", "D"}) all.push_back({Voice::Engineer, readOut(Check::Thrusters, std::string("No push, or a weak one, from group ") + group + ", A, B, C, D.")});
    for (const char* s : {"No good answer from main 1, main 2, backup 3.", "No good answer from backup 3.", "A crater and a few chipped tiles.", "The patch sits, but it still whistles a little.", "Nothing to patch. Find the hole first.", "No picture. The hull camera hangs on bus B.",
                          "No answer from any engine: the ship has no power.", "4 of 2 small and 3 of 3 large ones answer."}) all.push_back({Voice::Engineer, s});
    for (int i = 0; i < kSpots; ++i) {
        all.push_back({Voice::Engineer, std::string("50 decibels at ") + name(Spot(i)) + "."});
        all.push_back({Voice::Engineer, std::string("Control, Salvus. The patch is on at ") + name(Spot(i)) + "."});
    }
    // Rare decisions, and the reasons for a no go, which both the commander and control may read out
    for (const char* what : {"oxygen", "methane", "air", "cooling", "thruster fuel"}) {
        const std::string it = std::string("The ") + what;
        for (const char* rest : {" lasts about 2 hours and the station is 5 hours away. The base is closer, so the ship turns back.", " lasts about 40 minutes and the station is 50 minutes away. The ship turns back and looks for a way down.",
                                 " will not last until the base comes round in 9 hours. The crew stays on the station and leaves the ship at the port.", " will not last until the base comes round in 50 minutes.",
                                 " is running out faster than the way to the base takes. Down now, wherever that is.", " lasts about 40 min, the next pass over the base is in 2 hours. Looking for land under the path.", " lasts about 2 hours, the next pass over the base is in 40 min."})
            all.push_back({Voice::Commander, aloud(it + rest)});
    }
    for (const char* last : {"one computer", "one power bus", "one cooling loop", "three thruster groups, and it needs three"})
        for (const char* rest : {". The base is 2 hours away and the station 5 hours, so the ship turns back.", ". The base is 50 minutes away and the station 55 minutes, so the ship turns back.", ". The station is the closest safe place, so the flight goes on."})
            all.push_back({Voice::Commander, aloud(std::string("The ship is down to ") + last + rest)});
    for (const char* why : {"The heat shield is missing too many tiles.", "Too few engines are left to land on.", "Fewer than three thruster groups answer.", "No computer in the ship is running.", "There is too little left in the tanks to land.",
                            "There is too little thruster fuel for the way down.", "The engine bay is hot.", "Fewer than three thruster groups answer, so the ship could not stop or turn for certain.", "No engine answers.",
                            "There is too little thruster fuel to stop and back away.", "A tank is losing too much. The jet from the leak would push the ship about next to the station.", "Neither docking sensor sees the port.",
                            "The two docking sensors tell different stories.", "The seal leaks.",
                            "The engine and thruster tests are not done yet.", "The docking sensors have not been compared yet.", "The docking gear is not ready."})
        for (Voice who : {Voice::Commander, Voice::Control}) all.push_back({who, why});
    for (const char* s : {"The ship swings, so that was the wrong gyro. Taking the other one.", "It can still reach the station, and the crew is safe there.", "The ship goes back to the port.", "The ship stays away from the station and turns back.", "Nobody goes home in this ship. The crew stays on the station and waits for another one.",
                          "The ship's engine bay is burning. Everyone to the station, hatch shut, and let go of the ship before it hurts the station.", "The leak in the cabin will not close, and the station loses its air through it. The crew stays on the station and shuts the hatch.",
                          "The ship has no power left, and without it no engine and no thruster. The crew takes the capsule.", "The ship cannot turn any more. The crew takes the capsule.", "No engine answers. The crew takes the capsule home.",
                          "No go for the approach yet. The ship stays on its lower orbit.", "The latches did not catch. Backing out to 20 metres for another try.", "Not lined up well enough. Backing out to 20 metres for another try.",
                          "Everything answers. The flight to the station goes on.", "The ship can live with what is broken. The flight to the station goes on.", "Something came through the cabin wall. Someone is hurt. Visors down, everyone."})
        all.push_back({Voice::Commander, aloud(s)});
    for (const char* s : {"Control, Salvus. We are turning back. We won't make it to the station.", "Station, Salvus. We have a problem. We're coming back to the port."}) all.push_back({Voice::Commander, s});
    all.push_back({Voice::Control, "Salvus, Control. Copy, turning back. That's your call, and we support it. We'll find you a way down."});
    all.push_back({Voice::Station, "Salvus, Station. Copy. The port is free. Come back in."});
    return all;
}

// ---- Taking turns ---------------------------------------------------------------------------------

void Talk::reset() { auto keep = std::move(lasts); *this = Talk{}; lasts = std::move(keep); }

// Different words for the same thing, never the same twice in a row
std::string Talk::pick(std::initializer_list<const char*> words) { return *(words.begin() + picks_++ % int(words.size())); }

// Conversations wait their turn. A heavy one pushes aside everything that is not as important.
void Talk::talk(std::vector<Turn> turns, int weight, double patience) {
    const bool speaking = !queue_.empty() && queue_.front().line.start >= 0;
    if (weight < 1 && !queue_.empty()) return;                 // small talk only when it is quiet
    if (weight > 1) {
        for (size_t i = queue_.size(); i-- > (speaking ? 1u : 0u);) if (queue_[i].weight < weight) queue_.erase(queue_.begin() + long(i));
        if (speaking && queue_.front().weight < weight) queue_.front().line.end = std::min(queue_.front().line.end, clock_ + 0.1);
    }
    if (queue_.size() > 7) return;
    const int talk = nextTalk_++;
    for (Turn& t : turns) {
        if (!aboard(t.who)) t.radio = true;
        const double gap = t.gap >= 0 ? t.gap : &t == turns.data() ? 0.2 : t.radio ? 1.1 : 0.3;        // the signal goes by way of a satellite
        Line l{t.who, std::move(t.text), t.radio};
        const double said = lasts ? lasts(l.who, l.text) : -1;
        l.end = said > 0 ? said + (l.radio ? 0.75 : 0.35) : 1.1 + 0.050 * double(l.text.size());       // a length until it starts
        queue_.push_back({std::move(l), gap, weight, talk, now_ + patience});
    }
}

const Talk::Line* Talk::speaking() const {
    return !queue_.empty() && queue_.front().line.start >= 0 && clock_ >= queue_.front().line.start ? &queue_.front().line : nullptr;
}

void Talk::update(const Sim& sim, const Autopilot& pilot, Flier inCharge, double dt) {
    clock_ += dt;
    now_ = sim.time();
    link(sim, dt);
    const bool late = lastTime_ < 0 && now_ > 3;               // joining in the middle of a flight
    listenIn(sim, pilot, inCharge);
    if (late) queue_.clear();
    lastTime_ = now_;

    if (!queue_.empty() && queue_.front().line.start >= 0 && clock_ > queue_.front().line.end) {
        const int talk = queue_.front().talk;
        queue_.pop_front();
        quietSince_ = clock_;
        for (Queued& q : queue_) if (q.talk == talk) q.expires = 1e18;             // once begun, a conversation is finished
    }
    while (!queue_.empty() && queue_.front().line.start < 0 && (now_ > queue_.front().expires || (queue_.front().line.radio && !linked_))) queue_.pop_front();
    if (!queue_.empty() && queue_.front().line.start < 0) {
        Queued& q = queue_.front();
        q.line.start = std::max(clock_, quietSince_) + q.gap;
        q.line.end += q.line.start;
        q.line.id = nextId_++;
        q.line.time = now_;
        if (q.line.radio) { heard_.push_back(q.line); if (heard_.size() > kRemember) heard_.pop_front(); }
    }
}

void Talk::link(const Sim& sim, double dt) {
    const Body* home = sim.crewBody();
    // Glowing air lets no signal through
    double want = !home ? 0 : sim.scenario().strike ? (sim.silent() ? 0 : 1) : 1 - smoothstep(90000, 220000, home->heatFlux);
    const Panel& p = sim.panel();
    const bool power = p.powered(0) || p.powered(1) || !p.ship() || (p.isOn(Switch::CapsuleBattery) && p.reading(Read::Battery).value > 1);
    if (!power) want = 0;
    signal_ += (want - signal_) * (1 - std::exp(-dt * 2));
    const bool was = linked_;
    linked_ = linked_ ? want > 0.15 : want > 0.6;
    if (was && !linked_) lostAt_ = now_;
}

void Talk::listenIn(const Sim& sim, const Autopilot& pilot, Flier inCharge) {
    const Body* home = sim.crewBody();
    if (!home || home->status == BodyStatus::Destroyed || sim.outcome().crewHealth <= 0.05 || sim.outcome().crew == CrewFate::Lost) {
        // Nobody answers any more
        for (size_t i = queue_.size(); i-- > 0;) if (aboard(queue_[i].line.who)) queue_.erase(queue_.begin() + long(i));
        if (known_.unanswered == 0) { known_.unanswered = 1; lostAt_ = clock_; }
        linked_ = true;
        if (known_.unanswered < 4 && clock_ - lostAt_ > 5 + 9 * (known_.unanswered - 1)) {
            ++known_.unanswered;
            call(V::Control, known_.unanswered == 2 ? "Salvus, Control. We lost your signal. Do you read?" : known_.unanswered == 3 ? "Salvus, Control. Comm check." : "Salvus, Control.");
        }
        return;
    }
    cabin(sim, pilot, inCharge == Flier::Salvus, inCharge == Flier::You);
    if (sim.scenario().strike) {            // the finished mission. The older ones have no radio
        ascent(sim, pilot);
        trouble(sim, pilot);
        if (sim.station()) { polls(pilot); burns(sim, pilot, inCharge == Flier::You); timeline(sim); station(sim, pilot); }
        homeward(sim, pilot);
    }
    known_.phase = pilot.phase();
    known_.capsule = pilot.capsulePhase();
}

// ---- Among the crew -----------------------------------------------------------------------------------

void Talk::cabin(const Sim& sim, const Autopilot& pilot, bool ai, bool byHand) {
    const double t = now_;
    const Panel& panel = sim.panel();
    const Emergency& e = pilot.emergency();
    const Body* home = sim.crewBody();
    const Body* stack = sim.stack();
    const bool onShip = home == stack;                     // the capsule still sits on the ship

    for (; known_.events < sim.events().size(); ++known_.events) {
        const Event& v = sim.events()[known_.events];
        if (v.secret || v.time < t - 3) continue;          // nobody on board knows about those
        if (v.type == EventType::Liftoff) { say(V::Commander, "Liftoff."); known_.liftoff = v.time; }
        if (v.type == EventType::ChuteTorn && !onShip) say(V::Engineer, "A parachute just tore!");
        if (v.type == EventType::StagingFailed) say(V::Pilot, "The booster is still attached!", 2);
    }
    if (panel.jolt() >= 0 && panel.jolt() != known_.jolt) {
        known_.jolt = panel.jolt();
        if (t - known_.jolt < 3) {
            const bool hard = panel.joltSize() > 0.5;
            std::vector<Turn> turns{{hard ? V::Pilot : V::Specialist, false, hard ? "What was that?!" : "Did you hear that?"}};
            if (!sim.scenario().strike) turns.push_back({V::Commander, false, hard ? "I felt it. Check your screens." : "Something knocked. Check your screens."});
            talk(std::move(turns), 2);
        }
    }
    if (onShip && stack->has(ModuleKind::Booster)) {
        // Reading the gauges out loud while the decision is being made
        if (e.active && !known_.emergency) { known_.emergency = true; known_.lost = 0; }
        if (e.active && e.lost > known_.lost) {
            say(V::Pilot, count(e.lost) + (e.lost == 1 ? " engine" : " engines") + " out, " + std::to_string(e.engines) + " still running.");
            known_.lost = e.lost;
        }
        if (e.active && e.fire && !known_.fire) say(V::Engineer, print("Engine bay is hot, %.0f degrees.", e.bayTemp - 273));
        if (e.active && e.leak && !known_.leak) say(V::Specialist, e.emptyIn < 600 ? print("Oxygen is dropping fast. Empty in %.0f seconds.", e.emptyIn) : "Oxygen is dropping faster than it should.");
        if (e.active && e.lift < 1 && !known_.weak) { known_.weak = true; say(V::Pilot, "We can't hold our own weight."); }
        if (e.active && e.choice == Plan::Judge && !known_.thinking && t - e.start > 1.2) {
            known_.thinking = true;
            if (ai) say(V::Specialist, "What do we do, Salvus?"); else say(V::Commander, "Everyone keep reading. I need the numbers.");
        }
        if (known_.fire && !e.fire && e.active) say(V::Engineer, "The bay is cooling down.");
        if (e.active && e.thinAir && !known_.thin && e.choice == Plan::HoldThenSplit) { known_.thin = true; say(V::Pilot, "The air is thin enough now."); }
        known_.fire = e.fire; known_.leak = known_.leak || e.leak;
    } else if (onShip) {
        if (known_.booster && sim.scenario().start == StartPoint::Pad) say(V::Engineer, "We're clear of the booster.");
        known_.booster = false;
        if ((pilot.phase() == Phase::Orbit || pilot.phase() == Phase::Phasing) && t - known_.liftoff > 700 && once("view")) say(V::Specialist, "Would you look at that.", 0);
    }
    // New alarms, the worst first. The crew only gets to a few of them; the display has them all.
    for (Level level : {Level::Emergency, Level::Warning, Level::Caution}) for (const Alert& a : panel.alarms()) {
        if (a.level != level || !a.active || known_.alerts[size_t(a.id)] || t - a.since < 0.5) continue;
        known_.alerts[size_t(a.id)] = true;
        if (known_.emergency && e.active && (a.id == AlarmId::Fire || a.id == AlarmId::BoosterEngine || a.id == AlarmId::BoosterOxygen)) continue;   // said above
        const Spoken s = spoken(a.id);
        say(s.who, s.read < 0 ? s.text : print(s.text, panel.reading(a.id == AlarmId::Fire && stack && stack->has(ModuleKind::Booster) ? Read::BoosterBayTemp : Read(s.read)).value), level == Level::Emergency ? 2 : 1);
    }
    if (home->heatFlux > 120000 && once("glow")) say(V::Specialist, "Fire outside the windows. That's just the air.", 0);

    if (pilot.decisionTime() > 0 && pilot.decisionTime() != known_.decision) {
        known_.decision = pilot.decisionTime();
        const bool fresh = t - known_.decision < 5;
        if (std::string said = aloud(pilot.decision()); fresh && !byHand && !said.empty()) {              // whoever flies decides for themselves
            std::vector<Turn> turns{{ai ? V::Salvus : V::Commander, false, std::move(said)}};
            if (ai && (e.active || pilot.capsulePhase() == CapsulePhase::Escape)) turns.push_back({V::Commander, false, "Copy, Salvus."});
            talk(std::move(turns), 2);
        }
    }
    if (const CapsulePhase c = pilot.capsulePhase(); c != known_.capsule) {
        if (c == CapsulePhase::Drogues) say(V::Pilot, "Small parachutes are out.");
        if (c == CapsulePhase::Mains) say(V::Pilot, "Main parachutes open. Hang on.");
    }
    if (home->atRest() && once("down")) {
        talk({{V::Commander, false, "We're down. Is everyone okay?"}, {V::Pilot, false, sim.outcome().crewHealth > 0.9 ? "All good here." : "Bruised, but still here."}}, 2);
        if (sim.scenario().strike) talk({{V::Commander, true, "Control, Salvus. We are on the ground."}, {V::Control, true, "Salvus, Control. Copy, you're down. Welcome home. The recovery team is on its way."}}, 1, 90);
    }
}

// ---- With the ground --------------------------------------------------------------------------------------

void Talk::ascent(const Sim& sim, const Autopilot& pilot) {
    const Panel& p = sim.panel();
    const Body* stack = sim.stack();
    if (!stack || stack != sim.crewBody()) return;
    auto now = [&](Read r) { return p.reading(r).value; };
    const double up = known_.liftoff >= 0 ? now_ - known_.liftoff : -1;
    const bool boosting = stack->has(ModuleKind::Booster), trouble = pilot.emergency().active || !p.alarms().empty();
    if (pilot.phase() == Phase::Countdown && now_ > 0.4 && now_ < 3 && once("go"))
        talk({{V::Control, true, "Salvus, Control. All stations are go. You are go for launch."}, {V::Commander, true, "Go for launch.", 0.5}});
    if (up < 0) return;
    if (boosting && !trouble) {
        if (up > 8 && up < 20 && once("tower")) talk({{V::Control, true, "Salvus, tower clear."}, {V::Commander, true, "Tower clear.", 0.5}});
        if (up > 20 && up < 45 && once("roll")) say(V::Pilot, "She's rolling onto her heading.");
        const double press = now(Read::AirPressure);
        if (press > 27 && once("max")) say(V::Pilot, "Throttling back. Maximum air pressure.");
        if (press < 22 && up > 60 && said_.count("max") && once("past max")) talk({{V::Pilot, false, "Through it. Throttle up."}, {V::Control, true, "Salvus, Control. You are go at throttle up.", 0.8}, {V::Commander, true, "Go at throttle up.", 0.7}});
        if (now(Read::BoosterOxygen) < 12 && up > 60 && once("staging")) talk({{V::Control, true, "Salvus, Control. You are go for staging."}, {V::Commander, true, "Go for staging.", 0.6}});
    }
    if (!boosting && pilot.phase() == Phase::ShipBurn) {
        int lit = 0;
        for (int i = 9; i < 12; ++i) lit += p.engine(i) == State::On;
        if (lit && once("lit")) {
            talk({{V::Pilot, true, "Control, Salvus. Good separation. " + count(lit) + (lit == 1 ? " engine running." : " engines running.")}, {V::Control, true, "Salvus, Control. Copy. We see the same."}});
        }
        if (now(Read::Speed) > 5000 && !trouble && once("trajectory")) talk({{V::Control, true, "Salvus, Control. Your path looks good. Go for orbit."}, {V::Commander, true, "Copy, go for orbit."}});
    }
    if ((pilot.phase() == Phase::Orbit || pilot.phase() == Phase::Phasing) && known_.phase == Phase::ShipBurn && once("orbit")) {
        const double low = now(Read::OrbitLow), high = now(Read::OrbitHigh);
        talk({{V::Commander, true, "Control, Salvus. Engines are off. We are in orbit."},
              {V::Control, true, print("Salvus, Control. Copy, engines off. We see an orbit of %.0f by %.0f kilometers.", low, high)},
              {V::Commander, true, "Copy. Same numbers here."}}, 1, 90);
    }
}

void Talk::trouble(const Sim& sim, const Autopilot& pilot) {
    const Panel& p = sim.panel();
    const bool climbing = pilot.phase() <= Phase::ShipBurn;
    if (climbing || sim.crewBody()->atRest()) return;
    if (p.jolt() >= 0 && now_ - p.jolt() > 3.5 && now_ - p.jolt() < 12 && once("knock " + std::to_string(int(p.jolt()))))
        talk({{V::Commander, true, p.joltSize() > 0.5 ? "Control, Salvus. Something just shook the ship. Do you see anything?" : "Control, Salvus. We heard a knock on the hull. Do you see anything?"},
              {V::Control, true, p.alarms().empty() ? "Salvus, Control. Nothing on our side yet. Keep watching your numbers, we do the same." : "Salvus, Control. We see an alarm, but not what caused it. Read us your screens."}}, 2);
    // The first alarm is reported at once. Later ones together, not each on its own.
    for (const Alert& a : p.alarms()) {
        const std::string key = "told " + std::to_string(int(a.id));
        if (!a.active || a.level > Level::Caution || now_ - a.since < 5 || said_.count(key)) continue;
        if (now_ - lastReport_ < 40) break;
        once(key);
        if (!once(reported(a.id))) continue;       // the two cabin alarms are one report, and so on
        lastReport_ = now_;
        const Spoken s = spoken(a.id);
        const bool alone = s.read >= 0 && info(Read(s.read)).channels > 1 && p.disagree(Read(s.read));
        const std::string answer = alone ? "Salvus, Control. Copy. Only one of your two sensors says so. Compare them before you touch anything."
                                 : said_.count("first") ? pick({"Salvus, Control. Copy, we see it too.", "Salvus, Control. Understood. Same on our screens.", "Salvus, Control. Copy. We're working on it down here as well."})
                                 : "Salvus, Control. Copy, we see it. We don't know the cause. Go to your checklist.";
        once("first");
        talk({{V::Commander, true, std::string("Control, Salvus. ") + reported(a.id)}, {V::Control, true, answer}}, 1, 60);
        break;
    }
    // What a search or a test found goes down to the ground, in the words of the display
    static const char* const tests[] = {"Engine test. ", "Thruster test. ", "Heat shield camera. ", "", "", "Parachute test. ", "Sensor check. ", "Seal check. "};
    static_assert(std::size(tests) == size_t(Check::Count));
    for (int i = 0; i < int(Check::Count); ++i) {
        const CheckState& c = p.check(Check(i));
        if (!c.done || c.ends == known_.checks[size_t(i)]) continue;
        known_.checks[size_t(i)] = c.ends;
        if (now_ - c.ends > 10 || c.result.empty() || !p.ship()) continue;
        if (Check(i) == Check::FindHole) { say(V::Engineer, c.result); continue; }          // one of five places. That is for the cabin
        if (Check(i) == Check::Seal) {
            const bool much = p.sealLoss() >= 2;
            talk({{V::Engineer, true, "Control, Salvus. Leak check is done. " + readOut(Check::Seal, c.result)},
                  {V::Control, true, much ? "Salvus, Control. That is too much. Leave the hatch shut and run the check again." : "Salvus, Control. Copy, thank you."}}, 1, 90);
            continue;
        }
        talk({{V::Engineer, true, std::string("Control, Salvus. ") + tests[i] + readOut(Check(i), c.result)}, {V::Control, true, pick({"Salvus, Control. Copy that.", "Salvus, Control. Understood.", "Salvus, Control. Copy, we have it."})}}, 1, 40);
    }
    if (pilot.diverted() && once("divert")) call(V::Control, "Salvus, Control. Copy, you're coming down early. Recovery teams are moving to where you will land.");
}

// Asking for a go, and the answer
void Talk::polls(const Autopilot& pilot) {
    const auto& all = pilot.polls();
    for (size_t i = 0; i < all.size(); ++i) {
        const Poll& q = all[i];
        const PollWords& w = kPolls[size_t(q.gate) % std::size(kPolls)];
        const std::string id = "poll " + std::to_string(i);
        if (now_ - q.asked < 30 && once(id)) call(V::Commander, w.ask);
        if (q.answered < 0 || now_ - q.answered > 30 || !once(id + " answered")) continue;
        if (q.go) talk({{V::Control, true, std::string("Salvus, Control. You are go ") + w.what + "."}, {V::Commander, true, std::string("Copy. Go ") + w.what + ".", 0.7}}, 1, 90);
        else talk({{V::Control, true, std::string("Salvus, Control. You are no go ") + w.what + "."}, {V::Control, true, q.reason.empty() ? "Hold where you are." : q.reason, 0.2}, {V::Commander, true, "Copy. No go. We're holding.", 0.8}}, 1, 90);
    }
}

// The ground reads up the numbers, the pilot reads them back, somebody types them in, and the ground looks at that too
void Talk::burns(const Sim& sim, const Autopilot& pilot, bool byHand) {
    const Burn& b = pilot.burn();
    const Pad& pad = sim.pad();
    const Nav& nav = sim.nav();
    if (pad.number > 0 && known_.pad != pad.number) {
        known_.pad = pad.number;
        const std::string said = "Numbers for the " + pad.name + " burn. " + numbers(sim, pad);
        if (now_ - pad.read < 30 && pad.time - now_ > 60) talk({{V::Control, true, "Salvus, Control. " + said}, {V::Pilot, true, "Copy. " + said, 0.7}}, 1, 200);
    }
    if (pad.number > 0 && !b.over && b.name == pad.name) {
        const std::string id = "pad " + std::to_string(pad.number);
        if (nav.loaded && !nav.burning && !nav.over) {
            if (sim.matches()) { if (known_.loaded != pad.number) { known_.loaded = pad.number; call(V::Control, "Salvus, Control. We see your numbers in the computer. They match ours."); } }
            else {                                             // told when they go in, and once more just before it counts
                char in[80];
                std::snprintf(in, sizeof in, " %.0f %.2f %.2f %.2f", nav.time, nav.speed.x, nav.speed.y, nav.speed.z);
                known_.loaded = 0;
                if (once(id + in) || (pad.time - now_ < 90 && once(id + in + " last"))) call(V::Control, "Salvus, Control. Stop. Your numbers do not match ours. Check every line before you enable.", 2);
            }
        } else if (byHand && !nav.loaded && pad.time - now_ < 62 && pad.time - now_ > 40 && !b.burning && once(id + " none")) call(V::Control, "Salvus, Control. One minute to the burn, and we see nothing in your computer.");
    }
    if (nav.stopped && once("stopped " + std::to_string(int(nav.time)))) call(V::Control, "Salvus, Control. Copy, burn stopped. Tell us what you see.");
    if (b.name.empty()) return;
    const std::string id = "burn " + b.name + " " + std::to_string(int(b.time / 60));
    if (b.burning && b.wanted > 1 && once(id + " on")) say(V::Pilot, b.name + " burn. " + (b.engines ? "Engines on." : "Thrusters on."));
    if (b.over && b.done < 0.05 * b.wanted && b.wanted > 1 && known_.burned != b.name) { known_.burned = b.name; call(V::Control, "Salvus, Control. We saw no burn. We'll work out new numbers."); }
    if (b.over && b.wanted > 1 && known_.burned != b.name) {
        known_.burned = b.name;
        const double off = b.done - b.wanted;
        const bool good = std::abs(off) < 0.3 + 0.01 * b.wanted;
        talk({{V::Pilot, true, "Control, Salvus. Burn complete. " + print(b.wanted < 10 ? "%.1f of %.1f." : "%.0f of %.0f.", b.done, b.wanted)},
              {V::Control, true, good ? pick({"Salvus, Control. Good burn.", "Salvus, Control. Copy. Right on the numbers.", "Salvus, Control. Copy, good burn."}) : off < 0 ? "Salvus, Control. Copy, a little short. We'll make up for it in the next one." : "Salvus, Control. Copy, a little long. We'll take it out in the next one."}}, 1, 90);
    }
}

// The ground has the same timeline and asks when something on it is late
void Talk::timeline(const Sim& sim) {
    for (const Duty& d : sim.duties()) {
        const WorkWords& w = kWork[size_t(d.work)];
        const std::string id = "duty " + std::to_string(d.id);
        if (d.open() && now_ > d.due + 20 && *w.late && once(id + " late")) call(V::Control, std::string("Salvus, Control. ") + w.late);
        if (d.done >= 0 && now_ - d.done < 20 && *w.done && once(id + " done")) {
            const bool late = d.done > d.due + 20;
            talk({{V::Commander, true, std::string("Control, Salvus. ") + w.done}, {V::Control, true, late ? "Salvus, Control. Copy. That took a while. Keep an eye on the timeline." : "Salvus, Control. Copy, thank you."}}, late ? 1 : 0, 60);
        }
    }
    for (; known_.notes < sim.notes().size(); ++known_.notes) {
        const Note& n = sim.notes()[known_.notes];
        if (n.odd && now_ - n.time < 20) call(V::Control, "Salvus, Control. That number is not what we see. Read the gauge again.");
    }
}

// Close to the station it talks too, and the pilot reads the last metres out loud
void Talk::station(const Sim& sim, const Autopilot& pilot) {
    const Panel& p = sim.panel();
    const Phase f = pilot.phase();
    const double range = p.reading(Read::Range).value, rate = p.reading(Read::RangeRate).value;
    const bool closing = f == Phase::Approach || f == Phase::Hold || f == Phase::FinalApproach;
    if ((f == Phase::Rendezvous || closing) && range < 30000 && p.reading(Read::Range).health == Health::Good && once("hello"))
        talk({{V::Station, true, "Salvus, Station. We hear you loud and clear. Good to have company up here."}, {V::Commander, true, "Station, Salvus. Good to hear you. We see your lights."}}, 1, 120);
    if (f != Phase::Hold) known_.holding = false;
    else if (!known_.holding && std::abs(rate) < 0.06 && (known_.holding = true))
        talk({{V::Pilot, true, "Station, Salvus. Holding at " + print("%.0f meters.", range)}, {V::Station, true, pick({"Salvus, Station. We see you. Steady as a rock.", "Salvus, Station. You look good from here.", "Salvus, Station. Copy, we see you holding."})}});
    if (f == Phase::FinalApproach) {
        static const double marks[] = {200, 150, 100, 75, 50, 30, 20, 15, 10, 7, 5, 3, 2, 1};
        // Only the mark that was just passed, never a list of old ones
        int at = -1;
        for (size_t i = 0; i < std::size(marks); ++i) if (range <= marks[i]) at = int(i);
        if (at > known_.called) {
            known_.called = at;
            const double off = std::hypot(p.reading(Read::OffsetRight).value, p.reading(Read::OffsetUp).value);
            std::string s = (marks[at] == 1 ? "1 meter." : print("%.0f meters.", marks[at])) + (rate < -0.005 ? print(rate > -0.995 ? " Closing at %.2f." : " Closing at %.1f.", -rate) : " Stopped.");
            if (marks[at] <= 20 && marks[at] >= 3) s += off < 0.10 ? " On the line." : off < 0.4 ? " A little off, correcting." : " Off the line!";
            call(V::Pilot, s);
        }
    } else if (f == Phase::Departing || f == Phase::Approach) known_.called = -1;
    for (; known_.stops < sim.events().size(); ++known_.stops) {
        const Event& e = sim.events()[known_.stops];
        if (e.secret || now_ - e.time > 5) continue;
        switch (e.type) {
            case EventType::Contact: say(V::Pilot, "Contact. No capture. Backing off.", 2); break;
            case EventType::Captured:
                talk({{V::Pilot, true, "Contact. Capture!"}, {V::Station, true, "Salvus, Station. We felt that. Welcome to the station.", 0.6}, {V::Control, true, "Salvus, Control. We see capture. Well flown."}}, 2);
                break;
            case EventType::HooksClosed: talk({{V::Engineer, true, "Control, Salvus. All hooks are closed. Starting the leak check."}, {V::Control, true, "Salvus, Control. Copy, hooks closed. Take your time with the leak check."}}, 1, 90); break;
            case EventType::HatchOpen: talk({{V::Specialist, true, "The hatch is open."}, {V::Station, true, "Come on in. It's good to see new faces.", 0.6}, {V::Commander, true, "Thank you. We brought fresh food.", 0.5},
                {V::Commander, false, "Unloading takes some hours. We go home when the base comes round under us again.", 4}}, 1, 90); break;
            case EventType::Unloaded: talk({{V::Station, true, "Salvus, Station. That was the last box. Thank you for the delivery."}, {V::Commander, true, "Our pleasure. Control, Salvus. Everything is unloaded.", 0.6}, {V::Control, true, "Salvus, Control. Copy. That's what you flew up there for. Well done."}}, 1, 120); break;
            case EventType::HatchShut: say(V::Specialist, "Hatch is shut and locked."); break;
            case EventType::Undocked: talk({{V::Pilot, true, "Station, Salvus. We're free. Backing away."}, {V::Station, true, "Salvus, Station. Safe trip home. Come back soon."}}, 2); break;
            default: break;
        }
    }
    // A change of plan goes down to the ground
    const std::string& plan = pilot.decision();
    if (now_ - pilot.decisionTime() < 60) {
        if (plan.find("turns back") != std::string::npos && once("turned back"))
            talk({{V::Commander, true, "Control, Salvus. We are turning back. We won't make it to the station."}, {V::Control, true, "Salvus, Control. Copy, turning back. That's your call, and we support it. We'll find you a way down."}}, 2, 120);
        if (plan.find("goes back to the port") != std::string::npos && once("to the port"))
            talk({{V::Commander, true, "Station, Salvus. We have a problem. We're coming back to the port."}, {V::Station, true, "Salvus, Station. Copy. The port is free. Come back in."}}, 2, 120);
        if (plan.find("flight goes on") != std::string::npos || plan.find("station goes on") != std::string::npos)
            if (once("goes on " + std::to_string(int(pilot.decisionTime()))))
                talk({{V::Commander, true, "Control, Salvus. We looked at everything. We're going on to the station."}, {V::Control, true, "Salvus, Control. Copy, going on. We agree."}}, 1, 120);
    }
    if (sim.station()->crewInside && once("shelter")) talk({{V::Commander, true, "Control, Salvus. All four of us are on the station. The hatch is shut behind us."}, {V::Control, true, "Salvus, Control. Copy. You're safe there. We'll work out your ride home."}}, 2, 200);
}

void Talk::homeward(const Sim& sim, const Autopilot& pilot) {
    const Body* home = sim.crewBody();
    const Phase f = pilot.phase();
    const bool onShip = home == sim.stack();
    if (onShip && f == Phase::Deorbit && known_.phase != f && once("deorbit")) {
        const bool asked = std::any_of(pilot.polls().begin(), pilot.polls().end(), [](const Poll& q) { return q.gate == Gate::Deorbit; });
        if (!asked) talk({{V::Control, true, "Salvus, Control. You are go for the deorbit burn."}, {V::Commander, true, "Copy. Go for the deorbit burn.", 0.7}});
    }
    if (onShip && f == Phase::Entry && known_.phase == Phase::Deorbit && once("burned"))
        talk({{V::Commander, true, "Control, Salvus. We are on our way down."},
              {V::Control, true, "Salvus, Control. Copy. We will lose you in the heat for some minutes. Talk to you on the other side."}}, 1, 120);
    // Glowing air round the ship: no radio
    const bool glowing = sim.scenario().strike ? sim.silent() : home->heatFlux > 60000;
    if (!linked_ && glowing && once("blackout")) say(V::Commander, "We've lost the radio. That's normal in here.", 0);
    if (linked_ && lostAt_ > 0 && !glowing && !home->atRest() && once("back"))
        talk({{V::Control, true, "Salvus, Control. Comm check."}, {V::Commander, true, "Control, Salvus. We hear you. We're through."}, {V::Control, true, "Good to hear your voice, Salvus."}}, 1, 90);
    if (const CapsulePhase c = pilot.capsulePhase(); c != known_.capsule) {
        if (c == CapsulePhase::Escape) talk({{V::Commander, true, "Control, Salvus. We are leaving the ship. All four in the capsule."}, {V::Control, true, "Salvus, Control. Copy, capsule only. Rescue teams are on their way to you."}}, 2, 60);
        if (c == CapsulePhase::Mains) talk({{V::Commander, true, "Control, Salvus. Main parachutes are open."}, {V::Control, true, "Salvus, Control. We see them. Beautiful."}});
    }
    if (onShip && f == Phase::Landing && known_.phase != f && once("landing")) call(V::Pilot, "Control, Salvus. Landing burn.", 1);
}

}  // namespace salvus
