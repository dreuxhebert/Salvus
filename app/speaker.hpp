// Sends the sound to the sound card, or into a WAV file next to a frame-by-frame recording.
#pragma once
#include <mutex>
#include <string>
#include <vector>
#include "raylib.h"
#include "soundscape.hpp"

namespace salvus {

class Speaker {
public:
    ~Speaker() { close(); }
    void open();                          // live, on the sound card. Stays silent if there is none
    void close();
    void startFile() { filing_ = true; }  // instead of open(): keep the samples for save()
    void capture(double seconds);
    bool save(const std::string& file) const;

    // All changes to the sound go through here, because the sound card asks for samples on its own thread.
    template <class F> void with(F change) {
        const std::lock_guard<std::mutex> hold(lock_);
        change(scape_);
    }

private:
    static void feed(void* out, unsigned int frames);

    std::mutex lock_;
    Synth synth_;
    Soundscape scape_{synth_};
    AudioStream stream_{};
    bool live_ = false, filing_ = false;
    double owed_ = 0;                     // samples not yet captured
    std::vector<int16_t> file_;
};

}  // namespace salvus
