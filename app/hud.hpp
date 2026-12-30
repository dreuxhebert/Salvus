// Text and gauges over the picture.
#pragma once
#include <vector>
#include "director.hpp"
#include "player.hpp"

namespace salvus {

class Hud {
public:
    void load();
    void draw(const Sim& sim, const Autopilot& pilot, const Director& director, double warp, bool paused, double clock);
    void drawHelp();
    void drawStatic(const Director& director, double time);   // a hull camera losing its signal
    // The fast forward button, top right, offered in slow moments
    Rectangle skipButton() const;
    void drawSkip(bool on, bool hovered);
    // The dial, the throttle and the next step, for a person at the controls
    void drawFlying(const Sim& sim, const Player& player);
    void drawSliding(const Player::Guide& g, float x, float y);        // next to the station: the way to go and the drift
    void note(const std::string& s);   // a short message in the middle of the screen
    int width = 1280, height = 720;    // of the picture it is drawn on
    static Texture2D loadLogo();
    const Font& font(bool bold) const { return bold ? bold_ : medium_; }
    // Sizes are for a 1080 line screen. `align` 0.5 centres on x, 1 ends there.
    void text(const std::string& s, float x, float y, float size, Color c, bool bold = false, float align = 0);
    // Wraps at `width`, returns the height used. A clear colour only measures.
    float paragraph(const std::string& s, float x, float y, float size, float width, Color c, bool bold = false, float align = 0);
    // The rocket as a small diagram, `h` tall. Also used on the displays in the cabin.
    void vehicle(const Body& b, float x, float y, float h);
    Flier flier = Flier::Crew;
    bool seat = false;        // looking at the displays: buttons stay off them
    bool inside = false;      // in the cabin the crew says what is going on, so leave the panels out

private:
    void alarms(const Sim& sim, float x, float y);
    void emergency(const Sim& sim, const Emergency& e, float x, float y);
    void trip(const Sim& sim, const Autopilot& pilot, float x, float y);      // the station, and what comes next
    void views(const Director& director, const Sim& sim);
    void ending(const Sim& sim, const Autopilot& pilot);
    Font medium_{}, bold_{};
    double finishedAt_ = -1;
    float u_ = 1;             // one "pixel" at 1080p
};

}  // namespace salvus
