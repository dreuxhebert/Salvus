// The space station: where it is, its docking port, and what happens between the first touch
// and an open hatch. It falls round the planet like the ship does and always keeps the same side to it.
//
// Station axes: +X forward along its orbit, +Y up, +Z to its right. The port is at the front.
#pragma once
#include <vector>
#include "salvus/math.hpp"

namespace salvus {

struct Body;

enum class Link { Free, Captured, Hooked };        // Captured: the latches hold. Hooked: twelve hooks pull the seals tight

struct Station {
    Vec3 pos, vel;                                 // inertial
    Quat rot;
    Vec3 turning() const { return cross(pos, vel) / dot(pos, pos); }       // rad/s, inertial: once round the planet
    double hull = 1;                               // 1 = as built. Bumps cost some
    Link link = Link::Free;
    double linkedAt = 0;                           // mission seconds of the last change of `link`
    double ring = 0;                               // the ship's docking ring: 0 folded in, 1 reaching out
    double hooks = 0;                              // 0 open .. 1 closed
    bool tight = false;                            // the leak check between the hatches is done
    bool hatchOpen = false;
    bool crewInside = false;                       // the ship's crew is on the station's side of a shut hatch
    double unloaded = 0;                           // share of the supplies carried over
    int bumps = 0;                                 // touches that did not catch
};

// The ship as somebody in the pilot's seat sees it: nose tip against the port.
struct Relative {
    double range = 0, rate = 0;                    // m from the port along its axis' line of sight, m/s (negative = closing)
    double ahead = 0;                              // m in front of the port, along its axis. Negative behind it
    double right = 0, up = 0;                      // m the nose is off the axis
    Vec3 speed;                                    // m/s: x right, y up, z away from the port
    double pitch = 0, yaw = 0, roll = 0;           // rad away from square on: nose up, nose right, clockwise
    Vec3 spin;                                     // rad/s against the station: pitch, yaw, roll
};

namespace station {
constexpr double kAltitude = 420000;               // m
constexpr Vec3 kPort{26, 0, 0};                    // station axes, facing +X
// What the port accepts, all at once (International Docking System Standard, revision F)
constexpr double kSlowest = 0.03, kFastest = 0.12; // m/s straight in. The standard asks for 0.05 to 0.10
constexpr double kMostOff = 0.10;                  // m sideways
constexpr double kMostSlide = 0.04;                // m/s sideways
constexpr double kMostTilt = 4 * kDeg;
constexpr double kMostTurn = 0.20 * kDeg;          // rad/s
constexpr double kKeepOut = 200;                   // m around the station. Nobody goes in without a go

struct Part { Vec3 a, b; double radius; };         // a tube with round ends, station axes
const std::vector<Part>& parts();                  // for collisions, and roughly what the viewer draws

constexpr double kMass = 420000;                   // kg, about the real one
double rate();                                     // rad/s round the planet, on average
Station later(Station s, double time);             // the same one some seconds on, if nobody touches it
Relative look(const Station& s, const Body& ship); // the truth
}  // namespace station

}  // namespace salvus
