// Apollo 11's first stage, flown through this simulation's own gravity, air, drag and engine model, against what
// NASA measured on 16 July 1969. Weights, fuel flow, engine efficiency and cutoff times are the real ones (Saturn V
// Flight Evaluation Report AS-506; SP-4029, "Apollo by the Numbers"). One number is tuned: how far the rocket
// leans over at the start. From there on gravity bends the path, as it nearly did for the real one.
#include "doctest.h"
#include "salvus/planet.hpp"
#include "salvus/vehicle.hpp"

using namespace salvus;

namespace {
struct Mark { double speed = 0, height = 0, climb = 0; };          // m/s against the stars, m, rad above the horizon
struct Climb { Mark centreOff, allOff; double push = 0, pushAt = 0, soundAt = 0, soundHeight = 0, hardest = 0; };

// Summer air near the tropics (ITU-R P.835, low latitudes), up to the height where its difference stops mattering
planet::Air summer(double h) {
    if (h > 40000) return planet::atmosphere(h);
    const double k = std::max(0.0, h) / 1000, T = k < 17 ? 300.4222 - 6.3533 * k + 0.005886 * k * k : k < 47 ? 194 + (k - 17) * 2.533 : 270;
    const double p = 100 * (k <= 10 ? 1012.0306 - 109.0338 * k + 3.6316 * k * k : 284.8526 * std::exp(-0.147 * (k - 10)));
    return {p / (287.053 * T), p, std::sqrt(1.4 * 287.053 * T)};
}

Climb fly(double lean, bool july = false) {
    const auto atmosphere = july ? summer : planet::atmosphere;
    constexpr double kLatitude = 28.608 * kDeg, kHeading = 72.058 * kDeg, kWidth = 10.06;     // Pad 39A; m across the tanks
    constexpr double kIgnited = 2941221, kBurned = 2074429;        // kg of rocket at ignition, kg of propellant used once it was let go
    constexpr double kBurnedHeld = 2113804 - kBurned;              // kg used before, while the clamps held it
    constexpr double kCentreOff = 135.20, kAllOff = 161.63, kFree = 0.3;                      // s
    Engine f1;
    f1.ispVac = 304;
    // Five engines, then four: their flow follows from what was burned
    const double flow = kBurned / (5 * (kCentreOff - kFree) + 4 * (kAllOff - kCentreOff));
    f1.thrustVac = flow * f1.ispVac * planet::kG0;
    f1.thrustSea = f1.thrustVac * 263 / 304;
    f1.throttle = 1;

    const Vec3 axis = planet::spinVector() / planet::kSpin, away = anyPerpendicular(axis);
    const Vec3 up0 = away * std::cos(kLatitude) + axis * std::sin(kLatitude);
    Vec3 pos = up0 * planet::kRadius, vel = planet::airVelocity(pos), nose = up0;
    double mass = kIgnited - kBurnedHeld;
    Climb out;
    for (double t = kFree; t < kAllOff; t += 0.02) {
        const int engines = t < kCentreOff ? 5 : 4;
        auto accel = [&](const Vec3& p, const Vec3& v) {
            const planet::Air air = atmosphere(planet::altitude(p));
            const Vec3 wind = v - planet::airVelocity(p);
            const double speed = length(wind), q = 0.5 * air.density * speed * speed;
            const Vec3 push = nose * (engines * f1.maxThrust(air.pressure)) - normalize(wind) * (q * noseDrag(speed / air.soundSpeed) * kPi / 4 * kWidth * kWidth);
            return push / mass;
        };
        const Vec3 a = accel(pos, vel), wind = vel - planet::airVelocity(pos);
        const planet::Air air = atmosphere(planet::altitude(pos));
        const double height = planet::altitude(pos), q = 0.5 * air.density * dot(wind, wind);
        if (q > out.push) { out.push = q; out.pushAt = t; }
        if (!(out.soundAt > 0) && length(wind) > air.soundSpeed) { out.soundAt = t; out.soundHeight = height; }
        out.hardest = std::max(out.hardest, length(a) / planet::kG0);
        const Vec3 pm = pos + vel * 0.01, vm = vel + (a + planet::gravity(pos)) * 0.01;
        pos += vm * 0.02;
        vel += (accel(pm, vm) + planet::gravity(pm)) * 0.02;
        mass -= engines * f1.massFlow() * 0.02;
        // Straight up past the tower, then lean to the north-east, then nose into the wind
        if (t > 13) {
            const Vec3 up = normalize(pos), east = normalize(cross(axis, up)), north = cross(up, east);
            const Vec3 ahead = east * std::sin(kHeading) + north * std::cos(kHeading);
            nose = t < 25 ? up * std::cos(lean * (t - 13) / 12) + ahead * std::sin(lean * (t - 13) / 12) : normalize(vel - planet::airVelocity(pos));
        }
        const Mark now{length(vel), planet::altitude(pos), std::asin(dot(normalize(vel), normalize(pos)))};
        if (t < kCentreOff) out.centreOff = now;
        out.allOff = now;
    }
    return out;
}
// The lean that ends at the angle NASA measured
Climb best(bool july) {
    double low = 1 * kDeg, high = 12 * kDeg;
    for (int i = 0; i < 24; ++i) { const double mid = (low + high) / 2; (fly(mid, july).allOff.climb > 19.114 * kDeg ? low : high) = mid; }
    return fly(low, july);
}
}  // namespace

TEST_CASE("Apollo 11 flies here as it flew in 1969") {
    const Climb c = best(false);
    INFO("centre off " << c.centreOff.speed << " m/s, " << c.centreOff.height << " m, " << c.centreOff.climb / kDeg << " deg; all off "
         << c.allOff.speed << " m/s, " << c.allOff.height << " m; sound " << c.soundAt << " s, " << c.soundHeight << " m; push " << c.push << " Pa at " << c.pushAt << " s; "
         << c.hardest << " g");
    REQUIRE(c.allOff.climb == doctest::Approx(19.114 * kDeg).epsilon(0.001));
    CHECK(c.centreOff.speed == doctest::Approx(1979.0).epsilon(0.015));
    CHECK(c.centreOff.height == doctest::Approx(44000).epsilon(0.02));
    CHECK(c.centreOff.climb == doctest::Approx(22.957 * kDeg).epsilon(0.02));
    CHECK(c.allOff.speed == doctest::Approx(2764.0).epsilon(0.01));
    CHECK(c.allOff.height == doctest::Approx(66100).epsilon(0.02));
    CHECK(c.hardest == doctest::Approx(3.94).epsilon(0.02));
    CHECK(c.soundAt == doctest::Approx(66.3).epsilon(0.04));
    CHECK(c.soundHeight == doctest::Approx(7800).epsilon(0.06));
    // The weakest match: the peak is 7 % low and comes 7 s early. Standard air is not what hung over Florida in July, see below
    CHECK(c.push == doctest::Approx(35200).epsilon(0.09));
    CHECK(c.pushAt == doctest::Approx(83).epsilon(0.10));
}

TEST_CASE("in summer air Apollo 11 is pushed as hard as it really was") {
    const Climb c = best(true);
    INFO("push " << c.push << " Pa at " << c.pushAt << " s; all off " << c.allOff.speed << " m/s, " << c.allOff.height << " m; sound " << c.soundAt << " s, " << c.soundHeight << " m");
    CHECK(c.push == doctest::Approx(35200).epsilon(0.05));
    CHECK(c.allOff.speed == doctest::Approx(2764.0).epsilon(0.01));
    CHECK(c.allOff.height == doctest::Approx(66100).epsilon(0.02));
    CHECK(c.soundHeight == doctest::Approx(7800).epsilon(0.05));
}
