// Works out what can be heard, and how, from the state of a flight and where the listener is.
// Sound outside takes time to arrive, loses its high notes on the way and does not exist in
// space. Inside the rocket it comes through the structure instead.
#pragma once
#include <deque>
#include <map>
#include "seen.hpp"
#include "salvus/autopilot.hpp"
#include "synth.hpp"

namespace salvus {

struct Listener {
    Vec3 pos, forward{0, 0, -1}, up{0, 1, 0};   // ground frame
    bool onHull = false, inCabin = false;       // else in the open
};

class Soundscape {
public:
    explicit Soundscape(Synth& synth) : synth_(&synth) {}
    void reset();                    // a new flight
    // Once per picture. `warp` is flight seconds per real second, `dt` real seconds.
    void update(const Seen& flight, const Listener& ear, double warp, double dt);
    void update(const Sim& sim, const Autopilot&, const Listener& ear, double warp, double dt) { update(Seen::of(sim), ear, warp, dt); }
    void lock(int step);                            // a part of the builder's rocket snaps on. Steps climb a friendly scale
    void waiting(const Listener& ear, double dt);   // behind the main menu: the base at rest
    // A line that somebody starts to say, and how well it can be heard from here: in the cabin everything, outside the radio only
    void say(Synth::Speech s) { synth_->speak(std::move(s)); }
    void setVoice(float loud, float hiss) { mix_.voice = loud; mix_.hiss = hiss; }
    void setPaused(bool p) { mix_.paused = p; synth_->set(mix_); }
    void setVolume(float v) { mix_.volume = v; synth_->set(mix_); }
    const Mix& mix() const { return mix_; }

    // How late a sound from this far away arrives. True up to 3 s, then squeezed: nobody
    // watching a film waits half a minute for a bang.
    static double delay(double metres);

private:
    struct Moment { double time; Vec3 pos; double push; };             // one look at an engine cluster
    struct Track { std::deque<Moment> past; double heardAt = -1; double pitch = 1; bool flying = false, fast = false; };
    struct Pending { Event event; int body = -1; bool own = false, boom = false; };
    struct Heard { double gain = 0, cutoff = 18000, pan = 0; };

    Heard throughAir(const Vec3& from, const Listener& ear, double reach) const;
    void engines(const Seen& flight, const Listener& ear, const Body* own, double dt);
    void events(const Seen& flight, const Listener& ear, const Body* own);
    void play(const Pending& p, const Listener& ear);
    void surroundings(const Seen& flight, const Listener& ear, const Body* own, double dt);
    void warnings(const Seen& flight, const Listener& ear, const Body* crew);
    void place(const Listener& ear);

    Synth* synth_;
    Mix mix_;
    Rng rng_{77};
    std::map<int, Track> tracks_;             // by body id
    std::vector<Pending> pending_;
    size_t seen_ = 0;
    double now_ = 0, last_ = -1;              // flight time
    double warp_ = 1, clock_ = 0;             // clock_: real seconds
    Vec3 lastEar_;
    bool cut_ = true;                         // the view has just jumped
    double hurry_ = 0;                        // 0 at normal speed, 1 in fast forward
    double alarmed_ = -1, rescue_ = -1;       // clock_ when the base siren started, and the rescue crews
    Vec3 rescueAt_;
    Alarm lastAlarm_ = Alarm::None;
    double jolt_ = -1;                 // the last knock that was heard
    double alarmSince_ = -100;
    double nextCreak_ = 0, nextTool_ = 3;
};

}  // namespace salvus
