#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <cmath>
#include "doctest.h"
#include "salvus/autopilot.hpp"

using namespace salvus;

namespace {
Outcome fly(const Scenario& s, uint64_t seed, double* flown = nullptr) {
    Sim sim(s, seed);
    Autopilot pilot;
    while (!sim.outcome().finished && sim.time() < (s.station ? 200000 : 13000)) { pilot.update(sim); sim.step(); }
    if (flown) *flown = sim.time();
    return sim.outcome();
}
bool finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
}  // namespace

TEST_CASE("air matches the 1976 standard atmosphere") {
    CHECK(planet::atmosphere(0).density == doctest::Approx(1.225).epsilon(0.002));
    CHECK(planet::atmosphere(11000).density == doctest::Approx(0.3648).epsilon(0.01));
    CHECK(planet::atmosphere(30000).density == doctest::Approx(0.01841).epsilon(0.02));
    CHECK(planet::atmosphere(0).soundSpeed == doctest::Approx(340.3).epsilon(0.002));
    double last = 10;
    for (double h = 0; h < 600000; h += 500) { const double d = planet::atmosphere(h).density; CHECK(d < last); last = d; }
}

TEST_CASE("ground frame round trip and coastline") {
    const Vec3 g{1234, 567, -8901};
    const Vec3 back = planet::toGround(planet::toInertial(g, 4321), 4321);
    CHECK(length(back - g) < 1e-5);
    CHECK_FALSE(planet::isWater(planet::kLandingSite));
    CHECK_FALSE(planet::isWater({0, 0, 0}));
    CHECK(planet::isWater({5000, 0, 0}));
}

TEST_CASE("an unpowered orbit keeps its energy and momentum") {
    Sim sim(*findScenario("tumble"), 3);
    sim.useMixer = false;  // even the steering jets push a little
    const Body* b = sim.stack();
    const auto energy = [&] { return dot(b->vel, b->vel) / 2 + planet::potential(b->pos); };
    const auto momentum = [&] { return dot(cross(b->pos, b->vel), normalize(planet::spinVector())); };     // the bulge only turns the rest of it
    const double e0 = energy(), h0 = momentum();
    for (int i = 0; i < 1000; ++i) sim.step();  // 20 s, before anything goes wrong
    b = sim.stack();
    CHECK(energy() == doctest::Approx(e0).epsilon(1e-9));
    CHECK(momentum() == doctest::Approx(h0).epsilon(1e-9));
}

TEST_CASE("separation conserves momentum") {
    Sim sim(*findScenario("nominal"), 1);
    sim.command[kStack].thrust = 1e9;
    for (int i = 0; i < 500; ++i) { sim.command[kStack].nose = normalize(sim.stack()->pos); sim.step(); }
    REQUIRE(sim.stack()->status == BodyStatus::Flying);
    sim.command[kStack] = {};
    // Let the engines die so that only the split changes anything.
    for (int i = 0; i < 60; ++i) sim.step();
    const auto total = [&] { Vec3 p; for (const Body& b : sim.bodies()) p += b.vel * b.mass; return p; };
    Sim still = sim;
    sim.command[kStack].separateCapsule = true;
    sim.step(); still.step();
    REQUIRE(sim.capsule() != nullptr);
    Vec3 whole;
    for (const Body& b : still.bodies()) whole += b.vel * b.mass;
    CHECK(length(total() - whole) / length(whole) < 1e-4);
}

TEST_CASE("the same seed gives the same flight") {
    double a = 0, b = 0;
    const Outcome x = fly(*findScenario("engine-out"), 7, &a), y = fly(*findScenario("engine-out"), 7, &b);
    CHECK(a == b);
    CHECK(x.score() == y.score());
}

TEST_CASE("the nominal mission reaches orbit and lands on the pad") {
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    bool orbit = false;
    while (!sim.outcome().finished && sim.time() < 13000) {
        pilot.update(sim);
        sim.step();
        orbit = orbit || pilot.phase() == Phase::Orbit;
    }
    CHECK(orbit);
    CHECK(sim.outcome().ship == ShipFate::Recovered);
    CHECK(sim.outcome().crew == CrewFate::Safe);
    REQUIRE(sim.stack() != nullptr);
    CHECK(length(sim.stack()->groundPos - planet::kLandingSite) < 60);
}

TEST_CASE("every mission finishes") {
    for (const Scenario& s : scenarios()) {
        CAPTURE(s.id);
        const Outcome o = fly(s, 1);
        CHECK(o.finished);
        CHECK(o.crew != CrewFate::Lost);
    }
}

TEST_CASE("random disasters never break the simulation") {
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        CAPTURE(seed);
        Sim sim(randomScenario(seed), seed);
        Autopilot pilot;
        while (!sim.outcome().finished && sim.time() < 13000) {
            pilot.update(sim);
            sim.step();
            for (const Body& b : sim.bodies()) if (!finite(b.pos) || !finite(b.vel) || !finite(b.spin)) { FAIL("not a number"); }
        }
        CHECK(sim.outcome().finished);
        float seen[Sim::kObservationSize];
        sim.observe(seen);
        for (float v : seen) CHECK(std::isfinite(v));
    }
}

TEST_CASE("doing nothing on a launch goes badly") {
    // Guards against the outcome logic handing out free wins.
    Sim sim(*findScenario("nominal"), 1);
    sim.command[kStack].thrust = 1.2e7;
    for (int i = 0; i < 100000 && !sim.outcome().finished; ++i) {
        if (sim.time() > 20) sim.command[kStack].thrust = 0;
        sim.command[kStack].nose = normalize(sim.crewBody() ? sim.crewBody()->pos : Vec3{0, 1, 0});
        sim.step();
    }
    CHECK(sim.outcome().finished);
    CHECK(sim.outcome().crew == CrewFate::Lost);
    CHECK(sim.outcome().ship == ShipFate::Lost);
}
