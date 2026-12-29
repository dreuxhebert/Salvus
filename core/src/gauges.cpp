// What the pilot can read. Today every gauge shows the exact truth.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {

void Sim::readGauges() {
    gauges_ = {};
    for (const Body& b : bodies_) {
        if (b.status == BodyStatus::Destroyed) continue;
        for (const Module& m : b.modules) {
            if (m.kind == ModuleKind::Capsule) { gauges_.cabinPressure = m.cabinPressure; continue; }
            for (size_t i = 0; i < m.engines.size(); ++i)
                *engineSlot(gauges_, m.kind, i) = {m.engines[i].throttle, m.engines[i].throttle > 0.05, !m.engines[i].usable()};
            // Both tanks drain together and stay at full pressure until they are modelled apart.
            const double level = m.propCapacity > 0 ? m.prop / m.propCapacity : 0;
            const TankGauge tank{level, level > 0 ? 300000.0 : 0.0};
            const bool booster = m.kind == ModuleKind::Booster;
            (booster ? gauges_.boosterTanks : gauges_.shipTanks) = {tank, tank};
            (booster ? gauges_.boosterBayTemp : gauges_.shipBayTemp) = 288 + 900 * m.fire;
        }
    }
}

}  // namespace salvus
