// What is said on board and over the radio, without a window.
#include <cstdlib>
#include <iostream>
#include "doctest.h"
#include "talk.hpp"

using namespace salvus;

namespace {
struct Said { Voice who; bool radio; std::string text; double time; };
// Fly a whole mission and write down every line. People talk in real time, so the quiet parts go by quicker than the talk.
std::vector<Said> listen(uint64_t seed, double until = 1e9, const char* mission = "orbit-strike", bool calm = false) {
    Sim sim(*findScenario(mission), seed);
    if (calm) sim.spare();
    Autopilot pilot;
    Talk talk;
    std::vector<Said> all;
    int last = 0;
    for (long i = 0; !sim.outcome().finished && sim.time() < until && i < 8000000; ++i) {
        pilot.update(sim);
        sim.step();
        if (i % 5) continue;
        talk.update(sim, pilot, Flier::Crew, 5 * Sim::kStep);
        if (const Talk::Line* l = talk.speaking(); l && l->id != last) { last = l->id; all.push_back({l->who, l->radio, l->text, sim.time()}); }
    }
    return all;
}
bool has(const std::vector<Said>& all, const std::string& part) { for (const Said& s : all) if (s.text.find(part) != std::string::npos) return true; return false; }
}  // namespace

TEST_CASE("control clears the launch, and every call from the ground is answered or answers") {
    const std::vector<Said> all = listen(49, 700);
    if (std::getenv("SALVUS_SHOW")) for (const Said& s : all) std::cout << int(s.time) << "  " << name(s.who) << (s.radio ? " (radio): " : ": ") << s.text << "\n";
    REQUIRE(all.size() > 8);
    CHECK(all[0].who == Voice::Control);
    CHECK(has(all, "go for launch"));
    CHECK(has(all, "We are in orbit"));
    for (const Said& s : all) if (!aboard(s.who)) CHECK(s.radio);
}

TEST_CASE("the station and control talk the ship in, and the way home is asked for") {
    const std::vector<Said> all = listen(5, 1e9, "station", true);
    if (std::getenv("SALVUS_SHOW")) for (const Said& s : all) std::cout << int(s.time) << "  " << name(s.who) << (s.radio ? " (radio): " : ": ") << s.text << "\n";
    size_t at = 0;                                   // in this order
    for (const char* part : {"We are in orbit", "go to climb to the station", "Numbers for the Boost burn", "They match ours", "Salvus, Station. We hear you", "go for the approach", "the sticks are yours", "go for docking", "1 meter.", "We see capture", "Leak check is done", "go to open the hatch", "the last box", "go for undocking", "We're free"}) {
        while (at < all.size() && all[at].text.find(part) == std::string::npos) ++at;
        CHECK_MESSAGE(at < all.size(), part);
    }
    for (const char* never : {"metres", " min,", "The crew"}) CHECK_FALSE(has(all, never));
}

TEST_CASE("nobody ever says what really happened") {
    for (uint64_t seed : {49, 1, 13}) {
        const std::vector<Said> all = listen(seed);
        if (std::getenv("SALVUS_SHOW")) { std::cout << "---- " << seed << "\n"; for (const Said& s : all) std::cout << int(s.time) << "  " << name(s.who) << (s.radio ? " (radio): " : ": ") << s.text << "\n"; }
        for (const char* cause : {"debris", "meteor", "grain", "km/s"}) CHECK_FALSE(has(all, cause));
        CHECK(has(all, "Control, Salvus."));
    }
}

TEST_CASE("a line is split into sentences and the words of its numbers") {
    CHECK(Talk::phrases("Suit oxygen, 1.5 percent. Go.") == std::vector<std::string>{"Suit oxygen,", "one", "point", "five", "percent.", "Go."});
    CHECK(Talk::phrases("Orbit of 219 by 1000.") == std::vector<std::string>{"Orbit of,", "two", "hundred", "nineteen", "by,", "one", "thousand"});
    CHECK(Talk::phrases("At -7, 40") == std::vector<std::string>{"At,", "minus", "seven", "forty"});
    CHECK(Talk::phrases("").empty());
}
