// A person at the controls. Turns keys into the simple commands the mixer understands, keeps
// a flight guide next to them, and knows what the next sensible step is. No graphics here,
// so that the tests can fly it.
#pragma once
#include <string>
#include "salvus/autopilot.hpp"

namespace salvus {

// Who makes the decisions. The built-in pilot stands in for the crew. Salvus is the trained
// model, which does not exist yet: the menu shows it but does not let anyone pick it.
enum class Flier { Crew, You, Salvus };
const char* name(Flier f);

// What the hands are doing right now. The first four are held down, -1..1.
struct Stick {
    double pitch = 0;      // 1 tips the nose over, ahead and down; -1 lifts it back up
    double yaw = 0;        // 1 to the right
    double roll = 0;
    double throttle = 0;   // 1 opens it, -1 closes it. On thrusters: push ahead, push back
    double right = 0, up = 0;      // thrusters: slide sideways and up, as the pilot sits
    bool full = false, cut = false;
    bool step = false;     // do the next step
    bool escape = false;
    double pace = 1;       // how much faster than real time the flight runs, so that keys feel the same
};

class Player {
public:
    void reset();                                        // before a new flight
    void take(const Sim& sim);                           // hands on, in the middle of a flight
    // Call once per Sim::step, before it, instead of Autopilot::update.
    void fly(Sim& sim, Autopilot& crew, const Stick& stick);
    bool waiting(const Sim& sim) const;                  // on the pad with the engines cold: the clock can wait

    // For the screen
    struct Guide {
        std::string title, text;                         // what this part of the flight is about
        std::string step;                                // what the step key does now
        bool ready = false;                              // and whether it is time for it
        bool escape = false;                             // the crew would leave now
        std::string warning;
        std::string due;                                 // the next piece of work on the timeline, and when
        bool late = false;                               // it should have been done by now
        bool steer = false;                              // the dial means something
        Vec3 nose, aim;                                  // on the dial: x to the right, y ahead, z out of it. Where the stick holds the nose, where the guide wants it
        double throttle = 0, wanted = 0;                 // 0..1
        double off = 0;                                  // rad between the nose and the guide
        double sink = 0, sinkWanted = -1;                // m/s while landing, wanted < 0 when it does not matter
        // On the way to the station and back
        bool thrusters = false;                          // the throttle keys push with the small jets, not the engines
        bool burn = false;                               // a burn is due or running
        Vec3 left;                                       // m/s it still needs: right, up, ahead of the pilot
        bool near = false;                               // close enough to fly by eye: the next three mean something
        Vec3 away;                                       // m to the place to go to, the same way round
        Vec3 speed;                                      // m/s against the station
        bool facing = false;                             // the nose points roughly at the port
        Vec3 tilt;                                       // then: rad to turn until it is square to the port: pitch up, yaw right, roll clockwise
        double within = 0, slower = 0;                   // what counts as being there
    };
    const Guide& guide() const { return guide_; }
    Stick demo() const;       // the keys a careful person would press now, for recordings and tests
    double throttle() const { return throttle_; }

    static bool trip(const Autopilot& crew) { return crew.phase() >= Phase::Phasing && crew.phase() <= Phase::Departing; }

    bool autosteer = false;   // follow the guide's nose, the person does the rest
    bool safety = true;       // hold the nose out of trouble in thick air and the push under 4 g

private:
    enum class Step { None, Light, Cut, Bottle, Split, Legs, Drogues, Mains, Shelter };
    Step next(const Sim& sim, const Autopilot& crew, Guide& g) const;
    void explain(const Sim& sim, const Autopilot& crew, Guide& g) const;
    void explainTrip(const Sim& sim, const Autopilot& crew, const Body& b, Guide& g) const;
    void act(Sim& sim, Autopilot& crew, Step s);
    Vec3 toDial(const Vec3& direction, const Vec3& nose) const;

    Guide guide_;
    Vec3 aim_{0, 1, 0};              // where the stick holds the nose, inertial
    Vec3 ahead_{1, 0, 0}, right_{0, 0, 1};
    Vec3 up_;                        // on the last step
    Vec3 belly_{0, 0, 1};            // on the way to the station the roll is up to the person too, inertial
    bool trip_ = false, thrusters_ = false;
    bool manual_ = false;            // no step lights the engines or cuts them
    Vec3 hint_;                      // which way the crew would push now. Only for demo()
    double throttle_ = 0, roll_ = 0, turning_ = 0;       // turning_: s the turning keys have been down
    Phase phase_ = Phase::Countdown;
    bool held_ = false;              // the safety limit is holding the nose back
    bool splitting_ = false;         // engines off, waiting to let go of the booster
    double splitAt_ = 0;
    double askedStep_ = -100, askedEscape_ = -100;   // pressed once although it is not time
    bool drogues_ = false, mains_ = false, legs_ = false;
    bool capsuleFree_ = false;
};

}  // namespace salvus
