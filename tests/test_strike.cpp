// The hit in orbit: honest gauges, hidden causes, switches that do what they say, and a crew that
// has to find out.
#include <atomic>
#include <set>
#include <thread>
#include "doctest.h"
#include "salvus/autopilot.hpp"

using namespace salvus;

namespace {
struct Flight { Sim sim; Autopilot pilot; };
Flight fly(Plan plan, uint64_t seed, double until = 31000) {
    Flight f{Sim(*findScenario("orbit-strike"), seed), {}};
    f.pilot.plan = plan;
    while (!f.sim.outcome().finished && f.sim.time() < until) { f.pilot.update(f.sim); f.sim.step(); }
    return f;
}
const Event* strikeOf(const Sim& sim) {
    for (const Event& e : sim.events()) if (e.type == EventType::Impact && e.secret) return &e;
    return nullptr;
}
struct Odds { double crew = 0, ship = 0; };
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
void wait(Sim& sim, double seconds) { for (int i = 0; i < int(seconds / Sim::kStep); ++i) sim.step(); }
double dial(const Sim& sim, Read r) { return sim.panel().reading(r).value; }
}  // namespace

TEST_CASE("a healthy flight never rings an alarm") {
    Sim sim(*findScenario("nominal"), 3);
    Autopilot pilot;
    size_t rang = 0;
    while (!sim.outcome().finished && sim.time() < 12000) {
        pilot.update(sim);
        sim.step();
        rang = std::max(rang, sim.panel().alarms().size());
    }
    CHECK(rang == 0);
    CHECK(sim.outcome().ship == ShipFate::Recovered);
}

TEST_CASE("the hit comes in orbit and nobody on board is told") {
    std::set<std::string> broken;
    std::set<int> when;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        CAPTURE(seed);
        Flight f = fly(Plan::Judge, seed, 520);
        CHECK(strikeOf(f.sim) == nullptr);
        while (!strikeOf(f.sim) && f.sim.time() < 3600) { f.pilot.update(f.sim); f.sim.step(); }
        const Event* hit = strikeOf(f.sim);
        REQUIRE(hit);
        CHECK(planet::altitude(f.sim.stack()->pos) > 150000);
        CHECK(f.pilot.phase() == Phase::Orbit);
        // In the very moment of the hit no dial has a name for it
        for (const Event& e : f.sim.events()) if (!e.secret) CHECK(e.time < hit->time - 60);
        CHECK(f.sim.panel().alarms().empty());
        std::string all;
        for (const std::string& s : f.sim.damageDone()) all += s + ";";
        broken.insert(all);
        when.insert(int(hit->time / 60));
    }
    CHECK(broken.size() >= 10);
    CHECK(when.size() >= 9);
}

TEST_CASE("the same seed breaks the same things") {
    const Flight a = fly(Plan::Judge, 7), b = fly(Plan::Judge, 7);
    CHECK(a.sim.time() == b.sim.time());
    CHECK(a.sim.damageDone() == b.sim.damageDone());
    CHECK(a.pilot.decisions().size() == b.pilot.decisions().size());
}

TEST_CASE("every step in the book leads somewhere") {
    for (int id = 0; id < int(AlarmId::Count); ++id) {
        CAPTURE(id);
        const Checklist& list = checklist(AlarmId(id));
        CHECK_FALSE(list.title.empty());
        REQUIRE_FALSE(list.steps.empty());
        const int n = int(list.steps.size());
        std::set<int> reached{0};
        for (int pass = 0; pass < n; ++pass) for (int i = 0; i < n; ++i) {
            const Step& s = list.steps[size_t(i)];
            if (!reached.count(i) || s.kind == Step::End) continue;
            CHECK(s.yes > i);
            CHECK(s.yes < n);
            reached.insert(s.yes);
            if (s.kind != Step::Decide) continue;
            CHECK(s.ask != Ask::None);
            CHECK(s.no >= 0);                     // a leak that goes on sends one back to listening
            CHECK(s.no != i);
            CHECK(s.no < n);
            reached.insert(s.no);
        }
        CHECK(int(reached.size()) == n);
    }
}

TEST_CASE("power switches do what they say") {
    Sim sim(*findScenario("debris-orbit"), 1);
    wait(sim, 5);
    CHECK(dial(sim, Read::VoltsA) > 26);
    sim.press(Switch::FuelCellA, false, Who::You);
    wait(sim, 3);
    CHECK(dial(sim, Read::VoltsA) < 1);
    CHECK(sim.panel().alarm(AlarmId::BusA));
    CHECK(sim.panel().computer(0) == State::Failed);
    CHECK(sim.panel().computer(1) == State::On);
    CHECK_FALSE(sim.panel().powered(0));
    CHECK(sim.panel().ringing());
    sim.acknowledge(Who::You);
    CHECK_FALSE(sim.panel().ringing());
    // The other side can carry both
    sim.press(Switch::BusTie, true, Who::You);
    wait(sim, 25);
    CHECK(dial(sim, Read::VoltsA) > 24);
    CHECK(sim.panel().computer(0) == State::On);
    CHECK(dial(sim, Read::AmpsB) > 100);
    // The battery keeps the backup computer alive when the ship goes dark
    sim.press(Switch::FuelCellB, false, Who::You);
    wait(sim, 3);
    CHECK(sim.panel().computer(1) == State::Failed);
    CHECK(sim.panel().computer(2) == State::On);
    sim.press(Switch::CapsuleBattery, false, Who::You);
    wait(sim, 2);
    CHECK(sim.panel().alarm(AlarmId::NoComputer));
}

TEST_CASE("without cooling the electronics heat up and shut down") {
    Sim sim(*findScenario("nominal"), 1);
    sim.press(Switch::PumpA, false, Who::You);
    sim.press(Switch::PumpB, false, Who::You);
    wait(sim, 300);
    CHECK(dial(sim, Read::BayElectronics) > 28);
    wait(sim, 3000);
    CHECK(sim.panel().computer(0) == State::Failed);
    CHECK(sim.panel().computer(2) == State::On);      // the capsule cools its own
}

TEST_CASE("a shut thruster group stays silent and suits take time to seal") {
    Sim sim(*findScenario("orbit-strike"), 2);
    Autopilot pilot;
    while (sim.time() < 540) { pilot.update(sim); sim.step(); }
    sim.press(Switch::PodA, false, Who::You);
    sim.press(Switch::SuitsSealed, true, Who::You);
    CHECK_FALSE(sim.sealed());
    bool fired = false;
    for (int i = 0; i < 3000; ++i) { pilot.update(sim); sim.step(); if (i > 10) fired = fired || sim.panel().jet(0) || sim.panel().jet(1) || sim.panel().jet(2); }
    CHECK_FALSE(fired);
    CHECK(sim.sealed());
    const std::vector<Action>& log = sim.panel().log();
    REQUIRE_FALSE(log.empty());
    CHECK(log.back().who == Who::You);
}

TEST_CASE("an engine that is switched off stays off") {
    Sim sim(*findScenario("nominal"), 1);
    Autopilot pilot;
    sim.press(Switch::Booster3, false, Who::You);
    while (sim.time() < 20) { pilot.update(sim); sim.step(); }
    CHECK(sim.panel().engine(2) == State::Off);
    CHECK(sim.panel().engine(0) == State::On);
}

TEST_CASE("the ending names the cause that nobody knew") {
    const Flight f = fly(Plan::Judge, 1);
    const Verdict v = f.pilot.explain(f.sim);
    CHECK(v.reason.find("What it broke") != std::string::npos);
    REQUIRE(v.moments.size() >= 3);
    for (size_t i = 1; i < v.moments.size(); ++i) CHECK(v.moments[i].time >= v.moments[i - 1].time);
}

// No reflex is the best answer to every hit.
TEST_CASE("finding out beats every reflex") {
    const int flights = 60;
    const Odds think = odds(Plan::Judge, flights), ignore = odds(Plan::CarryOn, flights), leave = odds(Plan::Escape, flights);
    MESSAGE("crew and ship home: thinking ", think.crew, " ", think.ship, ", ignoring ", ignore.crew, " ", ignore.ship, ", leaving ", leave.crew, " ", leave.ship);
    CHECK(think.crew >= 0.93);
    CHECK(think.ship >= 0.60);
    CHECK(ignore.crew <= 0.80);
    CHECK(leave.crew >= 0.90);
    CHECK(leave.ship <= 0.15);
}
