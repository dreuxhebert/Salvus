#include "salvus/weather.hpp"

#include "salvus/planet.hpp"

namespace salvus {
namespace {
double bell(Rng& r) {           // mean 0, spread 1, never beyond 2.5
    double v;
    do v = std::sqrt(-2 * std::log(std::max(1e-12, r.uniform()))) * std::cos(2 * kPi * r.uniform()); while (std::abs(v) > 2.5);
    return v;
}
Vec3 way(double angle, double size) { return {std::cos(angle) * size, 0, std::sin(angle) * size}; }
}  // namespace

// Trade wind near the ground: 4 to 7 m/s from the east and north-east, 14 at the most, measured at a real base
// three degrees from the equator (Alcantara). Strongest between 10 and 15 km. Above that it turns with the season.
Weather::Day Weather::drawDay(Rng& r) {
    Day d;
    d.ground = way(kPi - 0.35 + 0.45 * bell(r), std::max(1.0, 5.8 + 2.4 * bell(r)));       // towards the west
    d.jet = way(r.range(0, 2 * kPi), std::max(4.0, 21 + 11 * bell(r)));
    d.jetAt = r.range(10500, 14000);
    d.jetDeep = r.range(2800, 4800);
    d.high = {18 * bell(r), 0, 5 * bell(r)};
    return d;
}

Weather Weather::draw(uint64_t seed, double gusts) {
    Rng r(seed ^ 0x3EA7E2ull);
    Weather w;
    w.on_ = true;
    // The countdown stops for wind. The next try is a day later
    for (;; ++w.putOff_) {
        w.day_[0] = drawDay(r);
        if (length(w.day_[0].ground) <= kMostSurface && length(w.day_[0].jet) <= kMostJet) break;
    }
    w.day_[1] = drawDay(r);
    // Gusts from 120 m to 6 km long. Longer ones carry more, by the third root as in all turbulence
    double all = 0;
    for (size_t i = 0; i < w.gust_.size(); ++i) {
        Wave& g = w.gust_[i];
        g.length = 120 * std::pow(50.0, double(i) / double(w.gust_.size() - 1)) * r.range(0.85, 1.15);
        g.size = std::cbrt(g.length) * r.range(0.6, 1.4);
        g.phase = r.range(0, 2 * kPi);
        g.turn = r.range(0, 2 * kPi);
        all += 0.5 * g.size * g.size;
    }
    for (Wave& g : w.gust_) g.size *= gusts / std::sqrt(all);        // together 1 m/s
    for (Wave& g : w.miss_) g = {r.range(2500, 9000), 1.5 * r.range(0.6, 1.4), r.range(0, 2 * kPi), r.range(0, 2 * kPi)};
    w.thick_ = {0.012 * bell(r), 0.03 * bell(r), 0.08 * bell(r), 0.35 * bell(r)};
    return w;
}

Vec3 Weather::mean(double h, double t) const {
    if (!on_ || h > 100000) return {};
    h = std::max(h, 2.0);
    const double later = smoothstep(4 * 3600, 20 * 3600, t);
    Vec3 v;
    for (size_t i = 0; i < 2; ++i) {
        const Day& d = day_[i];
        const double share = i ? later : 1 - later;
        if (share <= 0) continue;
        // Friction slows the lowest kilometre. The trade wind dies out by 6 km
        const double low = std::pow(std::min(h, 1000.0) / 10, 0.14) * (1 - smoothstep(1500, 6000, h));
        const double x = (h - d.jetAt) / d.jetDeep, y = (h - 45000) / 14000;
        v += (d.ground * low + d.jet * std::exp(-x * x) + d.high * std::exp(-y * y)) * share;
    }
    return v * (1 - smoothstep(85000, 100000, h));
}

Vec3 Weather::wind(double h, double t) const {
    if (!on_ || h > 100000) return {};
    const Vec3 v = mean(h, t);
    // Rough air near the ground and where the wind is strong
    const double rough = (0.5 + 0.09 * length(v)) * (1 - smoothstep(20000, 60000, h) * 0.5) * (1 - smoothstep(85000, 100000, h));
    Vec3 g;
    for (const Wave& w : gust_) {
        const double a = 2 * kPi * (h + 6 * t) / w.length + w.phase;
        g += Vec3{std::cos(w.turn) * std::sin(a), 0.3 * std::sin(a * 1.3 + w.turn), std::sin(w.turn) * std::sin(a)} * w.size;
    }
    return v + g * rough;
}

Vec3 Weather::forecast(double h, double t) const {
    if (!on_ || h > 100000) return {};
    Vec3 v = mean(h, t);
    const double most = std::min(1.0, 0.25 + h / 8000);           // the wind at the tower is measured
    for (const Wave& w : miss_) v += way(w.turn, w.size * most * std::sin(2 * kPi * h / w.length + w.phase));
    return v * (1 - smoothstep(85000, 100000, h));
}

double Weather::density(double h) const {
    if (!on_) return 1;
    const double at[] = {0, 40000, 80000, 200000};
    int i = 0;
    while (i < 2 && h > at[i + 1]) ++i;
    return std::exp(lerp(thick_[size_t(i)], thick_[size_t(i) + 1], clamp((h - at[i]) / (at[i + 1] - at[i]), 0, 1)));
}

Vec3 fromLocal(const Vec3& pos, const Vec3& v) {
    const Vec3 up = normalize(pos), east = normalize(cross(planet::spinVector(), pos), {1, 0, 0});
    return east * v.x + up * v.y + cross(east, up) * v.z;
}

}  // namespace salvus
