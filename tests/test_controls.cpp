// Flying the rocket part by part.
#include <cmath>
#include "doctest.h"
#include "salvus/autopilot.hpp"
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

namespace {
const Module& part(const Sim& sim, ModuleKind k) { return sim.stack()->modules[size_t(sim.stack()->find(k))]; }

// In orbit with nothing running
Sim adrift() {
    Sim sim(*findScenario("tumble"), 1);
    sim.useMixer = false;
    return sim;
}
void run(Sim& sim, double seconds) { for (int i = 0; i < std::lround(seconds / Sim::kStep); ++i) sim.step(); }
}  // namespace

TEST_CASE("engines take as long as real ones to start, change and tilt") {
    Sim sim(*findScenario("nominal"), 1);
    sim.useMixer = false;
    const Engine& e = sim.stack()->modules[0].engines[0];
    sim.controls.booster[0] = {1.0, 8 * kDeg, 0};
    run(sim, 0.2);
    CHECK(e.gimbalX == doctest::Approx(3 * kDeg));    // 15 degrees a second
    run(sim, 0.8);
    CHECK(e.throttle == doctest::Approx(0.5));
    run(sim, 1.0);
    CHECK(e.throttle == doctest::Approx(1.0));        // full after 2 s
    sim.controls.booster[0].throttle = 0.7;
    run(sim, 0.5);
    CHECK(e.throttle == doctest::Approx(0.85).epsilon(0.005));       // then 30% a second
}

TEST_CASE("each flap turns on its own, 30 degrees a second") {
    for (size_t k = 0; k < 4; ++k) {
        Sim sim = adrift();
        const std::vector<Flap>& flaps = part(sim, ModuleKind::Ship).flaps;
        sim.controls.flaps = {-1, -1, -1, -1};
        run(sim, 4);
        sim.controls.flaps[k] = 1;
        run(sim, 1);
        for (size_t i = 0; i < 4; ++i) CHECK(flaps[i].fold() / kDeg == doctest::Approx(i == k ? 50 : 80));
        CHECK(length(sim.stack()->spin) < 1e-4);      // no air, no push
    }
}

TEST_CASE("each steering jet shoves its own way and burns fuel for it") {
    for (size_t k = 0; k < 12; ++k) {
        Sim sim = adrift();
        const Module before = part(sim, ModuleKind::Ship);
        const Jet jet = before.jets[k];
        const double base = sim.stack()->baseOf(sim.stack()->find(ModuleKind::Ship)) - sim.stack()->cg;
        const Vec3 torque = cross(jet.pos + Vec3{0, base, 0}, jet.push * jet.thrust), was = sim.stack()->spin;
        sim.controls.shipJets[k] = true;
        run(sim, 1);
        const Body& b = *sim.stack();
        const Vec3 gained = b.spin - was;
        CHECK(gained.x == doctest::Approx(torque.x / b.inertiaSide).epsilon(0.02));
        CHECK(gained.y == doctest::Approx(torque.y / b.inertiaRoll).epsilon(0.02));
        CHECK(gained.z == doctest::Approx(torque.z / b.inertiaSide).epsilon(0.02));
        const double isp = jet.thrust / ((before.rcsProp - part(sim, ModuleKind::Ship).rcsProp) * planet::kG0);
        CHECK(isp == doctest::Approx(300));
        for (size_t i = 0; i < 12; ++i) CHECK(sim.gauges().shipJets[i] == (i == k));
    }
}

TEST_CASE("shutting its pod stops a stuck jet") {
    Sim sim = adrift();
    Hazard h;
    h.type = HazardType::StuckThruster;
    h.target = ModuleKind::Ship;
    sim.inject(h);
    run(sim, 0.1);
    const Module& ship = part(sim, ModuleKind::Ship);
    size_t stuck = 12;
    for (size_t i = 0; i < 12; ++i) if (sim.gauges().shipJets[i]) stuck = i;
    REQUIRE(stuck < 12);                               // nobody asked it to
    sim.controls.shipPodClosed[stuck / 3] = true;
    run(sim, 0.1);
    const double fuel = ship.rcsProp;
    run(sim, 1);
    CHECK_FALSE(sim.gauges().shipJets[stuck]);
    CHECK(ship.rcsProp == fuel);
}

TEST_CASE("escape engines and parachutes answer one by one") {
    Sim sim = adrift();
    sim.controls.separateCapsule = true;
    run(sim, 0.1);
    REQUIRE(sim.capsule() != nullptr);
    sim.controls.escape[5] = 1;
    run(sim, 0.16);
    for (size_t i = 0; i < 8; ++i) CHECK(sim.gauges().escape[i].running == (i == 5));
    CHECK(sim.capsule()->modules[0].engines[5].throttle == doctest::Approx(1));   // full push in 0.15 s
    sim.controls.escape[5] = 0;
    sim.controls.chutes[3] = true;
    run(sim, 0.1);
    for (size_t i = 0; i < 5; ++i) CHECK(sim.capsule()->modules[0].chutes[i].deployed == (i == 3));
}

TEST_CASE("the capsule escapes as hard as a real one") {
    // A real capsule abort at 536 m/s went to 675 m/s in about 7 s, peaking at 3.3 g.
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    const auto speed = [](const Body& b) { return length(b.vel - planet::airVelocity(b.pos)); };
    while (speed(*sim.stack()) < 536) { pilot.update(sim); sim.step(); }
    sim.command[kStack].separateCapsule = true;
    sim.command[kStack].thrust = 0;
    sim.step();
    REQUIRE(sim.capsule() != nullptr);
    const double start = sim.time();
    double top = 0, g = 0;
    while (sim.time() < start + 10) {
        Command& c = sim.command[kCapsule];
        c.nose = normalize(sim.capsule()->vel - planet::airVelocity(sim.capsule()->pos));
        c.thrust = sim.time() < start + 4 ? 1e9 : 0;   // as long as the pilot burns
        c.useAbort = true;
        sim.step();
        top = std::max(top, speed(*sim.capsule()));
        g = std::max(g, sim.capsule()->gLoad);
    }
    MESSAGE("top speed ", top, " m/s, peak ", g, " g");
    CHECK(std::abs(top - 675) < 0.2 * 675);
    CHECK(g < 9);   // harder than the real one, still survivable
}

TEST_CASE("orbit is still in reach after losing one engine at 79 s") {
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    bool lost = false;
    while (sim.time() < 900 && pilot.phase() != Phase::Orbit) {
        if (!lost && sim.time() >= 79) {
            Hazard h;
            h.type = HazardType::EngineFailure;
            h.target = ModuleKind::Booster;
            h.severity = 0.01;
            sim.inject(h);
            lost = true;
        }
        pilot.update(sim);
        sim.step();
        if (std::abs(sim.time() - 81) < 0.011) {
            int dead = 0;
            for (const EngineGauge& e : sim.gauges().booster) dead += e.failed;
            CHECK(dead == 1);
        }
    }
    CHECK(pilot.phase() == Phase::Orbit);
    CHECK(sim.time() < 700);
}
