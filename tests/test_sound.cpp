// The sound cannot be listened to here, so check what can be measured.
#include <cmath>
#include "doctest.h"
#include "soundscape.hpp"

using namespace salvus;

namespace {

struct Flight {
    Sim sim;
    Autopilot pilot;
    Synth synth;
    Soundscape scape{synth};
    double peak = 0, owed = 0;
    explicit Flight(const std::string& id) : sim(*findScenario(id), 3) {}
    // Fly for `seconds` and give back how loud it was (RMS)
    double hear(double seconds, const Listener& ear, double warp = 1) {
        double sum = 0;
        long count = 0;
        std::vector<float> part(2 * 800);
        for (double t = 0; t < seconds; t += 1 / 60.0) {
            for (owed += warp / 60; owed >= Sim::kStep; owed -= Sim::kStep) { pilot.update(sim); sim.step(); }
            scape.update(sim, pilot, ear, warp, 1 / 60.0);
            synth.render(part.data(), 800);
            for (float v : part) { REQUIRE(std::isfinite(v)); sum += double(v) * v; peak = std::max(peak, double(std::abs(v))); }
            count += long(part.size());
        }
        return std::sqrt(sum / double(count));
    }
    void skip(double until) { while (sim.time() < until) { pilot.update(sim); sim.step(); } }
};
Listener standing(double x, double z) { return {{x, 2, z}, normalize(Vec3{-x, 30, -z}), {0, 1, 0}}; }

}  // namespace

TEST_CASE("a launch is loud, never clips, and arrives late far away") {
    Flight near("nominal"), far("nominal");
    const double before = near.hear(4, standing(7, 27));
    near.skip(8);
    CHECK(near.hear(4, standing(7, 27)) > 5 * before);
    CHECK(near.peak <= 1);
    // 1700 m away the engines are heard five seconds after they light
    const Listener away = standing(0, 1700);
    far.skip(4);
    while (far.sim.events().empty() && far.sim.time() < 10) far.hear(1 / 60.0, away);
    const double quiet = far.hear(3, away);
    far.hear(4, away);
    CHECK(far.hear(3, away) > 3 * quiet);
}

TEST_CASE("space is silent outside, but not on the hull or in the cabin") {
    double loud[3];
    for (int k = 0; k < 3; ++k) {
        Flight f("nominal");
        f.skip(300);                    // the ship's engines are running, far above the air
        REQUIRE(planet::altitude(f.sim.stack()->pos) > 90000);
        double sum = 0;
        for (int i = 0; i < 40; ++i) {
            Listener ear{planet::toGround(f.sim.stack()->pos, f.sim.time()) + Vec3{0, 0, k ? 3.0 : 60.0}};
            ear.onHull = k == 1; ear.inCabin = k == 2;
            sum += f.hear(0.05, ear);
        }
        loud[k] = sum / 40;
    }
    CHECK(loud[0] < 0.004);
    CHECK(loud[1] > 0.02);
    CHECK(loud[2] > 0.01);
}

TEST_CASE("sirens answer a crash at the base, and only a crash") {
    Flight good("nominal"), bad("nominal");
    const Listener ear = standing(200, 300);
    good.hear(12, ear);
    CHECK(good.scape.mix().baseSiren.gain == 0);
    // Knock the engines out just after liftoff
    bad.skip(12);
    Hazard h;
    h.type = HazardType::EngineFailure; h.target = ModuleKind::Booster; h.severity = 1;
    bad.sim.inject(h);
    bool siren = false;
    for (int i = 0; i < 60 && !siren; ++i) { bad.hear(1, ear); siren = bad.scape.mix().baseSiren.gain > 0.1; }
    CHECK(siren);
    CHECK(bad.peak <= 1);
}

TEST_CASE("the cabin alarm sounds in an emergency and stops afterwards") {
    Flight f("meteor-ascent");
    Listener ear;
    ear.inCabin = true;
    auto fly = [&](double s) { ear.pos = planet::toGround(f.sim.crewBody()->pos, f.sim.time()); f.hear(s, ear); return f.scape.mix().alarm; };
    f.skip(60);
    CHECK(fly(0.5) == Alarm::None);
    f.skip(65.5);
    CHECK(fly(0.5) != Alarm::None);
    // The crew got away and came down in the sea: boats with sirens fetch them, and all is calm inside
    while (!f.sim.outcome().finished) f.skip(f.sim.time() + 1);
    REQUIRE(f.sim.outcome().crew == CrewFate::Safe);
    ear.inCabin = false;
    CHECK(fly(20) == Alarm::None);
    CHECK(f.scape.mix().responders[0].gain > 0.05);
}

TEST_CASE("coming home, the ship is heard breaking the sound barrier") {
    Flight f("nominal");
    const Listener ear{planet::kLandingSite + Vec3{-95, 4.5, 150}};
    while (f.pilot.phase() != Phase::Entry || f.sim.stack()->mach > 1.2) f.skip(f.sim.time() + 0.5);
    const double calm = f.hear(1, ear);
    double loudest = 0;
    for (int i = 0; i < 60; ++i) loudest = std::max(loudest, f.hear(0.25, ear));
    CHECK(loudest > 5 * calm);
}

TEST_CASE("a voice is heard over the radio, thinner than on board, and ends") {
    auto speech = std::make_shared<std::vector<float>>(kSampleRate);
    for (size_t i = 0; i < speech->size(); ++i) (*speech)[i] = 0.15f * float(std::sin(2 * kPi * 150 * double(i) / kSampleRate));      // a deep hum: a radio hardly carries it
    auto loud = [&](bool radio, float voice, double from, double to) {
        Synth synth;
        Mix mix;
        mix.voice = voice;
        synth.set(mix);
        std::vector<float> part(2 * kSampleRate / 10);
        for (int i = 0; i < 10; ++i) synth.render(part.data(), kSampleRate / 10);       // the sound opens
        synth.speak({speech, radio, false});
        double sum = 0;
        for (int i = 0; i < 30; ++i) {
            synth.render(part.data(), kSampleRate / 10);
            for (float v : part) { REQUIRE(std::abs(v) <= 1); if (i >= from * 10 && i < to * 10) sum += double(v) * v; }
        }
        return std::sqrt(sum / ((to - from) * 2 * kSampleRate));
    };
    CHECK(loud(false, 1, 0.2, 0.9) > 0.05);
    CHECK(loud(true, 1, 0.2, 0.9) < 0.6 * loud(false, 1, 0.2, 0.9));
    CHECK(loud(false, 0, 0.2, 0.9) < 0.002);
    CHECK(loud(true, 1, 2, 3) < 0.001);
}
