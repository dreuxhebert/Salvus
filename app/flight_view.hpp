// A test flight from the rocket builder, on screen: cameras, flames, smoke, the numbers and what went wrong.
#pragma once
#include <memory>
#include "particles.hpp"
#include "rocket_model.hpp"
#include "ui.hpp"

namespace salvus {

class FlightView {
public:
    enum class Eye { Auto, Follow, Pad, Onboard, Count };
    enum class Wish { None, Back, Again, Fix };

    void start(const rocket::Rocket& r, const rocket::Report& report, uint64_t seed, const RocketModel& model);
    void stop() { flight_.reset(); }
    bool on() const { return flight_ != nullptr; }
    void pass(double dt);                                  // real seconds
    void runTo(double clock);                              // for recordings
    void look(double dx, double dy);
    void zoom(double f) { zoom_ = clamp(zoom_ * f, 0.25, 12); }
    void build(Scene& scene, RocketModel& model, double dt, Frame& f);
    Wish draw(Ui& ui);
    void keys(const std::function<bool(int)>& hit);
    Seen seen() const;
    double warp() const;
    bool paused() const { return paused_; }
    double shake() const { return shake_; }
    const rocket::TestFlight* flight() const { return flight_.get(); }
    int number() const { return number_; }                 // counts up with every flight
    Eye eye = Eye::Auto;

private:
    struct Shot { Eye eye; int variant; };
    Shot current() const;
    View camera(double dt);
    Pose poseOf(size_t body) const;
    size_t watched() const { return size_t(std::max(0, watch_)); }
    void follow(double dt);
    void flames(Frame& f) const;
    void chutes(const Scene& scene, Frame& f) const;

    std::unique_ptr<rocket::TestFlight> flight_;
    std::vector<double> marks_;                            // when something happens, known from a flight ahead
    std::vector<double> drops_;
    double endsAt_ = 0, owed_ = 0, clock_ = 0, waited_ = 0;
    size_t seen_ = 0;
    Particles particles_;
    std::vector<Seen::Vent> vents_;
    double mount_ = 5, rim_ = 6;
    bool paused_ = false, loads_ = false;
    int number_ = 0;
    int speed_ = 0;                                        // 0: by itself
    double yaw_ = 0.6, pitch_ = 0.12, zoom_ = 1, over_ = 0, shake_ = 0;
    Vec3 blastPos_;
    int viewed_ = -1;
    int watch_ = 0;                                        // the piece the camera follows
    Vec3 ghost_, ghostVel_, seenAt_, jump_;                // where it was last, once it is gone, and a softer cut to the next piece
    double size_ = 0;
    double blast_ = 0;
    Shot last_{Eye::Count, 0};
    std::string said_;
    double saidAt_ = -100;
};

}  // namespace salvus
