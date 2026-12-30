// Real rocket stages with a published empty weight. Sizes, fuel, metals, tank pressures and engines are the real
// ones as far as they are known; the walls are what the builder finds. `salvus_cli weights` shows the comparison.
//
// `tuned` marks the stages that were looked at while the weight formulas were written. The others were chosen
// before that work, and their results were only read afterwards.
#include "salvus/rocket.hpp"

namespace salvus::rocket {
namespace {
Wall ribbed(const char* mat) { Wall w; w.mat = mat; w.t = 3; w.build = Build::Ribbed; w.rib = 18; w.ribW = 4; return w; }
Wall plain(const char* mat, double t) { Wall w; w.mat = mat; w.t = t; return w; }
Wall sandwich() { Wall w; w.mat = "cfrp"; w.t = 1; w.build = Build::Sandwich; w.core = 25; return w; }

// Atlas and Centaur get a new steering plan from the winds measured on launch day, so only what changed since then loads them. The amount is our estimate.
constexpr double kSteered = 25;        // m/s

struct Stack {
    Rocket r;
    std::vector<double> kg;
    Stack(const char* name, double gMax, double sf) { r.name = name; r.plan.orbit = 185; r.plan.gMax = gMax; r.plan.qMax = 50; r.plan.sf = sf; }
    Part& add(Kind k, const char* name, double d, double L, Wall w) {
        Part p = make(k, d);
        p.d = d; p.L = L; p.name = name; p.wall = std::move(w); p.cork = 0; p.equip = p.cargo = 0; p.id = "p" + std::to_string(r.parts.size() + 1);
        r.parts.push_back(p); kg.push_back(0);
        return r.parts.back();
    }
    void nose(double d, double L, double cargo, Wall w = sandwich()) { Part& p = add(Kind::Nose, "Everything above", d, L, std::move(w)); p.cargo = cargo; p.cork = 4; }
    void bay(double d, double equip, Wall w) { add(Kind::Bay, "Equipment ring", d, 0.6, std::move(w)).equip = equip; }
    void tank(Fluid f, double d, double load, double bar, Wall w, bool share = false) {
        const std::string n = std::string(info(f).brief) + " tank";
        Part& p = add(Kind::Tank, n.c_str(), d, d * 2, std::move(w));
        p.fluid = f; p.fill = 100; p.p = bar; p.foam = f == Fluid::Hydrogen; p.share = share; kg.back() = load;
    }
    void ring(double d, double L, Wall w) { add(Kind::Ring, "Between the tanks", d, L, std::move(w)); }
    void engines(const char* id, double n, double d, double L, Wall w) { Part& p = add(Kind::Engines, "Engines", d, L, std::move(w)); p.engine = id; p.n = n; }
    void split(double d, double L, Wall w) { add(Kind::Separator, "Interstage", d, L, std::move(w)); }
    // Something strong enough to lift the stage we want to look at. Its own weight is not compared with anything.
    void carrier(double d, double propellant, const char* engine, double n) {
        split(d, 4, ribbed("2219"));
        tank(Fluid::Oxygen, d, propellant * 0.72, 3, ribbed("2219")); ring(d, 1.5, ribbed("2219")); tank(Fluid::Kerosene, d, propellant * 0.28, 3, ribbed("2219"));
        engines(engine, n, d, 4, ribbed("2219"));
    }
    Rocket done() {
        for (int k = 0; k < 3; ++k) for (size_t i = 0; i < kg.size(); ++i) if (kg[i] > 0) fillTo(r, i, kg[i]);
        return lightest(r);
    }
};

std::vector<RealStage> build() {
    std::vector<RealStage> v;
    const Fluid ox = Fluid::Oxygen, rp = Fluid::Kerosene, lh = Fluid::Hydrogen;
    {   // Apollo 11, AS-506 flight evaluation report. The interstages count with the stage below
        const Rocket r = lightest(ready("saturn"));
        const char* s = "Saturn V flight evaluation report, AS-506";
        v.push_back({"Saturn V first stage (S-IC)", r, 1, {}, 136131, 136131, 137000, true, s});
        v.push_back({"Saturn V second stage (S-II)", r, 2, {}, 40037, 40037, 40098, true, s});
        v.push_back({"Saturn V third stage (S-IVB)", r, 3, {1}, 11363, 11363, 11383, true, s});
    }
    {   // Centaur D-1T weights: NTRS 19740023233, table 2-2. Here on an Atlas V like carrier
        Stack s("Centaur D-1T", 5, 1.25);
        s.r.plan.wind = kSteered;
        s.nose(4.2, 9, 6000); s.bay(3.05, 0, ribbed("2219"));
        s.tank(lh, 3.05, 2270, 1.8, plain("301efh", 0.4), true); s.tank(ox, 3.05, 11340, 2.4, plain("301efh", 0.4));
        s.engines("rl10a3", 2, 3.05, 1, ribbed("2219")); s.carrier(3.05, 120000, "rd191", 1);
        v.push_back({"Centaur D-1T", s.done(), 2, {}, 1827, 1827, 1827, true, "NTRS 19740023233"});
    }
    {   // Atlas Launch System Mission Planner's Guide, Atlas V addendum
        Stack s("Atlas V 401", 5, 1.25);
        s.r.plan.wind = kSteered;
        s.nose(4.2, 12, 9000, ribbed("2219")); s.bay(3.05, 0, ribbed("2219"));
        s.tank(lh, 3.05, 20830 / 6.5, 1.8, plain("301efh", 0.4), true); s.tank(ox, 3.05, 20830 * 5.5 / 6.5, 2.4, plain("301efh", 0.4));
        s.engines("rl10a", 1, 3.05, 1, ribbed("2219")); s.split(3.81, 4.8, sandwich());
        s.tank(ox, 3.81, 284089 * 2.72 / 3.72, 3, ribbed("2219")); s.ring(3.81, 2.7, ribbed("2219")); s.tank(rp, 3.81, 284089 / 3.72, 3, ribbed("2219"));
        s.engines("rd180", 1, 3.81, 3, ribbed("2219"));
        const Rocket r = s.done();
        v.push_back({"Atlas V first stage", r, 1, {5}, 20743, 20743, 21173, true, "Atlas V mission planner's guide"});
        v.push_back({"Atlas V Centaur, one engine", r, 2, {}, 1914, 1914, 2316, true, "Atlas V mission planner's guide"});
    }
    {   // AIAA vehicle guide and spaceflight101
        Stack s("Delta IV Medium", 5, 1.25);
        s.nose(4, 11.7, 7000); s.bay(4, 0, ribbed("2219"));
        s.tank(lh, 4, 21320 / 6.88, 2.5, ribbed("2219")); s.ring(3.2, 1, sandwich()); s.tank(ox, 3.2, 21320 * 5.88 / 6.88, 3, plain("2219", 2));
        s.engines("rl10b", 1, 3.2, 1, ribbed("2219")); s.split(5.13, 5, sandwich());
        s.tank(ox, 5.13, 199640 * 6 / 7.0, 3, ribbed("2219")); s.r.parts.back().foam = true; s.ring(5.13, 4, sandwich()); s.tank(lh, 5.13, 199640 / 7.0, 2.5, ribbed("2219"));
        s.engines("rs68", 1, 5.13, 4, ribbed("2219"));
        const Rocket r = s.done();
        v.push_back({"Delta IV first stage", r, 1, {}, 26760, 26400, 26760, true, "AIAA vehicle guide; spaceflight101"});
        v.push_back({"Delta IV upper stage, 4 m", r, 2, {}, 2850, 2850, 2850, true, "Delta IV planners guide"});
    }
    {
        Stack s("Antares 230", 6, 1.4);
        s.nose(3.9, 13, 36000);
        s.tank(ox, 3.9, 177260, 3, ribbed("amg6")); s.ring(3.9, 2, ribbed("amg6")); s.tank(rp, 3.9, 64740, 3, ribbed("amg6")); s.engines("rd191", 2, 3.9, 3, ribbed("amg6"));
        v.push_back({"Antares 230 first stage", s.done(), 1, {}, 20600, 18700, 20600, true, "spaceflight101"});
    }
    {
        Stack s("Angara 1.2", 6, 1.4);
        s.nose(2.9, 16, 30000);
        s.tank(ox, 2.9, 128000 * 2.63 / 3.63, 3, ribbed("amg6")); s.ring(2.9, 2, ribbed("amg6")); s.tank(rp, 2.9, 128000 / 3.63, 3, ribbed("amg6")); s.engines("rd191", 1, 2.9, 3, ribbed("amg6"));
        v.push_back({"Angara 1.2 first stage", s.done(), 1, {}, 9800, 9668, 10000, true, "AIAA vehicle guide; spaceflight101"});
    }
    {   // Second stage: spaceflight101 8.3 t, russianspaceweb.com 8.9 t. The RD-8 steering engine rides as equipment, 380 kg
        Stack s("Zenit", 6, 1.4);
        s.nose(3.9, 12, 26000); s.bay(3.9, 380, ribbed("amg6"));
        s.tank(ox, 3.9, 58908, 3, ribbed("amg6")); s.ring(3.9, 1, ribbed("amg6")); s.tank(rp, 3.9, 22832, 3, ribbed("amg6"));
        s.engines("rd120", 1, 3.9, 2, ribbed("amg6")); s.split(3.9, 3, ribbed("amg6"));
        s.tank(ox, 3.9, 236567, 3, ribbed("amg6")); s.ring(3.9, 2, ribbed("amg6")); s.tank(rp, 3.9, 90219, 3, ribbed("amg6")); s.engines("rd171", 1, 3.9, 3.7, ribbed("amg6"));
        const Rocket r = s.done();
        v.push_back({"Zenit first stage", r, 1, {}, 27564, 27564, 29000, true, "spaceflight101"});
        v.push_back({"Zenit second stage", r, 2, {}, 8600, 8307, 8900, false, "spaceflight101; russianspaceweb.com"});
    }
    {
        Stack s("Delta IV Heavy upper stage", 5, 1.25);
        s.nose(5, 14, 20000); s.bay(5, 0, ribbed("2219"));
        s.tank(lh, 5, 27200 / 6.88, 2.5, ribbed("2219")); s.ring(3.2, 1, sandwich()); s.tank(ox, 3.2, 27200 * 5.88 / 6.88, 3, plain("2219", 2));
        s.engines("rl10b", 1, 3.2, 1, ribbed("2219")); s.carrier(5, 300000, "rd171", 1);
        v.push_back({"Delta IV upper stage, 5 m", s.done(), 2, {}, 3490, 3490, 3490, false, "AIAA vehicle guide"});
    }
    {
        Stack s("Soyuz third stage", 5, 1.4);
        s.nose(2.66, 9, 7200); s.bay(2.66, 0, ribbed("amg6"));
        s.tank(rp, 2.66, 7150, 3, ribbed("amg6")); s.ring(2.66, 0.5, ribbed("amg6")); s.tank(ox, 2.66, 15730, 3, ribbed("amg6"));
        s.engines("rd0110", 1, 2.66, 1.5, ribbed("amg6")); s.carrier(2.95, 100000, "rd191", 1);
        v.push_back({"Soyuz third stage (Block I)", s.done(), 2, {}, 2410, 2355, 2710, false, "spaceflight101; russianspaceweb.com"});
    }
    {
        Stack s("H-IIA second stage", 4, 1.25);
        s.nose(4.07, 12, 10000); s.bay(4, 0, ribbed("2219"));
        s.tank(lh, 4, 16600 / 6.0, 2.5, ribbed("2219")); s.ring(4, 1, ribbed("2219")); s.tank(ox, 4, 16600 * 5 / 6.0, 3, ribbed("2219"));
        s.engines("le5b", 1, 4, 1, ribbed("2219")); s.carrier(4, 200000, "rd180", 1);
        v.push_back({"H-IIA second stage", s.done(), 2, {}, 3000, 3000, 3000, false, "AIAA vehicle guide"});
    }
    {   // Its computers sat in a ring of their own, so none are counted here
        Stack s("Saturn I second stage", 5, 1.4);
        s.nose(5.49, 14, 17000); s.bay(5.49, 0, ribbed("7075"));
        s.tank(lh, 5.49, 45359 / 6.0, 2.14, ribbed("2014"), true); s.tank(ox, 5.49, 45359 * 5 / 6.0, 2.83, ribbed("2014"));
        s.engines("rl10a3", 6, 5.49, 1.5, ribbed("7075")); s.carrier(6.5, 400000, "f1", 1);
        v.push_back({"Saturn I second stage (S-IV)", s.done(), 2, {1}, 5217, 5217, 5217, false, "en.wikipedia.org/wiki/S-IV"});
    }
    return v;
}
}  // namespace

const std::vector<RealStage>& realStages() { static const std::vector<RealStage> all = build(); return all; }

double emptyWeight(const RealStage& s, const Report& R) {
    double kg = 0;
    for (size_t i = 0; i < R.parts.size(); ++i) if (R.parts[i].stage == s.stage && s.rocket.parts[i].kind != Kind::Nose && std::find(s.without.begin(), s.without.end(), int(i)) == s.without.end()) kg += R.parts[i].dry - R.parts[i].cargo;
    return kg;
}
}  // namespace salvus::rocket
