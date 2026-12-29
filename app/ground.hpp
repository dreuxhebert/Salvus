// The ground at a landing site, for the graphics card: height maps baked from the same
// function the ship lands on, and the marks that wheels leave in the dust.
#pragma once
#include <future>
#include <vector>
#include "salvus/worlds.hpp"

namespace salvus {

class Ground {
public:
    ~Ground();
    void begin(World w);                 // starts working in the background
    void end();
    bool ready();                        // true once it can be drawn. Moves finished work to the card
    void finish();                       // wait for it
    void look(const Vec3& at);           // keep the finest map around this place
    void mark(const Vec3& at, double radius);   // press the dust down here
    unsigned int terrain() const { return ready_ ? atlas_ : 0; }
    unsigned int tracks() const { return tracks_; }
    Vec3 focus() const { return focus_; }
    Vec3 tracksAt() const { return tracksAt_; }
    double top() const { return top_; }
    double low() const { return low_; }

private:
    static constexpr int kSize = 1024;
    struct Bake { std::vector<float> level[4]; Vec3 focus; double top = -1e9, low = 1e9; };
    static std::vector<float> heights(World w, double middleX, double middleZ, double edge, double finest);
    void put(int level, const std::vector<float>& h);
    void paint(const Vec3& at, double radius);

    World world_ = World::Count;
    std::future<Bake> all_;
    std::future<Bake> fine_;
    unsigned int atlas_ = 0, tracks_ = 0;
    bool ready_ = false, dirty_ = false;
    double top_ = 0, low_ = 0;
    Vec3 focus_, tracksAt_, lastMark_;
    struct Mark { Vec3 at; double radius; };
    std::vector<Mark> marks_;
    std::vector<unsigned char> dust_;
};

}  // namespace salvus
