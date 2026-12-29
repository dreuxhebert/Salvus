// The solar system: where everything is, how hard it pulls, what air it has, and the ground
// at the places a ship can land. Used by Voyage. Flights from the Earth base use planet.hpp.
//
// Positions are metres in the ecliptic frame of J2000: x to the spring point, z to ecliptic north.
// Time is seconds since 2000-01-01 12:00.
#pragma once
#include <string>
#include <vector>
#include "salvus/math.hpp"
#include "salvus/planet.hpp"

namespace salvus {

enum class World { Sun, Mercury, Venus, Earth, Moon, Mars, Jupiter, Saturn, Uranus, Neptune, Count };
constexpr int kWorlds = int(World::Count);

struct WorldInfo {
    const char *id, *name;
    double radius, mu;          // m, m^3/s^2
    double day;                 // s for one turn against the stars, negative = backwards
    double poleRa, poleDec;     // of the north pole, degrees, equator of J2000
    double influence;           // m within which its pull matters more than the Sun's (or Earth's)
    bool landable;
};
const WorldInfo& info(World w);
Vec3 pole(World w);                          // unit, ecliptic
Vec3 worldPosition(World w, double t);       // from the Sun
Vec3 worldVelocity(World w, double t);
Quat worldRotation(World w, double t);       // body axes (y = north pole) -> ecliptic
planet::Air worldAir(World w, double altitude);
std::string dateOf(double t);                // "14 Nov 2028"
double secondsAt(int year, int month, int day);

// Pull of everything on a point, seen from the centre of `centre`. `skip` leaves one body out.
Vec3 pull(World centre, const Vec3& pos, double t, World skip = World::Count);
World strongest(World centre, const Vec3& pos, double t);   // whose neighbourhood this is
// Fall freely from t to t1. Steps are chosen by how sharply the path bends.
void fall(World centre, Vec3& pos, Vec3& vel, double t, double t1, World skip = World::Count);

// Lambert's problem: the velocity at r1 that reaches r2 after `time`, going round `normal`.
bool lambert(const Vec3& r1, const Vec3& r2, double time, double mu, const Vec3& normal, Vec3& v1, Vec3& v2);

// ---- the ground at a landing site ---------------------------------------------------
// Height in metres over the mean sphere, x and z metres from the site. Features smaller than
// `finest` are left out. The viewer bakes its terrain from this same function.
double groundHeight(World w, double x, double z, double finest = 0);
Vec3 groundNormal(World w, double x, double z, double reach = 1.5);
struct Boulder { double x, z, size, turn; int shape; };
const std::vector<Boulder>& boulders(World w);   // loose rocks within 300 m of the site

}  // namespace salvus
