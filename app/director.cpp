#include "director.hpp"

#include <algorithm>

namespace salvus {

const std::vector<ViewKey> kViews = {
    {'1', Shot::Orbit, "third-person", "Move all round the rocket. V: to your seat and back"},
    {'2', Shot::BodyDown, "body-down", "From the nose, down over the heat shield tiles"},
    {'3', Shot::BodyUp, "body-up", "From the bottom, up along the whole body"},
    {'4', Shot::Engines, "engines", "On a fin, at the engines"},
    {'5', Shot::Staging, "staging", "Inside the joint, where the stages come apart"},
    {'6', Shot::Flap, "flap", "Beside a flap, along the edge of the heat shield"},
    {'7', Shot::Tracking, "tracking", "Long lens on the ground, or on the station"},
    {'8', Shot::Pad, "pad", "Standing by the launch pad, or at the docking port"},
    {'9', Shot::Cabin, "cabin", "Inside with the crew. 9 again: another camera"},
    {'K', Shot::Seat, "cockpit", "Your seat, with every screen and switch. K again: the next seat"},
    {'0', Shot::Auto, "auto", "Cuts between shots by itself, like a film"},
    {'N', Shot::Free, "free", "Fly the camera yourself: W A S D, Q E"}};

const ViewKey* findView(Shot s) {
    for (const ViewKey& v : kViews) if (v.shot == s) return &v;
    return nullptr;
}

const char* name(Shot s) {
    switch (s) {
        case Shot::Auto: return "Automatic";
        case Shot::Orbit: return "Third person";
        case Shot::BodyDown: return "Down the body";
        case Shot::BodyUp: return "Up the body";
        case Shot::Engines: return "Engines";
        case Shot::Staging: return "Stage joint";
        case Shot::Flap: return "Flap and heat shield";
        case Shot::Tracking: return "Ground tracking";
        case Shot::Pad: return "Launch pad";
        case Shot::Chase: return "Chase";
        case Shot::Lagoon: return "Lagoon";
        case Shot::Ignition: return "Engine start";
        case Shot::Tower: return "Tower top";
        case Shot::Flyby: return "Fly-by";
        case Shot::Blast: return "Long lens";
        case Shot::Free: return "Free camera";
        case Shot::Cabin: return "Cabin";
        case Shot::Seat: return "Cockpit";
        case Shot::Count: break;
    }
    return "";
}

void Director::reset() {
    const Shot keep = shot;
    *this = Director{};
    shot = keep;
}

void Director::pick(Shot s) {
    if (s == shot) {        // back to how it started
        yawGoal_ = yaw_ + std::remainder(kYaw - yaw_, 2 * kPi); pitchGoal_ = kPitch; distanceGoal_ = kDistance; slideGoal_ = 0;
    }
    turnXGoal_ = turnYGoal_ = 0; zoomGoal_ = 1;
    if (s != shot) turnX_ = turnY_ = 0, zoom_ = 1;
    shot = s;
    pickedAt_ = clock_;
    lostUntil_ = -1;
    mountBody_ = -1;
}

void Director::takeOver() {
    pick(Shot::Orbit);
    adopt_ = current_ != Shot::Count;
}

void Director::orbitBy(double dx, double dy) {
    if (dx == 0 && dy == 0) return;
    if (shot == Shot::Auto) takeOver();
    if (shot == Shot::Free) {
        const double slow = view_.fov / 60;
        freeYaw_ += dx * slow; freePitch_ = clamp(freePitch_ - dy * slow, -1.5, 1.5);
    } else if (shot == Shot::Orbit || shot == Shot::Cabin || shot == Shot::Seat) {
        yawGoal_ += dx;
        pitchGoal_ = clamp(pitchGoal_ + dy, -1.5, 1.5);
    } else {
        const double slow = std::min(1.0, view_.fov / 60);
        turnXGoal_ = clamp(turnXGoal_ + dx * slow, -1.9, 1.9);
        turnYGoal_ = clamp(turnYGoal_ - dy * slow, -1.3, 1.3);
    }
}

void Director::zoomBy(double f) {
    if (f == 1) return;
    if (shot == Shot::Auto) takeOver();
    if (shot == Shot::Free) freeFov_ = clamp(freeFov_ * f, 3, 100);
    else if (shot == Shot::Orbit || shot == Shot::Cabin || shot == Shot::Seat) distanceGoal_ = clamp(distanceGoal_ * f, 6, 6000);
    else zoomGoal_ = clamp(zoomGoal_ * f, 0.12, 1.6);
}

void Director::slideBy(double part) {
    if (shot == Shot::Auto) takeOver();
    slideGoal_ = clamp(slideGoal_ + part * distance_ / kDistance, -0.5, 0.5);
}

void Director::fly(const Vec3& move, double dt) {
    if (shot != Shot::Free) return;
    const Vec3 right = normalize(cross(view_.forward, view_.up));
    freeAt_ += (right * move.x + view_.up * move.y + view_.forward * move.z) * dt;
}

void Director::ease(double dt) {
    const double k = 1 - std::exp(-13 * dt), slow = 1 - std::exp(-9 * dt);
    yaw_ += (yawGoal_ - yaw_) * k;
    pitch_ += (pitchGoal_ - pitch_) * k;
    slide_ += (slideGoal_ - slide_) * slow;
    distance_ *= std::pow(distanceGoal_ / distance_, slow);
    turnX_ += (turnXGoal_ - turnX_) * k;
    turnY_ += (turnYGoal_ - turnY_) * k;
    zoom_ *= std::pow(zoomGoal_ / zoom_, slow);
}

void Director::turn(View& v) const {
    const Vec3 r = normalize(cross(v.forward, v.up)), u = cross(r, v.forward);
    const double c = std::cos(turnY_);
    v.forward = normalize(v.forward * (std::cos(turnX_) * c) + r * (std::sin(turnX_) * c) + u * std::sin(turnY_));
    v.up = u;
    v.fov = clamp(v.fov * zoom_, 0.3, 110);
}

Vec3 Director::fromLocal(const Local& l) { return {std::exp(l.logR) * std::cos(l.angle), l.y, std::exp(l.logR) * std::sin(l.angle)}; }
Director::Local Director::toLocal(const Vec3& v) { return {std::atan2(v.z, v.x), v.y, std::log(std::max(0.5, std::hypot(v.x, v.z)))}; }

constexpr double kTableTop = 6;     // m, where the rocket stands on the launch mount

// Where each camera is bolted on. When the part it sat on is gone, the same view moves to the
// next part that has one, so every key always shows something.
bool Director::mount(Shot s, const Sim& sim, Mount& m) {
    auto on = [&](ModuleKind k) {
        for (const Body& b : sim.bodies()) if (b.status != BodyStatus::Destroyed && b.has(k)) { m.body = &b; m.part = k; return true; }
        return false;
    };
    auto put = [&](Vec3 pos, Vec3 look, Vec3 up, double fov) {
        pos.y += m.body->baseOf(m.body->find(m.part));
        m.pos = pos; m.look = normalize(look); m.up = up; m.fov = fov;
        return true;
    };
    const auto Booster = ModuleKind::Booster, Ship = ModuleKind::Ship, Capsule = ModuleKind::Capsule;
    auto parachutes = [&] { return on(Capsule) && put({0.4, 1.0, 3.9}, {-0.04, 1, -0.34}, {0, 0, 1}, 76); };
    switch (s) {
        case Shot::BodyDown:
            if (on(Ship)) return put({0.9, 19.9, 5.2}, {-0.06, -1, -0.20}, {0, 0, 1}, 74);
            return on(Capsule) && put({0.2, 4.3, 3.4}, {-0.1, -1, -0.55}, {0, 0.1, 1}, 68);
        case Shot::BodyUp:
            if (on(Booster)) return put({0.9, 5.6, 4.4}, {-0.04, 1, -0.07}, {0, 0, 1}, 74);
            if (on(Ship)) return put({0.9, 1.6, 4.3}, {-0.06, 1, -0.10}, {0, 0, 1}, 74);
            return parachutes();
        case Shot::Engines: {
            const Body* stack = sim.stack();
            if (stack && stack->status != BodyStatus::Destroyed && stack->has(Booster) && on(Booster)) {
                // The launch table is in the way until it has climbed off, so start inside the opening
                const Vec3 base = planet::toGround(m.body->pos - m.body->rot.rotate({0, m.body->cg, 0}), sim.time());
                const double k = length(base) < 1000 ? smoothstep(4, 10, base.y - kTableTop) : 1;
                if (k < 0.5) m.lamp = 1;
                const Vec3 at = lerp(Vec3{1.6, -2.6, 2.7}, Vec3{3.2, -1.7, 5.3}, k);
                return put(at, Vec3{0, -0.2, 0} - at, {0, 1, 0}, lerp(80, 62, k));
            }
            if (on(Ship)) return put({1.6, -1.7, 5.0}, {-1.6, 1.4, -5.0}, {0, 1, 0}, 62);
            return on(Capsule) && put({3.1, 2.6, 3.1}, {-0.55, -1, -0.55}, {0, 1, 0}, 68);
        }
        case Shot::Staging:
            if (on(Booster)) {
                if (m.body->has(Ship)) m.lamp = 1;
                return put({1.7, 41.5, 1.7}, {-0.45, 1, -0.45}, {-1, 0, -1}, 84);
            }
            if (on(Ship)) return put({0.9, 17.2, -4.3}, {-0.07, 1, 0.14}, {0, 0, -1}, 66);
            return parachutes();
        case Shot::Flap:
            if (on(Ship)) return put({4.3, 13.3, 2.3}, {0.10, -1, -0.24}, {0.5, 0, 1}, 70);
            return on(Capsule) && put({3.4, 4.3, 0.2}, {-0.55, -1, -0.1}, {1, 0.1, 0}, 68);
        default: return false;
    }
}

bool Director::hullView(Shot s, const Sim& sim, double blend, View& v) {
    Mount m;
    if (!mount(s, sim, m)) return false;
    const Pose pose = Scene::poseOf(sim, *m.body, blend);
    v.pos = pose.pos + pose.rot.rotate(m.pos - Vec3{0, m.body->cg, 0});
    v.forward = pose.rot.rotate(m.look);
    v.up = pose.rot.rotate(m.up);
    v.fov = m.fov;
    v.lamp = std::max(m.lamp, 0.35);          // inspection lamp
    return true;
}

bool Director::crewMatters(const Sim& sim, const Autopilot& pilot) {
    const Body* ship = sim.stack();
    const Body* cap = sim.capsule();
    if (!cap) return false;
    return !ship || (!cap->atRest() && !(!ship->atRest() && pilot.phase() == Phase::Landing));
}

// Metres from the ship to the space station, huge when there is none
double Director::toStation(const Sim& sim) {
    const Body* b = sim.crewBody();
    return b && sim.station() ? length(b->pos - sim.station()->pos) : 1e12;
}

const char* Director::label(Shot s, const Sim& sim) {
    const bool there = toStation(sim) < kThere;
    return there && s == Shot::Tracking ? "Station truss" : there && s == Shot::Pad ? "Docking port" : name(s);
}

// On the way to the station, at it, and away again
Shot Director::chooseTrip(const Sim& sim, const Autopilot& pilot) const {
    const double far = toStation(sim), beat = std::fmod(clock_, 36);
    if (pilot.burn().burning && pilot.burn().engines) return beat < 18 ? Shot::Engines : Shot::Chase;
    if (far > 2500) return beat < 24 ? Shot::Chase : beat < 30 ? Shot::BodyDown : Shot::Flap;
    if (sim.station()->link != Link::Free) return sim.time() - sim.station()->linkedAt < 15 ? Shot::Pad : beat < 22 ? Shot::Chase : Shot::Tracking;
    if (pilot.phase() == Phase::Undocking || (pilot.phase() == Phase::Departing && far < 90)) return Shot::Pad;
    if (far < 75) return beat < 20 ? Shot::Pad : Shot::Chase;
    return beat < 14 ? Shot::Tracking : Shot::Chase;
}

Shot Director::choose(const Sim& sim, const Autopilot& pilot) {
    const Body* ship = sim.stack();
    const Body* cap = sim.capsule();
    // Follow whoever has the most going on: the crew once they have left, the ship when it lands.
    const bool crew = crewMatters(sim, pilot);
    const Body* here = crew || !ship ? cap : ship;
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
    if (crew || !ship) return Shot::Chase;
    // Trouble on the way up: stay on the wound, with a look down the hull now and then
    const Emergency& e = pilot.emergency();
    if (e.active) return std::fmod(t - e.start, 20) > 13 ? Shot::BodyDown : Shot::Chase;
    if (e.end >= 0 && t - e.end < 8) return Shot::Chase;
    for (const Event& e : sim.events()) if (e.type == EventType::Staging && t - e.time < 5) return Shot::Staging;
    if (ship->heatFlux > 90000 && std::fmod(t, 40) > 26) return Shot::Flap;
    const double alt = planet::altitude(ship->pos);
    switch (pilot.phase()) {
        case Phase::Countdown: return t < 3.4 ? Shot::Lagoon : Shot::Ignition;
        case Phase::Ascent:
            if (alt < 50) return Shot::Ignition;
            if (alt < 125) return Shot::Pad;
            if (alt < 330) return Shot::Tower;
            if (alt < 3200) return Shot::Tracking;
            if (alt < 6500) return Shot::Chase;
            if (alt < 11000) return Shot::BodyDown;
            if (alt < 20000) return Shot::Flyby;
            if (alt < 34000) return Shot::Chase;
            if (alt < 50000) return Shot::BodyDown;
            return Shot::Chase;
        case Phase::Phasing: case Phase::Rendezvous: case Phase::Approach: case Phase::Hold: case Phase::FinalApproach:
        case Phase::Docked: case Phase::Undocking: case Phase::Departing: return chooseTrip(sim, pilot);
        case Phase::Landing:
        case Phase::Down:
            return length(planet::toGround(ship->pos, t) - planet::kLandingSite) < 5000 ? Shot::Tracking : Shot::Chase;
        default: return Shot::Chase;
    }
}

void Director::update(const Sim& sim, const Autopilot& pilot, double blend, double dt, double shake) {
    clock_ += dt;
    cut_ = false;
    ease(dt);
    const Shot wanted = shot == Shot::Auto ? choose(sim, pilot) : shot;
    const bool hold = shot == Shot::Auto && clock_ - cutTime_ <= (wanted == Shot::Tower || current_ == Shot::Tower ? 1.6 : 2.5) &&
                      sim.incoming().empty() && wanted != Shot::Blast && current_ != Shot::Count;
    if (wanted != current_ && !hold) {
        if (wanted == Shot::Free) {      // start from whatever is on screen
            rides_ = length(view_.pos + Vec3{0, planet::kRadius, 0}) - planet::kRadius > 1500;
            freeAt_ = rides_ ? view_.pos - subject_ : view_.pos;
            freeYaw_ = std::atan2(view_.forward.x, -view_.forward.z);
            freePitch_ = std::asin(clamp(view_.forward.y, -1, 1));
            freeFov_ = clamp(view_.fov, 20, 70);
        }
        // Slide between the third-person view and a camera on the outside of the hull; cut to everything else
        auto outside = [](Shot s) { return onHull(s) && s != Shot::Staging; };
        const bool near = std::exp(here_.logR) + std::abs(here_.y) < 3000;
        const bool slide = shot != Shot::Auto && current_ != Shot::Count && near &&
                           ((wanted == Shot::Orbit && current_ != Shot::Staging && current_ != Shot::Cabin && current_ != Shot::Seat) || (outside(wanted) && current_ == Shot::Orbit));
        if (slide) {
            from_ = here_; fromFov_ = view_.fov; glide_ = 0;
            fromLook_ = lookAlong(view_.forward, view_.up);
        } else {
            glide_ = 1;
            cut_ = wanted != Shot::Free;
        }
        current_ = wanted;
        cutTime_ = clock_;
        ++cuts_;
    }
    const bool crew = followed_ == Follow::WhoeverMatters || shot == Shot::Auto ? crewMatters(sim, pilot) : followed_ == Follow::Capsule;
    const Body* b = crew && sim.capsule() ? sim.capsule() : sim.stack() ? sim.stack() : sim.crewBody();
    noise_ = 0;
    if (!b) return;  // everything is gone: hold the last shot on the smoke
    subjectIsCapsule_ = b == sim.capsule();
    const bool newSubject = b->id != subjectId_;

    const Pose pose = Scene::poseOf(sim, *b, blend);
    const Vec3 centre{0, planet::kRadius, 0};
    const Vec3 up = normalize(pose.pos + centre);
    const Vec3 axis = pose.rot.rotate({0, 1, 0});
    const double len = b->totalLength();
    const Vec3 middle = pose.pos + axis * (len * 0.5 - b->cg);
    const double alt = planet::altitude(b->pos);
    const bool small = len < 10;
    auto wobble = [&](double f, double s) { return std::sin(clock_ * f + s) * 0.6 + std::sin(clock_ * f * 2.3 + s * 3) * 0.4; };

    // The rocket came apart, or another part is followed now: move over instead of jumping
    if (subjectId_ >= 0 && (newSubject || len != length_)) {
        shift_ = {};
        for (const Body& old : sim.bodies()) if (old.id == subjectId_) {
            const Pose p = Scene::poseOf(sim, old, blend);
            shift_ = p.pos + p.rot.rotate({0, length_ * 0.5 - old.cg, 0}) - middle;
        }
        if (length(shift_) > 3000) { shift_ = {}; cut_ = cut_ || current_ == Shot::Orbit; }
    }
    subjectId_ = b->id;
    length_ = len;
    shift_ *= std::exp(-3.0 * dt);
    const bool canopy = small && b->modules[0].chutes.back().deployed && b->active();
    const double sizeGoal = small ? (canopy ? 1.3 : 0.30) : len > 40 ? 1.35 : 0.72;
    size_ = size_ > 0 ? size_ * std::pow(sizeGoal / size_, 1 - std::exp(-1.6 * dt)) : sizeGoal;
    lift_ += ((canopy ? 23.0 : 0.0) - lift_) * (1 - std::exp(-1.6 * dt));     // room for the parachutes
    north_ = normalize(reject(north_, up), anyPerpendicular(up));

    if (shot == Shot::Auto) {
        // While a rock is on its way, look past the vehicle towards it. When it lands,
        // cut to the side it hit.
        auto lookFrom = [&](const Vec3& offset) {
            const Vec3 want = normalize(reject(offset, up));
            const Vec3 east = normalize(reject(planet::groundRotation(sim.time()).unrotate(b->vel), up), {1, 0, 0}), south = cross(east, up);
            autoYaw_ = std::atan2(dot(want, south), -dot(want, east)) - 0.018 * clock_;
        };
        if (cutTime_ == clock_ && current_ == Shot::Chase && sim.incoming().empty() && aimedAt_ < 0 && !small) {
            // Film from the sunny side, a third of the way round, swapping sides at each cut
            const Vec3 lit = normalize(reject(sun, up), {1, 0, 0}), side = cross(up, lit) * (cuts_ % 2 ? 1.0 : -1.0);
            lookFrom(lit * 0.62 + side * 0.78);
            autoPitch_ = cuts_ % 2 ? 0.10 : -0.06;
            if (toStation(sim) < 2500) {        // the station belongs in the picture, behind the ship
                const Vec3 away = normalize(reject(pose.pos - Scene::stationPose(sim, blend).pos, up), {1, 0, 0}), across = cross(up, away);
                lookFrom(away * 0.72 + across * (dot(across, sun) < 0 ? -0.70 : 0.70));
                autoPitch_ = 0.16;
            }
        }
        if (b->heatFlux < 30000) entry_ = false;
        else if (!entry_ && b->heatFlux > 60000 && sim.incoming().empty()) {   // side-on, so the wake shows
            const Vec3 east = normalize(reject(planet::groundRotation(sim.time()).unrotate(b->vel), up), {1, 0, 0}), side = cross(east, up);
            lookFrom(side * (dot(side, sun) < 0 ? -1.0 : 1.0) - east * 0.7);
            autoPitch_ = 0.05;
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
            if (toStation(sim) < kThere) {        // on the station's truss
                const Pose s = Scene::stationPose(sim, blend);
                v.pos = s.pos + s.rot.rotate({-11.4, 8.0, 17.0});
                v.forward = normalize(middle - v.pos);
                v.up = s.rot.rotate({0, 1, 0});
                v.fov = clamp(2 * std::atan((len * 1.9 + 6) / 2 / length(middle - v.pos)) / kDeg, 0.6, 58);
                if (shot != Shot::Auto) turn(v);
                break;
            }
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
            if (shot != Shot::Auto) turn(v);
            break;
        }
        case Shot::BodyDown: case Shot::BodyUp: case Shot::Engines: case Shot::Staging: case Shot::Flap: {
            Mount m;
            if (!mount(current_, sim, m)) return;
            const bool alive = std::any_of(sim.bodies().begin(), sim.bodies().end(), [&](const Body& o) { return o.id == mountBody_ && o.status != BodyStatus::Destroyed; });
            if (mountBody_ >= 0 && !alive) { lostUntil_ = clock_ + 2.2; mountBody_ = -2; }   // the part it sat on is gone
            if (signalLost()) { noise_ = 1; return; }
            if (m.body->id != mountBody_) { if (mountBody_ != -1) cut_ = true; mountBody_ = m.body->id; }
            const Pose at = Scene::poseOf(sim, *m.body, blend);
            v.pos = at.pos + at.rot.rotate(m.pos - Vec3{0, m.body->cg, 0});
            v.forward = at.rot.rotate(m.look);
            v.up = at.rot.rotate(m.up);
            v.fov = m.fov;
            // Hull cameras carry a light for the night side
            const Vec3 out = at.rot.rotate(normalize(Vec3{m.pos.x, 0, m.pos.z}));
            v.lamp = std::max(m.lamp, 0.5 * (1 - smoothstep(-0.05, 0.25, dot(sun, up) < -0.05 ? -1.0 : dot(sun, out))));
            v.ear = Ear::Hull;
            turn(v);
            const Vec3 r = normalize(cross(v.forward, v.up)), u = cross(r, v.forward);
            v.forward = normalize(v.forward + (r * wobble(41, 0) + u * wobble(47, 1)) * (0.0035 * std::min(1.0, m.body->gLoad / 3 + m.body->dynamicPressure / 30000)));
            for (const Event& e : sim.events())
                if (e.type == EventType::Impact || e.type == EventType::Explosion) noise_ = std::max(noise_, 0.45 * (1 - (sim.time() - e.time) / 0.7));
            break;
        }
        case Shot::Pad:
            if (toStation(sim) < kThere) {        // next to the station's docking port, looking out
                const Pose s = Scene::stationPose(sim, blend);
                v.pos = s.pos + s.rot.rotate({22.6, 2.7, 5.4});
                v.forward = normalize(middle + axis * (len * 0.25) - v.pos);
                v.up = s.rot.rotate({0, 1, 0});
                v.fov = clamp(2 * std::atan(len * 0.8 / length(middle - v.pos)) / kDeg, 4, 68);
                if (shot != Shot::Auto) turn(v);
                break;
            }
            v.pos = {-50, 1.8, 104};
            if (length(pose.pos) > 6000 || pilot.phase() == Phase::Landing || pilot.phase() == Phase::Down) v.pos = planet::kLandingSite + Vec3{62, 2.0, 48};
            v.forward = normalize(middle - axis * (len * 0.06) - v.pos);
            v.up = {0, 1, 0};
            v.fov = clamp(2 * std::atan(len * 0.75 / length(middle - v.pos)) / kDeg + 4, 20, 72);
            if (shot != Shot::Auto) turn(v);
            v.pos += Vec3{wobble(37, 0), wobble(43, 1), wobble(39, 2)} * (0.05 * shake);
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
            v.fov = freeFov_;
            const double ground = length(v.pos + centre) - planet::kRadius;
            if (ground < 0.5) { v.pos += up * (0.5 - ground); freeAt_ += up * (0.5 - ground); }
            break;
        }
        case Shot::Orbit: case Shot::Cabin: case Shot::Seat: {
            // Nothing here moves by itself: the camera keeps its compass direction and height,
            // and only the person changes them.
            const Vec3 east = cross(north_, up);
            if (adopt_) {
                const Vec3 to = pose.pos + pose.rot.rotate(fromLocal(here_)) - middle;
                const Vec3 dir = normalize(to);
                yaw_ = yawGoal_ = std::atan2(dot(dir, east), dot(dir, north_)) + (yawGoal_ - yaw_);
                const double p = std::asin(clamp(dot(dir, up), -1, 1));
                pitchGoal_ = clamp(p + pitchGoal_ - pitch_, -1.5, 1.5); pitch_ = p;
                distance_ = clamp(length(to) / size_, 20, 400);
                distanceGoal_ = clamp(distance_, 45, 130);
                slide_ = slideGoal_ = 0;
                adopt_ = false;
            }
            const Vec3 focus = middle + axis * (len * slide_) + shift_ + up * lift_;
            const Vec3 flat = north_ * std::cos(yaw_) + east * std::sin(yaw_);
            const Vec3 dir = flat * std::cos(pitch_) + up * std::sin(pitch_);
            v.pos = focus + dir * (distance_ * size_);
            // Stay out of the hull when zoomed right in
            const Vec3 off = v.pos - middle;
            const double along = dot(off, axis), clear = b->modules.front().radius + 1.5;
            const Vec3 side = reject(off, axis);
            if (std::abs(along) < len / 2 + 1 && length(side) < clear) v.pos = middle + axis * along + normalize(side, reject(dir, axis)) * clear;
            const double ground = length(v.pos + centre) - planet::kRadius;
            if (ground < 1.5) v.pos += up * (1.5 - ground);
            v.forward = normalize(focus - v.pos);
            v.up = up * std::cos(pitch_) - flat * std::sin(pitch_);     // still well defined straight above
            v.fov = 42;
            v.pos += Vec3{wobble(31, 0), wobble(35, 1), wobble(33, 2)} * (0.03 * shake);
            break;
        }
        case Shot::Chase:
        default: {
            // Orbit around it in a frame that follows the flight path.
            const Quat g = planet::groundRotation(sim.time());
            const Vec3 vel = g.unrotate(b->vel);
            const Vec3 east = normalize(reject(vel, up), {1, 0, 0}), south = cross(east, up);
            const double slow = autoYaw_ + 0.018 * clock_;
            const Vec3 look = middle - axis * (len * 0.20 * aim_);   // leave room for the flame
            const Vec3 dir = (east * -std::cos(slow) + south * std::sin(slow)) * std::cos(autoPitch_) + up * std::sin(autoPitch_);
            double d = kDistance * (small ? 0.30 : len > 40 ? 1.35 : 0.72);
            if (sim.station() && sim.station()->link != Link::Free) d *= 1.8;      // the station too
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
    if (glide_ < 1) {
        // Go round the outside of the rocket, never through it
        glide_ = std::min(1.0, glide_ + dt / 0.9);
        const double t = smoothstep(0, 1, glide_);
        const Local to = toLocal(pose.rot.unrotate(v.pos - pose.pos));
        const Local mid{from_.angle + std::remainder(to.angle - from_.angle, 2 * kPi) * t, lerp(from_.y, to.y, t), lerp(from_.logR, to.logR, t)};
        v.pos = pose.pos + pose.rot.rotate(fromLocal(mid));
        const double ground = length(v.pos + centre) - planet::kRadius;
        if (ground < 1.5) v.pos += up * (1.5 - ground);
        const Quat look = nlerp(fromLook_, lookAlong(v.forward, v.up), t);
        v.forward = look.rotate({0, 1, 0});
        v.up = look.rotate({0, 0, 1});
        v.fov = lerp(fromFov_, v.fov, t);
    }
    here_ = toLocal(pose.rot.unrotate(v.pos - pose.pos));
    view_ = v;
}

}  // namespace salvus
