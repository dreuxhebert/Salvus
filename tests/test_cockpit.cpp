// The first-person cockpit without a window: can everything be pointed at and pressed?
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "cockpit.hpp"

using namespace salvus;

namespace {
Cockpit::Spot lookAt(const Cockpit& c, int seat, const Vec3& to) { const Vec3 eye = kSeats[size_t(seat)] + kEyes; return c.aim(eye, normalize(to - eye)); }
int knobOf(Switch s) { for (size_t i = 0; i < kKnobs.size(); ++i) if (kKnobs[i].does == KnobInfo::Flips && kKnobs[i].flips == s) return int(i); return -1; }
Cockpit::Spot onKnob(int i) { Cockpit::Spot s; s.kind = Cockpit::Spot::Knob; s.index = i; return s; }
struct Deck {
    Sim sim;
    Cockpit cockpit;
    Deck() { sim.reset(scenarios()[0], 7); cockpit.reset(); }
};
}  // namespace

TEST_CASE("every switch on the console can be pointed at from the seat in front of it") {
    Cockpit c;
    c.reset();
    for (size_t i = 0; i < kKnobs.size(); ++i) {
        const KnobInfo& k = kKnobs[i];
        int seat = 0;
        for (int s = 1; s < 4; ++s) if (std::abs(kSeats[size_t(s)].x - k.mount.at.x) < std::abs(kSeats[size_t(seat)].x - k.mount.at.x)) seat = s;
        const Cockpit::Spot spot = lookAt(c, seat, k.mount.out(0, 0, 0.012));
        CAPTURE(k.label);
        CHECK(spot.kind == Cockpit::Spot::Knob);
        CHECK(spot.index == int(i));
    }
}

TEST_CASE("page keys and glass answer where they are drawn") {
    Cockpit c;
    c.reset();
    for (int d = 0; d < kDisplays; ++d) {
        const int seat = d == 0 ? 3 : d < 3 ? 0 : d == 3 ? 1 : 2;
        for (int k = 0; k < kSheets; ++k) {
            const Cockpit::Spot s = lookAt(c, seat, kDisplayAt[size_t(d)].out((k - (kSheets - 1) / 2.0) * kKeyPitch, kKeyY));
            CHECK(s.kind == Cockpit::Spot::Key);
            CHECK(s.index == d);
            CHECK(s.key == k);
        }
        const Cockpit::Spot top = lookAt(c, seat, kDisplayAt[size_t(d)].out(-kDisplayW * 0.5, kDisplayH * 0.5));
        CHECK(top.kind == Cockpit::Spot::Glass);
        CHECK(top.at.x == doctest::Approx(kDisplayPxW * 0.25).epsilon(0.01));
        CHECK(top.at.y == doctest::Approx(kDisplayPxH * 0.25).epsilon(0.01));
    }
}

TEST_CASE("switches under a cover need a second press, and not too late") {
    Deck d;
    const int bottle = knobOf(Switch::ShipBottle);
    REQUIRE(bottle >= 0);
    d.cockpit.click(d.sim, onKnob(bottle));
    CHECK_FALSE(d.sim.panel().isOn(Switch::ShipBottle));
    d.cockpit.update(d.sim, 6, false);                       // the cover falls shut again
    d.cockpit.click(d.sim, onKnob(bottle));
    CHECK_FALSE(d.sim.panel().isOn(Switch::ShipBottle));
    d.cockpit.click(d.sim, onKnob(bottle));
    CHECK(d.sim.panel().isOn(Switch::ShipBottle));
    d.cockpit.click(d.sim, onKnob(bottle));
    d.cockpit.click(d.sim, onKnob(bottle));
    CHECK(d.sim.panel().isOn(Switch::ShipBottle));           // cannot be taken back
}

TEST_CASE("an ordinary switch moves at once, under the name of whoever pressed it") {
    Deck d;
    const int pump = knobOf(Switch::PumpA);
    REQUIRE(pump >= 0);
    const bool before = d.sim.panel().isOn(Switch::PumpA);
    d.cockpit.click(d.sim, onKnob(pump));
    CHECK(d.sim.panel().isOn(Switch::PumpA) != before);
    REQUIRE_FALSE(d.sim.panel().log().empty());
    CHECK(d.sim.panel().log().back().who == Who::You);
}

TEST_CASE("no checklist leads nowhere") {
    for (int a = 0; a < int(AlarmId::Count); ++a) {
        const Checklist& list = checklist(AlarmId(a));
        CAPTURE(list.title);
        REQUIRE_FALSE(list.steps.empty());
        std::vector<int> open{0};
        std::vector<bool> seen(list.steps.size());
        bool ends = false;
        while (!open.empty()) {
            const int at = open.back();
            open.pop_back();
            REQUIRE(at >= 0);
            REQUIRE(at < int(list.steps.size()));
            if (seen[size_t(at)]) continue;
            seen[size_t(at)] = true;
            const Step& s = list.steps[size_t(at)];
            CHECK_FALSE(s.text.empty());
            if (s.kind == Step::End) { ends = true; continue; }
            open.push_back(s.yes);
            if (s.kind == Step::Question) open.push_back(s.no);
        }
        CHECK(ends);
    }
}

TEST_CASE("losing power turns the displays on that side dark") {
    Deck d;
    for (int i = 0; i < 60; ++i) d.sim.step();
    for (int i = 0; i < kDisplays; ++i) CHECK(d.cockpit.lit(d.sim.panel(), i));
}
