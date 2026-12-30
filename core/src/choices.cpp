// Something is wrong on a flight to the station. Go on, turn back, stay there, or get down
// quickly? Close to the station there is one more question: could this ship hurt the people on
// it? Everything here is worked out from the panel. Nobody knows what really broke.
#include <algorithm>
#include "internal.hpp"
#include "salvus/autopilot.hpp"

namespace salvus {
namespace {
constexpr double kDescent = 2650;           // s from the deorbit burn to the landing
constexpr double kOpenUp = 5400;            // s from the first touch to an open hatch
constexpr double kThinkFor = 180;           // s before anybody weighs up a fault that does not get worse
constexpr double kLandWith = 8.0;           // % in both tanks for the burn down and the landing

std::string howLong(double s) {
    if (s > 1.9 * 3600) return format("%.0f hours", s / 3600);
    return format("%.0f minutes", std::max(1.0, s / 60));
}
}  // namespace

// ---- What still works --------------------------------------------------------------------------

// Would the ship bring everybody home and land?
bool Autopilot::fitForHome(const Sim& sim, const Body& b, std::string& why) const {
    const Panel& p = sim.panel();
    const Module& ship = b.modules[size_t(b.find(ModuleKind::Ship))];
    int pods = 0;
    for (int i = 0; i < 4; ++i) pods += p.pod(i) == State::On;
    double mains = 0, backups = 0;
    for (const Engine& e : ship.engines) if (e.usable()) (e.group == EngineGroup::Main ? mains : backups) += e.maxThrust(planet::kSeaLevelPressure);
    const double landing = (b.mass - ship.prop + 6000) * planet::kG0;
    if (ship.shield < 0.55) { why = "The heat shield is missing too many tiles."; return false; }
    if (std::max(mains, backups) < landing * 1.4) { why = "Too few engines are left to land on."; return false; }
    if (pods < 3) { why = "Fewer than three thruster groups answer."; return false; }
    if (p.computer(0) != State::On && p.computer(1) != State::On) { why = "No computer in the ship is running."; return false; }
    if (std::min(p.reading(Read::ShipOxygen).value, p.reading(Read::ShipMethane).value) < kLandWith) { why = "There is too little left in the tanks to land."; return false; }
    if (p.reading(Read::ThrusterFuel).value < 20) { why = "There is too little thruster fuel for the way down."; return false; }
    why = "Engines, tanks, thrusters and heat shield are good.";
    return true;
}

// How many things are down to the last one? The next fault there would be the end of the ship.
int Autopilot::lastOnes(const Sim& sim, std::string& what) const {
    const Panel& p = sim.panel();
    auto now = [&](Read r) { return p.reading(r).value; };
    int n = 0;
    auto one = [&](bool last, const char* name) { if (last) { if (!n) what = name; ++n; } };
    one((p.computer(0) == State::On) != (p.computer(1) == State::On), "one computer");
    one((now(Read::VoltsA) > 20) != (now(Read::VoltsB) > 20), "one power bus");
    one((now(Read::CoolantA) > 30) != (now(Read::CoolantB) > 30), "one cooling loop");
    int pods = 0;
    for (int i = 0; i < 4; ++i) pods += p.pod(i) == State::On;
    one(pods == 3, "three thruster groups, and it needs three");
    return n;
}

double Autopilot::dockAt(const Sim& sim) const {
    const double t = sim.time(), ahead = sim.seenPort().ahead;
    switch (trip_.leg) {
        case Leg::WaitBoost: return (trip_.planned ? burn_.time : trip_.since + 3500) + 13100;
        case Leg::Climb: return trip_.arrive + 10600;
        case Leg::WaitTransfer: return std::max(t, trip_.since + 1400) + 9200;
        case Leg::Transfer: return trip_.arrive + 6550;
        case Leg::WaitApproach: return std::max(t, trip_.since + 1770) + 4800;
        case Leg::Approach: return trip_.arrive + 2300;
        case Leg::Below: return t + 2200;
        case Leg::Around: return std::max(t + 1000, trip_.since + 2000);
        case Leg::Ahead: return t + 950;
        case Leg::In: return t + ahead / 0.38 + 350;
        case Leg::Short: return t + 250;
        case Leg::Last: return t + ahead / 0.1;
        case Leg::BackOut: return t + 500;
        default: return t;
    }
}

// ---- On the way ---------------------------------------------------------------------------------

void Autopilot::turnBack(Sim& sim, const Body& b, const std::string& why) {
    decide(sim, why);
    lastMiss_ = 0;
    if (trip_.leg == Leg::Clear) return;
    if (trip_.leg >= Leg::Below) { depart(sim, b); return; }
    trip_.leg = Leg::Free;
    enter(sim, Phase::Orbit);
}

void Autopilot::judgeStation(Sim& sim, const Body& b, Command& c) {
    const double t = sim.time();
    if (!travelling() || t < trip_.nextLook || !b.has(ModuleKind::Capsule)) return;
    const bool near = trip_.leg >= Leg::Below && trip_.leg <= Leg::BackOut;
    const double pause = near ? 2 : 10;
    trip_.nextLook = t + pause;
    if (atPort()) { judgeVisit(sim); return; }
    if (uneasy_ < 0) return;

    const Panel& p = sim.panel();
    const bool alarmed = firstAlarm_ != AlarmId::Count, leaving = trip_.leg >= Leg::Leave;
    if (plan == Plan::Escape) { if (alarmed) abandon(sim, b, c, "An alarm in orbit, and nobody knows why. The crew leaves in the capsule at once."); return; }
    if (plan == Plan::SplitNow) { if (alarmed && !leaving) turnBack(sim, b, "An alarm in orbit, and nobody knows why. The station is off, the ship comes down."); return; }

    // A ship that no longer obeys
    const bool dark = std::max(p.reading(Read::VoltsA).value, p.reading(Read::VoltsB).value) < 20;
    if (dark && t - uneasy_ > 150 && t > busyUntil_ && jobs_.empty()) { abandon(sim, b, c, "The ship has no power left, and without it no engine and no thruster. The crew takes the capsule."); return; }
    if (p.reading(Read::ThrusterFuel).value < 1.5) { abandon(sim, b, c, "The ship cannot turn any more. The crew takes the capsule."); return; }
    std::string why;
    if (leaving) {
        // Just let go of the port, and the ship would not make it: the port is still the closest shelter
        if (trip_.leg == Leg::Leave && t - uneasy_ > 60 && !fitForHome(sim, b, why)) {
            std::string safe;
            if (!fit(sim, Gate::KeepOut, safe)) return;
            decide(sim, why + " The ship goes back to the port.");
            trip_.undockAt = 1e18;
            go(sim, Leg::Ahead, Phase::Hold);
        }
        return;
    }
    if (plan == Plan::HoldThenSplit) return;

    // Is it safe for the people on the station?
    const bool fits = fit(sim, near ? Gate::KeepOut : trip_.leg < Leg::Approach ? Gate::Rendezvous : Gate::Approach, why);
    trip_.unfit = fits ? 0 : trip_.unfit + pause;
    const bool committed = trip_.leg == Leg::Last && sim.seenPort().ahead < 2;
    const bool moving = trip_.leg == Leg::Around || trip_.leg == Leg::In || trip_.leg == Leg::Last;
    // Two sensors that differ are no reason to run: stop, and find out which one is wrong
    const bool doubt = near && portDoubt(sim);
    const CheckState& compared = p.check(Check::Sensors);
    if (doubt && hands_ && plan != Plan::CarryOn && trip_.unfit > 8 && !compared.running && t - compared.ends > 60) sim.run(Check::Sensors, Who::Crew);
    if (!committed && trip_.unfit > (moving && !doubt ? 12 : 200)) { turnBack(sim, b, why + " The ship stays away from the station and turns back."); return; }
    if (t - uneasy_ < 60 || committed) return;

    // Does everything last until the hatch opens? If not, is the base sooner?
    std::string what;
    const double until = lastsUntil(sim, what, true), open = dockAt(sim) + kOpenUp;
    // A leak that a checklist may still stop is worth waiting for, as long as there is time to wait
    const bool wait = !jobs_.empty() && until - t > 2400;
    if (until < open + 120 && !wait) {
        const Pass home = lookHome(sim, b, t);
        std::string other;
        const bool homeLasts = lastsUntil(sim, other) > home.start + 60;
        turnBack(sim, b, "The " + what + " lasts about " + howLong(until - t) + " and the station is " + howLong(open - t) + " away. " +
                 (homeLasts ? "The base is closer, so the ship turns back." : "The ship turns back and looks for a way down."));
        return;
    }

    // Nothing is running out. Once the lists are done, talk about what is left
    const double newest = p.alarms().empty() ? uneasy_ : std::max_element(p.alarms().begin(), p.alarms().end(), [](const Alert& x, const Alert& y) { return x.since < y.since; })->since;
    if (trip_.settledAt > newest || t - newest < kThinkFor || !jobs_.empty() || nextCheck_ < 5) return;
    trip_.settledAt = t;
    std::string last;
    if (lastOnes(sim, last) > 0) {
        const Pass home = lookHome(sim, b, t);
        if (home.start + kDescent < open && fitForHome(sim, b, why)) {
            turnBack(sim, b, "The ship is down to " + last + ". The base is " + howLong(home.start + kDescent - t) + " away and the station " + howLong(open - t) + ", so the ship turns back.");
            return;
        }
        decide(sim, "The ship is down to " + last + ". The station is the closest safe place, so the flight goes on.");
    } else if (!fitForHome(sim, b, why)) decide(sim, why + " It can still reach the station, and the crew is safe there.");
    else decide(sim, firstAlarm_ == AlarmId::Count ? "Everything answers. The flight to the station goes on." : "The ship can live with what is broken. The flight to the station goes on.");
}

// ---- At the port --------------------------------------------------------------------------------

void Autopilot::judgeVisit(Sim& sim) {
    const Station& s = *sim.station();
    const Panel& p = sim.panel();
    const double t = sim.time();
    if (!hands_ || !s.hatchOpen || s.crewInside || plan == Plan::CarryOn) return;
    auto stay = [&](const std::string& why) {
        decide(sim, why);
        sim.shelter(Who::Crew);
    };
    if (p.reading(Read::ShipBayTemp).value > 180 && !p.disagree(Read::ShipBayTemp)) {
        stay("The ship's engine bay is burning. Everyone to the station, hatch shut, and let go of the ship before it hurts the station.");
        sim.press(Switch::DockingHooks, false, Who::Crew);
        return;
    }
    // Both cabins breathe through the same hole
    const bool losing = p.reading(Read::CabinAirFlow).value > 2 || p.reading(Read::CabinPressure).value < 85;
    trip_.unfit = losing ? trip_.unfit + 10 : 0;
    if (trip_.unfit > 900) { stay("The leak in the cabin will not close, and the station loses its air through it. The crew stays on the station and shuts the hatch."); return; }
    if (uneasy_ < 0 || s.unloaded < 1 || !jobs_.empty() || t - uneasy_ < kThinkFor) return;
    std::string what;
    const double home = trip_.undockAt + kGoHome;
    const double until = lastsUntil(sim, what);
    if (until < home - 60) stay("The " + what + " will not last until the base comes round in " + howLong(home - t) + ". The crew stays on the station and leaves the ship at the port.");
}

}  // namespace salvus
