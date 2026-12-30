#include "cockpit.hpp"

#include <algorithm>
#include <cstdio>

namespace salvus {
namespace {

const Color kInk{232, 238, 243, 255}, kDim{134, 151, 166, 255}, kLine{58, 74, 90, 255}, kGood{98, 226, 144, 255}, kWarm{255, 194, 66, 255}, kBad{255, 72, 58, 255};
const Color kCyan{104, 208, 255, 255}, kGuide{240, 118, 255, 255}, kBack{3, 6, 10, 255}, kKey{20, 30, 41, 255}, kNight{8, 12, 18, 255};
constexpr float kHalf = kDisplayPxH / 2, kTitle = 56, kWide = kDisplayPxW;
constexpr double kPortFov = 34;               // of the camera in the docking port, degrees from top to bottom
constexpr float kSpan = 600;                  // seconds shown in the small graphs

std::string print(const char* f, double a) { char b[96]; std::snprintf(b, sizeof b, f, a); return b; }
std::string number(double v, int digits) { char b[48]; std::snprintf(b, sizeof b, "%.*f", digits, v); return b; }
std::string clockText(double m) {
    const int s = int(std::floor(std::abs(m)));
    char b[32];
    std::snprintf(b, sizeof b, "T%c%02d:%02d:%02d", m < 0 ? '-' : '+', s / 3600, s / 60 % 60, s % 60);
    return b;
}
Color levelColor(Level l) { return l <= Level::Warning ? kBad : l == Level::Caution ? kWarm : kInk; }
const char* name(Who w) { return w == Who::Computer ? "COMPUTER" : w == Who::Crew ? "CREW" : w == Who::You ? "YOU" : "SALVUS"; }

// The readings an alarm is about, so that the number on the page turns the colour of the alarm
std::vector<Read> readingsOf(AlarmId id) {
    switch (id) {
        case AlarmId::Fire: return {Read::BoosterBayTemp, Read::ShipBayTemp};
        case AlarmId::CabinFalling: case AlarmId::CabinLow: return {Read::CabinPressure};
        case AlarmId::AirSupplyFalling: return {Read::AirSupply};
        case AlarmId::AirFlowHigh: return {Read::CabinAirFlow};
        case AlarmId::AirStale: return {Read::CarbonDioxide};
        case AlarmId::SuitLow: return {Read::SuitOxygen};
        case AlarmId::CabinHot: return {Read::CabinTemp};
        case AlarmId::ShipOxygenFalling: return {Read::ShipOxygen};
        case AlarmId::ShipMethaneFalling: return {Read::ShipMethane};
        case AlarmId::ShipOxygenPressure: return {Read::ShipOxygenPressure};
        case AlarmId::ShipMethanePressure: return {Read::ShipMethanePressure};
        case AlarmId::BoosterOxygen: return {Read::BoosterOxygen};
        case AlarmId::BusA: return {Read::VoltsA};
        case AlarmId::BusB: return {Read::VoltsB};
        case AlarmId::BatteryLow: return {Read::Battery};
        case AlarmId::CoolantAFalling: return {Read::CoolantA};
        case AlarmId::CoolantBFalling: return {Read::CoolantB};
        case AlarmId::ElectronicsHot: return {Read::BayElectronics};
        case AlarmId::SpinHigh: case AlarmId::SpinCreeping: return {Read::SpinX, Read::SpinY, Read::SpinZ};
        case AlarmId::ThrusterFuelFalling: return {Read::ThrusterFuel};
        case AlarmId::ShieldHot: return {Read::ShieldTemp};
        case AlarmId::ClosingFast: return {Read::RangeRate};
        case AlarmId::OffCorridor: return {Read::OffsetRight, Read::OffsetUp};
        default: return {};
    }
}

// Along the station's orbit and above it, m, the way a rendezvous is always drawn
std::pair<double, double> fromStation(const Vec3& pos, const Vec3& at, const Vec3& speed) {
    const Vec3 up = normalize(at), ahead = normalize(reject(speed, up)), side = cross(ahead, up);
    const Vec3 flat = reject(pos, side);
    return {std::atan2(dot(flat, ahead), dot(flat, up)) * length(at), length(pos) - length(at)};
}
std::string distance(double m) { return std::abs(m) >= 10000 ? print("%.0f km", m / 1000) : std::abs(m) >= 1000 ? print("%.1f km", m / 1000) : print(std::abs(m) < 100 ? "%.1f m" : "%.0f m", m); }

// Where hands go for things that are neither a switch nor a test
enum Tag { kLoadTag = 1000, kTurnTag, kEnableTag, kStopTag, kNoteTag };
std::string wait(double s) { return s < 5400 ? print("%.0f MIN", std::max(0.0, std::ceil(s / 60))) : print("%.1f H", s / 3600); }

Color stateColor(State s) { return s == State::On ? kGood : s == State::Starting ? kCyan : s == State::Failed ? kBad : s == State::Unknown ? kWarm : kDim; }

// Which side of the planet is which, for the map: x to the pad, y east along the equator, z the poles
struct Globe {
    Vec3 pole = normalize(planet::spinVector()), pad = normalize(reject(Vec3{0, 1, 0}, pole)), east = cross(pole, pad);
    Vec3 out(double lat, double lon) const { return pole * std::sin(lat) + (pad * std::cos(lon) + east * std::sin(lon)) * std::cos(lat); }
    Vector2 place(const Vec3& ground) const {              // 0..1 across and down the map
        const Vec3 d = normalize(ground + Vec3{0, planet::kRadius, 0});
        return {float(0.5 + std::atan2(dot(d, east), dot(d, pad)) / (2 * kPi)), float(0.5 - std::asin(clamp(dot(d, pole), -1, 1)) / kPi)};
    }
};

}  // namespace

const char* name(Sheet s) {
    static const char* const names[] = {"FLIGHT", "ALARMS", "ENGINES", "TANKS", "POWER", "COOLING", "CABIN AIR", "THRUSTERS", "HEAT SHIELD", "PARACHUTES", "DOCKING", "ORBIT", "CHECKLIST", "CAMERAS", "BURN", "RADIO", "TIMELINE"};
    return names[size_t(s) % std::size(names)];
}

// ---- Drawing one half of a display --------------------------------------------------------------------

struct Cockpit::Drawing {
    Cockpit& c;
    Hud& hud;
    const Sim& sim;
    const Autopilot& pilot;
    const Player::Guide* guide;
    Texture2D feed;
    int display, half;
    float x, y;                                            // where this half starts on the shared picture
    const Panel& p = sim.panel();

    void text(const std::string& s, float px, float py, float size, Color col, float align = 0, bool bold = true) const { hud.text(s, x + px, y + py, size, col, bold, align); }
    void line(float x0, float y0, float x1, float y1, Color col, float thick = 3) const { DrawLineEx({x + x0, y + y0}, {x + x1, y + y1}, thick, col); }
    void frame(Rectangle r, Color col, float thick = 3) const { DrawRectangleLinesEx({x + r.x, y + r.y, r.width, r.height}, thick, col); }
    void fill(Rectangle r, Color col) const { DrawRectangleRec({x + r.x, y + r.y, r.width, r.height}, col); }
    static int tagOf(Switch s) { return int(s); }
    static int tagOf(Check k) { return int(Switch::Count) + int(k); }
    void touch(Rectangle r, std::function<void(Sim&)> go, const std::string& hint = "", int tag = -1) const {
        c.screens_[size_t(display)].hits.push_back({{r.x, y + r.y, r.width, r.height}, std::move(go), hint, tag});
    }
    bool hovered(Rectangle r) const {
        const Spot& o = c.over_;
        return o.kind == Spot::Glass && o.index == display && CheckCollisionPointRec(o.at, {r.x, y + r.y, r.width, r.height});
    }
    // Something to touch: always the same look, so that it is clear what can be pressed
    void button(Rectangle r, const std::string& s, std::function<void(Sim&)> go, Color ink = kInk, Color body = kKey, float size = 38, const std::string& hint = "", int tag = -1) const {
        fill(r, body);
        frame(r, hovered(r) ? kInk : ColorLerp(body, kInk, 0.35f), hovered(r) ? 5.0f : 3.0f);
        const float wide = MeasureTextEx(hud.font(true), s.c_str(), size, size * 0.03f).x;
        size = std::min(size, size * (r.width - 20) / std::max(wide, 1.0f));
        text(s, r.x + r.width / 2, r.y + (r.height - size) / 2 - 2, size, ink, 0.5f);
        touch(r, std::move(go), hint, tag);
    }
    // A switch, with the position it is in
    void flip(Rectangle r, Switch s, const std::string& label = "") const {
        const SwitchInfo& i = info(s);
        const bool on = p.isOn(s), sure = c.sure(s), done = i.once && on;
        const double ago = c.clock_ - c.touched_[size_t(s)];
        const Color ink = on ? kGood : i.once ? kInk : kWarm;
        fill(r, sure ? Color{92, 22, 16, 255} : kKey);
        frame(r, sure ? kBad : hovered(r) ? kInk : ago < 4 ? kCyan : ColorLerp(kKey, kInk, 0.30f), hovered(r) || ago < 4 || sure ? 5.0f : 3.0f);
        const float size = std::min(34.0f, r.height * 0.40f);
        text(sure ? "PRESS AGAIN" : label.empty() ? i.label : label, r.x + r.width / 2, r.y + r.height * 0.08f, size, sure ? kInk : kDim, 0.5f, false);
        text(on ? i.on : i.off, r.x + r.width / 2, r.y + r.height * 0.45f, size * 1.18f, ink, 0.5f);
        if (ago < 4) text(name(c.toucher_[size_t(s)]), r.x + r.width - 8, r.y - 26, 24, kCyan, 1);
        if (!done) touch(r, [this_ = &c, s](Sim& sm) { this_->flip(sm, s); }, std::string(i.label) + (i.guarded ? ": press twice" : on ? std::string(": set to ") + i.off : std::string(": set to ") + i.on), tagOf(s));
    }
    void test(Rectangle r, Check k) const {
        const CheckState& s = p.check(k);
        if (s.running) {
            const float share = float(clamp((sim.time() - s.started) / std::max(1.0, s.ends - s.started), 0, 1));
            fill(r, kKey);
            fill({r.x, r.y, r.width * share, r.height}, {24, 74, 96, 255});
            frame(r, kCyan);
            const float size = std::min(26.0f, r.height * 0.36f);
            text(info(k).label, r.x + r.width / 2, r.y + r.height * 0.08f, std::min(size, size * (r.width - 16) / wideOf(info(k).label, size)), kDim, 0.5f, false);
            text(print("%.0f s left", std::max(0.0, s.ends - sim.time())), r.x + r.width / 2, r.y + r.height * 0.44f, size * 1.3f, kInk, 0.5f);
        } else button(r, info(k).label, [k](Sim& sm) { sm.run(k, Who::You); }, kInk, kKey, std::min(36.0f, r.height * 0.6f), info(k).about, tagOf(k));
    }
    void result(float px, float py, float wide, Check k) const {
        const CheckState& s = p.check(k);
        if (s.done) hud.paragraph(s.result, x + px, y + py, 32, wide, kInk);
        else if (!s.running) hud.paragraph(info(k).about, x + px, y + py, 30, wide, kDim);
    }

    Color colorOf(Read r) const {
        for (const Alert& a : p.alarms()) if (a.active) for (Read q : readingsOf(a.id)) if (q == r) return levelColor(a.level);
        return kInk;
    }
    static std::string show(Read r, const Reading& v) { return v.health == Health::Dead ? "- - -" : number(v.value, info(r).digits); }
    // One number with its unit. A dead sensor shows dashes, one at the end of its scale is marked.
    void value(Read r, float px, float py, float size, float align = 0, bool unit = true) const {
        const Reading v = p.reading(r);
        const std::string s = show(r, v);
        const Color col = v.health == Health::Good ? colorOf(r) : kWarm;
        const float u = size * 0.55f, gap = 8, wide = unit ? wideOf(info(r).unit, u) + gap : 0;
        const float at = align > 0 ? px - wide * align : px;
        text(s, at, py, size, col, align);
        if (unit) text(info(r).unit, align >= 1 ? px : at + wideOf(s, size) * (1 - align) + gap, py + size * 0.36f, u, kDim, align >= 1 ? 1.0f : 0.0f, false);
        if (v.health == Health::OffScale) text("OFF SCALE", px, py - 24, 24, kWarm, align);
    }
    float wideOf(const std::string& s, float size) const { return MeasureTextEx(hud.font(true), s.c_str(), size, size * 0.03f).x; }
    // A line in a table: name, the sensors one can choose between, and how fast it changes
    void row(Read r, float py, float px = 24, float wide = 976, const char* label = nullptr) const {
        const ReadInfo& i = info(r);
        const float right = px + wide;
        text(label ? label : i.label, px, py + 6, 36, kDim, 0, false);
        if (i.channels < 2) value(r, right, py, 46, 1);
        else {
            const int from = p.source(r);
            const bool differ = p.disagree(r);
            for (int k = 0; k < 2; ++k) {
                const Reading v = p.reading(r, k);
                const Rectangle box{right - 300 + float(k) * 156, py - 2, 144, 50};
                const bool chosen = from == k || (from < 0 && k == (p.reading(r, 0).health == Health::Good || p.reading(r, 1).health != Health::Good ? 0 : 1));
                fill(box, chosen ? Color{26, 42, 56, 255} : kNight);
                frame(box, hovered(box) ? kInk : chosen ? kCyan : kLine, 3);
                text(show(r, v), box.x + box.width / 2, py + 1, 42, v.health != Health::Good || differ ? kWarm : chosen ? colorOf(r) : kDim, 0.5f);
                touch(box, [r, k, chosen, from](Sim& sm) { sm.choose(r, chosen && from >= 0 ? -1 : k); }, std::string("Believe sensor ") + (k ? "2" : "1"));
            }
            if (p.compared(r)) text("MODEL " + number(p.expected(r), i.digits), right - 316, py + 12, 26, kCyan, 1);      // what the computer expects. The choice is up to whoever reads it
            else if (wide > 440) text(i.unit, right - 316, py + 10, 28, kDim, 1, false);
            line(px, py + 56, right, py + 56, Fade(kLine, 0.5f), 2);
            return;
        }
        line(px, py + 56, right, py + 56, Fade(kLine, 0.5f), 2);
    }
    // The last ten minutes of a reading
    void trend(Read r, Rectangle box, const char* label, double least) const {
        fill(box, kNight);
        frame(box, kLine, 2);
        text(label, box.x + 12, box.y + 6, 26, kDim, 0, false);
        const double rate = -sim.falling(r);                       // the limits in the book are per minute
        if (wideOf(label, 26) < box.width - 190) text((rate >= 0 ? "+" : "") + number(rate, info(r).high - info(r).low < 110 && info(r).digits > 1 ? 3 : 2) + "/min", box.x + box.width - 12, box.y + 6, 26, kInk, 1);
        const double now = sim.time();
        double low = 1e18, high = -1e18;
        for (const Past& q : c.past_) if (now - q.time < kSpan) { low = std::min(low, double(q.value[size_t(r)])); high = std::max(high, double(q.value[size_t(r)])); }
        if (low > high) return;
        if (high - low < least) { const double m = (high + low) / 2; low = m - least / 2; high = m + least / 2; }
        const float top = box.y + 42, tall = box.height - 54, left = box.x + 12, wide = box.width - 110;
        auto at = [&](const Past& q) { return Vector2{x + left + wide * float(1 - (now - q.time) / kSpan), y + top + tall * float(1 - (q.value[size_t(r)] - low) / (high - low))}; };
        for (int i = 0; i <= 2; ++i) line(left, top + tall * float(i) / 2, left + wide, top + tall * float(i) / 2, Fade(kLine, 0.6f), 2);
        const Past* before = nullptr;
        for (const Past& q : c.past_) {
            if (now - q.time >= kSpan) continue;
            if (before) DrawLineEx(at(*before), at(q), 4, colorOf(r));
            before = &q;
        }
        const int digits = high - low < 3 ? 2 : high - low < 30 ? 1 : 0;
        text(number(high, digits), box.x + box.width - 10, top - 12, 24, kDim, 1, false);
        text(number(low, digits), box.x + box.width - 10, top + tall - 16, 24, kDim, 1, false);
        text("10 min", left + 2, top + tall - 24, 20, Fade(kDim, 0.7f), 0, false);
    }
    // Ten digits and what goes with them
    void keypad(Rectangle r, const std::string& what, const std::string& typed, const std::string& unit) const {
        fill(r, {10, 16, 23, 255});
        frame(r, kCyan, 4);
        text(what, r.x + 14, r.y + 8, 28, kDim, 0, false);
        text(typed + (std::fmod(c.clock_, 1.0) < 0.5 ? "_" : " "), r.x + 14, r.y + 36, 52, kInk);
        text(unit, r.x + r.width - 14, r.y + 52, 28, kDim, 1, false);
        static const char* const keys[] = {"7", "8", "9", "BACK", "4", "5", "6", "CLEAR", "1", "2", "3", "CANCEL", "-", "0", ".", "ENTER"};
        static const char codes[] = {'7', '8', '9', '<', '4', '5', '6', 'C', '1', '2', '3', 'E', '-', '0', '.', '\n'};
        const float top = r.y + 100, wide = (r.width - 20) / 4.4f, tall = (r.height - 108) / 4;
        for (int i = 0; i < 16; ++i) {
            const int col = i % 4;
            button({r.x + 10 + float(col) * wide, top + float(i / 4) * tall, (col == 3 ? 1.4f : 1.0f) * wide - 6, tall - 6}, keys[i], [this_ = &c, k = codes[i]](Sim& sm) { this_->key(sm, k); },
                   i == 15 ? kNight : kInk, i == 15 ? kCyan : kKey, col == 3 ? 32.0f : 44.0f);
        }
    }
    void bar(Rectangle r, double share, Color col) const {
        fill(r, {18, 26, 36, 255});
        fill({r.x, r.y, r.width * float(clamp(share, 0, 1)), r.height}, col);
        frame(r, kLine, 2);
    }
    void feedBox(Rectangle r) const {
        if (feed.id) DrawTexturePro(feed, {0, 0, float(feed.width), -float(feed.height)}, {x + r.x, y + r.y, r.width, r.height}, {0, 0}, 0, WHITE);
        frame(r, kLine, 3);
    }
};

// ---- The pages -------------------------------------------------------------------------------------------

void Cockpit::flight(Drawing& d) {
    const Body* home = d.sim.crewBody();
    if (!home) return;
    const Panel& p = d.p;
    const bool brain = p.computer(0) == State::On || p.computer(1) == State::On || p.computer(2) == State::On;
    const Vector2 c{512, 330};
    const float r = 218;
    const Vector2 mid{d.x + c.x, d.y + c.y};
    // Attitude: a ball that stays level while the ship turns round it
    const Vec3 up = normalize(home->pos), X = home->rot.rotate({1, 0, 0}), Y = home->rot.rotate({0, 0, 1}), Z = home->rot.rotate({0, 1, 0});
    auto seen = [&](const Vec3& v) { return Vec3{dot(v, X), dot(v, Y), dot(v, Z)}; };
    auto at = [&](const Vec3& v) { return Vector2{mid.x + r * float(v.x), mid.y - r * float(v.y)}; };
    if (brain) {
        const Vec3 u = seen(up);
        const double flat = std::hypot(u.x, u.y);
        const Vec3 G = flat > 1e-4 ? Vec3{-u.x / flat, -u.y / flat, 0} : Vec3{0, -1, 0}, A{-G.y, G.x, 0};
        Vec3 H = normalize(cross(u, A));
        if (H.z < 0) H = -H;
        DrawCircleV(mid, r, {30, 92, 156, 255});
        for (int i = 0; i < 40 && u.z < 0.99999; ++i) {        // straight up is all sky
            const double t0 = kPi * i / 40, t1 = kPi * (i + 1) / 40;
            const Vector2 q[4] = {at(A * std::cos(t0) + H * std::sin(t0)), at(A * std::cos(t1) + H * std::sin(t1)), at(A * std::cos(t1) + G * std::sin(t1)), at(A * std::cos(t0) + G * std::sin(t0))};
            const Color earth{92, 66, 42, 255};
            for (auto [a, b, e] : {std::array{0, 1, 2}, std::array{0, 2, 3}, std::array{2, 1, 0}, std::array{3, 2, 0}}) DrawTriangle(q[a], q[b], q[e], earth);
        }
        if (u.z < -0.9999) DrawCircleV(mid, r, {92, 66, 42, 255});
        const Vec3 north = normalize(reject(planet::spinVector(), up)), east = cross(north, up);
        auto dir = [&](double tilt, double head) { return seen((north * std::cos(head) + east * std::sin(head)) * std::cos(tilt) + up * std::sin(tilt)); };
        auto arc = [&](auto point, int n, Color col, float thick) {
            Vec3 last = point(0);
            for (int i = 1; i <= n; ++i) { const Vec3 q = point(double(i) / n); if (q.z > 0 && last.z > 0) DrawLineEx(at(last), at(q), thick, col); last = q; }
        };
        for (int deg = -80; deg <= 80; deg += 20) arc([&](double t) { return dir(deg * kDeg, t * 2 * kPi); }, 72, Fade(WHITE, deg ? 0.32f : 1.0f), deg ? 2.0f : 5.0f);
        for (int h = 0; h < 12; ++h) arc([&](double t) { return dir(lerp(-80, 80, t) * kDeg, h * kPi / 6); }, 24, Fade(WHITE, h % 3 ? 0.18f : 0.42f), 2);
        const char* const points[] = {"N", "E", "S", "W"};
        for (int h = 0; h < 4; ++h) { const Vec3 q = dir(0, h * kPi / 2); if (q.z > 0.25) d.text(points[h], at(q).x - d.x, at(q).y - d.y - 40, 34, kInk, 0.5f); }
        for (int deg = -60; deg <= 60; deg += 20) for (int h = 0; h < 4; ++h) if (const Vec3 q = dir(deg * kDeg, h * kPi / 2 + 0.05); deg && q.z > 0.45) d.text(std::to_string(std::abs(deg)), at(q).x - d.x, at(q).y - d.y - 14, 24, Fade(WHITE, 0.8f), 0, false);
        // Where it is really going, and where the program wants the nose
        const Vec3 way = home->vel - (length(home->pos) - planet::kRadius < 100000 ? planet::airVelocity(home->pos) : Vec3{});
        if (length(way) > 15) {
            const Vec3 q = seen(normalize(way));
            const bool ahead = q.z >= 0;
            const Vec3 s = ahead ? q : -q;
            const Vector2 a = at(s * 0.97);
            DrawRing(a, 13, 18, 0, 360, 24, kGood);
            if (ahead) { DrawLineEx({a.x - 32, a.y}, {a.x - 16, a.y}, 5, kGood); DrawLineEx({a.x + 16, a.y}, {a.x + 32, a.y}, 5, kGood); DrawLineEx({a.x, a.y - 30}, {a.x, a.y - 16}, 5, kGood); }
            else { DrawLineEx({a.x - 12, a.y - 12}, {a.x + 12, a.y + 12}, 5, kGood); DrawLineEx({a.x + 12, a.y - 12}, {a.x - 12, a.y + 12}, 5, kGood); }
        }
        if (home->active()) {
            const Vec3 want = home == d.sim.stack() ? d.guide ? d.pilot.advice(kStack).nose : d.sim.command[kStack].nose : d.guide ? d.pilot.advice(kCapsule).nose : d.sim.command[kCapsule].nose;
            Vec3 q = seen(normalize(want, {0, 1, 0}));
            if (q.z < 0) { const double l = std::hypot(q.x, q.y); q = l > 1e-3 ? Vec3{q.x / l, q.y / l, 0} : Vec3{0, 1, 0}; }
            const Vector2 a = at(q * 0.97);
            DrawLineEx({a.x - 30, a.y}, {a.x + 30, a.y}, 6, kGuide); DrawLineEx({a.x, a.y - 30}, {a.x, a.y + 30}, 6, kGuide);
        }
    } else {
        DrawCircleV(mid, r, {26, 8, 6, 255});
        DrawLineEx({mid.x - r * 0.7f, mid.y - r * 0.7f}, {mid.x + r * 0.7f, mid.y + r * 0.7f}, 8, kBad);
        DrawLineEx({mid.x + r * 0.7f, mid.y - r * 0.7f}, {mid.x - r * 0.7f, mid.y + r * 0.7f}, 8, kBad);
        d.fill({c.x - 150, c.y - 30, 300, 60}, kBack);
        d.text("NO ATTITUDE", c.x, c.y - 24, 48, kBad, 0.5f);
    }
    DrawRing(mid, r, r + 9, 0, 360, 72, kLine);
    for (int i = 0; i < 36; ++i) { const float a = float(i * 10 * kDeg), k = i % 9 ? 12.0f : 26.0f; DrawLineEx({mid.x + (r + 9) * std::cos(a), mid.y + (r + 9) * std::sin(a)}, {mid.x + (r + 9 + k) * std::cos(a), mid.y + (r + 9 + k) * std::sin(a)}, 3, kDim); }
    for (float s : {-1.0f, 1.0f}) { DrawLineEx({mid.x + s * 34, mid.y}, {mid.x + s * 104, mid.y}, 9, kWarm); DrawLineEx({mid.x + s * 34, mid.y}, {mid.x + s * 34, mid.y + 20}, 9, kWarm); }
    DrawCircleV(mid, 7, kWarm);

    auto stat = [&](Read what, float py, const char* label, bool right = false) {
        d.text(label, right ? 1000.0f : 24.0f, py, 30, kDim, right ? 1.0f : 0.0f, false);
        d.value(what, right ? 1000.0f : 24.0f, py + 26, 62, right ? 1.0f : 0.0f);
    };
    stat(Read::Speed, 76, "SPEED");
    stat(Read::GForce, 190, "G-FORCE");
    stat(Read::AirPressure, 304, "AIR ON HULL");
    stat(Read::Altitude, 76, "ALTITUDE", true);
    stat(Read::ClimbRate, 190, "CLIMB", true);
    stat(Read::OrbitHigh, 304, "HIGH POINT", true);
    stat(Read::OrbitLow, 418, "LOW POINT", true);
    // Turn rates, as bars from the middle
    const Read spins[] = {Read::SpinX, Read::SpinY, Read::SpinZ};
    const char* const words[] = {"PITCH", "ROLL", "YAW"};
    for (int i = 0; i < 3; ++i) {
        const float py = 432 + float(i) * 42;
        const Reading v = p.reading(spins[i]);
        d.text(words[i], 24, py, 28, kDim, 0, false);
        d.fill({104, py + 6, 120, 20}, {18, 26, 36, 255});
        const float k = float(clamp(v.value / 6, -1, 1)) * 60;
        d.fill({k < 0 ? 164 + k : 164, py + 6, std::abs(k), 20}, d.colorOf(spins[i]).g < 100 ? kBad : kCyan);
        d.line(164, py + 2, 164, py + 30, kInk);
        d.text(Drawing::show(spins[i], v), 292, py - 2, 32, v.health == Health::Good ? d.colorOf(spins[i]) : kWarm, 1);
    }
    // What the program does, or what the person at the stick should do next
    if (d.guide) {
        const Player::Guide& g = *d.guide;
        const Rectangle box{300, 572, 560, 58};
        if (!g.step.empty()) d.button(box, g.step, [this](Sim&) { stepAsked = true; }, g.ready ? kNight : kInk, g.ready ? kGuide : kKey, 36, "The next step");
        else d.text(g.title, 512, 582, 36, kGuide, 0.5f);
        d.bar({880, 590, 130, 22}, g.throttle, kInk);
        d.fill({880 + 130 * float(clamp(g.wanted, 0, 1)) - 3, 580, 6, 42}, kGuide);
    } else {
        const std::string phase = home == d.sim.stack() ? name(d.pilot.phase()) : name(d.pilot.capsulePhase());
        d.text(phase, 512, 584, 40, kCyan, 0.5f);
    }
}

void Cockpit::orbit(Drawing& d) {
    const Body* home = d.sim.crewBody();
    if (!home) return;
    static const Globe globe;
    const Rectangle box{12, 68, 1000, 440};
    if (map_.id) DrawTexturePro(map_, {0, 0, float(map_.width), float(map_.height)}, {d.x + box.x, d.y + box.y, box.width, box.height}, {0, 0}, 0, WHITE);
    for (int i = 1; i < 12; ++i) d.line(box.x + box.width * float(i) / 12, box.y, box.x + box.width * float(i) / 12, box.y + box.height, Fade(kInk, 0.10f), 2);
    for (int i = 1; i < 6; ++i) d.line(box.x, box.y + box.height * float(i) / 6, box.x + box.width, box.y + box.height * float(i) / 6, Fade(kInk, i == 3 ? 0.28f : 0.10f), 2);
    auto spot = [&](const Vector2& q) { return Vector2{d.x + box.x + q.x * box.width, d.y + box.y + q.y * box.height}; };
    // The way ahead for one and a half rounds: coasting, no air
    Vec3 pos = home->pos, vel = home->vel;
    double t = d.sim.time(), pass = -1;
    constexpr double h = 15;
    Vector2 last = globe.place(planet::toGround(pos, t));
    const bool aloft = planet::altitude(pos) > 60000;
    for (int i = 0; aloft && i < 560; ++i) {
        vel += planet::gravity(pos) * (h / 2); pos += vel * h; vel += planet::gravity(pos) * (h / 2); t += h;
        if (planet::altitude(pos) < 0) break;
        const Vector2 q = globe.place(planet::toGround(pos, t));
        if (std::abs(q.x - last.x) < 0.5f && i % 3 != 2) DrawLineEx(spot(last), spot(q), 4, Fade(kGuide, float(1 - i / 640.0)));
        if (pass < 0 && i > 30 && last.x < 0.5f && q.x >= 0.5f && q.x - last.x < 0.5f) pass = t - d.sim.time();
        last = q;
    }
    const Vector2 base = spot({0.5f, globe.place({0, 0, 0}).y}), here = spot(globe.place(planet::toGround(home->pos, d.sim.time())));
    DrawRectangleLinesEx({base.x - 11, base.y - 11, 22, 22}, 4, kGood);
    d.text("BASE", base.x - d.x + 18, base.y - d.y - 30, 28, kGood);
    const float beat = float(std::fmod(clock_, 1.6) / 1.6);
    DrawRing(here, 12 + 26 * beat, 15 + 26 * beat, 0, 360, 32, Fade(kInk, 1 - beat));
    DrawCircleV(here, 10, kInk);
    d.frame(box, kLine);
    auto stat = [&](Read r, float px, const char* label) { d.text(label, px, 518, 28, kDim, 0, false); d.value(r, px, 544, 54); };
    stat(Read::OrbitLow, 24, "LOW POINT");
    stat(Read::OrbitHigh, 270, "HIGH POINT");
    d.text("OVER THE BASE IN", 520, 518, 28, kDim, 0, false);
    d.text(pass < 0 ? "- - -" : print("%.0f min", pass / 60), 520, 544, 54, kInk);
    d.flip({772, 522, 240, 104}, Switch::ComeHomeNow, "COME HOME");
}

void Cockpit::engines(Drawing& d) {
    const Body* stack = d.sim.stack();
    const bool booster = stack && stack->has(ModuleKind::Booster), ship = d.p.ship();
    auto engine = [&](float px, float py, float r, int i, Switch s, const std::string& label, double pressure) {
        const State st = d.p.engine(i);
        const Vector2 c{d.x + px, d.y + py};
        const Rectangle area{px - r, py - r, 2 * r, 2 * r};
        DrawCircleV(c, r, {14, 22, 31, 255});
        if (pressure > 0.02) DrawCircleV(c, r * float(0.35 + 0.60 * clamp(pressure, 0, 1)), Fade(kGood, 0.55f));
        if (st == State::Failed) { DrawLineEx({c.x - r * 0.6f, c.y - r * 0.6f}, {c.x + r * 0.6f, c.y + r * 0.6f}, 6, kBad); DrawLineEx({c.x + r * 0.6f, c.y - r * 0.6f}, {c.x - r * 0.6f, c.y + r * 0.6f}, 6, kBad); }
        DrawRing(c, r - (d.hovered(area) ? 7.0f : 4.0f), r, 0, 360, 40, !d.p.isOn(s) ? kWarm : stateColor(st));
        d.text(label, px, py - 19, 36, kInk, 0.5f);
        d.touch(area, [this, s](Sim& sm) { flip(sm, s); }, std::string(info(s).label) + ", " + (d.p.isOn(s) ? "armed. Press to shut it off" : "off. Press to arm it"), Drawing::tagOf(s));
    };
    const Gauges& g = d.sim.gauges();
    d.text(booster ? "BOOSTER" : ship ? "SHIP" : "CAPSULE", 24, 70, 34, kCyan);
    const Vector2 mid{270, 335};
    if (booster) {
        engine(mid.x, mid.y, 52, 0, Switch::Booster1, "1", g.booster[0].chamberPressure);
        for (int i = 1; i < 9; ++i) { const float a = float((i - 1) * kPi / 4 - kPi / 2); engine(mid.x + 176 * std::cos(a), mid.y + 176 * std::sin(a), 52, i, Switch(int(Switch::Booster1) + i), std::to_string(i + 1), g.booster[size_t(i)].chamberPressure); }
    } else if (ship) {
        for (int i = 0; i < 3; ++i) { const float a = float(i * 2 * kPi / 3 - kPi / 2); engine(mid.x + 92 * std::cos(a), mid.y + 92 * std::sin(a), 74, 9 + i, Switch(int(Switch::Main1) + i), std::to_string(i + 1), g.shipMain[size_t(i)].chamberPressure); }
        for (int i = 0; i < 4; ++i) { const float a = float(i * kPi / 2 + kPi / 4); engine(mid.x + 222 * std::cos(a), mid.y + 222 * std::sin(a), 40, 12 + i, Switch(int(Switch::Backup1) + i), "B" + std::to_string(i + 1), g.shipBackup[size_t(i)].chamberPressure); }
    } else {
        for (int i = 0; i < 8; ++i) { const float a = float((i / 2) * kPi / 2 + (i % 2 ? 0.28 : -0.28) + kPi / 4); const Vector2 c{d.x + mid.x + 170 * std::cos(a), d.y + mid.y + 170 * std::sin(a)}; DrawCircleV(c, 38, {14, 22, 31, 255}); DrawCircleV(c, 34 * float(g.escape[size_t(i)].chamberPressure), Fade(kGood, 0.6f)); DrawRing(c, 34, 38, 0, 360, 32, kDim); }
    }
    // State of each, in words, and the bay
    float py = 76;
    if (ship && !booster) for (int i = 0; i < 7; ++i) {
        const State st = d.p.engine(9 + i);
        d.text(i < 3 ? "Main " + std::to_string(i + 1) : "Backup " + std::to_string(i - 2), 540, py, 34, kDim, 0, false);
        d.text(name(st), 1000, py - 2, 36, stateColor(st), 1);
        py += 39;
    } else if (booster) for (int i = 0; i < 9; ++i) {
        const State st = d.p.engine(i);
        d.text("Engine " + std::to_string(i + 1), 540, py, 30, kDim, 0, false);
        d.text(name(st), 1000, py - 2, 32, stateColor(st), 1);
        py += 31;
    } else d.row(Read::CapsuleFuel, 90, 540, 460, "Fuel");
    if (ship) {
        d.row(booster ? Read::BoosterBayTemp : Read::ShipBayTemp, 366, 540, 460, "Bay");
        d.trend(booster ? Read::BoosterBayTemp : Read::ShipBayTemp, {540, 432, 460, 104}, "BAY TEMPERATURE", 40);
        d.flip({540, 546, 222, 86}, booster ? Switch::BoosterBottle : Switch::ShipBottle, "Fire bottle");
        d.test({778, 546, 222, 86}, Check::Engines);
    }
    if (d.p.check(Check::Engines).done && !booster) d.hud.paragraph(d.p.check(Check::Engines).result, d.x + 24, d.y + 584, 26, 500, kInk);
}

void Cockpit::tanks(Drawing& d) {
    const Body* stack = d.sim.stack();
    const bool booster = stack && stack->has(ModuleKind::Booster);
    if (!d.p.ship()) { d.text("SHIP NOT CONNECTED", 512, 300, 48, kDim, 0.5f); return; }
    d.text(booster ? "BOOSTER" : "SHIP", 24, 586, 34, kCyan);
    const Read level[] = {booster ? Read::BoosterOxygen : Read::ShipOxygen, booster ? Read::BoosterMethane : Read::ShipMethane};
    const Read press[] = {booster ? Read::BoosterOxygenPressure : Read::ShipOxygenPressure, booster ? Read::BoosterMethanePressure : Read::ShipMethanePressure};
    const char* const names[] = {"OXYGEN", "METHANE"};
    for (int i = 0; i < 2; ++i) {
        const float cx = 150 + float(i) * 230;
        const Rectangle tank{cx - 80, 200, 160, 270};
        const Reading v = d.p.reading(level[i]);
        const float share = float(clamp(v.value / 100, 0, 1));
        // Pressure gas comes in at the top through a valve, the engines drink at the bottom
        const bool open = booster || d.p.isOn(i ? Switch::MethaneGas : Switch::OxygenGas);
        d.line(cx, 124, cx, 200, open ? kCyan : kLine, 6);
        d.line(cx, 470, cx, 540, kInk, 6); d.line(cx, 540, 265, 540, kInk, 6);
        DrawRectangleRounded({d.x + tank.x, d.y + tank.y, tank.width, tank.height}, 0.55f, 12, {12, 19, 27, 255});
        BeginScissorMode(int(d.x + tank.x), int(d.y + tank.y + tank.height * (1 - share)), int(tank.width), int(tank.height * share) + 1);
        DrawRectangleRounded({d.x + tank.x + 5, d.y + tank.y + 5, tank.width - 10, tank.height - 10}, 0.55f, 12, i ? Color{120, 92, 34, 255} : Color{32, 96, 136, 255});
        EndScissorMode();
        DrawRectangleRoundedLinesEx({d.x + tank.x, d.y + tank.y, tank.width, tank.height}, 0.55f, 12, 4, kDim);
        d.text(names[i], cx, 214, 30, kInk, 0.5f, false);
        d.value(level[i], cx + 6, 296, 54, 0.5f);
        d.value(press[i], cx + 6, 384, 40, 0.5f);
        if (!booster) d.flip({cx - 96, 92, 192, 74}, i ? Switch::MethaneGas : Switch::OxygenGas, "Gas in");
    }
    d.line(265, 540, 265, 580, kInk, 6);
    d.text("ENGINES", 265, 582, 32, kDim, 0.5f, false);
    d.row(level[0], 76, 540, 460, "Oxygen");
    d.row(level[1], 140, 540, 460, "Methane");
    d.row(press[0], 204, 540, 460, "Ox. gas");
    d.row(press[1], 268, 540, 460, "Me. gas");
    d.trend(level[0], {540, 338, 460, 102}, "OXYGEN LEVEL", 0.6);
    d.trend(level[1], {540, 446, 460, 102}, "METHANE LEVEL", 0.6);
    if (!booster) d.flip({540, 556, 222, 78}, Switch::DumpFuel);
    d.test({778, 556, 222, 78}, Check::Sensors);
}

void Cockpit::power(Drawing& d) {
    const Panel& p = d.p;
    const Read volts[] = {Read::VoltsA, Read::VoltsB}, amps[] = {Read::AmpsA, Read::AmpsB};
    const Switch cells[] = {Switch::FuelCellA, Switch::FuelCellB};
    const float bus = 262;
    for (int i = 0; i < 2; ++i) {
        const float left = i ? 560.0f : 24.0f, mid = left + 220;
        const Color wire = p.powered(i) ? kGood : kLine;
        if (p.ship()) {
            d.flip({left, 76, 210, 88}, cells[i], i ? "FUEL CELL B" : "FUEL CELL A");
            d.value(amps[i], left + 440, 92, 54, 1);
            d.line(left + 105, 164, left + 105, bus, p.isOn(cells[i]) ? kGood : kLine, 7);
        }
        d.line(left, bus, left + 440, bus, wire, 14);
        d.text(i ? "BUS B" : "BUS A", left + 140, bus - 52, 36, kInk);
        d.value(volts[i], left + 440, bus - 64, 54, 1);
        // What hangs on it
        const Switch comp = i ? Switch::Computer2 : Switch::Computer1, pump = i ? Switch::PumpB : Switch::PumpA;
        d.line(left + 100, bus, left + 100, 300, wire, 5); d.line(mid + 110, bus, mid + 110, 300, wire, 5);
        d.flip({left, 300, 210, 88}, comp);
        const State st = p.computer(i);
        d.text(name(st), left + 105, 392, 32, stateColor(st), 0.5f);
        d.flip({left + 230, 300, 210, 88}, pump);
        d.text(i ? "RIGHT SCREENS" : "LEFT SCREENS", left + 335, 392, 28, p.powered(i) ? kGood : kBad, 0.5f, false);
    }
    d.line(464, bus, 560, bus, p.isOn(Switch::BusTie) ? kGood : kLine, 5);
    d.flip({412, 440, 200, 88}, Switch::BusTie, "JOIN A + B");
    if (!p.isOn(Switch::BusTie)) d.fill({494, bus - 14, 34, 28}, kBack);
    d.text("CAPSULE", 24, 438, 34, kCyan);
    d.flip({24, 480, 210, 80}, Switch::CapsuleBattery, "BATTERY");
    d.value(Read::Battery, 250, 494, 54);
    d.flip({24, 570, 370, 64}, Switch::PowerSaver);
    d.flip({650, 440, 210, 88}, Switch::Computer3);
    d.text(name(p.computer(2)), 876, 464, 36, stateColor(p.computer(2)));
    d.trend(Read::AmpsA, {412, 540, 292, 94}, "CELL A, AMPS", 40);
    d.trend(Read::AmpsB, {720, 540, 292, 94}, "CELL B, AMPS", 40);
}

void Cockpit::cooling(Drawing& d) {
    const Panel& p = d.p;
    for (int i = 0; i < 2; ++i) {
        const float left = i ? 536.0f : 24.0f;
        const Switch valve = i ? Switch::CoolantValveB : Switch::CoolantValveA, pump = i ? Switch::PumpB : Switch::PumpA;
        const Read level = i ? Read::CoolantB : Read::CoolantA;
        const bool flows = p.isOn(valve) && p.isOn(pump) && p.reading(level).value > 3;
        d.text(i ? "LOOP B" : "LOOP A", left, 70, 34, kCyan);
        // A closed ring: radiator outside, pump, valve, electronics
        const Rectangle ring{left + 40, 136, 384, 176};
        d.frame(ring, flows ? kCyan : kLine, 7);
        if (flows) for (int k = 0; k < 8; ++k) {     // drops that move with the flow
            float s = float(std::fmod(clock_ * 0.12 + k / 8.0, 1.0)) * 2 * (ring.width + ring.height);
            Vector2 q{ring.x, ring.y};
            if (s < ring.width) q.x += s; else if ((s -= ring.width) < ring.height) { q.x += ring.width; q.y += s; }
            else if ((s -= ring.height) < ring.width) { q.x += ring.width - s; q.y += ring.height; } else q.y += ring.height - (s - ring.width);
            DrawCircleV({d.x + q.x, d.y + q.y}, 8, kInk);
        }
        d.fill({left + 132, 112, 200, 48}, kNight); d.frame({left + 132, 112, 200, 48}, kDim); d.text("RADIATOR", left + 232, 118, 34, kDim, 0.5f, false);
        d.value(level, left + 232, 196, 58, 0.5f);
        d.flip({left, 276, 200, 84}, pump, "PUMP");
        d.flip({left + 264, 276, 200, 84}, valve, "VALVE");
        d.trend(level, {left, 376, 464, 100}, i ? "LOOP B COOLANT" : "LOOP A COOLANT", 4);
    }
    d.row(Read::BayElectronics, 492, 24, 610);
    d.trend(Read::BayElectronics, {24, 552, 610, 82}, "ELECTRONICS BAY", 6);
    d.text("Computers stop at 70 C", 1000, 496, 30, kDim, 1, false);
    d.flip({660, 540, 340, 94}, Switch::PowerSaver);
}

void Cockpit::cabin(Drawing& d) {
    d.row(Read::CabinPressure, 72, 24, 560, "Pressure");
    d.row(Read::CabinTemp, 122, 24, 560, "Temperature");
    d.row(Read::CabinAirFlow, 172, 24, 560, "Air going in");
    d.row(Read::AirSupply, 222, 24, 560, "Air supply left");
    d.row(Read::CarbonDioxide, 272, 24, 560, "Carbon dioxide");
    d.row(Read::SuitPressure, 322, 24, 560, "Suit pressure");
    d.row(Read::SuitOxygen, 372, 24, 560, "Suit oxygen");
    d.trend(Read::CabinPressure, {612, 70, 400, 112}, "PRESSURE", 2);
    d.trend(Read::CabinAirFlow, {612, 188, 400, 112}, "AIR GOING IN", 1);
    d.trend(Read::AirSupply, {612, 306, 400, 112}, "AIR SUPPLY", 0.4);
    d.flip({12, 428, 200, 92}, Switch::SuitsSealed);
    d.flip({12, 536, 200, 92}, Switch::CabinAir, "Air supply");
    // The leak detector, one place after the other. What it hears is all it says
    static const char* const places[] = {"HATCH", "COMMANDER", "PILOT", "ENGINEER", "SPECIALIST"};
    const CheckState &listen = d.p.check(Check::FindHole), &patch = d.p.check(Check::PatchHole);
    d.text("LEAK DETECTOR, dB", 232, 428, 24, kCyan);
    if (patch.running || listen.running) d.text(patch.running ? print("PATCHING, %.0f s", std::ceil(patch.ends - d.sim.time())) : print("LISTENING, %.0f s", std::ceil(listen.ends - d.sim.time())), 1012, 424, 26, kInk, 1);
    else if (patch.done) d.text("PATCH ON AT: " + std::string(places[size_t(std::max(0, patch.place))]), 1012, 424, 26, kDim, 1, false);
    for (int i = 0; i < kSpots; ++i) {
        const float px = 232 + float(i) * 157;
        const double loud = d.p.heard(salvus::Spot(i));
        d.fill({px, 454, 150, 176}, kNight);
        d.frame({px, 454, 150, 176}, (listen.running && listen.place == i) || (patch.running && patch.place == i) ? kCyan : kLine, 3);
        d.text(places[i], px + 75, 460, std::min(24.0f, 24.0f * 138 / d.wideOf(places[i], 24)), kDim, 0.5f, false);
        d.text(loud < 0 ? "- -" : number(loud, 0), px + 75, 482, 44, loud < 0 ? kDim : kInk, 0.5f);
        d.bar({px + 10, 528, 130, 10}, loud < 0 ? 0 : (loud - 25) / 60, kInk);
        d.button({px + 6, 544, 138, 38}, "LISTEN", [i](Sim& sm) { sm.run(Check::FindHole, Who::You, i); }, kInk, kKey, 26, "Hold the detector to the wall there", i ? -1 : Drawing::tagOf(Check::FindHole));
        d.button({px + 6, 588, 138, 38}, "PATCH", [i](Sim& sm) { sm.run(Check::PatchHole, Who::You, i); }, kWarm, kKey, 26, "Clean, sealant, press, let it set: two and a half minutes", i ? -1 : Drawing::tagOf(Check::PatchHole));
    }
}

void Cockpit::thrusters(Drawing& d) {
    if (!d.p.ship()) {
        d.text("CAPSULE", 24, 70, 34, kCyan);
        for (int i = 0; i < 4; ++i) d.flip({24 + float(i % 2) * 260, 130 + float(i / 2) * 130, 240, 104}, Switch(int(Switch::CapsulePod1) + i));
        d.row(Read::CapsuleThrusterFuel, 420, 24, 500, "Fuel");
    } else {
        // Seen from behind: two groups forward, two aft
        const Vector2 at[] = {{150, 176}, {410, 176}, {150, 436}, {410, 436}};
        const char* const words[] = {"FRONT LEFT", "FRONT RIGHT", "AFT LEFT", "AFT RIGHT"};
        d.frame({224, 76, 112, 452}, kLine, 4);
        d.text("NOSE", 280, 84, 28, kDim, 0.5f, false);
        d.text("TAIL", 280, 484, 28, kDim, 0.5f, false);
        for (int i = 0; i < 4; ++i) {
            const Vector2 c = at[i];
            d.flip({c.x - 116, c.y - 52, 232, 92}, Switch(int(Switch::PodA) + i), std::string("GROUP ") + char('A' + i));
            d.text(words[i], c.x, c.y - 84, 26, kDim, 0.5f, false);
            if (const double busy = d.sim.working(i); busy > 0.05) d.text(print("%.0f%%", busy * 100), c.x + 78, c.y + 52, 32, busy > 0.6 ? kWarm : kDim);
            for (int k = 0; k < 3; ++k) {
                const bool on = d.p.jet(i * 3 + k);
                const Vector2 j{d.x + c.x - 60 + float(k) * 60, d.y + c.y + 70};
                DrawCircleV(j, 17, on ? kGood : Color{16, 24, 33, 255});
                DrawRing(j, 17, 21, 0, 360, 28, on ? kInk : kLine);
            }
        }
        d.row(Read::ThrusterFuel, 560, 24, 500, "Fuel");
    }
    d.text("TURNING, deg/s", 580, 70, 34, kCyan);
    d.row(Read::SpinX, 112, 580, 420, "Pitch");
    d.row(Read::SpinY, 176, 580, 420, "Roll");
    d.row(Read::SpinZ, 240, 580, 420, "Yaw");
    d.trend(d.p.ship() ? Read::ThrusterFuel : Read::CapsuleThrusterFuel, {580, 312, 420, 116}, "FUEL", 2);
    if (d.p.ship()) { d.test({580, 442, 420, 70}, Check::Thrusters); d.result(580, 524, 420, Check::Thrusters); }
}

void Cockpit::shield(Drawing& d) {
    d.row(Read::ShieldTemp, 74, 24, 470, "Behind it");
    d.row(Read::HullTemp, 138, 24, 470, "Hull");
    d.trend(Read::ShieldTemp, {24, 214, 470, 190}, "BEHIND THE SHIELD", 30);
    d.test({24, 420, 470, 80}, Check::Shield);
    d.result(24, 514, 470, Check::Shield);
    const CheckState& s = d.p.check(Check::Shield);
    const Rectangle box{520, 76, 492, 280};
    if (s.running) { d.feedBox(box); d.text("LIVE", 536, 84, 30, kBad); }
    else { d.fill(box, kNight); d.frame(box, kLine); d.text("CAMERA OFF", 766, 196, 38, kDim, 0.5f); }
    if (d.p.shieldSeen() >= 0) {
        d.text("LOOKED GOOD", 520, 380, 34, kDim, 0, false);
        d.text(print("%.0f%%", d.p.shieldSeen() * 100), 1008, 370, 58, d.p.shieldSeen() > 0.97 ? kGood : d.p.shieldSeen() > 0.8 ? kWarm : kBad, 1);
        d.bar({520, 440, 492, 26}, d.p.shieldSeen(), kInk);
    } else d.text("NOBODY HAS LOOKED YET", 766, 390, 36, kDim, 0.5f);
    d.button({520, 520, 492, 80}, "OPEN THE HULL CAMERAS", [this, k = d.display, h = d.half](Sim&) { open(k, h, Sheet::Cameras); });
}

void Cockpit::chutes(Drawing& d) {
    const float at[] = {250, 390, 150, 320, 490};
    for (int i = 0; i < 5; ++i) {
        const State s = d.p.chute(i);
        const float r = i < 2 ? 44.0f : 72.0f, py = i < 2 ? 170.0f : 350.0f;
        const Vector2 c{d.x + at[i], d.y + py};
        DrawCircleSector(c, r, 180, 360, 28, Fade(stateColor(s), 0.45f));
        DrawCircleSectorLines(c, r, 180, 360, 28, stateColor(s));
        for (int k = -2; k <= 2; ++k) DrawLineEx({c.x + r * float(k) / 2, c.y}, {c.x, c.y + r * 0.9f}, 2, kDim);
        d.text(s == State::Off ? "PACKED" : name(s), at[i], py + r + 2, 28, stateColor(s), 0.5f);
    }
    d.text("SMALL", 24, 96, 32, kDim, 0, false);
    d.text("MAIN", 24, 236, 32, kDim, 0, false);
    d.flip({620, 90, 380, 104}, Switch::Drogues);
    d.flip({620, 216, 380, 104}, Switch::Mains);
    d.test({620, 350, 380, 80}, Check::Chutes);
    d.result(620, 446, 390, Check::Chutes);
    d.row(Read::Altitude, 520, 24, 540);
    d.row(Read::ClimbRate, 578, 24, 540);
}

void Cockpit::cameras(Drawing& d) {
    d.feedBox({12, 64, 1000, 484});
    d.text(clockText(d.sim.time() - std::max(0.0, liftoff_)), 1000, 72, 30, kInk, 1);
    const std::pair<Shot, const char*> all[] = {{Shot::BodyDown, "DOWN"}, {Shot::BodyUp, "UP"}, {Shot::Engines, "ENGINES"}, {Shot::Flap, "SHIELD"}, {Shot::Staging, "JOINT"}};
    const Shot now = feedShot(d.sim);
    for (int i = 0; i < 5; ++i) d.button({12 + float(i) * 201, 560, 192, 70}, all[i].second, [this, s = all[i].first](Sim&) { feed_ = s; }, now == all[i].first ? kNight : kInk, now == all[i].first ? kCyan : kKey, 38);
}

// The view out of the port with the numbers round it: how far, how fast, how far off the line, how crooked
void Cockpit::docking(Drawing& d) {
    const Station* s = d.sim.station();
    const Panel& p = d.p;
    if (!s) { d.text("NO STATION ON THIS FLIGHT", 512, 300, 48, kDim, 0.5f); return; }
    const bool seen = p.reading(Read::Range).health == Health::Good, near = seen && p.reading(Read::Range).value < 3000;
    const Rectangle box{262, 66, 500, 384};
    if (d.feed.id) {                                 // the middle of the wide picture
        const float wide = float(d.feed.height) * box.width / box.height;
        DrawTexturePro(d.feed, {(float(d.feed.width) - wide) / 2, 0, wide, -float(d.feed.height)}, {d.x + box.x, d.y + box.y, box.width, box.height}, {0, 0}, 0, WHITE);
    } else d.fill(box, kNight);
    d.frame(box, kLine);
    const float cx = box.x + box.width / 2, cy = box.y + box.height / 2;
    for (float k : {-1.0f, 1.0f}) { d.line(cx + k * 22, cy, cx + k * 180, cy, Fade(kGood, 0.8f), 2); d.line(cx, cy + k * 22, cx, cy + k * 160, Fade(kGood, 0.8f), 2); }
    for (int i = -3; i <= 3; ++i) if (i) { d.line(cx + float(i) * 45, cy - 7, cx + float(i) * 45, cy + 7, kGood, 2); d.line(cx - 7, cy + float(i) * 45, cx + 7, cy + float(i) * 45, kGood, 2); }
    auto now = [&](Read r) { return p.reading(r).value; };
    if (near && s->link == Link::Free) {
        // The port as the sensors place it: a ring round it when far away, a cross on it when close
        const double range = std::max(0.5, now(Read::Range)), scale = box.height / 2 / std::tan(kPortFov * kDeg / 2);
        const double right = -now(Read::OffsetRight) / range - std::tan(clamp(now(Read::AngleYaw), -40, 40) * kDeg), up = -now(Read::OffsetUp) / range - std::tan(clamp(now(Read::AnglePitch), -40, 40) * kDeg);
        const float px = float(clamp(cx + right * scale, box.x + 26, box.x + box.width - 26)), py = float(clamp(cy - up * scale, box.y + 26, box.y + box.height - 26));
        const float turn = float(now(Read::AngleRoll) * kDeg), rad = float(clamp(0.6 / range * scale, 20, 120));
        const Color col = d.colorOf(Read::OffsetRight).b < 100 ? kBad : kGuide;
        DrawRing({d.x + px, d.y + py}, rad - 3, rad, 0, 360, 48, col);
        for (int k = 0; k < 4; ++k) { const float a = -turn + float(k * kPi / 2); d.line(px + std::cos(a) * rad, py + std::sin(a) * rad, px + std::cos(a) * (rad + 14), py + std::sin(a) * (rad + 14), col, k == 3 ? 6.0f : 3.0f); }
    }
    if (s->link != Link::Free) d.text(s->link == Link::Hooked ? "DOCKED" : "CAPTURED", cx, box.y + 14, 48, kGood, 0.5f);
    else if (!seen) d.text("NO SIGNAL FROM THE STATION", cx, box.y + 14, 30, kWarm, 0.5f);

    auto stat = [&](Read r, float py, const char* label, const std::string& unit, double by, int digits) {
        const Reading v = p.reading(r);
        d.text(label, 16, py, 26, kDim, 0, false);
        if (p.compared(r)) d.text("MODEL " + number(p.expected(r) * by, digits), 252, py + 28, 22, kCyan, 1);
        if (info(r).channels > 1) for (int k = 0; k < 2; ++k) {       // which of the two sensors is shown
            const bool on = p.source(r) == k || (p.source(r) < 0 && k == (p.reading(r, 0).health == Health::Good || p.reading(r, 1).health != Health::Good ? 0 : 1));
            d.button({190 + float(k) * 32, py - 2, 29, 28}, k ? "2" : "1", [r, k](Sim& sm) { sm.choose(r, sm.panel().source(r) == k ? -1 : k); }, on ? kNight : kInk, on ? kCyan : kKey, 22, std::string("Believe sensor ") + (k ? "2" : "1"));
        }
        const std::string word = v.health == Health::Dead ? "- - -" : number(v.value * by, digits);
        const float size = 54, wide = d.wideOf(word, size);
        d.text(word, 16, py + 24, size, v.health == Health::Good ? p.disagree(r) ? kWarm : d.colorOf(r) : kWarm);
        d.text(unit, 24 + wide, py + 46, 26, kDim, 0, false);
    };
    const double range = now(Read::Range);
    const bool far = range >= 10000;
    stat(Read::Range, 64, "RANGE", far ? "km" : "m", far ? 0.001 : 1, far ? 1 : range < 100 ? 1 : 0);
    stat(Read::RangeRate, 148, "RATE", "m/s", 1, std::abs(now(Read::RangeRate)) < 10 ? 2 : 1);
    // How fast is fine at this distance. Above that the alarm goes off
    const float bar = 236;
    if (near) {
        const double most = 0.17 + 0.006 * range, share = clamp(-now(Read::RangeRate) / most / 1.5, 0, 1);
        d.bar({16, bar, 226, 18}, share, share > 1 / 1.5 ? kWarm : kGood);
        d.line(16 + 226 / 1.5f, bar - 5, 16 + 226 / 1.5f, bar + 23, kInk, 4);
        d.text(print("up to %.2f", most), 242, bar + 22, 24, kDim, 1, false);
    }
    const bool wide = std::abs(now(Read::OffsetRight)) > 100 || std::abs(now(Read::OffsetUp)) > 100;
    stat(Read::OffsetRight, 292, "RIGHT OF LINE", "m", 1, wide ? 0 : 2);
    stat(Read::OffsetUp, 376, "ABOVE LINE", "m", 1, wide ? 0 : 2);
    const Read turns[] = {Read::AnglePitch, Read::AngleYaw, Read::AngleRoll};
    const char* const words[] = {"PITCH", "YAW", "ROLL"};
    for (int i = 0; i < 3; ++i) {
        const float py = 64 + float(i) * 88;
        const Reading v = p.reading(turns[i]);
        d.text(words[i], 780, py, 26, kDim, 0, false);
        d.text(v.health == Health::Dead ? "- -" : number(v.value, std::abs(v.value) < 100 ? 1 : 0), 1008, py - 6, 48, v.health == Health::Good ? std::abs(v.value) < 4 ? kGood : kInk : kWarm, 1);
        d.fill({780, py + 50, 228, 16}, {18, 26, 36, 255});
        const float k = float(clamp(v.value / 10, -1, 1)) * 114;
        d.fill({k < 0 ? 894 + k : 894, py + 50, std::abs(k), 16}, std::abs(v.value) < 4 ? kGood : kCyan);
        d.line(894, py + 45, 894, py + 71, kInk);
    }
    // Who flies, and what the sticks do right now
    const Sticks& st = d.pilot.sticks();
    d.text(d.guide || st.byHand ? "FLOWN BY HAND" : "COMPUTER FLIES", 894, 330, 28, d.guide || st.byHand ? kCyan : kDim, 0.5f);
    for (int k = 0; k < 2; ++k) {
        const float sx = k ? 956.0f : 832.0f, sy = 412;
        d.frame({sx - 44, sy - 44, 88, 88}, kLine);
        d.line(sx - 44, sy, sx + 44, sy, kLine, 2); d.line(sx, sy - 44, sx, sy + 44, kLine, 2);
        const Vec3 v = k ? Vec3{st.turn.y, st.turn.x, st.turn.z} : st.push;
        DrawCircleV({d.x + sx + float(clamp(v.x, -1, 1)) * 38, d.y + sy - float(clamp(v.y, -1, 1)) * 38}, 9, kInk);
        if (const float z = float(clamp(v.z, -1, 1)) * 38; std::abs(z) > 1) d.line(sx + 49, sy, sx + 49, sy - z, kCyan, 6);
    }
    const Switch gear[] = {Switch::NoseCover, Switch::DockingLights, Switch::DockingRing, Switch::DockingHooks, Switch::Hatch};
    const char* const names[] = {"NOSE COVER", "LIGHTS", "RING", "HOOKS", "HATCH"};
    for (int i = 0; i < 5; ++i) d.flip({12 + float(i) * 201, 482, 192, 84}, gear[i], names[i]);
    // What has been reached, left to right
    const std::pair<const char*, bool> steps[] = {{"CAPTURE", s->link != Link::Free}, {"HOOKS", s->hooks >= 0.999}, {"SEAL TIGHT", s->tight}, {"HATCH", s->hatchOpen}, {"UNLOADED", s->unloaded >= 0.999}};
    for (int i = 0; i < 5; ++i) {
        const Rectangle r{12 + float(i) * 201, 580, 192, 48};
        d.fill(r, steps[i].second ? Color{20, 74, 44, 255} : kNight);
        d.frame(r, steps[i].second ? kGood : kLine, 2);
        const bool busy = i == 1 && s->hooks > 0.001 && s->hooks < 0.999, moving = i == 4 && s->unloaded > 0.001 && s->unloaded < 0.999;
        d.text(busy ? print("HOOKS %.0f%%", s->hooks * 100) : moving ? print("CARGO %.0f%%", s->unloaded * 100) : steps[i].first, r.x + 96, r.y + 8, 30, steps[i].second ? kGood : busy || moving ? kCyan : kDim, 0.5f);
    }
}

// The next push. Left what control read up and what is in the computer, line by line, right the way to the
// station, drawn from its side. The computer flies what was entered. Whether that is right, people check.
void Cockpit::burn(Drawing& d) {
    const Burn& b = d.pilot.burn();
    const Pad& pad = d.sim.pad();
    const Nav& nav = d.sim.nav();
    const double t = d.sim.time();
    const Body* home = d.sim.crewBody();
    const bool current = pad.number > 0 && !b.over && pad.name == b.name;
    auto on = [&](double when) { const int n = int(std::lround(std::max(0.0, d.sim.clock(when)))); char c[24]; std::snprintf(c, sizeof c, "%02d:%02d:%02d", n / 3600, n / 60 % 60, n % 60); return std::string(c); };
    {
        std::string name = current ? pad.name : b.name.empty() || b.over ? "NO BURN DUE" : b.name;
        for (char& c : name) c = char(std::toupper((unsigned char)c));
        d.text(name, 24, 62, 42, kCyan);
        const double when = nav.loaded && !nav.over ? nav.time : b.over || b.name.empty() ? -1 : b.time;
        if (when > 0) {
            const int k = int(std::ceil(std::abs(when - t)));
            char clock[24];
            std::snprintf(clock, sizeof clock, "%c%d:%02d:%02d", when > t ? '-' : '+', k / 3600, k / 60 % 60, k % 60);
            d.text(clock, 424, 62, 42, when - t < 30 ? kWarm : kInk, 1);
        }
        if (!current && !b.name.empty() && !b.over) d.text("Control reads the numbers up ten minutes before.", 24, 106, 24, kDim, 0, false);
    }
    if (current) d.text("CONTROL", 268, 108, 24, kDim, 1, false);
    if (current) d.text("ENTERED", 424, 108, 24, kDim, 1, false);
    // What was typed, or what the crew has loaded
    const bool mine = !nav.loaded || entry_.typing();
    const bool full = entry_.complete();
    if (full && mine && clock_ - workedAt_ > 1) { workedAt_ = clock_; worked_ = d.sim.workOut(entry_.start(d.sim), entry_.speed()); }
    const BurnNumbers* in = nav.loaded && !entry_.typing() ? &nav : full ? &worked_ : nullptr;
    struct Line { const char* label; std::string read; std::string entered; int field; };
    auto lineOf = [&](Entry::Field f, const char* label, const std::string& read, const std::string& loaded) { return Line{label, read, nav.loaded && !entry_.typing() ? loaded : entry_.shown(f), int(f)}; };
    const Line lines[] = {lineOf(Entry::Start, "START", on(pad.time), on(nav.time)),
        lineOf(Entry::Ahead, "AHEAD m/s", number(pad.speed.x, 2), number(nav.speed.x, 2)), lineOf(Entry::Up, "UP m/s", number(pad.speed.y, 2), number(nav.speed.y, 2)),
        lineOf(Entry::Right, "RIGHT m/s", number(pad.speed.z, 2), number(nav.speed.z, 2)),
        {"TOTAL m/s", number(pad.total, 2), in ? number(in->total, 2) : "", -1}, {"LASTS s", number(pad.lasts, 0), in ? number(in->lasts, 0) : "", -1},
        {"HIGH POINT km", number(pad.high, 0), in ? number(in->high, 0) : "", -1}, {"LOW POINT km", number(pad.low, 0), in ? number(in->low, 0) : "", -1}};
    float py = 134;
    for (const Line& l : lines) {
        d.text(l.label, 24, py + 5, 26, kDim, 0, false);
        d.text(current ? l.read : "- -", 268, py + 2, 32, current ? kInk : kDim, 1);
        const Rectangle box{280, py, 148, 38};
        if (l.field >= 0) {
            const bool here = entry_.field() == Entry::Field(l.field);
            d.fill(box, kKey);
            d.frame(box, here ? kCyan : d.hovered(box) ? kInk : kLine, here ? 5.0f : 3.0f);
            d.touch(box, [this, f = l.field](Sim&) { entry_.begin(Entry::Field(f)); }, "Type this line in", kNoteTag);
        }
        d.text(l.entered, 420, py + 3, 32, kInk, 1);
        py += l.field == 3 ? 46 : 41;
    }
    d.line(24, 302, 428, 302, kLine, 2);
    const Rectangle keys[] = {{24, 474, 96, 62}, {126, 474, 96, 62}, {228, 474, 110, 62}, {344, 474, 84, 62}};
    d.button(keys[0], "LOAD", [this](Sim& sm) { if (entry_.complete()) { sm.load(entry_.start(sm), entry_.speed(), Who::You); entry_.leave(); } }, full ? kInk : kDim, kKey, 32, full ? "Give these numbers to the flight computer" : "Type in all four lines first", kLoadTag);
    d.button(keys[1], "TURN", [](Sim& sm) { sm.turnToBurn(Who::You); }, nav.loaded && !nav.turning && nav.engines ? kInk : kDim, kKey, 32, "The computer turns the nose to the burn and holds it there", kTurnTag);
    const bool may = nav.loaded && !nav.over && !nav.enabled && t > nav.time - kEnableAhead;
    d.button(keys[2], "ENABLE", [](Sim& sm) { sm.enable(Who::You); }, may ? kNight : kDim, may ? kGood : kKey, 32, "Let the burn start by itself. Only in the last 15 seconds", kEnableTag);
    d.button(keys[3], "STOP", [this](Sim& sm) { sm.stopBurn(Who::You); }, nav.loaded && !nav.over ? kWarm : kDim, nav.burning ? Color{92, 22, 16, 255} : kKey, 32, nav.burning ? "Engines off, now" : "Take the numbers out again", kStopTag);
    d.text(nav.stopped ? "STOPPED" : nav.over ? "DONE" : nav.burning ? "BURNING" : nav.enabled ? "ENABLED" : nav.turning ? "TURNING" : nav.loaded ? "LOADED" : "NOT LOADED", 24, 546, 30, nav.burning ? kWarm : nav.over ? kGood : nav.loaded ? kCyan : kDim);
    if (nav.loaded) {
        d.text(number(length(nav.left), 2) + " m/s to go", 428, 546, 30, kInk, 1);
        d.bar({24, 584, 404, 14}, nav.total > 0 ? 1 - length(nav.left) / nav.total : 0, nav.over ? kGood : kCyan);
        if (home && nav.engines) d.text(print("Nose off %.1f deg", angleBetween(home->rot.rotate({0, 1, 0}), nav.direction) / kDeg), 24, 604, 26, kDim, 0, false);
        else d.text("Thrusters, no turn", 24, 604, 26, kDim, 0, false);
        d.text(print("%.2f g", d.p.reading(Read::GForce).value), 428, 604, 26, kDim, 1, false);
    }

    const Rectangle box{440, 64, 572, 568};
    if (entry_.typing() && entry_.field() != Entry::Reading) {
        static const char* const what[] = {"START OF THE BURN, hours minutes seconds", "AHEAD ALONG THE ORBIT, minus is back", "UP, minus is down", "RIGHT, minus is left"};
        d.keypad(box, what[size_t(entry_.field())], entry_.shown(entry_.field()), entry_.field() == Entry::Start ? "after liftoff" : "m/s");
        return;
    }
    d.fill(box, kNight); d.frame(box, kLine);
    const Station* s = d.sim.station();
    if (!s || !home) { d.text("NO STATION", box.x + box.width / 2, 320, 40, kDim, 0.5f); return; }
    const auto here = fromStation(home->pos, s->pos, s->vel);
    // The scale follows the distance in steps, so that the picture does not creep
    double reach = 250;
    while (reach < std::max(std::abs(here.first), 2.2 * std::abs(here.second)) * 1.15) reach *= 2;
    const float ox = box.x + box.width / 2, oy = box.y + box.height / 2;
    auto at = [&](double ahead, double above) { return Vector2{d.x + ox + float(ahead / reach) * box.width / 2, d.y + oy - float(above / reach) * box.width / 2}; };
    BeginScissorMode(int(d.x + box.x), int(d.y + box.y), int(box.width), int(box.height));
    for (int i = -3; i <= 3; ++i) { const float k = float(i) / 4 * box.width / 2; d.line(ox + k, box.y, ox + k, box.y + box.height, Fade(kLine, i ? 0.45f : 1), 2); d.line(box.x, oy + k, box.x + box.width, oy + k, Fade(kLine, i ? 0.45f : 1), 2); }
    if (reach < 5000) { DrawRing(at(0, 0), float(200 / reach) * box.width / 2 - 2, float(200 / reach) * box.width / 2 + 1, 0, 360, 64, Fade(kWarm, 0.8f)); }
    const Track* before = nullptr;
    for (const Track& q : track_) { if (before && std::abs(q.ahead - before->ahead) < 1e7) DrawLineEx(at(before->ahead, before->above), at(q.ahead, q.above), 3, kDim); before = &q; }
    if (s->link == Link::Free && home->status == BodyStatus::Flying && planet::altitude(home->pos) > 120000) {
        Vec3 pos = home->pos, vel = home->vel, there = s->pos, speed = s->vel;       // coasting from here, no more pushes
        const double h = reach < 3000 ? 5 : 20;
        Vector2 last = at(here.first, here.second);
        for (int i = 0; i < 300; ++i) {
            for (auto [x, v] : {std::pair{&pos, &vel}, std::pair{&there, &speed}}) { *v += planet::gravity(*x) * (h / 2); *x += *v * h; *v += planet::gravity(*x) * (h / 2); }
            const auto q = fromStation(pos, there, speed);
            const Vector2 to = at(q.first, q.second);
            if (std::abs(to.x - last.x) < box.width / 2 && i % 4 != 3) DrawLineEx(last, to, 3, Fade(kGuide, float(1 - i / 330.0)));
            last = to;
        }
    }
    const Vector2 o = at(0, 0), me = at(here.first, here.second);
    DrawRectangleV({o.x - 16, o.y - 4}, {32, 8}, kInk); DrawRectangleV({o.x - 4, o.y - 16}, {8, 32}, kInk);
    DrawCircleV(me, 9, kGood);
    EndScissorMode();
    d.text("THE WAY TO THE STATION", box.x + 14, box.y + 8, 28, kCyan);
    d.text("ahead", box.x + box.width - 12, oy + 6, 24, kDim, 1, false);
    d.text("below", ox + 10, box.y + box.height - 34, 24, kDim, 0, false);
    d.text(distance(std::abs(here.first)) + (here.first < 0 ? " behind" : " ahead"), box.x + 14, box.y + box.height - 76, 30, kInk);
    d.text(distance(std::abs(here.second)) + (here.second < 0 ? " below" : " above"), box.x + 14, box.y + box.height - 42, 30, kInk);
    d.text("square " + distance(reach / 4), box.x + box.width - 12, box.y + 10, 24, kDim, 1, false);
}

// Who can be heard, and what was said
void Cockpit::radio(Drawing& d) {
    if (!talk) return;
    const double strong = talk->signal();
    d.text("MISSION CONTROL", 24, 66, 34, talk->linked() ? kGood : kBad);
    for (int i = 0; i < 5; ++i) { const float high = 10 + float(i) * 6; const bool on = strong > 0.1 + i * 0.18; d.fill({330 + float(i) * 18, 102 - high, 12, high}, on ? kGood : kKey); }
    if (!talk->linked()) d.text("NO SIGNAL", 440, 66, 34, kBad);
    if (d.sim.station()) {
        const Reading r = d.p.reading(Read::Range);
        const bool near = r.health == Health::Good && r.value < 30000;
        d.text("STATION", 1000, 66, 34, near ? kGood : kDim, 1);
        if (!near) d.text("OUT OF RANGE", 850, 70, 28, kDim, 1, false);
    }
    d.line(12, 112, 1012, 112, kLine);
    float py = 632;
    const auto& all = talk->heard();
    for (size_t i = all.size(); i-- > 0;) {
        const Talk::Line& l = all[i];
        const float tall = d.hud.paragraph(l.text, 0, 0, 34, 726, BLANK, true);
        py -= tall + 14;
        if (py < 118) break;
        const Color col = l.who == Voice::Control ? kCyan : l.who == Voice::Station ? Color{214, 170, 255, 255} : kDim;
        const bool fresh = talk->speaking() && talk->speaking()->id == l.id;
        if (fresh) d.fill({12, py - 4, 1000, tall + 8}, kKey);
        d.text(l.who == Voice::Control ? "CONTROL" : name(l.who), 24, py + 3, 28, col);
        d.hud.paragraph(l.text, d.x + 274, d.y + py, 34, 726, aboard(l.who) ? ColorLerp(kDim, kInk, 0.5f) : kInk, true);
    }
}

void Cockpit::alarms(Drawing& d) {
    const std::vector<Alert>& all = d.p.alarms();
    if (all.empty()) d.text("NO ALARMS", 512, 280, 60, kGood, 0.5f);
    constexpr int kRows = 8;
    for (int i = 0; i < std::min(kRows, int(all.size())); ++i) {
        const Alert& a = all[size_t(i)];
        const Rectangle r{12, 68 + float(i) * 58, 1000, 52};
        const Color col = levelColor(a.level);
        const bool flash = a.active && !a.acknowledged && std::fmod(clock_, 0.8) < 0.45;
        d.fill(r, flash ? ColorLerp(kBack, col, 0.45f) : d.hovered(r) ? kKey : kNight);
        d.fill({r.x, r.y, 10, r.height}, a.active ? col : kLine);
        d.text(clockText(a.since - std::max(0.0, liftoff_)), 36, r.y + 9, 32, kDim, 0, false);
        d.text(a.text, 232, r.y + 4, 42, a.active ? col : kDim);
        d.text(!a.active ? "OVER" : a.acknowledged ? "SEEN" : "NEW", 1000, r.y + 9, 32, a.active && !a.acknowledged ? kInk : kDim, 1);
        d.touch(r, [this, id = a.id, k = d.display, h = d.half](Sim& sm) { sm.acknowledge(id, Who::You); read(id); beside(k, h, Sheet::Checklist); }, "Seen, and open its checklist");
    }
    if (int(all.size()) > kRows) d.text("+" + std::to_string(all.size() - kRows) + " older", 512, 532, 28, kDim, 0.5f, false);
    d.button({12, 562, 322, 70}, "SEEN, ALL", [](Sim& sm) { sm.acknowledge(Who::You); });
    d.button({351, 562, 322, 70}, "SILENCE", [](Sim& sm) { sm.silence(Who::You); });
    d.test({690, 562, 322, 70}, Check::Sensors);
}

// A page of the book: every step with its number, what to look at and the limits. The marker shows where
// one is. Nothing here says which way is right, and no switch can be thrown from here.
void Cockpit::book(Drawing& d) {
    float tab = 12;
    int shown = 0;
    auto tabFor = [&](const std::string& word, Color ink, bool here, std::function<void(Sim&)> open) {
        const Rectangle r{tab, 64, 244, 40};
        d.fill(r, here ? ink : kKey);
        d.frame(r, d.hovered(r) ? kInk : kLine);
        const float size = std::min(26.0f, 26.0f * 228 / std::max(1.0f, d.wideOf(word, 26)));
        d.text(word, tab + 122, 84 - size * 0.6f, size, here ? kNight : ink, 0.5f);
        d.touch(r, std::move(open), word);
        tab += 252; ++shown;
    };
    const Running* now = book_ >= 0 ? &books_[size_t(book_)] : nullptr;
    for (const Alert& a : d.p.alarms()) if (a.active && shown < 4) tabFor(a.text, levelColor(a.level), now && !now->duty && now->id == a.id, [this, id = a.id](Sim&) { read(id); });
    for (const Duty& q : d.sim.duties()) if (q.open() && shown < 4) tabFor(q.title, d.sim.time() > q.due ? kWarm : kInk, now && now->duty == q.id, [this, id = q.id](Sim&) { work(id); });
    if (!now) { d.text(shown ? "PICK A PROCEDURE" : "NOTHING DUE", 512, 280, 56, kDim, 0.5f); return; }

    Running& b = books_[size_t(book_)];
    const Checklist& list = listOf(d.sim, b);
    const Duty* duty = b.duty ? &d.sim.duties()[size_t(b.duty - 1)] : nullptr;
    const int n = int(list.steps.size());
    if (duty) for (b.step = 0; b.step < n - 1 && duty->ticks[size_t(b.step)] >= 0;) ++b.step;
    std::string title = duty ? duty->title : list.title;
    for (char& c : title) c = char(std::toupper((unsigned char)c));
    d.text(title, 24, 110, 38, kInk);
    if (duty) d.text(duty->done >= 0 ? "DONE" : duty->dropped ? "CANCELLED" : d.sim.time() > duty->due ? "OVERDUE" : "DUE IN " + wait(duty->due - d.sim.time()), 1000, 114, 30, duty->done >= 0 ? kGood : d.sim.time() > duty->due ? kWarm : kDim, 1);
    else d.button({856, 108, 156, 42}, "FROM THE TOP", [this](Sim& sm) { if (book_ >= 0) { Running& r = books_[size_t(book_)]; r.step = 0; r.done.assign(r.done.size(), 0); r.since = r.opened = sm.time(); } }, kDim, kKey, 24);

    constexpr float kTop = 158, kEnd = 636, kText = 30, kWideText = 760;
    const bool typing = entry_.field() == Entry::Reading;
    // One step, drawn or only measured
    auto step = [&](int i, float y, bool draw) {
        const Step& s = list.steps[size_t(i)];
        const bool here = i == b.step, done = duty ? duty->ticks[size_t(i)] >= 0 : i < int(b.done.size()) && b.done[size_t(i)];
        const Color ink = here ? kInk : done ? kDim : ColorLerp(kDim, kInk, 0.35f);
        float py = y + 8 + d.hud.paragraph(s.text, d.x + 74, d.y + y + 6, kText, kWideText, draw ? ink : BLANK, true) + 6;
        auto outcome = [&](const std::string& words, int to, char mark) {
            const std::string where = to == i + 1 ? "next" : (to < i ? "back to " : "go to ") + std::to_string(to + 1);
            const float tall = d.hud.paragraph(words, 0, 0, 27, 560, BLANK, true) + 10;
            if (draw) {
                const Rectangle r{88, py, 746, tall};
                const bool taken = !duty && i < int(b.done.size()) && b.done[size_t(i)] == mark;
                if (here) { d.fill(r, kKey); d.frame(r, d.hovered(r) ? kInk : ColorLerp(kKey, kInk, 0.3f), 3); }
                d.hud.paragraph(words, d.x + 102, d.y + py + 4, 27, 560, here ? kInk : taken ? kGood : kDim, true);
                d.text(where, 822, py + 5, 26, here ? kCyan : kDim, 1);
                if (here) d.touch(r, [this, to, mark](Sim& sm) { if (book_ >= 0) { books_[size_t(book_)].done[size_t(books_[size_t(book_)].step)] = mark; go(sm, to); } }, "That is what the gauges show");
            }
            py += tall + 5;
        };
        switch (s.kind) {
            case Step::Decide:
                if (const double left = b.since + s.wait - d.sim.time(); here && s.wait > 0 && left > 0) {
                    if (draw) { d.bar({88, py + 4, 746, 20}, 1 - left / s.wait, {24, 74, 96, 255}); d.text(print("%.0f s", std::ceil(left)), 461, py + 1, 22, kInk, 0.5f); }
                    py += 30;
                }
                outcome(s.ifYes, s.yes, 1);
                outcome(s.ifNo, s.no, 2);
                break;
            case Step::Flip:
                if (here || done) { if (draw) d.text(std::string("Now ") + (d.p.isOn(s.flip) ? info(s.flip).on : info(s.flip).off), 88, py - 4, 26, d.p.isOn(s.flip) == s.on ? kGood : kWarm); py += 28; }
                break;
            case Step::Test: {
                const CheckState& k = d.p.check(s.test);
                const bool fresh = k.done && k.ends >= b.opened;
                if (k.running) { if (draw) { d.bar({88, py + 2, 746, 20}, (d.sim.time() - k.started) / std::max(1.0, k.ends - k.started), {24, 74, 96, 255}); d.text(print("Running, %.0f s left", std::max(0.0, k.ends - d.sim.time())), 461, py - 1, 22, kInk, 0.5f); } py += 28; }
                else if (fresh && !k.result.empty()) py += d.hud.paragraph(k.result, d.x + 88, d.y + py - 2, 27, 740, draw ? kCyan : BLANK, true) + 4;
                if (!duty && here && fresh && !k.running) outcome("Done", s.yes, 1);
                break;
            }
            case Step::Log: {
                const ReadInfo& q = info(s.read);
                const Note* last = nullptr;
                for (const Note& m : d.sim.notes()) if (m.read == s.read) last = &m;
                const bool today = duty && last && last->time >= duty->opens, active = typing && entry_.reading() == s.read;
                if (draw) {
                    const Rectangle r{88, py, 190, 44};
                    d.fill(r, kKey);
                    d.frame(r, active ? kCyan : d.hovered(r) ? kInk : kLine, active ? 5.0f : 3.0f);
                    d.text(active ? entry_.typed(Entry::Reading) + "_" : today ? number(last->value, q.digits) : "", 268, py + 4, 34, today && last->odd ? kWarm : kInk, 1);
                    if (duty && duty->open()) d.touch(r, [this, rd = s.read](Sim&) { entry_.begin(Entry::Reading, rd); }, "Type in what the gauge says", kNoteTag);
                    d.text(q.unit, 290, py + 9, 26, kDim, 0, false);
                    d.text(number(s.low, q.digits > 1 ? 1 : q.digits) + " to " + number(s.high, q.digits > 1 ? 1 : q.digits), 400, py + 9, 26, kDim, 0, false);
                    if (today && last->odd) d.text("Control reads something else", 834, py + 9, 26, kWarm, 1);
                    else {      // the round before
                        const Note* old = nullptr;
                        for (const Note& m : d.sim.notes()) if (m.read == s.read && !m.odd && (!duty || m.time < duty->opens)) old = &m;
                        if (old) d.text("Last " + number(old->value, q.digits) + " at " + clockText(d.sim.clock(old->time)).substr(1, 5), 834, py + 9, 26, kDim, 1, false);
                    }
                }
                py += 50;
                break;
            }
            default: break;
        }
        if (draw) {
            const Rectangle box{12, y + 4, 48, 40};
            d.fill(box, here ? kCyan : kKey);
            d.frame(box, d.hovered(box) ? kInk : kLine, 3);
            if (done && !here) { d.line(22, y + 24, 32, y + 35, kGood, 5); d.line(31, y + 35, 50, y + 12, kGood, 5); }
            else d.text(std::to_string(i + 1), 36, y + 7, 30, here ? kNight : kDim, 0.5f);
            if (!duty) d.touch(box, [this, i](Sim& sm) { if (book_ >= 0) go(sm, i); }, "Go to this step");
            const Sheet where = s.kind == Step::Load || s.kind == Step::Turn || s.kind == Step::Enable ? Sheet::Burn : Sheet(int(s.page));
            if (s.kind != Step::End || s.page != Page::Alarms)
                d.button({856, y + 4, 156, 40}, salvus::name(where), [this, k = d.display, h = d.half, where](Sim& sm) { beside(k, h, where); if (int(where) < int(Page::Count)) sm.look(Page(int(where)), Who::You); }, here ? kInk : kDim, kKey, 24, std::string("Show ") + salvus::name(where) + " next to this");
        }
        return py + 8 - y;
    };
    std::vector<float> tall;
    float before = 0, all = 0;
    for (int i = 0; i < n; ++i) { tall.push_back(step(i, 0, false)); if (i < b.step) before += tall.back(); all += tall.back(); }
    const float back = b.step > 0 ? std::min(tall[size_t(b.step - 1)], 130.0f) : 0;
    const float from = clamp(before - back, 0, std::max(0.0f, all - (kEnd - kTop)));
    BeginScissorMode(int(d.x), int(d.y + kTop), int(kWide), int(kEnd - kTop));
    float y = kTop - from;
    const size_t hits = screens_[size_t(d.display)].hits.size();
    for (int i = 0; i < n; ++i) { if (y + tall[size_t(i)] > kTop && y < kEnd) step(i, y, true); y += tall[size_t(i)]; }
    // What has scrolled away cannot be touched
    std::vector<Hit>& h = screens_[size_t(d.display)].hits;
    for (size_t i = h.size(); i-- > hits;) if (h[i].area.y < d.y + kTop - 20 || h[i].area.y + h[i].area.height > d.y + kEnd + 20) h.erase(h.begin() + long(i));
    BeginScissorMode(int(d.x), int(d.y), int(kWide), int(kHalf));
    if (typing) d.keypad({560, 236, 452, 396}, info(entry_.reading()).label, entry_.typed(Entry::Reading), info(entry_.reading()).unit);
}

// What is due and when, what comes later, and every go that was asked for
void Cockpit::timeline(Drawing& d) {
    const double t = d.sim.time();
    if (!d.sim.station()) { d.text("NO TIMELINE FOR THIS FLIGHT", 512, 300, 44, kDim, 0.5f); return; }
    const std::vector<Duty>& all = d.sim.duties();
    std::vector<const Duty*> done, open;
    for (const Duty& q : all) if (q.open()) open.push_back(&q); else if (q.mark(t) != Duty::Mark::None) done.push_back(&q);
    std::sort(open.begin(), open.end(), [](const Duty* a, const Duty* b) { return a->due < b->due; });
    std::sort(done.begin(), done.end(), [](const Duty* a, const Duty* b) { return a->ended < b->ended; });
    auto at = [&](double when) { return clockText(d.sim.clock(when)).substr(2, 5); };
    d.text("DONE", 24, 64, 24, kDim, 0, false);
    float py = 90;
    for (size_t i = done.size() > 4 ? done.size() - 4 : 0; i < done.size(); ++i, py += 32) {
        const Duty& q = *done[i];
        const Duty::Mark m = q.mark(t);
        d.text(at(q.ended), 24, py, 27, kDim, 0, false);
        d.text(q.title, 112, py, 27, kDim, 0, false);
        d.text(m == Duty::Mark::OnTime ? "ON TIME" : m == Duty::Mark::Late ? "LATE" : "MISSED", 632, py, 27, m == Duty::Mark::OnTime ? kGood : m == Duty::Mark::Late ? kWarm : kBad, 1);
    }
    py = 226;
    d.line(12, py - 4, 640, py - 4, kCyan, 4);
    d.text("DUE NOW", 24, py + 2, 24, kCyan);
    d.text(at(t), 632, py + 2, 24, kCyan, 1);
    py += 30;
    if (open.empty()) { d.text("Nothing. Look out of the window.", 24, py + 8, 30, kDim, 0, false); py += 52; }
    for (size_t i = 0; i < std::min<size_t>(open.size(), 4); ++i, py += 54) {
        const Duty& q = *open[i];
        const Rectangle r{12, py, 628, 48};
        const bool late = t > q.due;
        d.fill(r, kKey);
        d.frame(r, d.hovered(r) ? kInk : late ? kWarm : kLine, 3);
        d.text(q.title, 24, py + 7, 32, kInk);
        d.text(late ? "OVERDUE" : "IN " + wait(q.due - t), 632, py + 8, 30, late ? kWarm : q.due - t < 300 ? kInk : kDim, 1);
        d.touch(r, [this, id = q.id, k = d.display, h = d.half](Sim&) { work(id); beside(k, h, Sheet::Checklist); }, "Open its procedure");
    }
    d.line(12, py + 4, 640, py + 4, kLine, 2);
    d.text("LATER", 24, py + 10, 24, kDim, 0, false);
    py += 38;
    for (const Autopilot::Later& l : d.pilot.outlook(d.sim)) {
        if (py > 604) break;
        d.text(at(l.time), 24, py, 27, kDim, 0, false);
        d.text(l.title, 112, py, 27, ColorLerp(kDim, kInk, 0.4f), 0, false);
        d.text(l.time - t < 5400 ? print("in %.0f min", std::ceil((l.time - t) / 60)) : print("in %.1f h", (l.time - t) / 3600), 632, py, 27, kDim, 1, false);
        py += 33;
    }
    // Every go that was asked for, the last ones
    d.line(656, 64, 656, 632, kLine, 2);
    d.text("GO FROM CONTROL", 672, 64, 26, kCyan);
    static const char* const gates[] = {"LEAVE ORBIT", "APPROACH", "INSIDE 200 M", "DOCKING", "OPEN HATCH", "UNDOCK", "DEORBIT"};
    const std::vector<Poll>& polls = d.pilot.polls();
    if (polls.empty()) d.text("Nothing asked yet", 672, 98, 27, kDim, 0, false);
    py = 98;
    for (size_t i = polls.size() > 6 ? polls.size() - 6 : 0; i < polls.size(); ++i, py += 34) {
        const Poll& q = polls[i];
        d.text(gates[size_t(q.gate) % std::size(gates)], 672, py, 28, kInk, 0, false);
        d.text(q.answered < 0 ? "WAITING" : q.go ? "GO" : "NO GO", 1008, py, 30, q.answered < 0 ? kWarm : q.go ? kGood : kBad, 1);
    }
    if (!polls.empty() && polls.back().answered >= 0 && !polls.back().go) d.hud.paragraph(polls.back().reason, d.x + 672, d.y + py + 2, 25, 336, kWarm);
    d.text("WRITTEN DOWN", 672, 372, 26, kCyan);
    const std::vector<Note>& notes = d.sim.notes();
    py = 406;
    for (size_t i = notes.size() > 7 ? notes.size() - 7 : 0; i < notes.size(); ++i, py += 32) {
        const Note& m = notes[i];
        d.text(at(m.time), 672, py, 25, kDim, 0, false);
        const std::string value = number(m.value, info(m.read).digits) + " " + info(m.read).unit;
        d.text(value, 1008, py, 27, m.odd ? kWarm : kInk, 1);
        const float room = 1008 - d.wideOf(value, 27) - 12 - 744, wide = d.wideOf(info(m.read).label, 24);
        d.text(info(m.read).label, 744, py + 1, std::min(24.0f, 24 * room / wide), kDim, 0, false);
    }
}

// The list of pages, over the page that was there
void Cockpit::pages(Drawing& d) {
    d.fill({0, 0, kWide, kHalf}, kBack);
    for (int i = 0; i < kSheets; ++i) {
        const Sheet s = kPageKeyOrder[size_t(i)];
        const Rectangle r{12 + float(i % 4) * 252, 66 + float(i / 4) * 114, 244, 106};
        const bool here = screens_[size_t(d.display)].sheet[d.half] == s;
        Color ink = kInk;
        for (const Alert& a : d.p.alarms()) if (a.active && int(a.page) == int(s)) { ink = levelColor(a.level); break; }
        d.button(r, name(s), [this, k = d.display, h = d.half, s](Sim& sm) { open(k, h, s); if (int(s) < int(Page::Count)) sm.look(Page(int(s)), Who::You); }, here ? kNight : ink, here ? kCyan : kKey, 38);
    }
}

// ---- Keeping up with the flight -----------------------------------------------------------------------------

void Cockpit::load() {
    // The map: the same land and sea that go by outside
    const Globe globe;
    Image img = GenImageColor(720, 360, BLACK);
    for (int y = 0; y < img.height; ++y) for (int x = 0; x < img.width; ++x) {
        const Vec3 at = globe.out((0.5 - (y + 0.5) / img.height) * kPi, ((x + 0.5) / img.width - 0.5) * 2 * kPi) * planet::kRadius - Vec3{0, planet::kRadius, 0};
        ImageDrawPixel(&img, x, y, planet::isWater(at) ? Color{7, 20, 33, 255} : Color{34, 58, 56, 255});
    }
    map_ = LoadTextureFromImage(img);
    SetTextureFilter(map_, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
    reset();
}

void Cockpit::reset() {
    const Sheet first[kDisplays][2] = {{Sheet::Cabin, Sheet::Radio}, {Sheet::Flight, Sheet::Timeline}, {Sheet::Engines, Sheet::Checklist}, {Sheet::Orbit, Sheet::Tanks}, {Sheet::Power, Sheet::Cooling}};
    for (int i = 0; i < kDisplays; ++i) { screens_[size_t(i)] = {}; for (int k = 0; k < 2; ++k) screens_[size_t(i)].sheet[k] = first[i][k]; }
    over_ = {};
    clock_ = 0; drawn_ = -1; liftoff_ = -1;
    armed_ = -1; armedAt_ = -10;
    cover_.assign(kKnobs.size(), 0); pressed_.assign(kKnobs.size(), 100);
    touched_.fill(-100); held_.fill(-100);
    books_.clear(); book_ = -1;
    entry_.reset(); workedAt_ = -10;
    seen_ = 0; alertsSeen_ = 0;
    past_.clear(); track_.clear();
    stepAsked = escapeAsked = false;
}

bool Cockpit::lit(const Panel& p, int display) const {
    const bool battery = p.isOn(Switch::CapsuleBattery) && p.reading(Read::Battery).value > 0;
    return p.powered(display < 3 ? 0 : 1) || (display == 2 && battery) || !p.ship();
}

void Cockpit::beside(int display, int half, Sheet s) {
    for (int i : {1, 2}) for (int h = 0; h < 2; ++h) if (display <= 2 && screens_[size_t(i)].sheet[h] == s && screens_[size_t(i)].lit) { screens_[size_t(i)].pointed[h] = clock_; return; }
    open(display, 1 - half, s);
}

void Cockpit::open(int display, int half, Sheet s) {
    Display& d = screens_[size_t(display)];
    d.sheet[half] = s;
    d.active = half;
    d.menu = -1;
}

Cockpit::Running* Cockpit::running(AlarmId id) {
    for (Running& r : books_) if (!r.duty && r.id == id) return &r;
    return nullptr;
}

const Checklist& Cockpit::listOf(const Sim& sim, const Running& r) { return r.duty ? routine(sim.duties()[size_t(r.duty - 1)].work) : checklist(r.id); }

void Cockpit::read(AlarmId id) {
    if (!running(id)) { Running r; r.id = id; r.done.assign(checklist(id).steps.size(), 0); r.since = r.opened = now_; books_.push_back(r); }
    book_ = int(running(id) - books_.data());
}
void Cockpit::work(int duty) {
    if (entry_.field() == Entry::Reading) entry_.leave();
    for (size_t i = 0; i < books_.size(); ++i) if (books_[i].duty == duty) { book_ = int(i); return; }
    Running r;
    r.duty = duty;
    r.since = r.opened = now_;
    books_.push_back(r);
    book_ = int(books_.size()) - 1;
}

void Cockpit::go(const Sim& sim, int next) {
    if (book_ < 0 || books_[size_t(book_)].duty) return;
    Running& r = books_[size_t(book_)];
    const int n = int(checklist(r.id).steps.size());
    if (!r.done[size_t(r.step)] && next > r.step) r.done[size_t(r.step)] = 1;
    r.step = std::clamp(next, 0, n - 1);
    r.done[size_t(r.step)] = 0;
    r.since = sim.time();
}

void Cockpit::key(Sim& sim, char k) {
    if (!entry_.typing()) return;
    if (k == 'E') { entry_.leave(); return; }
    if (k != '\n') { entry_.key(k); workedAt_ = -10; return; }
    if (entry_.field() == Entry::Reading) {
        if (entry_.filled(Entry::Reading)) sim.note(entry_.reading(), entry_.value(Entry::Reading), Who::You);
        const Read done = entry_.reading();
        entry_.leave();
        // On to the next line, if that is a number too
        if (book_ >= 0 && books_[size_t(book_)].duty) {
            const std::vector<Step>& steps = listOf(sim, books_[size_t(book_)]).steps;
            for (size_t i = 0; i + 1 < steps.size(); ++i) if (steps[i].kind == Step::Log && steps[i].read == done && steps[i + 1].kind == Step::Log) entry_.begin(Entry::Reading, steps[i + 1].read);
        }
    } else entry_.next();
}

// Somebody did something: mark the switch, open the page they opened, tick off the step
void Cockpit::follow(const Sim& sim, const Action& a) {
    if (a.what == Action::Flipped) {
        touched_[size_t(a.flip)] = clock_;
        toucher_[size_t(a.flip)] = a.who;
        for (size_t i = 0; i < kKnobs.size(); ++i) if (kKnobs[i].does == KnobInfo::Flips && kKnobs[i].flips == a.flip) { pressed_[i] = 0; if (kKnobs[i].guarded) cover_[i] = std::max(cover_[i], 0.02f); }
    }
    if (a.who == Who::You) return;
    if (a.what == Action::Looked) {
        const Sheet s = Sheet(int(a.page));
        for (int i : {2, 1, 3, 0, 4}) for (int h = 0; h < 2; ++h) if (screens_[size_t(i)].sheet[h] == s) { screens_[size_t(i)].since[h] = clock_; return; }
        screens_[2].sheet[0] = s;
        screens_[2].since[0] = clock_;
    }
    // Did this belong to a checklist? Then it has moved on to there.
    if (a.what == Action::Flipped || a.what == Action::Tested) for (const Alert& al : sim.panel().alarms()) {
        const Checklist& list = checklist(al.id);
        const Running* r = running(al.id);
        for (size_t k = r ? size_t(r->step) : 0; k < list.steps.size(); ++k) {
            const Step& s = list.steps[k];
            const bool match = a.what == Action::Flipped ? s.kind == Step::Flip && s.flip == a.flip && s.on == a.on : s.kind == Step::Test && s.test == a.test;
            if (!match) continue;
            read(al.id);
            Running& b = books_[size_t(book_)];
            b.step = int(k);
            if (a.what == Action::Flipped) go(sim, s.yes);
            return;
        }
    }
    // Or to the timeline?
    if (a.what != Action::Looked) for (const Duty& q : sim.duties()) {
        if (!q.open() && sim.time() - q.ended > 1) continue;
        for (const Step& s : routine(q.work).steps) {
            const bool match = (a.what == Action::Flipped && s.kind == Step::Flip && s.flip == a.flip) || (a.what == Action::Tested && s.kind == Step::Test && s.test == a.test) ||
                               (a.what == Action::Noted && s.kind == Step::Log && !sim.notes().empty() && s.read == sim.notes().back().read) || (a.what >= Action::Loaded && q.work == Work::Burn);
            if (match) { work(q.id); return; }
        }
    }
}

Cockpit::Place Cockpit::show(int display, int half, Sheet s) {
    if (screens_[size_t(display)].sheet[half] == s) return {};
    open(display, half, s);
    screens_[size_t(display)].since[half] = clock_;
    const Mount& m = kDisplayAt[size_t(display)];
    for (int k = 0; k < kSheets; ++k) if (kPageKeyOrder[size_t(k)] == s) return {true, false, m.out((k - (kSheets - 1) / 2.0) * kKeyPitch, kKeyY, 0.016), m.rot.rotate({0, 0, 1})};
    return {};
}

Cockpit::Place Cockpit::placeOf(const Action& a) const {
    auto onKnob = [](const KnobInfo& k) { return Place{true, k.kind == KnobInfo::Handle, k.mount.out(0, 0, 0.02), k.mount.rot.rotate({0, 0, 1})}; };
    auto onGlass = [](int i, double x, double y) { const Mount& m = kDisplayAt[size_t(i)]; return Place{true, false, m.out((x / kDisplayPxW * 2 - 1) * kDisplayW, (1 - y / kDisplayPxH * 2) * kDisplayH, 0.003), m.rot.rotate({0, 0, 1})}; };
    for (const KnobInfo& k : kKnobs) {
        if (a.what == Action::Flipped && k.does == KnobInfo::Flips && k.flips == a.flip) return onKnob(k);
        if (a.what == Action::Acknowledged && k.does == KnobInfo::Acknowledges) return onKnob(k);
        if (a.what == Action::Silenced && k.does == KnobInfo::Silences) return onKnob(k);
    }
    if (a.what >= Action::Noted) {
        const int tag = a.what == Action::Noted ? kNoteTag : a.what == Action::Loaded ? kLoadTag : a.what == Action::Turned ? kTurnTag : a.what == Action::Enabled ? kEnableTag : kStopTag;
        for (int i : {2, 1, 3, 0, 4}) for (const Hit& h : screens_[size_t(i)].hits) if (h.tag == tag) return onGlass(i, h.area.x + h.area.width / 2, h.area.y + h.area.height / 2);
        if (a.what != Action::Noted) for (int i : {2, 1, 3, 0, 4}) for (int h = 0; h < 2; ++h) if (screens_[size_t(i)].sheet[h] == Sheet::Burn) return onGlass(i, 200, (h + 0.8) * kHalf);
        return onGlass(1, kDisplayPxW * 0.7, 1.6 * kHalf);
    }
    // No lever for it: a button on a display
    const Sheet page = Sheet(int(a.what == Action::Tested ? info(a.test).page : a.what == Action::Flipped ? info(a.flip).page : a.page));
    const int tag = a.what == Action::Tested ? Drawing::tagOf(a.test) : a.what == Action::Flipped ? Drawing::tagOf(a.flip) : -1;
    if (tag >= 0) for (int i = 0; i < kDisplays; ++i) for (const Hit& h : screens_[size_t(i)].hits) if (h.tag == tag) return onGlass(i, h.area.x + h.area.width / 2, h.area.y + h.area.height / 2);
    for (int i : {2, 1, 3, 0, 4}) for (int h = 0; h < 2; ++h) if (screens_[size_t(i)].sheet[h] == page) {
        if (a.what != Action::Looked) return onGlass(i, kDisplayPxW * 0.7, (h + 0.6) * kHalf);
        for (int k = 0; k < kSheets; ++k) if (kPageKeyOrder[size_t(k)] == page) {        // the key under the display that opens it
            const Mount& m = kDisplayAt[size_t(i)];
            return {true, false, m.out((k - (kSheets - 1) / 2.0) * kKeyPitch, kKeyY, 0.016), m.rot.rotate({0, 0, 1})};
        }
    }
    return {};
}

void Cockpit::hold(Switch s, double seconds) {
    held_[size_t(s)] = clock_ + seconds;
    for (size_t i = 0; i < kKnobs.size(); ++i) if (kKnobs[i].does == KnobInfo::Flips && kKnobs[i].flips == s) pressed_[i] = -float(seconds);
}

void Cockpit::update(const Sim& sim, double dt, bool watching) {
    clock_ += dt;
    now_ = sim.time();
    const Panel& p = sim.panel();
    if (liftoff_ < 0) for (const Event& e : sim.events()) if (e.type == EventType::Liftoff && !e.secret) { liftoff_ = e.time; break; }
    for (; seen_ < p.log().size(); ++seen_) follow(sim, p.log()[seen_]);
    // The first alarm opens its own checklist. Later ones wait, so that nothing is pulled away under a finger.
    if (book_ < 0 || (watching && p.alarms().size() > alertsSeen_)) {
        const Alert* worst = nullptr;
        for (const Alert& a : p.alarms()) if (a.active && (!worst || a.level < worst->level)) worst = &a;
        if (worst) read(worst->id);
    }
    if (book_ < 0) for (const Duty& q : sim.duties()) if (q.open()) { work(q.id); break; }         // nothing else on the page: what is due
    // A switch that a step asks for ticks the step off, wherever it was thrown
    if (book_ >= 0 && !books_[size_t(book_)].duty) {
        const Running& r = books_[size_t(book_)];
        const Step& s = listOf(sim, r).steps[size_t(r.step)];
        if (!watching && s.kind == Step::Flip && p.isOn(s.flip) == s.on && sim.time() - r.since > 0.8) go(sim, s.yes);
    }
    if (book_ >= 0 && books_[size_t(book_)].duty && !sim.duties()[size_t(books_[size_t(book_)].duty - 1)].open() && watching) book_ = -1;
    alertsSeen_ = p.alarms().size();
    for (int i = 0; i < kDisplays; ++i) {
        Display& d = screens_[size_t(i)];
        const bool on = lit(p, i);
        if (on && !d.lit) d.booted = clock_;
        d.lit = on;
    }
    for (size_t i = 0; i < kKnobs.size(); ++i) {
        pressed_[i] += float(dt);
        const bool wanted = kKnobs[i].guarded && ((sure(kKnobs[i].flips)) || pressed_[i] < 1.2f);
        cover_[i] += ((wanted ? 1.0f : 0.0f) - cover_[i]) * float(1 - std::exp(-dt * 11));
    }
    if (const Station* s = sim.station(); s && sim.crewBody() && (track_.empty() || sim.time() - track_.back().time >= 30 || sim.time() < track_.back().time)) {
        if (!track_.empty() && sim.time() < track_.back().time) track_.clear();
        const auto [ahead, above] = fromStation(sim.crewBody()->pos, s->pos, s->vel);
        track_.push_back({sim.time(), ahead, above});
        if (track_.size() > 1200) track_.pop_front();
    }
    if (past_.empty() || sim.time() - past_.back().time >= 2 || sim.time() < past_.back().time) {
        if (!past_.empty() && sim.time() < past_.back().time) past_.clear();
        Past q;
        q.time = float(sim.time());
        for (size_t i = 0; i < size_t(Read::Count); ++i) q.value[i] = float(p.reading(Read(i)).value);
        past_.push_back(q);
        while (!past_.empty() && sim.time() - past_.front().time > kSpan) past_.pop_front();
    }
}

// ---- Touching things ---------------------------------------------------------------------------------------------

Cockpit::Spot Cockpit::aim(Vec3 from, Vec3 way) const {
    Spot best;
    double nearest = 1e9;
    for (int i = 0; i < kDisplays; ++i) {
        const Mount& m = kDisplayAt[size_t(i)];
        const Vec3 o = m.rot.unrotate(from - m.at), d = m.rot.unrotate(way);
        if (d.z > -1e-6) continue;
        const double t = -o.z / d.z, x = o.x + d.x * t, y = o.y + d.y * t;
        if (t > nearest || t < 0) continue;
        if (std::abs(x) < kDisplayW && std::abs(y) < kDisplayH) {
            nearest = t;
            best = {Spot::Glass, i, 0, {float((x / kDisplayW + 1) / 2 * kDisplayPxW), float((1 - y / kDisplayH) / 2 * kDisplayPxH)}, from + way * t};
        } else if (std::abs(y - kKeyY) < kKeyH + 0.004 && std::abs(x) < kDisplayW) {
            const int k = int(std::floor(x / kKeyPitch + kSheets / 2.0));
            if (k >= 0 && k < kSheets) { nearest = t; best = {Spot::Key, i, k, {}, from + way * t}; }
        }
    }
    for (size_t i = 0; i < kKnobs.size(); ++i) {
        const Mount& m = kKnobs[i].mount;
        const bool handle = kKnobs[i].kind == KnobInfo::Handle;
        const Vec3 at = m.out(0, handle ? 0 : -0.002, handle ? 0.030 : 0.010);
        const double t = dot(at - from, way);
        const Vec3 off = m.rot.unrotate(from + way * t - at);
        if (t > 0 && t < nearest + 0.03 && std::abs(off.x) < (handle ? 0.055 : 0.022) && std::abs(off.y) < (handle ? 0.030 : 0.022)) { nearest = t; best = {Spot::Knob, int(i), 0, {}, at}; }
    }
    return best;
}

void Cockpit::flip(Sim& sim, Switch s) {
    const SwitchInfo& i = info(s);
    if (i.once && sim.panel().isOn(s)) return;
    if ((i.guarded || i.once) && !sure(s)) { armed_ = int(s); armedAt_ = clock_; return; }
    armed_ = -1;
    sim.press(s, i.once || !sim.panel().isOn(s), Who::You);
}

bool Cockpit::click(Sim& sim, const Spot& s) {
    if (s.kind == Spot::Glass) {
        Display& d = screens_[size_t(s.index)];
        if (!d.lit) return false;
        d.active = s.at.y >= kHalf;
        for (size_t i = d.hits.size(); i-- > 0;) if (CheckCollisionPointRec(s.at, d.hits[i].area)) {
            const auto go = d.hits[i].go;       // a copy: it may open another page
            go(sim);
            drawn_ = -1;
            return true;
        }
        return false;
    }
    if (s.kind == Spot::Key) {
        const Sheet page = kPageKeyOrder[size_t(s.key)];
        open(s.index, screens_[size_t(s.index)].active, page);
        if (int(page) < int(Page::Count)) sim.look(Page(int(page)), Who::You);
        return true;
    }
    if (s.kind == Spot::Knob) {
        const KnobInfo& k = kKnobs[size_t(s.index)];
        pressed_[size_t(s.index)] = 0;
        switch (k.does) {
            case KnobInfo::Acknowledges: sim.acknowledge(Who::You); break;
            case KnobInfo::Silences: sim.silence(Who::You); break;
            case KnobInfo::Lamps: brightLamps = !brightLamps; break;
            case KnobInfo::Flips: if (k.guarded && !sure(k.flips)) pressed_[size_t(s.index)] = 100; flip(sim, k.flips); break;
        }
        return true;
    }
    return false;
}

std::string Cockpit::hint(const Sim& sim, const Spot& s) const {
    if (s.kind == Spot::Glass) {
        const Display& d = screens_[size_t(s.index)];
        if (!d.lit) return "No power";
        for (size_t i = d.hits.size(); i-- > 0;) if (CheckCollisionPointRec(s.at, d.hits[i].area)) return d.hits[i].hint;
    }
    if (s.kind == Spot::Key) return std::string("Page: ") + name(kPageKeyOrder[size_t(s.key)]);
    if (s.kind == Spot::Knob) {
        const KnobInfo& k = kKnobs[size_t(s.index)];
        if (k.does != KnobInfo::Flips) return k.about();
        const SwitchInfo& i = info(k.flips);
        const bool on = sim.panel().isOn(k.flips);
        std::string h = std::string(i.label) + ": " + (on ? i.on : i.off);
        if (i.once && on) return h;
        if (sure(k.flips)) return h + ". Press again to do it";
        return k.guarded || i.once ? h + (k.kind == KnobInfo::Handle ? ". Press twice to pull" : ". Lift the cover") : h;
    }
    return "";
}

void Cockpit::dress(Room& room, const Sim& sim) const {
    const Panel& p = sim.panel();
    const bool flash = std::fmod(clock_, 0.8) < 0.45;
    bool fresh = false;
    room.lamps.fill({});
    for (auto a = p.alarms().rbegin(); a != p.alarms().rend(); ++a) {
        if (!a->active) continue;
        fresh |= !a->acknowledged && a->level != Level::Advisory;
        Room::LampState& l = room.lamps[size_t(lampOf(*a))];
        const float glow = !a->acknowledged && !flash ? 0.10f : 0.85f;
        if (l.glow == 0 || a->level <= l.level) l = {glow, a->level};
    }
    for (size_t i = 0; i < kKnobs.size(); ++i) {
        const KnobInfo& k = kKnobs[i];
        Room::KnobState& s = room.knobs[i];
        const float down = pressed_[i] >= 0 && pressed_[i] < 0.35f ? 1.0f : 0.0f;
        s.cover = cover_[i];
        s.glow = 0;
        if (k.does == KnobInfo::Flips) {
            const bool on = p.isOn(k.flips) != (clock_ < held_[size_t(k.flips)]);
            const float to = k.kind == KnobInfo::Button ? std::max(down, on ? 0.6f : 0.0f) : on ? 1.0f : 0.0f;
            s.thrown += (to - s.thrown) * 0.35f;
            if (k.kind == KnobInfo::Button) s.glow = on ? 0.30f : 0.02f;
            if (k.kind == KnobInfo::Handle) s.glow = sure(k.flips) ? 0.5f : 0;
        } else if (k.does == KnobInfo::Lamps) s.thrown += ((brightLamps ? 1.0f : 0.0f) - s.thrown) * 0.35f;
        else {
            s.thrown = down;
            if (k.does == KnobInfo::Acknowledges) s.glow = fresh ? flash ? 1.0f : 0.05f : 0.0f;
            else s.glow = p.ringing() ? 0.35f : 0.0f;
        }
        if (over_.kind == Spot::Knob && over_.index == int(i)) s.glow = std::max(s.glow, 0.22f);
    }
}

bool Cockpit::wantsFeed(const Sim& sim) const {
    for (int i = 0; i < kDisplays; ++i) {
        const Display& d = screens_[size_t(i)];
        if (!d.lit) continue;
        for (int h = 0; h < 2; ++h) if (d.menu != h && (d.sheet[h] == Sheet::Cameras || d.sheet[h] == Sheet::Docking || (d.sheet[h] == Sheet::Shield && sim.panel().check(Check::Shield).running))) return true;
    }
    return false;
}
bool Cockpit::showsDocking() const {
    for (const Display& d : screens_) if (d.lit) for (int h = 0; h < 2; ++h) if (d.menu != h && d.sheet[h] == Sheet::Docking) return true;
    return false;
}
// Through the middle of the docking port, straight ahead
bool Cockpit::dockingView(const Sim& sim, double blend, View& v) {
    const Body* b = sim.crewBody();
    if (!b || !b->has(ModuleKind::Capsule)) return false;
    const Pose p = Scene::poseOf(sim, *b, blend);
    v = {};
    v.pos = p.pos + p.rot.rotate({0, b->totalLength() - b->cg + 0.05, 0});
    v.forward = p.rot.rotate({0, 1, 0});
    v.up = p.rot.rotate({0, 0, -1});                 // the belly is down
    v.fov = kPortFov;
    v.lamp = sim.panel().isOn(Switch::DockingLights) ? 0.6 : 0;
    return true;
}
Shot Cockpit::feedShot(const Sim& sim) const { return sim.panel().check(Check::Shield).running ? Shot::Flap : feed_; }

// ---- The whole picture -----------------------------------------------------------------------------------------------

void Cockpit::draw(Hud& hud, const Sim& sim, const Autopilot& pilot, const Player::Guide* guide, Texture2D feed, Texture2D logo) {
    drawn_ = clock_;
    const Panel& p = sim.panel();
    const Alert* loud = nullptr;
    for (const Alert& a : p.alarms()) if (a.active && !a.acknowledged && (!loud || a.level < loud->level)) loud = &a;
    for (int i = 0; i < kDisplays; ++i) {
        Display& s = screens_[size_t(i)];
        s.hits.clear();
        const float x = float(i * kDisplayPxW);
        DrawRectangleRec({x, 0, kWide, float(kDisplayPxH)}, s.lit ? kBack : BLACK);
        if (!s.lit) continue;
        if (const double up = clock_ - s.booted; up < 2.6) {          // starting again after losing power
            const Rectangle src{kLogo.u * float(logo.width), kLogo.v * float(logo.height), kLogo.w * float(logo.width), kLogo.h * float(logo.height)};
            const float wide = 620, tall = wide / kLogo.aspect;
            if (up > 0.5) DrawTexturePro(logo, src, {x + (kWide - wide) / 2, 520, wide, tall}, {0, 0}, 0, kInk);
            if (up > 0.9) hud.text("RESTARTING", x + kWide / 2, 680, 40, kDim, true, 0.5f);
            if (up > 0.9) { DrawRectangleRec({x + 262, 744, 500, 12}, kKey); DrawRectangleRec({x + 262, 744, 500 * float(clamp((up - 0.9) / 1.6, 0, 1)), 12}, kCyan); }
            continue;
        }
        for (int h = 0; h < 2; ++h) {
            BeginScissorMode(int(x), int(float(h) * kHalf), int(kWide), int(kHalf));
            Drawing d{*this, hud, sim, pilot, guide, feed, i, h, x, float(h) * kHalf};
            if (s.menu == h) pages(d);
            else switch (s.sheet[h]) {
                case Sheet::Flight: flight(d); break;
                case Sheet::Alarms: alarms(d); break;
                case Sheet::Engines: engines(d); break;
                case Sheet::Tanks: tanks(d); break;
                case Sheet::Power: power(d); break;
                case Sheet::Cooling: cooling(d); break;
                case Sheet::Cabin: cabin(d); break;
                case Sheet::Thrusters: thrusters(d); break;
                case Sheet::Shield: shield(d); break;
                case Sheet::Chutes: chutes(d); break;
                case Sheet::Orbit: orbit(d); break;
                case Sheet::Checklist: book(d); break;
                case Sheet::Cameras: cameras(d); break;
                case Sheet::Docking: docking(d); break;
                case Sheet::Burn: burn(d); break;
                case Sheet::Radio: radio(d); break;
                case Sheet::Timeline: timeline(d); break;
                case Sheet::Count: break;
            }
            BeginScissorMode(int(x), int(float(h) * kHalf), int(kWide), int(kHalf));     // the pages may have changed it
            // Title: the page, the newest alarm, the time. Touch it for the list of pages.
            const Rectangle title{0, 0, kWide, kTitle};
            const bool fresh = clock_ - s.since[h] < 3;
            d.fill(title, fresh || clock_ - s.pointed[h] < 1.5 ? Color{20, 78, 104, 255} : s.active == h ? Color{26, 40, 54, 255} : Color{15, 23, 32, 255});
            d.line(0, kTitle, kWide, kTitle, d.hovered(title) ? kInk : kLine, 3);
            for (int k = 0; k < 3; ++k) d.fill({20, 18 + float(k) * 9, 28, 4}, d.hovered(title) ? kInk : kDim);
            d.text(s.menu == h ? "PAGES" : name(s.sheet[h]), 64, 6, 42, kInk);
            d.text(clockText(sim.scenario().start != StartPoint::Pad ? sim.time() : liftoff_ >= 0 ? sim.time() - liftoff_ : std::min(0.0, sim.time() - Autopilot::kLaunchTime)), 1006, 10, 36, kDim, 1);
            if (loud && h == 0) {                       // once per display is enough
                const Color col = levelColor(loud->level);
                const bool flash = std::fmod(clock_, 0.8) < 0.45;
                const Rectangle r{322, 6, 480, 44};
                d.fill(r, flash ? col : ColorLerp(kBack, col, 0.35f));
                d.text(loud->text, r.x + r.width / 2, 8, 36, flash ? kNight : col, 0.5f);
                d.touch(title, [this, i, h](Sim&) { Display& me = screens_[size_t(i)]; me.menu = me.menu == h ? -1 : h; }, "All pages");
                d.touch(r, [this, i, h, id = loud->id](Sim& sm) { sm.acknowledge(id, Who::You); read(id); open(i, h, Sheet::Checklist); }, "Seen, and open its checklist");
            } else {
                if (fresh && !loud) d.text("OPENED BY THE CREW", 562, 12, 32, kCyan, 0.5f, false);
                d.touch(title, [this, i, h](Sim&) { Display& me = screens_[size_t(i)]; me.menu = me.menu == h ? -1 : h; }, "All pages");
            }
            EndScissorMode();
        }
        DrawRectangleRec({x, kHalf - 2, kWide, 4}, {70, 88, 104, 255});
    }
}

}  // namespace salvus
