#include "director.hpp"

namespace salvus {

const char* name(Shot s) {
    switch (s) {
        case Shot::Auto: return "Auto";
        case Shot::Tracking: return "Ground tracking";
        case Shot::Chase: return "Chase";
        case Shot::Onboard: return "Onboard";
        case Shot::Pad: return "Pad";
        case Shot::Wide: return "Wide";
        case Shot::Lagoon: return "Lagoon";
        case Shot::Ignition: return "Engines";
        case Shot::Tower: return "Tower top";
        case Shot::Flyby: return "Fly-by";
        case Shot::Free: return "Free camera";
        case Shot::Blast: return "Long lens";
        case Shot::Cabin: return "Cabin";
        case Shot::Count: break;
    }
    return "";
}

void Director::reset() {
    const Shot keep = shot;
    *this = Director{};
    shot = keep;
}

void Director::orbitBy(double dx, double dy) {
    if (shot == Shot::Free) {
        const double slow = view_.fov / 60;
        freeYaw_ += dx * slow; freePitch_ = clamp(freePitch_ - dy * slow, -1.5, 1.5);
        return;
    }
    yaw_ -= dx;
    pitch_ = clamp(pitch_ + dy, -1.45, 1.45);
}

void Director::fly(const Vec3& move, double dt) {
    if (shot != Shot::Free) return;
    const Vec3 right = normalize(cross(view_.forward, view_.up));
    freeAt_ += (right * move.x + view_.up * move.y + view_.forward * move.z) * dt;
}

Shot Director::choose(const Sim& sim, const Autopilot& pilot) {
    const Body* ship = sim.stack();
    const Body* cap = sim.capsule();
    // Follow whoever has the most going on: the crew once they have left, the ship when it lands.
    autoCapsule_ = false;
    if (cap && !cap->atRest()) autoCapsule_ = !(ship && !ship->atRest() && pilot.phase() == Phase::Landing);
    if (cap && !ship) autoCapsule_ = true;
    const Body* here = autoCapsule_ || !ship ? cap : ship;
    if (!here) return Shot::Chase;
    const double t = sim.time();
    if (!sim.incoming().empty()) return Shot::Chase;
    // Something else blew up: turn and look at it
    for (const Event& e : sim.events())
        if (e.type == EventType::Explosion && t >= e.time && t - e.time < 4.5) {
            const double away = length(e.pos - planet::toGround(here->pos, t));
            if (away > 150 && away < 40000 && planet::altitude(here->pos) < 120000) { blastAt_ = e.pos + e.vel * (0.5 * (t - e.time)); return Shot::Blast; }
        }
    for (const Event& e : sim.events())
        if ((e.type == EventType::Impact || e.type == EventType::Explosion) && t - e.time < 7) return Shot::Chase;
    if (autoCapsule_ || !ship) return Shot::Chase;
    // Trouble on the way up: stay on the wound, with a look down the hull now and then
    const Emergency& e = pilot.emergency();
    if (e.active) return std::fmod(t - e.start, 20) > 13 ? Shot::Onboard : Shot::Chase;
    if (e.end >= 0 && t - e.end < 8) return Shot::Chase;
    const double alt = planet::altitude(ship->pos);
    switch (pilot.phase()) {
        case Phase::Countdown: return t < 3.4 ? Shot::Lagoon : Shot::Ignition;
        case Phase::Ascent:
            if (alt < 50) return Shot::Ignition;
            if (alt < 125) return Shot::Pad;
            if (alt < 330) return Shot::Tower;
            if (alt < 3200) return Shot::Tracking;
            if (alt < 6500) return Shot::Chase;
            if (alt < 11000) return Shot::Onboard;
            if (alt < 20000) return Shot::Flyby;
            if (alt < 34000) return Shot::Chase;
            if (alt < 50000) return Shot::Onboard;
            return Shot::Chase;
        case Phase::Landing:
        case Phase::Down:
            return length(planet::toGround(ship->pos, t) - planet::kLandingSite) < 5000 ? Shot::Tracking : Shot::Chase;
        default: return Shot::Chase;
    }
}

void Director::update(const Sim& sim, const Autopilot& pilot, double blend, double dt, double shake) {
    clock_ += dt;
    const Shot wanted = shot == Shot::Auto ? choose(sim, pilot) : shot;
    if (wanted != current_ && (shot != Shot::Auto || clock_ - cutTime_ > (wanted == Shot::Tower || current_ == Shot::Tower ? 1.6 : 2.5) || !sim.incoming().empty() || wanted == Shot::Blast)) {
        if (wanted == Shot::Free) {      // start from whatever is on screen
            rides_ = length(view_.pos + Vec3{0, planet::kRadius, 0}) - planet::kRadius > 1500;
            freeAt_ = rides_ ? view_.pos - subject_ : view_.pos;
            freeYaw_ = std::atan2(view_.forward.x, -view_.forward.z);
            freePitch_ = std::asin(clamp(view_.forward.y, -1, 1));
        }
        current_ = wanted;
        cutTime_ = clock_;
        ++cuts_;
    }
    const bool wantCapsule = shot == Shot::Auto ? autoCapsule_ != followCapsule_ : followCapsule_;
    const Body* b = wantCapsule && sim.capsule() ? sim.capsule() : sim.stack() ? sim.stack() : sim.crewBody();
    if (!b) return;  // everything is gone: hold the last shot on the smoke
    const bool newSubject = b->id != subjectId_;
    subjectId_ = b->id;

    const Pose pose = Scene::poseOf(sim, *b, blend);
    const Vec3 centre{0, planet::kRadius, 0};
    const Vec3 up = normalize(pose.pos + centre);
    const Vec3 axis = pose.rot.rotate({0, 1, 0});
    const double len = b->totalLength();
    const Vec3 middle = pose.pos + axis * (len * 0.5 - b->cg);
    const double alt = planet::altitude(b->pos);
    const bool small = len < 10;
    auto wobble = [&](double f, double s) { return std::sin(clock_ * f + s) * 0.6 + std::sin(clock_ * f * 2.3 + s * 3) * 0.4; };

    if (shot == Shot::Auto) {
        // While a rock is on its way, look past the vehicle towards it. When it lands,
        // cut to the side it hit.
        auto lookFrom = [&](const Vec3& offset) {
            const Vec3 want = normalize(reject(offset, up));
            const Vec3 east = normalize(reject(planet::groundRotation(sim.time()).unrotate(b->vel), up), {1, 0, 0}), south = cross(east, up);
            yaw_ = std::atan2(dot(want, south), -dot(want, east)) - 0.018 * clock_;
        };
        if (cutTime_ == clock_ && current_ == Shot::Chase && sim.incoming().empty() && aimedAt_ < 0 && !small) {
            // Film from the sunny side, a third of the way round, swapping sides at each cut
            const Vec3 lit = normalize(reject(sun, up), {1, 0, 0}), side = cross(up, lit) * (cuts_ % 2 ? 1.0 : -1.0);
            lookFrom(lit * 0.62 + side * 0.78);
            pitch_ = cuts_ % 2 ? 0.10 : -0.06;
        }
        if (b->heatFlux < 30000) entry_ = false;
        else if (!entry_ && b->heatFlux > 60000 && sim.incoming().empty()) {   // side-on, so the wake shows
            const Vec3 east = normalize(reject(planet::groundRotation(sim.time()).unrotate(b->vel), up), {1, 0, 0}), side = cross(east, up);
            lookFrom(side * (dot(side, sun) < 0 ? -1.0 : 1.0) - east * 0.7);
            pitch_ = 0.05;
            entry_ = true;
        }
        if (!sim.incoming().empty()) {
            const Incoming& in = sim.incoming()[0];
            const Vec3 path = normalize(reject(planet::groundRotation(sim.time()).unrotate(in.closing), up));
            const Vec3 face = pose.rot.rotate(normalize(Vec3{in.point.x, 0, in.point.z}));
            Vec3 side = cross(path, up);
            if (dot(side, face) < 0) side = -side;
            if (aimedAt_ < 0) lookFrom(path * 0.90 + side * 0.42);
            aimedAt_ = 0;
            hitSide_ = normalize(face * 0.75 + side * 0.65);
        } else if (aimedAt_ >= 0) {
            aimedAt_ = -1;
            lookFrom(hitSide_);
        }
    }

    subject_ = pose.pos;
    double burning = 0;
    for (const Engine& e : b->modules[0].engines) burning = std::max(burning, e.throttle);
    aim_ += (burning - aim_) * (1 - std::exp(-dt * 0.8));

    const double held = clock_ - cutTime_;   // seconds on this shot
    View v;
    switch (current_) {
        case Shot::Tracking: {
            const Vec3 near = length(pose.pos) < 1200 && pose.pos.y > 0 && pilot.phase() != Phase::Landing && pilot.phase() != Phase::Down
                                  ? Vec3{-250, 9, 620} : planet::kLandingSite + Vec3{-95, 4.5, 150};
            if (newSubject || cutTime_ == clock_ || length(station_) < 1) station_ = near;
            v.pos = station_;
            const double d = length(middle - v.pos);
            const double frame = (small ? 26 : len * 1.75) + 8;
            v.fov = clamp(2 * std::atan(frame / 2 / d) / kDeg, 0.6, 50);
            // Lead the shot a little and shake like a long lens
            const Vec3 aim = middle - axis * (len * 0.10);
            v.forward = normalize(aim - v.pos);
            const Vec3 r = normalize(cross(v.forward, up)), u = cross(r, v.forward);
            const double a = v.fov * kDeg * 0.010 * (0.6 + 2 * shake);
            v.forward = normalize(v.forward + r * (a * wobble(3.1, 0)) + u * (a * wobble(3.7, 2)));
            v.up = up;
            break;
        }
        case Shot::Onboard: {
            // Bolted to the hull, looking back along it. The belly side of the capsule has the view.
            const Vec3 at = small ? Vec3{0.2, 4.3, 3.4} : Vec3{0.9, len * 0.86, -(b->modules.front().radius + 1.6)};
            v.pos = pose.pos + pose.rot.rotate(at - Vec3{0, b->cg, 0});
            v.forward = pose.rot.rotate(normalize(Vec3{small ? -0.1 : -0.10, -1.0, small ? -0.55 : 0.10}));
            v.up = pose.rot.rotate({0, 0.1, small ? 1.0 : -1.0});
            v.fov = 68;
            const Vec3 r = normalize(cross(v.forward, v.up)), u = cross(r, v.forward);
            v.forward = normalize(v.forward + (r * wobble(41, 0) + u * wobble(47, 1)) * (0.0035 * std::min(1.0, b->gLoad / 3 + b->dynamicPressure / 30000)));
            break;
        }
        case Shot::Pad:
            v.pos = {-50, 1.8, 104};
            if (length(pose.pos) > 6000 || pilot.phase() == Phase::Landing || pilot.phase() == Phase::Down) v.pos = planet::kLandingSite + Vec3{62, 2.0, 48};
            v.forward = normalize(middle - axis * (len * 0.06) - v.pos);
            v.up = {0, 1, 0};
            v.fov = clamp(2 * std::atan(len * 0.75 / length(middle - v.pos)) / kDeg + 4, 20, 72);
            v.pos += Vec3{wobble(37, 0), wobble(43, 1), wobble(39, 2)} * (0.05 * shake);
            break;
        case Shot::Wide:
            v.pos = {-420 + clock_ * 1.6, 46, 560};
            v.forward = normalize(lerp(middle, Vec3{0, 40, 0}, length(pose.pos) < 2000 ? 0.0 : 1.0) + Vec3{0, 6, 0} - v.pos);
            v.up = {0, 1, 0};
            v.fov = 24;
            break;
        case Shot::Lagoon: {   // low over the water with the rocket mirrored in it
            v.pos = {-236 + held * 0.9, 1.7 + held * 0.05, 548 - held * 1.2};
            const Vec3 aim = middle.y < 900 ? Vec3{4, std::max(25.0, middle.y * 0.55), 0} : middle;
            v.forward = normalize(aim - v.pos);
            v.up = {0, 1, 0};
            v.fov = middle.y < 60 ? 17 - std::min(3.0, held * 0.25) : clamp(17 + (middle.y - 60) * 0.03, 14, 40);
            break;
        }
        case Shot::Ignition: { // beside the mount, looking up at the engines
            v.pos = {7, 4.6, 27};
            const Vec3 tail = pose.pos - axis * b->cg;
            v.forward = normalize(tail + Vec3{0, 2.6 + held * 0.35, 0} - v.pos);
            v.up = {0, 1, 0};
            v.fov = 46;
            const Vec3 r = normalize(cross(v.forward, v.up)), u = cross(r, v.forward);
            v.forward = normalize(v.forward + (r * wobble(33, 0) + u * wobble(39, 2)) * (0.0045 * shake));
            v.pos += Vec3{wobble(37, 0), wobble(43, 1), wobble(39, 2)} * (0.05 * shake);
            break;
        }
        case Shot::Tower: {    // from the top of the service tower as it climbs past
            v.pos = {-20.5, 92.5, 9.5};
            const Vec3 tail = pose.pos - axis * (b->cg - len * 0.32);
            v.forward = normalize(tail - v.pos);
            v.up = std::abs(v.forward.y) > 0.97 ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            v.fov = 66;
            const Vec3 r = normalize(cross(v.forward, v.up)), u = cross(r, v.forward);
            v.forward = normalize(v.forward + (r * wobble(35, 0) + u * wobble(41, 2)) * (0.010 * shake));
            break;
        }
        case Shot::Flyby: {    // hangs ahead of the vehicle and lets it slide past
            const double along = lerp(75, -105, smoothstep(0, 1, clamp(held / 7.5, 0, 1)));
            const Vec3 lit = normalize(reject(sun, axis), anyPerpendicular(axis));
            v.pos = middle + axis * along + lit * 34 + cross(axis, lit) * 17;
            v.forward = normalize(middle + axis * (along * 0.16) - v.pos);
            v.up = std::abs(dot(v.forward, up)) > 0.96 ? lit : up;
            v.fov = 48;
            v.pos += Vec3{wobble(31, 0), wobble(35, 1), wobble(33, 2)} * (0.05 * shake);
            break;
        }
        case Shot::Blast: {
            // Clear of the ship and its smoke
            const Vec3 to = normalize(blastAt_ - middle);
            v.pos = middle + normalize(reject(to, axis), anyPerpendicular(axis)) * 45;
            v.forward = normalize(blastAt_ + up * 30 - v.pos);
            v.up = up;
            v.fov = clamp(2 * std::atan(230 / length(blastAt_ - v.pos)) / kDeg, 2, 50);
            break;
        }
        case Shot::Free: {
            v.pos = rides_ ? subject_ + freeAt_ : freeAt_;
            v.forward = {std::sin(freeYaw_) * std::cos(freePitch_), std::sin(freePitch_), -std::cos(freeYaw_) * std::cos(freePitch_)};
            v.up = {0, 1, 0};
            v.fov = clamp(distance_ * 0.64, 3, 100);
            const double ground = length(v.pos + centre) - planet::kRadius;
            if (ground < 0.5) { v.pos += up * (0.5 - ground); freeAt_ += up * (0.5 - ground); }
            break;
        }
        case Shot::Chase:
        default: {
            // Orbit around it in a frame that follows the flight path.
            const Quat g = planet::groundRotation(sim.time());
            const Vec3 vel = g.unrotate(b->vel);
            const Vec3 east = normalize(reject(vel, up), {1, 0, 0}), south = cross(east, up);
            const double slow = yaw_ + 0.018 * clock_;
            const Vec3 look = middle - axis * (len * 0.20 * aim_);   // leave room for the flame
            const Vec3 dir = (east * -std::cos(slow) + south * std::sin(slow)) * std::cos(pitch_) + up * std::sin(pitch_);
            double d = distance_ * (small ? 0.30 : len > 40 ? 1.35 : 0.72);
            if (small && b->modules[0].chutes.back().deployed) d *= 4.4;
            v.pos = middle + dir * d;
            if (small && b->modules[0].chutes.back().deployed && b->active()) v.pos += up * 16, v.forward = normalize(middle + up * 25 - v.pos);
            else v.forward = normalize(look - v.pos);
            v.up = up;
            v.fov = 42;
            const double ground = length(v.pos + centre) - planet::kRadius;
            if (ground < 2.5) v.pos += up * (2.5 - ground);
            if (alt < 400) v.forward = normalize(look - v.pos);
            v.pos += Vec3{wobble(31, 0), wobble(35, 1), wobble(33, 2)} * (0.05 * shake);
            break;
        }
    }
    view_ = v;
}

}  // namespace salvus
