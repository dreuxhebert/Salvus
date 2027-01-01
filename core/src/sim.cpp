#include "salvus/sim.hpp"

#include <algorithm>
#include "internal.hpp"
#include "salvus/mixer.hpp"

namespace salvus {

double Outcome::score() const {
    if (delivery) {
        // People first, those on the station included. Then the supplies, then the ship.
        const double home = ship == ShipFate::Recovered ? 20 : ship == ShipFate::Damaged || ship == ShipFate::Docked ? 13 : 0;
        return std::max(0.0, 60 * crewHealth + 20 * delivered + home - 60 * std::min(1.0, 2 * (1 - stationHull)));
    }
    double s = 60.0 * crewHealth;
    if (ship == ShipFate::Recovered) s += 40;
    if (ship == ShipFate::Damaged) s += 25;
    return s;
}

// ---- Setup ---------------------------------------------------------------------

void Sim::reset(const Scenario& scenario, uint64_t seed) {
    scenario_ = scenario;
    seed_ = seed;
    rng_ = Rng(seed);
    time_ = 0;
    nextId_ = 1;
    stagingJammed_ = stagingTried_ = false;
    bodies_.clear(); incoming_.clear(); events_.clear(); splits_.clear();
    strain_ = {};
    faint_ = 0;
    sensorRng_ = Rng(seed ^ 0x5EA5ull);
    dialRng_ = Rng(seed ^ 0xD1A1ull);
    luck_ = Rng(seed ^ 0x57A1CEull);
    gauges_ = {};
    pending_ = scenario.hazards;
    guesses_ = scenario.vary ? Guesses::draw(seed) : scenario.guesses;
    weather_ = scenario.strike ? Weather::draw(seed, guesses_[Guess::Gusts]) : Weather{};
    drawErrors();
    spared_ = !Rng(seed ^ 0x4117ull).chance(scenario.hitChance);
    outcome_ = {};
    touch_ = {};
    bellOff_ = {};
    vaneOff_ = {};
    outcome_.delivery = scenario.station;
    pad_ = {}; nav_ = {};
    duties_.clear(); notes_.clear();
    liftoff_ = -1;
    command[0] = command[1] = {};
    controls = {};

    Body b;
    b.id = nextId_++;
    if (scenario.start == StartPoint::Pad) {
        b.modules = {build(scenario.design.booster, guesses_), build(scenario.design.ship, guesses_), build(scenario.design.capsule, guesses_)};
        if (scenario.station) b.modules[1].dryMass += kSupplies;
        b.status = BodyStatus::Clamped;
        b.updateMassProperties();
        b.groundPos = {0, b.cg + 6.0, 0};  // sits on the launch mount
        b.groundRot = lookAlong({0, 1, 0}, {-1, 0, 0});
        b.pos = planet::toInertial(b.groundPos, 0);
        b.vel = planet::airVelocity(b.pos);
        b.rot = b.groundRot;
    } else if (scenario.landing) {
        b = comingHome();
        onPaper_ = build(scenario.design.booster);
    } else {
        b.modules = {build(scenario.design.ship, guesses_), build(scenario.design.capsule, guesses_)};
        b.modules[0].fill(14000);
        b.updateMassProperties();
        // A circular orbit whose ground track passes over the base a while from now.
        const double arrival = rng_.range(4300, 5000);
        const double r = planet::kRadius + 220000;
        const double rate = std::sqrt(planet::pull(r) / (r * r * r));
        const Quat later = planet::groundRotation(arrival);
        const Vec3 over = later.rotate({0, 1, 0}), east = later.rotate({1, 0, 0});
        const Vec3 up = axisAngle(cross(over, east), -rate * arrival).rotate(over);
        const Vec3 ahead = cross(cross(over, east), up);
        b.pos = up * r;
        b.vel = ahead * (rate * r);
        b.rot = lookAlong(ahead, -up);
    }
    b.prevPos = b.pos;
    b.prevRot = b.rot;
    bodies_.push_back(b);
    if (scenario.station) placeStation(seed);
    readGauges();
    resetPanel();
}

const Body* Sim::stack() const {
    for (const Body& b : bodies_) if (b.has(scenario_.landing ? ModuleKind::Booster : ModuleKind::Ship) && b.status != BodyStatus::Destroyed) return &b;
    return nullptr;
}
const Body* Sim::capsule() const {
    for (const Body& b : bodies_)
        if (b.has(ModuleKind::Capsule) && b.modules.size() == 1 && b.status != BodyStatus::Destroyed) return &b;
    return nullptr;
}
const Body* Sim::crewBody() const {
    for (const Body& b : bodies_) if (b.has(ModuleKind::Capsule) && b.status != BodyStatus::Destroyed) return &b;
    return nullptr;
}
Body* Sim::findById(int id) {
    for (Body& b : bodies_) if (b.id == id) return &b;
    return nullptr;
}

void Sim::emit(EventType type, const Body& b, const std::string& text, double size) {
    Event e;
    e.time = time_;
    e.type = type;
    e.pos = planet::toGround(b.pos, time_);
    e.vel = planet::groundRotation(time_).unrotate(b.vel - planet::airVelocity(b.pos));
    e.size = size;
    e.text = text;
    events_.push_back(e);
}

// ---- Main loop -------------------------------------------------------------------

void Sim::step() {
    if (useMixer) mixSwitches(command, controls);
    handleSwitches();
    if (!scenario_.landing) updateSystems();
    if (scenario_.strike && !scenario_.landing) {
        const Body* s = stack();
        if (!spared_ && strikeAt_ > 1e17 && grain_.size <= 0 && s && orbitOf(s->pos, s->vel).perigee > 150000) drawStrike();
        if (time_ >= strikeAt_ - 3) launchStrike();
    }

    for (size_t i = 0; i < pending_.size();) {
        if (time_ >= pending_[i].time) {
            const Hazard h = pending_[i];
            pending_.erase(pending_.begin() + long(i));
            inject(h);
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < incoming_.size();) {
        if (time_ >= incoming_[i].impactTime) {
            const Incoming in = incoming_[i];
            incoming_.erase(incoming_.begin() + long(i));
            Body* b = findById(in.bodyId);
            if (b && b->status != BodyStatus::Destroyed && in.module < int(b->modules.size())) {
                hit(*b, in);
            }
        } else {
            ++i;
        }
    }

    // Bodies can be added while stepping (a capsule thrown clear), so index, don't iterate.
    for (size_t i = 0; i < bodies_.size(); ++i) {
        const bool isCapsule = bodies_[i].modules.size() == 1 && bodies_[i].has(ModuleKind::Capsule);
        const int seat = bodies_[i].has(ModuleKind::Ship) || scenario_.landing ? kStack : isCapsule ? kCapsule : kNobody;
        bodies_[i].prevPos = bodies_[i].pos;
        bodies_[i].prevRot = bodies_[i].rot;
        if (bodies_[i].status == BodyStatus::Destroyed) continue;
        if (bodies_[i].atRest()) {
            bodies_[i].pos = planet::toInertial(bodies_[i].groundPos, time_ + kStep);
            bodies_[i].vel = planet::airVelocity(bodies_[i].pos);
            bodies_[i].rot = planet::groundRotation(time_ + kStep) * bodies_[i].groundRot;
            continue;
        }
        if (bodies_[i].status == BodyStatus::Docked) { holdDocked(bodies_[i], time_ + kStep); updateLink(bodies_[i]); }
        else stepBody(bodies_[i], seat);
        if (bodies_[i].has(ModuleKind::Capsule)) {
            updateCabin(bodies_[i].modules.back(), planet::atmosphere(planet::altitude(bodies_[i].pos)).pressure, bodies_[i].has(ModuleKind::Ship));
            updateCrew(bodies_[i]);
        }
        updateHeat(bodies_[i]);
        updateDamage(bodies_[i]);
        if (bodies_[i].status == BodyStatus::Flying) checkGround(bodies_[i]);
    }
    if (scenario_.station) {
        moveStation(time_ + kStep);
        // The ring needs an open nose cover to reach out
        if (station_.link == Link::Free) station_.ring = clamp(station_.ring + (pressed(Switch::DockingRing) && pressed(Switch::NoseCover) ? 1 : -1) * kStep / 30, 0, 1);
        for (size_t i = 0; i < bodies_.size(); ++i) if (bodies_[i].status == BodyStatus::Flying) meetStation(bodies_[i]);
    }
    checkSplits();
    time_ += kStep;
    updateOutcome();
    readGauges();
    updateNavigation();
    if (scenario_.landing) { updateSeen(); return; }
    updateNav();
    if (++panelTick_ % 5 == 0) { updatePanel(); updateDuties(); }
    updateSeen();
}

void Sim::stepBody(Body& b, int seat) {
    b.updateMassProperties();
    if (const double alt = planet::altitude(b.pos); !weather_.still() && alt < 200000) {
        b.wind = fromLocal(b.pos, weather_.wind(alt, time_));
        b.thick = weather_.density(alt);
    }
    Vec3 force, torque;  // body frame, constant over the step
    // Without a running computer nothing steers and nothing burns. The ship's own valves need power too.
    const bool answers = !scenario_.strike || scenario_.landing || (systems_.computer() && (seat == kCapsule || systems_.power()));
    if (!answers) seat = kNobody;
    if (useMixer) {
        const Body* known = seat == kNobody ? &b : seen(Seat(seat));
        mixFlight(known ? *known : b, seat == kNobody ? nullptr : &command[seat], rng_, controls);
    }
    runEngines(b, seat, force, torque);
    if (scenario_.landing) watchBooster(b);
    force += b.sloshForce;
    torque += b.sloshTorque;

    if (b.status == BodyStatus::Clamped) {
        // The clamps let go once the engines are pulling more than the weight.
        if (force.y < b.mass * planet::kG0 * 1.08) {
            b.pos = planet::toInertial(b.groundPos, time_ + kStep);
            b.vel = planet::airVelocity(b.pos);
            b.rot = planet::groundRotation(time_ + kStep) * b.groundRot;
            return;
        }
        b.status = BodyStatus::Flying;
        liftoff_ = time_;
        emit(EventType::Liftoff, b, "Liftoff");
    }

    // Leaks push the vehicle sideways.
    double base = 0;
    for (Module& m : b.modules) {
        for (const Tank& t : m.tanks) {
            if (t.jet <= 0) continue;
            const Vec3 f = t.holeDir * -t.jet;
            const Vec3 arm = t.holePoint + Vec3{0, base - b.cg, 0};
            force += f;
            torque += cross(arm, f);
        }
        base += m.length;
    }

    // Parachutes open over a few seconds and tear if opened too fast.
    double chuteArea = 0;
    for (Module& m : b.modules) for (Parachute& c : m.chutes) {
        if (!c.deployed || !c.working) continue;
        c.inflation = std::min(1.0, c.inflation + kStep / (c.main ? 5.0 : 1.5));
        if (b.dynamicPressure > c.maxPressure && c.inflation > 0.15) {
            c.working = false;
            emit(EventType::ChuteTorn, b, c.main ? "Main parachute torn off" : "Drogue parachute torn off");
            continue;
        }
        chuteArea += c.dragArea * (0.03 + 0.97 * c.inflation * c.inflation);
    }
    const double chuteArm = b.totalLength() - b.cg;

    struct Rate { Vec3 v, a, alpha; Quat dq; };
    auto derivative = [&](const Vec3& pos, const Vec3& vel, const Quat& rot, const Vec3& spin) {
        Load air = airLoads(b, pos, vel, rot, spin);
        if (chuteArea > 0) {
            const Vec3 wind = vel - planet::airVelocity(pos) - b.wind;
            const double rho = planet::atmosphere(planet::altitude(pos)).density * b.thick;
            const Vec3 pull = wind * (-0.5 * rho * chuteArea * length(wind));
            air.force += pull;
            // Lines go slack rather than jerk, so the turning moment is softened.
            air.torque += cross(Vec3{0, chuteArm, 0}, rot.unrotate(pull)) * 0.35 - spin * (b.inertiaSide * 0.8);
        }
        const Vec3 total = torque + air.torque;
        const Vec3 I{b.inertiaSide, b.inertiaRoll, b.inertiaSide};
        const Vec3 gyro = cross(spin, Vec3{I.x * spin.x, I.y * spin.y, I.z * spin.z});
        const Quat half = rot * Quat{0, spin.x * 0.5, spin.y * 0.5, spin.z * 0.5};
        return Rate{vel, (rot.rotate(force) + air.force) / b.mass + planet::gravity(pos),
                    {(total.x - gyro.x) / I.x, (total.y - gyro.y) / I.y, (total.z - gyro.z) / I.z}, half};
    };
    auto advance = [](const Quat& q, const Quat& d, double h) {
        return normalize(Quat{q.w + d.w * h, q.x + d.x * h, q.y + d.y * h, q.z + d.z * h});
    };

    // Classic fourth-order Runge-Kutta.
    const double h = kStep;
    const Vec3 p0 = b.pos, v0 = b.vel, w0 = b.spin;
    const Quat q0 = b.rot;
    const Rate k1 = derivative(p0, v0, q0, w0);
    const Rate k2 = derivative(p0 + k1.v * (h / 2), v0 + k1.a * (h / 2), advance(q0, k1.dq, h / 2), w0 + k1.alpha * (h / 2));
    const Rate k3 = derivative(p0 + k2.v * (h / 2), v0 + k2.a * (h / 2), advance(q0, k2.dq, h / 2), w0 + k2.alpha * (h / 2));
    const Rate k4 = derivative(p0 + k3.v * h, v0 + k3.a * h, advance(q0, k3.dq, h), w0 + k3.alpha * h);
    b.pos = p0 + (k1.v + 2 * k2.v + 2 * k3.v + k4.v) * (h / 6);
    b.vel = v0 + (k1.a + 2 * k2.a + 2 * k3.a + k4.a) * (h / 6);
    b.spin = w0 + (k1.alpha + 2 * k2.alpha + 2 * k3.alpha + k4.alpha) * (h / 6);
    const Quat dq{(k1.dq.w + 2 * k2.dq.w + 2 * k3.dq.w + k4.dq.w) / 6, (k1.dq.x + 2 * k2.dq.x + 2 * k3.dq.x + k4.dq.x) / 6,
                  (k1.dq.y + 2 * k2.dq.y + 2 * k3.dq.y + k4.dq.y) / 6, (k1.dq.z + 2 * k2.dq.z + 2 * k3.dq.z + k4.dq.z) / 6};
    b.rot = advance(q0, dq, h);

    // Instruments
    const Vec3 wind = airspeed(b);
    const planet::Air air = planet::atmosphere(planet::altitude(b.pos));
    const double speed = length(wind);
    b.dynamicPressure = 0.5 * air.density * b.thick * speed * speed;
    b.mach = speed / air.soundSpeed;
    b.angleOfAttack = speed > 1 ? angleBetween(b.rot.rotate({0, 1, 0}), wind) : 0;
    // Away from the centre of mass, turning adds its own g.
    b.felt = q0.unrotate(k1.a - planet::gravity(p0));
    updateSwing(b, b.felt, k1.alpha);
    updateBend(b);
    if (const int cabin = b.find(ModuleKind::Capsule); cabin >= 0) {
        const Vec3 arm{0, b.baseOf(cabin) + b.modules[size_t(cabin)].cg() - b.cg, 0};
        b.felt += cross(k1.alpha, arm) + cross(w0, cross(w0, arm));
    }
    b.felt = b.felt / planet::kG0;
    b.gLoad = length(b.felt);
    b.disturbance = airLoads(b, b.pos, b.vel, b.rot, b.spin).torque;
}

// ---- Separation -------------------------------------------------------------------------

int Sim::split(int index, int firstModule, double pushSpeed) {
    Body& low = bodies_[size_t(index)];
    Body top;
    top.id = nextId_++;
    top.modules.assign(low.modules.begin() + firstModule, low.modules.end());
    const double topBase = low.baseOf(firstModule), oldCg = low.cg;
    const Vec3 oldPos = low.pos, oldVel = low.vel;
    low.modules.erase(low.modules.begin() + firstModule, low.modules.end());
    low.updateMassProperties();
    top.updateMassProperties();
    const Vec3 axis = low.rot.rotate({0, 1, 0});
    const Vec3 worldSpin = low.rot.rotate(low.spin);
    const Vec3 dLow = axis * (low.cg - oldCg), dTop = axis * (topBase + top.cg - oldCg);
    const double total = low.mass + top.mass;
    low.pos = oldPos + dLow;
    top.pos = oldPos + dTop;
    low.vel = oldVel + cross(worldSpin, dLow) - axis * (pushSpeed * top.mass / total);
    top.vel = oldVel + cross(worldSpin, dTop) + axis * (pushSpeed * low.mass / total);
    top.rot = low.rot;
    top.spin = low.spin;
    top.status = BodyStatus::Flying;
    low.prevPos = low.pos; top.prevPos = top.pos;
    low.prevRot = top.prevRot = top.rot;
    top.gLoad = low.gLoad; top.dynamicPressure = low.dynamicPressure;
    splits_.push_back({low.id, top.id, time_});
    bodies_.push_back(top);
    return int(bodies_.size()) - 1;
}

// Freshly split bodies can drift back together: the one in front meets the wind, the one
// behind hides in its wake.
void Sim::checkSplits() {
    for (size_t s = 0; s < splits_.size();) {
        Body *low = findById(splits_[s].low), *top = findById(splits_[s].top);
        if (time_ - splits_[s].time > 20 || !low || !top || low->status != BodyStatus::Flying || top->status != BodyStatus::Flying) {
            if (low) low->drafting = 0;
            splits_.erase(splits_.begin() + long(s));
            continue;
        }
        Split& pair = splits_[s++];
        const Vec3 y{0, 1, 0}, axis = low->rot.rotate(y);
        const double lowLength = low->totalLength(), topLength = top->totalLength();
        const double lowRadius = low->modules.back().radius, topRadius = top->modules.front().radius;
        // Look for a rim point of either end that is inside the other vehicle.
        double depth = -1e9;
        Vec3 where;
        for (int i = 0; i < 9; ++i) {
            const double a = i * kPi / 4, r = i < 8 ? 0.95 : 0;
            const Vec3 rim{r * std::cos(a), 0, r * std::sin(a)};
            const Vec3 p = top->pos + top->rot.rotate(rim * topRadius + y * -top->cg);
            const Vec3 inLow = low->rot.unrotate(p - low->pos) + y * low->cg;
            if (inLow.y > 0 && std::hypot(inLow.x, inLow.z) < lowRadius && lowLength - inLow.y > depth) { depth = lowLength - inLow.y; where = p; }
            const Vec3 q = low->pos + low->rot.rotate(rim * lowRadius + y * (lowLength - low->cg));
            const Vec3 inTop = top->rot.unrotate(q - top->pos) + y * top->cg;
            if (inTop.y < topLength && std::hypot(inTop.x, inTop.z) < topRadius && inTop.y > depth) { depth = inTop.y; where = q; }
        }
        const double shelter = std::min(1.0, topRadius * topRadius / (lowRadius * lowRadius));
        low->drafting = depth > -1e8 ? shelter * clamp(1 + depth / 30, 0, 1) : 0;
        if (depth <= 0) continue;

        const Vec3 toLow = where - low->pos, toTop = where - top->pos;
        const Vec3 gap = top->vel + cross(top->rot.rotate(top->spin), toTop) - low->vel - cross(low->rot.rotate(low->spin), toLow);
        const double closing = -dot(gap, axis);
        const Vec3 turnLow = cross(toLow, axis), turnTop = cross(toTop, axis);
        if (closing > 0) {
            // Metal crumples: only a tenth of the speed comes back.
            const double push = 1.1 * closing / (1 / low->mass + 1 / top->mass + dot(turnLow, turnLow) / low->inertiaSide + dot(turnTop, turnTop) / top->inertiaSide);
            low->vel -= axis * (push / low->mass);
            top->vel += axis * (push / top->mass);
            low->spin -= low->rot.unrotate(turnLow) * (push / low->inertiaSide);
            top->spin += top->rot.unrotate(turnTop) * (push / top->inertiaSide);
        }
        const double total = low->mass + top->mass;
        low->pos -= axis * (depth * top->mass / total);
        top->pos += axis * (depth * low->mass / total);
        // One that keeps leaning on the other has already done its damage.
        const bool leaning = time_ - pair.touched < 0.3;
        pair.touched = time_;
        if (closing < 1 || leaning) continue;

        emit(EventType::Damage, *top, std::string(name(top->modules.front().kind)) + " and " + (low->modules.back().kind == ModuleKind::Booster ? "booster" : "ship") + format(" collided at %.1f m/s", closing), 0.5 * low->mass * top->mass / total * closing * closing);
        Module &under = low->modules.back(), &over = top->modules.front();
        under.hull -= 0.05 * closing;
        over.hull -= 0.05 * closing;
        if (over.kind == ModuleKind::Capsule) { over.shield = std::max(0.0, over.shield - 0.1 * closing); continue; }
        int dead = 0;
        for (Engine& e : over.engines) if (e.usable() && rng_.chance(0.12 * closing)) { e.health = 0; ++dead; }
        over.brokenLines += dead;
        if (dead) emit(EventType::Damage, *top, format(dead > 1 ? "%.0f engines crushed" : "%.0f engine crushed", dead));
        if (dead && rng_.chance(0.3)) ignite(*top, over, 0.2, "Ship engine bay on fire");
    }
}

void Sim::handleSwitches() {
    // Buttons pressed on the panel count like orders from the flight computer. They act once.
    const Body* whole = stack();
    const bool booster = whole && whole->has(ModuleKind::Booster), aboard = whole && whole->has(ModuleKind::Capsule);
    if ((pressed(Switch::SplitStage) || pressed(Switch::BackupSplit)) && booster && !(stagingJammed_ && stagingTried_)) controls.separateStage = true;
    if (pressed(Switch::Escape) && aboard) controls.separateCapsule = true;
    if (whole && whole->status == BodyStatus::Docked) controls.separateCapsule = false;      // held at both ends
    if (controls.separateStage && booster) flipped(Switch::SplitStage);
    if (controls.separateCapsule && aboard) flipped(Switch::Escape);
    if (controls.separateCapsule) {
        for (size_t i = 0; i < bodies_.size(); ++i) {
            const int cap = bodies_[i].find(ModuleKind::Capsule);
            if (cap <= 0 || !bodies_[i].active()) continue;
            const int top = split(int(i), cap, 3.0);
            emit(EventType::CapsuleSeparation, bodies_[size_t(top)], "Capsule away");
            break;
        }
    }
    if (controls.separateStage) {
        for (size_t i = 0; i < bodies_.size(); ++i) {
            if (!bodies_[i].has(ModuleKind::Booster) || !bodies_[i].has(ModuleKind::Ship) || bodies_[i].status != BodyStatus::Flying) continue;
            if (stagingJammed_) {
                if (!stagingTried_) emit(EventType::StagingFailed, bodies_[i], "Stage separation failed");
                stagingTried_ = true;
                break;
            }
            const int top = split(int(i), 1, 4.0);
            emit(EventType::Staging, bodies_[size_t(top)], "Stage separation");
            break;
        }
    }
    controls.separateCapsule = controls.separateStage = false;
    command[kStack].separateCapsule = command[kStack].separateStage = false;
    for (Body& b : bodies_) {
        if (b.modules.size() != 1 || !b.has(ModuleKind::Capsule) || b.status != BodyStatus::Flying) continue;
        bool openedMain = false, openedDrogue = false;
        std::vector<Parachute>& chutes = b.modules[0].chutes;
        for (size_t i = 0; i < chutes.size(); ++i) {
            Parachute& p = chutes[i];
            if (p.deployed || !(controls.chutes[i] || pressed(p.main ? Switch::Mains : Switch::Drogues))) continue;
            if (!p.working) continue;
            p.deployed = true;
            (p.main ? openedMain : openedDrogue) = true;
        }
        // The panel shows a set as out once all of it is
        if (chutes[0].deployed && chutes[1].deployed) flipped(Switch::Drogues);
        if (chutes[2].deployed && chutes[3].deployed && chutes[4].deployed) flipped(Switch::Mains);
        if (openedMain) emit(EventType::ChuteOpen, b, "Main parachutes out");
        if (openedDrogue) emit(EventType::ChuteOpen, b, "Drogue parachutes out");
    }
}

// ---- Coming home ---------------------------------------------------------------------------

void Sim::checkGround(Body& b) {
    if (planet::altitude(b.pos) > 200) return;
    const Vec3 g = planet::toGround(b.pos, time_ + kStep);
    const Quat rot = planet::groundRotation(time_ + kStep).conj() * b.rot;
    const Vec3 up = normalize(g + Vec3{0, planet::kRadius, 0});
    // Lowest corner of the stack
    double lowest = 1e9, base = 0;
    for (const Module& m : b.modules) {
        const double legs = m.hasLegs && m.legsDeployed && base == 0 ? 2.5 : 0;
        const Vec3 axis = rot.rotate({0, 1, 0});
        const double tilt = std::sqrt(std::max(0.0, 1 - dot(axis, up) * dot(axis, up)));
        for (double y : {base - legs, base + m.length}) {
            const Vec3 c = g + axis * (y - b.cg);
            lowest = std::min(lowest, length(c + Vec3{0, planet::kRadius, 0}) - planet::kRadius - tilt * m.radius);
        }
        base += m.length;
    }
    if (lowest > 0) return;

    const Vec3 v = planet::groundRotation(time_ + kStep).unrotate(b.vel - planet::airVelocity(b.pos));
    const double down = -dot(v, up), slide = length(reject(v, up)), speed = length(v);
    const double tilt = angleBetween(rot.rotate({0, 1, 0}), up);
    const bool water = planet::isWater(g);
    const int cap = b.find(ModuleKind::Capsule), ship = scenario_.landing ? 0 : b.find(ModuleKind::Ship);
    if (!touch_.happened) touch_ = {true, water, down, slide, tilt, std::hypot(g.x - planet::kLandingSite.x, g.z - planet::kLandingSite.z)};

    auto hurtCrew = [&](double safe, double fatal) {
        if (cap < 0) return;
        const double x = clamp((speed - safe) / (fatal - safe), 0, 1);
        outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - x * std::sqrt(x));
    };
    auto rest = [&](BodyStatus s) {
        b.status = s;
        b.groundPos = g - up * lowest;
        b.groundRot = rot;
        b.spin = {};
        b.pos = planet::toInertial(b.groundPos, time_ + kStep);
        b.vel = planet::airVelocity(b.pos);
        for (Module& m : b.modules) for (Engine& e : m.engines) e.throttle = 0;
        b.dynamicPressure = b.heatFlux = b.angleOfAttack = b.mach = 0;
        b.gLoad = 1;
    };

    if (b.modules.size() == 1 && cap == 0) {
        hurtCrew(water ? 10.5 : 9.5, water ? 32 : 24);
        if (speed > (water ? 40 : 30)) { explode(b, "Capsule hit the surface"); return; }
        rest(water ? BodyStatus::Floating : BodyStatus::Landed);
        // It bobs upright in water and settles on its shield on land.
        b.groundRot = lookAlong(up, rot.rotate({0, 0, 1}));
        b.groundPos = up * (planet::kRadius + b.cg - (water ? 0.9 : 0)) - Vec3{0, planet::kRadius, 0};
        emit(water ? EventType::Splashdown : EventType::Touchdown, b, format(water ? "Capsule splashdown at %.1f m/s" : "Capsule touchdown at %.1f m/s", speed));
        return;
    }
    if (ship == 0) {
        Module& m = b.modules[0];
        const std::string who = name(m.kind);
        const bool upright = tilt < 14 * kDeg;
        if (water) {
            if (down < 9 && slide < 8 && tilt < 30 * kDeg) {
                hurtCrew(9, 24);
                rest(BodyStatus::Floating);
                emit(EventType::Splashdown, b, who + format(" ditched at %.1f m/s", speed));
                return;
            }
        } else if (m.legsDeployed && upright && down < 10 && slide < 5) {
            const double firm = std::max(down / (0.5 * m.limits.legSpeed), slide / 3.0) + (1 - m.legs) * 0.6;
            if (firm > 1.0) m.hull = std::max(0.05, m.hull - 0.35 * firm);
            if (firm < 2.0 && !(m.legs < 0.35 && rng_.chance(0.7))) {
                hurtCrew(10, 24);
                rest(BodyStatus::Landed);
                emit(EventType::Touchdown, b, who + format(" touchdown at %.1f m/s", speed));
                return;
            }
            // Legs gave way: it topples. Slow enough that the cabin may hold.
            if (cap >= 0) outcome_.crewHealth = std::max(0.0, outcome_.crewHealth - 0.35);
        }
        emit(EventType::Crash, b, who + format(" crashed at %.0f m/s", speed), 1e6);
        explode(b, who + " destroyed");
        return;
    }
    emit(EventType::Crash, b, std::string(name(b.modules[0].kind)) + format(" hit the surface at %.0f m/s", speed), 1e6);
    explode(b, std::string(name(b.modules[0].kind)) + " destroyed");
}

void Sim::updateOutcome() {
    if (outcome_.finished) return;
    if (scenario_.landing) {
        const Body* b = stack();
        outcome_.finished = !b || b->atRest() || time_ > 1000;
        if (!b || b->status == BodyStatus::Floating) outcome_.ship = ShipFate::Lost;
        else if (b->status == BodyStatus::Landed) outcome_.ship = b->modules[0].hull > 0.7 && b->modules[0].legs > 0.6 ? ShipFate::Recovered : ShipFate::Damaged;
        return;
    }
    if (scenario_.station) {
        outcome_.delivered = station_.unloaded;
        outcome_.stationHull = station_.hull;
        // Safe behind the station's hatch, and the ship stays where it is
        if (station_.crewInside && outcome_.crewHealth > 0) {
            const Body* ship = stack();
            if (ship && ship->status == BodyStatus::Docked && !pressed(Switch::DockingHooks)) return;     // letting go of it
            if (station_.link == Link::Free && ship && time_ - station_.linkedAt < 300) return;
            outcome_.ship = ship && ship->status == BodyStatus::Docked ? ShipFate::Docked : ShipFate::Lost;
            outcome_.crew = outcome_.crewHealth > 0.75 ? CrewFate::Safe : CrewFate::Injured;
            outcome_.finished = true;
            return;
        }
    }
    const double provisions = scenario_.station ? 200000 : 30000;     // s
    const Body *s = stack(), *c = crewBody();
    if (!s) outcome_.ship = ShipFate::Lost;
    else if (s->status == BodyStatus::Floating) outcome_.ship = ShipFate::Lost;  // salt water ruins it
    else if (s->status == BodyStatus::Landed) {
        const Module& m = s->modules[size_t(s->find(ModuleKind::Ship))];
        bool clean = m.hull > 0.7 && m.legs > 0.6 && m.shield > 0.7;
        for (const Engine& e : m.engines) clean = clean && e.usable();
        outcome_.ship = clean ? ShipFate::Recovered : ShipFate::Damaged;
    }
    // A capsule left circling with nothing to brake with runs out of air.
    if (c && !c->atRest() && c->modules.size() == 1 && outcome_.crewHealth > 0 && time_ > 9000 && !c->modules[0].fed() &&
        orbitOf(c->pos, c->vel).perigee > 110000) {
        outcome_.crewHealth = 0;
        emit(EventType::Note, *c, "Stranded in orbit: the air has run out");
    }
    if (!c || outcome_.crewHealth <= 0) { outcome_.crew = CrewFate::Lost; outcome_.crewHealth = 0; }
    else if (c->atRest()) outcome_.crew = outcome_.crewHealth > 0.75 ? CrewFate::Safe : CrewFate::Injured;
    const bool crewDown = !c || c->atRest() || outcome_.crewHealth <= 0;
    // Crew home, ship still circling with no way down: call it.
    if (s && crewDown && outcome_.ship == ShipFate::Flying && planet::altitude(s->pos) > 120000 &&
        orbitOf(s->pos, s->vel).perigee > 110000 && (!s->modules[0].fed() || time_ > 9000 || scenario_.strike)) outcome_.ship = ShipFate::Lost;
    // Nobody can stay up there for ever.
    if (scenario_.strike && time_ > provisions && !crewDown) {
        outcome_.crewHealth = 0;
        outcome_.crew = CrewFate::Lost;
        if (s && !s->atRest()) outcome_.ship = ShipFate::Lost;
        outcome_.finished = true;
        if (c) emit(EventType::Note, *c, "Still in orbit when food and air ran out");
        return;
    }
    outcome_.finished = outcome_.ship != ShipFate::Flying && crewDown;
}

// ---- For the learning agent --------------------------------------------------------------------

void Sim::observe(float out[kObservationSize]) const {
    int n = 0;
    auto put = [&](double v) { if (n < kObservationSize) out[n++] = float(clamp(v, -10, 10)); };
    // Every dial, and whether it can be trusted to be alive
    for (int i = 0; i < int(Read::Count); ++i) {
        const ReadInfo& about = info(Read(i));
        const Reading r = panel_.reading(Read(i));
        put((r.value - about.low) / (about.high - about.low));
        put(r.health == Health::Good ? 1 : r.health == Health::OffScale ? 0.5 : 0);
    }
    auto state = [&](State s) { put(s == State::On ? 1 : s == State::Off ? 0.6 : s == State::Starting ? 0.8 : s == State::Failed ? 0 : 0.3); };
    for (int i = 0; i < 16; ++i) state(panel_.engine(i));
    for (int i = 0; i < 3; ++i) state(panel_.computer(i));
    for (int i = 0; i < 5; ++i) state(panel_.chute(i));
    for (int i = 0; i < int(AlarmId::Count); ++i) { const Alert* a = panel_.alarm(AlarmId(i)); put(a && a->active ? 1 : 0); }
    // Where it is, which way it points, and how far the base is
    const Body* b = crewBody() ? seen(capsule() ? kCapsule : kStack) : stack();
    Vec3 nose, belly, site, flat;
    if (b) {
        const Vec3 up = normalize(b->pos), wind = normalize(airspeed(*b)), side = cross(wind, up);
        const Vec3 y = b->rot.rotate({0, 1, 0}), z = b->rot.rotate({0, 0, 1});
        nose = {dot(y, up), dot(y, wind), dot(y, side)};
        belly = {dot(z, up), dot(z, wind), dot(z, side)};
        site = planet::toGround(b->pos, time_) - planet::kLandingSite;
    }
    for (const Vec3& v : {nose, belly, site / 1e6}) { put(v.x); put(v.y); put(v.z); }
    // What the forecast says about the wind over the base, and whether the radio is silent
    const Vec3 low = weather_.forecast(10, time_), high = weather_.forecast(10000, time_);
    put(low.x / 20); put(low.z / 20); put(high.x / 50); put(high.z / 50); put(silent_ ? 1 : 0);
    while (n < kObservationSize) put(0);
}

// ---- Orbit helpers --------------------------------------------------------------------------------

Orbit orbitOf(const Vec3& r, const Vec3& v) {
    // With the pull the planet has here, bulge and all, so that a round orbit also reads as one
    const double rl = length(r), mu = planet::pull(rl), energy = dot(v, v) / 2 - mu / rl;
    const Vec3 h = cross(r, v);
    const double e = std::sqrt(std::max(0.0, 1 + 2 * energy * dot(h, h) / (mu * mu)));
    const double p = dot(h, h) / mu;
    return {p / (1 + e) - planet::kRadius, e < 0.999 ? p / (1 - e) - planet::kRadius : 1e12};
}

Impact predictImpact(Vec3 r, Vec3 v, double t, double mass, const Broad& broad, double lift, const Weather* weather) {
    // Leaning into the wind for lift shows it less of the hull.
    const double lean = std::pow(1 + lift * lift, -1.5);
    Vec3 blow;
    double blowAt = 1e9;                   // m, where the wind was last looked up
    auto accel = [&](const Vec3& p, const Vec3& u, double when) {
        Vec3 a = planet::gravity(p);
        const double alt = planet::altitude(p);
        if (alt < 150000) {
            Vec3 wind = u - planet::airVelocity(p);
            if (weather && alt < 100000) {
                if (std::abs(alt - blowAt) > (alt < 3000 ? 100 : 400)) { blow = fromLocal(p, weather->forecast(alt, when)); blowAt = alt; }
                wind -= blow;
            }
            const double speed = length(wind);
            const planet::Air air = planet::atmosphere(alt);
            double drag = 0.5 * air.density * broad.at(speed / air.soundSpeed) / mass * speed;
            if (lift > 0 && speed > kFastEntry) {
                drag *= lean;
                a += normalize(reject(p, wind / speed), Vec3{}) * (drag * speed * lift);
            }
            a -= wind * drag;
        }
        return a;
    };
    const double t0 = t;
    for (int i = 0; i < 6000; ++i) {
        const double alt = planet::altitude(r);
        if (alt <= 0) return {planet::toGround(r, t), t - t0, true};
        const double h = alt > 130000 ? 8.0 : alt > 1500 ? 1.0 : 0.25;
        const Vec3 a = accel(r, v, t);
        const Vec3 vm = v + a * (h / 2), rm = r + v * (h / 2);
        r += vm * h;
        v += accel(rm, vm, t) * h;
        t += h;
    }
    return {};
}

}  // namespace salvus
