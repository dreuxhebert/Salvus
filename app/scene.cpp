#include "scene.hpp"

namespace salvus {

void Scene::reset() {
    particles_.clear();
    scars_.clear();
    gaps_.clear();
    shield_ = 1;
    seen_ = 0;
    flash_ = shake_ = legs_ = arm_ = blastPower_ = cover_ = ring_ = 0;
}

const char* name(Daylight d) {
    switch (d) {
        case Daylight::Morning: return "Morning";
        case Daylight::Noon: return "Day";
        case Daylight::Sunset: return "Sunset";
        case Daylight::Twilight: return "Twilight";
        case Daylight::Count: break;
    }
    return "";
}

Vec3 Scene::sunDirection(double time, Daylight d) {
    // Fixed among the stars, so it moves across the sky as the planet turns.
    struct Place { double height, bearing; };     // degrees; bearing from east towards south
    static const Place places[] = {{13, 12}, {46, 40}, {5, 168}, {-4.2, 14}};
    const Place p = places[int(d)];
    const double h = p.height * kDeg, b = p.bearing * kDeg;
    return planet::groundRotation(time).unrotate({std::cos(h) * std::cos(b), std::sin(h), std::cos(h) * std::sin(b)});
}

Pose Scene::poseOf(const Sim& sim, const Body& b, double blend) {
    const double t = sim.time() - Sim::kStep * (1 - blend);
    const Quat g = planet::groundRotation(t).conj();
    return {planet::toGround(lerp(b.prevPos, b.pos, blend), t), normalize(g * nlerp(b.prevRot, b.rot, blend))};
}

Pose Scene::stationPose(const Sim& sim, double blend) {
    const Station& s = *sim.station();
    const double back = Sim::kStep * (1 - blend), t = sim.time() - back;
    return {planet::toGround(s.pos - s.vel * back, t), normalize(planet::groundRotation(t).conj() * s.rot)};
}

// The sim says how much of the heat shield is left. Take the tiles off where it was hit.
void Scene::watchShield(const Sim& sim, size_t firstEvent) {
    for (const Body& b : sim.bodies()) {
        const int at = b.find(ModuleKind::Ship);
        if (at < 0) continue;
        const Module& m = b.modules[size_t(at)];
        const double lost = shield_ - m.shield;
        if (lost < 0.02) return;
        shield_ = m.shield;
        double angle = kPi / 2 - 0.25, y = 0.5 * m.length;
        for (const Hazard& h : sim.scenario().hazards)
            if (h.type == HazardType::ShieldDamage && std::abs(h.time - sim.time()) < 0.5) { angle = h.azimuth; y = h.height * m.length; }
        const Pose p = poseOf(sim, b, 1);
        for (size_t i = firstEvent; i < sim.events().size(); ++i) if (sim.events()[i].type == EventType::Impact) {
            const Vec3 local = p.rot.unrotate(sim.events()[i].pos - p.pos) + Vec3{0, b.cg - b.baseOf(at), 0};
            angle = std::atan2(local.z, local.x); y = local.y;
        }
        angle = clamp(angle, 0.5, kPi - 0.5);
        y = clamp(y, 1.5, m.length - 5);
        const Vec3 out{std::cos(angle), 0, std::sin(angle)}, on = out * m.radius + Vec3{0, y, 0};
        const double r = 0.45 + 2.0 * std::sqrt(lost);
        if (gaps_.size() == 4) gaps_.erase(gaps_.begin());
        gaps_.push_back({float(on.x), float(on.y), float(on.z), float(r)});
        const Vec3 vel = planet::groundRotation(sim.time()).unrotate(b.vel - planet::airVelocity(b.pos));
        // The particles still have this step to move
        particles_.shed(p.pos + p.rot.rotate(on + Vec3{0, b.baseOf(at) - b.cg, 0}) - vel * Sim::kStep, vel, p.rot.rotate(out), r, int(30 + 110 * lost));
        return;
    }
}

void Scene::afterStep(const Sim& sim, double dt) {
    const size_t before = seen_;
    for (; seen_ < sim.events().size(); ++seen_) {
        const Event& e = sim.events()[seen_];
        particles_.burst(e);
        if (e.type == EventType::Explosion) {
            blastPos_ = e.pos;
            blastPower_ = std::min(1.0, std::cbrt(e.size / 2e10));
        }
        if (e.type == EventType::Impact) {
            // Remember where it struck, in the coordinates of the part that was hit.
            double best = 1e9;
            for (const Body& b : sim.bodies()) {
                const Pose p = poseOf(sim, b, 1);
                const Vec3 local = p.rot.unrotate(e.pos - p.pos) + Vec3{0, b.cg, 0};
                double base = 0;
                for (const Module& m : b.modules) {
                    const Vec3 at = local - Vec3{0, base, 0};
                    const double d = std::abs(at.y - m.length / 2) - m.length / 2 + std::abs(std::hypot(at.x, at.z) - m.radius);
                    if (d < best && d < 60) {
                        best = d;
                        auto& list = scars_[{int(m.kind), 0}];
                        if (list.size() < 6) list.push_back({});
                        const double r = e.secret ? 0.12 + 0.12 * std::cbrt(e.size / 1e6) : 0.8 * std::cbrt(e.size / 1e6) + 0.3;
                        const Vec3 on = normalize(Vec3{at.x, 0, at.z}, {1, 0, 0}) * m.radius + Vec3{0, clamp(at.y, 0, m.length), 0};
                        list.back() = {float(on.x), float(on.y), float(on.z), float(r)};
                    }
                    base += m.length;
                }
            }
        }
    }
    watchShield(sim, before);
    blastPower_ *= std::exp(-dt * 1.7);
    particles_.update(dt);
    particles_.follow(sim, dt);
    const Body* s = sim.stack();
    const bool down = s && s->modules[size_t(s->find(ModuleKind::Ship))].legsDeployed;
    legs_ = clamp(legs_ + (down ? dt / 1.6 : -dt), 0, 1);
    cover_ = clamp(cover_ + (sim.panel().isOn(Switch::NoseCover) ? dt : -dt) / 9, 0, 1);
    ring_ = sim.station() ? sim.station()->ring : 0;
    arm_ = clamp(arm_ + (sim.time() > 1.0 ? dt / 6.0 : -dt), 0, 1);
}

void Scene::idle(const Sim& sim, double dt) {
    waited_ += dt;
    particles_.update(dt);
    particles_.follow(sim, dt);
}

void Scene::addBody(const Sim& sim, const Body& b, double blend, Frame& f) {
    if (b.status == BodyStatus::Destroyed) return;
    const Pose pose = poseOf(sim, b, blend);
    const double altitude = length(pose.pos + Vec3{0, planet::kRadius, 0}) - planet::kRadius;
    const Vec3 wind = planet::groundRotation(sim.time()).unrotate(b.vel - planet::airVelocity(b.pos));
    drawBody(b, pose, planet::atmosphere(altitude).pressure / planet::kSeaLevelPressure, sim.time(), wind, f);
}

void Scene::drawBody(const Body& b, const Pose& pose, double pressure, double time, const Vec3& wind, Frame& f) {
    // Shift so that the model origin (base of the stack) lands in the right place.
    auto at = [&](const Vec3& local) { return pose.pos + pose.rot.rotate(local - Vec3{0, b.cg, 0}); };

    double base = 0;
    const double glow = b.heatFlux > 40000 && b.active() ? clamp((b.heatFlux - 40000) / 380000, 0, 1) : 0;
    bool mainsOpen = false;
    for (const Module& m : b.modules) for (const Parachute& p : m.chutes) mainsOpen = mainsOpen || (p.main && p.working && p.inflation > 0.15);
    for (size_t i = 0; i < b.modules.size(); ++i) {
        const Module& m = b.modules[i];
        const Mesh* bell = m.kind == ModuleKind::Booster ? &models_.boosterBell : &models_.shipBell;
        DrawItem d;
        d.pos = at({0, base, 0});
        d.rot = pose.rot;
        d.mesh = m.kind == ModuleKind::Booster ? &models_.booster : m.kind == ModuleKind::Ship ? &models_.ship : &models_.capsule;
        d.heat = m.skinTemp;
        d.soot = m.propCapacity > 0 && m.kind != ModuleKind::Capsule ? 0.75 * (1 - m.prop / m.propCapacity) : 0;
        d.frost = m.propCapacity > 0 ? smoothstep(0.02, 0.25, m.prop / m.propCapacity) * (1 - smoothstep(60, 300, time)) : 0;
        d.plasma = std::pow(glow, 1.3) * 1.5;
        if (auto s = scars_.find({int(m.kind), 0}); s != scars_.end()) d.scars = s->second;
        if (m.kind == ModuleKind::Ship) d.gaps = gaps_;
        const bool around = insideCapsule && m.kind == ModuleKind::Capsule;
        if (!around) f.items.push_back(d);
        if (m.kind == ModuleKind::Capsule && !around) {
            DrawItem shield = d;
            shield.mesh = &models_.capsuleShield;
            f.items.push_back(shield);
            DrawItem cap = d;                       // folds back over the pilots' heads
            cap.mesh = &models_.noseCap;
            cap.scars.clear();
            cap.pos = at({0, base + 3.70, -1.20});
            cap.rot = pose.rot * axisAngle({1, 0, 0}, -smoothstep(0, 1, cover_) * 150 * kDeg);
            f.items.push_back(cap);
            if (cover_ > 0) {
                cap.mesh = &models_.dockRing;
                cap.pos = at({0, base + lerp(4.20, 4.90, ring_), 0});
                cap.rot = pose.rot;
                f.items.push_back(cap);
            }
        }

        for (size_t k = 0; k < m.flaps.size(); ++k) {
            const Flap& flap = m.flaps[k];
            if (flap.health < 0.1) continue;
            DrawItem plate = d;
            plate.mesh = &models_.flaps[k];
            plate.scars.clear();
            plate.gaps.clear();
            plate.pos = at({flap.hinge.x, base, flap.hinge.z});
            plate.rot = pose.rot * axisAngle({0, 1, 0}, flap.side * flap.fold());
            plate.scale.x = 0.3 + 0.7 * flap.health;     // what is left after a break
            f.items.push_back(plate);
        }
        // Steering jets: a short white puff from each nozzle that is open
        for (const Jet& jet : m.jets) {
            if (!jet.firing) continue;
            const double size = jet.thrust > 1000 ? 0.12 : 0.07;
            PlumeItem puff;
            puff.pos = at(jet.pos + Vec3{0, base, 0} - jet.push * (size * 2.6));
            puff.rot = lookAlong(pose.rot.rotate(jet.push), pose.rot.rotate(anyPerpendicular(jet.push)));
            puff.jets = {{0, 0, 0, 0.25f}};   // thin and faint next to a main engine
            puff.size = size;
            puff.spread = 0.35 + 0.35 * clamp(1 - pressure, 0, 1);
            puff.length = size * 28;
            f.plumes.push_back(puff);
        }

        // Engines: visible unless buried inside the stage below
        PlumeItem mains, small;
        mains.rot = small.rot = pose.rot;
        double mainPower = 0, smallPower = 0;
        for (const Engine& e : m.engines) {
            if (e.group == EngineGroup::Abort) {
                if (e.throttle > 0.02) { small.jets.push_back({float(e.pos.x), 0, float(e.pos.z), float(e.throttle)}); smallPower += e.throttle; }
                continue;
            }
            const bool main = e.group == EngineGroup::Main;
            const double len = main ? (m.kind == ModuleKind::Booster ? 1.35 : 1.75) : 0.7;
            const double hinge = main ? 1.0 : 0.9;   // height of the pivot above the module base
            DrawItem n;
            n.mesh = main ? bell : &models_.landingBell;
            const Quat swing = axisAngle({1, 0, 0}, e.gimbalZ) * axisAngle({0, 0, 1}, -e.gimbalX);
            const Vec3 pivot = Vec3{e.pos.x, base + hinge, e.pos.z};
            n.pos = at(pivot) + (pose.rot * swing).rotate({0, -len, 0});
            n.rot = pose.rot * swing;
            n.throttle = e.throttle;
            n.soot = e.usable() ? 0 : 1;
            f.items.push_back(n);
            if (e.throttle > 0.02) {
                PlumeItem& p = main ? mains : small;
                p.jets.push_back({float(e.pos.x), 0, float(e.pos.z), float(e.throttle)});
                (main ? mainPower : smallPower) += e.throttle;
            }
        }
        if (i == 0) {
            const double spread = clamp(1 - std::pow(pressure, 0.22), 0, 1);
            const Engine& e0 = m.engines[0];
            if (!mains.jets.empty()) {
                const Quat swing = axisAngle({1, 0, 0}, e0.gimbalZ) * axisAngle({0, 0, 1}, -e0.gimbalX);
                mains.rot = pose.rot * swing;
                mains.pos = at({0, base - (m.kind == ModuleKind::Booster ? 0.35 : 0.75), 0});
                mains.size = m.kind == ModuleKind::Booster ? 0.62 : 0.76;
                mains.length = (m.kind == ModuleKind::Booster ? 16 + 7.5 * std::sqrt(mainPower) * 2.2 : 15 + 7 * mainPower) * (1 + 1.3 * spread);
                mains.spread = spread;
                f.plumes.push_back(mains);
            }
            if (!small.jets.empty()) {
                small.pos = at({0, base + 0.2, 0});
                small.size = m.kind == ModuleKind::Capsule ? 0.21 : 0.32;
                small.length = (m.kind == ModuleKind::Capsule ? 17 : 11) * (1 + spread);
                small.spread = spread;
                f.plumes.push_back(small);
            }
        }

        if (m.kind == ModuleKind::Ship && (i == 0)) {
            const double s = smoothstep(0, 1, legs_);
            for (int k = 0; k < 4; ++k) {
                const double a = k * kPi / 2 + kPi / 4;
                // Folded up along the hull, swinging down and out
                const Quat q = axisAngle({0, 1, 0}, -a) * axisAngle({0, 0, 1}, -lerp(1, 146, s) * kDeg);
                DrawItem leg;
                leg.mesh = &models_.shipLeg;
                leg.pos = at({2.95 * std::cos(a), base + 1.55, 2.95 * std::sin(a)});
                leg.rot = pose.rot * q;
                f.items.push_back(leg);
            }
        }
        for (size_t c = 0; c < m.chutes.size(); ++c) {
            const Parachute& p = m.chutes[c];
            if (!p.deployed || (!p.working && p.inflation <= 0) || !b.active()) continue;
            if (!p.working || (!p.main && mainsOpen)) continue;  // drogues are cut loose
            const Vec3 back = normalize(-wind);
            const Vec3 e1 = anyPerpendicular(back), e2 = cross(back, e1);
            const int n = p.main ? 3 : 2;
            const double a = 2 * kPi * double(c) / n + 0.4;
            const double full = p.main ? 13.5 : 2.6;
            const double r = full * (0.12 + 0.88 * p.inflation * (0.97 + 0.03 * std::sin(time * 3 + double(c))));
            const Vec3 lean = normalize(back + (e1 * std::cos(a) + e2 * std::sin(a)) * (p.main ? 0.36 * p.inflation : 0.2));
            const double line = full * 3.0;
            DrawItem canopy;
            canopy.pos = at({0, base + m.length, 0}) + lean * line;
            canopy.rot = lookAlong(lean, e1);
            canopy.mesh = &models_.canopy;
            canopy.scale = {r, r * lerp(2.2, 1.0, p.inflation), r};
            f.items.push_back(canopy);
            canopy.mesh = &models_.lines;
            canopy.scale = {r, line / 3.0, r};
            f.items.push_back(canopy);
        }
        base += m.length;
    }
}

// The station with its wings towards the sun. From far away it is a bright star, like the real one.
void Scene::addStation(const Sim& sim, double blend, const View& view, Frame& f) {
    if (!sim.station()) return;
    const Pose p = stationPose(sim, blend);
    const double d = length(p.pos - view.pos);
    const Vec3 up = normalize(p.pos + Vec3{0, planet::kRadius, 0});
    const double day = smoothstep(-0.36, -0.32, dot(f.sun, up));          // it sees the sun long after the ground below has lost it
    DrawItem s;
    if (d > 2500) {
        if (d > 1.5e6 || day <= 0) return;
        s.mesh = &models_.ball;
        s.pos = p.pos;
        const double r = d * 0.0009;
        s.scale = {r, r, r};
        s.heat = 700 + 1900 * day;
        s.castsShadow = false;
        f.items.push_back(s);
        if (d > 30000) return;
    }
    s = {};
    s.pos = p.pos;
    s.rot = p.rot;
    s.lamp = 0.15 + 0.5 * (1 - day);
    s.mesh = &models_.station;
    f.items.push_back(s);
    if (!sim.station()->hatchOpen) { s.mesh = &models_.stationHatch; f.items.push_back(s); }
    // Panels lie in the plane of the truss and the wings' own long side. Turn that side across the light
    const Vec3 light = p.rot.unrotate(f.sun);
    s.mesh = &models_.stationWings;
    s.pos = p.pos + p.rot.rotate({-14, 10.5, 0});
    s.rot = p.rot * axisAngle({0, 0, 1}, std::atan2(-light.x, light.y));
    f.items.push_back(s);
}

void Scene::place(const View& view, Frame& f) {
    f.sun = sunDirection(f.time, daylight);
    const Vec3 up = normalize(view.pos + Vec3{0, planet::kRadius, 0});
    f.nearBase = length(view.pos - f.base) < 9000;             // unless it is far over the horizon
    if (length(view.pos) > 400000 || length(view.pos + Vec3{0, planet::kRadius, 0}) - planet::kRadius > 200000) return;
    const double dusk = 1 - smoothstep(0.02, 0.35, dot(f.sun, up));
    DrawItem g;
    g.lamp = 0.25 + 1.2 * dusk;
    g.fixed = true;
    g.frost = 0.8;
    f.flood = 1 - smoothstep(-0.02, 0.10, f.sun.y);
    for (const Mesh* m : {&models_.ground, &models_.plants, &models_.beach, &models_.beachPlants}) { g.mesh = m; f.items.push_back(g); }
    g.fixed = false;
    g.mesh = &models_.arm;
    g.pos = {-12.6 - (insideCapsule ? 2.2 : 0), 6.0 + 44 + 22 + 1.6, 0};     // its end reaches into the hull, which would show on board
    g.rot = axisAngle({0, 1, 0}, -smoothstep(0, 1, arm_) * 115 * kDeg);
    f.items.push_back(g);
}

void Scene::build(const Sim& sim, double blend, const View& view, Frame& f) {
    f.view = view;
    f.time = sim.time() - Sim::kStep * (1 - blend);
    f.sun = sunDirection(f.time, daylight);
    const Vec3 up = normalize(view.pos + Vec3{0, planet::kRadius, 0});
    const double camAlt = length(view.pos + Vec3{0, planet::kRadius, 0}) - planet::kRadius;

    const Body* main = sim.stack() ? sim.stack() : sim.crewBody();
    if (main) {
        f.wind = normalize(planet::groundRotation(f.time).unrotate(main->vel - planet::airVelocity(main->pos)));
        f.shadowCentre = poseOf(sim, *main, blend).pos;
    }
    for (const Body& b : sim.bodies()) addBody(sim, b, blend, f);
    addStation(sim, blend, view, f);

    place(view, f);

    for (const Incoming& in : sim.incoming()) for (const Body& b : sim.bodies()) {
        if (b.id != in.bodyId) continue;
        const Pose p = poseOf(sim, b, blend);
        const Vec3 closing = planet::groundRotation(f.time).unrotate(in.closing);
        DrawItem rock;
        rock.mesh = &models_.rock;
        rock.pos = p.pos + p.rot.rotate(in.point - Vec3{0, b.cg, 0}) - closing * (in.impactTime - f.time);
        rock.rot = axisAngle(normalize(Vec3{0.3, 0.8, 0.5}), f.time * 5);
        const double r = in.hazard.grain() ? in.radius : std::max(in.radius * 4, 0.6);   // rocks are drawn bigger than life so they can be seen
        rock.scale = {r, r, r};
        rock.heat = planet::atmosphere(planet::altitude(b.pos)).density > 0.0005 ? 2100 : 288;
        rock.castsShadow = false;
        f.items.push_back(rock);
    }

    // Light from the brightest engine cluster near the camera, or from an explosion
    double brightest = 0;
    for (const PlumeItem& p : f.plumes) {
        double power = 0;
        for (const Vector4& j : p.jets) power += j.w * p.size * p.size;
        if (power <= brightest) continue;
        brightest = power;
        f.firePos = p.pos + p.rot.rotate({0, -p.length * 0.22, 0});
        f.fireColor = Vec3{1.0, 0.58, 0.28} * (power * lerp(6000, 900, p.spread) * (0.94 + 0.06 * std::sin(f.time * 61) * std::sin(f.time * 37)));
    }
    if (blastPower_ > 0.02) {
        f.firePos = blastPos_;
        f.fireColor = Vec3{1.0, 0.6, 0.28} * (blastPower_ * 400000);
    }

    // The two lamps next to the ship's docking ring
    bool lit = false;
    if (sim.station() && main && brightest < 0.01 && blastPower_ <= 0.02 && sim.panel().isOn(Switch::DockingLights) && main->has(ModuleKind::Capsule)) {
        const Pose p = poseOf(sim, *main, blend);
        const Pose port = stationPose(sim, blend);
        const Vec3 lamp = p.pos + p.rot.rotate({0, main->totalLength() - main->cg - 0.8, 1.1});
        const double far = length(port.pos + port.rot.rotate(station::kPort) - lamp);
        if (far < 400) {
            f.firePos = lamp + p.rot.rotate({0, 1, 0}) * std::min(12.0, 0.4 * far);     // they shine ahead, not on the ship itself
            f.fireColor = Vec3{1.0, 0.95, 0.86} * (900 * clamp(far * far / 400, 0.004, 1));      // turned down on the way in
            lit = true;
        }
    }

    if (view.lamp >= 1 || (view.lamp > 0 && !lit && brightest < 0.01 && blastPower_ <= 0.02)) {
        f.firePos = view.pos;
        f.fireColor = Vec3{1.0, 0.95, 0.86} * (view.lamp * (view.lamp < 1 && dot(f.sun, up) > 0 ? 7000 : 1500));   // must hold its own against a daylight exposure
    }

    // Near the pad the tower should cast shadows too.
    if (camAlt < 600 && length(f.shadowCentre) < 300) { f.shadowCentre = {-10, 45, 0}; f.shadowRadius = 150; }
    else f.shadowRadius = 48;
    if (view.ear == Ear::Hull && camAlt > 600) f.shadowCentre = view.pos + view.forward * 25;
    if (!main) f.shadowCentre = view.pos + view.forward * 60;

    shake_ = 0;
    if (brightest > 0) {
        const double d = length(f.firePos - view.pos);
        shake_ = clamp(brightest / 3.6 * 90 / (d + 60), 0, 1) * std::min(1.0, planet::atmosphere(camAlt).density + 0.08);
    }
    shake_ = std::min(1.5, shake_ + blastPower_ * clamp(600 / (length(blastPos_ - view.pos) + 100), 0, 1.5));
    particles_.collect(f, Sim::kStep * (1 - blend), &models_.panel, &models_.rock, &models_.tile);
    f.time += waited_;
}

}  // namespace salvus
