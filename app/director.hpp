// The camera crew.
#pragma once
#include "salvus/autopilot.hpp"
#include "scene.hpp"

namespace salvus {

enum class Shot { Auto, Tracking, Chase, Onboard, Pad, Wide, Lagoon, Ignition, Tower, Flyby, Free, Blast, Cabin, Count };
const char* name(Shot s);

class Director {
public:
    void reset();
    void update(const Sim& sim, const Autopilot& pilot, double blend, double realDt, double shake);
    void orbitBy(double dx, double dy);
    void zoomBy(double f) { distance_ = clamp(distance_ * f, 12, 4000); }
    // Free camera: move in view directions, metres per second
    void fly(const Vec3& move, double dt);
    void toggleSubject() { followCapsule_ = !followCapsule_; }
    const View& view() const { return view_; }
    Shot shot = Shot::Auto;
    Vec3 sun{0, 1, 0};        // ground frame; picks the good side to film from
    Shot current() const { return current_; }

private:
    Shot choose(const Sim& sim, const Autopilot& pilot);
    View view_;
    Shot current_ = Shot::Pad;
    double yaw_ = 0.9, pitch_ = 0.12, distance_ = 78;
    double cutTime_ = -100, clock_ = 0, lastCapsuleSplit_ = -1;
    bool followCapsule_ = false, autoCapsule_ = false;
    Vec3 blastAt_;            // an explosion worth turning to look at
    Vec3 station_;            // where the tracking camera stands
    int subjectId_ = -1;
    int aimedAt_ = -1;        // 0 while lined up on an incoming rock
    Vec3 hitSide_{0, 0, 1};
    int cuts_ = 0;
    bool entry_ = false;      // lined up side-on for re-entry
    Vec3 freeAt_, subject_;   // free camera: where it is, relative to the subject if it rides along
    double freeYaw_ = 0, freePitch_ = 0;
    bool rides_ = false;
    double aim_ = 0;          // how far the chase camera looks towards the exhaust
};

}  // namespace salvus
