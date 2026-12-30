// The things nobody on board can switch off: wind, the planet's bulge, thin air, warmth, errors in where the ship thinks it is.
#include <algorithm>
#include "doctest.h"
#include "salvus/autopilot.hpp"

using namespace salvus;

namespace {
Body& reach(const Sim& sim) { return const_cast<Body&>(*sim.stack()); }

// A calm flight up to `time`
void fly(Sim& sim, Autopilot& pilot, double time) {
    while (sim.time() < time && !sim.outcome().finished) { pilot.update(sim); sim.step(); }
}
}  // namespace

TEST_CASE("every launch day has its own wind, and the forecast is close but not perfect") {
    double strongest = 0, worst = 0, sum = 0;
    int waited = 0;
    for (uint64_t seed = 1; seed <= 300; ++seed) {
        const Weather w = Weather::draw(seed, 1), again = Weather::draw(seed, 1);
        CHECK(length(w.wind(9000, 50) - again.wind(9000, 50)) == 0);
        CHECK(w.surface(0) <= Weather::kMostSurface);
        CHECK(w.jet() <= Weather::kMostJet);
        waited += w.putOff() > 0;
        strongest = std::max(strongest, w.jet());
        for (double h : {1000.0, 5000.0, 12000.0}) { const double off = length(w.wind(h, 100) - w.forecast(h, 100)); worst = std::max(worst, off); sum += off / 900; }
        for (double h : {0.0, 10000.0, 40000.0, 80000.0}) CHECK(std::abs(w.density(h) - 1) < 0.5);
        CHECK(std::abs(w.density(5000) - 1) < 0.08);
    }
    CHECK(strongest > 25);
    CHECK(sum > 0.5);
    CHECK(sum < 6);
    CHECK(worst < 25);
    CHECK(waited < 100);
    CHECK(length(Weather{}.wind(9000, 50)) == 0);
}

TEST_CASE("the bulge turns an orbit the way the real one does") {      // the ISS: about 5 degrees a day to the west
    const Vec3 axis = normalize(planet::spinVector()), away = anyPerpendicular(axis), side = cross(axis, away);
    const double tilt = 51.6 * kDeg, r = planet::kRadius + 420000;
    Vec3 pos, vel;
    planet::roundOrbit(away, side * std::cos(tilt) + axis * std::sin(tilt), r, pos, vel);
    auto node = [&] { const Vec3 n = cross(axis, cross(pos, vel)); return std::atan2(dot(n, side), dot(n, away)); };
    const double before = node();
    double low = 1e9, high = 0;
    for (int i = 0; i < 8640; ++i) {
        for (int k = 0; k < 2; ++k) {                          // 5 s steps, leapfrog
            vel += planet::gravity(pos) * 2.5; pos += vel * 5; vel += planet::gravity(pos) * 2.5;
        }
        low = std::min(low, length(pos)); high = std::max(high, length(pos));
    }
    CHECK((node() - before) / kDeg == doctest::Approx(-5.0).epsilon(0.03));
    CHECK(high - low < 14000);
}

TEST_CASE("a thin shield in front stops far bigger grains than a bare wall") {
    const Design d = salvusDesign();
    const double ship = d.ship.wall.stops(2800, 10000, 0) * 1000, capsule = d.capsule.wall.stops(2800, 10000, 0) * 1000;
    CHECK(ship == doctest::Approx(2.2).epsilon(0.15));
    CHECK(capsule == doctest::Approx(5.4).epsilon(0.15));
    CHECK(d.ship.wall.stops(2800, 10000, 60 * kDeg) * 1000 > ship);
    // A plate twice as thick stops more
    Wall thick = d.ship.wall;
    thick.thickness *= 2;
    CHECK(thick.stops(2800, 10000, 0) * 1000 > 1.6 * ship);
}

TEST_CASE("guesses stay in their range, and every flight can have its own set") {
    for (int i = 0; i < int(Guess::Count); ++i) {
        const GuessInfo& g = info(Guess(i));
        CAPTURE(g.id);
        CHECK(g.low <= g.value); CHECK(g.value <= g.high); CHECK(g.low < g.high);
        double low = 1e9, high = -1e9;
        for (uint64_t seed = 1; seed <= 200; ++seed) { const double v = Guesses::draw(seed)[Guess(i)]; low = std::min(low, v); high = std::max(high, v); }
        CHECK(low >= g.low - 1e-9); CHECK(high <= g.high + 1e-9);
        CHECK(high - low > 0.5 * (g.high - g.low));
    }
    Scenario s = *findScenario("station");
    s.vary = true;
    const Sim a(s, 5), b(s, 6), usual(*findScenario("station"), 5);
    CHECK(a.guesses()[Guess::DryWeight] != b.guesses()[Guess::DryWeight]);
    CHECK(a.stack()->modules[0].dryMass != usual.stack()->modules[0].dryMass);
}

TEST_CASE("in orbit the ship knows where it is to a few metres, and in the fire of re-entry it loses its way") {
    Sim sim(*findScenario("orbit-strike"), 3);
    sim.spare();
    Autopilot pilot;
    double worstOrbit = 0, worstSilent = 0, silentFor = 0;
    while (!sim.outcome().finished && sim.stack()) {
        pilot.update(sim); sim.step();
        const Body *real = sim.stack(), *seen = sim.seen(kStack);
        if (!real || !seen) break;
        const double off = length(real->pos - seen->pos);
        if (sim.silent()) { silentFor += Sim::kStep; worstSilent = std::max(worstSilent, off); }
        else if (planet::altitude(real->pos) > 200000) worstOrbit = std::max(worstOrbit, off);
    }
    CHECK(sim.outcome().ship == ShipFate::Recovered);
    CHECK(worstOrbit > 5); CHECK(worstOrbit < 60);
    CHECK(silentFor > 120); CHECK(silentFor < 900);
    CHECK(worstSilent > 60); CHECK(worstSilent < 3000);
}

TEST_CASE("four people use oxygen and make carbon dioxide like real ones") {      // NASA: 0.84 and 1.04 kg a day each
    Sim sim(*findScenario("station"), 4);
    sim.spare();
    Autopilot pilot;
    fly(sim, pilot, 600);
    const double air = sim.hidden().airShip + sim.hidden().airCapsule, from = sim.time();
    CHECK(sim.hidden().carbonDioxide == doctest::Approx(300).epsilon(0.02));
    // No fans, no filter
    for (Switch s : {Switch::FuelCellA, Switch::FuelCellB, Switch::CapsuleBattery}) sim.press(s, false, Who::You);
    while (sim.time() < from + 3600) sim.step();
    CHECK(air - sim.hidden().airShip - sim.hidden().airCapsule == doctest::Approx(4 * 0.84 / 24).epsilon(0.05));
    CHECK(sim.hidden().carbonDioxide - 300 == doctest::Approx(4 * 1.04 / 24 * 8.314 * 295 / 0.044 / 18).epsilon(0.05));
    sim.press(Switch::FuelCellA, true, Who::You);
    const double high = sim.hidden().carbonDioxide;
    while (sim.time() < from + 5400) sim.step();
    CHECK(sim.hidden().carbonDioxide < high);
}

TEST_CASE("without air nobody can help themselves after about ten seconds") {      // FAA AC 61-107B
    Sim sim(*findScenario("station"), 4);
    sim.spare();
    Autopilot pilot;
    fly(sim, pilot, 600);
    auto lose = [&](double pressure) {
        const double from = sim.time();
        while (sim.awake() && sim.time() < from + 1200) { reach(sim).modules.back().cabinPressure = pressure; sim.step(); }
        return sim.time() - from;
    };
    CHECK(lose(0.02) == doctest::Approx(10).epsilon(0.1));
    sim.press(Switch::PowerSaver, true, Who::You);
    CHECK_FALSE(sim.panel().isOn(Switch::PowerSaver));         // no hand moves any more
    // The air comes back in time
    reach(sim).modules.back().cabinPressure = 1;
    for (int i = 0; i < 40 * 50; ++i) sim.step();
    CHECK(sim.awake());
    CHECK(sim.outcome().crewHealth > 0.9);
    CHECK(lose(0.37) == doctest::Approx(120).epsilon(0.1));    // 25,000 ft
    // And if it does not
    const double from = sim.time();
    while (sim.outcome().crewHealth > 0 && sim.time() < from + 600) { reach(sim).modules.back().cabinPressure = 0.02; sim.step(); }
    CHECK(sim.time() - from < 120);
}

TEST_CASE("floating fuel has to settle before a main engine lights") {
    Sim sim(*findScenario("station"), 4);
    sim.spare();
    Autopilot pilot;
    fly(sim, pilot, 900);
    const Module& ship = sim.stack()->modules[0];
    REQUIRE(ship.kind == ModuleKind::Ship);
    CHECK(ship.settled < 0.1);
    CHECK(ship.tanks[0].boiled > 1);
    CHECK(ship.tanks[0].boiled < 40);
    sim.command[kStack].useMain = true;
    sim.command[kStack].thrust = 170000;
    for (int i = 0; i < 250; ++i) sim.step();
    CHECK(ship.engines[0].throttle == 0);
    for (int i = 0; i < 40 * 50; ++i) { sim.command[kStack].shove = sim.stack()->rot.rotate({0, 0.05, 0}); sim.step(); }
    CHECK(ship.settled > 0.5);
    CHECK(ship.engines[0].throttle + ship.engines[1].throttle + ship.engines[2].throttle > 0.3);
}

TEST_CASE("the crew lands a rocket that is not quite the one on paper") {
    auto land = [](const Scenario& s, uint64_t seed) {
        Sim sim(s, seed);
        sim.spare();
        Autopilot crew;
        while (!sim.outcome().finished && sim.time() < 20000) { crew.update(sim); sim.step(); }
        CHECK(sim.outcome().crew == CrewFate::Safe);
        CHECK((sim.outcome().ship == ShipFate::Recovered || sim.outcome().ship == ShipFate::Damaged));
    };
    // Bells as slow as those of the 1960s, and engines that take twice as long to light
    Scenario slow = *findScenario("orbit-strike");
    slow.guesses[Guess::GimbalRate] = 5;
    slow.guesses[Guess::EngineStart] = 4;
    land(slow, 1);
    // Everything a little different from what was planned
    Scenario other = *findScenario("orbit-strike");
    other.vary = true;
    for (uint64_t seed = 1; seed <= 3; ++seed) { CAPTURE(seed); land(other, seed); }
}
