// Forces, damage, crew limits and gauges.
#include "doctest.h"
#include "salvus/sim.hpp"

using namespace salvus;

TEST_CASE("gauges follow the rocket") {
    Sim sim(*findScenario("nominal"), 1);
    CHECK(sim.gauges().boosterTanks[0].level == doctest::Approx(1.0).epsilon(0.002));
    sim.command[kStack].thrust = 1e9;
    for (int i = 0; i < 500; ++i) { sim.command[kStack].nose = normalize(sim.stack()->pos); sim.step(); }
    const Module& booster = sim.stack()->modules[0];
    CHECK(sim.gauges().boosterTanks[0].level < 1.0);
    CHECK(sim.gauges().boosterTanks[0].level == doctest::Approx(booster.prop / booster.propCapacity).epsilon(0.002));
    CHECK(sim.gauges().booster[0].chamberPressure == doctest::Approx(1.0));
}
