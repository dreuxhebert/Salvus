// The parts shelf of the rocket builder: everything that can be put on a rocket, with a name and a sentence for
// somebody who has never built one. Engines, metals and ready-made parts come from the lists in rocket.hpp.
// Also the sums behind Guided building: how much fuel and how many engines a rocket for this cargo takes.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "salvus/rocket.hpp"

namespace salvus::rocket {

enum class Shelf { Top, Tanks, Engines, Between, AddOns, Count };
const char* name(Shelf s);

struct Ware {
    std::string id, name, say;
    Shelf shelf = Shelf::Top;
    Fluid fluid = Fluid::Oxygen;       // tanks
    bool pair = false;                 // fuel and oxygen together
    std::string engine;                // Engines: its id, or the shelf's own name for one of our making
    std::function<std::vector<Part>(double width)> make;       // from the nose down
    std::function<void(Part& on)> attach;                      // AddOns go on a part instead
};
const std::vector<Ware>& shelf();
const Ware* item(const std::string& id);
Shelf shelfOf(const Part& p);
std::string itemOf(const Part& p);     // what it was on the shelf, "" if it never was
Engine engineOf(const Ware& i);
bool spaceOnly(const Engine& e);       // loses most of its push in thick air
bool takes(const Part& p);             // fins and thrusters

// Fuel and oxygen in the mixture of `e`, `kg` together
std::vector<Part> pairOf(const Engine& e, double width, double kg);
// Moves a stage over to another fuel, as heavy as before
void refuel(Rocket& r, int stage, const Engine& e);

// After every change: tanks long enough for their round ends, separators long enough for the engine inside them, and
// with `walls` every wall just thick enough. This is why the builder never has to say no.
void settle(Rocket& r, bool walls);

// ---- Guided building ----------------------------------------------------------------------------

// Two stages for a cargo. What is empty or zero gets worked out.
struct Wish {
    std::string top;                   // id of an item for the top
    double d = 0;                      // m
    std::string upper = {}, lower = {};          // ids of engine items
    double nUpper = 0, nLower = 0, upperFuel = 0, lowerFuel = 0;       // kg with the oxygen
    std::string metal = {};                 // "": 2219
};
struct Suggestion { Rocket rocket; Report report; Wish wish; };        // the wish with everything filled in
// Ids of the parts: top, uf, uo, ue, sep, bf, bo, be
Suggestion suggest(const Wish& w);

}  // namespace salvus::rocket
