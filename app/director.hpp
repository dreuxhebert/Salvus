// The camera crew.
#pragma once
#include "salvus/autopilot.hpp"
#include "scene.hpp"

namespace salvus {

enum class Shot { Auto, Tracking, Chase, Onboard, Pad, Wide, Count };
const char* name(Shot s);

class Director {
public:
    void reset();
    void update(const Sim& sim, const Autopilot& pilot, double blend, double realDt, double shake);
    void orbitBy(double dx, double dy) { yaw_ -= dx; pitch_ = clamp(pitch_ + dy, -1.45, 1.45); }
    void zoomBy(double f) { distance_ = clamp(distance_ * f, 12, 4000); }
    void toggleSubject() { followCapsule_ = !followCapsule_; }
    const View& view() const { return view_; }
    Shot shot = Shot::Auto;
    Shot current() const { return current_; }

private:
    Shot choose(const Sim& sim, const Autopilot& pilot);
    View view_;
    Shot current_ = Shot::Pad;
    double yaw_ = 0.9, pitch_ = 0.12, distance_ = 78;
    double cutTime_ = -100, clock_ = 0, lastCapsuleSplit_ = -1;
    bool followCapsule_ = false, autoCapsule_ = false;
    Vec3 station_;            // where the tracking camera stands
    int subjectId_ = -1;
    int aimedAt_ = -1;        // 0 while lined up on an incoming rock
    Vec3 hitSide_{0, 0, 1};
};

}  // namespace salvus
