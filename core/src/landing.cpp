#include "salvus/landing.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {
namespace {

constexpr double kTipped = 2.5;                       // m, how far the legs reach below the engines
constexpr double kStuckFor = 0.5;                     // s until the computer gives up on a part that does not follow
Vec3 flat(const Vec3& v) { return {v.x, 0, v.z}; }
Broad dragOf(const Module& m) { return Broad(1.05 * kPi * m.radius * m.radius); }

}  // namespace

// ---- What a flight starts with ---------------------------------------------------------------

Scenario landingScenario(uint64_t seed, double trouble) {
    Rng r(seed * 0x9E3779B97F4A7C15ull + 0x1A9D);
    Scenario s;
    s.id = "booster-landing";
    s.title = "Bring the booster home";
    s.summary = "The booster falls back to the base. Something on it may be broken.";
    s.start = StartPoint::Return;
    s.strike = s.landing = s.vary = true;
    s.design.booster = landingBooster();
    Falling& f = s.falling;
    f.height = r.range(58000, 70000);
    f.down = r.range(850, 1200);
    f.along = r.range(60, 280);
    f.heading = kPi + r.range(-0.5, 0.5);             // it comes back from over the sea
    const double miss = 2500 * std::sqrt(r.uniform()), way = r.range(0, 2 * kPi);
    f.missEast = miss * std::cos(way); f.missSouth = miss * std::sin(way);
    f.fuel = r.range(17000, 30000);
    if (!r.chance(trouble)) return s;

    double when = r.chance(0.35) ? 0 : r.range(1, 95);
    for (int n = r.chance(0.35) ? 2 : 1; n > 0; --n) {
        Hazard h;
        h.target = ModuleKind::Booster;
        h.time = when;
        h.azimuth = r.range(0, 2 * kPi);
        h.height = r.uniform();
        h.severity = r.uniform();
        const double pick = r.uniform();
        if (pick < 0.30) { h.type = HazardType::EngineFailure; h.severity = (1 + r.index(5)) / 9.0; }
        else if (pick < 0.40) h.type = HazardType::EngineExplosion;
        else if (pick < 0.55) { h.type = HazardType::TankLeak; h.hole = r.range(0.01, 0.10); if (r.chance(0.6)) h.height *= 0.03; }
        else if (pick < 0.65) h.type = HazardType::Fire;
        else if (pick < 0.77) { h.type = HazardType::GimbalJam; h.severity *= 0.6; }
        else if (pick < 0.87) h.type = HazardType::FinLoss;
        else if (pick < 0.91) h.type = HazardType::StuckThruster;
        else if (pick < 0.95) { h.type = HazardType::LandingGearFault; h.severity *= 0.5; }
        else { h.type = HazardType::Meteoroid; h.severity *= 0.5; }
        s.hazards.push_back(h);
        when += r.range(1, 40);
    }
    return s;
}

Body Sim::comingHome() const {
    const Falling& f = scenario_.falling;
    Body b;
    b.id = 1;
    b.modules = {build(scenario_.design.booster, guesses_)};
    b.modules[0].fill(f.fuel);
    b.updateMassProperties();
    const Vec3 v{f.along * std::cos(f.heading), -f.down, f.along * std::sin(f.heading)};
    const Vec3 goal = planet::kLandingSite + Vec3{f.missEast, 0, f.missSouth};
    Vec3 from = goal + Vec3{0, f.height, 0} - flat(v) * (f.height / f.down);
    for (int i = 0; i < 3; ++i) {
        b.pos = planet::toInertial(from, 0);
        b.vel = planet::airVelocity(b.pos) + v;
        from += flat(goal - predictImpact(b.pos, b.vel, 0, b.mass, dragOf(b.modules[0]), 0, &weather_).pos);
    }
    b.pos = planet::toInertial(from, 0);
    b.vel = planet::airVelocity(b.pos) + v;
    Rng r(seed_ ^ 0xB005ull);
    b.rot = lookAlong(normalize(-v) + Vec3{r.range(-1, 1), 0, r.range(-1, 1)} * 0.05, {0, 0, 1});
    b.spin = r.direction() * r.range(0, 0.02);
    b.status = BodyStatus::Flying;
    return b;
}

// ---- What the booster's own computer finds out ------------------------------------------------

// Engines are found dead when they quit, or when they do not answer a start. A bell or fin is called stuck when it
// does not go where it is told.
void Sim::watchBooster(Body& b) {
    Module& m = b.modules[0];
    Systems& y = systems_;
    const double over = b.dynamicPressure / (1000 * guesses_[Guess::EntryPressure]) - 1;
    if (over > 0) m.hull -= 0.5 * over * kStep;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        const Engine& e = m.engines[i];
        const EngineControl& c = controls.booster[i];
        if (e.throttle > 0.05) y.engineUsed[i] = true;
        else if (c.throttle <= 0) y.engineUsed[i] = false;
        y.engineAsked[i] = c.throttle > 0 && (!e.usable() || e.throttle < 0.005) ? y.engineAsked[i] + kStep : 0;
        if (!e.usable() && y.engineAsked[i] > (y.engineUsed[i] ? 0.2 : 1.0)) y.engineFailed[i] = true;
        const double lim = e.maxGimbal;
        const bool off = std::abs(e.gimbalX - clamp(c.gimbalX, -lim, lim)) + std::abs(e.gimbalZ - clamp(c.gimbalZ, -lim, lim)) > 1 * kDeg;
        // a healthy bell moves towards its order, if slowly
        bellOff_[i] = off && e.gimbalJammed ? bellOff_[i] + kStep : std::max(0.0, bellOff_[i] - 0.02 * kStep);
    }
    for (size_t i = 0; i < m.vanes.size(); ++i) {
        const bool off = std::abs(m.vanes[i].deflection - clamp(controls.vanes[i], -1, 1)) > 0.05;
        vaneOff_[i] = off && m.vanes[i].jammed ? vaneOff_[i] + kStep : std::max(0.0, vaneOff_[i] - 0.02 * kStep);
    }
}

// `b` starts as the truth. Take out all that no gauge shows.
void Sim::seeBooster(Body& b) const {
    Module& m = b.modules[0];
    const Module design = scenario_.vary ? build(scenario_.design.booster) : m;
    m.dryMass = design.dryMass;
    m.hull = m.legs = m.fins = m.avionics = 1;
    m.fire = m.leak = m.brokenLines = 0;
    for (size_t i = 0; i < m.engines.size(); ++i) {
        Engine& e = m.engines[i];
        e.health = systems_.engineFailed[i] ? 0 : 1;
        e.ispVac = design.engines[i].ispVac;
        e.startTime = design.engines[i].startTime;
        e.throttleTime = design.engines[i].throttleTime;
        e.gimbalJammed = bellOff_[i] > kStuckFor;
    }
    for (size_t i = 0; i < m.vanes.size(); ++i) { m.vanes[i].health = 1; m.vanes[i].jammed = vaneOff_[i] > kStuckFor; }
    for (size_t i = 0; i < m.jets.size(); ++i) { m.jets[i].health = 1; m.jets[i].stuck = false; }
    m.prop = 0;
    for (size_t i = 0; i < 2; ++i) {
        m.tanks[i].mass = gauges_.boosterTanks[i].level * m.tanks[i].capacity;
        m.tanks[i].pressure = gauges_.boosterTanks[i].pressure;
        m.prop += m.tanks[i].mass;
    }
    m.bayTemp = gauges_.boosterBayTemp;
}

// ---- One flight --------------------------------------------------------------------------------

void LandingFlight::reset(uint64_t seed, double trouble) {
    sim_.reset(landingScenario(seed, trouble), seed);
    last_ = {0, 0, -1};
    burning_ = false;
    known_ = {};
    lastFuel_ = -1;
    look();
}

double LandingFlight::mostLean() const {
    const Body* b = sim_.seen(kStack);
    return std::min(15 * kDeg, 9000 / std::max(1.0, b ? b->dynamicPressure : 0));
}

void LandingFlight::look() {
    const Body* b = sim_.seen(kStack);
    if (!b) return;
    const Quat ground = planet::groundRotation(sim_.time());
    Known& k = known_;
    const Module& m = b->modules[0];
    k.pos = planet::toGround(b->pos, sim_.time()) - planet::kLandingSite;
    k.vel = ground.unrotate(b->vel - planet::airVelocity(b->pos));
    k.air = ground.unrotate(airspeed(*b));
    k.nose = ground.unrotate(b->rot.rotate({0, 1, 0}));
    k.height = planet::altitude(b->pos) - (b->cg + kTipped) * std::max(0.0, k.nose.y);
    // Through the air while the fins steer, over the ground for the landing. Straight up once it is slow
    k.back = normalize(-lerp(k.vel, k.air, smoothstep(800, 3000, k.height)) + Vec3{0, 12, 0});
    if (k.back.y < 0.5) k.back = normalize(Vec3{k.back.x, 0.6 * std::max(1e-6, std::hypot(k.back.x, k.back.z)), k.back.z});
    k.mass = b->mass;
    const double fuel = m.prop;
    double burned = 0;
    for (const Engine& e : m.engines) burned += e.massFlow();
    const double dt = kStepsEach * Sim::kStep;
    if (lastFuel_ >= 0) k.lost += ((lastFuel_ - fuel) / dt - burned - k.lost) * (dt / 6);
    lastFuel_ = k.fuel = fuel;
    k.strongest = 0;
    k.engines = 0;
    for (const Engine& e : m.engines) if (e.ready()) { k.strongest += e.thrustSea; ++k.engines; }
    // One engine beside the middle cannot hold the booster straight. Two or more together can
    const Engine& middle = m.engines[0];
    k.weakest = middle.thrustSea * middle.minThrottle * (middle.ready() ? 1 : 2);
    const double down = std::max(0.0, -k.vel.y);
    k.stopPush = 1 + down * down / (2 * std::max(1.0, k.height)) / planet::kG0;
    const Impact hit = predictImpact(b->pos, b->vel, sim_.time(), b->mass, dragOf(m), 0, &sim_.weather());
    k.falls = hit.valid ? flat(hit.pos - planet::kLandingSite) : flat(k.pos);
}

void LandingFlight::act(const float action[kActions]) {
    for (int i = 0; i < kActions; ++i) last_[size_t(i)] = std::isfinite(action[i]) ? std::clamp(action[i], -1.f, 1.f) : 0.f;
    // Starting an engine is a decision, not a flicker: a little slack between on and off
    const double want = last_[2];
    burning_ = burning_ ? want > -0.6 : want > -0.4;
    const Vec3& up = known_.back;
    const Vec3 east = normalize(reject({1, 0, 0}, up)), south = cross(east, up);
    Vec3 lean = east * double(last_[0]) + south * double(last_[1]);
    if (length(lean) > 1) lean = normalize(lean);
    LandingOrder o;
    o.nose = normalize(up + lean * std::tan(mostLean()));
    o.push = burning_ ? 1 + 4 * std::max(0.0, want + 0.5) / 1.5 : 0;
    fly(o);
}

void LandingFlight::fly(const LandingOrder& order) {
    const double lean = mostLean();
    for (int i = 0; i < kStepsEach && !over(); ++i) {
        const Body* b = sim_.seen(kStack);
        if (!b) break;
        const Quat ground = planet::groundRotation(sim_.time());
        Command& c = sim_.command[kStack];
        // Too much side wind breaks the hull, whoever asks for it
        Vec3 nose = normalize(order.nose);
        if (const double off = angleBetween(nose, known_.back); off > lean) nose = normalize(nlerp(Quat{}, fromTo(known_.back, nose), lean / off).rotate(known_.back));
        c.nose = ground.rotate(nose);
        c.belly = ground.rotate({0, 0, 1});
        c.maxRate = 0.25;
        c.thrust = std::max(0.0, order.push) * planet::kG0 * b->mass;
        c.avoid = 0;
        for (size_t k = 0; k < b->modules[0].engines.size(); ++k) if (b->modules[0].engines[k].gimbalJammed) c.avoid |= 1u << k;
        // These need no judgement: legs out five seconds before the ground, and the bottle into a fire
        const double height = planet::altitude(b->pos) - b->cg - kTipped, down = -dot(b->vel, normalize(b->pos));
        if (height < 60 || (height < 500 && height < 5 * down)) c.legs = true;
        if (b->modules[0].bayTemp > 453) sim_.controls.boosterPurge = true;
        sim_.step();
    }
    look();
}

void LandingFlight::observe(float out[kObservation]) const {
    int n = 0;
    auto put = [&](double v) { if (n < kObservation) out[n++] = float(std::isfinite(v) ? clamp(v, -5, 5) : 0); };
    std::fill(out, out + kObservation, 0.f);
    const Body* b = sim_.seen(kStack);
    if (!b) return;
    const Module& m = b->modules[0];
    const Known& k = known_;
    const Gauges& g = sim_.gauges();
    const Quat ground = planet::groundRotation(sim_.time());

    // Where it is and where it goes, near and far
    put(k.height / 30000); put(clamp(k.height / 2000, 0, 2)); put(clamp(k.height / 200, 0, 2)); put(std::log1p(std::max(0.0, k.height)) / 5 - 1);
    for (double size : {5000.0, 300.0, 30.0}) { put(k.pos.x / size); put(k.pos.z / size); }
    for (double size : {2000.0, 200.0}) { put(k.falls.x / size); put(k.falls.z / size); }
    put(k.vel.y / 500); put(k.vel.y / 50); put(k.vel.y / 8);
    for (double size : {200.0, 15.0}) { put(k.vel.x / size); put(k.vel.z / size); }
    put(k.air.y / 500); put(k.air.x / 50); put(k.air.z / 50);
    put(k.stopPush / 3); put(k.height / std::max(5.0, -k.vel.y) / 20);
    // How it lies and turns
    put(k.nose.x * 4); put(k.nose.y); put(k.nose.z * 4);
    put((k.nose.x - k.back.x) * 5); put((k.nose.z - k.back.z) * 5); put(k.back.x * 4); put(k.back.z * 4);
    const Vec3 spin = ground.unrotate(b->rot.rotate(b->spin));
    put(spin.x * 10); put(spin.y * 10); put(spin.z * 10);
    put(b->felt.x); put(b->felt.y / 3); put(b->felt.z);
    put(b->dynamicPressure / 40000); put(b->mach / 3); put(mostLean() / (15 * kDeg));
    // Tanks, fire, and what the engines can do
    put(k.fuel / 15000); put(clamp(k.fuel / 3000, 0, 2)); put(k.lost / 200); put(k.mass / 50000);
    for (const Tank& t : m.tanks) { put(t.mass / t.capacity * 30); put(t.pressure / Tank::kPressure); }
    put((m.bayTemp - 288) / 500); put(m.purged ? 1 : 0); put(m.rcsProp / 600); put(m.legsDeployed ? 1 : 0);
    put(k.strongest / k.mass / 100); put(k.weakest / k.mass / 20);
    for (size_t i = 0; i < 9; ++i) {
        const bool there = i < m.engines.size();
        put(there ? g.booster[i].chamberPressure : 0);
        put(!there || g.booster[i].failed ? 0 : m.engines[i].gimbalJammed ? 0.5 : 1);
        put(there ? m.engines[i].lights / 2.0 : 0);
    }
    for (size_t i = 0; i < 4; ++i) { const bool there = i < m.vanes.size(); put(there ? m.vanes[i].deflection : 0); put(there && !m.vanes[i].jammed ? 1 : 0); }
    // Forecast, and what was asked for last
    const Vec3 here = sim_.weather().forecast(std::max(10.0, k.height), sim_.time()), low = sim_.weather().forecast(10, sim_.time());
    put(here.x / 30); put(here.z / 30); put(low.x / 10); put(low.z / 10);
    for (float a : last_) put(a);
    put(burning_ ? 1 : 0);
    // The rocket itself, as its data sheet says. The same on every flight for now: room for training on other rockets
    const Engine& e = m.engines[0];
    put(m.dryMass / 40000); put(m.length / 50); put(m.radius / 5); put(b->cg / 20); put(b->inertiaSide / 1e7);
    put(double(m.engines.size()) / 9); put(e.thrustSea / 1.5e6); put(e.minThrottle); put(e.maxGimbal / (10 * kDeg)); put(e.ispVac / 350);
    put(m.limits.legSpeed / 6);
}

void LandingFlight::truth(float out[kTruth]) const {
    int n = 0;
    auto put = [&](double v) { if (n < kTruth) out[n++] = float(std::isfinite(v) ? clamp(v, -5, 5) : 0); };
    std::fill(out, out + kTruth, 0.f);
    const Body* b = sim_.stack();
    if (!b) return;
    const Module& m = b->modules[0];
    const Guesses& g = sim_.guesses();
    for (const Engine& e : m.engines) put(e.usable() ? e.gimbalJammed ? 0.5 : 1 : 0);
    for (const Vane& f : m.vanes) put(f.jammed ? -f.health : f.health);
    put(m.hull); put(m.legs); put(m.fins); put(m.fire); put(m.fuse / 50); put(m.nextEngine / 20); put(m.brokenLines / 3); put(m.leak / 200);
    put(m.tanks[0].hole * 200); put(m.tanks[1].hole * 200); put(m.jetStuck() ? 1 : 0); put((m.dryMass - 35600) / 5000); put(b->overload);
    for (Guess q : {Guess::EngineEfficiency, Guess::EngineStart, Guess::ThrottleTime, Guess::GimbalRate, Guess::LegSpeed, Guess::NoseDrag, Guess::SideDrag, Guess::FlapForce, Guess::Gusts, Guess::BendStrength})
        put(2 * (g[q] - info(q).value) / (info(q).high - info(q).low));
    const Vec3 wind = planet::groundRotation(sim_.time()).unrotate(b->wind);
    put(wind.x / 30); put(wind.z / 30); put(b->thick * 5 - 5);
    // What is still to go wrong
    double next = 1e9;
    for (const Hazard& h : sim_.scenario().hazards) if (h.time > sim_.time()) next = std::min(next, h.time - sim_.time());
    put(next < 1e8 ? std::exp(-next / 20) : 0);
}

double LandingFlight::promise() const {
    if (over()) return 0;
    const Known& k = known_;
    const double low = 1 - smoothstep(100, 1500, k.height), miss = lerp(length(k.falls), std::hypot(k.pos.x, k.pos.z), low * 0.5);
    const double tilt = angleBetween(k.nose, {0, 1, 0}) / (20 * kDeg);
    return -(0.20 * (1 - std::exp(-miss / 800)) + 0.15 * (1 - std::exp(-miss / 60)) + 0.25 * std::min(1.0, length(k.vel) / 400) +
             0.25 * clamp((k.stopPush - 1) / 8, 0, 1) + 0.15 * low * std::min(1.0, tilt));
}

// What counts as a good flight. In words, for people: train/README.md
LandingScore LandingFlight::score() const {
    LandingScore s;
    const Sim::Touch& t = sim_.touch();
    const Body* b = sim_.stack();
    s.landed = b && b->status == BodyStatus::Landed;
    if (s.landed) {
        const Module& m = b->modules[0];
        s.standing = 50;
        s.onTarget = 25 * (t.off < 10 ? 1 : std::exp(-(t.off - 10) / 60));
        s.soft = 15 * clamp((6 - std::hypot(t.down, t.slide)) / 4, 0, 1);
        int good = 0;
        for (const Engine& e : m.engines) good += e.usable();
        s.reusable = m.hull > 0.7 && m.legs > 0.6 ? 10 : 0;
    } else if (t.happened) {
        s.crash = 20 * std::exp(-std::hypot(t.down, t.slide) / 50) * (0.5 + 0.5 * std::exp(-t.off / 200));
    }
    s.total = s.standing + s.onTarget + s.soft + s.reusable + s.crash;
    return s;
}

// ---- The rules ------------------------------------------------------------------------------------

LandingOrder LandingPilot::decide(const LandingFlight& f) {
    const LandingFlight::Known& k = f.known();
    LandingOrder o;
    o.nose = k.back;
    const Body* b = f.sim().seen(kStack);
    if (!b) return o;
    const double down = std::max(0.0, -k.vel.y), lean = f.mostLean(), air = b->dynamicPressure, area = kPi * 9;
    // Plan on a gentle push with some in reserve, but on no less than the engines that are left can give without tipping it over
    const double weight = k.mass * planet::kG0, plan = clamp(2.2, std::min(1.25 * k.weakest, 0.8 * k.strongest) / weight, std::max(1.3, 0.7 * k.strongest / weight));
    const Vec3 off = flat(k.falls);

    // First burn: slow down until the thick air will not press harder than the engines can take
    const double worst = 1.3 * k.mass / (1.05 * area) * dot(k.vel, k.vel) / (2 * 2.718 * 7000);
    if (!slowed_ && k.height < 52000 && k.height > 15000 && worst > kAirPush && k.fuel > 9000) {
        entry_ = true;
        o.push = 4;
        o.nose = normalize(k.back - normalize(off, Vec3{}) * std::tan(lean * std::min(1.0, length(off) / 1500)));
        return o;
    }
    if (entry_) slowed_ = true;                       // once only: each engine has two starts left

    const double drag = air * 1.05 * area / k.mass / planet::kG0, wait = lit_ ? 0 : 2.6 * down;      // g, and m it falls before the engines push
    const double need = 1 + down * down / (2 * std::max(1.0, k.height - wait)) / planet::kG0 - 0.4 * drag;
    if (!lit_ && k.height < 6000 && (need > plan || k.height < wait)) lit_ = true;
    // How hard the air pushes the hull sideways for each rad it leans. Always away from the side the nose leans to
    const double lift = 140 * air;
    if (!lit_) {
        o.nose = normalize(k.back + normalize(off, Vec3{}) * std::tan(lean * std::min(1.0, length(off) / 300)));
        return o;
    }
    // Come down ever slower: what a steady push still stops, and 1.5 m/s at the ground
    const double h = std::max(0.3, k.height);
    o.push = clamp(1 + (down * down - 2.25) / (2 * h) / planet::kG0 - 0.4 * drag, 1, 6);
    if ((k.vel.y > 1 && k.height > 5) || (h < 1.5 && down < 1)) o.push = 0;
    // Sideways: be over the pad, and stand still there, when the ground comes. Engines push to the side the nose leans to
    const double left = clamp(2 * h / std::max(3.0, down), 1.5, 12), side = std::max(1.0, o.push) * k.mass * planet::kG0 - lift;
    // In the last metres standing still matters more than the middle of the pad
    const double there = smoothstep(15, 120, h);
    const Vec3 want = (flat(k.pos) * (-6 * there / (left * left)) - flat(k.vel) * (lerp(1.6, 4, there) / left)) * k.mass;      // N
    const double most = lerp(4, 15, clamp(h / 100, 0, 1)) * kDeg;
    Vec3 tip = want / (std::abs(side) < 2e5 ? 1e9 : side);
    if (length(tip) > most) tip = normalize(tip) * most;
    o.nose = normalize(Vec3{0, 1, 0} + tip);
    return o;
}

void flyDownTo(LandingFlight& flight, double from) {
    LandingPilot pilot;
    while (!flight.over() && flight.known().height > from) flight.fly(pilot.decide(flight));
}

}  // namespace salvus
