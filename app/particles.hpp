// Smoke, fire, sparks and wreckage. Purely for show: nothing here feeds back into the sim.
#pragma once
#include <vector>
#include "renderer.hpp"
#include "seen.hpp"

namespace salvus {

struct Particle {
    Vec3 pos, vel;             // ground frame
    float age = 0, life = 1;
    float size0 = 1, size1 = 2;
    float alpha = 1, heat = 0, seed = 0;
    float drag = 0.5f, rise = 0;
    float shade = 0.9f, clean = 1;   // brightness; 1 = white, 0 = brown
    float cool = 0;            // seconds for the glow to die; 0 = a bit under half its life
    float swirl = 0;           // how much the air stirs it, m/s^2
    bool spark = false;        // a hot streak that falls, instead of a puff
    Vec3 carry;                // spark only: streaks are drawn relative to this velocity
};
struct Wreck {
    Vec3 pos, vel, axis;
    float spin = 0, angle = 0, size = 1, age = 0, smoke = 0;
    bool rock = false, tile = false;
};

class Particles {
public:
    void clear() { list_.clear(); wrecks_.clear(); }
    void update(double dt);
    void follow(const Seen& flight, double dt); // smoke from engines, fires, leaks and entry
    void follow(const Sim& sim, double dt);     // the same, and what only that simulation has
    void burst(const Event& e, double share = 1);     // explosions, hits, splashes. `share`: fewer pieces that are sooner gone, for many at once
    void shed(const Vec3& pos, const Vec3& vel, const Vec3& out, double spread, int count);   // heat shield tiles coming off
    // `lag`: seconds to step back, since vehicles are drawn between two sim steps
    void collect(Frame& frame, double lag, const Mesh* panel, const Mesh* rock, const Mesh* tile) const;

private:
    void add(const Particle& p) { if (list_.size() < 14000) list_.push_back(p); }
    float random(double a, double b) { return float(rng_.range(a, b)); }
    Rng rng_{99};
    double clock_ = 0;
    std::vector<Particle> list_;
    std::vector<Wreck> wrecks_;
};

}  // namespace salvus
