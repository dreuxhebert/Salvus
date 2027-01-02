// Watch the AI learn: every landing it tried from one save of its training, all at once, then the next save.
// train/watch_all.py writes the file. Nothing is simulated here, the rockets follow what was recorded.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "hud.hpp"
#include "particles.hpp"
#include "scene.hpp"

namespace salvus {

class Attempts {
public:
    enum class Eye { Around, Ground, Ride, Count };
    struct Pose {                              // same order as pictureOf in core/src/python.cpp
        float pos[3], vel[3], rot[4], engines[9], bell[2], fins[4], legs, state, fire, cg, fuel;
    };
    struct End { float time, score, landed, off, down; };
    struct Round {
        double decisions = 0, flown = 0, seconds = 0;
        int moments = 0;
        std::vector<End> ends;                 // one for each rocket
        std::vector<Pose> poses;               // moments x rockets
        int landed = 0;
        double last = 0;                       // s, when the last one is down
    };

    bool load(const std::string& path, std::string& error);
    void open() { on_ = true; go(0); }
    void close() { on_ = false; }
    bool on() const { return on_; }
    void restart() { go(0); }
    void pass(double dt);
    void keys(const std::function<bool(int)>& hit);
    void click(Vector2 at, const Hud& hud);
    void look(double dx, double dy) { yaw_ -= dx; pitch_ = clamp(pitch_ + dy, -0.1, 1.5); }
    void zoom(double f) { zoom_ = clamp(zoom_ * f, 0.15, 6); }
    void build(Scene& scene, double dt, Frame& f);
    void draw(Hud& hud, bool words);           // paths, and with `words` the numbers too
    Seen seen() const;
    double speed() const { return speed_; }
    bool paused() const { return paused_; }
    int number() const { return number_; }     // counts up with every round
    double length() const;                     // s, all rounds together
    const std::vector<Round>& rounds() const { return rounds_; }
    Body at(const Round& r, int rocket, double time) const;     // ground frame around the pad, for tests too
    Eye eye = Eye::Around;

private:
    void go(int round);
    void place();
    Vec3 where(int rocket, double time) const;
    Rectangle bar(int i, const Hud& hud) const;
    const Round& now() const { return rounds_[size_t(round_)]; }

    std::vector<Round> rounds_;
    int rockets_ = 0, round_ = 0, number_ = 0, best_ = 0;
    float gap_ = 0.2f;
    Body model_;
    std::vector<Body> bodies_;                 // of this moment, in the axes of the sim
    std::vector<Vec3> spots_;                  // the same places in the ground frame
    std::vector<double> legs_;
    std::vector<bool> over_;
    std::vector<Event> events_;
    std::vector<Body> near_;                   // the ones whose smoke is drawn
    Particles smoke_, blasts_;
    Mesh far_{}, fin_{};                       // a rocket with few corners, for the distance
    bool on_ = false, paused_ = false;
    double time_ = 0, clock_ = 0, speed_ = 1, blast_ = 0;
    Vec3 blastAt_, focus_;
    double size_ = 200, yaw_ = 2.5, pitch_ = 0.16, zoom_ = 1;
    bool cut_ = true;
    View view_;
};

}  // namespace salvus
