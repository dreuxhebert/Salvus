// From the list of parts to weights, strengths, the climb and what is wrong with it.
//
// Weights follow what NASA measured on real tanks, not a factor tuned until one rocket fits. The sources stand
// next to the numbers; the comparison with real stages is in rocket_real.cpp and docs/physics.md.
#include <cstdio>
#include <limits>
#include "salvus/planet.hpp"
#include "salvus/rocket.hpp"
#include "salvus/vehicle.hpp"

namespace salvus::rocket {
namespace {
constexpr double kG = planet::kG0, kEarth = planet::kRadius, kMu = planet::kMu, kSpin = 465;
constexpr double kDome = 0.7071;       // height of a tank end over its radius
constexpr double kLands = 1.24;        // thick weld edges and blends over the plain skin and ribs (NTRS 20100026010)
constexpr double kSmall = 1.03;        // the same panels without the thick weld edges
constexpr double kDomeDeep = 1.50, kDomeLight = 2.15;      // tank ends over the pressure-only skin: under heavy liquid, and all others (NTRS 20130002605)
constexpr double kPlate = 0.00025;     // m that real plate is thicker than the drawing (same report)
constexpr double kColdTest = 1.05;     // tanks are tested warm, so only 5% of the extra strength from the cold may be counted on (same report)
// Centaur D-1T, the one stage whose weights are published item by item (NTRS 19740023233, table 2-2)
constexpr double kBottled = 0.83;      // kg of helium bottles per bar and m3 of kerosene tank. The Saturn V's first stage: four of 0.88 m3 at 214 bar in aluminium, for 800 m3 at 1.9 bar
constexpr double kPressurize = 80;     // kg of valves and gas lines for 93 bar m3, where the tank's own liquid makes the gas. Grows like a surface: our own rule
constexpr double kFeed = 185, kFeedFlow = 30.6;            // kg of pumps' inlets, valves, fill, drain and vent at that many kg/s
constexpr double kFeedGrows = 0.74;    // and how they grow with the flow. Fitted
constexpr double kBrain = 7.2, kNoBrain = 4.7;             // electronics and batteries of a stage with the guidance, and of one without: times (kg from here up)^0.361
constexpr double kHold = 3;            // s the engines run up while the rocket is held down

double sq(double x) { return x * x; }
double gauge(const std::string& kind) {        // thinnest sheet worth making, mm
    return kind == "Steel" ? 0.35 : kind == "Aluminium" ? 1 : kind == "Titanium" || kind == "Nickel" ? 0.8 : 0.5;
}
}  // namespace

// ---- Engines -----------------------------------------------------------------------------------

Engine engineOf(const Part& p, double tankBar) {
    if (p.engine != "custom") {
        for (const Engine& e : engines()) if (e.id == p.engine) return e;
        return engines()[0];
    }
    if (p.own.inside.on) return lookInside(p.own, tankBar).engine;
    // Burnt gas of each pair: K, g per mole, gamma. Fitted so that the real engines in the list come out right.
    const OwnEngine& c = p.own;
    const double T = c.fuel == Fluid::Kerosene ? 3650 : c.fuel == Fluid::Hydrogen ? 3500 : 3580;
    const double M = c.fuel == Fluid::Kerosene ? 23.6 : c.fuel == Fluid::Hydrogen ? 13.2 : 21.9;
    // Off the best mixture the flame is cooler and the engine weaker. A bell curve, our estimate.
    const double best = c.fuel == Fluid::Kerosene ? 2.6 : c.fuel == Fluid::Hydrogen ? 5.8 : 3.6, off = std::exp(-0.5 * sq(std::log(c.mix / best) / 0.9));
    const double g = c.fuel == Fluid::Hydrogen ? 1.19 : 1.165, R = 8314.5 / M, pc = c.pc * 1e5, At = kPi / 4 * sq(c.throat / 1000);
    const double cstar = off * std::sqrt(R * T / g) / std::pow(2 / (g + 1), (g + 1) / (2 * (g - 1))) * (c.simple ? 1.03 : 0.99);
    auto area = [&](double m) { return 1 / m * std::pow((2 / (g + 1)) * (1 + (g - 1) / 2 * m * m), (g + 1) / (2 * (g - 1))); };
    double lo = 1, hi = 12;
    for (int i = 0; i < 40; ++i) { const double m = (lo + hi) / 2; (area(m) < c.ratio ? lo : hi) = m; }
    const double pe = pc * std::pow(1 + (g - 1) / 2 * lo * lo, -g / (g - 1));
    const double cf = std::sqrt(2 * g * g / (g - 1) * std::pow(2 / (g + 1), (g + 1) / (g - 1)) * (1 - std::pow(pe / pc, (g - 1) / g))) * 0.985 + pe / pc * c.ratio;
    Engine e;
    e.id = "custom"; e.name = "Own engine"; e.fuel = c.fuel; e.mix = c.mix; e.ratio = c.ratio; e.made = true;
    const double Ae = At * c.ratio;
    e.vac = cf * pc * At; e.sea = std::max(0.0, e.vac - planet::kSeaLevelPressure * Ae); e.isp = e.vac / (pc * At / cstar) / kG;
    e.mass = 7.81e-4 * e.vac + 3.37e-5 * e.vac * std::sqrt(c.ratio) + 59;
    e.d = std::sqrt(4 * Ae / kPi); e.len = e.d * 1.7 + 0.4; e.least = 0.5; e.tilt = 7;
    e.exitPressure = pe; e.torn = pe < 0.35 * planet::kSeaLevelPressure * 0.95;       // the flow leaves the wall below about a third of the air's pressure (Summerfield)
    e.note = "Worked out from rocket nozzle equations. Its weight is a rough estimate and can be off by half.";
    return e;
}

// ---- Air ---------------------------------------------------------------------------------------

Sky sky(double h, bool warm) {
    // A tropical coast (AFGL profile): km, K, mbar. At 13 km it is about 12% denser than the standard.
    static const double w[][3] = {{0,299.7,1013},{1,293.7,904},{2,287.7,805},{3,283.7,715},{4,277,633},{5,270.3,559},{6,263.6,492},{7,257,432},{8,250.3,378},{9,243.6,329},{10,237,286},{11,230.1,247},{12,223.6,213},{13,217,182},{14,210.3,156},{15,203.7,132},{16,197,111},{17,194.8,93.7},{18,198.8,78.9},{19,202.7,66.6},{20,206.7,56.5},{25,221.4,25.7},{30,232.3,12.2},{35,243.1,6},{40,254,3.05},{45,264.8,1.59},{50,270.2,.854}};
    static const double L[][4] = {{0,288.15,101325,-.0065},{11000,216.65,22632,0},{20000,216.65,5474.9,.001},{32000,228.65,868.02,.0028},{47000,270.65,110.91,0},{51000,270.65,66.94,-.0028},{71000,214.65,3.956,-.002},{84852,186.95,.3734,0}};
    auto of = [](double T, double p) { return Sky{T, p, p / (287.05 * T), std::sqrt(1.4 * 287.05 * T)}; };
    if (warm && h < 50000) {
        const double z = std::max(0.0, h) / 1000;
        int i = 0;
        while (w[i + 1][0] <= z && i < 25) ++i;
        const double f = (z - w[i][0]) / (w[i + 1][0] - w[i][0]);
        return of(w[i][1] + (w[i + 1][1] - w[i][1]) * f, 100 * w[i][2] * std::pow(w[i + 1][2] / w[i][2], f));
    }
    if (h > 140000) return {200, 0, 0, 290};
    h = std::max(0.0, h);
    int i = 7;
    while (h < L[i][0]) --i;
    const double T = L[i][1] + L[i][3] * (h - L[i][0]), k = kG / 287.05;
    return of(T, L[i][3] != 0 ? L[i][2] * std::pow(T / L[i][1], -k / L[i][3]) : L[i][2] * std::exp(-k * (h - L[i][0]) / L[i][1]));
}
// Turbulent flow along a plate, with a reference temperature
double warm(const Part& p, const Built& o, double Tw, const Sky& s, double v, double x, bool wet, double dt) {
    if (wet) return o.prop > 0 ? 293 : Tw;                                    // the liquid behind it soaks it up
    const double cone = p.kind == Kind::Nose || p.kind == Kind::Capsule ? 1.7 : 1, a = std::sqrt(1.4 * 287.05 * s.T), M = v / a;
    const double T0 = s.T * (1 + 0.2 * M * M), Tr = s.T + 0.89 * (T0 - s.T), Ts = s.T * (0.5 + 0.039 * M * M) + 0.5 * Tw, rs = s.rho * s.T / Ts, mu = 1.458e-6 * std::pow(Ts, 1.5) / (Ts + 110.4);
    const double Re = rs * v * x / mu, hc = (Re > 5e5 ? 0.0296 * std::pow(Re, -0.2) : 0.332 / std::sqrt(std::max(Re, 10.0))) * 1.25 * rs * v * 1005 * cone;
    const double heavy = o.w.m->rho * (p.wall.build == Build::Sandwich ? p.wall.t / 1000 : o.w.hoop) * o.w.m->cp, ck = p.cork > 0 ? 0.07 / (p.cork / 1000) : 0;
    double flux;
    if (ck > 0) {
        double lo = 150, hi = std::max(Tr, Tw) + 1;
        for (int z = 0; z < 16; ++z) { const double m = (lo + hi) / 2; (hc * (Tr - m) - 0.85 * 5.67e-8 * m * m * m * m > ck * (m - Tw) ? lo : hi) = m; }
        flux = ck * (lo - Tw);
    } else flux = hc * (Tr - Tw) - 0.85 * 5.67e-8 * (Tw * Tw * Tw * Tw - 250.0 * 250 * 250 * 250);
    return clamp(Tw + flux * dt / heavy, 200, std::max(Tr, 293.0));
}

// Nozzles sit in rings, the way real rockets carry them. For each count the split over the rings that needs the
// least room, in nozzle widths: a ring of k is at least 1 / (2 sin(pi / k)) wide, and one nozzle outside the next.
namespace {
struct Rings { double r = 0; int outer = 1; };       // radius through the middle of the outer ring
const Rings& ringsOf(int n) {
    static const std::vector<Rings> all = [] {
        std::vector<Rings> v(301);
        for (int n = 2; n <= 300; ++n) {
            v[size_t(n)].r = 1e9;
            for (int k = n; k > 1; --k) {
                const double r = std::max(0.5 / std::sin(kPi / k), n > k ? v[size_t(n - k)].r + 1 : 0);
                if (r < v[size_t(n)].r - 1e-9) v[size_t(n)] = {r, k};
            }
        }
        return v;
    }();
    return all[size_t(clamp(n, 1, 300))];
}
double packing(int n) { return 2 * ringsOf(n).r + 1; }      // width of the circle around them all
}  // namespace

int under(int n, double d, double bay) {
    int m = n;
    while (m > 1 && packing(m) * d / 1.12 > bay * 1.0001) --m;               // the outer bells may stick out a little
    return n - m == 1 ? m - 1 : m;                                           // never one alone on one side: it would push the rocket over
}

Vec3 seat(int n, double d, double bay, int k) {
    if (const int m = under(n, d, bay); m < n) {                             // rings around the hull for those that did not fit
        if (k < m) return seat(m, d, bay, k);
        k -= m;
        int left = n - m;
        double r = std::max(bay / 2 * 1.12, m ? packing(m) * d / 2 : 0) + d * 0.56;
        for (;; r += d * 1.06) {
            const int room = std::max(2, int(kPi / std::asin(std::min(1.0, d * 0.53 / r))));
            int here = std::min(left, room);
            if (left - here == 1 && here > 2) --here;
            if (k < here) { const double a = 2 * kPi * k / here; return {r * std::cos(a), 0, r * std::sin(a)}; }
            k -= here; left -= here;
        }
    }
    if (n <= 1) return {};
    const double room = std::max(0.0, bay / 2 * 1.12 - d / 2);
    auto ring = [&](int count, double r, int at, double off) { const double a = 2 * kPi * at / count + off; return Vec3{r * std::cos(a), 0, r * std::sin(a)}; };
    if (n < 5) return ring(n, std::min(room, d * 0.56 / std::sin(kPi / n)), k, kPi / 4);
    if (n == 5 && room >= d) return k == 0 ? Vec3{} : ring(4, room, k - 1, kPi / 4);       // one in the middle, like the Saturn V
    const double wider = std::max(1.0, room / (ringsOf(n).r * d));
    int left = n, turn = 0;
    k = n - 1 - k;                                           // number 0 sits in the middle
    while (left > 1) {
        const Rings& q = ringsOf(left);
        if (k < q.outer) return ring(q.outer, q.r * d * wider, k, turn % 2 ? kPi / q.outer : kPi / 4);
        k -= q.outer; left -= q.outer; ++turn;
    }
    return {};
}

double windAt(double most, double h) { return most * (0.25 + 0.75 * std::exp(-sq((h - 11000) / 6500))); }

// ---- Walls -------------------------------------------------------------------------------------

Sheet sheetOf(const Rocket& r, const Wall& w, double R, double T) {
    Sheet s;
    const Material& m = materialOf(r, w.mat);
    s.m = &m;
    const double t = w.t / 1000, cold = clamp((293 - T) / 216, 0, 1), E = m.E * 1e9;
    s.y = (m.yc > 0 ? lerp(m.y, m.yc, cold) : m.y) * 1e6;
    s.u = (m.uc > 0 ? lerp(m.u, m.uc, cold) : m.u) * 1e6;
    s.yd = std::min((m.minY > 0 ? m.minY : m.y) * kColdTest * 1e6, s.y);
    s.ud = std::min((m.minU > 0 ? m.minU : m.u) * kColdTest * 1e6, s.u);
    s.hoop = s.press = t;
    s.R = R;
    double weighs = t, bends = 1;      // bends: how much more a wall takes on one side only, from bending, than all around
    s.how = "folds like a soda can";
    if (w.build == Build::Ribbed) {                                                    // NASA CR-124075
        const double b = w.ribW / 1000, d = w.rib / 1000, h = w.cell / 1000, a = b * d / (t * h), de = d / t;
        const double beta = std::sqrt(3 * a * sq(1 + de) + (1 + a) * (1 + a * de * de));
        weighs = t * (1 + 3 * a); s.hoop = s.press = t * (1 + a);
        const double all = 0.397 * E * t * t * beta / R, skin = 10.2 * E * t * (1 + a) * sq(t / h), rib = 0.616 * E * t * (1 + a) * sq(b / d);
        s.folds = std::min({all, skin, rib});
        if (s.folds == skin && skin != all) s.how = "ripples between the ribs";
        else if (s.folds == rib && rib != all) s.how = "gives way when the ribs fold over";
    } else if (w.build == Build::Sandwich) {
        const double c = w.core / 1000;
        weighs = s.hoop = s.press = 2 * t;
        s.folds = 2 * 0.65 * E * t * (c + t) / (R * std::sqrt(1 - m.nu * m.nu));
    } else {                                                                           // NASA SP-8007
        const double dents = 1 - std::exp(-std::sqrt(R / t) / 16);
        s.folds = 0.605 * (1 - 0.901 * dents) * E * t * t / R;
        bends = (1 - 0.731 * dents) / (1 - 0.901 * dents);
        s.stiff = E * t * t / R;
    }
    const double crush = (m.squash > 0 ? m.squash * 1e6 : s.yd) * s.press;
    s.foldsBent = std::min(crush, s.folds * bends);
    if (crush < s.folds) { s.folds = crush; s.how = "is squashed flat"; }
    if (w.weld != Weld::Lands && m.welds) { const double* f = w.weld == Weld::Stir ? m.stir : m.arc; s.weld = f[0] + (f[1] - f[0]) * cold; }
    s.area = m.rho * (weighs + kPlate) * (w.weld == Weld::Lands || !m.welds ? kLands : kSmall) + (w.build == Build::Sandwich ? 50 * w.core / 1000 + 0.6 : 0);
    return s;
}

namespace {
double domeArea(double R) { const double e = std::sqrt(1 - kDome * kDome); return kPi * R * R * (1 + (1 - e * e) / e * std::atanh(e)); }
double factorOf(const Rocket& r, const Material& m) { return std::max(r.plan.sf, m.factor); }     // against tearing
double bendFactor(double tear) { return std::max(1.1, tear - 0.3); }                               // against bending for good
// A smooth tank is bolted into skirts of ribbed aluminium, as on the Centaur. Without pressure to help, a smooth skirt would be several times as heavy.
Wall skirtOf(Wall w) {
    if (w.skirt > 0) w.t = w.skirt;
    if (w.build == Build::Plain) { w.mat = "7075"; w.build = Build::Ribbed; w.rib = 10 * w.t; w.ribW = w.t; w.cell = 30 * w.t; }
    return w;
}

// One tank end: skin for the pressure, times what real ones weigh.
double domeKg(const Rocket& r, const Part& p, double R, const Sheet& w, Weld weld, bool lower, bool first, const Part* under) {
    const double sf = factorOf(r, *w.m), g = first ? 1.4 : r.plan.gMax;        // a full first stage never feels more than about 1.4 g, upper tanks feel the peak
    const double pd = p.p * 1e5 + (lower ? info(p.fluid).rho * kG * g * p.L * p.fill / 100 : 0);
    const double allow = std::min(w.ud / sf, w.yd / bendFactor(sf)) * (weld == Weld::Lands ? 1 : w.weld), A = domeArea(R), rho = w.m->rho;
    // A shared end feels only the difference between the two tanks. Its two skins are at least as thick as those of the Saturn's third stage, 0.8 and 1.4 mm.
    if (under) return A * (rho * (std::max(kDomeLight * std::max(0.0, pd - under->p * 1e5) * R * kDome / allow, 0.0022 * 2840 / rho) + kPlate) + 4.5);
    return A * rho * (std::max((lower && info(p.fluid).rho > 300 ? kDomeDeep : kDomeLight) * pd * R * kDome / allow, 1.3 * gauge(w.m->kind) / 1000) + kPlate);
}
// Radius at one end, for parts with a drawn shape and those without
double endOf(const Part& p, bool upper) { return p.shape.size() < 2 ? p.d / 2 : (upper ? p.shape.back().r : p.shape.front().r) * p.d / 2; }
struct Joint { bool up, down; const Part* under; bool first; };
double capsKg(const Rocket& r, const Part& p, const Sheet& w, Weld weld, const Joint& j) {
    return (j.up ? 0 : domeKg(r, p, endOf(p, true), w, weld, false, j.first, nullptr)) + domeKg(r, p, endOf(p, false), w, weld, true, j.first, j.under);
}
Joint jointOf(const Rocket& r, size_t i, int stage) {
    const Part& p = r.parts[i];
    const Part *below = i + 1 < r.parts.size() ? &r.parts[i + 1] : nullptr, *above = i ? &r.parts[i - 1] : nullptr;
    const bool up = above && above->kind == Kind::Tank && above->share && endOf(*above, false) == endOf(p, true);
    const bool down = p.share && below && below->kind == Kind::Tank && endOf(*below, true) == endOf(p, false);
    return {up, down, down ? below : nullptr, stage == 1};
}

}  // namespace

// The least pressure among the tanks of the same stage above these engines
double tankBar(const std::vector<Part>& P, int engine) {
    double bar = 1e9;
    for (int k = engine - 1; k >= 0 && P[size_t(k)].kind != Kind::Separator; --k) if (P[size_t(k)].kind == Kind::Tank) bar = std::min(bar, P[size_t(k)].p);
    return bar < 1e8 ? bar : 3;
}

namespace {
// ---- Weights and shape -------------------------------------------------------------------------

void weigh(const Rocket& r, Report& R, bool brain = true) {       // brain: its top stage carries the guidance
    const auto& P = r.parts;
    const int n = int(P.size());
    R.parts.assign(P.size(), {});
    int stages = 1;
    for (int i = n - 1; i >= 0; --i) { R.parts[i].stage = stages; if (P[i].kind == Kind::Separator && i > 0) ++stages; }
    double total = 0;
    for (const Part& p : P) total += p.L;
    R.height = total;
    double y = total;
    for (int i = 0; i < n; ++i) {
        const Part& p = P[i];
        Built& o = R.parts[i];
        const double rad = p.d / 2;
        o.R = o.wide = rad; o.y1 = y; o.y0 = y -= p.L;
        const bool joins = p.kind == Kind::Separator || p.kind == Kind::Ring || p.kind == Kind::Bay;
        o.top = p.kind == Kind::Capsule ? rad * 0.42 : p.kind == Kind::Nose ? 0.02 : joins && i ? std::min(endOf(P[i - 1], false), rad * 3) : rad;
        o.low = rad;
        const auto side = sideOf(p);
        double skin = 0, room = 0;             // m2 of wall and m3 inside a drawn shape
        if (!side.empty()) {
            o.R = o.wide = 0; o.low = side.front().second; o.top = side.back().second;
            for (size_t k = 0; k < side.size(); ++k) {
                const double r1 = side[k].second;
                o.R = o.wide = std::max(o.wide, r1);
                if (k) { const double r0 = side[k - 1].second, dy = side[k].first - side[k - 1].first; skin += kPi * (r0 + r1) * std::hypot(dy, r1 - r0); room += kPi / 3 * dy * (r0 * r0 + r0 * r1 + r1 * r1); }
            }
        }
        o.waist = side.empty() ? rad : std::min(o.low, i ? o.top : o.low);        // the usual tapering parts are only checked at their wide end, as before
        for (size_t k = 1; k < side.size(); ++k) {
            const double r0 = side[k - 1].second, r1 = side[k].second, dy = side[k].first - side[k - 1].first;
            if (i) o.waist = std::min(o.waist, r1);
            if (std::min(r0, r1) > 0.3 * o.R) o.steep = std::min(o.steep, dy / std::hypot(dy, r1 - r0));       // a pointed end carries nothing, so only the thick part counts
        }
        o.waist = std::max(o.waist, 0.005);
        auto put = [&](std::string what, double kg, bool cargo = false) { if (kg > 0) o.items.push_back({std::move(what), kg, cargo}); };
        if (p.kind == Kind::Tank) {
            const FluidInfo& F = info(p.fluid);
            const double h = rad * kDome, bulge = 2.0 / 3 * kPi * rad * rad * h;
            const Joint j = jointOf(r, size_t(i), o.stage);
            o.w = sheetOf(r, p.wall, o.R, F.T);
            double V = kPi * rad * rad * std::max(0.0, p.L - 2 * h) + 2 * bulge;
            if (j.down) V += 2 * (kPi * rad * rad * h - bulge);
            if (!side.empty()) {               // the round ends hide inside a drawn shape too
                auto lost = [](double e) { return e * e * e * kPi * kDome / 3; };        // cylinder around the end, minus what the end holds
                V = room - lost(o.top) - lost(o.low);
                if (j.down) V += 2 * lost(o.low);
            }
            o.cap = std::max(0.0, V) * 0.97 * F.rho; o.prop = o.cap * p.fill / 100;       // 3% stays free for the gas on top
            o.shared = j.down; o.sharedUp = j.up; o.tooShort = p.L < (o.low + o.top) * kDome - 1e-9; o.T = F.T; o.area = side.empty() ? 2 * kPi * rad * p.L : skin;
            // The round ends hide inside the wall. That strip carries the rocket but feels no pressure, so it can be thinner.
            o.ends = side.empty() ? std::min(p.L, h * ((j.up ? 0 : 1) + (j.down ? 0 : 1))) : std::min(p.L, kDome * ((j.up ? 0 : o.top * o.top) + (j.down ? 0 : o.low * o.low)) / o.R);
            o.skirt = sheetOf(r, skirtOf(p.wall), o.R, 293);
            put("Pressure wall", (side.empty() ? 2 * kPi * rad * (p.L - o.ends) : std::max(0.0, skin - 2 * kPi * o.R * o.ends)) * o.w.area);
            put("Skirts around the ends", 2 * kPi * o.R * o.ends * o.skirt.area);
            if (!j.up) put("Upper end", domeKg(r, p, o.top, o.w, p.wall.weld, false, j.first, nullptr));
            put(j.down ? "Shared end" : "Lower end", domeKg(r, p, o.low, o.w, p.wall.weld, true, j.first, j.under));
            if (F.rho > 300) {       // our own rule: a ring every 0.35 radius keeps the liquid from swinging
                const double wide = 0.1 * rad, rings = std::max(1.0, std::round(p.L / (0.35 * rad)));
                put("Slosh rings", rings * 2 * kPi * (rad - wide / 2) * wide * 1.5 * o.w.m->rho * std::max(0.0016, 1.6 * gauge(o.w.m->kind) / 1000));
            }
            const double gas = p.p * o.cap / 0.97 / F.rho;
            put("Pressure system", p.fluid == Fluid::Kerosene ? kBottled * gas : kPressurize * std::pow(gas / 93, 2.0 / 3));
            if (p.foam) put("Insulation", (p.fluid == Fluid::Hydrogen ? 2.88 : 1.123) * o.area);      // Univ. of Maryland
        } else {
            o.area = kPi * (rad + o.top) * std::hypot(p.L, rad - o.top) * (p.kind == Kind::Nose ? 1.25 : 1);
            if (!side.empty()) o.area = skin;
            o.w = sheetOf(r, p.wall, o.R, 293);
            put("Shell", o.area * o.w.area + (p.kind == Kind::Capsule ? kPi * rad * rad * o.w.area : 0));
            put("Cork heat layer", o.area * 480 * p.cork / 1000);
        }
        if (p.kind == Kind::Capsule) {
            for (const Shield& s : shields()) if (p.shield == s.id) put("Heat shield", kPi * rad * rad * 1.1 * (s.rho * p.shieldT / 1000 + 8) + o.area * 6);
            put("Parachutes", p.chutes * (12 + 0.062 * kPi / 4 * p.chuteD * p.chuteD));
            put("Crew and suits", p.crew * 110); put("Seats, air, computers", p.equip); put("Cargo", p.cargo, true); put("Escape fuel", p.escapeFuel);
        }
        if (p.kind == Kind::Nose) put("Cargo", p.cargo, true);
        if (p.kind == Kind::Bay) put("Equipment", p.equip);
        if (p.kind == Kind::Separator) put("Release rings and springs", 28 * p.d * 2);
        if (p.kind == Kind::Engines) {
            const Engine e = engineOf(p, tankBar(P, i));
            const double F = e.vac * p.n;
            o.hasEngine = true; o.e = e;
            put("Engines", e.mass * p.n);
            // Through the Centaur (17 kg for 133 kN) and the first stage of the Saturn V (22 t with its shell, for 38.9 MN).
            // In between, at 3 to 5 MN, it agrees with the Univ. of Maryland's 0.255 g for each newton.
            put("Thrust frame", 17 * std::pow(F / 133400, 1.19));
            // Two real ones again: 34 kg for each engine of the Centaur, and about 350 for an F-1, whose two pistons weigh 136 each
            put("Steering pistons", (p.n == 5 ? 4 : p.n) * 34.5 * std::pow(e.vac / 66700, 0.49));
            const double flow = F / (e.isp * kG);
            put("Pumps' inlets, valves, fill and vent", kFeed * std::pow(flow / kFeedFlow, kFeedGrows));
            if (o.stage == 1 || p.n > 1) put("Base heat shield", kPi * rad * rad * 10);                     // our own rule
            // A pipe from each upper tank runs past the tanks below it. Speeds are those of the Saturn V and the Shuttle
            double past = 0;
            for (int k = i - 1; k >= 0 && P[k].kind != Kind::Engines && P[k].kind != Kind::Separator; --k) if (P[k].kind == Kind::Tank || P[k].kind == Kind::Ring) {
                const bool uses = P[k].kind == Kind::Tank && (P[k].fluid == Fluid::Oxygen || P[k].fluid == e.fuel);
                if (uses && past > 0) {
                    const double mine = flow * (P[k].fluid == Fluid::Oxygen ? e.mix : 1) / (1 + e.mix), fast = P[k].fluid == Fluid::Hydrogen ? 18 : 10;
                    const double lines = std::min(p.n, 5.0), wide = std::sqrt(4 * mine / lines / (info(P[k].fluid).rho * fast * kPi));
                    put("Long pipe", lines * past * 2 * 7900 * kPi * wide * std::max(0.0012, 0.005 * wide));      // steel, and as much again for joints, bellows and holders: our own rule
                }
                past += P[k].L;
            }
            const int inside = under(int(p.n), e.d, p.d);
            o.outside = int(p.n) - inside;
            // Each carries its own push into the hull from the side. Nobody publishes the weight of such an arm: twice the Univ. of Maryland's thrust frame, our guess
            put("Brackets for outside engines", o.outside * 2 * 2.55e-4 * e.vac);
            const double bells = inside ? packing(inside) * e.d / 2 : 0;
            o.wide = std::sqrt(sq(bells > rad * 1.13 ? bells : rad) + o.outside * sq(e.d / 2));
            o.fitNeed = packing(int(p.n)) * e.d / 1.12; o.fitHave = p.d;                                      // the outer bells may stick out a little
        }
        if (p.fins.n > 0) {
            o.finArea = (p.fins.root + p.fins.tip) / 2 * p.fins.span;
            put("Fins", p.fins.n * o.finArea * materialOf(r, p.fins.mat).rho * p.fins.t / 1000 * 0.16);       // ribs and skin, 84% hollow
        }
        if (p.jets.n > 0) {
            put("Thrusters", p.jets.n * thrusterOf(p).mass);
            put("Thruster brackets and pipes", p.jets.n * (1.5 + 0.0015 * thrusterOf(p).push));               // our own rule
            put("Thruster tanks", 4 + 0.12 * p.jets.fuel);                                                    // small bottles under pressure, our own rule
            put("Thruster fuel", p.jets.fuel);
            o.jetFuel = p.jets.fuel;
        }
    }
    // Leaking hydrogen is blown out with dry gas before launch. Shuttle figure, 0.053 lb per cubic foot of body.
    for (int i = 0; i < n; ++i) if (P[i].kind == Kind::Tank && P[i].fluid == Fluid::Hydrogen) R.parts[i].items.push_back({"Purge system", 0.85 * kPi * sq(R.parts[i].R) * P[i].L});
    // Small solid rockets push a spent stage away. Saturn V motors: 1,250 Ns per kg of motor, 15 m/s.
    for (int k = 1; k < stages; ++k) {
        double w = 0;
        int sep = -1;
        for (int i = 0; i < n; ++i) if (R.parts[i].stage == k) { for (const Item& it : R.parts[i].items) w += it.kg; if (sep < 0 && P[i].kind == Kind::Separator) sep = i; }
        if (sep >= 0) R.parts[sep].items.push_back({"Pull-away rockets", w * 15 / 1250});
    }
    // Cables run the length of the rocket: 1.058 sqrt(kg) length^0.25 (Univ. of Maryland). Each stage carries those for itself and what is above.
    std::vector<double> from(size_t(stages) + 2, 0);         // kg from this stage up
    for (int k = stages; k >= 1; --k) { from[size_t(k)] = from[size_t(k) + 1]; for (const Built& o : R.parts) if (o.stage == k) { from[size_t(k)] += o.prop; for (const Item& it : o.items) from[size_t(k)] += it.kg; } }
    for (int i = 0; i < n; ++i) R.parts[i].items.push_back({"Cables", 1.058 * std::sqrt(from[size_t(R.parts[i].stage)]) * std::pow(total, 0.25) * P[i].L / total});
    // Electronics and batteries. The top stage thinks for all, the others only do as they are told.
    for (int k = 1; k <= stages && n; ++k) {
        int host = -1;
        for (int i = 0; i < n; ++i) if (R.parts[i].stage == k && (host < 0 || (k == stages ? P[i].kind == Kind::Bay && P[host].kind != Kind::Bay : P[i].kind == Kind::Engines))) host = i;
        if (host >= 0) R.parts[host].items.push_back({"Electronics", (k == stages && brain ? kBrain : kNoBrain) * std::pow(from[size_t(k)], 0.361)});
    }
    // Pieces of real rockets that nobody changed weigh what was published
    for (int i = 0; i < n; ++i) if (!P[i].real.empty()) {
        const RealPart* q = R.parts[i].real = realPart(P[i].real);
        if (!q || R.parts[i].published || i + int(q->parts.size()) > n) continue;
        bool same = true, brain = false;
        for (size_t k = 0; k < q->parts.size() && same; ++k) {
            Part is = P[size_t(i) + k];
            const Part& was = q->parts[k];
            is.id = was.id; is.name = was.name; is.label = was.label; is.cargo = was.cargo; is.fill = was.fill;
            same = is == was; brain |= was.kind == Kind::Bay || was.kind == Kind::Engines;
        }
        if (!same) continue;
        // Cargo comes on top, and so do computers that only ride along in a nose or a ring because there is no better place
        auto counts = [&](const Item& it) { return !it.cargo && (brain || it.name != "Electronics"); };
        double kg = 0;
        for (size_t k = 0; k < q->parts.size(); ++k) for (const Item& it : R.parts[size_t(i) + k].items) if (counts(it)) kg += it.kg;
        for (size_t k = 0; k < q->parts.size(); ++k) {
            R.parts[size_t(i) + k].published = true;
            for (Item& it : R.parts[size_t(i) + k].items) if (counts(it)) it.kg *= q->kg / kg;
        }
    }
    R.mass = R.dry = R.cargo = 0;
    for (Built& o : R.parts) {
        for (const Item& i : o.items) { o.dry += i.kg; if (i.cargo) o.cargo += i.kg; }
        R.mass += o.dry + o.prop; R.dry += o.dry; R.cargo += o.cargo;
    }
    // Stages
    for (int s = 1; s <= stages && n; ++s) {
        Stage st;
        st.no = s;
        double lowest = 1;
        for (int i = 0; i < n; ++i) {
            const Built& o = R.parts[i];
            if (o.stage != s) continue;
            st.dry += o.dry; st.prop += o.prop; st.d = std::max(st.d, o.wide * 2);
            if (o.hasEngine) {
                st.F += o.e.vac * P[i].n; st.Fs += o.e.sea * P[i].n; st.flow += o.e.vac * P[i].n / (o.e.isp * kG); lowest = std::min(lowest, o.e.least);
                st.count += P[i].n; st.engine = i;
            }
            if (P[i].jets.n > 0 && P[i].jets.down) {
                const Thruster& t = thrusterOf(P[i]);
                st.jetF += t.push * P[i].jets.n; st.jetFlow += t.push * P[i].jets.n / (t.isp * kG); st.jetUse += P[i].jets.fuel;
            }
        }
        st.least = lowest;
        auto tank = [&](Fluid f) { double a = 0; for (int i = 0; i < n; ++i) if (R.parts[i].stage == s && P[i].kind == Kind::Tank && P[i].fluid == f) a += R.parts[i].prop; return a; };
        st.ox = tank(Fluid::Oxygen);
        if (st.engine >= 0) {
            const Engine& e = R.parts[st.engine].e;
            st.fuel = tank(e.fuel); st.mix = e.mix;
            const double f = std::min(st.ox / e.mix, st.fuel);
            st.use = f * (1 + e.mix) * 0.995; st.left = st.prop - st.use;                 // half a percent stays in the pipes
            st.extraOx = st.ox - f * e.mix; st.extraFuel = st.fuel - f; st.wrong = st.prop - st.ox - st.fuel;
            st.isp = st.F / st.flow / kG;
        } else st.left = st.prop;
        R.stages.push_back(st);
    }
    double up = 0;
    for (int i = int(R.stages.size()) - 1; i >= 0; --i) {
        Stage& s = R.stages[i];
        s.m0 = up + s.dry + s.prop; s.m1 = s.m0 - s.use; s.dv = s.use > 0 ? s.isp * kG * std::log(s.m0 / s.m1) : 0;
        s.twr = (i ? s.F + s.jetF : s.Fs + s.jetF * 0.5) / (s.m0 * kG); s.burn = s.flow > 0 ? s.use / s.flow : 0; up = s.m0;
        R.dv += s.dv;
    }
}

// ---- What hangs beside the main stack ------------------------------------------------------------

double radiusAt(const Part& p, const Built& o, double along) {
    const auto side = sideOf(p);
    if (side.empty()) return lerp(o.R, o.top, clamp(along, 0, 1));
    for (size_t k = 1; k < side.size(); ++k) if (along * p.L <= side[k].first + 1e-9) return lerp(side[k - 1].second, side[k].second, (along * p.L - side[k - 1].first) / (side[k].first - side[k - 1].first));
    return side.back().second;
}

// Where a stack balances, m above its lower end
double balanceOf(const Report& R) {
    double sum = 0;
    for (const Built& o : R.parts) {
        const double full = o.cap > 0 ? o.prop / o.cap : 1;                                       // the liquid lies at the bottom
        sum += o.dry * (o.y0 + o.y1) / 2 + o.prop * (o.y0 + (o.y1 - o.y0) * full / 2);
    }
    return R.mass > 0 ? sum / R.mass : 0;
}

Rocket aloneOf(const Rocket& r, const Branch& b) { Rocket a; a.plan = r.plan; a.own = r.own; a.parts = b.parts; return a; }

void hang(const Rocket& r, Report& R) {
    Vec3 sum = Vec3{0, balanceOf(R), 0} * R.mass;
    double total = R.mass;
    std::vector<Hung> all(r.branches.size());
    struct Frame { Vec3 foot, up, out; };                                                         // out: angle 0 of its own hull
    std::vector<std::vector<Frame>> frames(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        const Branch& b = r.branches[i];
        Hung& h = all[i];
        weigh(aloneOf(r, b), h.built, false);
        double wide = 0;
        for (const Built& o : h.built.parts) wide = std::max(wide, o.R);
        // Who holds it: a part of the main stack, or one of an earlier branch
        const Built* on = nullptr;
        const Part* holder = nullptr;
        std::vector<Frame> from{{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}}};
        for (size_t k = 0; k < r.parts.size(); ++k) if (r.parts[k].id == b.on) { on = &R.parts[k]; holder = &r.parts[k]; h.host = int(k); h.stage = on->stage - 1; }
        for (size_t q = 0; q < i && !on; ++q) for (size_t k = 0; k < r.branches[q].parts.size(); ++k)
            if (r.branches[q].parts[k].id == b.on) { on = &all[q].built.parts[k]; holder = &r.branches[q].parts[k]; h.host = all[q].host; h.stage = all[q].stage; from = frames[q]; break; }
        if (!on) continue;                                                                        // tidy() makes sure there is one
        const double y = lerp(on->y0, on->y1, b.at), away = radiusAt(*holder, *on, b.at) + b.gap + wide, lean = b.lean * kDeg, roll = b.roll * kDeg;
        for (const Frame& f : from) for (double angle : b.angles) {
            const Vec3 side = cross(f.up, f.out), e = f.out * std::cos(angle * kDeg) + side * std::sin(angle * kDeg);
            Frame n;
            n.foot = f.foot + f.up * y + e * away;
            n.up = f.up * std::cos(lean) + e * std::sin(lean);
            const Vec3 out = e * std::cos(lean) - f.up * std::sin(lean);
            n.out = out * std::cos(roll) + cross(n.up, out) * std::sin(roll);
            frames[i].push_back(n);
            h.seats.push_back({n.foot, n.up, -e});
        }
        // Struts at both ends, slanted by 45 degrees, with feet and bolts that weigh as much again: our own rule
        const double L = std::max(0.1, b.gap) * 1.414;
        h.struts = b.parts.empty() ? 0 : 2 * b.join.n * b.join.area * 1e-4 * L * materialOf(r, b.join.mat).rho * 2;
        const double here = balanceOf(h.built);
        for (const Hung::Seat& s : h.seats) { sum += (s.foot + s.up * here) * h.kg(); total += h.kg(); R.dry += h.built.dry + h.struts; R.cargo += h.built.cargo; }
        // What it can burn
        if (!h.built.stages.empty()) {
            const Stage &s = h.built.stages[0], &core = R.stages[size_t(h.stage)];
            h.use = s.use;
            if (s.F > 0 && s.prop <= 0) h.borrows = core.engine >= 0 && R.parts[size_t(core.engine)].e.fuel == h.built.parts[size_t(s.engine)].e.fuel;
            if (s.F <= 0 && b.feed && core.engine >= 0) {                                         // a tank that only feeds the engines next door
                const Engine& e = R.parts[size_t(core.engine)].e;
                double ox = 0, fuel = 0;
                for (size_t k = 0; k < b.parts.size(); ++k) if (b.parts[k].kind == Kind::Tank) (b.parts[k].fluid == Fluid::Oxygen ? ox : fuel) += b.parts[k].fluid == Fluid::Oxygen || b.parts[k].fluid == e.fuel ? h.built.parts[k].prop : 0;
                h.use = std::min(ox / e.mix, fuel) * (1 + e.mix) * 0.995;
            }
        }
    }
    R.mass = total;
    R.balance = total > 0 ? sum / total : Vec3{};
    R.branches = std::move(all);
    if (r.branches.empty()) return;
    // Speed and push again, with everything that burns side by side. Each stretch lasts until the next one runs dry.
    double up = 0;
    R.dv = 0;
    for (int i = int(R.stages.size()) - 1; i >= 0; --i) {
        Stage& s = R.stages[size_t(i)];
        struct Tank { double use, flow, F, off; bool gone; };
        std::vector<Tank> tanks{{s.use, s.flow, s.F, 0, false}};
        double m = up + s.dry + s.prop, push = i ? s.F + s.jetF : s.Fs + s.jetF * 0.5, feed = 0;
        for (size_t k = 0; k < R.branches.size(); ++k) {
            const Hung& h = R.branches[k];
            if (h.stage != i || h.built.stages.empty()) continue;
            const Stage& q = h.built.stages[0];
            const double n = double(h.seats.size());
            double along = 0;
            for (const Hung::Seat& a : h.seats) along += a.up.y;
            m += n * h.kg();
            push += along * (i ? q.F : q.Fs);
            if (h.borrows) { tanks[0].flow += n * q.flow; tanks[0].F += along * q.F; }
            else if (r.branches[k].feed) { feed += n * h.use; tanks[0].flow += n * q.flow; tanks[0].F += along * q.F; }
            else if (h.use > 0) tanks.push_back({n * h.use, n * q.flow, along * q.F, r.branches[k].drop == Branch::Empty ? n * (h.kg() - h.use) : 0, false});
        }
        tanks[0].use += feed;
        s.m0 = m; s.twr = push / (m * kG); s.dv = s.burn = 0;
        for (size_t turn = 0; turn < tanks.size(); ++turn) {
            double F = 0, flow = 0, t = 1e18;
            for (const Tank& q : tanks) if (q.use > 1e-6 && q.flow > 0) { F += q.F; flow += q.flow; t = std::min(t, q.use / q.flow); }
            if (flow <= 0) break;
            const double burnt = flow * t;
            s.dv += F / flow * std::log(m / (m - burnt)); s.burn += t; m -= burnt;
            for (Tank& q : tanks) if (q.flow > 0 && !q.gone) { q.use -= q.use > 1e-6 ? q.flow * t : 0; if (q.use <= 1e-6) { q.gone = true; m -= q.off; } }
        }
        s.m1 = m; up = s.m0; R.dv += s.dv;
    }
}

// Air pushed aside by every bit of wall that faces forward: 2 sin2 of its slope (Newton), counted from the nose down. Only the
// difference to the usual shapes is used, times 1.5 because Newton says too little for slim cones below Mach 5 (guess).
double facing(const Rocket& r, const Report& R, bool drawn) {
    double sum = 0, before = 0;
    for (size_t i = 0; i < r.parts.size(); ++i) {
        const Part& p = r.parts[i];
        const Built& o = R.parts[i];
        std::vector<std::pair<double, double>> v;
        if (drawn) v = sideOf(p);
        if (v.empty()) {
            const double top = p.shape.empty() ? o.top : p.kind == Kind::Nose ? 0.02 : p.kind == Kind::Capsule ? p.d * 0.21 : p.d / 2;
            if (p.kind == Kind::Nose) for (int k = 24; k >= 0; --k) { const double x = k / 24.0, th = std::acos(1 - 2 * x); v.emplace_back((1 - x) * p.L, p.d / 2 * std::sqrt(std::max(0.0, th - std::sin(2 * th) / 2) / kPi)); }
            else v = {{0, p.d / 2}, {p.L, top}};
        }
        auto add = [&](double dy, double r0, double r1) { if (r1 > r0) { const double s2 = sq(r1 - r0) / (sq(r1 - r0) + dy * dy); sum += 2 * s2 * kPi * (r1 * r1 - r0 * r0); } };
        add(0, before, v.back().second);                                                          // a step out to a wider part stands flat in the wind
        for (size_t k = v.size() - 1; k > 0; --k) add(v[k].first - v[k - 1].first, v[k].second, v[k - 1].second);
        before = v.front().second;
    }
    return sum;
}
void drawnDrag(const Rocket& r, Report& R) {
    bool any = false;
    for (const Part& p : r.parts) any |= !p.shape.empty();
    R.shapeDrag = any ? 1.5 * (facing(r, R, true) - facing(r, R, false)) : 0;
}

// ---- The climb ---------------------------------------------------------------------------------

struct Flyer {
    const Rocket& r;
    const Report& R;
    Climb fly(double kick, bool rec) const {
        const Plan& f = r.plan;
        const auto& S = R.stages;
        double wide = 0;
        for (const Stage& s : S) wide = std::max(wide, s.d);
        const double A = kPi / 4 * wide * wide, target = f.orbit * 1000, rT = kEarth + target, vT = std::sqrt(kMu / rT), dt = 0.5;
        // Each branch: what all its copies together push, drink and hold back
        struct Side { double use, flow, F, Fs, area, all, used; bool feed, borrows, gone; };
        std::vector<Side> sides;
        for (size_t k = 0; k < R.branches.size(); ++k) {
            const Hung& h = R.branches[k];
            const double n = double(h.seats.size());
            double along = 0, wideOne = 0;
            for (const Hung::Seat& a : h.seats) along += a.up.y;
            Side s{n * h.use, 0, 0, 0, 0, n * h.kg(), 0, r.branches[k].feed, h.borrows, false};
            for (const Stage& q : h.built.stages) wideOne = std::max(wideOne, q.d);
            if (!h.built.stages.empty()) { const Stage& q = h.built.stages[0]; s.flow = n * q.flow; s.F = along * q.F; s.Fs = along * q.Fs; }
            s.area = n * kPi / 4 * wideOne * wideOne;
            sides.push_back(s);
        }
        double hold = std::min(S[0].use, kHold * S[0].flow);
        const double coreHold = hold;
        for (size_t k = 0; k < sides.size(); ++k) if (R.branches[k].stage == 0 && !sides[k].borrows) { sides[k].used = std::min(sides[k].use, kHold * sides[k].flow); hold += sides[k].used; }
        size_t i = 0, last = 0;                      // last: the highest stage with engines. What sits above only rides along
        for (size_t k = 0; k < S.size(); ++k) if (S[k].use > 0) last = k;
        double m = R.mass - hold, used = coreHold, x = 0, rr = kEarth, vh = kSpin, vr = 0, t = 0, coast = 0, top = 0, jets = 0;
        bool kicked = false;
        Climb c;
        c.any = true;
        c.gone.assign(sides.size(), -1);
        const Stage* st = &S[0];
        auto done = [&](bool ok, double miss) { c.ok = ok; c.t = t; c.vh = vh; c.h = rr - kEarth; c.stage = int(i); c.miss = miss; c.left = ok ? st->use - used : 0; return c; };
        while (t < 1500) {
            const double h = rr - kEarth, va = vh - kSpin * rr / kEarth, v = std::hypot(va, vr), g = kMu / rr / rr;
            const Sky a = sky(h, f.warm);
            const double q = 0.5 * a.rho * v * v;
            top = std::max(top, h);
            if ((h < -50 && t > 5) || (h < top - 9000 && h < 90000) || q > f.qMax * 1600) { c.fell = true; return done(false, vT - vh + 3000 + (q > f.qMax * 1600 ? 4000 : 0)); }
            const double left = st->use - used, p01 = a.p / 101325;
            double F = 0, th = 0, boost = 0, extra = 0, Ab = 0, Fside = 0;                        // extra: kg/s the borrowed engines take from the core
            double fed = 0;                                                                       // kg that feeding branches still hold
            for (size_t k = 0; k < sides.size(); ++k) if (!sides[k].gone && R.branches[k].stage >= int(i)) {
                Ab += sides[k].area;
                if (sides[k].feed && R.branches[k].stage == int(i)) fed += sides[k].use - sides[k].used;
            }
            if (coast > 0) coast -= dt;
            else {
                double beside = 0;                                                                // N, all branches at full push
                std::vector<double> each(sides.size(), 0);
                for (size_t k = 0; k < sides.size(); ++k) {
                    const Side& s = sides[k];
                    if (s.gone || R.branches[k].stage != int(i) || !(s.borrows ? left + fed > 0 : s.used < s.use)) continue;
                    beside += each[k] = std::max(0.0, s.F - (s.F - s.Fs) * p01);
                }
                if ((left + fed > 0 && st->F > 0) || beside > 0) {
                    const double own = left + fed > 0 ? st->F - (st->F - st->Fs) * p01 : 0, full = own + beside;
                    th = 1;
                    const double low = st->least * (st->count > 2 ? std::max(0.2, 1 / st->count) : 1);      // several engines can also be shut down one by one
                    const double over = f.gMax * kG * m / full;
                    if (over < 1) th = std::max(low, over);
                    if (q > f.qMax * 850) th = std::min(th, std::max(low, std::min(1.0, 1 - (q / 1000 - f.qMax * 0.85) / (f.qMax * 0.15) * 0.5)));
                    F = full * th;
                    for (size_t k = 0; k < sides.size(); ++k) if (each[k] > 0 || (sides[k].flow > 0 && beside > 0 && !sides[k].gone && R.branches[k].stage == int(i))) {
                        if (sides[k].borrows) extra += sides[k].flow;
                        Fside += each[k] * th;
                    }
                }
                if (st->jetF > 0 && jets < st->jetUse) { boost = std::min(1.0, (st->jetUse - jets) / (st->jetFlow * dt)); F += st->jetF * boost * (1 - 0.5 * p01); }     // long bells lose about half their push in thick air
            }
            if (q > c.maxQ) { c.maxQ = q; c.tQ = t; c.hQ = h; }
            const double M = v / a.a, Dg = q * ((A + Ab) * noseDrag(M) + std::max(-0.6 * A * noseDrag(M), R.shapeDrag * (M < 0.8 ? 0.15 : M < 1.1 ? lerp(0.15, 1, (M - 0.8) / 0.3) : 1))), gl = g - vh * vh / rr;
            double ux = 0, ur = 1;
            if (i == 0 && (last > 0 || h < 45000)) {
                if (v > 55 || kicked) {
                    if (!kicked) { kicked = true; vr = v * std::cos(kick); vh = kSpin + v * std::sin(kick); }
                    const double va2 = vh - kSpin * rr / kEarth, v2 = std::hypot(va2, vr);
                    ux = va2 / v2; ur = vr / v2;
                }
            } else if (F > 0) {
                // Aim to be level at the target height exactly when orbit speed is reached
                double need = std::max(5.0, vT - vh), T = 0, mm = m, ll = left;
                for (size_t k = i; need > 0 && k < S.size(); ++k) {
                    const Stage& s = S[k];
                    const double ve = s.isp > 0 ? s.isp * kG : 1, can = ll > 0 ? ve * std::log(mm / (mm - ll)) : 0, use = std::min(can, need), burn = mm * (1 - std::exp(-use / ve));
                    if (s.flow > 0) T += burn / s.flow;
                    need -= use; mm -= ll + s.dry;
                    if (mm <= 0) break;
                    ll = k + 1 < S.size() ? S[k + 1].use : 0;
                }
                if (need > 0) T += need / 15;
                T = std::max(T, 4.0);
                const double a1 = F / m, dz = rT - rr, X = -vr, Bk = -(dz - vr * T - X * T / 2) * 12 / (T * T * T);
                ur = clamp((X / T - Bk * T / 2 + gl) / a1, -0.6, 0.92);
                if (T < 6) ur = clamp((gl - vr / 4) / a1, -0.5, 0.8);
                ux = std::sqrt(1 - ur * ur);
            } else { ux = 1; ur = 0; }
            const double ax = (F * ux - (v > 1 ? Dg * va / v : 0)) / m - vh * vr / rr, ar = (F * ur - (v > 1 ? Dg * vr / v : 0)) / m - gl, gs = (F - Dg) / m / kG;
            c.maxG = std::max(c.maxG, gs);
            if (F > 0) c.lostGravity += std::max(0.0, g * vr / std::max(v, 1.0)) * dt;
            c.lostDrag += Dg / m * dt;
            if (rec && (t < 200 || int(t * 2) % 4 == 0)) c.track.push_back({t, h, std::hypot(vh, vr), v, vr, vh, q, M, gs, F, Dg, m, used, a.p, a.T, a.rho, x, std::atan2(ux, ur), int(i)});
            if (!sides.empty() && !c.track.empty() && c.track.back().t == t) {
                auto& to = c.track.back().sides;
                const double pushes = Fside;
                double all = 0;
                for (size_t k = 0; k < sides.size(); ++k) if (!sides[k].gone && R.branches[k].stage == int(i) && (sides[k].borrows || sides[k].used < sides[k].use)) all += sides[k].F - (sides[k].F - sides[k].Fs) * p01;
                for (size_t k = 0; k < sides.size(); ++k) {
                    const Side& s = sides[k];
                    const bool burns = !s.gone && R.branches[k].stage == int(i) && (s.borrows || s.used < s.use);
                    to.push_back({s.gone ? 0 : s.all - s.used, burns && all > 0 ? pushes * (s.F - (s.F - s.Fs) * p01) / all : 0, !s.gone});
                }
            }
            if (t < 1 && F < m * g) { c.noLift = true; c.maxQ = c.tQ = c.hQ = c.lostGravity = c.lostDrag = 0; return done(false, 1e5 - F / m); }
            vh += ax * dt; vr += ar * dt; rr += vr * dt; x += (vh - kSpin) * kEarth / rr * dt; t += dt;
            double b = left + fed > 0 ? th * (st->flow + extra) * dt : 0;
            const double bj = boost * st->jetFlow * dt;
            m -= b + bj; jets += bj;
            bool burning = false;
            for (size_t k = 0; k < sides.size(); ++k) {
                Side& s = sides[k];
                if (s.gone || R.branches[k].stage != int(i)) continue;
                if (!s.borrows && s.used < s.use) { const double d = std::min(s.use - s.used, th * s.flow * dt); s.used += d; m -= d; }
                if (s.feed && fed > 0) { const double d = std::min({s.use - s.used, b, b * (s.use - s.used) / fed * 1.0001}); s.used += d; b -= d; }     // its tanks first, the core's stay full
                const bool dry = !s.borrows && s.use > 0 && s.used >= s.use - 1e-6;
                if ((r.branches[k].drop == Branch::Empty && dry) || (r.branches[k].drop == Branch::Time && t >= r.branches[k].dropT)) { s.gone = true; m -= s.all - s.used; c.gone[k] = t; }
                else burning |= !s.borrows && s.used < s.use && (s.flow > 0 || s.feed);
            }
            used += b;
            if (vh >= vT && rr > rT - 25000 && i == last) return done(true, 0);
            if (used >= st->use && coast <= 0 && !burning) {
                if (i < last) {
                    for (size_t k = 0; k < sides.size(); ++k) if (!sides[k].gone && R.branches[k].stage == int(i)) { sides[k].gone = true; m -= sides[k].all - sides[k].used; c.gone[k] = t; }
                    m -= st->dry + st->left - jets; c.drops.push_back({t, rr - kEarth, std::hypot(vh, vr)}); st = &S[++i]; used = jets = 0; coast = 4; }
                else return done(false, vT - vh + std::max(0.0, (rT - 20000 - rr) / 200));
            }
        }
        return done(false, vT - vh + 500);
    }
    Climb best() const {
        if (R.stages.empty() || R.stages[0].F <= 0 || R.stages[0].use <= 0) return {};
        double score = -1e18, kick = 0;
        auto run = [&](double k) { const Climb c = fly(k, false); const double s = c.ok ? 1e7 + c.left : -c.miss; if (s > score) { score = s; kick = k; } return c.noLift; };
        if (!run(0.05)) {
            for (double k = 0.01; k <= 0.36; k += 0.025) run(k);
            for (double w = 0.012; w > 0.001; w /= 2) { const double c = kick; run(std::max(0.001, c - w)); run(c + w); }
        }
        Climb c = fly(kick, true);
        c.kick = kick;
        return c;
    }
};

// ---- What each part carries, moment by moment --------------------------------------------------

void carry(const Rocket& r, Report& R) {
    const auto& P = r.parts;
    const int n = int(P.size());
    R.loads.assign(P.size(), {});
    if (!R.climb.any) return;
    for (size_t j = 0; j < R.climb.track.size(); ++j) {
        const Moment& k = R.climb.track[j];
        if (j % 2 && k.t > 3 && k.t < 200) continue;
        const Stage& st = R.stages[size_t(k.stage)];
        const double frac = st.use > 0 ? std::max(0.0, 1 - k.used / st.use) : 1;
        const double acc = k.t < 1 ? k.F / k.m : (k.F - k.Dg) / k.m, al = k.va > 20 ? std::atan(windAt(r.plan.wind, k.h) / k.va) + 0.017 : 0;
        const bool bend = k.q > 300 && k.va > 20 && k.stage == 0;
        struct Slice { int i; double m, pr, y, depth; };
        struct Push { double y, F; };
        std::vector<Slice> list;
        std::vector<Push> side;
        double base = 0, cg = 0, M0 = 0;
        for (int i = 0; i < n; ++i) {
            const Built& o = R.parts[i];
            if (o.stage <= k.stage) continue;
            const double pr = o.stage - 1 == k.stage && st.prop > 0 ? o.prop * (st.left + st.use * frac) / st.prop : o.prop, depth = o.prop > 0 ? pr / o.prop : 0, m = o.dry + pr;
            list.push_back({i, m, pr, (o.y0 + o.y1) / 2 - (o.prop > 0 ? (1 - depth) * (o.y1 - o.y0) / 2 * (pr / m) : 0), depth});
            base = o.y0; cg += m * list.back().y; M0 += m;
        }
        if (M0 > 0) cg /= M0;
        // Weight or push on one side only turns the rocket. The tilting engines and thrusters have to hold against it, all the time.
        Vec3 turn;                                                             // Nm, x and z: towards where the push or the lightness is
        double can = 0;
        if (!k.sides.empty() && k.F > 0) {
            double all = M0, high = cg * M0, tilt = 0, jets = 0;
            Vec3 off;                                                          // kg m beside the middle
            struct Seen { Vec3 at, aim; double y; };
            std::vector<Seen> seen(k.sides.size());
            for (size_t b = 0; b < k.sides.size(); ++b) {
                Hung& h = R.branches[b];
                if (!k.sides[b].on || h.seats.empty()) continue;
                const double each = k.sides[b].m / double(h.seats.size()), here = balanceOf(h.built);
                double along = 0;
                for (const Hung::Seat& s : h.seats) {
                    const Vec3 mid = s.foot + s.up * here;
                    off += Vec3{mid.x, 0, mid.z} * each; high += mid.y * each; all += each; along += s.up.y;
                    seen[b].at += Vec3{s.foot.x, 0, s.foot.z} * s.up.y; seen[b].aim += Vec3{s.up.x, 0, s.up.z}; seen[b].y += s.foot.y / double(h.seats.size());
                }
                if (std::abs(along) > 1e-6) { seen[b].at = seen[b].at / along; seen[b].aim = seen[b].aim / along; }
                if (k.sides[b].F > 0) for (const Built& o : h.built.parts) if (o.hasEngine) tilt = std::max(tilt, o.e.tilt * kDeg);
                // Struts: the branch hangs or pushes on them, and the lever of that force pulls one end in and the other out
                const Branch& br = r.branches[b];
                const double force = std::abs(each * acc - k.sides[b].F / double(h.seats.size())), n = br.join.n, area = br.join.area * 1e-4, apart = std::max(0.5, h.built.height * 0.8);
                double wide = 0;
                for (const Built& o : h.built.parts) wide = std::max(wide, o.R);
                const double stress = (force / (2 * n) * 1.414 + force * (wide + br.gap) / apart / n) / area, u = materialOf(r, br.join.mat).u;
                if (stress / 1e6 > h.strut) { h.strut = stress / 1e6; h.strutT = k.t; }
                h.strutCan = u;
            }
            const double mid = high / all;
            turn = off * (-k.F / all);                                         // the push of the middle passes beside the balance point
            for (size_t b = 0; b < k.sides.size(); ++b) turn += (seen[b].at + seen[b].aim * (mid - seen[b].y)) * k.sides[b].F;
            for (const Slice& l : list) {
                const Built& o = R.parts[l.i];
                if (o.hasEngine && o.stage - 1 == k.stage) tilt = std::max(tilt, o.e.tilt * kDeg);
                if (P[l.i].jets.n > 0 && !P[l.i].jets.down) jets += P[l.i].jets.n / 4 * thrusterOf(P[l.i]).push * (1 - 0.5 * k.p / 101325) * std::abs((o.y0 + o.y1) / 2 - mid);
            }
            can = k.F * std::sin(tilt) * std::max(0.0, mid - base) + jets;
            const double share = length(turn) / std::max(can, 1.0);
            if (share > R.tip) { R.tip = share; R.tipT = k.t; }
        }
        // What hangs beside: the wind on it goes into the hull through its lower and its upper struts
        struct Beside { double low, apart, A, turn, m, y; };                     // m, m, N, Nm about the lower struts, kg, m
        std::vector<Beside> wings;
        double allM = M0;
        if (bend) for (size_t b = 0; b < k.sides.size(); ++b) {
            const Hung& h = R.branches[b];
            if (!k.sides[b].on || h.seats.empty()) continue;
            const double n = double(h.seats.size()), each = k.sides[b].m / n, here = balanceOf(h.built);
            for (const Hung::Seat& s : h.seats) {
                Beside q{s.foot.y, clamp(h.built.height * 0.9 * s.up.y, 1.0, std::max(1.0, R.height - s.foot.y)), 0, 0, each, s.foot.y + s.up.y * here};
                auto put = [&](double y, double F) { q.A += F; q.turn += F * s.up.y * y; };
                for (size_t z = 0; z < h.built.parts.size(); ++z) {
                    const Part& p = r.branches[b].parts[z];
                    const Built& o = h.built.parts[z];
                    const double d = kPi * (o.low * o.low - (z ? o.top * o.top : 0));
                    if (std::abs(d) > 0.01) put(o.y0 + p.L * 0.4, 2 * d * k.q * al);
                    else put((o.y0 + o.y1) / 2, 0.7 * 2 * o.R * p.L * k.q * al * al);
                    if (p.fins.n > 0) { const double ar = 2 * sq(p.fins.span) / o.finArea; put(o.y0 + p.fins.root * 0.4, 2 * kPi * ar / (2 + std::sqrt(4 + ar * ar)) * o.finArea * 2 * (p.fins.n / 4) * k.q * al); }
                }
                wings.push_back(q);
                cg = (cg * allM + each * q.y) / (allM + each); allM += each;
            }
        }
        if (bend) {
            double most = 0, jet = 0;
            for (size_t z = 0; z < list.size(); ++z) {
                const Part& p = P[list[z].i];
                const Built& o = R.parts[list[z].i];
                const double d = kPi * (o.low * o.low - (z ? o.top * o.top : 0));
                if (std::abs(d) > 0.01) side.push_back({o.y0 + p.L * 0.4, 2 * d * k.q * al});
                else side.push_back({(o.y0 + o.y1) / 2, 0.7 * 2 * o.R * p.L * k.q * al * al});
                if (p.fins.n > 0) { const double ar = 2 * sq(p.fins.span) / o.finArea; side.push_back({o.y0 + p.fins.root * 0.4, 2 * kPi * ar / (2 + std::sqrt(4 + ar * ar)) * o.finArea * 2 * (p.fins.n / 4) * k.q * al}); }
                if (o.stage == 1 && o.hasEngine) most = std::max(most, o.e.tilt * kDeg);
                if (p.jets.n > 0 && !p.jets.down) jet += p.jets.n / 4 * thrusterOf(p).push * (1 - 0.5 * k.p / 101325) * std::abs((o.y0 + o.y1) / 2 - cg);
            }
            double mom = 0;
            for (const Push& s : side) mom += s.F * (s.y - cg);
            for (const Beside& q : wings) mom += q.turn + q.A * (q.low - cg);
            const double arm = cg - base, ratio = std::abs(mom) > 1 ? std::max(0.0, k.F * std::sin(most) * arm + jet - length(turn)) / std::abs(mom) : 99;
            if (ratio < R.steer && k.F > 0) { R.steer = ratio; R.steerT = k.t; }
            side.push_back({base, mom / arm});
        }
        double lat = 0, above = 0, beside = 0;
        for (const Push& s : side) lat += s.F / allM;
        for (const Beside& q : wings) lat += q.A / allM;
        for (const Beside& q : wings) { const double up = (q.turn - q.m * lat * (q.y - q.low)) / q.apart; side.push_back({q.low + q.apart, up}); side.push_back({q.low, q.A - q.m * lat - up}); }
        for (const Slice& l : list) {
            Built& o = R.parts[l.i];
            const double carries = above + o.dry;
            above += l.m;
            for (size_t b = 0; b < k.sides.size(); ++b) if (R.branches[b].host == l.i && k.sides[b].on) beside += k.sides[b].m * acc - k.sides[b].F;     // what hangs here pulls down with its weight and pushes up with its engines
            double Mo = 0;
            for (const Push& s : side) if (s.y > o.y0) Mo += s.F * (s.y - o.y0);
            for (const Slice& q : list) if (q.y > o.y0) Mo -= q.m * lat * (q.y - o.y0);
            R.loads[l.i].push_back({k.t, std::max(0.0, carries * acc + beside + k.Dg * 0.5), std::abs(Mo), k.p, l.pr > 0 ? info(P[l.i].fluid).rho * acc * std::max(0.0, l.depth * (o.y1 - o.y0) - o.R * kDome) : 0});
            if (k.rho > 1e-7 && o.prop <= 0) {      // o.T carries the temperature of the skin for now
                o.T = warm(P[l.i], o, o.T, {k.T, k.p, k.rho, 0}, k.va, std::max(2.0, R.height - o.y0), false, k.t < 200 ? 1 : 2);
                o.hot = std::max(o.hot, o.T);
            }
        }
    }
    for (int i = 0; i < n; ++i) if (R.parts[i].prop <= 0 && P[i].kind != Kind::Tank) R.parts[i].T = 293;
}

// What the walls of the branches carry. One copy hangs in struts near its lower end and at 90 % of its height, and both take half.
void carryBeside(const Rocket& r, Report& R) {
    for (size_t b = 0; b < R.branches.size(); ++b) {
        Hung& h = R.branches[b];
        Report& B = h.built;
        B.loads.assign(B.parts.size(), {});
        if (h.seats.empty() || B.parts.empty()) continue;
        const double n = double(h.seats.size()), joint = B.height * 0.9, along = std::max(0.0, h.seats[0].up.y);
        for (size_t j = 0; j < R.climb.track.size(); ++j) {
            const Moment& k = R.climb.track[j];
            if (b >= k.sides.size() || !k.sides[b].on || (j % 2 && k.t > 3 && k.t < 200)) continue;
            const double acc = (k.t < 1 ? k.F / k.m : (k.F - k.Dg) / k.m) * along, each = k.sides[b].m / n, fuel = B.mass > B.dry ? clamp((each - h.struts - B.dry) / (B.mass - B.dry), 0, 1) : 0;
            const double held = each * acc - k.sides[b].F / n, al = k.va > 20 ? std::atan(windAt(r.plan.wind, k.h) / k.va) + 0.017 : 0;
            double above = 0;
            for (size_t i = 0; i < B.parts.size(); ++i) {
                Built& o = B.parts[i];
                const double pr = o.prop * fuel, F = (above + o.dry) * acc + k.q * kPi * o.wide * o.wide * 0.5 - (o.y0 < joint ? held / 2 : 0);
                above += o.dry + pr;
                const double over = std::max(0.0, B.height - std::max(o.y0, joint * 0.5)), M = 2 * kPi * o.wide * o.wide * k.q * al * over * 0.5;      // the wind on its nose bends it over the upper struts. Rough
                B.loads[i].push_back({k.t, std::max(0.0, F), M, k.p, o.prop > 0 ? info(b < r.branches.size() ? r.branches[b].parts[i].fluid : Fluid::Oxygen).rho * acc * std::max(0.0, fuel * (o.y1 - o.y0) - o.low * kDome) : 0});
            }
        }
    }
}

// How much of the wall's strength against crumpling is used up, 1: all of it. Pressure inside pulls the wall straight
// (NASA SP-8007): it carries p R / 2 of the weight above and 0.8 p R of the bending, and a smooth wall gets fewer dents.
double crumple(const Sheet& w, double pressure, double F, double M) {
    double dents = 0;
    if (pressure > 0 && w.stiff > 0) {             // figure 6 of the report, read off at 0.1, 1 and 5
        const double x = pressure / (w.m->E * 1e9) * sq(w.R / w.hoop);
        dents = w.stiff * (x < 1 ? 0.22 * std::pow(x, 0.393) : std::min(0.26, 0.22 + 0.0249 * std::log(x)));
    }
    return F / (2 * kPi * w.R) / (w.folds + dents + pressure * w.R / 2) + M / (kPi * w.R * w.R) / (w.foldsBent + dents + 0.8 * pressure * w.R);
}
// The same at the place where a drawn shape is narrowest: less wall carries the same weight, and a slanted wall gives way earlier (NASA SP-8019)
double crumpleAt(const Built& o, Sheet w, double pressure, double F, double M) {
    if (o.waist >= w.R * 0.9999 && o.steep > 0.9999) return crumple(w, pressure, F, M);
    const double wide = crumple(w, pressure, F, M), grows = w.R / o.waist, lean = o.steep * o.steep;
    const double crush = (w.m->squash > 0 ? w.m->squash * 1e6 : w.yd) * w.press;
    w.folds = std::min(w.folds * grows, crush) * lean; w.foldsBent = std::min(w.foldsBent * grows, crush) * lean; w.stiff *= grows; w.R = o.waist;
    return std::max(wide / lean, crumple(w, pressure, F, M));
}
double lineLoad(const Load& e, double R) { return e.F / (2 * kPi * R) + e.M / (kPi * R * R); }
double inside(const Part& p) { return p.kind == Kind::Tank ? p.p * 1e5 : p.kind == Kind::Capsule ? 101325 : 0; }

struct Strength { bool burst = false, crush = false; double burstBy = 99, burstReal = 99, crushBy = 99, crushReal = 99; double burstT = 0, burstLoad = 0, burstCan = 0, bar = 0, crushT = 0, crushLoad = 0, crushCan = 0, bend = 0; bool tore = false, tears = false; const char* how = ""; };

// The worst moment for one part with a given wall: real strength over load, for each way to fail.
Strength strength(const Rocket& r, const Part& p, const Built& o, const std::vector<Load>& loads, const Sheet& w, const Sheet& skirt) {
    Strength s;
    const double sf = r.plan.sf, sfu = factorOf(r, *w.m), R = o.R, in = inside(p);
    s.how = w.how;
    for (const Load& e : loads) {
        if (in > 0) {
            const double pd = in + e.head - e.outside, stress = pd * R / w.hoop;
            if (stress > 0) {
                const double tear = w.ud * w.weld / stress / sfu, bend = w.yd * w.weld / stress / bendFactor(sfu), by = std::min(tear, bend);
                if (w.u * w.weld < stress) s.tore = true;
                if (!s.burst || by < s.burstBy) { s.burst = true; s.burstBy = by; s.burstReal = tear * sfu; s.burstT = e.t; s.burstLoad = stress / 1e6; s.tears = tear < bend; s.burstCan = (s.tears ? w.ud : w.yd) * w.weld / 1e6; s.bar = pd / 1e5; }
            }
        }
        const double help = p.kind == Kind::Tank ? std::max(0.0, in - e.outside) : 0, N = lineLoad(e, R);
        s.crush = true;
        auto look = [&](double can, const char* how) { if (N > 0 && can / N < s.crushReal) { s.crushReal = can / N; s.crushBy = s.crushReal / sf; s.crushT = e.t; s.crushLoad = N / 1000; s.crushCan = can / 1000; s.how = how; s.bend = e.M / (kPi * R * R) / N; } };
        look(N / std::max(1e-9, crumpleAt(o, w, help, e.F, e.M)), w.how);
        if (o.ends > 0) look(N / std::max(1e-9, crumpleAt(o, skirt, 0, e.F, e.M)), skirt.how);
    }
    return s;
}
}  // namespace

Fail breaking(const Rocket&, const Part& p, const Built& o, const Load& e, double k) {
    Fail f;
    const double R = o.R, in = inside(p), stress = (in + e.head - e.outside) * R / o.w.hoop, N = lineLoad(e, R);
    if (in > 0 && stress > o.w.u * o.w.weld * k) { f.t = e.t; f.burst = true; f.load = stress / 1e6; f.can = o.w.u * o.w.weld * k / 1e6; f.how = "tears open"; return f; }
    const double wall = crumpleAt(o, o.w, p.kind == Kind::Tank ? std::max(0.0, in - e.outside) : 0, e.F, e.M), skirt = o.ends > 0 ? crumpleAt(o, o.skirt, 0, e.F, e.M) : 0;
    const bool ends = skirt > wall;
    const double can = N / std::max(1e-9, std::max(wall, skirt)) * k;
    if (N > can) { f.t = e.t; f.load = N / 1000; f.can = can / 1000; f.how = ends ? o.skirt.how : o.w.how; }
    return f;
}

namespace {
// The lightest wall of this build that passes. Ribs and core are chosen too.
bool thinnest(const Rocket& r, const Part& p, const Built& o, const std::vector<Load>& loads, const Joint& joint, Wall& out) {
    const Material& m = materialOf(r, p.wall.mat);
    if (inside(p) > 0 && !m.welds) return false;
    const double sf = r.plan.sf, sfu = factorOf(r, m), R = o.R, in = inside(p), g = gauge(m.kind);
    double pd = 0;
    for (const Load& e : loads) if (in > 0) pd = std::max(pd, in + e.head - e.outside);
    auto stands = [&](const Sheet& s, bool pressed) {
        for (const Load& e : loads) if (crumpleAt(o, s, pressed && p.kind == Kind::Tank ? std::max(0.0, in - e.outside) : 0, e.F * sf, e.M * sf) > 0.996) return false;
        return true;
    };
    auto ok = [&](const Wall& w) { const Sheet s = sheetOf(r, w, R, o.T); return stands(s, true) && pd * R / s.hoop <= std::min(s.ud * s.weld / sfu, s.yd * s.weld / bendFactor(sfu)) * 0.996; };
    auto up = [](double t) { return std::ceil(t * 10 - 0.02) / 10; };
    std::vector<Wall> shapes;
    if (p.wall.build == Build::Ribbed) {
        for (double rib : {8, 12, 18, 25, 35, 50, 70, 90}) for (double ribW : {1.5, 2.5, 4.0, 6.0, 9.0}) for (double cell : {100, 150, 220, 300})
            if (ribW * 16 >= rib) { Wall w = p.wall; w.rib = rib; w.ribW = ribW; w.cell = cell; shapes.push_back(w); }
    } else if (p.wall.build == Build::Sandwich) for (double core : {10, 15, 20, 25, 35, 50}) { Wall w = p.wall; w.core = core; shapes.push_back(w); }
    else shapes.push_back(p.wall);
    double best = 1e18;
    for (Wall w : shapes) {
        double lo = g, hi = 80;
        w.t = hi;
        if (!ok(w)) continue;
        w.t = lo;
        if (!ok(w)) { for (int k = 0; k < 12; ++k) { w.t = (lo + hi) / 2; (ok(w) ? hi : lo) = w.t; } w.t = up(hi); }
        if (w.t > 60) continue;
        const Sheet s = sheetOf(r, w, R, o.T);
        double kg = (o.area - 2 * kPi * R * o.ends) * s.area;
        w.skirt = 0;
        if (o.ends > 0) {
            Sheet sk;
            auto fits = [&](double t) { Wall q = w; q.skirt = t; sk = sheetOf(r, skirtOf(q), R, 293); return stands(sk, false); };
            double a = g, b = w.t;
            if (fits(a)) b = a;
            else { if (!fits(b)) b = 80; for (int k = 0; k < 14; ++k) { const double c = (a + b) / 2; (fits(c) ? b : a) = c; } b = up(b); }
            fits(b); w.skirt = b;
            kg += 2 * kPi * R * o.ends * sk.area + capsKg(r, p, s, w.weld, joint);
        }
        if (kg < best) { best = kg; out = w; }
    }
    return best < 1e17;
}

// ---- Coming home (capsule only) ----------------------------------------------------------------

Entry entry(const Part& p, double mass) {
    const Shield* sh = &shields()[0];
    for (const Shield& s : shields()) if (p.shield == s.id) sh = &s;
    constexpr int n = 14;
    const double A = kPi / 4 * p.d * p.d, nose = p.d * 1.2, dx = p.shieldT / 1000 / n, al = sh->k / (sh->rho * sh->cp), dt = 0.5;
    double T[n], v = 7830, g = -1.6 * kDeg, h = 120000, soak = 0, worn = 0;
    std::fill(T, T + n, 290.0);
    Entry e;
    const int sub = int(clamp(std::ceil(0.5 * al / (dx * dx) * 2.6), 1, 400));
    for (double t = 0; t < 1500 && soak < 240; t += dt) {
        double q = 0;
        if (h > 8000) {
            const double D = 0.5 * sky(h, false).rho * v * v * 1.3 * A / mass, Lf = D * 0.25 * (h < 75000 && g > -0.004 ? -0.2 : 1), gr = kMu / sq(kEarth + h);
            v = std::max(50.0, v + (-D - gr * std::sin(g)) * dt); g += (Lf / v - (gr / v - v / (kEarth + h)) * std::cos(g)) * dt; h += v * std::sin(g) * dt;
            q = 1.7415e-4 * std::sqrt(sky(h, false).rho / nose) * v * v * v;             // Sutton and Graves
            e.heat = std::max(e.heat, q); e.g = std::max(e.g, std::hypot(D, Lf) / kG);
        } else soak += dt;
        for (int s = 0; s < sub; ++s) {
            const double d = dt / sub;
            double lo = 200, hi = sh->limit + (sh->wear > 0 ? 0 : 1500);
            for (int i = 0; i < 14; ++i) { const double m = (lo + hi) / 2; (q * (1 - std::min(0.5, m * 1000 / (v * v / 2 + 3e5))) - 0.85 * 5.67e-8 * m * m * m * m - sh->k * (m - T[0]) / (dx / 2) > 0 ? lo : hi) = m; }
            e.surface = std::max(e.surface, lo);
            if (sh->wear > 0 && lo > sh->limit - 5) worn += std::max(0.0, q * 0.7 - 0.85 * 5.67e-8 * lo * lo * lo * lo) / (sh->rho * sh->wear) * d;
            double o[n];
            std::copy(T, T + n, o);
            for (int i = 0; i < n; ++i) {
                const double in = i ? al * (o[i - 1] - o[i]) / dx : 2 * al * (lo - o[0]) / dx, away = i < n - 1 ? al * (o[i] - o[i + 1]) / dx : 0;
                T[i] = o[i] + (in - away) / dx * d * (i == n - 1 ? 1 / (1 + 8000 / (sh->rho * sh->cp * dx)) : 1);
            }
        }
        e.back = std::max(e.back, T[n - 1]);
    }
    e.worn = worn * 1000;
    return e;
}

std::string two(double x) { char s[32]; std::snprintf(s, sizeof s, "%.2f", x); for (char& c : s) if (c == ',') c = '.'; return s; }
std::string lower(std::string s) { if (!s.empty()) s[0] = char(std::tolower(static_cast<unsigned char>(s[0]))); return s; }
}  // namespace

// ---- Everything together -----------------------------------------------------------------------

bool Report::canStand() const {
    if (parts.empty()) return false;
    for (const Note& n : notes) if (n.blocks) return false;
    return true;
}
bool Report::canFly() const { return canStand() && stages[0].F > 0 && stages[0].use > 0; }

Report analyze(const Rocket& r) {
    Report R;
    const auto& P = r.parts;
    auto say = [&](bool stop, int part, std::string title, std::string text, Fix fix = {}) -> Note& {
        Note n;
        n.stop = stop; n.title = std::move(title); n.text = std::move(text); n.fix = fix;
        if (part >= 0) n.part = P[size_t(part)].id;
        R.notes.push_back(std::move(n));
        return R.notes.back();
    };
    if (P.empty()) { say(true, -1, "Nothing here yet", "Add an engine bay to begin, then stack tanks on top of it."); return R; }
    weigh(r, R);
    hang(r, R);
    drawnDrag(r, R);
    const auto& S = R.stages;
    for (const Part& p : P) for (const std::string& id : {p.wall.mat, p.fins.n > 0 ? p.fins.mat : p.wall.mat}) {
        const Material& m = materialOf(r, id);
        if (m.made && std::find(R.madeUp.begin(), R.madeUp.end(), m.name) == R.madeUp.end()) R.madeUp.push_back(m.name);
    }
    auto stageName = [&](size_t i) {
        static const char* n[] = {"First", "Second", "Third", "Fourth", "Fifth"};
        return S.size() == 1 ? std::string("The rocket") : i < 5 ? std::string(n[i]) + " stage" : "Stage " + std::to_string(i + 1);
    };
    auto firstOf = [&](int stage, auto&& is) { for (int i = 0; i < int(P.size()); ++i) if (R.parts[i].stage == stage && is(i)) return i; return -1; };
    for (size_t i = 0; i < S.size(); ++i) {
        const Stage& s = S[i];
        if (s.engine < 0) {
            bool any = false;
            for (const Stage& x : S) any |= x.engine >= 0;
            if (i + 1 < S.size() || !any) say(true, firstOf(s.no, [](int) { return true; }), stageName(i) + " has no engine", "Add an engine bay at the bottom of this stage.");
            continue;
        }
        const Engine& e = R.parts[s.engine].e;
        const std::string brief = lower(info(e.fuel).brief);
        if (s.use <= 0) { say(true, s.engine, stageName(i) + ": the engines get no fuel", "The " + e.name + " burns oxygen with " + brief + ". This stage has " + (s.ox > 0 ? "no " + brief : "no oxygen") + " tank."); continue; }
        if (s.wrong > 1) say(true, firstOf(s.no, [&](int k) { return P[k].kind == Kind::Tank && P[k].fluid != Fluid::Oxygen && P[k].fluid != e.fuel; }), stageName(i) + " carries fuel its engine cannot burn", whole(s.wrong / 1000) + " t is dead weight. The " + e.name + " needs " + brief + ".");
        const double spare = std::max(s.extraOx, s.extraFuel);
        if (spare > 0.02 * s.prop) {
            const bool ox = s.extraOx > s.extraFuel;
            say(false, firstOf(s.no, [&](int k) { return P[k].kind == Kind::Tank && P[k].fluid == (ox ? Fluid::Oxygen : e.fuel); }), tenth(spare / 1000) + " t of " + (ox ? "oxygen" : "fuel") + " left over",
                "The engine burns " + two(s.mix) + " kg of oxygen per kg of fuel, so " + (ox ? "the fuel" : "the oxygen") + " runs out first.", {Fix::Balance, 0, int(i)});
        }
    }
    auto insides = [&](const std::vector<Part>& all, int main) {
        for (int i = 0; i < int(all.size()); ++i) if (all[size_t(i)].kind == Kind::Engines && all[size_t(i)].engine == "custom" && all[size_t(i)].own.inside.on)
            for (const Note& n : lookInside(all[size_t(i)].own, tankBar(all, i)).wrong) say(n.stop, main < 0 ? i : main, n.title, n.text);
    };
    insides(P, -1);
    for (size_t k = 0; k < r.branches.size(); ++k) insides(r.branches[k].parts, R.branches[k].host);
    for (int i = 0; i < int(P.size()); ++i) {
        const Part& p = P[i];
        const Built& o = R.parts[i];
        if (o.tooShort) say(true, i, p.name + " is too short", "Its two round ends alone need " + tenth((o.low + o.top) * kDome) + " m.", {Fix::Length, std::ceil((o.low + o.top) * kDome * 10) / 10 + 0.1}).blocks = true;
        if (p.kind == Kind::Tank && p.fluid == Fluid::Hydrogen && !p.foam) say(false, i, p.name + " has no insulation", "At -253 °C the air itself turns liquid on bare metal. Hydrogen tanks are always insulated.", {Fix::Foam});
        if (o.hasEngine) {
            if (o.outside) say(false, i, whole(o.outside) + (o.outside == 1 ? " engine sticks out" : " engines stick out"), (p.n > o.outside ? "Only " + whole(p.n - o.outside) + " fit under a " : "They do not fit under a ") + tenth(p.d) + " m rocket. The others hang on brackets around it, which adds weight and meets more air. " + tenth(o.fitNeed) + " m would hide them all.", {Fix::Widen, std::ceil(o.fitNeed * 10) / 10});
            const double hangs = o.e.len - p.L * 0.35;
            if (i + 1 < int(P.size()) && P[i + 1].kind == Kind::Separator && P[i + 1].L < hangs) say(true, i + 1, "The separator is too short", "The " + o.e.name + " above is " + tenth(o.e.len) + " m long and would hit the next stage.", {Fix::Length, std::ceil(hangs * 10) / 10 + 0.3}).blocks = true;
            if (i + 1 < int(P.size()) && P[i + 1].kind != Kind::Separator) say(true, i, p.name + " fires into the part below", "Engines need open space under them. They would burn right through it. Put a stage separator below, or move the engines to the bottom.");
            if (o.stage == 1 && o.e.sea < 0.55 * o.e.vac) say(true, i, "The " + o.e.name + " is an engine for space", "Its wide nozzle loses most of its push in thick air and can shake itself apart. Use it higher up.");
            else if (o.stage == 1 && o.e.torn) say(false, i, "The nozzle is too wide for sea level", "Gas leaves at " + two(o.e.exitPressure / 1e5) + " bar, so the outside air pushes in and the flow tears off the wall. Use a smaller nozzle ratio.");
        }
        if (inside(p) > 0 && !o.w.m->welds) say(true, i, o.w.m->name + " cannot be welded", "It cracks when welded, so it cannot hold pressure. Pick another material.");
    }
    for (size_t k = 0; k < r.branches.size(); ++k) {
        const Branch& b = r.branches[k];
        const Hung& h = R.branches[k];
        if (b.parts.empty()) { say(false, h.host, b.name + " is empty", "It has no parts yet."); continue; }
        for (size_t i = 0; i < b.parts.size(); ++i) if (h.built.parts[i].tooShort) say(true, h.host, b.parts[i].name + " is too short", "Its two round ends alone need " + tenth(b.parts[i].d * kDome) + " m.").blocks = true;
        const Stage& s = h.built.stages[0];
        if (h.built.stages.size() > 1) say(false, h.host, b.name + " has stages of its own", "Only its lowest stage burns for now, the rest rides along.");
        if (s.F > 0 && h.use <= 0 && !h.borrows) say(true, h.host, b.name + ": the engines get no fuel", "It has no matching tanks of its own, and the stage that holds it burns something else.");
        if (s.F <= 0 && s.prop > 0 && h.use <= 0) say(true, h.host, b.name + " carries fuel nobody can use", b.feed ? "The engines of the stage that holds it need both of its liquids, oxygen and their own fuel." : "It has no engine. Let it feed the stage that holds it.");
    }
    R.climb = Flyer{r, R}.best();
    carry(r, R);
    carryBeside(r, R);
    auto at = [](double t) { return t < 2 ? std::string("at liftoff") : whole(t) + " s after liftoff"; };
    for (int i = 0; i < int(P.size()); ++i) {
        const Part& p = P[i];
        Built& o = R.parts[i];
        const auto& L = R.loads[i];
        for (const Load& l : L) if (o.fail.t < 0) o.fail = breaking(r, p, o, l);
        const Strength s = strength(r, p, o, L, o.w, o.skirt);
        auto check = [&](Check::What what, const char* title, const char* unit) -> Check& { Check c; c.what = what; c.name = title; c.unit = unit; o.checks.push_back(c); return o.checks.back(); };
        if (s.burst) {
            Check& c = check(Check::Burst, "Holds its pressure", "MPa");
            c.ratio = s.burstBy; c.real = s.burstReal; c.broke = s.tore; c.load = s.burstLoad; c.can = s.burstCan; c.when = at(s.burstT); c.how = s.tears ? "tears" : "stretches for good"; c.more = tenth(s.bar) + " bar across the wall";
        }
        if (s.crush && s.crushReal < 98) {
            Check& c = check(Check::Crush, "Does not crumple", "kN/m");
            c.ratio = s.crushBy; c.real = s.crushReal; c.broke = s.crushReal < 1; c.load = s.crushLoad; c.can = s.crushCan; c.when = at(s.crushT); c.how = s.how; c.more = s.bend > 0.35 ? "mostly from wind bending the rocket" : "mostly from the weight above";
        }
        if (p.kind != Kind::Tank && !L.empty()) {
            Check& c = check(Check::Heat, "Stays cool enough", "°C");
            c.load = o.hot - 273; c.can = o.w.m->tmax; c.ratio = c.real = c.can / std::max(c.load, 1.0); c.broke = c.real < 0.85; c.when = "on the way up"; c.how = "loses its strength"; c.more = "from rubbing against the air";
        }
        if (p.kind == Kind::Capsule) {
            const double m = o.dry - p.escapeFuel;
            const Entry en = R.entry = entry(p, m);
            double bond = 523, limit = 2700;
            bool reuse = false;
            for (const Shield& q : shields()) if (p.shield == q.id) { bond = q.bond; limit = q.limit; reuse = q.reuse; }
            Check& c = check(Check::Shield, "Heat shield survives re-entry", "°C");
            c.load = en.back - 273; c.can = bond - 273; c.ratio = c.can / std::max(1.0, c.load) * (reuse && en.surface > limit ? 0.5 : 1) * (en.worn > p.shieldT * 0.5 ? 0.5 : 1);
            c.real = c.ratio; c.when = "coming home"; c.how = "glue behind it lets go"; c.more = "the surface reaches " + whole(en.surface - 273) + " °C";
            auto down = [&](double k) { return k > 0 ? std::sqrt(2 * m * kG / (1.225 * 0.85 * k * kPi / 4 * p.chuteD * p.chuteD)) : 99.0; };
            Check& d = check(Check::Chute, "Splashes down gently", "m/s");
            d.load = down(p.chutes); d.can = 8.5; d.ratio = d.real = d.can / d.load; d.when = "at splashdown"; d.how = "hurts the crew"; d.more = p.chutes > 1 ? tenth(down(p.chutes - 1)) + " m/s if one parachute fails" : "no spare parachute";
            Check& g = check(Check::Escape, "Escape engines outrun the rocket", "g");
            g.load = 4; g.can = p.escapePush * 1000 / (o.dry * kG); g.ratio = g.real = g.can / 4; g.when = "any time"; g.how = "cannot get away"; g.more = "needs about 4 g, a rule of thumb";
        }
        for (const Check& c : o.checks) {
            o.worst = std::min(o.worst, c.ratio);
            if (c.ratio >= 0.995) continue;
            const bool wall = c.what == Check::Burst || c.what == Check::Crush;
            static const char* bad[] = {"would burst", "would crumple", "gets too hot", "has too thin a heat shield", "lands too hard", "has escape engines that are too weak"};
            static const char* close[] = {"is close to bursting", "is close to crumpling"};
            std::string text;
            if (wall && c.broke) {
                const bool own = o.fail.t >= 0 && o.fail.burst == (c.what == Check::Burst);
                text = "It gives way " + (own ? at(o.fail.t) : c.when) + ". At worst the load is " + whole(c.load) + " " + c.unit + ", and the wall can take " + whole(c.can) + ". It " + c.how + ".";
            } else if (wall) text = "It holds, but only " + two(c.real) + " times the load, " + c.when + ". The safety rule is " + two(r.plan.sf) + " times.";
            else if (c.what == Check::Escape) text = "They push " + tenth(c.can) + " g. It " + c.more + ".";
            else if (c.what == Check::Chute) text = (p.chutes > 0 ? "It hits the water at " + tenth(c.load) + " m/s" : std::string("It has no parachute at all")) + ". More than " + tenth(c.can) + " m/s hurts the crew.";
            else text = whole(c.load) + " °C against a limit of " + whole(c.can) + " °C, " + c.when + ".";
            say(c.broke || (!wall && c.what != Check::Heat && c.ratio < 0.8), i, p.name + " " + (c.broke || !wall ? bad[c.what] : close[c.what]), text, wall ? Fix{Fix::Size} : c.what == Check::Shield ? Fix{Fix::Shield} : c.what == Check::Heat ? Fix{Fix::Cork} : Fix{});
        }
    }
    for (size_t b = 0; b < R.branches.size(); ++b) for (size_t i = 0; i < r.branches[b].parts.size(); ++i) {
        const Part& p = r.branches[b].parts[i];
        Report& B = R.branches[b].built;
        Built& o = B.parts[i];
        for (const Load& l : B.loads[i]) if (o.fail.t < 0) { o.fail = breaking(r, p, o, l); if (o.fail.t >= 0 && (B.breaks < 0 || o.fail.t < B.breaksAt)) { B.breaks = int(i); B.breaksAt = o.fail.t; } }
        const Strength s = strength(r, p, o, B.loads[i], o.w, o.skirt);
        auto check = [&](bool any, Check::What what, const char* bad, const char* close, double by, double real, double load, double can, double t, const char* unit) {
            if (!any) return;
            Check k; k.what = what; k.ratio = by; k.real = real; k.load = load; k.can = can; k.when = at(t); k.unit = unit; k.broke = real < 1; o.checks.push_back(k);
            o.worst = std::min(o.worst, by);
            if (by < 0.995) say(k.broke, R.branches[b].host, p.name + " " + (k.broke ? bad : close), "On " + r.branches[b].name + ", " + k.when + ": the load is " + whole(load) + " " + unit + ", the wall can take " + whole(can) + ".");
        };
        check(s.burst, Check::Burst, "would burst", "is close to bursting", s.burstBy, s.burstReal, s.burstLoad, s.burstCan, s.burstT, "MPa");
        check(s.crush && s.crushReal < 98, Check::Crush, "would crumple", "is close to crumpling", s.crushBy, s.crushReal, s.crushLoad, s.crushCan, s.crushT, "kN/m");
    }
    const Climb& c = R.climb;
    if (c.any && R.tip > 0.5) say(R.tip >= 1, -1, R.tip >= 1 ? "It tips over" : "It leans hard to one side",
        "Weight and push are not even around the middle. " + std::string(R.tip >= 1 ? "Holding it straight would take " + tenth(R.tip) + " times the steering it has, " : "That uses up " + whole(R.tip * 100) + "% of its steering, ") + at(R.tipT) + ". Put as much on the other side, or use engines that tilt further.");
    for (size_t k = 0; k < R.branches.size(); ++k) if (const Hung& h = R.branches[k]; h.strut * r.plan.sf > h.strutCan && h.strutCan > 0)
        say(h.strut > h.strutCan, h.host, r.branches[k].name + (h.strut > h.strutCan ? " tears off" : " hangs on weak struts"), "Its struts carry " + whole(h.strut) + " MPa " + at(h.strutT) + ", and the metal tears at " + whole(h.strutCan) + ". Use thicker or more struts, or a smaller gap.");
    if (c.any) {
        const Stage& s = S[0];
        const double push = s.Fs + s.jetF * 0.5;
        // How many of these engines would lift it well, their own weight and thirst for a wider rocket not counted
        const Part& ep = P[size_t(s.engine)];
        const Built& eo = R.parts[size_t(s.engine)];
        Fix more;
        for (double n = ep.n + 1; n <= 200 && eo.e.sea > 0; ++n) if ((push + (n - ep.n) * eo.e.sea) > 1.3 * kG * (R.mass + (n - ep.n) * eo.e.mass * 1.4)) { more = {Fix::MoreEngines, n}; break; }
        if (c.noLift) say(true, s.engine, "It never leaves the pad", "The engines push " + whole(push / 1000) + " kN, but the rocket weighs " + whole(R.mass * kG / 1000) + " kN. Add engines or cut weight.", more);
        else {
            if (s.twr < 1.15) say(false, s.engine, "Liftoff is very slow", "It pushes only " + two(s.twr) + " times its weight. Most rockets use 1.2 to 1.5, or they waste fuel hanging in the air.", more);
            if (!c.ok) say(true, -1, "It does not reach orbit", "It runs dry " + (c.fell ? std::string("and falls back") : "at " + whole(c.h / 1000) + " km and " + tenth(c.vh / 1000) + " km/s") + ". Orbit needs " + tenth(std::sqrt(kMu / (kEarth + r.plan.orbit * 1000)) / 1000) + " km/s. Cut weight, add fuel, or carry less.");
            if (R.steer < 1.5) say(R.steer < 1, s.engine, "The engines can barely steer it", std::string("Side wind turns the rocket ") + (R.steer < 1 ? "harder than" : "almost as hard as") + " the tilting engines can correct. Bigger fins or more engine tilt help.");
            if (P[0].kind == Kind::Capsule && c.maxG > 4.6) say(false, 0, "Hard on the crew", "They feel " + tenth(c.maxG) + " g. Lower the most push allowed, in the flight settings.");
        }
        if (P[0].kind != Kind::Capsule && P[0].kind != Kind::Nose) say(false, 0, "Blunt top", "Nothing covers the top of the rocket. Put a capsule or cargo nose there.");
        for (int i = 0; i < int(P.size()); ++i) { const Fail& f = R.parts[i].fail; if (f.t >= 0 && (R.breaks < 0 || f.t < R.breaksAt)) { R.breaks = i; R.breaksAt = f.t; } }
    }
    std::stable_sort(R.notes.begin(), R.notes.end(), [](const Note& a, const Note& b) { return (a.blocks ? 2 : a.stop) > (b.blocks ? 2 : b.stop); });
    R.state = R.notes.empty() ? Report::Good : R.notes[0].stop ? Report::Stop : Report::Warn;
    return R;
}

// The loads change as the weight changes, so this goes round a few times.
Rocket lightest(const Rocket& r, const std::string& only) {
    Rocket d = r;
    Report R = analyze(d);
    for (int k = 0; k < 4; ++k) {
        bool changed = false;
        auto size = [&](Rocket& all, const Report& B) {
            for (size_t i = 0; i < all.parts.size(); ++i) {
                Part& p = all.parts[i];
                if (only.empty() ? B.parts[i].published : p.id != only) continue;        // a real piece stays as it is, unless somebody asks for this very part
                Wall w;
                if (B.loads.empty() || B.loads[i].empty() || !thinnest(all, p, B.parts[i], B.loads[i], jointOf(all, i, B.parts[i].stage), w)) continue;
                bool passes = true;
                for (const Check& c : B.parts[i].checks) if (c.what == Check::Burst || c.what == Check::Crush) passes &= c.ratio >= 0.995;
                if ((k == 3 && passes) || w == p.wall) continue;
                p.wall = w; changed = true;
            }
        };
        size(d, R);
        for (size_t b = 0; b < d.branches.size(); ++b) { Rocket all = aloneOf(d, d.branches[b]); size(all, R.branches[b].built); d.branches[b].parts = all.parts; }
        if (!changed) break;
        R = analyze(d);
    }
    return d;
}

// How much a tank holds, by its length first, and by its fill when it cannot get any shorter.
void fillTo(Rocket& r, size_t i, double kg) {
    Part& p = r.parts[i];
    const double least = std::ceil(p.d * kDome * 100) / 100;
    p.fill = 100;
    Report R;
    for (int k = 0; k < 4; ++k) {
        R = {}; weigh(r, R);
        if (k < 3) p.L = std::max(least, std::round((p.L + (kg - R.parts[i].cap) / (kPi * sq(p.d / 2) * 0.97 * info(p.fluid).rho)) * 100) / 100);
    }
    if (R.parts[i].cap > kg * 1.005) p.fill = std::round(kg / R.parts[i].cap * 1000) / 10;
}

Rocket balanced(const Rocket& r, int stage) {
    Rocket d = r;
    Report R;
    weigh(d, R);
    if (stage < 0 || stage >= int(R.stages.size()) || R.stages[stage].engine < 0 || R.stages[stage].fuel <= 0) return d;
    const Stage s = R.stages[stage];
    const Fluid fuel = R.parts[s.engine].e.fuel;
    for (size_t i = 0; i < d.parts.size(); ++i) if (R.parts[i].stage == s.no && d.parts[i].kind == Kind::Tank && d.parts[i].fluid == fuel) fillTo(d, i, s.ox / s.mix * R.parts[i].prop / s.fuel);
    return d;
}

const char* label(Fix::What f) {
    switch (f) {
        case Fix::Size: return "Fix the wall";
        case Fix::Balance: return "Match the fuel";
        case Fix::Foam: return "Insulate it";
        case Fix::Length: return "Make it longer";
        case Fix::Shield: return "Thicken it";
        case Fix::Cork: return "Add cork";
        case Fix::MoreEngines: return "Add engines";
        case Fix::Widen: return "Make it wider";
        default: return "";
    }
}
bool apply(Rocket& r, const Note& n) {
    size_t at = r.parts.size();
    for (size_t i = 0; i < r.parts.size(); ++i) if (r.parts[i].id == n.part) at = i;
    if (n.fix.what == Fix::Balance) { r = balanced(r, n.fix.stage); return true; }
    if (n.fix.what == Fix::Size) { r = lightest(r, n.part); return true; }     // also for a part that hangs beside
    if (at == r.parts.size()) return false;
    Part& p = r.parts[at];
    switch (n.fix.what) {
        case Fix::Foam: p.foam = true; return true;
        case Fix::Length: p.L = n.fix.value; return true;
        case Fix::MoreEngines: p.n = n.fix.value; return true;
        case Fix::Widen: {       // the whole stage grows, or a wide bay hangs under a thin tank
            Report R;
            weigh(r, R);
            const int stage = R.parts[at].stage;
            const double k = n.fix.value / p.d;
            for (size_t i = 0; i < r.parts.size(); ++i) if (R.parts[i].stage == stage && r.parts[i].d < n.fix.value) {
                Part& q = r.parts[i];
                if (q.kind == Kind::Tank) q.L = std::max(std::ceil(n.fix.value * kDome * 10) / 10 + 0.1, q.L / (k * k));      // the same room inside
                q.d = n.fix.value;
            }
            return true;
        }
        case Fix::Cork:
            while (p.cork < 60) { p.cork += 1; const Report R = analyze(r); bool ok = true; for (const Check& c : R.parts[at].checks) if (c.what == Check::Heat) ok = c.ratio >= 1; if (ok) break; }
            return true;
        case Fix::Shield:
            while (p.shieldT < 290) { p.shieldT += 5; const Report R = analyze(r); bool ok = true; for (const Check& c : R.parts[at].checks) if (c.what == Check::Shield) ok = c.ratio >= 1; if (ok) break; }
            return true;
        default: return false;
    }
}

}  // namespace salvus::rocket
