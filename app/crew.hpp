// The people on board: their bodies, suits and faces, and how they sit, look and reach.
// Everything is in the cabin's own axes: x to their right, y over their heads, -z where they face.
#pragma once
#include <functional>
#include <vector>
#include "models.hpp"
#include "renderer.hpp"

namespace salvus {

// Surface types understood by cabin.fs, in place of the ones in lit.fs
enum Inside { kPart = 0, kCloth = 1, kPadding = 2, kPanel = 3, kDisplay = 4, kStrip = 5, kSkin = 6, kEye = 7, kVisor = 8,
              kPane = 9, kWebbing = 10, kLabel = 11, kAlarmLight = 12, kButton = 13, kHazard = 14 };
inline Paint paint(int r, int g, int b, Inside kind, float rough = 0.6f, float metal = 0) {
    return {{(unsigned char)r, (unsigned char)g, (unsigned char)b, 255}, metal, rough, Surface(kind)};
}

// A smooth mesh around the places where `distance` is zero, sampled every `step` metres.
Mesh sculpt(Vec3 low, Vec3 high, double step, const std::function<double(Vec3)>& distance, const std::function<Paint(Vec3)>& look);
// A box with rounded edges
void softBox(MeshBuilder& b, Vec3 centre, Vec3 half, double radius, const Paint& p, Quat turn = {});

// Where a hand should be. `fingers` is the way they point, `palm` the way the palm faces.
struct Reach {
    Vec3 at, fingers{0, 0, -1}, palm{0, -1, 0};
    bool pointing = false;
};

struct Person {
    // What they are doing
    Vec3 seat;                   // room position of the middle of the hips
    Vec3 lookAt{0, 0.4, -0.8};
    Reach hand[2];               // left, right: fingertips when pointing, else the middle of the palm
    double lean = 0;             // forwards, rad
    double tension = 0;          // 0 calm .. 1 frightened
    double talking = 0;          // 0..1
    double limp = 0;             // 1 = passed out
    // How far they have got with it
    Vec3 handAt[2], handSpeed[2], fingers[2], palm[2];
    double yaw = 0, pitch = 0, yawSpeed = 0, pitchSpeed = 0, roll = 0;
    double eyeYaw = 0, eyePitch = 0, leaning = 0, blink = 0, nextBlink = 1, jaw = 0, worry = 0, clock = 0;
    Vec3 sway;                   // how far the last jolt has thrown the head
    Vec3 swaySpeed;

    void settle();               // jump straight to the pose
    // `weight` is which way things fall in the room, in g.
    void update(double dt, const Vec3& weight);
};

class CrewModels {
public:
    static constexpr int kPeople = 4;
    void load();
    void add(const Person& p, int who, double rattle, Interior& room) const;

private:
    Mesh head_[kPeople], eye_[kPeople], lid_[kPeople];
    Mesh helmet_, trim_, visor_, torso_, harness_, upperArm_, foreArm_, thigh_, shin_;
    Mesh relaxed_[2], point_[2];
};

}  // namespace salvus
