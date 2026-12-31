// Flies a design from the rocket builder: any number of stages, engines, small thrusters and fins, in all six
// directions, through the wind it was checked against. Nothing decides beforehand how it ends. Every wall is
// compared with what it really carries, and where one gives way the rocket comes apart there.
//
// Separate from Sim, which knows the crew, the cockpit and the station but only one rocket.
#pragma once
#include <string>
#include <vector>
#include "salvus/rocket.hpp"
#include "salvus/sim.hpp"

namespace salvus::rocket {

// The builder's own launch pad, on the beach north of the main one. Ground frame.
constexpr Vec3 kPad{600, 0, -1500};
double mountHeight(const Report& r);       // m from the concrete to the lowest wall: the engine bells hang free below it

class TestFlight {
public:
    static constexpr double kStep = 0.02, kCountdown = 8;

    enum class Phase { Countdown, Climb, Coast, Upper, Falling, Orbit, Lost };
    struct Motor {                         // one engine
        int part = 0;
        Vec3 pos;                          // rocket axes, y above the bottom of the whole rocket
        double throttle = 0, leanX = 0, leanZ = 0;     // rad
        bool on = false, dead = false, fixed = false;
        int side = -1;                     // part number of the lowest part of the branch it sits on, -1: main stack
        Vec3 up{0, 1, 0};                  // where it pushes when it does not lean
    };
    struct Puffer {                        // one small thruster
        int part = 0;
        Vec3 pos, push;                    // rocket axes
        double use = 0;                    // 0..1 of the time it is firing now
    };
    // The copies of the branches come after the main stack in rocket().parts, each as a run of its own that starts again at y = 0
    struct Side {                          // one copy of a branch, still fixed to the rocket
        int branch = 0, first = 0, last = 0, host = 0;               // host: part of the main stack that holds it
        Vec3 foot, up{0, 1, 0}, in;                                   // rocket axes, see Hung::Seat
        bool empty = false;
        double strut = 0;                  // load over what the struts can take
    };
    struct Piece {                         // what still hangs together, a run of parts
        int first = 0, last = 0;           // first is the highest
        std::vector<Motor> motors;
        std::vector<Puffer> jets;
        std::vector<Side> sides;
        Vec3 off;                          // m, x and z: how far beside the middle it balances
        double retro = 0;                  // s left of the small rockets that pull it away
        double fuse = -1;                  // s until its broken tanks go up
        double chute = 0;                  // 0..1 open
        double escape = 0;                 // kg of escape fuel left, burning
        bool home = false;                 // the capsule on its own
        bool ours = false;                 // the one that is being steered
        double limp = 1e9;                 // when the check of its walls last ran
    };
    struct Ending {
        bool over = false, ok = false;
        std::string title, text, crew;     // crew: what became of them, when there are any
        int part = -1;                     // the one to look at
        Fix fix;
        double time = 0;                   // clock
    };

    TestFlight(const Rocket& rocket, const Report& report, uint64_t seed = 1);
    static std::vector<Side> spread(Rocket& r, Report& R);              // puts every copy of every branch behind the main stack, in place
    static std::vector<Motor> engines(const Rocket& r, const Report& R, const Side& s);
    void step();
    void advance(double seconds);

    double time() const { return time_; }              // since the count began
    double clock() const { return time_ - kCountdown; } // T plus
    Phase phase() const { return phase_; }
    int stage() const { return stage_; }                // the one that works now, 0 is the lowest
    const Rocket& rocket() const { return r_; }
    const Report& report() const { return R_; }
    const std::vector<Body>& bodies() const { return bodies_; }         // one for each piece, same order
    const std::vector<Piece>& pieces() const { return pieces_; }
    const std::vector<Event>& events() const { return events_; }
    const Ending& ending() const { return ending_; }
    int steered() const;                                // piece with the working engines or the crew, -1: nothing left
    double fuel(int part) const { return prop_[size_t(part)]; }         // kg in a tank now
    double heat(int part) const { return skin_[size_t(part)]; }         // K
    double strain(int part) const { return strain_[size_t(part)]; }     // load over what the wall can take, 1 breaks it
    double cgOf(const Piece& p) const;                  // y in rocket axes
    double lost() const { return tilt_; }               // rad between where it points and where it should
    Vec3 wind(double altitude) const;                   // m/s, ground directions

private:
    struct Forces { Vec3 push, turn; };
    void weigh(size_t i);
    void guide(size_t i);
    void drive(size_t i);
    void burn(size_t i, double pressure);
    void air(size_t i, const Sky& s, const Vec3& wind);
    void check(size_t i, const Sky& s);
    void split(size_t i, int part, const char* why);
    void blow(size_t i);
    void drop(size_t i);
    void leave(size_t i, const char* why);             // the capsule gets away
    void ground(size_t i);
    void nothing();                                    // why it only stands there
    void end(bool ok, std::string title, std::string text, int part = -1, Fix fix = {});
    void say(EventType type, const Vec3& pos, const Vec3& vel, std::string text, double size = 0);
    void sayAt(EventType type, size_t i, double y, std::string text, double size = 0);
    void light(size_t i);
    double tank(const Piece& p, int stage, Fluid f) const;
    double take(const Piece& p, int stage, Fluid f, double kg);
    bool feeds(const Piece& p, Fluid fuel, double ox, double kg, bool really);         // the core drinks from branches that may feed it
    double run(int first, int last, Fluid f) const;                                     // kg of one liquid in a run of parts
    void drain(int first, int last, Fluid f, double kg);
    double sideMass(const Side& s, double* y = nullptr) const;                          // kg, and where it balances along its own axis
    void release(size_t i, size_t side, const char* why, bool torn);
    void beside(size_t i, const Sky& s);                                                // drops what is empty, tears off what is too weak
    Vec3 middle(size_t i) const;                                                        // balance point in rocket axes
    double massOf(int part) const;
    double middleOf(int part) const;                   // its centre of mass, y in rocket axes
    int addPiece(int first, int last, size_t from, double dv);

    Rocket r_;
    Report R_;
    double time_ = 0;
    Phase phase_ = Phase::Countdown;
    int stage_ = 0;
    int main_ = 0;                                     // parts in the main stack
    std::vector<double> prop_, jetFuel_, skin_, strain_;
    std::vector<Body> bodies_;
    std::vector<Piece> pieces_;
    std::vector<Event> events_;
    std::vector<Forces> loads_;                        // air on each part, body axes, this step
    std::vector<Vec3> flow_;
    Forces sum_, air_;                                 // for the piece at hand
    Ending ending_;
    Rng rng_;
    std::array<double, 5> gusts_{};                    // m up
    Vec3 blow_;                                        // which way the wind goes
    Vec3 aim_{0, 1, 0};                                // inertial, where to point
    double torch_ = 0;                                 // s that engines have been firing into a part of their own rocket
    bool able_ = false;                                // the first stage has engines and what they burn
    double want_ = 0;                                  // 0..1 of all engines
    double tilt_ = 0, wait_ = 0, sitting_ = 0, spent_ = 0;
    Vec3 nudge_;                                       // turning force that is not ours, felt and smoothed
    Vec3 steered_;                                     // turning force we ask for
    std::vector<int> order_;                           // engines of the stage, the first to be shut down first
    int shut_ = 0;
    bool kicked_ = false, lit_ = false, apart_ = false;
    int next_ = 1;
};

}  // namespace salvus::rocket
