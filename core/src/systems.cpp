// Power, computers, cooling, air and the tests the crew can run: what goes on behind the panel.
#include "salvus/sim.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {
constexpr double kCabinVolume = 18;        // m^3
constexpr double kAirDensity = 1.2;        // kg/m^3 in a full cabin
constexpr double kMostAir = 0.020;         // kg/s the supply can feed in
constexpr double kBreathing = 4 * 0.84 / 86400;       // kg/s of oxygen four people use (NASA: 0.84 kg a day each)
constexpr double kBreathedOut = 4 * 1.04 / 86400;     // kg/s of carbon dioxide they give off
constexpr double kStale = 188.9 * 295 / kCabinVolume; // Pa that one kg of it makes in the cabin
constexpr double kFresh = 300;                        // Pa. The station flies at about this, and the filter holds it there
constexpr double kSuitFlow = 0.0012;       // kg/s four sealed suits draw from the ship
constexpr double kSealTime = 45;           // s to shut four visors and check them
constexpr double kOneLoop = 3.6e-4;        // share of the heat above freezing one loop carries off per second
bool nextTo(Spot a, Spot b) {
    if (a > b) std::swap(a, b);
    if (a == Spot::Hatch) return b == Spot::Commander || b == Spot::Pilot;
    return (a == Spot::Commander && (b == Spot::Pilot || b == Spot::Specialist)) || (a == Spot::Pilot && b == Spot::Engineer);
}
}  // namespace

void Sim::flipped(Switch s) {
    if (pressed(s)) return;
    panel_.switches_[size_t(s)] = true;
    Action a;
    a.time = time_; a.who = Who::Computer; a.flip = s; a.on = true; a.page = info(s).page;
    panel_.log_.push_back(a);
}

void Sim::updateSystems() {
    Systems& y = systems_;
    const Body *stackBody = nullptr, *crewed = nullptr;
    for (const Body& b : bodies_) {
        if (b.status == BodyStatus::Destroyed) continue;
        if (b.has(ModuleKind::Ship)) stackBody = &b;
        if (b.has(ModuleKind::Capsule)) crewed = &b;
    }
    const bool attached = stackBody && stackBody->has(ModuleKind::Capsule);
    const bool saver = pressed(Switch::PowerSaver);

    // ---- Power
    if (y.airLeak > 0) y.airShip = std::max(0.0, y.airShip - y.airLeak * kStep);
    const bool tied = pressed(Switch::BusTie);
    std::array<bool, 2> cell{}, bad = y.shorted;
    std::array<double, 2> load{};
    for (size_t i = 0; i < 2; ++i) {
        cell[i] = !y.cellBroken[i] && pressed(i ? Switch::FuelCellB : Switch::FuelCellA);
        load[i] = 38 + (pressed(i ? Switch::Computer2 : Switch::Computer1) ? 16 : 0) + (pressed(i ? Switch::PumpB : Switch::PumpA) ? 14 : 0);
        if (saver) load[i] *= 0.55;
    }
    if (tied) bad = {bad[0] || bad[1], bad[0] || bad[1]};
    const int sources = cell[0] + cell[1];
    for (size_t i = 0; i < 2; ++i) {
        const bool fed = tied ? sources > 0 : cell[i];
        const double all = tied ? load[0] + load[1] : load[i];
        if (!fed) { y.volts[i] = 0; y.amps[i] = 0; }
        else if (bad[i]) { y.volts[i] = 4.2; y.amps[i] = cell[i] ? 380 : 0; }
        else { y.amps[i] = cell[i] ? all / (tied ? sources : 1) : 0; y.volts[i] = 29 - 0.014 * all / (tied ? sources : 1); }
        // A fuel cell that feeds a short cooks itself
        y.shortFor[i] = bad[i] && cell[i] ? y.shortFor[i] + kStep : std::max(0.0, y.shortFor[i] - kStep);
        if (y.shortFor[i] > guesses_[Guess::ShortedCell]) y.cellBroken[i] = true;
    }
    const bool shipPower = attached && y.power();
    const bool batteryOn = pressed(Switch::CapsuleBattery) && y.battery > 0;
    y.battery = std::max(0.0, y.battery - y.batteryLeak * kStep);
    if (batteryOn && !shipPower && crewed && !crewed->atRest()) y.battery = std::max(0.0, y.battery - kStep / (3600 * guesses_[Guess::BatteryLife]) * (saver ? 0.55 : 1));

    // ---- Heat
    int loops = 0;
    for (size_t i = 0; i < 2; ++i) {
        const bool open = pressed(i ? Switch::CoolantValveB : Switch::CoolantValveA);
        if (open) y.coolant[i] = std::max(0.0, y.coolant[i] - y.coolantLeak[i] * kStep);
        loops += open && y.coolant[i] > 0.3 && y.volts[i] > 20 && pressed(i ? Switch::PumpB : Switch::PumpA);
    }
    const double heat = (saver ? 0.45 : 1) * (0.2 + 0.4 * (y.volts[0] > 20) + 0.4 * (y.volts[1] > 20)) / 60;
    y.bayTemp += (heat - loops * kOneLoop * (y.bayTemp - 2) - 1e-5 * (y.bayTemp + 40)) * kStep;
    const double most = guesses_[Guess::ElectronicsLimit];
    if (y.bayTemp > most) y.tooHot = true;
    if (y.bayTemp < most - 15) y.tooHot = false;
    const double cabinGoal = !attached ? 25 : loops ? 22 : shipPower ? 39 : 9;
    y.cabinTemp += (cabinGoal - y.cabinTemp) * kStep / 5400;

    // The filter for carbon dioxide needs its fans. In sealed suits everybody breathes out into the suit's own
    const bool fans = shipPower || batteryOn;
    y.carbonDioxide += ((sealed() ? 0 : kBreathedOut * kStale) - (fans ? kBreathedOut * kStale / kFresh * y.carbonDioxide : 0)) * kStep;
    if (station_.hatchOpen) y.carbonDioxide += (kFresh - y.carbonDioxide) * kStep / 600;

    // ---- Computers
    for (size_t i = 0; i < 3; ++i) {
        const bool on = pressed(Switch(int(Switch::Computer1) + int(i)));
        y.computerOff[i] = on ? 0 : y.computerOff[i] + kStep;
        if (y.computerOff[i] > 4) y.computerHung[i] = false;
        const bool power = i == 2 ? shipPower || batteryOn : attached && y.volts[i] > 20;
        const bool fine = on && power && !y.computerBroken[i] && !y.computerHung[i] && !(i < 2 && y.tooHot);
        y.computerUp[i] = fine ? std::min(Systems::kBoot, y.computerUp[i] + kStep) : 0;
    }

    // ---- Tests that have run their time
    for (int i = 0; i < int(Check::Count); ++i) {
        CheckState& c = panel_.checks_[size_t(i)];
        if (c.running && time_ >= c.ends) { c.running = false; c.done = true; finishCheck(Check(i)); }
    }
}

// Air through a hole, air from the bottles, and what the suits use.
void Sim::updateCabin(Module& capsule, double outside, bool attached) {
    Systems& y = systems_;
    double& p = capsule.cabinPressure;
    const double out = outside / planet::kSeaLevelPressure, full = kCabinVolume * kAirDensity;
    const double lost = y.cabinHole > 0 ? 143 * y.cabinHole * std::max(0.0, p - out) : 0;    // kg/s, choked flow
    const bool shared = attached && station_.hatchOpen;      // one room with the station, and its air
    double& bottle = attached && y.airShip > 0 ? y.airShip : y.airCapsule;
    double feed = 0;
    if (shared) feed = lost + clamp((1 - p) * full / 30, 0, kMostAir);
    else if (pressed(Switch::CabinAir) && bottle > 0) feed = clamp(kBreathing + lost + (1 - p) * full / 30, 0, kMostAir);
    // Suits hang on the ship's air as long as there is some
    const bool tight = sealed();
    double suits = 0;
    if (tight) {
        if (bottle > 0) suits = kSuitFlow;
        else y.suitOxygen = std::max(0.0, y.suitOxygen - kStep);
    }
    bottle = std::max(0.0, bottle - ((shared ? 0 : feed) + suits) * kStep);
    y.airFlow = feed;
    p += (feed - lost - (tight || shared ? 0 : kBreathing)) / full * kStep;
    p = clamp(p, 0, 1.02);
    if (lost > 0) y.carbonDioxide *= 1 - std::min(1.0, lost / std::max(0.01, p * full) * kStep);       // it blows out with the rest
    if (out > p) p = std::min(out, p + kStep * 0.05);      // on the way down the relief valve lets air back in
}

// Engines whose tanks have no push behind them, cracked ones, and those that spill.
void Sim::starveEngines(Module& m, bool ship) {
    if (!ship) return;
    Systems& y = systems_;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        Engine& e = m.engines[i];
        const size_t id = 9 + i;
        const bool armed = pressed(Switch(int(Switch::Main1) + int(i)));
        if (y.engineLeak[i] > 0 && armed) m.burn(y.engineLeak[i] * kStep);
        if (e.throttle > 0.05) {
            y.engineUsed[id] = true;
            if (y.crack[i] > 0 && (y.crack[i] -= kStep) <= 0) {
                e.health = 0;
                emit(EventType::Damage, *stack(), format("Engine %.0f of the ship tears itself apart", double(i + 1)));
                events_.back().secret = true;
            }
        }
        // The controller only finds out by trying
        const bool asked = e.throttleCmd > 0 || (i < 3 ? controls.shipMain[i].throttle : controls.shipBackup[i - 3].throttle) > 0;
        y.engineAsked[id] = asked && armed && e.throttle < 0.02 ? y.engineAsked[id] + kStep : 0;
        if (y.engineAsked[id] > 2.5 && !e.usable()) y.engineFailed[id] = true;
    }
}

// ---- Switches and tests ------------------------------------------------------------------------

void Sim::press(Switch s, bool on, Who who) {
    if (!awake() && (who == Who::Crew || who == Who::You)) return;
    if (info(s).once && pressed(s)) return;
    if (pressed(s) == on) return;
    panel_.switches_[size_t(s)] = on;
    Action a;
    a.time = time_; a.who = who; a.flip = s; a.on = on; a.page = info(s).page;
    panel_.log_.push_back(a);
    if (s == Switch::SuitsSealed) systems_.sealedAt = on ? time_ + kSealTime : -1;
    if (s == Switch::BackupSplit) stagingJammed_ = false;
}

void Sim::run(Check c, Who who, int place) {
    if (!awake() && (who == Who::Crew || who == Who::You)) return;
    CheckState& k = panel_.checks_[size_t(c)];
    if (k.running) return;
    double lasts = info(c).seconds;
    if (c == Check::FindHole || c == Check::PatchHole) {
        // One pair of hands
        if (panel_.check(c == Check::FindHole ? Check::PatchHole : Check::FindHole).running) return;
        for (int i = 0; place < 0 && i < kSpots; ++i) if (panel_.heard_[size_t(i)] < 0) place = i;
        if (place < 0 || place >= kSpots) place = 0;
        if (c == Check::FindHole) lasts *= luck_.range(0.8, 1.4);
    }
    if (c == Check::Shield && pressed(Switch::PowerSaver)) lasts *= 1.5;
    if (c == Check::Seal && station_.link != Link::Hooked) lasts = 2;                // the test finds out at once that the hooks are still open
    k = {};
    k.running = true;
    k.place = place;
    k.started = time_;
    k.ends = time_ + lasts;
    Action a;
    a.time = time_; a.who = who; a.what = Action::Tested; a.test = c; a.page = info(c).page;
    panel_.log_.push_back(a);
}

void Sim::finishCheck(Check c) {
    Systems& y = systems_;
    std::string& say = panel_.checks_[size_t(c)].result;
    Body* s = nullptr;
    Module* capsule = nullptr;
    for (Body& b : bodies_) {
        if (b.status == BodyStatus::Destroyed) continue;
        if (b.has(ModuleKind::Ship) && b.has(ModuleKind::Capsule)) s = &b;
        if (b.has(ModuleKind::Capsule)) capsule = &b.modules.back();
    }
    Module* ship = s ? &s->modules[size_t(s->find(ModuleKind::Ship))] : nullptr;
    const bool away = !ship && c != Check::FindHole && c != Check::PatchHole && c != Check::Chutes && c != Check::Sensors;
    if (away || !capsule) { say = "The ship is gone."; return; }

    switch (c) {
        case Check::Engines: {
            if (!y.power()) { say = "No answer from any engine: the ship has no power."; return; }
            int bad = 0;
            std::string which;
            for (size_t i = 0; i < 7; ++i) {
                y.engineUsed[9 + i] = true;
                if (ship->engines[i].usable() && y.engineLeak[i] <= 0) continue;
                y.engineFailed[9 + i] = true;
                which += (bad++ ? ", " : "") + std::string(i < 3 ? "main " : "backup ") + std::to_string(i < 3 ? i + 1 : i - 2);
            }
            say = bad ? "No good answer from " + which + "." : "All seven answer. A crack would not show in this test.";
            break;
        }
        case Check::Thrusters: {
            static const char* const pods[] = {"A", "B", "C", "D"};
            std::string dead;
            for (size_t p = 0; p < 4; ++p) {
                bool fine = !ship->podClosed[p] && y.power();
                for (size_t i = p * 3; i < p * 3 + 3; ++i) fine = fine && ship->jets[i].health >= 0.5;
                panel_.podFailed_[p] = !fine;
                if (!fine) dead += (dead.empty() ? "" : ", ") + std::string(pods[p]);
            }
            say = dead.empty() ? "All four groups push." : "No push, or a weak one, from group " + dead + ".";
            break;
        }
        case Check::Shield:
            if (y.volts[1] < 20) { say = "No picture. The hull camera hangs on bus B."; return; }
            panel_.shieldSeen_ = clamp(ship->shield + (ship->shield < 0.99 ? luck_.range(-0.06, 0.06) : 0), 0, 1);
            say = panel_.shieldSeen_ > 0.97 ? "Every tile is where it belongs." : panel_.shieldSeen_ > 0.8 ? "A crater and a few chipped tiles."
                : panel_.shieldSeen_ > 0.55 ? "A hole through the tiles, about as wide as a hand." : "A large patch of tiles is gone. Bare metal shows.";
            break;
        case Check::FindHole: {
            // Fans and pumps hum everywhere. A hole hisses, the louder the bigger, and a little of it carries to the places next to it
            const int place = panel_.checks_[size_t(c)].place;
            double loud = luck_.range(35, 40);
            if (y.cabinHole > 0) {
                const double hiss = 52 + 16 * std::log10(std::max(0.6, std::sqrt(y.cabinHole * 4 / kPi) * 1000));
                if (place == y.holeAt) loud = luck_.chance(0.88) ? hiss + luck_.range(-2, 2) : loud + 3;      // now and then a locker is in the way
                else if (nextTo(Spot(place), Spot(y.holeAt))) loud = std::max(loud, hiss - luck_.range(11, 15));
            }
            panel_.heard_[size_t(place)] = loud;
            say = format("%.0f decibels at ", loud) + name(Spot(place)) + ".";
            break;
        }
        case Check::PatchHole: {
            // Whether it holds shows on the pressure and the flow
            const int place = panel_.checks_[size_t(c)].place;
            say = std::string("The patch is on at ") + name(Spot(place)) + ".";
            panel_.heard_.fill(-1);
            if (y.cabinHole <= 0 || place != y.holeAt) break;
            y.cabinHole = luck_.chance(guesses_[Guess::PatchHolds]) ? 0 : y.cabinHole * 0.15;
            if (y.cabinHole <= 0) y.holeAt = -1;
            break;
        }
        case Check::Chutes: {
            int small = 0, large = 0;
            for (size_t i = 0; i < 5; ++i) {
                y.chuteTested[i] = true;
                (capsule->chutes[i].main ? large : small) += capsule->chutes[i].working;
            }
            say = small == 2 && large == 3 ? "All five circuits are good." : format("%.0f of 2 small and %.0f of 3 large ones answer.", small, large);
            break;
        }
        case Check::Sensors: {
            int found = 0;
            std::string names;
            for (size_t r = 0; r < size_t(Read::Count); ++r) {
                panel_.suspect_[r] = -1;
                if (time_ - parted_[r] > 180) continue;
                // Which of the two is wrong takes judgement, and judgement can be wrong
                const int liar = y.sensors[r][0].kind != Systems::Fine ? 0 : 1;
                panel_.suspect_[r] = luck_.chance(guesses_[Guess::RightSensor]) ? liar : 1 - liar;
                const double apart = panel_.channels_[r][0].value - panel_.channels_[r][1].value;
                panel_.drift_[r] = 0.12 * apart * (panel_.suspect_[r] ? 1 : -1) * std::sin(time_);
                if (found++ < 3) names += (found > 1 ? ", " : "") + std::string(info(Read(r)).label);
            }
            say = found ? "These pairs differ: " + names + (found > 3 ? " and more." : ".") : "Every pair agrees.";
            break;
        }
        case Check::Seal:
            if (station_.link != Link::Hooked) { station_.tight = false; panel_.sealLoss_ = -1; say = "The hooks are not closed, so there is nothing to seal."; break; }
            // A cold seal sometimes takes a second try
            panel_.sealLoss_ = luck_.chance(panel_.sealLoss_ < 0 ? 0.92 : 0.99) ? luck_.range(0.1, 0.7) : luck_.range(3, 9);
            station_.tight = panel_.sealLoss_ < 2;
            say = format("%.1f kPa an hour lost between the hatches.", panel_.sealLoss_);
            break;
        case Check::Count: break;
    }
}

}  // namespace salvus
