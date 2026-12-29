#include "salvus/voyage.hpp"

#include <cstdio>
#include "salvus/planet.hpp"

namespace salvus {
namespace {

constexpr double kDay = 86400, kParking = 300000, kG = planet::kG0;
constexpr double kRobots = 1400;        // kg in the hold

std::string print(const char* f, double a, double b = 0) {
    char s[200];
    std::snprintf(s, sizeof s, f, a, b);
    return s;
}
Vec3 turned(const Vec3& v, const Vec3& axis, double angle) { return axisAngle(axis, angle).rotate(v); }
double energy(const Body& b, double mu) { return dot(b.vel, b.vel) / 2 - mu / length(b.pos); }

// Height of the lowest point of a path round a body
double lowest(const Vec3& pos, const Vec3& vel, double mu) {
    const double h2 = dot(cross(pos, vel), cross(pos, vel)), e2 = 1 + 2 * (dot(vel, vel) / 2 - mu / length(pos)) * h2 / (mu * mu);
    return h2 / mu / (1 + std::sqrt(std::max(0.0, e2)));
}
// Seconds until that point, negative once past it
double timeToLowest(const Vec3& pos, const Vec3& vel, double mu) {
    const double r = length(pos), E = dot(vel, vel) / 2 - mu / r, a = -mu / (2 * E), rv = dot(pos, vel);
    if (E > 0) {
        const double n = std::sqrt(mu / (-a * a * a)), eCosh = 1 - r / a, eSinh = rv / std::sqrt(-mu * a);
        const double e = std::sqrt(std::max(1.0, eCosh * eCosh - eSinh * eSinh)), F = std::asinh(eSinh / e);
        return -(eSinh - F) / n;
    }
    const double n = std::sqrt(mu / (a * a * a)), eCos = 1 - r / a, eSin = rv / std::sqrt(mu * a), M = std::atan2(eSin, eCos) - eSin;
    return (M > 0 ? 2 * kPi - M : -M) / n;
}

const std::vector<Vec3>& waypoints(World w) {     // interesting rocks for the rover to visit
    static std::vector<Vec3> lists[2];
    std::vector<Vec3>& v = lists[w == World::Mars];
    if (v.empty()) {
        for (const Boulder& b : boulders(w)) {
            const double r = std::hypot(b.x, b.z);
            if (b.size < 0.7 || r < 32 || r > 170) continue;
            const Vec3 stop = Vec3{b.x, 0, b.z} * (1 - (b.size + 2.2) / r);
            bool apart = true;
            for (const Vec3& o : v) apart = apart && length(o - stop) > 28;
            if (apart) v.push_back(stop);
            if (v.size() == 8) break;
        }
        if (v.empty()) v.push_back({40, 0, 10});
    }
    return v;
}

}  // namespace

const std::vector<Destination>& destinations() {
    static const double from = secondsAt(2028, 1, 1);
    static const std::vector<Destination> list = {
        {World::Moon, "moon", "The Moon", "Three days out. Brake into orbit, come down on a grey plain between craters, and send out the rover.", 100000, from, 3, 4.2},
        {World::Mars, "mars", "Mars", "Seven months out. Dive belly first through thin air, turn, and land between red table mountains.", 250000, from, 150, 330},
        {World::Venus, "venus", "Venus", "Fly past the brightest planet. Its air would crush any ship that tried to land.", 5000000, from, 90, 200},
        {World::Mercury, "mercury", "Mercury", "Fly past the smallest planet, burnt and full of craters.", 700000, from, 70, 170},
        {World::Jupiter, "jupiter", "Jupiter", "Two years or more to the largest planet of all.", 140000000, from, 650, 1200},
        {World::Saturn, "saturn", "Saturn", "Years in the dark, then the rings.", 110000000, from, 1500, 2900},
        {World::Uranus, "uranus", "Uranus", "A pale world lying on its side.", 45000000, from, 3600, 7000},
        {World::Neptune, "neptune", "Neptune", "The last planet. Nobody has been back since 1989.", 40000000, from, 5500, 12500},
        {World::Sun, "sun", "The Sun", "Burn every drop to fall as close to the Sun as this rocket can.", 0, from, 0, 0},
    };
    return list;
}
const Destination* findDestination(const std::string& id) {
    for (const Destination& d : destinations()) if (id == d.id) return &d;
    return nullptr;
}

const char* name(Leg l) {
    switch (l) {
        case Leg::Waiting: return "In Earth orbit";
        case Leg::Depart: return "Leaving Earth";
        case Leg::Cruise: return "Cruise";
        case Leg::Correct: return "Course correction";
        case Leg::Arrive: return "Braking into orbit";
        case Leg::Orbit: return "In orbit";
        case Leg::Lower: return "Leaving orbit";
        case Leg::Entry: return "Coming down";
        case Leg::Brake: return "Braking burn";
        case Leg::Land: return "Landing";
        case Leg::Down: return "Landed";
        case Leg::Past: return "Flying past";
        default: return "Lost";
    }
}

// ---- planning -------------------------------------------------------------------------------

void Voyage::reset(const Destination& d) {
    const bool hand = byHand;
    to_ = &d;
    leg_ = Leg::Waiting;
    owed_ = throttle_ = legs_ = tgo_ = fixLeft_ = 0;
    fixes_ = driving = waypoint_ = droneGoal_ = 0;
    boosterGone_ = sited_ = landingEngines_ = lined_ = false;
    byHand = hand;
    lastTrail_ = thirdAt_ = -1e18;
    stick = {}; input = {}; rover_ = {}; drone_ = {};
    notes_.clear(); trail_.clear(); verdict_.clear();
    ship_ = {}; spent_ = {};
    ship_.id = 1; spent_.id = 2;
    ship_.modules = {makeBooster(), makeShip(), makeCapsule()};
    ship_.modules[1].dryMass += kRobots;
    ship_.updateMassProperties();
    centre_ = World::Earth;
    plan();
    placeInOrbit();
    recentre();
}

void Voyage::plan() {
    const double mu = info(World::Earth).mu, r0 = info(World::Earth).radius + kParking;
    const double from = to_->departAfter;
    if (to_->world == World::Sun) {         // straight back along the Earth's own path, with all there is
        start_ = from + 40 * kDay;
        arrive_ = 0;
        wanted_ = 1e18;
        plane_ = pole(World::Earth);
        return;
    }
    if (to_->world == World::Moon) {        // go when the Moon will be half lit seen from the Earth
        start_ = from + 6 * kDay;
        arrive_ = start_ + 3.35 * kDay;
        const Vec3 moon = worldPosition(World::Moon, arrive_) - worldPosition(World::Earth, arrive_);
        plane_ = normalize(reject(pole(World::Earth), normalize(moon)));
        const double top = length(moon) * 1.04;     // a little beyond, so it gets there in about three days
        wanted_ = -mu / (r0 + top);
        return;
    }
    double best = 1e30, day = 0, days = 0;
    auto cost = [&](double depart, double trip, Vec3* out) {
        const Vec3 r1 = worldPosition(World::Earth, depart), r2 = worldPosition(to_->world, depart + trip);
        Vec3 v1, v2;
        if (!lambert(r1, r2, trip, info(World::Sun).mu, {0, 0, 1}, v1, v2)) return 1e30;
        const Vec3 leave = v1 - worldVelocity(World::Earth, depart), reach = v2 - worldVelocity(to_->world, depart + trip);
        if (out) *out = leave;
        const double go = std::sqrt(dot(leave, leave) + 2 * mu / r0) - std::sqrt(mu / r0);
        if (!to_->landable()) return go + 0.02 * length(reach) + 3e-6 * trip;    // rather not wait for ever
        const double m = info(to_->world).mu, r = info(to_->world).radius + to_->closest;
        return go + std::sqrt(dot(reach, reach) + 2 * m / r) - std::sqrt(m / r);
    };
    const double width = (to_->longest - to_->shortest) / 40;
    for (int i = 0; i < 160; ++i) for (int k = 0; k <= 40; ++k) {
        const double d = i * 5.0, l = to_->shortest + k * width, c = cost(from + d * kDay, l * kDay, nullptr);
        if (c < best) { best = c; day = d; days = l; }
    }
    for (double s = 2.5, w = width / 2; s > 0.1; s /= 2, w /= 2) {
        const double d0 = day, l0 = days;
        for (int i = -1; i <= 1; ++i) for (int k = -1; k <= 1; ++k) {
            const double c = cost(from + (d0 + i * s) * kDay, (l0 + k * w) * kDay, nullptr);
            if (c < best) { best = c; day = d0 + i * s; days = l0 + k * w; }
        }
    }
    start_ = from + day * kDay;
    arrive_ = start_ + days * kDay;
    cost(start_, days * kDay, &fix_);       // the speed it must keep once clear of the Earth
    wanted_ = dot(fix_, fix_) / 2;
    plane_ = normalize(reject(pole(World::Earth), normalize(fix_)));
}

// Fly the burn once in a quick rehearsal, see which way it comes out, and turn the starting
// place in the orbit by the error. Gravity looks the same from every side, so this is exact.
void Voyage::placeInOrbit() {
    const double mu = info(World::Earth).mu, r0 = info(World::Earth).radius + kParking;
    const Vec3 first = anyPerpendicular(plane_);
    t_ = start_;
    auto put = [&](double angle) {
        const Vec3 at = turned(first, plane_, angle), ahead = cross(plane_, at);
        ship_.pos = at * r0;
        ship_.vel = ahead * std::sqrt(mu / r0);
        ship_.rot = lookAlong(ahead, at);
        ship_.spin = {};
    };
    put(0);
    const Voyage saved = *this;
    enter(Leg::Depart);
    say("");
    for (int i = 0; i < 100000 && leg_ == Leg::Depart; ++i) step(0.05);
    Vec3 out, want;
    if (to_->world == World::Moon) {
        const double reach = length(worldPosition(World::Moon, arrive_) - worldPosition(World::Earth, arrive_));
        double t = t_, last = 0;
        while (t < t_ + 6 * kDay) {         // coast until as far out as the Moon
            const double h = std::max(5.0, 0.02 * std::sqrt(std::pow(length(ship_.pos), 3) / mu));
            const Vec3 a = ship_.pos * (-mu / std::pow(length(ship_.pos), 3)), mid = ship_.pos + ship_.vel * (h / 2) + a * (h * h / 8);
            const Vec3 am = mid * (-mu / std::pow(length(mid), 3));
            ship_.pos += ship_.vel * h + am * (h * h / 2);
            ship_.vel += am * h;
            t += h;
            const double r = length(ship_.pos);
            if (r >= reach || r < last) break;
            last = r;
        }
        out = normalize(ship_.pos);
        *this = saved;
        arrive_ = t;
        want = normalize(worldPosition(World::Moon, t) - worldPosition(World::Earth, t));
        plane_ = normalize(reject(plane_, want));
    } else {
        // Direction it ends up going once far away
        const Vec3 r = ship_.pos, v = ship_.vel, h = cross(r, v), e = cross(v, h) / mu - normalize(r);
        const double ecc = length(e), far = std::acos(clamp(-1 / ecc, -1, 1));
        out = turned(e / ecc, normalize(h), far);
        *this = saved;
        want = to_->world == World::Sun ? normalize(-worldVelocity(World::Earth, t_)) : normalize(fix_);
        plane_ = normalize(reject(plane_, want));
    }
    // `out` was measured in the first plane; find its angle from the start there, and use it in the final plane.
    const Vec3 start = normalize(saved.ship_.pos), side = cross(saved.plane_, start);
    const double swept = std::atan2(dot(out, side), dot(out, start));
    const double lead = 75 * std::sqrt(mu / r0) / r0;       // begin a little earlier, for a look round
    const Vec3 at = turned(want, plane_, -swept - lead), ahead = cross(plane_, at);
    ship_.pos = at * r0;
    ship_.vel = ahead * std::sqrt(mu / r0);
    ship_.rot = lookAlong(ahead, at);
    start_ = t_ = saved.t_ - 75;
    enter(Leg::Waiting);
    say(std::string("Tanks filled in orbit. Next stop: ") + info(to_->world).name);
}

// ---- where things are -----------------------------------------------------------------------

double Voyage::altitude() const { return length(ship_.pos) - info(centre_).radius; }
Quat Voyage::siteRotation(double t) const {
    if (!sited_) return lookAlong(siteUp_, siteEast_);
    const Quat w = worldRotation(centre_, t);
    return lookAlong(w.rotate(siteUp_), w.rotate(siteEast_));
}
Vec3 Voyage::toSite(const Vec3& p, double t) const { return siteRotation(t).unrotate(p) - Vec3{0, info(centre_).radius, 0}; }
Vec3 Voyage::fromSite(const Vec3& p, double t) const { return siteRotation(t).rotate(p + Vec3{0, info(centre_).radius, 0}); }
Vec3 Voyage::sun() const { return normalize(worldPosition(World::Sun, t_) - worldPosition(centre_, t_) - ship_.pos); }
Vec3 Voyage::surfaceVelocity() const {
    if (centre_ == World::Sun || altitude() > info(centre_).radius) return ship_.vel;
    return ship_.vel - cross(pole(centre_) * (2 * kPi / info(centre_).day), ship_.pos);
}
double Voyage::height() const {
    const double feet = ship_.cg + 1.15;        // legs reach a little below the engines
    if (!sited_) return altitude() - feet;
    const Vec3 p = toSite(ship_.pos, t_);
    const double ground = std::hypot(p.x, p.z) < 60000 ? groundHeight(centre_, p.x, p.z) : 0;
    return altitude() - ground - feet;
}
double Voyage::deltaV() const {
    double mass = ship_.mass, sum = 0;
    for (const Module& m : ship_.modules) {
        if (m.kind == ModuleKind::Capsule) continue;
        const double left = m.usable();
        sum += m.engines[0].ispVac * kG * std::log(mass / (mass - left));
        mass -= m.mass();
    }
    return sum;
}

void Voyage::recentre() {
    const World w = strongest(centre_, ship_.pos, t_);
    if (w != centre_) {
        const Vec3 dp = worldPosition(centre_, t_) - worldPosition(w, t_), dv = worldVelocity(centre_, t_) - worldVelocity(w, t_);
        ship_.pos += dp; ship_.vel += dv;
        spent_.pos += dp; spent_.vel += dv;
        centre_ = w;
        thirdAt_ = -1e18;
        if (w != World::Sun && w != World::Earth) say(std::string(info(w).name) + " now pulls harder than anything else");
        else if (w == World::Sun) say("Out of the Earth's reach, on our own path round the Sun");
    }
    if (!sited_) {           // a steady stand-in frame: up away from the centre at the time it was made
        siteUp_ = normalize(ship_.pos);
        siteEast_ = normalize(ship_.vel);
    }
}

// ---- engines and turning --------------------------------------------------------------------

double Voyage::thrustLimit() const {
    const double p = worldAir(centre_, altitude()).pressure;
    double sum = 0;
    const Module& m = ship_.modules[0];
    for (const Engine& e : m.engines) if ((e.group == EngineGroup::Landing) == landingEngines_) sum += e.maxThrust(p);
    return m.fed() ? sum : 0;
}
double Voyage::thrustNow() const {
    const double p = worldAir(centre_, altitude()).pressure;
    double sum = 0;
    for (const Engine& e : ship_.modules[0].engines) sum += e.throttle * e.maxThrust(p);
    return sum;
}

// Light as many engines as the push needs, in balanced pairs, each within its own range.
void Voyage::burn(double want, double h) {
    Module& m = ship_.modules[0];
    std::vector<Engine*> on;
    for (Engine& e : m.engines) if ((e.group == EngineGroup::Landing) == landingEngines_) on.push_back(&e); else e.throttleCmd = 0;
    const double full = double(on.size()) * want;
    size_t use = on.size();
    if (want > 0.001) while (use > 1 && full / double(use) < on[0]->minThrottle) --use;
    if (landingEngines_ && use == 3) use = 2;
    if (landingEngines_ && use == 1) use = 2;
    for (size_t i = 0; i < on.size(); ++i) {
        size_t k = i;
        if (!landingEngines_ && on.size() == 3 && use == 2) k = i == 0 ? 2 : i - 1;     // the outer pair without the middle one
        on[i]->throttleCmd = want > 0.001 && k < use && m.fed() ? clamp(full / double(use), on[i]->minThrottle, 1) : 0;
    }
    double flow = 0;
    for (Engine& e : m.engines) {
        e.throttle += clamp(e.throttleCmd - e.throttle, -h / 0.35, h / 0.8);
        if (e.throttle < 0.01 && e.throttleCmd == 0) e.throttle = 0;
        flow += e.massFlow();
    }
    if (flow > 0) m.burn(std::min(flow * h, m.usable()));
    if (!m.fed()) for (Engine& e : m.engines) e.throttle = 0;
    ship_.updateMassProperties();
    throttle_ = thrustLimit() > 0 ? thrustNow() / std::max(1.0, thrustLimit()) : 0;
}

// `torque` is wanted turning acceleration, body axes. The hull gives what it has.
void Voyage::turnBy(const Vec3& want, double h) {
    Body& b = ship_;
    Module& steer = b.modules[b.find(ModuleKind::Ship)];
    const double arm = 9.5, jets = 4 * 2000 * arm, push = thrustNow();
    const double side = (jets + push * std::sin(8 * kDeg) * std::max(4.0, b.cg)) / b.inertiaSide + b.dynamicPressure * 73 * 4 / b.inertiaSide;
    const double roll = (4 * 2000 * 3.0 + push * 0.10 + b.dynamicPressure * 73 * 0.6) / b.inertiaRoll;
    const Vec3 a{clamp(want.x, -side, side), clamp(want.y, -roll, roll), clamp(want.z, -side, side)};
    b.spin += a * h;
    b.rot = normalize(b.rot * Quat{1, b.spin.x * h / 2, b.spin.y * h / 2, b.spin.z * h / 2});
    // Show the parts that do the work
    for (Engine& e : b.modules[0].engines) {
        const double lim = e.maxGimbal, k = push > 0 ? 1.0 : 0.0;
        e.gimbalZ = lerp(e.gimbalZ, clamp(a.x * 2.0, -lim, lim) * k, 0.1);
        e.gimbalX = lerp(e.gimbalX, clamp(-a.z * 2.0, -lim, lim) * k, 0.1);
    }
    const double need = jets / b.inertiaSide * 0.25;
    for (size_t i = 0; i < steer.jets.size(); ++i) {
        Jet& j = steer.jets[i];
        const double up = j.pos.y > 9 ? 1 : -1;
        const Vec3 gives{up * j.push.z, 0, -up * j.push.x};     // nose jets pushing to the belly pitch it forward
        j.firing = b.dynamicPressure < 300 && gives.x * a.x + gives.z * a.z > need;
    }
    for (Flap& f : steer.flaps) {
        const double fore = f.hinge.y > 9 ? 1 : -1, q = clamp(b.dynamicPressure / 60, 0, 1);
        f.deflection += clamp(clamp(fore * a.x * -9 + f.side * a.z * 6, -0.8, 0.8) * q - f.deflection, -h * 0.75, h * 0.75);
    }
}
void Voyage::turnTo(const Vec3& nose, const Vec3& belly, double h) {
    const Quat goal = lookAlong(nose, belly);
    Quat d = ship_.rot.conj() * goal;
    if (d.w < 0) d = {-d.w, -d.x, -d.y, -d.z};
    const double half = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), angle = 2 * std::atan2(half, d.w);
    const Vec3 axis = half > 1e-9 ? Vec3{d.x, d.y, d.z} / half : Vec3{0, 1, 0};
    // Turn as fast as it can still stop
    const double a = (4 * 2000 * 9.5 + thrustNow() * 0.139 * std::max(4.0, ship_.cg) + ship_.dynamicPressure * 73 * 4) / ship_.inertiaSide;
    const double rate = std::min({0.30, std::sqrt(2 * 0.45 * a * angle), angle * 1.2});
    turnBy((axis * rate - ship_.spin) * 2.5, h);
}

Vec3 Voyage::airForce(const Vec3& v, const Quat& rot, const planet::Air& air) const {
    const double speed = length(v);
    if (air.density <= 0 || speed < 0.1) return {};
    double len = 0;
    for (const Module& m : ship_.modules) len += m.length;
    const Vec3 dir = v / speed, axis = rot.rotate({0, 1, 0});
    const double along = dot(dir, axis), across = std::sqrt(std::max(0.0, 1 - along * along));
    const double side = len * 6.0 * 0.95 + 73, q = 0.5 * air.density * speed * speed;
    const Vec3 out = normalize(axis * along - dir, Vec3{});           // from the wind towards the broad side
    const double drag = q * (side * 1.35 * across * across * across + 28.3 * (0.35 + 0.5 * std::abs(along)));
    const double lift = q * side * 1.35 * across * across * std::abs(along);
    return dir * -drag + (along > 0 ? out : -out) * -lift * (along > 0 ? -1.0 : 1.0);
}

void Voyage::dropBooster() {
    spent_ = ship_;
    spent_.id = 2;
    spent_.modules = {ship_.modules[0]};
    for (Engine& e : spent_.modules[0].engines) e.throttle = 0;
    spent_.updateMassProperties();
    const Vec3 nose = ship_.rot.rotate({0, 1, 0});
    const double low = -ship_.cg, len = ship_.modules[0].length;
    spent_.pos = ship_.pos + nose * (low + spent_.cg);
    ship_.modules.erase(ship_.modules.begin());
    ship_.updateMassProperties();
    ship_.pos += nose * (low + len + ship_.cg);
    spent_.vel -= nose * 1.5;
    spent_.spin = {0.01, 0, 0.004};
    boosterGone_ = true;
    say("Booster empty and let go. The ship carries on alone");
}

// ---- moving -----------------------------------------------------------------------------------

void Voyage::advance(double seconds) {
    owed_ += seconds;
    for (int guard = 0; owed_ > 0 && guard < 60000; ++guard) {
        if (leg_ == Leg::Down) {
            const double h = std::min(owed_, kStep);
            t_ += h; owed_ -= h;
            ship_.pos = fromSite(ship_.groundPos, t_);
            ship_.rot = siteRotation(t_) * ship_.groundRot;
            ship_.vel = cross(pole(centre_) * (2 * kPi / info(centre_).day), ship_.pos);
            burn(0, h);
            robots(h);
            continue;
        }
        if (leg_ == Leg::Lost) { t_ += owed_; owed_ = 0; break; }
        const double free = coasting();
        if (free > 2 && owed_ > 0.5 && !byHand) {
            const double h = std::min(owed_, free);
            coast(h); owed_ -= h;
        } else {
            if (owed_ < kStep) break;
            step(kStep); owed_ -= kStep;
        }
    }
}

double Voyage::coasting() const {
    switch (leg_) {
        case Leg::Waiting: return std::max(0.0, since_ + 75 - t_);
        case Leg::Cruise: case Leg::Orbit: case Leg::Past: return std::max(0.0, burnAt_ - t_);
        default: return 0;
    }
}

void Voyage::coast(double h) {
    // Short legs, so that the neighbourhood is noticed when it changes
    const double end = t_ + h;
    while (t_ < end - 1e-6) {
        const double r = length(ship_.pos), reach = 0.04 * r / std::max(1.0, length(ship_.vel));
        const double s = std::min(end - t_, std::max(20.0, reach));
        fall(centre_, ship_.pos, ship_.vel, t_, t_ + s);
        if (boosterGone_ && centre_ == World::Earth) fall(centre_, spent_.pos, spent_.vel, t_, t_ + s);
        t_ += s;
        recentre();
        if (t_ - lastTrail_ > (arrive_ > start_ ? (arrive_ - start_) / 400 : kDay / 2)) {
            trail_.push_back(worldPosition(centre_, t_) + ship_.pos - (to_->world == World::Moon ? worldPosition(World::Earth, t_) : Vec3{}));
            lastTrail_ = t_;
        }
        if (leg_ == Leg::Cruise && centre_ == World::Sun && burnAt_ > 1e17) pilot(0);
        if (leg_ == Leg::Cruise && t_ >= burnAt_) break;
    }
    ship_.spin = {};
    ship_.dynamicPressure = ship_.heatFlux = ship_.gLoad = 0;
    burn(0, 1);
    for (Module& m : ship_.modules) for (Jet& j : m.jets) j.firing = false;
    // Nose along the path, dark tiles away from the Sun
    const Vec3 nose = normalize(ship_.vel);
    const bool passing = centre_ == to_->world && centre_ != World::Sun && !to_->landable();     // heat shield to the planet
    ship_.rot = leg_ == Leg::Waiting ? lookAlong(nose, normalize(ship_.pos)) : lookAlong(nose, passing ? -normalize(ship_.pos) : -sun());
    if (t_ >= burnAt_ || leg_ == Leg::Waiting) pilot(0);
}

void Voyage::step(double h) {
    Body& b = ship_;
    b.prevPos = b.pos; b.prevRot = b.rot;
    pilot(h);
    if (leg_ == Leg::Down || leg_ == Leg::Lost) return;
    const double mu = info(centre_).mu;
    if (t_ - thirdAt_ > 2) {
        const double r = length(b.pos);
        third_ = pull(centre_, b.pos, t_) + b.pos * (mu / (r * r * r));
        thirdAt_ = t_;
    }
    const planet::Air air = worldAir(centre_, altitude());
    const Vec3 wind = surfaceVelocity();
    const double speed = length(wind);
    b.dynamicPressure = 0.5 * air.density * speed * speed;
    b.mach = air.density > 0 ? speed / air.soundSpeed : 0;
    b.heatFlux = 1.74e-4 * std::sqrt(air.density / 3) * speed * speed * speed;
    const Vec3 push = (b.rot.rotate({0, 1, 0}) * thrustNow() + airForce(wind, b.rot, air)) / b.mass;
    b.gLoad = length(push) / kG;
    b.felt = b.rot.unrotate(push) / kG;
    const double r = length(b.pos);
    b.vel += (push + b.pos * (-mu / (r * r * r)) + third_) * h;
    b.pos += b.vel * h;
    if (boosterGone_) {
        const double s = length(spent_.pos);
        spent_.vel += (spent_.pos * (-mu / (s * s * s)) + third_) * h;
        spent_.pos += spent_.vel * h;
        spent_.rot = normalize(spent_.rot * Quat{1, spent_.spin.x * h / 2, 0, spent_.spin.z * h / 2});
    }
    // The belly heats up in thin air and radiates it away again
    Module& hull = b.modules[size_t(b.find(ModuleKind::Ship))];
    hull.skinTemp += (b.heatFlux * 0.85 - 5.1e-8 * std::pow(hull.skinTemp, 4)) / 9000 * h;
    hull.skinTemp = std::max(200.0, hull.skinTemp);
    t_ += h;
    const bool legsOut = (leg_ == Leg::Land || leg_ == Leg::Brake) && sited_ && height() < 900;
    legs_ = clamp(legs_ + (legsOut ? h / 2.5 : 0), 0, 1);
    hull.legsDeployed = legs_ > 0;
    touch();
}

// ---- the crew's own flying ----------------------------------------------------------------------

void Voyage::pilot(double h) {
    Body& b = ship_;
    const double mu = info(centre_).mu;
    const Vec3 up = normalize(b.pos);
    double throttle = 0;
    Vec3 nose = normalize(b.vel), belly = up;

    switch (leg_) {
        case Leg::Waiting:
            if (t_ - since_ >= 74.9) { enter(Leg::Depart); say("Window open. All nine engines"); }
            break;
        case Leg::Depart: {
            const double gap = wanted_ - energy(b, mu), a = std::max(1.0, thrustLimit() / b.mass);
            throttle = clamp(gap / (length(b.vel) * a) / 0.6, 0.0, 1.0);
            const double gLimit = 3.5 * kG / a;       // easy on the crew as the tanks empty
            throttle = std::min(throttle, gLimit);
            Module& m = b.modules[0];
            if (m.kind == ModuleKind::Booster && m.usable() < 200) { dropBooster(); break; }
            const bool dry = m.kind == ModuleKind::Ship && deltaV() < 320;
            if (gap < 200 || dry) {
                if (m.kind == ModuleKind::Booster) dropBooster();
                enter(Leg::Cruise);
                for (Engine& e : b.modules[0].engines) e.throttle = 0;
                say(print("Engines off. Leaving at %.1f km/s", length(b.vel) / 1000));
                fixes_ = 0;
                burnAt_ = to_->world == World::Sun ? 1e18 : t_ + (to_->world == World::Moon ? 9 * 3600 : 4 * kDay);
            }
            break;
        }
        case Leg::Cruise:
            if (centre_ == to_->world && centre_ != World::Sun && !to_->landable()) belly = -up;    // heat shield to the planet
            if (to_->world == World::Sun) {
                if (centre_ == World::Sun && burnAt_ > 1e17) {
                    arrive_ = t_ + timeToLowest(b.pos, b.vel, mu);
                    burnAt_ = arrive_;
                } else if (t_ >= burnAt_ - 1) {
                    enter(Leg::Past); burnAt_ = t_ + 100000 * kDay;
                    say(print("%.0f million km from the Sun. As close as we can get", length(b.pos) / 1e9));
                    verdict_ = "Closest to the Sun. This is as far as the rocket can take us.";
                }
                break;
            }
            if (t_ < burnAt_ - 1) break;
            if (!lined_) { correct(); break; }
            if (to_->landable()) { enter(Leg::Arrive); say(std::string("Braking to be caught by ") + (to_->world == World::Moon ? "the Moon" : info(to_->world).name)); break; }
            enter(Leg::Past);
            burnAt_ = t_ + 100000 * kDay;
            say(print("Closest point, %.0f thousand km above the clouds", altitude() / 1e6));
            if (to_->world == World::Mercury) notes_.back().text = print("Closest point, %.0f km above the ground", altitude() / 1000);
            verdict_ = std::string("Flew past ") + info(to_->world).name + ". The Sun's pull carries us on.";
            break;
        case Leg::Correct:
            nose = fix_;
            belly = -sun();
            if (dot(b.rot.rotate({0, 1, 0}), nose) > 0.9995 || fixLeft_ < 0.3) {
                landingEngines_ = fixLeft_ < 60;
                throttle = clamp(fixLeft_ / std::max(0.1, thrustLimit() / b.mass) / 0.8, 0.0, 1.0);
                fixLeft_ -= thrustNow() / b.mass * h;
            }
            if (fixLeft_ < 0.05) { landingEngines_ = false; for (Engine& e : b.modules[0].engines) e.throttle = 0; enter(Leg::Cruise); }
            break;
        case Leg::Arrive: {
            landingEngines_ = false;
            // Towards a round orbit at this height
            const Vec3 level = normalize(reject(b.vel, up));
            const Vec3 gain = level * std::sqrt(mu / length(b.pos)) - b.vel;
            nose = normalize(gain);
            const double left = length(gain), a = thrustLimit() / b.mass;
            if (t_ >= target_ && dot(b.rot.rotate({0, 1, 0}), nose) > 0.99) throttle = clamp(left / a / 0.7, 0.0, 1.0);
            if (left < 1.5) {
                for (Engine& e : b.modules[0].engines) e.throttle = 0;
                enter(Leg::Orbit);
                say(print("In orbit, %.0f km up", altitude() / 1000));
                settle();
            }
            break;
        }
        case Leg::Orbit:
            if (t_ >= burnAt_ - 1) { enter(Leg::Lower); say("Burn to come down"); }
            break;
        case Leg::Lower: {
            nose = -normalize(b.vel);
            const double aim = info(centre_).radius + target_;
            const double low = lowest(b.pos, b.vel, mu);
            if (dot(b.rot.rotate({0, 1, 0}), nose) > 0.998) throttle = clamp((low - aim) / 30000, 0.12, 1.0);
            if (low <= aim) {
                for (Engine& e : b.modules[0].engines) e.throttle = 0;
                pickSite(b.pos, b.vel, t_);
                enter(Leg::Entry);
            }
            break;
        }
        case Leg::Entry: case Leg::Brake: case Leg::Land:
            if (!descend(throttle, nose, h)) return;
            belly = leg_ == Leg::Entry && centre_ == World::Mars ? normalize(surfaceVelocity()) : -sun();
            break;
        case Leg::Past:
            if (centre_ == to_->world && centre_ != World::Sun) belly = -up;     // heat shield to the planet
            break;
        default: return;
    }
    if (byHand && leg_ != Leg::Waiting && leg_ != Leg::Depart && leg_ != Leg::Correct) {
        if (leg_ == Leg::Entry && altitude() < 30000) enter(Leg::Brake);
        const double low = b.dynamicPressure > 50 || thrustNow() > 0 ? 0.35 : 0.12;      // rad/s at full stick
        turnBy((Vec3{stick.pitch, stick.roll, -stick.yaw} * low - b.spin) * 3, h);
        landingEngines_ = sited_ && height() < 3000;
        burn(stick.throttle, h);
        return;
    }
    if (h > 0) { turnTo(nose, belly, h); burn(throttle, h); }
}

// Small burn so that the path meets the aim point beside the target.
void Voyage::correct() {
    Body& b = ship_;
    const World w = to_->world;
    if (centre_ == w) {             // close: set how low it passes
        const double mu = info(w).mu, want = info(w).radius + to_->closest;
        const double r = length(b.pos), out = dot(b.vel, b.pos) / r;
        const Vec3 up = b.pos / r, level = normalize(reject(b.vel, up));
        double lo = 0, hi = 3 * length(b.vel);
        for (int i = 0; i < 60; ++i) { const double m = (lo + hi) / 2; (lowest(b.pos, up * out + level * m, mu) < want ? lo : hi) = m; }
        const Vec3 dv = up * out + level * lo - b.vel;
        ++fixes_;
        const double toGo = timeToLowest(b.pos, b.vel + dv, mu);
        const bool more = toGo > 6 * 3600 && fixes_ < 8;
        fix_ = normalize(dv); fixLeft_ = length(dv);
        if (more) burnAt_ = t_ + toGo * 0.6;
        else if (to_->landable()) {
            // Brake half before the lowest point and half after
            const double rp = want, v = std::sqrt(2 * (dot(b.vel, b.vel) / 2 - mu / r + mu / rp)) - std::sqrt(mu / rp);
            const double burnFor = v / (3 * 400000 / (b.mass * std::exp(-v / 2 / (365 * kG))));
            target_ = t_ + toGo - burnFor / 2;
            burnAt_ = target_ - 90;
        } else burnAt_ = t_ + toGo;
        if (fixLeft_ > 0.2) { enter(Leg::Correct); say(print("Correcting our path by %.1f m/s", fixLeft_)); }
        lined_ = !more;
        return;
    }
    // Far: where would we be at the time of arrival, without the target's pull? Aim beside it.
    const double when = arrive_;
    auto miss = [&](const Vec3& v, Vec3* rel) {
        Vec3 p = b.pos, q = v;
        fall(centre_, p, q, t_, when, w);
        const Vec3 at = worldPosition(centre_, when) + p - worldPosition(w, when);
        if (rel) *rel = worldVelocity(centre_, when) + q - worldVelocity(w, when);
        return at;
    };
    Vec3 v = b.vel, rel;
    for (int i = 0; i < 9; ++i) {
        const Vec3 at = miss(v, &rel);
        const double speed = length(rel), rp = info(w).radius + to_->closest;
        const Vec3 along = rel / speed, sunny = normalize(reject(worldPosition(World::Sun, when) - worldPosition(w, when), along));
        const Vec3 aim = sunny * (rp * std::sqrt(1 + 2 * info(w).mu / (rp * speed * speed)));
        const Vec3 off = at - aim;
        if (length(off) < 3000) break;
        const double d = 0.5;
        const Vec3 cx = (miss(v + Vec3{d, 0, 0}, nullptr) - at) / d, cy = (miss(v + Vec3{0, d, 0}, nullptr) - at) / d, cz = (miss(v + Vec3{0, 0, d}, nullptr) - at) / d;
        const double det = dot(cx, cross(cy, cz));
        if (std::abs(det) < 1e-30) break;
        Vec3 dv{dot(off, cross(cy, cz)) / det, dot(cx, cross(off, cz)) / det, dot(cx, cross(cy, off)) / det};
        if (length(dv) > 400) dv = normalize(dv) * 400;
        v -= dv;
    }
    const Vec3 dv = v - b.vel;
    fix_ = normalize(dv); fixLeft_ = length(dv);
    ++fixes_;
    const double left = when - t_;
    if (fixes_ >= 3 || left < 0.2 * (when - start_)) {      // next time inside the target's reach
        const double speed = length(rel), edge = std::max(info(w).influence * 0.8, 0.0) / speed;
        burnAt_ = std::max(t_ + 3600, when - edge);
        if (left < edge) burnAt_ = t_ + 3600;
    } else burnAt_ = t_ + left * 0.55;
    if (fixLeft_ > deltaV()) { say("Not enough fuel left to reach it"); fixLeft_ = 0; }
    if (fixLeft_ > 0.2) { enter(Leg::Correct); say(print("Correcting our path by %.1f m/s", fixLeft_)); }
}

// In orbit: wait for the place where the Sun stands low, so that every stone throws a shadow.
void Voyage::settle() {
    const double mu = info(centre_).mu, r = length(ship_.pos), rate = std::sqrt(mu / (r * r * r));
    const Vec3 n = normalize(cross(ship_.pos, ship_.vel)), s = sun(), at = normalize(ship_.pos);
    const bool air = centre_ == World::Mars;
    target_ = air ? 18000 : 14000;                      // low point after the burn
    // Rehearse it from here to learn how far round the landing is from the burn
    const double low = info(centre_).radius + target_, slower = std::sqrt(mu * (2 / r - 2 / (r + low)));
    double t = t_;
    Vec3 ahead;
    const Vec3 end = followDown(ship_.pos, cross(n, at) * slower, t, ahead);
    double sweep = std::atan2(dot(cross(at, end), n), dot(at, end));
    if (sweep < 0) sweep += 2 * kPi;
    double best = -1e9, when = 0;
    for (double a = 0.35; a < 2 * kPi + 0.35; a += 0.01) {
        const Vec3 p = turned(at, n, a + sweep);
        const double high = std::asin(dot(p, s)) / kDeg;
        double score = -std::abs(high - (air ? 24 : 15));
        // Come in over the day side, to an evening landing, so that the way down can be seen
        score -= 12 * dot(cross(n, p), s);
        if (score > best) { best = score; when = a / rate; }
    }
    burnAt_ = t_ + when;
}

// Follow the path down to where the braking burn has to start, and put the site below its end.
Vec3 Voyage::followDown(const Vec3& pos, const Vec3& vel, double& t, Vec3& ahead) const {
    const double mu = info(centre_).mu, R = info(centre_).radius, day = info(centre_).day;
    const Vec3 turn = pole(centre_) * (2 * kPi / day);
    Vec3 p = pos, v = vel;
    const bool air = centre_ == World::Mars;
    double r = length(p);
    for (int i = 0; i < 400000; ++i) {
        const double h = air && r - R < 130000 ? 0.05 : 0.5;
        r = length(p);
        const Vec3 up = p / r, wind = v - cross(turn, p);
        Vec3 a = p * (-mu / (r * r * r));
        if (air) {
            const Vec3 nose = normalize(up * std::sin(0.35) + normalize(reject(wind, up)) * std::cos(0.35));
            a += airForce(wind, lookAlong(nose, wind), worldAir(centre_, r - R)) / ship_.mass;
        }
        v += a * h; p += v * h; t += h;
        if (air ? r - R < 5200 : r - R < 50000 && dot(v, up) > 0) break;
    }
    const Vec3 up = normalize(p), wind = v - cross(turn, p);
    ahead = normalize(reject(wind, up));
    // Braking distance at about seven tenths of full power
    const double a = 0.72 * 3 * 390000 / (ship_.mass * 0.86), speed = length(reject(wind, up));
    const double run = air ? speed * speed / (2 * a) * 0.70 + 13 * speed : speed * speed / (2 * a) * 1.03;
    return turned(up, normalize(cross(up, ahead)), run / R);
}
void Voyage::pickSite(const Vec3& pos, const Vec3& vel, double t) {
    const bool air = centre_ == World::Mars;
    Vec3 ahead;
    const Vec3 site = followDown(pos, vel, t, ahead);
    const Quat w = worldRotation(centre_, t);
    // Keep x and z level, with +x the way we come from
    siteUp_ = w.unrotate(site);
    siteEast_ = w.unrotate(normalize(reject(cross(site, ahead), site)));
    sited_ = true;
    const double lat = std::asin(clamp(siteUp_.y, -1, 1)) / kDeg;
    say(print(air ? "Landing site chosen, %.0f degrees latitude. Belly first into the air" : "Landing site chosen, %.0f degrees latitude", lat));
}

bool Voyage::descend(double& throttle, Vec3& nose, double h) {
    Body& b = ship_;
    const Quat q = siteRotation(t_);
    const Vec3 p = toSite(b.pos, t_), v = q.unrotate(surfaceVelocity()), up = q.unrotate(normalize(b.pos));
    const double g = info(centre_).mu / dot(b.pos, b.pos), high = height();
    const Vec3 fall = up * -g;
    const Vec3 felt = b.dynamicPressure > 0 ? q.unrotate(airForce(surfaceVelocity(), b.rot, worldAir(centre_, altitude()))) / b.mass : Vec3{};
    const double most = 3 * 395000 / b.mass;

    // Push needed to arrive over the site at walking pace after `s` seconds
    const double over = centre_ == World::Mars ? 420 : 330;
    const Vec3 goal = Vec3{centre_ == World::Mars ? 170.0 : 35.0, groundHeight(centre_, 0, 0) + over + b.cg, 0}, end{0, -18, 0};
    auto need = [&](double s) { return (goal - p - v * s) * (6 / (s * s)) + (v - end) * (2 / s) * 1.0 - fall; };
    if (leg_ == Leg::Entry) {
        if (centre_ == World::Mars && altitude() < 130000) {
            const Vec3 wind = normalize(v), level = normalize(reject(v, up));
            const double steep = 0.35;
            nose = q.rotate(length(v) > 400 ? normalize(up * std::sin(steep) + level * std::cos(steep)) : normalize(reject(up, wind) + level * 0.2));
        } else nose = q.rotate(normalize(-v));
        // The later the cheaper: wait until steady braking would need most of the power. Turning
        // round takes a few seconds, in which it flies on.
        const double speed = std::hypot(v.x, v.z), lag = centre_ == World::Mars ? 6 : 1;
        const double far = std::max(1.0, std::hypot(p.x, p.z) - speed * lag), best = 2 * std::hypot(p.x, p.z) / std::max(speed, 1.0);
        const double least = std::hypot(speed * speed / (2 * far), g);
        const bool near = far < 700000 && altitude() < (centre_ == World::Mars ? 12000 : 60000) && dot(v, p) < 0;
        if (near && (least > (centre_ == World::Mars ? 0.92 : 0.80) * most || high < 1500)) {
            tgo_ = best;
            enter(Leg::Brake);
            say(centre_ == World::Mars ? "Turning tail down. Three engines" : "Braking burn. Three engines");
        }
        return true;
    }
    if (leg_ == Leg::Brake) {
        landingEngines_ = false;
        tgo_ -= h;
        const Vec3 a = need(std::max(tgo_, 2.0)) - felt * 0.5;
        nose = q.rotate(normalize(high < 2500 && a.y < 0.15 * length(a) ? Vec3{a.x, 0.15 * length(a), a.z} : a));
        const double facing = dot(b.rot.rotate({0, 1, 0}), nose);
        throttle = facing > 0.7 ? clamp(length(a) / most, 0.0, 1.0) : 0;
        if ((tgo_ < 1.3 && length(v) < 60) || high < 90) { enter(Leg::Land); say("Over the site. Coming down on the small engines"); }
        return true;
    }
    // Straight down, slower and slower, drifting to the middle
    landingEngines_ = true;
    const double full = 4 * 180000 / b.mass, spare = std::max(0.4, full * 0.8 - g);
    const double down = std::min(std::sqrt(2 * 0.25 * spare * std::max(0.0, high - 2.0)) + 0.8, 40.0);
    const double drift = clamp(high / 120, 0.25, 1.0);
    Vec3 side = Vec3{-p.x, 0, -p.z} * (high < 14 ? 0.0 : 0.07);
    if (length(side) > 9 * drift) side = normalize(side) * 9 * drift;
    const Vec3 slow = (side - Vec3{v.x, 0, v.z}) * 0.42;
    Vec3 a{slow.x, g + (-down - v.y) * 1.8, slow.z};
    a.y = std::max(a.y, 0.3 * g);
    const double lean = std::hypot(a.x, a.z), most2 = a.y * std::tan((high < 25 ? 4 : high < 120 ? 14 : 38) * kDeg);
    if (lean > most2) { a.x *= most2 / lean; a.z *= most2 / lean; }
    nose = q.rotate(normalize(a));
    const double tilt = dot(b.rot.rotate({0, 1, 0}), q.rotate({0, 1, 0}));
    throttle = tilt > 0.5 ? clamp(a.y / std::max(0.5, tilt) / full, 0.0, 1.0) : 0;
    return true;
}

void Voyage::touch() {
    Body& b = ship_;
    if (centre_ == World::Sun || altitude() > 60000) return;
    if (!sited_) {
        if (altitude() < 0) { enter(Leg::Lost); verdict_ = "The ship hit the ground."; say(verdict_); }
        return;
    }
    if (height() > 0.05) return;
    const Quat q = siteRotation(t_);
    const Vec3 v = q.unrotate(surfaceVelocity()), p = toSite(b.pos, t_);
    const Vec3 n = groundNormal(centre_, p.x, p.z, 4);
    const double tilt = angleBetween(q.unrotate(b.rot.rotate({0, 1, 0})), {0, 1, 0}) / kDeg, slope = angleBetween(n, {0, 1, 0}) / kDeg;
    const double speed = -v.y, slide = std::hypot(v.x, v.z);
    if (speed > 7 || slide > 4 || tilt > 16 || slope > 17 || legs_ < 0.9) {
        enter(Leg::Lost);
        verdict_ = legs_ < 0.9 ? "The legs were not out." : speed > 7 ? print("Hit the ground at %.0f m/s.", speed) : slide > 4 ? print("Slid sideways at %.0f m/s and tipped over.", slide)
                 : tilt > 16 ? "Came down leaning and tipped over." : "The slope was too steep and it tipped over.";
        say(verdict_);
        for (Engine& e : b.modules[0].engines) e.throttle = 0;
        return;
    }
    b.groundRot = lookAlong(normalize(lerp(Vec3{0, 1, 0}, n, 0.6)), q.unrotate(b.rot.rotate({0, 0, 1})));
    b.groundPos = p;
    b.status = BodyStatus::Landed;
    b.spin = {};
    b.dynamicPressure = b.heatFlux = 0;
    for (Module& m : b.modules) for (Jet& j : m.jets) j.firing = false;
    enter(Leg::Down);
    say(print("Down, at %.1f m/s. Engines off", std::max(0.0, speed)));
    verdict_ = std::string("Landed on ") + (centre_ == World::Moon ? "the Moon" : info(centre_).name) + ".";
}

// ---- rover and drone ------------------------------------------------------------------------------

void Voyage::sendRobots() {
    if (leg_ != Leg::Down || rover_.out) return;
    const Vec3 at = ship_.groundPos;
    rover_ = {};
    rover_.out = true;
    rover_.heading = 0.6;
    rover_.pos = Vec3{at.x + 5.5, 0, at.z + 8};
    rover_.pos.y = groundHeight(centre_, rover_.pos.x, rover_.pos.z);
    drone_ = {};
    drone_.out = drone_.flying = true;
    drone_.pos = Vec3{at.x - 6, 0, at.z + 9};
    drone_.pos.y = groundHeight(centre_, drone_.pos.x, drone_.pos.z) + 0.35;
    say(centre_ == World::Mars ? "Rover and helicopter are out" : "Rover and jet drone are out");
}

void Voyage::robots(double h) {
    if (!rover_.out) return;
    const double g = info(centre_).mu / std::pow(info(centre_).radius, 2);
    auto ground = [&](double x, double z) { return groundHeight(centre_, x, z); };

    // ---- rover: six driven wheels. Grip and gravity decide what it can do.
    Rover& r = rover_;
    RobotInput in = driving == 1 ? input : RobotInput{};
    if (driving != 1 && leg_ == Leg::Down) {        // on its own it goes from rock to rock
        const auto& w = waypoints(centre_);
        const Vec3 to = w[size_t(waypoint_) % w.size()] - r.pos;
        const double off = std::remainder(std::atan2(to.x, to.z) - r.heading, 2 * kPi), far = std::hypot(to.x, to.z);
        in.turn = clamp(off * 1.6, -1, 1);
        in.drive = clamp(0.5 - std::abs(off) * 0.25, 0.12, 0.5);
        if (far < 2.0) { ++waypoint_; ++r.samples; say(print("Rover took sample %.0f", r.samples)); }
        // Round the ship, not through it
        const Vec3 ship = Vec3{r.pos.x - ship_.groundPos.x, 0, r.pos.z - ship_.groundPos.z};
        if (length(ship) < 11 && dot(ship, to) < 0) in.turn = dot(cross(ship, to), Vec3{0, 1, 0}) > 0 ? 1 : -1;
    }
    r.steer += clamp(in.turn - r.steer, -h * 3, h * 3);
    const Vec3 ahead{std::sin(r.heading), 0, std::cos(r.heading)}, left{ahead.z, 0, -ahead.x};
    double sum = 0, front = 0, back = 0, ls = 0, rs = 0, at[6];
    for (int i = 0; i < 6; ++i) {
        const double s = i < 3 ? 1 : -1, f = 1 - i % 3;
        const Vec3 p = r.pos + left * (s * Rover::kTrack) + ahead * (f * Rover::kBase);
        at[i] = ground(p.x, p.z);
        sum += at[i] / 6;
        (s > 0 ? ls : rs) += at[i] / 3;
        if (f > 0) front += at[i] / 2;
        if (f < 0) back += at[i] / 2;
    }
    const Vec3 slopeAhead = normalize(ahead * (2 * Rover::kBase) + Vec3{0, front - back, 0});
    const Vec3 slopeLeft = normalize(left * (2 * Rover::kTrack) + Vec3{0, ls - rs, 0});
    const Vec3 up = normalize(cross(slopeAhead, slopeLeft));
    const double grip = 0.75 * g * up.y;
    if (r.grounded) {
        const double want = in.drive * (driving == 1 ? 7.0 : 4.0), pullDown = -g * slopeAhead.y;
        r.speed += (clamp((want - r.speed) * 2.0, -grip, grip) + pullDown * (std::abs(pullDown) > grip ? 1 : 0)) * h;
        r.heading += r.steer * clamp(r.speed / 2.2, -1, 1) * 0.75 * h + (std::abs(r.speed) < 0.4 ? r.steer * 0.35 * h : 0);
        // It leaves the ground where that drops away faster than gravity can follow
        const double glide = r.pos.y + r.vel.y * h - g * h * h;
        r.vel = slopeAhead * r.speed;
        r.pos += Vec3{r.vel.x, 0, r.vel.z} * h;
        if (glide > sum + 0.015 && std::abs(r.speed) > 1.5) { r.grounded = false; r.pos.y = glide; }
        else r.pos.y = sum;
    }
    if (!r.grounded) {
        r.vel.y -= g * h;
        r.pos += r.vel * h;
        if (r.pos.y <= sum) { r.pos.y = sum; r.grounded = true; r.speed *= 0.92; r.vel.y = 0; }
    }
    // Big rocks and the ship's legs stop it
    auto blocked = [&](double x, double z, double reach) {
        const double dx = r.pos.x - x, dz = r.pos.z - z, d = std::hypot(dx, dz);
        if (d < reach && d > 1e-6) { r.pos.x = x + dx / d * reach; r.pos.z = z + dz / d * reach; r.speed *= 0.9; }
    };
    for (const Boulder& b : boulders(centre_)) if (b.size > 0.45) blocked(b.x, b.z, b.size * 0.8 + 1.0);
    blocked(ship_.groundPos.x, ship_.groundPos.z, 6.2);
    const Quat level = lookAlong(up, slopeAhead);
    r.rot = nlerp(r.rot, level, std::min(1.0, h * 9));
    for (int i = 0; i < 6; ++i) {
        const double s = i < 3 ? 1 : -1, f = 1 - i % 3;
        const Vec3 p = r.pos + left * (s * Rover::kTrack) + ahead * (f * Rover::kBase);
        const double plane = r.pos.y - (up.x * (p.x - r.pos.x) + up.z * (p.z - r.pos.z)) / up.y;
        r.wheel[i] += (clamp(at[i] - plane, -0.22, 0.22) * (r.grounded ? 1 : 0) - (r.grounded ? 0 : 0.10) - r.wheel[i]) * std::min(1.0, h * 14);
    }
    r.rolled += r.speed * h;
    r.travelled += std::abs(r.speed) * h;
    r.battery = clamp(r.battery - (0.00002 + std::abs(r.speed) * 0.00006) * h + 0.00003 * h, 0.05, 1);

    // ---- drone: tilts to move, and has to push its own weight the whole time
    Drone& d = drone_;
    if (!d.out) return;
    in = driving == 2 ? input : RobotInput{};
    const double floor = ground(d.pos.x, d.pos.z) + 0.32, above = d.pos.y - floor;
    Vec3 want;
    if (driving == 2) {
        d.heading += -in.turn * -1.4 * h;
        const Vec3 f{std::sin(d.heading), 0, std::cos(d.heading)}, l{f.z, 0, -f.x};
        want = f * (in.drive * 14) + l * (in.slide * 9) + Vec3{0, in.climb * 5, 0};
        if (in.climb > 0) d.flying = true;
        if (above < 1.5 && in.climb >= 0 && d.flying) want.y += (1.5 - above);
    } else {                                    // circles high over the rover
        const double a = (t_ - since_) * 0.10 + 2, wide = 13 + 4 * std::sin(a * 0.37);
        const Vec3 goal{r.pos.x + wide * std::cos(a), 0, r.pos.z + wide * std::sin(a)};
        want = (goal - Vec3{d.pos.x, 0, d.pos.z}) * 0.5;
        if (length(want) > 6) want = normalize(want) * 6;
        want.y = clamp((ground(goal.x, goal.z) + 7.5 - d.pos.y) * 0.8, -2, 3);
        d.heading += clamp(std::remainder(std::atan2(r.pos.x - d.pos.x, r.pos.z - d.pos.z) - d.heading, 2 * kPi), -1, 1) * h;
        d.flying = true;
    }
    if (!d.flying) want = {};
    Vec3 a = (want - d.vel) * 1.6;
    const double most = g * 0.6;                            // spare push for moving about
    if (length(a) > most) a = normalize(a) * most;
    const Vec3 lift = d.flying ? a + Vec3{0, g, 0} : Vec3{};
    d.power += ((d.flying ? length(lift) / g : 0) - d.power) * std::min(1.0, h * 4);
    d.vel += (lift - Vec3{0, g, 0}) * h;
    d.pos += d.vel * h;
    if (d.pos.y < ground(d.pos.x, d.pos.z) + 0.32) {
        d.pos.y = ground(d.pos.x, d.pos.z) + 0.32;
        if (d.flying && driving == 2 && in.climb < 0) d.flying = false;
        d.vel = {0, std::max(0.0, d.vel.y), 0};
    }
    const Vec3 f{std::sin(d.heading), 0, std::cos(d.heading)};
    d.rot = nlerp(d.rot, lookAlong(normalize(d.flying ? lift + Vec3{0, g * 0.5, 0} : Vec3{0, 1, 0}), f), std::min(1.0, h * 6));
    d.spin += (d.flying ? 1 : std::min(1.0, d.power)) * h * 60;
}

}  // namespace salvus
