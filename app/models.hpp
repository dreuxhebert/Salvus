// Every 3D model, built in code. Dimensions match core/src/vehicle.cpp.
#pragma once
#include <vector>
#include "raylib.h"
#include "salvus/vehicle.hpp"

namespace salvus {

// Surface types understood by lit.fs
enum Surface { kPlain = 0, kHull = 1, kTiles = 2, kBell = 3, kWindow = 4, kConcrete = 5, kShipHull = 6, kLamp = 7, kLettering = 8,
               kFoliage = 9, kCladding = 10, kSteelwork = 11, kColdTank = 12, kGlass = 13 };

struct Paint {
    Color color{255, 255, 255, 255};
    float metal = 0, rough = 0.5f;
    Surface surface = kPlain;
};

class MeshBuilder {
public:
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
    // One word from the decal texture, letters side by side, facing `cross(right, up)`
    void word(Vec3 centre, Vec3 right, Vec3 up, double height, const Paint& p);
    void vertexAt(Vec3 pos, Vec3 normal, double u, double v, const Paint& p) { vertex(pos, normal, u, v, p); }
    Mesh upload();

private:
    void vertex(Vec3 pos, Vec3 normal, double u, double v, const Paint& p);
    std::vector<float> pos_, normal_, uv_, uv2_;
    std::vector<unsigned char> color_;
};

struct Models {
    Mesh booster, ship, capsule, capsuleShield;
    Mesh shipLeg;            // hinge at the origin, folded up along +Y
    Mesh boosterBell, shipBell, landingBell;
    Mesh canopy, lines;      // unit parachute: rim radius 1 at y = 0, lines meet at y = -3
    Mesh rock, panel;
    Mesh ground, arm;        // launch site, and the swinging access arm (hinge at the origin)
    Mesh plants;             // palms, bushes and grass around the base
    Mesh ball;               // unit sphere
    void load();
};

}  // namespace salvus
