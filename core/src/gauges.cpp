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
            const bool capsule = m.kind == ModuleKind::Capsule;
            for (size_t i = 0; i < m.jets.size(); ++i) (capsule ? gauges_.capsuleJets : m.kind == ModuleKind::Booster ? gauges_.boosterJets : gauges_.shipJets)[i] = m.jets[i].firing;
            for (size_t i = 0; i < m.flaps.size(); ++i) gauges_.flaps[i] = m.flaps[i].deflection;
            for (size_t i = 0; i < m.vanes.size(); ++i) gauges_.vanes[i] = m.vanes[i].deflection;
            for (size_t i = 0; i < m.engines.size(); ++i) {
                const Engine& e = m.engines[i];
                (capsule ? gauges_.escape[i] : *engineSlot(gauges_, m.kind, i)) = EngineGauge{e.throttle, e.throttle > 0.05,
                    scenario_.landing ? systems_.engineFailed[i] : scenario_.strike && m.kind == ModuleKind::Ship ? systems_.engineFailed[9 + i] : !e.usable()};
            }
            if (capsule) { gauges_.cabinPressure = m.cabinPressure; continue; }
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
