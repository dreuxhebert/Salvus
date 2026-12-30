// Turns the state of a Sim into things for the Renderer to draw.
#pragma once
#include <map>
#include "models.hpp"
#include "particles.hpp"
#include "renderer.hpp"
#include "salvus/sim.hpp"

namespace salvus {

enum class Daylight { Morning, Noon, Sunset, Twilight, Count };
const char* name(Daylight d);

struct Pose { Vec3 pos; Quat rot; };   // ground frame

class Scene {
public:
    void load() { models_.load(); }
    void reset();
    void afterStep(const Sim& sim, double dt);     // call after every Sim::step
    void idle(const Sim& sim, double dt);          // instead of afterStep while the sim is not running
    // `blend` 0..1 slides between the last two sim steps, so motion is smooth at any frame rate.
    void build(const Sim& sim, double blend, const View& view, Frame& frame);
    // Ground, plants and buildings of the launch sites, and the sun. `f.time` has to be set. Which pad: `f.base`
    void place(const View& view, Frame& f);
    static Pose poseOf(const Sim& sim, const Body& b, double blend);
    static Pose stationPose(const Sim& sim, double blend);    // there has to be one
    static Vec3 sunDirection(double time, Daylight d);   // ground frame
    // One vehicle somewhere else than at the Earth base. `pressure` is a share of sea level's.
    void show(const Body& b, const Pose& pose, double pressure, double legs, const Vec3& wind, Frame& f) { legs_ = legs; drawBody(b, pose, pressure, 400, wind, f); }
    const Models& models() const { return models_; }
    Daylight daylight = Daylight::Morning;
    double shake() const { return shake_; }
    bool insideCapsule = false;       // the camera is in there: leave the hull out

private:
    struct Scar { Vector4 v; };
    void watchShield(const Sim& sim, size_t firstEvent);
    void addBody(const Sim& sim, const Body& b, double blend, Frame& f);
    void addStation(const Sim& sim, double blend, const View& view, Frame& f);
    void drawBody(const Body& b, const Pose& pose, double pressure, double time, const Vec3& wind, Frame& f);

    Models models_;
    Particles particles_;
    std::map<std::pair<int, int>, std::vector<Vector4>> scars_;  // by ModuleKind, separate body ids share a kind
    std::vector<Vector4> gaps_;       // missing tiles on the ship
    double shield_ = 1;               // of the ship, on the last step
    size_t seen_ = 0;
    double waited_ = 0;       // seconds spent idle: keeps clouds and water moving, and in step afterwards
    double flash_ = 0, shake_ = 0, legs_ = 0, arm_ = 0;
    double cover_ = 0;        // the cap over the docking ring: 0 shut, 1 folded back
    double ring_ = 0;         // how far the docking ring reaches out, 0..1
    Vec3 blastPos_;
    double blastPower_ = 0;
};

}  // namespace salvus
