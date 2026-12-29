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

// Which entry of Controls drives an engine. Null for the escape engines, which only have a throttle.
template <class C> auto engineSlot(C& c, ModuleKind kind, size_t i) -> decltype(&c.booster[0]) {
    if (kind == ModuleKind::Booster) return &c.booster[i];
    if (kind == ModuleKind::Ship) return i < c.shipMain.size() ? &c.shipMain[i] : &c.shipBackup[i - c.shipMain.size()];
    return nullptr;
}

// Where the throttle will be after one step.
double nextThrottle(const Module& m, const Engine& e, double wanted);

// What a set of engines does with the bells straight, and how much steering they offer.
struct Push {
    double total = 0, steerable = 0, ring = 0, free = 0;
    Vec3 offTorque, jammed;
    void add(const Engine& e, double cg, double thrust);
};

}  // namespace salvus
