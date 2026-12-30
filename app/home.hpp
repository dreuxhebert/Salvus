// The launch site before a mission, as seen behind the main menu: ground crew at work
// around the rocket. Only for show, and gone once a mission starts.
#pragma once
#include <string>
#include <vector>
#include "models.hpp"
#include "renderer.hpp"

namespace salvus {

class HomeScene {
public:
    void load();
    void update(double dt) { clock_ += dt; }
    void build(Frame& frame) const;      // adds the crew and their gear
    View view() const;                   // slow drift in front of the pad

    enum class Job { Walk, Tablet, Talk, Point, Weld, Guide, Lean };
    struct Worker {
        Job job;
        Vec3 at;                         // ground frame, metres
        double facing = 0;               // degrees, 0 looks south (+Z), 90 looks east (+X)
        int look = 0;                    // which clothes
        std::vector<Vec3> path{};          // Walk: closed loop of corners
        double speed = 1.35, offset = 0;
    };
    // The same people somewhere else, for other sets. `at` moves them all
    void people(const std::vector<Worker>& crew, double clock, const Vec3& at, Frame& f) const { for (const Worker& w : crew) addWorker(w, clock, at, f); }
    void forklift(const Vec3& at, double yaw, Frame& f) const;
    const Mesh& body(int look) const { return body_[look % kLooks]; }

private:
    // Joint angles in radians; positive swings a limb forward
    struct Pose { double hip[2]{}, knee[2]{}, shoulder[2]{}, spread[2]{0.10, 0.10}, elbow[2]{0.15, 0.15}, lean = 0, drop = 0; };
    static constexpr int kLooks = 4;

    void addWorker(const Worker& w, double clock, const Vec3& shift, Frame& f) const;
    void addForklift(Frame& f) const;

    std::vector<Worker> crew_;
    Mesh body_[kLooks]{}, thigh_[2]{}, shin_[2]{}, upperArm_[2]{}, forearm_[2]{};   // limbs: white suit, black suit
    Mesh tablet_{}, wand_{}, gear_{}, forklift_{};
    double clock_ = 0;
};

}  // namespace salvus
