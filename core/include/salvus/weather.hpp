// The air of one flight: wind, gusts, and how much thicker or thinner than the standard it is.
// Drawn from the flight's seed. What control measured before launch is close to it, never equal.
#pragma once
#include <array>
#include "salvus/math.hpp"

namespace salvus {

class Weather {
public:
    Weather() = default;                                       // still, standard air
    static Weather draw(uint64_t seed, double gusts);          // `gusts`: 1 = as strong as usual

    // Everything in the ground frame's way of naming directions: x east, y up, z south, m/s towards.
    Vec3 wind(double altitude, double time) const;             // what blows, gusts included
    Vec3 forecast(double altitude, double time) const;         // from balloons and models, without gusts
    double density(double altitude) const;                     // share of the standard atmosphere's

    bool still() const { return !on_; }
    int putOff() const { return putOff_; }                     // days the launch had to wait for better weather
    double surface(double time) const { return length(mean(10, time)); }
    double jet() const { return length(day_[0].jet); }         // m/s, the strongest layer on launch day

    // Nobody launches above these. Ground wind as Falcon 9's limit of 30 mph at the tower, high wind as what
    // bends the rocket.
    static constexpr double kMostSurface = 13.4, kMostJet = 45;

private:
    struct Day {
        Vec3 ground, jet, high;                                // near the ground, around 12 km, around 45 km
        double jetAt = 12000, jetDeep = 4000;                  // m
    };
    struct Wave { double length = 1000, size = 0, phase = 0, turn = 0; };          // m, m/s
    static Day drawDay(Rng& rng);
    Vec3 mean(double altitude, double time) const;
    bool on_ = false;
    int putOff_ = 0;
    std::array<Day, 2> day_;                                   // at launch, and a day later
    std::array<Wave, 10> gust_{};
    std::array<Wave, 4> miss_{};                               // what the forecast gets wrong
    std::array<double, 4> thick_{};                            // ln of the density share at 0, 40, 80 and over 200 km
};

// East, up and south at a place anywhere on the planet, as inertial directions.
Vec3 fromLocal(const Vec3& inertialPos, const Vec3& eastUpSouth);

}  // namespace salvus
