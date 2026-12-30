// Lists everything that has to be recorded: flies many flights and writes down each phrase once,
// as "voice<TAB>phrase". Used by speak.py. The first and the last flight can be given.
#include <atomic>
#include <cstdio>
#include <mutex>
#include <set>
#include <thread>
#include "talk.hpp"

using namespace salvus;

int main(int argc, char** argv) {
    const int first = argc > 1 ? std::atoi(argv[1]) : 1, last = argc > 2 ? std::atoi(argv[2]) : 100;
    std::set<std::pair<int, std::string>> all;
    std::mutex lock;
    auto keep = [&](Voice who, const std::string& text) { for (const std::string& p : Talk::phrases(text)) all.insert({int(who), p}); };
    for (const auto& [who, text] : Talk::rehearsal()) keep(who, text);
    std::vector<const Scenario*> missions;
    for (const Scenario& s : scenarios()) if (s.ready) missions.push_back(&s);
    std::atomic<int> next{first};
    auto fly = [&] {
        for (int n; (n = next++) <= last;) {
            Sim sim(*missions[size_t(n) % missions.size()], uint64_t(n));
            Autopilot pilot;
            pilot.plan = n % 5 == 4 ? Plan::Escape : n % 5 == 3 ? Plan::SplitNow : Plan::Judge;
            Talk talk;
            int spoken = 0;
            auto hear = [&] {
                talk.update(sim, pilot, Flier::Crew, 0.1);
                if (const Talk::Line* l = talk.speaking(); l && l->id != spoken) { spoken = l->id; const std::lock_guard<std::mutex> hold(lock); keep(l->who, l->text); }
            };
            for (long i = 0; !sim.outcome().finished && i < 8000000; ++i) {
                pilot.update(sim);
                sim.step();
                if (i % 5 == 0) hear();
            }
            for (int i = 0; i < 900; ++i) hear();             // they talk on after the end
        }
    };
    std::vector<std::thread> crew;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); ++i) crew.emplace_back(fly);
    for (std::thread& t : crew) t.join();
    for (const auto& [who, phrase] : all) std::printf("%d\t%s\n", who, phrase.c_str());
}
