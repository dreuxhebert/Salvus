// A trip from Earth orbit to another world. The whole rocket waits in a low orbit, refilled
// by tankers, burns out of it when the planets line up, coasts for days or years, corrects its
// path, and then lands (Moon, Mars) or flies past (the rest).
//
// Gravity of the Sun, all planets and the Moon acts the whole way. Engines, tanks and
// masses are those of the rocket that flies from the base. Nothing here changes Sim.
#pragma once
#include <string>
#include <vector>
#include "salvus/vehicle.hpp"
#include "salvus/worlds.hpp"

namespace salvus {

struct Destination {
    World world;
    const char *id, *title, *summary;
    double closest;             // m above the surface (above the centre for the Sun) on the way past
    double departAfter;         // first date to look for a way there
    double shortest, longest;   // days of travel to consider
    bool landable() const { return info(world).landable; }
};
const std::vector<Destination>& destinations();
const Destination* findDestination(const std::string& id);

enum class Leg { Waiting, Depart, Cruise, Correct, Arrive, Orbit, Lower, Entry, Brake, Land, Down, Past, Lost };
const char* name(Leg l);

struct Hands { double pitch = 0, yaw = 0, roll = 0, throttle = 0; };  // -1..1 and 0..1

// ---- helpers to send out once the ship is down ----------------------------------------------

struct RobotInput { double drive = 0, turn = 0, climb = 0, slide = 0; };   // each -1..1

struct Rover {
    static constexpr double kTrack = 0.95, kBase = 1.05;       // half the width and length between wheels
    Vec3 pos;                   // site frame, on the ground between the wheels
    Quat rot;                   // +Z ahead, +Y up
    Vec3 vel;
    double heading = 0, speed = 0, steer = 0, rolled = 0;
    double wheel[6] = {};       // height of each wheel against the body, left then right, front to back
    bool grounded = true, out = false;
    double battery = 1, travelled = 0;
    int samples = 0;
};
struct Drone {                  // spinning blades on Mars, small gas jets on the Moon where there is no air
    Vec3 pos, vel;
    Quat rot;
    double heading = 0, spin = 0, power = 0, battery = 1;
    bool out = false, flying = false;
};

class Voyage {
public:
    static constexpr double kStep = 0.02;

    explicit Voyage(const Destination& d) { reset(d); }
    void reset(const Destination& d);
    void advance(double seconds);       // any amount: small steps under power, long ones while coasting

    // Flying by hand from the braking burn down, or any time. The crew flies otherwise.
    bool byHand = false;
    Hands stick;
    void sendRobots();                  // once landed
    int driving = 0;                    // 0 nobody, 1 rover, 2 drone: the other one minds itself
    RobotInput input;

    const Destination& destination() const { return *to_; }
    Leg leg() const { return leg_; }
    double time() const { return t_; }              // s since J2000
    double elapsed() const { return t_ - start_; }
    double arrival() const { return arrive_; }
    World centre() const { return centre_; }
    const Body& ship() const { return ship_; }      // pos and vel from the middle of centre()
    const Body& spent() const { return spent_; }    // the booster after it is dropped, same frame
    bool boosterGone() const { return boosterGone_; }
    double altitude() const;                        // above the mean sphere
    double height() const;                          // of the ship's feet above the ground right below, near a site
    Vec3 surfaceVelocity() const;                   // against the turning ground
    double deltaV() const;                          // m/s left in the tanks
    double coasting() const;                        // s until something happens, 0 under power
    double legs() const { return legs_; }           // 0 folded .. 1 out
    double throttle() const { return throttle_; }

    bool hasSite() const { return sited_; }
    // Site frame: origin on the mean sphere at the landing site, x and z level, y up. Turns with the world.
    // Before there is a site, a frame that does not turn stands in for it.
    Quat siteRotation(double t) const;              // site axes -> ecliptic
    Vec3 toSite(const Vec3& pos, double t) const;
    Vec3 fromSite(const Vec3& p, double t) const;
    Vec3 sun() const;                               // towards the Sun, ecliptic, from the ship

    const Rover& rover() const { return rover_; }
    const Drone& drone() const { return drone_; }

    struct Note { double time; std::string text; };
    const std::vector<Note>& notes() const { return notes_; }
    const std::vector<Vec3>& trail() const { return trail_; }   // for the map: from the Sun, or from the Earth on the way to the Moon
    const std::string& verdict() const { return verdict_; }

private:
    void plan();                        // when to go and how to leave
    void placeInOrbit();
    void enter(Leg l) { leg_ = l; since_ = t_; }
    void say(const std::string& s) { notes_.push_back({t_, s}); }
    void step(double h);                // under power or in air
    void coast(double h);
    void pilot(double h);
    void correct();
    void recentre();
    void settle();                      // choose the landing site ahead
    Vec3 followDown(const Vec3& pos, const Vec3& vel, double& t, Vec3& ahead) const;
    void pickSite(const Vec3& pos, const Vec3& vel, double t);
    bool descend(double& throttle, Vec3& nose, double h);
    void turnTo(const Vec3& nose, const Vec3& belly, double h);
    void turnBy(const Vec3& torque, double h);
    double thrustLimit() const;
    double thrustNow() const;
    void burn(double throttle, double h);
    Vec3 airForce(const Vec3& vel, const Quat& rot, const planet::Air& air) const;
    void touch();
    void robots(double h);
    void dropBooster();

    const Destination* to_ = nullptr;
    Leg leg_ = Leg::Waiting;
    double t_ = 0, start_ = 0, since_ = 0, arrive_ = 0, owed_ = 0;
    World centre_ = World::Earth;
    Body ship_, spent_;
    bool boosterGone_ = false, sited_ = false, landingEngines_ = false;
    double throttle_ = 0, legs_ = 0, lastTrail_ = -1e18;
    double wanted_ = 0;                 // energy to leave with, J/kg
    Vec3 plane_;                        // normal of the orbit round the Earth
    bool lined_ = false; int fixes_ = 0;
    Vec3 fix_; double fixLeft_ = 0;     // correction burn: direction, m/s to go
    double burnAt_ = 0, target_ = 0;
    double tgo_ = 0;
    Vec3 third_;                        // pull of the far bodies, refreshed now and then
    double thirdAt_ = -1e18;
    double landedTilt_ = 0;
    Vec3 siteUp_, siteEast_;            // fixed to the turning world
    Rover rover_;
    Drone drone_;
    int waypoint_ = 0, droneGoal_ = 0;
    std::vector<Note> notes_;
    std::vector<Vec3> trail_;
    std::string verdict_;
};

}  // namespace salvus
