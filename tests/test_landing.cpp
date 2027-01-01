// The booster that comes home: what the AI trains on.
#include <cstring>
#include "doctest.h"
#include "salvus/landing.hpp"

using namespace salvus;

TEST_CASE("The same seed gives the same landing, another seed another one") {
    auto fly = [](uint64_t seed) {
        LandingFlight f(seed);
        LandingPilot p;
        while (!f.over()) f.fly(p.decide(f));
        return std::pair{f.score().total, f.sim().time()};
    };
    CHECK(fly(5) == fly(5));
    CHECK(fly(5).second != fly(6).second);
}

TEST_CASE("The fixed rules bring most healthy boosters home, and fewer damaged ones") {
    int landed[2] = {}, flown[2] = {};
    for (uint64_t seed = 900; seed < 1020; ++seed) {
        LandingFlight f(seed, 0.5);
        LandingPilot p;
        while (!f.over()) f.fly(p.decide(f));
        const bool hurt = !f.sim().scenario().hazards.empty();
        ++flown[hurt];
        landed[hurt] += f.score().landed;
    }
    CHECK(landed[0] > 0.8 * flown[0]);
    CHECK(landed[1] > 0.5 * flown[1]);
    CHECK(landed[1] * flown[0] < landed[0] * flown[1]);
}

TEST_CASE("Nothing in what the pilot reads gives a hidden fault away") {
    // Engines that quit while they are off, a fire-weakened hull and bent legs show on no gauge until they matter
    Scenario healthy = landingScenario(77, 0);
    Scenario hurt = healthy;
    Hazard legs, engines;
    legs.type = HazardType::LandingGearFault; legs.target = ModuleKind::Booster; legs.time = 0.05; legs.severity = 1;
    engines.type = HazardType::EngineFailure; engines.target = ModuleKind::Booster; engines.time = 0.05; engines.severity = 4 / 9.0;
    hurt.hazards = {legs, engines};
    Sim a(healthy, 77), b(hurt, 77);
    for (int i = 0; i < 100; ++i) { a.step(); b.step(); }
    int dead = 0;
    for (const Engine& e : b.stack()->modules[0].engines) dead += !e.usable();
    CHECK(dead == 4);
    CHECK(b.stack()->modules[0].legs < 0.1);
    CHECK(b.seen(kStack)->modules[0].legs == 1);
    for (size_t i = 0; i < 9; ++i) CHECK(b.seen(kStack)->modules[0].engines[i].usable());
    CHECK(b.seen(kStack)->mass == doctest::Approx(a.seen(kStack)->mass));
    // Asked to start, they are found out
    for (Sim* s : {&a, &b}) { s->command[kStack].thrust = 1e7; s->command[kStack].nose = normalize(s->stack()->pos); }
    for (int i = 0; i < 200; ++i) { a.step(); b.step(); }
    int known = 0;
    for (const Engine& e : b.seen(kStack)->modules[0].engines) known += !e.usable();
    CHECK(known == 4);
    for (const Engine& e : a.seen(kStack)->modules[0].engines) CHECK(e.usable());
}

TEST_CASE("An engine has two more starts and then stays off") {
    Sim s(landingScenario(78, 0), 78);
    for (int start = 0; start < 3; ++start) {
        s.command[kStack].nose = normalize(s.stack()->pos);
        s.command[kStack].thrust = 5e5;
        for (int i = 0; i < 300; ++i) s.step();
        int lit = 0;
        for (const Engine& e : s.stack()->modules[0].engines) lit += e.lights < 2;
        CHECK(lit > 0);
        s.command[kStack].thrust = 0;
        for (int i = 0; i < 100; ++i) s.step();
    }
    for (const Engine& e : s.stack()->modules[0].engines) CHECK(e.lights >= 0);
}

TEST_CASE("Falling engines first it holds its course with the fins alone") {
    LandingFlight f(79, 0);
    LandingOrder o;
    while (!f.over() && f.known().height > 25000) { o.nose = f.known().back; f.fly(o); }
    REQUIRE(!f.over());
    CHECK(angleBetween(f.known().nose, f.known().back) < 2 * kDeg);
}

TEST_CASE("The score asks for what we want") {
    LandingFlight f(81, 0);
    LandingPilot p;
    while (!f.over()) f.fly(p.decide(f));
    const LandingScore s = f.score();
    CHECK(s.total == doctest::Approx(s.standing + s.onTarget + s.soft + s.reusable + s.crash));
    CHECK(s.total <= 100);
    // Falling like a stone is worth next to nothing
    LandingFlight g(81, 0);
    const float idle[LandingFlight::kActions] = {0, 0, -1};
    while (!g.over()) g.act(idle);
    CHECK(!g.score().landed);
    CHECK(g.score().total < 2);
}

TEST_CASE("Observations stay in range and have a fixed place for everything") {
    LandingFlight f(82, 1);
    float seen[LandingFlight::kObservation], truth[LandingFlight::kTruth];
    Rng r(3);
    while (!f.over()) {
        const float a[3] = {float(r.range(-1, 1)), float(r.range(-1, 1)), float(r.range(-1, 1))};
        f.act(a);
        f.observe(seen);
        f.truth(truth);
        for (float v : seen) REQUIRE(std::abs(v) <= 5);
        for (float v : truth) REQUIRE(std::abs(v) <= 5);
    }
}
