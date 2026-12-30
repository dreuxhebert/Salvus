#include "synth.hpp"

#include <algorithm>
#include <cmath>

namespace salvus {
namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr int kBlock = 32;

float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// How each steady sound is made: which part of the noise, and how it sways.
struct Recipe { float hz, q; bool band; float swayHz, sway, level, follow; };   // follow: s to reach a new loudness
constexpr Recipe kRecipes[] = {
    {420, 0.6f, true, 2.5f, 0.35f, 1.3f, 0.15f},     // Wind: air rushing past the hull
    {95, 0.7f, false, 5.0f, 0.45f, 3.2f, 0.30f},     // Entry: the fireball
    {240, 0.7f, false, 11.0f, 0.9f, 2.4f, 0.20f},    // Fire
    {3100, 1.6f, true, 6.0f, 0.2f, 1.1f, 0.05f},     // Leak: gas through a hole
    {900, 0.7f, true, 20.0f, 0.2f, 1.2f, 0.012f},    // Jets
    {170, 1.1f, true, 7.0f, 1.0f, 2.6f, 0.20f},      // Canopy: cloth beating in the wind
    {330, 0.8f, true, 0.25f, 0.7f, 1.6f, 0.60f},     // Breeze
    {520, 0.5f, false, 0.13f, 0.55f, 1.5f, 0.80f},   // Surf
    {4200, 0.6f, true, 0.4f, 0.5f, 0.8f, 0.50f},     // Vent: cold gas boiling off
    {480, 0.7f, true, 0.6f, 0.08f, 1.0f, 0.30f},     // Fans
    {1700, 2.2f, true, 3.0f, 0.25f, 1.6f, 0.10f},    // CabinAir: escaping through a hole in the wall
    {620, 0.5f, true, 0.7f, 0.25f, 1.0f, 0.35f},     // Rush: time running fast
};
static_assert(std::size(kRecipes) == size_t(Bed::Count));

float follow(float seconds) { return 1 - std::exp(-1 / (seconds * float(kSampleRate))); }

}  // namespace

void Synth::LowPass::tune(float hz) { a = 1 - std::exp(-kTwoPi * std::min(hz, kRate * 0.45f) / kRate); }
void Synth::Filter::tune(float hz, float q) {
    g = std::tan(kTwoPi * 0.5f * clampf(hz, 10, kRate * 0.45f) / kRate);
    k = 1 / q;
}

Synth::Synth() {
    static constexpr float kSeconds[] = {0.0913f, 0.1277f, 0.1729f, 0.2111f, 0.2633f, 0.3217f, 0.3889f, 0.4603f};
    for (size_t i = 0; i < echoes_.size(); ++i) {
        echoes_[i].line.assign(size_t(kSeconds[i] * kRate), 0.0f);
        echoes_[i].damp.tune(1500 - 110 * float(i));
    }
    for (LowPass& c : rumbleCut_) c.tune(24);
    for (EngineVoice& v : engines_) { v.slow.tune(1.6f); v.quick.tune(13); for (LowPass& h : v.hum) h.tune(28); }
    for (size_t i = 0; i < beds_.size(); ++i) beds_[i].sway.tune(kRecipes[i].swayHz);
    radio_.tune(1200, 0.8f);
    voices_.reserve(64);
    tuneAll();
}

void Synth::silence() {
    const uint32_t seed = seed_;
    *this = Synth();
    seed_ = seed;
}

void Synth::speak(Speech s) {
    said_ = std::move(s);
    saidAt_ = 0; saidClock_ = 0;
    talking_ = said_.pcm && !said_.pcm->empty();
    low_.tune(said_.radio ? 3000.0f : 6500.0f, 0.75f);
    high_.tune(said_.radio ? 380.0f : 130.0f, 0.75f);
    air_.tune(1900, 0.6f);
}

// A voice in the ear. Over the radio: a click, hiss under it, thin and a little too loud for the wire
float Synth::speech() {
    constexpr float kBeep = 0.22f;
    if (!talking_) { open2_ *= 0.9992f; return open2_ > 1e-4f ? white() * open2_ * 0.02f : 0.0f; }
    const float lead = said_.radio ? said_.ground ? kBeep + 0.06f : 0.10f : 0.0f, t = float(saidClock_), length = float(said_.pcm->size()) / kRate;
    saidClock_ += 1.0 / kRate;
    float x = 0;
    if (t >= lead && saidAt_ < said_.pcm->size()) x = (*said_.pcm)[saidAt_++];
    const float tail = t - lead - length;
    if (tail > (said_.ground ? kBeep + 0.04f : 0.05f)) { talking_ = false; return 0; }
    high_(x); low_(high_.high);
    if (!said_.radio) return low_.low;
    x = std::tanh(low_.low * 3.2f) * 0.42f;
    open2_ += (1 - open2_) * 0.004f;
    air_(white());
    x = x * (1 - 0.8f * hiss_) + air_.band * open2_ * (0.012f + 0.16f * hiss_);
    if (t < 0.004f || (tail > 0 && tail < 0.004f)) x += white() * 0.10f;                       // the switch
    if (said_.ground) {
        const float on = t < kBeep ? t : tail > 0.02f ? tail - 0.02f : -1;                     // the tones that open and close the ground's transmitter
        if (on >= 0 && on < kBeep) {
            beep_ += (t < kBeep ? 2525.0f : 2475.0f) / kRate; beep_ -= std::floor(beep_);
            x += std::sin(kTwoPi * beep_) * 0.045f * std::min(1.0f, std::min(on, kBeep - on) * 250);
        }
    }
    return x;
}

void Synth::tuneAll() {
    for (size_t i = 0; i < beds_.size(); ++i)
        for (Filter& f : beds_[i].filter) f.tune(kRecipes[i].hz * beds_[i].tone * (0.55f + 0.45f * mix_.speed), kRecipes[i].q);
    for (EngineVoice& v : engines_) {
        const float peak = 46 * v.now.pitch;
        v.deep.tune(peak, 0.9f);
        for (LowPass& b : v.body) b.tune(peak * 5.5f);
        for (Filter& t : v.tear) t.tune(clampf(1500 * v.now.pitch, 800, 3200), 0.6f);
        for (LowPass& f : v.far1) f.tune(v.now.cutoff);
        for (LowPass& f : v.far2) f.tune(v.now.cutoff * 1.4f);
    }
    base_.far.tune(base_.now.cutoff);
    for (SirenVoice& s : responders_) s.far.tune(s.now.cutoff);
}

// A rocket engine is mostly turbulence: deep noise that swells and rolls. What makes it a
// rocket and not a waterfall is crackle. The pressure waves are so strong that their crests
// outrun their troughs and pile up into small shocks, heard as tearing and popping.
void Synth::engine(EngineVoice& v, const Mix::Engine& want, float& l, float& r) {
    static const float quick = follow(0.05f), smooth = follow(0.12f);
    v.now.gain += (want.gain - v.now.gain) * quick;
    v.now.pitch += (want.pitch * mix_.speed - v.now.pitch) * smooth;
    v.now.cutoff += (want.cutoff - v.now.cutoff) * smooth;
    v.now.crackle += (want.crackle - v.now.crackle) * smooth;
    v.now.pan += (want.pan - v.now.pan) * smooth;
    if (v.now.gain < 1e-5f && want.gain <= 0) return;

    const float n = white(), side = white();
    const float roll = clampf(1 + v.slow(white()) * 28 + v.quick(white()) * 9, 0.35f, 2.1f);
    v.deep(n);
    const float lowEnd = v.deep.low * 14, body = v.body[0](n) * 7.5f;
    float x = (lowEnd * 0.62f + body * 0.55f) * roll;

    // Crests travel faster than troughs: read the wave early where it is high.
    v.line[size_t(v.at)] = x;
    const int size = int(v.line.size());
    const float crest = v.line[size_t((v.at + size - 200) % size)];
    const float back = clampf(200 - 60 * v.now.crackle * crest, 2, float(size - 3));
    const int whole = int(back);
    const float part = back - float(whole);
    const float a = v.line[size_t((v.at + size - whole) % size)], b = v.line[size_t((v.at + size - whole - 1) % size)];
    v.at = (v.at + 1) % size;
    x = a + (b - a) * part;

    // Single shocks on top: a sharp front, then a quick fall. They come in bursts.
    if (v.now.crackle > 0.01f && chance() < (25 + 130 * roll * roll * v.now.pitch) / kRate) {
        const float strength = -std::log(std::max(1e-4f, chance()));
        v.shock += strength * 0.55f;
        v.shockSide = white();
    }
    v.shock *= 0.9865f - 0.004f * std::min(v.now.pitch, 2.0f);
    const float shock = v.shock * v.now.crackle * 1.5f;

    v.tear[0](n); v.tear[1](side);
    const float rip = std::min(1.5f, std::abs(x)) * (0.25f + 0.75f * v.now.crackle);
    const float wide = v.body[1](side) * 3.4f;
    float out[2] = {x + wide + shock * (1 - 0.35f * v.shockSide) + (v.tear[0].band + 0.7f * v.tear[1].band) * rip * 0.55f,
                    x - wide + shock * (1 + 0.35f * v.shockSide) + (v.tear[0].band - 0.7f * v.tear[1].band) * rip * 0.55f};
    for (int c = 0; c < 2; ++c) {
        out[c] -= v.hum[c](out[c]);
        out[c] = v.far2[c](v.far1[c](out[c]));
    }
    const float g = v.now.gain * 0.62f;
    l += out[0] * g * (1 - 0.6f * std::max(0.0f, v.now.pan));
    r += out[1] * g * (1 + 0.6f * std::min(0.0f, v.now.pan));
}

void Synth::strike(const Strike& s) {
    if (s.gain < 0.002f || voices_.size() >= 48) return;
    Voice v;
    const float z = clampf(s.size, 0.05f, 2);      // bigger is deeper and longer
    auto noise = [&](float delay, float attack, float decay, float gain, float from, float to, float sweep) {
        Piece p; p.kind = Kind::Noise; p.delay = delay; p.attack = attack; p.decay = decay; p.gain = gain; p.from = from; p.to = to; p.sweep = sweep;
        v.pieces.push_back(p);
    };
    auto band = [&](float delay, float attack, float decay, float gain, float from, float to, float sweep, float q) {
        noise(delay, attack, decay, gain, from, to, sweep);
        v.pieces.back().kind = Kind::Band; v.pieces.back().q = q;
    };
    auto tone = [&](float delay, float decay, float gain, float from, float to, float sweep) {
        noise(delay, 0.002f, decay, gain, from, to, sweep);
        v.pieces.back().kind = Kind::Tone;
    };
    auto grains = [&](float delay, float attack, float decay, float gain, float rate, float hz, float q) {
        band(delay, attack, decay, gain, hz, hz, 1, q);
        v.pieces.back().kind = Kind::Grains; v.pieces.back().rate = rate;
    };
    // Struck metal: tones that do not belong to one note, the high ones dying first
    auto metal = [&](float delay, float base, float decay, float gain) {
        static constexpr float kRatio[] = {1, 1.59f, 2.14f, 2.83f, 3.65f, 4.92f, 6.31f};
        for (int i = 0; i < 7; ++i) tone(delay, decay / (1 + 0.5f * float(i)), gain / (1.2f + 0.7f * float(i)), base * kRatio[i] * (1 + 0.03f * white()), 0, 0);
    };
    switch (s.what) {
        case Hit::Ignition:                                    // the gas in the chambers lights with a thump
            tone(0, 0.30f, 0.9f, 95 / z, 34 / z, 0.10f);
            noise(0, 0.015f, 0.55f, 0.75f, 2600, 180, 0.22f);
            grains(0.02f, 0.02f, 0.25f, 0.8f, 160, 900, 0.8f);
            break;
        case Hit::Release:                                     // hold-down clamps let go
            metal(0, 128, 0.35f, 0.45f); metal(0.06f, 171, 0.30f, 0.35f);
            noise(0, 0.002f, 0.12f, 0.6f, 3000, 300, 0.05f);
            break;
        case Hit::Impact:
            noise(0, 0.0004f, 0.07f, 1.5f, 14000, 900, 0.03f);
            tone(0, 0.32f, 1.3f, 120, 38, 0.07f);
            metal(0.004f, 88, 1.5f, 0.55f); metal(0.012f, 233, 0.8f, 0.30f);
            band(0.02f, 0.01f, 0.5f, 0.6f, 1900, 600, 0.3f, 2);
            grains(0.05f, 0.05f, 0.55f, 0.9f, 45, 2600, 3);    // pieces rattling away
            break;
        case Hit::Clang:
            metal(0, 145 / z, 0.6f, 0.5f);
            noise(0, 0.001f, 0.06f, 0.6f, 5000, 500, 0.03f);
            tone(0, 0.16f, 0.6f, 90, 45, 0.05f);
            break;
        case Hit::Staging:                                     // small charges, then the stages push apart
            for (float d : {0.0f, 0.021f, 0.034f}) noise(d, 0.0004f, 0.035f, 1.1f, 12000, 700, 0.02f);
            tone(0, 0.28f, 1.0f, 105, 40, 0.06f);
            metal(0.03f, 96, 0.9f, 0.35f);
            noise(0.05f, 0.05f, 0.7f, 0.45f, 4200, 500, 0.5f);
            break;
        case Hit::Clunk:
            metal(0, 74, 0.30f, 0.5f); tone(0, 0.12f, 0.7f, 70, 42, 0.05f);
            break;
        case Hit::Explosion:
            noise(0, 0.0004f, 0.05f, 2.2f, 16000, 2500, 0.03f);                // the shock front
            tone(0, 0.9f + 0.7f * z, 1.7f, 78, 24, 0.22f);
            tone(0.03f, 0.35f, 0.9f, 150, 46, 0.09f);
            noise(0.004f, 0.012f, 0.55f + 0.6f * z, 2.6f, 5200, 210, 0.30f);
            noise(0.10f, 0.25f, 1.6f + 1.8f * z, 2.4f, 420, 95, 1.5f);         // rolling fire
            for (int i = 0; i < 4; ++i) noise(0.22f + 0.9f * chance() * z, 0.003f, 0.12f + 0.2f * chance(), 0.5f + 0.5f * chance(), 3600, 220, 0.09f);
            grains(0.15f, 0.2f, 1.1f + 0.8f * z, 1.6f, 70, 1100, 0.9f);        // burning pieces
            break;
        case Hit::Crash:                                       // hull against the ground
            noise(0, 0.001f, 0.16f, 1.9f, 9000, 400, 0.07f);
            tone(0, 0.55f, 1.8f, 82, 27, 0.10f);
            for (int i = 0; i < 6; ++i) {                      // plates folding and sliding
                const float d = 0.03f + 1.5f * chance() * chance();
                metal(d, 70 + 260 * chance(), 0.35f + 0.5f * chance(), 0.32f);
                band(d, 0.012f, 0.16f + 0.22f * chance(), 0.9f, 700 + 1500 * chance(), 420, 0.3f, 3);
            }
            grains(0.12f, 0.1f, 1.3f, 1.8f, 60, 3300, 4);
            grains(0.05f, 0.05f, 0.9f, 1.8f, 40, 750, 2);
            break;
        case Hit::Tearing:                                     // the structure comes apart
            for (int i = 0; i < 5; ++i) band(0.10f * float(i) * (0.5f + chance()), 0.02f, 0.22f, 1.0f, 500 + 1400 * chance(), 260, 0.3f, 4);
            { Piece p; p.kind = Kind::Rub; p.attack = 0.05f; p.decay = 0.45f; p.gain = 0.9f; p.from = 420; p.to = 760; p.sweep = 0.4f; p.q = 5; p.rate = 75; v.pieces.push_back(p); }
            metal(0.02f, 63, 0.9f, 0.5f);
            break;
        case Hit::Canopy:
            band(0, 0.03f, 0.28f, 1.3f, 420, 140, 0.2f, 0.8f);
            tone(0.05f, 0.25f, 1.0f, 88, 40, 0.10f);
            grains(0, 0.05f, 0.35f, 0.7f, 38, 480, 1);
            break;
        case Hit::Rip:
            grains(0, 0.01f, 0.35f, 1.8f, 420, 2300, 1);
            noise(0, 0.01f, 0.30f, 0.6f, 5200, 900, 0.25f);
            break;
        case Hit::Touchdown:
            tone(0, 0.38f, 1.2f, 72, 30, 0.09f);
            metal(0.01f, 104, 0.6f, 0.30f); metal(0.14f, 139, 0.4f, 0.15f);
            noise(0, 0.004f, 0.35f, 0.6f, 1800, 160, 0.15f);
            break;
        case Hit::Splash:
            tone(0, 0.32f, 1.3f, 70, 34, 0.10f);
            noise(0, 0.008f, 0.5f, 1.3f, 7000, 700, 0.35f);
            noise(0.18f, 0.25f, 1.1f, 0.7f, 2600, 800, 0.9f);  // the water falling back
            grains(0.35f, 0.4f, 1.1f, 0.9f, 55, 1500, 3);
            break;
        case Hit::SonicBoom:                                   // nose and tail each push a wave ahead
            for (float d : {0.0f, 0.135f}) {
                tone(d, 0.09f, 1.5f, 62, 30, 0.05f);
                noise(d, 0.0008f, 0.07f, 1.7f, 3800, 160, 0.04f);
            }
            break;
        case Hit::Creak: {
            Piece p;
            p.kind = Kind::Rub; p.attack = 0.06f; p.decay = 0.16f + 0.22f * chance(); p.gain = 0.55f;
            p.from = 480 + 700 * chance(); p.to = p.from * (0.7f + 0.8f * chance()); p.sweep = 0.4f; p.q = 7; p.rate = 38 + 60 * chance();
            v.pieces.push_back(p);
            break;
        }
        case Hit::Tool:                                        // somebody at work on the pad
            for (int i = 0, n = 1 + int(3 * chance()); i < n; ++i) metal(0.38f * float(i), 620 + 500 * chance(), 0.22f, 0.28f);
            break;
        case Hit::Lock:                                        // a part seats and its latch snaps shut: soft, short, and in tune
            tone(0, 0.055f, 0.75f, 118, 66, 0.03f);
            noise(0.004f, 0.0006f, 0.010f, 0.30f, 5200, 900, 0.02f);
            noise(0.058f, 0.0006f, 0.008f, 0.22f, 6800, 1500, 0.02f);
            tone(0.060f, 0.15f, 0.20f, 392 * z, 392 * z, 0.05f);
            tone(0.060f, 0.07f, 0.07f, 784 * z, 784 * z, 0.05f);
            break;
        case Hit::Count: return;
    }
    for (Piece& p : v.pieces) { p.gain *= s.gain; p.phase = chance(); }
    v.far1.tune(s.cutoff); v.far2.tune(s.cutoff * 1.4f);
    v.left = 1 - 0.6f * std::max(0.0f, s.pan);
    v.right = 1 + 0.6f * std::min(0.0f, s.pan);
    v.speed = 0.4f + 0.6f * clampf(mix_.speed, 0.2f, 1);
    voices_.push_back(std::move(v));
}

float Synth::piece(Piece& p, float speed) {
    const float dt = speed / kRate;
    p.age += dt;
    const float t = p.age - p.delay;
    if (t < 0) return 0;
    const float level = p.gain * (t < p.attack ? t / p.attack : std::exp(-(t - p.attack) / p.decay));
    const float slide = p.sweep > 0 ? std::exp(-t / p.sweep) : 1;
    const float hz = p.sweep > 0 ? p.to + (p.from - p.to) * slide : p.from;
    if (p.kind == Kind::Tone) {
        p.phase += hz * dt;
        p.phase -= std::floor(p.phase);
        return std::sin(kTwoPi * p.phase) * level * 0.5f;
    }
    if (p.held <= 0) { p.filter.tune(hz * speed, p.q); p.held = float(kBlock); }
    p.held -= 1;
    float x = white();
    if (p.kind == Kind::Grains) x = chance() < p.rate * dt ? (x > 0 ? 1.0f : -1.0f) * (0.3f + chance()) * 14 : 0;
    if (p.kind == Kind::Rub) {      // metal that sticks and slips many times a second
        p.phase += p.rate * (1 + 0.5f * x * 0.2f) * dt;
        x = 0;
        if (p.phase >= 1) { p.phase -= 1; x = 9 * (0.6f + 0.4f * chance()); }
    }
    p.filter(x);
    return (p.kind == Kind::Noise ? p.filter.low * (1.0f + 500 / (hz + 150)) : p.filter.band * (1 + 300 / (hz + 200))) * level * 0.8f;
}

// The warning sounds of a real crewed spacecraft, as NASA has published them: two tones in
// turn for trouble, a slow siren for fire, a harsh klaxon when the cabin loses air.
float Synth::alarm() {
    static const float smooth = follow(0.02f);
    if (alarmNow_ != mix_.alarm && alarmGain_ < 0.002f) { alarmNow_ = mix_.alarm; alarmClock_ = 0; }
    const float want = alarmNow_ == mix_.alarm ? mix_.alarmGain : 0;
    alarmGain_ += (want - alarmGain_) * smooth;
    thin_ += ((mix_.alarmByRadio ? 1.0f : 0.0f) - thin_) * smooth;
    if (alarmNow_ == Alarm::None || alarmGain_ < 1e-4f) return 0;
    alarmClock_ += 1.0 / kRate;
    const float t = float(alarmClock_);
    float hz = 0, hz2 = 0, on = 1;
    switch (alarmNow_) {
        case Alarm::Master: hz = std::fmod(t, 0.4f) < 0.2f ? 1000.0f : 375.0f; break;
        case Alarm::Fire: { const float c = std::fmod(t, 5.0f) / 2.5f; hz = 666 + 804 * (c < 1 ? c : 2 - c); break; }
        case Alarm::Pressure: hz = 270; hz2 = 2500; on = std::fmod(t, 0.285f) < 0.215f ? 1.0f : 0.0f; break;
        case Alarm::None: break;
    }
    float x = 0;
    for (int i = 0; i < 2; ++i) {
        const float f = i ? hz2 : hz;
        if (f <= 0) continue;
        alarmPhase_[i] += f / kRate;
        alarmPhase_[i] -= std::floor(alarmPhase_[i]);
        x += std::tanh(2.2f * std::sin(kTwoPi * alarmPhase_[i])) * (i ? 0.45f : 0.8f);
    }
    x *= on;
    radio_(x);
    return (x * (1 - thin_) + std::tanh(radio_.band * 2) * thin_) * alarmGain_ * 0.24f;
}

// An air raid style siren: a motor spins two rings of holes, and takes time to speed up and slow down.
float Synth::bigSiren() {
    SirenVoice& s = base_;
    s.clock += 1.0 / kRate;
    const float t = float(std::fmod(s.clock, 9.0));
    const float spin = t < 5 ? 1 - std::exp(-t / 1.5f) * 0.72f : 0.28f + 0.72f * std::exp(-(t - 5) / 2.2f) * 0.99f;
    const float hz = 505 * spin;
    s.phase += hz / kRate; s.phase -= std::floor(s.phase);
    s.phase2 += hz * 1.2f / kRate; s.phase2 -= std::floor(s.phase2);
    auto ring = [](float p) { const float w = std::sin(kTwoPi * p); return std::tanh(1.8f * w) + 0.28f * std::sin(2 * kTwoPi * p) + 0.12f * std::sin(3 * kTwoPi * p); };
    return (ring(s.phase) + 0.85f * ring(s.phase2)) * (0.45f + 0.55f * spin) * 0.30f;
}

float Synth::smallSiren(int which) {
    SirenVoice& s = responders_[size_t(which)];
    s.clock += 1.0 / kRate;
    // One wails, the other yelps for a while and then wails too
    const double period = which && std::fmod(s.clock, 14.0) < 6 ? 0.36 : 4.3 + 0.5 * which;
    const float c = float(std::fmod(s.clock, period) / period);
    const float sweep = c < 0.6f ? std::sin(c / 0.6f * kTwoPi / 4) : 1 - (c - 0.6f) / 0.4f;
    const float hz = (660 + 40 * float(which)) + 780 * sweep;
    s.phase += hz / kRate; s.phase -= std::floor(s.phase);
    return std::tanh(2.6f * std::sin(kTwoPi * s.phase)) * 0.4f;
}

void Synth::render(float* stereo, int frames) {
    static const float ramp = follow(0.03f), slow = follow(0.25f), pump = follow(0.004f), relax = follow(0.45f);
    for (int i = 0; i < frames; ++i) {
        if (i % kBlock == 0) tuneAll();
        open_ += ((mix_.paused ? 0.0f : 1.0f) - open_) * ramp;
        volume_ += (mix_.volume - volume_) * ramp;
        if (mix_.paused && open_ < 1e-4f) { stereo[2 * i] = stereo[2 * i + 1] = 0; continue; }   // time stands still
        float l = 0, r = 0, send = 0;
        for (size_t e = 0; e < engines_.size(); ++e) engine(engines_[e], mix_.engines[e], l, r);
        send += (l + r) * 0.35f;

        for (size_t b = 0; b < beds_.size(); ++b) {
            BedVoice& v = beds_[b];
            const Recipe& c = kRecipes[b];
            v.gain += (mix_.beds[b].gain - v.gain) * std::min(1.0f, 1 / (c.follow * kRate));
            v.tone += (mix_.beds[b].tone - v.tone) * slow;
            if (v.gain < 1e-5f) continue;
            // Slow noise swings from about -1 to 1 after this scaling
            const float sway = std::max(0.0f, 1 + c.sway * v.sway(white()) * 0.6f * std::sqrt(kRate / c.swayHz));
            for (int side = 0; side < 2; ++side) {
                v.filter[side](white());
                (side ? r : l) += (c.band ? v.filter[side].band : v.filter[side].low) * c.level * v.gain * std::min(sway, 2.5f);
            }
        }
        if (const float fans = beds_[size_t(Bed::Fans)].gain; fans > 1e-4f) {
            humClock_ += 1.0 / kRate;
            const float t = float(std::fmod(humClock_, 1.0));
            const float hum = (std::sin(kTwoPi * 117 * t) * 0.5f + std::sin(kTwoPi * 234 * t) * 0.25f + std::sin(kTwoPi * 401 * t) * 0.12f) * fans * 0.10f;
            l += hum; r += hum;
        }

        for (size_t k = 0; k < voices_.size();) {
            Voice& v = voices_[k];
            float x = 0;
            bool alive = false;
            for (Piece& p : v.pieces) {
                if (p.age > p.delay + p.attack + p.decay * 7) continue;
                x += piece(p, v.speed);
                alive = true;
            }
            x = v.far2(v.far1(x));
            l += x * v.left; r += x * v.right;
            send += x * 0.8f;
            if (alive) ++k;
            else { std::swap(voices_[k], voices_.back()); voices_.pop_back(); }
        }

        auto siren = [&](SirenVoice& s, const Mix::Siren& want, auto make) {
            s.now.gain += (want.gain - s.now.gain) * slow;
            s.now.cutoff += (want.cutoff - s.now.cutoff) * slow;
            s.now.pan += (want.pan - s.now.pan) * slow;
            if (s.now.gain < 1e-4f) { s.clock = 0; return; }
            const float x = s.far(make()) * s.now.gain;
            l += x * (1 - 0.6f * std::max(0.0f, s.now.pan));
            r += x * (1 + 0.6f * std::min(0.0f, s.now.pan));
            send += x * 1.3f;
        };
        siren(base_, mix_.baseSiren, [&] { return bigSiren(); });
        for (int k = 0; k < 2; ++k) siren(responders_[size_t(k)], mix_.responders[size_t(k)], [&] { return smallSiren(k); });

        // Echoes off the land and the water: eight delays feeding each other
        echo_ += (mix_.echo - echo_) * slow;
        std::array<float, 8> back;
        float sum = 0;
        for (size_t e = 0; e < echoes_.size(); ++e) { back[e] = echoes_[e].line[echoes_[e].at]; sum += back[e]; }
        for (size_t e = 0; e < echoes_.size(); ++e) {
            Echo& d = echoes_[e];
            d.line[d.at] = d.damp(send * echo_ + (back[e] - sum * 0.25f) * 0.80f) + 1e-20f;
            d.at = (d.at + 1) % d.line.size();
            (e % 2 ? r : l) += back[e] * 0.42f;
        }

        const float warn = alarm();
        l += warn; r += warn;
        // Everything else steps back a little while somebody talks
        voice_ += (mix_.voice - voice_) * ramp;
        hiss_ += (mix_.hiss - hiss_) * ramp;
        duck_ += ((talking_ ? 1 - 0.45f * std::min(1.0f, voice_) : 1.0f) - duck_) * slow;
        l *= duck_; r *= duck_;
        l -= rumbleCut_[0](l); r -= rumbleCut_[1](r);

        // Ears and microphones give way to loud sounds, and so does this: a blast pushes the rest down for a moment.
        const float peak = std::max(std::abs(l), std::abs(r));
        press_ += (peak - press_) * (peak > press_ ? pump : relax);
        const float ease = press_ > 0.45f ? std::pow(press_ / 0.45f, -0.62f) : 1.0f;
        const float gain = ease * volume_ * open_;
        const float voice = speech() * voice_ * 1.5f * volume_ * open_;
        // A soft ceiling: untouched below half, never past 1
        auto ceiling = [](float x) { const float a = std::abs(x); return a < 0.5f ? x : std::copysign(0.5f + 0.48f * std::tanh((a - 0.5f) / 0.48f), x); };
        stereo[2 * i] = ceiling(l * gain + voice);
        stereo[2 * i + 1] = ceiling(r * gain + voice);
    }
}

}  // namespace salvus
