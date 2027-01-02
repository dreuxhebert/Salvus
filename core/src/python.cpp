// The door for Python: plain C functions in one small library, so any Python version can open it (train/salvus.py).
// Two things come through it: LandingFleet, many booster landings at once on every core, and a single flight of any
// other mission with its gauges and the Command struct.
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "salvus/autopilot.hpp"
#include "salvus/landing.hpp"

#ifdef _WIN32
#define SALVUS_API extern "C" __declspec(dllexport)
#else
#define SALVUS_API extern "C" __attribute__((visibility("default")))
#endif

using namespace salvus;

namespace {

// Workers that stay around: starting threads for every decision would cost more than the flying.
class Crew {
public:
    explicit Crew(int n) { for (int i = 1; i < n; ++i) hands_.emplace_back([this] { work(); }); }
    ~Crew() {
        { std::lock_guard l(lock_); stop_ = true; ++round_; }
        wake_.notify_all();
        for (std::thread& t : hands_) t.join();
    }
    // Calls job(i) for every i below n and returns when all are done
    void each(int n, const std::function<void(int)>& job) {
        { std::lock_guard l(lock_); job_ = &job; n_ = n; next_ = 0; busy_ = int(hands_.size()); ++round_; }
        wake_.notify_all();
        take();
        std::unique_lock l(lock_);
        done_.wait(l, [this] { return busy_ == 0; });
    }
    int size() const { return int(hands_.size()) + 1; }
private:
    void take() { for (int from; (from = next_.fetch_add(8)) < n_;) for (int i = from; i < std::min(n_, from + 8); ++i) (*job_)(i); }
    void work() {
        for (uint64_t seen = 0;;) {
            { std::unique_lock l(lock_); wake_.wait(l, [&] { return round_ != seen; }); seen = round_; if (stop_) return; }
            take();
            { std::lock_guard l(lock_); if (--busy_ == 0) done_.notify_one(); }
        }
    }
    std::vector<std::thread> hands_;
    std::mutex lock_;
    std::condition_variable wake_, done_;
    const std::function<void(int)>* job_ = nullptr;
    int n_ = 0, busy_ = 0;
    std::atomic<int> next_{0};
    uint64_t round_ = 0;
    bool stop_ = false;
};

// What a finished flight came to. Same order as RESULT in train/salvus.py
constexpr int kResult = 14;
void resultOf(const LandingFlight& f, uint64_t seed, double from, double* out) {
    const LandingScore s = f.score();
    const Sim::Touch& t = f.sim().touch();
    unsigned broken = 0;
    for (const Hazard& h : f.sim().scenario().hazards) broken |= 1u << unsigned(h.type);
    const double all[kResult] = {double(seed), s.total, s.landed ? 1.0 : 0.0, s.standing, s.onTarget, s.soft, s.reusable, s.crash,
                                 t.happened ? t.down : -1, t.slide, t.off, f.sim().time(), double(broken), from};
    std::copy(all, all + kResult, out);
}

struct Fleet {
    Crew crew;
    // Practice from low down: the rules fly one flight, and the AI gets to take over at `kShares` heights of it, one
    // after the other. Flying down anew each time would take nearly all the time there is.
    static constexpr int kShares = 12;
    struct Start { LandingFlight flight; uint64_t seed; double from; };
    struct Place { LandingFlight flight; uint64_t seed = 0, flown = 0, begun = 0; double from = 0, hope = 0; std::vector<Start> starts; };
    std::vector<Place> places;
    uint64_t first;
    double trouble, lowShare = 0, lowest = 300, highest = 20000, gamma = 0.998;
    Fleet(int n, int threads, uint64_t seed, double t) : crew(threads), places(size_t(n)), first(seed), trouble(t) {}

    void prepare(Place& p, size_t i, Rng& r) {
        const uint64_t seed = first + i + places.size() * p.flown++;
        LandingFlight f(seed, trouble);
        LandingPilot pilot;
        std::vector<double> heights(kShares);
        for (double& h : heights) h = lowest * std::pow(highest / lowest, r.uniform());
        std::sort(heights.rbegin(), heights.rend());
        for (double h : heights) {
            while (!f.over() && f.known().height > h) f.fly(pilot.decide(f));
            if (f.over()) break;
            p.starts.push_back({f, seed, h});
        }
    }

    // Every place has its own row of seeds, so the flights do not depend on which core is faster
    void begin(Place& p, size_t i) {
        Rng r((first + i) * 0x9E3779B97F4A7C15ull ^ p.begun++);
        r.next();
        if (r.chance(lowShare)) {
            while (p.starts.empty()) prepare(p, i, r);
            const size_t k = size_t(r.index(int(p.starts.size())));
            std::swap(p.starts[k], p.starts.back());
            p.flight = std::move(p.starts.back().flight);
            p.seed = p.starts.back().seed;
            p.from = p.starts.back().from;
            p.starts.pop_back();
        } else {
            p.seed = first + i + places.size() * p.flown++;
            p.flight.reset(p.seed, trouble);
            p.from = 0;
        }
        p.hope = p.flight.promise();
    }
};

struct Single {
    Sim sim;
    Autopilot pilot;
    Single(const Scenario& s, uint64_t seed) : sim(s, seed) {}
};
}  // namespace

SALVUS_API int salvus_version() { return 1; }          // goes up when the numbers in or out change their meaning
SALVUS_API void salvus_sizes(int* out) {
    out[0] = LandingFlight::kObservation; out[1] = LandingFlight::kTruth; out[2] = LandingFlight::kActions; out[3] = kResult; out[4] = Sim::kObservationSize;
}

// ---- Many landings at once --------------------------------------------------------------------

SALVUS_API void* fleet_make(int flights, int threads, uint64_t firstSeed, double trouble) {
    if (flights < 1) return nullptr;
    if (threads < 1) threads = int(std::max(1u, std::thread::hardware_concurrency()));
    return new Fleet(flights, threads, firstSeed, trouble);
}
SALVUS_API void fleet_free(void* f) { delete static_cast<Fleet*>(f); }
SALVUS_API int fleet_threads(void* f) { return static_cast<Fleet*>(f)->crew.size(); }
// `share` of the flights start with the rules flying down to a height between `low` and `high` metres
SALVUS_API void fleet_practice(void* f, double share, double low, double high, double gamma) {
    Fleet& a = *static_cast<Fleet*>(f);
    a.lowShare = share; a.lowest = low; a.highest = high; a.gamma = gamma;
}
SALVUS_API void fleet_reset(void* f, float* seen, float* truth) {
    Fleet& a = *static_cast<Fleet*>(f);
    a.crew.each(int(a.places.size()), [&](int i) {
        Fleet::Place& p = a.places[size_t(i)];
        a.begin(p, size_t(i));
        p.flight.observe(seen + i * LandingFlight::kObservation);
        p.flight.truth(truth + i * LandingFlight::kTruth);
    });
}
// One decision for every flight. A finished flight writes its result and a new one takes its place at once:
// `seen` and `truth` are then already those of the new flight.
SALVUS_API void fleet_step(void* f, const float* actions, float* seen, float* truth, float* reward, uint8_t* done, double* results) {
    Fleet& a = *static_cast<Fleet*>(f);
    a.crew.each(int(a.places.size()), [&](int i) {
        Fleet::Place& p = a.places[size_t(i)];
        p.flight.act(actions + i * LandingFlight::kActions);
        // The hint is the change in how good things look. It cancels out over a flight, so only the score counts in the end
        const double hope = p.flight.promise();
        double r = a.gamma * hope - p.hope;
        p.hope = hope;
        done[i] = p.flight.over();
        if (done[i]) {
            r += p.flight.score().total / 100;
            resultOf(p.flight, p.seed, p.from, results + i * kResult);
            a.begin(p, size_t(i));
        }
        reward[i] = float(r);
        p.flight.observe(seen + i * LandingFlight::kObservation);
        p.flight.truth(truth + i * LandingFlight::kTruth);
    });
}
// The same flights flown by the rules, for comparison: one result for each seed from `first` on
SALVUS_API void rules_fly(uint64_t first, int flights, int threads, double trouble, double* results) {
    if (threads < 1) threads = int(std::max(1u, std::thread::hardware_concurrency()));
    Crew crew(threads);
    crew.each(flights, [&](int i) {
        LandingFlight f(first + uint64_t(i), trouble);
        LandingPilot pilot;
        while (!f.over()) f.fly(pilot.decide(f));
        resultOf(f, first + uint64_t(i), 0, results + i * kResult);
    });
}

// ---- One landing, to look at --------------------------------------------------------------------

SALVUS_API void* landing_make(uint64_t seed, double trouble) { return new LandingFlight(seed, trouble); }
SALVUS_API void landing_free(void* f) { delete static_cast<LandingFlight*>(f); }
SALVUS_API int landing_act(void* f, const float* action) { LandingFlight& a = *static_cast<LandingFlight*>(f); a.act(action); return a.over(); }
SALVUS_API void landing_observe(void* f, float* out) { static_cast<LandingFlight*>(f)->observe(out); }
SALVUS_API void landing_result(void* f, double* out) { resultOf(*static_cast<LandingFlight*>(f), 0, 0, out); }
// time, height, east, south, speed east, up, south, lean in degrees, fuel, engines burning, engines that answer
SALVUS_API void landing_state(void* f, double* out) {
    const LandingFlight& a = *static_cast<LandingFlight*>(f);
    const LandingFlight::Known& k = a.known();
    int burning = 0;
    for (const EngineGauge& e : a.sim().gauges().booster) burning += e.running;
    const double all[11] = {a.sim().time(), k.height, k.pos.x, k.pos.z, k.vel.x, k.vel.y, k.vel.z, angleBetween(k.nose, {0, 1, 0}) / kDeg, k.fuel, double(burning), double(k.engines)};
    std::copy(all, all + 11, out);
}
// What happened since event `from`, as lines of text. Returns how many events there are now
SALVUS_API int landing_story(void* f, int from, char* out, int room) {
    const std::vector<Event>& all = static_cast<LandingFlight*>(f)->sim().events();
    std::string s;
    for (size_t i = size_t(std::max(0, from)); i < all.size(); ++i) if (!all[i].text.empty()) s += all[i].text + "\n";
    if (room > 0) { const size_t n = std::min(size_t(room - 1), s.size()); std::memcpy(out, s.data(), n); out[n] = 0; }
    return int(all.size());
}

// ---- Many attempts side by side, for the 3D view ------------------------------------------------

namespace {
// The same flights for every save of the AI: flown down to the start by the rules once, then copied for each round.
struct Show {
    Crew crew;
    std::vector<LandingFlight> starts, flights;
    std::vector<uint64_t> seeds;
    Show(int n, int threads) : crew(threads), starts(size_t(n)), seeds(size_t(n)) {}
};
// What a picture needs. Same order as Attempts::Pose in app/attempts.cpp: place from the middle of the pad, speed, turn
// (x y z w), nine engines, two bell angles, four fins, legs, 0 flying 1 standing 2 gone, fire, middle of mass, fuel
constexpr int kPicture = 30;
void pictureOf(const Sim& sim, float* out) {
    const Body& b = sim.bodies()[0];
    const Module& m = b.modules[0];
    const Quat ground = planet::groundRotation(sim.time()).conj();
    const Vec3 at = planet::toGround(b.pos, sim.time()) - planet::kLandingSite, v = ground.rotate(b.vel - planet::airVelocity(b.pos));
    const Quat q = normalize(ground * b.rot);
    int n = 0;
    auto put = [&](double x) { out[n++] = float(x); };
    for (double x : {at.x, at.y, at.z, v.x, v.y, v.z, q.x, q.y, q.z, q.w}) put(x);
    for (size_t i = 0; i < 9; ++i) put(i < m.engines.size() ? m.engines[i].throttle : 0);
    put(m.engines[0].gimbalX); put(m.engines[0].gimbalZ);
    for (size_t i = 0; i < 4; ++i) put(i < m.vanes.size() && m.vanes[i].health > 0.1 ? m.vanes[i].deflection : 0);
    put(m.legsDeployed); put(b.status == BodyStatus::Destroyed ? 2 : b.status == BodyStatus::Landed ? 1 : 0);
    put(m.fire); put(b.cg); put(m.prop);
}
}  // namespace

// `height` metres above the ground is where the AI takes over, 0 for the whole way down
SALVUS_API void* show_make(int flights, int threads, uint64_t first, double trouble, double height) {
    if (flights < 1) return nullptr;
    if (threads < 1) threads = int(std::max(1u, std::thread::hardware_concurrency()));
    Show* s = new Show(flights, threads);
    s->crew.each(flights, [&](int i) {
        for (uint64_t seed = first + uint64_t(i);; seed += uint64_t(flights)) {        // not every one gets that far
            LandingFlight f(seed, trouble);
            LandingPilot pilot;
            while (height > 0 && !f.over() && f.known().height > height) f.fly(pilot.decide(f));
            if (f.over()) continue;
            s->starts[size_t(i)] = f;
            s->seeds[size_t(i)] = seed;
            break;
        }
    });
    s->flights = s->starts;
    return s;
}
SALVUS_API void show_free(void* s) { delete static_cast<Show*>(s); }
SALVUS_API int show_picture() { return kPicture; }
SALVUS_API void show_restart(void* s) { Show& a = *static_cast<Show*>(s); a.flights = a.starts; }
SALVUS_API void show_look(void* s, float* seen, float* pictures) {
    Show& a = *static_cast<Show*>(s);
    a.crew.each(int(a.flights.size()), [&](int i) {
        a.flights[size_t(i)].observe(seen + i * LandingFlight::kObservation);
        pictureOf(a.flights[size_t(i)].sim(), pictures + i * kPicture);
    });
}
// One decision for everybody still in the air. Returns how many of them are left
SALVUS_API int show_act(void* s, const float* actions) {
    Show& a = *static_cast<Show*>(s);
    a.crew.each(int(a.flights.size()), [&](int i) { if (!a.flights[size_t(i)].over()) a.flights[size_t(i)].act(actions + i * LandingFlight::kActions); });
    return int(std::count_if(a.flights.begin(), a.flights.end(), [](const LandingFlight& f) { return !f.over(); }));
}
SALVUS_API void show_results(void* s, double* results) {
    Show& a = *static_cast<Show*>(s);
    for (size_t i = 0; i < a.flights.size(); ++i) resultOf(a.flights[i], a.seeds[i], a.starts[i].sim().time(), results + i * kResult);
}

// ---- Any other mission, one flight at a time -----------------------------------------------------

SALVUS_API void* sim_make(const char* scenario, uint64_t seed, int vary) {
    const Scenario* known = findScenario(scenario);
    if (!known && std::strcmp(scenario, "random")) return nullptr;
    Scenario s = known ? *known : randomScenario(seed);
    s.vary = vary != 0;
    return new Single(s, seed);
}
SALVUS_API void sim_free(void* f) { delete static_cast<Single*>(f); }
// `steps` of 0.02 s. With `rules` the built-in pilot flies, else the last command holds. Returns 1 when it is over
SALVUS_API int sim_step(void* f, int steps, int rules) {
    Single& a = *static_cast<Single*>(f);
    for (int i = 0; i < steps && !a.sim.outcome().finished; ++i) { if (rules) a.pilot.update(a.sim); a.sim.step(); }
    return a.sim.outcome().finished;
}
SALVUS_API void sim_observe(void* f, float* out) { static_cast<Single*>(f)->sim.observe(out); }
// Seat 0 is the rocket, 1 the capsule once it is free. `v`: thrust, nose xyz, belly xyz, fastest turn, shove xyz.
// `bits`: main engines, landing engines, escape engines, split stages, free capsule, small chutes, big chutes, legs, dump fuel, shut stuck thrusters
SALVUS_API void sim_command(void* f, int seat, const double* v, unsigned bits) {
    Command& c = static_cast<Single*>(f)->sim.command[seat ? 1 : 0];
    c.thrust = v[0]; c.nose = {v[1], v[2], v[3]}; c.belly = {v[4], v[5], v[6]}; c.maxRate = v[7]; c.shove = {v[8], v[9], v[10]};
    bool* const all[] = {&c.useMain, &c.useLanding, &c.useAbort, &c.separateStage, &c.separateCapsule, &c.drogues, &c.mains, &c.legs, &c.dumpPropellant, &c.isolateRcs};
    for (size_t i = 0; i < std::size(all); ++i) *all[i] = bits >> i & 1;
}
// time, finished, score, crew health, crew fate, ship fate
SALVUS_API void sim_outcome(void* f, double* out) {
    const Sim& s = static_cast<Single*>(f)->sim;
    const Outcome& o = s.outcome();
    const double all[6] = {s.time(), double(o.finished), o.score(), o.crewHealth, double(o.crew), double(o.ship)};
    std::copy(all, all + 6, out);
}
