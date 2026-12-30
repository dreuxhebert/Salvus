// The flight computer: what the five displays show, and what happens when somebody touches
// them or a switch. It reads the flight deck in salvus/panel.hpp and nothing else about the
// condition of the ship, so it can only ever show signs, never what really broke.
#pragma once
#include <deque>
#include <functional>
#include <string>
#include <vector>
#include "director.hpp"
#include "entry.hpp"
#include "room.hpp"
#include "talk.hpp"

namespace salvus {

const char* name(Sheet s);

class Cockpit {
public:
    void load();
    void reset();
    // Once per picture. `watching`: somebody else flies, so the displays follow what they do.
    void update(const Sim& sim, double dt, bool watching);

    // Something under the mouse: a place on a display, a page key or a switch
    struct Spot {
        enum Kind { Nothing, Glass, Key, Knob } kind = Nothing;
        int index = 0;                  // which display or switch
        int key = 0;                    // which page key
        Vector2 at{};                   // on the glass, pixels
        Vec3 where;                     // in the room, for the hand
    };
    Spot aim(Vec3 from, Vec3 way) const;                  // a look from the eyes, room axes
    bool click(Sim& sim, const Spot& s);                  // true if it did something
    std::string hint(const Sim& sim, const Spot& s) const;
    void hover(const Spot& s) { over_ = s; }
    const Spot& hovered() const { return over_; }

    void draw(Hud& hud, const Sim& sim, const Autopilot& pilot, const Player::Guide* guide, Texture2D feed, Texture2D logo);   // onto the shared picture
    bool due(double clock) const { return clock - drawn_ > 0.039 || clock < drawn_; }      // the displays refresh 25 times a second
    void dress(Room& room, const Sim& sim) const;         // switches and lamps as they are now
    bool lit(const Panel& p, int display) const;

    // The small live picture from a camera on the hull, or from the one that looks out of the docking port
    bool wantsFeed(const Sim& sim) const;
    bool showsDocking() const;
    static bool dockingView(const Sim& sim, double blend, View& v);
    Shot feedShot(const Sim& sim) const;

    void open(int display, int half, Sheet s);
    void beside(int display, int half, Sheet s);          // already up in front of the commander? Then there. Otherwise the other half of this display
    // The crew opens a page where it is needed next. Where the hand goes for that
    struct Place { bool known = false, handle = false; Vec3 at, out; };
    Place show(int display, int half, Sheet s);
    const Talk* talk = nullptr;                           // for the radio page

    // Where a hand has to go for something that was done, room axes
    Place placeOf(const Action& a) const;
    // Typing a number: while this is true, the number keys belong to the entry field. '\n' is Enter, 'E' gives up
    bool typing() const { return entry_.typing(); }
    void key(Sim& sim, char k);
    Entry& entry() { return entry_; }
    void hold(Switch s, double seconds);                  // the lever moves when the finger is there
    bool brightLamps = true;
    bool stepAsked = false, escapeAsked = false;          // the pilot's "next step" button was touched; main.cpp takes it from here

private:
    struct Hit { Rectangle area; std::function<void(Sim&)> go; std::string hint; int tag = -1; };      // `tag`: which switch or test it is
    struct Display {
        Sheet sheet[2]{};
        int active = 0, menu = -1;                        // the half the page keys work on; the half that shows the page list
        double since[2]{-10, -10};                        // when somebody else opened it
        double pointed[2]{-10, -10};                      // when a link led there
        double booted = -10;                              // when its power came back
        bool lit = true;
        std::vector<Hit> hits;
    };
    // A procedure somebody is in the middle of: for an alarm, or a duty on the timeline
    struct Running { AlarmId id{}; int duty = 0; int step = 0; std::vector<char> done; double since = 0, opened = 0; };
    struct Drawing;                                       // helpers for one half of a display
    friend struct Drawing;

    void flight(Drawing& d); void orbit(Drawing& d); void engines(Drawing& d); void tanks(Drawing& d); void thrusters(Drawing& d);
    void power(Drawing& d); void cooling(Drawing& d); void cabin(Drawing& d); void shield(Drawing& d); void chutes(Drawing& d);
    void cameras(Drawing& d); void docking(Drawing& d); void burn(Drawing& d); void radio(Drawing& d); void timeline(Drawing& d); void book(Drawing& d); void alarms(Drawing& d); void pages(Drawing& d);

    void flip(Sim& sim, Switch s);                        // guarded ones need a second press
    bool sure(Switch s) const { return armed_ == int(s) && clock_ - armedAt_ < 5; }
    void read(AlarmId id);                                // open its checklist
    void work(int duty);                                  // the same for a duty
    static const Checklist& listOf(const Sim& sim, const Running& r);
    void go(const Sim& sim, int next);                    // this step is done, on to that one
    void follow(const Sim& sim, const Action& a);
    Running* running(AlarmId id);

    std::array<Display, kDisplays> screens_;
    Spot over_;
    double clock_ = 0, drawn_ = -1, liftoff_ = -1;
    int armed_ = -1;
    double armedAt_ = -10;
    std::vector<float> cover_, pressed_;                  // per knob: how far open, seconds since it was pressed
    std::array<double, size_t(Switch::Count)> touched_{};  // when each switch last moved
    std::array<Who, size_t(Switch::Count)> toucher_{};
    std::array<double, size_t(Switch::Count)> held_{};     // until when a lever still shows where it was
    std::vector<Running> books_;
    int book_ = -1;                                       // the checklist on show
    Entry entry_;
    BurnNumbers worked_;                                  // what the typed numbers would do
    double workedAt_ = -10, now_ = 0;                     // now_: mission seconds of the last update
    size_t seen_ = 0;                                     // of the panel's log
    size_t alertsSeen_ = 0;
    Shot feed_ = Shot::BodyDown;
    // The last while of every reading, one point every two seconds
    struct Past { float time; std::array<float, size_t(Read::Count)> value; };
    std::deque<Past> past_;
    // Where the ship was, seen from the station: ahead of it and above it, m. One point every 30 s
    struct Track { double time, ahead, above; };
    std::deque<Track> track_;
    Texture2D map_{};
};

}  // namespace salvus
