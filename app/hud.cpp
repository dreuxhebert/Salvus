#include "hud.hpp"

#include <cstdio>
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
std::string clockText(double t) {
    const double m = t - Autopilot::kLaunchTime + 1.6;   // zero at liftoff
    const int s = int(std::floor(std::abs(m)));
    char b[32];
    std::snprintf(b, sizeof b, "T%c%02d:%02d:%02d", m < 0 ? '-' : '+', s / 3600, s / 60 % 60, s % 60);
    return b;
}
Color healthColor(double h) { return h > 0.75 ? kText : h > 0.4 ? kAccent : kBad; }
}  // namespace

void Hud::load() {
    using namespace assets;
    medium_ = LoadFontFromMemory(".ttf", Rajdhani_Medium_ttf.data, Rajdhani_Medium_ttf.size, 72, nullptr, 0);
    bold_ = LoadFontFromMemory(".ttf", Rajdhani_Bold_ttf.data, Rajdhani_Bold_ttf.size, 110, nullptr, 0);
    for (Font* f : {&medium_, &bold_}) {
        GenTextureMipmaps(&f->texture);
        SetTextureFilter(f->texture, TEXTURE_FILTER_TRILINEAR);
    }
}

// The name down the side of the booster, as a texture. Only alpha is used.
Texture2D Hud::makeLettering(const Font& font) {
    Image img = GenImageColor(256, 1024, BLANK);
    const char* word = "SALVUS";
    for (int i = 0; i < 6; ++i) {
        const char s[2] = {word[i], 0};
        const Vector2 size = MeasureTextEx(font, s, 190, 0);
        ImageDrawTextEx(&img, font, s, {128 - size.x / 2, float(i) * 168.0f - 4}, 190, 0, WHITE);
    }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_8X);
    return t;
}

void Hud::text(const std::string& s, float x, float y, float size, Color c, bool bold, float align) {
    const Font& f = bold ? bold_ : medium_;
    const float px = size * u_, gap = px * 0.03f;
    const float w = align > 0 ? MeasureTextEx(f, s.c_str(), px, gap).x : 0;
    const Vector2 at{x - w * align, y};
    DrawTextEx(f, s.c_str(), {at.x + 1.5f * u_, at.y + 1.5f * u_}, px, gap, Color{0, 0, 0, (unsigned char)(c.a / 2)});
    DrawTextEx(f, s.c_str(), at, px, gap, c);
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

void Hud::draw(const Sim& sim, const Autopilot& pilot, const Director& director, double warp, bool paused, double) {
    const float w = float(GetScreenWidth()), h = float(GetScreenHeight());
    u_ = h / 1080.0f;
    const float u = u_, pad = 48 * u;
    const double t = sim.time();
    const Body* ship = sim.stack();
    const Body* cap = sim.capsule();
    const Body* main = ship ? ship : cap;

    // Shade the bottom so white text reads over bright sky
    DrawRectangleGradientV(0, int(h * 0.76f), int(w), int(h * 0.24f) + 1, BLANK, Color{4, 8, 14, 200});
    DrawRectangleGradientV(0, 0, int(w), int(h * 0.15f), Color{4, 8, 14, 110}, BLANK);

    text(clockText(t), w / 2, 30 * u, 46, kText, true, 0.5f);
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
    if (ship && cap && !ship->atRest() && !cap->atRest()) stats(*cap, pad + 620 * u, "CAPSULE");

    // Diagram and condition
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
            row("Heat shield", m.shield);
            row("Hull", hull);
            row("Propellant", main->modules[0].prop / main->modules[0].propCapacity);
        } else {
            row("Hull", main->modules[0].hull);
        }
    }

    // What just happened, newest at the bottom, fading out
    float y = 190 * u;
    std::vector<const Event*> recent;
    for (const Event& e : sim.events()) if (!e.text.empty() && t - e.time < 14) recent.push_back(&e);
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
    if (t - pilot.decisionTime() < 12 && pilot.decisionTime() > 0) {
        const float a = float(clamp((12 - (t - pilot.decisionTime())) / 2, 0, 1));
        const Font& f = bold_;
        const float px = 36 * u, tw = MeasureTextEx(f, pilot.decision().c_str(), px, px * 0.03f).x;
        const float bx = w / 2 - tw / 2 - 26 * u, by = 126 * u;
        DrawRectangleRounded({bx, by, tw + 52 * u, 56 * u}, 0.25f, 8, Fade(Color{12, 16, 24, 255}, 0.72f * a));
        DrawRectangleRec({bx, by + 12 * u, 5 * u, 32 * u}, Fade(kAccent, a));
        text(pilot.decision(), w / 2, by + 10 * u, 36, Fade(kText, a), true, 0.5f);
    }

    text(paused ? "Paused" : warp < 0.99 ? "Slow motion" : warp != 1 ? print("%.0fx time", warp) : "", w - pad, 34 * u, 28, kAccent, true, 1);
    text(std::string(name(director.current())) + (director.shot == Shot::Auto ? "  (auto)" : ""), w - pad, 66 * u, 22, kDim, false, 1);
    text(sim.scenario().title, pad, 34 * u, 32, kText, true);
    text("F1 help   M missions", pad, 72 * u, 20, Fade(kDim, 0.8f));

    // Final result, once the dust has had a moment to settle
    const Outcome& o = sim.outcome();
    if (!o.finished) finishedAt_ = -1;
    else if (finishedAt_ < 0) finishedAt_ = t;
    if (o.finished && t - finishedAt_ > 3) {
        const float a = float(clamp((t - finishedAt_ - 3) / 0.6, 0, 1));
        const float pw = 560 * u, ph = 262 * u, px = pad, py = h * 0.36f;
        DrawRectangleRounded({px, py, pw, ph}, 0.05f, 8, Fade(Color{8, 12, 18, 255}, 0.8f * a));
        const bool win = o.crew == CrewFate::Safe, lost = o.crew == CrewFate::Lost;
        const float x = px + 32 * u;
        text(lost ? "Crew lost" : win && o.ship != ShipFate::Lost ? "Everyone home, ship and all" : "The crew made it", x, py + 24 * u, 44, Fade(lost ? kBad : kText, a), true);
        text(std::string("Crew   ") + name(o.crew) + print("  (%.0f%%)", o.crewHealth * 100), x, py + 86 * u, 30, Fade(kText, a));
        text(std::string("Ship   ") + name(o.ship), x, py + 122 * u, 30, Fade(kText, a));
        text(print("Score %.0f / 100", o.score()), x, py + 164 * u, 32, Fade(kAccent, a), true);
        text("R fly again    N random disaster    M missions", x, py + 214 * u, 22, Fade(kDim, a));
    }
}

void Hud::drawMenu(const std::vector<Scenario>& list, int selected) {
    const float w = float(GetScreenWidth()), h = float(GetScreenHeight());
    u_ = h / 1080.0f;
    const float u = u_;
    DrawRectangle(0, 0, int(w), int(h), Color{4, 8, 14, 150});
    const float pw = 900 * u, x = w / 2 - pw / 2;
    float y = h / 2 - (float(list.size() + 1) * 58 + 120) * u / 2;
    text("SALVUS", x, y, 70, kText, true);
    y += 96 * u;
    for (int i = 0; i <= int(list.size()); ++i) {
        const bool random = i == int(list.size());
        if (i == selected) {
            DrawRectangleRounded({x - 18 * u, y - 4 * u, pw + 36 * u, 52 * u}, 0.2f, 6, Fade(kAccent, 0.25f));
            DrawRectangleRec({x - 18 * u, y + 4 * u, 5 * u, 36 * u}, kAccent);
        }
        text(random ? "Random disaster" : list[size_t(i)].title, x, y + 3 * u, 32, i == selected ? kText : kDim, true);
        text(random ? "A different failure every time." : list[size_t(i)].summary, x + 290 * u, y + 7 * u, 25, kDim);
        y += 58 * u;
    }
    text("Up and Down to choose, Enter to fly, Esc to close", x, y + 18 * u, 22, kDim);
}

void Hud::note(const std::string& s) {
    u_ = float(GetScreenHeight()) / 1080.0f;
    text(s, float(GetScreenWidth()) / 2, float(GetScreenHeight()) * 0.80f, 30, kText, true, 0.5f);
}

void Hud::drawHelp() {
    const float w = float(GetScreenWidth()), h = float(GetScreenHeight());
    u_ = h / 1080.0f;
    const float u = u_;
    const char* rows[][2] = {
        {"M", "Choose a mission"}, {"N", "Random disaster"}, {"R", "Restart this flight"}, {"Space", "Pause"},
        {", and .", "Slow down, speed up time"}, {"T", "Skip the quiet parts automatically"},
        {"1 to 6", "Camera: auto, tracking, chase, onboard, pad, wide"}, {"7 8 9 0", "Camera: lagoon, engines, tower, fly-by"},
        {"V", "Free camera: W A S D, Q E, Shift, drag to look"}, {"Mouse drag, wheel", "Move the chase camera, zoom"},
        {"L", "Time of day"}, {"G", "Graphics quality"}, {"C", "Cinema bars"},
        {"Tab", "Switch between ship and capsule"}, {"X", "Throw a meteoroid at it"}, {"Z", "Break something at random"},
        {"H", "Hide all text, for recording"}, {"P", "Save a screenshot"}, {"F11", "Borderless full screen or window"}, {"Esc", "Quit"}};
    const float pw = 760 * u, ph = 76 * u + float(std::size(rows)) * 38 * u, x = w / 2 - pw / 2;
    float y = h / 2 - ph / 2;
    DrawRectangleRounded({x, y, pw, ph}, 0.04f, 8, Color{8, 12, 18, 225});
    text("Controls", x + 36 * u, y + 20 * u, 34, kText, true);
    y += 70 * u;
    for (auto& r : rows) {
        text(r[0], x + 36 * u, y, 26, kAccent, true);
        text(r[1], x + 270 * u, y, 26, kText);
        y += 38 * u;
    }
}

}  // namespace salvus
