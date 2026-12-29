// The missions on offer, and how hard they are.
#include <atomic>
#include <thread>
#include "doctest.h"
#include "salvus/autopilot.hpp"

using namespace salvus;

namespace {
struct Flight { Sim sim; Autopilot pilot; };
Flight fly(Plan plan, uint64_t seed) {
    Flight f{Sim(*findScenario("meteor-ascent"), seed), {}};
    f.pilot.plan = plan;
    while (!f.sim.outcome().finished && f.sim.time() < 13000) { f.pilot.update(f.sim); f.sim.step(); }
    return f;
}
double timeOf(const Sim& sim, EventType type) {
    for (const Event& e : sim.events()) if (e.type == type) return e.time;
    return -1;
}

struct Odds { double crew = 0, ship = 0; };   // share that came home
Odds odds(Plan plan, int flights) {
    std::atomic<int> next{1}, crew{0}, ship{0};
    std::vector<std::thread> workers;
    for (unsigned w = 0; w < std::max(1u, std::thread::hardware_concurrency()); ++w)
        workers.emplace_back([&] {
            for (int seed = next++; seed <= flights; seed = next++) {
                const Outcome o = fly(plan, uint64_t(seed)).sim.outcome();
                crew += o.crew == CrewFate::Safe || o.crew == CrewFate::Injured;
                ship += o.ship == ShipFate::Recovered || o.ship == ShipFate::Damaged;
            }
        });
    for (std::thread& w : workers) w.join();
    return {double(crew) / flights, double(ship) / flights};
}
}  // namespace

TEST_CASE("the menu offers only finished missions") {
    std::vector<std::string> ready;
    for (const Scenario& s : scenarios()) if (s.ready) ready.push_back(s.id);
    CHECK(ready == std::vector<std::string>{"nominal", "meteor-ascent"});
}

TEST_CASE("nothing looks wrong on a good day") {
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    while (sim.time() < 200) { pilot.update(sim); sim.step(); }
    CHECK(pilot.emergency().start == 0);
    CHECK_FALSE(pilot.emergency().active);
}

TEST_CASE("the pilot sees the strike on its gauges and picks a way out") {
    const Flight f = fly(Plan::Judge, 1);
    const double hit = timeOf(f.sim, EventType::Impact);
    REQUIRE(hit > 0);
    const Emergency& e = f.pilot.emergency();
    CHECK(e.start > hit);
    CHECK(e.start < hit + 5);
    CHECK_FALSE(e.active);
    CHECK(e.choice != Plan::Judge);
}

TEST_CASE("escaping leaves within five seconds, saves the crew and loses the ship") {
    for (uint64_t seed = 1; seed <= 5; ++seed) {
        CAPTURE(seed);
        const Flight f = fly(Plan::Escape, seed);
        const double left = timeOf(f.sim, EventType::CapsuleSeparation) - timeOf(f.sim, EventType::Impact);
        CHECK(left > 0);
        CHECK(left < 5);
        CHECK(f.sim.outcome().crew == CrewFate::Safe);
        CHECK(f.sim.outcome().ship == ShipFate::Lost);
        CHECK(f.pilot.explain(f.sim).title == "Crew saved, ship lost");
    }
}

TEST_CASE("the ending names its cause and lists the turning points in order") {
    for (Plan plan : {Plan::Judge, Plan::CarryOn, Plan::Escape, Plan::HoldThenSplit, Plan::SplitNow}) {
        CAPTURE(name(plan));
        const Flight f = fly(plan, 2);
        const Verdict v = f.pilot.explain(f.sim);
        CHECK_FALSE(v.title.empty());
        CHECK_FALSE(v.reason.empty());
        REQUIRE_FALSE(v.moments.empty());
        for (size_t i = 1; i < v.moments.size(); ++i) CHECK(v.moments[i].time >= v.moments[i - 1].time);
    }
}

// The targets from the plan. They need the new damage and engine work as well, so they only
// report for now. Take off may_fail once the branches are joined and tuned.
TEST_CASE("how often each choice works" * doctest::may_fail()) {
    const int flights = 200;
    const Odds nothing = odds(Plan::CarryOn, flights), escape = odds(Plan::Escape, flights), hold = odds(Plan::HoldThenSplit, flights);
    CHECK(nothing.crew <= 0.05);
    CHECK(escape.crew >= 0.95);
    CHECK(escape.ship == 0);
    CHECK(hold.crew >= 0.75);
    CHECK(hold.crew <= 0.90);
    CHECK(hold.ship >= 0.40);
    CHECK(hold.ship <= 0.60);
}
