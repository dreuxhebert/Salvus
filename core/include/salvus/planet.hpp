// The planet: gravity, rotation, air and the coastline.
//
// Two frames are used everywhere:
//   inertial - origin at the planet's centre, does not rotate. Physics runs here.
//   ground   - origin at the launch pad, rotates with the planet.
//              +X east (out to sea), +Y up, +Z south.
// They line up (apart from the origin) at t = 0.
#pragma once
#include "salvus/math.hpp"

namespace salvus::planet {

constexpr double kRadius = 6371000.0;
constexpr double kMu = 3.986004418e14;
constexpr double kSpin = 7.2921159e-5;
constexpr double kLatitude = 3.0 * kDeg;  // fictional, near-equatorial base
constexpr double kG0 = 9.80665;
constexpr double kSeaLevelPressure = 101325.0;

// Where the ship comes home to, in the ground frame.
constexpr Vec3 kLandingSite{-900.0, 0.0, 650.0};

struct Air {
    double density = 0, pressure = 0, soundSpeed = 300;
};

Vec3 spinVector();
Air atmosphere(double altitude);  // US Standard Atmosphere 1976, exponential above 86 km
Vec3 gravity(const Vec3& inertialPos);
inline double altitude(const Vec3& inertialPos) { return length(inertialPos) - kRadius; }

Quat groundRotation(double t);  // ground axes -> inertial axes
Vec3 toGround(const Vec3& inertialPos, double t);
Vec3 toInertial(const Vec3& groundPos, double t);
Vec3 airVelocity(const Vec3& inertialPos);  // the air turns with the planet

// The coastline near the base, and noise-shaped continents far from it. The viewer draws
// the same map: keep both in step with surface() in app/shaders/sky.fs.
double shorelineX(double z);
bool isWater(const Vec3& groundPos);

}  // namespace salvus::planet
