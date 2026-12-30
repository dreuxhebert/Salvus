// Every 3D model, built in code. Dimensions match core/src/vehicle.cpp.
#pragma once
#include <vector>
#include "raylib.h"
#include "salvus/vehicle.hpp"

namespace salvus {

// Surface types understood by lit.fs
enum Surface { kPlain = 0, kHull = 1, kTiles = 2, kBell = 3, kWindow = 4, kConcrete = 5, kShipHull = 6, kLamp = 7, kLettering = 8,
               kFoliage = 9, kCladding = 10, kSteelwork = 11, kColdTank = 12, kGlass = 13, kStone = 14, kFoil = 15, kSolar = 16, kQuilt = 17 };

// Pieces of assets/logo.png, in texture coordinates. The menu draws from the same picture.
struct LogoPart { float u, v, w, h, aspect; };
constexpr LogoPart kLogo{16 / 2048.0f, 16 / 1024.0f, 2016 / 2048.0f, 347.2f / 1024.0f, 929.0f / 160};   // mark and name
constexpr LogoPart kMark{16 / 2048.0f, 400 / 1024.0f, 560 / 2048.0f, 600 / 1024.0f, 224.0f / 240};       // the S alone

struct Paint {
    Color color{255, 255, 255, 255};
    float metal = 0, rough = 0.5f;
    Surface surface = kPlain;
};

class MeshBuilder {
public:
    // Everything added from now on is turned by `rot` and then moved to `at`
    void place(Vec3 at = {}, Quat rot = {}) { at_ = at; turn_ = rot; }
    void triangle(Vec3 a, Vec3 b, Vec3 c, const Paint& p);
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, const Paint& p);
    // Spin a (radius, y) outline around the Y axis.
    void revolve(const std::vector<Vector2>& outline, const Paint& p, Vec3 origin = {}, int sides = 64, bool smooth = false);
    void tube(Vec3 a, Vec3 b, double radius, const Paint& p, int sides = 8, double radiusEnd = -1);
    void box(Vec3 centre, Vec3 half, const Paint& p, double yaw = 0);
    // Flat plate with bevelled edges; outline in the plane spanned by `along` and `out`.
    void plate(const std::vector<Vector2>& outline, Vec3 origin, Vec3 along, Vec3 out, double thickness, const Paint& p);
    // Smooth aerofoil through a list of slices, leading edge up. For fins and wings.
    struct Slice { double out, bottom, top, thick; };
    void wing(const std::vector<Slice>& slices, Vec3 origin, Vec3 out, const Paint& p);
    void sphere(Vec3 centre, double radius, const Paint& p, int rings = 16, double lumps = 0, uint64_t seed = 1);
    void truss(Vec3 base, double height, double width, int bays, double beam, const Paint& p);
    // Hanging cable or bent pipe through points
    void pipe(const std::vector<Vec3>& points, double radius, const Paint& p, int sides = 8);
    void sagging(Vec3 a, Vec3 b, double sag, double radius, const Paint& p);
    // The logo in black on a flat wall, facing `cross(right, up)`
    void sign(Vec3 centre, Vec3 right, Vec3 up, double height, const LogoPart& part);
    // The logo wrapped round a hull of this radius, `centre` being the angle it faces. `up` reads from bottom to top.
    void hullSign(double centre, double radius, double y, double height, const LogoPart& part, bool up);
    void vertexAt(Vec3 pos, Vec3 normal, double u, double v, const Paint& p) { vertex(pos, normal, u, v, p); }
    Mesh upload();

private:
    void vertex(Vec3 pos, Vec3 normal, double u, double v, const Paint& p);
    Vec3 at_;
    Quat turn_;
    std::vector<float> pos_, normal_, uv_, uv2_;
    std::vector<unsigned char> color_;
};

struct Models {
    Mesh booster, ship, capsule, capsuleShield;
    Mesh flaps[4];           // order as in Controls::flaps, hinge at x = z = 0
    Mesh shipLeg;            // hinge at the origin, folded up along +Y
    Mesh boosterBell, shipBell, landingBell;
    Mesh canopy, lines;      // unit parachute: rim radius 1 at y = 0, lines meet at y = -3
    Mesh rock, panel, tile;
    Mesh ground, arm;        // launch site, and the swinging access arm (hinge at the origin)
    Mesh plants;             // palms, bushes and grass around the base
    Mesh beach, beachPlants; // the rocket builder's own pad, around rocket::kPad
    Mesh ball;               // unit sphere
    Mesh noseCap, dockRing;  // hinge at the origin; and the docking ring that reaches out of the tunnel under it
    Mesh station, stationWings, stationHatch;    // axes as in station.hpp. The wings turn about z through station::kWings
    void load();
private:
    void loadStation();      // station_model.cpp
    void loadBeach();        // rocket_model.cpp
};

// For building other sets out of the same parts
void railing(MeshBuilder& b, Vec3 centre, double halfX, double halfZ);
enum class Wheels { Car, Truck, Tanker };
void vehicle(MeshBuilder& b, Vec3 at, double yaw, Wheels kind, Color c);
Mesh bellMesh(float exit, float length);       // an engine. The nozzle ends at y = 0, the pump sits 0.9 m above the throat

}  // namespace salvus
