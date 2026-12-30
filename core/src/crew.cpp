// What the flight does to the people on board.
#include "salvus/sim.hpp"

#include "internal.hpp"

namespace salvus {
namespace {

// How long a crew can take a load, from NASA's emergency limits (NASA-STD-3001 volume 2).
struct Limit { double load, seconds; };
constexpr Limit kIntoSeat[] = {{38, 0.5}, {8.8, 120}, {7.5, 300}, {5, 1200}};
constexpr Limit kOutOfSeat[] = {{29, 0.5}, {7.7, 120}, {6.2, 300}, {4.3, 1200}};
constexpr Limit kHeadToFeet[] = {{17, 0.5}, {6, 120}, {3.8, 1200}};
constexpr Limit kFeetToHead[] = {{6.5, 0.5}, {2.3, 120}, {1.6, 1200}};
constexpr Limit kSideways[] = {{5, 0.5}, {2, 1000}};
constexpr Limit kSpinning[] = {{129, 0.5}, {60, 700}};  // rpm

// Share of the limit used up per second. Straight lines between the points on log scales;
// below the last point it can be taken for as long as any flight lasts.
template <size_t N> double strainRate(const Limit (&limits)[N], double load) {
    if (load <= limits[N - 1].load) return 0;
    size_t i = 1;
    while (i < N - 1 && load < limits[i].load) ++i;
    const Limit &hard = limits[i - 1], &soft = limits[i];
    const double t = std::log(load / soft.load) / std::log(hard.load / soft.load);
    return 1 / (soft.seconds * std::pow(hard.seconds / soft.seconds, t));
}

}  // namespace

std::array<double, 4> crewStrain(const Vec3& g, double spin) {
    // The crew lie on their backs, faces to the nose, heads away from the ship's belly.
    return {strainRate(kSideways, std::abs(g.x)),
            g.y > 0 ? strainRate(kIntoSeat, g.y) : strainRate(kOutOfSeat, -g.y),
            g.z < 0 ? strainRate(kHeadToFeet, -g.z) : strainRate(kFeetToHead, g.z),
            strainRate(kSpinning, spin * 30 / kPi)};
}

void Sim::updateCrew(const Body& b) {
    if (outcome_.crewHealth <= 0 || station_.crewInside) return;
    const Module& c = b.modules[b.find(ModuleKind::Capsule)];
    double harm = 0;
    const std::array<double, 4> rates = crewStrain(b.felt, length(b.spin));
    for (size_t i = 0; i < 4; ++i) {
        strain_[i] = rates[i] > 0 ? strain_[i] + rates[i] * kStep : std::max(0.0, strain_[i] - kStep / 120);
        if (strain_[i] > 1) harm += 0.4 * rates[i];  // three and a half times the limit is fatal
    }
    if (!scenario_.strike) { if (c.cabinPressure < 0.35) harm += 1.0 / 3600; }  // suits buy some time
    else if (!(sealed() && systems_.suitOxygen > 0) && c.cabinPressure < 0.5) harm += (0.5 - c.cabinPressure) / 0.5 / 90;   // thin air: a minute or two
    if (c.skinTemp > 1000) harm += (c.skinTemp - 1000) / 1000 * 0.2;
    outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - harm * kStep);
}

}  // namespace salvus
