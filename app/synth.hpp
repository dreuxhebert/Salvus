// Makes every sound in Salvus from scratch: no recordings, so nothing to license.
// Knows nothing about rockets in flight or about the sound card. The Soundscape says what
// can be heard, and render() turns it into samples.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace salvus {

constexpr int kSampleRate = 48000;

// Steady sounds made of filtered noise.
enum class Bed { Wind, Entry, Fire, Leak, Jets, Canopy, Breeze, Surf, Vent, Fans, CabinAir, Rush, Count };

// Things that happen once.
enum class Hit {
    Ignition, Release, Impact, Clang, Staging, Clunk, Explosion, Crash, Tearing,
    Canopy, Rip, Touchdown, Splash, SonicBoom, Creak, Tool, Lock, Count
};

enum class Alarm { None, Master, Fire, Pressure };

// Everything the listener hears at this moment.
struct Mix {
    struct Engine {
        float gain = 0;        // 0..1
        float pitch = 1;       // 1 = the full booster, higher for smaller engines
        float cutoff = 18000;  // Hz: air and walls swallow what is above
        float crackle = 0;     // 0..1, the tearing sound of shock waves
        float pan = 0;         // -1 left .. 1 right
    };
    std::array<Engine, 2> engines;
    struct Layer { float gain = 0, tone = 1; };   // tone moves the pitch up or down
    std::array<Layer, size_t(Bed::Count)> beds;
    Layer& bed(Bed b) { return beds[size_t(b)]; }

    Alarm alarm = Alarm::None;
    float alarmGain = 0;
    bool alarmByRadio = false;       // thin and far away, for views outside the cabin
    struct Siren { float gain = 0, cutoff = 6000, pan = 0; };
    Siren baseSiren;                 // the big horn at the launch site
    std::array<Siren, 2> responders; // rescue crews on their way

    float echo = 0;                  // how much the land throws back
    float speed = 1;                 // below 1 in slow motion: everything deeper
    float volume = 1;
    float voice = 1;                 // how loud people talk
    float hiss = 0;                  // 0..1, how much of the radio signal is lost
    bool paused = false;
};

class Synth {
public:
    Synth();
    void set(const Mix& m) { mix_ = m; }
    struct Strike { Hit what = Hit::Clang; float gain = 1, size = 1, cutoff = 18000, pan = 0; };
    void strike(const Strike& s);
    // Somebody talks, one at a time: a new voice cuts off the last one
    struct Speech { std::shared_ptr<const std::vector<float>> pcm; bool radio = false, ground = false; };
    void speak(Speech s);
    void silence();                              // cut everything off, for a new flight
    void render(float* stereo, int frames);      // interleaved left, right, always inside -1..1

private:
    static constexpr float kRate = float(kSampleRate);

    struct LowPass {      // one pole
        float y = 0, a = 1;
        void tune(float hz);
        float operator()(float x) { return y += a * (x - y); }
    };
    struct Filter {       // state variable filter: low, band and high at once
        float g = 0, k = 1, s1 = 0, s2 = 0, low = 0, band = 0, high = 0;
        void tune(float hz, float q);
        void operator()(float x) {
            high = (x - (k + g) * s1 - s2) / (1 + g * (g + k));
            band = g * high + s1; s1 = g * high + band;
            low = g * band + s2; s2 = g * band + low;
        }
    };
    struct EngineVoice {
        Mix::Engine now;
        LowPass slow, quick, body[2], far1[2], far2[2], hum[2];
        Filter deep, tear[2];
        std::array<float, 512> line{};
        int at = 0;
        float shock = 0, shockSide = 0;
    };
    struct BedVoice { float gain = 0, tone = 1; Filter filter[2]; LowPass sway; };
    // One-shots are built from a few simple pieces, each with its own envelope.
    enum class Kind { Noise, Band, Tone, Grains, Rub };
    struct Piece {
        Kind kind = Kind::Noise;
        float delay = 0, attack = 0.001f, decay = 0.1f, gain = 1;   // s
        float from = 1000, to = 1000, sweep = 0.1f, q = 0.8f;       // Hz, and how fast it slides
        float rate = 0;                                             // Grains, Rub: per second
        // running
        float age = 0, phase = 0, held = 0;
        Filter filter;
    };
    struct Voice { std::vector<Piece> pieces; LowPass far1, far2; float left = 1, right = 1, speed = 1, send = 1; };
    struct SirenVoice { Mix::Siren now; double clock = 0; float phase = 0, phase2 = 0; LowPass far; };

    float white() {
        seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5;
        return float(int32_t(seed_)) * (1 / 2147483648.0f);
    }
    float chance() { return 0.5f + 0.5f * white(); }
    void tuneAll();                              // once per block
    void engine(EngineVoice& v, const Mix::Engine& want, float& l, float& r);
    float piece(Piece& p, float speed);
    float alarm();
    float bigSiren();
    float smallSiren(int which);
    float speech();

    Mix mix_;
    uint32_t seed_ = 0x5A17u;
    std::array<EngineVoice, 2> engines_;
    std::array<BedVoice, size_t(Bed::Count)> beds_;
    std::vector<Voice> voices_;
    SirenVoice base_;
    std::array<SirenVoice, 2> responders_;
    double alarmClock_ = 0;
    Alarm alarmNow_ = Alarm::None;
    float alarmGain_ = 0, alarmPhase_[2]{}, thin_ = 0;
    Filter radio_;
    // The voice: cut to what a small microphone and a radio carry. Control opens and closes with a beep
    Speech said_;
    size_t saidAt_ = 0;
    double saidClock_ = 0;
    bool talking_ = false;
    float beep_ = 0, voice_ = 0, hiss_ = 0, open2_ = 0, duck_ = 1;
    Filter low_, high_, air_;
    struct Echo { std::vector<float> line; size_t at = 0; LowPass damp; };
    std::array<Echo, 8> echoes_;
    double humClock_ = 0;                         // clock of the hum in the cabin fans
    float echo_ = 0, volume_ = 0, open_ = 0, press_ = 0;
    LowPass rumbleCut_[2];                       // removes what no speaker can play
};

}  // namespace salvus
