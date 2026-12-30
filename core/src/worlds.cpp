#include "salvus/worlds.hpp"

#include <cstdio>

namespace salvus {
namespace {

constexpr double kAu = 1.495978707e11, kCentury = 36525 * 86400.0;

const WorldInfo kInfo[kWorlds] = {
    {"sun", "Sun", 6.957e8, 1.32712440018e20, 2192832, 286.13, 63.87, 1e15, false},
    {"mercury", "Mercury", 2439700, 2.2032e13, 5067032, 281.01, 61.42, 1.12e8, false},
    {"venus", "Venus", 6051800, 3.24859e14, -20997360, 272.76, 67.16, 6.16e8, false},
    {"earth", "Earth", 6371000, 3.986004418e14, 86164.1, 0, 90, 9.24e8, false},
    {"moon", "Moon", 1737400, 4.9048695e12, 2360591.5, 269.99, 66.54, 6.61e7, true},
    {"mars", "Mars", 3389500, 4.282837e13, 88642.66, 317.68, 52.89, 5.76e8, true},
    {"jupiter", "Jupiter", 69911000, 1.26686534e17, 35729.7, 268.06, 64.50, 4.82e10, false},
    {"saturn", "Saturn", 58232000, 3.7931187e16, 38362.4, 40.59, 83.54, 5.48e10, false},
    {"uranus", "Uranus", 25362000, 5.793939e15, -62063.7, 257.31, -15.18, 5.18e10, false},
    {"neptune", "Neptune", 24622000, 6.836529e15, 57996, 299.36, 43.46, 8.67e10, false},
};

// JPL's mean orbits, good to a few arc minutes from 1800 to 2050: size (AU), eccentricity, tilt,
// mean longitude, longitude of perihelion, node (degrees), then their change per century.
struct Path { double at[6], rate[6]; };
const Path kPaths[] = {
    {{0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593}, {0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081}},
    {{0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255}, {0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418}},
    {{1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0}, {0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0}},
    {{1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891}, {0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343}},
    {{5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909}, {-0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106}},
    {{9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448}, {-0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794}},
    {{19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.95427630, 74.01692503}, {-0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589}},
    {{30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574}, {0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664}},
};

Vec3 onPath(const Path& p, double t) {
    const double T = t / kCentury;
    double e[6];
    for (int i = 0; i < 6; ++i) e[i] = p.at[i] + p.rate[i] * T;
    const double ecc = e[1], M = std::remainder((e[3] - e[4]) * kDeg, 2 * kPi);
    double E = M + ecc * std::sin(M);
    for (int i = 0; i < 6; ++i) E -= (E - ecc * std::sin(E) - M) / (1 - ecc * std::cos(E));
    const double x = e[0] * kAu * (std::cos(E) - ecc), y = e[0] * kAu * std::sqrt(1 - ecc * ecc) * std::sin(E);
    const double w = (e[4] - e[5]) * kDeg, O = e[5] * kDeg, I = e[2] * kDeg;
    const double cw = std::cos(w), sw = std::sin(w), cO = std::cos(O), sO = std::sin(O), cI = std::cos(I), sI = std::sin(I);
    return {(cw * cO - sw * sO * cI) * x + (-sw * cO - cw * sO * cI) * y,
            (cw * sO + sw * cO * cI) * x + (-sw * sO + cw * cO * cI) * y, sw * sI * x + cw * sI * y};
}

// The Astronomical Almanac's short series, good to a third of a degree. From the Earth's centre.
Vec3 moonFromEarth(double t) {
    const double T = t / kCentury;
    auto s = [&](double a, double b) { return std::sin(std::remainder(a + b * T, 360) * kDeg); };
    auto c = [&](double a, double b) { return std::cos(std::remainder(a + b * T, 360) * kDeg); };
    double lon = 218.32 + 481267.881 * T + 6.29 * s(135.0, 477198.87) - 1.27 * s(259.3, -413335.36) + 0.66 * s(235.7, 890534.22) +
                 0.21 * s(269.9, 954397.74) - 0.19 * s(357.5, 35999.05) - 0.11 * s(186.5, 966404.03);
    lon -= 1.397 * T;    // from the equinox of the day to J2000
    const double lat = 5.13 * s(93.3, 483202.02) + 0.28 * s(228.2, 960400.89) - 0.28 * s(318.3, 6003.15) - 0.17 * s(217.6, -407332.21);
    const double par = 0.9508 + 0.0518 * c(135.0, 477198.87) + 0.0095 * c(259.3, -413335.36) + 0.0078 * c(235.7, 890534.22) + 0.0028 * c(269.9, 954397.74);
    const double r = 6378137 / std::sin(par * kDeg), l = std::remainder(lon, 360) * kDeg, b = lat * kDeg;
    return {r * std::cos(b) * std::cos(l), r * std::cos(b) * std::sin(l), r * std::sin(b)};
}

}  // namespace

const WorldInfo& info(World w) { return kInfo[int(w)]; }

Vec3 pole(World w) {
    static const auto all = [] {
        std::vector<Vec3> v;
        const double tilt = 23.43928 * kDeg;
        for (const WorldInfo& i : kInfo) {
            const double a = i.poleRa * kDeg, d = i.poleDec * kDeg;
            const Vec3 q{std::cos(d) * std::cos(a), std::cos(d) * std::sin(a), std::sin(d)};
            v.push_back({q.x, q.y * std::cos(tilt) + q.z * std::sin(tilt), q.z * std::cos(tilt) - q.y * std::sin(tilt)});
        }
        return v;
    }();
    return all[size_t(w)];
}

Vec3 worldPosition(World w, double t) {
    switch (w) {
        case World::Sun: case World::Count: return {};
        case World::Mercury: return onPath(kPaths[0], t);
        case World::Venus: return onPath(kPaths[1], t);
        case World::Earth: return onPath(kPaths[2], t) - moonFromEarth(t) * (1 / 82.3006);
        case World::Moon: return onPath(kPaths[2], t) + moonFromEarth(t) * (1 - 1 / 82.3006);
        default: return onPath(kPaths[int(w) - 2], t);
    }
}
Vec3 worldVelocity(World w, double t) { return (worldPosition(w, t + 60) - worldPosition(w, t - 60)) / 120; }

Quat worldRotation(World w, double t) {
    // The Moon keeps one face to the Earth: its turn is set so that its zero meridian looks at us.
    const Vec3 up = pole(w);
    if (w == World::Moon) return lookAlong(up, worldPosition(World::Earth, t) - worldPosition(World::Moon, t));
    return axisAngle(up, std::remainder(2 * kPi * std::fmod(t / info(w).day, 1.0), 2 * kPi)) * lookAlong(up, {1, 0, 0});
}

planet::Air worldAir(World w, double h) {
    if (w == World::Earth) return planet::atmosphere(h);
    if (w == World::Mars) {      // fit to the Viking profiles: 610 Pa at the mean level
        if (h > 250000) return {};
        h = std::max(h, -8000.0);
        const double T = h < 7000 ? 242.1 - 0.000998 * h : std::max(140.0, 249.7 - 0.00222 * h);
        const double p = 699 * std::exp(-0.00009 * h);
        return {p / (192.1 * T), p, std::sqrt(1.29 * 192.1 * T)};
    }
    return {};
}

double secondsAt(int y, int m, int d) {
    const int a = (14 - m) / 12, yy = y + 4800 - a, mm = m + 12 * a - 3;
    const long n = d + (153L * mm + 2) / 5 + 365L * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
    return double(n - 2451545) * 86400.0;
}
std::string dateOf(double t) {
    long a = long(std::floor(t / 86400 + 0.5)) + 2451545 + 32044;
    const long b = (4 * a + 3) / 146097, c = a - 146097 * b / 4, d = (4 * c + 3) / 1461, e = c - 1461 * d / 4, m = (5 * e + 2) / 153;
    static const char* names[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char s[32];
    std::snprintf(s, sizeof s, "%ld %s %ld", e - (153 * m + 2) / 5 + 1, names[(m + 2) % 12], 100 * b + d - 4800 + m / 10);
    return s;
}

Vec3 pull(World centre, const Vec3& pos, double t, World skip) {
    Vec3 a;
    const Vec3 here = worldPosition(centre, t);
    for (int i = 0; i < kWorlds; ++i) {
        const World w = World(i);
        if (w == skip) continue;
        const double mu = kInfo[i].mu;
        if (w == centre) {
            const double d2 = dot(pos, pos);
            a -= pos * (mu / (d2 * std::sqrt(d2)));
            continue;
        }
        const Vec3 d = worldPosition(w, t) - here, r = d - pos;
        const double r2 = dot(r, r), d2 = dot(d, d);
        a += r * (mu / (r2 * std::sqrt(r2))) - d * (mu / (d2 * std::sqrt(d2)));   // it pulls on the centre as well
    }
    return a;
}

World strongest(World centre, const Vec3& pos, double t) {
    const Vec3 at = worldPosition(centre, t) + pos;
    World best = World::Sun;
    for (int i = 1; i < kWorlds; ++i) {
        const double grip = World(i) == centre ? 1.05 : 1.0;    // no flicker at the edge
        if (length(at - worldPosition(World(i), t)) < kInfo[i].influence * grip && (best == World::Sun || kInfo[i].influence < info(best).influence)) best = World(i);
    }
    return best;
}

void fall(World centre, Vec3& pos, Vec3& vel, double t, double t1, World skip) {
    while (t < t1) {
        const Vec3 at = worldPosition(centre, t) + pos;
        double bend = 1e30;
        for (int i = 0; i < kWorlds; ++i) {
            if (World(i) == skip) continue;
            const Vec3 d = at - worldPosition(World(i), t);
            const double r = length(d);
            bend = std::min(bend, r * r * r / kInfo[i].mu);
        }
        const double h = std::min(t1 - t, 0.025 * std::sqrt(bend));
        const Vec3 a1 = pull(centre, pos, t, skip);
        const Vec3 v2 = vel + a1 * (h / 2), a2 = pull(centre, pos + vel * (h / 2), t + h / 2, skip);
        const Vec3 v3 = vel + a2 * (h / 2), a3 = pull(centre, pos + v2 * (h / 2), t + h / 2, skip);
        const Vec3 v4 = vel + a3 * h, a4 = pull(centre, pos + v3 * h, t + h, skip);
        pos += (vel + v2 * 2 + v3 * 2 + v4) * (h / 6);
        vel += (a1 + a2 * 2 + a3 * 2 + a4) * (h / 6);
        t += h;
        if (h < 1e-9) break;
    }
}

bool lambert(const Vec3& r1, const Vec3& r2, double time, double mu, const Vec3& normal, Vec3& v1, Vec3& v2) {
    // Universal variables, solved by halving: slow but it cannot run away.
    const double l1 = length(r1), l2 = length(r2);
    double angle = angleBetween(r1, r2);
    if (dot(cross(r1, r2), normal) < 0) angle = 2 * kPi - angle;
    const double A = std::sin(angle) * std::sqrt(l1 * l2 / (1 - std::cos(angle)));
    if (std::abs(A) < 1e-3 * std::sqrt(l1 * l2)) return false;
    auto series = [](double z, double& C, double& S) {
        if (z > 1e-6) { const double s = std::sqrt(z); C = (1 - std::cos(s)) / z; S = (s - std::sin(s)) / (s * z); }
        else if (z < -1e-6) { const double s = std::sqrt(-z); C = (std::cosh(s) - 1) / -z; S = (std::sinh(s) - s) / (s * -z); }
        else { C = 0.5; S = 1.0 / 6; }
    };
    double lo = -4 * kPi * kPi, hi = 4 * kPi * kPi - 1e-6, y = 0;
    for (int i = 0; i < 70; ++i) {
        const double z = (lo + hi) / 2;
        double C, S;
        series(z, C, S);
        y = l1 + l2 + A * (z * S - 1) / std::sqrt(C);
        if (y < 0) { lo = z; continue; }
        const double x = std::sqrt(y / C);
        ((x * x * x * S + A * std::sqrt(y)) / std::sqrt(mu) < time ? lo : hi) = z;
    }
    if (y <= 0) return false;
    const double f = 1 - y / l1, g = A * std::sqrt(y / mu), gd = 1 - y / l2;
    v1 = (r2 - r1 * f) / g;
    v2 = (r2 * gd - r1) / g;
    return true;
}

// ---- ground ---------------------------------------------------------------------------------
namespace {
uint32_t mixed(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(y) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
    return h;
}
double unit(uint32_t h) { return double(h >> 8) / 16777216.0; }
// Smooth noise, -1..1
double wave(double x, double z, uint32_t seed) {
    const int i = int(std::floor(x)), j = int(std::floor(z));
    const double u = x - i, v = z - j;
    auto fade = [](double f) { return f * f * f * (f * (f * 6 - 15) + 10); };
    auto slope = [&](int a, int b) {
        const double g = unit(mixed(i + a, j + b, seed)) * 2 * kPi;
        return std::cos(g) * (u - a) + std::sin(g) * (v - b);
    };
    const double fu = fade(u), fv = fade(v);
    return 1.5 * lerp(lerp(slope(0, 0), slope(1, 0), fu), lerp(slope(0, 1), slope(1, 1), fu), fv);
}
double hills(double x, double z, double size, int octaves, double finest, uint32_t seed, bool ridged = false) {
    double a = 1, s = 0;
    for (int i = 0; i < octaves && size > finest * 2; ++i) {
        const double n = wave(x / size, z / size, seed + uint32_t(i));
        s += a * (ridged ? 0.6 - 1.4 * std::abs(n) : n);
        a *= ridged ? 0.46 : 0.5; size *= 0.49;
        const double turned = 0.8 * x - 0.6 * z;      // turn each layer, so no grid shows
        z = 0.6 * x + 0.8 * z; x = turned;
    }
    return s;
}
// One size of crater, one candidate in each cell of a grid.
double craters(double x, double z, double cell, double share, double fresh, uint32_t seed) {
    const int ci = int(std::floor(x / cell)), cj = int(std::floor(z / cell));
    double sum = 0;
    for (int j = cj - 1; j <= cj + 1; ++j) for (int i = ci - 1; i <= ci + 1; ++i) {
        const uint32_t h = mixed(i, j, seed);
        if (unit(h) > share) continue;
        const double size = unit(mixed(i, j, seed + 1)), r = cell * (0.10 + 0.24 * size * size);
        const double cx = (i + 0.2 + 0.6 * unit(mixed(i, j, seed + 2))) * cell, cz = (j + 0.2 + 0.6 * unit(mixed(i, j, seed + 3))) * cell;
        const double dx = x - cx, dz = z - cz, d2 = (dx * dx + dz * dz) / (r * r);
        if (d2 > 6.0) continue;
        const double age = fresh * (0.25 + 0.75 * unit(mixed(i, j, seed + 4)));
        double d = std::sqrt(d2);
        d *= 1 + 0.05 * std::sin(std::atan2(dz, dx) * 5 + unit(h) * 6);    // not quite round
        const double rim = 0.075 * r * age, bowl = 0.42 * r * age;
        if (d < 1) {
            const double floor = std::max(d, r > 700 ? 0.45 : 0.16);       // big ones have flat floors
            sum += rim - (bowl + rim) * std::pow(1 - floor * floor, 1.15);
        } else sum += rim * std::pow(d, -3.2) * smoothstep(2.45, 1.4, d);
    }
    return sum;
}
}  // namespace

double groundHeight(World w, double x, double z, double finest) {
    const double far = std::hypot(x, z);
    if (w == World::Moon) {
        const double calm = smoothstep(60, 900, far);
        double h = 7 * hills(x, z, 900, 5, finest, 11) * lerp(0.25, 1, calm);
        // Old mountains round the plain
        const double edge = smoothstep(5000, 21000, far + 3500 * wave(x / 9000, z / 9000, 5));
        if (edge > 0) h += edge * (900 * hills(x, z, 15000, 9, finest, 31) + 1500);
        double cell = 15000;
        for (uint32_t k = 0; k < 9 && cell > finest * 5; ++k, cell *= 0.37)
            h += craters(x, z, cell, k < 3 ? 0.55 : 0.75, k < 6 ? 0.8 : 0.55, 100 + 10 * k) * (cell > 500 ? calm : lerp(0.35, 1, smoothstep(8, 60, far)));
        return h;
    }
    if (w == World::Mars) {
        const double calm = smoothstep(40, 700, far);
        double h = 9 * hills(x, z, 1100, 6, finest, 211) * lerp(0.2, 1, calm);
        // Table mountains, their sides cut into steps by hard layers of rock
        const double where = hills(x, z, 5200, 5, finest, 241) + 0.75 * smoothstep(1500, 9000, far) - 0.45;
        const double rise = smoothstep(0.02, 0.42, where);
        if (rise > 0) {
            const double steps = 7, s = rise * steps, k = std::floor(s);
            const double terrace = (k + smoothstep(0.30, 0.95, s - k)) / steps;
            h += (420 + 260 * wave(x / 12000, z / 12000, 7)) * lerp(rise, terrace, 0.75) + 12 * rise * hills(x, z, 160, 5, finest, 261, true);
        }
        const double flat = 1 - rise;
        // Dunes in patches, ripples on top of them
        const double sand = smoothstep(-0.05, 0.45, wave(x / 700, z / 700, 281)) * smoothstep(25, 180, far) * flat;
        if (finest < 12 && sand > 0) {
            const double bend = 14 * wave(x / 90, z / 90, 283);
            const double s = (x * 0.86 + z * 0.5 + bend) / 34, f = s - std::floor(s);
            h += sand * 2.1 * (f < 0.72 ? smoothstep(0, 0.72, f) : smoothstep(1, 0.72, f));
        }
        if (finest < 0.3) {
            const double s = (x * 0.7 + z * 0.7 + 0.5 * wave(x / 3, z / 3, 285)) / 0.55;
            h += (0.35 + 0.65 * sand) * 0.022 * std::sin(2 * kPi * s) * (0.5 + 0.5 * wave(x / 9, z / 9, 287)) * smoothstep(3, 14, far);
        }
        double cell = 9000;
        for (uint32_t k = 0; k < 7 && cell > finest * 5; ++k, cell *= 0.36)
            h += craters(x, z, cell, k < 2 ? 0.4 : 0.28, 0.6, 300 + 10 * k) * calm * flat;
        return h;
    }
    return 0;
}

Vec3 groundNormal(World w, double x, double z, double e) {
    return normalize(Vec3{groundHeight(w, x - e, z) - groundHeight(w, x + e, z), 2 * e, groundHeight(w, x, z - e) - groundHeight(w, x, z + e)});
}

const std::vector<Boulder>& boulders(World w) {
    static const auto make = [](uint64_t seed, int count, double biggest) {
        std::vector<Boulder> v;
        Rng rng(seed);
        while (int(v.size()) < count) {
            const double r = 300 * std::pow(rng.uniform(), 0.75), a = rng.range(0, 2 * kPi);
            const double size = std::min(biggest, 0.11 / std::pow(rng.uniform() + 0.0015, 0.52));
            if (r < 17 + size * 4) continue;
            v.push_back({r * std::cos(a), r * std::sin(a), size, rng.range(0, 2 * kPi), rng.index(3)});
        }
        return v;
    };
    static const std::vector<Boulder> moon = make(71, 260, 2.4), mars = make(72, 520, 1.6), none;
    return w == World::Moon ? moon : w == World::Mars ? mars : none;
}

}  // namespace salvus
