// The camera crew: a camera to move around the rocket, cameras bolted to it, two on the
// ground, and an automatic view that cuts between shots like a film.
#pragma once
#include "salvus/autopilot.hpp"
#include "scene.hpp"

namespace salvus {

enum class Shot {
    Auto, Orbit,
    BodyDown, BodyUp, Engines, Staging, Flap,             // bolted to the hull
    Tracking, Pad,                                        // on the ground
    Chase, Lagoon, Ignition, Tower, Flyby, Blast,         // only the automatic view uses these
    Free, Cabin, Seat, Count                              // Cabin: a camera on the wall. Seat: through the eyes of one of the crew
};
const char* name(Shot s);
constexpr bool onHull(Shot s) { return s >= Shot::BodyDown && s <= Shot::Flap; }

// The views a person can pick, in the order of their keys. The help and the list on screen come from here.
struct ViewKey { char key; Shot shot; const char* id; const char* about; };
extern const std::vector<ViewKey> kViews;
const ViewKey* findView(Shot s);

class Director {
public:
    static const char* label(Shot s, const Sim& sim);     // the same as name(), except near the station
    void reset();
    void update(const Sim& sim, const Autopilot& pilot, double blend, double realDt, double shake);
    // Switch views. Picking the view you are already on puts it back the way it started.
    void pick(Shot s);
    // The mouse works in every view: it goes round the rocket, or turns a fixed camera on its mount.
    void orbitBy(double dx, double dy);
    void zoomBy(double f);
    void slideBy(double part);          // look higher or lower along the rocket, in rocket lengths
    void settle() { ease(1e3); }        // be there at once instead of easing
    void fly(const Vec3& move, double dt);   // free camera: move in view directions, metres per second
    void toggleSubject() { followed_ = subjectIsCapsule_ ? Follow::Ship : Follow::Capsule; }
    const View& view() const { return view_; }
    Shot shot = Shot::Orbit;
    Vec3 sun{0, 1, 0};                  // ground frame; picks the good side to film from
    Shot current() const { return current_; }
    bool cut() const { return cut_; }   // the camera jumped to another place this frame
    double sincePick() const { return clock_ - pickedAt_; }
    double noise() const { return noise_; }   // static on the picture of a hull camera, 0..1
    bool signalLost() const { return clock_ < lostUntil_; }
    static bool hullView(Shot s, const Sim& sim, double blend, View& v);   // straight from a camera on the hull; false when it is gone
    bool followsCapsule() const { return subjectIsCapsule_; }

private:
    enum class Follow { WhoeverMatters, Ship, Capsule };
    struct Mount { const Body* body = nullptr; ModuleKind part = ModuleKind::Ship; Vec3 pos, look, up; double fov = 70, lamp = 0; };
    static bool mount(Shot s, const Sim& sim, Mount& m);
    static bool crewMatters(const Sim& sim, const Autopilot& pilot);
    Shot choose(const Sim& sim, const Autopilot& pilot);
    Shot chooseTrip(const Sim& sim, const Autopilot& pilot) const;
    static double toStation(const Sim& sim);
    static constexpr double kThere = 6000;    // m from the station: the ground cameras stand on it instead
    void takeOver();                    // leave the automatic view for the third-person one, from where the camera is
    void turn(View& v) const;           // apply the person's turn and zoom to a fixed camera
    void ease(double dt);

    View view_;
    Shot current_ = Shot::Count;
    double cutTime_ = -100, clock_ = 0, pickedAt_ = 0;
    bool cut_ = false;
    int subjectId_ = -1;
    bool subjectIsCapsule_ = false;
    Follow followed_ = Follow::WhoeverMatters;

    // Third person. The goals follow the mouse, the camera eases after them.
    static constexpr double kYaw = 2.75, kPitch = 0.10, kDistance = 78;
    double yaw_ = kYaw, pitch_ = kPitch, distance_ = kDistance, slide_ = 0;
    double yawGoal_ = kYaw, pitchGoal_ = kPitch, distanceGoal_ = kDistance, slideGoal_ = 0;
    Vec3 north_{0, 0, -1};              // a compass carried along with the rocket, so the view never swings by itself
    double size_ = 0;                   // how far out to stand for this vehicle, eased when it splits
    double lift_ = 0;                   // looking above the capsule, at its parachutes
    double length_ = 0;                 // of the subject on the last frame
    Vec3 shift_;                        // left over from the last subject, fades out
    bool adopt_ = false;                // work out yaw, pitch and distance from the picture on screen

    // Fixed cameras: how far the person has turned them on their mounts
    double turnX_ = 0, turnY_ = 0, zoom_ = 1, turnXGoal_ = 0, turnYGoal_ = 0, zoomGoal_ = 1;
    int mountBody_ = -1;
    double lostUntil_ = -1, noise_ = 0;

    // Sliding from one camera to the next
    struct Local { double angle = 0, y = 0, logR = 0; };   // round the axis of the subject
    static Local toLocal(const Vec3& v);
    static Vec3 fromLocal(const Local& l);
    Local here_, from_;
    Quat fromLook_;
    double fromFov_ = 45, glide_ = 1;

    // Automatic view
    double autoYaw_ = 0.9, autoPitch_ = 0.12;
    Vec3 blastAt_;                      // an explosion worth turning to look at
    Vec3 station_;                      // where the tracking camera stands
    int aimedAt_ = -1;                  // 0 while lined up on an incoming rock
    Vec3 hitSide_{0, 0, 1};
    int cuts_ = 0;
    bool entry_ = false;                // lined up side-on for re-entry
    double aim_ = 0;                    // how far the chase camera looks towards the exhaust

    Vec3 freeAt_, subject_;             // free camera: where it is, relative to the subject if it rides along
    double freeYaw_ = 0, freePitch_ = 0, freeFov_ = 50;
    bool rides_ = false;
};

}  // namespace salvus
