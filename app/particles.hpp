// Smoke, fire, sparks and wreckage. Purely for show: nothing here feeds back into the sim.
#pragma once
#include <vector>
#include "renderer.hpp"
#include "salvus/sim.hpp"

namespace salvus {

struct Particle {
    Vec3 pos, vel;             // ground frame
    float age = 0, life = 1;
    float size0 = 1, size1 = 2;
    float alpha = 1, heat = 0, seed = 0;
    float drag = 0.5f, rise = 0;
    float shade = 0.9f;
};
struct Wreck {
    Vec3 pos, vel, axis;
    float spin = 0, angle = 0, size = 1, age = 0, smoke = 0;
    bool rock = false;
};

class Particles {
public:
    void clear() { list_.clear(); wrecks_.clear(); }
    void update(double dt);
    void follow(const Sim& sim, double dt);     // smoke from engines, fires, leaks and entry
    void burst(const Event& e);                 // explosions, hits, splashes
    void collect(Frame& frame, const Mesh* panel, const Mesh* rock) const;

private:
    void add(const Particle& p) { if (list_.size() < 9000) list_.push_back(p); }
    float random(double a, double b) { return float(rng_.range(a, b)); }
    Rng rng_{99};
    std::vector<Particle> list_;
    std::vector<Wreck> wrecks_;
};

}  // namespace salvus
