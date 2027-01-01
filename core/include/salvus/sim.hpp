// The simulation. No graphics, no wall clock, no global state: the same seed and
// the same commands always give the same flight, so it can be replayed on screen
// or run thousands of times in parallel to train a model.
#pragma once
#include <array>
#include <string>
#include <vector>
#include "salvus/controls.hpp"
#include "salvus/design.hpp"
#include "salvus/guesses.hpp"
#include "salvus/panel.hpp"
#include "salvus/planet.hpp"
#include "salvus/station.hpp"
#include "salvus/vehicle.hpp"
#include "salvus/weather.hpp"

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
    double size = 0;            // m across, a grain that goes right through. Uses strike.cpp instead
    int enginesLost = 0;        // engines knocked out for certain
    bool startsFire = false;
    bool grain() const { return size > 0; }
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
    Vec3 follow;                // rad/s the place to point at moves by itself, inertial. Only used with `fine`
    Vec3 shove;                 // m/s^2 wanted from the steering jets, inertial. Zero: they only turn the ship
    bool fine = false;          // save thruster fuel: let small pointing errors be, and never drift from turning
    // One-shot switches. Holding them true is harmless.
    bool separateStage = false, separateCapsule = false;
    bool drogues = false, mains = false, legs = false;
    bool dumpPropellant = false, isolateRcs = false;
    unsigned avoid = 0;         // one bit for each engine to leave alone as long as others work
};
enum Seat { kNobody = -1, kStack = 0, kCapsule = 1 };  // the capsule seat only matters once it is free

// ---- What happened -------------------------------------------------------------

enum class EventType {
    Liftoff, Staging, StagingFailed, CapsuleSeparation, Ignition, Impact, Damage, Explosion,
    Breakup, ChuteOpen, ChuteTorn, Touchdown, Splashdown, Crash, Note,
    Contact, Captured, HooksClosed, HatchOpen, HatchShut, Unloaded, Undocked    // at the station. Contact: a touch that did not catch
};
struct Event {
    double time = 0;
    EventType type = EventType::Note;
    Vec3 pos, vel;              // ground frame, relative to the pad
    double size = 0;            // J for blasts and hits
    std::string text;
    bool secret = false;        // for the viewer and the end screen only. Nobody on board knows
};

enum class ShipFate { Flying, Recovered, Damaged, Lost, Docked };    // Docked: left at the station, in one piece
enum class CrewFate { Flying, Safe, Injured, Lost };
const char* name(ShipFate f);
const char* name(CrewFate f);

struct Outcome {
    bool finished = false;
    ShipFate ship = ShipFate::Flying;
    CrewFate crew = CrewFate::Flying;
    double crewHealth = 1;
    bool delivery = false;      // there was something to deliver
    double delivered = 0;       // share of the supplies that reached the station
    double stationHull = 1;     // what the visit left of the station, 1 = unharmed
    double score() const;       // 0..100, crew first
};

enum class StartPoint { Pad, Orbit, Return };
// A booster alone, falling back to the base
struct Falling {
    double height = 65000;      // m
    double down = 1000;         // m/s
    double along = 150;         // m/s over the ground
    double heading = kPi;       // which way, rad from east towards south
    double missEast = 0, missSouth = 0;    // m: where it would come down without steering, from the middle of the landing pad
    double fuel = 22000;        // kg left
};
struct Scenario {
    std::string id, title, summary;
    StartPoint start = StartPoint::Pad;
    std::vector<Hazard> hazards;
    bool ready = false;         // finished enough for the menu
    // Something small hits the ship some time after it reaches orbit. Drawn fresh for every
    // flight, and nobody on board is told: they only have the flight deck.
    bool strike = false;
    bool station = false;       // there is a space station up there, and supplies for it on board
    double hitChance = 1;       // of being hit at all. Really about 1 in 10,000 for a day up there: AI training needs flights without
    bool landing = false;       // only the booster, on its way home. See landing.hpp
    Falling falling = {};
    bool vary = false;          // draw every number nobody can look up from its range, a new set for each seed
    Guesses guesses = {};       // those numbers, when `vary` is off
    Design design = salvusDesign();     // the rocket
};

// What hides behind the readings. Only strike.cpp breaks these and only sensors.cpp turns
// them into readings. A pilot must never look in here.
struct Systems {
    // Power
    std::array<bool, 2> cellBroken{}, shorted{};          // fuel cell and bus, A and B
    std::array<double, 2> shortFor{};                     // s a fuel cell has been feeding a short
    std::array<double, 2> volts{28, 28}, amps{};
    double battery = 1, batteryLeak = 0;                  // share, and share lost per second to damage
    // Computers. They take a while to start, a hung one needs to be off for a moment.
    static constexpr double kBoot = 20;                   // s
    std::array<bool, 3> computerBroken{}, computerHung{};
    std::array<double, 3> computerUp{kBoot, kBoot, kBoot}, computerOff{};
    bool tooHot = false;                                  // the two in the ship shut down by themselves
    bool runs(int i) const { return computerUp[size_t(i)] >= kBoot; }
    bool computer() const { return runs(0) || runs(1) || runs(2); }
    bool power() const { return volts[0] > 20 || volts[1] > 20; }   // for the ship's valves and engines
    // Heat
    std::array<double, 2> coolant{1, 1}, coolantLeak{};   // 0..1 and share lost per second
    double bayTemp = 25, cabinTemp = 22;                  // C
    // Air
    double airShip = 20, airCapsule = 8, airLeak = 0;     // kg to refill the cabin with, kg/s lost from the ship's bottle
    double airFlow = 0;                                   // kg/s going into the cabin now
    double cabinHole = 0;                                 // m^2 through the cabin wall
    int holeAt = -1;                                      // the Spot next to it
    double carbonDioxide = 300;                           // Pa in the cabin. The filter keeps it there as long as its fans turn
    double suitOxygen = 150 * 60;                         // s of breathing once the ship has nothing left to give
    double sealedAt = -1;                                 // when the suits are tight, < 0 open
    // Engines and thrusters
    std::array<double, 7> engineLeak{};                   // kg/s out of an engine's own feed line, stops when the engine is switched off
    std::array<double, 7> crack{};                        // s of running until a cracked engine quits, 0 = not cracked
    std::array<double, 4> podLeak{};                      // kg/s from the line to a thruster group
    // What the engine controllers have found out: failed, ever used or tested, s asked in vain
    std::array<bool, 16> engineFailed{}, engineUsed{};
    std::array<double, 16> engineAsked{};
    std::array<bool, 5> chuteTested{};
    enum Fault { Fine, Dead, Stuck, Biased, Noisy };
    struct SensorFault { Fault kind = Fine; double by = 0; };
    std::array<std::array<SensorFault, 2>, size_t(Read::Count)> sensors{};
};

// One thing a grain breaks on its way through.
struct Harm {
    enum Kind { Tank, Engine, EngineCrack, EngineLine, FuelCell, Bus, Computer, ComputerHung, Harness, Sensor, Coolant, AirBottle,
                JetStuck, PodDead, PodLine, Shield, Cabin, Battery, Chute, CapsuleTank, Person } kind = Tank;
    int which = 0;
    double size = 0;          // what it means depends on the kind
    Vec3 at;                  // in the module that was hit
};

class Sim {
public:
    static constexpr double kStep = 0.02;

    explicit Sim(const Scenario& scenario = {}, uint64_t seed = 1) { reset(scenario, seed); }
    void reset(const Scenario& scenario, uint64_t seed);
    void spare() { spared_ = true; }   // nothing hits this flight, to see it go as planned
    void step();                       // advance kStep seconds
    void inject(Hazard hazard);        // make something go wrong right now

    // Fly it with `command`, or set `useMixer` to false and drive every part through `controls`.
    Command command[2];
    Controls controls;
    bool useMixer = true;

    // The flight deck: what is known on board, and every switch. Works whoever flies.
    const Panel& panel() const { return panel_; }
    void press(Switch s, bool on, Who who);
    void run(Check c, Who who, int place = -1);        // start a test. It takes its time. For the leak: which Spot, else the next one
    void acknowledge(Who who);                         // every alarm: stops the tone and the flashing
    void acknowledge(AlarmId id, Who who);
    void silence(Who who);                             // the tone only
    void look(Page p, Who who);                        // for the log: which page is being read
    void shelter(Who who);                             // docked, hatch open: everybody over to the station, and shut the door
    void choose(Read r, int channel) { panel_.setSource(r, channel); }

    // Burns, in timeline.cpp. Control reads the numbers up, somebody types them in, the computer shows what they
    // would do, and only an enabled burn starts.
    void readUp(Pad pad);
    const Pad& pad() const { return pad_; }
    BurnNumbers workOut(double time, const Vec3& speed) const;     // what a burn with these numbers would do
    void load(double time, const Vec3& speed, Who who);
    void turnToBurn(Who who);
    bool enable(Who who);                              // false: too early, or nothing loaded
    void stopBurn(Who who);                            // the burn, or the loaded numbers
    const Nav& nav() const { return nav_; }
    bool silent() const { return silent_; }            // no radio and no satellites: the ship is wrapped in glowing gas
    bool matches() const;                              // the loaded numbers are the ones that were read up
    bool flyLoaded(Command& c);                        // whoever steers calls this once a step: true while the computer turns or burns
    double clock(double t) const { return liftoff_ < 0 ? t : t - liftoff_; }       // the clock on the wall, which starts at liftoff

    // The timeline: what is due, and what has been written down
    int post(Work w, const std::string& title, double due);
    void drop(int id);
    void finish(int id, Who who);
    const std::vector<Duty>& duties() const { return duties_; }
    const std::vector<Note>& notes() const { return notes_; }
    void note(Read r, double value, Who who);

    double time() const { return time_; }
    const Scenario& scenario() const { return scenario_; }
    const std::vector<Body>& bodies() const { return bodies_; }
    const std::vector<Incoming>& incoming() const { return incoming_; }
    const std::vector<Event>& events() const { return events_; }
    const Outcome& outcome() const { return outcome_; }
    const Gauges& gauges() const { return gauges_; }
    // For the viewer's camera, the end screen and tests. Never for a pilot.
    const Systems& hidden() const { return systems_; }
    bool awake() const { return faint_ < 1; }          // is anybody on board able to move a hand?
    bool sealed() const { return systems_.sealedAt >= 0 && time_ >= systems_.sealedAt; }
    double nextStrike() const { return strikeAt_; }    // mission seconds, huge when none is coming
    const std::vector<std::string>& damageDone() const { return damageDone_; }   // in words, for the end screen
    bool stagingJammed() const { return stagingJammed_; }

    // The weather. A pilot may ask it for the forecast() only.
    const Weather& weather() const { return weather_; }
    // How a stage first touched the ground. For the score, never for a pilot
    struct Touch { bool happened = false, water = false; double down = 0, slide = 0, tilt = 0, off = 0; };   // m/s, rad, m from the middle of the pad
    const Touch& touch() const { return touch_; }
    const Guesses& guesses() const { return guesses_; }    // the values this flight really has

    const Station* station() const { return scenario_.station ? &station_ : nullptr; }
    const Body* stack() const;         // whatever the ship is part of, or null
    const Body* capsule() const;       // the capsule once it flies alone, or null
    const Body* crewBody() const;      // whatever the crew is inside, or null

    // The same vehicle as the flight computer believes it to be: condition and tanks from the
    // flight deck instead of the truth. This is what a pilot flies by. Null when it is gone.
    const Body* seen(Seat seat) const;
    // The nose against the station's port, from the sensors the crew has picked, with whatever is wrong with them.
    const Relative& seenPort() const { return seenPort_; }
    bool portInSight() const { return portInSight_; }  // at least one of the two sensors sees the port
    // How fast a reading has been going down over the last two minutes, in its unit per minute.
    double falling(Read r) const;
    // Share of the last 20 seconds a thruster group of the ship was firing, as its lamp shows.
    double working(int pod) const { return podDuty_[size_t(pod)]; }

    // Fixed-size, roughly unit-scaled numbers for a learning agent: the flight deck and nothing else.
    static constexpr int kObservationSize = 192;    // two for each dial, 24 states, one for each alarm, 9 for the place, 5 for wind and radio
    void observe(float out[kObservationSize]) const;

private:
    enum class Stage { Coming, Visiting, Leaving };
    struct Load { Vec3 force, torque; };   // force inertial, torque body
    void stepBody(Body& b, int seat);
    void runEngines(Body& b, int seat, Vec3& force, Vec3& torque);
    Load airLoads(const Body& b, const Vec3& pos, const Vec3& vel, const Quat& rot, const Vec3& spin) const;
    void updateHeat(Body& b);
    void updateDamage(Body& b);
    void updateTanks(Body& b, Module& m);
    void updateFire(Body& b, Module& m);
    void updateSwing(Body& b, const Vec3& felt, const Vec3& turning);     // flex.cpp
    void updateBend(Body& b);
    void updateStore(Body& b, Module& m);
    void ignite(Body& b, Module& m, double size, const std::string& what);
    void checkSplits();
    void updateCrew(const Body& b);
    void checkGround(Body& b);
    void handleSwitches();
    int split(int body, int firstModule, double pushSpeed);

    void placeStation(uint64_t seed);           // station.cpp
    void moveStation(double t);
    void meetStation(Body& b);                  // touching it, at the port or anywhere else
    void updateLink(Body& b);                   // latches, hooks, hatch and supplies while docked
    void holdDocked(Body& b, double t);
    void letGo(Body& b);
    double stationTime_ = 0;                    // mission seconds of station_

    void strikeDuring(Stage s);                 // that part of the flight begins now
    void drawStrike();                          // strike.cpp: what will hit, where and how fast
    void launchStrike();
    std::vector<Harm> trace(const Body& b, const Hazard& grain, const Vec3& from, Rng& rng) const;   // what lies in its way
    void pierce(Body& b, const Incoming& in);
    void harm(Body& b, const Harm& h);
    void updateSystems();                       // systems.cpp: power, heat, air, tests
    void updateCabin(Module& capsule, double outside, bool attached);
    void starveEngines(Module& m, bool ship);
    bool pressed(Switch s) const { return panel_.isOn(s); }
    void flipped(Switch s);                     // the flight computer did it: show it on the panel
    void finishCheck(Check c);
    void updateNav();                           // timeline.cpp
    void updateDuties();
    void updatePanel();                         // sensors.cpp: truth into readings, readings into alarms
    void updateAlarms();
    void resetPanel();
    double truth(Read r) const;                 // what a perfect sensor would show, navigation errors included
    void drawErrors();                          // navigation.cpp
    void updateNavigation();
    Relative sensedPort(const Body& b) const;
    void updateSeen();
    void hit(Body& b, const Incoming& in);
    void apply(const Hazard& h);
    void explode(Body& b, const std::string& why);
    void breakUp(Body& b);
    void blast(const Vec3& pos, double propellant, int skipId);
    void emit(EventType type, const Body& b, const std::string& text, double size = 0);
    void updateOutcome();
    void readGauges();
    Body* findById(int id);
    Body comingHome() const;                    // landing.cpp
    void watchBooster(Body& b);
    void seeBooster(Body& b) const;
    Module onPaper_;                            // the booster as its data sheet has it, without this flight's guesses
    Touch touch_;
    std::array<double, 9> bellOff_{};           // s an engine bell, and a fin, has not been where it was told to be
    std::array<double, 4> vaneOff_{};

    Scenario scenario_;
    Guesses guesses_;
    Weather weather_;
    uint64_t seed_ = 1;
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
    Systems systems_;
    Pad pad_;
    Nav nav_;
    // What the ship believes minus what is true: m, m/s, rad, all inertial
    struct Drift { Vec3 pos, vel, tilt, wanderPos, wanderVel, lostPos, lostVel, bias; std::array<double, 9> port{}; double next = -1; } drift_;
    struct Wave { double size = 0, speed = 0, start = 0; };
    std::array<std::array<Wave, 3>, 18> waves_{};
    bool silent_ = false;
    std::vector<Duty> duties_;
    std::vector<Note> notes_;
    double liftoff_ = -1;
    Station station_;
    Hazard grain_;                     // the strike of this flight, and where it comes from
    Vec3 grainFrom_;
    std::vector<Harm> grainHarm_;
    double strikeAt_ = 1e18;
    std::vector<std::string> damageDone_;
    Rng luck_{1};                      // for everything around the strike, so that the launch stays the same without it
    std::array<Body, 2> seen_;
    std::array<bool, 2> hasSeen_{};
    bool starved_ = false;
    Relative seenPort_;
    bool portInSight_ = false;
    double bumped_ = -1e9;                       // last touch that did not catch
    bool spared_ = false;
    Stage strikeStage_ = Stage::Coming;          // the part of a station flight the strike belongs to
    int panelTick_ = 0;
    // Readings smoothed, and the last two minutes of them, to see what is falling
    static constexpr int kSlots = 13;
    std::array<double, size_t(Read::Count)> smooth_{};
    std::array<std::array<double, kSlots>, size_t(Read::Count)> past_{};
    double nextSlot_ = 0, lastBurn_ = -1e9, turned_ = -1e9;
    std::array<double, size_t(Read::Count)> parted_{};   // when the two sensors last told different stories
    double jetsUsed_ = 0;                      // % of the thruster fuel that asked-for pushes took
    std::array<double, 4> podDuty_{};
    Rng dialRng_{1};                   // flicker on the panel
    Rng sensorRng_{1};                 // gauge flicker, kept apart so reading gauges never changes a flight
    // How much of what the crew can take is used up, by push along x, y, z and by spin. Harm starts at 1.
    std::array<double, 4> strain_{};
    double faint_ = 0;                 // the same for air too thin or too stale: out at 1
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
// frame. `lift` is upward lift as a share of drag, held until the
// fall is no longer fast (1500 m/s).
struct Impact { Vec3 pos; double time = 0; bool valid = false; };
struct Broad {                             // Cd * A of what falls: a part that is always the same, and a round hull across the wind
    double fixed = 0, hull = 0;            // m^2 (Cd included), and m^2 of shadow
    Broad(double f, double h = 0) : fixed(f), hull(h) {}
    double at(double mach) const { return fixed + (hull > 0 ? hull * sideDrag(mach) : 0); }
};
// `weather`: count on the forecast wind.
Impact predictImpact(Vec3 pos, Vec3 vel, double t, double mass, const Broad& drag, double lift = 0, const Weather* weather = nullptr);

// ---- Scenarios ------------------------------------------------------------------

const std::vector<Scenario>& scenarios();
const Scenario* findScenario(const std::string& id);
Scenario randomScenario(uint64_t seed);

}  // namespace salvus
