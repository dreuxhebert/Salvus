// Flying by hand. A stand-in for a person holds the needle on the ring with plain key
// presses, matches the throttle mark and does the steps when they are offered.
#include "doctest.h"
#include "player.hpp"

using namespace salvus;

namespace {
struct Hands {
    double nextLook = 0;
    Stick held;
    bool steps = true, steering = true;

    // Looks at the screen eight times a second, like a person who is paying attention.
    Stick operator()(const Player& p, double t) {
        held.step = false;
        if (t < nextLook) return held;
        nextLook = t + 0.125;
        const Stick s = p.demo();
        if (steering) held = s;
        held.step = steps && s.step;
        return held;
    }
};

struct Flight {
    Sim sim;
    Autopilot crew;
    Player player;
    Hands hands;
    explicit Flight(const Scenario& s, uint64_t seed = 1) : sim(s, seed) {}
    void step() { player.fly(sim, crew, hands(player, sim.time())); sim.step(); }
    void until(double time) { while (sim.time() < time && !sim.outcome().finished) step(); }
};
}  // namespace

TEST_CASE("a careful person can fly the good day from pad to pad by hand") {
    Flight f(*findScenario("nominal"));
    bool orbit = false;
    while (!f.sim.outcome().finished && f.sim.time() < 13000) { f.step(); orbit = orbit || f.crew.phase() == Phase::Orbit; }
    CHECK(orbit);
    CHECK(f.sim.outcome().crew == CrewFate::Safe);
    CHECK(f.sim.outcome().ship != ShipFate::Lost);   // a hard landing may bend something
}

TEST_CASE("the rocket waits on the pad for the person") {
    Flight f(*findScenario("nominal"));
    f.hands.steps = false;
    f.until(20);
    CHECK(f.player.waiting(f.sim));
    CHECK(f.sim.stack()->status == BodyStatus::Clamped);
    CHECK(f.player.guide().ready);
    f.hands.steps = true;
    f.until(26);
    CHECK(f.sim.stack()->status == BodyStatus::Flying);
}

TEST_CASE("letting go of the keys does not break the rocket in the climb") {
    Flight f(*findScenario("nominal"));
    f.until(40);
    f.hands.steering = false;
    f.hands.held = {};
    f.until(130);
    CHECK(f.sim.stack() != nullptr);
    CHECK(f.sim.outcome().crewHealth == 1.0);
}

TEST_CASE("leaning on a key in thick air is held back, unless the limits are off") {
    for (bool safe : {true, false}) {
        Flight f(*findScenario("nominal"));
        f.until(65);
        f.player.safety = safe;
        Stick s;
        s.yaw = 1;
        for (int i = 0; i < 700 && f.sim.stack(); ++i) { f.player.fly(f.sim, f.crew, s); f.sim.step(); }
        CHECK((f.sim.stack() != nullptr) == safe);
    }
}

TEST_CASE("a person can escape by capsule and has to open the parachutes") {
    for (bool opens : {true, false}) {
        Flight f(*findScenario("meteor-ascent"));
        f.until(66);
        REQUIRE(f.sim.stack());
        Stick s;
        for (int i = 0; i < 2; ++i) {                      // twice, in case it is not an emergency yet
            s.escape = true;
            f.player.fly(f.sim, f.crew, s);
            f.sim.step();
            if (f.sim.capsule()) break;
        }
        REQUIRE(f.sim.capsule());
        f.hands.steps = opens;
        f.until(2000);
        CHECK(f.sim.outcome().finished);
        CHECK((f.sim.outcome().crew == CrewFate::Safe) == opens);
        CHECK((f.sim.outcome().crew == CrewFate::Lost) == !opens);
    }
}

TEST_CASE("the crew can take over in the middle of a flight and give it back") {
    for (double when : {50.0, 150.0, 300.0, 1500.0}) {
        CAPTURE(when);
        Flight f(*findScenario("nominal"));
        f.until(when);
        while (!f.sim.outcome().finished && f.sim.time() < 13000) { f.crew.update(f.sim); f.sim.step(); }
        CHECK(f.sim.outcome().score() == 100);
    }
    Flight f(*findScenario("nominal"));
    while (f.sim.time() < 250) { f.crew.update(f.sim); f.sim.step(); }
    f.player.take(f.sim);
    CHECK(f.player.throttle() > 0.5);
    while (!f.sim.outcome().finished && f.sim.time() < 13000) f.step();
    CHECK(f.sim.outcome().crew == CrewFate::Safe);
}

TEST_CASE("the strike flown by hand can save ship and crew") {
    int crews = 0, ships = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        Flight f(*findScenario("meteor-ascent"), seed);
        while (!f.sim.outcome().finished && f.sim.time() < 3000) f.step();
        crews += f.sim.outcome().crew == CrewFate::Safe;
        ships += f.sim.outcome().ship == ShipFate::Recovered || f.sim.outcome().ship == ShipFate::Damaged;
    }
    MESSAGE(crews, " crews and ", ships, " ships of 20");
    CHECK(crews >= 8);
    CHECK(ships >= 4);
}

// The gauges and the guide are there for a person too, but nobody does the checklists for them.
TEST_CASE("the hit in orbit flown by hand is won at the panel") {
    int crews[2] = {}, ships[2] = {};
    for (int panel = 0; panel < 2; ++panel) for (uint64_t seed = 1; seed <= 16; ++seed) {
        CAPTURE(seed);
        Flight f(*findScenario("orbit-strike"), seed);
        f.crew.shareWork = panel;                          // stands in for a person who works the checklists
        while (!f.sim.outcome().finished && f.sim.time() < 20000) {
            f.step();
            if (!panel || !f.crew.wouldEscape() || f.sim.capsule()) continue;
            Stick s;                                       // the guide says that the ship is done for
            s.escape = true;
            f.player.fly(f.sim, f.crew, s);
            f.sim.step();
        }
        const Outcome o = f.sim.outcome();
        CHECK(o.finished);
        crews[panel] += o.crew != CrewFate::Lost;
        ships[panel] += o.ship == ShipFate::Recovered || o.ship == ShipFate::Damaged;
        if (panel && o.crew == CrewFate::Lost) MESSAGE("lost: ", f.crew.explain(f.sim).reason);
    }
    MESSAGE("ignoring the alarms ", crews[0], " crews and ", ships[0], " ships of 16, working the checklists ", crews[1], " and ", ships[1]);
    CHECK(crews[1] >= 13);
    CHECK(crews[1] > crews[0] + 2);
}
