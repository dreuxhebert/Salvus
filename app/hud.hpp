// Text and gauges over the picture.
#pragma once
#include <vector>
#include "director.hpp"

namespace salvus {

class Hud {
public:
    void load();
    void draw(const Sim& sim, const Autopilot& pilot, const Director& director, double warp, bool paused, double clock);
    void drawMenu(const std::vector<Scenario>& list, int selected);
    void drawHelp();
    void note(const std::string& s);   // a short message in the middle of the screen
    int width = 1280, height = 720;    // of the picture it is drawn on
    static Texture2D makeLettering(const Font& font);
    const Font& bold() const { return bold_; }

private:
    void text(const std::string& s, float x, float y, float size, Color c, bool bold = false, float align = 0);
    void vehicle(const Body& b, float x, float y, float u);
    Font medium_{}, bold_{};
    double finishedAt_ = -1;
    float u_ = 1;             // one "pixel" at 1080p
};

}  // namespace salvus
