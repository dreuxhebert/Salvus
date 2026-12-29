// What the pilot can read. Today every gauge shows the exact truth.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {

void Sim::readGauges() {
    gauges_ = {};
    for (const Body& b : bodies_) {
        if (b.status == BodyStatus::Destroyed) continue;
        for (const Module& m : b.modules) {
            const bool capsule = m.kind == ModuleKind::Capsule;
            for (size_t i = 0; i < m.jets.size(); ++i) (capsule ? gauges_.capsuleJets : gauges_.shipJets)[i] = m.jets[i].firing;
            for (size_t i = 0; i < m.flaps.size(); ++i) gauges_.flaps[i] = m.flaps[i].deflection;
            for (size_t i = 0; i < m.engines.size(); ++i) {
                const Engine& e = m.engines[i];
                (capsule ? gauges_.escape[i] : *engineSlot(gauges_, m.kind, i)) = EngineGauge{e.throttle, e.throttle > 0.05, !e.usable()};
            }
            if (capsule) { gauges_.cabinPressure = m.cabinPressure; continue; }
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
