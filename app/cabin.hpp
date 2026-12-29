// Inside the capsule: the room, its displays, and four people who watch the gauges, talk
// it over and carry out what is decided. It only shows what the sim and the pilot say;
// nothing here changes the flight.
#pragma once
#include <deque>
#include <memory>
#include <string>
#include "crew.hpp"
#include "hud.hpp"

namespace salvus {

// Who makes the decisions. The built-in pilot stands in for the crew. When the trained
// model flies, set Salvus: the crew sits back, and the displays and voices say so.
enum class InCharge { Crew, Salvus };

class Cabin {
public:
    enum Speaker { Commander, Pilot, Engineer, Specialist, Salvus };
    struct Line { Speaker who; std::string text; double start, end; };   // seconds on the cabin's own clock

    void load(Texture2D logo);
    void reset();
    // Call once per picture, also while another camera is on, so the crew never misses anything.
    void update(const Sim& sim, const Autopilot& pilot, double dt);
    bool available(const Sim& sim) const;          // there is still a cabin to look into

    void nextAngle();
    const char* angleName() const;
    void look(double dx, double dy);               // drag, in radians
    void zoom(double f) { zoom_ = clamp(zoom_ * f, 0.45, 1.25); }
    View view(const Sim& sim, double blend) const;

    void drawScreens(Hud& hud, const Sim& sim, const Autopilot& pilot);   // before the picture is drawn
    void build(const Sim& sim, double blend, Frame& f) const;             // after Scene::build
    void drawTalk(Hud& hud) const;                                        // subtitles and who is in charge
    const Line* speaking() const;                                         // null while it is quiet

    InCharge inCharge = InCharge::Crew;

private:
    enum Control { FireBottle, SplitStage, Chutes, Burn, Escape, kControls };
    void loadRoom();
    void listen(const Sim& sim, const Autopilot& pilot);                  // what is worth saying
    void act(const Sim& sim, const Autopilot& pilot, double dt);          // who does what
    void say(Speaker who, const std::string& text, int weight = 1);
    void press(Control c);
    Pose pose(const Sim& sim, double blend) const;
    Vec3 controlAt(Control c) const;

    CrewModels people_;
    Person crew_[CrewModels::kPeople];
    Mesh room_{}, panes_{}, button_{}, handle_{}, toy_{}, thread_{}, labels_{};
    RenderTexture2D screens_{};
    Texture2D logo_{};

    double clock_ = 0, lastTime_ = -1;
    std::deque<Line> lines_;
    double glow_[kControls]{};       // how brightly a control is lit after use
    double pressedAt_[kControls]{};  // cabin clock, or long ago
    double alarm_ = 0, lamps_ = 1, plasma_ = 0, rattle_ = 0;
    Vec3 weight_{0, -1, 0};          // which way things fall in the room, g
    Vec3 toyAt_, toySpeed_;
    Quat toyTurn_;
    double toySpin_ = 0;

    // What has been noticed so far, so that it is said once
    struct Known {
        size_t events = 0;
        bool emergency = false, leak = false, fire = false, purged = false, thin = false, booster = true, weak = false;
        bool orbit = false, plasma = false, air = false, landed = false, thinking = false, burning = false;
        int lost = 0;
        double decision = -1;
        CapsulePhase capsule = CapsulePhase::Attached;
    } known_;

    int angle_ = 0;
    double yaw_ = 0, pitch_ = 0, zoom_ = 1;
};

}  // namespace salvus
