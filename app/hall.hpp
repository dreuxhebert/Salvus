// The assembly hall where rockets get built: steel walls, a door to the sea, a travelling crane, the stand, a service
// tower as tall as the rocket, and people at work. It grows with the rocket. Walls between the camera and the rocket are left out.
#pragma once
#include <vector>
#include "home.hpp"
#include "models.hpp"
#include "renderer.hpp"

namespace salvus {

class Hall {
public:
    static constexpr Vec3 kAt{392, 0, -1532};              // where the rocket stands, ground frame: behind the builder's pad

    // How high the rocket reaches above the floor, its widest radius, the radius that has to stay free under it, that of its lowest wall, and how high that is
    void fit(double top, double widest, double foot, double body, double mount);
    void pass(double dt) { clock_ += dt; }
    // `hook`: from the rocket's axis, m. The cable comes down from the crane above it
    void build(const HomeScene& people, const Vec3& hook, bool carrying, Frame& f) const;
    double height() const { return H_; }
    double floor() const { return kFloor; }

private:
    static constexpr double kFloor = 0.12;
    void walls();
    void tower();
    void stand();

    double top_ = 0, wide_ = 0, H_ = 0, x0_ = 0, x1_ = 0, z0_ = 0, z1_ = 0;     // of the building, from the rocket's axis
    double doorA_ = 0, doorB_ = 0, doorH_ = 0;             // in the wall at x1, along z
    double reach_ = -1, tall_ = -1, foot_ = -1, body_ = -1, mount_ = -1, towerAt_ = 0;
    Mesh floor_{}, north_{}, east_{}, south_{}, west_{}, roof_{}, gear_{}, tower_{}, stand_{}, bridge_{}, hook_{};
    std::vector<HomeScene::Worker> crew_, climbers_;
    double clock_ = 0;
};

}  // namespace salvus
