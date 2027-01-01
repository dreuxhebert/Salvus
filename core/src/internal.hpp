// Small helpers shared by the simulation's own source files.
#pragma once
#include <cstdio>
#include <string>
#include "salvus/sim.hpp"

namespace salvus {

inline std::string format(const char* f, double a, double b = 0) {
    char s[160];
    std::snprintf(s, sizeof s, f, a, b);
    return s;
}

inline double approach(double v, double target, double maxStep) {
    return v + clamp(target - v, -maxStep, maxStep);
}

// ---- Engines: used by the sim to fly them and by the mixer to see one step ahead ----

// Which entry of Controls (or Gauges) belongs to an engine. Null for the escape engines, which have their own list.
template <class C> auto engineSlot(C& c, ModuleKind kind, size_t i) -> decltype(&c.booster[0]) {
    if (kind == ModuleKind::Booster) return &c.booster[i];
    if (kind == ModuleKind::Ship) return i < c.shipMain.size() ? &c.shipMain[i] : &c.shipBackup[i - c.shipMain.size()];
    return nullptr;
}

// Where the throttle will be after one step.
double nextThrottle(const Module& m, const Engine& e, double wanted);

constexpr double kSupplies = 2000;      // kg for the station, in the ship's hold

// What a set of engines does with the bells straight, and how much steering they offer.
struct Push {
    double total = 0, steerable = 0, ring = 0, free = 0;
    Vec3 offTorque, jammed;
    void add(const Engine& e, double cg, double thrust);
};

// ---- Flaps ------------------------------------------------------------------------------

inline std::string flapName(size_t i) {
    static const char* names[] = {"Aft left", "Aft right", "Front left", "Front right"};
    return names[i % 4];
}

// Air force on one flap and the torque it makes about the centre of mass, as if it stood at
// `deflection`. `base` is the module's base measured from the centre of mass; `v` is the
// speed through the air. Everything in the body frame.
void addFlapLoad(const Flap& f, double deflection, double base, const Vec3& v, const Vec3& spin, double rho, Vec3& F, Vec3& T);
inline void addFlapLoads(const Module& m, double base, const Vec3& v, const Vec3& spin, double rho, Vec3& F, Vec3& T) {
    for (const Flap& f : m.flaps) addFlapLoad(f, f.deflection, base, v, spin, rho, F, T);
}

// The same for a steering fin. `deflection` is -1..1
void addVaneLoad(const Vane& f, double deflection, double base, const Vec3& v, const Vec3& spin, double rho, Vec3& F, Vec3& T);

// ---- Burns -------------------------------------------------------------------------------------

constexpr double kSettleTime = 22;                               // s the thrusters push before the main engines light in orbit
constexpr double kJetsOnly = 4;                                  // m/s: smaller burns are left to the thrusters
void coast(Vec3& r, Vec3& v, double time, double mass);          // fly on without engines, for `time` seconds
double burnPush(double mass, double rest, bool big, bool mains);
bool pushBurn(const Body& b, double t, const BurnNumbers& n, const Vec3& direction, const Vec3& left, double& cutAt, Command& c, double enough = 0.012);

// ---- The way home --------------------------------------------------------------------------

inline const Broad kFalling{27, 146};       // the ship belly first, flaps included, as the pilots' tables have it

constexpr double kMostAside = 110000;       // m the glide home can reach to the side
double burnDown(const Body& b);             // m/s that bring the low point of the orbit down to about the ground

}  // namespace salvus
