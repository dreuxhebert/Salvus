// Shows a Voyage: cameras, the other worlds, dust, the rover and drone, and the words and
// map on the screen. main.cpp hands over to it while a trip is on.
#pragma once
#include <functional>
#include "ground.hpp"
#include "hud.hpp"
#include "salvus/voyage.hpp"
#include "scene.hpp"

namespace salvus {

class VoyageView {
public:
    enum class Eye { Third, Down, Up, Ground, Rover, Drone, Auto, Count };

    void load();
    void start(const Destination& d);
    void stop();
    bool on() const { return on_; }
    Voyage& voyage() { return trip_; }
    void pass(double dt);                                   // real seconds
    void keys(const std::function<bool(int)>& hit, bool byHand, double dt);
    void look(double dx, double dy) { yaw_ -= dx; pitch_ = clamp(pitch_ + dy, -1.45, 1.5); turned_ = 0; }
    void zoom(double f) { zoom_ = clamp(zoom_ * f, 0.12, 14); }
    void runTo(Leg l, double after);                        // for recordings: run ahead to a part of the trip
    void build(Scene& scene, double dt, Frame& f);
    void draw(Hud& hud, bool byHand, bool paused);
    double warp() const { return warp_; }
    double shake() const { return shake_; }
    Eye eye = Eye::Auto;

private:
    struct Grain { Vec3 pos, vel; double size, grow, age, life, alpha, shade; };
    double autoWarp() const;
    Eye current() const;
    void dust(double dt);
    void place(double dt);
    void robots(Frame& f);
    void map(Hud& hud) const;
    void puff(const Vec3& at, const Vec3& vel, double size, double grow, double life, double alpha);

    Voyage trip_{destinations()[0]};
    Ground ground_;
    Mesh roverBody_{}, wheel_{}, mast_{}, droneBody_{}, blade_{}, jetDrone_{}, stones_[3]{};
    bool on_ = false, fast_ = false, handing_ = false;
    double warp_ = 1, faster_ = 1, clock_ = 0;
    double yaw_ = 0.7, pitch_ = 0.16, zoom_ = 1, turned_ = 0, shake_ = 0, blown_ = 0, spill_ = 0;
    View view_;
    Vec3 camera_;
    bool jump_ = true;
    Eye last_ = Eye::Count;
    World subject_ = World::Count;
    std::vector<Grain> grains_;
    Vec3 lastTrack_;
    Rng rng_{5};
};

}  // namespace salvus
