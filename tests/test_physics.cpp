// Forces, damage, crew limits and gauges, checked against real flights and published limits.
#include "doctest.h"
#include "salvus/autopilot.hpp"

using namespace salvus;

namespace {
double airspeed(const Body& b) { return length(b.vel - planet::airVelocity(b.pos)); }

// The tests may reach in and break things; the pilot may not.
Body& reach(const Sim& sim) { return const_cast<Body&>(*sim.stack()); }

void flyUntil(Sim& sim, Autopilot& pilot, double time) {
    while (sim.time() < time) { pilot.update(sim); sim.step(); }
}

int count(const Sim& sim, const std::string& words) {
    int n = 0;
    for (const Event& e : sim.events()) n += e.text.find(words) != std::string::npos;
    return n;
}

// The first mission's strike: a 20 kg rock low on the booster at 500 m/s.
Scenario strike() {
    Hazard h{HazardType::Meteoroid, 62, 0.75, ModuleKind::Booster, 0.12, 0.8};
    h.mass = 20; h.speed = 500; h.hole = 0.25; h.enginesLost = 3; h.startsFire = true;
    Scenario s;
    s.hazards = {h};
    return s;
}

// Into the wind at full power with nobody deciding anything. Returns seconds from hit to explosion, or -1.
double carryOn(Sim& sim, bool purge) {
    Autopilot pilot;
    flyUntil(sim, pilot, 64.9);  // the rock lands at 65
    while (sim.stack() && sim.time() < 180) {
        const Body& b = *sim.stack();
        sim.command[kStack].nose = normalize(b.vel - planet::airVelocity(b.pos));
        sim.command[kStack].thrust = 1e9;
        sim.controls.boosterPurge = purge && b.modules[0].fire > 0;
        sim.step();
        if (purge && count(sim, "fire is out")) return -1;
    }
    return sim.stack() ? -1 : sim.time() - 65.0;
}
}  // namespace

TEST_CASE("gauges follow the rocket") {
    Sim sim(*findScenario("nominal"), 1);
    CHECK(sim.gauges().boosterTanks[0].level == doctest::Approx(1.0).epsilon(0.002));
    sim.command[kStack].thrust = 1e9;
    for (int i = 0; i < 500; ++i) { sim.command[kStack].nose = normalize(sim.stack()->pos); sim.step(); }
    const Module& booster = sim.stack()->modules[0];
    CHECK(sim.gauges().boosterTanks[0].level < 1.0);
    CHECK(sim.gauges().boosterTanks[0].level == doctest::Approx(booster.prop / booster.propCapacity).epsilon(0.002));
    CHECK(sim.gauges().boosterTanks[1].pressure == doctest::Approx(Tank::kPressure).epsilon(0.01));
    CHECK(sim.gauges().booster[0].chamberPressure == doctest::Approx(1.0));
    CHECK_FALSE(sim.gauges().booster[0].failed);
}

TEST_CASE("engines burn oxygen and methane 3.6 to 1 and need both") {
    Module m = makeBooster();
    const double full = m.prop;
    CHECK(m.tanks[0].capacity / m.tanks[1].capacity == doctest::Approx(3.6).epsilon(0.001));
    m.burn(100000);
    CHECK(m.prop == doctest::Approx(full - 100000));
    CHECK((m.tanks[0].capacity - m.tanks[0].mass) / (m.tanks[1].capacity - m.tanks[1].mass) == doctest::Approx(3.6).epsilon(0.001));
    m.tanks[0].mass = 0;
    CHECK(m.prop > 50000);
    CHECK_FALSE(m.fed());
    CHECK(m.usable() == 0);
}

TEST_CASE("peak air pressure matches real launches") {  // Challenger 34 kPa, Ares I-X 42 kPa
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    double peak = 0;
    while (sim.time() < 120) { pilot.update(sim); sim.step(); peak = std::max(peak, sim.stack()->dynamicPressure); }
    CHECK(peak > 28000);
    CHECK(peak < 42000);
}

TEST_CASE("the booster shuts down where real ones do") {  // Falcon 9: about 80 km up, 157 s in
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    double liftoff = 0;
    while (sim.time() < 250) {
        pilot.update(sim);
        sim.step();
        const Body& b = *sim.stack();
        if (liftoff == 0 && b.status == BodyStatus::Flying) liftoff = sim.time();
        if (liftoff > 0 && sim.time() > liftoff + 10 && !sim.gauges().booster[0].running) break;
    }
    const double height = planet::altitude(sim.stack()->pos), flown = sim.time() - liftoff;
    CHECK(height > 65000);
    CHECK(height < 90000);
    CHECK(flown > 150);
    CHECK(flown < 180);
}

TEST_CASE("coming home from orbit is as gentle as a winged ship") {  // Space Shuttle: up to about 3 g, a falling capsule: 8 or more
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    double up = 0, down = 0, heat = 0;
    while (!sim.outcome().finished && sim.time() < 13000) {
        pilot.update(sim);
        sim.step();
        if (!sim.stack()) break;
        const double g = sim.stack()->gLoad;
        if (pilot.phase() == Phase::Ascent || pilot.phase() == Phase::ShipBurn) up = std::max(up, g);
        if (pilot.phase() == Phase::Entry) { down = std::max(down, g); heat = std::max(heat, sim.stack()->heatFlux); }
    }
    CHECK(up > 3);
    CHECK(up < 4.5);      // Falcon 9: about 4
    CHECK(down > 1.2);
    CHECK(down < 3.2);
    CHECK(heat > 1e5);    // W/m^2, a few tens of W/cm^2
    CHECK(heat < 1e6);
    CHECK(sim.outcome().ship == ShipFate::Recovered);
}

TEST_CASE("one engine lost at 79 seconds still reaches orbit") {  // Falcon 9, October 2012
    Scenario s;
    s.hazards = {{HazardType::EngineFailure, 79, 0.11, ModuleKind::Booster, 0, 0}};
    Sim sim(s, 1);
    Autopilot pilot;
    while (pilot.phase() != Phase::Orbit && sim.time() < 900) { pilot.update(sim); sim.step(); }
    CHECK(pilot.phase() == Phase::Orbit);
    CHECK(orbitOf(sim.stack()->pos, sim.stack()->vel).perigee > 150000);
}

TEST_CASE("the capsule's escape is close to a real one") {  // Crew Dragon, January 2020: 536 to 675 m/s in 7 s, 3.3 g
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    while (airspeed(*sim.stack()) < 536) { pilot.update(sim); sim.step(); }
    const Vec3 nose = sim.stack()->rot.rotate({0, 1, 0});
    sim.command[kStack] = {};
    sim.command[kStack].nose = nose;
    sim.command[kStack].separateCapsule = true;
    sim.command[kCapsule].useAbort = true;
    sim.command[kCapsule].thrust = 1e9;
    sim.command[kCapsule].nose = nose;
    double top = 0, push = 0;
    for (int i = 0; i < 360; ++i) { sim.step(); REQUIRE(sim.capsule()); top = std::max(top, airspeed(*sim.capsule())); push = std::max(push, sim.capsule()->gLoad); }
    CHECK(top == doctest::Approx(675).epsilon(0.05));
    CHECK(push == doctest::Approx(3.3).epsilon(0.2));
    CHECK(count(sim, "collided") == 0);
    CHECK(sim.outcome().crewHealth == 1.0);
    REQUIRE(sim.stack());
    CHECK(length(sim.capsule()->pos - sim.stack()->pos) > 300);
}

TEST_CASE("leaks follow the size of the hole") {
    // The plan's figures: 3 bar, 15 m of oxygen above, 1.8 g. About 175 kg/s through 10 cm, 1,090 through 25 cm.
    auto leak = [](double across) {
        Sim sim(*findScenario("nominal"), 1);
        Autopilot pilot;
        flyUntil(sim, pilot, 60);
        Tank& t = reach(sim).modules[0].tanks[0];
        t.hole = kPi / 4 * across * across;
        t.holePoint = {3, t.base, 0};
        t.holeDir = {1, 0, 0};
        const double before = sim.stack()->modules[0].prop;
        pilot.update(sim);
        sim.step();
        CHECK(sim.stack()->modules[0].prop < before);
        return t.leak;
    };
    const double small = leak(0.10), large = leak(0.25);
    CHECK(large == doctest::Approx(1090).epsilon(0.15));
    CHECK(large / small == doctest::Approx(6.25).epsilon(0.01));
}

TEST_CASE("a hole above the liquid lets the pressure out instead") {
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    flyUntil(sim, pilot, 60);
    Tank& t = reach(sim).modules[0].tanks[0];
    t.hole = 0.1;
    t.holePoint = {3, t.base + t.height, 0};
    t.holeDir = {1, 0, 0};
    flyUntil(sim, pilot, 75);
    CHECK(t.leak == 0);
    CHECK(t.pressure < 0.8 * Tank::kPressure);
}

TEST_CASE("the stack breaks when it flies too far sideways") {
    // 300 kPa degrees with healthy tanks, 100 with flat ones.
    auto survives = [](double degrees, double pressure) {
        Sim sim(*findScenario("nominal"), 1);
        Autopilot pilot;
        flyUntil(sim, pilot, 62);
        for (int i = 0; i < 50 && sim.stack(); ++i) {
            Body& b = reach(sim);
            const Vec3 wind = normalize(b.vel - planet::airVelocity(b.pos));
            b.rot = lookAlong(axisAngle(anyPerpendicular(wind), degrees * kDeg).rotate(wind), {0, 0, 1});
            b.spin = {};
            for (Tank& t : b.modules[0].tanks) t.pressure = pressure;
            sim.step();
        }
        return sim.stack() != nullptr;
    };
    CHECK(survives(8, Tank::kPressure));
    CHECK_FALSE(survives(12, Tank::kPressure));
    CHECK(survives(2.5, 0));
    CHECK_FALSE(survives(6, 0));
}

TEST_CASE("fire takes engines one at a time, then the booster") {
    double soonest = 1e9, latest = 0;
    for (uint64_t seed = 1; seed <= 60; ++seed) {
        CAPTURE(seed);
        Sim sim(strike(), seed);
        const double boom = carryOn(sim, false);
        REQUIRE(boom > 0);
        soonest = std::min(soonest, boom);
        latest = std::max(latest, boom);
        CHECK(count(sim, "3 engines lost") == 1);
        double last = 0;
        for (const Event& e : sim.events()) {
            if (e.text.find("took out an engine") == std::string::npos) continue;
            if (last > 0) CHECK(e.time - last > 7.9);
            last = e.time;
        }
        CHECK(last > 0);
    }
    CHECK(soonest > 25);
    CHECK(latest < 80);
    CHECK(latest - soonest > 25);  // nobody can count on the same time twice
}

TEST_CASE("the fire bottle works a bit more often than not") {
    int out = 0;
    for (uint64_t seed = 1; seed <= 200; ++seed) { Sim sim(strike(), seed); out += carryOn(sim, true) < 0; }
    CHECK(out > 100);
    CHECK(out < 140);
}

TEST_CASE("stages that split in thick air can run into each other") {
    // Ship engines off: drag pushes it back onto the heavy booster in its wake.
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    flyUntil(sim, pilot, 65);
    sim.command[kStack] = {};
    sim.command[kStack].separateStage = true;
    for (int i = 0; i < 500 && sim.stack(); ++i) {
        sim.command[kStack].nose = normalize(sim.stack()->vel - planet::airVelocity(sim.stack()->pos));
        sim.step();
    }
    CHECK(count(sim, "collided") > 0);

    // High up there is nothing to push them back together.
    Sim calm(*findScenario("nominal"), 1);
    Autopilot second;
    flyUntil(calm, second, 230);
    CHECK(count(calm, "Stage separation") == 1);
    CHECK(count(calm, "collided") == 0);
}

TEST_CASE("the crew's limits are NASA's") {  // NASA-STD-3001 volume 2, escape limits
    auto seconds = [](const Vec3& g, double rpm = 0) {
        double worst = 0;
        for (double rate : crewStrain(g, rpm * kPi / 30)) worst = std::max(worst, rate);
        return worst > 0 ? 1 / worst : 1e9;
    };
    CHECK(seconds({0, 38, 0}) == doctest::Approx(0.5));
    CHECK(seconds({0, 8.8, 0}) == doctest::Approx(120));
    CHECK(seconds({0, 7.5, 0}) == doctest::Approx(300));
    CHECK(seconds({0, -29, 0}) == doctest::Approx(0.5));
    CHECK(seconds({0, 0, -6}) == doctest::Approx(120));   // head to feet
    CHECK(seconds({0, 0, 2.3}) == doctest::Approx(120));  // feet to head
    CHECK(seconds({5, 0, 0}) == doctest::Approx(0.5));
    CHECK(seconds({}, 129) == doctest::Approx(0.5));
    CHECK(seconds({0, 4, 0}) == 1e9);                     // an ordinary launch
}
