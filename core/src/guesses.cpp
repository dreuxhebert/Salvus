#include "salvus/guesses.hpp"

#include <iterator>

namespace salvus {

const GuessInfo& info(Guess g) {
    static const GuessInfo table[] = {
        {"dry-weight", "x", 1, 0.95, 1.15, "Empty weight of booster and ship. New designs nearly always end up heavier"},
        {"bend-strength", "x", 1, 0.7, 1.5, "Bending load that snaps the whole rocket"},
        {"side-strength", "x", 1, 0.7, 1.5, "Air pressure from the side that breaks ship or capsule"},
        {"hull-heat-limit", "K", 1150, 950, 1250, "Skin temperature from where the hull gives way"},
        {"leg-speed", "m/s", 6, 3, 10, "Landing speed that folds the legs. Damage starts at half of it"},
        {"engine-efficiency", "x", 1, 0.98, 1.01, "Push per kg of fuel, all engines"},
        {"engine-start", "s", 2, 1, 4, "Cold to full power, engines with pumps"},
        {"throttle-time", "s", 3.3, 2, 5, "From nothing to full once running"},
        {"gimbal-rate", "deg/s", 15, 5, 20, "How fast a bell can swing"},
        {"engine-wear", "1/start", 0.0005, 0.0001, 0.003, "Chance that a healthy engine refuses to start"},
        {"settle-time", "x", 1, 0.5, 2, "Time floating fuel needs to settle, against free fall through the tank"},
        {"bare-heat", "", 0.55, 0.4, 0.7, "Share of the nose heating that bare skin takes"},
        {"tile-heat", "", 0.02, 0.01, 0.05, "The same behind good tiles"},
        {"heat-leak", "W/m2", 23, 10, 35, "Heat into the tanks in orbit. Fits the 1 to 1.5 % a day of insulated Centaur stages"},
        {"slosh-damping", "", 0.03, 0.01, 0.10, "How fast sloshing dies. NASA: 0.1 to 0.3 % smooth, 1 to 10 % with rings on the wall"},
        {"bend-rate", "Hz", 2, 1, 4, "How fast the whole rocket flexes"},
        {"nose-drag", "x", 1, 0.7, 1.5, "Drag nose first"},
        {"side-drag", "", 0.7, 0.5, 0.9, "Drag number of the hull falling sideways, below the speed of sound"},
        {"flap-force", "x", 1, 0.7, 1.3, "Force on fins and flaps"},
        {"gusts", "x", 1, 0.5, 1.8, "Strength of gusts"},
        {"hole-size", "x", 1, 0.7, 1.4, "Width of the hole a grain leaves"},
        {"spray-width", "m/m", 0.27, 0.14, 0.51, "How fast the spray behind a wall widens: 8 to 27 degrees"},
        {"spray-depth", "x", 1, 0.5, 2, "How far the spray still breaks things"},
        {"tank-burst", "", 0.3, 0.05, 0.6, "Chance that a grain over 10 mm splits a full tank"},
        {"sensor-upset", "", 0.35, 0, 0.7, "Chance that the shock knocks out a sensor it never touched"},
        {"fire-to-engine", "x", 1, 0.5, 2, "Time a fire takes to reach the next engine, 8 to 20 s"},
        {"fire-to-tanks", "x", 1, 0.5, 2, "Time a fire takes to reach the tanks, 22 to 52 s"},
        {"bottle-works", "", 0.6, 0.3, 0.9, "Chance that a fire bottle puts a fire out"},
        {"thrown-clear", "", 0.6, 0.2, 0.9, "Chance that the capsule comes out of an explosion whole"},
        {"blast-harm", "x", 1, 0.5, 2, "Damage from a hit of a given energy"},
        {"fatal-force", "x", 3.5, 2, 5, "How far past NASA's limits g-forces kill"},
        {"patch-holds", "", 0.85, 0.6, 0.95, "Chance that a patch closes a hole in the cabin"},
        {"right-sensor", "", 0.88, 0.7, 0.98, "Chance that the crew picks the right one of two sensors"},
        {"battery-life", "h", 4, 2, 8, "Capsule battery"},
        {"shorted-cell", "s", 150, 60, 400, "How long a fuel cell survives feeding a short"},
        {"electronics-limit", "C", 70, 55, 85, "Bay temperature at which computers shut down"},
        {"nav-error", "x", 1, 0.5, 2, "Size of the navigation errors: 7 m, 3 cm/s and 0.03 degrees with satellites"},
        {"port-error", "x", 1, 0.5, 2, "Size of the docking sensors' errors: 1 cm and 0.1 degrees close in"},
        {"station-harm", "x", 1, 0.5, 2, "Damage from bumping into the station"},
        {"entry-pressure", "kPa", 90, 70, 120, "Air pressure from below that starts to tear at a booster's engines. Why real ones brake before the thick air"}};
    static_assert(std::size(table) == size_t(Guess::Count));
    return table[size_t(g)];
}

Guesses::Guesses() { for (size_t i = 0; i < value.size(); ++i) value[i] = info(Guess(i)).value; }

Guesses Guesses::draw(uint64_t seed) {
    Rng r(seed ^ 0x60E55ull);
    Guesses g;
    // Half the draws below the usual value and half above, evenly on a log scale where that makes sense
    for (size_t i = 0; i < g.value.size(); ++i) {
        const GuessInfo& a = info(Guess(i));
        const double u = r.uniform() * 2 - 1, end = u < 0 ? a.low : a.high, k = std::abs(u);
        g.value[i] = a.low > 0 ? a.value * std::pow(end / a.value, k) : lerp(a.value, end, k);
    }
    return g;
}

}  // namespace salvus
