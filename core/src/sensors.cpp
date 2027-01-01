// From the truth to what the crew can read: sensors that fail in their own ways, and alarms
// that only know the readings.
#include "salvus/sim.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {
constexpr int kEvery = 5;                  // steps between two looks at the sensors: 10 times a second
constexpr double kSlot = 10;               // s between the readings that are kept
constexpr double kSmooth = 8;              // s

// How much a healthy sensor flickers, in its own unit.
double flicker(Read r) {
    switch (r) {
        case Read::BoosterOxygen: case Read::BoosterMethane: case Read::ShipOxygen: case Read::ShipMethane: return 0.02;
        case Read::BoosterOxygenPressure: case Read::BoosterMethanePressure: case Read::ShipOxygenPressure: case Read::ShipMethanePressure: return 1.2;
        case Read::BoosterBayTemp: case Read::ShipBayTemp: case Read::ShieldTemp: case Read::HullTemp: return 1.5;
        case Read::SpinX: case Read::SpinY: case Read::SpinZ: return 0.01;
        case Read::VoltsA: case Read::VoltsB: return 0.05;
        case Read::AmpsA: case Read::AmpsB: return 0.8;
        case Read::CabinPressure: return 0.05;
        case Read::BayElectronics: case Read::CabinTemp: return 0.05;
        case Read::CabinAirFlow: return 0.02;
        case Read::CarbonDioxide: return 0.01;
        case Read::CoolantA: case Read::CoolantB: return 0.05;
        case Read::ThrusterFuel: case Read::CapsuleThrusterFuel: return 0.02;
        case Read::Range: return 0.03;
        case Read::RangeRate: return 0.003;
        case Read::OffsetRight: case Read::OffsetUp: return 0.01;
        case Read::AnglePitch: case Read::AngleYaw: case Read::AngleRoll: return 0.05;
        default: return 0;
    }
}
bool onCapsule(Read r) { return info(r).page == Page::Cabin || info(r).page == Page::Flight || r == Read::Battery || r == Read::CapsuleFuel || r == Read::CapsuleThrusterFuel; }
bool onBooster(Read r) { return r >= Read::BoosterOxygen && r <= Read::BoosterBayTemp; }

struct Rule { AlarmId id; Level level; const char* text; Page page; double wait; };   // wait: s out of limits before it rings
const Rule kRules[] = {
    {AlarmId::Fire, Level::Emergency, "ENGINE BAY HOT", Page::Engines, 1},
    {AlarmId::CabinFalling, Level::Emergency, "CABIN PRESSURE FALLING", Page::Cabin, 4},
    {AlarmId::CabinLow, Level::Emergency, "CABIN PRESSURE LOW", Page::Cabin, 1},
    {AlarmId::AirSupplyFalling, Level::Warning, "AIR SUPPLY LOW", Page::Cabin, 2},
    {AlarmId::AirFlowHigh, Level::Caution, "CABIN AIR FLOW HIGH", Page::Cabin, 40},
    {AlarmId::AirStale, Level::Caution, "CARBON DIOXIDE HIGH", Page::Cabin, 20},
    {AlarmId::SuitLow, Level::Warning, "SUIT OXYGEN LOW", Page::Cabin, 2},
    {AlarmId::CabinHot, Level::Caution, "CABIN WARM", Page::Cabin, 5},
    {AlarmId::ShipOxygenFalling, Level::Warning, "OXYGEN LEVEL FALLING", Page::Tanks, 15},
    {AlarmId::ShipMethaneFalling, Level::Warning, "METHANE LEVEL FALLING", Page::Tanks, 15},
    {AlarmId::ShipOxygenPressure, Level::Caution, "OXYGEN TANK PRESSURE LOW", Page::Tanks, 6},
    {AlarmId::ShipMethanePressure, Level::Caution, "METHANE TANK PRESSURE LOW", Page::Tanks, 6},
    {AlarmId::BoosterOxygen, Level::Warning, "BOOSTER OXYGEN PRESSURE LOW", Page::Tanks, 2},
    {AlarmId::BoosterEngine, Level::Warning, "BOOSTER ENGINE OUT", Page::Engines, 0.5},
    {AlarmId::EngineFailed, Level::Warning, "ENGINE FAILED", Page::Engines, 0.5},
    {AlarmId::BusA, Level::Warning, "BUS A VOLTAGE LOW", Page::Power, 0.8},
    {AlarmId::BusB, Level::Warning, "BUS B VOLTAGE LOW", Page::Power, 0.8},
    {AlarmId::BatteryLow, Level::Warning, "CAPSULE BATTERY LOW", Page::Power, 3},
    {AlarmId::Computer1, Level::Warning, "COMPUTER 1 FAILED", Page::Power, 0.5},
    {AlarmId::Computer2, Level::Warning, "COMPUTER 2 FAILED", Page::Power, 0.5},
    {AlarmId::Computer3, Level::Warning, "BACKUP COMPUTER FAILED", Page::Power, 0.5},
    {AlarmId::NoComputer, Level::Emergency, "NO FLIGHT COMPUTER", Page::Power, 0.5},
    {AlarmId::CoolantAFalling, Level::Caution, "LOOP A COOLANT LOW", Page::Cooling, 5},
    {AlarmId::CoolantBFalling, Level::Caution, "LOOP B COOLANT LOW", Page::Cooling, 5},
    {AlarmId::ElectronicsHot, Level::Warning, "ELECTRONICS HOT", Page::Cooling, 5},
    {AlarmId::SpinHigh, Level::Warning, "SPINNING", Page::Flight, 5},
    {AlarmId::SpinCreeping, Level::Caution, "THRUSTERS WORKING HARD", Page::Thrusters, 15},
    {AlarmId::ThrusterFuelFalling, Level::Caution, "THRUSTER FUEL FALLING", Page::Thrusters, 15},
    {AlarmId::SensorsDisagree, Level::Caution, "SENSORS DISAGREE", Page::Alarms, 6},
    {AlarmId::SignalLost, Level::Caution, "SIGNALS LOST", Page::Alarms, 3},
    {AlarmId::ShieldHot, Level::Warning, "HOT BEHIND HEAT SHIELD", Page::Shield, 5},
    {AlarmId::ChuteCircuit, Level::Warning, "PARACHUTE CIRCUIT OPEN", Page::Chutes, 0.5},
    {AlarmId::StageStuck, Level::Warning, "STAGES DID NOT SPLIT", Page::Flight, 1},
    {AlarmId::ClosingFast, Level::Warning, "CLOSING TOO FAST", Page::Docking, 1},
    {AlarmId::OffCorridor, Level::Warning, "OUTSIDE APPROACH CORRIDOR", Page::Docking, 2},
    {AlarmId::NotCaught, Level::Caution, "NO CAPTURE", Page::Docking, 0.5}};
static_assert(std::size(kRules) == size_t(AlarmId::Count));
}  // namespace

// ---- The flight deck before a flight ---------------------------------------------------------

void Sim::resetPanel() {
    panel_ = {};
    systems_ = {};
    panel_.source_.fill(-1);
    panel_.suspect_.fill(-1);
    panel_.pendingSince_.fill(-1);
    for (size_t s = 0; s < size_t(Switch::Count); ++s) panel_.switches_[s] = !info(Switch(s)).once;
    for (Switch s : {Switch::DumpFuel, Switch::BusTie, Switch::PowerSaver, Switch::SuitsSealed, Switch::ComeHomeNow,
                     Switch::NoseCover, Switch::DockingRing, Switch::DockingHooks, Switch::Hatch, Switch::DockingLights}) panel_.switches_[size_t(s)] = false;
    strikeAt_ = 1e18;
    grain_ = {};
    grainHarm_.clear();
    damageDone_.clear();
    podDuty_ = {};
    parted_.fill(-1e9);
    panelTick_ = 0;
    lastBurn_ = nextSlot_ = turned_ = -1e9;
    hasSeen_ = {};
    starved_ = false;
    if (scenario_.landing) { updateSeen(); return; }
    updatePanel();
    for (size_t r = 0; r < size_t(Read::Count); ++r) { smooth_[r] = panel_.reading(Read(r)).value; past_[r].fill(smooth_[r]); }
    updateSeen();
}

// ---- Readings -----------------------------------------------------------------------------------

double Sim::truth(Read r) const {
    const Body *crew = crewBody(), *ship = stack();
    if (!crew) crew = ship;
    if (!crew) return 0;
    const Module* capsule = crew->has(ModuleKind::Capsule) ? &crew->modules.back() : nullptr;
    const Module* s = ship ? &ship->modules[size_t(ship->find(ModuleKind::Ship))] : nullptr;
    const Module* booster = ship && ship->has(ModuleKind::Booster) ? &ship->modules[0] : nullptr;
    auto tank = [](const Module* m, int i, bool level) { return !m ? 0 : level ? m->tanks[size_t(i)].level() * 100 : m->tanks[size_t(i)].pressure / 1000; };
    // Place and speed come from the navigation, and so do its errors
    const Vec3 pos = crew->pos + drift_.pos, vel = crew->vel + drift_.vel, up = normalize(pos);
    switch (r) {
        case Read::Altitude: return planet::altitude(pos) / 1000;
        case Read::Speed: return length(planet::altitude(pos) > 120000 ? vel : vel - planet::airVelocity(pos));
        case Read::ClimbRate: return dot(vel, up);
        case Read::GForce: return length(crew->felt);
        case Read::SpinX: return crew->spin.x / kDeg;
        case Read::SpinY: return crew->spin.y / kDeg;
        case Read::SpinZ: return crew->spin.z / kDeg;
        case Read::OrbitLow: return orbitOf(pos, vel).perigee / 1000;
        case Read::OrbitHigh: return orbitOf(pos, vel).apogee / 1000;
        case Read::AirPressure: return crew->dynamicPressure / 1000;
        case Read::BoosterOxygen: return tank(booster, 0, true);
        case Read::BoosterMethane: return tank(booster, 1, true);
        case Read::BoosterOxygenPressure: return tank(booster, 0, false);
        case Read::BoosterMethanePressure: return tank(booster, 1, false);
        case Read::BoosterBayTemp: return booster ? booster->bayTemp - 273 : 15;
        case Read::ShipOxygen: return tank(s, 0, true);
        case Read::ShipMethane: return tank(s, 1, true);
        case Read::ShipOxygenPressure: return tank(s, 0, false);
        case Read::ShipMethanePressure: return tank(s, 1, false);
        case Read::ShipBayTemp: return s ? s->bayTemp - 273 : 15;
        case Read::ThrusterFuel: return s ? s->rcsProp / 12 : 0;
        case Read::CapsuleFuel: return capsule ? capsule->tanks[0].level() * 100 : 0;
        case Read::CapsuleThrusterFuel: return capsule ? capsule->rcsProp / 2 : 0;
        case Read::VoltsA: return systems_.volts[0];
        case Read::VoltsB: return systems_.volts[1];
        case Read::AmpsA: return systems_.amps[0];
        case Read::AmpsB: return systems_.amps[1];
        case Read::Battery: return systems_.battery * 100;
        case Read::CoolantA: return systems_.coolant[0] * 100;
        case Read::CoolantB: return systems_.coolant[1] * 100;
        case Read::BayElectronics: return systems_.bayTemp;
        case Read::CabinPressure: return capsule ? capsule->cabinPressure * 101.3 : 0;
        case Read::CabinTemp: return systems_.cabinTemp;
        case Read::CabinAirFlow: return systems_.airFlow * 1000;
        case Read::AirSupply: return (ship && ship->has(ModuleKind::Capsule) ? systems_.airShip : 0) + systems_.airCapsule;
        case Read::CarbonDioxide: return systems_.carbonDioxide / 1000;
        case Read::SuitPressure: return sealed() ? (systems_.suitOxygen > 0 ? 40 : 5) : capsule ? capsule->cabinPressure * 101.3 : 0;
        case Read::SuitOxygen: return systems_.suitOxygen / 60;
        case Read::ShieldTemp: {
            const Module* m = s ? s : capsule;
            return !m ? 0 : 15 + std::max(0.0, m->skinTemp - 288) * (0.06 + 0.7 * (1 - m->shield));
        }
        case Read::HullTemp: return (s ? s->skinTemp : capsule ? capsule->skinTemp : 288) - 273;
        case Read::Range: case Read::RangeRate: case Read::OffsetRight: case Read::OffsetUp:
        case Read::AnglePitch: case Read::AngleYaw: case Read::AngleRoll: {
            if (!scenario_.station) return 0;
            const Relative at = sensedPort(*crew);
            switch (r) {
                case Read::Range: return at.range;
                case Read::RangeRate: return at.rate;
                case Read::OffsetRight: return at.right;
                case Read::OffsetUp: return at.up;
                case Read::AnglePitch: return at.pitch / kDeg;
                case Read::AngleYaw: return at.yaw / kDeg;
                default: return at.roll / kDeg;
            }
        }
        case Read::Count: break;
    }
    return 0;
}

void Sim::updatePanel() {
    Panel& p = panel_;
    Systems& y = systems_;
    const Body* ship = stack();
    const Module* s = ship ? &ship->modules[size_t(ship->find(ModuleKind::Ship))] : nullptr;
    const Module* booster = ship && ship->has(ModuleKind::Booster) ? &ship->modules[0] : nullptr;
    const Body* crew = crewBody();
    const Module* capsule = crew ? &crew->modules.back() : nullptr;
    p.ship_ = ship && ship->has(ModuleKind::Capsule);
    for (size_t i = 0; i < 2; ++i) p.powered_[i] = p.ship_ && y.volts[i] > 20;

    for (size_t k = 0; k < size_t(Read::Count); ++k) {
        const Read r = Read(k);
        const ReadInfo& about = info(r);
        const double real = truth(r);
        for (size_t c = 0; c < size_t(about.channels); ++c) {
            Reading& out = p.channels_[k][c];
            const Systems::SensorFault& f = y.sensors[k][c];
            const bool wired = onCapsule(r) || (p.ship_ && (!onBooster(r) || booster) && (about.channels < 2 || y.volts[c] > 20));
            if (f.kind == Systems::Dead || !wired) { out.health = Health::Dead; continue; }
            if (f.kind == Systems::Stuck && time_ > 0) { out.health = Health::Good; continue; }
            // The further away the port, the rougher the measurement
            const double rough = r < Read::Range || r > Read::OffsetUp ? 1 : 0.3 + p.channels_[size_t(Read::Range)][c].value / 100;
            double v = real + dialRng_.range(-1, 1) * flicker(r) * rough;
            if (f.kind == Systems::Biased) v += f.by;
            if (f.kind == Systems::Noisy) v += dialRng_.range(-1, 1) * f.by;
            out.health = v < about.low - 1e-6 || v > about.high + 1e-6 ? Health::OffScale : Health::Good;
            out.value = clamp(v, about.low, about.high);
        }
    }

    // States
    const double burn = ship ? [&] { double t = 0; for (const Engine& e : ship->modules[0].engines) t += e.throttle; return t; }() : 0;
    if (burn > 0.01) lastBurn_ = time_;
    for (size_t i = 0; i < 16; ++i) {
        const Module* m = i < 9 ? booster : p.ship_ ? s : nullptr;
        if (!m) { p.engines_[i] = State::Unknown; continue; }
        const Engine& e = m->engines[i < 9 ? i : i - 9];
        if (i < 9 ? !e.usable() : y.engineFailed[i]) p.engines_[i] = State::Failed;
        else if (i >= 9 && !y.power()) p.engines_[i] = State::Unknown;
        else if (e.throttle > 0.05) p.engines_[i] = e.starting ? State::Starting : State::On;
        else if (y.engineAsked[i] > 0.1) p.engines_[i] = State::Starting;
        else p.engines_[i] = i < 9 || y.engineUsed[i] ? State::Off : State::NotTested;
    }
    for (size_t i = 0; i < 3; ++i) {
        const bool on = pressed(Switch(int(Switch::Computer1) + int(i)));
        p.computers_[i] = !on ? State::Off : y.runs(int(i)) ? State::On : y.computerUp[i] > 0 ? State::Starting : State::Failed;
    }
    for (size_t i = 0; i < 5; ++i) {
        const Parachute* c = capsule ? &capsule->chutes[i] : nullptr;
        p.chutes_[i] = !c ? State::Unknown : c->deployed && c->working ? State::On : y.chuteTested[i] ? (c->working ? State::Off : State::Failed) : State::NotTested;
        if (c && !c->working && (c->deployed || pressed(c->main ? Switch::Mains : Switch::Drogues))) p.chutes_[i] = State::Failed;
    }
    for (size_t i = 0; i < p.jets_.size(); ++i) p.jets_[i] = p.ship_ && s && i < s->jets.size() && s->jets[i].firing;
    for (size_t g = 0; g < 4; ++g) {
        const bool on = p.jets_[g * 3] || p.jets_[g * 3 + 1] || p.jets_[g * 3 + 2] || p.jets_[12 + g * 2] || p.jets_[13 + g * 2];
        podDuty_[g] += ((on ? 1.0 : 0.0) - podDuty_[g]) * (kEvery * kStep / 20);
    }

    for (size_t r = 0; r < size_t(Read::Count); ++r) if (p.disagree(Read(r))) parted_[r] = time_;

    // The last two minutes
    const double share = kEvery * kStep / kSmooth;
    for (size_t r = 0; r < size_t(Read::Count); ++r) {
        const Reading now = p.reading(Read(r));
        // The computer knows how long each thruster burned. What it used that way is no loss
        const double value = now.value + (Read(r) == Read::ThrusterFuel && scenario_.station ? jetsUsed_ : 0);
        if (now.health != Health::Dead) smooth_[r] += (value - smooth_[r]) * share;
        // A burn empties tanks by itself, and the readings need a moment to settle afterwards
        const bool tank = Read(r) >= Read::BoosterOxygen && Read(r) <= Read::ShipMethanePressure;
        // So does steering with the thrusters
        const bool jets = Read(r) == Read::ThrusterFuel && !scenario_.station && *std::max_element(podDuty_.begin(), podDuty_.end()) > 0.12;
        if ((tank && time_ - lastBurn_ < 40) || jets || now.health == Health::Dead || std::abs(value - smooth_[r]) > 0.05 * (info(Read(r)).high - info(Read(r)).low)) {
            if (now.health != Health::Dead) smooth_[r] = value;
            past_[r].fill(smooth_[r]);
        }
    }
    if (time_ >= nextSlot_) {
        nextSlot_ = time_ + kSlot;
        for (size_t r = 0; r < size_t(Read::Count); ++r) {
            std::move(past_[r].begin() + 1, past_[r].end(), past_[r].begin());
            past_[r].back() = smooth_[r];
        }
    }
    updateAlarms();
}

double Sim::falling(Read r) const {
    const auto& v = past_[size_t(r)];
    return (v.front() - v.back()) / ((kSlots - 1) * kSlot / 60);
}

// ---- Alarms --------------------------------------------------------------------------------------

void Sim::updateAlarms() {
    Panel& p = panel_;
    auto now = [&](Read r) { return p.reading(r).value; };
    auto good = [&](Read r) { return p.reading(r).health != Health::Dead; };
    const Body* crew = crewBody();
    const bool flying = crew && (crew->status == BodyStatus::Flying || crew->status == BodyStatus::Docked);
    const bool booster = p.ship_ && good(Read::BoosterOxygen);
    const bool docked = crew && crew->status == BodyStatus::Docked;
    const bool coasting = p.ship_ && !booster && now(Read::AirPressure) < 0.02 && time_ - lastBurn_ > 20;
    // A turn that somebody asked for is no riddle
    const Body* whole = stack();
    const Vec3 nose = whole ? whole->rot.rotate({0, 1, 0}) : Vec3{0, 1, 0};
    if (!whole || angleBetween(nose, command[kStack].nose) > 4 * kDeg || length(command[kStack].shove) > 0) turned_ = time_;
    const bool steady = !docked && time_ - turned_ > 25 && now(Read::OrbitLow) > 100;
    const bool suits = p.isOn(Switch::SuitsSealed);
    auto failed = [&](int from, int to) { for (int i = from; i < to; ++i) if (p.engine(i) == State::Failed) return true; return false; };

    auto wrong = [&](AlarmId id) {
        switch (id) {
            case AlarmId::Fire: return (booster && now(Read::BoosterBayTemp) > 180) || (p.ship_ && now(Read::ShipBayTemp) > 180);
            case AlarmId::CabinFalling: return falling(Read::CabinPressure) > 0.4 && now(Read::CabinPressure) < 100;
            case AlarmId::CabinLow: return now(Read::CabinPressure) < 70;
            case AlarmId::AirSupplyFalling: return now(Read::AirSupply) < (p.ship_ ? 9 : 3);
            case AlarmId::AirFlowHigh: return now(Read::CabinAirFlow) > 0.7;
            case AlarmId::AirStale: return now(Read::CarbonDioxide) > 0.9;
            case AlarmId::SuitLow: return suits && now(Read::SuitOxygen) < 40;
            case AlarmId::CabinHot: return now(Read::CabinTemp) > 32;
            case AlarmId::ShipOxygenFalling: return coasting && good(Read::ShipOxygen) && falling(Read::ShipOxygen) > 0.012;
            case AlarmId::ShipMethaneFalling: return coasting && good(Read::ShipMethane) && falling(Read::ShipMethane) > 0.012;
            case AlarmId::ShipOxygenPressure: return coasting && good(Read::ShipOxygenPressure) && now(Read::ShipOxygenPressure) < 200;
            case AlarmId::ShipMethanePressure: return coasting && good(Read::ShipMethanePressure) && now(Read::ShipMethanePressure) < 200;
            case AlarmId::BoosterOxygen: return booster && now(Read::BoosterOxygen) > 3 && now(Read::BoosterOxygenPressure) < 150;
            case AlarmId::BoosterEngine: return booster && failed(0, 9);
            case AlarmId::EngineFailed: return p.ship_ && failed(9, 16);
            case AlarmId::BusA: return p.ship_ && now(Read::VoltsA) < 24;
            case AlarmId::BusB: return p.ship_ && now(Read::VoltsB) < 24;
            case AlarmId::BatteryLow: return now(Read::Battery) < 30;
            case AlarmId::Computer1: return p.ship_ && p.computer(0) == State::Failed;
            case AlarmId::Computer2: return p.ship_ && p.computer(1) == State::Failed;
            case AlarmId::Computer3: return p.computer(2) == State::Failed;
            case AlarmId::NoComputer: return p.computer(0) != State::On && p.computer(1) != State::On && p.computer(2) != State::On;
            case AlarmId::CoolantAFalling: return p.ship_ && (now(Read::CoolantA) < 80 || falling(Read::CoolantA) > 0.3);
            case AlarmId::CoolantBFalling: return p.ship_ && (now(Read::CoolantB) < 80 || falling(Read::CoolantB) > 0.3);
            case AlarmId::ElectronicsHot: return p.ship_ && good(Read::BayElectronics) && now(Read::BayElectronics) > 42;
            case AlarmId::SpinHigh: return coasting && steady && std::max({std::abs(now(Read::SpinX)), std::abs(now(Read::SpinY)), std::abs(now(Read::SpinZ))}) > 9;
            case AlarmId::SpinCreeping: return coasting && steady && *std::max_element(podDuty_.begin(), podDuty_.end()) > 0.55;
            case AlarmId::ThrusterFuelFalling: return coasting && (steady || scenario_.station) && falling(Read::ThrusterFuel) > 0.08;
            case AlarmId::SensorsDisagree: {
                for (int r = 0; r < int(Read::Count); ++r) if (p.source(Read(r)) < 0 && time_ - parted_[size_t(r)] < (p.alarm(AlarmId::SensorsDisagree) ? 90 : 3)) return true;
                return false;
            }
            case AlarmId::SignalLost: {
                if (!p.ship_) return false;
                for (size_t r = 0; r < size_t(Read::Count); ++r) for (size_t c = 0; c < size_t(info(Read(r)).channels); ++c)
                    if (!onBooster(Read(r)) && p.channels_[r][c].health == Health::Dead) return true;
                return false;
            }
            case AlarmId::ShieldHot: return good(Read::ShieldTemp) && now(Read::ShieldTemp) > 230;
            case AlarmId::ChuteCircuit: for (int i = 0; i < 5; ++i) if (p.chute(i) == State::Failed) return true; return false;
            case AlarmId::StageStuck: return booster && p.isOn(Switch::SplitStage);
            case AlarmId::ClosingFast: return p.isOn(Switch::NoseCover) && good(Read::Range) && now(Read::Range) < 1000 && -now(Read::RangeRate) > 0.17 + 0.006 * now(Read::Range);
            case AlarmId::OffCorridor: return p.isOn(Switch::DockingRing) && good(Read::OffsetRight) && now(Read::Range) < 190 && now(Read::RangeRate) < 0.05 &&
                                              std::hypot(now(Read::OffsetRight), now(Read::OffsetUp)) > 1.0 + 0.10 * now(Read::Range);
            case AlarmId::NotCaught: return time_ - bumped_ < 60 && station_.link == Link::Free;
            case AlarmId::Count: break;
        }
        return false;
    };

    for (const Rule& rule : kRules) {
        double& since = p.pendingSince_[size_t(rule.id)];
        const bool on = flying && wrong(rule.id);
        if (on && since < 0) since = time_;
        Alert* listed = nullptr;
        for (Alert& a : p.alarms_) if (a.id == rule.id) listed = &a;
        if (on && time_ - since >= rule.wait) {
            if (!listed) {
                p.alarms_.insert(p.alarms_.begin(), Alert{rule.id, rule.level, rule.text, rule.page, time_, true, false});
                p.ringing_ = true;
            } else listed->active = true;
        }
        if (!on) {
            since = -1;
            if (listed) listed->active = false;
        }
    }
    std::erase_if(p.alarms_, [](const Alert& a) { return !a.active && a.acknowledged; });
    p.loudest_ = Level::Advisory;
    bool open = false;
    for (const Alert& a : p.alarms_) if (!a.acknowledged) { p.loudest_ = std::min(p.loudest_, a.level); open = true; }
    p.ringing_ = p.ringing_ && open;
}

void Sim::acknowledge(Who who) {
    if (std::all_of(panel_.alarms_.begin(), panel_.alarms_.end(), [](const Alert& a) { return a.acknowledged; })) return;
    for (Alert& a : panel_.alarms_) a.acknowledged = true;
    panel_.ringing_ = false;
    Action act;
    act.time = time_; act.who = who; act.what = Action::Acknowledged; act.page = Page::Alarms;
    panel_.log_.push_back(act);
}
void Sim::acknowledge(AlarmId id, Who who) {
    Alert* one = nullptr;
    for (Alert& a : panel_.alarms_) if (a.id == id && !a.acknowledged) one = &a;
    if (!one) return;
    one->acknowledged = true;
    if (std::all_of(panel_.alarms_.begin(), panel_.alarms_.end(), [](const Alert& a) { return a.acknowledged; })) panel_.ringing_ = false;
    Action act;
    act.time = time_; act.who = who; act.what = Action::Acknowledged; act.page = one->page;
    panel_.log_.push_back(act);
}
void Sim::silence(Who who) {
    if (!panel_.ringing_) return;
    panel_.ringing_ = false;
    Action a;
    a.time = time_; a.who = who; a.what = Action::Silenced; a.page = Page::Alarms;
    panel_.log_.push_back(a);
}
void Sim::look(Page p, Who who) {
    Action a;
    a.time = time_; a.who = who; a.what = Action::Looked; a.page = p;
    panel_.log_.push_back(a);
}

// ---- What the flight computer believes -------------------------------------------------------------

const Body* Sim::seen(Seat seat) const {
    const Body* real = seat == kCapsule ? capsule() : stack();
    if (!scenario_.strike || !real) return real;
    return seat >= 0 && hasSeen_[size_t(seat)] && seen_[size_t(seat)].id == real->id ? &seen_[size_t(seat)] : real;
}

void Sim::updateSeen() {
    if (!scenario_.strike) return;
    const Panel& p = panel_;
    const Systems& y = systems_;
    if (const Body* b = scenario_.station ? crewBody() : nullptr) {
        seenPort_ = sensedPort(*b);
        portInSight_ = p.reading(Read::Range).health == Health::Good;
        double* const real[4] = {&seenPort_.range, &seenPort_.rate, &seenPort_.right, &seenPort_.up};
        for (int i = 0; i < 4; ++i) {
            const Read r = Read(int(Read::Range) + i);
            const int chosen = p.source(r) >= 0 ? p.source(r) : p.reading(r, 0).health == Health::Good ? 0 : 1;
            const Systems::SensorFault& f = y.sensors[size_t(r)][size_t(chosen)];
            const double true_ = *real[i];
            if (f.kind == Systems::Biased) *real[i] += f.by;
            if (f.kind == Systems::Stuck || f.kind == Systems::Dead) *real[i] = p.reading(r).value;
            if (i == 0) seenPort_.ahead += *real[i] - true_;
            if (i == 1) seenPort_.speed.z += *real[i] - true_;
        }
    }
    for (int seat : {int(kStack), int(kCapsule)}) {
        const Body* real = seat == kCapsule ? capsule() : stack();
        hasSeen_[size_t(seat)] = real != nullptr;
        if (!real) continue;
        Body& b = seen_[size_t(seat)];
        b = *real;
        b.pos += drift_.pos;
        b.vel += drift_.vel;
        b.rot = normalize(Quat{1, drift_.tilt.x / 2, drift_.tilt.y / 2, drift_.tilt.z / 2} * b.rot);
        if (!weather_.still()) {
            const double alt = planet::altitude(b.pos);
            b.wind = alt < 100000 ? fromLocal(b.pos, weather_.forecast(alt, time_)) : Vec3{};
            b.thick = 1;
        }
        if (scenario_.landing) { seeBooster(b); continue; }
        // A gyro that is off by a little turns the whole ship with it
        double* const spin[3] = {&b.spin.x, &b.spin.y, &b.spin.z};
        for (int i = 0; i < 3; ++i) {
            const Read r = Read(int(Read::SpinX) + i);
            const int chosen = p.source(r) >= 0 ? p.source(r) : p.reading(r, 0).health == Health::Good ? 0 : 1;
            const Systems::SensorFault& f = y.sensors[size_t(r)][size_t(chosen)];
            if (f.kind == Systems::Biased) *spin[i] += clamp(f.by, -2, 2) * kDeg;
            if (f.kind == Systems::Stuck) *spin[i] = p.reading(r).value * kDeg;
        }
        for (Module& m : b.modules) {
            m.hull = m.avionics = m.legs = 1;
            m.leak = m.brokenLines = 0;
            if (m.kind == ModuleKind::Capsule) {
                m.shield = 1;
                m.cabinPressure = p.reading(Read::CabinPressure).value / 101.3;
                for (size_t i = 0; i < m.chutes.size(); ++i) m.chutes[i].working = p.chute(int(i)) != State::Failed;
                continue;
            }
            if (m.kind != ModuleKind::Ship) continue;
            m.shield = p.shieldSeen() < 0 ? 1 : p.shieldSeen();
            for (Jet& j : m.jets) j.stuck = false;
            // Little pressure: do not count on the pumps of the main engines
            const double gas = std::min(p.reading(Read::ShipOxygenPressure).value, p.reading(Read::ShipMethanePressure).value);
            starved_ = gas < (starved_ ? 225 : 185);
            for (size_t i = 0; i < m.engines.size(); ++i) {
                Engine& e = m.engines[i];
                e.health = y.engineFailed[9 + i] || !pressed(Switch(int(Switch::Main1) + int(i))) || !y.power() || (starved_ && i < 3) ? 0 : 1;
            }
            m.prop = 0;
            for (size_t i = 0; i < 2; ++i) {
                const Read level = i ? Read::ShipMethane : Read::ShipOxygen;
                const Reading now = p.reading(level);
                // Healthy gauges: use the exact level, so that gauge flicker never shakes the throttle
                const bool fine = std::abs(now.value / 100 - m.tanks[i].level()) < 0.004;
                if (!fine) m.tanks[i].mass = now.value / 100 * m.tanks[i].capacity;
                m.prop += m.tanks[i].mass;
            }
        }
    }
}

}  // namespace salvus
