// Is there a recording for what people say? If this fails after new lines were written, see tools/voices/speak.py.
#include "doctest.h"

#include "synth.hpp"
#include "voices.hpp"

using namespace salvus;

TEST_CASE("everything that is said has been recorded") {
    Voices voices;
    voices.load();
    auto recorded = [&](Voice who, const std::string& text) { for (const std::string& p : voices.missing(who, text)) FAIL_CHECK("not recorded: " << name(who) << ": " << p); };
    for (const auto& [who, text] : Talk::rehearsal()) recorded(who, text);
    for (const Scenario& s : scenarios()) {
        if (!s.ready) continue;
        Sim sim(s, 49);
        Autopilot pilot;
        Talk talk;
        int last = 0;
        for (long i = 0; !sim.outcome().finished && i < 1500000; ++i) {
            pilot.update(sim);
            sim.step();
            if (i % 5) continue;
            talk.update(sim, pilot, Flier::Crew, 0.1);
            if (const Talk::Line* l = talk.speaking(); l && l->id != last) { last = l->id; recorded(l->who, l->text); }
        }
    }
}

TEST_CASE("a line is put together from its recordings") {
    Voices voices;
    voices.load();
    const std::string line = "Control, Salvus. Engines are off. We are in orbit.";
    const Pcm sound = voices.make(Voice::Commander, line);
    REQUIRE(bool(sound));
    CHECK(double(sound->size()) / kSampleRate == doctest::Approx(voices.length(Voice::Commander, line)).epsilon(0.01));
    CHECK(sound->size() > 2 * kSampleRate);
    double sum = 0;
    for (float v : *sound) { REQUIRE(std::abs(v) <= 1.05f); sum += v * v; }
    CHECK(std::sqrt(sum / double(sound->size())) > 0.04);
    CHECK_FALSE(bool(voices.make(Voice::Commander, "Nobody ever said this")));
}
