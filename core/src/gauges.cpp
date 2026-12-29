// What the pilot can read: close to the truth, never exactly it, and sometimes stuck.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {

void Sim::readGauges() {
    const Gauges last = gauges_;
    gauges_ = {};
    auto flicker = [&](double size) { return sensorRng_.range(-size, size); };
    for (const Body& b : bodies_) {
        if (b.status == BodyStatus::Destroyed) continue;
        for (const Module& m : b.modules) {
            if (m.kind == ModuleKind::Capsule) { gauges_.cabinPressure = m.cabinPressure; continue; }
            for (size_t i = 0; i < m.engines.size(); ++i)
                *engineSlot(gauges_, m.kind, i) = {m.engines[i].throttle, m.engines[i].throttle > 0.05, !m.engines[i].usable()};
            const bool booster = m.kind == ModuleKind::Booster;
            for (size_t i = 0; i < m.tanks.size(); ++i) {
                const Tank& t = m.tanks[i];
                (booster ? gauges_.boosterTanks : gauges_.shipTanks)[i] = t.gaugeStuck
                    ? (booster ? last.boosterTanks : last.shipTanks)[i]
                    : TankGauge{clamp(t.level() + flicker(0.0005), 0, 1), std::max(0.0, t.pressure + flicker(1500))};
            }
            (booster ? gauges_.boosterBayTemp : gauges_.shipBayTemp) = m.bayTemp + flicker(2);
        }
    }
}

}  // namespace salvus
