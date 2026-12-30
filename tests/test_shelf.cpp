#include <chrono>
#include "doctest.h"
#include "salvus/shelf.hpp"
#include "salvus/testflight.hpp"

namespace salvus::rocket {
namespace {
TestFlight fly(const Rocket& r, double most = 1500) {
    TestFlight f(r, analyze(r), 1);
    while (f.time() < most && !f.ending().over) f.step();
    return f;
}
void number(Rocket& r) { for (size_t i = 0; i < r.parts.size(); ++i) r.parts[i].id = "p" + std::to_string(i); }
}  // namespace

TEST_CASE("shelf: every engine in the list is on it, and every part can be made and explains itself") {
    for (const Engine& e : engines()) CHECK(item("eng-" + e.id));
    for (const Ware& i : shelf()) {
        CAPTURE(i.id);
        CHECK_FALSE(i.name.empty());
        CHECK(i.say.size() > 10);
        if (i.attach) { Part p = make(Kind::Tank, 3); i.attach(p); CHECK(p.fins.n + p.jets.n > 0); continue; }
        for (double d : {1.0, 3.0, 9.0}) {
            Rocket r;
            r.parts = i.make(d);
            number(r); tidy(r); settle(r, true);
            CHECK(analyze(r).mass > 0);
            CHECK(analyze(r).canStand());
        }
        if (!i.pair) CHECK(itemOf(i.make(3)[0]) == i.id);
    }
}

TEST_CASE("guided: the suggested rocket for every cargo reaches orbit and nothing breaks") {
    for (const Ware& i : shelf()) if (i.shelf == Shelf::Top) {
        const Suggestion s = suggest({i.id});
        CAPTURE(i.id);
        CHECK(s.report.climb.ok);
        CHECK(s.report.breaks < 0);
        CHECK(s.report.steer > 1);
        MESSAGE(i.id << ": " << s.report.mass / 1000 << " t, " << s.wish.nLower << " + " << s.wish.nUpper << " engines, " << s.report.height << " m, " << s.report.notes.size() << " notes" << (s.report.notes.empty() ? "" : ": " + s.report.notes[0].title));
    }
}
TEST_CASE("guided: and flies there") { for (const char* id : {"sat", "cap4"}) { const TestFlight f = fly(suggest({id}).rocket); CAPTURE(id); CAPTURE(f.ending().title); CHECK(f.ending().ok); } }

TEST_CASE("engines that do not fit hang outside, in balance, and cost weight and drag") {
    for (int n = 1; n <= 40; ++n) {
        const double d = 1.3, bay = 3;
        Vec3 sum;
        double least = 99;
        for (int a = 0; a < n; ++a) { sum += seat(n, d, bay, a); for (int b = 0; b < a; ++b) least = std::min(least, length(seat(n, d, bay, a) - seat(n, d, bay, b))); }
        CAPTURE(n);
        CHECK(length(sum) < 1e-6);
        CHECK(least > d * 0.93);
        const int in = under(n, d, bay);
        for (int k = in; k < n; ++k) CHECK(length(seat(n, d, bay, k)) > bay / 2 + d / 2);
    }
    Rocket r = ready("small");
    r.parts.back().n = 7;
    const Report R = analyze(r);
    const Built& o = R.parts.back();
    CHECK(o.outside > 0);
    CHECK(o.wide > o.R * 1.2);
    CHECK(R.canFly());
    CHECK(fly(r).ending().over);
}

TEST_CASE("free build: whatever stands on the pad can be flown, and says what happened") {
    auto end = [](std::vector<Part> v) { Rocket r; r.parts = std::move(v); number(r); settle(r, true); REQUIRE(analyze(r).canStand()); return fly(r, 60).ending(); };
    auto of = [](const char* id) { return item(id)->make(3)[0]; };
    CHECK(end({of("cone")}).title == "Nothing happened");
    CHECK(end({of("cone"), of("tank-lox-M")}).title == "Nothing happened");
    CHECK(end({of("cone"), of("eng-sv-b")}).title == "The engines did not light");
    CHECK(end({of("cone"), of("tank-lox-M"), of("eng-sv-b")}).text.find("no methane") != std::string::npos);
    CHECK(end({of("cone"), of("tank-ch4-M"), of("eng-sv-b")}).text.find("no oxygen") != std::string::npos);
    CHECK(end({of("cone"), of("tank-rp1-M"), of("tank-lox-M"), of("eng-sv-b")}).text.find("holds kerosene") != std::string::npos);
    CHECK(end({of("cone"), of("tank-ch4-M"), of("tank-lox-M"), of("eng-sv-b"), of("tank-lox-M"), of("eng-sv-b")}).title.find("burned through") != std::string::npos);
    Rocket r = ready("small");
    r.parts[5].wall.mat = "7075";
    REQUIRE(analyze(r).canStand());
    CHECK(fly(r, 60).ending().title.find("cracked") != std::string::npos);
}

TEST_CASE("free build: random heaps of parts never stop the flight or the sums") {
    Rng rng(5);
    for (int t = 0; t < 400; ++t) {
        Rocket r;
        const double d = rng.range(1, 8);
        for (int k = 1 + int(rng.range(0, 9)); k > 0; --k) {
            const Ware& i = shelf()[size_t(rng.range(0, double(shelf().size()) - 0.01))];
            if (i.attach) { if (!r.parts.empty() && takes(r.parts.back())) i.attach(r.parts.back()); continue; }
            for (Part& p : i.make(d)) r.parts.push_back(p);
            if (r.parts.back().kind == Kind::Engines) r.parts.back().n = 1 + int(rng.range(0, 30));
        }
        if (r.parts.empty()) continue;
        number(r); tidy(r); settle(r, t % 2 == 0);
        const Report R = analyze(r);
        CAPTURE(write(r));
        REQUIRE(R.canStand());
        CHECK(std::isfinite(R.mass));
        const TestFlight f = fly(r, 900);
        for (const Body& b : f.bodies()) CHECK(std::isfinite(length(b.pos)));
        CHECK((f.ending().over || f.time() >= 899));
    }
}

TEST_CASE("changing the fuel of a stage keeps its weight and its mixture") {
    Rocket r = ready("small");
    const double before = analyze(r).stages[0].prop;
    r.parts.back().engine = "sv-b";
    refuel(r, 1, engineOf(r.parts.back()));
    const Report R = analyze(r);
    CHECK(R.stages[0].prop == doctest::Approx(before).epsilon(0.03));
    CHECK(R.stages[0].wrong < 1);
    CHECK(R.stages[0].use > 0.97 * R.stages[0].prop);
}

}  // namespace salvus::rocket
