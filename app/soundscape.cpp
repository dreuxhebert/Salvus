#include "soundscape.hpp"

#include <algorithm>
#include <cmath>

namespace salvus {
namespace {

constexpr double kSound = 340;               // m/s
constexpr double kFullPush = 12e6;           // N, about what the whole booster gives
const Vec3 kBaseHorn{-150, 18, 90};          // the siren mast at the launch site

double heightOf(const Vec3& ground) { return length(ground + Vec3{0, planet::kRadius, 0}) - planet::kRadius; }
// How well the air carries sound here: 1 at sea level, 0 in space
double carries(double altitude) {
    const double d = planet::atmosphere(std::max(0.0, altitude)).density / 1.225;
    return d < 1e-6 ? 0 : std::pow(std::min(1.0, d), 0.4);
}
// Loudness of an engine cluster. Ears judge by ratios, so half the push is not half as loud.
double loudness(double push) { return push < 100 ? 0 : std::min(1.0, std::pow(push / kFullPush, 0.32)); }

}  // namespace

double Soundscape::delay(double metres) {
    const double t = metres / kSound;
    return t < 3 ? t : 3 + 2 * std::log(t / 3);
}

void Soundscape::reset() {
    const float volume = mix_.volume;
    *this = Soundscape(*synth_);
    mix_.volume = volume;
    synth_->silence();
    synth_->set(mix_);
}

Soundscape::Heard Soundscape::throughAir(const Vec3& from, const Listener& ear, double reach) const {
    const Vec3 to = from - ear.pos;
    const double d = length(to);
    Heard h;
    // Quieter than real life up close and louder far away, or one of them could not be heard at all
    h.gain = std::pow(1 + d / reach, -0.85) * std::min(carries(heightOf(from)), carries(heightOf(ear.pos)));
    h.cutoff = clamp(18000 / (1 + d / 260), 170, 18000);
    const Vec3 right = normalize(cross(ear.forward, ear.up), {1, 0, 0});
    h.pan = d > 1 ? clamp(dot(to / d, right), -1, 1) * std::min(1.0, d / 30) : 0;
    return h;
}

// ---- Engines ---------------------------------------------------------------------------

void Soundscape::engines(const Seen& flight, const Listener& ear, const Body* own, double dt) {
    mix_.engines = {};
    std::vector<Mix::Engine> heard;
    for (auto& [id, track] : tracks_) track.flying = false;
    for (const Body& b : *flight.bodies) {
        if (!b.active()) continue;
        const Module& m = b.modules[0];
        const double pressure = planet::atmosphere(planet::altitude(b.pos)).pressure;
        double push = 0;
        for (const Engine& e : m.engines) if (e.throttle > 0.02) push += e.throttle * e.maxThrust(pressure);
        Track& track = tracks_[b.id];
        track.flying = true;
        // Coming home faster than sound drags a shock wave along the ground: two bangs for whoever stands there
        const bool falling = dot(b.vel, b.pos) < 0;
        if (b.mach > 1.15) track.fast = true;
        else if (track.fast && b.mach < 1.05) {
            track.fast = false;
            if (falling && b.has(ModuleKind::Capsule)) { Pending p; p.event.time = now_; p.body = b.id; p.boom = true; pending_.push_back(p); }
        }
        const Quat ground = planet::groundRotation(now_).conj();
        const Vec3 tail = planet::toGround(b.pos, now_) - ground.rotate(b.rot.rotate({0, b.cg, 0}));
        if (track.past.empty() || now_ - track.past.back().time > 0.04) track.past.push_back({now_, tail, push});
        while (track.past.size() > 2 && now_ - track.past.front().time > 60) track.past.pop_front();
    }
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        Track& track = it->second;
        std::deque<Moment>& past = track.past;
        // The engines of something that blew up fall silent, but what is on its way still arrives
        if (!track.flying && !past.empty() && past.back().push > 0) past.push_back({now_, past.back().pos, 0});
        if (past.empty() || (!track.flying && now_ - past.back().time > 15)) { it = tracks_.erase(it); continue; }

        const Moment& latest = past.back();
        Mix::Engine e;
        double push = latest.push, rate = 1;
        if (own && own->id == it->first) {
            // Through the structure: at once, without the highs, and in space too
            const double air = carries(heightOf(latest.pos));
            e.gain = float(loudness(push) * (ear.inCabin ? 0.34 + 0.16 * air : 0.55 + 0.30 * air));
            e.cutoff = float(ear.inCabin ? 170 + 160 * air : 520 + 2600 * air);
            e.crackle = float(ear.inCabin ? 0 : 0.35 * air);
            track.heardAt = now_;
        } else {
            // Go back to the moment whose sound is only now getting here. A camera that flies along
            // with the rocket moves through the air with it, so only the gap between them counts.
            const double d = length(latest.pos - ear.pos);
            const Vec3 step = past.size() > 1 ? latest.pos - past[past.size() - 2].pos : Vec3{};
            const double stepTime = past.size() > 1 ? std::max(1e-3, latest.time - past[past.size() - 2].time) : 1;
            const double sourceSpeed = length(step) / stepTime, earSpeed = now_ > last_ && !cut_ ? length(ear.pos - lastEar_) / (now_ - last_) : 0;
            const bool along = sourceSpeed > 40 && (cut_ ? d < 400 && heightOf(ear.pos) > 400 : earSpeed > sourceSpeed * 0.5);
            size_t i = past.size() - 1;
            double at = latest.time;
            Vec3 from = latest.pos;
            auto late = [&](const Moment& m) { return delay(along ? d : length(m.pos - ear.pos)) - (now_ - m.time); };
            while (i > 0 && late(past[i]) > 0) --i;
            if (i + 1 < past.size()) {       // between moments i and i + 1
                const Moment &a = past[i], &b = past[i + 1];
                const double la = late(a), lb = late(b), k = lb - la > 1e-9 ? clamp(-la / (lb - la), 0, 1) : 0;
                at = lerp(a.time, b.time, k);
                push = lerp(a.push, b.push, k);
                from = along ? latest.pos : lerp(a.pos, b.pos, k);
            }
            const Heard h = throughAir(from, ear, 380);
            e.gain = float(loudness(push) * h.gain);
            e.cutoff = float(h.cutoff);
            e.pan = float(h.pan);
            const double away = length(from - ear.pos);
            e.crackle = float((0.55 + 0.45 * smoothstep(20, 250, away)) * (1 - 0.6 * smoothstep(3000, 14000, away)) * std::min(1.0, 0.3 + push / 5e6));
            // What was emitted over a longer time than it takes to hear is squeezed together: Doppler
            if (track.heardAt >= 0 && !cut_ && now_ > last_ && dt > 0) {
                rate = clamp((at - track.heardAt) / (now_ - last_), 0.6, 1.5);
            }
            track.heardAt = at;
            // Engines a stage above or on another vehicle are only faintly felt through the hull
            if (ear.onHull || ear.inCabin) { e.gain *= ear.inCabin ? 0.25f : 0.6f; e.cutoff = std::min(e.cutoff, ear.inCabin ? 300.0f : 3000.0f); }
        }
        track.pitch += (rate - track.pitch) * std::min(1.0, dt * 3);
        // Small engines sit higher: the whole booster is 1, a single escape engine about 3
        e.pitch = float(track.pitch * clamp(std::pow(kFullPush / std::max(1e4, push), 0.22), 0.9, 2.8));
        if (e.gain > 0.001f) heard.push_back(e);
        ++it;
    }
    std::sort(heard.begin(), heard.end(), [](auto& a, auto& b) { return a.gain > b.gain; });
    for (size_t i = 0; i < std::min(heard.size(), mix_.engines.size()); ++i) mix_.engines[i] = heard[i];
}

// ---- Things that happen ------------------------------------------------------------------

void Soundscape::events(const Seen& flight, const Listener& ear, const Body* own) {
    const auto& all = *flight.events;
    if (seen_ > all.size()) seen_ = 0;
    for (; seen_ < all.size(); ++seen_) {
        const Event& e = all[seen_];
        // Of a hit nobody saw, only the knock is heard, and only when it was loud enough
        if (e.secret && (e.type != EventType::Impact || !flight.panel || flight.panel->jolt() < e.time - 0.05)) continue;
        if (now_ - e.time > 0.6 + 1.5 * warp_ / 30) continue;       // a recording that starts mid-flight
        const bool wreck = e.type == EventType::Explosion || e.type == EventType::Breakup || e.type == EventType::Crash;
        Pending p{e, -1, false};
        double nearest = 90;                    // m: whose hull this happened to
        for (const Body& b : *flight.bodies) {
            if (b.status == BodyStatus::Destroyed) continue;
            const double d = length(planet::toGround(b.pos, now_) - e.pos);
            if (d < nearest) { nearest = d; p.body = b.id; }
        }
        p.own = !wreck && own && p.body == own->id;
        pending_.push_back(p);
    }
    for (size_t i = 0; i < pending_.size();) {
        const Pending& p = pending_[i];
        Vec3 from = p.event.pos;
        if (const auto t = tracks_.find(p.body); t != tracks_.end() && !t->second.past.empty()) from = t->second.past.back().pos;
        const double wait = p.own ? 0 : delay(length(from - ear.pos));
        if (now_ - p.event.time < wait) { ++i; continue; }
        Pending ready = p;
        ready.event.pos = from;
        play(ready, ear);
        pending_.erase(pending_.begin() + long(i));
    }
}

void Soundscape::play(const Pending& p, const Listener& ear) {
    const Event& e = p.event;
    if (e.secret && (ear.inCabin || ear.onHull)) return;         // what is felt of it comes from the flight deck, see warnings()
    if (p.boom) {
        if (!ear.inCabin && !ear.onHull && heightOf(ear.pos) < 3000 && length(e.pos - ear.pos) < 60000)
            synth_->strike({Hit::SonicBoom, float(0.5 * (1 - 0.6 * hurry_)), 1, 1600, float(throughAir(e.pos, ear, 1).pan)});
        return;
    }
    const bool inside = ear.inCabin || ear.onHull;
    auto strike = [&](Hit what, double level, double size, double reach) {
        Heard h;
        if (p.own) {
            h.gain = ear.inCabin ? 0.75 : 1;
            h.cutoff = ear.inCabin ? 900 : 7000;
        } else {
            h = throughAir(e.pos, ear, reach);
            // A near blast shakes the hull itself, air or no air
            if (inside) { h.gain = std::max(h.gain * 0.7, 0.5 / (1 + length(e.pos - ear.pos) / 120)); h.cutoff = std::min(h.cutoff, ear.inCabin ? 420.0 : 3000.0); }
        }
        synth_->strike({what, float(h.gain * level * (1 - 0.6 * hurry_)), float(size), float(h.cutoff), float(h.pan)});
    };
    switch (e.type) {
        case EventType::Ignition: strike(Hit::Ignition, clamp(0.35 + e.size / 2.5e6, 0.35, 0.9), 0.6 + clamp(e.size / 2e6, 0, 0.6), 260); break;
        case EventType::Liftoff: strike(Hit::Release, 0.7, 1, 200); break;
        case EventType::Staging: strike(Hit::Staging, 0.9, 1, 200); break;
        case EventType::CapsuleSeparation: strike(Hit::Staging, 1.0, 1, 200); break;
        case EventType::StagingFailed: strike(Hit::Clunk, 0.9, 1, 120); break;
        case EventType::Impact: if (e.secret) { strike(Hit::Clang, clamp(0.35 + 0.12 * std::log10(1 + e.size / 1e3), 0.3, 0.9), 0.6, 60); break; } strike(Hit::Impact, clamp(0.55 + 0.2 * std::log10(1 + e.size / 1e4), 0.5, 1.2), 1, 420); break;
        case EventType::Damage: strike(Hit::Clang, e.size > 0 ? 0.9 : 0.45, e.size > 0 ? 1.4 : 0.9, 150); break;
        case EventType::Breakup: strike(Hit::Tearing, 1.0, 1, 500); break;
        case EventType::Crash: strike(Hit::Crash, 1.2, 1, 900); break;
        case EventType::Explosion: strike(Hit::Explosion, 1.3, clamp(std::cbrt(e.size / 4e10), 0.25, 1.4), 1500); break;
        case EventType::ChuteOpen: strike(Hit::Canopy, 0.8, 1, 120); break;
        case EventType::ChuteTorn: strike(Hit::Rip, 0.9, 1, 120); break;
        case EventType::Touchdown: strike(Hit::Touchdown, 0.8, 1, 150); break;
        case EventType::Splashdown: strike(Hit::Splash, 0.9, 1, 160); break;
        default: break;
    }
}

// ---- Air, water, fire and cloth --------------------------------------------------------------

void Soundscape::place(const Listener& ear) {
    // The coast: waves and wind, for anyone standing near the ground
    const double height = heightOf(ear.pos), low = 1 - smoothstep(60, 700, height);
    const double shore = std::abs(ear.pos.x - planet::shorelineX(ear.pos.z));
    if (ear.inCabin || ear.onHull) return;
    mix_.bed(Bed::Breeze).gain = float(0.05 * low);
    mix_.bed(Bed::Surf).gain = float(0.085 * low / (1 + shore / 350));
}

void Soundscape::surroundings(const Seen& flight, const Listener& ear, const Body* own, double dt) {
    mix_.beds = {};
    place(ear);
    mix_.echo = float(ear.inCabin || ear.onHull ? 0 : 0.42 * (1 - smoothstep(300, 5000, heightOf(ear.pos))));
    const bool inside = ear.inCabin || ear.onHull;
    auto add = [&](Bed b, double gain, double tone = 1) {
        Mix::Layer& l = mix_.bed(b);
        if (gain > l.gain) l = {float(std::min(gain, 1.0)), float(tone)};
    };
    for (const Body& b : *flight.bodies) {
        if (b.status == BodyStatus::Destroyed) continue;
        const Vec3 at = planet::toGround(b.pos, now_);
        const bool mine = own && own->id == b.id;
        const double d = length(at - ear.pos);
        if (!mine && d > 1200) continue;
        const double air = carries(planet::altitude(b.pos));
        const double near = mine ? 1 : throughAir(at, ear, 70).gain * (inside ? 0.3 : 1);
        const double muffled = ear.inCabin ? 0.35 : 1;       // walls take away most of it, and the highs
        const double dark = ear.inCabin ? 0.4 : 1;

        // Air pressing past: strongest about a minute after launch
        const double flow = std::sqrt(clamp(b.dynamicPressure / 32000, 0, 1.4));
        add(Bed::Wind, 0.50 * flow * near * muffled, (0.6 + 0.8 * flow) * dark);
        add(Bed::Entry, 0.75 * std::sqrt(clamp((b.heatFlux - 30000) / 350000, 0, 1)) * (mine ? muffled * 1.3 : near + 0.25 / (1 + d / 100)), dark);
        for (const Module& m : b.modules) {
            if (b.active() || m.fire > 0) add(Bed::Fire, 0.55 * std::sqrt(clamp(m.fire, 0, 1)) * near * std::max(air, mine ? 0.3 : 0.0) * muffled, dark);
            add(Bed::Leak, 0.45 * std::sqrt(clamp(m.leak / 400, 0, 1)) * near * (mine ? 1 : air) * muffled, dark * (m.leak > 100 ? 0.7 : 1));
            int firing = 0;
            for (const Jet& j : m.jets) firing += j.firing;
            if (firing && b.active()) add(Bed::Jets, (0.10 + 0.04 * firing) * near * (mine ? 1 : air) * (ear.inCabin ? 1.2 : 1), ear.inCabin ? 0.22 : 1);
            double cloth = 0;
            for (const Parachute& c : m.chutes) if (c.deployed && c.working) cloth = std::max(cloth, c.main ? 1 - 0.55 * c.inflation : 0.7);
            if (b.active()) add(Bed::Canopy, 0.45 * cloth * std::sqrt(clamp(b.dynamicPressure / 900, 0.05, 1)) * near * muffled, dark * (0.8 + 0.4 * cloth));
        }
        // Full of cold propellant on the pad: it boils, hisses and creaks
        if (b.status == BodyStatus::Clamped) add(Bed::Vent, 0.16 * near * muffled, dark);
        if (b.status == BodyStatus::Floating) add(Bed::Surf, 0.20 * near, ear.inCabin ? 0.5 : 1.3);
    }
    const Body* crew = flight.crew;
    if (ear.inCabin && crew) {
        const Module& cabin = crew->modules[size_t(crew->find(ModuleKind::Capsule))];
        add(Bed::Fans, 0.16 * clamp(cabin.cabinPressure, 0.05, 1));
        if (cabin.cabinLeak > 0) add(Bed::CabinAir, clamp(0.25 + 0.2 * std::log10(1 + cabin.cabinLeak * 1e4), 0.2, 0.8) * clamp(cabin.cabinPressure * 1.5, 0, 1), 0.7 + 0.5 * cabin.cabinPressure);
    }
    // Loads make the structure groan
    if (own && inside && own->active()) {
        const double load = clamp((own->gLoad - 1.8) / 4, 0, 1) + clamp(own->dynamicPressure / 60000, 0, 0.6) + (own->heatFlux > 60000 ? 0.3 : 0);
        nextCreak_ -= dt * load;
        if (nextCreak_ < 0) {
            nextCreak_ = rng_.range(0.7, 3.2);
            synth_->strike({Hit::Creak, float((ear.inCabin ? 0.42 : 0.25) * std::min(1.0, 0.4 + load)), 1, 3500, float(rng_.range(-0.8, 0.8))});
        }
    }
    add(Bed::Rush, 0.13 * hurry_, 0.8 + 0.5 * hurry_);
}

// ---- Alarms and sirens --------------------------------------------------------------------------

void Soundscape::warnings(const Seen& flight, const Listener& ear, const Body* crew) {
    // In the cabin
    Alarm want = Alarm::None;
    const bool alive = crew && flight.alive;
    if (alive && flight.panel && crew->active()) {
        // The master alarm of the flight deck. It rings until somebody presses the button.
        const Panel& p = *flight.panel;
        if (p.ringing()) {
            want = Alarm::Master;
            for (const Alert& a : p.alarms()) if (a.active && !a.acknowledged) {
                if (a.id == AlarmId::Fire) want = Alarm::Fire;
                if (a.id == AlarmId::CabinFalling || a.id == AlarmId::CabinLow) { want = Alarm::Pressure; break; }
            }
        }
        // A knock through the structure
        if (ear.inCabin && p.jolt() >= 0 && p.jolt() != jolt_) {
            jolt_ = p.jolt();
            if (now_ - jolt_ < 1) synth_->strike({p.joltSize() > 0.5 ? Hit::Impact : Hit::Clunk, float(0.35 + 0.65 * p.joltSize()), 0.7f, float(700 + 1400 * p.joltSize()), 0});
        }
    }
    if (want != lastAlarm_) { alarmSince_ = clock_; lastAlarm_ = want; }
    mix_.alarm = want;
    // The crew turns it down once they know: loud for some seconds, then in the background
    const double loud = lerp(1.0, ear.inCabin ? 0.30 : 0.22, smoothstep(6, 9, clock_ - alarmSince_));
    mix_.alarmByRadio = !ear.inCabin;
    const bool close = ear.inCabin || ear.onHull || (crew && length(planet::toGround(crew->pos, now_) - ear.pos) < 1500);
    mix_.alarmGain = want == Alarm::None || !close ? 0.0f : float(loud * (ear.inCabin ? 0.70 : 0.20) * (1 - 0.8 * hurry_));

    // The base sounds its siren when a flight is lost. Rescue crews drive or sail to whatever came
    // down within reach of the listener: the wreck, or the capsule that got away.
    if (flight.lost) for (const Event& e : *flight.events) {
        const double ago = now_ - e.time;
        if (ago < 1.5 || ago > 20 + warp_) continue;
        const bool wreck = e.type == EventType::Crash || e.type == EventType::Explosion;
        const bool down = e.type == EventType::Splashdown || e.type == EventType::Touchdown;
        if (alarmed_ < 0 && wreck && length(e.pos) < 60000) alarmed_ = clock_;
        if (rescue_ < 0 && ((wreck && heightOf(e.pos) < 400) || down) && length(e.pos) < 60000 && length(e.pos - ear.pos) < 15000) {
            rescue_ = clock_;
            rescueAt_ = e.pos;
        }
    }
    mix_.baseSiren = {};
    mix_.responders = {};
    if (heightOf(ear.pos) > 3000) return;
    const double inside = ear.inCabin ? 0.35 : 1;
    auto shown = [&](double since) { return smoothstep(0, 1.5, since) * (1 - smoothstep(48, 62, since)); };
    if (alarmed_ >= 0 && length(ear.pos) < 15000) {
        const Heard horn = throughAir(kBaseHorn, ear, 420);     // never quite out of earshot along this coast
        mix_.baseSiren = {float(0.36 * std::max(horn.gain, 0.15) * shown(clock_ - alarmed_) * inside), float(std::max(horn.cutoff, 900.0) * inside), float(horn.pan)};
    }
    if (rescue_ < 0) return;
    for (int i = 0; i < 2; ++i) {
        const double t = clock_ - rescue_ - (5 + 6 * i);
        if (t < 0) continue;
        // They come from the base and stop a little short
        const double way = smoothstep(0, 1, clamp(t / (24 + 5 * i), 0, 1));
        const Vec3 aside{40.0 + 25 * i, 0, i ? 45.0 : -45.0}, from = normalize(kBaseHorn - rescueAt_, {-1, 0, 0}) * 1500;
        const Heard h = throughAir(rescueAt_ + aside + from * (1 - way), ear, 160);
        mix_.responders[size_t(i)] = {float(0.32 * std::max(h.gain, 0.05) * shown(t) * inside), float(std::max(h.cutoff, 700.0) * inside), float(h.pan)};
    }
}

// ---- Putting it together ----------------------------------------------------------------------------

void Soundscape::update(const Seen& flight, const Listener& ear, double warp, double dt) {
    now_ = flight.time;
    clock_ += dt;
    warp_ = warp;
    hurry_ += (smoothstep(1.2, 5, std::log2(std::max(1.0, warp))) - hurry_) * std::min(1.0, dt * 5);
    mix_.speed = float(clamp(warp, 0.35, 1));
    // A jump of the camera is a cut, not a fast move
    cut_ = last_ < 0 || length(ear.pos - lastEar_) > 300 + 9000 * std::max(0.0, now_ - last_);
    const Body* crew = flight.crew;
    const Body* own = ear.inCabin ? crew : nullptr;
    if (ear.onHull && !ear.inCabin) {
        double nearest = 120;
        for (const Body& b : *flight.bodies) {
            const double d = length(planet::toGround(b.pos, now_) - ear.pos);
            if (b.status != BodyStatus::Destroyed && d < nearest) { nearest = d; own = &b; }
        }
    }
    engines(flight, ear, own, dt);
    surroundings(flight, ear, own, dt);
    events(flight, ear, own);
    warnings(flight, ear, crew);
    for (Mix::Engine& e : mix_.engines) { e.gain *= float(1 - 0.72 * hurry_); e.cutoff *= float(1 - 0.7 * hurry_); }
    for (size_t b = 0; b < mix_.beds.size(); ++b) if (Bed(b) != Bed::Rush) mix_.beds[b].gain *= float(1 - 0.6 * hurry_);
    lastEar_ = ear.pos;
    last_ = now_;
    mix_.paused = false;
    synth_->set(mix_);
}

void Soundscape::lock(int step) {
    static constexpr float kScale[] = {1.0f, 1.125f, 1.25f, 1.5f, 1.6667f, 2.0f, 1.6667f, 1.5f, 1.25f, 1.125f};      // up five notes and back down, never a wrong one
    synth_->strike({Hit::Lock, 0.42f, kScale[step % 10], 9000, float(rng_.range(-0.1, 0.1))});
}
void Soundscape::waiting(const Listener& ear, double dt) {
    clock_ += dt;
    mix_.beds = {};
    place(ear);
    mix_.bed(Bed::Vent).gain = 0.05f;
    mix_.echo = 0.35f;
    mix_.paused = false;
    nextTool_ -= dt;
    if (nextTool_ < 0) {
        nextTool_ = rng_.range(3, 11);
        synth_->strike({Hit::Tool, float(rng_.range(0.03, 0.09)), 1, 5000, float(rng_.range(-0.8, 0.8))});
    }
    synth_->set(mix_);
}

}  // namespace salvus
