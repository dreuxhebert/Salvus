// What the pictures and the sound need to know about a flight, whichever simulation flies it.
#pragma once
#include <vector>
#include "salvus/sim.hpp"

namespace salvus {

struct Seen {
    struct Vent { double y, angle, radius; };   // a cold tank breathing: m above the base, rad, m
    const std::vector<Body>* bodies = nullptr;
    const std::vector<Event>* events = nullptr;
    double time = 0;
    const Body* crew = nullptr;                 // what the people are in, if there are any
    const Panel* panel = nullptr;               // the alarms on board
    bool alive = true;
    bool lost = false;                          // the ship or the crew
    Vec3 pad;                                   // where it stands before launch, ground frame
    double mountHeight = 6.2, mountRadius = 6;  // m, of the water poured on it
    double wet = 2.5;                           // s, when the water starts
    std::vector<Vent> vents;

    static Seen of(const Sim& sim) {
        Seen s;
        s.bodies = &sim.bodies(); s.events = &sim.events(); s.time = sim.time(); s.crew = sim.crewBody(); s.panel = &sim.panel();
        s.alive = sim.outcome().crewHealth > 0;
        s.lost = sim.outcome().ship == ShipFate::Lost || sim.outcome().crew == CrewFate::Lost;
        s.vents = {{17.2, 1.9, 3}, {39.9, 0.6, 3}, {47.0, 2.6, 3}};
        return s;
    }
};

}  // namespace salvus
