// Turns the simple Command ("this much thrust, point there") into a setting for every part.
#pragma once
#include "salvus/sim.hpp"

namespace salvus {

void mixSwitches(const Command (&command)[2], Controls& out);

// Engines and steering for one vehicle. `cmd` is null when nobody is flying it, such as a
// spent booster. The random numbers are the shaking of a damaged flight computer.
void mixFlight(const Body& b, const Command* cmd, Rng& rng, Controls& out);

}  // namespace salvus
