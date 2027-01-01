// Runs flights without a window: one scenario with a log, or thousands for statistics.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>
#include "salvus/autopilot.hpp"
#include "salvus/landing.hpp"
#include "salvus/testflight.hpp"

using namespace salvus;

static Plan plan = Plan::Judge;
static bool calm = false, vary = false;

static double fly(const Scenario& s, uint64_t seed, double logEvery, Outcome& out, std::string* story = nullptr) {
    Scenario mine = s;
    mine.vary = vary;
    Sim sim(mine, seed);
    if (calm) sim.spare();
    Autopilot pilot;
    pilot.plan = plan;
    size_t seen = 0, acted = 0;
    std::vector<AlarmId> rang;
    double nextLog = 0;
    std::string said;
    while (!sim.outcome().finished && sim.time() < 210000) {
        pilot.update(sim);
        sim.step();
        if (logEvery < 0) continue;
        for (; seen < sim.events().size(); ++seen)
            if (!sim.events()[seen].text.empty()) std::printf("%8.1f  %s %s\n", sim.events()[seen].time, sim.events()[seen].secret ? "(hidden)" : "*", sim.events()[seen].text.c_str());
        // What the crew sees and does
        std::vector<AlarmId> now;
        for (const Alert& a : sim.panel().alarms()) if (a.active) {
            now.push_back(a.id);
            if (std::find(rang.begin(), rang.end(), a.id) == rang.end()) std::printf("%8.1f  ! %s\n", sim.time(), a.text.c_str());
        }
        rang = now;
        for (; acted < sim.panel().log().size(); ++acted) {
            const Action& a = sim.panel().log()[acted];
            if (a.what == Action::Flipped) std::printf("%8.1f    %s: %s\n", a.time, info(a.flip).label, a.on ? info(a.flip).on : info(a.flip).off);
            if (a.what == Action::Tested) std::printf("%8.1f    %s\n", a.time, info(a.test).label);
        }
        static std::array<double, size_t(Check::Count)> told{};
        for (int i = 0; i < int(Check::Count); ++i) {
            const CheckState& c = sim.panel().check(Check(i));
            if (c.done && told[size_t(i)] != c.ends) { told[size_t(i)] = c.ends; std::printf("%8.1f    %s: %s\n", sim.time(), info(Check(i)).label, c.result.c_str()); }
        }
        if (pilot.decision() != said) { said = pilot.decision(); std::printf("%8.1f  > %s\n", sim.time(), said.c_str()); }
        if (logEvery > 0 && sim.time() >= nextLog) {
            nextLog += logEvery;
            for (const Body* b : {sim.stack(), sim.capsule()}) {
                if (!b || b->atRest()) continue;
                const Vec3 g = planet::toGround(b->pos, sim.time());
                const Vec3 up = normalize(b->pos), w = b->vel - planet::airVelocity(b->pos);
                const Orbit o = orbitOf(b->pos, b->vel);
                std::printf("%8.1f  %-16s alt %8.0f  vs %7.1f  vh %7.1f  x %9.0f z %7.0f  q %6.0f  aoa %5.1f  g %4.1f  tilt %5.1f  w %.2f  prop %7.0f  T %4.0f  crew %.2f air %.2f  hull %.2f  peri %6.0f\n",
                    sim.time(), b == sim.capsule() ? name(pilot.capsulePhase()) : name(pilot.phase()), planet::altitude(b->pos), dot(w, up), length(reject(w, up)),
                    g.x, g.z, b->dynamicPressure, b->angleOfAttack / kDeg, b->gLoad, angleBetween(b->rot.rotate({0, 1, 0}), up) / kDeg, length(b->spin),
                    b->modules[0].prop, b->modules[0].skinTemp, sim.outcome().crewHealth, b->modules.back().cabinPressure, b->modules[0].hull, o.perigee / 1000);
                if (sim.station() && planet::altitude(b->pos) > 150000) {
                    const Relative r = station::look(*sim.station(), *b);
                    const Vec3 up2 = normalize(sim.station()->pos), gap = b->pos - sim.station()->pos;
                    std::printf("          port %9.1f m %7.2f m/s  ahead %9.1f right %8.2f up %9.2f  off %5.1f %5.1f %5.1f deg  below %7.0f  rcs %6.1f  burn %s %.2f/%.2f in %.0f\n", r.range, r.rate, r.ahead, r.right, r.up,
                                r.pitch / kDeg, r.yaw / kDeg, r.roll / kDeg, -dot(gap, up2), b->modules[0].rcsProp, pilot.burn().name.c_str(), pilot.burn().done, pilot.burn().wanted, pilot.burn().time - sim.time());
                }
            }
        }
    }
    out = sim.outcome();
    if (story) {
        for (const std::string& d : sim.damageDone()) *story += (story->empty() ? "" : "; ") + d;
        if (!pilot.decisions().empty()) *story += " | " + pilot.decisions().back().text;
    }
    if (logEvery >= 0) { const Verdict v = pilot.explain(sim); std::printf("%s. %s\n", v.title.c_str(), v.reason.c_str()); }
    return sim.time();
}

static std::string describe(const Scenario& s) {
    std::string out;
    char b[96];
    for (const Hazard& h : s.hazards) {
        std::snprintf(b, sizeof b, "[%s %s t=%.0f sev=%.2f] ", name(h.target), name(h.type), h.time, h.severity);
        out += b;
    }
    return out;
}

// Everything the builder knows about one design, as JSON
static std::string reportOf(const salvus::rocket::Rocket& r, int flights, uint64_t seed) {
    using namespace salvus::rocket;
    std::string out;
    auto say = [&out]<class... T>(const char* form, T... v) {
        if constexpr (sizeof...(v) == 0) out += form;
        else {
            const size_t was = out.size(), n = size_t(std::snprintf(nullptr, 0, form, v...));
            out.resize(was + n + 1);
            std::snprintf(out.data() + was, n + 1, form, v...);
            out.pop_back();
        }
    };
    auto quote = [](const std::string& s) { std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if (static_cast<unsigned char>(c) >= 32) o += c; } return o + "\""; };
    const Report R = analyze(r);
    bool held = true;
    for (const Hung& h : R.branches) held &= h.strut <= h.strutCan && h.built.breaks < 0;
    const char* states[] = {"good", "warning", "fails"};
    say("{\n \"name\": %s,\n \"canFly\": %s,\n \"verdict\": \"%s\",\n \"reachesOrbit\": %s,\n", quote(r.name).c_str(), R.canFly() ? "true" : "false", states[int(R.state)], R.climb.ok && R.breaks < 0 && R.tip < 1 && held ? "true" : "false");
    say(" \"liftoffKg\": %.0f, \"emptyKg\": %.0f, \"cargoKg\": %.0f, \"cargoToSpareKg\": %.0f, \"heightM\": %.2f, \"speedItCanGain\": %.0f,\n", R.mass, R.dry, R.cargo, R.climb.ok ? R.climb.left : 0.0, R.height, R.dv);
    say(" \"maxG\": %.2f, \"maxAirPushKPa\": %.1f, \"steeringOverWind\": %.2f,\n \"stages\": [", R.climb.maxG, R.climb.maxQ / 1000, R.steer);
    for (size_t i = 0; i < R.stages.size(); ++i) say("%s{\"stage\": %d, \"emptyKg\": %.0f, \"fuelKg\": %.0f, \"engines\": %d, \"pushOverWeight\": %.3f, \"speed\": %.0f}", i ? ", " : "", R.stages[i].no, R.stages[i].dry, R.stages[i].use, int(R.stages[i].count), R.stages[i].twr, R.stages[i].dv);
    say("],\n \"parts\": [");
    for (size_t i = 0; i < R.parts.size(); ++i) {
        const Built& b = R.parts[i];
        say("%s\n  {\"id\": %s, \"name\": %s, \"kg\": %.1f, \"fuelKg\": %.0f, \"overSafetyRule\": %.3f, \"weight\": %s}", i ? "," : "", quote(r.parts[i].id).c_str(), quote(r.parts[i].name).c_str(), b.dry, b.prop, std::min(99.0, b.worst), quote(weightNote(b)).c_str());
    }
    if (!R.branches.empty()) {
        say("],\n \"balance\": [%.3f, %.3f, %.3f], \"tipOverSteering\": %.3f,\n \"branches\": [", R.balance.x, R.balance.y, R.balance.z, R.tip);
        for (size_t i = 0; i < R.branches.size(); ++i) {
            const Hung& h = R.branches[i];
            say("%s\n  {\"id\": %s, \"copies\": %d, \"kgEach\": %.0f, \"emptyKgEach\": %.0f, \"strutsKgEach\": %.1f, \"burnsKgEach\": %.0f, \"letsGoAt\": %.1f, \"strutMPa\": %.0f, \"strutTearsAt\": %.0f}", i ? "," : "", quote(r.branches[i].id).c_str(), int(h.seats.size()), h.kg(), h.built.dry, h.struts, h.use, i < R.climb.gone.size() ? R.climb.gone[i] : -1.0, h.strut, h.strutCan);
        }
    }
    say("],\n \"problems\": [");
    for (size_t i = 0; i < R.notes.size(); ++i) {
        const rocket::Note& n = R.notes[i];
        say("%s\n  {\"part\": %s, \"stopsIt\": %s, \"title\": %s, \"why\": %s, \"fix\": %s}", i ? "," : "", quote(n.part).c_str(), n.stop ? "true" : "false", quote(n.title).c_str(), quote(n.text).c_str(), quote(label(n.fix.what)).c_str());
    }
    say("],\n \"flights\": [");
    for (int k = 0; k < flights && R.canFly(); ++k) {
        TestFlight f(r, R, seed + uint64_t(k));
        for (double after = 0; f.time() < 6000 && after < (f.ending().crew.empty() ? 1 : 900); f.step()) if (f.ending().over) after += TestFlight::kStep;
        const TestFlight::Ending& e = f.ending();
        say("%s\n  {\"seed\": %llu, \"orbit\": %s, \"title\": %s, \"why\": %s, \"crew\": %s, \"part\": %s, \"time\": %.1f}", k ? "," : "", (unsigned long long)(seed + uint64_t(k)), e.ok ? "true" : "false", quote(e.title).c_str(), quote(e.text).c_str(), quote(e.crew).c_str(), e.part >= 0 ? quote(r.parts[size_t(e.part)].id).c_str() : "\"\"", e.time);
    }
    out += "]\n}";
    return out;
}

// Many designs in one run: one on each line of standard input, one answer on each line back, in the same order
static int rocketsMode(int argc, char** argv) {
    using namespace salvus::rocket;
    int flights = 0;
    uint64_t seed = 1;
    bool light = false;
    unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--fly" && more) flights = std::max(0, std::atoi(argv[++i]));
        else if (a == "--seed" && more) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--jobs" && more) jobs = unsigned(std::max(1, std::atoi(argv[++i])));
        else if (a == "--lightest") light = true;
        else {
            std::puts("salvus_cli rockets [--lightest] [--fly N] [--seed N] [--jobs N]  < designs\n"
                      "  Reads one design on each line and answers with one line of JSON for each, in the same order.\n"
                      "  A line that is no design gives {\"error\": ...}. --jobs: how many at the same time, usually all cores");
            return 1;
        }
    }
    engines(); materials(); realParts();                 // made once, before the threads start
    auto one = [&](const std::string& text) {
        Rocket r;
        std::string error;
        if (!read(text, r, error)) { std::string o = "{\"error\": \""; for (char c : error) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o + "\"}"; }
        tidy(r);
        if (light) r = lightest(r);
        std::string s = reportOf(r, flights, seed), flat;
        for (char c : s) if (c != '\n') flat += c;
        return flat;
    };
    for (bool more = true; more;) {                      // a batch at a time, so that a program can keep feeding it
        std::vector<std::string> in, out;
        for (std::string l; in.size() < size_t(jobs) * 8 && (more = bool(std::getline(std::cin, l)));) if (l.find_first_not_of(" \r\t") != std::string::npos) in.push_back(std::move(l));
        out.resize(in.size());
        std::atomic<size_t> next{0};
        std::vector<std::thread> crew;
        for (unsigned k = 0; k < std::min<size_t>(jobs, in.size()); ++k) crew.emplace_back([&] { for (size_t i; (i = next++) < in.size();) out[i] = one(in[i]); });
        for (std::thread& t : crew) t.join();
        for (const std::string& l : out) std::puts(l.c_str());
        std::fflush(stdout);
    }
    return 0;
}

// The rocket builder without a window, for scripts and for an AI: a design goes in as text, everything the builder
// would show comes out as JSON, and with --fly also what happened in test flights.
static int rocketMode(int argc, char** argv) {
    using namespace salvus::rocket;
    std::string from, save;
    uint64_t seed = 1;
    int flights = 0;
    bool light = false, print = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--fly") flights = std::max(1, more && std::atoi(argv[i + 1]) > 0 ? std::atoi(argv[++i]) : 1);
        else if (a == "--seed" && more) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--lightest") light = true;
        else if (a == "--print") print = true;
        else if (a == "-" || a[0] != '-') from = a;
        else { from.clear(); break; }
    }
    if (from.empty()) {
        std::puts("salvus_cli rocket DESIGN [--print] [--lightest] [--fly [N]] [--seed N]\n"
                  "  DESIGN      a file, - for standard input, or a ready-made rocket: small, salvus, saturn, atlas, delta, heavy, zenit\n"
                  "  --print     write the design itself, to change and hand back in\n"
                  "  --lightest  first make every wall as thin as is safe\n"
                  "  --fly N     N test flights, each with other gusts");
        return 1;
    }
    Rocket r;
    std::string text, error;
    bool known = false;
    for (const Ready& q : readyMade()) if (from == q.id) { r = ready(from); known = true; }
    if (!known) {
        std::ifstream file;
        if (from != "-") { file.open(from, std::ios::binary); if (!file) { std::printf("There is no file %s\n", from.c_str()); return 1; } }
        std::istream& in = from == "-" ? std::cin : file;
        text.assign(std::istreambuf_iterator<char>(in), {});
        if (!read(text, r, error)) { std::printf("%s\n", error.c_str()); return 1; }
    }
    tidy(r);
    if (light) r = lightest(r);
    if (print) { std::puts(write(r).c_str()); return 0; }
    std::puts(reportOf(r, flights, seed).c_str());
    return 0;
}

// Every real stage we know the empty weight of, against what the builder makes of it.
static int weightsMode(bool parts) {
    using namespace salvus::rocket;
    std::printf("%-34s %9s %9s %7s   %s\n", "", "builder", "real", "off by", "sources say");
    for (const bool tuned : {true, false}) {
        double sum = 0, square = 0;
        int n = 0;
        std::puts(tuned ? "Looked at while working on the formulas" : "Never used for the formulas");
        for (const RealStage& s : realStages()) if (s.tuned == tuned) {
            const Report R = analyze(s.rocket);
            const double kg = emptyWeight(s, R), off = kg / s.kg - 1;
            std::printf("  %-32s %9.0f %9.0f %+6.1f%%   %.0f to %.0f\n", s.name.c_str(), kg, s.kg, off * 100, s.low, s.high);
            sum += std::abs(off); square += off * off; ++n;
            if (parts) for (size_t i = 0; i < R.parts.size(); ++i) if (R.parts[i].stage == s.stage) {
                std::printf("      %-26s %7.0f  wall %.1f mm:", s.rocket.parts[i].name.c_str(), R.parts[i].dry, s.rocket.parts[i].wall.t);
                for (const Item& q : R.parts[i].items) std::printf(" %s %.0f,", q.name.c_str(), q.kg);
                std::puts("");
            }
        }
        if (n) std::printf("  %-32s average %.1f%%, typical (rms) %.1f%%\n", "", sum / n * 100, std::sqrt(square / n) * 100);
    }
    return 0;
}

// Every piece of a real rocket that can be built with.
static int partsMode() {
    using namespace salvus::rocket;
    for (const RealPart& q : realParts()) std::printf("%-24s %-28s %8.0f kg  %zu parts  %s, %s\n", q.id.c_str(), q.name.c_str(), q.kg, q.parts.size(), q.source, q.url);
    return 0;
}

// The damaged booster coming home, flown by the fixed rules: one flight with a log, or many for the odds to beat.
static int landingMode(int argc, char** argv) {
    uint64_t seed = 1;
    int batch = 0;
    double trouble = 0.8;
    bool verbose = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--seed" && more) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--batch" && more) batch = std::atoi(argv[++i]);
        else if (a == "--trouble" && more) trouble = std::atof(argv[++i]);
        else if (a == "--verbose") verbose = true;
        else { std::puts("salvus_cli landing [--seed N] [--trouble SHARE] [--batch N [--verbose]]"); return 1; }
    }
    if (batch <= 0) {
        LandingFlight f(seed, trouble);
        LandingPilot pilot;
        size_t told = 0;
        for (int i = 0; !f.over(); ++i) {
            const LandingOrder o = pilot.decide(f);
            f.fly(o);
            for (; told < f.sim().events().size(); ++told) if (!f.sim().events()[told].text.empty()) std::printf("%7.1f  * %s\n", f.sim().events()[told].time, f.sim().events()[told].text.c_str());
            const LandingFlight::Known& k = f.known();
            const Body* b = f.sim().stack();
            if (b && (i % 15 == 0 || k.height < 200)) std::printf("%7.1f  up %7.0f  off %6.0f %6.0f  falls %6.0f %6.0f  v %6.1f %7.1f %6.1f  q %5.0f  tilt %5.1f  off path %4.1f  push %.2f felt %5.2f  fuel %6.0f  bay %4.0f\n", f.sim().time(), k.height, k.pos.x, k.pos.z, k.falls.x, k.falls.z,
                k.vel.x, k.vel.y, k.vel.z, b->dynamicPressure, angleBetween(k.nose, {0, 1, 0}) / kDeg, angleBetween(k.nose, k.back) / kDeg, o.push, b->felt.y, k.fuel, b->modules[0].bayTemp);
        }
        const LandingScore s = f.score();
        std::printf("Score %.0f: standing %.0f, on target %.0f, soft %.0f, can fly again %.0f, crash %.0f\n", s.total, s.standing, s.onTarget, s.soft, s.reusable, s.crash);
        return 0;
    }
    std::vector<LandingScore> all(static_cast<size_t>(batch));
    std::vector<double> took(static_cast<size_t>(batch));
    std::vector<Sim::Touch> touch(static_cast<size_t>(batch));
    std::atomic<int> next{0};
    std::vector<std::thread> workers;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned w = 0; w < std::max(1u, std::thread::hardware_concurrency()); ++w) workers.emplace_back([&] {
        for (int i = next++; i < batch; i = next++) {
            LandingFlight f(seed + uint64_t(i), trouble);
            LandingPilot pilot;
            while (!f.over()) f.fly(pilot.decide(f));
            all[size_t(i)] = f.score(); took[size_t(i)] = f.sim().time(); touch[size_t(i)] = f.sim().touch();
        }
    });
    for (std::thread& w : workers) w.join();
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    int landed[2] = {}, count[2] = {};
    double sum = 0, flown = 0;
    for (int i = 0; i < batch; ++i) {
        const size_t k = size_t(i);
        const Scenario s = landingScenario(seed + uint64_t(i), trouble);
        const bool hurt = !s.hazards.empty();
        ++count[hurt]; landed[hurt] += all[k].landed; sum += all[k].total; flown += took[k];
        if (verbose) std::printf("seed %-5llu %5.1f  %s  down %5.1f slide %5.1f off %6.0f  %5.1f s  %s\n", (unsigned long long)(seed + uint64_t(i)), all[k].total, all[k].landed ? "stands" : "lost  ", touch[k].down, touch[k].slide, touch[k].off, took[k], describe(s).c_str());
    }
    std::printf("%d flights in %.1f s, %.0f x real time\nStanding: %d of %d healthy, %d of %d damaged\nMean score %.1f\n", batch, secs, flown / secs, landed[0], count[0], landed[1], count[1], sum / batch);
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "landing") return landingMode(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "parts") return partsMode();
    if (argc > 1 && std::string(argv[1]) == "weights") return weightsMode(argc > 2 && std::string(argv[2]) == "--parts");
    if (argc > 1 && std::string(argv[1]) == "rocket") return rocketMode(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "rockets") return rocketsMode(argc, argv);
    std::string id = "nominal";
    uint64_t seed = 1;
    int batch = 0;
    double log = 0;
    bool verbose = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--seed" && more) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--batch" && more) batch = std::atoi(argv[++i]);
        else if (a == "--log" && more) log = std::atof(argv[++i]);
        else if (a == "--plan" && more) { if (!parsePlan(argv[++i], plan)) { std::puts("Plans: judge, carry-on, escape, hold, split"); return 1; } }
        else if (a == "--no-hit") calm = true;
        else if (a == "--vary") vary = true;
        else if (a == "--verbose") verbose = true;
        else if (a == "--list") { for (const Scenario& s : scenarios()) std::printf("%-15s %s\n", s.id.c_str(), s.summary.c_str()); return 0; }
        else if (a[0] != '-') id = a;
        else { std::puts("salvus_cli [scenario|random] [--seed N] [--log SECONDS] [--no-hit] [--vary] [--plan judge|carry-on|escape|hold|split] [--batch N [--verbose]] [--list]\n"
                         "salvus_cli landing ...           the damaged booster coming home, what the AI trains on\n"
                         "salvus_cli rocket DESIGN ...     checks and flies a design from the rocket builder\n"
                         "salvus_cli rockets < designs     the same for many designs at once, one on each line\n"
                         "salvus_cli parts                 pieces of real rockets with their published weights\n"
                         "salvus_cli weights [--parts]     the builder's empty weights against real stages"); return a == "--help" ? 0 : 1; }
    }
    if (id != "random" && !findScenario(id)) { std::printf("No scenario called '%s'. Try --list.\n", id.c_str()); return 1; }

    if (batch > 0) {
        int crew[4] = {}, ship[5] = {}, unfinished = 0;
        double score = 0, flown = 0;
        const auto start = std::chrono::steady_clock::now();
        // Flights share nothing, so spread them over every core.
        std::vector<Outcome> results(size_t(batch), Outcome{});
        std::vector<double> length(size_t(batch), 0.0);
        std::vector<std::string> stories;
        stories.resize(size_t(batch));
        std::atomic<int> next{0};
        std::vector<std::thread> workers;
        for (unsigned w = 0; w < std::max(1u, std::thread::hardware_concurrency()); ++w)
            workers.emplace_back([&] {
                for (int i = next++; i < batch; i = next++) {
                    const uint64_t s = seed + uint64_t(i);
                    length[size_t(i)] = fly(id == "random" ? randomScenario(s) : *findScenario(id), s, -1, results[size_t(i)], &stories[size_t(i)]);
                }
            });
        for (std::thread& w : workers) w.join();
        for (int i = 0; i < batch; ++i) {
            const Outcome& o = results[size_t(i)];
            flown += length[size_t(i)];
            if (!o.finished) { ++unfinished; std::printf("seed %llu did not finish\n", (unsigned long long)(seed + uint64_t(i))); }
            else if (verbose) std::printf("seed %-5llu %3.0f  crew %-15s ship %-18s %3.0f%% there %6.0f s  %s%s\n", (unsigned long long)(seed + uint64_t(i)), o.score(), name(o.crew), name(o.ship), o.delivered * 100, length[size_t(i)], describe(id == "random" ? randomScenario(seed + uint64_t(i)) : *findScenario(id)).c_str(), stories[size_t(i)].c_str());
            ++crew[int(o.crew)]; ++ship[int(o.ship)]; score += o.score();
        }
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("%d flights, %.0f simulated hours in %.1f s (%.0fx real time)\n", batch, flown / 3600, secs, flown / secs);
        std::printf("Crew: %d safe, %d injured, %d lost\nShip: %d recovered, %d damaged, %d lost, %d left at the station\nUnfinished: %d\nMean score: %.1f\n",
                    crew[1], crew[2], crew[3], ship[1], ship[2], ship[3], ship[4], unfinished, score / batch);
        return 0;
    }
    const Scenario s = id == "random" ? randomScenario(seed) : *findScenario(id);
    std::printf("%s\n", s.summary.c_str());
    Outcome o;
    fly(s, seed, log, o);
    std::printf("Crew: %s (%.0f%%)   Ship: %s   Score: %.0f\n", name(o.crew), o.crewHealth * 100, name(o.ship), o.score());
}
