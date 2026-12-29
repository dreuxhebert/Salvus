// Trips to the other worlds: where things are, and whether the ship gets there.
#include <future>
#include "doctest.h"
#include "salvus/voyage.hpp"

using namespace salvus;

namespace {
Voyage fly(const char* where) {
    Voyage v(*findDestination(where));
    for (int i = 0; i < 400000 && v.leg() < Leg::Down; ++i) {
        const double free = v.coasting();
        v.advance(free > 5 ? std::min(free, 3 * 86400.0) : 0.5);
    }
    return v;
}
}

TEST_CASE("The worlds are where the almanac puts them") {
    const double au = 1.495978707e11;
    const double t = secondsAt(2028, 1, 1);
    CHECK(length(worldPosition(World::Earth, t)) / au == doctest::Approx(0.9833).epsilon(0.001));   // nearly closest to the Sun
    CHECK(length(worldPosition(World::Jupiter, t)) / au == doctest::Approx(5.4).epsilon(0.03));
    const double moon = length(worldPosition(World::Moon, t) - worldPosition(World::Earth, t));
    CHECK(moon > 356000e3);
    CHECK(moon < 407000e3);
    // Earth goes round at about 29.8 km/s
    CHECK(length(worldVelocity(World::Earth, t)) == doctest::Approx(29800).epsilon(0.03));
}

TEST_CASE("The transfer solver agrees with a real fall") {
    const double mu = info(World::Sun).mu, au = 1.495978707e11;
    const Vec3 a{au, 0, 0}, b{0, 0, 1.5 * au};
    Vec3 v1, v2;
    REQUIRE(lambert(a, b, 200 * 86400.0, mu, Vec3{0, 1, 0}, v1, v2));
    Vec3 p = a, v = v1;
    const double h = 600;
    for (double t = 0; t < 200 * 86400.0 - 1; t += h) {
        auto pull = [&](const Vec3& x) { return x * (-mu / std::pow(length(x), 3)); };
        const Vec3 half = v + pull(p) * (h / 2);
        p += half * h;
        v = half + pull(p) * (h / 2);
    }
    CHECK(length(p - b) < 1e-4 * au);
}

TEST_CASE("Every trip arrives") {
    std::vector<std::future<Voyage>> trips;
    for (const Destination& d : destinations()) trips.push_back(std::async(std::launch::async, fly, d.id));
    for (size_t i = 0; i < trips.size(); ++i) {
        const Destination& d = destinations()[i];
        const Voyage v = trips[i].get();
        INFO(d.id << ": " << v.verdict());
        CHECK(v.deltaV() > 0);
        if (d.landable()) {
            CHECK(v.leg() == Leg::Down);
            CHECK(length(v.surfaceVelocity()) < 2.5);
        } else {
            CHECK(v.leg() == Leg::Past);
        }
    }
}

TEST_CASE("The same trip twice is the same trip, and the robots drive") {
    auto other = std::async(std::launch::async, fly, "moon");
    Voyage a = fly("moon"), b = other.get();
    CHECK(length(a.ship().pos - b.ship().pos) == 0);
    CHECK(a.deltaV() == b.deltaV());
    a.sendRobots();
    const Vec3 start = a.rover().pos;
    a.advance(60);
    CHECK(a.rover().out);
    CHECK(length(a.rover().pos - start) > 10);
    CHECK(length(a.rover().pos - start) < 500);
}
