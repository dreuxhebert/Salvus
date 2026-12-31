// What a rocket can be made of, the parts themselves, and the file a design is kept in.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include "salvus/rocket.hpp"

namespace salvus::rocket {
Rocket realReady(const std::string& id);               // rocket_real.cpp

// ---- Materials ---------------------------------------------------------------------------------
// Sources: NIST IR 3979, MakeItFrom, ASTM STP 46981S (301), NCAMP CAM-RP-2009-015 (carbon fibre), Special Metals (718),
// welds of 2219 from J. Mater. Eng. Perform. 10.1007/s11665-014-1013-9 and of 2195 from NASA 20020015869.
// Our estimates: every guaranteed strength but that of 2219, 301's bending point, welds of steel, titanium and nickel.
const std::vector<Material>& materials() {
    static const std::vector<Material> all = [] {
        std::vector<Material> v;
        auto add = [&](const char* id, const char* name, const char* kind, double rho, double E, double nu, double y, double u, double yc, double uc,
                       double minY, double minU, double tmax, double cp, unsigned color, const char* use) -> Material& {
            Material m;
            m.id = id; m.name = name; m.kind = kind; m.rho = rho; m.E = E; m.nu = nu; m.y = y; m.u = u; m.yc = yc; m.uc = uc;
            m.minY = minY; m.minU = minU; m.tmax = tmax; m.cp = cp; m.color = color; m.use = use;
            v.push_back(m);
            return v.back();
        };
        auto welds = [](Material& m, double sw, double sc, double aw, double ac) { m.stir[0] = sw; m.stir[1] = sc; m.arc[0] = aw; m.arc[1] = ac; };
        add("304l", "Stainless 304L, soft", "Steel", 7800, 200, 0.28, 193, 586, 241, 1340, 170, 485, 540, 480, 0xc9ccd0, "Cheap, tough and heat proof, but it bends early, so walls get thick.");
        welds(add("304lcr", "Stainless 304L, cold rolled", "Steel", 7800, 200, 0.28, 870, 1160, 0, 0, 780, 1040, 540, 480, 0xb9bec5, "The same steel hardened by rolling. Welding softens it again."), 0.51, 0.51, 0.51, 0.51);
        welds(add("301efh", "Stainless 301, extra full hard", "Steel", 7900, 195, 0.28, 1380, 1586, 1380, 2158, 1260, 1450, 540, 500, 0xd6d9dc, "The steel of the Atlas and Centaur balloon tanks. Rolled paper thin and kept stiff by pressure."), 0.52, 0.89, 0.52, 0.89);
        welds(add("2219", "Aluminium 2219-T87", "Aluminium", 2840, 73, 0.33, 386, 472, 463, 583, 352, 434, 230, 870, 0xdfe3e6, "The classic tank metal. The Saturn V tanks were made of it. Easy to weld."), 0.75, 0.75, 0.56, 0.59);
        welds(add("2014", "Aluminium 2014-T6", "Aluminium", 2800, 72.4, 0.33, 414, 483, 483, 579, 407, 462, 180, 880, 0xd9dde0, "Stronger than 2219 but harder to weld. The upper stages of the Saturn V were made of it."), 0.65, 0.65, 0.55, 0.55);
        welds(add("amg6", "Aluminium AMg6", "Aluminium", 2640, 71, 0.33, 285, 375, 0, 0, 285, 375, 200, 900, 0xdde2e4, "Soft but welds almost without loss. Most Russian and Ukrainian rockets are made of it."), 0.95, 0.95, 0.90, 0.90);
        welds(add("alli", "Aluminium-lithium 2195", "Aluminium", 2700, 76, 0.33, 607, 640, 712, 782, 503, 524, 210, 900, 0xe8ebed, "The lightest metal tanks. Used on the last Shuttle tanks. Harder to weld."), 0.70, 0.70, 0.55, 0.55);
        add("7075", "Aluminium 7075-T6", "Aluminium", 2810, 70, 0.33, 480, 560, 0, 0, 462, 524, 200, 870, 0xd3d8dc, "Strong rings and frames held with rivets and bolts. It cracks when welded, so it cannot be a tank.").welds = false;
        Material& c = add("cfrp", "Carbon fibre IM7/8552", "Composite", 1580, 56, 0.31, 407, 407, 0, 0, 366, 366, 121, 900, 0x3a3d42, "Very light. Hates heat and hidden damage, so it is rated as if it already had a hole in it.");
        c.squash = 338; c.factor = 1.5;
        welds(add("ti64", "Titanium 6Al-4V", "Titanium", 4400, 110, 0.32, 910, 1000, 0, 0, 869, 924, 330, 560, 0xa9a59f, "Strong and fairly light, with good heat limits. Costly and slow to work."), 0.9, 0.9, 0.9, 0.9);
        welds(add("in718", "Inconel 718", "Nickel", 8190, 200, 0.29, 1100, 1375, 0, 0, 1034, 1241, 650, 435, 0xb8ab9b, "Holds its strength when red hot. Meant for engines and hot edges, too heavy for walls."), 0.85, 0.85, 0.85, 0.85);
        Material& n = add("made-cnt", "Nanotube weave", "Made up", 1500, 300, 0.3, 3000, 3500, 0, 0, 0, 0, 400, 900, 0x6b5a9a, "Nobody can make this in this size today. Any rocket using it is marked as made up.");
        n.made = true; welds(n, 0.8, 0.8, 0.8, 0.8);
        return v;
    }();
    return all;
}
// NASA TPSX for LI-900 and Avcoat. The wear, and everything about PICA but its limits, are estimates.
const std::vector<Shield>& shields() {
    static const std::vector<Shield> all{
        {"pica", "Carbon ablator PICA", 274, 0.35, 1400, 2700, false, 6e7, 523, "Chars and slowly wears away, carrying the heat off."},
        {"avcoat", "Avcoat", 529, 0.242, 1610, 2400, false, 3e7, 523, "The Apollo heat shield. Heavier, and wears away."},
        {"li900", "Silica tile LI-900", 144, 0.10, 1000, 1590, true, 0, 450, "The Shuttle's tiles. Reusable up to 1,317 °C, but brittle."}};
    return all;
}
const FluidInfo& info(Fluid f) {
    static const FluidInfo all[] = {
        {"lox", "Liquid oxygen", "Oxygen", 1141, 90, 0x7fb4e6},
        {"ch4", "Liquid methane", "Methane", 422, 111, 0xc79be0},
        {"rp1", "Kerosene", "Kerosene", 810, 289, 0xe0a35c},
        {"lh2", "Liquid hydrogen", "Hydrogen", 70.85, 20, 0x8fd8c2}};
    return all[int(f)];
}
const std::vector<Engine>& engines() {
    static const std::vector<Engine> all = [] {
        std::vector<Engine> v;
        auto add = [&](const char* id, const char* name, Fluid f, double vac, double sea, double isp, double mass, double mix, double ratio, double d, double len, double least, double tilt, bool space, const char* url, const char* note) {
            Engine e;
            e.id = id; e.name = name; e.fuel = f; e.vac = vac; e.sea = sea; e.isp = isp; e.mass = mass; e.mix = mix; e.ratio = ratio; e.d = d; e.len = len; e.least = least; e.tilt = tilt; e.space = space; e.url = url; e.note = note;
            v.push_back(e);
        };
        const char* ours = "The engine Salvus flies today. Its weight is our estimate.", *real = "A real engine. Its numbers are published.";
        add("sv-b", "Salvus booster engine", Fluid::Methane, 1350000, 1220000, 345, 1150, 3.6, 35, 1.3, 3.1, 0.4, 8, false, "", ours);
        add("sv-s", "Salvus ship engine", Fluid::Methane, 400000, 330000, 365, 480, 3.6, 60, 1.1, 2.4, 0.4, 14, false, "", ours);
        add("be4", "BE-4", Fluid::Methane, 2650000, 2460000, 340, 5400, 3.6, 28, 1.9, 3.8, 0.4, 5, false, "https://en.wikipedia.org/wiki/BE-4", "A real engine. Its push in space, mixture and size are partly our estimate.");
        add("f1", "F-1", Fluid::Kerosene, 7770000, 6770000, 304, 8400, 2.27, 16, 3.7, 5.6, 1, 6, false, "https://en.wikipedia.org/wiki/Rocketdyne_F-1", "Five of these lifted the Saturn V to the Moon.");
        add("rd191", "RD-191", Fluid::Kerosene, 2090000, 1920000, 337, 2290, 2.6, 37, 1.45, 4, 0.3, 8, false, "https://en.wikipedia.org/wiki/RD-191", real);
        add("rs25", "RS-25", Fluid::Hydrogen, 2279000, 1860000, 452.3, 3177, 6.03, 69, 2.4, 4.3, 0.67, 10, false, "https://en.wikipedia.org/wiki/RS-25", "The Space Shuttle's main engine.");
        add("j2", "J-2", Fluid::Hydrogen, 1033100, 486200, 421, 1788, 5.5, 27.5, 2.1, 3.4, 0.8, 7, true, "https://en.wikipedia.org/wiki/Rocketdyne_J-2", "The upper engines of the Saturn V. Only for high up.");
        add("rl10", "RL10C-1", Fluid::Hydrogen, 101500, 0, 449.7, 190, 5.5, 130, 1.45, 2.2, 0.5, 4, true, "https://en.wikipedia.org/wiki/RL10", "Small and very efficient. It only works in space.");
        const char* late = "A real engine for the upper stages. Its numbers are published.";
        add("rd180", "RD-180", Fluid::Kerosene, 4152000, 3827000, 337.8, 5480, 2.72, 36.4, 3.1, 3.6, 0.47, 8, false, "https://en.wikipedia.org/wiki/RD-180", "Two chambers on one pump. The size is that of the pair.");
        add("rd171", "RD-171", Fluid::Kerosene, 7887000, 7257000, 337, 9500, 2.63, 36.9, 3.4, 4, 0.5, 6, false, "https://en.wikipedia.org/wiki/RD-170", "Four chambers on one pump, the strongest liquid engine ever flown.");
        add("rs68", "RS-68", Fluid::Hydrogen, 3370000, 2950000, 410, 6600, 6, 21.5, 2.43, 5.2, 0.57, 6, false, "https://en.wikipedia.org/wiki/RS-68", "Simple and strong, but heavy for its push.");
        add("rl10b", "RL10B-2", Fluid::Hydrogen, 110100, 0, 465.5, 301, 5.88, 285, 2.15, 4.15, 0.5, 4, true, "https://en.wikipedia.org/wiki/RL10", late);
        add("rl10a", "RL10A-4-2", Fluid::Hydrogen, 99200, 0, 450.5, 168, 5.5, 84, 1.17, 2.3, 0.5, 4, true, "https://en.wikipedia.org/wiki/RL10", late);
        add("rl10a3", "RL10A-3", Fluid::Hydrogen, 66700, 0, 444, 131, 5, 57, 1, 1.78, 0.5, 4, true, "https://en.wikipedia.org/wiki/RL10", "The first engine ever to burn hydrogen in space.");
        add("le5b", "LE-5B", Fluid::Hydrogen, 137000, 0, 447, 269, 5, 110, 1.7, 2.8, 0.6, 3.5, true, "https://en.wikipedia.org/wiki/LE-5", late);
        add("rd120", "RD-120", Fluid::Kerosene, 833000, 0, 350, 1125, 2.6, 106, 1.95, 3.87, 0.78, 6, true, "https://en.wikipedia.org/wiki/RD-120", late);
        add("rd0110", "RD-0110", Fluid::Kerosene, 297900, 0, 326, 408, 2.2, 82, 2.24, 1.58, 0.9, 6, true, "https://en.wikipedia.org/wiki/RD-0110", "Four chambers on one pump. It has lifted every Soyuz crew for the last stretch.");
        for (Engine& e : v) if (e.id == "rd180") e.chambers = 2; else if (e.id == "rd171" || e.id == "rd0110") e.chambers = 4;
        return v;
    }();
    return all;
}
// L3Harris (Aerojet Rocketdyne) data sheet for bipropellant engines, 2025, and satcatalog for the MR-107S.
const std::vector<Thruster>& thrusters() {
    static const std::vector<Thruster> all{
        {"r1e", "R-1E, 111 N", 111, 280, 2.0, 0.11, 0.31, "The Shuttle's smallest thruster. Pushes like an 11 kg weight."},
        {"mr107", "MR-107, 275 N", 275, 232, 1.01, 0.07, 0.22, "Burns one liquid only, so it is light and simple."},
        {"r4d", "R-4D, 490 N", 490, 315, 4.3, 0.38, 0.74, "Steered the Apollo spacecraft."},
        {"r40b", "R-40B, 4 kN", 4003, 296, 15.9, 0.40, 0.71, "The kind that turned the Space Shuttle."},
        {"ar40", "AR-40, 27 kN", 26689, 316, 130.6, 1.17, 1.98, "A small engine more than a thruster."}};
    return all;
}
const Material& materialOf(const Rocket& r, const std::string& id) {
    for (const Material& m : materials()) if (m.id == id) return m;
    for (const Material& m : r.own) if (m.id == id) return m;
    for (const Material& m : materials()) if (m.id == "2219") return m;
    return materials()[0];
}
const Thruster& thrusterOf(const Part& p) {
    for (const Thruster& t : thrusters()) if (p.jets.kind == t.id) return t;
    return thrusters()[2];
}

// ---- Parts -------------------------------------------------------------------------------------

const char* name(Kind k) {
    static const char* n[] = {"Crew capsule", "Cargo nose", "Equipment bay", "Tank", "Structural ring", "Stage separator", "Engine bay"};
    return n[int(k)];
}
namespace {
const char* const kKinds[] = {"capsule", "nose", "bay", "tank", "ring", "sep", "engines"};
const char* const kBuilds[] = {"smooth", "isogrid", "sandwich"};
const char* const kWelds[] = {"lands", "fsw", "tig"};
}  // namespace

Part make(Kind k, double d, Fluid fluid) {
    Part p;
    p.kind = k; p.d = d; p.name = name(k);
    auto ribbed = [](double t, double rib, double ribW = 4) { Wall w; w.t = t; w.build = Build::Ribbed; w.rib = rib; w.ribW = ribW; return w; };
    auto sandwich = [](double t, double core) { Wall w; w.mat = "cfrp"; w.t = t; w.build = Build::Sandwich; w.core = core; return w; };
    switch (k) {
        case Kind::Capsule: p.d = 4.4; p.L = 4.6; p.wall.t = 4; p.crew = 4; p.equip = 4800; p.cargo = 500; break;
        case Kind::Nose: p.L = d * 2.2; p.wall = sandwich(1, 25); p.cork = 4; p.cargo = 5000; break;
        case Kind::Bay: p.L = 2; p.wall = ribbed(2.5, 25); p.equip = 1000; p.label = "Batteries, computers, tools"; break;
        case Kind::Tank:
            p.fluid = fluid; p.name = std::string(info(fluid).brief) + " tank";
            p.L = d * (fluid == Fluid::Oxygen ? 1.6 : 1.3); p.wall = ribbed(4, 18, 1.5); p.foam = fluid == Fluid::Hydrogen; break;
        case Kind::Ring: p.L = 2; p.wall = ribbed(3, 25); break;
        case Kind::Separator: p.L = 4; p.wall = sandwich(2.5, 35); p.cork = 4; break;
        case Kind::Engines: p.L = 3; p.wall = ribbed(6, 35); p.engine = fluid == Fluid::Hydrogen ? "rs25" : fluid == Fluid::Kerosene ? "rd191" : "sv-b"; p.n = 5; break;
    }
    return p;
}

std::string about(const Part& p) {
    switch (p.kind) {
        case Kind::Capsule: return "Where the crew sits. It is the only part that comes home, so it carries a heat shield, parachutes and escape engines.";
        case Kind::Nose: return "A smooth cover for the cargo. It splits the air at the top so the rest of the rocket slips through behind it.";
        case Kind::Bay: return "A short section for computers, batteries and other gear. The electronics that steer the rocket ride here.";
        case Kind::Tank: return p.fluid == Fluid::Oxygen ? "Holds liquid oxygen. There is no air in space, so a rocket brings its own to burn the fuel with. It is most of the weight."
                              : std::string("Holds ") + (p.fluid == Fluid::Kerosene ? "kerosene, a clean lamp oil. It packs the most fuel into the least room." : p.fluid == Fluid::Hydrogen ? "liquid hydrogen at -253 °C. The most efficient fuel there is, but so thin that the tank gets huge." : "liquid methane, a clean fuel between kerosene and hydrogen.");
        case Kind::Ring: return "An empty tube that joins two parts and carries what sits on top. It can also change the width.";
        case Kind::Separator: return "Splits the rocket in two when the stage below is empty, so the rest does not have to carry dead weight. The engines above hide inside.";
        case Kind::Engines: return "The engines and the frame that carries their push into the rocket. They burn oxygen with one kind of fuel, so the tanks above have to match.";
    }
    return "";
}
std::string whatIf(const Part& p) {
    switch (p.kind) {
        case Kind::Capsule: return "Wider means more room, but more weight on every part below and more air to push aside. More parachutes land softer.";
        case Kind::Nose: return "More cargo needs more fuel below: one tonne up here takes about twenty tonnes more rocket.";
        case Kind::Bay: return "Every kilogram here has to be carried all the way to orbit.";
        case Kind::Tank: return "Longer holds more and burns longer, but the engines have to lift it. Thicker walls are safer and heavier.";
        case Kind::Ring: return "Shorter is lighter. Thicker walls carry more weight and wind.";
        case Kind::Separator: return "Too short, and the engine bells above hit the stage below.";
        case Kind::Engines: return "More engines lift more, but weigh more, drink faster, and have to fit under the rocket.";
    }
    return "";
}

// ---- The file ----------------------------------------------------------------------------------

namespace {
struct Json {
    enum Type { Null, Bool, Number, Text, List, Object } type = Null;
    double number = 0;
    std::string text;
    std::vector<Json> list;
    std::vector<std::pair<std::string, Json>> fields;
    const Json& operator[](const char* key) const {
        static const Json none;
        for (const auto& f : fields) if (f.first == key) return f.second;
        return none;
    }
};

class Reader {
public:
    explicit Reader(const std::string& s) : s_(s) {}
    Json all() { Json j = value(0); gap(); if (at_ < s_.size()) fail("There is something after the end"); return j; }
    std::string error;

private:
    void fail(const char* what) {
        if (!error.empty()) return;
        const int line = 1 + int(std::count(s_.begin(), s_.begin() + long(std::min(at_, s_.size())), '\n'));
        error = std::string(what) + ", line " + std::to_string(line) + ".";
        at_ = s_.size();
    }
    void gap() { while (at_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[at_]))) ++at_; }
    bool take(char c) { gap(); if (at_ < s_.size() && s_[at_] == c) { ++at_; return true; } return false; }
    std::string quoted() {
        std::string out;
        if (!take('"')) { fail("A name in quotes is missing"); return out; }
        while (at_ < s_.size() && s_[at_] != '"') {
            char c = s_[at_++];
            if (c == '\\' && at_ < s_.size()) {
                c = s_[at_++];
                if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                else if (c == 'u') {
                    if (at_ + 4 > s_.size()) { fail("A broken letter code"); return out; }
                    unsigned v = unsigned(std::strtoul(s_.substr(at_, 4).c_str(), nullptr, 16));
                    at_ += 4;
                    if (v >= 0xd800 && v < 0xe000) v = '?';      // half a letter
                    if (v < 0x80) out += char(v);
                    else if (v < 0x800) { out += char(0xc0 | v >> 6); out += char(0x80 | (v & 63)); }
                    else { out += char(0xe0 | v >> 12); out += char(0x80 | (v >> 6 & 63)); out += char(0x80 | (v & 63)); }
                    continue;
                }
            }
            out += c;
        }
        if (at_ >= s_.size()) fail("A quote is never closed"); else ++at_;
        return out;
    }
    Json value(int deep) {
        Json j;
        gap();
        if (deep > 20) { fail("Too many brackets inside each other"); return j; }
        if (at_ >= s_.size()) { fail("It ends too early"); return j; }
        const char c = s_[at_];
        if (c == '{') {
            ++at_; j.type = Json::Object;
            if (take('}')) return j;
            do {
                std::string key = quoted();
                if (!take(':')) { fail("A : is missing"); return j; }
                Json v = value(deep + 1);
                j.fields.emplace_back(std::move(key), std::move(v));
            } while (error.empty() && take(','));
            if (!take('}')) fail("A } or a comma is missing");
        } else if (c == '[') {
            ++at_; j.type = Json::List;
            if (take(']')) return j;
            do j.list.push_back(value(deep + 1)); while (error.empty() && take(','));
            if (!take(']')) fail("A ] or a comma is missing");
        } else if (c == '"') { j.type = Json::Text; j.text = quoted(); }
        else if (s_.compare(at_, 4, "true") == 0) { at_ += 4; j.type = Json::Bool; j.number = 1; }
        else if (s_.compare(at_, 5, "false") == 0) { at_ += 5; j.type = Json::Bool; }
        else if (s_.compare(at_, 4, "null") == 0) at_ += 4;
        else {      // by hand: strtod follows the computer's language, where 1.5 may be written 1,5
            const size_t from = at_;
            double sign = 1, v = 0;
            if (s_[at_] == '-') { sign = -1; ++at_; }
            bool any = false;
            auto digit = [&] { return at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9'; };
            while (digit()) { v = v * 10 + (s_[at_++] - '0'); any = true; }
            if (at_ < s_.size() && s_[at_] == '.') { ++at_; for (double k = 0.1; digit(); k /= 10) { v += k * (s_[at_++] - '0'); any = true; } }
            if (any && at_ < s_.size() && (s_[at_] == 'e' || s_[at_] == 'E')) {
                ++at_;
                int e = 0, es = 1;
                if (at_ < s_.size() && (s_[at_] == '-' || s_[at_] == '+')) es = s_[at_++] == '-' ? -1 : 1;
                while (digit()) e = std::min(400, e * 10 + (s_[at_++] - '0'));
                v *= std::pow(10.0, es * e);
            }
            if (!any) { at_ = from; fail("Something here is not a number, a word in quotes or a list"); return j; }
            j.type = Json::Number; j.number = std::round(sign * v * 1e9) / 1e9;
            if (std::abs(v) > 1e8) j.number = sign * v;
        }
        return j;
    }
    const std::string& s_;
    size_t at_ = 0;
};

double num(const Json& j, double lo, double hi, double usual) { return j.type == Json::Number && std::isfinite(j.number) ? clamp(j.number, lo, hi) : usual; }
bool yes(const Json& j, bool usual = false) { return j.type == Json::Bool || j.type == Json::Number ? j.number != 0 : usual; }
std::string word(const Json& j, const std::string& usual, size_t most) {
    if (j.type != Json::Text) return usual;
    std::string s = j.text;
    for (char& c : s) if (static_cast<unsigned char>(c) < 32) c = ' ';
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    if (s.size() > most) { s.resize(most); while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) s.pop_back(); if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xc0) s.pop_back(); }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s.empty() ? usual : s;
}
std::string plain(const std::string& s) {      // letters that are safe in an id
    std::string o;
    for (char c : s) if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') o += c;
    return o;
}
template <size_t N> int pick(const Json& j, const char* const (&names)[N], int usual) {
    for (size_t i = 0; i < N; ++i) if (j.type == Json::Text && j.text == names[i]) return int(i);
    return usual;
}
Fluid fluidOf(const Json& j, Fluid usual) {
    for (int i = 0; i < 4; ++i) if (j.type == Json::Text && j.text == info(Fluid(i)).id) return Fluid(i);
    return usual;
}
Wall wallFrom(const Json& j, Wall w) {
    w.mat = word(j["mat"], w.mat, 40); w.t = num(j["t"], 0, 1e4, w.t);
    w.build = Build(pick(j["build"], kBuilds, int(w.build))); w.weld = Weld(pick(j["weld"], kWelds, int(w.weld)));
    w.rib = num(j["rib"], 0, 1e4, w.rib); w.ribW = num(j["ribW"], 0, 1e4, w.ribW); w.cell = num(j["cell"], 0, 1e4, w.cell);
    w.core = num(j["core"], 0, 1e4, w.core); w.skirt = num(j["skirt"], 0, 1e4, 0);
    return w;
}
}  // namespace

namespace { const char *const kWhens[] = {"never", "empty", "time"}, *const kCycles[] = {"none", "generator", "staged", "expander"}; }

std::vector<std::pair<double, double>> sideOf(const Part& p) {
    const auto& s = p.shape;
    std::vector<std::pair<double, double>> v;
    if (s.size() < 2) return v;
    const size_t n = s.size();
    std::vector<double> slope(n, 0);                             // a curve that never swings past the points it goes through (Fritsch and Carlson)
    auto rise = [&](size_t i) { return (s[i + 1].r - s[i].r) / (s[i + 1].at - s[i].at); };
    if (p.smooth) for (size_t i = 0; i < n; ++i) {
        if (i == 0) slope[i] = rise(0);
        else if (i + 1 == n) slope[i] = rise(n - 2);
        else { const double a = rise(i - 1), b = rise(i); slope[i] = a * b <= 0 ? 0 : 2 * a * b / (a + b); }
    }
    const int each = p.smooth ? std::max(4, int(48 / (n - 1))) : 1;
    for (size_t i = 0; i + 1 < n; ++i) for (int k = i ? 1 : 0; k <= each; ++k) {
        const double h = s[i + 1].at - s[i].at, t = double(k) / each, t2 = t * t, t3 = t2 * t;
        const double r = p.smooth ? (2 * t3 - 3 * t2 + 1) * s[i].r + (t3 - 2 * t2 + t) * h * slope[i] + (3 * t2 - 2 * t3) * s[i + 1].r + (t3 - t2) * h * slope[i + 1] : lerp(s[i].r, s[i + 1].r, t);
        v.emplace_back((s[i].at + h * t) * p.L, std::max(0.0, r) * p.d / 2);
    }
    return v;
}

void tidy(Rocket& r) {
    if (r.parts.size() > 60) r.parts.resize(60);
    if (r.own.size() > 30) r.own.resize(30);
    auto fit = [](double& v, double lo, double hi) { v = std::isfinite(v) ? clamp(v, lo, hi) : lo; };
    auto known = [&](std::string& id) { if (materialOf(r, id).id != id) id = "2219"; };
    for (Material& m : r.own) {
        fit(m.rho, 10, 25000); fit(m.E, 0.1, 3000); fit(m.u, 1, 100000); fit(m.y, 1, m.u); fit(m.tmax, -200, 4000);
        if (m.uc > 0) { fit(m.uc, 1, 100000); fit(m.yc, 1, m.uc); } else m.uc = m.yc = 0;
        m.made = true; m.kind = "Made up"; m.nu = 0.3; m.cp = 900; m.minY = m.minU = m.squash = m.factor = 0; m.welds = true;
        for (int i = 0; i < 2; ++i) m.stir[i] = m.arc[i] = 0.8;
        if (m.use.empty()) m.use = "Made up by you.";
    }
    fit(r.plan.orbit, 160, 1200); fit(r.plan.wind, 0, 150); fit(r.plan.gMax, 1.5, 15); fit(r.plan.qMax, 10, 150); fit(r.plan.sf, 1, 3);
    std::set<std::string> ids;
    auto one = [&](Part& p, const std::string& usual) {
        p.id = plain(p.id);
        if (p.id.empty()) p.id = usual;
        while (!ids.insert(p.id).second) p.id += "x";
        if (p.name.empty()) p.name = name(p.kind);
        fit(p.d, 0.3, 30); fit(p.L, 0.2, 120); fit(p.cork, 0, 60);
        if (!p.shape.empty()) {
            auto& s = p.shape;
            if (s.size() > 40) s.resize(40);
            for (Part::Point& q : s) { fit(q.at, 0, 1); fit(q.r, 0, 1); }
            std::stable_sort(s.begin(), s.end(), [](const Part::Point& a, const Part::Point& b) { return a.at < b.at; });
            for (size_t k = 1; k < s.size();) if (s[k].at - s[k - 1].at < 0.002) s.erase(s.begin() + long(k)); else ++k;      // no flat steps: the wall has to go somewhere
            double most = 0;
            for (const Part::Point& q : s) most = std::max(most, q.r);
            if (s.size() < 2 || most < 0.02) s.clear();
            else { s.front().at = 0; s.back().at = 1; }
        }
        Wall& w = p.wall;
        known(w.mat); fit(w.t, 0.2, 200); fit(w.rib, 3, 200); fit(w.ribW, 0.8, 30); fit(w.cell, 50, 800); fit(w.core, 3, 200);
        if (w.skirt > 0) fit(w.skirt, 0.2, 200);
        fit(p.fill, 0, 100); fit(p.p, 1, 20);
        p.crew = std::round(p.crew); fit(p.crew, 0, 100); fit(p.equip, 0, 1e6); fit(p.cargo, 0, 1e6);
        bool found = false;
        for (const Shield& s : shields()) found |= p.shield == s.id;
        if (!found) p.shield = "pica";
        fit(p.shieldT, 5, 300); p.chutes = std::round(p.chutes); fit(p.chutes, 0, 20); fit(p.chuteD, 3, 80); fit(p.escapePush, 0, 10000); fit(p.escapeFuel, 0, 20000);
        found = p.engine == "custom";
        for (const Engine& e : engines()) found |= p.engine == e.id;
        if (!found) p.engine = "sv-b";
        p.n = std::round(p.n); fit(p.n, 1, 200);
        OwnEngine& o = p.own;
        if (o.fuel == Fluid::Oxygen) o.fuel = Fluid::Methane;
        fit(o.pc, 5, 400); fit(o.ratio, 3, 400); fit(o.throat, 5, 2000); fit(o.mix, 0.5, 10);
        OwnEngine::Inside& in = o.inside;
        fit(in.lstar, 0.1, 10); fit(in.contraction, 1.2, 20); fit(in.bell, 40, 150); fit(in.injector, 1, 100); fit(in.film, 0, 40);
        in.channels = std::round(in.channels); fit(in.channels, 4, 3000); fit(in.width, 0.2, 50); fit(in.depth, 0.2, 100); fit(in.wall, 0.1, 50);
        fit(in.coolShare, 1, 100); fit(in.coolTo, 1.05, 400); fit(in.rpm, 500, 200000); fit(in.kPump, 0.2, 0.9); in.passes = std::round(in.passes); fit(in.passes, 1, 2);
        bool metal = false;
        for (const auto& l : liners()) metal |= l.first == in.liner;
        if (!metal) in.liner = "copper";
        Fins& f = p.fins;
        f.n = std::round(f.n); fit(f.n, 0, 40); fit(f.root, 0.1, 30); fit(f.tip, 0.05, 30); fit(f.span, 0.05, 20); fit(f.t, 2, 600); known(f.mat);
        Jets& j = p.jets;
        j.n = std::round(j.n); fit(j.n, 0, 200); fit(j.fuel, 0, 100000); j.kind = thrusterOf(p).id;
    };
    for (size_t i = 0; i < r.parts.size(); ++i) one(r.parts[i], "p" + std::to_string(i + 1));
    if (r.parts.empty()) r.branches.clear();                 // nothing to hang them on
    if (r.branches.size() > 60) r.branches.resize(60);
    std::set<std::string> holders = ids, names;              // what is there to hang on. Only earlier branches count, so nothing can hang on itself
    for (size_t i = 0; i < r.branches.size(); ++i) {
        Branch& b = r.branches[i];
        b.id = plain(b.id);
        if (b.id.empty()) b.id = "b" + std::to_string(i + 1);
        while (!names.insert(b.id).second) b.id += "x";
        if (b.name.empty()) b.name = "Side booster";
        if (!holders.count(b.on)) b.on = r.parts.back().id;
        fit(b.at, 0, 1); fit(b.gap, 0, 20); fit(b.lean, -90, 90); fit(b.roll, -360, 360); fit(b.join.area, 0.1, 5000); known(b.join.mat);
        b.join.n = std::round(b.join.n); fit(b.join.n, 1, 40); fit(b.dropT, 0, 10000);
        if (b.angles.empty()) b.angles = {0};
        if (b.angles.size() > 60) b.angles.resize(60);
        for (double& a : b.angles) { fit(a, -3600, 3600); a = std::fmod(std::fmod(a, 360) + 360, 360); }
        if (b.parts.size() > 60) b.parts.resize(60);
        for (size_t k = 0; k < b.parts.size(); ++k) { one(b.parts[k], b.id + "-" + std::to_string(k + 1)); holders.insert(b.parts[k].id); }
    }
}

bool read(const std::string& text, Rocket& out, std::string& error) {
    Reader reader(text);
    const Json j = reader.all();
    error = reader.error;
    if (!error.empty()) return false;
    if (j["parts"].type != Json::List) { error = "This needs a list called \"parts\"."; return false; }
    Rocket r;
    r.name = word(j["name"], "My rocket", 40); r.note = word(j["note"], "", 160);
    const Json& f = j["flight"];
    r.plan.orbit = num(f["orbit"], 0, 1e6, 200); r.plan.wind = num(f["wind"], 0, 1e6, 75); r.plan.gMax = num(f["gMax"], 0, 1e6, 4);
    r.plan.qMax = num(f["qMax"], 0, 1e6, 35); r.plan.sf = num(f["sf"], 0, 1e6, 1.4); r.plan.warm = f["air"].text == "warm";
    for (const Json& m : j["materials"].list) {
        Material o;
        o.id = plain(word(m["id"], "", 30));
        if (o.id.empty()) o.id = "made-" + std::to_string(r.own.size() + 1);
        o.name = word(m["name"], "My material", 40); o.use = word(m["use"], "", 160);
        o.rho = num(m["rho"], 0, 1e9, 2700); o.E = num(m["E"], 0, 1e9, 70); o.y = num(m["y"], 0, 1e9, 300); o.u = num(m["u"], 0, 1e9, 500);
        o.yc = num(m["yc"], 0, 1e9, 0); o.uc = num(m["uc"], 0, 1e9, 0); o.tmax = num(m["tmax"], -1e9, 1e9, 200); o.color = 0x6b5a9a;
        r.own.push_back(o);
    }
    int at = 0;
    auto partsOf = [&](const Json& all, std::vector<Part>& to) {
        for (const Json& q : all.list) {
        ++at;
        const int kind = pick(q["type"], kKinds, -1);
        if (kind < 0) { error = "Part " + std::to_string(at) + " has no type that exists. Use capsule, nose, bay, tank, ring, sep or engines."; return false; }
        const Fluid fluid = fluidOf(q["fluid"], Fluid::Oxygen);
        Part p = make(Kind(kind), num(q["d"], 0, 1e4, 6), fluid);
        p.d = num(q["d"], 0, 1e4, p.d); p.L = num(q["L"], 0, 1e4, p.L);
        p.real = plain(word(q["real"], "", 40)); p.id = word(q["id"], "", 20); p.name = word(q["name"], p.name, 40);
        for (const Json& a : q["shape"].list) if (a.list.size() == 2) p.shape.push_back({num(a.list[0], 0, 1, 0), num(a.list[1], 0, 1, 1)});
        p.smooth = q["curve"].text != "straight";
        p.wall = wallFrom(q["wall"], p.wall); p.cork = num(q["cork"], 0, 1e4, 0);
        p.fill = num(q["fill"], 0, 100, 100); p.p = num(q["p"], 0, 1e4, 3); p.foam = yes(q["foam"], false); p.share = yes(q["share"], false);
        p.crew = num(q["crew"], 0, 1e4, p.crew); p.equip = num(q["equip"], 0, 1e9, p.equip); p.cargo = num(q["cargo"], 0, 1e9, p.cargo); p.label = word(q["label"], p.label, 80);
        p.shield = word(q["shield"]["mat"], p.shield, 20); p.shieldT = num(q["shield"]["t"], 0, 1e4, p.shieldT);
        p.chutes = num(q["chutes"]["n"], 0, 1e4, p.chutes); p.chuteD = num(q["chutes"]["d"], 0, 1e4, p.chuteD);
        p.escapePush = num(q["escape"]["thrust"], 0, 1e9, p.escapePush); p.escapeFuel = num(q["escape"]["prop"], 0, 1e9, p.escapeFuel);
        p.engine = word(q["engine"], p.engine, 20); p.n = num(q["n"], 0, 1e4, kind == int(Kind::Engines) ? p.n : 1);
        const Json& c = q["custom"];
        p.own.fuel = fluidOf(c["fuel"], Fluid::Methane); p.own.simple = c["cycle"].text == "simple";
        p.own.pc = num(c["pc"], 0, 1e4, 100); p.own.ratio = num(c["eps"], 0, 1e4, 30); p.own.throat = num(c["throat"], 0, 1e4, 200); p.own.mix = num(c["of"], 0, 1e4, 3.6);
        if (const Json& a = c["inside"]; a.type == Json::Object) {
            OwnEngine::Inside& in = p.own.inside;
            in.on = true; in.cycle = OwnEngine::Cycle(pick(a["pumps"], kCycles, int(in.cycle)));
            in.lstar = num(a["lstar"], 0, 1e4, in.lstar); in.contraction = num(a["contraction"], 0, 1e4, in.contraction); in.bell = num(a["bell"], 0, 1e4, in.bell);
            in.injector = num(a["injector"], 0, 1e4, in.injector); in.film = num(a["film"], 0, 1e4, in.film); in.cooled = yes(a["cooled"], true); in.liner = word(a["liner"], in.liner, 20);
            in.channels = num(a["channels"], 0, 1e4, in.channels); in.width = num(a["width"], 0, 1e4, in.width); in.depth = num(a["depth"], 0, 1e4, in.depth); in.wall = num(a["wall"], 0, 1e4, in.wall);
            in.coolShare = num(a["coolShare"], 0, 1e4, in.coolShare); in.coolTo = num(a["coolTo"], 0, 1e4, in.coolTo); in.rpm = num(a["rpm"], 0, 1e6, in.rpm); in.kPump = num(a["pumpShare"], 0, 1, in.kPump); in.helper = yes(a["helper"], false); in.passes = num(a["passes"], 0, 10, 1); in.tubes = yes(a["tubes"], false);
        }
        if (const Json& a = q["fins"]; a.type == Json::Object) {
            p.fins.n = num(a["n"], 0, 1e4, 4); p.fins.root = num(a["root"], 0, 1e4, 3); p.fins.tip = num(a["tip"], 0, 1e4, 1.5);
            p.fins.span = num(a["span"], 0, 1e4, 1.5); p.fins.t = num(a["t"], 0, 1e4, 60); p.fins.mat = word(a["mat"], "2219", 40);
        }
        if (const Json& a = q["thrusters"]; a.type == Json::Object) {
            p.jets.n = num(a["n"], 0, 1e4, 4); p.jets.kind = word(a["kind"], "r4d", 20); p.jets.down = a["aim"].text == "down"; p.jets.fuel = num(a["fuel"], 0, 1e9, 100);
        }
        to.push_back(std::move(p));
        }
        return true;
    };
    if (!partsOf(j["parts"], r.parts)) return false;
    for (const Json& q : j["branches"].list) {
        Branch b;
        b.id = word(q["id"], "", 20); b.name = word(q["name"], b.name, 40); b.on = plain(word(q["on"], "", 20));
        b.at = num(q["at"], 0, 1, 0); b.gap = num(q["gap"], 0, 1e4, b.gap); b.lean = num(q["lean"], -90, 90, 0); b.roll = num(q["roll"], -360, 360, 0);
        if (q["angles"].type == Json::List) { b.angles.clear(); for (const Json& a : q["angles"].list) b.angles.push_back(num(a, -3600, 3600, 0)); }
        const Json &o = q["join"], &d = q["drop"];
        b.join.mat = word(o["mat"], b.join.mat, 40); b.join.area = num(o["area"], 0, 1e5, b.join.area); b.join.n = num(o["n"], 0, 1e4, b.join.n);
        b.drop = Branch::When(pick(d["when"], kWhens, int(b.drop))); b.dropT = num(d["t"], 0, 1e5, b.dropT);
        b.feed = yes(q["feed"], false);
        if (!partsOf(q["parts"], b.parts)) return false;
        r.branches.push_back(std::move(b));
    }
    tidy(r);
    out = std::move(r);
    return true;
}

namespace {
std::string number(double v) {
    v = std::round(v * 1e4) / 1e4;
    if (v == 0) return "0";
    const bool minus = v < 0;
    const long long n = std::llround(std::abs(v) * 1e4);      // by hand, so that it is a point in every language
    std::string s = std::to_string(n / 10000);
    if (long long rest = n % 10000) {
        std::string f = std::to_string(10000 + rest).substr(1);
        while (f.back() == '0') f.pop_back();
        s += "." + f;
    }
    return minus ? "-" + s : s;
}
std::string quote(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (static_cast<unsigned char>(c) < 32) o += ' '; else o += c;
    }
    return o + "\"";
}
struct Line {      // {"key": value, ...}
    std::string s = "{";
    Line& raw(const char* k, const std::string& v) { if (s.size() > 1) s += ", "; s += quote(k) + ": " + v; return *this; }
    Line& add(const char* k, double v) { return raw(k, number(v)); }
    Line& add(const char* k, const std::string& v) { return raw(k, quote(v)); }
    Line& add(const char* k, const char* v) { return raw(k, quote(v)); }
    Line& is(const char* k, bool v) { return raw(k, v ? "true" : "false"); }
    std::string end() const { return s + "}"; }
};
}  // namespace

std::string write(const Rocket& r) {
    Line plan;
    plan.add("orbit", r.plan.orbit).add("wind", r.plan.wind).add("gMax", r.plan.gMax).add("qMax", r.plan.qMax).add("sf", r.plan.sf);
    if (r.plan.warm) plan.add("air", "warm");
    std::string s = std::string("{\n  \"format\": \"salvus-rocket/") + (r.branches.empty() ? "1" : "2") + "\",\n  \"name\": " + quote(r.name) + ",\n  \"note\": " + quote(r.note) + ",\n  \"flight\": " + plan.end() + ",\n  \"materials\": [";
    for (size_t i = 0; i < r.own.size(); ++i) {
        const Material& m = r.own[i];
        Line l;
        l.add("id", m.id).add("name", m.name).add("rho", m.rho).add("E", m.E).add("y", m.y).add("u", m.u);
        if (m.uc > 0) l.add("yc", m.yc).add("uc", m.uc);
        l.add("tmax", m.tmax).add("use", m.use);
        s += (i ? ",\n    " : "\n    ") + l.end();
    }
    s += "],\n  \"parts\": [";
    auto list = [&s](const std::vector<Part>& parts, const char* first) {
      for (size_t i = 0; i < parts.size(); ++i) {
        const Part& p = parts[i];
        Line l, w;
        w.add("mat", p.wall.mat).add("t", p.wall.t).add("build", kBuilds[int(p.wall.build)]).add("weld", kWelds[int(p.wall.weld)]);
        if (p.wall.build == Build::Ribbed) w.add("rib", p.wall.rib).add("ribW", p.wall.ribW).add("cell", p.wall.cell);
        if (p.wall.build == Build::Sandwich) w.add("core", p.wall.core);
        if (p.wall.skirt > 0) w.add("skirt", p.wall.skirt);
        l.add("id", p.id).add("type", kKinds[int(p.kind)]).add("name", p.name).add("d", p.d).add("L", p.L).raw("wall", w.end());
        if (!p.real.empty()) l.add("real", p.real);
        if (!p.shape.empty()) {
            std::string all = "[";
            for (size_t k = 0; k < p.shape.size(); ++k) all += (k ? ", [" : "[") + number(p.shape[k].at) + ", " + number(p.shape[k].r) + "]";
            l.raw("shape", all + "]").add("curve", p.smooth ? "smooth" : "straight");
        }
        if (p.cork > 0) l.add("cork", p.cork);
        if (p.kind == Kind::Tank) l.add("fluid", info(p.fluid).id).add("fill", p.fill).add("p", p.p).is("foam", p.foam).is("share", p.share);
        if (p.kind == Kind::Capsule)
            l.add("crew", p.crew).add("equip", p.equip).add("cargo", p.cargo).raw("shield", Line().add("mat", p.shield).add("t", p.shieldT).end())
                .raw("chutes", Line().add("n", p.chutes).add("d", p.chuteD).end()).raw("escape", Line().add("thrust", p.escapePush).add("prop", p.escapeFuel).end());
        if (p.kind == Kind::Nose) l.add("cargo", p.cargo);
        if (p.kind == Kind::Bay) l.add("equip", p.equip).add("label", p.label);
        if (p.kind == Kind::Engines) {
            l.add("engine", p.engine).add("n", p.n);
            if (p.engine == "custom") {
                const OwnEngine::Inside& in = p.own.inside;
                Line c;
                c.add("fuel", info(p.own.fuel).id).add("cycle", p.own.simple ? "simple" : "full").add("pc", p.own.pc).add("eps", p.own.ratio).add("throat", p.own.throat).add("of", p.own.mix);
                if (in.on) c.raw("inside", Line().add("pumps", kCycles[int(in.cycle)]).add("lstar", in.lstar).add("contraction", in.contraction).add("bell", in.bell).add("injector", in.injector).add("film", in.film).is("cooled", in.cooled).add("liner", in.liner)
                    .add("channels", in.channels).add("width", in.width).add("depth", in.depth).add("wall", in.wall).add("coolShare", in.coolShare).add("coolTo", in.coolTo).add("rpm", in.rpm).add("pumpShare", in.kPump).is("helper", in.helper).add("passes", in.passes).is("tubes", in.tubes).end());
                l.raw("custom", c.end());
            }
        }
        if (p.fins.n > 0) l.raw("fins", Line().add("n", p.fins.n).add("root", p.fins.root).add("tip", p.fins.tip).add("span", p.fins.span).add("t", p.fins.t).add("mat", p.fins.mat).end());
        if (p.jets.n > 0) l.raw("thrusters", Line().add("n", p.jets.n).add("kind", p.jets.kind).add("aim", p.jets.down ? "down" : "sideways").add("fuel", p.jets.fuel).end());
        s += (i ? "," : "") + std::string(first) + l.end();
      }
    };
    list(r.parts, "\n    ");
    if (!r.branches.empty()) {
        s += "],\n  \"branches\": [";
        for (size_t i = 0; i < r.branches.size(); ++i) {
            const Branch& b = r.branches[i];
            std::string angles = "[";
            for (size_t k = 0; k < b.angles.size(); ++k) angles += (k ? ", " : "") + number(b.angles[k]);
            Line l, drop;
            drop.add("when", kWhens[int(b.drop)]);
            if (b.drop == Branch::Time) drop.add("t", b.dropT);
            l.add("id", b.id).add("name", b.name).add("on", b.on).add("at", b.at).raw("angles", angles + "]").add("gap", b.gap).add("lean", b.lean).add("roll", b.roll)
                .raw("join", Line().add("mat", b.join.mat).add("area", b.join.area).add("n", b.join.n).end()).raw("drop", drop.end()).is("feed", b.feed);
            std::string head = l.end();
            head.pop_back();
            s += (i ? ",\n    " : "\n    ") + head + ", \"parts\": [";
            list(b.parts, "\n      ");
            s += "]}";
        }
    }
    return s + "]\n}\n";
}
bool same(const Rocket& a, const Rocket& b) { return write(a) == write(b); }

// ---- Ready-made rockets, one part per line from the nose down ----------------------------------

namespace {
struct Text { const char* id; const char* json; };
const Text kReady[] = {
    {"salvus", R"json({"format":"salvus-rocket/1","name":"Salvus","note":"The rocket Salvus flies today, rebuilt from real parts","flight":{"orbit":200,"wind":75,"gMax":4,"qMax":35,"sf":1.4},"materials":[],"parts":[
{"id":"p1","type":"capsule","name":"Crew capsule","d":4.4,"L":4.6,"wall":{"mat":"2219","t":3.8,"build":"smooth","weld":"lands"},"crew":4,"equip":5600,"cargo":500,"shield":{"mat":"pica","t":60},"chutes":{"n":3,"d":35},"escape":{"thrust":560,"prop":1500}},
{"id":"p2","type":"bay","name":"Ship bay","d":6,"L":4,"wall":{"mat":"2219","t":1.2,"build":"isogrid","weld":"lands","rib":12,"ribW":1.5,"cell":100},"equip":9500,"label":"Flaps, legs, landing engines, heat tiles"},
{"id":"p3","type":"tank","name":"Ship methane tank","fluid":"ch4","d":6,"L":4.25,"fill":57.5,"p":3,"wall":{"mat":"alli","t":2.5,"build":"isogrid","weld":"lands","rib":18,"ribW":1.5,"cell":100,"skirt":1.3},"foam":true,"share":true},
{"id":"p4","type":"tank","name":"Ship oxygen tank","fluid":"lox","d":6,"L":4.67,"fill":100,"p":3,"wall":{"mat":"alli","t":3.2,"build":"isogrid","weld":"lands","rib":18,"ribW":1.5,"cell":100,"skirt":1.8},"foam":false,"share":false},
{"id":"p5","type":"engines","name":"Ship engines","d":6,"L":3,"engine":"sv-s","n":3,"wall":{"mat":"2219","t":2.4,"build":"isogrid","weld":"lands","rib":25,"ribW":2.5,"cell":150}},
{"id":"p6","type":"sep","name":"Stage separator","d":6,"L":3.6,"wall":{"mat":"cfrp","t":0.8,"build":"sandwich","weld":"lands","core":25},"cork":4},
{"id":"p7","type":"tank","name":"Booster methane tank","fluid":"ch4","d":6,"L":11.27,"fill":100,"p":3,"wall":{"mat":"2219","t":3,"build":"isogrid","weld":"lands","rib":25,"ribW":2.5,"cell":220,"skirt":3.3},"foam":false,"share":true},
{"id":"p8","type":"tank","name":"Booster oxygen tank","fluid":"lox","d":6,"L":16.42,"fill":100,"p":3,"wall":{"mat":"2219","t":4.4,"build":"isogrid","weld":"lands","rib":25,"ribW":2.5,"cell":300,"skirt":5.1},"foam":false,"share":false},
{"id":"p9","type":"engines","name":"Booster engines","d":6,"L":4,"engine":"sv-b","n":9,"wall":{"mat":"2219","t":4.2,"build":"isogrid","weld":"lands","rib":35,"ribW":2.5,"cell":220},"fins":{"n":4,"root":6,"tip":2.5,"span":2.4,"t":80,"mat":"2219"}}]})json"},
    {"saturn", R"json({"format":"salvus-rocket/1","name":"Saturn V","note":"A real rocket rebuilt here, to test the builder against known numbers","flight":{"orbit":185,"wind":75,"gMax":4,"qMax":45,"air":"warm","sf":1.4},"materials":[],"parts":[
{"id":"p1","type":"nose","name":"Apollo spacecraft","d":6.6,"L":19,"wall":{"mat":"2219","t":1,"build":"sandwich","weld":"lands","core":10},"cargo":43500},
{"id":"p2","type":"bay","name":"Instrument ring","d":6.6,"L":1,"wall":{"mat":"2219","t":1,"build":"sandwich","weld":"lands","core":10},"equip":1750,"label":"The real Instrument Unit"},
{"id":"p3","type":"tank","name":"S-IVB hydrogen tank","fluid":"lh2","d":6.6,"L":8.41,"fill":100,"p":2.14,"wall":{"mat":"2014","t":2.3,"build":"isogrid","weld":"lands","rib":25,"ribW":2.5,"cell":220,"skirt":2.9},"foam":true,"share":true},
{"id":"p4","type":"tank","name":"S-IVB oxygen tank","fluid":"lox","d":6.6,"L":4.67,"fill":74,"p":2.83,"wall":{"mat":"2014","t":3.5,"build":"isogrid","weld":"lands","rib":25,"ribW":2.5,"cell":150,"skirt":2.5},"foam":false,"share":false},
{"id":"p5","type":"engines","name":"J-2 engine","d":6.6,"L":2.1,"engine":"j2","n":1,"wall":{"mat":"7075","t":2.6,"build":"isogrid","weld":"lands","rib":35,"ribW":2.5,"cell":150}},
{"id":"p6","type":"sep","name":"Upper interstage","d":6.6,"L":6,"wall":{"mat":"7075","t":2.8,"build":"isogrid","weld":"lands","rib":35,"ribW":2.5,"cell":150}},
{"id":"p7","type":"tank","name":"S-II hydrogen tank","fluid":"lh2","d":10.06,"L":13.13,"fill":100,"p":2.28,"wall":{"mat":"2014","t":3.9,"build":"isogrid","weld":"lands","rib":35,"ribW":2.5,"cell":300,"skirt":3.9},"foam":true,"share":true},
{"id":"p8","type":"tank","name":"S-II oxygen tank","fluid":"lox","d":10.06,"L":7.12,"fill":88.9,"p":2.9,"wall":{"mat":"2014","t":6.3,"build":"isogrid","weld":"lands","rib":35,"ribW":2.5,"cell":150,"skirt":2.9},"foam":false,"share":false},
{"id":"p9","type":"engines","name":"Five J-2 engines","d":10.06,"L":2.5,"engine":"j2","n":5,"wall":{"mat":"7075","t":4.1,"build":"isogrid","weld":"lands","rib":50,"ribW":4,"cell":220}},
{"id":"p10","type":"sep","name":"Lower interstage","d":10.06,"L":5.5,"wall":{"mat":"7075","t":4.1,"build":"isogrid","weld":"lands","rib":50,"ribW":4,"cell":220}},
{"id":"p11","type":"tank","name":"S-IC oxygen tank","fluid":"lox","d":10.06,"L":19.42,"fill":100,"p":1.6,"wall":{"mat":"2219","t":3.5,"build":"isogrid","weld":"lands","rib":50,"ribW":4,"cell":220,"skirt":4},"foam":false,"share":false},
{"id":"p12","type":"ring","name":"Intertank","d":10.06,"L":2,"wall":{"mat":"7075","t":4.6,"build":"isogrid","weld":"lands","rib":50,"ribW":6,"cell":220}},
{"id":"p13","type":"tank","name":"S-IC kerosene tank","fluid":"rp1","d":10.06,"L":12.72,"fill":100,"p":1.9,"wall":{"mat":"2219","t":2.8,"build":"isogrid","weld":"lands","rib":50,"ribW":4,"cell":150,"skirt":4.1},"foam":false,"share":false},
{"id":"p14","type":"engines","name":"Five F-1 engines","d":10.06,"L":6,"engine":"f1","n":5,"wall":{"mat":"7075","t":5.6,"build":"isogrid","weld":"lands","rib":70,"ribW":6,"cell":300},"fins":{"n":4,"root":5,"tip":2.5,"span":2.6,"t":120,"mat":"2219"}}]})json"},
    {"heavy", R"json({"format":"salvus-rocket/2","name":"Delta IV Heavy","note":"A Delta IV with two more first stages at its sides","flight":{"orbit":185,"wind":75,"gMax":5,"qMax":30,"sf":1.25},"materials":[],"parts":[
{"id":"p1","type":"nose","name":"Cargo nose","d":4,"L":11.7,"wall":{"mat":"cfrp","t":0.5,"build":"sandwich","weld":"lands","core":10},"cork":12,"cargo":23000},
{"id":"r1","type":"bay","name":"Equipment ring","d":4,"L":0.6,"wall":{"mat":"2219","t":1.2,"build":"isogrid","weld":"lands","rib":12,"ribW":1.5,"cell":100},"cork":12,"equip":0,"label":"Batteries, computers, tools"},
{"id":"r2","type":"tank","name":"Hydrogen tank","d":4,"L":4.53,"wall":{"mat":"2219","t":1.4,"build":"isogrid","weld":"lands","rib":12,"ribW":1.5,"cell":100,"skirt":1.3},"fluid":"lh2","fill":100,"p":2.5,"foam":true,"share":false},
{"id":"r3","type":"ring","name":"Between the tanks","d":3.2,"L":1,"wall":{"mat":"cfrp","t":0.5,"build":"sandwich","weld":"lands","core":15},"cork":12},
{"id":"r4","type":"tank","name":"Oxygen tank","d":3.2,"L":2.8,"wall":{"mat":"2219","t":1.9,"build":"smooth","weld":"lands","skirt":1.1},"fluid":"lox","fill":100,"p":3,"foam":false,"share":false},
{"id":"r5","type":"engines","name":"Engines","d":3.2,"L":1,"wall":{"mat":"2219","t":1.5,"build":"isogrid","weld":"lands","rib":12,"ribW":2.5,"cell":100},"cork":12,"engine":"rl10b","n":1},
{"id":"r6","type":"sep","name":"Interstage","d":5.13,"L":5,"wall":{"mat":"cfrp","t":0.5,"build":"sandwich","weld":"lands","core":15},"cork":12},
{"id":"r7","type":"tank","name":"Oxygen tank","d":5.13,"L":8.69,"wall":{"mat":"2219","t":2.7,"build":"isogrid","weld":"lands","rib":18,"ribW":1.5,"cell":150,"skirt":1.9},"fluid":"lox","fill":100,"p":3,"foam":true,"share":false},
{"id":"r8","type":"ring","name":"Between the tanks","d":5.13,"L":4,"wall":{"mat":"cfrp","t":0.6,"build":"sandwich","weld":"lands","core":20},"cork":12},
{"id":"r9","type":"tank","name":"Hydrogen tank","d":5.13,"L":21.29,"wall":{"mat":"2219","t":1.9,"build":"isogrid","weld":"lands","rib":18,"ribW":1.5,"cell":150,"skirt":2.7},"fluid":"lh2","fill":100,"p":2.5,"foam":true,"share":false},
{"id":"r10","type":"engines","name":"Engines","d":5.13,"L":4,"wall":{"mat":"2219","t":1.5,"build":"isogrid","weld":"lands","rib":18,"ribW":1.5,"cell":100},"cork":12,"engine":"rs68","n":1}],"branches":[{"id":"side","name":"Side booster","on":"r10","at":0,"angles":[0,180],"gap":0.3,"lean":0,"roll":0,"join":{"mat":"7075","area":60,"n":3},"drop":{"when":"empty"},"feed":false,"parts":[
{"id":"h1","type":"nose","name":"Booster nose","d":5.13,"L":8,"wall":{"mat":"cfrp","t":0.5,"build":"sandwich","weld":"lands","core":10},"cork":12,"cargo":0},
{"id":"h2","type":"tank","name":"Booster oxygen tank","d":5.13,"L":8.69,"wall":{"mat":"2219","t":2.7,"build":"isogrid","weld":"lands","rib":18,"ribW":1.5,"cell":150,"skirt":1.7},"fluid":"lox","fill":100,"p":3,"foam":true,"share":false},
{"id":"h3","type":"ring","name":"Booster between the tanks","d":5.13,"L":4,"wall":{"mat":"cfrp","t":0.6,"build":"sandwich","weld":"lands","core":20}},
{"id":"h4","type":"tank","name":"Booster hydrogen tank","d":5.13,"L":21.29,"wall":{"mat":"2219","t":1.9,"build":"isogrid","weld":"lands","rib":18,"ribW":2.5,"cell":300,"skirt":3.8},"fluid":"lh2","fill":100,"p":2.5,"foam":true,"share":false},
{"id":"h5","type":"engines","name":"Booster engines","d":5.13,"L":4,"wall":{"mat":"2219","t":2.1,"build":"isogrid","weld":"lands","rib":18,"ribW":2.5,"cell":100},"engine":"rs68","n":1}]}]})json"},
    {"small", R"json({"format":"salvus-rocket/1","name":"First small rocket","note":"A simple two stage cargo rocket to learn on","flight":{"orbit":200,"wind":75,"gMax":6,"qMax":35,"sf":1.4},"materials":[],"parts":[
{"id":"p1","type":"nose","name":"Cargo nose","d":2.5,"L":5.5,"wall":{"mat":"cfrp","t":0.5,"build":"sandwich","weld":"lands","core":10},"cork":14,"cargo":1500},
{"id":"p2","type":"tank","name":"Upper kerosene tank","fluid":"rp1","d":2.5,"L":1.77,"fill":82,"p":2.5,"wall":{"mat":"2219","t":1.3,"build":"smooth","weld":"lands","skirt":2.7},"foam":false,"share":true},
{"id":"p3","type":"tank","name":"Upper oxygen tank","fluid":"lox","d":2.5,"L":3.17,"fill":100,"p":2.5,"wall":{"mat":"2219","t":1.7,"build":"smooth","weld":"lands","skirt":3.3},"foam":false,"share":false},
{"id":"p4","type":"engines","name":"Upper engine","d":2.5,"L":1.2,"engine":"custom","custom":{"fuel":"rp1","cycle":"simple","pc":100,"eps":100,"throat":90,"of":2.5},"n":1,"wall":{"mat":"2219","t":1.5,"build":"isogrid","weld":"lands","rib":12,"ribW":1.5,"cell":100}},
{"id":"p5","type":"sep","name":"Stage separator","d":2.5,"L":2.8,"wall":{"mat":"cfrp","t":0.5,"build":"sandwich","weld":"lands","core":10},"cork":9},
{"id":"p6","type":"tank","name":"Kerosene tank","fluid":"rp1","d":2.5,"L":7.77,"fill":100,"p":3,"wall":{"mat":"2219","t":2.9,"build":"smooth","weld":"lands","skirt":4.5},"foam":false,"share":false},
{"id":"p7","type":"tank","name":"Oxygen tank","fluid":"lox","d":2.5,"L":13.84,"fill":100,"p":3,"wall":{"mat":"2219","t":3.2,"build":"smooth","weld":"lands","skirt":4.7},"foam":false,"share":false},
{"id":"p8","type":"engines","name":"Main engine","d":2.5,"L":3,"engine":"rd191","n":1,"wall":{"mat":"2219","t":1.7,"build":"isogrid","weld":"lands","rib":18,"ribW":1.5,"cell":100}}]})json"},
};
}  // namespace

Rocket readyText(const std::string& id) {
    Rocket r;
    std::string error;
    for (const Text& t : kReady) if (id == t.id) read(t.json, r, error);
    return r;
}

const std::vector<Ready>& readyMade() {
    static const std::vector<Ready> all{
        {"small", "First small rocket", "Two stages, one engine each. The best one to learn on."},
        {"salvus", "Salvus", "The rocket Salvus flies today, with a crew of four."},
        {"saturn", "Saturn V", "The Moon rocket. Every stage weighs what the real one did."},
        {"atlas", "Atlas V", "A real rocket with one engine per stage and a steel upper stage as thin as paper. Published weights."},
        {"delta", "Delta IV", "A real rocket that burns hydrogen in both stages. Published weights."},
        {"heavy", "Delta IV Heavy", "Three first stages side by side. The two outer ones fall off when they are empty. The walls and weights are worked out here."},
        {"zenit", "Zenit", "A real rocket from Ukraine with the strongest liquid engine ever flown. Published weights."}};
    return all;
}
Rocket workedOut(Rocket r) { for (Part& p : r.parts) p.real.clear(); return r; }
Rocket ready(const std::string& id) {
    if (Rocket r = realReady(id); !r.parts.empty()) return r;
    return readyText(id);
}

// ---- Numbers for people ------------------------------------------------------------------------

std::string whole(double x) {
    const long long n = std::llround(x);
    std::string s = std::to_string(n < 0 ? -n : n);
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return n < 0 ? "-" + s : s;
}
std::string tenth(double x) {
    const long long n = std::llround(std::abs(x) * 10);
    return (x < 0 && n ? "-" : "") + whole(double(n / 10)) + "." + std::to_string(n % 10);
}
std::string weight(double kg) {
    return std::abs(kg) >= 9950 ? whole(kg / 1000) + " t" : std::abs(kg) >= 999.5 ? tenth(kg / 1000) + " t" : whole(kg) + " kg";
}

}  // namespace salvus::rocket
