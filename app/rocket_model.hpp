// Pictures of a rocket from the builder, made from its design: every part, what is inside it, its engines, and a
// launch mount and tower that fit.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "models.hpp"
#include "renderer.hpp"
#include "salvus/testflight.hpp"
#include "scene.hpp"

namespace salvus {

class RocketModel {
public:
    enum class Look { Painted, Bare, Inside, Strength };

    void make(const rocket::Rocket& r, const rocket::Report& report, bool pad = true);     // only builds what has changed
    void dress(Look look) { look_ = look; }
    Look look() const { return look_; }
    using Touch = std::function<void(int part, DrawItem& item)>;           // to change a piece just before it is drawn
    // Parts first to last. `origin` is the height in the rocket that sits at the pose, `cut` the way an open half faces.
    void add(Frame& f, const Pose& pose, double origin, int first, int last, const std::vector<rocket::TestFlight::Motor>& motors, double cut, const Touch& touch, const std::vector<rocket::TestFlight::Side>* sides = nullptr) const;     // sides: the branches that hang on it
    using Side = rocket::TestFlight::Side;
    const std::vector<rocket::TestFlight::Side>& sides() const { return sides_; }
    const rocket::Report& report() const { return report_; }               // with every copy of a branch behind the main stack
    void addPad(Frame& f, double away) const;                              // away: 0 the arms reach the rocket, 1 swung clear
    const std::vector<rocket::TestFlight::Motor>& motors() const { return motors_; }     // standing still
    double mount() const { return mount_; }                                // m from the ground to the lowest wall
    double stand() const { return stand_; }                                // radius that has to stay free under it, with engines that stick out
    double tower() const { return tower_; }
    std::vector<Seen::Vent> vents() const;
    static Vec3 color(double ratio);                                       // green, amber, red for a load against what a wall can take

private:
    struct Piece { rocket::Part part; double y0 = 0, y1 = 0, top = 0, low = 0, level = 0; bool painted = true, logo = false, made = false; Mesh hull{}, open{}, extras{}, guts{}; };
    struct Bell { Mesh mesh{}; double scale = 1; };
    const Bell& bell(const rocket::Engine& e) const;
    void build(Piece& p, const rocket::Rocket& r);

    std::vector<Piece> pieces_;
    rocket::Report report_;
    std::vector<rocket::TestFlight::Side> sides_;
    std::vector<Mesh> struts_;                                             // one for each side, rocket axes
    std::vector<rocket::TestFlight::Motor> motors_;
    mutable std::map<std::pair<int, int>, Bell> bells_;                    // by width and length, cm
    Look look_ = Look::Painted;
    double stand_ = 2, mount_ = 0, tower_ = 0, padR_ = -1, padH_ = 0, reach_ = 0;
    std::vector<double> armsAt_;
    Mesh pad_{}, arms_{}, mast_{};
};

}  // namespace salvus
