// The work on board: procedures, numbers typed into the flight computer, and what happens when nobody does it.
#include <functional>
#include "doctest.h"
#include "entry.hpp"
#include "player.hpp"
#include "talk.hpp"

using namespace salvus;

namespace {
void type(Entry& e, const std::string& s) { for (char k : s) e.key(k); }
std::string put(const char* f, double v) { char b[32]; std::snprintf(b, sizeof b, f, v); return b; }

// Copies the numbers control has read up, line by line
void copyPad(Entry& e, const Sim& sim, double wrong = 0) {
    const Pad& p = sim.pad();
    const int at = int(std::lround(sim.clock(p.time)));
    e.begin(Entry::Start); type(e, put("%.0f", at / 3600 * 10000 + at / 60 % 60 * 100 + at % 60));
    e.next(); type(e, put("%.2f", p.speed.x + wrong));
    e.next(); type(e, put("%.2f", p.speed.y));
    e.next(); type(e, put("%.2f", p.speed.z));
    e.next();
}

// Somebody in the commander's seat who does what the timeline asks for, from the gauges and the book alone
struct Person {
    Entry entry;
    int tried = -1;
    double busy = 0;
    void work(Sim& sim) {
        if (sim.time() < busy) return;
        if (sim.panel().ringing()) { sim.acknowledge(Who::You); busy = sim.time() + 4; return; }
        for (const Duty& d : sim.duties()) {
            if (!d.open()) continue;
            const Checklist& list = routine(d.work);
            size_t at = 0;
            while (at < list.steps.size() && d.ticks[at] >= 0) ++at;
            if (at >= list.steps.size()) continue;
            const Step& s = list.steps[at];
            busy = sim.time() + 6;                               // to find it and do it
            if (s.kind == Step::Log) { entry.begin(Entry::Reading, s.read); type(entry, put("%.2f", sim.panel().reading(s.read).value)); sim.note(s.read, entry.value(Entry::Reading), Who::You); entry.leave(); return; }
            if (s.kind == Step::Flip) { if (sim.panel().isOn(s.flip) != s.on) sim.press(s.flip, s.on, Who::You); continue; }
            if (s.kind == Step::Test) { if (!sim.panel().check(s.test).running) sim.run(s.test, Who::You); continue; }
            const Nav& nav = sim.nav();
            if (s.kind == Step::Load && tried != sim.pad().number) { tried = sim.pad().number; copyPad(entry, sim); sim.load(entry.start(sim), entry.speed(), Who::You); return; }
            if (s.kind == Step::Turn && sim.time() > nav.time - 150) { sim.turnToBurn(Who::You); return; }
            if (s.kind == Step::Enable && sim.time() > nav.time - 12) { sim.enable(Who::You); return; }
            busy = 0;
        }
    }
};
}  // namespace

TEST_CASE("a number is typed like on a keypad") {
    Entry e;
    e.begin(Entry::Start); type(e, "10640");
    CHECK(e.shown(Entry::Start) == "01:06:40");
    CHECK(e.value(Entry::Start) == doctest::Approx(4000));
    e.next(); type(e, "-12.5.");
    CHECK(e.value(Entry::Ahead) == doctest::Approx(-12.5));
    e.key('<');
    CHECK(e.shown(Entry::Ahead) == "-12.");
    e.next(); type(e, "3-4"); e.key('C'); type(e, "0.25");
    CHECK(e.value(Entry::Up) == doctest::Approx(0.25));
    CHECK_FALSE(e.complete());
    e.next(); type(e, "0"); e.next();
    CHECK(e.complete());
    CHECK_FALSE(e.typing());
    e.begin(Entry::Ahead); type(e, "7");                          // a new number replaces the old one
    CHECK(e.shown(Entry::Ahead) == "7");
}

TEST_CASE("every routine on the timeline leads through to its end") {
    for (int w = 0; w < int(Work::Count); ++w) {
        const Checklist& list = routine(Work(w));
        CAPTURE(list.title);
        REQUIRE(list.steps.size() > 1);
        CHECK(list.steps.back().kind == Step::End);
        for (size_t i = 0; i + 1 < list.steps.size(); ++i) {
            CHECK(list.steps[i].yes == int(i) + 1);
            CHECK(list.steps[i].kind != Step::Decide);
            if (list.steps[i].kind == Step::Log) CHECK(list.steps[i].low < list.steps[i].high);
        }
    }
    // The book asks for limits against the gauges, never for a yes or a no
    for (int a = 0; a < int(AlarmId::Count); ++a) for (const Step& s : checklist(AlarmId(a)).steps) if (s.kind == Step::Decide) { CAPTURE(s.text); CHECK(s.ifYes.size() > 2); CHECK(s.ifNo.size() > 2); CHECK(s.ifYes != s.ifNo); }
}

TEST_CASE("the computer flies the numbers that were typed in, right or wrong") {
    Sim sim(*findScenario("station"), 1);
    sim.spare();
    Autopilot crew;
    while (sim.pad().number == 0 && sim.time() < 20000) { crew.update(sim); sim.step(); }
    REQUIRE(sim.pad().number > 0);
    const Sim start = sim;
    const Autopilot before = crew;
    for (double wrong : {0.0, 20.0}) {
        sim = start; crew = before;
        Player player;
        player.take(sim);
        Talk talk;
        Entry e;
        copyPad(e, sim, wrong);
        CHECK_FALSE(sim.enable(Who::You));                        // nothing loaded yet
        sim.load(e.start(sim), e.speed(), Who::You);
        CHECK(sim.matches() == (wrong == 0));
        CHECK_FALSE(sim.enable(Who::You));                        // far too early
        const double low = sim.nav().low, high = sim.nav().high;
        bool warned = false;
        for (long i = 0; !sim.nav().over && sim.time() < sim.nav().time + 300; ++i) {
            if (sim.time() > sim.nav().time - 150 && !sim.nav().turning) sim.turnToBurn(Who::You);
            if (sim.time() > sim.nav().time - 10 && !sim.nav().enabled) CHECK(sim.enable(Who::You));
            player.fly(sim, crew, {});
            sim.step();
            if (i % 5 == 0) { talk.update(sim, crew, Flier::You, 5 * Sim::kStep); if (const Talk::Line* l = talk.speaking()) warned |= l->text.find("do not match") != std::string::npos; }
        }
        CHECK(sim.nav().over);
        CHECK(length(sim.nav().left) < 0.1);
        CHECK(warned == (wrong != 0));
        CHECK(sim.panel().reading(Read::OrbitHigh).value == doctest::Approx(high).epsilon(0.02));      // it does what the computer said it would
        CHECK(sim.panel().reading(Read::OrbitLow).value == doctest::Approx(low).epsilon(0.02));
    }
}

TEST_CASE("a loaded burn that nobody enables does not happen") {
    Sim sim(*findScenario("station"), 1);
    sim.spare();
    Autopilot crew;
    while (sim.pad().number == 0 && sim.time() < 20000) { crew.update(sim); sim.step(); }
    Player player;
    player.take(sim);
    Entry e;
    copyPad(e, sim);
    sim.load(e.start(sim), e.speed(), Who::You);
    sim.turnToBurn(Who::You);
    const double high = sim.panel().reading(Read::OrbitHigh).value, end = sim.nav().time + 60;
    while (sim.time() < end) { player.fly(sim, crew, {}); sim.step(); }
    CHECK(sim.panel().reading(Read::OrbitHigh).value == doctest::Approx(high).epsilon(0.04));   // the burn would add far more; the bulge alone moves it a few km
}

TEST_CASE("work that nobody does is asked for, and there is no go without it") {
    Sim sim(*findScenario("station"), 1);
    sim.spare();
    Autopilot crew;
    while (crew.phase() < Phase::Phasing && sim.time() < 5000) { crew.update(sim); sim.step(); }
    Player player;
    player.take(sim);
    Talk talk;
    bool asked = false;
    for (long i = 0; sim.time() < 9000; ++i) {
        player.fly(sim, crew, {});
        sim.step();
        if (i % 5) continue;
        talk.update(sim, crew, Flier::You, 5 * Sim::kStep);
        if (const Talk::Line* l = talk.speaking()) asked |= l->text.find("still waiting") != std::string::npos;
    }
    CHECK(asked);
    REQUIRE_FALSE(crew.polls().empty());
    CHECK_FALSE(crew.polls()[0].go);
    CHECK(crew.polls()[0].reason.find("tests are not done") != std::string::npos);
    CHECK(std::any_of(sim.duties().begin(), sim.duties().end(), [&](const Duty& d) { return d.mark(sim.time()) != Duty::Mark::OnTime && d.mark(sim.time()) != Duty::Mark::None; }));
}

TEST_CASE("a leak is found by ear, and a patch in the wrong place stops nothing") {
    // The first of these flights with a hole in the cabin
    Sim sim(*findScenario("orbit-strike"), 5);
    for (uint64_t seed : {5, 20, 72, 80, 31, 16}) {
        sim.reset(*findScenario("orbit-strike"), seed);
        Autopilot crew;
        while (sim.falling(Read::CabinPressure) < 0.05 && sim.time() < 3000 && !sim.outcome().finished) { crew.update(sim); sim.step(); }
        if (sim.falling(Read::CabinPressure) >= 0.05) break;
    }
    REQUIRE(sim.falling(Read::CabinPressure) >= 0.05);
    const auto pass = [&](Check c) { while (sim.panel().check(c).running) sim.step(); };
    int best = 0;
    double loud[kSpots];
    for (int i = 0; i < kSpots; ++i) {
        sim.run(Check::FindHole, Who::You, i);
        pass(Check::FindHole);
        loud[i] = sim.panel().heard(Spot(i));
        CHECK(loud[i] > 20);
        if (loud[i] > loud[best]) best = i;
    }
    sim.run(Check::PatchHole, Who::You, (best + 2) % kSpots);
    pass(Check::PatchHole);
    CHECK(sim.panel().reading(Read::CabinAirFlow).value + sim.falling(Read::CabinPressure) > 0.05);
}

TEST_CASE("somebody who does the work and flies by hand can dock") {
    Sim sim(*findScenario("station"), 1);
    sim.spare();
    Autopilot crew;
    Player player;
    Person person;
    Stick keys;
    double nextLook = 0;
    while (sim.time() < 26000 && !(sim.station()->link == Link::Hooked && sim.station()->hatchOpen) && !sim.outcome().finished) {
        keys.step = keys.cut = false;
        if (sim.time() >= nextLook) {
            nextLook = sim.time() + 0.125;
            keys = player.demo();
            if (sim.nav().loaded && !sim.nav().over) keys = {};      // hands off, the computer has it
        }
        person.work(sim);
        player.fly(sim, crew, keys);
        sim.step();
    }
    CHECK(sim.station()->hatchOpen);
    int late = 0;
    for (const Duty& d : sim.duties()) if (const Duty::Mark m = d.mark(sim.time()); m == Duty::Mark::Late || m == Duty::Mark::Missed) { MESSAGE(d.title << " due " << d.due << " done " << d.done << " ended " << d.ended << " opened " << d.opens); }
    for (const Duty& d : sim.duties()) late += d.mark(sim.time()) == Duty::Mark::Late || d.mark(sim.time()) == Duty::Mark::Missed;
    CHECK(late == 0);
    CHECK(person.tried >= 3);
}
