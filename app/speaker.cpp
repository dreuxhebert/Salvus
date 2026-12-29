#include "speaker.hpp"

#include <cmath>
#include <fstream>

namespace salvus {
namespace {
Speaker* playing = nullptr;    // raylib's callback carries no pointer of ours
}

void Speaker::feed(void* out, unsigned int frames) {
    const std::lock_guard<std::mutex> hold(playing->lock_);
    playing->synth_.render(static_cast<float*>(out), int(frames));
}

void Speaker::open() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    stream_ = LoadAudioStream(unsigned(kSampleRate), 32, 2);
    if (!IsAudioStreamValid(stream_)) { CloseAudioDevice(); return; }
    live_ = true;
    playing = this;
    SetAudioStreamCallback(stream_, feed);
    PlayAudioStream(stream_);
}

void Speaker::close() {
    if (!live_) return;
    live_ = false;
    StopAudioStream(stream_);
    UnloadAudioStream(stream_);
    CloseAudioDevice();
    playing = nullptr;
}

void Speaker::capture(double seconds) {
    if (!filing_) return;
    owed_ += seconds * kSampleRate;
    const int n = int(owed_);
    owed_ -= n;
    std::vector<float> part(size_t(n) * 2);
    synth_.render(part.data(), n);
    for (float v : part) file_.push_back(int16_t(std::lround(v * 32767)));
}

bool Speaker::save(const std::string& name) const {
    std::ofstream out(name, std::ios::binary);
    // The header of a WAV file: 16 bit stereo. Every machine this runs on is little-endian, as WAV wants
    auto put = [&](uint32_t v, int bytes) { out.write(reinterpret_cast<const char*>(&v), bytes); };
    const uint32_t size = uint32_t(file_.size() * 2);
    out.write("RIFF", 4); put(36 + size, 4); out.write("WAVEfmt ", 8);
    put(16, 4); put(1, 2); put(2, 2); put(uint32_t(kSampleRate), 4); put(uint32_t(kSampleRate) * 4, 4); put(4, 2); put(16, 2);
    out.write("data", 4); put(size, 4);
    out.write(reinterpret_cast<const char*>(file_.data()), std::streamsize(size));
    return bool(out);
}

}  // namespace salvus
