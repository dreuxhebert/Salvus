// The voices of the crew, of mission control and of the station. They were spoken by a computer
// ahead of time, phrase by phrase, with tools/voices/speak.py, and are put together here: whole
// sentences, and single words for numbers, which is how people read numbers over a radio anyway.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "talk.hpp"

namespace salvus {

using Pcm = std::shared_ptr<const std::vector<float>>;      // one channel at the synth's rate

class Voices {
public:
    void load();
    // How long a line takes to say, s. < 0 when nobody has recorded any of it
    double length(Voice who, const std::string& text) const;
    std::vector<std::string> missing(Voice who, const std::string& text) const;     // phrases nobody has recorded
    Pcm make(Voice who, const std::string& text);           // null when there is nothing to hear

private:
    struct Clip { int group = 0, start = 0, count = 0; };   // samples at kRate, in one of the packed recordings
    struct Group { size_t at = 0, size = 0; std::vector<float> samples; int used = 0; };
    static constexpr int kRate = 16000;
    const Clip* find(Voice who, const std::string& phrase) const;
    const std::vector<float>& open(int group);
    std::map<std::string, Clip> clips_;
    std::vector<Group> groups_;
    int clock_ = 0;
};

}  // namespace salvus
