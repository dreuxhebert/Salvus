// What the rocket is made of. A Body is one free-flying rigid object built from
// modules stacked bottom to top; separating a stage splits one Body into two.
// Body axes: +Y nose, +Z belly (the heat-shield side of the ship).
#pragma once
#include <array>
#include <string>
#include <vector>
#include "salvus/math.hpp"

namespace salvus {

enum class EngineGroup { Main, Landing, Abort };

struct Engine {
    EngineGroup group = EngineGroup::Main;
    Vec3 pos;                  // in the module, y = 0 at the module's base
    double thrustVac = 0;      // N
    double thrustSea = 0;      // N
    double ispVac = 0;         // s
    double minThrottle = 0.4;
    double maxGimbal = 0;      // rad, 0 = fixed nozzle
    double swing = 15 * kDeg;  // rad/s, how fast the bell can move
    double startTime = 2;      // s from cold to full power
    double throttleTime = 3.3; // s from nothing to full once it runs
    double health = 1;         // below 0.5 the engine cannot run
    bool gimbalJammed = false;
    double throttle = 0;       // what it is doing now, lags the command
    double throttleCmd = 0;
    bool starting = false;     // spooling up from cold
    double gimbalX = 0, gimbalZ = 0;
    int lights = -1;           // times it can still be started, < 0 = as often as wanted

    bool usable() const { return health >= 0.5; }
    bool ready() const { return usable() && (lights != 0 || throttle > 0.01); }    // burning, or able to start
    double maxThrust(double pressure) const {
        return usable() ? (thrustVac - (thrustVac - thrustSea) * pressure / 101325.0) * std::min(1.0, health * 1.25) : 0;
    }
    double massFlow() const { return throttle * thrustVac / (ispVac * 9.80665); }
};

// A plate hinged along the hull. It steers a belly-first fall by folding back out of the
// wind. Nose first it lies along the flow and does very little.
struct Flap {
    static constexpr double kTravel = 40 * kDeg, kNeutral = 40 * kDeg, kRate = 30 * kDeg;
    Vec3 hinge;                // module frame
    double side = 1;           // +1 on the +X (left) side, -1 on the other
    double reach = 0;          // hinge to centre of pressure, m
    double area = 0;           // m^2
    double deflection = 0;     // -1 folded back .. 1 spread out
    double health = 1;         // share of the plate still there
    bool jammed = false;

    double fold() const { return kNeutral - kTravel * deflection; }  // away from the belly, rad
};

// A steering fin near the top of a booster that comes home engines first. It turns about the line that sticks
// out of the hull.
struct Vane {
    static constexpr double kTravel = 20 * kDeg, kRate = 40 * kDeg;
    double angle = 0;          // where round the hull, rad
    double y = 0, out = 0;     // m above the module base, and from the middle line to its centre of pressure
    double area = 0;           // m^2
    double deflection = 0;     // -1..1 of its travel
    double health = 1;
    bool jammed = false;
};

// A small thruster, on or off. Those of a pod share its fuel valve.
struct Jet {
    Vec3 pos, push;            // module frame; push is the way it shoves the vehicle
    double thrust = 0;         // N
    double health = 1;         // below 0.5 it will not fire
    bool stuck = false;        // jammed open: fires until its pod is shut
    bool firing = false;
    double isp = 300;          // s
};

constexpr size_t podOf(size_t jet) { return jet < 12 ? jet / 3 : (jet - 12) / 2; }

struct Parachute {
    bool main = false;
    double dragArea = 0;       // Cd * A fully open, m^2
    double maxPressure = 0;    // tears above this dynamic pressure, Pa
    double inflation = 0;      // 0..1
    bool deployed = false;
    bool working = true;
};

// What a fast grain has to get through. A thin plate in front breaks the grain up, so the wall behind it
// stops far bigger ones than the same metal in one piece.
struct Wall {
    const char* material = "";
    double thickness = 0.004;        // m
    double density = 7800;           // kg/m^3
    double yield = 500;              // MPa
    double hardness = 200;           // Brinell
    double sound = 5000;             // m/s in the metal
    double k = 1.8;                  // how thick a wall must be against the crater in it: 1.8 is just not perforated
    double bumper = 0, gap = 0;      // m: the plate in front and the room behind it. 0: none
    double bumperDensity = 2710;
    // The largest grain that does not get through, m. `speed` in m/s, `slant` in rad from straight on
    double stops(double grainDensity, double speed, double slant) const;
};

// What a module withstands. From its Design, never changed in flight.
struct Limits {
    double bendFull = 0, bendFlat = 0, side = 0;       // Pa rad, Pa rad, Pa
    double skinLimit = 1150, skinHeat = 18000;         // K, J/(m2 K)
    double legSpeed = 6;                               // m/s
};

// The free surface of a tank under power, as the weight on a spring that moves the same way.
struct Slosh { double x = 0, z = 0, vx = 0, vz = 0; };     // m and m/s, sideways in the module

// Liquid under pressure. Gas fills whatever the liquid leaves free.
struct Tank {
    static constexpr double kPressure = 300000;  // Pa, what a healthy tank holds
    double mass = 0, capacity = 0;   // kg
    double density = 1000;           // kg/m^3
    double base = 0, height = 0;     // m above the module base, and how deep the liquid is when full
    double pressure = kPressure;
    double hole = 0;                 // m^2 open to the outside
    double leak = 0, jet = 0;        // what the hole does now: kg/s lost, N of push
    Vec3 holePoint, holeDir;         // module frame
    bool gaugeStuck = false;         // its sensors were hit and stay on the last reading
    double boiled = 0;               // kg lost to warmth since the start
    Slosh slosh;

    double level() const { return capacity > 0 ? mass / capacity : 0; }
    double depth() const { return level() * height; }
};

enum class ModuleKind { Booster, Ship, Capsule, Stage };     // Stage: any piece of a rocket from the builder
const char* name(ModuleKind k);

struct Module {
    ModuleKind kind = ModuleKind::Booster;
    double length = 0, radius = 0;
    double dryMass = 0, dryCg = 0;           // cg height above the module base
    double prop = 0, propCapacity = 0;       // kg in all tanks. Change it with burn() and fill() only
    std::array<Tank, 2> tanks;               // oxygen, methane. The capsule keeps its ready-mixed propellant in the first
    std::vector<Engine> engines;
    std::vector<Parachute> chutes;
    std::vector<Flap> flaps;                 // order as in Controls::flaps
    std::vector<Vane> vanes;                 // only on a booster that lands. Order as in Controls::vanes
    std::vector<Jet> jets;                   // four pods of three, then on the ship one ahead and one back for each pod
    std::array<bool, 4> podClosed{};

    // Aerodynamic surfaces
    double finArea = 0, finY = 0;            // fixed fins
    double rcsProp = 0;                      // kg for the jets

    // Condition, 1 = perfect, 0 = gone
    double hull = 1, shield = 1, fins = 1, legs = 1, avionics = 1;
    bool hasShield = false, hasLegs = false, legsDeployed = false;
    double skinTemp = 288;                   // K
    double settled = 1;                      // 0..1 of the propellant at the bottom of its tanks, where engines can get at it
    Limits limits;
    Wall wall;
    double fire = 0;                         // 0..1
    double fuse = 0;                         // s of full fire left before the tanks go. No gauge shows it
    double nextEngine = 0;                   // s of full fire left before it takes another engine
    double brokenLines = 0;                  // engines torn open and spilling both propellants into the bay
    double bayTemp = 288;                    // K, in the engine bay
    bool smouldering = false;                // put out, but still hot and leaking: it can light again
    bool purged = false;                     // the one bottle of inert gas is spent
    double leak = 0;                         // kg/s of propellant going overboard, worked out from the holes
    Vec3 leakPoint, leakDir;                 // module frame
    double cabinLeak = 0;                    // fraction of cabin air lost per second
    double cabinPressure = 1;

    double flapHealth() const;               // 0..1 of the control surfaces, by area
    double jetHealth() const;                // 0..1 of the jets that still answer
    bool jetStuck() const;                   // some jet is pushing and will not stop
    double mass() const { return dryMass + prop + rcsProp; }
    double cg() const;
    void setTanks(double base, double oxygen, double methane, double gap);  // stacked oxygen first, filled up
    void fill(double kg);                    // load this much in the engines' mixture
    void burn(double kg);                    // draw both tanks down in the engines' mixture
    double usable() const;                   // kg that can still be burned before either tank runs dry
    bool fed() const;                        // engines need every tank to have something in it
    double tankPressure() const;             // the weaker tank, 1 = as built
};

enum class BodyStatus { Clamped, Flying, Docked, Landed, Floating, Destroyed };

struct Body {
    int id = 0;
    std::vector<Module> modules;
    BodyStatus status = BodyStatus::Flying;
    Vec3 pos, vel;                 // centre of mass, inertial
    Quat rot;                      // body -> inertial
    Vec3 spin;                     // rad/s, body frame
    Vec3 prevPos; Quat prevRot;    // previous step, for smooth rendering
    Vec3 groundPos; Quat groundRot;  // pose while resting on the ground

    // Derived each step
    double mass = 0, cg = 0, inertiaSide = 1, inertiaRoll = 1;
    double dynamicPressure = 0, mach = 0, angleOfAttack = 0, heatFlux = 0, gLoad = 0;
    double drafting = 0;           // 1 = right behind another vehicle, out of the wind
    Vec3 felt;                     // g felt in the cabin (or at the centre of mass), body frame
    double overload = 0;           // seconds spent past the structural limit
    Vec3 thrustAxis{0, 1, 0};      // which way the engines really push, body frame
    Vec3 disturbance;              // external torque last step, felt by the gyros
    Vec3 wind;                     // m/s the air here moves over the ground, inertial axes. For a pilot: the forecast
    double thick = 1;              // density of the air here against the standard. For a pilot: 1
    Vec3 bend, bendSpeed;          // Pa rad of side load the flexing rocket really carries (x and z), and how fast that changes
    Vec3 sloshForce, sloshTorque;  // what the liquid does to the tanks beyond its weight, body frame

    bool active() const { return status == BodyStatus::Flying || status == BodyStatus::Clamped || status == BodyStatus::Docked; }
    bool atRest() const { return status == BodyStatus::Landed || status == BodyStatus::Floating; }
    int find(ModuleKind k) const {
        for (size_t i = 0; i < modules.size(); ++i) if (modules[i].kind == k) return int(i);
        return -1;
    }
    bool has(ModuleKind k) const { return find(k) >= 0; }
    double baseOf(int module) const {
        double y = 0;
        for (int i = 0; i < module; ++i) y += modules[i].length;
        return y;
    }
    double totalLength() const { return baseOf(int(modules.size())); }
    void updateMassProperties();
};

Vec3 airspeed(const Body& b);      // through the air, wind and all, inertial axes
// Drag number of a long rocket flying nose first, on its cross-section. Wave drag peaks just past Mach 1.
double noseDrag(double mach);
// Drag number of a round hull lying across the wind. `slow` is the value well below the speed of sound.
double sideDrag(double mach, double slow = 0.7);

Module makeBooster();              // the usual rocket, with the usual guesses
Module makeShip();
Module makeCapsule();

}  // namespace salvus
