// What the flight does to the people on board.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {

void Sim::updateCrew(const Body& b) {
    if (outcome_.crewHealth <= 0) return;
    const Module& c = b.modules[b.find(ModuleKind::Capsule)];
    double harm = 0;
    if (b.gLoad > 12) harm += (b.gLoad - 12) * 0.01;  // lying on their backs, 12 g is survivable
    if (c.cabinPressure < 0.35) harm += 1.0 / 3600;  // suits buy some time
    if (c.skinTemp > 1000) harm += (c.skinTemp - 1000) / 1000 * 0.2;
    outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - harm * kStep);
}

}  // namespace salvus
