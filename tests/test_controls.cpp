// Flying the rocket part by part.
#include "doctest.h"
#include "salvus/mixer.hpp"

using namespace salvus;

TEST_CASE("each engine obeys its own throttle and tilt") {
    Sim sim(*findScenario("nominal"), 1);
    sim.useMixer = false;
    sim.controls.booster[3] = {0.7, 0.05, -0.02};
    for (int i = 0; i < 100; ++i) sim.step();
    const std::vector<Engine>& engines = sim.stack()->modules[0].engines;
    for (size_t i = 0; i < engines.size(); ++i) CHECK(engines[i].throttle == doctest::Approx(i == 3 ? 0.7 : 0.0));
    CHECK(engines[3].gimbalX == doctest::Approx(0.05));
    CHECK(engines[3].gimbalZ == doctest::Approx(-0.02));
    CHECK(sim.gauges().booster[3].running);
    CHECK_FALSE(sim.gauges().booster[4].running);
}

TEST_CASE("the mixer lights the engines the simple command asks for") {
    Sim sim(*findScenario("nominal"), 1);
    sim.command[kStack].thrust = 1e9;
    for (int i = 0; i < 100; ++i) sim.step();
    for (const EngineControl& e : sim.controls.booster) CHECK(e.throttle == 1.0);
    for (const EngineControl& e : sim.controls.shipMain) CHECK(e.throttle == 0.0);
    CHECK(sim.stack()->status == BodyStatus::Flying);
}
