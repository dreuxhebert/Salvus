// An engine worked out from the inside: how hot its walls get, what the pumps need and what drives them.
//
// Heat from the gas: Bartz (Jet Propulsion, 1957). Heat into the coolant: Dittus and Boelter with the correction for a
// hot wall, and the ribs between the channels as cooling fins. Friction: Haaland. Pump and turbine: textbook balances.
// Checked against the Space Shuttle's main engine: 390 channels, 226 bar, 14.3 kg/s of hydrogen at 54 K and 445 bar.
// Published there: about 160 MW/m2 at the throat, a wall of 850 to 1030 K, 66 to 88 bar lost in the channels
// (iris.uniroma1.it, JPC2012_b; the wall and channel sizes are read off the drawing in NTRS 19730023075).
// GUESSES, not sourced: kMore, kBend, the gas films, the liquids' curves below, turbine heat, efficiencies, weights.
#include "salvus/planet.hpp"
#include "salvus/rocket.hpp"

namespace salvus::rocket {
namespace {
constexpr double kG = planet::kG0;
double sq(double x) { return x * x; }

struct Liner { const char *id, *name; double k, kMore, limit, rho, y0, y1; };         // W/(m K) at 300 K and how much more for each K above, K, kg/m3, MPa at 300 K and at the limit
const Liner kLiners[] = {
    {"copper", "Copper alloy", 316, 0, 1050, 9130, 190, 40},
    {"in718", "Inconel 718", 11.4, 0.0165, 1200, 8190, 1030, 400},
    {"steel", "Stainless steel", 15, 0.0135, 1150, 7900, 250, 80},
};
const Liner& linerOf(const std::string& id) { for (const Liner& l : kLiners) if (id == l.id) return l; return kLiners[0]; }

struct Coolant { double rho, cp, k, mu; };
Coolant coolant(Fluid f, double T, double p) {
    p = std::max(p, 1e5);
    if (f == Fluid::Hydrogen) return {1 / (1 / 150.0 + 4124 * T / p), 15000, 0.10 + 0.0003 * T, 8e-6 + 1e-8 * T};
    if (f == Fluid::Methane) {
        const double s = clamp((T - 150) / 140, 0, 1), gas = p / (518.3 * T);
        return {lerp(info(f).rho, std::min(gas, 420.0), s), lerp(3500, 3300, s), lerp(0.18, 0.075, s), lerp(1.1e-4, 2.2e-5, s)};
    }
    return {std::max(300.0, 810 - 0.7 * (T - 289)), 2000 + 3.5 * std::max(0.0, T - 289), 0.11, std::max(1.5e-4, 1.8e-3 * std::exp(-(T - 289) / 75))};
}
double boilLimit(Fluid f) { return f == Fluid::Kerosene ? 700 : f == Fluid::Methane ? 950 : 1e9; }     // K at the wall where the fuel turns to soot and clogs the channels
}  // namespace

const std::vector<std::pair<std::string, std::string>>& liners() {
    static const std::vector<std::pair<std::string, std::string>> all = [] { std::vector<std::pair<std::string, std::string>> v; for (const Liner& l : kLiners) v.emplace_back(l.id, l.name); return v; }();
    return all;
}

InsideReport lookInside(const OwnEngine& c, double tankBar) {
    InsideReport o;
    const OwnEngine::Inside& in = c.inside;
    const Fluid fuel = c.fuel;
    const bool H = fuel == Fluid::Hydrogen, K = fuel == Fluid::Kerosene;
    // ---- The flame, as in engineOf() ----
    const double M = K ? 23.6 : H ? 13.2 : 21.9, best = K ? 2.6 : H ? 5.8 : 3.6, off = std::exp(-0.5 * sq(std::log(c.mix / best) / 0.9));
    const double T = (K ? 3650 : H ? 3500 : 3580) * off * off, g = H ? 1.19 : 1.165, R = 8314.5 / M, pc = c.pc * 1e5;
    const double Dt = c.throat / 1000, At = kPi / 4 * Dt * Dt, Ae = At * c.ratio, De = std::sqrt(4 * Ae / kPi), Ac = At * in.contraction, Dc = std::sqrt(4 * Ac / kPi);
    // ---- Chamber: room to burn, L* ----
    const double Lcone = (Dc - Dt) / 2 / std::tan(35 * kDeg), Lchamber = std::max(0.05 * Dc, (in.lstar * At - Lcone * (Ac + At + std::sqrt(Ac * At)) / 3) / Ac);
    o.burnt = 1 - std::exp(-in.lstar / (K ? 0.26 : H ? 0.17 : 0.23));
    const double cIdeal = std::sqrt(R * T / g) / std::pow(2 / (g + 1), (g + 1) / (2 * (g - 1))), cstar = cIdeal * o.burnt * (1 - 0.35 * in.film / 100);
    const double flow = pc * At / cstar;
    // ---- Nozzle ----
    auto areaOf = [&](double m) { return 1 / m * std::pow((2 / (g + 1)) * (1 + (g - 1) / 2 * m * m), (g + 1) / (2 * (g - 1))); };
    auto machOf = [&](double a, bool fast) { double lo = fast ? 1 : 1e-3, hi = fast ? 12 : 1; for (int i = 0; i < 40; ++i) { const double m = (lo + hi) / 2; ((areaOf(m) < a) == fast ? lo : hi) = m; } return lo; };
    const double Me = machOf(c.ratio, true), pe = pc * std::pow(1 + (g - 1) / 2 * Me * Me, -g / (g - 1));
    const double Lcone15 = (De - Dt) / 2 / std::tan(15 * kDeg), Lbell = Lcone15 * in.bell / 100, bellEff = 1 - 0.015 * std::pow(80 / in.bell, 2.5);
    const double squeeze = 1 - 0.5 * g * sq(machOf(in.contraction, false));                       // pressure lost by burning in a narrow chamber. pc is what reaches the nozzle, so the injector has to give more
    const double cf = std::sqrt(2 * g * g / (g - 1) * std::pow(2 / (g + 1), (g + 1) / (g - 1)) * (1 - std::pow(pe / pc, (g - 1) / g))) * bellEff + pe / pc * c.ratio;
    const double chamberF = cf * pc * At;
    // ---- Cooling: the fuel runs from the bell up to the injector, against the gas ----
    const Liner& metal = linerOf(in.liner);
    const double fuelFlow = flow / (1 + c.mix), cool = fuelFlow * in.coolShare / 100, n = in.channels, w0 = in.width / 1000, h = in.depth / 1000, t = in.wall / 1000;
    const double mu = 1.184e-7 * std::sqrt(M) * std::pow(T, 0.6), Pr = 4 * g / (9 * g - 5), cp = g * R / (g - 1);
    const double kMore = H ? 1.55 : 1.35;                       // gas that comes apart and joins again carries more heat than Bartz with constant cp says. Hydrogen: set so that the Shuttle engine comes out right. Others: guess
    // Kerosene paints the wall with soot, which keeps heat out until high pressure blows it off. Set so that the throat gets
    // the 16 MW/m2 of the F-1 at 69 bar and about 114 at 258 bar (both DTIC ADA410860: 10 and 70 BTU/in2 s)
    const double soot = K ? 4.0e-5 * sq(70 / c.pc) : 0;
    const double film = std::exp(-in.film / 6);               // a film of cold fuel along the wall. Guess
    const double pumpFuel = pc / squeeze * (1 + in.injector / 100), aEnd = std::min(c.ratio, in.coolTo);
    double Tb = info(fuel).T + (H ? 30 : 0), drop = 0, room = 1e9;
    const int steps = 60;
    // Pressure falls along the way and the coolant ends at injector pressure, so go round until the start fits
    const double DcoolEnd = Dt * std::sqrt(aEnd), Lcool = Lbell * std::pow((DcoolEnd - Dt) / std::max(1e-9, De - Dt), 1 / 0.7)       /* a bell opens fast first */, Lall = Lcool + Lcone + Lchamber;
    const double Tin = Tb;
    for (int turn = 0; turn < 6 && in.cooled; ++turn) {
        double p = pumpFuel + drop; const double start = p;
        Tb = Tin; o.heat = 0; o.throatHeat = o.wallT = o.coolantWall = 0; o.wallStress = 0; room = 1e9;
        for (int i = 0; i < steps; ++i) {
            const double x = Lcool - (i + 0.5) * Lall / steps, ds = Lall / steps;                   // m behind the throat, below 0: in front of it
            double D = x > 0 ? Dt + (DcoolEnd - Dt) * std::pow(x / std::max(Lcool, 1e-9), 0.7) : -x < Lcone ? Dt + (Dc - Dt) * (-x / std::max(Lcone, 1e-9)) : Dc;
            const double a = sq(D / Dt), pitch = kPi * (D + 2 * t) / n, w = w0 * D / Dt, rib      /* channels open up with the wall */ = pitch - w;
            room = std::min(room, rib);
            const double land = std::max(rib, 1e-5), ma = machOf(std::max(a, 1.0001), x > 0), Tg = T * (1 + std::pow(Pr, 1.0 / 3) * (g - 1) / 2 * ma * ma) / (1 + (g - 1) / 2 * ma * ma) * o.burnt;
            const double pg = pc * std::pow(1 + (g - 1) / 2 * ma * ma, -g / (g - 1));
            const double hg0 = 0.026 / std::pow(Dt, 0.2) * (std::pow(mu, 0.2) * cp / std::pow(Pr, 0.6)) * std::pow(pc / cstar, 0.8) * std::pow(1 / a, 0.9) * kMore * film;
            const Coolant l = coolant(fuel, Tb, p);
            const double G = cool * in.passes / (n * w * h), Dh = 2 * w * h / (w + h), Re = std::max(3000.0, G * Dh / l.mu), Prl = l.cp * l.mu / l.k;
            const double kBend = 1 + 0.7 * std::exp(-sq(x / (0.5 * Dt)));                          // the bend at the throat stirs the coolant
            double Twg = 800, Twc = 500, q = 0;
            for (int z = 0; z < 60; ++z) {
                const double s = 1 / (std::pow(0.5 * Twg / T * (1 + (g - 1) / 2 * ma * ma) + 0.5, 0.68) * std::pow(1 + (g - 1) / 2 * ma * ma, 0.12));
                const double kw = metal.k + metal.kMore * ((Twg + Twc) / 2 - 300), hs = 1 / (1 / (hg0 * s) + soot);
                const double hc = 0.023 * std::pow(Re, 0.8) * std::pow(Prl, 0.4) * l.k / Dh * kBend * (K ? std::pow(l.mu / coolant(fuel, std::max(Twc, Tb), p).mu, 0.14) : std::pow(Tb / std::max(Twc, Tb), H ? 0.38 : 0.3));
                const double fin = std::sqrt(2 * hc / (kw * land)) * h, he = hc * (w + 2 * h * std::tanh(fin) / std::max(fin, 1e-9)) / pitch;
                q = (Tg - Tb) / (1 / hs + t / kw + 1 / he);
                Twc = 0.5 * Twc + 0.5 * (Tb + q / he); Twg = 0.5 * Twg + 0.5 * (Tg - q / hs);
            }
            if (Twg > o.wallT) { o.wallT = Twg; o.hotAt = x; }
            o.coolantWall = std::max(o.coolantWall, Twc);
            o.throatHeat = std::max(o.throatHeat, q);
            const double rel = 2e-6 / Dh, f = 1 / sq(-1.8 * std::log10(std::pow(rel / 3.7, 1.11) + 6.9 / Re)), y = lerp(metal.y0, metal.y1, clamp(((Twg + Twc) / 2 - 300) / (metal.limit - 300), 0, 1.3));
            o.wallStress = std::max(o.wallStress, std::max(0.0, p - pg) * (in.tubes ? w / (2 * t) : w * w / (4 * t * t)) / 1e6 / std::max(y, 1.0));      // a round tube only stretches. A flat strip over a channel bends, and gives way when it folds at both ribs and in the middle
            const double heat = q * kPi * D * ds, was = l.rho;
            o.heat += heat; Tb += heat / (cool * l.cp);
            p = std::max(1e5, p - f * in.passes * ds / Dh * G * G / (2 * l.rho));
            const double now = coolant(fuel, Tb, p).rho;
            p = std::max(1e5, p - std::max(0.0, G * G * (1 / now - 1 / was)));                      // speeding up as it gets thin costs pressure too
        }
        const double lost = start - p;
        drop = turn ? 0.5 * (drop + std::min(lost, 3e8)) : std::min(lost, 3e8);
    }
    o.coolantOut = Tb; o.coolDrop = drop / 1e5; o.ribs = in.cooled ? room * 1000 : 0;
    if (!in.cooled) { o.wallT = T * o.burnt * (1 - 0.6 * (1 - film)); }
    o.wallLimit = metal.limit; o.sootLimit = boilLimit(fuel);
    // ---- Pumps and what drives them ----
    const double rhoF = info(fuel).rho, rhoO = info(Fluid::Oxygen).rho, ox = flow - fuelFlow;
    const double cpT = H ? 7500 : K ? 2600 : 2900, gT = H ? 1.36 : 1.25;     // gas that is mostly fuel, cool enough for turbine blades
    double Tt = 900, ratio = 1, extra = 0;                                                         // extra: kg/s thrown overboard after the turbine
    double dF = pumpFuel + drop - tankBar * 1e5, dO = pumpFuel - tankBar * 1e5;
    auto power = [&](double add, double mf, double mo) { return (mf * std::max(0.0, dF + add) / rhoF + mo * std::max(0.0, dO + add * (H && in.cycle == OwnEngine::Staged ? 0.15 : in.cycle == OwnEngine::Expander ? 0 : 1)) / rhoO) / in.kPump; };
    double P = power(0, fuelFlow, ox), extraIsp = 0;
    o.fed = true;
    if (in.cycle == OwnEngine::Pressure) {
        P = 0; o.fed = pumpFuel + drop <= tankBar * 1e5; o.needsTank = (pumpFuel + drop) / 1e5;
    } else if (in.cycle == OwnEngine::Generator) {
        const double work = 0.6 * cpT * Tt * (1 - std::pow(1 / 20.0, (gT - 1) / gT));
        for (int i = 0; i < 30; ++i) { extra = P / work; P = power(0, fuelFlow + extra * 0.7, ox + extra * 0.3); }
        extraIsp = std::sqrt(2 * cpT * Tt * std::pow(1 / 20.0, (gT - 1) / gT) * 0.5) / kG;          // what is left in the exhaust
        ratio = 20; o.fed = extra < 0.4 * flow;
    } else {
        // All of the turbine's gas goes on into the chamber, so the pumps have to push it through the turbine first. With hydrogen only the bit of oxygen for the side burners goes that way, 15% (our estimate)
        const bool closed = in.cycle == OwnEngine::Staged;
        if (!closed) Tt = Tb;
        const double gas = closed ? fuelFlow * (H ? 1.8 : 1) + (H ? 0 : ox) : cool, cpg = closed ? (H ? cpT : 1600) : coolant(fuel, Tt, pumpFuel).cp, e = closed ? (H ? (gT - 1) / gT : 0.2) : H ? 0.28 : 0.2;     // methane and kerosene: both gases drive turbines, mostly at 800 K
        const double hot = closed ? (H ? Tt : 800) : Tt;
        o.fed = false;
        for (double r = 1.02; r < 6; r += 0.02) {
            const double add = pumpFuel * (r - 1), need = power(add, fuelFlow, ox), get = 0.78 * gas * cpg * hot * (1 - std::pow(1 / r, e));
            if (get >= need) { ratio = r; P = need; dF += add; if (closed) dO += add * (H ? 0.15 : 1); o.fed = true; break; }
        }
        if (!o.fed) { ratio = 6; P = power(pumpFuel * 5, fuelFlow, ox); }
    }
    o.turbine = ratio; o.power = P; o.thrown = extra; o.pumpFuel = in.cycle == OwnEngine::Pressure ? 0 : (tankBar * 1e5 + dF) / 1e5; o.pumpOx = in.cycle == OwnEngine::Pressure ? 0 : (tankBar * 1e5 + dO) / 1e5;
    if (in.cycle != OwnEngine::Pressure) {
        // Too fast, and the liquid boils at the pump's blades. Suction speed 35,000 in US units, with an inducer: guess
        const double main = in.rpm, Q = (ox + extra * 0.3) / rhoO * 15850, need = std::pow(main * std::sqrt(Q) / 35000, 4.0 / 3) * 0.3048;
        const double have = std::max(0.0, tankBar - 1.0) * 1e5 / (rhoO * kG);                     // the oxygen boils at 1 bar at the temperature it is stored
        // A slow helper pump in front, turning 5.5 times slower, gives the fast one 25 bar to start with
        const double slow = need / std::pow(5.5, 4.0 / 3), after = have + 25e5 / (rhoO * kG);
        o.suction = have <= 0 ? 99 : in.helper ? std::max(slow / have, need / after) : need / have;
    }
    // ---- Weight, from the metal that is there ----
    const double Dmid = (Dc + Dt) / 2, shell = kPi * (Dc * Lchamber + Dmid * Lcone);
    const double jacket = in.cooled ? n * std::max(0.0, kPi * Dmid / n - w0 * Dmid / Dt) * h * (Lchamber + Lcone) * metal.rho : 0;
    const double outer = std::max(0.001, 1.6 * (pumpFuel + drop) * Dc / 2 / 1.0e9);                // Inconel outside holds the coolant's pressure
    const double liner = shell * (in.cooled ? t : std::max(t, 0.002)) * metal.rho + jacket, wrap = shell * outer * 8190;
    const double bellArea = kPi * (Dt + De) / 2 * std::hypot(Lbell, (De - Dt) / 2), bell = bellArea * (0.0012 + 0.0008 * De) * 8190;
    const double plate = kPi / 4 * Dc * Dc * 2 * std::max(0.01, 0.55 * Dc * std::sqrt(in.injector / 100 * pc / 5e8)) * 8190 * 0.5;
    const double torque = P / (in.rpm * 2 * kPi / 60), pumps = in.cycle == OwnEngine::Pressure ? 0 : 2.1 * std::pow(torque, 0.6) * (in.helper ? 1.25 : 1);     // grows like in Humble, Space Propulsion Analysis (1.3 to 2.6 torque^0.6)
    const double pipes = 0.5 * (liner + wrap + bell + plate + pumps) + 0.0003 * chamberF;         // valves, pipes, hinge
    o.items = {{"Liner and channels", liner}, {"Outer shell", wrap}, {"Bell", bell}, {"Injector", plate}, {"Pumps and turbines", pumps}, {"Valves, pipes and hinge", pipes}};
    // ---- The engine as the rocket sees it ----
    Engine& e = o.engine;
    e.id = "custom"; e.name = "Own engine"; e.fuel = fuel; e.ratio = c.ratio; e.made = true;
    e.vac = chamberF + extra * extraIsp * kG; e.sea = std::max(0.0, e.vac - planet::kSeaLevelPressure * Ae);
    e.isp = e.vac / ((flow + extra) * kG); e.mix = (ox + extra * 0.3) / (fuelFlow + extra * 0.7);
    for (const Item& i : o.items) e.mass += i.kg;
    e.d = std::max(De, Dc); e.len = Lbell + Lcone + Lchamber + 0.15 * Dc + 0.2;
    e.least = clamp(0.15 / std::sqrt(in.injector / 100) * 1.0, 0.1, 1);                            // a soft injector lets the flame shake when turned down. Guess
    e.tilt = 7; e.exitPressure = pe; e.torn = pe < 0.35 * planet::kSeaLevelPressure * 0.95;
    e.note = "Worked out from its inside. Weight and turbine numbers are estimates.";
    // ---- What goes wrong ----
    auto bad = [&](bool stop, std::string title, std::string text) { o.wrong.push_back({stop, false, "", std::move(title), std::move(text), {}}); };
    if (in.cooled && o.ribs <= 0.2) bad(true, "The cooling channels do not fit around the throat", whole(n) + " channels of " + tenth(in.width) + " mm leave " + (o.ribs > 0 ? "ribs of only " + tenth(o.ribs) + " mm" : "no metal") + " between them.");
    if (o.wallT > metal.limit) bad(true, "The chamber wall melts through", "It reaches " + whole(o.wallT - 273) + " °C, and " + metal.name + " holds until " + whole(metal.limit - 273) + ". Thinner wall, narrower channels, more coolant or a film of fuel along the wall help.");
    if (o.wallStress > 1) bad(true, "The chamber wall tears over the channels", "The coolant pushes " + tenth(o.wallStress) + " times as hard as the thin hot wall can take. Narrower channels or a thicker wall help.");
    if (in.cooled && o.coolantWall > o.sootLimit) bad(false, "The fuel turns to soot in the channels", "The metal it touches is " + whole(o.coolantWall - 273) + " °C, above " + whole(o.sootLimit - 273) + ". Over many minutes the channels clog up.");
    if (!o.fed) bad(true, in.cycle == OwnEngine::Pressure ? "The tanks cannot push the fuel in" : "The turbine is too weak for the pumps", in.cycle == OwnEngine::Pressure ? "Without pumps the tanks need " + tenth(o.needsTank) + " bar." : "They need " + whole(P / 1000) + " kW, more than its gas can give. Lower the chamber pressure, lose less pressure in the channels, or drive the turbine another way.");
    if (o.suction > 1) bad(true, "The oxygen boils inside the pump", "At " + whole(in.rpm) + " turns a minute it needs " + tenth(o.suction) + " times the pressure the tank gives. Turn it slower or raise the tank pressure.");
    if (in.injector < 12) bad(false, "The flame can start to shake", "The injector loses only " + whole(in.injector) + "% of the chamber pressure. Usual is 15 to 25%, or pressure waves travel back into the pipes.");
    return o;
}
}  // namespace salvus::rocket
