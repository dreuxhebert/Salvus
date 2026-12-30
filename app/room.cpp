#include "room.hpp"

#include <algorithm>

namespace salvus {

double wallRadius(double z) { return std::min(1.97, 2.12 - (kFloor - z - 1.1) * 0.3636 - 0.15); }   // follows the hull in models.cpp
Vec3 wallAt(double a, double z, double in) { const double r = wallRadius(z) - in; return {r * std::cos(a), r * std::sin(a), z}; }

const std::array<double, 8> kWindows{kPi / 2 - 1.15, kPi / 2 - 0.45, kPi / 2 + 0.45, kPi / 2 + 1.15,
                                     -kPi / 2 - 1.15, -kPi / 2 - 0.45, -kPi / 2 + 0.45, -kPi / 2 + 1.15};

// ---- Where everything on the console is ---------------------------------------------------------

namespace {

constexpr double kTilt = 0.33;                                  // the displays lean back, to face the eyes
const Quat kConsoleTurn = axisAngle({1, 0, 0}, -kTilt);
const Mount kConsole{{0, 0.415, -0.795}, kConsoleTurn};
const Mount kShelf{{0, 0.092, -0.640}, axisAngle({1, 0, 0}, -0.98)};   // the sloping switch panel under them
Mount sideOf(double s) { return {{s * 1.015, 0.415, -0.760}, axisAngle({0, 1, 0}, -s * 0.20) * kConsoleTurn}; }
Mount sideShelf(double s) { return {{s * 1.015 - s * 0.030, 0.092, -0.610}, axisAngle({0, 1, 0}, -s * 0.20) * kShelf.rot}; }
constexpr double kLampX = -0.3445, kLampStep = 0.053;             // warning lights along the brow
Mount on(const Mount& m, double x, double y, double z = 0) { return {m.out(x, y, z), m.rot}; }

constexpr double kUpper = 0.034, kLower = -0.046, kStep = 0.056;           // two rows of switches
std::vector<KnobInfo> listKnobs() {
    std::vector<KnobInfo> all;
    const Mount left = sideShelf(-1), right = sideShelf(1), brow{kConsole.out(0, kDisplayH + 0.049, 0.004), kConsoleTurn};
    using K = KnobInfo;
    auto put = [&](Switch s, const Mount& shelf, double x, double y, const char* label) {
        const SwitchInfo& i = info(s);
        all.push_back({s == Switch::Escape ? K::Handle : i.once ? K::Button : K::Toggle, K::Flips, s, on(shelf, x, y, s == Switch::Escape ? 0.012 : 0.004), label, i.guarded && s != Switch::Escape});
    };
    auto row = [&](const Mount& shelf, double x, double y, std::initializer_list<std::pair<Switch, const char*>> list, double step = kStep) {
        for (const auto& [s, label] : list) { put(s, shelf, x, y, label); x += step; }
    };
    // Left of the escape handle: what the commander reaches
    row(kShelf, -0.590, kUpper, {{Switch::Main1, "MAIN 1"}, {Switch::Main2, "MAIN 2"}, {Switch::Main3, "MAIN 3"}});
    row(kShelf, -0.405, kUpper, {{Switch::BoosterBottle, "BOOSTER"}, {Switch::ShipBottle, "SHIP"}}, 0.065);
    row(kShelf, -0.265, kUpper, {{Switch::DumpFuel, "DUMP"}});
    row(kShelf, -0.165, kUpper, {{Switch::ComeHomeNow, "HOME"}});
    row(kShelf, -0.590, kLower, {{Switch::PodA, "GROUP A"}, {Switch::PodB, "GROUP B"}, {Switch::PodC, "GROUP C"}, {Switch::PodD, "GROUP D"}});
    row(kShelf, -0.335, kLower, {{Switch::Computer1, "COMP 1"}, {Switch::Computer2, "COMP 2"}, {Switch::Computer3, "BACKUP"}});
    // Right of it: what the pilot reaches
    row(kShelf, 0.165, kUpper, {{Switch::SplitStage, "SPLIT"}, {Switch::BackupSplit, "BACKUP"}}, 0.065);
    row(kShelf, 0.330, kUpper, {{Switch::Drogues, "SMALL"}, {Switch::Mains, "MAIN"}}, 0.065);
    row(kShelf, 0.500, kUpper, {{Switch::Legs, "LEGS"}});
    row(kShelf, 0.590, kUpper, {{Switch::PowerSaver, "SAVER"}});
    row(kShelf, 0.165, kLower, {{Switch::FuelCellA, "CELL A"}, {Switch::FuelCellB, "CELL B"}, {Switch::BusTie, "JOIN"}, {Switch::CapsuleBattery, "BATTERY"}});
    row(kShelf, 0.590 - kStep, kLower, {{Switch::CabinAir, "AIR"}, {Switch::SuitsSealed, "SUITS"}});
    put(Switch::Escape, kShelf, 0, -0.004, "ESCAPE");
    // The engineer's side: cooling and tank gas
    row(right, -0.170, kUpper, {{Switch::PumpA, "PUMP A"}, {Switch::PumpB, "PUMP B"}, {Switch::CoolantValveA, "VALVE A"}, {Switch::CoolantValveB, "VALVE B"}});
    row(right, 0.115, kUpper, {{Switch::OxygenGas, "OXYGEN"}, {Switch::MethaneGas, "METHANE"}});
    // On the brow over the displays, within reach of both pilots
    for (double x : {-0.430, 0.430}) all.push_back({K::Button, K::Acknowledges, {}, on(brow, x, 0), "MASTER ALARM", false});
    all.push_back({K::Button, K::Silences, {}, on(brow, 0.545, 0), "SILENCE", false});
    // The specialist's side: the docking gear
    row(left, -0.165, kLower, {{Switch::NoseCover, "COVER"}, {Switch::DockingRing, "RING"}, {Switch::DockingHooks, "HOOKS"}, {Switch::Hatch, "HATCH"}, {Switch::DockingLights, "LIGHTS"}});
    all.push_back({K::Toggle, K::Lamps, {}, on(left, -0.165, kUpper, 0.004), "LAMPS", false});
    return all;
}

}  // namespace

const std::array<Mount, kDisplays> kDisplayAt{sideOf(-1), on(kConsole, -0.430, 0), kConsole, on(kConsole, 0.430, 0), sideOf(1)};
const std::array<Sheet, kSheets> kPageKeyOrder{Sheet::Flight, Sheet::Orbit, Sheet::Burn, Sheet::Docking, Sheet::Engines, Sheet::Tanks, Sheet::Thrusters, Sheet::Power, Sheet::Cooling,
                                               Sheet::Cabin, Sheet::Shield, Sheet::Chutes, Sheet::Cameras, Sheet::Radio, Sheet::Timeline, Sheet::Checklist, Sheet::Alarms};
const std::array<const char*, kSheets> kPageKeyNames{"FLY", "ORB", "BURN", "DOCK", "ENG", "TNK", "THR", "PWR", "COOL", "AIR", "SHLD", "CHUT", "CAM", "COM", "TIME", "CHK", "ALRM"};
const std::vector<KnobInfo> kKnobs = listKnobs();

const char* KnobInfo::about() const {
    switch (does) {
        case Flips: return info(flips).label;
        case Acknowledges: return "Master alarm: I have seen it";
        case Silences: return "Stop the sound. The lights stay on";
        case Lamps: return "Cabin lamps";
    }
    return "";
}

namespace { const std::array<const char*, kLamps> kLampNames{"FIRE", "ENGINES", "TANKS", "STAGES", "SPIN", "THRUSTERS", "POWER", "COMPUTER", "COOLING", "CABIN AIR", "SHIELD", "CHUTES", "DOCKING", "SENSORS"}; }

Lamp lampOf(const Alert& a) {
    switch (a.id) {
        case AlarmId::Fire: return Lamp::Fire;
        case AlarmId::StageStuck: return Lamp::Stages;
        case AlarmId::SpinHigh: case AlarmId::SpinCreeping: return Lamp::Spin;
        case AlarmId::Computer1: case AlarmId::Computer2: case AlarmId::Computer3: case AlarmId::NoComputer: return Lamp::Computer;
        case AlarmId::SensorsDisagree: case AlarmId::SignalLost: return Lamp::Sensors;
        default: break;
    }
    switch (a.page) {
        case Page::Engines: return Lamp::Engines;
        case Page::Tanks: return Lamp::Tanks;
        case Page::Power: return Lamp::Power;
        case Page::Cooling: return Lamp::Cooling;
        case Page::Cabin: return Lamp::CabinAir;
        case Page::Thrusters: return Lamp::Thrusters;
        case Page::Shield: return Lamp::Shield;
        case Page::Chutes: return Lamp::Chutes;
        case Page::Docking: return Lamp::Docking;
        default: return Lamp::Sensors;
    }
}

// ---- Paint and small parts -------------------------------------------------------------------------

namespace {

const Paint kBlanket = paint(202, 201, 196, kPadding, 0.88f), kRib = paint(205, 207, 209, kPanel, 0.42f), kDark = paint(38, 41, 46, kPanel, 0.55f);
const Paint kBlackPart = paint(20, 22, 25, kPart, 0.42f), kAlloy = paint(158, 162, 168, kPart, 0.32f, 0.88f), kSatin = paint(120, 124, 130, kPart, 0.48f, 0.80f);
const Paint kLocker = paint(196, 198, 200, kPanel, 0.50f), kGrey = paint(112, 118, 126, kPanel, 0.55f), kFace = paint(58, 63, 70, kPanel, 0.58f);
const Paint kSeatCloth = paint(34, 37, 43, kCloth, 0.88f), kSeatShell = paint(176, 180, 185, kPanel, 0.38f), kBag = paint(126, 129, 124, kCloth, 0.92f);
const Paint kRail = paint(36, 74, 132, kPart, 0.42f, 0.25f), kBelt = paint(140, 143, 148, kWebbing, 0.8f), kRubber = paint(16, 17, 19, kPart, 0.80f);
const Paint kRed = paint(158, 20, 16, kPart, 0.35f), kYellow = paint(214, 158, 22, kPart, 0.42f), kVelcro = paint(196, 192, 178, kCloth, 0.98f);
const Color kInk{42, 46, 52, 255}, kPrint{208, 214, 220, 255};

// A box with one flat bevel, for the hundreds of small things
void bevel(MeshBuilder& b, Vec3 c, Vec3 h, double r, const Paint& p, Quat q = {}) {
    r = std::min({r, h.x * 0.95, h.y * 0.95, h.z * 0.95});
    auto at = [&](double x, double y, double z) { return c + q.rotate({x, y, z}); };
    auto face = [&](Vec3 a, Vec3 d, Vec3 e, Vec3 f) {     // wound so that it faces away from the middle
        if (dot(cross(d - a, e - a), a - c) < 0) b.quad(f, e, d, a, p); else b.quad(a, d, e, f, p);
    };
    const double x = h.x - r, y = h.y - r, z = h.z - r;
    for (double s : {-1.0, 1.0}) {
        face(at(s * h.x, -y, -z), at(s * h.x, y, -z), at(s * h.x, y, z), at(s * h.x, -y, z));
        face(at(-x, s * h.y, -z), at(x, s * h.y, -z), at(x, s * h.y, z), at(-x, s * h.y, z));
        face(at(-x, -y, s * h.z), at(x, -y, s * h.z), at(x, y, s * h.z), at(-x, y, s * h.z));
        for (double t : {-1.0, 1.0}) {
            face(at(s * h.x, t * y, -z), at(s * h.x, t * y, z), at(s * x, t * h.y, z), at(s * x, t * h.y, -z));
            face(at(s * h.x, -y, t * z), at(s * h.x, y, t * z), at(s * x, y, t * h.z), at(s * x, -y, t * h.z));
            face(at(-x, s * h.y, t * z), at(x, s * h.y, t * z), at(x, s * y, t * h.z), at(-x, s * y, t * h.z));
            for (double u : {-1.0, 1.0}) {
                const Vec3 a = at(s * h.x, t * y, u * z), d = at(s * x, t * h.y, u * z), e = at(s * x, t * y, u * h.z);
                if (dot(cross(d - a, e - a), a - c) < 0) b.triangle(a, e, d, p); else b.triangle(a, d, e, p);
            }
        }
    }
}
void bevel(MeshBuilder& b, const Mount& m, Vec3 c, Vec3 h, double r, const Paint& p) { bevel(b, m.out(c.x, c.y, c.z), h, r, p, m.rot); }
void soft(MeshBuilder& b, const Mount& m, Vec3 c, Vec3 h, double r, const Paint& p) { softBox(b, m.out(c.x, c.y, c.z), h, r, p, m.rot); }
void rod(MeshBuilder& b, const Mount& m, Vec3 a, Vec3 c, double r, const Paint& p, int sides = 12, double end = -1) { b.tube(m.out(a.x, a.y, a.z), m.out(c.x, c.y, c.z), r, p, sides, end); }
void screw(MeshBuilder& b, const Mount& m, double x, double y, double z, double r = 0.0035) { rod(b, m, {x, y, z - 0.002}, {x, y, z + 0.0016}, r, kAlloy, 8, r * 0.75); }

// On the wall: z points into the room, y is as close to `up` as the wall allows
Mount onWall(double a, double z, double in = 0, Vec3 up = {0, 0, -1}) {
    const Vec3 n = normalize(Vec3{-std::cos(a), -std::sin(a), 0.342});
    return {wallAt(a, z) + n * in, lookAlong(reject(up, n), n)};
}
// A rail to pull yourself along, on two feet
void rail(MeshBuilder& b, const Mount& m, double half, bool upright = false) {
    auto at = [&](double t, double out) { return upright ? m.out(0, t, out) : m.out(t, 0, out); };
    b.pipe({at(-half, 0), at(-half, 0.036), at(-half + 0.012, 0.050), at(half - 0.012, 0.050), at(half, 0.036), at(half, 0)}, 0.0095, kRail, 12);
    for (double s : {-1.0, 1.0}) b.tube(at(s * half, -0.002), at(s * half, 0.007), 0.019, kSatin, 14);
}
// Cables strapped to the wall every so often
void loom(MeshBuilder& b, const std::vector<Vec3>& path, Vec3 side, int cables, double thick, int seed) {
    const Paint kinds[] = {paint(196, 190, 170, kCloth, 0.8f), kRubber, paint(150, 152, 154, kWebbing, 0.6f), paint(84, 96, 120, kCloth, 0.8f), paint(196, 190, 170, kCloth, 0.8f)};
    for (int i = 0; i < cables; ++i) {
        std::vector<Vec3> p;
        for (size_t k = 0; k < path.size(); ++k) {
            const double wob = 0.16 * thick * std::sin(double(k) * 1.7 + i * 2.1 + seed);
            p.push_back(path[k] + side * ((i - (cables - 1) / 2.0) * thick * 1.9 + wob));
        }
        b.pipe(p, thick * (i % 3 == 1 ? 0.72 : 0.92), kinds[(i + seed) % 5], 8);
    }
    for (size_t k = 1; k + 1 < path.size(); k += 2) {
        const Vec3 d = normalize(path[k + 1] - path[k - 1]), n = normalize(cross(d, side));
        bevel(b, path[k], Vec3{thick * cables * 1.02, 0.008, thick * 1.35}, 0.003, kSatin, lookAlong(d, n));
    }
}
// Slots that air comes out of
void vent(MeshBuilder& b, const Mount& m, double w, double h) {
    bevel(b, m, {0, 0, 0.004}, {w, h, 0.007}, 0.005, kGrey);
    bevel(b, m, {0, 0, 0.0095}, {w - 0.012, h - 0.012, 0.002}, 0.001, kRubber);
    const int n = std::max(3, int((h - 0.012) / 0.0065));
    for (int i = 0; i < n; ++i) bevel(b, m, {0, lerp(-h + 0.018, h - 0.018, i / (n - 1.0)), 0.013}, {w - 0.013, 0.0022, 0.0035}, 0.001, kSatin);
    for (double s : {-1.0, 1.0}) for (double t : {-1.0, 1.0}) screw(b, m, s * (w - 0.006), t * (h - 0.006), 0.011, 0.0028);
}
// A cupboard door with two latches
void locker(MeshBuilder& b, const Mount& m, double w, double h, double deep, int seed) {
    soft(b, m, {0, 0, -deep / 2}, {w, h, deep / 2}, 0.010, kGrey);
    soft(b, m, {0, 0, 0.004}, {w - 0.007, h - 0.007, 0.009}, 0.007, kLocker);
    for (double s : {-1.0, 1.0}) {
        bevel(b, m, {s * (w * 0.55), h - 0.030, 0.014}, {0.020, 0.013, 0.004}, 0.003, kSatin);
        bevel(b, m, {s * (w * 0.55), h - 0.027, 0.019}, {0.013, 0.006, 0.003}, 0.002, kBlackPart);
        for (double t : {-1.0, 1.0}) screw(b, m, s * (w - 0.017), t * (h - 0.017), 0.0135, 0.003);
    }
    if (seed % 2) for (double x : {-0.3, 0.3}) bevel(b, m, {x * w, -h * 0.55, 0.0135}, {0.024, 0.016, 0.0012}, 0.001, kVelcro);
}

}  // namespace

// ---- Printed words --------------------------------------------------------------------------------------

int Room::word(const std::string& s) {
    const auto it = std::find(words_.begin(), words_.end(), s);
    if (it != words_.end()) return int(it - words_.begin());
    words_.push_back(s);
    return int(words_.size()) - 1;
}

void Room::sign(MeshBuilder& b, const std::string& s, const Mount& m, double height, Color c, int cells, double align) {
    constexpr int kAcross = kTexW / kWordW;
    const int cell = word(s);
    const double half = height * 4 * cells, u0 = double(cell % kAcross * kWordW) / kTexW, u1 = u0 + double(kWordW * cells) / kTexW;
    const double v1 = 1 - double(kDisplayPxH + cell / kAcross * kWordH) / kTexH, v0 = v1 - double(kWordH) / kTexH, x = align * half;
    const Vec3 q[4] = {m.out(x - half, -height / 2), m.out(x + half, -height / 2), m.out(x + half, height / 2), m.out(x - half, height / 2)};
    const double uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
    for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k], m.rot.rotate({0, 0, 1}), uv[k][0], uv[k][1], {c, 0, 0.6f, Surface(kLabel)});
}

void Room::drawWords(Hud& hud, Texture2D logo) const {
    DrawRectangle(0, kDisplayPxH, kTexW, kTexH - kDisplayPxH, BLACK);
    constexpr int kAcross = kTexW / kWordW;
    for (size_t i = 0; i < words_.size(); ++i) {
        const std::string& s = words_[i];
        const float x = float(int(i) % kAcross * kWordW), y = float(kDisplayPxH + int(i) / kAcross * kWordH);
        if (s == "@logo") {
            const Rectangle src{kLogo.u * float(logo.width), kLogo.v * float(logo.height), kLogo.w * float(logo.width), kLogo.h * float(logo.height)};
            const float tall = 58, wide = tall * kLogo.aspect;
            DrawTexturePro(logo, src, {x + kWordW - wide / 2, y + 3, wide, tall}, {0, 0}, 0, WHITE);
        } else hud.text(s, x + kWordW / 2, y + 3, 60, WHITE, true, 0.5f);
    }
}

// ---- Building it -------------------------------------------------------------------------------------------

void Room::load() {
    MeshBuilder b, pane, text;
    words_ = {"@logo", ""};           // the logo takes two cells
    shell(b, pane, text);
    nose(b, text);
    stowage(b, text);
    seats(b, text);
    console(b, text);
    room = b.upload();
    panes = pane.upload();
    words = text.upload();

    // The bat of a toggle switch, hinged at the origin and pointing out of the panel
    b.tube({0, 0, -0.002}, {0, 0, 0.017}, 0.0021, kAlloy, 10, 0.0030);
    b.sphere({0, 0, 0.0178}, 0.0034, kAlloy, 10);
    lever_ = b.upload();
    {   // A see-through red cover would look like a toy, so it is a red metal hood, hinged at its upper edge
        const Paint hood = paint(170, 24, 18, kButton, 0.38f);
        bevel(b, {0, -0.021, 0.0225}, {0.0155, 0.0215, 0.0016}, 0.001, hood);
        for (double s : {-1.0, 1.0}) bevel(b, {s * 0.0148, -0.021, 0.0115}, {0.0012, 0.0205, 0.0115}, 0.0006, hood);
        bevel(b, {0, -0.0425, 0.014}, {0.0150, 0.0012, 0.0095}, 0.0006, hood);
        bevel(b, {0, -0.0445, 0.0215}, {0.0075, 0.0035, 0.0014}, 0.001, hood);
        cover_ = b.upload();
    }
    {   // The moving halves of the sticks, hinged at the origin
        const Mount m{};
        b.pipe({{0, 0.020, 0}, {0, 0.050, 0.002}, {0, 0.076, 0.001}, {0, 0.100, -0.005}}, 0.0175, kBlackPart, 16);
        b.sphere({0, 0.102, -0.006}, 0.0215, kBlackPart, 12);
        rod(b, m, {0.006, 0.118, -0.004}, {0.006, 0.126, -0.004}, 0.0055, kRed, 10);
        rod(b, m, {-0.008, 0.118, -0.006}, {-0.008, 0.125, -0.006}, 0.0045, kAlloy, 10);
        turnGrip_ = b.upload();
        rod(b, m, {0, 0, 0.012}, {0, 0.050, -0.004}, 0.006, kAlloy);
        rod(b, m, {-0.024, 0.052, -0.005}, {0.024, 0.052, -0.005}, 0.0125, kBlackPart, 14);
        pushGrip_ = b.upload();
    }
    softBox(b, {0, 0, 0.0035}, {0.0125, 0.0125, 0.0065}, 0.003, paint(206, 210, 214, kButton, 0.35f));
    button_ = b.upload();
    softBox(b, {0, 0, 0.0035}, {0.0125, 0.0125, 0.0065}, 0.003, paint(190, 26, 18, kButton, 0.35f));
    red_ = b.upload();
    // Escape handle: a striped bar on two posts, pulled towards the crew
    for (double x : {-0.044, 0.044}) {
        b.tube({x, 0, -0.03}, {x, 0, 0.006}, 0.0062, kAlloy, 14);
        b.tube({x, 0, -0.004}, {x, 0, 0.001}, 0.0105, kBlackPart, 18);
    }
    b.pipe({{-0.044, 0, 0.004}, {-0.044, 0, 0.030}, {-0.041, 0, 0.037}, {-0.034, 0, 0.040}, {0, 0, 0.041}, {0.034, 0, 0.040}, {0.041, 0, 0.037}, {0.044, 0, 0.030}, {0.044, 0, 0.004}}, 0.0088, paint(255, 200, 0, kHazard, 0.42f), 16);
    handle_ = b.upload();
    const Color lit[] = {{255, 60, 44, 255}, {255, 196, 60, 255}, {220, 232, 244, 255}};
    for (int i = 0; i < kLamps; ++i) for (int k = 0; k < 3; ++k) {
        sign(b, kLampNames[size_t(i)], on(kConsole, kLampX + i * kLampStep, kDisplayH + 0.049, 0.0098), 0.0125, lit[k]);
        lamp_[i][k] = b.upload();
    }

    // The soft toy every crew hangs up to see when they are weightless
    toy = sculpt({-0.075, -0.085, -0.075}, {0.075, 0.075, 0.075}, 0.0030,
        [](Vec3 p) {
            double d = length(Vec3{p.x, (p.y - 0.022) * 1.08, p.z}) - 0.040;
            for (int i = 0; i < 8; ++i) {
                const double a = i * kPi / 4 + kPi / 8;
                const Vec3 o{std::cos(a), 0, std::sin(a)};
                auto leg = [&](Vec3 q, Vec3 r, double ra, double rb) {
                    const Vec3 e = r - q;
                    const double t = clamp(dot(p - q, e) / dot(e, e), 0, 1), k = length(p - q - e * t) - lerp(ra, rb, t);
                    const double h = std::max(0.014 - std::abs(d - k), 0.0) / 0.014;
                    d = std::min(d, k) - h * h * 0.0035;
                };
                leg(o * 0.018 + Vec3{0, -0.006, 0}, o * 0.040 + Vec3{0, -0.040, 0}, 0.013, 0.010);
                leg(o * 0.040 + Vec3{0, -0.040, 0}, o * 0.058 + Vec3{0, -0.052, 0}, 0.010, 0.007);
            }
            return d;
        },
        [](Vec3 p) {
            const Vec3 q{std::abs(p.x), p.y, p.z};
            if (length(q - Vec3{0.016, 0.026, 0.037}) < 0.0075) return paint(16, 16, 18, kPart, 0.15f);
            return p.y < -0.030 ? paint(226, 196, 180, kCloth, 0.95f) : paint(196, 92, 74, kCloth, 0.95f);
        });
    b.tube({0, 0, 0}, {0, 1, 0}, 0.0016, kBelt, 6);
    thread = b.upload();
}

// Walls with real holes where the windows are, so that sunlight falls through them
void Room::shell(MeshBuilder& b, MeshBuilder& pane, MeshBuilder& text) {
    constexpr double kBack = 0.36, kFront = -2.08, kTall = 0.30, kWide = 0.155;
    std::vector<double> as, zs;
    for (int i = 0; i < 120; ++i) as.push_back(-kPi + 2 * kPi * i / 120);
    for (double w : kWindows) for (double s : {-kWide, kWide}) as.push_back(std::remainder(w + s, 2 * kPi));
    std::sort(as.begin(), as.end());
    as.push_back(kPi);
    for (int i = 0; i <= 20; ++i) zs.push_back(lerp(kBack, kFront, i / 20.0));
    for (double s : {-kTall, kTall}) zs.push_back(kWindowZ + s);
    std::sort(zs.begin(), zs.end());
    auto inWindow = [&](double a, double z) {
        return std::abs(z - kWindowZ) < kTall && std::any_of(kWindows.begin(), kWindows.end(), [&](double w) { return std::abs(std::remainder(a - w, 2 * kPi)) < kWide; });
    };
    for (size_t i = 0; i + 1 < as.size(); ++i) for (size_t j = 0; j + 1 < zs.size(); ++j) {
        if (as[i + 1] - as[i] < 1e-6 || zs[j + 1] - zs[j] < 1e-6 || inWindow((as[i] + as[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2)) continue;
        auto put = [&](double a, double z) { b.vertexAt(wallAt(a, z), normalize(Vec3{-std::cos(a), -std::sin(a), 0.3636}), a * 1.7, z, kBlanket); };
        put(as[i], zs[j]); put(as[i + 1], zs[j]); put(as[i + 1], zs[j + 1]);
        put(as[i], zs[j]); put(as[i + 1], zs[j + 1]); put(as[i], zs[j + 1]);
    }
    int number = 0;
    for (double w : kWindows) {
        auto rim = [&](double t, double grow, double in) {      // a rounded rectangle, all the way round for t = 0..1
            const double hw = 0.215 + grow, hh = 0.275 + grow, r = 0.11 + grow, e = 2 * kPi * t;
            const double x = (std::cos(e) > 0 ? 1 : -1) * (hw - r) + r * std::cos(e), y = (std::sin(e) > 0 ? 1 : -1) * (hh - r) + r * std::sin(e);
            return wallAt(w + x / 1.53, kWindowZ + y, in);
        };
        constexpr int n = 64;
        const double steps[][2] = {{0.082, 0.0}, {0.078, 0.020}, {0.060, 0.026}, {0.034, 0.026}, {0.030, 0.020}, {0.010, 0.018}, {0.0, 0.006}, {-0.004, -0.05}, {-0.012, -0.055}, {-0.012, -0.10}, {-0.020, -0.105}, {-0.020, -0.17}};
        for (int i = 0; i < n; ++i) {
            const double t0 = double(i) / n, t1 = double(i + 1) / n;
            for (size_t k = 0; k + 1 < std::size(steps); ++k)
                b.quad(rim(t0, steps[k][0], steps[k][1]), rim(t1, steps[k][0], steps[k][1]), rim(t1, steps[k + 1][0], steps[k + 1][1]), rim(t0, steps[k + 1][0], steps[k + 1][1]),
                       k < 3 ? kRib : k == 3 || k == 4 ? kRubber : k < 8 ? kSatin : kDark);
            pane.triangle(wallAt(w, kWindowZ, -0.10), rim(t0, -0.02, -0.10), rim(t1, -0.02, -0.10), paint(255, 255, 255, kPane, 0.02f));
            if (i % 4 == 2) b.tube(rim(t0, 0.047, 0.024), rim(t0, 0.047, 0.030), 0.0055, kAlloy, 8);
        }
        ++number;
        const Mount tag{onWall(w, kWindowZ + 0.40, 0.012, std::sin(w) > 0 ? Vec3{0, 0, -1} : Vec3{0, 0, 1})};
        bevel(b, tag, {0, 0, 0}, {0.050, 0.013, 0.002}, 0.001, kFace);
        sign(text, "WINDOW " + std::to_string(number), on(tag, 0, 0, 0.0028), 0.014, kPrint);
    }
    // Ribs with bolts, and hoops, holding it all together
    for (double a : {kPi / 2, kPi / 2 - 0.80, kPi / 2 + 0.80, kPi / 2 - 1.50, kPi / 2 + 1.50, -kPi / 2, -kPi / 2 - 0.80, -kPi / 2 + 0.80})
        for (int i = 0; i < 6; ++i) {
            const double z = lerp(kBack, kFront, (i + 0.5) / 6), half = (kBack - kFront) / 12 * 1.064;
            const Mount m = onWall(a, z);
            bevel(b, m, {0, 0, 0.010}, {0.034, half, 0.012}, 0.006, kRib);
            bevel(b, m, {0, 0, 0.026}, {0.011, half, 0.006}, 0.004, kRib);
            for (double s : {-1.0, 1.0}) for (int k = -2; k <= 2; ++k) screw(b, m, s * 0.022, k * half * 0.42, 0.0215, 0.0045);
        }
    auto hoop = [&](double z, double in, double r, const Paint& p) {
        std::vector<Vec3> pts;
        for (int i = 0; i <= 96; ++i) pts.push_back(wallAt(2 * kPi * i / 96, z, in));
        b.pipe(pts, r, p, 10);
    };
    hoop(-0.78, 0.010, 0.022, kRib); hoop(-1.62, 0.010, 0.022, kRib); hoop(0.20, 0.02, 0.03, kDark);
    for (int i = 0; i < 48; ++i) for (double z : {-0.78, -1.62}) { const Mount m = onWall(2 * kPi * i / 48, z, 0.030); screw(b, m, 0, 0, 0, 0.0045); }
    // Back wall and floor
    std::vector<Vec3> rim;
    for (int i = 0; i <= 64; ++i) rim.push_back(wallAt(2 * kPi * i / 64, kBack));
    for (int i = 0; i < 64; ++i) for (const Vec3& v : {Vec3{0, 0, kBack}, rim[size_t(i)], rim[size_t(i + 1)]}) b.vertexAt(v, {0, 0, -1}, v.x, v.y, kBlanket);
    for (int i = -2; i <= 2; ++i) bevel(b, {i * 0.68, 0.05, kBack - 0.02}, {0.018, 1.55 - 0.18 * std::abs(i), 0.018}, 0.008, kRib);
    for (double y : {-0.62, 1.02}) bevel(b, {0, y, kBack - 0.02}, {1.52, 0.018, 0.016}, 0.008, kRib);
    for (int i = 0; i < 8; ++i) {
        const double z0 = lerp(kBack, -1.0, i / 8.0), z1 = lerp(kBack, -1.0, (i + 1) / 8.0), y = -0.88;
        const double w0 = std::sqrt(wallRadius(z0) * wallRadius(z0) - y * y), w1 = std::sqrt(wallRadius(z1) * wallRadius(z1) - y * y);
        b.quad({-w0, y, z0}, {w0, y, z0}, {w1, y, z1}, {-w1, y, z1}, kDark);
    }
    for (int i = -3; i <= 3; ++i) bevel(b, {i * 0.36, -0.876, -0.35}, {0.012, 0.004, 0.62}, 0.002, kSatin);
    bevel(b, {0, -1.05, -1.0}, {1.2, 0.19, 0.02}, 0.01, kLocker);
    // The name, on the back wall
    sign(text, "@logo", {{0, 1.20, kBack - 0.045}, axisAngle({0, 1, 0}, kPi)}, 0.135, {60, 64, 70, 255}, 2);
}

// Straight ahead: the hatch to the docking tunnel, and the gear around it
void Room::nose(MeshBuilder& b, MeshBuilder& text) {
    constexpr double kFront = -2.08;
    const Mount wall{{0, 0, kFront}, {}};
    std::vector<Vec3> rim;
    for (int i = 0; i <= 64; ++i) rim.push_back(wallAt(2 * kPi * i / 64, kFront));
    for (int i = 0; i < 64; ++i) for (const Vec3& v : {Vec3{0, 0, kFront}, rim[size_t(i + 1)], rim[size_t(i)]}) b.vertexAt(v, {0, 0, 1}, v.x, v.y, kBlanket);
    auto ring = [&](double r0, double z0, double r1, double z1, const Paint& p) {
        for (int i = 0; i < 72; ++i) {
            const double a = 2 * kPi * i / 72, c = 2 * kPi * (i + 1) / 72;
            auto at = [&](double t, double r, double z) { return Vec3{r * std::cos(t), r * std::sin(t), kFront + z}; };
            b.quad(at(a, r0, z0), at(c, r0, z0), at(c, r1, z1), at(a, r1, z1), p);
        }
    };
    const double steps[][2] = {{0.660, 0.0}, {0.655, 0.050}, {0.640, 0.058}, {0.575, 0.058}, {0.565, 0.050}, {0.560, 0.010}, {0.535, 0.010}, {0.525, 0.040}, {0.505, 0.046}, {0.430, 0.052}, {0.190, 0.074}, {0.170, 0.074}, {0.155, 0.066}, {0.0, 0.066}};
    const Paint kinds[] = {kRib, kRib, kSatin, kRib, kDark, kRubber, kDark, kLocker, kLocker, kLocker, kLocker, kDark, kDark};
    for (size_t i = 0; i + 1 < std::size(steps); ++i) ring(steps[i][0], steps[i][1], steps[i + 1][0], steps[i + 1][1], kinds[i]);
    for (int i = 0; i < 24; ++i) { const double a = 2 * kPi * i / 24 + 0.13; screw(b, wall, 0.608 * std::cos(a), 0.608 * std::sin(a), 0.060, 0.008); }
    for (int i = 0; i < 8; ++i) {       // stiffeners on the door, and the latches round it
        const double a = 2 * kPi * i / 8 + kPi / 8;
        const Mount m{{0, 0, kFront}, axisAngle({0, 0, 1}, a - kPi / 2)};
        bevel(b, m, {0, 0.315, 0.066}, {0.013, 0.125, 0.014}, 0.005, kLocker);
        bevel(b, m, {0, 0.545, 0.050}, {0.030, 0.042, 0.018}, 0.006, kSatin);
        bevel(b, m, {0, 0.530, 0.072}, {0.012, 0.050, 0.007}, 0.004, kBlackPart);
        rod(b, m, {-0.034, 0.565, 0.054}, {0.034, 0.565, 0.054}, 0.008, kAlloy);
        rod(b, m, {0.0, 0.440, 0.066}, {0.0, 0.500, 0.066}, 0.007, kAlloy);
    }
    // Handle in the middle, pressure valve and gauge
    for (double s : {-1.0, 1.0}) rod(b, wall, {s * 0.115, 0, 0.066}, {s * 0.115, 0, 0.128}, 0.011, kSatin);
    rod(b, wall, {-0.135, 0, 0.128}, {0.135, 0, 0.128}, 0.014, kYellow, 16);
    rod(b, wall, {0, 0, 0.066}, {0, 0, 0.100}, 0.040, kSatin, 24);
    rod(b, wall, {0.27, -0.13, 0.060}, {0.27, -0.13, 0.092}, 0.034, kBlackPart, 24);
    rod(b, wall, {0.27, -0.13, 0.092}, {0.27, -0.13, 0.094}, 0.029, paint(222, 224, 222, kPanel, 0.3f), 24);
    bevel(b, wall, {0.276, -0.124, 0.0955}, {0.011, 0.0015, 0.001}, 0.0005, kRed);
    rod(b, wall, {-0.27, -0.13, 0.060}, {-0.27, -0.13, 0.100}, 0.020, kSatin, 16);
    bevel(b, wall, {-0.27, -0.13, 0.104}, {0.036, 0.007, 0.006}, 0.003, kRed);
    sign(text, "EQUALIZE", on(wall, -0.27, -0.185, 0.078), 0.020, kInk);
    sign(text, "TUNNEL", on(wall, 0.27, -0.185, 0.078), 0.020, kInk);
    sign(text, "TURN AND PULL", on(wall, 0, -0.095, 0.0685), 0.018, kPrint);
    sign(text, "DOCKING HATCH", on(wall, 0, 0.215, 0.0735), 0.026, kInk);

    // Equipment boxes between the hatch and the wall, with cables from one to the next
    const char* const names[] = {"RADIO 1", "INERTIAL 1", "BUS A", "COMPUTER 1", "AIR MONITOR", "COMPUTER 2", "BUS B", "INERTIAL 2", "RADIO 2", "STAR CAMERA"};
    for (int i = 0; i < 10; ++i) {
        const double a = kPi / 2 - 0.31 - i * 2 * kPi / 10, r = 0.905;
        const Mount m{{r * std::cos(a), r * std::sin(a), kFront}, axisAngle({0, 0, 1}, a - kPi / 2 + (std::sin(a) < -0.05 ? kPi : 0))};
        const double w = i % 3 == 1 ? 0.150 : 0.190, h = 0.105;
        soft(b, m, {0, 0, 0.055}, {w, h, 0.058}, 0.008, i % 2 ? kGrey : kLocker);
        for (int k = 0; k < 7; ++k) bevel(b, m, {lerp(-w * 0.25, w * 0.80, k / 6.0), -0.030, 0.114}, {0.0035, 0.050, 0.004}, 0.0015, i % 2 ? kGrey : kLocker);
        for (double s : {-1.0, 1.0}) for (double t : {-1.0, 1.0}) screw(b, m, s * (w - 0.014), t * (h - 0.014), 0.113, 0.005);
        const Mount plate = on(m, -w * 0.1, 0.066, 0.1135);
        bevel(b, plate, {0, 0, 0}, {0.080, 0.017, 0.0014}, 0.001, kBlackPart);
        sign(text, names[i], on(plate, 0, 0, 0.0022), 0.021, kPrint);
        for (int k = 0; k < 2; ++k) {
            const Vec3 c{-w * 0.72, -0.060 + k * 0.058, 0};
            rod(b, m, c + Vec3{0, 0, 0.112}, c + Vec3{0, 0, 0.140}, 0.016, kSatin, 16);
            const Vec3 p0 = m.out(c.x, c.y, 0.138), p1 = m.out(c.x - 0.02, c.y, 0.180), p3 = m.out(-w - 0.075, c.y * 0.6, 0.120), p4 = m.out(-w - 0.15, c.y * 0.4, 0.075);
            b.pipe({p0, lerp(p0, p1, 0.7), p1 + m.rot.rotate({-0.015, 0, 0.004}), lerp(p1, p3, 0.5) + m.rot.rotate({0, 0, 0.014}), p3, p4}, 0.0095, k ? kRubber : paint(190, 184, 166, kCloth, 0.8f), 10);
        }
    }
    // Rails on both sides of the hatch
    for (double s : {-1.0, 1.0}) rail(b, {{s * 0.735, 0, kFront + 0.002}, {}}, 0.16, true);
}

// The side walls, the ceiling and everything strapped to them
void Room::stowage(MeshBuilder& b, MeshBuilder& text) {
    const char* const names[2][6] = {{"MEDICAL", "FOOD A", "TOOLS", "WASTE", "CAMERAS", "FILTERS"}, {"WATER", "FOOD B", "CLOTHES", "SURVIVAL", "MASKS", "SPARES"}};
    for (double s : {-1.0, 1.0}) {
        const Quat face = axisAngle({0, 1, 0}, -s * kPi / 2);            // looking out of the wall, towards the middle
        for (int i = 0; i < 6; ++i) {
            const double z = -0.42 + (i % 3) * 0.292, y = i < 3 ? -0.40 : -0.722;
            const Mount m{{s * (i < 3 ? 1.470 : 1.440), y, z}, face};
            if (i == 5) continue;
            locker(b, m, 0.140, 0.155, 0.32, i);
            const Mount plate = on(m, 0, 0.040, 0.0135);
            bevel(b, plate, {0, 0, 0}, {0.070, 0.015, 0.0012}, 0.001, kFace);
            sign(text, names[s > 0][i], on(plate, 0, 0, 0.0020), 0.020, kPrint);
        }
        // A breaker panel at shoulder height, rows of little black buttons, and a vent
        const double a = s > 0 ? 0.13 : kPi - 0.13;
        const Mount panel = onWall(a, -0.36, 0.022, {0, 1, 0});
        soft(b, panel, {0, 0, 0}, {0.260, 0.125, 0.024}, 0.010, kGrey);
        bevel(b, panel, {0, 0, 0.024}, {0.246, 0.111, 0.003}, 0.002, kFace);
        for (int r = 0; r < 4; ++r) for (int k = 0; k < 14; ++k) {
            const double x = -0.215 + k * 0.0331, y = 0.070 - r * 0.050;
            rod(b, panel, {x, y, 0.026}, {x, y, 0.031}, 0.0088, kSatin, 10);
            rod(b, panel, {x, y, 0.031}, {x, y, 0.039}, 0.0058, kRubber, 10, 0.0050);
            if ((k * 7 + r * 3) % 5 == 0) bevel(b, panel, {x, y - 0.0155, 0.0274}, {0.0085, 0.0014, 0.0006}, 0.0003, kYellow);
        }
        sign(text, s > 0 ? "BREAKERS B" : "BREAKERS A", on(panel, 0, 0.099, 0.0278), 0.016, kPrint);
        vent(b, onWall(s > 0 ? 0.36 : kPi - 0.36, -0.36, 0.014, {0, 1, 0}), 0.170, 0.075);
        // Cables along the ribs, from the console back to the seats and up to the nose
        for (double w : {0.70, 0.93}) {
            std::vector<Vec3> path;
            const double at = kPi / 2 + s * w;
            for (int i = 0; i <= 14; ++i) path.push_back(wallAt(at + 0.02 * std::sin(i * 0.9), lerp(0.28, -2.02, i / 14.0), 0.030));
            loom(b, path, normalize(Vec3{-std::sin(at), std::cos(at), 0}), w < 0.8 ? 4 : 3, w < 0.8 ? 0.0080 : 0.0060, int(w * 10) + int(s));
        }
        rail(b, onWall(kPi / 2 + s * 0.60, -0.30, 0.0), 0.20, true);
        rail(b, onWall(kPi / 2 + s * 0.80, -1.20, 0.034), 0.19, true);
        rail(b, onWall(kPi / 2 + s * 1.92, -1.20, 0.0), 0.19, true);
        // Ceiling lamps in their housings
        bevel(b, {s * 0.62, 1.408, -0.33}, {0.060, 0.022, 0.575}, 0.012, kGrey);
        bevel(b, {s * 0.62, 1.390, -0.33}, {0.046, 0.016, 0.560}, 0.008, kSeatShell);
        bevel(b, {s * 0.62, 1.376, -0.33}, {0.022, 0.006, 0.520}, 0.005, paint(255, 255, 255, kStrip));
        for (int i = 0; i < 3; ++i) bevel(b, {s * 0.62, 1.374, -0.33 + (i - 1) * 0.36}, {0.046, 0.007, 0.006}, 0.002, kSatin);
        // Kit bags strapped in above the seats, and a net with rolled covers
        softBox(b, {s * 1.12, 1.24, 0.10}, {0.22, 0.12, 0.16}, 0.07, kBag, axisAngle({0, 0, 1}, -s * 0.72));
        for (double x : {-0.10, 0.10}) softBox(b, Vec3{s * 1.12, 1.24, 0.10} + axisAngle({0, 0, 1}, -s * 0.72).rotate({x, 0, 0}), {0.018, 0.126, 0.166}, 0.015, kBelt, axisAngle({0, 0, 1}, -s * 0.72));
        // Suit hoses, ribbed, from the wall behind the outer seats
        std::vector<Vec3> hose;
        for (int i = 0; i <= 46; ++i) { const double t = i / 46.0; hose.push_back(lerp(Vec3{s * 1.68, 0.10, 0.08}, Vec3{s * 1.36, -0.12, 0.02}, t) + Vec3{0, -0.10 * std::sin(t * kPi), -0.06 * std::sin(t * kPi)}); }
        for (size_t i = 0; i + 1 < hose.size(); ++i) b.tube(hose[i], hose[i + 1], i % 2 ? 0.0165 : 0.0195, kRubber, 12, i % 2 ? 0.0195 : 0.0165);
    }
    // Down the middle of the ceiling: two round air outlets, a loudspeaker, an emergency lamp, a fire extinguisher
    for (double z : {-0.18, -0.52}) {
        const Mount m = onWall(kPi / 2, z, 0.032);
        rod(b, m, {0, 0, 0}, {0, 0, 0.018}, 0.072, kGrey, 32);
        rod(b, m, {0, 0, 0.018}, {0, 0, 0.026}, 0.062, kRubber, 32, 0.056);
        for (int i = 0; i < 5; ++i) { const double r = 0.050 - i * 0.0105; std::vector<Vec3> c; for (int k = 0; k <= 32; ++k) c.push_back(m.out(r * std::cos(k * kPi / 16), r * std::sin(k * kPi / 16), 0.028)); b.pipe(c, 0.0018, kSatin, 6); }
    }
    {
        const Mount m = onWall(kPi / 2, -1.02, 0.030);
        soft(b, m, {0, 0, 0.012}, {0.075, 0.105, 0.016}, 0.010, kGrey);
        for (int y = 0; y < 9; ++y) for (int x = 0; x < 7; ++x) rod(b, m, {(x - 3) * 0.017, (y - 4) * 0.017 + 0.012, 0.027}, {(x - 3) * 0.017, (y - 4) * 0.017 + 0.012, 0.0288}, 0.0052, kRubber, 8);
        sign(text, "INTERCOM", on(m, 0, -0.083, 0.0292), 0.014, kPrint);
        const Mount e = onWall(kPi / 2, -1.36, 0.030);
        soft(b, e, {0, 0, 0.014}, {0.052, 0.082, 0.020}, 0.010, kGrey);
        bevel(b, e, {0, 0, 0.036}, {0.038, 0.066, 0.003}, 0.002, paint(70, 14, 12, kAlarmLight, 0.25f));
    }
    b.tube({0.20, 1.60, 0.12}, {0.20, 1.60, -0.20}, 0.055, kRed, 24);
    b.sphere({0.20, 1.60, -0.20}, 0.055, kRed, 14);
    b.tube({0.20, 1.60, -0.24}, {0.20, 1.60, -0.30}, 0.020, kAlloy, 14);
    bevel(b, {0.20, 1.57, -0.305}, {0.012, 0.040, 0.008}, 0.004, kBlackPart);
    for (double z : {-0.10, 0.04}) bevel(b, {0.20, 1.61, z}, {0.060, 0.058, 0.012}, 0.02, kBelt);
    // Side hatch, where the walkway meets the capsule
    const Mount hatch = onWall(kPi, kFloor - 2.25 + 0.42, 0.0, {0, 1, 0});
    soft(b, hatch, {0, 0, 0.018}, {0.36, 0.40, 0.030}, 0.10, kSeatShell);
    soft(b, hatch, {0, 0, 0.046}, {0.31, 0.35, 0.014}, 0.08, kLocker);
    for (double x : {-1.0, 1.0}) for (double y : {-0.6, 0.0, 0.6}) {
        bevel(b, hatch, {x * 0.335, y * 0.40, 0.050}, {0.030, 0.022, 0.012}, 0.005, kSatin);
        rod(b, hatch, {x * 0.335, y * 0.40 - 0.030, 0.058}, {x * 0.335, y * 0.40 + 0.030, 0.058}, 0.007, kAlloy);
    }
    rod(b, hatch, {0.06, 0, 0.055}, {0.06, 0, 0.105}, 0.030, kSatin, 20);
    b.pipe({hatch.out(0.06, 0, 0.105), hatch.out(-0.02, 0.03, 0.112), hatch.out(-0.16, 0.05, 0.112)}, 0.013, kYellow, 14);
    sign(text, "HATCH", on(hatch, 0, 0.26, 0.0612), 0.040, kInk);
    sign(text, "OPEN", on(hatch, -0.16, 0.115, 0.0612), 0.022, {170, 30, 24, 255});
}

namespace {
constexpr Vec3 kStickAt{0.292, 0.068, -0.302}, kBarAt{-0.292, 0.068, -0.300};
const Quat kStickTurn = axisAngle({1, 0, 0}, 0.10);
}  // namespace
// Pull back for nose up, lean it to roll, twist it to yaw
Mount Room::turnGrip(int who, const Vec3& t) {
    const Mount base{kSeats[size_t(who)] + kStickAt, kStickTurn};
    return {base.out(0, 0.016, 0), base.rot * axisAngle({1, 0, 0}, 0.32 * t.x) * axisAngle({0, 0, 1}, -0.32 * t.z) * axisAngle({0, 1, 0}, -0.35 * t.y)};
}
// This one does not tilt, it slides the way the ship should go
Mount Room::pushGrip(int who, const Vec3& p) {
    return {kSeats[size_t(who)] + kBarAt + Vec3{0.012 * p.x, 0.016 + 0.010 * p.y, -0.022 * p.z}, {}};
}

// Seats: a moulded shell, cushions, armrests with hand controllers, and a bar for the feet
void Room::seats(MeshBuilder& b, MeshBuilder& text) {
    const char* const roles[] = {"COMMANDER", "PILOT", "ENGINEER", "SPECIALIST"};
    for (int who = 0; who < 4; ++who) {
        const Vec3 at = kSeats[size_t(who)];
        auto part = [&](Vec3 c, Vec3 h, double r, const Paint& p, Quat q = {}) { softBox(b, at + c, h, r, p, q); };
        part({0, 0.24, 0.185}, {0.265, 0.42, 0.040}, 0.035, kSeatShell);
        for (int i = 0; i < 4; ++i) part({0, -0.055 + i * 0.182, 0.142}, {0.205, 0.086, 0.030}, 0.024, kSeatCloth);
        part({0, 0.70, 0.215}, {0.185, 0.15, 0.035}, 0.030, kSeatShell);
        part({0, 0.70, 0.185}, {0.140, 0.115, 0.022}, 0.020, kSeatCloth);
        for (double s : {-1.0, 1.0}) {
            part({s * 0.180, 0.705, 0.115}, {0.022, 0.105, 0.085}, 0.020, kSeatCloth, axisAngle({0, 1, 0}, -s * 0.25));
            part({s * 0.245, 0.20, 0.085}, {0.024, 0.20, 0.085}, 0.022, kSeatCloth, axisAngle({0, 1, 0}, -s * 0.18));
            part({s * 0.225, -0.10, -0.10}, {0.028, 0.055, 0.20}, 0.025, kSeatCloth);
            part({s * 0.292, 0.050, -0.14}, {0.026, 0.018, 0.19}, 0.012, kBlackPart);
            part({s * 0.292, 0.069, -0.10}, {0.022, 0.006, 0.13}, 0.006, kSeatCloth);
            part({s * 0.292, -0.03, 0.04}, {0.018, 0.08, 0.030}, 0.012, kSeatShell);
            b.tube(at + Vec3{s * 0.20, 0.55, 0.20}, at + Vec3{s * 0.20, 0.55, 0.36}, 0.022, kAlloy, 12);
            b.tube(at + Vec3{s * 0.20, -0.10, 0.18}, at + Vec3{s * 0.20, -0.10, 0.36}, 0.022, kAlloy, 12);
            b.tube(at + Vec3{s * 0.21, -0.15, -0.26}, at + Vec3{s * 0.19, -0.40, -0.44}, 0.014, kAlloy, 10);
        }
        part({0, -0.155, -0.10}, {0.215, 0.030, 0.23}, 0.028, kSeatCloth, axisAngle({1, 0, 0}, 0.10));
        part({0, -0.190, -0.08}, {0.225, 0.020, 0.26}, 0.018, kSeatShell, axisAngle({1, 0, 0}, 0.10));
        part({0, -0.41, -0.50}, {0.225, 0.014, 0.10}, 0.012, kDark);
        // Air and cooling hoses from the seat to the suit
        b.pipe({at + Vec3{-0.23, -0.06, 0.05}, at + Vec3{-0.245, 0.02, -0.12}, at + Vec3{-0.20, 0.07, -0.19}, at + Vec3{-0.13, 0.075, -0.17}, at + Vec3{-0.11, 0.05, -0.13}}, 0.014, kRubber, 10);
        b.pipe({at + Vec3{-0.23, -0.09, 0.03}, at + Vec3{-0.255, -0.01, -0.15}, at + Vec3{-0.21, 0.06, -0.225}, at + Vec3{-0.14, 0.08, -0.205}, at + Vec3{-0.12, 0.05, -0.16}}, 0.011, kAlloy, 10);
        sign(text, roles[who], {at + Vec3{0, 0.823, 0.178}, axisAngle({0, 1, 0}, kPi)}, 0.034, {70, 74, 80, 255});
        if (who > 1) continue;
        // Right hand: the stick that turns the ship. Left hand: the lever for the engines.
        const Mount stick{kStickAt + at, kStickTurn};
        soft(b, stick, {0, 0.004, 0}, {0.034, 0.014, 0.036}, 0.008, kDark);
        for (int i = 0; i < 4; ++i) b.tube(stick.out(0, 0.016 + i * 0.006, 0), stick.out(0, 0.022 + i * 0.006, 0), 0.025 - i * 0.003, kRubber, 18, 0.022 - i * 0.003);
        const Mount lever{at + kBarAt, {}};
        soft(b, lever, {0, 0.006, 0}, {0.030, 0.014, 0.058}, 0.006, kDark);
        bevel(b, lever, {0, 0.0205, 0}, {0.004, 0.001, 0.048}, 0.0005, kRubber);
    }
}

// The console: five displays in deep frames, warning lights along the brow, switches on the sloping shelf
void Room::console(MeshBuilder& b, MeshBuilder& text) {
    const Mount left = sideShelf(-1), right = sideShelf(1);
    // Bodies behind the displays
    soft(b, kConsole, {0, 0.012, -0.050}, {0.655, 0.300, 0.042}, 0.018, kFace);
    soft(b, kConsole, {0, 0.0, -0.110}, {0.55, 0.22, 0.045}, 0.02, kGrey);
    soft(b, kConsole, {0, kDisplayH + 0.049, -0.012}, {0.655, 0.024, 0.016}, 0.006, kDark);
    soft(b, kConsole, {0, kDisplayH + 0.080, 0.018}, {0.665, 0.006, 0.050}, 0.005, kBlackPart);        // glare shield
    for (int i = 0; i < kDisplays; ++i) {
        const Mount& m = kDisplayAt[size_t(i)];
        if (i == 0 || i == 4) {
            soft(b, m, {0, 0.0, -0.050}, {0.232, 0.292, 0.042}, 0.018, kFace);
            soft(b, m, {0, 0.0, -0.115}, {0.17, 0.20, 0.040}, 0.02, kGrey);
        }
        const double u0 = double(i * kDisplayPxW) / kTexW, u1 = double((i + 1) * kDisplayPxW) / kTexW, v0 = 1 - double(kDisplayPxH) / kTexH;
        const Vec3 q[4] = {m.out(-kDisplayW, -kDisplayH), m.out(kDisplayW, -kDisplayH), m.out(kDisplayW, kDisplayH), m.out(-kDisplayW, kDisplayH)};
        const double uv[4][2] = {{u0, v0}, {u1, v0}, {u1, 1}, {u0, 1}};
        for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k], m.rot.rotate({0, 0, 1}), uv[k][0], uv[k][1], paint(255, 255, 255, kDisplay, 0.1f));
        // Frame, with the page keys along the bottom
        for (double s : {-1.0, 1.0}) bevel(b, m, {s * (kDisplayW + 0.0062), -0.013, 0.001}, {0.0062, kDisplayH + 0.027, 0.012}, 0.003, kBlackPart);
        bevel(b, m, {0, kDisplayH + 0.0072, 0.001}, {kDisplayW + 0.0124, 0.0070, 0.012}, 0.003, kBlackPart);
        bevel(b, m, {0, kKeyY, 0.0}, {kDisplayW + 0.0124, 0.0195, 0.010}, 0.003, kBlackPart);
        for (int k = 0; k < kSheets; ++k) {
            const double x = (k - (kSheets - 1) / 2.0) * kKeyPitch;
            bevel(b, m, {x, kKeyY, 0.0115}, {kKeyW, kKeyH, 0.0040}, 0.0022, kFace);
            sign(text, kPageKeyNames[size_t(k)], on(m, x, kKeyY, 0.0161), 0.0104, kPrint);
        }
        for (double s : {-1.0, 1.0}) for (double t : {-1.0, 1.0}) screw(b, m, s * (kDisplayW + 0.0062), t * (kDisplayH - 0.02), 0.0128, 0.003);
    }
    // Arms from the wall that carry it, and cables down the back of them
    for (double s : {-1.0, 1.0}) {
        b.tube({s * 1.16, 0.56, -0.90}, {s * 1.62, 0.70, -0.80}, 0.026, kSatin, 16);
        b.tube({s * 1.16, 0.22, -0.82}, {s * 1.66, 0.02, -0.72}, 0.022, kSatin, 16);
        b.tube({s * 0.62, 0.44, -0.87}, {s * 0.84, 0.44, -0.87}, 0.030, kSatin, 16);
        for (int i = 0; i < 3; ++i) b.sagging({s * (0.60 - i * 0.05), 0.60, -0.93}, {s * (1.30 + i * 0.03), 0.62 - i * 0.03, -0.94}, 0.05 + 0.03 * i, 0.008, i % 2 ? kRubber : paint(190, 184, 166, kCloth, 0.8f));
        bevel(b, kConsole, {s * 0.6475, 0, 0.004}, {0.0045, 0.16, 0.007}, 0.002, paint(70, 14, 12, kAlarmLight, 0.25f));
    }
    // The sloping shelf, its side pieces and the kneeboards under them
    soft(b, kShelf, {0, 0, -0.024}, {0.655, 0.094, 0.026}, 0.010, kDark);
    bevel(b, kShelf, {0, 0, 0.002}, {0.645, 0.085, 0.002}, 0.0015, kFace);
    for (const Mount* m : {&left, &right}) {
        soft(b, *m, {0, 0, -0.024}, {0.226, 0.094, 0.026}, 0.010, kDark);
        bevel(b, *m, {0, 0, 0.002}, {0.216, 0.085, 0.002}, 0.0015, kFace);
        for (double s : {-1.0, 1.0}) for (double t : {-1.0, 1.0}) screw(b, *m, s * 0.206, t * 0.075, 0.005, 0.0038);
        // Flight cards, clipped down
        for (int k = 0; k < 2; ++k) {
            const bool low = m == &right;           // lying across, under the engineer's switches
            if (!low && k == 0) continue;           // the other side has its switches there
            const Mount card{m->out(low ? -0.080 + k * 0.165 : 0.150, low ? -0.047 : -0.002, 0.0060 + k * 0.0012), m->rot * axisAngle({0, 0, 1}, (k ? -0.03 : 0.02) + (low ? kPi / 2 : 0))};
            bevel(b, card, {0, 0, 0}, {low ? 0.041 : 0.050, 0.070, 0.0006}, 0.0003, paint(214, 211, 196, kPart, 0.8f));
            for (int l = 0; l < 9; ++l) bevel(b, card, {-0.004 - 0.006 * ((l * 5 + k) % 4), 0.036 - l * 0.0112, 0.0008}, {0.036 - 0.006 * ((l * 5 + k) % 4), 0.0010, 0.0003}, 0.0001, paint(70, 74, 80, kPart, 0.8f));
            sign(text, k ? "ENTRY" : "ASCENT", on(card, 0, 0.055, 0.0011), 0.014, kInk);
            rod(b, card, {0, 0.066, 0.003}, {0, 0.066, 0.0045}, 0.006, kSatin, 10);
        }
    }
    for (double s : {-1.0, 0.0, 1.0}) for (double t : {-1.0, 1.0}) if (s != 0 || t > 0) screw(b, kShelf, s * 0.635, t * 0.078, 0.005, 0.0038);
    // Lines printed round switches that belong together, with a name over each group
    auto group = [&](const Mount& shelf, double x0, double x1, double y, const char* name) {
        const Paint ink = paint(150, 156, 164, kPart, 0.7f);
        const double top = y + 0.0385;
        bevel(b, shelf, {(x0 + x1) / 2, top, 0.0042}, {(x1 - x0) / 2, 0.0005, 0.0002}, 0.0001, ink);
        for (double x : {x0, x1}) bevel(b, shelf, {x, top - 0.003, 0.0042}, {0.0005, 0.003, 0.0002}, 0.0001, ink);
        const double wide = 0.0062 * 0.5 * double(std::string(name).size()) * 0.62 + 0.004;
        bevel(b, shelf, {(x0 + x1) / 2, top, 0.0044}, {wide * 1.22, 0.0046, 0.0002}, 0.0001, kFace);
        sign(text, name, on(shelf, (x0 + x1) / 2, top, 0.0050), 0.0098, {240, 206, 110, 255});
    };
    group(kShelf, -0.616, -0.452, 0.034, "MAIN ENGINES");
    group(kShelf, -0.430, -0.315, 0.034, "FIRE BOTTLES");
    group(kShelf, -0.291, -0.239, 0.034, "FUEL");
    group(kShelf, -0.191, -0.139, 0.034, "PROGRAM");
    group(kShelf, -0.616, -0.396, -0.046, "THRUSTERS");
    group(kShelf, -0.361, -0.197, -0.046, "COMPUTERS");
    group(kShelf, 0.140, 0.255, 0.034, "STAGES");
    group(kShelf, 0.305, 0.420, 0.034, "PARACHUTES");
    group(kShelf, 0.139, 0.359, -0.046, "POWER");
    group(kShelf, 0.508, 0.616, -0.046, "CABIN");
    group(left, -0.193, 0.087, -0.046, "DOCKING");
    group(right, -0.196, 0.024, 0.034, "COOLING");
    group(right, 0.089, 0.197, 0.034, "TANK GAS");
    // The fixed half of every switch
    for (const KnobInfo& k : kKnobs) {
        const Mount& m = k.mount;
        if (k.kind == KnobInfo::Handle) {
            bevel(b, m, {0, 0, -0.007}, {0.092, 0.062, 0.003}, 0.002, paint(255, 200, 0, kHazard, 0.5f));
            bevel(b, m, {0, 0, -0.004}, {0.076, 0.046, 0.003}, 0.002, kBlackPart);
            sign(text, k.label, on(m, 0, 0.0345, 0.0002), 0.0145, {250, 200, 70, 255});
            sign(text, "PULL", on(m, 0, -0.0345, 0.0002), 0.0120, {250, 200, 70, 255});
            continue;
        }
        if (k.kind == KnobInfo::Toggle) {
            b.tube(m.out(0, 0, -0.001), m.out(0, 0, 0.0035), 0.0072, kAlloy, 6);         // hexagonal nut
            b.tube(m.out(0, 0, 0.0035), m.out(0, 0, 0.0065), 0.0048, kSatin, 14);
            const bool lamps = k.does == KnobInfo::Lamps;
            sign(text, lamps ? "BRIGHT" : info(k.flips).on, on(m, 0, 0.0185, 0.0012), 0.0088, kPrint);
            sign(text, lamps ? "DIM" : info(k.flips).off, on(m, 0, -0.0165, 0.0012), 0.0088, kPrint);
            sign(text, k.label, on(m, 0, -0.0268, 0.0012), 0.0112, {236, 240, 244, 255});
            for (double s : {-1.0, 1.0}) bevel(b, m, {s * 0.0225, 0, 0.007}, {0.0011, 0.0100, 0.0090}, 0.0008, kSatin);     // so that a sleeve can't catch it
        } else {
            const bool brow = m.at.y > 0.5;
            bevel(b, m, {0, 0, 0.001}, {0.0165, 0.0165, 0.0035}, 0.002, kBlackPart);
            sign(text, k.label, on(m, 0, brow ? -0.0215 : -0.0302, brow ? 0.0068 : 0.0012), brow ? 0.0098 : 0.0112, {236, 240, 244, 255});
        }
        if (k.guarded) for (double s : {-1.0, 1.0}) bevel(b, m, {s * 0.0178, 0.0205, 0.004}, {0.0016, 0.0035, 0.006}, 0.0008, kSatin);     // hinge of the cover
    }
    // Sockets of the warning lights
    for (int i = 0; i < kLamps; ++i) bevel(b, kConsole, {kLampX + i * kLampStep, kDisplayH + 0.049, 0.0055}, {0.0252, 0.0135, 0.0038}, 0.0015, kBlackPart);
}

void Room::build(Interior& in) const {
    in.items.push_back({&room, {}, {}, 0, true});
    in.items.push_back({&words, {}, {}, 0.12f, false});
    in.glass.push_back({&panes, {}, {}, 0, false});
    for (int who = 0; who < 2; ++who) {
        const Mount t = turnGrip(who, sticks[size_t(who)].turn), p = pushGrip(who, sticks[size_t(who)].push);
        in.items.push_back({&turnGrip_, t.at, t.rot, 0, true});
        in.items.push_back({&pushGrip_, p.at, p.rot, 0, true});
    }
    for (size_t i = 0; i < kKnobs.size(); ++i) {
        const KnobInfo& k = kKnobs[i];
        const KnobState& s = knobs[i];
        const Mount& m = k.mount;
        if (k.kind == KnobInfo::Handle) {
            in.items.push_back({&handle_, m.out(0, 0, 0.055 * s.thrown), m.rot * axisAngle({0, 0, 1}, -0.5 * s.thrown), 0.03f + s.glow, true});
            continue;
        }
        if (k.kind == KnobInfo::Toggle) in.items.push_back({&lever_, m.out(0, 0, 0.005), m.rot * axisAngle({1, 0, 0}, lerp(0.50, -0.50, s.thrown)), s.glow, false});
        else in.items.push_back({k.does == KnobInfo::Acknowledges ? &red_ : &button_, m.out(0, 0, 0.004 - 0.0045 * s.thrown), m.rot, s.glow, false});
        if (k.guarded) in.items.push_back({&cover_, m.out(0, 0.0215, 0), m.rot * axisAngle({1, 0, 0}, -1.85 * s.cover), 0.02f, false});
    }
    for (int i = 0; i < kLamps; ++i) {
        const LampState& l = lamps[size_t(i)];
        const int color = l.level <= Level::Warning ? 0 : l.level == Level::Caution ? 1 : 2;
        in.items.push_back({&lamp_[i][l.glow > 0.03f ? color : 2], {}, {}, std::max(0.02f, l.glow), false});
    }
}

}  // namespace salvus
