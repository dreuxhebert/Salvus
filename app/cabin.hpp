// Inside the capsule: four people who watch the gauges, talk it over and carry out what is
// decided, and the eyes to look through: cameras on the wall, or any of the four seats.
// The room itself is in room.cpp, the displays and switches are in cockpit.cpp.
#pragma once
#include <array>
#include <deque>
#include <string>
#include "cockpit.hpp"
#include "talk.hpp"

namespace salvus {

class Cabin {
public:
    bool present(const Sim& sim, int who) const;                          // still in their seat, not over at the station
    enum Seat { Commander, Pilot, Engineer, Specialist };

    void load(Texture2D logo);
    void reset();
    // Call once per picture, also while another camera is on, so the crew never misses anything.
    void update(const Sim& sim, const Autopilot& pilot, double dt);
    bool available(const Sim& sim) const;          // there is still a cabin to look into

    // Cameras on the wall, or through the eyes of whoever sits in `seat()`
    void sit(bool on) { sitting_ = on; }
    bool sitting() const { return sitting_; }
    void nextAngle();                              // the next camera, or the next seat to the right
    void takeSeat(int who);
    static int beside(int who, int way);           // who sits next to them: -1 left, 1 right, round again at the wall
    void glide(double dt);                         // moves the eyes to a new seat or a display. Real time, so it also works while paused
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
    void drawTalk(Hud& hud, bool inside) const;                           // subtitles. From outside only the radio can be heard
    void drawSeat(Hud& hud, const Sim& sim, Vector2 mouse, bool pointer) const;   // the row of seats, and what is under the mouse
    // The row of seats at the top of the picture, in the order they stand in the cabin
    static constexpr std::array<int, 4> kRow{Specialist, Commander, Pilot, Engineer};
    enum { kLeftKey = 4, kRightKey = 5 };                                 // places in the row after the four seats
    static Rectangle seatButton(const Hud& hud, int place);
    static int seatUnder(const Hud& hud, Vector2 mouse);                  // a place in the row, or -1
    void pressSeat(int place);
    bool rowShown() const { return closer_ < 0; }                         // leaning in, it would lie over the top of the display
    Talk talk;                        // the voices, on board and over the radio

    Flier inCharge = Flier::Crew;     // whose decisions the crew, the voices and the displays show

private:
    struct Eye { Vec3 at, ahead, up; double fov; };                       // room axes
    struct Job { Vec3 at, out; double start = 0, length = 1; bool grip = false; int side = 1; };   // a hand on its way to something
    void setPages(const Sim& sim, const Autopilot& pilot);                // the displays the next part of the flight needs
    void act(const Sim& sim, const Autopilot& pilot, double dt);          // who does what
    void follow(const Action& a);                                         // the hand that goes with something that was just done
    double reach(int who, Vec3 at, Vec3 out, bool grip = false, double length = 0.95);     // s until the finger is there
    int nearest(Vec3 at) const;                                           // who can best reach it
    Pose pose(const Sim& sim, double blend) const;
    Eye eye() const;                                                      // on the way to a new seat, somewhere between the two
    Eye eyeAt() const;                                                    // where the eyes belong

    Room room_;
    CrewModels people_;
    std::array<Person, CrewModels::kPeople> crew_;
    std::array<std::deque<Job>, CrewModels::kPeople> jobs_;      // one after the other
    RenderTexture2D screens_{};
    Texture2D logo_{};
    bool printed_ = false;           // the words on the shared picture are there

    double clock_ = 0, lastTime_ = -1, jolt_ = -1;
    Phase phase_ = Phase::Countdown;
    size_t log_ = 0;                 // of the panel's log, what the hands have followed
    double alarm_ = 0, lamps_ = 1, plasma_ = 0, rattle_ = 0, thump_ = 0;
    Vec3 weight_{0, -1, 0};          // which way things fall in the room, g
    Vec3 toyAt_, toySpeed_;
    Quat toyTurn_;
    double toySpin_ = 0;

    bool sitting_ = false;
    int angle_ = 0, seat_ = Commander;
    double yaw_ = 0, pitch_ = 0, zoom_ = 1;               // of the camera on the wall
    double headYaw_ = 0, headPitch_ = 0, headZoom_ = 1;   // of the head in the seat
    int closer_ = -1;                                      // leaning towards: a display, or 5 and up for the switch panels
    double leaned_ = 0;                                    // how far, 0..1
    Vec3 leanAt_, leanTo_;                                 // where the eyes go, and what they look at
    double satDown_ = -100;                                // when we sat down, coming from another view
    Eye left_{};                                           // where the eyes were when they set off for this seat
    double moved_ = 1;                                     // how far along they are, 0..1
};

}  // namespace salvus
