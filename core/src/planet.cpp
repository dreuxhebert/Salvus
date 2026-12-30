#include "salvus/planet.hpp"

namespace salvus::planet {

Vec3 spinVector() {
    // North is -Z in the ground frame, so the spin axis lies in the Y/Z plane.
    static const Vec3 v = Vec3{0, std::sin(kLatitude), -std::cos(kLatitude)} * kSpin;
    return v;
}

Air atmosphere(double h) {
    struct Layer { double base, temp, lapse, pressure; };
    static const Layer layers[] = {
        {0, 288.15, -0.0065, 101325.0},   {11000, 216.65, 0.0, 22632.06},
        {20000, 216.65, 0.001, 5474.889}, {32000, 228.65, 0.0028, 868.0187},
        {47000, 270.65, 0.0, 110.9063},   {51000, 270.65, -0.0028, 66.93887},
        {71000, 214.65, -0.002, 3.956420}};
    constexpr double kGas = 287.053;
    if (h > 700000) return {};
    if (h > 86000) {
        // Log-interpolated table for the thermosphere (US 1976 values).
        static const double alt[] = {86000, 100000, 120000, 150000, 200000, 300000, 400000, 500000, 700000};
        static const double logRho[] = {-11.876, -14.395, -17.632, -19.991, -22.110, -24.687, -26.602, -28.285, -31.110};
        int i = 0;
        while (i < 7 && h > alt[i + 1]) ++i;
        const double density = std::exp(lerp(logRho[i], logRho[i + 1], (h - alt[i]) / (alt[i + 1] - alt[i])));
        return {density, density * kGas * 187.0, 274.0};
    }
    h = std::max(h, -500.0);
    const double geo = kRadius * h / (kRadius + h);
    const Layer* l = &layers[0];
    for (const Layer& c : layers) if (geo >= c.base) l = &c;
    const double dh = geo - l->base;
    const double T = l->temp + l->lapse * dh;
    const double p = l->lapse == 0.0
        ? l->pressure * std::exp(-kG0 * dh / (kGas * l->temp))
        : l->pressure * std::pow(T / l->temp, -kG0 / (kGas * l->lapse));
    return {p / (kGas * T), p, std::sqrt(1.4 * kGas * T)};
}

Vec3 gravity(const Vec3& r) {
    static const Vec3 axis = spinVector() / kSpin;
    const double d2 = dot(r, r), z = dot(r, axis), k = kMu / (d2 * std::sqrt(d2)), j = 1.5 * kBulge * kRadius * kRadius / d2;
    return r * (-k * (1 + j * (1 - 5 * z * z / d2))) - axis * (2 * k * j * z);
}
double potential(const Vec3& r) {
    const double d = length(r), s = dot(r, spinVector() / kSpin) / d;
    return -kMu / d * (1 - kBulge * kRadius * kRadius / (d * d) * 0.5 * (3 * s * s - 1));
}

void roundOrbit(const Vec3& up, const Vec3& ahead, double r, Vec3& pos, Vec3& vel) {
    const Vec3 axis = spinVector() / kSpin;
    const double z = dot(axis, up), x = dot(axis, ahead), tilt2 = z * z + x * x;      // sine squared of the inclination
    const double n = std::sqrt(kMu / (r * r * r)), k = kBulge * kRadius * kRadius / (r * r), wave = 0.25 * k * r;
    pos = up * (r + wave * (x * x - z * z));
    const double h = std::sqrt(kMu * r * (1 + 1.5 * k * (1 - 1.5 * tilt2))) + 0.75 * k * r * r * n * (x * x - z * z);
    vel = ahead * (h / length(pos)) - up * (4 * n * wave * x * z);
}

Quat groundRotation(double t) { return axisAngle(spinVector() / kSpin, kSpin * t); }
Vec3 toGround(const Vec3& r, double t) { return groundRotation(t).unrotate(r) - Vec3{0, kRadius, 0}; }
Vec3 toInertial(const Vec3& g, double t) { return groundRotation(t).rotate(g + Vec3{0, kRadius, 0}); }
Vec3 airVelocity(const Vec3& r) { return cross(spinVector(), r); }

double shorelineX(double z) {
    return 1000.0 + 130.0 * std::sin(z * 0.0011 + 0.6) + 45.0 * std::sin(z * 0.0043 + 2.0) +
           900.0 * std::sin(z * 0.00013);
}

namespace {
// Same integer hash and value noise as common.glsl.
uint32_t hash(int x, int y, int z) {
    uint32_t a = uint32_t(x) * 1664525u + 1013904223u, b = uint32_t(y) * 1664525u + 1013904223u, c = uint32_t(z) * 1664525u + 1013904223u;
    a += b * c; b += c * a; c += a * b;
    a ^= a >> 16; b ^= b >> 16; c ^= c >> 16;
    a += b * c; b += c * a; c += a * b;
    return a ^ c;
}
double noise(const Vec3& p) {
    const int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z));
    auto fade = [](double f) { return f * f * (3 - 2 * f); };
    const double fx = fade(p.x - x), fy = fade(p.y - y), fz = fade(p.z - z);
    auto h = [&](int i, int j, int k) { return double(hash(x + i, y + j, z + k) >> 8) / 16777215.0; };
    auto plane = [&](int k) { return lerp(lerp(h(0, 0, k), h(1, 0, k), fx), lerp(h(0, 1, k), h(1, 1, k), fx), fy); };
    return lerp(plane(0), plane(1), fz);
}
double fbm(Vec3 p, int n) {
    double a = 0.5, s = 0;
    for (int i = 0; i < n; ++i) { s += a * noise(p); p = p * 2.03 + Vec3{17.1, 17.1, 17.1}; a *= 0.5; }
    return s;
}
}  // namespace

bool isWater(const Vec3& g) {
    double inland = shorelineX(g.z) - g.x;
    const double dist = length(g);
    if (dist > 60000) {
        const Vec3 w = normalize(g + Vec3{0, kRadius, 0}) * (kRadius / 2600000.0);
        const double world = fbm(w + Vec3{4.2, 1.3, 7.7}, 6) + 0.12 * (fbm(w * 9.0, 4) - 0.5);
        inland = lerp(inland, (world - 0.505) * 6.0e6, smoothstep(60000, 900000, dist));
    }
    return inland <= 0;
}

}  // namespace salvus::planet
