// Trouble in orbit. The crew hears an alarm, takes a moment, opens the book and works through
// it by hand, one question and one switch at a time. All it has is the panel, so a gauge that
// lies misleads it like it would mislead anybody.
#include <algorithm>
#include "internal.hpp"
#include "salvus/autopilot.hpp"

namespace salvus {
namespace {
constexpr double kLandWith = 6.5;           // % in both tanks that deorbit and landing take, with something to spare
constexpr double kDownWith = 1.2;           // % that at least slows the ship out of orbit
constexpr double kClimbWith = 2.5;          // % for the burns up to the station
constexpr double kTripWith = 32, kDockWith = 15;       // % of the thruster fuel for the whole trip up, and from the last kilometres on
constexpr double kWayDown = 45 * 60;        // s from the deorbit burn to the ground, with a margin
constexpr double kDescent = 2350;           // s from the deorbit burn to the landing

// A number between 0 and 1 that is always the same for the same moment: people differ, replays do not.
double whim(double t, int salt) {
    Rng r(uint64_t(t * 50) * 7919 + uint64_t(salt) * 104729 + 3);
    r.next();
    return r.uniform();
}
std::string sentence(std::string s) {       // OXYGEN LEVEL FALLING -> oxygen level falling
    for (size_t i = 0; i < s.size(); ++i) s[i] = char(std::tolower((unsigned char)s[i]));
    for (const char* bus : {"bus a", "bus b", "loop a", "loop b"})
        if (const size_t at = s.find(bus); at != std::string::npos) { const size_t end = at + std::string(bus).size() - 1; s[end] = char(std::toupper((unsigned char)s[end])); }
    return s;
}
std::string minutes(double s) { return s > 3 * 3600 ? format("%.0f hours", s / 3600) : std::to_string(std::max(1, int(std::lround(s / 60)))) + " min"; }
}  // namespace

Vec3 Autopilot::siteUp() const { return divert_ ? normalize(site_ + Vec3{0, planet::kRadius, 0}) : Vec3{0, 1, 0}; }

// ---- Reading the panel -------------------------------------------------------------------------

bool Autopilot::answer(const Sim& sim, Ask a) const {
    const Panel& p = sim.panel();
    auto now = [&](Read r) { return p.reading(r).value; };
    auto failed = [&](int i) { return p.engine(i) == State::Failed; };
    double busiest = 0;
    for (int i = 0; i < 4; ++i) busiest = std::max(busiest, sim.working(i));
    switch (a) {
        case Ask::None: return true;
        case Ask::BothBaysHot: return !p.disagree(Read::ShipBayTemp) && !p.disagree(Read::BoosterBayTemp);
        case Ask::BayHot: return std::max(now(Read::ShipBayTemp), now(Read::BoosterBayTemp)) > 180;
        case Ask::BayCooling: return sim.falling(Read::ShipBayTemp) > 0 || sim.falling(Read::BoosterBayTemp) > 0;
        case Ask::BoosterAttached: return p.reading(Read::BoosterOxygen).health != Health::Dead;
        case Ask::BothCabinFalling: return !p.disagree(Read::CabinPressure) && (sim.falling(Read::CabinPressure) > 0.15 || now(Read::CabinPressure) < 95);
        case Ask::AirFlowHigh: return now(Read::CabinAirFlow) > 0.7;
        case Ask::TimeToSearch: return sim.falling(Read::AirSupply) <= 0 || now(Read::AirSupply) / sim.falling(Read::AirSupply) > 10;
        case Ask::PlaceStandsOut: return loudest(p) >= 0;
        case Ask::SealHolds: return p.sealLoss() >= 0 && p.sealLoss() < 2;
        case Ask::CabinHolds: return now(Read::CabinAirFlow) < 0.7 && now(Read::CabinPressure) > 90;
        case Ask::AirSupplyFalling: return p.isOn(Switch::Hatch) || sim.falling(Read::AirSupply) > 0.02;
        case Ask::VeryStale: return now(Read::CarbonDioxide) > 2;
        case Ask::MuchAirGoingIn: return now(Read::CabinAirFlow) > 3;
        case Ask::BothOxygenFalling: return !p.disagree(Read::ShipOxygen) && sim.falling(Read::ShipOxygen) > 0.006;
        case Ask::BothMethaneFalling: return !p.disagree(Read::ShipMethane) && sim.falling(Read::ShipMethane) > 0.006;
        case Ask::TanksFallAlike: {
            const double o = sim.falling(Read::ShipOxygen), m = sim.falling(Read::ShipMethane);
            return o > 0.005 && m > 0.005 && o < 2.2 * m && m < 2.2 * o;
        }
        case Ask::EnginesOff: for (int i = 9; i < 16; ++i) if (p.engine(i) == State::On || p.engine(i) == State::Starting) return false; return true;
        case Ask::OxygenGasOpen: return p.isOn(Switch::OxygenGas);
        case Ask::MethaneGasOpen: return p.isOn(Switch::MethaneGas);
        case Ask::OxygenFalling: return sim.falling(Read::ShipOxygen) > 0.01;
        case Ask::MethaneFalling: return sim.falling(Read::ShipMethane) > 0.01;
        case Ask::TwoMainsWork: return failed(9) + failed(10) + failed(11) <= 1;
        case Ask::Engine1Failed: case Ask::Engine2Failed: case Ask::Engine3Failed: case Ask::Engine4Failed:
        case Ask::Engine5Failed: case Ask::Engine6Failed: case Ask::Engine7Failed: return failed(9 + int(a) - int(Ask::Engine1Failed));
        case Ask::BusAShort: return now(Read::VoltsA) < 10 && now(Read::AmpsA) > 150;
        case Ask::BusBShort: return now(Read::VoltsB) < 10 && now(Read::AmpsB) > 150;
        case Ask::CellAIdle: return p.isOn(Switch::FuelCellA) && now(Read::AmpsA) < 3;
        case Ask::CellBIdle: return p.isOn(Switch::FuelCellB) && now(Read::AmpsB) < 3;
        case Ask::AnyBusAlive: return std::max(now(Read::VoltsA), now(Read::VoltsB)) > 20;
        case Ask::BusALow: return now(Read::VoltsA) < 24;
        case Ask::BusBLow: return now(Read::VoltsB) < 24;
        case Ask::Above60: return now(Read::BayElectronics) > 60;
        case Ask::PumpsFine: return p.isOn(Switch::PumpA) && p.isOn(Switch::PumpB) && now(Read::CoolantA) > 30 && now(Read::CoolantB) > 30 && std::min(now(Read::VoltsA), now(Read::VoltsB)) > 20;
        case Ask::StillHeating: return sim.falling(Read::BayElectronics) < -0.1;
        case Ask::BothGyrosTurn: return !p.disagree(Read::SpinX) && !p.disagree(Read::SpinY) && !p.disagree(Read::SpinZ);
        case Ask::ThrusterFuelFalling: return sim.falling(Read::ThrusterFuel) > 0.08;
        case Ask::ThrustersBusy: return busiest > 0.45;
        case Ask::PushStopped: return busiest < 0.45;
        case Ask::FuelStopped: return sim.falling(Read::ThrusterFuel) < 0.05;
        case Ask::SeveralLost: {
            int dead = 0;
            for (int r = 0; r < int(Read::Count); ++r) for (int c = 0; c < info(Read(r)).channels; ++c)
                dead += p.reading(Read(r), c).health == Health::Dead && !(Read(r) >= Read::BoosterOxygen && Read(r) <= Read::BoosterBayTemp);
            return dead > 1;
        }
        case Ask::InTheAir: return now(Read::AirPressure) > 0.05;
        case Ask::TwoMainChutes: return (p.chute(2) != State::Failed) + (p.chute(3) != State::Failed) + (p.chute(4) != State::Failed) >= 2;
        case Ask::PortSensorsAgree: return !p.disagree(Read::Range) && !p.disagree(Read::RangeRate) && !p.disagree(Read::OffsetRight) && !p.disagree(Read::OffsetUp);
        case Ask::NoseCoverOpen: return p.isOn(Switch::NoseCover);
        case Ask::RingOut: return p.isOn(Switch::DockingRing);
        case Ask::FreeOfBooster: return p.reading(Read::BoosterOxygen).health == Health::Dead;
    }
    return false;
}

// The place that hisses 6 dB more than every other one that has been listened to. -1: none does
int Autopilot::loudest(const Panel& p) {
    int best = -1, places = 0;
    double most = -1, next = -1;
    for (int i = 0; i < kSpots; ++i) {
        const double h = p.heard(Spot(i));
        if (h < 0) continue;
        ++places;
        if (h > most) { next = most; most = h; best = i; } else next = std::max(next, h);
    }
    return places > 1 && most - next >= 6 ? best : -1;
}

// ---- Working through the book -------------------------------------------------------------------

void Autopilot::workThePanel(Sim& sim) {
    const Panel& p = sim.panel();
    const double t = sim.time();
    const bool climbing = phase_ == Phase::Countdown || phase_ == Phase::Ascent || phase_ == Phase::ShipBurn;
    if (sim.outcome().finished || !sim.crewBody() || sim.crewBody()->atRest()) return;

    if (uneasy_ < 0 && !climbing) {
        if (p.jolt() >= 0 && t - p.jolt() > 1.5) {
            uneasy_ = t;
            if (sim.outcome().crewHealth < 0.99) {
                decide(sim, "Something came through the cabin wall. Someone is hurt. Visors down, everyone.");
                if (hands_ && plan != Plan::CarryOn) sim.press(Switch::SuitsSealed, true, Who::Crew);
            } else decide(sim, p.joltSize() > 0.3 ? "Something hit the ship. Nobody saw what. Everyone to their screens." : "What was that noise? Everyone to their screens.");
        }
        for (const Alert& a : p.alarms()) if (t - a.since > 2.5) {
            uneasy_ = t;
            firstAlarm_ = a.id;
            decide(sim, "Alarm: " + sentence(a.text) + ". Nobody knows why yet.");
            break;
        }
        if (uneasy_ > 0) busyUntil_ = t + 4;
    }
    if (firstAlarm_ == AlarmId::Count && !climbing && !p.alarms().empty()) firstAlarm_ = p.alarms().back().id;
    if (!hands_ || plan == Plan::CarryOn || t < busyUntil_) return;

    // An alarm calls: stop the noise, look at the page it names, find the checklist
    for (const Alert& a : p.alarms()) {
        if (a.acknowledged || t - a.since < 3 + 6 * whim(a.since, int(a.id))) continue;
        const AlarmId id = a.id;
        const Page page = a.page;
        // Three alarms about the same air, or two about the same spin, are one job
        auto family = [](AlarmId k) {
            if (k == AlarmId::CabinLow || k == AlarmId::AirFlowHigh) return AlarmId::CabinFalling;
            return k == AlarmId::SpinCreeping ? AlarmId::SpinHigh : k;
        };
        bool open = false;
        for (Job& j : jobs_) if (family(j.id) == family(id)) { open = true; if (int(id) < int(j.id)) j = {id}; }       // the worse one has the better book
        const double before = workedAt_[size_t(id)];
        if (!open && (before <= 0 || t - before > 600)) jobs_.push_back({id});
        sim.acknowledge(id, Who::Crew);
        sim.look(page, Who::Crew);
        busyUntil_ = t + 2;
        return;
    }

    // A comparison came in: switch to the sensors that make sense
    const CheckState& compared = p.check(Check::Sensors);
    if (compared.done && sorted_ < compared.ends) {
        sorted_ = compared.ends;
        pickedAt_ = t;
        for (int r = 0; r < int(Read::Count); ++r) if (p.compared(Read(r))) sim.choose(Read(r), p.closer(Read(r)));
    }
    // Picked the wrong gyro? The stars show how the ship really turns
    if (const Body* b = sim.seen(kStack); b && phase_ != Phase::Docked && circling()) {
        if (angleBetween(b->rot.rotate({0, 1, 0}), advice_[kStack].nose) < 8 * kDeg) heldAt_ = t;
        const bool fights = std::max({sim.working(0), sim.working(1), sim.working(2), sim.working(3)}) > 0.6;
        if ((fights || t - heldAt_ > 60) && t - pickedAt_ > 45) {
            if (starsAt_ < t - 10) { starsAt_ = t; stars_ = b->rot; }
            else if (t - starsAt_ > 1) {
                const Quat turned = stars_.conj() * b->rot;
                const Vec3 rate = Vec3{turned.x, turned.y, turned.z} * (2 * (turned.w < 0 ? -1 : 1) / (t - starsAt_) / kDeg);
                const double by[3] = {rate.x, rate.y, rate.z};
                pickedAt_ = t;
                for (int i = 0; i < 3; ++i) {
                    const Read r = Read(int(Read::SpinX) + i);
                    if (p.source(r) < 0 || !p.disagree(r)) continue;
                    const int right = std::abs(p.reading(r, 0).value - by[i]) < std::abs(p.reading(r, 1).value - by[i]) ? 0 : 1;
                    if (right == p.source(r)) continue;
                    decide(sim, "The ship swings, so that was the wrong gyro. Taking the other one.");
                    sim.choose(r, right);
                }
            }
        }
    }
    for (int r = 0; r < int(Read::Count); ++r)       // the one they picked has died since
        if (p.source(Read(r)) >= 0 && p.reading(Read(r)).health == Health::Dead) sim.choose(Read(r), -1);

    // Nobody shuts thrusters on the way down
    if (!circling() || atPort()) {
        if (trial_ != Switch::Count) { sim.press(trial_, true, Who::Crew); trial_ = Switch::Count; }
        std::erase_if(jobs_, [](const Job& j) { return j.id == AlarmId::SpinHigh || j.id == AlarmId::SpinCreeping || j.id == AlarmId::ThrusterFuelFalling; });
    }

    // The most urgent checklist that is not waiting for something goes on by one step
    Job* job = nullptr;
    auto urgency = [](AlarmId id) { return int(id); };
    for (Job& j : jobs_) if (t >= j.ready && (!job || urgency(j.id) < urgency(job->id))) job = &j;
    if (job) {
        const Checklist& list = checklist(job->id);
        const Step& s = list.steps[size_t(job->step)];
        const double pace = 2.5 + 3.5 * whim(t, job->step);
        busyUntil_ = t + pace;
        if (!job->asked) sim.look(s.page, Who::Crew);
        switch (s.kind) {
            case Step::Decide:
                if (s.wait > 0 && !job->asked) { job->asked = true; job->ready = t + s.wait; return; }
                job->step = answer(sim, s.ask) ? s.yes : s.no;
                break;
            case Step::Flip:
                // Turning a computer or a cell back on right away would not help it
                if (s.on && s.flip >= Switch::Computer1 && s.flip <= Switch::Computer3 && !p.isOn(s.flip) && !job->asked) { job->asked = true; job->ready = t + 5; return; }
                sim.press(s.flip, s.on, Who::Crew);
                if (s.flip >= Switch::PodA && s.flip <= Switch::PodD) trial_ = s.on ? Switch::Count : s.flip;
                job->step = s.yes;
                break;
            case Step::Test: {
                const CheckState& c = p.check(s.test);
                if (s.test == Check::FindHole) {
                    // Place by place, all the way round: next to the hole it is loud as well. Twice at most
                    if (c.running) { job->ready = c.ends + 1; return; }
                    if (!job->asked) { job->asked = true; job->listened = 0; }
                    if (job->listened == 2 * kSpots || (job->listened == kSpots && loudest(p) >= 0)) { job->step = s.yes; break; }
                    static const Spot round[] = {Spot::Commander, Spot::Pilot, Spot::Specialist, Spot::Engineer, Spot::Hatch};
                    sim.run(s.test, Who::Crew, int(round[(job->listened++ + int(5 * whim(uneasy_, 5))) % kSpots]));
                    job->ready = p.check(s.test).ends + 1;
                    return;
                }
                const bool fresh = c.done && t - c.ends < 900 && c.ends > uneasy_ && s.test != Check::PatchHole;
                if (!job->asked && !fresh) { sim.run(s.test, Who::Crew, s.test == Check::PatchHole ? loudest(p) : -1); job->asked = true; job->ready = p.check(s.test).ends + 1; return; }
                job->step = s.yes;
                break;
            }
            case Step::Log: case Step::Load: case Step::Turn: case Step::Enable: job->step = s.yes; break;      // only on the timeline
            case Step::End:
                trial_ = Switch::Count;
                workedAt_[size_t(job->id)] = t;
                jobs_.erase(jobs_.begin() + (job - jobs_.data()));
                return;
        }
        job->asked = false;
        return;
    }

    // Nothing left to chase, but something did happen: check what no alarm would tell
    if (uneasy_ > 0 && circling() && jobs_.empty() && t - uneasy_ > 25 && sim.stack()) {
        static const Check rounds[] = {Check::Sensors, Check::Thrusters, Check::Engines, Check::Chutes, Check::Shield};
        if (nextCheck_ < int(std::size(rounds))) {
            const Check c = rounds[nextCheck_];
            const CheckState& k = p.check(c);
            if (k.running) { busyUntil_ = t + 3; return; }
            if (!k.done || k.ends < uneasy_) { sim.look(info(c).page, Who::Crew); sim.run(c, Who::Crew); busyUntil_ = p.check(c).ends + 2; return; }
            ++nextCheck_;
        }
    }
    // Sealed for nothing: the suits' own oxygen is for later
    if (p.isOn(Switch::SuitsSealed) && jobs_.empty() && p.reading(Read::CabinPressure).value > 95 && sim.falling(Read::CabinPressure) < 0.05 &&
        p.reading(Read::CabinAirFlow).value < 0.7 && t - uneasy_ > 1200 && circling()) sim.press(Switch::SuitsSealed, false, Who::Crew);
}

// ---- How long does it last? -----------------------------------------------------------------------

double Autopilot::lastsUntil(const Sim& sim, std::string& what, bool toStation) const {
    const Panel& p = sim.panel();
    const double t = sim.time();
    auto now = [&](Read r) { return p.reading(r).value; };
    double least = 1e18;
    auto until = [&](double s, const char* name) { if (t + s < least) { least = t + s; what = name; } };
    for (Read r : {Read::ShipOxygen, Read::ShipMethane}) {
        const double rate = sim.falling(r) / 60, level = now(r);
        if (rate < 1e-4 || p.disagree(r)) continue;
        if (toStation) { until((level - (trip_.leg < Leg::Approach ? kClimbWith : 0.2)) / rate, r == Read::ShipOxygen ? "oxygen" : "methane"); continue; }
        // It keeps leaking all the way down. If a landing is out of reach anyway, the ship only has to get out of orbit
        const double landing = (level - kLandWith) / rate - kDescent;
        until(landing > 0 ? landing : (level - kDownWith) / rate - 120, r == Read::ShipOxygen ? "oxygen" : "methane");
    }
    const double air = sim.falling(Read::AirSupply) / 60;
    // Once the visors are shut and the cabin is given up, four suits draw 1.2 g a second
    if (air > 3e-4) until(std::min(now(Read::AirSupply), 8.0) / 0.0012 + now(Read::SuitOxygen) * 60 - (toStation ? 300 : kWayDown), "air");
    // The supply is gone or shut: only what the suits carry is left
    else if (p.isOn(Switch::SuitsSealed) && sim.falling(Read::SuitOxygen) > 0.5) until(now(Read::SuitOxygen) * 60 - (toStation ? 300 : kWayDown), "air");
    const double heating = -sim.falling(Read::BayElectronics) / 60;
    if (heating > 1e-3 && now(Read::BayElectronics) > 30) until((66 - now(Read::BayElectronics)) / heating - (toStation ? 0 : kWayDown * 0.3), "cooling");
    const double jets = sim.falling(Read::ThrusterFuel) / 60;
    const double enough = !toStation ? 15 : trip_.leg < Leg::Approach ? kTripWith : kDockWith;
    if (now(Read::ThrusterFuel) < enough) until(0, "thruster fuel");
    else if (jets > 2e-3) until((now(Read::ThrusterFuel) - enough) / jets, "thruster fuel");
    return least;
}

// Stay for the base, come down on the nearest land, or leave the ship?
void Autopilot::judgeOrbit(Sim& sim, const Body& b, Command& c) {
    if (travelling()) { judgeStation(sim, b, c); return; }
    const Panel& p = sim.panel();
    const double t = sim.time();
    if (phase_ != Phase::Orbit) {
        // The pumps of the main engines need gas behind the propellant
        if (hands_ && uneasy_ > 0 && (phase_ == Phase::Deorbit || phase_ == Phase::Entry))
            for (Switch s : {Switch::OxygenGas, Switch::MethaneGas}) if (!p.isOn(s)) sim.press(s, true, Who::Crew);
        return;
    }
    // Down at once: burn here, and aim the glide at where that naturally ends
    const Vec3 along = normalize(reject(b.vel, normalize(b.pos)));
    auto comeDown = [&](const Vec3& where) {
        site_ = where;
        divert_ = true;
        urgent_ = false;
        if (hands_) for (Switch s : {Switch::OxygenGas, Switch::MethaneGas}) sim.press(s, true, Who::Crew);
        enter(sim, Phase::Deorbit);
    };
    auto burnHere = [&] { return predictImpact(b.pos, b.vel - along * burnDown(b), t, b.mass, kFalling, 0.28, &sim.weather()); };
    if (p.isOn(Switch::ComeHomeNow)) urgent_ = true;
    if (urgent_ && dot(b.rot.rotate({0, 1, 0}), -along) > 0.97) {
        const Impact here = burnHere();
        if (here.valid) { comeDown(here.pos); return; }
    }
    if (uneasy_ < 0 || t < nextJudge_ || !b.has(ModuleKind::Capsule)) return;
    nextJudge_ = t + 2;
    const bool alarmed = firstAlarm_ != AlarmId::Count;
    if (plan == Plan::Escape) { if (alarmed) abandon(sim, b, c, "An alarm in orbit, and nobody knows why. The crew leaves in the capsule at once."); return; }
    if (plan == Plan::SplitNow) { if (alarmed && !urgent_) { urgent_ = true; decide(sim, "An alarm in orbit, and nobody knows why. The ship comes down at once, wherever that is."); } return; }

    // A ship that no longer obeys
    const double since = t - uneasy_;
    const bool dark = std::max(p.reading(Read::VoltsA).value, p.reading(Read::VoltsB).value) < 20;
    if (dark && since > 150 && t > busyUntil_ && jobs_.empty()) { abandon(sim, b, c, "The ship has no power left, and without it no engine and no thruster. The crew takes the capsule."); return; }
    if (p.reading(Read::ThrusterFuel).value < 1.5) { abandon(sim, b, c, "The ship cannot turn any more. The crew takes the capsule."); return; }
    int engines = 0;
    for (int i = 9; i < 16; ++i) engines += p.engine(i) != State::Failed;
    if (!engines) { abandon(sim, b, c, "No engine answers. The crew takes the capsule home."); return; }

    // Gas back on in time for the burn
    if (hands_ && homeAt_ - t < 420) for (Switch s : {Switch::OxygenGas, Switch::MethaneGas}) if (!p.isOn(s)) sim.press(s, true, Who::Crew);

    if (plan == Plan::HoldThenSplit || since < 60) return;
    std::string what;
    const double until = lastsUntil(sim, what);
    if (until > 1e17 || until > homeAt_ + 60 || urgent_ || divert_) return;
    if (until - t < 90) {
        urgent_ = true;
        if (hands_) sim.press(Switch::ComeHomeNow, true, Who::Crew);
        decide(sim, "The " + what + " is running out faster than the way to the base takes. Down now, wherever that is.");
        return;
    }
    if (shortOf_ != what) decide(sim, "The " + what + " lasts about " + minutes(until - t) + ", the next pass over the base is in " + minutes(homeAt_ - t) + ". Looking for land under the path.");
    shortOf_ = what;
    // Where would a burn now end?
    const Impact spot = burnHere();
    if (!spot.valid) return;
    const Vec3 up = normalize(spot.pos + Vec3{0, planet::kRadius, 0}), side = anyPerpendicular(up);
    bool land = !planet::isWater(spot.pos);
    for (int i = 0; i < 6; ++i) land = land && !planet::isWater(spot.pos + axisAngle(up, i * kPi / 3).rotate(side) * 15000);
    if (!land) return;
    decide(sim, "There is land below. The ship comes down there instead of waiting for the base.");
    comeDown(spot.pos);
}

// ---- Afterwards ----------------------------------------------------------------------------------

Verdict Autopilot::explainStrike(const Sim& sim) const {
    const Outcome& o = sim.outcome();
    Verdict v;
    const bool crewLost = o.crew == CrewFate::Lost, shipHome = o.ship == ShipFate::Recovered || o.ship == ShipFate::Damaged;
    v.title = crewLost ? (shipHome ? "Crew lost" : "Crew and ship lost") : shipHome ? "Everyone home, ship and all" : "Crew saved, ship lost";
    if (o.delivery && !crewLost) {
        const std::string goods = o.delivered >= 0.995 ? "supplies delivered" : o.delivered > 0.01 ? format("%.0f%% of the supplies delivered", o.delivered * 100) : "nothing delivered";
        v.title = (o.ship == ShipFate::Docked || sim.station()->crewInside ? "Crew safe on the station, " : shipHome ? "Everyone home, " : "Crew saved, ship lost, ") + goods;
    }
    double hit = -1;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::Impact && e.secret) { hit = e.time; v.reason = e.text + "."; }
        const bool turn = e.type == EventType::Impact || e.type == EventType::Explosion || e.type == EventType::Breakup || e.type == EventType::Crash ||
                          e.type == EventType::Splashdown || e.type == EventType::Touchdown || e.type == EventType::ChuteTorn ||
                          e.type == EventType::Captured || e.type == EventType::Contact || e.type == EventType::Unloaded || e.type == EventType::Undocked;
        if (turn && (v.moments.empty() || e.time - v.moments.back().time > 0.2)) v.moments.push_back({e.time, e.text});
    }
    if (hit < 0) v.reason = "The flight ended before anything hit it.";
    else {
        v.reason += " What it broke: ";
        const std::vector<std::string>& done = sim.damageDone();
        for (size_t i = 0; i < done.size(); ++i) v.reason += (i ? ", " : "") + (i ? std::string(1, char(std::tolower((unsigned char)done[i][0]))) + done[i].substr(1) : done[i]);
        v.reason += ".";
        if (firstAlarm_ != AlarmId::Count) {
            for (const Action& a : sim.panel().log()) if (a.time > hit && (a.what == Action::Flipped || a.what == Action::Tested) && a.who != Who::Computer) {
                v.reason += format(" The first switch was touched %.0f s later.", a.time - hit);
                break;
            }
        } else v.reason += " No alarm ever told the crew.";
    }
    v.moments.insert(v.moments.end(), decisions_.begin(), decisions_.end());
    std::stable_sort(v.moments.begin(), v.moments.end(), [](const Decision& a, const Decision& b) { return a.time < b.time; });
    return v;
}

}  // namespace salvus
