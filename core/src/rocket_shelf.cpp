#include "salvus/shelf.hpp"

#include <algorithm>
#include <cmath>

namespace salvus::rocket {
namespace {
constexpr double kG = 9.80665, kDome = 0.7071;
double tenths(double x) { return std::round(x * 10) / 10; }
double shortest(double d) { return std::ceil(d * kDome * 100) / 100 + 0.02; }

Wall ribbed(double t, double rib = 18) { Wall w; w.t = t; w.build = Build::Ribbed; w.rib = rib; w.ribW = 2.5; w.cell = 150; return w; }
Wall sandwich(double t, double core) { Wall w; w.mat = "cfrp"; w.t = t; w.build = Build::Sandwich; w.core = core; return w; }

Part tank(Fluid f, double d, double L) {
    Part p = make(Kind::Tank, d, f);
    p.L = tenths(std::max(L, d * 0.75)); p.wall = ribbed(3);
    return p;
}
std::function<std::vector<Part>(double)> nose(const char* name, double cargo, double k, double cork = 16) {
    return [=](double d) { Part p = make(Kind::Nose, d); p.name = name; p.L = tenths(d * k); p.wall = sandwich(0.8, 15); p.cork = cork; p.cargo = cargo; return std::vector<Part>{p}; };
}
std::function<std::vector<Part>(double)> capsule(const char* name, double d, double L, double crew, double equip, double chute, double push) {
    return [=](double) {
        Part p = make(Kind::Capsule, d);
        p.name = name; p.d = d; p.L = L; p.wall.t = 3.8; p.crew = crew; p.equip = equip; p.cargo = 200; p.chuteD = chute; p.escapePush = push; p.escapeFuel = push * 2.7;
        return std::vector<Part>{p};
    };
}
std::function<std::vector<Part>(double)> bay(const char* name, double equip, double k, const char* label, Jets jets = {}) {
    return [=](double d) { Part p = make(Kind::Bay, d); p.name = name; p.L = tenths(std::max(0.8, d * k)); p.wall = ribbed(2.5); p.equip = equip; p.label = label; p.jets = jets; return std::vector<Part>{p}; };
}
std::function<std::vector<Part>(double)> separator(const char* name, double L) {
    return [=](double d) { Part p = make(Kind::Separator, d); p.name = name; p.L = L; p.wall = sandwich(1.2, 25); p.cork = 12; return std::vector<Part>{p}; };
}
std::function<void(Part&)> fins(double n, double k) {
    return [=](Part& p) { p.fins = {}; p.fins.n = n; p.fins.root = tenths(std::min(p.d * 0.9 * k, std::max(1.0, p.L))); p.fins.tip = tenths(p.d * 0.4 * k); p.fins.span = tenths(p.d * 0.45 * k); };
}
std::function<void(Part&)> jets(double n, const char* kind, bool down, double fuel) {
    return [=](Part& p) { const double more = p.jets.kind == kind && p.jets.down == down ? p.jets.n : 0; p.jets = {more + n, kind, down, std::max(fuel, more > 0 ? p.jets.fuel + fuel : 0)}; };
}

// Small engines of our own making, worked out by formula, for rockets that no real one in the list is small enough for
struct Own { const char *id, *name, *say; OwnEngine e; };
const Own kOwn[] = {
    {"own-k", "Small kerosene engine", "A simple engine for a small rocket. Several together lift a lot.", {Fluid::Kerosene, true, 80, 14, 240, 2.4, {}}},
    {"own-ks", "Small kerosene space engine", "Light and thrifty. Good for pushing a small satellite the last stretch.", {Fluid::Kerosene, true, 100, 100, 90, 2.5, {}}},
    {"own-ms", "Small methane space engine", "A bit stronger than the small kerosene one, and burns cleaner.", {Fluid::Methane, true, 90, 120, 120, 3.4, {}}},
};
struct Say { const char *id, *say; };
const Say kSay[] = {
    {"sv-b", "Lifts the Salvus rocket off the ground, nine at a time."}, {"sv-s", "Pushes the Salvus ship once it is high up. Also works near the ground."},
    {"be4", "Big and modern. Burns clean methane."}, {"f1", "The giant that sent people to the Moon. Five lifted the Saturn V."}, {"rd191", "Strong and thrifty. One can lift a small rocket."},
    {"rs25", "Flew on the Space Shuttle. Very thrifty, but hydrogen needs huge tanks."}, {"j2", "Pushed the upper parts of the Saturn V. For space only."},
    {"rl10", "Tiny push, but gets a lot out of its fuel. For space only."}, {"rd180", "Two nozzles on one pump. One of them lifted the whole Atlas V."},
    {"rd171", "Four nozzles on one pump. The strongest liquid engine that ever flew."}, {"rs68", "The strongest hydrogen engine. Simple and strong, but heavy."},
    {"rl10b", "Goes further on its fuel than any other engine here. For space only."}, {"rl10a", "Pushed the top of the Atlas V. Very light. For space only."},
    {"rl10a3", "The first engine that ever burned hydrogen in space."}, {"le5b", "From Japan. Pushes the top of the H-IIA rocket. For space only."},
    {"rd120", "A strong kerosene engine for high up. It flew on the Zenit."}, {"rd0110", "Four small nozzles. It has pushed every Soyuz crew the last stretch."}};

Part engines(const std::string& id, double d, double n) {
    Part p = make(Kind::Engines, d);
    p.engine = id;
    for (const Own& o : kOwn) if (id == o.id) { p.engine = "custom"; p.own = o.e; p.name = o.name; }
    const Engine e = engineOf(p);
    if (p.engine != "custom") p.name = e.name.size() > 6 && e.name.compare(e.name.size() - 6, 6, "engine") == 0 ? e.name : e.name + " engine";
    p.L = tenths(clamp(e.len * 0.72, 1, 6)); p.n = n; p.wall = ribbed(3, 25);
    return p;
}
double fallback(Fluid f) { return f == Fluid::Hydrogen ? 5.8 : f == Fluid::Kerosene ? 2.5 : 3.6; }
Engine burning(Fluid f) { Engine e; e.fuel = f; e.mix = fallback(f); return e; }
}  // namespace

const char* name(Shelf s) {
    static const char* n[] = {"Top", "Tanks", "Engines", "Between", "Fins"};
    return n[int(s)];
}

const std::vector<Ware>& shelf() {
    static const std::vector<Ware> all = [] {
        std::vector<Ware> v;
        auto add = [&](Shelf s, std::string id, std::string name, std::string say, std::function<std::vector<Part>(double)> make) -> Ware& {
            Ware i;
            i.shelf = s; i.id = std::move(id); i.name = std::move(name); i.say = std::move(say); i.make = std::move(make);
            v.push_back(std::move(i));
            return v.back();
        };
        add(Shelf::Top, "sat", "Small satellite", "A 500 kg satellite under a pointed cover.", nose("Small satellite", 500, 2, 28));
        add(Shelf::Top, "cargo", "Weather satellite", "1.5 t, about as heavy as a car.", nose("Weather satellite", 1500, 2.2));
        add(Shelf::Top, "heavy", "Big cargo", "8 t of supplies, like two elephants.", nose("Big cargo", 8000, 2.2));
        add(Shelf::Top, "module", "Space station room", "18 t. A whole room for people to live in.", nose("Space station room", 18000, 2.4));
        add(Shelf::Top, "cap2", "Two seat capsule", "Two people, a heat shield and parachutes.", capsule("Two seat capsule", 3.2, 3.3, 2, 2400, 26, 260));
        add(Shelf::Top, "cap4", "Four seat capsule", "Like the one the Salvus crew flies in.", capsule("Four seat capsule", 4.4, 4.6, 4, 5600, 37, 600));
        add(Shelf::Top, "cap7", "Seven seat capsule", "Wide and roomy, and a lot to lift.", capsule("Seven seat capsule", 5.4, 5.2, 7, 8200, 44, 900));
        add(Shelf::Top, "cone", "Empty nose cone", "Nothing inside. It only splits the air.", nose("Empty nose cone", 0, 1.8));

        for (Fluid f : {Fluid::Kerosene, Fluid::Methane, Fluid::Hydrogen}) {
            Ware& i = add(Shelf::Tanks, std::string("pair-") + info(f).id, std::string(info(f).brief) + " and oxygen",
                f == Fluid::Kerosene ? "Two tanks in the right mix. Kerosene is dense, so they stay small." : f == Fluid::Methane ? "Two tanks in the right mix. Methane burns clean." : "Two tanks in the right mix. Hydrogen is so light that its tank gets huge.",
                [f](double d) { return pairOf(burning(f), d, d * d * d * (f == Fluid::Hydrogen ? 900 : 2300)); });
            i.fluid = f; i.pair = true;
        }
        for (Fluid f : {Fluid::Oxygen, Fluid::Kerosene, Fluid::Methane, Fluid::Hydrogen}) for (const auto& [size, k] : {std::pair<const char*, double>{"Short", 0.95}, {"Medium", 2}, {"Long", 4}}) {
            std::string low = info(f).brief;
            low[0] = char(low[0] - 'A' + 'a');
            const double times = k;
            add(Shelf::Tanks, std::string("tank-") + info(f).id + "-" + size[0], std::string(size) + " " + low + " tank",
                f == Fluid::Oxygen ? "There is no air in space, so a rocket brings its own oxygen." : f == Fluid::Kerosene ? "Dense fuel, close to jet fuel." : f == Fluid::Methane ? "Clean fuel, kept very cold." : "The thriftiest fuel. Very light, so it needs lots of room.",
                [f, times](double d) { return std::vector<Part>{tank(f, d, d * times)}; }).fluid = f;
        }
        // Those that lift off the ground first, from small to big, then those for space
        std::vector<std::pair<std::string, std::string>> list;
        for (const Own& o : kOwn) list.push_back({o.id, o.say});
        for (const Engine& e : engines()) { std::string say = e.note; for (const Say& s : kSay) if (e.id == s.id) say = s.say; list.push_back({e.id, say}); }
        auto order = [](const std::string& id) { const Engine e = engineOf(engines(id, 3, 1)); return (spaceOnly(e) ? 1e9 : 0) + e.vac; };
        std::stable_sort(list.begin(), list.end(), [&](const auto& a, const auto& b) { return order(a.first) < order(b.first); });
        for (const auto& [id, say] : list) {
            const std::string which = id;
            std::string shown = engines(id, 3, 1).name;
            if (const Engine e = engineOf(engines(id, 3, 1)); e.id != "custom") shown = e.name;
            Ware& i = add(Shelf::Engines, "eng-" + id, shown, say, [which](double d) { return std::vector<Part>{engines(which, d, 1)}; });
            i.engine = id;
        }
        add(Shelf::Between, "sep-s", "Short separator", "Splits the rocket in two, so the empty bottom can fall away.", separator("Stage separator", 2));
        add(Shelf::Between, "sep-m", "Long separator", "The same, with more room for the engine above it.", separator("Long separator", 4.5));
        add(Shelf::Between, "ring", "Hollow ring", "An empty spacer. Makes the rocket longer, or joins two widths.", [](double d) { Part p = make(Kind::Ring, d); p.name = "Hollow ring"; p.L = tenths(d * 0.5); p.wall = ribbed(3); return std::vector<Part>{p}; });
        add(Shelf::Between, "brain", "Computer bay", "Computers, radios and batteries. 600 kg.", bay("Computer bay", 600, 0.3, "Computers, radios, batteries"));
        add(Shelf::Between, "thr", "Thruster bay", "Eight small rockets around the hull that turn it, and their fuel.", bay("Thruster bay", 150, 0.35, "Valves and controls for the thrusters", {8, "r4d", false, 300}));
        add(Shelf::Between, "store", "Cargo bay", "3 t of extra cargo in the middle of the rocket.", bay("Cargo bay", 3000, 0.8, "Extra cargo"));
        auto on = [&](const char* id, const char* name, const char* say, std::function<void(Part&)> f) { add(Shelf::AddOns, id, name, say, {}).attach = std::move(f); };
        on("fin-s", "Three small fins", "Like the feathers on an arrow. They keep it pointing forward.", fins(3, 0.7));
        on("fin-m", "Four fins", "More grip on the air, and some more weight.", fins(4, 1));
        on("fin-l", "Four huge fins", "Very steady and very heavy.", fins(4, 1.8));
        on("fin-8", "Eight fins", "Because you can.", fins(8, 1));
        on("jet-4", "Four steering thrusters", "Small rockets on the side that turn it, even with the engines off.", jets(4, "r4d", false, 100));
        on("jet-d", "Four push thrusters", "Small rockets that point down and help the engines a little.", jets(4, "ar40", true, 1200));
        return v;
    }();
    return all;
}
const Ware* item(const std::string& id) { for (const Ware& i : shelf()) if (i.id == id) return &i; return nullptr; }
Shelf shelfOf(const Part& p) { return p.kind == Kind::Capsule || p.kind == Kind::Nose ? Shelf::Top : p.kind == Kind::Tank ? Shelf::Tanks : p.kind == Kind::Engines ? Shelf::Engines : Shelf::Between; }
bool takes(const Part& p) { return p.kind != Kind::Capsule && p.kind != Kind::Nose; }
bool spaceOnly(const Engine& e) { return e.space || e.sea < 0.55 * e.vac; }
Engine engineOf(const Ware& i) { return i.engine.empty() ? Engine{} : engineOf(engines(i.engine, 3, 1)); }

std::string itemOf(const Part& p) {
    if (p.kind == Kind::Engines) {
        if (p.engine != "custom") return "eng-" + p.engine;
        for (const Own& o : kOwn) if (p.own == o.e) return std::string("eng-") + o.id;
        return "";
    }
    if (p.kind == Kind::Tank) { const double k = p.L / p.d; return std::string("tank-") + info(p.fluid).id + (k < 1.5 ? "-S" : k < 3 ? "-M" : "-L"); }
    static const std::vector<std::pair<std::string, std::string>> names = [] {
        std::vector<std::pair<std::string, std::string>> v;
        for (const Ware& i : shelf()) if (i.make && (i.shelf == Shelf::Top || i.shelf == Shelf::Between)) v.push_back({i.make(3)[0].name, i.id});
        return v;
    }();
    for (const auto& [name, id] : names) if (name == p.name) return id;
    return p.kind == Kind::Separator ? "sep-s" : p.kind == Kind::Ring ? "ring" : "";
}

std::vector<Part> pairOf(const Engine& e, double d, double kg) {
    Rocket r;
    r.parts = {tank(e.fuel, d, 0), tank(Fluid::Oxygen, d, 0)};
    fillTo(r, 0, kg / (1 + e.mix)); fillTo(r, 1, kg * e.mix / (1 + e.mix));
    return r.parts;
}
void refuel(Rocket& r, int stage, const Engine& e) {
    const Report R = analyze(r);
    double kg = 0;
    std::vector<size_t> fuel, ox;
    for (size_t i = 0; i < r.parts.size(); ++i) if (R.parts[i].stage == stage && r.parts[i].kind == Kind::Tank) { kg += R.parts[i].prop; (r.parts[i].fluid == Fluid::Oxygen ? ox : fuel).push_back(i); }
    for (size_t i : fuel) { Part& p = r.parts[i]; if (p.name == std::string(info(p.fluid).brief) + " tank") p.name = std::string(info(e.fuel).brief) + " tank"; p.fluid = e.fuel; p.foam = e.fuel == Fluid::Hydrogen; }
    if (fuel.size() != 1 || ox.size() != 1 || kg < 1) return;
    fillTo(r, fuel[0], kg / (1 + e.mix)); fillTo(r, ox[0], kg * e.mix / (1 + e.mix));
}

void settle(Rocket& r, bool walls) {
    for (size_t i = 0; i < r.parts.size(); ++i) {
        Part& p = r.parts[i];
        if (p.kind == Kind::Tank && p.L < p.d * kDome) p.L = shortest(p.d);
        if (p.kind == Kind::Separator && i && r.parts[i - 1].kind == Kind::Engines) {
            const double need = engineOf(r.parts[i - 1]).len - r.parts[i - 1].L * 0.35;
            if (p.L < need) p.L = std::ceil(need * 10) / 10 + 0.3;
        }
    }
    if (!walls || r.parts.empty()) return;
    r = lightest(r);
    for (int k = 0; k < 6; ++k) {                                // cork where the air would cook it
        const Report R = analyze(r);
        bool more = false;
        for (size_t i = 0; i < r.parts.size(); ++i) for (const Check& c : R.parts[i].checks) if (c.what == Check::Heat && c.ratio < 1 && r.parts[i].cork < 56) { r.parts[i].cork += 4; more = true; }
        if (!more) break;
    }
}

// ---- Guided building ----------------------------------------------------------------------------

Suggestion suggest(const Wish& wish) {
    struct Goal { const char* top; double d; const char *upper, *lower; };
    static const Goal goals[] = {{"sat", 2, "own-ks", "own-k"}, {"cargo", 2.5, "own-ks", "rd191"}, {"heavy", 3.8, "sv-s", "sv-b"}, {"module", 5.4, "j2", "sv-b"},
                                 {"cap2", 3.2, "own-ms", "sv-b"}, {"cap4", 4.4, "sv-s", "sv-b"}, {"cap7", 5.4, "j2", "sv-b"}, {"cone", 2, "own-ks", "own-k"}};
    Suggestion out;
    Wish& w = out.wish = wish;
    const Goal* goal = &goals[1];
    for (const Goal& g : goals) if (w.top == g.top) goal = &g;
    w.top = goal->top;
    if (w.d <= 0) w.d = goal->d;
    if (w.upper.empty()) w.upper = goal->upper;
    if (w.lower.empty()) w.lower = goal->lower;
    if (w.metal.empty()) w.metal = "2219";
    const Part top = item(w.top)->make(w.d)[0];
    const Engine up = engineOf(engines(w.upper, w.d, 1)), low = engineOf(engines(w.lower, w.d, 1));
    Rocket alone;
    alone.parts = {top};
    const double topKg = analyze(alone).mass;
    if (w.nUpper <= 0) w.nUpper = clamp(std::round(topKg * 3.6 * kG * 0.62 / up.vac), 1, 9);
    if (w.upperFuel <= 0) w.upperFuel = clamp(w.nUpper * up.vac / (kG * 0.72) - topKg * 1.25, topKg * 1.1, topKg * 6);
    const double upDry = topKg * 1.03 + w.upperFuel * (up.fuel == Fluid::Hydrogen ? 0.16 : 0.085) + w.nUpper * up.mass * 1.2 + 150;
    const double gain = up.isp * kG * std::log((upDry + w.upperFuel) / upDry), above = upDry + w.upperFuel;
    const bool fuelIsOurs = w.lowerFuel <= 0, countIsOurs = w.nLower <= 0;
    double extra = 0;
    auto build = [&] {
        if (fuelIsOurs) {
            const double k = std::exp(std::max(1200.0, 9250 + extra - gain) / (low.isp * 0.97 * kG)), e = low.fuel == Fluid::Hydrogen ? 0.13 : 0.085;
            w.lowerFuel = std::min(6e6, (k - 1) * above / std::max(0.03, 1 - e * (k - 1)));
        }
        if (countIsOurs) w.nLower = clamp(std::ceil(1.3 * (above + w.lowerFuel * 1.09) * kG / std::max(low.sea, 1.0) - 0.12), 1, 60);
        Rocket& r = out.rocket;
        r = {};
        r.plan.gMax = top.kind == Kind::Capsule ? 4 : 5;
        const std::vector<Part> a = pairOf(up, w.d, w.upperFuel), b = pairOf(low, w.d, w.lowerFuel);
        r.parts = {top, a[0], a[1], engines(w.upper, w.d, w.nUpper), item("sep-s")->make(w.d)[0], b[0], b[1], engines(w.lower, w.d, w.nLower)};
        static const char* ids[] = {"top", "uf", "uo", "ue", "sep", "bf", "bo", "be"};
        for (size_t i = 0; i < 8; ++i) {
            r.parts[i].id = ids[i];
            if (r.parts[i].kind == Kind::Tank || r.parts[i].kind == Kind::Engines) r.parts[i].wall.mat = w.metal;
        }
        settle(r, true);
        out.report = analyze(r);
    };
    build();
    if (fuelIsOurs) for (int i = 0; i < 7; ++i) {                // until a few percent of the upper fuel is left over
        const Report& R = out.report;
        if (R.climb.ok && R.breaks < 0) {
            const double room = R.climb.left / std::max(1.0, R.stages[1].use);
            if (room > 0.1 && i < 5) extra -= 350 * std::min(2.0, room * 4); else if (room < 0.025) extra += 150; else break;
        } else extra += 450;
        build();
    }
    for (const char* f : {"fin-s", "fin-m"}) if (out.report.steer < 1.5) {        // thin rockets with one engine need feathers
        Part& bay = out.rocket.parts.back();
        item(f)->attach(bay);
        settle(out.rocket, true);
        out.report = analyze(out.rocket);
    }
    return out;
}

}  // namespace salvus::rocket
