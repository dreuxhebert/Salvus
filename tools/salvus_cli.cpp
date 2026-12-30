// Runs flights without a window: one scenario with a log, or thousands for statistics.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include "salvus/autopilot.hpp"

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

int main(int argc, char** argv) {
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
        else { std::puts("salvus_cli [scenario|random] [--seed N] [--log SECONDS] [--no-hit] [--vary] [--plan judge|carry-on|escape|hold|split] [--batch N [--verbose]] [--list]"); return a == "--help" ? 0 : 1; }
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
