// Inside the capsule: four people who watch the gauges, talk it over and carry out what is
// decided, and the eyes to look through: cameras on the wall, or any of the four seats.
// The room itself is in room.cpp, the displays and switches are in cockpit.cpp.
#pragma once
#include <array>
#include <deque>
#include <string>
#include "cockpit.hpp"

namespace salvus {

class Cabin {
public:
    enum Speaker { Commander, Pilot, Engineer, Specialist, Salvus };
    struct Line { Speaker who; std::string text; double start, end; };   // seconds on the cabin's own clock

    void load(Texture2D logo);
    void reset();
    // Call once per picture, also while another camera is on, so the crew never misses anything.
    void update(const Sim& sim, const Autopilot& pilot, double dt);
    bool available(const Sim& sim) const;          // there is still a cabin to look into

    // Cameras on the wall, or through the eyes of whoever sits in `seat()`
    void sit(bool on) { sitting_ = on; }
    bool sitting() const { return sitting_; }
    void nextAngle();                              // the next camera, or the next seat
    void takeSeat(int who);
    int seat() const { return seat_; }
    const char* angleName() const;
    void look(double dx, double dy);               // drag, in radians
    void zoom(double f);
    void lean(const Cockpit::Spot& s);             // closer to a display or the switches, and back
    void leanBack() { closer_ = -1; }
    bool leaning() const { return closer_ >= 0; }
    View view(const Sim& sim, double blend) const;

    // The mouse, in the seat. `x`, `y`: 0..1 from the top left corner of a picture this wide for its height
    Cockpit::Spot aim(double x, double y, double aspect) const;
    bool click(Sim& sim, const Cockpit::Spot& s);
    Cockpit cockpit;

    void drawScreens(Hud& hud, const Sim& sim, const Autopilot& pilot, const Player::Guide* guide, Texture2D feed);   // before the picture is drawn
    void build(const Sim& sim, double blend, Frame& f);                   // after Scene::build
    void drawTalk(Hud& hud) const;                                        // subtitles
    void drawSeat(Hud& hud, const Sim& sim, Vector2 mouse, bool pointer) const;   // whose eyes these are, and what is under the mouse
    const Line* speaking() const;                                         // null while it is quiet

    Flier inCharge = Flier::Crew;     // whose decisions the crew, the voices and the displays show

private:
    struct Eye { Vec3 at, ahead, up; double fov; };                       // room axes
    struct Job { Vec3 at, out; double start = -100, length = 1; bool grip = false; int side = 1; };   // a hand on its way to something
    void listen(const Sim& sim, const Autopilot& pilot);                  // what is worth saying
    void act(const Sim& sim, const Autopilot& pilot, double dt);          // who does what
    void follow(const Action& a);                                         // the hand that goes with something that was just done
    void reach(int who, Vec3 at, Vec3 out, bool grip = false, double length = 0.9);
    int nearest(Vec3 at) const;                                           // who can best reach it
    void say(Speaker who, const std::string& text, int weight = 1);
    Pose pose(const Sim& sim, double blend) const;
    Eye eye() const;

    Room room_;
    CrewModels people_;
    std::array<Person, CrewModels::kPeople> crew_;
    std::array<Job, CrewModels::kPeople> jobs_;
    RenderTexture2D screens_{};
    Texture2D logo_{};
    bool printed_ = false;           // the words on the shared picture are there

    double clock_ = 0, lastTime_ = -1;
    std::deque<Line> lines_;
    double alarm_ = 0, lamps_ = 1, plasma_ = 0, rattle_ = 0, thump_ = 0;
    Vec3 weight_{0, -1, 0};          // which way things fall in the room, g
    Vec3 toyAt_, toySpeed_;
    Quat toyTurn_;
    double toySpin_ = 0;

    // What has been noticed so far, so that it is said once
    struct Known {
        size_t events = 0, log = 0;
        bool emergency = false, leak = false, fire = false, thin = false, booster = true, weak = false;
        bool orbit = false, plasma = false, landed = false, thinking = false;
        int lost = 0;
        double decision = -1, jolt = -1;
        CapsulePhase capsule = CapsulePhase::Attached;
        std::array<bool, size_t(AlarmId::Count)> alerts{};
    } known_;

    bool sitting_ = false;
    int angle_ = 0, seat_ = Commander;
    double yaw_ = 0, pitch_ = 0, zoom_ = 1;               // of the camera on the wall
    double headYaw_ = 0, headPitch_ = 0, headZoom_ = 1;   // of the head in the seat
    int closer_ = -1;                                      // leaning towards: a display, or 5 and up for the switch panels
    double leaned_ = 0;                                    // how far, 0..1
    Vec3 leanAt_, leanTo_;                                 // where the eyes go, and what they look at
    double satDown_ = -100;                                // when this seat was taken
};

}  // namespace salvus
