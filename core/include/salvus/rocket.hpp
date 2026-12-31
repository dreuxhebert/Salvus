// The rocket builder without any picture: a rocket is a list of parts, plain data that a person or an AI can
// edit, and from it follow the weight of every piece, the climb to orbit, the load on every wall and what gives way.
//
// Where the numbers come from is written next to them in core/src/rocket_parts.cpp and rocket_build.cpp, and how
// far the result is from real rockets in docs/physics.md.
#pragma once
#include <array>
#include <string>
#include <utility>
#include <vector>
#include "salvus/math.hpp"

namespace salvus::rocket {

// ---- What things are made of -------------------------------------------------------------------

struct Material {                      // strengths in MPa, stiffness in GPa, weight in kg/m3
    std::string id, name, kind;
    double rho = 2700, E = 70, nu = 0.3;
    double y = 300, u = 400;           // bends for good, tears
    double yc = 0, uc = 0;             // the same at -196 C, 0: not known, the warm value counts
    double minY = 0, minU = 0;         // what every sheet is guaranteed to have, 0: no guarantee known
    double squash = 0;                 // gives way when pressed, 0: like y
    double tmax = 200, cp = 900;       // C, J/(kg K)
    bool welds = true;
    double stir[2] = {1, 1}, arc[2] = {1, 1};          // share of the strength left in a weld, warm and cold
    double factor = 0;                 // the least safety factor for it, 0: the usual one
    unsigned color = 0xdfe3e6;
    bool made = false;                 // nobody can make this today
    std::string use;                   // one sentence for people
};
struct Shield {
    const char *id, *name;
    double rho, k, cp, limit;          // kg/m3, W/(m K), J/(kg K), K
    bool reuse;
    double wear;                       // J/kg to burn it away, 0: it does not wear
    double bond;                       // K the glue behind it stands
    const char* note;
};
enum class Fluid { Oxygen, Methane, Kerosene, Hydrogen };
struct FluidInfo { const char *id, *name, *brief; double rho, T; unsigned color; };

struct Engine {
    std::string id, name;
    Fluid fuel = Fluid::Methane;
    double vac = 0, sea = 0, isp = 300;                // N, N, s in space
    double mass = 0, mix = 3.6;                        // kg, kg of oxygen for each kg of fuel
    double ratio = 30, d = 1, len = 2;                 // nozzle end over throat, m, m
    double least = 0.4, tilt = 6;                      // lowest throttle, degrees the bell can lean
    bool space = false, made = false, torn = false;    // only for space; own design; too wide for thick air
    double exitPressure = 0;                           // Pa
    int chambers = 1;                                  // nozzles on one pump
    const char *url = "", *note = "";
};
struct Thruster { const char *id, *name; double push, isp, mass, d, len; const char* note; };     // N in space, s, kg, m, m

const std::vector<std::pair<std::string, std::string>>& liners();              // id and name of the metals for a chamber wall
const std::vector<Material>& materials();
const std::vector<Shield>& shields();
const std::vector<Engine>& engines();
const std::vector<Thruster>& thrusters();
const FluidInfo& info(Fluid f);

// ---- A design ----------------------------------------------------------------------------------

enum class Build { Plain, Ribbed, Sandwich };
enum class Weld { Lands, Stir, Arc };                  // thicker metal along every weld, or not
struct Wall {
    std::string mat = "2219";
    double t = 3;                                      // mm, each face of a sandwich
    Build build = Build::Plain;
    Weld weld = Weld::Lands;
    double rib = 20, ribW = 3, cell = 150, core = 25;  // mm
    double skirt = 0;                                  // mm over the round tank ends, 0: like t
    bool operator==(const Wall&) const = default;
};
struct Fins {
    double n = 0;                                      // 0: none
    double root = 3, tip = 1.5, span = 1.5, t = 60;    // m, thickness in mm
    std::string mat = "2219";
    bool operator==(const Fins&) const = default;
};
struct Jets {                                          // small thrusters around the hull
    double n = 0;                                      // 0: none
    std::string kind = "r4d";
    bool down = false;                                 // pushing the rocket up, or sideways to turn it
    double fuel = 100;                                 // kg for all of them
    bool operator==(const Jets&) const = default;
};
struct OwnEngine {
    Fluid fuel = Fluid::Methane;
    bool simple = false;                               // a gas generator instead of staged pumps
    double pc = 100, ratio = 30, throat = 200, mix = 3.6;      // bar, , mm, 
    enum Cycle { Pressure, Generator, Staged, Expander };      // what drives the pumps: nothing, a side burner, all the gas, heat from the wall
    struct Inside {
        bool on = false;                               // off: the short formula, as in older files
        Cycle cycle = Generator;
        double lstar = 1.1, contraction = 2.5;         // m of chamber volume over throat area, chamber over throat area
        double bell = 80;                              // % of the length of a plain 15 degree cone
        double injector = 20, film = 0;                // % of the chamber pressure lost there, % of the fuel sprayed along the wall
        bool cooled = true;
        bool tubes = false;                            // round tubes side by side instead of channels milled into one wall
        std::string liner = "copper";                  // see liners()
        double channels = 200, width = 1.2, depth = 4.5, wall = 0.8;     // mm: size of each channel at the throat, and metal between it and the flame
        double coolShare = 100, coolTo = 8;            // % of the fuel that goes through them, and how far down the bell, as a nozzle ratio
        double passes = 1;                             // 2: down through every other channel and back up through the rest
        double rpm = 15000, kPump = 0.7;               // turns a minute of the pumps, share of their power that ends up as pressure
        bool helper = false;                           // a slow pump in front, so that the fast one gets enough pressure to start with
        bool operator==(const Inside&) const = default;
    } inside;
    bool operator==(const OwnEngine&) const = default;
};
enum class Kind { Capsule, Nose, Bay, Tank, Ring, Separator, Engines };
struct Part {
    Kind kind = Kind::Tank;
    std::string id, name;
    std::string real;                                  // piece of a real rocket it was taken from, see realParts()
    double d = 4, L = 4;                               // m
    struct Point { double at = 0, r = 1; bool operator==(const Point&) const = default; };     // 0: lower end, 1: upper end. Radius as a share of d / 2
    std::vector<Point> shape;                          // the side of the part, drawn by hand from the bottom up. Empty: the usual form of its kind
    bool smooth = true;                                // a curve through the points, or straight lines
    Wall wall;
    double cork = 0;                                   // mm of heat layer outside
    // tank
    Fluid fluid = Fluid::Oxygen;
    double fill = 100, p = 3;                          // %, bar
    bool foam = false, share = false;                  // insulated; one end cap together with the tank below
    // crew, cargo, equipment
    double crew = 0, equip = 0, cargo = 0;
    std::string label;
    std::string shield = "pica";
    double shieldT = 60, chutes = 3, chuteD = 35, escapePush = 560, escapeFuel = 1500;     // mm, , m, kN, kg
    // engines
    std::string engine = "sv-b";
    double n = 1;
    OwnEngine own;
    Fins fins;
    Jets jets;
    bool operator==(const Part&) const = default;
};
struct Plan {
    double orbit = 200, wind = 75, gMax = 4, qMax = 35, sf = 1.4;      // km, m/s high up, g, kPa, safety factor
    bool warm = false;                                 // the denser air over a tropical coast
    bool operator==(const Plan&) const = default;
};
// Anything that hangs beside the main stack: a booster, a tank, one engine. It is a small stack of the same parts.
struct Branch {
    std::string id, name = "Side booster";
    std::string on;                                    // id of the part that holds it, in the main stack or in an earlier branch
    double at = 0;                                     // where its lower end sits along that part, 0: lower end, 1: upper end
    std::vector<double> angles{0, 180};                // degrees around the rocket, one copy at each. They need not be even
    double gap = 0.3, lean = 0, roll = 0;              // m between the hulls, degrees outward, degrees around itself
    struct Join {
        std::string mat = "7075";
        double area = 20, n = 3;                       // cm2 of metal in each strut, struts at each end
        bool operator==(const Join&) const = default;
    } join;
    enum When { Never, Empty, Time } drop = Empty;
    double dropT = 120;                                // s after liftoff, for Time
    bool feed = false;                                 // its tanks also feed the engines of the stage that holds it
    std::vector<Part> parts;                           // from the nose down
    bool operator==(const Branch&) const = default;
};
struct Rocket {
    std::string name = "My rocket", note;
    Plan plan;
    std::vector<Material> own;                         // materials somebody made up
    std::vector<Part> parts;                           // from the nose down
    std::vector<Branch> branches;                      // what hangs beside them
};
bool same(const Rocket& a, const Rocket& b);

std::vector<std::pair<double, double>> sideOf(const Part& p);          // the drawn side as many short lines: m above its lower end, radius in m. Empty without a shape
Part make(Kind k, double d, Fluid fluid = Fluid::Oxygen);
struct Ready { const char *id, *name, *note; };
const std::vector<Ready>& readyMade();
Rocket workedOut(Rocket r);                            // the same without any published weight, all of it estimated
Rocket ready(const std::string& id);                   // one of readyMade(), empty if there is none

// The same file for a person and an AI. read() takes anything, keeps every number within what the formulas
// can work with, and says what is wrong in `error` if it is no design at all.
std::string write(const Rocket& r);
bool read(const std::string& text, Rocket& out, std::string& error);
void tidy(Rocket& r);                                  // whole counts, limits, ids that are all different

const Material& materialOf(const Rocket& r, const std::string& id);
Engine engineOf(const Part& p, double tankBar = 3);
const Thruster& thrusterOf(const Part& p);
const char* name(Kind k);
std::string about(const Part& p);                      // what it does, in plain words
std::string whatIf(const Part& p);                     // and what happens when you change it

// ---- What follows from it ----------------------------------------------------------------------

struct Sheet {                         // a wall at the temperature it works at
    const Material* m = nullptr;
    double y = 0, u = 0, yd = 0, ud = 0, weld = 1;     // Pa: typical, and guaranteed
    double hoop = 0, press = 0;                        // m that hold pressure, and weight from above
    double folds = 0, foldsBent = 0;                   // N per m around where it gives way: weight above, and one side from bending
    double R = 1, stiff = 0;                           // m, and N per m that pressure can win back on a smooth wall
    const char* how = "";
    double area = 0;                                   // kg/m2
};
struct RealPart;
struct Item { std::string name; double kg = 0; bool cargo = false; };
struct Check {
    enum What { Burst, Crush, Heat, Shield, Chute, Escape } what = Burst;
    std::string name, unit, when, how, more;
    double ratio = 9, real = 9;                        // against the safety rule, and against really breaking
    double load = 0, can = 0;
    bool broke = false;
};
struct Fail { double t = -1; bool burst = false; double load = 0, can = 0; const char* how = ""; };     // MPa or kN/m
struct Fix { enum What { None, Size, Balance, Foam, Length, Shield, Cork, MoreEngines, Widen } what = None; double value = 0; int stage = 0; };
struct Note {
    bool stop = false;                 // it will not work, or only a warning
    bool blocks = false;               // cannot even be built, so it cannot fly
    std::string part, title, text;
    Fix fix;
};
struct InsideReport {                  // an own engine, worked out from its inside
    Engine engine;
    std::vector<Item> items;                           // what it weighs, piece by piece
    double burnt = 1;                                  // share of the flame that is done before the throat
    double throatHeat = 0, heat = 0;                   // W/m2 at the worst place, W in all
    double wallT = 0, wallLimit = 0, hotAt = 0;        // K, K, m behind the throat
    double wallStress = 0;                             // load over what the hot wall can take
    double coolantOut = 0, coolantWall = 0, sootLimit = 0, coolDrop = 0, ribs = 0;     // K, K, K, bar, mm between two channels
    double power = 0, turbine = 1, pumpFuel = 0, pumpOx = 0, thrown = 0;       // W, pressure ratio, bar, bar, kg/s overboard
    double suction = 0, needsTank = 0;                 // above 1: the pump boils its oxygen. bar for an engine without pumps
    bool fed = true;
    std::vector<Note> wrong;
};
struct Built {                         // one part, worked out
    int stage = 1;                                     // 1 is the lowest
    double y0 = 0, y1 = 0, R = 0, top = 0;             // m, R: the widest radius, top: at the upper end
    double low = 0, waist = 0, steep = 1;              // m at the lower end, m where it is narrowest under load, cosine of its steepest slope
    std::vector<Item> items;
    double dry = 0, prop = 0, cap = 0, cargo = 0, jetFuel = 0;          // kg. jetFuel is part of dry
    double T = 293, area = 0, ends = 0;                // K, m2, m of wall over the round ends
    bool shared = false, sharedUp = false, tooShort = false;
    Sheet w, skirt;
    bool hasEngine = false;
    Engine e;
    double fitNeed = 0, fitHave = 0, finArea = 0;
    int outside = 0;                                   // engines that found no room under the hull and hang on brackets around it
    double wide = 0;                                   // m, radius of the circle that has the area the air meets
    std::vector<Check> checks;
    double worst = 9;
    Fail fail;                                         // the first moment it really breaks, t < 0: never
    double hot = 293;
    const RealPart* real = nullptr;                    // the real piece this was taken from
    bool published = false;                            // still just like it, so its weight is the published one. Otherwise dry is our estimate
};
struct Stage {
    int no = 1;
    double dry = 0, prop = 0, use = 0, left = 0, ox = 0, fuel = 0, wrong = 0, extraOx = 0, extraFuel = 0;
    double F = 0, Fs = 0, flow = 0, least = 1, isp = 0, mix = 0;
    double jetF = 0, jetFlow = 0, jetUse = 0;          // thrusters that push it up
    double count = 0, d = 0;
    double m0 = 0, m1 = 0, dv = 0, twr = 0, burn = 0;
    int engine = -1;                                   // part with the engine that sets the mixture
};
struct Moment {                        // one look at the climb
    double t, h, v, va, vr, vh, q, M, g, F, Dg, m, used, p, T, rho, down, tilt;
    int stage;
    struct Side { double m, F; bool on; };             // kg and N of all copies of one branch
    std::vector<Side> sides = {};
};
struct Climb {
    bool any = false, ok = false, noLift = false, fell = false;
    double t = 0, h = 0, vh = 0, left = 0, miss = 0, kick = 0;
    double maxQ = 0, tQ = 0, hQ = 0, maxG = 0, lostGravity = 0, lostDrag = 0;
    int stage = 0;
    struct Drop { double t, h, v; };
    std::vector<Drop> drops;
    std::vector<double> gone;          // s when each branch lets go, -1: it stays
    std::vector<Moment> track;
};
struct Load { double t, F, M, outside, head; };        // N, Nm, Pa, Pa: what one part carries at one moment
struct Entry { double heat = 0, g = 0, back = 290, surface = 290, worn = 0; };         // W/m2, , K, K, mm
struct Hung;
struct Report {
    std::vector<Built> parts;
    std::vector<Hung> branches;        // like Rocket::branches
    Vec3 balance;                      // m, where the whole full rocket balances. x and z: how far beside the middle
    std::vector<Stage> stages;
    double height = 0, mass = 0, dry = 0, cargo = 0, dv = 0;
    Climb climb;
    std::vector<std::vector<Load>> loads;
    double shapeDrag = 0;              // m2 of extra drag area at supersonic speed because of drawn shapes, below 0: slimmer than usual
    double tip = 0, tipT = 0;          // share of all steering that uneven weight and push use up, 1: it tips over
    double steer = 99, steerT = 0;     // how much stronger the steering is than the wind
    Entry entry;
    std::vector<Note> notes;           // the worst first
    std::vector<std::string> madeUp;
    int breaks = -1;                   // the part that gives way first
    double breaksAt = 0;
    enum State { Good, Warn, Stop } state = Stop;
    bool canFly() const;               // it can be built and has something to burn
    bool canStand() const;             // it can be built. A test flight then shows what happens, if anything
};

InsideReport lookInside(const OwnEngine& e, double tankBar);           // tankBar: pressure in the tanks that feed it
double tankBar(const std::vector<Part>& stack, int engine);              // the least pressure in the tanks above these engines, in the same stage
Report analyze(const Rocket& r);
Rocket lightest(const Rocket& r, const std::string& only = "");        // the thinnest walls that pass, everywhere or for one part
Rocket balanced(const Rocket& r, int stage);                           // fuel tanks to match the oxygen
bool apply(Rocket& r, const Note& n);                                  // do what the note proposes
void fillTo(Rocket& r, size_t tank, double kg);                        // sets the length, or the fill of a tank that cannot get any shorter
const char* label(Fix::What f);                                        // for a button that does it

struct Hung {                          // a branch, worked out
    Report built;                      // one copy: its parts and stages
    int stage = 0, host = -1;          // index of the stage it hangs on, and of the main part in the end
    struct Seat { Vec3 foot, up, in; };    // lower end of its axis, and where its nose points, and towards the hull that holds it. y is up from the bottom of the main stack
    std::vector<Seat> seats;           // every copy, also those that a copied holder brings along
    double struts = 0;                 // kg for one copy
    double use = 0;                    // kg one copy can burn
    bool borrows = false;              // engines without tanks: they drink from the stage that holds them
    double strut = 0, strutCan = 0, strutT = 0;                    // MPa in the worst strut on the way up, what tears it, and when
    double kg() const { return built.mass + struts; }
};

struct Sky { double T, p, rho, a; };
Sheet sheetOf(const Rocket& r, const Wall& w, double R, double T);
Fail breaking(const Rocket& r, const Part& p, const Built& o, const Load& l, double strength = 1);     // t < 0: it holds
int under(int n, double nozzle, double bay);                           // how many of n nozzles go under the hull. The others hang around it
Vec3 seat(int n, double nozzle, double bay, int k);                    // where nozzle k of n sits, y = 0
double warm(const Part& p, const Built& o, double T, const Sky& s, double speed, double x, bool wet, double dt);     // K the skin has after dt, x m behind the nose
double windAt(double most, double h);                                  // m/s, the storm every rocket is checked against
Sky sky(double h, bool warm);

// ---- Pieces of real rockets --------------------------------------------------------------------

// A piece is one part or several in a row, such as a stage. As long as all of them are there, in order and unchanged,
// together they weigh what was published. How that is spread over them is our estimate, and so are the walls.
// Only the name, the cargo and how full a tank is may differ. Anything else, and the builder works the weight out again.
struct RealPart {
    enum What { Stage, Fairing, Between, Ring } what = Stage;
    std::string id, name, about;                       // about: one sentence for people
    std::vector<Part> parts;                           // from the nose down, ready to put in a rocket
    double kg = 0, low = 0, high = 0;                  // published, and how far apart the sources are
    const char *source = "", *url = "";
};
const std::vector<RealPart>& realParts();
const RealPart* realPart(const std::string& id);       // null: there is none
size_t addReal(Rocket& r, size_t at, const std::string& id);           // puts all its parts before part `at`, gives back how many
std::string weightNote(const Built& o);                // where the weight of a part comes from, one or two sentences

// ---- Real stages, to see how far off the weights are --------------------------------------------

struct RealStage {
    std::string name;
    Rocket rocket;                                     // real sizes, fuel, metal and engines. The walls are the builder's
    int stage = 1;
    std::vector<int> without;                          // parts that the published weight leaves out
    double kg = 0, low = 0, high = 0;                  // the weight we compare with, and how far apart the sources are
    bool tuned = false;                                // the formulas were adjusted while looking at this one
    const char* source = "";
};
const std::vector<RealStage>& realStages();            // a second of work the first time
double emptyWeight(const RealStage& s, const Report& R);

std::string whole(double x);           // 12,345
std::string tenth(double x);           // 12.3
std::string weight(double kg);         // 950 kg, 1.2 t, 130 t

}  // namespace salvus::rocket
