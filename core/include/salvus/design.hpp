// The rocket on paper: everything about it that somebody had to choose or work out. build() turns it
// into the parts that fly.
//
// Every weight, strength and heat limit is a Figure. Today they are typed in by hand. The rocket builder
// is going to work them out from materials, wall thicknesses and shapes, mark them `calculated`, and
// change nothing else: the simulation only ever reads the finished Design.
#pragma once
#include <string>
#include <vector>
#include "salvus/guesses.hpp"
#include "salvus/math.hpp"
#include "salvus/vehicle.hpp"

namespace salvus {

struct Figure {
    double value = 0;
    bool calculated = false;       // false: typed in, nothing stands behind it yet
    Figure() = default;
    Figure(double v, bool worked = false) : value(v), calculated(worked) {}
    operator double() const { return value; }
};

struct ModuleDesign {
    ModuleKind kind = ModuleKind::Booster;
    double length = 0, radius = 0;                         // m
    double tankBase = 0, tankGap = 0;                      // m, the oxygen tank's floor, and between the tanks
    double oxygen = 0, methane = 0;                        // kg when full
    double thrusterFuel = 0;                               // kg

    Figure dryMass, dryCg;                                 // kg, m above the base
    Wall wall;                                             // the skin, and the debris shield in front of it if any
    struct {
        Figure bendFull, bendFlat;                         // Pa rad: air pressure times angle a stack on this survives, tanks firm and flat
        Figure side;                                       // Pa of air pressure from the side, flying without the booster
        Figure skinLimit, skinHeat;                        // K, and J/(m2 K) to warm the skin
        Figure legSpeed;                                   // m/s
    } limits;

    std::vector<Engine> engines;
    std::vector<Parachute> chutes;
    std::vector<Flap> flaps;
    std::vector<Vane> vanes;
    std::vector<Jet> jets;
    double finArea = 0, finY = 0;
    bool hasShield = false, hasLegs = false;
};

struct Design {
    std::string name = "Salvus";
    ModuleDesign booster, ship, capsule;
};

const Design& salvusDesign();                              // the rocket as it is
const ModuleDesign& landingBooster();                      // its first stage with the gear to come home and land
Module build(const ModuleDesign& d, const Guesses& g = {});

}  // namespace salvus
