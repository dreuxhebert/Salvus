// What the flight does to the people on board.
#include "salvus/sim.hpp"

#include <iterator>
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


// How long people can still act in thin air, by the share of sea level pressure that is left. From the FAA's
// table for a sudden loss (AC 61-107B): 18,000 ft down to 40,000 ft and thinner, where the blood that
// reaches the brain is empty after one trip round.
constexpr Limit kThinAir[] = {{0.50, 750}, {0.42, 330}, {0.37, 120}, {0.325, 75}, {0.297, 45}, {0.235, 20}, {0.185, 11}, {0.05, 10}};
double fainting(double pressure) {
    if (pressure > kThinAir[0].load) return 0;
    for (size_t i = 1; i < std::size(kThinAir); ++i) {
        const Limit &a = kThinAir[i - 1], &b = kThinAir[i];
        if (pressure > b.load) return 1 / (a.seconds * std::pow(b.seconds / a.seconds, (a.load - pressure) / (a.load - b.load)));
    }
    return 1 / kThinAir[std::size(kThinAir) - 1].seconds;
}
// Stale air: 5 % carbon dioxide can be borne for about half an hour, 10 % for a few minutes (CDC, NIOSH).
double stifling(double pascals) { return pascals < 3000 ? 0 : 1 / (1800 * std::pow(10.0, -(pascals - 5000) / 5000)); }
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
        if (strain_[i] > 1) harm += rates[i] / (guesses_[Guess::FatalForce] - 1);
    }
    if (!scenario_.strike) { if (c.cabinPressure < 0.35) harm += 1.0 / 3600; }  // suits buy some time
    else {
        const bool suited = sealed() && systems_.suitOxygen > 0;
        const double out = suited ? 0 : fainting(c.cabinPressure) + stifling(systems_.carbonDioxide);
        // Awake again half a minute after the air is back. Asleep in next to nothing, nobody lives longer than about 90 seconds
        faint_ = out > 0 ? std::min(1.0, faint_ + out * kStep) : std::max(0.0, faint_ - kStep / 30);
        if (faint_ >= 1 && !suited) harm += clamp((0.40 - c.cabinPressure) / 0.25, systems_.carbonDioxide > 7000 ? 0.1 : 0.0, 1.0) / 80;
    }
    if (c.skinTemp > 1000) harm += (c.skinTemp - 1000) / 1000 * 0.2;
    outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - harm * kStep);
}

}  // namespace salvus
