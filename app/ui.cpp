#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace salvus {
using namespace look;
namespace {
bool within(const Ui::Box& b, Vector2 p) { return p.x >= b.x && p.y >= b.y && p.x < b.x + b.w && p.y < b.y + b.h; }
std::string number(double v, int digits) {
    char s[48];
    if (digits < 0) digits = std::abs(v) >= 1000 || std::abs(v - std::round(v)) < 1e-6 ? 0 : std::abs(v * 10 - std::round(v * 10)) < 1e-5 ? 1 : 2;
    std::snprintf(s, sizeof s, "%.*f", digits, v);
    return s;
}
void dropLast(std::string& s) {              // one letter, which may be several bytes
    while (!s.empty()) { const bool more = (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80; s.pop_back(); if (!more) break; }
}
}  // namespace

void Ui::begin(Hud& hud, const UiInput& in) {
    hud_ = &hud; in_ = in;
    u_ = float(hud.height) / 1080.0f;
    w_ = float(hud.width) / u_;
    layer_ = 0;
    clock_ += in.dt;
    last_.swap(areas_);
    areas_.clear();
    hintNow_.clear();
    if (!in_.down && !in_.pressed) held_.clear();
    if (!list_.id.empty()) {                 // an open list takes the mouse and the escape key
        const float row = 40, h = std::min(520.0f, row * float(list_.options.size()) + 12), below = list_.from.y + list_.from.h + 4;
        const Box b{list_.from.x, below + h > 1070 ? std::max(8.0f, list_.from.y - h - 4) : below, list_.from.w, h};
        area({0, 0, w_, 1080}, 90);
        layer_ = 90;
        if (in_.wheel != 0) list_.scroll -= in_.wheel * 60;
        list_.scroll = std::clamp(list_.scroll, 0.0f, std::max(0.0f, row * float(list_.options.size()) + 12 - h));
        if (in_.pressed) {
            const int i = int(std::floor((mouse().y - b.y - 6 + list_.scroll) / row));
            if (within(b, mouse()) && i >= 0 && i < int(list_.options.size())) { picked_ = list_.id; pick_ = i; }
            list_ = {};
            in_.pressed = false;
        } else if (in_.hit(KEY_ESCAPE)) list_ = {};
        in_.wheel = 0;
        layer_ = 0;
    }
}

void Ui::end() {
    layer_ = 90;
    if (!list_.id.empty()) {
        const float row = 40, h = std::min(520.0f, row * float(list_.options.size()) + 12), below = list_.from.y + list_.from.h + 4;
        const Box b{list_.from.x, below + h > 1070 ? std::max(8.0f, list_.from.y - h - 4) : below, list_.from.w, h};
        rect({b.x - 3, b.y - 3, b.w + 6, b.h + 6}, {0, 0, 0, 120}, 9);
        rect(b, kRaised, 7);
        scissor(b);
        for (size_t i = 0; i < list_.options.size(); ++i) {
            const Box r{b.x + 6, b.y + 6 + row * float(i) - list_.scroll, b.w - 12, row};
            if (r.y > b.y + b.h || r.y + r.h < b.y) continue;
            const bool on = within(r, mouse()) && within(b, mouse());
            if (on || int(i) == list_.now) rect(r, on ? kActive : kHover, 5);
            const std::string& s = list_.options[i];
            const size_t bar = s.find('|');
            text(s.substr(0, bar), r.x + 12, r.y + 8, 21, on ? kInk : kText);
            if (bar != std::string::npos) text(s.substr(bar + 1), r.x + r.w - 10, r.y + 10, 18, on ? kInk : kDim, false, 1);
        }
        endScissor();
    }
    hintFor_ = !hintNow_.empty() && hintNow_ == hint_ ? hintFor_ + in_.dt : 0;
    hint_ = hintNow_;
    if (hintFor_ > 0.45 && list_.id.empty()) {
        const float wideBox = 330, h = hud_->paragraph(hint_, 0, 0, 20, (wideBox - 28) * u_, BLANK) / u_ + 22;
        Box b{std::min(mouse().x + 16, w_ - wideBox - 8), mouse().y + 22, wideBox, h};
        if (b.y + h > 1072) b.y = mouse().y - h - 12;
        rect({b.x - 2, b.y - 2, b.w + 4, b.h + 4}, {0, 0, 0, 140}, 8);
        rect(b, kActive, 6);
        paragraph(hint_, b.x + 14, b.y + 10, 20, wideBox - 28, kInk);
    }
    if (toastFor_ > 0) {
        toastFor_ -= in_.dt;
        const float t = float(std::min(1.0, toastFor_ * 3)), wideBox = wide(toast_, 23) + 44, x = w_ / 2 - wideBox / 2;
        rect({x, 128, wideBox, 46}, Fade(kActive, t), 23);
        text(toast_, w_ / 2, 139, 23, Fade(kInk, t), false, 0.5f);
    }
    picked_.clear();
    // One click has one meaning
    if (in_.pressed && !field_.empty() && fresh_) fresh_ = true;
}

void Ui::area(const Box& b, int l) { areas_.push_back({b, l}); }
bool Ui::hover(const Box& b) const {
    const Vector2 m = mouse();
    if (!within(b, m) || (clipped_ && !within(clip_, m))) return false;
    for (const Area& a : last_) if (a.layer > layer_ && within(a.b, m)) return false;
    return true;
}
bool Ui::onNothing() const {
    for (const Area& a : last_) if (within(a.b, mouse())) return false;
    return held_.empty();
}

void Ui::rect(const Box& b, Color c, float round) {
    const Rectangle r{b.x * u_, b.y * u_, b.w * u_, b.h * u_};
    if (round > 0 && r.width > 1 && r.height > 1) DrawRectangleRounded(r, std::min(1.0f, 2 * round * u_ / std::min(r.width, r.height)), 6, c);
    else DrawRectangleRec(r, c);
}
void Ui::frame(const Box& b, Color c, float round, float thick) {
    const Rectangle r{b.x * u_, b.y * u_, b.w * u_, b.h * u_};
    DrawRectangleRoundedLinesEx(r, std::min(1.0f, 2 * round * u_ / std::min(r.width, r.height)), 6, std::max(1.0f, thick * u_), c);
}
void Ui::line(float x0, float y0, float x1, float y1, Color c, float thick) { DrawLineEx({x0 * u_, y0 * u_}, {x1 * u_, y1 * u_}, std::max(1.0f, thick * u_), c); }
void Ui::disc(float x, float y, float r, Color c) { DrawCircleV({x * u_, y * u_}, r * u_, c); }
// "kg/m²": the font has no raised digits, so they are drawn as small ones
static std::string raised(std::string& s) {
    for (const auto& [sign, digit] : {std::pair<const char*, const char*>{"²", "2"}, {"³", "3"}})
        if (s.size() > 2 && s.compare(s.size() - 2, 2, sign) == 0) { s.resize(s.size() - 2); return digit; }
    return "";
}
void Ui::text(const std::string& whole, float x, float y, float size, Color c, bool bold, float align) {
    std::string s = whole;
    if (const std::string digit = raised(s); !digit.empty()) {
        x -= wide(whole, size, bold) * align;
        text(s, x, y, size, c, bold);
        text(digit, x + wide(s, size, bold) + size * 0.03f, y - size * 0.02f, size * 0.62f, c, bold);
        return;
    }
    const Font& f = hud_->font(bold);
    const float px = size * u_, gap = px * 0.03f, w = align > 0 ? MeasureTextEx(f, s.c_str(), px, gap).x : 0;
    DrawTextEx(f, s.c_str(), {std::round(x * u_ - w * align), std::round(y * u_)}, px, gap, c);
}
float Ui::wide(const std::string& whole, float size, bool bold) const {
    std::string s = whole;
    if (const std::string digit = raised(s); !digit.empty()) return wide(s, size, bold) + wide(digit, size * 0.62f, bold) + size * 0.03f;
    return MeasureTextEx(hud_->font(bold), s.c_str(), size * u_, size * u_ * 0.03f).x / u_;
}
std::string Ui::cut(const std::string& s, float size, float most, bool bold) const {
    if (wide(s, size, bold) <= most) return s;
    std::string t = s;
    while (!t.empty() && wide(t + "...", size, bold) > most) dropLast(t);
    return t + "...";
}
void Ui::picture(const Texture2D& t, const Box& b) { DrawTexturePro(t, {0, 0, float(t.width), -float(t.height)}, {b.x * u_, b.y * u_, b.w * u_, b.h * u_}, {0, 0}, 0, WHITE); }
float Ui::paragraph(const std::string& s, float x, float y, float size, float most, Color c, bool bold) {
    std::string row;
    const float top = y;
    auto flush = [&] { if (c.a > 0) text(row, x, y, size, c, bold); y += size * 1.16f; };
    for (size_t i = 0; i < s.size();) {
        const size_t end = std::min(s.find(' ', i), s.size());
        const std::string word = s.substr(i, end - i), longer = row.empty() ? word : row + " " + word;
        if (!row.empty() && wide(longer, size, bold) > most) { flush(); row = word; } else row = longer;
        i = end + 1;
    }
    flush();
    return y - top;
}

bool Ui::button(const Box& b, const std::string& label, Style style, bool on, float size) {
    const bool over = on && hover(b);
    Color back = kRaised, ink = kText;
    if (style == Style::Main) { back = kActive; ink = kInk; }
    if (style == Style::Bad) { back = {110, 34, 30, 255}; }
    if (style == Style::Quiet) { back = {0, 0, 0, 0}; ink = kDim; }
    if (over) { back = style == Style::Main ? WHITE : style == Style::Bad ? Color{176, 48, 40, 255} : kHover; if (style != Style::Main) ink = kText; }
    if (!on) { back.a = (unsigned char)(back.a / 3); ink = kFaint; }
    if (back.a) rect(b, back, 6);
    text(label, b.x + b.w / 2, b.y + b.h / 2 - size * 0.54f, size, ink, style == Style::Main, 0.5f);
    return over && in_.pressed;
}
int Ui::choice(const Box& b, const std::vector<std::string>& o, int now, float size) {
    rect(b, kDeep, 7);
    const float w = (b.w - 6) / float(o.size());
    for (int i = 0; i < int(o.size()); ++i) {
        const Box r{b.x + 3 + w * float(i), b.y + 3, w, b.h - 6};
        const bool over = hover(r);
        if (i == now) rect(r, kActive, 5); else if (over) rect(r, kRaised, 5);
        text(o[size_t(i)], r.x + r.w / 2, r.y + r.h / 2 - size * 0.54f, size, i == now ? kInk : over ? kText : kDim, false, 0.5f);
        if (over && in_.pressed) now = i;
    }
    return now;
}

Ui::Change Ui::field(const std::string& id, const Box& b, std::string& s, float size, size_t most) {
    const bool over = hover(b);
    Change done = Change::None;
    if (field_ == id) {
        if (!in_.typed.empty()) { if (fresh_) buffer_.clear(); fresh_ = false; if (buffer_.size() + in_.typed.size() <= most) buffer_ += in_.typed; }
        if (in_.hit(KEY_BACKSPACE)) { if (fresh_) buffer_.clear(); else dropLast(buffer_); fresh_ = false; }
        if (in_.hit(KEY_ENTER) || in_.hit(KEY_KP_ENTER) || in_.hit(KEY_TAB) || (in_.pressed && !over)) { s = buffer_; field_.clear(); done = Change::Done; }
        else if (in_.hit(KEY_ESCAPE)) field_.clear();
    } else if (over && in_.pressed) { field_ = id; buffer_ = s; fresh_ = true; }
    const bool on = field_ == id;
    rect(b, on ? kDeep : over ? kHover : Color{34, 38, 43, 255}, 5);
    if (on) frame(b, kBlue, 5);
    const std::string shown = cut(on ? buffer_ : s, size, b.w - 20, size > 24);
    const float ty = b.y + b.h / 2 - size * 0.54f;
    if (on && fresh_ && !shown.empty()) rect({b.x + 8, b.y + 5, wide(shown, size, size > 24) + 5, b.h - 10}, {60, 100, 150, 255}, 2);
    text(shown, b.x + 10, ty, size, kText, size > 24);
    if (on && !fresh_ && std::fmod(clock_, 1.0) < 0.55) { const float x = b.x + 12 + wide(shown, size, size > 24); line(x, b.y + 7, x, b.y + b.h - 7, kText); }
    return done;
}

Ui::Change Ui::slider(const std::string& id, const Box& b, const std::string& label, double& v, double lo, double hi, double step, const std::string& unit, int digits, double mark) {
    Change out = Change::None;
    const float boxW = 118;
    text(label, b.x, b.y + 4, 21, kText);
    std::string s = number(v, digits);
    const std::string shown = field_ == id + "#" ? s : unit.empty() ? s : s + " " + unit;
    std::string typed = field_ == id + "#" ? s : shown;
    const Box n{b.x + b.w - boxW, b.y, boxW, 29};
    if (hover(n) && in_.pressed && field_ != id + "#") typed = s;        // the number alone, to type over
    if (field(id + "#", n, typed, 21, 12) == Change::Done) {
        for (char& c : typed) if (c == ',') c = '.';
        char* end = nullptr;
        const double x = std::strtod(typed.c_str(), &end);
        if (end != typed.c_str() && std::isfinite(x) && std::abs(x - v) > 1e-9) { v = x; out = Change::Done; }
    }
    const Box bar{b.x, b.y + 33, b.w, 18};
    const float r = 8, span = bar.w - 2 * r, cy = bar.y + 9;
    if (in_.pressed && hover(bar)) held_ = id;
    if (held_ == id) {
        double x = lo + double(std::clamp((mouse().x - bar.x - r) / span, 0.0f, 1.0f)) * (hi - lo);
        x = std::clamp(std::round(x / step) * step, lo, hi);
        if (std::abs(x - v) > 1e-9) { v = x; out = Change::Moving; }
    }
    const float k = float(std::clamp((v - lo) / std::max(1e-9, hi - lo), 0.0, 1.0)), x = bar.x + r + span * k;
    rect({bar.x + r, cy - 2, span, 4}, kLine, 2);
    rect({bar.x + r, cy - 2, span * k, 4}, held_ == id ? kBlue : Color{150, 160, 172, 255}, 2);
    if (mark >= lo && mark <= hi) { const float mx = bar.x + r + span * float((mark - lo) / (hi - lo)); rect({mx - 1.5f, cy - 9, 3, 18}, kWarn, 1); }
    disc(x, cy, held_ == id || hover(bar) ? 9.0f : 7.5f, held_ == id ? kBlue : kActive);
    return out;
}

bool Ui::list(const std::string& id, const Box& b, const std::string& label, const std::vector<std::string>& options, int& now) {
    if (!label.empty()) text(label, b.x, b.y, 20, kDim);
    const float dy = label.empty() ? 0.0f : 24.0f;
    const Box r{b.x, b.y + dy, b.w, 36};
    const bool over = hover(r);
    rect(r, over || list_.id == id ? kHover : kRaised, 6);
    const std::string s = now >= 0 && now < int(options.size()) ? options[size_t(now)] : "";
    text(cut(s.substr(0, s.find('|')), 21, r.w - 44), r.x + 12, r.y + 7, 21, kText);
    const float cx = r.x + r.w - 20, cy = r.y + 16;
    line(cx - 5, cy - 1, cx, cy + 5, kDim, 2); line(cx, cy + 5, cx + 5, cy - 1, kDim, 2);
    if (over && in_.pressed) { list_ = {id, r, options, now, std::max(0.0f, 40.0f * float(now) - 200)}; in_.pressed = false; }
    if (picked_ == id) { const bool other = pick_ != now; now = pick_; picked_.clear(); return other; }
    return false;
}
bool Ui::check(const Box& b, const std::string& label, bool& on) {
    const bool over = hover(b);
    const Box r{b.x, b.y + b.h / 2 - 10, 20, 20};
    rect(r, on ? kActive : kDeep, 4);
    frame(r, over ? kText : kFaint, 4);
    if (on) { line(r.x + 4.5f, r.y + 10, r.x + 8.5f, r.y + 14.5f, kInk, 2.5f); line(r.x + 8.5f, r.y + 14.5f, r.x + 15.5f, r.y + 5.5f, kInk, 2.5f); }
    text(label, b.x + 30, b.y + b.h / 2 - 11, 20, over ? kText : kDim);
    if (over && in_.pressed) { on = !on; return true; }
    return false;
}
void Ui::hint(const Box& b, const std::string& s) { if (hover(b)) hintNow_ = s; }

void Ui::scissor(const Box& b) { clipped_ = true; clip_ = b; BeginScissorMode(int(b.x * u_), int(b.y * u_), int(b.w * u_), int(b.h * u_)); }
void Ui::endScissor() { clipped_ = false; EndScissorMode(); }

}  // namespace salvus
