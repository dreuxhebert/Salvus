#include "salvus/testflight.hpp"
#include <numeric>
#include "salvus/planet.hpp"

namespace salvus::rocket {
namespace {
constexpr double kG = planet::kG0, kDt = TestFlight::kStep;
constexpr double kHold = 3;                  // s from ignition to release, as in the calculation
constexpr double kSpool = 1.6;               // s from nothing to full power
constexpr double kSwing = 15 * kDeg;         // rad/s, how fast a bell leans
constexpr double kStageWait = 3;             // s from letting go to the next ignition
constexpr double kBlast = 4e5;               // J for each kg of propellant that goes up at once
const char* const kFold = "crumpled";

double sq(double x) { return x * x; }
double bellBase(const Report& r, int part, double L) { const Built& o = r.parts[size_t(part)]; return o.y0 + L * 0.35 - o.e.len; }
}  // namespace

double mountHeight(const Report& r) {
    double low = 0;
    if (!r.parts.empty()) { const Built& o = r.parts.back(); if (o.hasEngine) low = std::max(0.0, o.e.len - (o.y1 - o.y0) * 0.35); }
    for (const Hung& h : r.branches) for (const Hung::Seat& a : h.seats) for (const Built& o : h.built.parts)
        low = std::max(low, -(a.foot.y + a.up.y * (o.hasEngine ? o.y0 + (o.y1 - o.y0) * 0.35 - o.e.len : o.y0)));
    return low + 2.5 + 0.35 * (r.parts.empty() ? 4 : r.parts.back().R * 2);
}

std::vector<TestFlight::Side> TestFlight::spread(Rocket& r, Report& R) {
    std::vector<Side> sides;
    for (size_t b = 0; b < R.branches.size(); ++b) {
        const Hung& h = R.branches[b];
        for (const Hung::Seat& a : h.seats) if (!r.branches[b].parts.empty()) {
            Side q;
            q.branch = int(b); q.host = h.host; q.foot = a.foot; q.up = a.up; q.in = a.in; q.first = int(r.parts.size());
            for (size_t k = 0; k < r.branches[b].parts.size(); ++k) {
                r.parts.push_back(r.branches[b].parts[k]);
                R.parts.push_back(h.built.parts[k]);
                if (R.parts.back().stage > 1) R.parts.back().hasEngine = false;       // only its lowest stage burns for now
                R.parts.back().stage = h.stage + 1;
            }
            q.last = int(r.parts.size()) - 1;
            R.parts.back().dry += h.struts;                                           // the struts leave with it
            sides.push_back(q);
        }
    }
    return sides;
}
std::vector<TestFlight::Motor> TestFlight::engines(const Rocket& r, const Report& R, const Side& q) {
    std::vector<Motor> v;
    for (int i = q.first; i <= q.last; ++i) if (R.parts[size_t(i)].hasEngine) {
        const Part& t = r.parts[size_t(i)];
        const Quat turn = fromTo({0, 1, 0}, q.up);
        for (int k = 0; k < int(t.n); ++k) {
            const Vec3 at = seat(int(t.n), R.parts[size_t(i)].e.d, t.d, k);
            Motor m;
            m.part = i; m.side = q.last; m.up = q.up; m.pos = q.foot + turn.rotate({at.x, bellBase(R, i, t.L), at.z});
            v.push_back(m);
        }
    }
    return v;
}

TestFlight::TestFlight(const Rocket& rocket, const Report& report, uint64_t seed) : r_(rocket), R_(report), rng_(seed * 7919 + 17) {
    main_ = int(r_.parts.size());
    std::vector<Side> sides = spread(r_, R_);
    const size_t n = r_.parts.size();
    skin_.assign(n, 293); strain_.assign(n, 0); loads_.resize(n); flow_.resize(n);
    for (size_t i = 0; i < n; ++i) { prop_.push_back(R_.parts[i].prop); jetFuel_.push_back(R_.parts[i].jetFuel); }
    // The jet stream blows east here, more or less
    const double way = rng_.range(-50, 50) * kDeg;
    blow_ = {std::cos(way), 0, std::sin(way)};
    for (int i = 0; i < 5; ++i) gusts_[size_t(i)] = rng_.range(3500 + 2000 * i, 5500 + 2000 * i);
    Piece p;
    p.last = main_ - 1; p.ours = true;
    for (int i = 0; i < main_; ++i) {
        const Part& q = r_.parts[size_t(i)];
        const Built& o = R_.parts[size_t(i)];
        if (o.hasEngine) {
            const int count = int(q.n);
            for (int k = 0; k < count; ++k) {
                Motor m;
                const Vec3 at = seat(count, o.e.d, q.d, k);
                m.part = i; m.pos = {at.x, bellBase(R_, i, q.L), at.z}; m.fixed = count == 5 && at.x == 0 && at.z == 0;
                p.motors.push_back(m);
            }
        }
        for (int k = 0; k < int(q.jets.n); ++k) {
            Puffer j;
            const double a = 2 * kPi * (k + 0.5) / q.jets.n;
            const Vec3 out{std::cos(a), 0, std::sin(a)};
            j.part = i; j.pos = out * (o.R + 0.1) + Vec3{0, q.jets.down ? o.y0 + q.L * 0.3 : (o.y0 + o.y1) / 2, 0}; j.push = q.jets.down ? Vec3{0, 1, 0} : -out;
            p.jets.push_back(j);
        }
    }
    for (const Side& q : sides) for (const Motor& m : engines(r_, R_, q)) p.motors.push_back(m);
    p.sides = std::move(sides);
    Body b;
    b.id = next_++;
    b.status = BodyStatus::Clamped;
    b.rot = planet::groundRotation(0);
    pieces_.push_back(std::move(p));
    bodies_.push_back(std::move(b));
    weigh(0);
    bodies_[0].groundPos = kPad + Vec3{0, mountHeight(R_) + bodies_[0].cg, 0};
    bodies_[0].pos = bodies_[0].prevPos = planet::toInertial(bodies_[0].groundPos, 0);
    bodies_[0].vel = planet::airVelocity(bodies_[0].pos);
    bodies_[0].prevRot = bodies_[0].rot;
    able_ = !R_.stages.empty() && R_.stages[0].F > 0 && R_.stages[0].use > 0;
    light(0);
}

void TestFlight::light(size_t i) {      // get the engines of the next stage in order: which to shut down first when it gets too light
    Piece& p = pieces_[i];
    order_.clear(); shut_ = 0; lit_ = false;
    for (int k = 0; k < int(p.motors.size()); ++k) if (p.motors[size_t(k)].side < 0 && R_.parts[size_t(p.motors[size_t(k)].part)].stage == stage_ + 1) order_.push_back(k);
    // Always the one that leaves the rest best balanced
    for (size_t a = 0; a + 1 < order_.size(); ++a) {
        Vec3 all;
        for (size_t b = a; b < order_.size(); ++b) all += p.motors[size_t(order_[b])].pos;
        size_t best = a;
        double least = 1e18;
        for (size_t b = a; b < order_.size(); ++b) { const Vec3 rest = all - p.motors[size_t(order_[b])].pos; const double off = std::hypot(rest.x, rest.z); if (off < least - 1e-6) { least = off; best = b; } }
        std::swap(order_[a], order_[best]);
    }
}

Vec3 TestFlight::wind(double h) const {
    // What the walls were checked against high up. Near the ground nobody launches in more than a breeze.
    const double t = time_, most = r_.plan.wind, calm = lerp(0.35, 1.0, smoothstep(200, 4000, h));
    double v = windAt(most, h) * calm * (1 + 0.04 * std::sin(t * 0.9 + h * 0.004) + 0.03 * std::sin(t * 2.3 + h * 0.011 + 1));
    // Sharp gusts of 9 m/s, a few hundred metres deep: what NASA adds to the steady wind when it checks a rocket
    for (double at : gusts_) if (std::abs(h - at) < 150) v += 4.5 * (1 + std::cos(kPi * (h - at) / 150)) * most / 75;
    return blow_ * v;
}

double TestFlight::massOf(int k) const { const size_t i = size_t(k); return R_.parts[i].dry - R_.parts[i].jetFuel + prop_[i] + jetFuel_[i]; }
double TestFlight::middleOf(int k) const {
    const Built& o = R_.parts[size_t(k)];
    const double mid = (o.y0 + o.y1) / 2;
    if (o.prop <= 0) return r_.parts[size_t(k)].kind == Kind::Engines ? o.y0 + (o.y1 - o.y0) * 0.2 : mid;
    const double pr = prop_[size_t(k)], level = pr / std::max(o.cap, 1.0);
    return mid - (1 - level) * (o.y1 - o.y0) / 2 * pr / massOf(k);
}
double TestFlight::cgOf(const Piece& p) const {
    double m = 0, y = 0;
    for (int k = p.first; k <= p.last; ++k) { const double w = massOf(k); m += w; y += w * middleOf(k); }
    for (const Side& s : p.sides) { double at = 0; const double w = sideMass(s, &at); m += w; y += w * (s.foot.y + s.up.y * at); }
    return m > 0 ? y / m : 0;
}

double TestFlight::sideMass(const Side& s, double* y) const {
    double m = 0, at = 0;
    for (int k = s.first; k <= s.last; ++k) { const double w = massOf(k); m += w; at += w * middleOf(k); }
    if (y) *y = m > 0 ? at / m : 0;
    return m;
}
Vec3 TestFlight::middle(size_t i) const { const Piece& p = pieces_[i]; return {p.off.x, R_.parts[size_t(p.last)].y0 + bodies_[i].cg, p.off.z}; }

// Mass, balance, and the stand-in module the pictures and the sound go by
void TestFlight::weigh(size_t i) {
    Piece& p = pieces_[i];
    Body& b = bodies_[i];
    const double base = R_.parts[size_t(p.last)].y0, cg = cgOf(p);
    double side = 0, roll = 0, m = 0, wide = 0;
    for (int k = p.first; k <= p.last; ++k) {
        const Built& o = R_.parts[size_t(k)];
        const double w = massOf(k), L = o.y1 - o.y0;
        m += w; side += w * (L * L / 12 + o.R * o.R / 4 + sq(middleOf(k) - cg)); roll += w * o.R * o.R * 0.7; wide = std::max(wide, o.R);
    }
    p.off = {};
    for (const Side& s : p.sides) {
        double at = 0;
        const double w = sideMass(s, &at);
        const Vec3 c = s.foot + s.up * at;
        const double out2 = c.x * c.x + c.z * c.z, L = R_.parts[size_t(s.first)].y1;
        m += w; side += w * (L * L / 12 + sq(c.y - cg) + out2 / 2); roll += w * out2; p.off += Vec3{c.x, 0, c.z} * w;
    }
    if (!p.sides.empty()) p.off = p.off / m;
    b.mass = m; b.cg = cg - base; b.inertiaSide = std::max(1.0, side); b.inertiaRoll = std::max(1.0, roll);
    if (b.modules.empty()) b.modules.emplace_back();
    Module& q = b.modules[0];
    q.kind = p.home ? ModuleKind::Capsule : ModuleKind::Stage;
    q.length = R_.parts[size_t(p.first)].y1 - base; q.radius = wide; q.dryMass = m;
    if (q.engines.size() != p.motors.size() + (p.escape > 0 ? 1 : 0)) {
        q.engines.assign(p.motors.size() + (p.escape > 0 ? 1 : 0), {});
        for (size_t k = 0; k < p.motors.size(); ++k) {
            const rocket::Engine& e = R_.parts[size_t(p.motors[k].part)].e;
            q.engines[k].thrustVac = e.vac; q.engines[k].thrustSea = e.sea; q.engines[k].ispVac = e.isp;
            q.engines[k].pos = p.motors[k].pos - Vec3{0, base, 0};
        }
        if (p.escape > 0) { salvus::Engine& e = q.engines.back(); e.thrustVac = r_.parts[size_t(p.first)].escapePush * 1000; e.thrustSea = e.thrustVac * 0.9; e.ispVac = 250; }
    }
    for (size_t k = 0; k < p.motors.size(); ++k) { q.engines[k].throttle = p.motors[k].throttle; q.engines[k].gimbalX = p.motors[k].leanX; q.engines[k].gimbalZ = p.motors[k].leanZ; }
    if (p.escape > 0) q.engines.back().throttle = 1;
    if (q.jets.size() != p.jets.size()) {
        q.jets.assign(p.jets.size(), {});
        for (size_t k = 0; k < p.jets.size(); ++k) q.jets[k] = {p.jets[k].pos - Vec3{0, base, 0}, p.jets[k].push, thrusterOf(r_.parts[size_t(p.jets[k].part)]).push, 1, false, false};
    }
    for (size_t k = 0; k < p.jets.size(); ++k) q.jets[k].firing = p.jets[k].use > 0.1;
    if (p.home && q.chutes.empty() && r_.parts[size_t(p.first)].chutes > 0) { q.chutes.resize(size_t(r_.parts[size_t(p.first)].chutes)); for (Parachute& c : q.chutes) c.main = true; }
    for (Parachute& c : q.chutes) { c.deployed = p.chute > 0; c.inflation = p.chute; }
}

double TestFlight::tank(const Piece& p, int stage, Fluid f) const {
    double a = 0;
    for (int k = p.first; k <= p.last; ++k) if (R_.parts[size_t(k)].stage == stage + 1 && r_.parts[size_t(k)].kind == Kind::Tank && r_.parts[size_t(k)].fluid == f) a += prop_[size_t(k)];
    return a;
}
double TestFlight::take(const Piece& p, int stage, Fluid f, double kg) {
    const double all = tank(p, stage, f);
    if (all <= 0) return 0;
    const double share = std::min(1.0, kg / all);
    for (int k = p.first; k <= p.last; ++k) if (R_.parts[size_t(k)].stage == stage + 1 && r_.parts[size_t(k)].kind == Kind::Tank && r_.parts[size_t(k)].fluid == f) prop_[size_t(k)] *= 1 - share;
    return all * share;
}
double TestFlight::run(int first, int last, Fluid f) const {
    double a = 0;
    for (int k = first; k <= last; ++k) if (r_.parts[size_t(k)].kind == Kind::Tank && r_.parts[size_t(k)].fluid == f) a += prop_[size_t(k)];
    return a;
}
void TestFlight::drain(int first, int last, Fluid f, double kg) {
    const double all = run(first, last, f), share = all > 0 ? std::min(1.0, kg / all) : 0;
    for (int k = first; k <= last; ++k) if (r_.parts[size_t(k)].kind == Kind::Tank && r_.parts[size_t(k)].fluid == f) prop_[size_t(k)] *= 1 - share;
}
bool TestFlight::feeds(const Piece& p, Fluid fuel, double ox, double kg, bool really) {
    double o = 0, f = 0;
    for (const Side& s : p.sides) if (r_.branches[size_t(s.branch)].feed && !s.empty && R_.parts[size_t(s.last)].stage == stage_ + 1) { o += run(s.first, s.last, Fluid::Oxygen); f += run(s.first, s.last, fuel); }
    if (o < ox || f < kg || o <= 0) return false;
    if (really) for (const Side& s : p.sides) if (r_.branches[size_t(s.branch)].feed && !s.empty && R_.parts[size_t(s.last)].stage == stage_ + 1) {
        const double a = run(s.first, s.last, Fluid::Oxygen), b = run(s.first, s.last, fuel);
        drain(s.first, s.last, Fluid::Oxygen, ox * a / o); drain(s.first, s.last, fuel, kg * b / f);
    }
    return true;
}
int TestFlight::steered() const {
    for (size_t i = 0; i < pieces_.size(); ++i) if (pieces_[i].home && bodies_[i].status != BodyStatus::Destroyed) return int(i);
    for (size_t i = 0; i < pieces_.size(); ++i) if (pieces_[i].ours && bodies_[i].status != BodyStatus::Destroyed) return int(i);
    return -1;
}

void TestFlight::say(EventType type, const Vec3& pos, const Vec3& vel, std::string text, double size) {
    Event e;
    e.time = time_; e.type = type; e.pos = pos; e.vel = vel; e.text = std::move(text); e.size = size;
    events_.push_back(std::move(e));
}
void TestFlight::sayAt(EventType type, size_t i, double y, std::string text, double size) {
    const Body& b = bodies_[i];
    const Quat g = planet::groundRotation(time_);
    const double base = R_.parts[size_t(pieces_[i].last)].y0;
    say(type, planet::toGround(b.pos + b.rot.rotate(Vec3{0, y - base - b.cg, 0} - pieces_[i].off), time_), g.unrotate(b.vel - planet::airVelocity(b.pos)), std::move(text), size);
}
void TestFlight::end(bool ok, std::string title, std::string text, int part, Fix fix) {
    if (ending_.over) return;
    ending_.over = true; ending_.ok = ok; ending_.title = std::move(title); ending_.text = std::move(text); ending_.part = part; ending_.fix = fix; ending_.time = clock();
}

void TestFlight::nothing() {
    int engine = -1, tanks = 0;
    double ox = 0, fuel = 0, other = 0;
    Fluid burns = Fluid::Methane, has = Fluid::Methane;
    for (int i = 0; i < main_; ++i) if (R_.parts[size_t(i)].stage == 1 && R_.parts[size_t(i)].hasEngine) { engine = i; burns = R_.parts[size_t(i)].e.fuel; }
    for (int i = 0; i < main_; ++i) {
        const Part& q = r_.parts[size_t(i)];
        if (q.kind != Kind::Tank || R_.parts[size_t(i)].stage != 1) continue;
        const double kg = R_.parts[size_t(i)].prop;
        ++tanks;
        if (q.fluid == Fluid::Oxygen) ox += kg; else if (q.fluid == burns) fuel += kg; else if (kg > 0) { other += kg; has = q.fluid; }
    }
    auto low = [](Fluid f) { std::string s = info(f).brief; s[0] = char(s[0] - 'A' + 'a'); return s; };
    if (engine < 0) { end(false, "Nothing happened", R_.stages.size() > 1 ? "The bottom stage has no engine, so nobody pushes. Put engines at the very bottom." : "There is no engine, so it just stands there. Put engines at the very bottom.", main_ - 1); return; }
    const std::string who = "The " + R_.parts[size_t(engine)].e.name;
    std::string why;
    if (!tanks || ox + fuel + other <= 0) why = who + " got nothing to burn. It needs a tank of " + low(burns) + " and one of oxygen above it.";
    else if (fuel <= 0 && other > 0) why = who + " burns " + low(burns) + ", but the tank holds " + low(has) + ". The valves opened and it did not light.";
    else if (fuel <= 0) why = who + " got oxygen but no " + low(burns) + ", so there was nothing to burn.";
    else why = who + " got " + low(burns) + " but no oxygen. Nothing burns without it, and up there is none to breathe, so a rocket brings its own.";
    end(false, "The engines did not light", why, engine);
}

// ---- Flying it ---------------------------------------------------------------------------------

// Where to point and how hard to push. Up to the first separation it follows the climb the builder worked out, the
// way real rockets fly a program. After that it steers for the orbit by what speed and height it really has.
void TestFlight::guide(size_t i) {
    const Piece& p = pieces_[i];
    const Body& b = bodies_[i];
    const Stage& st = R_.stages[size_t(stage_)];
    const Vec3 up = normalize(b.pos), va = b.vel - planet::airVelocity(b.pos);
    const Vec3 east = normalize(cross(planet::spinVector(), b.pos)), along = normalize(reject(b.vel, up), east);
    const double speed = length(va), h = planet::altitude(b.pos), rr = length(b.pos), g = length(planet::gravity(b.pos));
    const double vr = dot(b.vel, up), vh = dot(b.vel, along);
    const Sky s = sky(h, r_.plan.warm);
    double full = 0;
    for (int k : order_) { const Motor& m = p.motors[size_t(k)]; const rocket::Engine& e = R_.parts[size_t(m.part)].e; if (!m.dead) full += e.vac - (e.vac - e.sea) * s.p / 101325; }
    for (const Motor& m : p.motors) if (m.side >= 0 && m.throttle > 0) { const rocket::Engine& e = R_.parts[size_t(m.part)].e; full += (e.vac - (e.vac - e.sea) * s.p / 101325) * m.up.y; }
    want_ = 1;
    if (full > 0) want_ = std::min(1.0, r_.plan.gMax * kG * b.mass / full);
    const double q = b.dynamicPressure;
    if (q > r_.plan.qMax * 850) want_ = std::min(want_, std::max(st.least, 1 - (q / 1000 - r_.plan.qMax * 0.85) / (r_.plan.qMax * 0.15) * 0.5));

    const auto& track = R_.climb.track;
    if (stage_ == 0 && (R_.climb.drops.size() > 0 || h < 45000)) {
        aim_ = up;
        if (speed > 52) kicked_ = true;
        if (kicked_ && track.size() > 2) {
            size_t a = 0;
            while (a + 2 < track.size() && track[a + 1].stage == 0 && (track[a + 1].va < speed || track[a + 1].va < 55)) ++a;
            const double plan = track[a + 1].stage == 0 ? lerp(track[a].tilt, track[a + 1].tilt, clamp((speed - track[a].va) / std::max(0.1, track[a + 1].va - track[a].va), 0, 1)) : track[a].tilt;
            const double now = std::atan2(dot(va, east), dot(va, up));
            const double lean = plan + clamp((plan - now) * 0.8, -0.03, 0.03);
            aim_ = up * std::cos(lean) + east * std::sin(lean);
        }
        return;
    }
    const double rT = planet::kRadius + r_.plan.orbit * 1000, vT = std::sqrt(planet::kMu / rT);
    double need = std::max(5.0, vT - vh), T = 0, mm = b.mass, left = std::max(0.0, st.use - spent_);
    for (size_t k = size_t(stage_); need > 0 && k < R_.stages.size(); ++k) {
        const Stage& n = R_.stages[k];
        const double ve = n.isp > 0 ? n.isp * kG : 1, can = left > 0 && mm > left ? ve * std::log(mm / (mm - left)) : 0, use = std::min(can, need), burn = mm * (1 - std::exp(-use / ve));
        if (n.flow > 0) T += burn / n.flow;
        need -= use; mm -= left + n.dry;
        if (mm <= 0) break;
        left = k + 1 < R_.stages.size() ? R_.stages[k + 1].use : 0;
    }
    if (need > 0) T += need / 15;
    T = std::max(T, 4.0);
    const double a1 = std::max(0.5, full * want_ / b.mass), gl = g - vh * vh / rr, dz = rT - rr, X = -vr, Bk = -(dz - vr * T - X * T / 2) * 12 / (T * T * T);
    double ur = clamp((X / T - Bk * T / 2 + gl) / a1, -0.6, 0.92);
    if (T < 6) ur = clamp((gl - vr / 4) / a1, -0.5, 0.8);
    aim_ = along * std::sqrt(1 - ur * ur) + up * ur;
}

// Lean the bells and fire the small thrusters to turn towards aim_
void TestFlight::drive(size_t i) {
    Piece& p = pieces_[i];
    Body& b = bodies_[i];
    const double press = sky(planet::altitude(b.pos), r_.plan.warm).p, cgY = R_.parts[size_t(p.last)].y0 + b.cg;
    std::vector<int> all = order_;                                      // engines on the branches lean along
    for (int k = 0; k < int(p.motors.size()); ++k) if (p.motors[size_t(k)].side >= 0 && R_.parts[size_t(p.motors[size_t(k)].part)].stage == stage_ + 1) all.push_back(k);
    double able = 0, push = 0, arm = 0, jets = 0;                       // Nm from the bells, N, N m, Nm from the thrusters
    for (int k : all) {
        const Motor& m = p.motors[size_t(k)];
        if (m.dead || m.fixed) continue;
        const rocket::Engine& e = R_.parts[size_t(m.part)].e;
        const double F = m.throttle * (e.vac - (e.vac - e.sea) * press / 101325);
        push += F; arm += F * (cgY - m.pos.y); able += F * std::sin(e.tilt * kDeg) * std::abs(cgY - m.pos.y);
    }
    if (push > 0) arm /= push;
    for (Puffer& j : p.jets) { j.use = 0; const Part& q = r_.parts[size_t(j.part)]; if (!q.jets.down && jetFuel_[size_t(j.part)] > 0) jets += thrusterOf(q).push * std::abs(j.pos.y - cgY) / 4; }
    if (b.status == BodyStatus::Clamped) { steered_ = {}; nudge_ = {}; tilt_ = 0; able = jets = 0; }

    // The turn that brings the nose to where it should point, about the body's x and z
    const Vec3 to = b.rot.unrotate(aim_);
    tilt_ = angleBetween({0, 1, 0}, to);
    const Vec3 axis = tilt_ > 1e-6 ? normalize(cross({0, 1, 0}, to), {1, 0, 0}) : Vec3{};
    const double fast = clamp(0.7 * std::sqrt((able + jets) / b.inertiaSide / 0.12), 0.05, 0.9);           // rad/s, as quick as the bells allow
    const Vec3 err = axis * std::min(tilt_, 0.25);
    Vec3 ask = (err * (fast * fast) - Vec3{b.spin.x, 0, b.spin.z} * (1.8 * fast)) * b.inertiaSide - nudge_;
    ask.y = 0;
    const double most = able + jets, size = length(ask);
    if (size > most && size > 0) ask *= most / size;
    const double byBells = std::min(1.0, length(ask) > 0 ? able / length(ask) : 1.0);
    // Leaning a bell by d gives the push -F sin(d) sideways at its throat, `arm` below the balance point
    const double wantX = push > 0 && arm > 0.1 ? ask.z * byBells / (push * arm) : 0, wantZ = push > 0 && arm > 0.1 ? -ask.x * byBells / (push * arm) : 0;
    for (int k : all) {
        Motor& m = p.motors[size_t(k)];
        if (m.fixed) continue;
        const double lim = R_.parts[size_t(m.part)].e.tilt * kDeg, len = std::hypot(wantX, wantZ), cut = len > std::sin(lim) ? std::sin(lim) / len : 1;
        const double dx = std::asin(clamp(wantX * cut, -1, 1)) - m.leanX, dz = std::asin(clamp(wantZ * cut, -1, 1)) - m.leanZ, d = std::hypot(dx, dz), go = d > kSwing * kDt ? kSwing * kDt / d : 1;
        m.leanX += dx * go; m.leanZ += dz * go;
    }
    // The thrusters do what the bells cannot, and everything while the engines are off
    const Vec3 rest = ask * (1 - byBells * (able > 0 ? 1 : 0));
    if (jets > 0 && length(rest) > 0.02 * jets) for (Puffer& j : p.jets) {
        const Part& q = r_.parts[size_t(j.part)];
        if (q.jets.down || jetFuel_[size_t(j.part)] <= 0) continue;
        const Vec3 turn = cross(j.pos - Vec3{0, cgY, 0}, j.push);
        const double fits = dot(turn, rest) / std::max(1e-6, length(turn) * length(rest));
        if (fits > 0.3) j.use = clamp(length(rest) / jets, 0, 1);
    }
    // Those that push up burn while their stage does
    if (phase_ == Phase::Climb || phase_ == Phase::Upper) for (Puffer& j : p.jets) if (r_.parts[size_t(j.part)].jets.down && R_.parts[size_t(j.part)].stage == stage_ + 1 && jetFuel_[size_t(j.part)] > 0) j.use = 1;
}

void TestFlight::burn(size_t i, double press) {
    Piece& p = pieces_[i];
    const Vec3 mid = middle(i);
    auto shove = [&](const Vec3& F, const Vec3& at) { sum_.push += F; sum_.turn += cross(at - mid, F); };
    if (p.ours && !order_.empty()) {
        const Stage& st = R_.stages[size_t(stage_)];
        int alive = 0;
        for (int k : order_) alive += !p.motors[size_t(k)].dead;
        // Too light for all of them at their lowest: shut some down
        const int keep = std::max(1, alive - shut_);
        if (lit_ && phase_ != Phase::Countdown && st.count > 2 && keep > 1 && want_ * alive / keep < st.least && want_ > 0.2) ++shut_;
        const double each = lit_ ? clamp(want_ * alive / std::max(1, alive - shut_), st.least, 1) : 0;
        int skip = shut_;
        for (int k : order_) {
            Motor& m = p.motors[size_t(k)];
            if (m.dead) { m.throttle = 0; continue; }
            const double to = skip-- > 0 ? 0 : each;
            m.on = to > 0;
            m.throttle += clamp(to - m.throttle, -kDt / 0.4, kDt / kSpool);
            if (m.throttle <= 0) continue;
            const rocket::Engine& e = R_.parts[size_t(m.part)].e;
            const double kg = m.throttle * e.vac / (e.isp * kG) * kDt, ox = kg * e.mix / (1 + e.mix);
            // The last half percent stays in the pipes
            const bool fed = feeds(p, e.fuel, ox, kg - ox, true);
            const bool dry = !fed && (spent_ >= st.use || tank(p, stage_, Fluid::Oxygen) < ox || tank(p, stage_, e.fuel) < kg - ox);
            if (dry) { m.throttle = 0; m.on = false; continue; }
            if (!fed) spent_ += take(p, stage_, Fluid::Oxygen, ox) + take(p, stage_, e.fuel, kg - ox);
            const double F = m.throttle * std::max(0.0, e.vac - (e.vac - e.sea) * press / 101325), sx = std::sin(m.leanX), sz = std::sin(m.leanZ);
            shove(Vec3{sx, std::sqrt(std::max(0.0, 1 - sx * sx - sz * sz)), sz} * F, m.pos);
        }
    }
    // Engines on the branches: from their own tanks, or from the stage that holds them when they have none
    if (p.ours) for (Motor& m : p.motors) if (m.side >= 0) {
        const Side* q = nullptr;
        for (const Side& a : p.sides) if (a.last == m.side) q = &a;
        const rocket::Engine& e = R_.parts[size_t(m.part)].e;
        const bool now = q && lit_ && phase_ != Phase::Orbit && phase_ != Phase::Falling && phase_ != Phase::Lost && R_.parts[size_t(m.part)].stage == stage_ + 1 && !m.dead && !q->empty;
        const double to = now ? clamp(want_, e.least, 1) : 0;
        m.throttle += clamp(to - m.throttle, -kDt / 0.4, kDt / kSpool);
        m.on = to > 0;
        if (m.throttle <= 0) { m.throttle = 0; continue; }
        const double kg = m.throttle * e.vac / (e.isp * kG) * kDt, ox = kg * e.mix / (1 + e.mix);
        if (q && R_.branches[size_t(q->branch)].borrows) {
            const Stage& st = R_.stages[size_t(stage_)];
            if (spent_ >= st.use || tank(p, stage_, Fluid::Oxygen) < ox || tank(p, stage_, e.fuel) < kg - ox) { m.throttle = 0; m.on = false; continue; }
            spent_ += take(p, stage_, Fluid::Oxygen, ox) + take(p, stage_, e.fuel, kg - ox);
        } else {
            if (!q || run(q->first, q->last, Fluid::Oxygen) < ox || run(q->first, q->last, e.fuel) < kg - ox) { m.throttle = 0; m.on = false; if (q) for (Side& a : p.sides) if (a.last == m.side) a.empty = true; continue; }
            drain(q->first, q->last, Fluid::Oxygen, ox); drain(q->first, q->last, e.fuel, kg - ox);
        }
        const double F = m.throttle * std::max(0.0, e.vac - (e.vac - e.sea) * press / 101325), sx = std::sin(m.leanX), sz = std::sin(m.leanZ);
        shove(fromTo({0, 1, 0}, m.up).rotate(Vec3{sx, std::sqrt(std::max(0.0, 1 - sx * sx - sz * sz)), sz} * F), m.pos);
    }
    for (Puffer& j : p.jets) if (j.use > 0) {
        double& fuel = jetFuel_[size_t(j.part)];
        const Thruster& t = thrusterOf(r_.parts[size_t(j.part)]);
        if (fuel <= 0) { j.use = 0; continue; }
        fuel = std::max(0.0, fuel - j.use * t.push / (t.isp * kG) * kDt);
        shove(j.push * (j.use * t.push * (1 - 0.5 * press / 101325)), j.pos);
    }
    if (p.retro > 0) { p.retro -= kDt; sum_.push.y -= bodies_[i].mass * 15; }
    if (p.escape > 0) {
        const double F = r_.parts[size_t(p.first)].escapePush * 1000;
        const double kg = std::min(p.escape, F / (250 * kG) * kDt);
        p.escape -= kg;
        sum_.push += Vec3{0.12, 0.993, 0} * F;               // aside, out of the way of what follows
    }
}

// The air on every part by itself, so that a turning or tumbling rocket feels it where it hits
void TestFlight::air(size_t i, const Sky& s, const Vec3& wind) {
    const Piece& p = pieces_[i];
    Body& b = bodies_[i];
    air_ = {};
    const Vec3 v0 = b.rot.unrotate(b.vel - planet::airVelocity(b.pos) - wind);
    const double V = length(v0);
    b.mach = V / s.a; b.dynamicPressure = 0.5 * s.rho * V * V; b.angleOfAttack = V > 1 ? angleBetween({0, 1, 0}, v0) : 0;
    b.heatFlux = 1.7415e-4 * std::sqrt(s.rho / std::max(0.5, b.modules[0].radius)) * V * V * V;
    for (int k = p.first; k <= p.last; ++k) loads_[size_t(k)] = {};
    if (s.rho <= 0 || V < 0.01) return;
    const Vec3 mid = middle(i);
    double wide = 0;
    Vec3 foot, along{0, 1, 0};                                 // of the run of parts at hand
    int top = p.first;
    auto feel = [&](int k) {
        const Built& o = R_.parts[size_t(k)];
        const Part& q = r_.parts[size_t(k)];
        wide = std::max(wide, o.wide);
        auto put = [&](double y, auto&& force) {
            const Vec3 at = foot + along * y - mid, v = v0 + cross(b.spin, at);
            const double side = std::hypot(v.x, v.z), all = length(v);
            if (side < 1e-4) return;
            const double F = force(all, side, v.y) * 0.5 * s.rho;
            const Vec3 f = Vec3{-v.x / side, 0, -v.z / side} * F;
            loads_[size_t(k)].push += f;
            loads_[size_t(k)].turn += cross(at, f);
        };
        const double d = kPi * (o.low * o.low - (k > top ? o.top * o.top : 0));
        if (std::abs(d) > 0.01) put(o.y0 + q.L * 0.4, [&](double, double side, double ax) { return ax > 0 ? 2 * d * side * ax : 0.0; });
        put((o.y0 + o.y1) / 2, [&](double, double side, double) { return sideDrag(side / s.a) * (o.R + o.top) * q.L * side * side; });
        if (q.fins.n > 0) {
            const double ar = 2 * sq(q.fins.span) / o.finArea, slope = 2 * kPi * ar / (2 + std::sqrt(4 + ar * ar)), A = o.finArea * 2 * (q.fins.n / 4);
            put(o.y0 + q.fins.root * 0.4, [&](double all, double side, double ax) { const double a = side / all; return (std::min(slope * a, 1.1) * std::abs(ax) / all + 1.1 * a * a) * A * all * all; });      // beyond about 20 degrees the flow lets go
        }
    };
    for (int k = p.first; k <= p.last; ++k) feel(k);
    const double own = wide;
    for (const Side& a : p.sides) {
        foot = a.foot; along = a.up; top = a.first; wide = 0;
        for (int k = a.first; k <= a.last; ++k) { loads_[size_t(k)] = {}; feel(k); air_.push += loads_[size_t(k)].push; air_.turn += loads_[size_t(k)].turn; }
        const Vec3 D{0, -0.5 * s.rho * (v0.y > 0 ? noseDrag(b.mach) : 1.05) * kPi * wide * wide * std::abs(v0.y) * v0.y, 0};
        air_.push += D; air_.turn += cross(a.foot - mid, D);
    }
    wide = own;
    for (int k = p.first; k <= p.last; ++k) { air_.push += loads_[size_t(k)].push; air_.turn += loads_[size_t(k)].turn; }
    const bool blunt = r_.parts[size_t(p.first)].kind != Kind::Nose && r_.parts[size_t(p.first)].kind != Kind::Capsule;
    const double cd = p.home ? 1.3 : v0.y > 0 ? noseDrag(b.mach) + (blunt ? 0.45 : 0) : 1.05, A = kPi * wide * wide;
    const double shape = p.first == 0 && !p.home && v0.y > 0 ? std::max(-0.6 * cd * A, R_.shapeDrag * (b.mach < 0.8 ? 0.15 : b.mach < 1.1 ? lerp(0.15, 1, (b.mach - 0.8) / 0.3) : 1)) : 0;
    const Vec3 D{0, -0.5 * s.rho * (cd * A + shape) * std::abs(v0.y) * v0.y, 0};
    air_.push += D;
    if (!p.sides.empty()) air_.turn += cross(Vec3{-mid.x, 0, -mid.z}, D);
    if (p.chute > 0) {
        const Part& q = r_.parts[size_t(p.first)];
        air_.push -= v0 * (0.5 * s.rho * V * 0.85 * q.chutes * kPi / 4 * sq(q.chuteD) * sq(p.chute));
    }
}

// Is every wall still up to what it carries right now?
void TestFlight::check(size_t i, const Sky& s) {
    Piece& p = pieces_[i];
    Body& b = bodies_[i];
    if (p.home) return;                                       // the capsule alone is built for worse
    const double cgY = R_.parts[size_t(p.last)].y0 + b.cg, axial = sum_.push.y / b.mass;
    // What each slice feels sideways, the turning included
    const Vec3 lat = Vec3{sum_.push.x, 0, sum_.push.z} / b.mass, turn = sum_.turn / b.inertiaSide;
    struct Hang { int host; double m, y, F; Vec3 out; double low, apart; Vec3 below, above; };     // F: its own engines. below, above: what its two rings of struts push the hull sideways with
    std::vector<Hang> hung;
    for (const Side& a : p.sides) {
        Hang g{a.host, 0, 0, 0, {}, 0, 0, {}, {}};
        double at = 0;
        g.m = sideMass(a, &at);
        const Vec3 c = a.foot + a.up * at;
        g.y = c.y; g.out = {c.x, 0, c.z};
        for (const Motor& m : p.motors) if (m.side == a.last) { const rocket::Engine& e = R_.parts[size_t(m.part)].e; g.F += m.throttle * std::max(0.0, e.vac - (e.vac - e.sea) * s.p / 101325) * m.up.y; }
        Vec3 push, bend;
        for (int k = a.first; k <= a.last; ++k) { push += loads_[size_t(k)].push; bend += loads_[size_t(k)].turn; }
        g.low = a.foot.y; g.apart = clamp(R_.parts[size_t(a.first)].y1 * 0.9 * a.up.y, 1.0, std::max(1.0, R_.parts[size_t(p.first)].y1 - g.low));
        const Vec3 drags = (lat + cross(turn, Vec3{0, g.y - cgY, 0})) * -g.m, mid = middle(i);
        bend += cross(Vec3{0, mid.y - g.low, 0}, push) + cross(Vec3{0, g.y - g.low, 0}, drags);
        g.above = {-bend.z / g.apart, 0, bend.x / g.apart};
        g.below = push + drags - g.above;
        hung.push_back(g);
    }
    double above = 0;
    int worst = -1;
    Fail how;
    double most = 1;
    for (int k = p.first; k <= p.last; ++k) {
        const Built& o = R_.parts[size_t(k)];
        const Part& q = r_.parts[size_t(k)];
        const double carries = above + o.dry;
        above += massOf(k);
        Vec3 M;                                               // about x and z, at the bottom of this part
        for (int j = p.first; j <= k; ++j) {
            const double y = middleOf(j);
            const Vec3 arm{0, y - o.y0, 0};
            M += cross(arm, loads_[size_t(j)].push);
            M -= cross(arm, (lat + cross(turn, Vec3{0, y - cgY, 0})) * massOf(j));
        }
        double more = 0;                                      // N that the branches hang on here or above press down with
        for (const Hang& g : hung) if (g.host <= k) {
            more += g.m * axial - g.F;
            M += cross(Vec3{0, g.low - o.y0, 0}, g.below) + cross(g.out, Vec3{0, g.F - g.m * axial, 0});
        }
        for (const Hang& g : hung) if (g.low + g.apart > o.y0) M += cross(Vec3{0, g.low + g.apart - o.y0, 0}, g.above);
        Load l{};
        l.t = std::max(0.0, clock());
        l.F = std::max(0.0, carries * std::abs(axial) + more + std::abs(std::min(0.0, air_.push.y)) * 0.5);
        l.M = std::hypot(M.x, M.z); l.outside = s.p;
        l.head = prop_[size_t(k)] > 0 ? info(q.fluid).rho * std::max(0.0, axial) * std::max(0.0, prop_[size_t(k)] / std::max(1.0, o.cap) * q.L - o.R * 0.7071) : 0;
        // Above its limit a metal goes soft: half its strength 150 degrees further on. The resin of carbon fibre goes much sooner. Our estimate.
        const double soft = std::pow(0.5, std::max(0.0, skin_[size_t(k)] - 273 - o.w.m->tmax) / (o.w.m->kind == "Composite" ? 50 : 150));
        double lo = 0.02, hi = 50;                            // how much stronger than now it would have to be to just hold
        if (breaking(r_, q, o, l, soft).t < 0) { for (int z = 0; z < 8; ++z) { const double m = std::sqrt(lo * hi); (breaking(r_, q, o, l, soft * m).t < 0 ? hi : lo) = m; } strain_[size_t(k)] = hi; }
        else {
            const Fail f = breaking(r_, q, o, l, soft);
            const double over = f.load / std::max(1e-9, f.can);
            strain_[size_t(k)] = over;
            if (over > most) { most = over; worst = k; how = f; }
        }
    }
    if (worst < 0 || b.status != BodyStatus::Flying) return;
    const std::string name = r_.parts[size_t(worst)].name;
    if (p.ours && !ending_.over) {
        const double hot = skin_[size_t(worst)] - 273;
        const bool heat = hot > R_.parts[size_t(worst)].w.m->tmax, turned = b.dynamicPressure > 1500 && std::max(tilt_, b.angleOfAttack) > 20 * kDeg;
        auto number = [&](double v) { return how.can < 100 ? tenth(v) : whole(v); };
        std::string text = how.burst ? "The pressure pulled on the wall with " + whole(how.load) + " MPa, and it tears at " + whole(how.can) + "."
                                     : "Its wall had to carry " + number(how.load) + " kN for every metre around, and it gives way at " + number(how.can) + ".";
        if (turned) text = "The rocket had turned " + whole(std::max(tilt_, b.angleOfAttack) / kDeg) + " degrees off its path, so the air hit it from the side. " + text;
        else if (heat) text = "Rubbing against the air had heated it to " + whole(hot) + " °C, and it goes soft above " + whole(R_.parts[size_t(worst)].w.m->tmax) + ". " + text;
        else if (!how.burst && R_.breaks < 0) text += " It went wrong in the wind " + tenth(planet::altitude(b.pos) / 1000) + " km up.";
        end(false, name + (how.burst ? " burst" : std::string(" ") + kFold) + (clock() < 1 ? std::string(" at liftoff") : " " + whole(clock()) + " s after liftoff"), text, worst, turned ? Fix{} : heat ? Fix{Fix::Cork} : Fix{Fix::Size});
    }
    split(i, worst, how.burst ? " burst" : " crumpled");
}

int TestFlight::addPiece(int first, int last, size_t from, double dv) {
    const Piece old = pieces_[from];
    Piece p;
    p.first = first; p.last = last;
    for (const Motor& m : old.motors) if (m.side < 0 && m.part >= first && m.part <= last) { p.motors.push_back(m); p.motors.back().throttle = 0; p.motors.back().on = false; }
    for (const Puffer& j : old.jets) if (j.part >= first && j.part <= last) { p.jets.push_back(j); p.jets.back().use = 0; }
    for (const Side& a : old.sides) if (a.host >= first && a.host <= last) {
        p.sides.push_back(a);
        for (const Motor& m : old.motors) if (m.side == a.last) { p.motors.push_back(m); p.motors.back().throttle = 0; p.motors.back().on = false; }
    }
    Body b;
    const Body was = bodies_[from];
    b.id = next_++;
    b.rot = b.prevRot = was.rot; b.spin = was.spin; b.status = BodyStatus::Flying;
    pieces_.push_back(p);
    bodies_.push_back(b);
    const size_t i = pieces_.size() - 1;
    weigh(i);
    Body& n = bodies_[i];
    const double wasBase = R_.parts[size_t(old.last)].y0;
    const Vec3 at = was.rot.rotate(Vec3{0, R_.parts[size_t(last)].y0 + n.cg - wasBase - was.cg, 0} + pieces_[i].off - old.off);
    n.pos = n.prevPos = was.pos + at;
    n.vel = was.vel + cross(was.rot.rotate(was.spin), at) + rng_.direction() * dv;
    n.spin += rng_.direction() * (dv * 0.12);
    return int(i);
}

// A branch lets go, on purpose or not, and flies on by itself
void TestFlight::release(size_t i, size_t side, const char* why, bool torn) {
    const Side a = pieces_[i].sides[side];
    const Vec3 was = middle(i);
    const Body b = bodies_[i];
    Piece p;
    p.first = a.first; p.last = a.last;
    const Quat turn = fromTo({0, 1, 0}, a.up);
    for (int k = a.first; k <= a.last; ++k) if (R_.parts[size_t(k)].hasEngine) for (int z = 0; z < int(r_.parts[size_t(k)].n); ++z) {
        const Part& t = r_.parts[size_t(k)];
        const Vec3 at = seat(int(t.n), R_.parts[size_t(k)].e.d, t.d, z);
        Motor m;
        m.part = k; m.pos = {at.x, bellBase(R_, k, t.L), at.z};
        p.motors.push_back(m);
    }
    double left = 0;
    for (int k = a.first; k <= a.last; ++k) left += prop_[size_t(k)];
    if (torn && left > 300) p.fuse = rng_.range(0.4, 2.5);
    Body n;
    n.id = next_++; n.status = BodyStatus::Flying; n.rot = n.prevRot = b.rot * turn; n.spin = turn.unrotate(b.spin);
    sayAt(torn ? EventType::Breakup : EventType::Staging, i, a.foot.y, r_.branches[size_t(a.branch)].name + why);
    // The rest first: without this weight it balances somewhere else, but the hull must not jump
    Piece& q = pieces_[i];
    q.sides.erase(q.sides.begin() + long(side));
    std::vector<Motor> stay;
    std::vector<int> now(q.motors.size(), -1);
    for (size_t k = 0; k < q.motors.size(); ++k) if (q.motors[k].side != a.last) { now[k] = int(stay.size()); stay.push_back(q.motors[k]); }
    q.motors = std::move(stay);
    for (int& k : order_) k = now[size_t(k)];
    weigh(i);
    const Vec3 shift = b.rot.rotate(middle(i) - was);
    bodies_[i].pos += shift; bodies_[i].prevPos += shift; bodies_[i].vel += cross(b.rot.rotate(b.spin), shift);
    // Small rockets at both ends push it out at 4 m/s, the nose a little faster (our choice)
    Vec3 out{a.foot.x, 0, a.foot.z};
    out = normalize(out, {1, 0, 0});
    pieces_.push_back(std::move(p));
    bodies_.push_back(std::move(n));
    const size_t k = pieces_.size() - 1;
    weigh(k);
    Body& f = bodies_[k];
    const Vec3 at = b.rot.rotate(a.foot + a.up * f.cg - was);
    f.pos = f.prevPos = b.pos + at;
    f.vel = b.vel + cross(b.rot.rotate(b.spin), at) + b.rot.rotate(out) * (torn ? 2 : 4);
    f.spin += turn.unrotate(cross({0, 1, 0}, out)) * 0.03;
}

void TestFlight::beside(size_t i, const Sky& s) {
    if (!pieces_[i].ours || bodies_[i].status != BodyStatus::Flying) return;
    const double axial = sum_.push.y / bodies_[i].mass;
    for (size_t k = 0; k < pieces_[i].sides.size();) {
        Side& a = pieces_[i].sides[k];
        const Branch& br = r_.branches[size_t(a.branch)];
        const Hung& h = R_.branches[size_t(a.branch)];
        const std::string name = br.name;
        if (R_.parts[size_t(a.last)].stage == stage_ + 1 && !a.empty && br.feed && h.built.stages[0].F <= 0 && !order_.empty()) {
            const rocket::Engine& e = R_.parts[size_t(pieces_[i].motors[size_t(order_[0])].part)].e;
            double ox = run(a.first, a.last, Fluid::Oxygen), fuel = run(a.first, a.last, e.fuel);
            a.empty = std::min(ox / e.mix, fuel) * (1 + e.mix) < 0.006 * h.use + e.vac / (e.isp * kG) * kDt * 10;
        }
        if ((br.drop == Branch::Empty && a.empty) || (br.drop == Branch::Time && clock() >= br.dropT)) { release(i, k, " drops", false); continue; }
        // Struts, as in the calculation
        double F = 0, wide = 0;
        for (const Motor& m : pieces_[i].motors) if (m.side == a.last) { const rocket::Engine& e = R_.parts[size_t(m.part)].e; F += m.throttle * std::max(0.0, e.vac - (e.vac - e.sea) * s.p / 101325); }
        for (const Built& o : h.built.parts) wide = std::max(wide, o.R);
        const double mass = sideMass(a), force = std::abs(mass * axial - F), n = br.join.n, area = br.join.area * 1e-4, apart = std::max(0.5, h.built.height * 0.8);
        a.strut = (force / (2 * n) * 1.414 + force * (wide + br.gap) / apart / n) / area / (materialOf(r_, br.join.mat).u * 1e6);
        if (a.strut > 1) {
            end(false, name + " tore off " + whole(clock()) + " s after liftoff", "Its struts had to hold " + whole(force / 1000) + " kN, " + tenth(a.strut) + " times what they can take. Thicker or more struts, or a smaller gap, would hold it.", a.host);
            release(i, k, " tears off", true); continue;
        }
        // And its own walls
        const double held = mass * axial - F, joint = h.built.height * 0.9;
        double above = 0, most = 1;
        int worst = -1;
        Fail how;
        for (int j = a.first; j <= a.last; ++j) {
            const Built& o = R_.parts[size_t(j)];
            const Part& q = r_.parts[size_t(j)];
            Load l{};
            l.t = std::max(0.0, clock()); l.outside = s.p;
            l.F = std::max(0.0, (above + o.dry) * std::max(0.0, axial) + bodies_[i].dynamicPressure * kPi * o.wide * o.wide * 0.5 - (o.y0 < joint ? held / 2 : 0));
            const double level = prop_[size_t(j)] / std::max(1.0, o.cap);
            l.head = prop_[size_t(j)] > 0 ? info(q.fluid).rho * std::max(0.0, axial) * std::max(0.0, level * q.L - o.low * 0.7071) : 0;
            above += massOf(j);
            const Fail f = breaking(r_, q, o, l, 1);
            strain_[size_t(j)] = f.t < 0 ? 0 : f.load / std::max(1e-9, f.can);
            if (f.t >= 0 && strain_[size_t(j)] > most) { most = strain_[size_t(j)]; worst = j; how = f; }
        }
        if (worst >= 0) {
            end(false, r_.parts[size_t(worst)].name + (how.burst ? " burst " : " crumpled ") + whole(clock()) + " s after liftoff", "On " + name + ": its wall had to carry " + whole(how.load) + (how.burst ? " MPa" : " kN for every metre around") + ", and it gives way at " + whole(how.can) + ".", worst, Fix{Fix::Size});
            release(i, k, how.burst ? " bursts" : " crumples", true); continue;
        }
        ++k;
    }
}

// A wall gave way: what was above and below it go their own ways, and torn tanks do not last long
void TestFlight::split(size_t i, int part, const char* why) {
    const Piece old = pieces_[i];
    const Built& o = R_.parts[size_t(part)];
    const double mid = (o.y0 + o.y1) / 2, spill = prop_[size_t(part)];
    const bool tanks = r_.parts[size_t(part)].kind == Kind::Tank;
    const bool lone = old.first == old.last;
    sayAt(EventType::Breakup, i, mid, old.ours ? r_.parts[size_t(part)].name + why : "");
    if (old.ours) { apart_ = true; phase_ = Phase::Lost; }
    // The crew's computer sees it coming apart and fires the escape engines
    const bool crewed = old.ours && old.first == 0 && r_.parts[0].kind == Kind::Capsule && r_.parts[0].crew > 0;
    if (crewed && part == 0) ending_.crew = "It was the capsule itself that gave way. The crew is lost.";
    if (old.first == 0 && part > 0) leave(i, "The rocket came apart");
    const int first = pieces_[i].first;
    if (spill > 500) sayAt(EventType::Explosion, i, mid, "", spill * kBlast);
    auto tail = [&](int a, int z) {
        if (a > z) return;
        const int k = addPiece(a, z, i, 4);
        double inside = 0;
        for (int j = a; j <= z; ++j) inside += prop_[size_t(j)];
        if (inside > 300) pieces_[size_t(k)].fuse = rng_.range(0.15, 1.8);
    };
    if (part >= first) tail(first, part - 1);
    if (!tanks && !lone) tail(part, part);                             // bent metal, still in one lump
    prop_[size_t(part)] = 0;
    tail(part + 1, old.last);
    for (bool more = tanks || lone; more;) {               // what hung on the broken part is on its own
        more = false;
        for (size_t k = 0; k < pieces_[i].sides.size(); ++k) if (pieces_[i].sides[k].host == part) { release(i, k, " breaks loose", true); more = true; break; }
    }
    bodies_[i].status = BodyStatus::Destroyed;
    pieces_[i].ours = false;
}

void TestFlight::blow(size_t i) {
    Piece old = pieces_[i];
    double all = 0;
    for (int k = old.first; k <= old.last; ++k) all += prop_[size_t(k)];
    for (const Side& a : old.sides) for (int k = a.first; k <= a.last; ++k) { all += prop_[size_t(k)]; prop_[size_t(k)] = 0; }
    const double top = R_.parts[size_t(old.first)].y1, base = R_.parts[size_t(old.last)].y0;
    if (old.ours && r_.parts[0].kind == Kind::Capsule && old.first == 0 && !old.home) { leave(i, "The rocket blew up"); old = pieces_[i]; }
    sayAt(EventType::Explosion, i, (top + base) / 2, "", std::max(2e8, all * kBlast));
    for (int k = old.first; k <= old.last; ++k) prop_[size_t(k)] = 0;
    if (planet::altitude(bodies_[i].pos) > 60) for (int k = old.first; k <= old.last; ++k) if (r_.parts[size_t(k)].kind != Kind::Tank) addPiece(k, k, i, 22);      // the solid ends survive for a while
    bodies_[i].status = BodyStatus::Destroyed;
    pieces_[i].ours = false;
}

// The capsule gets away from what is left
void TestFlight::leave(size_t i, const char* why) {
    Piece& p = pieces_[i];
    const Part& c = r_.parts[0];
    if (p.first != 0 || c.kind != Kind::Capsule || p.home) return;
    const bool power = c.escapePush > 0 && c.escapeFuel > 0 && planet::altitude(bodies_[i].pos) < 60000;
    const int k = p.last == 0 ? int(i) : addPiece(0, 0, i, 0);
    Piece& h = pieces_[size_t(k)];
    h.home = true; h.ours = false; h.jets.clear(); h.motors.clear(); h.sides.clear();
    h.escape = power ? c.escapeFuel : 0;
    bodies_[size_t(k)].modules.clear();
    weigh(size_t(k));
    if (k != int(i)) { pieces_[i].first = 1; std::erase_if(pieces_[i].sides, [](const Side& a) { return a.host == 0; }); std::erase_if(pieces_[i].motors, [&](const Motor& m) { if (m.side < 0) return false; for (const Side& a : pieces_[i].sides) if (a.last == m.side) return false; return true; }); weigh(i); light(i); }
    if (!power) bodies_[size_t(k)].vel += bodies_[size_t(k)].rot.rotate({0, 3, 0});
    sayAt(EventType::CapsuleSeparation, size_t(k), 0, std::string(why) + (power ? ". Escape engines pull the crew away" : ". The capsule separates"));
    ending_.crew = c.crew > 0 ? "The capsule got away." : "";
}

// An empty stage falls away
void TestFlight::drop(size_t i) {
    int cut = pieces_[i].last;
    while (cut >= pieces_[i].first && R_.parts[size_t(cut)].stage <= stage_ + 1) --cut;
    if (cut < pieces_[i].first) return;
    const int k = addPiece(cut + 1, pieces_[i].last, i, 0);
    pieces_[size_t(k)].retro = 1;
    bodies_[size_t(k)].spin += rng_.direction() * 0.02;
    sayAt(EventType::Staging, i, R_.parts[size_t(cut)].y0, "Stage " + std::to_string(stage_ + 1) + " drops");
    Piece& p = pieces_[i];
    const double wasBase = R_.parts[size_t(p.last)].y0, wasCg = bodies_[i].cg;
    p.last = cut;
    const Vec3 wasOff = p.off;
    std::erase_if(p.sides, [&](const Side& a) { return a.host > cut; });
    std::erase_if(p.motors, [&](const Motor& m) { if (m.side < 0) return m.part > cut; for (const Side& a : p.sides) if (a.last == m.side) return false; return true; });
    std::erase_if(p.jets, [&](const Puffer& j) { return j.part > cut; });
    weigh(i);
    Body& b = bodies_[i];
    const Vec3 at = b.rot.rotate(Vec3{0, R_.parts[size_t(cut)].y0 + b.cg - wasBase - wasCg, 0} + p.off - wasOff);
    b.pos += at; b.prevPos += at; b.vel += cross(b.rot.rotate(b.spin), at);
    ++stage_; spent_ = 0; wait_ = kStageWait; nudge_ = {};
    phase_ = Phase::Coast;
    light(i);
}

// Something has come down
void TestFlight::ground(size_t i) {
    Piece& p = pieces_[i];
    Body& b = bodies_[i];
    const Vec3 at = planet::toGround(b.pos, time_), v = planet::groundRotation(time_).unrotate(b.vel - planet::airVelocity(b.pos));
    const Vec3 nose = planet::groundRotation(time_).unrotate(b.rot.rotate({0, 1, 0}));
    const Module& m = b.modules[0];
    // The lowest point: one of the ends
    const double low = planet::altitude(b.pos) - std::max(nose.y * b.cg, -nose.y * (m.length - b.cg)) - m.radius * std::sqrt(std::max(0.0, 1 - nose.y * nose.y));
    if (low > 0 || v.y > 0) return;
    const bool water = planet::isWater(at);
    const double speed = p.home && p.chute > 0 ? -v.y : length(v);         // under parachutes the wind only carries it along
    if (p.home && speed < 25) {
        b.status = water ? BodyStatus::Floating : BodyStatus::Landed;
        b.groundPos = at; b.groundRot = planet::groundRotation(time_).conj() * b.rot; b.vel = planet::airVelocity(b.pos); b.spin = {};
        p.chute = 0; weigh(i);
        for (Parachute& c : b.modules[0].chutes) c.deployed = false;
        sayAt(water ? EventType::Splashdown : EventType::Touchdown, i, 0, water ? "Splashdown" : "Touchdown", speed);
        if (r_.parts[0].crew > 0) ending_.crew = "The crew " + std::string(water ? "splashed down" : "landed") + " at " + tenth(speed) + " m/s and " + (speed < (water ? 10 : 9) ? "is safe." : speed < 15 ? "is hurt: that is too hard." : "did not survive that.");
        return;
    }
    if (p.home && r_.parts[0].crew > 0) ending_.crew = "The capsule hit the " + std::string(water ? "water" : "ground") + " at " + whole(speed) + " m/s. The crew is lost.";
    double all = 0;
    for (int k = p.first; k <= p.last; ++k) all += prop_[size_t(k)];
    for (const Side& a : p.sides) for (int k = a.first; k <= a.last; ++k) all += prop_[size_t(k)];
    if (p.ours) { end(false, "It came back down", "It hit the " + std::string(water ? "water" : "ground") + " " + whole(clock()) + " s after liftoff at " + whole(speed) + " m/s. The engines could not hold it up or could not keep it straight."); phase_ = Phase::Lost; if (r_.parts[0].kind == Kind::Capsule && p.first == 0 && ending_.crew.empty() && r_.parts[0].crew > 0) ending_.crew = "The crew is lost."; }
    say(water ? EventType::Splashdown : EventType::Crash, Vec3{at.x, 1, at.z}, {}, p.ours || p.home ? "Hits the ground" : "", speed);
    if (all > 300) say(EventType::Explosion, Vec3{at.x, 3, at.z}, {0, 4, 0}, "", all * kBlast);
    b.status = BodyStatus::Destroyed;
    p.ours = false;
}

// ---- One step ----------------------------------------------------------------------------------

void TestFlight::step() {
    time_ += kDt;
    const double T = clock();
    const int lead = [&] { for (size_t i = 0; i < pieces_.size(); ++i) if (pieces_[i].ours && bodies_[i].status != BodyStatus::Destroyed) return int(i); return -1; }();
    if (lead >= 0) {
        const size_t i = size_t(lead);
        Body& b = bodies_[i];
        if (phase_ == Phase::Countdown) {
            // Filling them puts the pressure on. A metal that cannot be welded has cracks along every seam
            if (T >= -5 && T - kDt < -5) for (int k = 0; k < main_; ++k) {
                const Material& m = *R_.parts[size_t(k)].w.m;
                if (m.welds || r_.parts[size_t(k)].kind != Kind::Tank) continue;
                end(false, r_.parts[size_t(k)].name + " cracked along its welds", m.name + " cracks when it is welded. The tank came up to pressure and the seams let go before the engines could start. It needs another metal.", k);
                split(i, k, " cracked open");
                break;
            }
            if (bodies_[i].status == BodyStatus::Destroyed) return;
            if (T >= -kHold && !lit_ && !able_) lit_ = true;
            if (T >= -kHold && !lit_) { lit_ = true; double F = 0; for (int k : order_) F += R_.parts[size_t(pieces_[i].motors[size_t(k)].part)].e.sea; sayAt(EventType::Ignition, i, 0, "Ignition", F); }
            if (T >= 0) phase_ = Phase::Climb;
        } else if (phase_ == Phase::Coast) {
            wait_ -= kDt;
            if (wait_ <= 0) {
                if (order_.empty()) { phase_ = Phase::Falling; }
                else { lit_ = true; phase_ = Phase::Upper; double F = 0; for (int k : order_) F += R_.parts[size_t(pieces_[i].motors[size_t(k)].part)].e.vac; sayAt(EventType::Ignition, i, R_.parts[size_t(pieces_[i].last)].y0, "Stage " + std::to_string(stage_ + 1) + " lights", F); }
            }
        }
        if (phase_ == Phase::Climb || phase_ == Phase::Upper || phase_ == Phase::Coast || phase_ == Phase::Countdown) {
            if (int(std::round(time_ / kDt)) % 5 == 0) guide(i);
            // There yet?
            const Vec3 up = normalize(b.pos);
            const double rT = planet::kRadius + r_.plan.orbit * 1000, vh = length(reject(b.vel, up)), h = planet::altitude(b.pos);
            if (phase_ == Phase::Upper || (phase_ == Phase::Climb && h > 100000)) {
                const double v2 = dot(b.vel, b.vel), rr = length(b.pos), a = 1 / (2 / rr - v2 / planet::kMu), hz = rr * vh, e = std::sqrt(std::max(0.0, 1 - hz * hz / (planet::kMu * a)));
                const double low = a > 0 ? a * (1 - e) - planet::kRadius : -1e7;
                if ((vh >= std::sqrt(planet::kMu / rT) && low > 120000) || (low > r_.plan.orbit * 1000 - 8000 && low > 120000)) {
                    const Stage& st = R_.stages[size_t(stage_)];
                    for (Motor& m : pieces_[i].motors) { m.throttle = 0; m.on = false; }
                    order_.clear();
                    phase_ = Phase::Orbit;
                    const double left = std::max(0.0, st.use - spent_), high = a * (1 + e) - planet::kRadius;
                    end(true, "In orbit", "It circles the Earth between " + whole(low / 1000) + " and " + whole(high / 1000) + " km up, " + whole(T / 60 - 0.5) + " min " + whole(std::fmod(T, 60) < 59.5 ? std::fmod(T, 60) : 59) + " s after liftoff, with " + weight(left) + " of fuel left. That is about how much more cargo it could have carried." +
                        (R_.breaks >= 0 ? " It was lucky with the wind: in the worst it has to stand, the " + r_.parts[size_t(R_.breaks)].name + " gives way." : ""));
                    sayAt(EventType::Note, i, R_.parts[size_t(pieces_[i].last)].y0, "Engines off. In orbit");
                }
            }
        }
    }
    const size_t count = pieces_.size();                       // pieces that come apart in this step fly from the next one on
    for (size_t i = 0; i < count; ++i) {
        if (!bodies_[i].active()) { if (bodies_[i].atRest()) { bodies_[i].prevPos = bodies_[i].pos; bodies_[i].prevRot = bodies_[i].rot; bodies_[i].pos = planet::toInertial(bodies_[i].groundPos, time_); bodies_[i].rot = planet::groundRotation(time_) * bodies_[i].groundRot; } continue; }
        if (pieces_[i].fuse >= 0 && (pieces_[i].fuse -= kDt) < 0) { bodies_[i].prevPos = bodies_[i].pos; bodies_[i].pos += bodies_[i].vel * kDt; blow(i); continue; }
        weigh(i);
        Body* b = &bodies_[i];
        b->prevPos = b->pos; b->prevRot = b->rot;
        const double h = planet::altitude(b->pos);
        const Sky s = sky(h, r_.plan.warm);
        const Quat g = planet::groundRotation(time_);
        const Vec3 gust = b->status == BodyStatus::Clamped ? Vec3{} : g.rotate(wind(std::max(0.0, h)));      // near the pad ground and inertial axes agree
        sum_ = {};
        const bool ours = pieces_[i].ours && (phase_ == Phase::Countdown || phase_ == Phase::Climb || phase_ == Phase::Coast || phase_ == Phase::Upper);
        if (ours) drive(i);
        else for (Puffer& j : pieces_[i].jets) j.use = 0;
        burn(i, s.p);
        const Vec3 control = sum_.turn;
        air(i, s, gust);
        const double thrust = sum_.push.y;
        sum_.push += air_.push; sum_.turn += air_.turn;
        // Engines that fire into their own rocket cut through it like a torch
        if (ours && lit_) {
            int hit = -1;
            for (const Motor& m : pieces_[i].motors) if (m.side < 0 && m.throttle > 0.4 && m.part < pieces_[i].last) hit = std::max(hit, m.part + 1);
            if (hit >= 0 && (torch_ += kDt) > 1.2) {
                end(false, r_.parts[size_t(hit)].name + " was burned through", "The " + R_.parts[size_t(hit - 1)].e.name + " above it fires right into it, at more than 3,000 °C. Engines need open space under them: put them at the bottom, or a stage separator in between.", hit);
                split(i, hit, " burned through");
                continue;
            }
        }
        Piece& p = pieces_[i];
        if (ours) nudge_ += (sum_.turn - control - nudge_) * std::min(1.0, kDt / 0.25);

        if (b->status == BodyStatus::Clamped) {
            b->pos = planet::toInertial(b->groundPos, time_); b->rot = g; b->vel = planet::airVelocity(b->pos);
            b->felt = {0, 1, 0}; b->gLoad = 1;
            if (T >= 3 && !able_ && !ending_.over) { phase_ = Phase::Lost; order_.clear(); nothing(); sayAt(EventType::Note, i, 0, "Nothing happened"); }
            if (T >= 0 && able_) {
                if (thrust > b->mass * kG * 1.001) { b->status = BodyStatus::Flying; sayAt(EventType::Liftoff, i, R_.parts[size_t(p.last)].y0, "Liftoff"); }
                else if ((sitting_ += kDt) > 9) {
                    order_.clear(); for (Motor& m : p.motors) { m.throttle = 0; m.on = false; }
                    phase_ = Phase::Lost;
                    Fix fix; int part = R_.stages[0].engine;
                    for (const Note& n : R_.notes) if (n.fix.what == Fix::MoreEngines) fix = n.fix;
                    end(false, "It never leaves the pad", "The engines push " + whole(thrust / 1000) + " kN, but the rocket weighs " + whole(b->mass * kG / 1000) + " kN. It needs more push or less weight.", part, fix);
                    sayAt(EventType::Note, i, 0, "Engines off");
                }
            }
            continue;
        }
        if (p.home) {      // heavy shield first, small jets of its own keep it there. Nose first while the escape engines burn
            const Vec3 v = b->vel - planet::airVelocity(b->pos) - gust;
            const Vec3 to = p.escape > 0 ? b->rot.rotate({0, 1, 0}) : -normalize(v, -normalize(b->pos));
            const Vec3 now = b->rot.rotate({0, 1, 0}), axis = cross(now, p.chute > 0.05 ? normalize(b->pos) : to);
            const double off = length(axis) < 1e-3 && dot(now, to) < 0 ? 1 : 0;
            sum_.turn = (b->rot.unrotate(axis + anyPerpendicular(now) * off) * 1.0 - b->spin * 1.6) * b->inertiaSide;
            const double sink = -dot(b->vel, normalize(b->pos));
            if (p.escape <= 0 && p.chute <= 0 && r_.parts[0].chutes > 0 && h < 4500 && sink > 5 && length(v) < 260) { p.chute = 0.02; sayAt(EventType::ChuteOpen, i, 0, "Parachutes open"); }
            if (p.chute > 0 && p.chute < 1) p.chute = std::min(1.0, p.chute + kDt * lerp(0.06, 0.25, smoothstep(0.2, 0.7, p.chute)));
        }
        // The heat of rubbing against the air, for the empty walls
        if (int(std::round(time_ / kDt)) % 10 == 0 && s.rho > 1e-7) for (int k = p.first; k <= p.last; ++k) skin_[size_t(k)] = warm(r_.parts[size_t(k)], R_.parts[size_t(k)], skin_[size_t(k)], s, length(b->vel - planet::airVelocity(b->pos)), std::max(2.0, R_.height - R_.parts[size_t(k)].y0), prop_[size_t(k)] > 0, kDt * 10);

        const Vec3 acc = b->rot.rotate(sum_.push / b->mass);
        b->felt = sum_.push / (b->mass * kG); b->gLoad = length(b->felt);
        b->vel += (acc + planet::gravity(b->pos)) * kDt;
        b->pos += b->vel * kDt;
        b->spin += Vec3{sum_.turn.x / b->inertiaSide, sum_.turn.y / b->inertiaRoll - b->spin.y * 0.2, sum_.turn.z / b->inertiaSide} * kDt;
        const double w = length(b->spin);
        if (w > 1e-9) b->rot = normalize(b->rot * axisAngle(b->spin / w, w * kDt));
        if (int(std::round(time_ / kDt)) % 5 == 0 && (b->dynamicPressure > 60 || b->gLoad > 0.3)) { const size_t held = pieces_[i].sides.size(); beside(i, s); if (pieces_[i].sides.size() == held) check(i, s); if (bodies_[i].status == BodyStatus::Destroyed) continue; }
        if (h < 400) ground(i);
        b = &bodies_[i];
        if (!b->active() || !pieces_[i].ours) continue;

        // How is it going?
        double push = 0;
        for (const Motor& m : pieces_[i].motors) push += m.throttle;
        const bool spent = lit_ && push <= 0 && (phase_ == Phase::Climb || phase_ == Phase::Upper);
        if (spent) {
            const bool more = [&] { for (size_t k = size_t(stage_) + 1; k < R_.stages.size(); ++k) if (R_.stages[k].use > 0) return true; return false; }();
            if (more) { drop(i); continue; }
            phase_ = Phase::Falling;
            const double sp = length(reject(b->vel, normalize(b->pos)));
            end(false, "It did not reach orbit", "The last stage ran dry " + whole(h / 1000) + " km up at " + tenth(sp / 1000) + " km/s. An orbit there needs " + tenth(std::sqrt(planet::kMu / (planet::kRadius + r_.plan.orbit * 1000)) / 1000) + " km/s. Less weight, more fuel or better engines would close the gap.");
            sayAt(EventType::Note, i, 0, "Out of fuel");
        }
        const bool tumbling = tilt_ > 50 * kDeg && b->dynamicPressure > 1500 && (phase_ == Phase::Climb || phase_ == Phase::Upper || phase_ == Phase::Coast);
        if (tumbling && !apart_) {
            apart_ = true;
            end(false, "It lost control " + whole(T) + " s after liftoff", "The wind turned it further than the engines could push back. Fins at the bottom, engines that tilt further, or steering thrusters near the top help.", R_.stages[0].engine);
            sayAt(EventType::Note, i, 0, "Out of control");
            if (r_.parts[0].kind == Kind::Capsule) { leave(i, "Out of control"); continue; }
        }
        if (phase_ == Phase::Falling && r_.parts[0].kind == Kind::Capsule && pieces_[i].first == 0 && h < 130000 && dot(b->vel, b->pos) < 0) leave(i, "Coming home");
    }
}

void TestFlight::advance(double seconds) { for (int n = int(std::round(seconds / kDt)); n > 0; --n) step(); }

}  // namespace salvus::rocket
