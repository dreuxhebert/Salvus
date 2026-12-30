// How well the ship knows where it is. With satellites it is off by metres and centimetres a second, and
// the error wanders slowly. In the plasma of re-entry no radio gets through, satellites included: then the
// computer adds up what the accelerometers feel, and what they get wrong piles up until the signal is back.
// Sources: Orion's first flight (7 m, about 0.03 m/s in orbit), Dragon and Shuttle for the silence.
#include "internal.hpp"

namespace salvus {

// Every error is a slow wander around zero, about 1 in size, a different one each flight: three waves that do not fit together
void Sim::drawErrors() {
    Rng r(seed_ * 6364136223846793005ull + 11);
    r.next();
    for (size_t i = 0; i < waves_.size(); ++i) {
        const double period = i < 3 ? 3000 : i < 6 ? 700 : i < 9 ? 1500 : 2500;       // s: place, speed, tilt, port
        for (size_t k = 0; k < 3; ++k) {
            const double share[] = {1, 0.43, 0.19};
            waves_[i][k] = {std::sqrt(share[k]) / 0.9, 2 * kPi / (period * share[k] * r.range(0.85, 1.15)), r.range(0, 2 * kPi)};
        }
    }
    drift_ = {};
    drift_.bias = r.direction() * (5e-4 * guesses_[Guess::NavError]);
    silent_ = false;
}

void Sim::updateNavigation() {
    if (!scenario_.strike) return;
    const Body* b = crewBody() ? crewBody() : stack();
    if (!b) return;
    const double alt = planet::altitude(b->pos), size = guesses_[Guess::NavError];
    // Air torn into charged gas: the fast part of the way down
    silent_ = b->status == BodyStatus::Flying && alt < 88000 && alt > 45000 && length(airspeed(*b)) > 4200;
    // It wanders so slowly that a look now and then is enough
    if (time_ >= drift_.next) {
        drift_.next = time_ + 0.5;
        auto wander = [&](size_t i) { double v = 0; for (const Wave& w : waves_[i]) v += w.size * std::sin(w.speed * time_ + w.start); return v; };
        auto wander3 = [&](size_t i) { return Vec3{wander(i), wander(i + 1), wander(i + 2)}; };
        const double low = 1 - smoothstep(2000, 8000, alt), space = smoothstep(100000, 180000, alt);
        const Vec3 up = normalize(b->pos), w = wander3(0);
        // Low down the base's own beacon and a radar that looks at the ground help
        drift_.wanderPos = reject(w, up) * (lerp(7, 1.5, low) * size) + up * (dot(w, up) * lerp(9, 0.3, low) * size);
        drift_.wanderVel = wander3(3) * (lerp(0.03, 0.012, space) * size);
        drift_.tilt = wander3(6) * (0.03 * kDeg * size);
        for (size_t i = 0; i < 9; ++i) drift_.port[i] = wander(9 + i) * guesses_[Guess::PortError];
    }
    if (silent_) {
        drift_.lostVel += (cross(drift_.tilt, b->rot.rotate(b->felt) * planet::kG0) + drift_.bias) * kStep;
        drift_.lostPos += drift_.lostVel * kStep;
    } else {
        drift_.lostVel *= 1 - kStep / 6;
        drift_.lostPos *= 1 - kStep / 6;
    }
    drift_.pos = drift_.wanderPos + drift_.lostPos;
    drift_.vel = drift_.wanderVel + drift_.lostVel;
}

// Laser and radar on the port: a centimetre close in, and an angle that is off by a tenth of a degree
Relative Sim::sensedPort(const Body& b) const {
    Relative r = station::look(station_, b);
    if (!scenario_.strike) return r;
    const double far = std::min(r.range, 20000.0);
    auto w = [&](size_t i) { return drift_.port[i]; };
    const double range = w(0) * (0.01 + 0.0015 * far), right = w(1) * (0.01 + 0.0015 * far), up = w(2) * (0.01 + 0.0015 * far);
    r.range += range; r.ahead += range;
    r.right += right; r.up += up;
    r.rate += w(3) * 0.002; r.speed.z += w(3) * 0.002;
    r.speed.x += w(4) * 0.002; r.speed.y += w(5) * 0.002;
    r.pitch += w(6) * 0.1 * kDeg; r.yaw += w(7) * 0.1 * kDeg; r.roll += w(8) * 0.1 * kDeg;
    return r;
}

}  // namespace salvus
