#include "voices.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include "assets.hpp"
#include "raylib.h"
#include "synth.hpp"

namespace salvus {
namespace {
constexpr double kSentence = 0.20, kWord = 0.02, kPause = 0.10;       // s of silence after a sentence, after a word of a number, for an unknown phrase
double after(const std::string& phrase) { return phrase.find_last_of(".!?") == phrase.size() - 1 ? kSentence : kWord; }
}  // namespace

// The pack: a line with the number of groups and clips, a line for each, then the recordings one after the other
void Voices::load() {
    const assets::Blob& pack = assets::voices_pack;
    const char* data = reinterpret_cast<const char*>(pack.data);
    const std::string mark = "\n\n";
    const char* end = std::search(data, data + pack.size, mark.begin(), mark.end());
    if (end == data + pack.size) return;
    std::istringstream in(std::string(data, end));
    size_t groups = 0, clips = 0, at = size_t(end - data) + mark.size();
    in >> groups >> clips;
    for (size_t i = 0; i < groups; ++i) { Group g; in >> g.size; g.at = at; at += g.size; groups_.push_back(std::move(g)); }
    for (size_t i = 0; i < clips; ++i) {
        Clip c;
        std::string key;
        in >> c.group >> c.start >> c.count;
        in.get();
        std::getline(in, key);
        clips_[key] = c;
    }
}

const Voices::Clip* Voices::find(Voice who, const std::string& phrase) const {
    const auto it = clips_.find(std::to_string(int(who)) + " " + phrase);
    return it == clips_.end() ? nullptr : &it->second;
}

std::vector<std::string> Voices::missing(Voice who, const std::string& text) const {
    std::vector<std::string> out;
    for (const std::string& p : Talk::phrases(text)) if (!find(who, p)) out.push_back(p);
    return out;
}

double Voices::length(Voice who, const std::string& text) const {
    double sum = 0;
    bool any = false;
    for (const std::string& p : Talk::phrases(text)) {
        const Clip* c = find(who, p);
        any |= c != nullptr;
        sum += c ? double(c->count) / kRate + after(p) : kPause;
    }
    return any ? sum : -1;
}

const std::vector<float>& Voices::open(int group) {
    Group& g = groups_[size_t(group)];
    g.used = ++clock_;
    if (!g.samples.empty()) return g.samples;
    Wave w = LoadWaveFromMemory(".ogg", assets::voices_pack.data + g.at, int(g.size));
    if (IsWaveValid(w)) {
        float* s = LoadWaveSamples(w);
        g.samples.resize(w.frameCount);
        for (size_t i = 0; i < g.samples.size(); ++i) g.samples[i] = s[i * w.channels];
        UnloadWaveSamples(s);
    } else g.samples.assign(1, 0.0f);
    UnloadWave(w);
    // Keep the last few open
    std::vector<Group*> all;
    for (Group& o : groups_) if (!o.samples.empty()) all.push_back(&o);
    if (all.size() > 24) { Group* old = *std::min_element(all.begin(), all.end(), [](const Group* a, const Group* b) { return a->used < b->used; }); if (old != &g) old->samples = {}; }
    return g.samples;
}

Pcm Voices::make(Voice who, const std::string& text) {
    if (length(who, text) < 0) return nullptr;
    auto out = std::make_shared<std::vector<float>>();
    constexpr int kUp = kSampleRate / kRate;
    static_assert(kUp * kRate == kSampleRate);
    for (const std::string& p : Talk::phrases(text)) {
        const Clip* c = find(who, p);
        if (!c) { out->resize(out->size() + size_t(kPause * kSampleRate)); continue; }
        const std::vector<float>& s = open(c->group);
        auto at = [&](int i) { i += c->start; return i >= c->start && i < c->start + c->count && i < int(s.size()) ? s[size_t(i)] : 0.0f; };
        for (int i = 0; i < c->count; ++i) for (int k = 0; k < kUp; ++k) {          // a smooth curve through the samples
            const float t = float(k) / kUp, a = at(i - 1), b = at(i), d = at(i + 1), e = at(i + 2);
            out->push_back(b + 0.5f * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a))));
        }
        out->resize(out->size() + size_t(after(p) * kSampleRate));
    }
    return out;
}

}  // namespace salvus
