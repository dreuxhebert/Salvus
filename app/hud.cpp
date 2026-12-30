#include "hud.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include "assets.hpp"

namespace salvus {
namespace {
const Color kText{238, 241, 245, 255}, kDim{204, 212, 222, 255}, kAccent{255, 126, 44, 255}, kBad{255, 76, 60, 255}, kGood{122, 222, 160, 255};
const Color kPanel{8, 12, 18, 120};

std::string print(const char* f, double a) {
    char b[64];
    std::snprintf(b, sizeof b, f, a);
    return b;
}
// Zero at the moment the rocket leaves the pad.
double liftoffTime(const Sim& sim) {
    for (const Event& e : sim.events()) if (e.type == EventType::Liftoff) return e.time;
    return sim.scenario().start == StartPoint::Pad ? std::max(Autopilot::kLaunchTime - 1.6, sim.time()) : 0;
}
std::string clockText(double m) {
    const int s = int(std::floor(std::abs(m)));
    char b[32];
    std::snprintf(b, sizeof b, "T%c%02d:%02d:%02d", m < 0 ? '-' : '+', s / 3600, s / 60 % 60, s % 60);
    return b;
}
Color healthColor(double h) { return h > 0.75 ? kText : h > 0.4 ? kAccent : kBad; }
}  // namespace

void Hud::load() {
    using namespace assets;
    std::vector<int> letters;             // the usual ones, and the signs that numbers need
    for (int c = 32; c < 127; ++c) letters.push_back(c);
    for (int c = 161; c < 256; ++c) if (!std::strchr("\xa4\xaa\xac\xad\xb2\xb3\xb5\xb9\xba\xbc\xbd\xbe", c)) letters.push_back(c);      // the font has no picture for those
    medium_ = LoadFontFromMemory(".ttf", Rajdhani_Medium_ttf.data, Rajdhani_Medium_ttf.size, 72, letters.data(), int(letters.size()));
    bold_ = LoadFontFromMemory(".ttf", Rajdhani_Bold_ttf.data, Rajdhani_Bold_ttf.size, 110, letters.data(), int(letters.size()));
    for (Font* f : {&medium_, &bold_}) {
        GenTextureMipmaps(&f->texture);
        SetTextureFilter(f->texture, TEXTURE_FILTER_TRILINEAR);
    }
}

// White everywhere, with the shape in alpha, so it can be tinted.
Texture2D Hud::loadLogo() {
    Image grey = LoadImageFromMemory(".png", assets::logo_png.data, assets::logo_png.size);
    ImageFormat(&grey, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    Image img = GenImageColor(grey.width, grey.height, WHITE);
    ImageAlphaMask(&img, grey);
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(grey);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_8X);
    return t;
}

void Hud::text(const std::string& s, float x, float y, float size, Color c, bool bold, float align) {
    u_ = float(height) / 1080.0f;
    const Font& f = bold ? bold_ : medium_;
    const float px = size * u_, gap = px * 0.03f;
    const float w = align > 0 ? MeasureTextEx(f, s.c_str(), px, gap).x : 0;
    const Vector2 at{x - w * align, y};
    if (c.r > 120) DrawTextEx(f, s.c_str(), {at.x + 1.5f * u_, at.y + 1.5f * u_}, px, gap, Color{0, 0, 0, (unsigned char)(c.a / 2)});
    DrawTextEx(f, s.c_str(), at, px, gap, c);
}

float Hud::paragraph(const std::string& s, float x, float y, float size, float wide, Color c, bool bold, float align) {
    u_ = float(height) / 1080.0f;
    const float px = size * u_, top = y;
    const Font& f = bold ? bold_ : medium_;
    std::string line;
    auto flush = [&] {
        if (c.a > 0) text(line, x, y, size, c, bold, align);
        y += px * 1.15f;
    };
    for (size_t i = 0; i < s.size();) {
        const size_t end = std::min(s.find(' ', i), s.size());
        const std::string word = s.substr(i, end - i), longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && MeasureTextEx(f, longer.c_str(), px, px * 0.03f).x > wide) {
            flush();
            line = word;
        } else line = longer;
        i = end + 1;
    }
    flush();
    return y - top;
}

// A small diagram: tanks, engines and condition of everything still attached.
void Hud::vehicle(const Body& b, float x, float y, float h) {
    const float scale = h / 72.0f;
    float base = y;
    for (const Module& m : b.modules) {
        const float mh = float(m.length) * scale, mw = float(m.radius) * 2 * scale * 1.7f;
        const Rectangle r{x - mw / 2, base - mh, mw, mh};
        const Color line = healthColor(m.hull);
        if (m.kind == ModuleKind::Capsule) {
            const float top = mw * 0.32f;
            DrawTriangle({x - top, base - mh}, {x - mw / 2, base}, {x + mw / 2, base}, Fade(line, 0.35f));
            DrawTriangle({x - top, base - mh}, {x + mw / 2, base}, {x + top, base - mh}, Fade(line, 0.35f));
            DrawLineEx({x - top, base - mh}, {x - mw / 2, base}, 1.5f * u_, line);
            DrawLineEx({x + top, base - mh}, {x + mw / 2, base}, 1.5f * u_, line);
            DrawLineEx({x - top, base - mh}, {x + top, base - mh}, 1.5f * u_, line);
            DrawLineEx({x - mw / 2, base}, {x + mw / 2, base}, 1.5f * u_, line);
        } else {
            const float fill = float(m.prop / m.propCapacity) * (mh - 6 * u_);
            DrawRectangleRec({r.x + 3 * u_, base - 3 * u_ - fill, mw - 6 * u_, fill}, m.leak > 0 ? Fade(kAccent, 0.75f) : Fade(kText, 0.5f));
            DrawRectangleLinesEx(r, 1.5f * u_, line);
        }
        if (m.fire > 0.02) DrawRectangleRec({r.x, base - mh * 0.25f, mw, mh * 0.25f}, Fade(kBad, 0.5f + 0.4f * float(std::sin(GetTime() * 14))));
        // Where the tank is holed
        if (m.leak > 0 && m.prop > 0) {
            const float hy = base - float(m.leakPoint.y) * scale, beat = 0.5f + 0.5f * float(std::sin(GetTime() * 6));
            DrawCircleV({r.x, hy}, 5 * u_, kBad);
            DrawRing({r.x, hy}, (8 + 5 * beat) * u_, (10 + 5 * beat) * u_, 0, 360, 24, Fade(kBad, 1 - beat * 0.8f));
        }
        base -= mh + 2 * u_;
    }
    // Engines seen from below
    const Module& m = b.modules[0];
    const float cy = y + 34 * u_, s = m.kind == ModuleKind::Capsule ? 7.5f * u_ : 7.0f * u_;
    for (const Engine& e : m.engines) {
        const Vector2 at{x + float(e.pos.x) * s, cy + float(e.pos.z) * s};
        const float r = (e.group == EngineGroup::Main ? 5.0f : 3.0f) * u_;
        if (!e.usable()) { DrawCircleV(at, r, Fade(kBad, 0.85f)); continue; }
        DrawCircleV(at, r, Fade(kText, 0.18f));
        if (e.throttle > 0.02) DrawCircleV(at, r * float(0.4 + 0.6 * e.throttle), e.gimbalJammed ? kAccent : kText);
        DrawRing(at, r - 1.2f * u_, r, 0, 360, 20, Fade(e.gimbalJammed ? kAccent : kText, 0.8f));
    }
}

// What is ringing on the flight deck, and which tests are running. Signs, never causes.
void Hud::alarms(const Sim& sim, float x, float y) {
    const Panel& p = sim.panel();
    const float u = u_, wide = 430 * u, row = 34 * u;
    std::vector<const Alert*> shown;
    for (const Alert& a : p.alarms()) shown.push_back(&a);
    std::stable_sort(shown.begin(), shown.end(), [](const Alert* a, const Alert* b) { return a->level < b->level; });
    const size_t more = shown.size() > 7 ? shown.size() - 7 : 0;
    if (more) shown.resize(7);
    std::vector<std::string> tests;
    for (int i = 0; i < int(Check::Count); ++i) {
        const CheckState& c = p.check(Check(i));
        if (c.running) tests.push_back(std::string(info(Check(i)).label) + print(", %.0f s", std::max(0.0, c.ends - sim.time())));
        else if (c.done && sim.time() - c.ends < 20) tests.push_back(c.result);
    }
    if (shown.empty() && tests.empty()) return;
    const bool blink = std::fmod(GetTime(), 0.8) < 0.45;
    if (!shown.empty()) {
        const float tall = 54 * u + row * float(shown.size() + (more ? 1 : 0));
        DrawRectangleRounded({x, y, wide, tall}, 0.05f, 8, Fade(Color{8, 12, 18, 255}, 0.74f));
        text("ALARMS ON BOARD", x + 20 * u, y + 12 * u, 24, kDim, true);
        float at = y + 46 * u;
        for (const Alert* a : shown) {
            const Color c = a->level <= Level::Warning ? kBad : Color{255, 196, 74, 255};
            const float k = !a->active ? 0.4f : a->acknowledged || blink ? 1.0f : 0.35f;
            DrawRectangleRec({x, at + 4 * u, 5 * u, 24 * u}, Fade(c, k));
            text(a->text, x + 20 * u, at, 27, Fade(kText, k), true);
            at += row;
        }
        if (more) text("and " + std::to_string(more) + " more", x + 20 * u, at, 24, kDim);
        y += tall + 12 * u;
    }
    for (const std::string& s : tests) {
        const float tall = paragraph(s, 0, 0, 24, wide - 40 * u, BLANK) + 18 * u;
        DrawRectangleRounded({x, y, wide, tall}, 0.1f, 8, Fade(Color{8, 12, 18, 255}, 0.6f));
        paragraph(s, x + 20 * u, y + 8 * u, 24, wide - 40 * u, kText);
        y += tall + 8 * u;
    }
}

// The booster is in trouble: what the gauges say, and which way out was picked.
void Hud::emergency(const Sim& sim, const Emergency& e, float x, float y) {
    const float u = u_, wide = 470 * u, now = float(e.active ? sim.time() : e.end);
    const float a = e.active ? 1 : float(clamp((e.end + 7 - sim.time()) / 1.0, 0, 1));
    DrawRectangleRounded({x, y, wide, 596 * u}, 0.03f, 8, Fade(Color{8, 12, 18, 255}, 0.74f * a));
    DrawRectangleRec({x, y + 18 * u, 5 * u, 34 * u}, Fade(kBad, a));
    text("BOOSTER EMERGENCY", x + 24 * u, y + 14 * u, 34, Fade(kText, a), true);
    text(print("%.0f s", std::max(0.0, double(now) - e.start)), x + wide - 24 * u, y + 14 * u, 34, Fade(kBad, a), true, 1);

    const Color bad = Fade(kBad, a), good = Fade(kGood, a), plain = Fade(kText, a), dim = Fade(kDim, a);
    float at = y + 68 * u;
    auto row = [&](const char* label, const std::string& value, Color c) {
        text(label, x + 24 * u, at, 26, dim);
        text(value, x + wide - 24 * u, at, 26, c, true, 1);
        at += 36 * u;
    };
    row("Engines working", std::to_string(e.engines) + " of " + std::to_string(e.engines + e.lost), e.lost ? bad : plain);
    row("Push against weight", print("%.2f", e.lift) + (e.lift >= 1 ? ", still climbs" : ", cannot climb"), e.lift >= 1.05 ? good : bad);
    row("Oxygen tank", !e.leak ? "holding" : e.emptyIn < 600 ? print("empty in %.0f s", e.emptyIn) : "leaking", e.leak ? bad : good);
    row("Engine bay", print("%.0f C, ", e.bayTemp - 273) + (e.fire ? "on fire" : e.purged ? "fire out" : "no fire"), e.fire ? bad : good);
    row("Air", print("%.0f kPa, ", e.air / 1000) + (e.thinAir ? "thin enough to split" : "too thick to split"), e.thinAir ? good : bad);

    at += 10 * u;
    const bool yours = flier == Flier::You;
    text(yours ? "YOUR CALL. IN WHITE: WHAT THE CREW WOULD DO" : e.choice == Plan::Judge ? "WAYS OUT, PILOT DECIDING" : "WAYS OUT", x + 24 * u, at, 22, dim, true);
    at += 32 * u;
    static const struct { Plan plan; const char* about; const char* key; } ways[] = {
        {Plan::Escape, "Crew lives, ship is lost", "Backspace"},
        {Plan::HoldThenSplit, "Saves both, if the booster lasts", "Enter, later"},
        {Plan::SplitNow, "Too heavy to steer in thick air", "Enter, twice"},
        {Plan::CarryOn, "Only if the booster can still make it", ""}};
    for (const auto& w : ways) {
        const bool on = w.plan == e.choice;
        const Rectangle r{x + 14 * u, at, wide - 28 * u, 68 * u};
        DrawRectangleRec(r, on ? Fade(WHITE, 0.95f * a) : Fade(WHITE, 0.06f * a));
        text(name(w.plan), r.x + 14 * u, at + 6 * u, 28, on ? Fade(Color{14, 15, 17, 255}, a) : plain, true);
        if (yours) text(w.key, r.x + r.width - 14 * u, at + 8 * u, 24, on ? Fade(Color{84, 88, 94, 255}, a) : Fade(kAccent, a), true, 1);
        text(w.about, r.x + 14 * u, at + 36 * u, 22, on ? Fade(Color{84, 88, 94, 255}, a) : dim);
        at += 74 * u;
    }
}

// Where the station is, how fast it comes closer, and what the crew does next.
void Hud::trip(const Sim& sim, const Autopilot& pilot, float x, float y) {
    const float u = u_;
    const Station& s = *sim.station();
    const double t = sim.time();
    auto wait = [](double seconds) {
        const int left = int(std::max(0.0, seconds));
        return left >= 3600 ? print("%.0f h ", left / 3600) + print("%.0f min", left / 60 % 60) : print("%.0f:", left / 60) + print("%02.0f", left % 60);
    };
    text("SPACE STATION", x, y, 22, kDim);
    std::string next;
    if (s.link == Link::Free) {
        const Relative at = sim.portInSight() ? sim.seenPort() : station::look(s, *sim.stack());
        const bool near = at.range < 1000;
        text(near ? print(at.range < 100 ? "%.1f" : "%.0f", at.range) : print(at.range < 100000 ? "%.1f" : "%.0f", at.range / 1000), x, y + 22 * u, 66, kText, true);
        text(near ? "m to the port" : "km away", x, y + 88 * u, 24, kDim);
        text(print(std::abs(at.rate) < 10 ? "%.2f" : "%.0f", std::abs(at.rate)), x + 210 * u, y + 22 * u, 66, kText, true);
        text(at.rate <= 0 ? "m/s closing" : "m/s opening", x + 210 * u, y + 88 * u, 24, kDim);
        const Burn& b = pilot.burn();
        if (b.burning) next = b.name + print(" burn, %.1f", b.done) + print(" of %.1f m/s", b.wanted);
        else if (!b.name.empty() && !b.over && b.time > t) next = b.name + " burn in " + wait(b.time - t) + print(", %.1f m/s", b.wanted);
    } else {
        text(print("%.0f%%", s.unloaded * 100), x, y + 22 * u, 66, kText, true);
        text("supplies delivered", x, y + 88 * u, 24, kDim);
        if (s.link == Link::Captured) next = s.ring > 0 ? "Pulling the ship in" : "Closing the hooks";
        else if (s.crewInside) next = "Everybody is safe on the station";
        else if (sim.panel().check(Check::Seal).running) next = "Checking the seal, " + wait(sim.panel().check(Check::Seal).ends - t) + " left";
        else if (s.hatchOpen && pilot.undockAt() < 1e17 && pilot.undockAt() > t) next = "Undocking in " + wait(pilot.undockAt() - t);
    }
    if (!pilot.polls().empty()) {
        const Poll& p = pilot.polls().back();
        if (p.answered < 0) next = std::string("Go or no go for ") + name(p.gate) + "?";
        else if (t - p.answered < 8) next = std::string(p.go ? "Go for " : "No go for ") + name(p.gate);
    }
    if (!next.empty()) text(next, x, y - 34 * u, 27, kText, true);
}

// Who survived, what decided it and when.
void Hud::ending(const Sim& sim, const Autopilot& pilot) {
    const Outcome& o = sim.outcome();
    const Verdict v = pilot.explain(sim);
    const float u = u_, a = float(clamp((sim.time() - finishedAt_ - 3) / 0.6, 0, 1)), wide = 860 * u, inner = wide - 64 * u;
    const double zero = liftoffTime(sim);
    // The first few turning points and the last few, if there are too many
    std::vector<Decision> shown = v.moments;
    if (shown.size() > 8) shown.erase(shown.begin() + 3, shown.end() - 5);

    const float reason = paragraph(v.reason, 0, 0, 30, inner, BLANK);
    float list = 0;
    for (const Decision& m : shown) list += paragraph(m.text, 0, 0, 24, inner - 130 * u, BLANK) + 6 * u;
    int onTime = 0, late = 0, missed = 0;            // the work on the timeline
    for (const Duty& d : sim.duties()) { const Duty::Mark m = d.mark(sim.time()); onTime += m == Duty::Mark::OnTime; late += m == Duty::Mark::Late; missed += m == Duty::Mark::Missed; }
    const bool worked = onTime + late + missed > 0;
    const float tall = 24 * u + 58 * u + reason + 18 * u + 50 * u + (o.delivery ? 38 * u : 0) + (worked ? 38 * u : 0) + (shown.empty() ? 0 : 46 * u + list) + 58 * u;
    const float px = 48 * u, py = std::max(120 * u, float(height) * 0.46f - tall / 2), x = px + 32 * u;
    DrawRectangleRounded({px, py, wide, tall}, 0.03f, 8, Fade(Color{8, 12, 18, 255}, 0.86f * a));
    const Color plain = Fade(kText, a), dim = Fade(kDim, a);
    const bool lost = o.crew == CrewFate::Lost;
    float y = py + 24 * u;
    text(v.title, x, y, 48, Fade(lost ? kBad : kText, a), true);
    y += 58 * u;
    y += paragraph(v.reason, x, y, 30, inner, plain) + 18 * u;
    text(std::string("Crew: ") + name(o.crew), x, y, 28, Fade(lost ? kBad : o.crew == CrewFate::Safe ? kGood : kAccent, a), true);
    text(std::string("Ship: ") + name(o.ship), x + 280 * u, y, 28, Fade(o.ship == ShipFate::Lost ? kBad : kGood, a), true);
    text(print("Score %.0f / 100", o.score()), px + wide - 32 * u, y, 28, plain, true, 1);
    if (o.delivery) {
        y += 38 * u;
        const bool hurt = o.stationHull < 0.995;
        text(o.delivered > 0.995 ? "Supplies: all delivered" : o.delivered > 0 ? print("Supplies: %.0f%% delivered", o.delivered * 100) : "Supplies: not delivered", x, y, 28,
             Fade(o.delivered > 0.995 ? kGood : kAccent, a), true);
        text(hurt ? print("Station: %.0f%% damaged", (1 - o.stationHull) * 100) : "Station: unharmed", x + 420 * u, y, 28, Fade(hurt ? kBad : kGood, a), true);
    }
    if (worked) {
        y += 38 * u;
        text("Work: " + std::to_string(onTime) + " on time, " + std::to_string(late) + " late, " + std::to_string(missed) + " never done", x, y, 28, Fade(missed ? kBad : late ? kAccent : kGood, a), true);
    }
    y += 50 * u;
    if (!shown.empty()) {
        DrawRectangleRec({x, y, inner, 1.5f * u}, Fade(WHITE, 0.2f * a));
        text("HOW IT WENT", x, y + 12 * u, 22, dim, true);
        y += 46 * u;
        for (const Decision& m : shown) {
            const int s = int(std::max(0.0, m.time - zero));
            char when[24];
            std::snprintf(when, sizeof when, s >= 3600 ? "T+%d:%02d:%02d" : "T+%d:%02d", s >= 3600 ? s / 3600 : s / 60, s >= 3600 ? s / 60 % 60 : s % 60, s % 60);
            text(when, x, y, 24, dim, true);
            y += paragraph(m.text, x + 130 * u, y, 24, inner - 130 * u, plain) + 6 * u;
        }
    }
    text("R fly again    M missions    Esc menu", x, py + tall - 42 * u, 22, dim);
}

void Hud::draw(const Sim& sim, const Autopilot& pilot, const Director& director, double warp, bool paused, double) {
    const float w = float(width), h = float(height);
    u_ = h / 1080.0f;
    const float u = u_, pad = 48 * u;
    const double t = sim.time();
    const Body* ship = sim.stack();
    const Body* cap = sim.capsule();
    const Body* main = ship ? ship : cap;

    // Shade the bottom so white text reads over bright sky
    DrawRectangleGradientV(0, int(h * 0.76f), int(w), int(h * 0.24f) + 1, BLANK, Color{4, 8, 14, 200});
    DrawRectangleGradientV(0, 0, int(w), int(h * 0.15f), Color{4, 8, 14, 110}, BLANK);

    text(clockText(t - liftoffTime(sim)), w / 2, 30 * u, 46, kText, true, 0.5f);
    std::string phase = ship ? name(pilot.phase()) : cap ? name(pilot.capsulePhase()) : "Signal lost";
    if (ship && cap && !cap->atRest()) phase += std::string("   |   Capsule: ") + name(pilot.capsulePhase());
    text(phase, w / 2, 78 * u, 26, kDim, false, 0.5f);

    // Telemetry
    auto stats = [&](const Body& b, float x, const char* title) {
        const double alt = std::max(0.0, planet::altitude(b.pos));
        const Vec3 wind = b.vel - planet::airVelocity(b.pos);
        const double speed = alt > 120000 ? length(b.vel) : length(wind);
        const float y = h - 176 * u;
        text(title, x, y, 22, kDim);
        text(alt < 10000 ? print("%.0f", alt) : print("%.1f", alt / 1000), x, y + 22 * u, 66, kText, true);
        text(alt < 10000 ? "m altitude" : "km altitude", x, y + 88 * u, 24, kDim);
        text(print("%.0f", speed * 3.6), x + 210 * u, y + 22 * u, 66, kText, true);
        text("km/h", x + 210 * u, y + 88 * u, 24, kDim);
        text(print("%.1f", b.gLoad), x + 430 * u, y + 22 * u, 66, b.gLoad > 8 ? kBad : kText, true);
        text("g", x + 430 * u, y + 88 * u, 24, kDim);
    };
    if (main) stats(*main, pad, main == cap ? "CAPSULE" : main->has(ModuleKind::Booster) ? "BOOSTER + SHIP" : "SHIP");
    if (flier != Flier::You && ship && !cap && sim.station() && pilot.phase() >= Phase::Phasing && pilot.phase() <= Phase::Departing && !sim.outcome().finished) trip(sim, pilot, pad + 640 * u, h - 176 * u);
    if (ship && cap && !ship->atRest() && !cap->atRest()) stats(*cap, pad + 620 * u, "CAPSULE");

    // Diagram and condition. In orbit only what the flight computer knows about itself
    const bool strike = sim.scenario().strike;
    if (strike) if (const Body* known = sim.seen(ship ? kStack : kCapsule)) main = known;
    if (main) vehicle(*main, w - 96 * u, h - 104 * u, (main->has(ModuleKind::Booster) ? 250 : 190) * u);
    if (main) {
        float y = h - 104 * u;
        const float x = w - 178 * u;
        auto row = [&](const char* label, double v) {
            text(label, x - 74 * u, y, 22, kDim, false, 1);
            text(print("%.0f%%", clamp(v, 0, 1) * 100), x, y, 24, healthColor(v), true, 1);
            y -= 28 * u;
        };
        row("Crew", sim.outcome().crewHealth);
        const int s = main->find(ModuleKind::Ship);
        if (s >= 0) {
            const Module& m = main->modules[size_t(s)];
            double hull = 1;
            for (const Module& k : main->modules) hull = std::min(hull, k.hull);
            if (!strike) {
                row("Heat shield", m.shield);
                row("Hull", hull);
            } else if (sim.panel().shieldSeen() >= 0) row("Heat shield", sim.panel().shieldSeen());
            row("Propellant", main->modules[0].prop / main->modules[0].propCapacity);
        } else if (!strike) {
            row("Hull", main->modules[0].hull);
        }
    }

    // What just happened, newest at the bottom, fading out
    float y = 190 * u;
    std::vector<const Event*> recent;
    for (const Event& e : sim.events()) if (!e.text.empty() && !e.secret && t - e.time < 14) recent.push_back(&e);
    const size_t first = recent.size() > 7 ? recent.size() - 7 : 0;
    for (size_t i = first; i < recent.size(); ++i) {
        const Event& e = *recent[i];
        const bool bad = e.type == EventType::Impact || e.type == EventType::Damage || e.type == EventType::Explosion || e.type == EventType::Breakup ||
                         e.type == EventType::ChuteTorn || e.type == EventType::Crash || e.type == EventType::StagingFailed;
        const float a = float(clamp((14 - (t - e.time)) / 3, 0, 1));
        DrawRectangleRec({pad, y + 3 * u, 4 * u, 24 * u}, Fade(bad ? kBad : kGood, a));
        text(e.text, pad + 16 * u, y, 28, Fade(kText, a), bad);
        y += 36 * u;
    }
    if (!inside && t - pilot.decisionTime() < 12 && pilot.decisionTime() > 0) {
        const float a = float(clamp((12 - (t - pilot.decisionTime())) / 2, 0, 1)), wide = 780 * u, by = 122 * u;
        const std::string words = (flier == Flier::You ? "The crew would say: " : "") + pilot.decision();
        const float tall = paragraph(words, 0, 0, 32, wide, BLANK, true);
        DrawRectangleRounded({w / 2 - wide / 2 - 26 * u, by, wide + 52 * u, tall + 24 * u}, 0.12f, 8, Fade(Color{12, 16, 24, 255}, 0.76f * a));
        DrawRectangleRec({w / 2 - wide / 2 - 26 * u, by + 12 * u, 5 * u, tall}, Fade(kAccent, a));
        paragraph(words, w / 2, by + 12 * u, 32, wide, Fade(kText, a), true, 0.5f);
    }
    if (!inside && strike && !sim.outcome().finished) alarms(sim, w - pad - 430 * u, 200 * u);
    // Told to the person outside only. Whoever sits at the controls finds out like the crew does.
    if (strike && !inside && flier != Flier::You) for (const Event& e : sim.events()) {
        if (!e.secret || e.type != EventType::Impact || t - e.time > 12) continue;
        const float a = float(clamp((12 - (t - e.time)) / 2, 0, 1)), wide = 900 * u, by = h * 0.62f;
        const float tall = paragraph(e.text, 0, 0, 30, wide - 60 * u, BLANK, true);
        DrawRectangleRounded({w / 2 - wide / 2, by, wide, tall + 58 * u}, 0.1f, 8, Fade(Color{12, 16, 24, 255}, 0.8f * a));
        text("ONLY YOU SAW THIS", w / 2, by + 12 * u, 22, Fade(kAccent, a), true, 0.5f);
        paragraph(e.text, w / 2, by + 40 * u, 30, wide - 60 * u, Fade(kText, a), true, 0.5f);
    }
    const Emergency& e = pilot.emergency();
    if (!inside && (e.active || (e.end >= 0 && t - e.end < 7))) emergency(sim, e, w - pad - 470 * u, 118 * u);

    text(paused ? "Paused" : warp < 0.99 ? "Slow motion" : warp != 1 ? print("%.0fx time", warp) : "", w - pad, 34 * u, 28, kAccent, true, 1);
    const ViewKey* key = findView(director.shot);
    text((key ? std::string(1, key->key) + "   " : "") + Director::label(director.shot, sim) + (director.shot == Shot::Auto ? std::string(": ") + Director::label(director.current(), sim) : ""), w - pad, 66 * u, 22, kDim, false, 1);
    views(director, sim);
    text(sim.scenario().title, pad, 34 * u, 32, kText, true);
    text(flier == Flier::You ? "Esc menu   F1 help   V cockpit   Y let the crew fly" : "Esc menu   F1 help   V cockpit   Y take the controls", pad, 72 * u, 20, Fade(kDim, 0.8f));

    // Final result, once the dust has had a moment to settle
    if (!sim.outcome().finished) finishedAt_ = -1;
    else if (finishedAt_ < 0) finishedAt_ = t;
    if (finishedAt_ >= 0 && t - finishedAt_ > 3) ending(sim, pilot);
}

void Hud::drawFlying(const Sim& sim, const Player& player) {
    if (sim.outcome().finished) return;
    const Player::Guide& g = player.guide();
    const float u = u_ = float(height) / 1080.0f, h = float(height), w = float(width);
    if (g.title.empty()) return;
    const Color dark{8, 12, 18, 255}, ink{14, 15, 17, 255};
    const float side = g.near ? 484 : g.steer ? 306 : 24;            // what the instruments take
    const float wide = g.near ? 940 * u : g.steer ? 760 * u : 640 * u, x = std::min(w / 2 - wide / 2 + (g.steer ? 170 * u : 0), w - wide - 350 * u);

    // The next step and why, above the dial
    const float inner = wide - (side + 24) * u, tall = g.steer ? 262 * u : 172 * u, y = h - tall - 28 * u;
    DrawRectangleRounded({x, y, wide, tall}, 0.06f, 8, Fade(dark, 0.72f));
    const float tx = x + side * u;
    text(g.title, tx, y + 16 * u, 36, kText, true);
    paragraph(g.text, tx, y + 58 * u, 25, inner, kDim);
    if (!g.step.empty()) {
        const float sy = y + tall - 62 * u;
        const Rectangle r{tx, sy, inner, 46 * u};
        DrawRectangleRounded(r, 0.25f, 8, g.ready ? Color{232, 235, 240, 255} : Fade(WHITE, 0.07f));
        const Color c = g.ready ? ink : Fade(kDim, 0.7f);
        const Rectangle key{r.x + 8 * u, r.y + 7 * u, 74 * u, 32 * u};
        DrawRectangleRoundedLinesEx(key, 0.25f, 8, 2 * u, Fade(c, 0.7f));
        text("Enter", key.x + key.width / 2, key.y + 4 * u, 24, c, true, 0.5f);
        text(g.step + (g.ready ? "" : ", not yet"), key.x + key.width + 14 * u, r.y + 8 * u, 28, c, true);
    }
    if (!g.warning.empty()) {
        const float ww = 700 * u;
        DrawRectangleRounded({w / 2 - ww / 2, y - 62 * u, ww, 48 * u}, 0.25f, 8, Fade(g.escape ? kBad : dark, 0.85f));
        text(g.warning, w / 2, y - 54 * u, 30, kText, true, 0.5f);
    }
    if (!g.due.empty()) {               // the timeline, for whoever looks from outside
        const float ty = y - (g.warning.empty() ? 50 : 112) * u, ww = MeasureTextEx(font(true), g.due.c_str(), 26 * u, 0.78f * u).x + 96 * u;
        DrawRectangleRounded({x, ty, ww, 40 * u}, 0.25f, 8, Fade(dark, 0.72f));
        text("DUE", x + 14 * u, ty + 7 * u, 24, g.late ? kAccent : kDim, true);
        text(g.due, x + 78 * u, ty + 6 * u, 26, kText, true);
    }
    if (g.near) { drawSliding(g, x, y); return; }
    if (!g.steer) return;

    // The dial. Its middle is where the nose points now, the ring is where to go.
    const float R = 100 * u;
    const Vector2 c{x + 120 * u, y + 122 * u};
    DrawCircleV(c, R + 8 * u, Fade(BLACK, 0.45f));
    for (int k = 1; k <= 3; ++k) DrawRing(c, R * float(k) / 3 - 0.8f * u, R * float(k) / 3 + 0.8f * u, 0, 360, 64, Fade(WHITE, k == 3 ? 0.55f : 0.16f));
    DrawLineEx({c.x - R, c.y}, {c.x + R, c.y}, u, Fade(WHITE, 0.16f));
    DrawLineEx({c.x, c.y - R}, {c.x, c.y + R}, u, Fade(WHITE, 0.16f));
    text("W", c.x, c.y - R + 3 * u, 20, Fade(kText, 0.7f), true, 0.5f);
    text("S", c.x, c.y + R - 23 * u, 20, Fade(kText, 0.7f), true, 0.5f);
    text("A", c.x - R + 8 * u, c.y - 10 * u, 20, Fade(kText, 0.7f), true);
    text("D", c.x + R - 8 * u, c.y - 10 * u, 20, Fade(kText, 0.7f), true, 1);
    auto spot = [&](const Vec3& d) {
        const double side = std::hypot(d.x, d.y), angle = std::atan2(side, d.z);
        // Small angles are spread out, so that the last degrees can be seen
        const float r = R * float(std::min(1.0, std::sqrt(angle / (60 * kDeg))));
        return side < 1e-6 ? c : Vector2{c.x + r * float(d.x / side), c.y - r * float(d.y / side)};
    };
    const Vector2 ring = spot(g.aim), stick = spot(g.nose);
    const Color mark = g.off < 4 * kDeg ? kGood : kAccent;
    DrawLineEx(c, stick, 3 * u, Fade(kText, 0.8f));
    DrawCircleV(stick, 5 * u, kText);
    DrawRing(ring, 11 * u, 15 * u, 0, 360, 32, mark);
    DrawLineEx({c.x - 9 * u, c.y}, {c.x + 9 * u, c.y}, 3 * u, kText);
    DrawLineEx({c.x, c.y - 9 * u}, {c.x, c.y + 9 * u}, 3 * u, kText);
    text(player.autosteer ? "O  steering for you" : "O  steer for me", c.x, c.y + R + 13 * u, 20, player.autosteer ? kGood : kDim, player.autosteer, 0.5f);

    // The throttle, with a mark at what the guide would use
    const Rectangle bar{x + 246 * u, y + 24 * u, 22 * u, 196 * u};
    DrawRectangleRec(bar, Fade(BLACK, 0.45f));
    const float fill = bar.height * float(g.throttle);
    DrawRectangleRec({bar.x, bar.y + bar.height - fill, bar.width, fill}, std::abs(g.throttle - g.wanted) < 0.08 ? kGood : kText);
    DrawRectangleLinesEx(bar, 1.5f * u, Fade(WHITE, 0.55f));
    const float my = bar.y + bar.height * (1 - float(g.wanted));
    DrawTriangle({bar.x + bar.width + 16 * u, my - 9 * u}, {bar.x + bar.width + 2 * u, my}, {bar.x + bar.width + 16 * u, my + 9 * u}, mark);
    text(print("%.0f%%", g.throttle * 100), bar.x + bar.width / 2, y + 224 * u, 22, kText, true, 0.5f);
    if (g.sinkWanted >= 0) {
        const bool fast = g.sink > g.sinkWanted * 1.15 + 1.5;
        text(print("Falling at %.0f m/s", std::max(0.0, g.sink)) + print(", should be %.0f", g.sinkWanted), tx, y + 128 * u, 28, fast ? kBad : kGood, true);
    }
}

void Hud::drawSliding(const Player::Guide& g, float x, float y) {
    const float u = u_, R = 104 * u;
    const Vector2 c{x + 124 * u, y + 130 * u};
    // Rings at 10 cm, 1 m, 10 m and 100 m, so that both the way in and the last centimetres can be seen
    auto reach = [&](double metres) { return R * float(std::min(1.0, std::log1p(metres / 0.05) / std::log1p(100 / 0.05))); };
    DrawCircleV(c, R + 8 * u, Fade(BLACK, 0.45f));
    for (double m : {0.1, 1.0, 10.0, 100.0}) DrawRing(c, reach(m) - 0.8f * u, reach(m) + 0.8f * u, 0, 360, 64, Fade(WHITE, m == 100 ? 0.55f : 0.18f));
    DrawLineEx({c.x - R, c.y}, {c.x + R, c.y}, u, Fade(WHITE, 0.16f));
    DrawLineEx({c.x, c.y - R}, {c.x, c.y + R}, u, Fade(WHITE, 0.16f));
    const double off = std::hypot(g.away.x, g.away.y), slide = std::hypot(g.speed.x, g.speed.y);
    const Color there = off < std::max(0.1, 0.5 * g.within) ? kGood : kAccent;
    const Vector2 at = off < 1e-6 ? c : Vector2{c.x + reach(off) * float(g.away.x / off), c.y - reach(off) * float(g.away.y / off)};
    DrawRing(at, 11 * u, 15 * u, 0, 360, 32, there);
    if (slide > 0.002) {        // where the ship drifts
        const float l = R * float(std::min(1.0, std::sqrt(slide)));
        DrawLineEx(c, {c.x + l * float(g.speed.x / slide), c.y - l * float(g.speed.y / slide)}, 3 * u, kText);
    }
    DrawLineEx({c.x - 9 * u, c.y}, {c.x + 9 * u, c.y}, 3 * u, kText);
    DrawLineEx({c.x, c.y - 9 * u}, {c.x, c.y + 9 * u}, 3 * u, kText);

    float line = y + 18 * u;
    const float left = x + 254 * u, mid = x + 376 * u, right = x + 462 * u;
    text("m to go", mid, line, 19, kDim, false, 1);
    text("m/s", right, line, 19, kDim, false, 1);
    line += 25 * u;
    auto row = [&](const char* name, double metres, double speed) {
        text(name, left, line, 23, kDim);
        text(print(std::abs(metres) < 100 ? "%+.2f" : "%+.0f", metres), mid, line, 25, std::abs(metres) < std::max(0.1, g.within) ? kGood : kText, true, 1);
        text(print("%+.2f", speed), right, line, 25, std::abs(speed) < std::max(0.03, g.slower) ? kGood : kText, true, 1);
        line += 32 * u;
    };
    row("Ahead", g.away.z, g.speed.z);
    row("Right", g.away.x, g.speed.x);
    row("Up", g.away.y, g.speed.y);
    line += 6 * u;
    if (!g.facing) { paragraph("The nose is not on the port yet", left, line, 21, 208 * u, kDim); return; }
    text("degrees to turn", left, line, 19, kDim);
    line += 24 * u;
    const std::pair<const char*, double> turns[] = {{"Up", g.tilt.x}, {"Right", g.tilt.y}, {"Roll", g.tilt.z}};
    for (int i = 0; i < 3; ++i) {
        const float at_x = left + float(i) * 72 * u;
        text(turns[i].first, at_x, line, 19, kDim);
        text(print("%+.1f", turns[i].second / kDeg), at_x, line + 20 * u, 24, std::abs(turns[i].second) < station::kMostTilt * 0.6 ? kGood : kText, true);
    }
}

Rectangle Hud::skipButton() const {
    const float u = float(height) / 1080.0f;
    if (seat) return {float(width) - 364 * u, float(height) - 88 * u, 340 * u, 64 * u};
    return {float(width) - 408 * u, 108 * u, 360 * u, 72 * u};
}

void Hud::drawSkip(bool on, bool hovered) {
    const Rectangle r = skipButton();
    const float u = u_ = float(height) / 1080.0f, mid = r.y + r.height / 2;
    const Color dark{14, 15, 17, 255}, ink = on ? kText : dark;
    DrawRectangleRounded({r.x + 3 * u, r.y + 4 * u, r.width, r.height}, 0.25f, 10, Fade(BLACK, 0.35f));
    DrawRectangleRounded(r, 0.25f, 10, on ? Fade(dark, hovered ? 0.95f : 0.8f) : hovered ? WHITE : Color{232, 235, 240, 255});
    if (on || hovered) DrawRectangleRoundedLinesEx(r, 0.25f, 10, 3 * u, on ? WHITE : kAccent);
    // Two arrows to go faster, one to go back to normal
    for (int i = 0; i < (on ? 1 : 2); ++i) {
        const float x = r.x + (on ? 32 : 24 + 20 * float(i)) * u;
        DrawTriangle({x, mid - 15 * u}, {x, mid + 15 * u}, {x + 21 * u, mid}, ink);
    }
    text(on ? "Normal speed" : "Fast forward", r.x + 84 * u, mid - 18 * u, 36, ink, true);
    const Rectangle key{r.x + r.width - 56 * u, mid - 19 * u, 38 * u, 38 * u};
    DrawRectangleRoundedLinesEx(key, 0.25f, 8, 2 * u, Fade(ink, 0.7f));
    text("F", key.x + key.width / 2 + u, key.y + 4 * u, 30, ink, true, 0.5f);
}

// The list of cameras, for a few seconds after a flight starts or the view changes.
void Hud::views(const Director& director, const Sim& sim) {
    const float a = float(clamp((5.5 - director.sincePick()) / 0.8, 0, 1)), u = u_;
    if (a <= 0) return;
    const float row = 34 * u, x = 48 * u, wide = 300 * u;
    float y = 878 * u - row * float(kViews.size());
    DrawRectangleRounded({x - 12 * u, y - 8 * u, wide + 24 * u, row * float(kViews.size()) + 14 * u}, 0.05f, 8, Fade(Color{8, 12, 18, 255}, 0.55f * a));
    for (const ViewKey& v : kViews) {
        const bool on = v.shot == director.shot;
        if (on) DrawRectangleRec({x - 4 * u, y, wide + 8 * u, row - 2 * u}, Fade(WHITE, 0.94f * a));
        const Color ink = on ? Color{14, 15, 17, 255} : kText;
        text(std::string(1, v.key), x + 16 * u, y + 3 * u, 26, Fade(ink, a), true, 0.5f);
        text(Director::label(v.shot, sim), x + 42 * u, y + 3 * u, 26, Fade(ink, a), on);
        y += row;
    }
}

void Hud::drawStatic(const Director& director, double time) {
    const float k = float(director.noise()), w = float(width), h = float(height), u = u_ = h / 1080.0f;
    if (k <= 0) return;
    Rng r(uint64_t(time * 24 + director.sincePick() * 24) + 7);
    if (director.signalLost()) DrawRectangle(0, 0, width, height, Color{9, 11, 14, 255});
    // Torn lines and snow
    for (int i = 0; i < int(70 * k); ++i) {
        const float y = float(r.uniform()) * h, tall = float(r.range(1, 9)) * u;
        DrawRectangleRec({0, y, w, tall}, Fade(r.chance(0.5) ? WHITE : BLACK, float(r.range(0.03, 0.22)) * k));
    }
    for (int i = 0; i < int(2600 * k); ++i) {
        const float s = float(r.range(2, 5)) * u;
        DrawRectangleRec({float(r.uniform()) * w, float(r.uniform()) * h, s * float(r.range(1, 5)), s}, Fade(WHITE, float(r.range(0.05, 0.45)) * k));
    }
    if (!director.signalLost()) return;
    text("SIGNAL LOST", w / 2, h * 0.45f, 64, kText, true, 0.5f);
    text("This camera is gone. Moving to the next one.", w / 2, h * 0.45f + 70 * u, 28, kDim, false, 0.5f);
}

void Hud::note(const std::string& s) {
    u_ = float(height) / 1080.0f;
    text(s, float(width) / 2, float(height) * 0.80f, 30, kText, true, 0.5f);
}

void Hud::drawHelp() {
    const float w = float(width), h = float(height);
    u_ = h / 1080.0f;
    const float u = u_;
    const char* rows[][2] = {
        {"Esc", "Pause and menu"}, {"M", "Mission select"}, {"R", "Fly this mission again, with new luck"}, {"Space", "Pause"},
        {", and .", "Slow down, speed up time"}, {"F", "Fast forward, in slow moments"}, {"T", "Skip the quiet parts automatically"},
        {"B, - and =", "Sound on or off, quieter, louder"}, {"L", "Time of day"}, {"G", "Graphics quality"}, {"C", "Cinema bars"},
        {"V", "Your seat in the cockpit, and back outside"}, {"J K", "In the cockpit: seat to the left, right"}, {"Tab", "Follow the ship or the capsule"},
        {"H", "Hide all text, for recording"}, {"P", "Save a screenshot"}, {"F11", "Borderless full screen or window"}};
    const char* mouse[][2] = {{"Drag", "Move round the rocket, or turn a fixed camera"}, {"Wheel", "Zoom"}, {"Right drag", "Look higher or lower along the rocket"}, {"Same key again", "Put the camera back"}};
    const float col = 700 * u, pw = 2 * col + 72 * u, x = w / 2 - pw / 2;
    const size_t right = kViews.size() + std::size(mouse) + 1;
    const float top = 118 * u + float(std::max(std::size(rows), right)) * 38 * u, ph = top + 184 * u;
    float y = h / 2 - ph / 2;
    DrawRectangleRounded({x, y, pw, ph}, 0.04f, 8, Color{8, 12, 18, 225});
    text("Controls", x + 36 * u, y + 20 * u, 34, kText, true);
    text("Cameras", x + 36 * u + col, y + 20 * u, 34, kText, true);
    y += 78 * u;
    float at = y;
    for (auto& r : rows) {
        text(r[0], x + 36 * u, at, 26, kAccent, true);
        text(r[1], x + 190 * u, at, 26, kText);
        at += 38 * u;
    }
    at = y;
    for (const ViewKey& v : kViews) {
        text(std::string(1, v.key), x + 36 * u + col, at, 26, kAccent, true);
        text(name(v.shot), x + 76 * u + col, at, 26, kText, true);
        text(v.about, x + 304 * u + col, at + 2 * u, 22, kDim);
        at += 38 * u;
    }
    at += 38 * u;
    for (auto& r : mouse) {
        text(r[0], x + 36 * u + col, at, 26, kAccent, true);
        text(r[1], x + 230 * u + col, at, 26, kText);
        at += 38 * u;
    }
    // Flying it yourself: a strip along the bottom
    const char* fly[][2] = {
        {"W S", "Nose over, nose up"}, {"A D", "Nose left, right"}, {"Q E", "Roll"}, {"Shift Ctrl", "Throttle, or ahead, back"}, {"Arrows", "Thrusters sideways"},
        {"Enter", "Do the next step"}, {"Backspace", "Escape in the capsule"}, {"Z X", "Full power, engines off"}, {"O", "Steer for me"},
        {"Y", "You or the crew"}, {"I", "Safety limits on or off"}};
    const float base = h / 2 - ph / 2 + top - 18 * u, cell = (pw - 72 * u) / 4;
    DrawRectangleRec({x + 36 * u, base - 4 * u, pw - 72 * u, 1.5f * u}, Fade(WHITE, 0.2f));
    text("Flying it yourself", x + 36 * u, base + 8 * u, 28, kText, true);
    for (int i = 0; i < int(std::size(fly)); ++i) {
        const int k = i + 2, line = k / 4;             // the heading takes the first two places
        const float cx = x + 36 * u + float(k % 4) * cell, cy = base + 10 * u + float(line) * 42 * u;
        text(fly[i][0], cx, cy, 24, kAccent, true);
        const Font& f = bold_;
        text(fly[i][1], cx + MeasureTextEx(f, fly[i][0], 24 * u, 0.7f * u).x + 12 * u, cy, 24, kText);
    }
}

}  // namespace salvus
