// The rocket builder: weights against the real Saturn V, walls, the file, and flights of sane and of wild designs.
#include "doctest.h"
#include <algorithm>
#include "salvus/planet.hpp"
#include "salvus/testflight.hpp"

namespace salvus::rocket {

namespace {
Part& part(Rocket& r, const char* id) { for (Part& p : r.parts) if (p.id == id) return p; FAIL("no such part"); return r.parts[0]; }
bool has(const Report& R, const char* words) { for (const Note& n : R.notes) if ((n.title + " " + n.text).find(words) != std::string::npos) return true; return false; }
TestFlight fly(const Rocket& r, double most = 1500, uint64_t seed = 1) {
    const Report R = analyze(r);
    REQUIRE(R.canFly());
    TestFlight f(r, R, seed);
    while (f.time() < most && !f.ending().over) f.step();
    return f;
}
}  // namespace

TEST_CASE("builder: the Saturn V comes out as heavy as the real one") {
    const Report R = analyze(workedOut(ready("saturn")));      // our own estimate, not the published weights
    REQUIRE(R.stages.size() == 3);
    CHECK(R.stages[0].dry == doctest::Approx(136131).epsilon(0.07));     // S-IC with its interstage, kg
    CHECK(R.height == doctest::Approx(110.6).epsilon(0.02));
    CHECK(R.climb.ok);
    CHECK(R.climb.maxQ == doctest::Approx(35200).epsilon(0.08));         // Apollo 11: 35.2 kPa at 83 s
    CHECK(R.climb.tQ == doctest::Approx(83).epsilon(0.05));
    CHECK(R.climb.drops[0].t == doctest::Approx(162).epsilon(0.05));     // S-IC cutoff at 161.6 s
    CHECK(R.breaks < 0);
}

TEST_CASE("builder: empty weights of real stages stay as close as they are") {
    // How far off each may be is what was reached, rounded up. It says how good the formulas are, not how good they should be
    const std::vector<std::pair<std::string, double>> loose{{"Atlas V first", 0.18}, {"Delta IV first", 0.19}, {"Antares", 0.24}, {"Angara", 0.14}, {"Zenit second", 0.26}, {"Centaur", 0.17}};
    double sum = 0;
    int fair = 0;
    for (const RealStage& s : realStages()) {
        double most = 0.09;
        for (const auto& [name, off] : loose) if (s.name.find(name) != std::string::npos) most = off;
        const Report R = analyze(s.rocket);
        const double off = emptyWeight(s, R) / s.kg - 1;
        CAPTURE(s.name);
        CHECK(std::abs(off) < most);
        CHECK(R.breaks < 0);
        CHECK(R.loads[0].size() > 100);          // it really flew, so the walls were sized for a climb
        if (!s.tuned) { sum += std::abs(off); ++fair; }
    }
    CHECK(fair == 5);
    CHECK(sum / fair < 0.09);
}

TEST_CASE("builder: a piece of a real rocket weighs what was published, until somebody changes it") {
    auto empty = [](const Report& R, size_t from, size_t n) {
        double kg = 0;
        for (size_t i = from; i < from + n; ++i) for (const Item& it : R.parts[i].items) if (!it.cargo) kg += it.kg;
        return kg;
    };
    std::vector<std::string> seen;
    for (const RealPart& q : realParts()) {
        CAPTURE(q.id);
        CHECK(std::find(seen.begin(), seen.end(), q.id) == seen.end());
        seen.push_back(q.id);
        CHECK(std::string(q.url).rfind("https://", 0) == 0);
        CHECK(q.low <= q.kg); CHECK(q.kg <= q.high);
        // Twice in a row, under a nose, saved and opened again
        Rocket r, back;
        std::string error;
        r.parts.push_back(make(Kind::Nose, q.parts[0].d));
        REQUIRE(addReal(r, 1, q.id) == q.parts.size());
        REQUIRE(addReal(r, 1, q.id) == q.parts.size());
        tidy(r);
        REQUIRE(read(write(r), back, error));
        for (size_t i = 1; i < r.parts.size(); ++i) CHECK(back.parts[i] == r.parts[i]);
        const size_t n = q.parts.size();
        const bool alone = q.what == RealPart::Fairing || q.what == RealPart::Between;     // computers may ride along in these
        Report R = analyze(back);
        for (size_t i = 1; i <= 2 * n; ++i) { CHECK(R.parts[i].real == &q); CHECK(R.parts[i].published); }
        if (!alone) { CHECK(empty(R, 1, n) == doctest::Approx(q.kg)); CHECK(empty(R, 1 + n, n) == doctest::Approx(q.kg)); }
        CHECK(weightNote(R.parts[1]).rfind("Published", 0) == 0);
        // A thicker wall: that copy is an estimate now, the other one is not. Undone, it is real again
        const Rocket was = back;
        back.parts[1].wall.t += 0.5;
        R = analyze(back);
        for (size_t i = 1; i <= n; ++i) CHECK(!R.parts[i].published);
        CHECK(R.parts[1 + n].published);
        CHECK(weightNote(R.parts[1]).rfind("Estimate", 0) == 0);
        CHECK(analyze(was).parts[1].published);
        // One part gone
        if (n > 1) { back = was; back.parts.erase(back.parts.begin() + 1); CHECK(!analyze(back).parts[1].published); }
    }
}

TEST_CASE("builder: cargo, fuel and names leave a published weight alone, and so does finding the lightest walls") {
    Rocket r = ready("atlas");
    const RealPart& nose = *realPart("atlas-v-fairing");
    const double dry = analyze(r).dry;
    r.parts[0].cargo += 500; r.parts[0].name = "My cargo";
    for (Part& p : r.parts) if (p.kind == Kind::Tank) p.fill = 90;
    const Report R = analyze(r);
    for (const Built& o : R.parts) CHECK(o.published);
    CHECK(R.dry == doctest::Approx(dry + 500));
    CHECK(R.parts[0].dry == doctest::Approx(nose.kg + r.parts[0].cargo));
    CHECK(lightest(r).parts == r.parts);
    CHECK(!analyze(workedOut(r)).parts[0].published);
    Rocket odd = r;
    odd.parts[1].real = "no-such-piece";
    CHECK(analyze(odd).parts[1].real == nullptr);
    CHECK(addReal(odd, 0, "no-such-piece") == 0);
}

TEST_CASE("builder: pressure lets a steel balloon tank be paper thin, as on the Centaur") {
    for (const RealStage& s : realStages()) if (s.name == "Centaur D-1T") {
        const Wall& w = s.rocket.parts[2].wall;
        CHECK(w.t == doctest::Approx(0.36).epsilon(0.2));                 // the real one: 0.014 inch
        Rocket flat = s.rocket;
        flat.parts[2].p = 1;                                              // as much pressure inside as outside
        CHECK(analyze(flat).breaks == 2);
    }
}

TEST_CASE("builder: engines worked out from equations match real ones") {
    struct { const char* id; double bar; } real[] = {{"rd191", 258}, {"f1", 70}, {"be4", 140}, {"rs25", 206}, {"j2", 52.6}};
    for (const auto& k : real) for (const Engine& e : engines()) if (e.id == k.id) {
        Part p = make(Kind::Engines, 4);
        p.engine = "custom"; p.own = {e.fuel, false, k.bar, e.ratio, 200, e.mix, {}};
        CAPTURE(k.id);
        CHECK(engineOf(p).isp == doctest::Approx(e.isp).epsilon(0.06));
    }
}

TEST_CASE("builder: every ready-made rocket is sound and reaches orbit, also when really flown") {
    for (const Ready& k : readyMade()) {
        const Rocket r = ready(k.id);
        const Report R = analyze(r);
        CAPTURE(k.id);
        CHECK(R.state != Report::Stop);
        CHECK(R.climb.ok);
        const TestFlight f = fly(r);
        CHECK(f.ending().ok);
        CHECK(f.stage() == int(R.climb.drops.size()));
        CHECK(f.clock() == doctest::Approx(R.climb.t).epsilon(0.03));    // the quick calculation and the full flight agree
        const Rocket light = lightest(r);
        CHECK(analyze(light).dry <= R.dry * 1.01);
        for (const Built& o : analyze(light).parts) for (const Check& c : o.checks) if (c.what == Check::Burst || c.what == Check::Crush) CHECK(c.ratio > 0.99);
    }
}

TEST_CASE("builder: the file survives a round trip, and nonsense does no harm") {
    std::string error;
    for (const Ready& k : readyMade()) {
        Rocket r = ready(k.id), back;
        r.parts[1].jets = {20, "r4d", false, 300};
        r.name = "Quote \" and \\ and \xc3\xa9";
        REQUIRE(read(write(r), back, error));
        CHECK(same(r, back));
        CHECK(back.name == r.name);
        CHECK(analyze(r).mass == doctest::Approx(analyze(back).mass).epsilon(1e-9));
    }
    Rocket r;
    for (const char* bad : {"", "{", "[1,2", "{\"parts\": 3}", "{\"parts\": [{\"type\": \"wheel\"}]}", "{\"parts\": [{}]} x", "{\"a\": \"\\u12", "nul", "{\"parts\":[1e999]}"}) { CHECK_FALSE(read(bad, r, error)); CHECK_FALSE(error.empty()); }
    std::string deep(100000, '[');
    CHECK_FALSE(read(deep, r, error));
    // Numbers far out of range are pulled back to what the formulas can work with
    REQUIRE(read("{\"parts\": [{\"type\":\"nose\",\"d\":-5,\"L\":1e30},{\"type\":\"tank\",\"fluid\":\"beer\",\"d\":0,\"p\":-3,\"wall\":{\"mat\":\"cheese\",\"t\":0}},{\"type\":\"engines\",\"n\":1e9,\"engine\":\"custom\",\"custom\":{\"pc\":0,\"eps\":0}}]}", r, error));
    const Report R = analyze(r);
    CHECK(std::isfinite(R.mass));
    CHECK(std::isfinite(analyze(lightest(r)).mass));
    CHECK(analyze(Rocket{}).notes.size() == 1);
}

TEST_CASE("builder: a wall that is too thin breaks where the calculation says, and the escape engines save the crew") {
    Rocket r = ready("salvus");
    part(r, "p8").wall.t *= 0.6;
    part(r, "p8").wall.skirt *= 0.5;
    const Report R = analyze(r);
    REQUIRE(R.breaks == 7);
    CHECK(has(R, "Booster oxygen tank would crumple"));
    TestFlight f(r, R);
    while (f.time() < 2000 && !(f.ending().over && f.steered() >= 0 && f.bodies()[size_t(f.steered())].atRest())) f.step();
    CHECK_FALSE(f.ending().ok);
    CHECK(f.ending().part == 7);
    CHECK(f.ending().crew.find("safe") != std::string::npos);
    // The button in the builder repairs it
    for (int k = 0; k < 3; ++k) { const Report now = analyze(r); for (const Note& n : now.notes) if (n.fix.what == Fix::Size) { apply(r, n); break; } }
    CHECK(analyze(r).breaks < 0);
    CHECK(fly(r).ending().ok);
}

TEST_CASE("builder: too few engines never leave the pad, and the note knows how many it takes") {
    Rocket r = ready("salvus");
    part(r, "p9").n = 5;
    Report R = analyze(r);
    REQUIRE(R.canFly());
    CHECK(R.climb.noLift);
    CHECK(fly(r, 60).ending().title == "It never leaves the pad");
    REQUIRE(R.notes[0].fix.what == Fix::MoreEngines);
    CHECK(apply(r, R.notes[0]));
    CHECK_FALSE(analyze(r).climb.noLift);
}

TEST_CASE("builder: anything goes. Twenty engines, twenty thrusters, a hundred small engines") {
    // Twenty do not fit under a six metre rocket. They go outside on brackets, and it can widen the bay
    Rocket r = ready("salvus");
    part(r, "p9").n = 20;
    part(r, "p9").d = 6;
    Report R = analyze(r);
    if (R.parts[8].fitNeed > 6) {
        CHECK(R.canFly());
        CHECK(R.parts[8].outside > 0);
        const Note* wider = nullptr;
        for (const Note& n : R.notes) if (n.fix.what == Fix::Widen) wider = &n;
        REQUIRE(wider);
        CHECK(apply(r, Note(*wider)));
        R = analyze(r);
        CHECK(R.parts[8].outside == 0);
    }
    CHECK(R.canFly());
    // They push so hard that the walls made for nine give way. Stronger walls, and it flies
    CHECK(R.breaks >= 0);
    CHECK_FALSE(fly(r).ending().ok);
    r = lightest(r);
    for (int k = 0; k < 6; ++k) { const Report now = analyze(r); bool done = true; for (const Note& n : now.notes) if (n.fix.what == Fix::Cork || n.fix.what == Fix::Size) { apply(r, n); done = false; break; } if (done) break; }
    CHECK(analyze(r).breaks < 0);
    CHECK(fly(r).ending().ok);

    // Twenty steering thrusters only cost their weight, and the engines carry it
    Rocket t = ready("salvus");
    const double before = analyze(t).mass;
    part(t, "p2").jets = {20, "r4d", false, 500};
    CHECK(analyze(t).mass > before + 500 + 20 * 4.3);
    CHECK(analyze(t).mass < before + 1000);
    CHECK(fly(t).ending().ok);
    // Twenty big ones pointing down do lift with it
    Rocket d = ready("salvus");
    const double push = analyze(d).stages[0].twr;
    part(d, "p9").jets = {20, "ar40", true, 4000};
    CHECK(analyze(d).stages[0].twr > push);

    Rocket h = ready("salvus");
    Part& bay = part(h, "p9");
    bay.n = 120; bay.engine = "custom"; bay.own = {Fluid::Methane, false, 200, 20, 60, 3.6, {}}; bay.d = 12;
    const Report H = analyze(h);
    CHECK(H.stages[0].count == 120);
    if (H.canFly()) CHECK(fly(h).ending().over);
}

TEST_CASE("builder: nozzles never overlap where the builder says they fit") {
    for (int n = 1; n <= 60; ++n) {
        Rocket r = ready("salvus");
        Part& p = part(r, "p9");
        p.n = n;
        p.d = std::ceil(analyze(r).parts[8].fitNeed * 10) / 10;
        const double nozzle = engineOf(p).d;
        double least = 99;
        for (int a = 0; a < n; ++a) for (int b = 0; b < a; ++b) least = std::min(least, length(seat(n, nozzle, p.d, a) - seat(n, nozzle, p.d, b)));
        CAPTURE(n);
        CHECK(least > nozzle * 0.93);
    }
}

TEST_CASE("builder: big fins at the nose turn it around, fins at the tail do not") {
    Rocket r = ready("small");
    r.parts[0].fins = {4, 5, 5, 5, 60, "2219"};
    for (Part& p : r.parts) { p.wall.t *= 4; p.wall.skirt *= 4; }
    const Report R = analyze(r);
    CHECK(R.steer < 1);
    CHECK(has(R, "barely steer"));
    const TestFlight f = fly(r);
    CHECK_FALSE(f.ending().ok);
}

TEST_CASE("builder: a dropped stage starts right where it was, and never flies through the rocket") {
    const Rocket r = ready("salvus");
    const Report R = analyze(r);
    TestFlight f(r, R, 1);
    while (f.bodies().size() < 2 && f.time() < 600) f.step();
    REQUIRE(f.bodies().size() == 2);
    double before = 0;
    for (int i = 0; i < 300; ++i, f.step()) {
        const Body &ship = f.bodies()[0], &stage = f.bodies()[1];
        const double y = ship.rot.unrotate(stage.pos - ship.pos).y;
        if (i == 0) CHECK(y == doctest::Approx(R.parts[size_t(f.pieces()[1].last)].y0 + stage.cg - R.parts[size_t(f.pieces()[0].last)].y0 - ship.cg).epsilon(0.01));
        else CHECK(y < before + 0.01);
        before = y;
    }
}

TEST_CASE("builder: the same flight twice is the same flight") {
    const TestFlight a = fly(ready("small"), 1500, 5), b = fly(ready("small"), 1500, 5);
    CHECK(a.time() == b.time());
    CHECK(length(a.bodies()[0].pos - b.bodies()[0].pos) == 0);
}

}  // namespace salvus::rocket

// ---- Branches: stacks that hang beside the main one ----

namespace salvus::rocket {
namespace {
// A small stack that can push itself: tanks and engines in the main rocket's own style
Branch booster(const Rocket& r, std::vector<double> angles) {
    Branch b;
    b.id = "b1"; b.on = r.parts.back().id; b.angles = std::move(angles);
    Part nose = make(Kind::Nose, 3), fuel = make(Kind::Tank, 3, Fluid::Methane), ox = make(Kind::Tank, 3, Fluid::Oxygen), engine = make(Kind::Engines, 3);
    nose.cargo = 0; fuel.L = 3; ox.L = 4; engine.engine = "sv-b"; engine.n = 1;
    b.parts = {nose, fuel, ox, engine};
    return b;
}
}  // namespace

TEST_CASE("branches: the file keeps them, and old files stay as they were") {
    Rocket r = ready("salvus");
    CHECK(write(r).find("branches") == std::string::npos);
    CHECK(write(r).find("salvus-rocket/1") != std::string::npos);
    Branch b = booster(r, {0, 77, 180});
    b.at = 0.25; b.lean = 3; b.drop = Branch::Time; b.dropT = 60; b.feed = true;
    r.branches = {b};
    tidy(r);
    Rocket back;
    std::string error;
    REQUIRE(read(write(r), back, error));
    CHECK(write(r).find("salvus-rocket/2") != std::string::npos);
    CHECK(same(r, back));
    REQUIRE(back.branches.size() == 1);
}

TEST_CASE("branches: nothing can hang on itself or on nothing") {
    Rocket r = ready("salvus");
    Branch a = booster(r, {0}), b = booster(r, {0});
    tidy(r);
    a.on = "b2-1"; b.id = "b2"; b.on = "nowhere";
    r.branches = {a, b};
    tidy(r);
    CHECK(r.branches[0].on == r.parts.back().id);
    CHECK(r.branches[1].on == r.parts.back().id);
    std::vector<std::string> ids;
    for (const Part& p : r.parts) ids.push_back(p.id);
    for (const Branch& q : r.branches) for (const Part& p : q.parts) ids.push_back(p.id);
    std::sort(ids.begin(), ids.end());
    CHECK(std::adjacent_find(ids.begin(), ids.end()) == ids.end());
}

TEST_CASE("branches: weight and balance point") {
    Rocket r = ready("salvus");
    const Report plain = analyze(r);
    CHECK(length(Vec3{plain.balance.x, 0, plain.balance.z}) < 1e-9);
    r.branches = {booster(r, {0, 180})};
    tidy(r);
    const Report two = analyze(r);
    CHECK(two.mass == doctest::Approx(plain.mass + 2 * two.branches[0].kg()));
    CHECK(std::abs(two.balance.x) < 1e-6);
    CHECK(two.balance.y < plain.balance.y);                    // heavy things low down
    r.branches[0].angles = {0};
    const Report one = analyze(r);
    const double away = 3 + 0.3 + 1.5;                         // both radii and the gap
    CHECK(one.balance.x == doctest::Approx(away * one.branches[0].kg() / one.mass).epsilon(1e-6));
    // A branch on a branch comes along with every copy
    r.branches[0].angles = {0, 120, 240};
    Branch pod = booster(r, {0, 180});
    pod.id = "pod"; pod.on = r.branches[0].parts[1].id;
    r.branches.push_back(pod);
    tidy(r);
    CHECK(analyze(r).branches[1].seats.size() == 6);
}

TEST_CASE("branches: side boosters lift more, drop when empty, and tanks can feed the core") {
    Rocket r = ready("salvus");
    const Report plain = analyze(r);
    r.branches = {booster(r, {0, 180})};
    tidy(r);
    const Report boosted = analyze(r);
    REQUIRE(boosted.climb.any);
    CHECK(boosted.climb.ok);
    CHECK(boosted.climb.left > plain.climb.left);              // more fuel spare in orbit
    REQUIRE(boosted.climb.gone.size() == 1);
    CHECK(boosted.climb.gone[0] > 20);
    CHECK(boosted.climb.gone[0] < boosted.climb.drops[0].t);
    // What stands on the pad, minus everything burnt and dropped, is what arrives: nothing appears or vanishes
    for (size_t i = 1; i < boosted.climb.track.size(); ++i) CHECK(boosted.climb.track[i].m <= boosted.climb.track[i - 1].m + 1e-6);
    const Moment &end = boosted.climb.track.back(), &endPlain = plain.climb.track.back();
    CHECK(end.stage == endPlain.stage);
    CHECK(end.m + end.used == doctest::Approx(endPlain.m + endPlain.used).epsilon(1e-3));
    // The same boosters that never let go have to be carried until the stage drops
    r.branches[0].drop = Branch::Never;
    CHECK(analyze(r).climb.left < boosted.climb.left);
    // Tanks without an engine burn only if they may feed the core
    r.branches[0].drop = Branch::Empty;
    r.branches[0].parts.pop_back();
    tidy(r);
    CHECK(analyze(r).branches[0].use == 0);
    CHECK(analyze(r).climb.gone[0] == doctest::Approx(analyze(r).climb.drops[0].t).epsilon(0.02));
    r.branches[0].feed = true;
    const Report fed = analyze(r);
    CHECK(fed.branches[0].use > 1000);
    CHECK(fed.climb.gone[0] > 0);
    CHECK(fed.climb.gone[0] < fed.climb.drops[0].t);
}

TEST_CASE("branches: one side only tips it over, and thin struts tear") {
    Rocket r = ready("salvus");
    r.branches = {booster(r, {0, 180})};
    tidy(r);
    const Report even = analyze(r);
    CHECK(even.tip < 1e-6);
    CHECK_FALSE(has(even, "tips over"));
    r.branches[0].angles = {0, 120, 240};
    CHECK(analyze(r).tip < 1e-6);
    // A heavy load on one side: the balance point leaves the middle by more than the engines can lean
    r.branches[0].angles = {0};
    r.branches[0].drop = Branch::Never;
    r.branches[0].gap = 8;
    r.branches[0].parts.pop_back();
    r.branches[0].parts[1].L = r.branches[0].parts[2].L = 20;
    const Report odd = analyze(r);
    CHECK(odd.tip > 1);
    CHECK(has(odd, "tips over"));
    CHECK(odd.state == Report::Stop);
    // Half the metal, twice the stress
    r = ready("salvus");
    r.branches = {booster(r, {0, 180})};
    tidy(r);
    const double before = analyze(r).branches[0].strut;
    r.branches[0].join.area /= 2;
    CHECK(analyze(r).branches[0].strut == doctest::Approx(2 * before).epsilon(0.02));
    r.branches[0].join.area = 0.1;
    CHECK(has(analyze(r), "tears off"));
}

TEST_CASE("branches: their own walls have to hold too") {
    Rocket r = ready("salvus");
    r.branches = {booster(r, {0, 180})};
    tidy(r);
    for (Part& p : r.branches[0].parts) p.wall.t = 0.2;
    const Report thin = analyze(r);
    CHECK(thin.branches[0].built.breaks >= 0);
    CHECK(has(thin, "On Side booster"));
    const Rocket good = lightest(r);                                     // and the builder can size them like all others
    const Report R = analyze(good);
    CHECK(R.branches[0].built.breaks < 0);
    for (const Built& o : R.branches[0].built.parts) for (const Check& c : o.checks) CHECK(c.ratio > 0.97);
}

namespace {
size_t dropped(const TestFlight& f, const char* words) { size_t n = 0; for (const Event& e : f.events()) n += e.text.find(words) != std::string::npos; return n; }
}

TEST_CASE("branches: a test flight with side boosters") {
    Rocket r = ready("salvus");
    r.branches = {booster(r, {0, 180})};
    tidy(r);
    r = lightest(r);
    const Report R = analyze(r);
    const TestFlight f = fly(r);
    INFO(f.ending().title, " ", f.ending().text);
    CHECK(f.ending().ok);
    CHECK(dropped(f, "Side booster drops") == 2);
    for (const Event& e : f.events()) if (e.text == "Side booster drops") CHECK(e.time - TestFlight::kCountdown == doctest::Approx(R.climb.gone[0]).epsilon(0.08));
    CHECK(f.pieces().size() == 4);                                        // both boosters, the first stage, and what is in orbit
}

TEST_CASE("branches: nothing jumps when a booster lets go") {
    Rocket r = ready("salvus");
    r.branches = {booster(r, {0})};                                       // one side only, so the balance point moves
    r.branches[0].drop = Branch::Time; r.branches[0].dropT = 15;
    tidy(r);
    r = lightest(r);
    TestFlight f(r, analyze(r), 1);
    auto nose = [&] { const Body& b = f.bodies()[0]; return b.pos + b.rot.rotate(Vec3{0, 40 - b.cg, 0} - f.pieces()[0].off); };
    Vec3 was = nose();
    while (f.clock() < 17 && !f.ending().over) {
        f.step();
        const Vec3 now = nose();
        CHECK(length(now - was - f.bodies()[0].vel * TestFlight::kStep) < 0.3);
        was = now;
    }
    CHECK(f.pieces().size() == 2);
}

TEST_CASE("branches: weak struts tear in flight, and wild designs do not crash the program") {
    Rocket r = ready("salvus");
    r.branches = {booster(r, {0, 180})};
    r.branches[0].join.area = 0.3; r.branches[0].join.n = 1;
    tidy(r);
    const TestFlight weak = fly(r);
    CHECK_FALSE(weak.ending().ok);
    CHECK(dropped(weak, "tears off") >= 1);
    uint32_t dice = 5;
    auto roll = [&] { dice = dice * 1664525u + 1013904223u; return (dice >> 8) / double(1 << 24); };
    for (int k = 0; k < 12; ++k) {
        r = ready("small");
        for (int n = 0; n < 3; ++n) {
            std::vector<double> angles;
            for (int z = 0; z <= int(roll() * 4); ++z) angles.push_back(roll() * 360);
            Branch b = booster(r, angles);
            b.id = "b" + std::to_string(n); b.on = r.parts[size_t(roll() * double(r.parts.size()))].id; b.at = roll(); b.lean = roll() * 180 - 90; b.gap = roll() * 3;
            b.feed = roll() < 0.4; b.drop = Branch::When(int(roll() * 3)); b.dropT = roll() * 100; b.join.area = roll() * 60;
            while (b.parts.size() > 1 && roll() < 0.4) b.parts.erase(b.parts.begin() + long(roll() * double(b.parts.size())));
            r.branches.push_back(b);
        }
        tidy(r);
        const Report R = analyze(r);
        TestFlight f(r, R, uint64_t(k + 1));
        for (int z = 0; z < 6000; ++z) f.step();
        for (const Body& b : f.bodies()) { REQUIRE(std::isfinite(b.pos.x + b.pos.y + b.pos.z)); REQUIRE(std::isfinite(b.spin.x)); REQUIRE(b.mass > 0); }
    }
}

// ---- Engines designed from the inside ----

namespace {
// The Space Shuttle's engine at 109 %. Sizes: JPC2012_b (iris.uniroma1.it) and NTRS 19730023075
OwnEngine shuttle() {
    OwnEngine e;
    e.fuel = Fluid::Hydrogen; e.pc = 225.9; e.ratio = 69; e.throat = 261.75; e.mix = 6.03;
    auto& in = e.inside;
    in.on = true; in.cycle = OwnEngine::Staged; in.lstar = 0.9; in.contraction = 2.96; in.channels = 390; in.width = 1.02; in.depth = 2.64; in.wall = 0.71;
    in.coolShare = 20; in.coolTo = 5; in.rpm = 28000; in.kPump = 0.75; in.helper = true;
    return e;
}
}  // namespace

TEST_CASE("engine inside: the Shuttle engine comes out like the real one") {
    const InsideReport o = lookInside(shuttle(), 3);
    CHECK(o.throatHeat == doctest::Approx(160e6).epsilon(0.1));          // W/m2
    CHECK(o.coolDrop > 60);                                              // bar, published 66 to 88, ours is somewhat high
    CHECK(o.coolDrop < 115);
    CHECK(o.wallT > 850);                                                // K, published 850 to 1030
    CHECK(o.wallT < 1050);
    CHECK(o.engine.isp == doctest::Approx(452.3).epsilon(0.02));
    CHECK(o.engine.vac == doctest::Approx(2279000).epsilon(0.05));
    CHECK(o.engine.mass == doctest::Approx(3177).epsilon(0.25));
    CHECK(o.fed);
    for (const Note& n : o.wrong) CHECK_MESSAGE(!n.stop, n.title);
}

TEST_CASE("engine inside: the RL10 and the F-1 stay whole, like the real ones") {
    // RL10A-3-3A: tubes, throat, wall and what the jacket does from NTRS 19970010379. How deep the tubes are is not published
    OwnEngine e;
    e.fuel = Fluid::Hydrogen; e.pc = 32.7; e.ratio = 61; e.throat = 125.5; e.mix = 5;
    auto& in = e.inside;
    in.on = in.tubes = true; in.cycle = OwnEngine::Expander; in.lstar = 0.95; in.contraction = 4.31; in.channels = 180; in.width = 1.53; in.depth = 3; in.wall = 0.33;
    in.liner = "steel"; in.coolTo = 61; in.rpm = 13000;
    const InsideReport small = lookInside(e, 3);
    CHECK(small.heat == doctest::Approx(8.43e6).epsilon(0.2));            // 7994 BTU/s
    CHECK(small.coolDrop == doctest::Approx(16.7).epsilon(0.2));          // 242 psi
    CHECK(small.coolantOut - 50 == doctest::Approx(191).epsilon(0.2));    // warms by 344 R
    CHECK(small.wallT < 1100);                                            // 1042 K predicted at start
    for (const Note& n : small.wrong) CHECK_MESSAGE(!n.stop, n.title);
    // F-1: 178 tubes, 70 % of the fuel, down one tube and up the next (enginehistory.org RPE08.12). Tube depth and film are our guess
    OwnEngine f;
    f.fuel = Fluid::Kerosene; f.pc = 68; f.ratio = 16; f.throat = 889; f.mix = 2.27;
    auto& big = f.inside;
    big.on = big.tubes = true; big.lstar = 1.22; big.contraction = 1.3; big.channels = 178; big.width = 14.8; big.depth = 16; big.wall = 0.46; big.liner = "in718";
    big.coolShare = 70; big.coolTo = 10; big.passes = 2; big.rpm = 5500; big.film = 3;
    const InsideReport one = lookInside(f, 4);
    CHECK(one.throatHeat == doctest::Approx(16.3e6).epsilon(0.15));       // 10 BTU/in2 s, DTIC ADA410860
    CHECK(one.engine.vac == doctest::Approx(7770000).epsilon(0.05));
    CHECK(one.engine.isp == doctest::Approx(304).epsilon(0.03));
    for (const Note& n : one.wrong) CHECK_MESSAGE(!n.stop, n.title);
}

TEST_CASE("engine inside: bad choices fail for their own reason") {
    auto fails = [](const OwnEngine& e, const char* words, double bar = 3) { for (const Note& n : lookInside(e, bar).wrong) if (n.title.find(words) != std::string::npos) return true; return false; };
    OwnEngine e = shuttle();
    e.inside.cooled = false;                  CHECK(fails(e, "melts"));
    e = shuttle(); e.inside.liner = "in718";  CHECK(fails(e, "melts"));              // strong, but it does not let the heat through
    e = shuttle(); e.inside.channels = 900;   CHECK(fails(e, "do not fit"));
    e = shuttle(); e.inside.width = 1.7; e.inside.wall = 0.3;      CHECK(fails(e, "tears over"));
    e = shuttle(); e.inside.helper = false;   CHECK(fails(e, "boils inside the pump"));
    e = shuttle(); e.inside.cycle = OwnEngine::Expander;           CHECK(fails(e, "too weak"));      // no real engine runs this pressure on wall heat alone
    e = shuttle(); e.inside.cycle = OwnEngine::Pressure;           CHECK(fails(e, "tanks cannot push"));
    e.pc = 8;                                 CHECK_FALSE(fails(e, "tanks cannot push", 20));
}

TEST_CASE("engine inside: any numbers give an answer, and the file keeps them") {
    Rocket r = ready("small");
    Part& p = part(r, "p4");
    p.own.inside.on = true; p.own.inside.film = 7; p.own.inside.tubes = true; p.own.inside.cycle = OwnEngine::Expander;
    tidy(r);
    Rocket back;
    std::string error;
    REQUIRE(read(write(r), back, error));
    CHECK(part(back, "p4").own == p.own);
    uint32_t dice = 7;
    auto roll = [&](double lo, double hi) { dice = dice * 1664525u + 1013904223u; return lo * std::pow(hi / lo, (dice >> 8) / double(1 << 24)); };
    for (int k = 0; k < 400; ++k) {
        p.own.fuel = Fluid(1 + k % 3); p.own.pc = roll(5, 400); p.own.ratio = roll(3, 400); p.own.throat = roll(5, 2000); p.own.mix = roll(0.5, 10);
        auto& in = p.own.inside;
        in.cycle = OwnEngine::Cycle(k % 4); in.lstar = roll(0.1, 10); in.contraction = roll(1.2, 20); in.bell = roll(40, 150); in.injector = roll(1, 100); in.film = roll(0.1, 40); in.cooled = k % 7; in.tubes = k % 2;
        in.channels = roll(4, 3000); in.width = roll(0.2, 50); in.depth = roll(0.2, 100); in.wall = roll(0.1, 50); in.coolShare = roll(1, 100); in.coolTo = roll(1.05, 400); in.rpm = roll(500, 200000);
        tidy(r);
        const InsideReport o = lookInside(p.own, 3);
        for (double v : {o.engine.vac, o.engine.isp, o.engine.mass, o.engine.len, o.wallT, o.coolDrop, o.power, o.suction, o.wallStress}) REQUIRE(std::isfinite(v));
        REQUIRE(o.engine.vac > 0); REQUIRE(o.engine.isp > 0); REQUIRE(o.engine.isp < 500); REQUIRE(o.engine.mass > 0);
    }
}

// ---- Shapes drawn by hand ----

TEST_CASE("shapes: volume, wall and the file") {
    Rocket r = ready("salvus");
    const Report plain = analyze(r);
    Part& t = part(r, "p8");
    t.shape = {{0, 1}, {1, 1}};                                          // a drawn cylinder is the same cylinder
    tidy(r);
    const Report same1 = analyze(r);
    CHECK(same1.mass == doctest::Approx(plain.mass).epsilon(1e-6));
    CHECK(same1.climb.left == doctest::Approx(plain.climb.left).epsilon(1e-6));
    CHECK(same1.shapeDrag == doctest::Approx(0).epsilon(1e-9));
    // A ball: 4/3 pi r3 inside, 4 pi r2 of wall
    Rocket ball;
    Part b = make(Kind::Tank, 4, Fluid::Oxygen);
    b.L = 4;
    for (int k = 0; k <= 38; ++k) { const double a = kPi * k / 38; b.shape.push_back({(1 - std::cos(a)) / 2, std::sin(a)}); }
    ball.parts = {b, make(Kind::Engines, 4)};
    tidy(ball);
    const Report B = analyze(ball);
    CHECK(B.parts[0].cap / 1141 / 0.97 == doctest::Approx(4 / 3.0 * kPi * 8).epsilon(0.01));
    CHECK(B.parts[0].area == doctest::Approx(4 * kPi * 4).epsilon(0.01));
    CHECK_FALSE(B.parts[0].tooShort);
    Rocket back;
    std::string error;
    REQUIRE(read(write(ball), back, error));
    CHECK(same(ball, back));
    CHECK(back.parts[0].shape.size() == ball.parts[0].shape.size());
}

TEST_CASE("shapes: a thin waist breaks, a blunt nose costs fuel") {
    Rocket r = ready("salvus");
    const Report plain = analyze(r);
    Part& t = part(r, "p8");
    t.shape = {{0, 1}, {0.5, 0.25}, {1, 1}};
    tidy(r);
    const Report waist = analyze(r);
    CHECK(waist.parts[7].cap < plain.parts[7].cap);
    CHECK(waist.parts[7].worst < plain.parts[7].worst * 0.7);
    r = ready("saturn");
    const Report slim = analyze(r);
    r.parts[0].shape = {{0, 1}, {0.99, 1}, {1, 0.1}};                    // flat like a coin
    tidy(r);
    const Report blunt = analyze(r);
    CHECK(blunt.shapeDrag > 5);
    CHECK(blunt.climb.lostDrag > slim.climb.lostDrag * 1.5);
}

TEST_CASE("shapes: any drawing gives an answer") {
    Rocket r = ready("salvus");
    uint32_t dice = 11;
    auto roll = [&] { dice = dice * 1664525u + 1013904223u; return (dice >> 8) / double(1 << 24); };
    for (int k = 0; k < 60; ++k) {
        for (Part& p : r.parts) { p.shape.clear(); p.smooth = k % 2; for (int n = int(roll() * 8); n > 0; --n) p.shape.push_back({roll(), roll() < 0.15 ? 0 : roll()}); }
        tidy(r);
        const Report R = analyze(r);
        REQUIRE(std::isfinite(R.mass)); REQUIRE(std::isfinite(R.climb.left)); REQUIRE(std::isfinite(R.shapeDrag));
        for (const Built& o : R.parts) { REQUIRE(std::isfinite(o.worst)); REQUIRE(o.dry > 0); REQUIRE(o.R > 0); }
    }
}
}  // namespace salvus::rocket
