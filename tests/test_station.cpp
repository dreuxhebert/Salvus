// The supply flight to the space station: getting there, the port's limits, flying it by hand,
// and what the crew makes of a hit.
#include <functional>
#include "doctest.h"
#include "player.hpp"

using namespace salvus;

namespace {
const Scenario& supply() { return *findScenario("station"); }

struct Flight {
    Sim sim;
    Autopilot crew;
    explicit Flight(uint64_t seed, bool calm) : sim(supply(), seed) { if (calm) sim.spare(); }
    void step() { crew.update(sim); sim.step(); }
    bool until(const std::function<bool()>& there, double latest) {
        while (!sim.outcome().finished && sim.time() < latest) { if (there()) return true; step(); }
        return there();
    }
    int count(EventType t) const { return int(std::count_if(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == t; })); }
};

// Waiting at the last stop, 20 m from the port, with everything ready to dock. The same start for every try.
const Flight& atTheLastStop() {
    static const Flight f = [] {
        Flight g(1, true);
        g.until([&] { return g.crew.phase() == Phase::FinalApproach && g.sim.seenPort().ahead < 19.9; }, 25000);
        return g;
    }();
    return f;
}

// Straight in from there without the crew: `off` metres to the right of the axis, `turned` from square, at this speed.
Sim touch(double speed, double off, double turned) {
    Sim sim = atTheLastStop().sim;
    const Vec3 forwards{-1, 0, 0};
    for (double end = sim.time() + 900; sim.time() < end && sim.station()->link == Link::Free && !sim.station()->bumps;) {
        const Station& s = *sim.station();
        const Relative at = station::look(s, *sim.stack());
        Command& c = sim.command[kStack];
        c = {};
        c.nose = s.rot.rotate(axisAngle({0, 1, 0}, turned).rotate(forwards));
        c.belly = s.rot.rotate({0, -1, 0});
        c.follow = s.rot.rotate({0, 0, -station::rate()});
        c.maxRate = 0.02;
        const double in = at.ahead > 4 ? 0.1 : speed;
        const Vec3 wanted{clamp((off - at.right) * 0.2, -0.05, 0.05), clamp(-at.up * 0.2, -0.05, 0.05), -in};
        const Vec3 miss = wanted - at.speed;
        // Fast corrections: this is about the port, not about the pilot
        if (length(miss) > 0.004) c.shove = s.rot.rotate({miss.z, miss.y, -miss.x}) * 5.0;
        sim.step();
    }
    return sim;
}
}  // namespace

TEST_CASE("a flight without a hit delivers everything and comes home") {
    Flight f(2, true);
    double lowest = 100, hatch = 0;
    const bool open = f.until([&] { return f.sim.station()->hatchOpen; }, 30000);
    REQUIRE(open);
    hatch = f.sim.time();
    CHECK(f.sim.station()->bumps == 0);
    CHECK(f.sim.station()->hull == 1);
    CHECK(f.sim.panel().alarms().empty());             // nothing broke, so nothing rings
    lowest = f.sim.panel().reading(Read::ThrusterFuel).value;
    CHECK(lowest > 45);
    CHECK(hatch > 3 * 3600);
    CHECK(hatch < 8 * 3600);
    // Nobody passed a stop without a go
    std::vector<Gate> asked;
    for (const Poll& p : f.crew.polls()) if (p.go) asked.push_back(p.gate);
    CHECK(asked == std::vector<Gate>{Gate::Rendezvous, Gate::Approach, Gate::KeepOut, Gate::Docking, Gate::Hatch});

    f.until([] { return false; }, 130000);
    REQUIRE(f.sim.outcome().finished);
    CHECK(f.sim.outcome().crew == CrewFate::Safe);
    CHECK(f.sim.outcome().ship == ShipFate::Recovered);
    CHECK(f.sim.outcome().delivered == doctest::Approx(1));
    CHECK(f.sim.outcome().score() == doctest::Approx(100));
    CHECK(f.crew.explain(f.sim).title == "Everyone home, supplies delivered");
    // The crew works off the same timeline and types in the same numbers as a person would
    CHECK(f.sim.duties().size() > 25);
    for (const Duty& d : f.sim.duties()) { CAPTURE(d.title); const Duty::Mark m = d.mark(f.sim.time()); CHECK((m == Duty::Mark::OnTime || m == Duty::Mark::None)); }
    for (const Note& n : f.sim.notes()) CHECK_FALSE(n.odd);
}

TEST_CASE("the port only catches a ship that comes slowly, straight and square") {
    CHECK(touch(0.07, 0, 0).station()->link == Link::Captured);
    CHECK(touch(0.11, 0.05, 1 * kDeg).station()->link == Link::Captured);
    const Sim fast = touch(0.22, 0, 0), aside = touch(0.07, 0.25, 0), turned = touch(0.07, 0, 7 * kDeg);
    for (const Sim* s : {&fast, &aside, &turned}) {
        CHECK(s->station()->link == Link::Free);
        CHECK(s->station()->bumps > 0);
        CHECK(s->station()->hull == 1);                // too gentle to break anything
    }
    const Sim rammed = touch(1.2, 0, 0);
    CHECK(rammed.station()->link == Link::Free);
    CHECK(rammed.station()->hull < 0.95);
}

TEST_CASE("a shut nose cover does not dock") {
    Flight f = atTheLastStop();
    f.sim.press(Switch::NoseCover, false, Who::You);
    Autopilot& crew = f.crew;
    while (!f.sim.station()->bumps && f.sim.time() < 25000) {
        crew.update(f.sim);
        if (f.sim.panel().isOn(Switch::NoseCover)) f.sim.press(Switch::NoseCover, false, Who::You);
        f.sim.step();
    }
    CHECK(f.sim.station()->bumps > 0);
    CHECK(f.sim.station()->link == Link::Free);
}

TEST_CASE("the station is a shelter when the ship is not") {
    Flight f(3, true);
    REQUIRE(f.until([&] { return f.sim.station()->hatchOpen; }, 30000));
    f.sim.shelter(Who::Crew);
    f.until([] { return false; }, 40000);
    CHECK(f.sim.station()->crewInside);
    CHECK_FALSE(f.sim.station()->hatchOpen);
    CHECK(f.sim.outcome().finished);
    CHECK(f.sim.outcome().crew == CrewFate::Safe);
    CHECK(f.sim.outcome().ship == ShipFate::Docked);
}

TEST_CASE("steady hands can fly to the station and dock") {
    Sim sim(supply(), 1);
    sim.spare();
    Autopilot crew;
    crew.shareWork = true;                              // somebody else presses the switches
    Player player;
    Stick keys;
    double nextLook = 0;
    while (sim.time() < 25000 && sim.station()->link == Link::Free && !sim.outcome().finished) {
        // Looks at the instruments eight times a second and only has keys that are down or up
        keys.step = keys.cut = false;
        if (sim.time() >= nextLook) { nextLook = sim.time() + 0.125; keys = player.demo(); }
        player.fly(sim, crew, keys);
        sim.step();
    }
    CHECK(sim.station()->link == Link::Captured);
    CHECK(sim.panel().reading(Read::ThrusterFuel).value > 20);
}

TEST_CASE("pressing Enter does not fly anybody to the station") {
    Sim sim(supply(), 1);
    sim.spare();
    Autopilot crew;
    crew.shareWork = true;
    Player player;
    player.autosteer = true;                            // even with the nose held for them
    int burns = 0;
    while (sim.time() < 12000 && !sim.outcome().finished) {
        Stick keys;
        // The launch counts for nothing here: fly it well, then only press the button
        if (crew.phase() < Phase::Phasing) keys = player.demo();
        else { keys.step = player.guide().ready; keys.cut = player.throttle() > 0; }
        const bool before = crew.burn().burning;
        player.fly(sim, crew, keys);
        burns += crew.burn().burning && !before;
        sim.step();
    }
    CHECK(crew.phase() == Phase::Phasing);
    CHECK(burns >= 1);                                  // the time for it came, and went
    CHECK(length(sim.stack()->pos - sim.station()->pos) > 50000);
    CHECK(sim.outcome().crew != CrewFate::Lost);
}

TEST_CASE("the same seed is the same hit, and another seed another one") {
    auto fly = [](uint64_t seed) {
        Flight f(seed, false);
        f.until([] { return false; }, 9000);
        return std::make_pair(f.sim.nextStrike(), f.sim.stack() ? f.sim.stack()->pos : Vec3{});
    };
    const auto a = fly(7), b = fly(7), c = fly(8);
    CHECK(a.first == b.first);
    CHECK(length(a.second - b.second) == 0);
    CHECK(a.first != c.first);
}
