// Buttons, sliders and lists for the rocket builder. Everything is drawn and asked in one go, once per picture:
// `if (ui.button(...)) ...`. Places and sizes are for a screen 1080 lines high.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "hud.hpp"

namespace salvus {

struct UiInput {
    Vector2 at{};                        // of the mouse, pixels
    bool down = false, pressed = false;  // left button
    bool turning = false;                // right or middle button
    Vector2 moved{};
    float wheel = 0;
    double dt = 0;
    std::string typed;                   // letters since the last picture
    std::function<bool(int)> hit = [](int) { return false; };     // a key, raylib code
    bool ctrl = false, shift = false;
};

namespace look {
constexpr Color kPanel{24, 27, 31, 244}, kRaised{42, 47, 53, 255}, kHover{58, 64, 72, 255}, kLine{58, 63, 70, 255}, kDeep{15, 17, 20, 255};
constexpr Color kText{238, 241, 245, 255}, kDim{166, 175, 186, 255}, kFaint{118, 126, 136, 255}, kInk{16, 18, 21, 255}, kActive{244, 246, 248, 255};
constexpr Color kGood{98, 205, 136, 255}, kWarn{245, 184, 66, 255}, kBad{255, 96, 86, 255}, kBlue{128, 190, 255, 255};
}

class Ui {
public:
    struct Box { float x = 0, y = 0, w = 0, h = 0; };
    enum class Change { None, Moving, Done };

    void begin(Hud& hud, const UiInput& in);
    void end();                                       // draws what lies on top: lists that are open, hints
    const UiInput& in() const { return in_; }
    float width() const { return w_; }                // the height is always 1080
    Vector2 mouse() const { return {in_.at.x / u_, in_.at.y / u_}; }
    float unit() const { return u_; }                 // pixels

    // Areas that catch the mouse. Higher layers cover lower ones.
    void area(const Box& b, int layer = 0);
    void layer(int l) { layer_ = l; }
    bool hover(const Box& b) const;
    bool click(const Box& b) const { return in_.pressed && hover(b); }
    bool onNothing() const;                           // the mouse is over the picture behind it all
    bool typing() const { return !field_.empty(); }
    bool dragging() const { return !held_.empty(); }
    bool listOpen() const { return !list_.id.empty(); }
    void letGo() { field_.clear(); held_.clear(); list_ = {}; }

    void rect(const Box& b, Color c, float round = 0);
    void frame(const Box& b, Color c, float round = 0, float thick = 1.5f);
    void line(float x0, float y0, float x1, float y1, Color c, float thick = 1.5f);
    void disc(float x, float y, float r, Color c);
    void text(const std::string& s, float x, float y, float size, Color c, bool bold = false, float align = 0);
    void picture(const Texture2D& t, const Box& b);      // one that was rendered, so it stands on its head
    float paragraph(const std::string& s, float x, float y, float size, float wide, Color c, bool bold = false);
    float wide(const std::string& s, float size, bool bold = false) const;
    std::string cut(const std::string& s, float size, float wide, bool bold = false) const;      // with ... if it does not fit

    enum class Style { Plain, Main, Quiet, Bad };
    bool button(const Box& b, const std::string& label, Style style = Style::Plain, bool on = true, float size = 21);
    int choice(const Box& b, const std::vector<std::string>& options, int now, float size = 20);  // side by side, returns the one that is on
    // Name on the left, number on the right to type in, bar below. 54 high
    Change slider(const std::string& id, const Box& b, const std::string& label, double& v, double lo, double hi, double step, const std::string& unit, int digits = -1, double mark = -1);
    bool list(const std::string& id, const Box& b, const std::string& label, const std::vector<std::string>& options, int& now);     // 62 high
    bool check(const Box& b, const std::string& label, bool& on);
    Change field(const std::string& id, const Box& b, std::string& s, float size = 26, size_t most = 40);
    void hint(const Box& b, const std::string& s);
    void toast(const std::string& s) { toast_ = s; toastFor_ = 3.4; }

    void scissor(const Box& b);
    void endScissor();

private:
    struct Area { Box b; int layer; };
    struct List { std::string id; Box from; std::vector<std::string> options; int now = -1; float scroll = 0; };
    Hud* hud_ = nullptr;
    UiInput in_;
    float u_ = 1, w_ = 1920;
    int layer_ = 0;
    std::vector<Area> areas_, last_;
    std::string held_, field_, buffer_, toast_;
    bool fresh_ = false;                              // the whole field is replaced by the next letter
    List list_;
    std::string picked_;                              // list that somebody has just chosen from
    int pick_ = -1;
    std::string hint_, hintNow_;
    double hintFor_ = 0, toastFor_ = 0, clock_ = 0;
    bool clipped_ = false;
    Box clip_;
};

}  // namespace salvus
