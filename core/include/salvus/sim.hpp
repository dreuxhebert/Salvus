// The simulation. No graphics, no wall clock, no global state: the same seed and
// the same commands always give the same flight, so it can be replayed on screen
// or run thousands of times in parallel to train a model.
#pragma once
#include <array>
#include <string>
#include <vector>
#include "salvus/controls.hpp"
#include "salvus/panel.hpp"
#include "salvus/planet.hpp"
#include "salvus/vehicle.hpp"

namespace salvus {

// ---- Things that can go wrong ------------------------------------------------

enum class HazardType {
    Meteoroid, OrbitalDebris,                         // physical hits
    EngineFailure, EngineExplosion, TankLeak, Fire,   // propulsion
    GimbalJam, FinLoss, StuckThruster, StagingJam,    // control
    ShieldDamage, CabinLeak, ParachuteFault,          // survival gear
    LandingGearFault, AvionicsFault,
    Count
};
const char* name(HazardType t);

struct Hazard {
    HazardType type = HazardType::Meteoroid;
    double time = 0;            // mission seconds
    double severity = 0.5;      // 0..1
    ModuleKind target = ModuleKind::Ship;  // falls back to another module if it is gone
    double height = 0.5;        // where along the module, 0..1
    double azimuth = 0;         // around it, rad
    // A hit described by the rock itself instead of `severity`. Used when `mass` > 0.
    double mass = 0;            // kg
    double speed = 0;           // m/s, closing
    double hole = 0;            // m across, torn in the tank it strikes
    int enginesLost = 0;        // engines knocked out for certain
    bool startsFire = false;
};

// A rock or a piece of junk on its way in. Visible for a few seconds before it hits.
struct Incoming {
    Hazard hazard;
    double impactTime = 0;
    double radius = 0.1;
    Vec3 closing;               // velocity relative to the vehicle, inertial axes
    int bodyId = 0, module = 0;
    Vec3 point;                 // body frame
};

// ---- The simple way to fly: the mixer turns this into Controls ------------------

struct Command {
    double thrust = 0;          // N wanted along the nose, shared among working engines
    bool useMain = true, useLanding = false, useAbort = false;
    Vec3 nose{0, 1, 0};         // where to point, inertial
    Vec3 belly{0, 0, 1};        // roll reference, inertial
    double maxRate = 0.35;      // rad/s
    // One-shot switches. Holding them true is harmless.
    bool separateStage = false, separateCapsule = false;
    bool drogues = false, mains = false, legs = false;
    bool dumpPropellant = false, isolateRcs = false;
};
enum Seat { kNobody = -1, kStack = 0, kCapsule = 1 };  // the capsule seat only matters once it is free

// ---- What happened -------------------------------------------------------------

enum class EventType {
    Liftoff, Staging, StagingFailed, CapsuleSeparation, Ignition, Impact, Damage, Explosion,
    Breakup, ChuteOpen, ChuteTorn, Touchdown, Splashdown, Crash, Note
};
struct Event {
    double time = 0;
    EventType type = EventType::Note;
    Vec3 pos, vel;              // ground frame, relative to the pad
    double size = 0;            // J for blasts and hits
    std::string text;
};

enum class ShipFate { Flying, Recovered, Damaged, Lost };
enum class CrewFate { Flying, Safe, Injured, Lost };
const char* name(ShipFate f);
const char* name(CrewFate f);

struct Outcome {
    bool finished = false;
    ShipFate ship = ShipFate::Flying;
    CrewFate crew = CrewFate::Flying;
    double crewHealth = 1;
    double score() const;       // 0..100, crew first
};

enum class StartPoint { Pad, Orbit };
struct Scenario {
    std::string id, title, summary;
    StartPoint start = StartPoint::Pad;
    std::vector<Hazard> hazards;
    bool ready = false;         // finished enough for the menu
};

class Sim {
public:
    static constexpr double kStep = 0.02;

    explicit Sim(const Scenario& scenario = {}, uint64_t seed = 1) { reset(scenario, seed); }
    void reset(const Scenario& scenario, uint64_t seed);
    void step();                       // advance kStep seconds
    void inject(Hazard hazard);        // make something go wrong right now

    // Fly it with `command`, or set `useMixer` to false and drive every part through `controls`.
    Command command[2];
    Controls controls;
    bool useMixer = true;

    // The flight deck: what is known on board, and every switch. Works whoever flies.
    const Panel& panel() const { return panel_; }
    void press(Switch s, bool on, Who who);
    void run(Check c, Who who);                        // start a test. It takes its time
    void acknowledge(Who who);                         // every alarm: stops the tone and the flashing
    void acknowledge(AlarmId id, Who who);
    void silence(Who who);                             // the tone only
    void look(Page p, Who who);                        // for the log: which page is being read
    void choose(Read r, int channel) { panel_.setSource(r, channel); }

    double time() const { return time_; }
    const Scenario& scenario() const { return scenario_; }
    const std::vector<Body>& bodies() const { return bodies_; }
    const std::vector<Incoming>& incoming() const { return incoming_; }
    const std::vector<Event>& events() const { return events_; }
    const Outcome& outcome() const { return outcome_; }
    const Gauges& gauges() const { return gauges_; }
    bool stagingJammed() const { return stagingJammed_; }

    const Body* stack() const;         // whatever the ship is part of, or null
    const Body* capsule() const;       // the capsule once it flies alone, or null
    const Body* crewBody() const;      // whatever the crew is inside, or null

    // Fixed-size, roughly unit-scaled numbers for a learning agent.
    static constexpr int kObservationSize = 48;
    void observe(float out[kObservationSize]) const;

private:
    struct Load { Vec3 force, torque; };   // force inertial, torque body
    void stepBody(Body& b, int seat);
    void runEngines(Body& b, int seat, Vec3& force, Vec3& torque);
    Load airLoads(const Body& b, const Vec3& pos, const Vec3& vel, const Quat& rot, const Vec3& spin) const;
    void updateHeat(Body& b);
    void updateDamage(Body& b);
    void updateTanks(Body& b, Module& m);
    void updateFire(Body& b, Module& m);
    void ignite(Body& b, Module& m, double size, const std::string& what);
    void checkSplits();
    void updateCrew(const Body& b);
    void checkGround(Body& b);
    void handleSwitches();
    int split(int body, int firstModule, double pushSpeed);

    void hit(Body& b, const Incoming& in);
    void apply(const Hazard& h);
    void explode(Body& b, const std::string& why);
    void breakUp(Body& b);
    void blast(const Vec3& pos, double propellant, int skipId);
    void emit(EventType type, const Body& b, const std::string& text, double size = 0);
    void updateOutcome();
    void readGauges();
    Body* findById(int id);

    Scenario scenario_;
    Rng rng_{1};
    double time_ = 0;
    int nextId_ = 1;
    bool stagingJammed_ = false, stagingTried_ = false;
    std::vector<Body> bodies_;
    std::vector<Hazard> pending_;
    std::vector<Incoming> incoming_;
    // Two bodies that have just come apart and can still run into each other.
    struct Split { int low, top; double time, touched = -1e9; };
    std::vector<Split> splits_;
    std::vector<Event> events_;
    Outcome outcome_;
    Gauges gauges_;
    Panel panel_;
    Rng sensorRng_{1};                 // gauge flicker, kept apart so reading gauges never changes a flight
    // How much of what the crew can take is used up, by push along x, y, z and by spin. Harm starts at 1.
    std::array<double, 4> strain_{};
};

// ---- What a crew can take -----------------------------------------------------

// Share of the crew's limit used up per second by the g they feel (body frame) and by spin
// (rad/s): sideways, along the nose, along the belly, spinning. 0 = bearable for a whole flight.
std::array<double, 4> crewStrain(const Vec3& felt, double spin);

// ---- Orbit helpers ------------------------------------------------------------

constexpr double kFastEntry = 1500;        // m/s, above this lift bends the path more than drag shortens it

struct Orbit { double perigee, apogee; };  // altitudes, m (apogee is huge if escaping)
Orbit orbitOf(const Vec3& pos, const Vec3& vel);

// Coast a point mass to the ground with drag. Returns the landing spot in the ground
// frame. `dragArea` is Cd * A. `lift` is upward lift as a share of drag, held until the
// fall is no longer fast (1500 m/s).
struct Impact { Vec3 pos; double time = 0; bool valid = false; };
Impact predictImpact(Vec3 pos, Vec3 vel, double t, double mass, double dragArea, double lift = 0);

// ---- Scenarios ------------------------------------------------------------------

const std::vector<Scenario>& scenarios();
const Scenario* findScenario(const std::string& id);
Scenario randomScenario(uint64_t seed);

}  // namespace salvus
