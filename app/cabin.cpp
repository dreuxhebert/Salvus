#include "cabin.hpp"

#include <cstdio>

namespace salvus {
namespace {

// The room's axes sit in the capsule with the seats' backs to the heat shield: forward for
// the crew is the nose, and the windows over their heads are on the belly side.
constexpr double kFloor = 1.15;                    // height of the seat backs above the capsule's base
const Quat kRoomToBody = axisAngle({1, 0, 0}, kPi / 2);
double heightOf(double z) { return kFloor - z; }   // above the capsule's base
double wallRadius(double z) { return std::min(1.97, 2.12 - (heightOf(z) - 1.1) * 0.3636 - 0.15); }   // follows the hull in models.cpp
Vec3 wall(double a, double z, double in = 0) { const double r = wallRadius(z) - in; return {r * std::cos(a), r * std::sin(a), z}; }

constexpr double kBack = 0.36, kFront = -2.08;
constexpr double kWindowZ = kFloor - 2.35, kWindowTall = 0.30, kWindowWide = 0.155;   // middle, half sizes (m, rad)
const double kWindows[] = {kPi / 2 - 1.15, kPi / 2 - 0.45, kPi / 2 + 0.45, kPi / 2 + 1.15,
                           -kPi / 2 - 1.15, -kPi / 2 - 0.45, -kPi / 2 + 0.45, -kPi / 2 + 1.15};

const Vec3 kSeats[] = {{-0.34, -0.10, 0}, {0.34, -0.10, 0}, {1.02, -0.10, 0}, {-1.02, -0.10, 0}};   // in the order of Speaker
const char* const kRoles[] = {"COMMANDER", "PILOT", "ENGINEER", "SPECIALIST", "SALVUS"};
const Vec3 kScreen{0, 0.40, -0.765};               // middle of the centre display; cabin.fs knows the sizes too
constexpr double kPitch = 0.5267, kScreenW = 0.250, kScreenH = 0.155;

// The displays share one picture: three screens along the top, printed labels below.
constexpr int kTexW = 3072, kTexH = 1024, kCellW = 1024, kScreenPx = 640, kLabelW = 512, kLabelH = 64;
const char* const kLabels[] = {"FIRE BOTTLE", "SPLIT STAGE", "PARACHUTES", "ENGINE BURN", "ESCAPE", "COMMANDER", "PILOT", "ENGINEER", "SPECIALIST",
                               "TURN AND PULL", "HATCH", "CREW KIT", "WATER", "MEDICAL"};
constexpr int kLogoCell = 30;                      // two cells wide

const Color kInk{238, 241, 245, 255}, kDim{140, 154, 170, 255}, kBad{255, 72, 56, 255}, kGood{112, 226, 160, 255}, kWarm{255, 170, 60, 255}, kAi{84, 190, 255, 255};

const Paint kWall = paint(196, 197, 196, kPadding, 0.85f), kRib = paint(214, 216, 218, kPanel, 0.42f), kDark = paint(46, 49, 55, kPanel, 0.50f);
const Paint kBlackPart = paint(24, 26, 30, kPart, 0.45f), kAlloy = paint(160, 164, 170, kPart, 0.34f, 0.85f), kLocker = paint(186, 189, 193, kPanel, 0.48f);
const Paint kSeatCloth = paint(38, 42, 50, kCloth, 0.85f), kSeatShell = paint(204, 207, 211, kPanel, 0.35f), kBag = paint(120, 124, 126, kCloth, 0.9f);
const Paint kRail = paint(52, 84, 132, kPart, 0.45f, 0.2f), kBelt = paint(150, 154, 160, kWebbing, 0.8f);

std::string print(const char* f, double a) { char b[96]; std::snprintf(b, sizeof b, f, a); return b; }

void label(MeshBuilder& b, int cell, Vec3 centre, Vec3 right, Vec3 up, double height, Color c, int cells = 1) {
    const Vec3 x = right * (height * 4 * cells), y = up * (height / 2), n = cross(right, up);
    const double u0 = double(cell % 6 * kLabelW) / kTexW, u1 = u0 + double(kLabelW * cells) / kTexW;
    const double v1 = 1 - double(kScreenPx + cell / 6 * kLabelH) / kTexH, v0 = v1 - double(kLabelH) / kTexH;
    const Vec3 q[4] = {centre - x - y, centre + x - y, centre + x + y, centre - x + y};
    const double uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
    const Paint p{c, 0, 0.6f, Surface(kLabel)};
    for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k], n, uv[k][0], uv[k][1], p);
}

void ringAt(MeshBuilder& b, double z, double in, double radius, const Paint& p) {
    std::vector<Vec3> pts;
    for (int i = 0; i <= 72; ++i) pts.push_back(wall(2 * kPi * i / 72, z, in));
    b.pipe(pts, radius, p, 10);
}

}  // namespace

// ---- The room -------------------------------------------------------------------------------

void Cabin::load(Texture2D logo) {
    logo_ = logo;
    people_.load();
    loadRoom();
    screens_ = LoadRenderTexture(kTexW, kTexH);
    GenTextureMipmaps(&screens_.texture);
    SetTextureFilter(screens_.texture, TEXTURE_FILTER_TRILINEAR);
    reset();
}

void Cabin::loadRoom() {
    MeshBuilder b, pane, text;
    // Wall: padding with real holes where the windows are, so that sunlight falls through them
    std::vector<double> as, zs;
    for (int i = 0; i < 120; ++i) as.push_back(-kPi + 2 * kPi * i / 120);
    for (double w : kWindows) for (double s : {-kWindowWide, kWindowWide}) { double a = w + s; if (a > kPi) a -= 2 * kPi; if (a < -kPi) a += 2 * kPi; as.push_back(a); }
    std::sort(as.begin(), as.end());
    as.push_back(kPi);
    for (int i = 0; i <= 20; ++i) zs.push_back(lerp(kBack, kFront, i / 20.0));
    for (double s : {-kWindowTall, kWindowTall}) zs.push_back(kWindowZ + s);
    std::sort(zs.begin(), zs.end());
    auto inWindow = [&](double a, double z) {
        if (std::abs(z - kWindowZ) > kWindowTall) return false;
        for (double w : kWindows) if (std::abs(std::remainder(a - w, 2 * kPi)) < kWindowWide) return true;
        return false;
    };
    for (size_t i = 0; i + 1 < as.size(); ++i) for (size_t j = 0; j + 1 < zs.size(); ++j) {
        if (as[i + 1] - as[i] < 1e-6 || zs[j + 1] - zs[j] < 1e-6 || inWindow((as[i] + as[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2)) continue;
        auto put = [&](double a, double z) { b.vertexAt(wall(a, z), normalize(Vec3{-std::cos(a), -std::sin(a), -0.3636}), a * 1.7, z, kWall); };
        put(as[i], zs[j]); put(as[i + 1], zs[j]); put(as[i + 1], zs[j + 1]);
        put(as[i], zs[j]); put(as[i + 1], zs[j + 1]); put(as[i], zs[j + 1]);
    }
    // Window frames: a moulded lip with rounded corners, the tunnel to the outside, and the pane
    for (double w : kWindows) {
        auto rim = [&](double t, double grow, double in) {
            // A rounded rectangle, all the way round for t = 0..1
            const double hw = 0.215 + grow, hh = 0.275 + grow, r = 0.11 + grow, e = 2 * kPi * t;
            const double cx = (std::cos(e) > 0 ? 1 : -1) * (hw - r), cy = (std::sin(e) > 0 ? 1 : -1) * (hh - r);
            const double x = cx + r * std::cos(e), y = cy + r * std::sin(e);
            return wall(w + x / 1.53, kWindowZ + y, in);
        };
        const int n = 64;
        for (int i = 0; i < n; ++i) {
            const double t0 = double(i) / n, t1 = double(i + 1) / n;
            const double ringsAt[][2] = {{0.075, 0.0}, {0.060, 0.022}, {0.018, 0.026}, {0.0, 0.012}, {-0.006, -0.06}, {-0.008, -0.17}};
            for (int k = 0; k + 1 < 6; ++k) {
                const Vec3 q[4] = {rim(t0, ringsAt[k][0], ringsAt[k][1]), rim(t1, ringsAt[k][0], ringsAt[k][1]), rim(t1, ringsAt[k + 1][0], ringsAt[k + 1][1]), rim(t0, ringsAt[k + 1][0], ringsAt[k + 1][1])};
                b.quad(q[0], q[1], q[2], q[3], k < 3 ? kRib : kDark);
            }
            const Paint glass = paint(255, 255, 255, kPane, 0.02f);
            pane.triangle(wall(w, kWindowZ, -0.10), rim(t0, 0, -0.10), rim(t1, 0, -0.10), glass);
            if (i % 8 == 4) b.tube(rim(t0, 0.040, 0.022), rim(t0, 0.040, 0.030), 0.007, kAlloy, 8);
        }
    }
    // Ribs and hoops holding it all together, and rails to pull yourself along
    for (double a : {kPi / 2, kPi / 2 - 0.80, kPi / 2 + 0.80, kPi / 2 - 1.50, kPi / 2 + 1.50, -kPi / 2, -kPi / 2 - 0.80, -kPi / 2 + 0.80})
        for (int i = 0; i < 6; ++i) {
            const double z0 = lerp(kBack, kFront, i / 6.0), z1 = lerp(kBack, kFront, (i + 1) / 6.0);
            const Vec3 p = wall(a, z0, 0.012), q = wall(a, z1, 0.012), d = q - p;
            softBox(b, (p + q) / 2, {0.032, 0.022, length(d) / 2 + 0.002}, 0.010, kRib, axisAngle({0, 0, 1}, a - kPi / 2) * axisAngle({1, 0, 0}, -0.349));
        }
    for (double z : {-0.78, -1.62}) ringAt(b, z, 0.012, 0.026, kRib);
    ringAt(b, 0.20, 0.02, 0.03, kDark);
    for (double s : {-1.0, 1.0}) {
        const double a = kPi / 2 + s * 0.80;
        b.pipe({wall(a, -0.62, 0.03), wall(a, -0.58, 0.085), wall(a, -0.10, 0.085), wall(a, -0.06, 0.03)}, 0.013, kRail, 12);
        b.pipe({wall(a + s * 0.22, -0.74, 0.05), wall(a + s * 0.24, -0.3, 0.04), wall(a + s * 0.20, 0.25, 0.05)}, 0.011, kBlackPart, 8);
        b.pipe({wall(a + s * 0.245, -0.74, 0.05), wall(a + s * 0.265, -0.3, 0.04), wall(a + s * 0.225, 0.25, 0.05)}, 0.008, kAlloy, 8);
        // Ceiling lamps
        softBox(b, {s * 0.62, 1.395, -0.33}, {0.040, 0.018, 0.545}, 0.012, kSeatShell);
        softBox(b, {s * 0.62, 1.376, -0.33}, {0.022, 0.006, 0.520}, 0.005, paint(255, 255, 255, kStrip));
        // Lockers down both sides, and kit bags strapped in above them
        for (int i = 0; i < 3; ++i) {
            const double z = -0.45 + i * 0.30, y = -0.42;
            softBox(b, {s * 1.63, y, z}, {0.17, 0.20, 0.138}, 0.022, kLocker);
            softBox(b, {s * 1.452, y + 0.10, z}, {0.012, 0.016, 0.050}, 0.007, kBlackPart);
            if (z < 0.1) softBox(b, {s * 1.60, y - 0.42, z}, {0.17, 0.20, 0.138}, 0.022, kLocker);
        }
        const Vec3 face{-s, 0, 0}, right = cross(Vec3{0, 1, 0}, face);
        label(text, s < 0 ? 12 : 13, {s * 1.457, -0.40, -0.45}, right, {0, 1, 0}, 0.030, {40, 44, 50, 255});
        label(text, 11, {s * 1.457, -0.40, -0.15}, right, {0, 1, 0}, 0.030, {40, 44, 50, 255});
        softBox(b, {s * 1.62, 0.15, 0.08}, {0.13, 0.20, 0.17}, 0.07, kBag, axisAngle({0, 0, 1}, s * 0.10));
        softBox(b, {s * 1.60, 0.15, 0.08}, {0.135, 0.030, 0.178}, 0.02, kBelt, axisAngle({0, 0, 1}, s * 0.10));
        softBox(b, {s * 1.12, 1.24, 0.10}, {0.22, 0.12, 0.16}, 0.07, kBag, axisAngle({0, 0, 1}, -s * 0.72));
        softBox(b, {s * 1.12, 1.24, 0.10}, {0.030, 0.128, 0.168}, 0.02, kBelt, axisAngle({0, 0, 1}, -s * 0.72));
    }
    // Fire extinguisher
    b.tube({0.20, 1.60, 0.12}, {0.20, 1.60, -0.20}, 0.055, paint(168, 24, 20, kPart, 0.3f), 24);
    b.tube({0.20, 1.60, -0.20}, {0.20, 1.60, -0.26}, 0.022, kAlloy, 14);
    // Back wall and floor
    {
        std::vector<Vec3> rim;
        for (int i = 0; i <= 64; ++i) rim.push_back(wall(2 * kPi * i / 64, kBack));
        for (int i = 0; i < 64; ++i) { const Vec3 q[3] = {{0, 0, kBack}, rim[size_t(i)], rim[size_t(i + 1)]}; for (const Vec3& v : q) b.vertexAt(v, {0, 0, -1}, v.x, v.y, kWall); };
        for (int i = -2; i <= 2; ++i) softBox(b, {i * 0.68, 0.05, kBack - 0.02}, {0.018, 1.55 - 0.18 * std::abs(i), 0.018}, 0.008, kRib);
        for (double y : {-0.62, 1.02}) softBox(b, {0, y, kBack - 0.02}, {1.52, 0.018, 0.016}, 0.008, kRib);
        for (int i = 0; i < 8; ++i) {
            const double z0 = lerp(kBack, -1.0, i / 8.0), z1 = lerp(kBack, -1.0, (i + 1) / 8.0), y = -0.88;
            const double w0 = std::sqrt(wallRadius(z0) * wallRadius(z0) - y * y), w1 = std::sqrt(wallRadius(z1) * wallRadius(z1) - y * y);
            b.quad({-w0, y, z0}, {w0, y, z0}, {w1, y, z1}, {-w1, y, z1}, kDark);
        }
        softBox(b, {0, -1.05, -1.0}, {1.2, 0.19, 0.02}, 0.01, kLocker);
    }
    // Nose end: the tunnel hatch
    {
        std::vector<Vec3> rim;
        for (int i = 0; i <= 64; ++i) rim.push_back(wall(2 * kPi * i / 64, kFront));
        for (int i = 0; i < 64; ++i) b.triangle({0, 0, kFront}, rim[size_t(i + 1)], rim[size_t(i)], kRib);
        for (auto [r, thick] : {std::pair{0.62, 0.035}, std::pair{0.50, 0.022}}) {
            std::vector<Vec3> hoop;
            for (int i = 0; i <= 48; ++i) hoop.push_back({r * std::cos(2 * kPi * i / 48), r * std::sin(2 * kPi * i / 48), kFront + 0.02});
            b.pipe(hoop, thick, r > 0.55 ? kDark : kAlloy, 10);
        }
        b.tube({-0.22, 0, kFront + 0.09}, {0.22, 0, kFront + 0.09}, 0.018, kRail, 12);
        for (double s : {-0.2, 0.2}) b.tube({s, 0, kFront + 0.09}, {s, 0, kFront}, 0.014, kAlloy, 10);
    }
    // Side hatch, where the walkway meets the capsule
    {
        const double a = kPi, z = kFloor - 2.25 + 0.42;
        const Quat q = axisAngle({0, 0, 1}, a - kPi / 2) * axisAngle({1, 0, 0}, -0.349);
        softBox(b, wall(a, z, 0.02), {0.40, 0.030, 0.36}, 0.10, kSeatShell, q);
        softBox(b, wall(a, z, 0.05), {0.33, 0.016, 0.29}, 0.08, kLocker, q);
        b.pipe({wall(a - 0.14, z - 0.10, 0.06), wall(a - 0.14, z - 0.10, 0.12), wall(a + 0.14, z + 0.10, 0.12), wall(a + 0.14, z + 0.10, 0.06)}, 0.014, paint(200, 150, 30, kPart, 0.4f), 12);
    }

    // Seats: a moulded shell, cushions, armrests and a bar for the feet
    for (const Vec3& at : kSeats) {
        auto part = [&](Vec3 c, Vec3 h, double r, const Paint& p, Quat q = {}) { softBox(b, at + c, h, r, p, q); };
        part({0, 0.24, 0.185}, {0.265, 0.42, 0.040}, 0.035, kSeatShell);
        part({0, 0.24, 0.142}, {0.205, 0.38, 0.030}, 0.028, kSeatCloth);
        part({0, 0.70, 0.215}, {0.185, 0.15, 0.035}, 0.030, kSeatShell);
        part({0, 0.70, 0.185}, {0.140, 0.115, 0.022}, 0.020, kSeatCloth);
        for (double s : {-1.0, 1.0}) {
            part({s * 0.180, 0.705, 0.115}, {0.022, 0.105, 0.085}, 0.020, kSeatCloth, axisAngle({0, 1, 0}, -s * 0.25));
            part({s * 0.245, 0.20, 0.085}, {0.024, 0.20, 0.085}, 0.022, kSeatCloth, axisAngle({0, 1, 0}, -s * 0.18));
            part({s * 0.225, -0.10, -0.10}, {0.028, 0.055, 0.20}, 0.025, kSeatCloth);
            part({s * 0.292, 0.050, -0.14}, {0.026, 0.018, 0.19}, 0.016, kBlackPart);
            part({s * 0.292, -0.03, 0.04}, {0.018, 0.08, 0.030}, 0.012, kSeatShell);
            b.tube(at + Vec3{s * 0.20, 0.55, 0.20}, at + Vec3{s * 0.20, 0.55, kBack - at.z}, 0.022, kAlloy, 12);
            b.tube(at + Vec3{s * 0.20, -0.10, 0.18}, at + Vec3{s * 0.20, -0.10, kBack - at.z}, 0.022, kAlloy, 12);
            b.tube(at + Vec3{s * 0.21, -0.15, -0.26}, at + Vec3{s * 0.19, -0.40, -0.44}, 0.014, kAlloy, 10);
        }
        part({0, -0.155, -0.10}, {0.215, 0.030, 0.23}, 0.028, kSeatCloth, axisAngle({1, 0, 0}, 0.10));
        part({0, -0.190, -0.08}, {0.225, 0.020, 0.26}, 0.018, kSeatShell, axisAngle({1, 0, 0}, 0.10));
        part({0, -0.41, -0.50}, {0.225, 0.014, 0.10}, 0.012, kDark);
        // Air and cooling hoses from the seat to the suit
        b.pipe({at + Vec3{-0.23, -0.06, 0.05}, at + Vec3{-0.245, 0.02, -0.12}, at + Vec3{-0.20, 0.07, -0.19}, at + Vec3{-0.13, 0.075, -0.17}, at + Vec3{-0.11, 0.05, -0.13}}, 0.014, kBlackPart, 10);
        b.pipe({at + Vec3{-0.23, -0.09, 0.03}, at + Vec3{-0.255, -0.01, -0.15}, at + Vec3{-0.21, 0.06, -0.225}, at + Vec3{-0.14, 0.08, -0.205}, at + Vec3{-0.12, 0.05, -0.16}}, 0.011, kAlloy, 10);
        const int who = int(&at - kSeats);
        label(text, 5 + who, at + Vec3{0, 0.823, 0.178}, {-1, 0, 0}, {0, 1, 0}, 0.034, {150, 156, 164, 255});
        if (who <= Pilot) {   // side stick
            b.tube(at + Vec3{0.292, 0.065, -0.30}, at + Vec3{0.292, 0.150, -0.305}, 0.017, kBlackPart, 14);
            b.tube(at + Vec3{0.292, 0.060, -0.30}, at + Vec3{0.292, 0.080, -0.30}, 0.030, kDark, 16);
        }
    }

    // Console: three displays in one frame on arms from the wall, with a row of guarded buttons below
    softBox(b, {0, kScreen.y, kScreen.z - 0.035}, {0.830, 0.190, 0.026}, 0.022, kDark);
    softBox(b, {0, kScreen.y, kScreen.z - 0.075}, {0.70, 0.15, 0.030}, 0.02, kSeatShell);
    for (int i = -1; i <= 1; ++i) {
        const Vec3 c = kScreen + Vec3{i * kPitch, 0, 0};
        const Paint p = paint(255, 255, 255, kDisplay, 0.1f);
        const double u0 = double((i + 1) * kCellW + 12) / kTexW, u1 = u0 + 1000.0 / kTexW, v0 = 1 - double(kScreenPx) / kTexH;
        const Vec3 q[4] = {c + Vec3{-kScreenW, -kScreenH, 0}, c + Vec3{kScreenW, -kScreenH, 0}, c + Vec3{kScreenW, kScreenH, 0}, c + Vec3{-kScreenW, kScreenH, 0}};
        const double uv[4][2] = {{u0, v0}, {u1, v0}, {u1, 1}, {u0, 1}};
        for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k], {0, 0, 1}, uv[k][0], uv[k][1], p);
        for (double s : {-1.0, 1.0}) {
            softBox(b, c + Vec3{0, s * (kScreenH + 0.008), -0.002}, {kScreenW + 0.013, 0.008, 0.008}, 0.004, kBlackPart);
            softBox(b, c + Vec3{s * (kScreenW + 0.006), 0, -0.002}, {0.006, kScreenH + 0.010, 0.008}, 0.004, kBlackPart);
        }
    }
    for (double s : {-1.0, 1.0}) {
        b.tube({s * 0.80, kScreen.y + 0.05, kScreen.z - 0.05}, {s * 1.68, kScreen.y + 0.22, kScreen.z + 0.08}, 0.030, kAlloy, 16);
        b.tube({s * 0.80, kScreen.y - 0.10, kScreen.z - 0.05}, {s * 1.68, kScreen.y - 0.32, kScreen.z + 0.08}, 0.024, kAlloy, 16);
        softBox(b, {s * 0.812, kScreen.y, kScreen.z - 0.002}, {0.007, 0.12, 0.008}, 0.004, paint(255, 30, 20, kAlarmLight));
    }
    softBox(b, {0, 0.155, -0.775}, {0.640, 0.052, 0.040}, 0.018, kDark);
    for (int i = 0; i < 4; ++i) {
        const Vec3 c = controlAt(Control(i));
        for (double s : {-1.0, 1.0}) softBox(b, {c.x + s * 0.044, c.y, -0.727}, {0.005, 0.026, 0.014}, 0.003, kAlloy);   // guard
        label(text, i, {c.x, c.y - 0.038, -0.7335}, {1, 0, 0}, {0, 1, 0}, 0.019, {214, 220, 226, 255});
    }
    softBox(b, {0, 0.155, -0.740}, {0.082, 0.046, 0.012}, 0.006, paint(255, 200, 0, kHazard, 0.5f));
    softBox(b, {0, 0.155, -0.730}, {0.050, 0.030, 0.010}, 0.006, kBlackPart);
    label(text, 4, {0, 0.217, -0.752}, {1, 0, 0}, {0, 1, 0}, 0.021, {255, 206, 70, 255});
    // The name, between the windows over the console and on the back wall
    label(text, kLogoCell, Vec3{0, 1.20, kBack - 0.045}, {-1, 0, 0}, {0, 1, 0}, 0.135, {225, 228, 232, 255}, 2);
    room_ = b.upload();
    panes_ = pane.upload();
    labels_ = text.upload();

    softBox(b, {0, 0, -0.008}, {0.030, 0.019, 0.014}, 0.005, paint(230, 234, 240, kButton, 0.3f));
    button_ = b.upload();
    // Escape handle: a T on a shaft, pulled towards the crew
    b.tube({0, 0, -0.05}, {0, 0, 0.045}, 0.012, kAlloy, 14);
    softBox(b, {0, 0, 0.055}, {0.062, 0.016, 0.016}, 0.014, paint(255, 176, 0, kButton, 0.4f));
    handle_ = b.upload();

    // The soft toy every crew hangs up to see when they are weightless
    toy_ = sculpt({-0.075, -0.085, -0.075}, {0.075, 0.075, 0.075}, 0.0030,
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
            return p.y < -0.030 ? paint(250, 190, 170, kCloth, 0.95f) : paint(232, 104, 84, kCloth, 0.95f);
        });
    b.tube({0, 0, 0}, {0, 1, 0}, 0.0016, kBelt, 6);
    thread_ = b.upload();
}

Vec3 Cabin::controlAt(Control c) const {
    switch (c) {
        case FireBottle: return {-0.50, 0.168, -0.728};
        case SplitStage: return {-0.24, 0.168, -0.728};
        case Chutes: return {0.24, 0.168, -0.728};
        case Burn: return {0.50, 0.168, -0.728};
        default: return {0, 0.155, -0.665};
    }
}

// ---- What the crew says ------------------------------------------------------------------------

void Cabin::reset() {
    lines_.clear();
    known_ = {};
    clock_ = 0; lastTime_ = -1;
    alarm_ = plasma_ = rattle_ = 0; lamps_ = 1;
    weight_ = {0, 0, 1};
    toyAt_ = {0.66, 0.86, -1.0}; toySpeed_ = {}; toyTurn_ = {}; toySpin_ = 0;
    for (double& g : glow_) g = 0;
    for (double& p : pressedAt_) p = -100;
    for (int i = 0; i < CrewModels::kPeople; ++i) {
        crew_[i] = Person{};
        crew_[i].seat = kSeats[i];
        crew_[i].clock = i * 3.1;
        crew_[i].nextBlink = 0.7 + i * 0.9;
        for (int k = 0; k < 2; ++k) crew_[i].hand[k] = {kSeats[i] + Vec3{(k ? 1 : -1) * 0.125, 0.155, -0.26}, {k ? -0.25 : 0.25, -0.05, -1}, {0, -1, 0}, false};
        crew_[i].settle();
    }
}

// Lines wait their turn. A heavy one pushes aside everything that is not as important.
void Cabin::say(Speaker who, const std::string& text, int weight) {
    if (weight > 1) while (lines_.size() > 1 || (!lines_.empty() && lines_.front().start < 0)) lines_.pop_back();
    if (weight > 1 && !lines_.empty() && lines_.front().start >= 0) lines_.front().end = std::min(lines_.front().end, clock_ + 0.1);
    if (weight < 1 && !lines_.empty()) return;             // small talk only when it is quiet
    if (lines_.size() > 4) return;
    lines_.push_back({who, text, -1, 1.1 + 0.046 * double(text.size())});     // `end` is a length until it starts
}

const Cabin::Line* Cabin::speaking() const {
    return !lines_.empty() && lines_.front().start >= 0 && clock_ >= lines_.front().start ? &lines_.front() : nullptr;
}

void Cabin::press(Control c) { glow_[c] = 1; pressedAt_[c] = clock_; }

void Cabin::listen(const Sim& sim, const Autopilot& pilot) {
    const double t = sim.time();
    const Emergency& e = pilot.emergency();
    const Body* home = sim.crewBody();
    const Body* stack = sim.stack();
    const bool aboard = home && home == stack;             // the capsule still sits on the ship
    const bool ai = inCharge == Flier::Salvus;
    const bool well = sim.outcome().crewHealth > 0.05 && sim.outcome().crew != CrewFate::Lost;
    auto number = [](int n) { static const char* const w[] = {"No", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"}; return std::string(w[std::clamp(n, 0, 9)]); };
    if (!well) { lines_.clear(); return; }

    for (; known_.events < sim.events().size(); ++known_.events) {
        const Event& v = sim.events()[known_.events];
        if (v.time < t - 3) continue;
        if (v.type == EventType::Liftoff) say(Commander, "Liftoff.");
        if (v.type == EventType::Impact && home && length(v.pos - planet::toGround(home->pos, t)) < 80) say(Pilot, "Something hit us!", 2);
        if (v.type == EventType::ChuteTorn && !aboard) say(Engineer, "A parachute just tore!");
        if (v.type == EventType::StagingFailed) say(Pilot, "The booster is still attached!", 2);
    }
    if (aboard) {
        // Reading the gauges out loud while the decision is being made
        if (e.active && !known_.emergency) { known_.emergency = true; known_.lost = 0; }
        if (e.active && e.lost > known_.lost) {
            say(Pilot, number(e.lost) + (e.lost == 1 ? " engine" : " engines") + " out, " + std::to_string(e.engines) + " still running.");
            known_.lost = e.lost;
        }
        if (e.active && e.fire && !known_.fire) say(Engineer, "Fire in the engine bay, " + print("%.0f degrees.", e.bayTemp - 273));
        if (e.active && e.leak && !known_.leak) say(Specialist, e.emptyIn < 600 ? "Oxygen is leaking. " + print("Empty in %.0f seconds.", e.emptyIn) : "Oxygen is leaking.");
        if (e.active && e.lift < 1 && !known_.weak) { known_.weak = true; say(Pilot, "We can't hold our own weight."); }
        if (e.active && e.choice == Plan::Judge && !known_.thinking && t - e.start > 1.2) {
            known_.thinking = true;
            if (ai) say(Specialist, "What do we do, Salvus?"); else say(Commander, "Everyone keep reading. I need the numbers.");
        }
        if (known_.fire && !e.fire && e.active) say(Engineer, "The bay is cooling down.");
        if (e.active && e.thinAir && !known_.thin && e.choice == Plan::HoldThenSplit) { known_.thin = true; say(Pilot, "The air is thin enough now."); }
        known_.fire = e.fire; known_.leak = known_.leak || e.leak;
        if (e.purged && !known_.purged) press(FireBottle);
        known_.purged = e.purged;
        const bool booster = stack->has(ModuleKind::Booster);
        if (known_.booster && !booster && sim.scenario().start == StartPoint::Pad) { press(SplitStage); say(Engineer, "We're clear of the booster."); }
        known_.booster = booster;
        const bool burning = !booster && (pilot.phase() == Phase::ShipBurn || pilot.phase() == Phase::Deorbit || pilot.phase() == Phase::Landing);
        if (burning && !known_.burning) press(Burn);
        known_.burning = burning;
        if (pilot.phase() == Phase::Orbit && !known_.orbit) { known_.orbit = true; say(Specialist, "Would you look at that.", 0); }
    }
    if (home->heatFlux > 120000 && !known_.plasma) { known_.plasma = true; say(Specialist, "Fire outside the windows. That's just the air.", 0); }
    if (sim.gauges().cabinPressure < 0.93 && !known_.air) { known_.air = true; say(Engineer, "We're losing cabin air. " + print("%.0f percent left.", sim.gauges().cabinPressure * 100), 2); }

    if (pilot.decisionTime() > 0 && pilot.decisionTime() != known_.decision) {
        known_.decision = pilot.decisionTime();
        const bool fresh = t - known_.decision < 5;
        if (fresh && inCharge != Flier::You) say(ai ? Salvus : Commander, pilot.decision(), 2);   // whoever flies decides for themselves
        if (fresh && ai && (e.active || pilot.capsulePhase() == CapsulePhase::Escape)) say(Commander, "Copy, Salvus.");
    }
    if (const CapsulePhase c = pilot.capsulePhase(); c != known_.capsule) {
        known_.capsule = c;
        if (c == CapsulePhase::Escape) press(Escape);
        if (c == CapsulePhase::Deorbit) press(Burn);
        if (c == CapsulePhase::Drogues) { press(Chutes); say(Pilot, "Small parachutes are out."); }
        if (c == CapsulePhase::Mains) { press(Chutes); say(Pilot, "Main parachutes open. Hang on."); }
    }
    if (home->atRest() && !known_.landed && sim.outcome().crew != CrewFate::Lost) {
        known_.landed = true;
        say(Commander, "We're down. Is everyone okay?", 2);
        say(Pilot, sim.outcome().crewHealth > 0.9 ? "All good here." : "Bruised, but still here.");
    }
}

// ---- What the crew does --------------------------------------------------------------------------

void Cabin::act(const Sim& sim, const Autopilot& pilot, double dt) {
    const Body& home = *sim.crewBody();
    const Emergency& e = pilot.emergency();
    const bool aboard = &home == sim.stack(), boosting = aboard && home.has(ModuleKind::Booster), ai = inCharge == Flier::Salvus;
    const double health = sim.outcome().crewHealth, load = length(weight_), alt = planet::altitude(home.pos);
    const bool flying = home.active();
    const bool escaping = pilot.capsulePhase() == CapsulePhase::Escape;
    const bool fighting = e.active || escaping;
    const Line* line = speaking();

    for (int i = 0; i < CrewModels::kPeople; ++i) {
        Person& p = crew_[i];
        const Vec3 at = kSeats[i];
        p.limp = health < 0.35 || sim.outcome().crew == CrewFate::Lost ? 1 : 0;
        const bool falling = !aboard && flying && alt < 4000 && length(home.vel - planet::airVelocity(home.pos)) > 70;
        p.tension = clamp((fighting || falling ? 0.75 : 0) + 0.10 * (load - 2.0) + 0.5 * plasma_ * 0.5 + (1 - health) * 0.6, 0, 1);
        p.lean = fighting && load < 3 ? 0.10 : 0;
        p.talking = line && line->who == i && clock_ < line->end - 0.35 ? 1 : 0;

        // Hands: resting on the lap, holding on when it gets rough
        for (int k = 0; k < 2; ++k) {
            const double s = k ? 1 : -1;
            const bool grip = load > 2.2 || fighting || rattle_ > 0.45;
            p.hand[k] = grip ? Reach{at + Vec3{s * 0.292, 0.090, -0.23}, {0, -0.12, -1}, {0, -1, 0}, false}
                             : Reach{at + Vec3{s * 0.125, 0.155, -0.26}, {-s * 0.25, -0.05, -1}, {0, -1, 0}, false};
        }
        if (i <= Pilot && !ai && flying) p.hand[1] = {at + Vec3{0.292, 0.128, -0.292}, {-0.55, -0.15, -0.8}, {-0.8, 0.1, 0.5}, false};      // on the stick

        // Eyes: mostly the displays, sometimes a window or each other
        const double beat = std::fmod(p.clock * 0.29 + i * 0.37, 1.0);
        const int shown = i == Commander || i == Specialist ? 0 : 2;
        Vec3 look = kScreen + Vec3{(shown - 1) * kPitch, 0.02, 0};
        if (beat > 0.55) look = kScreen;
        if (!fighting && beat > 0.80) {
            const double a = kWindows[i == Pilot ? 1 : i == Commander ? 2 : i == Engineer ? 0 : 3];
            look = i > Pilot || (int(p.clock * 0.29 + i * 0.37) & 1) ? wall(a, kWindowZ) : kSeats[i ^ 1] + Vec3{0, 0.60, -0.1};
        }
        if (plasma_ > 0.3 && beat > 0.4 && i >= Pilot) look = wall(kWindows[i == Engineer ? 0 : i == Specialist ? 3 : 1], kWindowZ);
        if (line && line->who != i) {      // look at whoever speaks, Salvus being the centre display
            if (line->who == Salvus) look = kScreen;
            else if (clock_ - line->start < 1.3 + 0.2 * i || beat < 0.35) look = kSeats[line->who] + Vec3{0, 0.60, -0.10};
        }
        if (line && line->who == i && fighting) look = beat > 0.5 ? kScreen : kSeats[i ^ 1] + Vec3{0, 0.60, -0.1};
        p.lookAt = look;
    }

    // Reaching for the controls. The hand is on its way before the decision falls, because
    // whoever reads the gauges can see it coming.
    auto reach = [&](Speaker who, int side, Control c, double lift) {
        Person& p = crew_[who];
        const bool handle = c == Escape;
        const Vec3 shoulder = kSeats[who] + Vec3{(side ? 1 : -1) * 0.2, 0.41, 0}, to = controlAt(c) + Vec3{0, 0, lift};
        const Vec3 d = normalize(to - shoulder);
        p.hand[side] = handle ? Reach{to + Vec3{0, 0.012, 0.03}, normalize(d + Vec3{0, 0.1, 0}), {0, -1, -0.15}, false}
                              : Reach{to, normalize(d + Vec3{0, 0, -0.5}), normalize(Vec3{0, -1, 0.4}), true};
        if (load < 4) p.lean = std::max(p.lean, handle ? 0.10 : 0.17);
    };
    auto since = [&](Control c) { return clock_ - pressedAt_[c]; };
    if (!ai && crew_[Commander].limp < 1) {
        if (boosting && home.status == BodyStatus::Flying) reach(Commander, 1, Escape, 0.01);      // guarding the way out
        if (e.active && e.fire && !e.purged) reach(Commander, 0, FireBottle, 0.03);
        if (e.active && e.choice == Plan::HoldThenSplit && e.air < 6 * Autopilot::kThinAir) reach(Commander, 0, SplitStage, 0.035);
        if (since(FireBottle) < 0.9) reach(Commander, 0, FireBottle, since(FireBottle) < 0.45 ? -0.004 : 0.03);
        if (since(SplitStage) < 0.9) reach(Commander, 0, SplitStage, since(SplitStage) < 0.45 ? -0.004 : 0.03);
        if (since(Escape) < 1.6) reach(Commander, 1, Escape, 0.07 * smoothstep(0, 0.2, since(Escape)));
        if (!aboard && flying && pilot.capsulePhase() == CapsulePhase::Coast && alt < 12000) reach(Pilot, 0, Chutes, 0.035);
        if (pilot.capsulePhase() == CapsulePhase::Drogues && alt < 3500) reach(Pilot, 0, Chutes, 0.035);
        if (since(Chutes) < 0.9) reach(Pilot, 0, Chutes, since(Chutes) < 0.45 ? -0.004 : 0.03);
        if (since(Burn) < 1.0) reach(Pilot, 1, Burn, since(Burn) < 0.5 ? -0.004 : 0.03);
    }
    // Pointing at the reading they are talking about
    if (line && fighting && line->who == Engineer && clock_ - line->start < 1.8 && load < 3.5) {
        crew_[Engineer].hand[0] = {kScreen + Vec3{kPitch + 0.12, -0.02, 0.03}, normalize(Vec3{-0.35, 0.05, -1}), {0, -1, 0.2}, true};
        crew_[Engineer].lean = 0.17;
    }
    for (Person& p : crew_) p.update(dt, p.limp > 0 && load < 0.1 ? Vec3{} : weight_);
}

bool Cabin::available(const Sim& sim) const {
    const Body* b = sim.crewBody();
    return b && b->status != BodyStatus::Destroyed && b->has(ModuleKind::Capsule);
}

void Cabin::update(const Sim& sim, const Autopilot& pilot, double dt) {
    if (!available(sim)) { lines_.clear(); return; }
    clock_ += dt;
    const Body& home = *sim.crewBody();
    // What they feel, turned into the room's axes, pushes the other way
    const Vec3 felt = !home.active() || home.status == BodyStatus::Clamped ? home.rot.unrotate(normalize(home.pos)) : home.felt;
    weight_ += (kRoomToBody.unrotate(-felt) - weight_) * (1 - std::exp(-dt * 14));
    double burning = 0;
    for (const Module& m : home.modules) for (const Engine& e : m.engines) burning += e.throttle * e.thrustVac;
    const double push = clamp(burning / home.mass / 45, 0, 1);
    const double air = clamp(home.dynamicPressure / 32000, 0, 1);
    const double to = home.active() ? clamp(0.32 * push + 0.55 * air + (pilot.emergency().active ? 0.15 : 0) + (pilot.capsulePhase() == CapsulePhase::Escape && push > 0.1 ? 0.5 : 0), 0, 1) : 0;
    rattle_ += (to - rattle_) * (1 - std::exp(-dt * 5));

    const bool late = lastTime_ < 0 && sim.time() > 3;      // looking in for the first time in the middle of a flight
    listen(sim, pilot);
    if (late) { lines_.clear(); for (double& p : pressedAt_) p = -100; }
    lastTime_ = sim.time();
    if (!lines_.empty() && lines_.front().start >= 0 && clock_ > lines_.front().end) lines_.pop_front();
    if (!lines_.empty() && lines_.front().start < 0) { Line& l = lines_.front(); l.start = clock_ + 0.15; l.end += l.start; }
    act(sim, pilot, dt);

    const Emergency& e = pilot.emergency();
    const bool danger = e.active || pilot.capsulePhase() == CapsulePhase::Escape || sim.gauges().cabinPressure < 0.8;
    const double pulse = std::pow(0.5 + 0.5 * std::sin(clock_ * 2 * kPi * 0.9), 1.5);
    alarm_ += ((danger ? 0.25 + 0.75 * pulse : 0) - alarm_) * (1 - std::exp(-dt * 12));
    lamps_ += ((danger ? 0.42 : home.atRest() ? 1.0 : 0.85) - lamps_) * (1 - std::exp(-dt * 3));
    plasma_ += (clamp((home.heatFlux - 60000) / 350000, 0, 1) - plasma_) * (1 - std::exp(-dt * 2));
    for (double& g : glow_) g *= std::exp(-dt * 0.28);

    // The toy on its thread
    const Vec3 hook{0.66, 1.16, -0.98};
    const int parts = std::max(1, int(std::ceil(dt / 0.005)));
    for (int i = 0; i < parts && dt > 0; ++i) {
        const double h = dt / parts;
        toySpeed_ += (weight_ * planet::kG0 - toySpeed_ * 0.55) * h;
        toyAt_ += toySpeed_ * h;
        const Vec3 d = toyAt_ - hook;
        const double l = length(d);
        constexpr double kThread = 0.27;
        if (l > kThread) {
            const Vec3 n = d / l;
            toyAt_ = hook + n * kThread;
            if (const double out = dot(toySpeed_, n); out > 0) toySpeed_ -= n * (out * 1.12);
        }
        const double most = wallRadius(toyAt_.z) - 0.10, r = std::hypot(toyAt_.x, toyAt_.y);
        if (r > most) { const Vec3 n{toyAt_.x / r, toyAt_.y / r, 0}; toyAt_ -= n * (r - most); toySpeed_ -= n * (1.4 * std::max(0.0, dot(toySpeed_, n))); }
    }
    toySpin_ += dt * (0.25 + 0.4 * length(toySpeed_));
    const Quat hang = lookAlong(normalize(hook - toyAt_), Vec3{std::sin(toySpin_), 0.1, std::cos(toySpin_)});
    toyTurn_ = nlerp(toyTurn_, hang, 1 - std::exp(-dt * 6 * std::min(1.0, 0.15 + length(weight_))));
}

// ---- Looking at it ----------------------------------------------------------------------------------

namespace {
struct Angle { const char* name; Vec3 from, to; double fov; };
const Angle kAngles[] = {
    {"Cabin: the crew", {0.0, 1.08, -1.05}, {0.0, 0.41, 0.0}, 64},
    {"Cabin: over their shoulders", {0.0, 1.05, 0.10}, {0.0, 0.37, -0.78}, 62},
    {"Cabin: the controls", {-0.62, 0.62, -0.40}, {0.02, 0.19, -0.74}, 54},
    {"Cabin: commander", {-0.02, 0.76, -0.74}, {-0.36, 0.53, 0.0}, 46},
    {"Cabin: pilot", {0.05, 0.76, -0.74}, {0.37, 0.53, 0.0}, 46},
    {"Cabin: from the hatch", {-1.36, 0.80, -0.92}, {0.18, 0.36, -0.14}, 58},
    {"Cabin: window", {0.24, 0.80, -0.42}, {0.76, 1.46, -1.22}, 60}};
}  // namespace

void Cabin::nextAngle() { angle_ = (angle_ + 1) % int(std::size(kAngles)); yaw_ = pitch_ = 0; zoom_ = 1; }
const char* Cabin::angleName() const { return kAngles[angle_].name; }
void Cabin::look(double dx, double dy) { yaw_ = clamp(yaw_ + dx * zoom_, -1.5, 1.5); pitch_ = clamp(pitch_ + dy * zoom_, -0.9, 0.9); }

Pose Cabin::pose(const Sim& sim, double blend) const {
    const Body& b = *sim.crewBody();
    const Pose p = Scene::poseOf(sim, b, blend);
    const double base = b.baseOf(b.find(ModuleKind::Capsule));
    return {p.pos + p.rot.rotate({0, base + kFloor - b.cg, 0}), p.rot * kRoomToBody};
}

View Cabin::view(const Sim& sim, double blend) const {
    const Angle& a = kAngles[angle_];
    const Pose room = pose(sim, blend);
    const Vec3 ahead = normalize(a.to - a.from), side = normalize(cross(ahead, {0, 1, 0}));
    Vec3 dir = axisAngle({0, 1, 0}, yaw_).rotate(axisAngle(side, pitch_).rotate(ahead));
    // Bolted to the wall, so it shakes with the ship
    auto noise = [&](double f, double s) { return std::sin(clock_ * f + s) * 0.6 + std::sin(clock_ * f * 1.7 + s * 3) * 0.4; };
    const double amount = 0.0042 * rattle_;
    dir = normalize(dir + side * (amount * noise(67, 0)) + Vec3{0, amount * noise(73, 1), 0});
    View v;
    v.pos = room.pos + room.rot.rotate(a.from + Vec3{noise(59, 2), noise(63, 4), 0} * (0.0012 * rattle_));
    v.forward = room.rot.rotate(dir);
    v.up = room.rot.rotate({0, 1, 0});
    v.fov = a.fov * zoom_;
    v.ear = Ear::Cabin;
    return v;
}

void Cabin::build(const Sim& sim, double blend, Frame& f) const {
    const Pose room = pose(sim, blend);
    Interior& in = f.inside;
    in.on = true;
    in.pos = room.pos;
    in.rot = room.rot;
    in.screens = screens_.texture.id;
    in.screenAt = kScreen;
    in.alarm = alarm_;
    in.lamps = lamps_;
    in.plasma = plasma_;
    const bool ai = inCharge == Flier::Salvus;
    for (int i = 0; i < 3; ++i) in.screenLight[i] = lerp(ai && i == 1 ? Vec3{0.35, 0.75, 1.1} : Vec3{0.62, 0.74, 0.92}, Vec3{1.25, 0.42, 0.34}, alarm_ * (i == 1 ? 0.9 : 0.45));

    in.items.push_back({&room_, {}, {}, 0, true, {}});
    in.items.push_back({&labels_, {}, {}, 0, false, {}});
    in.glass.push_back({&panes_, {}, {}, 0, false, {}});
    for (int i = 0; i < 4; ++i) {
        const double down = 0.007 * (1 - smoothstep(0.35, 0.6, clock_ - pressedAt_[i]));
        in.items.push_back({&button_, controlAt(Control(i)) - Vec3{0, 0, down}, {}, float(glow_[i]), false, {}});
    }
    const double pulled = pressedAt_[Escape] > 0 ? smoothstep(0.0, 0.18, clock_ - pressedAt_[Escape]) : 0;
    in.items.push_back({&handle_, controlAt(Escape) + Vec3{0, 0, -0.045 + 0.055 * pulled}, axisAngle({0, 0, 1}, -0.9 * pulled), float(std::max(glow_[Escape], 0.10 + 0.25 * alarm_)), true, {}});
    const Vec3 hook{0.66, 1.16, -0.98}, top = toyAt_ + toyTurn_.rotate({0, 0.058, 0});
    in.items.push_back({&toy_, toyAt_, toyTurn_, 0, true, {}});
    const Vec3 up = hook - top;
    in.items.push_back({&thread_, top, lookAlong(normalize(up), anyPerpendicular(normalize(up))), 0, false, {}});
    in.items.back().stretch = float(length(up));
    for (int i = 0; i < CrewModels::kPeople; ++i) people_.add(crew_[i], i, rattle_, in);

    // Smoke and spray stay outside
    std::erase_if(f.puffs, [&](const Puff& p) { return length(p.pos - f.view.pos) < 3.5 + p.size + length(p.streak); });

    // The sharp shadow map only has to cover the room
    f.shadowCentre = room.pos + room.rot.rotate({0, 0, -0.85});
    f.shadowRadius = 2.7;
}

// ---- Displays ------------------------------------------------------------------------------------------

void Cabin::drawScreens(Hud& hud, const Sim& sim, const Autopilot& pilot) {
    if (!available(sim)) return;
    const int w = hud.width, h = hud.height;
    hud.width = 1920; hud.height = 1080;                    // so that text sizes are in pixels
    BeginTextureMode(screens_);
    ClearBackground(BLACK);
    const Body& home = *sim.crewBody();
    const Emergency& e = pilot.emergency();
    const bool ai = inCharge == Flier::Salvus, aboard = &home == sim.stack();
    const double t = sim.time(), alt = std::max(0.0, planet::altitude(home.pos));
    const Color back{5, 9, 15, 255}, line{40, 56, 74, 255};
    auto head = [&](float x, const std::string& s, Color c, Color ink = kInk) {
        DrawRectangleRec({x, 0, 1000, 84}, c);
        hud.text(s, x + 32, 16, 54, ink, true);
    };
    for (int i = 0; i < 3; ++i) DrawRectangleRec({float(i * kCellW), 0, float(kCellW), float(kScreenPx)}, back);

    {   // Left: how it flies
        const float x = 12;
        head(x, aboard ? name(pilot.phase()) : name(pilot.capsulePhase()), {16, 26, 38, 255});
        const Vec3 up = normalize(home.pos), nose = home.rot.rotate({0, 1, 0}), wind = home.vel - planet::airVelocity(home.pos);
        const double speed = alt > 120000 ? length(home.vel) : length(wind), climb = dot(home.vel, up);
        auto stat = [&](float y, const char* what, const std::string& value, Color c = kInk) {
            hud.text(what, x + 32, y, 34, kDim);
            hud.text(value, x + 32, y + 28, 84, c, true);
        };
        stat(104, "Altitude", alt < 10000 ? print("%.0f m", alt) : print("%.1f km", alt / 1000));
        stat(234, "Speed", print("%.0f km/h", speed * 3.6));
        stat(364, "Climb", print("%+.0f m/s", climb), climb < -100 && alt < 3000 ? kBad : kInk);
        stat(494, "Load", print("%.1f g", home.gLoad), home.gLoad > 6 ? kBad : home.gLoad > 4 ? kWarm : kInk);
        // Attitude ball: sky above, ground below, the nose in the middle
        const Vector2 c{x + 716, 344};
        const float r = 236;
        const double pitch = std::asin(clamp(dot(nose, up), -1, 1)), tilt = std::atan2(dot(home.rot.rotate({1, 0, 0}), up), dot(home.rot.rotate({0, 0, 1}), up));
        const double cut = clamp(std::sin(pitch), -0.999, 0.999), half = std::acos(cut) / kDeg;       // half the angle the ground takes up
        DrawCircleV(c, r, {38, 104, 168, 255});
        const float mid = float(90 + tilt / kDeg);
        DrawCircleSector(c, r, mid - float(half), mid + float(half), 48, {104, 78, 52, 255});
        if (cut < 0) {
            const Vector2 a{c.x + r * std::cos(float((mid - half) * kDeg)), c.y + r * std::sin(float((mid - half) * kDeg))}, b{c.x + r * std::cos(float((mid + half) * kDeg)), c.y + r * std::sin(float((mid + half) * kDeg))};
            DrawTriangle(c, b, a, {104, 78, 52, 255}); DrawTriangle(c, a, b, {104, 78, 52, 255});
        } else {
            const Vector2 a{c.x + r * std::cos(float((mid - half) * kDeg)), c.y + r * std::sin(float((mid - half) * kDeg))}, b{c.x + r * std::cos(float((mid + half) * kDeg)), c.y + r * std::sin(float((mid + half) * kDeg))};
            DrawTriangle(c, b, a, {38, 104, 168, 255}); DrawTriangle(c, a, b, {38, 104, 168, 255});
        }
        DrawRing(c, r - 2, r + 10, 0, 360, 72, line);
        for (int i = 0; i < 24; ++i) { const float a = i * 15 * float(kDeg), k = i % 6 ? 14.0f : 30.0f; DrawLineEx({c.x + (r - k) * std::cos(a), c.y + (r - k) * std::sin(a)}, {c.x + r * std::cos(a), c.y + r * std::sin(a)}, 4, Fade(WHITE, 0.6f)); }
        DrawLineEx({c.x - 90, c.y}, {c.x - 26, c.y}, 9, kWarm); DrawLineEx({c.x + 26, c.y}, {c.x + 90, c.y}, 9, kWarm);
        DrawCircleV(c, 8, kWarm);
        hud.text(std::abs(pitch) < 0.5 * kDeg ? "Nose level" : print(pitch > 0 ? "Nose %.0f degrees up" : "Nose %.0f degrees down", std::abs(pitch) / kDeg), c.x, 594, 32, kDim, false, 0.5f);
    }
    {   // Centre: who decides, and what
        const float x = float(kCellW) + 12;
        const bool trouble = e.active || pilot.capsulePhase() == CapsulePhase::Escape;
        const bool flash = std::fmod(clock_, 1.1) < 0.6;
        if (trouble) head(x, pilot.capsulePhase() == CapsulePhase::Escape ? "ESCAPE" : "BOOSTER EMERGENCY", flash ? kBad : Color{110, 24, 20, 255});
        else head(x, "Decisions", {16, 26, 38, 255});
        const Color who = ai ? kAi : kInk;
        const std::string badge = ai ? "SALVUS IN CHARGE" : inCharge == Flier::You ? "YOU ARE IN CHARGE" : "CREW IN CHARGE";
        DrawRectangleRounded({x + 654, 14, 330, 56}, 0.4f, 10, ai ? kAi : Color{230, 234, 238, 255});
        hud.text(badge, x + 819, 20, 42, {8, 12, 18, 255}, true, 0.5f);
        if (e.active) {
            auto cell = [&](int i, const char* what, const std::string& v, Color c) {
                const float cx = x + 32 + float(i % 4) * 242;
                hud.text(what, cx, 98, 28, kDim);
                hud.text(v, cx, 124, 56, c, true);
            };
            cell(0, "Engines", std::to_string(e.engines) + " of " + std::to_string(e.engines + e.lost), e.lost ? kBad : kInk);
            cell(1, "Push / weight", print("%.2f", e.lift), e.lift >= 1.05 ? kGood : kBad);
            cell(2, "Oxygen", e.leak && e.emptyIn < 600 ? print("%.0f s left", e.emptyIn) : e.leak ? "leaking" : "holding", e.leak ? kBad : kGood);
            cell(3, "Engine bay", print("%.0f C", e.bayTemp - 273), e.fire ? kBad : kGood);
            const struct { Plan plan; const char* text; } ways[] = {{Plan::Escape, "Escape now"}, {Plan::HoldThenSplit, "Hold on, split in thin air"}, {Plan::SplitNow, "Split now"}, {Plan::CarryOn, "Carry on to orbit"}};
            for (int i = 0; i < 4; ++i) {
                const bool on = ways[i].plan == e.choice;
                const float y = 204 + float(i) * 82;
                DrawRectangleRounded({x + 24, y, 952, 72}, 0.2f, 8, on ? who : Fade(WHITE, 0.08f));
                hud.text(ways[i].text, x + 52, y + 9, 54, on ? Color{8, 12, 18, 255} : kInk, true);
            }
            if (e.choice == Plan::Judge) {
                const float k = float(std::fmod(clock_ * 0.55, 1.0));
                DrawRectangleRec({x + 24, 540, 952, 8}, Fade(WHITE, 0.1f));
                DrawRectangleRec({x + 24 + 700 * k, 540, 252, 8}, who);
                hud.text(ai ? "Salvus is weighing the options" : "The crew is deciding", x + 500, 562, 44, who, true, 0.5f);
            } else hud.text(ai ? "Salvus has decided" : "The commander has decided", x + 500, 556, 44, who, true, 0.5f);
        } else {
            if (ai) {     // the mark, breathing
                const float s = 176 + 6 * float(std::sin(clock_ * 1.6));
                const Rectangle src{kMark.u * float(logo_.width), kMark.v * float(logo_.height), kMark.w * float(logo_.width), kMark.h * float(logo_.height)};
                DrawTexturePro(logo_, src, {x + 140 - s * kMark.aspect / 2, 340 - s / 2, s * kMark.aspect, s}, {0, 0}, 0, kAi);
                const bool speaks = speaking() && speaking()->who == Salvus;
                for (int i = 0; i < 3; ++i) { const float k = float(std::fmod(clock_ * (speaks ? 0.8 : 0.25) + i / 3.0, 1.0)); DrawRing({x + 140, 340}, 118 + 40 * k, 122 + 40 * k, 0, 360, 48, Fade(kAi, (1 - k) * 0.5f)); }
            }
            const float left = ai ? x + 320 : x + 40, wide = ai ? 640.0f : 920.0f;
            const bool any = pilot.decisionTime() > 0;
            hud.text(any ? "Latest decision" : "Mission", left, 116, 34, kDim);
            hud.paragraph(any ? pilot.decision() : sim.scenario().title, left, 156, any ? 58 : 84, wide, kInk, true);
            hud.text(any ? print("%.0f s ago", std::max(0.0, t - pilot.decisionTime())) : t < Autopilot::kLaunchTime && sim.scenario().start == StartPoint::Pad ? print("Liftoff in %.0f s", std::max(0.0, 6.4 - t)) : "Everything as planned", left, 560, 44, any ? kDim : kGood, true);
        }
    }
    {   // Right: how the vehicle is doing
        const float x = float(2 * kCellW) + 12;
        head(x, aboard ? home.has(ModuleKind::Booster) ? "Booster and ship" : "Ship" : "Capsule", {16, 26, 38, 255});
        hud.vehicle(home, x + 190, 540, home.has(ModuleKind::Booster) ? 410.0f : 330.0f);
        float y = 116;
        auto bar = [&](const char* what, double v, const std::string& text = "") {
            v = clamp(v, 0, 1);
            const Color c = v > 0.75 ? kGood : v > 0.4 ? kWarm : kBad;
            hud.text(what, x + 400, y, 40, kDim);
            hud.text(text.empty() ? print("%.0f%%", v * 100) : text, x + 968, y - 4, 48, c, true, 1);
            DrawRectangleRounded({x + 400, y + 46, 568, 14}, 1, 6, Fade(WHITE, 0.10f));
            if (v > 0.01) DrawRectangleRounded({x + 400, y + 46, std::max(14.0f, 568 * float(v)), 14}, 1, 6, c);
            y += 86;
        };
        const Gauges& g = sim.gauges();
        const Module& low = home.modules[0];
        double hull = 1;
        for (const Module& m : home.modules) hull = std::min(hull, m.hull);
        if (aboard) {
            const TankGauge* tanks = low.kind == ModuleKind::Booster ? g.boosterTanks.data() : g.shipTanks.data();
            bar("Oxygen tank", tanks[0].level);
            bar("Fuel tank", tanks[1].level);
        } else bar("Propellant", low.prop / low.propCapacity);
        bar("Hull", hull);
        const int s = home.find(aboard ? ModuleKind::Ship : ModuleKind::Capsule);
        if (s >= 0) bar("Heat shield", home.modules[size_t(s)].shield);
        bar("Cabin air", g.cabinPressure);
        bar("Crew", sim.outcome().crewHealth);
    }
    // Printed labels and the logo
    DrawRectangle(0, kScreenPx, kTexW, kTexH - kScreenPx, BLACK);
    for (int i = 0; i < int(std::size(kLabels)); ++i) hud.text(kLabels[i], float(i % 6 * kLabelW + kLabelW / 2), float(kScreenPx + i / 6 * kLabelH + 3), 60, WHITE, true, 0.5f);
    {
        const Rectangle src{kLogo.u * float(logo_.width), kLogo.v * float(logo_.height), kLogo.w * float(logo_.width), kLogo.h * float(logo_.height)};
        const float tall = 60, wide = tall * kLogo.aspect;
        DrawTexturePro(logo_, src, {float(kLogoCell % 6 * kLabelW + kLabelW) - wide / 2, float(kScreenPx + kLogoCell / 6 * kLabelH + 2), wide, tall}, {0, 0}, 0, WHITE);
    }
    EndTextureMode();
    GenTextureMipmaps(&screens_.texture);
    hud.width = w; hud.height = h;
}

void Cabin::drawTalk(Hud& hud) const {
    const float u = float(hud.height) / 1080.0f, w = float(hud.width);
    const Line* l = speaking();
    if (!l) return;
    const float a = float(clamp(std::min((clock_ - l->start) / 0.12, (l->end - clock_) / 0.25), 0, 1));
    const Color who = l->who == Salvus ? kAi : l->who == Commander ? Color{255, 206, 96, 255} : Color{150, 226, 184, 255};
    const float wide = 1120 * u, tall = hud.paragraph(l->text, 0, 0, 36, wide, BLANK, true), y = float(hud.height) - (inCharge == Flier::You ? 400 : 236) * u - tall;
    DrawRectangleRounded({w / 2 - wide / 2 - 28 * u, y - 44 * u, wide + 56 * u, tall + 60 * u}, 0.10f, 8, Fade(Color{8, 12, 18, 255}, 0.70f * a));
    hud.text(kRoles[l->who], w / 2, y - 36 * u, 24, Fade(who, a), true, 0.5f);
    hud.paragraph(l->text, w / 2, y - 4 * u, 36, wide, Fade(kInk, a), true, 0.5f);
}

}  // namespace salvus
