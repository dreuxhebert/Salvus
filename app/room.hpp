// The capsule's interior: walls, seats, the console with its displays and every switch on it.
// Axes: x to the crew's right, y over their heads, -z where they face. Only shapes and places;
// what the displays show and what the switches do is in cockpit.cpp.
#pragma once
#include <array>
#include <string>
#include <vector>
#include "crew.hpp"
#include "hud.hpp"
#include "salvus/panel.hpp"

namespace salvus {

constexpr double kFloor = 1.15;                    // height of the seat backs above the capsule's base
const Quat kRoomToBody = axisAngle({1, 0, 0}, kPi / 2);
double wallRadius(double z);
Vec3 wallAt(double angle, double z, double in = 0);
constexpr double kWindowZ = kFloor - 2.35;         // middle of the windows
extern const std::array<double, 8> kWindows;       // their angles

const std::array<Vec3, 4> kSeats{Vec3{-0.34, -0.10, 0}, Vec3{0.34, -0.10, 0}, Vec3{1.02, -0.10, 0}, Vec3{-1.02, -0.10, 0}};   // commander, pilot, engineer, specialist
constexpr Vec3 kEyes{0, 0.715, -0.060};            // from the seat to the eyes behind the visor

// A flat thing with its own axes: x to the right on it, y up on it, z out of it.
struct Mount {
    Vec3 at;
    Quat rot;
    Vec3 out(double x, double y, double z = 0) const { return at + rot.rotate({x, y, z}); }
};

// Five tall displays. Each is split into two pages, one above the other.
constexpr int kDisplays = 5;
constexpr double kDisplayW = 0.200, kDisplayH = 0.250;      // half sizes, m
constexpr int kDisplayPxW = 1024, kDisplayPxH = 1280;
extern const std::array<Mount, kDisplays> kDisplayAt;       // left to right

// What a display can show: the pages of the flight deck, and six more
enum class Sheet { Flight, Alarms, Engines, Tanks, Power, Cooling, Cabin, Thrusters, Shield, Chutes, Docking, Orbit, Checklist, Cameras, Burn, Radio, Timeline, Count };
static_assert(int(Sheet::Docking) == int(Page::Docking) && int(Sheet::Orbit) == int(Page::Count));
constexpr int kSheets = int(Sheet::Count);
extern const std::array<Sheet, kSheets> kPageKeyOrder;       // the keys on the frame below every display
extern const std::array<const char*, kSheets> kPageKeyNames;
constexpr double kKeyY = -(kDisplayH + 0.021), kKeyPitch = 0.0234, kKeyW = 0.0107, kKeyH = 0.0105;

// Everything to press, throw or pull that is not on a display
struct KnobInfo {
    enum Kind { Toggle, Button, Handle } kind = Toggle;
    enum Does { Flips, Acknowledges, Silences, Lamps } does = Flips;
    Switch flips{};
    Mount mount;
    const char* label = "";
    bool guarded = false;               // under a cover that has to be lifted first
    const char* about() const;
};
extern const std::vector<KnobInfo> kKnobs;

// Little words along the top of the console that light up, one for every system
enum class Lamp { Fire, Engines, Tanks, Stages, Spin, Thrusters, Power, Computer, Cooling, CabinAir, Shield, Chutes, Docking, Sensors, Count };
constexpr int kLamps = int(Lamp::Count);
Lamp lampOf(const Alert& a);

class Room {
public:
    // The displays and all printed words share one picture: displays on top, words below.
    static constexpr int kTexW = kDisplays * kDisplayPxW, kTexH = kDisplayPxH + 1024, kWordW = 512, kWordH = 64;

    void load();
    void drawWords(Hud& hud, Texture2D logo) const;       // onto the shared picture, once

    struct KnobState { float thrown = 0, cover = 0, glow = 0; };     // 0 = down or shut, 1 = up or open; `glow` 0..1
    std::vector<KnobState> knobs = std::vector<KnobState>(kKnobs.size());
    struct LampState { float glow = 0; Level level = Level::Caution; };
    std::array<LampState, kLamps> lamps{};
    // The commander's and the pilot's sticks: x pitch, y yaw, z roll, and x right, y up, z ahead, all -1..1
    struct SticksState { Vec3 turn, push; };
    std::array<SticksState, 2> sticks{};
    void build(Interior& in) const;
    static Mount turnGrip(int who, const Vec3& turn);     // the right hand's stick, tilted. z is up along it
    static Mount pushGrip(int who, const Vec3& push);     // the left hand's bar

    Mesh room{}, panes{}, words{}, toy{}, thread{};

private:
    int word(const std::string& s);
    void sign(MeshBuilder& b, const std::string& s, const Mount& at, double height, Color c, int cells = 1, double align = 0);
    void shell(MeshBuilder& b, MeshBuilder& pane, MeshBuilder& text);
    void nose(MeshBuilder& b, MeshBuilder& text);
    void stowage(MeshBuilder& b, MeshBuilder& text);
    void seats(MeshBuilder& b, MeshBuilder& text);
    void console(MeshBuilder& b, MeshBuilder& text);

    std::vector<std::string> words_;
    Mesh turnGrip_{}, pushGrip_{}, lever_{}, cover_{}, button_{}, red_{}, handle_{}, lamp_[kLamps][3]{};     // lamps in red, yellow and white
};

}  // namespace salvus
