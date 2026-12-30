#include "menu.hpp"
#include "assets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include "models.hpp"
#include "salvus/voyage.hpp"

namespace salvus {
namespace {
const Color kText{242, 243, 245, 255}, kDim{196, 202, 210, 255}, kInk{14, 15, 17, 255}, kInkDim{84, 88, 94, 255};

struct Entry { const char* label; const char* about; };
const Entry kHome[] = {{"PLAY", "Station delivery"},
                       {"BUILD A ROCKET", "New"},
                       {"MISSION SELECT", ""},
                       {"EXPLORE THE PLANETS", "Later"},
                       {"SETTINGS", ""},
                       {"QUIT", ""}};
const Entry kPaused[] = {{"RESUME", ""}, {"TAKE THE CONTROLS", ""}, {"RESTART MISSION", ""}, {"MISSION SELECT", ""}, {"SETTINGS", ""}, {"MAIN MENU", ""}};
constexpr int kColumns = 4;
const char* const kTabs[] = {"AUDIO", "CONTROLS", "BACK"};      // of the settings

struct Pick { Flier flier; const char* label; const char* about; };
const Pick kPicks[] = {{Flier::Crew, "WATCH THE CREW", "They fly and decide. You sit back."},
                       {Flier::You, "FLY IT YOURSELF", "You steer and decide. A guide shows you how."},
                       {Flier::Salvus, "SALVUS AI", "Not trained yet. Coming later."}};

// What to expect, under the cards. Three columns: heading and text.
struct Brief { const char* id; const char* columns[3][2]; };
const Brief kBriefs[] = {
    {"station", {{"THE PLAN", "Four people take two tonnes of supplies to a station that never waits. Catch up with it at 27,600 km/h, dock at walking pace, unload, and bring the ship home."},
                 {"WHAT CAN GO WRONG", "Something smaller than a marble hits on every flight, at another moment and another place. The crew only has gauges and alarms. Go on, turn back, shelter on the station, or land early somewhere else?"},
                 {"SUCCESS", "Everybody alive is worth 60 points, the supplies 20, the ship back home 20. Run into the station and it costs you, because people live there."}}},
    {"orbit-strike", {{"THE PLAN", "Nine engines, four people, once round the planet and home. Something smaller than a marble has other plans. It hits at another moment and another place on every flight."},
                      {"WHAT THEY KNOW", "You know it is coming. They do not. All they have is gauges, alarms and a checklist, and any of those can be wrong."},
                      {"SUCCESS", "The crew alive is worth 60 points, the ship home another 40. Every switch is yours if you want it: fly it yourself."}}},
    {"nominal", {{"WHAT HAPPENS", "Nine engines lift the rocket off the coast. The ship leaves the booster behind, circles the planet once and lands back at the base."},
                 {"THE DANGER", "None. This is how a flight should go."},
                 {"SUCCESS", "The ship stands on its pad and the crew walks out."}}},
    {"meteor-ascent", {{"WHAT HAPPENS", "About a minute after liftoff a 20 kg rock hits the booster at 500 m/s. It opens the oxygen tank, kills three of nine engines and starts a fire."},
                       {"THE CHOICE", "Escape at once: the crew lives, the ship is lost. Or hold on until the air is thin, split off and save both, if the booster lasts that long."},
                       {"SUCCESS", "The crew alive is worth 60 points and the ship home another 40. Carry on as if nothing happened and everyone dies."}}}};

// Finished missions first, then those that are waiting for their turn. They are shown in grey and
// cannot be picked. All still run by name from the command line.
const std::vector<int>& missions() {
    static const std::vector<int> list = [] {
        std::vector<int> shown;
        for (size_t i = 0; i < scenarios().size(); ++i) if (scenarios()[i].ready) shown.push_back(int(i));
        for (const char* id : {"nominal", "meteor-ascent"})
            for (size_t i = 0; i < scenarios().size(); ++i) if (scenarios()[i].id == id) shown.push_back(int(i));
        return shown;
    }();
    return list;
}
const Scenario& mission(int i) { return scenarios()[size_t(missions()[size_t(i)])]; }
constexpr int kPlanets = 3;            // the entry of the home page that is not open yet
}  // namespace

int Menu::count() const {
    switch (page_) {
        case Page::Home: return int(std::size(kHome));
        case Page::Paused: return int(std::size(kPaused));
        case Page::Missions: return int(missions().size());
        case Page::Worlds: return int(destinations().size());
        default: return 0;
    }
}

Rectangle Menu::area(int i, const Hud& hud) const {
    const float w = float(hud.width), h = float(hud.height), u = h / 1080;
    if (page_ == Page::Worlds) {
        const float gap = 22 * u, wide = std::min(w - 160 * u, 1720 * u), cw = (wide - gap * 2) / 3, ch = 196 * u;
        return {w / 2 - wide / 2 + float(i % 3) * (cw + gap), 222 * u + float(i / 3) * (ch + gap), cw, ch};
    }
    if (page_ == Page::Missions) {
        const float gap = 22 * u, wide = std::min(w - 160 * u, 1720 * u), cw = (wide - gap * (kColumns - 1)) / kColumns, ch = 224 * u;
        return {w / 2 - wide / 2 + float(i % kColumns) * (cw + gap), 236 * u + float(i / kColumns) * (ch + gap), cw, ch};
    }
    return {104 * u, (page_ == Page::Home ? 500 : 400) * u + float(i) * 84 * u, 560 * u, 76 * u};
}

Rectangle Menu::flierArea(int i, const Hud& hud) const {
    const float w = float(hud.width), u = float(hud.height) / 1080, gap = 22 * u, wide = std::min(w - 160 * u, 1720 * u), cw = (wide - gap * 2) / 3;
    return {w / 2 - wide / 2 + float(i) * (cw + gap), 856 * u, cw, 104 * u};
}

// The settings are as wide as the list of controls, with the tabs in the strip above it.
Rectangle Menu::tabArea(int i, const Hud& hud) const {
    const float u = float(hud.height) / 1080, left = float(hud.width) / 2 - 736 * u, wide = 190 * u;
    return {i == 2 ? left + 1472 * u - wide : left + 250 * u + float(i) * (wide + 10 * u), 12 * u, wide, 46 * u};
}

Rectangle Menu::sliderArea(const Hud& hud) const {
    const float u = float(hud.height) / 1080;
    return {float(hud.width) / 2 - 440 * u, 184 * u, 960 * u, 12 * u};
}

void Menu::updateSettings(const Input& in, const Hud& hud) {
    if (in.pressed(KEY_ENTER) || in.pressed(KEY_KP_ENTER)) { go(root_); return; }
    if (in.pressed(KEY_TAB)) tab_ = 1 - tab_;
    if (in.clicked) for (int i = 0; i < 3; ++i) {
        if (!CheckCollisionPointRec(in.mouse, tabArea(i, hud))) continue;
        if (i == 2) go(root_); else tab_ = i;
        return;
    }
    if (!in.held || tab_ != 0) dragging_ = false;
    if (tab_ != 0) return;
    const int side = (in.pressed(KEY_RIGHT) || in.pressed(KEY_D)) - (in.pressed(KEY_LEFT) || in.pressed(KEY_A));
    if (side) { volume = clamp(volume + side * 0.05, 0.0, 1.0); sound = true; }
    const Rectangle r = sliderArea(hud);
    const float room = 28 * float(hud.height) / 1080;       // easier to grab than the thin line
    if (in.clicked && CheckCollisionPointRec(in.mouse, {r.x - room, r.y - room, r.width + 2 * room, r.height + 2 * room})) dragging_ = true;
    if (dragging_) { volume = clamp(double((in.mouse.x - r.x) / r.width), 0.0, 1.0); sound = true; }
}

Choice Menu::choose() {
    if (page_ == Page::Missions) return {Choice::Mission, missions()[size_t(mission_)]};
    if (page_ == Page::Worlds) return {Choice::Travel, world_};
    if (page_ == Page::Home) switch (selected_) {
        case 0: return {Choice::Mission, 0};
        case 1: return {Choice::Build, 0};
        case 2: go(Page::Missions); return {};
        case 3: go(Page::Worlds); return {};
        case 4: go(Page::Settings); return {};
        default: return {Choice::Quit, 0};
    }
    if (page_ == Page::Paused) switch (selected_) {
        case 0: return {Choice::Resume, 0};
        case 1: return {Choice::Swap, 0};
        case 2: return {Choice::Restart, 0};
        case 3: go(Page::Missions); return {};
        case 4: go(Page::Settings); return {};
        default: return {Choice::Home, 0};
    }
    return {};
}

Choice Menu::update(const Input& in, const Hud& hud) {
    if (in.pressed(KEY_ESCAPE)) {
        if (page_ == Page::Paused || (page_ == Page::Missions && root_ == Page::None)) return {Choice::Resume, 0};
        if (page_ != Page::Home) go(root_);
        return {};
    }
    if (page_ == Page::Settings) { updateSettings(in, hud); return {}; }
    if (page_ == Page::Worlds) {
        const Rectangle who{area(0, hud).x, 880.0f * float(hud.height) / 1080, 900.0f * float(hud.height) / 1080, 50.0f * float(hud.height) / 1080};
        if (in.pressed(KEY_TAB) || in.pressed(KEY_Y) || (in.clicked && CheckCollisionPointRec(in.mouse, who))) { flier = flier == Flier::Crew ? Flier::You : Flier::Crew; return {}; }
    }
    // Grey entries are there to be seen, not to be picked
    int n = count();
    if (page_ == Page::Missions) while (n > 1 && !mission(n - 1).ready) --n;
    int& at = page_ == Page::Missions ? mission_ : page_ == Page::Worlds ? world_ : selected_;
    const int row = page_ == Page::Missions ? kColumns : page_ == Page::Worlds ? 3 : 1;
    const int step = row < n ? row : 0;  // one row of missions: up and down have nowhere to go
    const bool down = in.pressed(KEY_DOWN) || in.pressed(KEY_S), up = in.pressed(KEY_UP) || in.pressed(KEY_W);
    if (page_ == Page::Missions) {
        // The row that says who flies is below the last row of missions
        const int side = (in.pressed(KEY_RIGHT) || in.pressed(KEY_D)) - (in.pressed(KEY_LEFT) || in.pressed(KEY_A));
        if (onFliers_) {
            if (side) flier = flier == Flier::Crew ? Flier::You : Flier::Crew;      // the AI cannot be picked yet
            if (up) onFliers_ = false;
        } else if (down && at + kColumns >= n) onFliers_ = true;
        else at = (at + n + (down ? step : up ? n - step : 0)) % n;
        for (int i = 0; i < int(std::size(kPicks)); ++i)
            if (in.clicked && kPicks[i].flier != Flier::Salvus && CheckCollisionPointRec(in.mouse, flierArea(i, hud))) { flier = kPicks[i].flier; return {}; }
    } else {
        at = (at + (down ? step : up ? n - step : 0)) % n;
        if (page_ == Page::Home && at == kPlanets) at += up ? -1 : 1;
    }
    if ((page_ == Page::Missions && !onFliers_) || page_ == Page::Worlds) {
        if (in.pressed(KEY_RIGHT) || in.pressed(KEY_D)) at = (at + 1) % n;
        if (in.pressed(KEY_LEFT) || in.pressed(KEY_A)) at = (at + n - 1) % n;
    }
    if (in.moved || in.clicked) for (int i = 0; i < n; ++i) {
        if (!CheckCollisionPointRec(in.mouse, area(i, hud)) || (page_ == Page::Home && i == kPlanets)) continue;
        at = i;
        onFliers_ = false;
        if (in.clicked) return choose();
    }
    if (in.pressed(KEY_ENTER) || in.pressed(KEY_KP_ENTER) || in.pressed(KEY_SPACE)) return choose();
    return {};
}

void Menu::draw(Hud& hud, float alpha) const {
    if (alpha <= 0 || !isOpen()) return;
    if (page_ == Page::Missions) drawMissions(hud, alpha);
    else if (page_ == Page::Worlds) drawWorlds(hud, alpha);
    else if (page_ == Page::Settings) drawSettings(hud, alpha);
    else drawList(hud, alpha);
}

void Menu::drawList(Hud& hud, float alpha) const {
    const float w = float(hud.width), h = float(hud.height), u = h / 1080;
    const bool home = page_ == Page::Home;
    if (!home) DrawRectangle(0, 0, int(w), int(h), Fade(BLACK, 0.35f * alpha));
    DrawRectangleGradientH(0, 0, int(980 * u), int(h), Fade(Color{4, 6, 10, 255}, 0.80f * alpha), Fade(Color{4, 6, 10, 255}, 0));
    if (home) {
        const float lw = 700 * u;
        DrawTexturePro(logo_, {kLogo.u * float(logo_.width), kLogo.v * float(logo_.height), kLogo.w * float(logo_.width), kLogo.h * float(logo_.height)},
                       {100 * u, 210 * u, lw, lw / kLogo.aspect}, {0, 0}, 0, Fade(WHITE, alpha));
    } else {
        hud.text("PAUSED", 104 * u, 250 * u, 84, Fade(kText, alpha), true);
    }
    for (int i = 0; i < count(); ++i) {
        const Entry& e = home ? kHome[i] : kPaused[i];
        const Rectangle r = area(i, hud);
        const bool on = i == selected_;
        const float shown = home && i == kPlanets ? 0.32f * alpha : alpha;
        if (on) DrawRectangleRec(r, Fade(WHITE, 0.95f * alpha));
        hud.text(!home && i == 1 && handsOn ? "LET THE CREW FLY" : e.label, r.x + (on ? 26 : 4) * u, r.y + 12 * u, 52, Fade(on ? kInk : kText, shown), true);
        const char* about = home && i == 0 && flier == Flier::You ? "Station delivery, you fly" : e.about;
        if (about[0]) hud.text(about, r.x + r.width - 26 * u, r.y + 23 * u, 28, Fade(on ? kInkDim : kDim, shown), false, 1);
    }
    hud.text("Mouse or arrow keys, Enter to choose", 108 * u, h - 82 * u, 24, Fade(kDim, 0.85f * alpha));
}

void Menu::drawSettings(Hud& hud, float alpha) const {
    const float w = float(hud.width), h = float(hud.height), u = h / 1080, left = w / 2 - 736 * u;
    DrawRectangle(0, 0, int(w), int(h), Fade(Color{4, 6, 10, 255}, 0.58f * alpha));
    hud.text("SETTINGS", left, 10 * u, 48, Fade(kText, alpha), true);
    for (int i = 0; i < 3; ++i) {
        const Rectangle r = tabArea(i, hud);
        const bool on = i == tab_;
        DrawRectangleRec(r, on ? Fade(WHITE, 0.96f * alpha) : Fade(Color{10, 13, 18, 255}, 0.74f * alpha));
        DrawRectangleLinesEx(r, 1.5f * u, Fade(WHITE, (on ? 1.0f : 0.20f) * alpha));
        hud.text(kTabs[i], r.x + r.width / 2, r.y + 8 * u, 30, Fade(on ? kInk : kText, alpha), true, 0.5f);
    }
    if (tab_ == 1) {
        hud.drawHelp();
    } else {
        DrawRectangleRounded({left, 78 * u, 1472 * u, 224 * u}, 0.08f, 8, Fade(Color{8, 12, 18, 255}, 0.88f * alpha));
        const Rectangle r = sliderArea(hud);
        const float full = r.width * float(volume), mid = r.y + r.height / 2, shown = sound ? alpha : 0.4f * alpha;
        hud.text("VOLUME", left + 48 * u, mid - 20 * u, 40, Fade(kText, alpha), true);
        DrawRectangleRounded(r, 1, 8, Fade(WHITE, 0.22f * alpha));
        if (full > 0) DrawRectangleRounded({r.x, r.y, full, r.height}, 1, 8, Fade(WHITE, shown));
        DrawCircleV({r.x + full, mid}, (dragging_ ? 21 : 18) * u, Fade(WHITE, alpha));
        hud.text(sound ? std::to_string(int(std::lround(volume * 100))) + "%" : "MUTED", left + 1424 * u, mid - 20 * u, 40, Fade(kText, alpha), true, 1);
        hud.text("Drag it, or use the left and right arrows. B turns the sound off and on.", r.x, 238 * u, 26, Fade(kDim, alpha));
        hud.text("The voices on the radio and in the cabin are generated by a computer.", r.x, 268 * u, 22, Fade(kDim, 0.85f * alpha));
    }
    hud.text("Tab for the other page, Esc to go back", w / 2, h - 46 * u, 24, Fade(kDim, 0.85f * alpha), false, 0.5f);
}

void Menu::drawMissions(Hud& hud, float alpha) const {
    const float w = float(hud.width), h = float(hud.height), u = h / 1080;
    DrawRectangle(0, 0, int(w), int(h), Fade(Color{4, 6, 10, 255}, 0.58f * alpha));
    const float left = area(0, hud).x;
    hud.text("MISSION SELECT", left, 112 * u, 84, Fade(kText, alpha), true);
    for (int i = 0; i < count(); ++i) {
        const Rectangle r = area(i, hud);
        const bool on = i == mission_;
        const Scenario& s = mission(i);
        const float shown = s.ready ? alpha : 0.34f * alpha;
        DrawRectangleRec(r, on ? Fade(WHITE, 0.96f * alpha) : Fade(Color{10, 13, 18, 255}, 0.74f * alpha));
        DrawRectangleLinesEx(r, 1.5f * u, Fade(WHITE, (on ? 1.0f : 0.20f) * shown));
        const Color main = Fade(on ? kInk : kText, shown), soft = Fade(on ? kInkDim : kDim, shown);
        char number[16];
        std::snprintf(number, sizeof number, "%02d", i + 1);
        const float x = r.x + 24 * u;
        hud.text(number, x, r.y + 18 * u, 26, soft, true);
        hud.text(!s.ready ? "LATER" : s.start == StartPoint::Pad ? "FROM THE PAD" : "FROM ORBIT", r.x + r.width - 24 * u, r.y + 20 * u, 22, soft, false, 1);
        hud.text(s.title, x, r.y + 60 * u, 37, main, true);
        hud.paragraph(s.summary, x, r.y + 112 * u, 26, r.width - 48 * u, soft);
    }
    const Scenario& chosen = mission(mission_);
    for (const Brief& b : kBriefs) {
        if (chosen.id != b.id) continue;
        const Rectangle last = area(count() - 1, hud);
        const float top = last.y + last.height + 56 * u, wide = std::min(w - 160 * u, 1720 * u), col = (wide - 2 * 60 * u) / 3;
        for (int i = 0; i < 3; ++i) {
            const float x = left + float(i) * (col + 60 * u);
            DrawRectangleRec({x, top, col, 2 * u}, Fade(WHITE, 0.35f * alpha));
            hud.text(b.columns[i][0], x, top + 18 * u, 28, Fade(kText, alpha), true);
            hud.paragraph(b.columns[i][1], x, top + 58 * u, 30, col, Fade(kDim, alpha));
        }
    }
    drawFliers(hud, alpha);
    hud.text(root_ == Page::None ? "Enter to launch, Esc to go back to the flight" : "Enter to launch, down to pick who flies, Esc to go back", left, h - 82 * u, 24, Fade(kDim, 0.85f * alpha));
}

// A small picture of every world for its card, made from the same maps the flight uses
void Menu::load(Texture2D logo) {
    logo_ = logo;
    using namespace assets;
    const std::pair<World, const Blob*> maps[] = {{World::Sun, &sun_jpg}, {World::Mercury, &mercury_jpg}, {World::Moon, &moon_jpg}, {World::Mars, &mars_jpg},
        {World::Jupiter, &jupiter_jpg}, {World::Saturn, &saturn_jpg}, {World::Uranus, &uranus_jpg}, {World::Neptune, &neptune_jpg}};
    constexpr int cell = 240;
    constexpr double ball = cell / 3.0;             // room at the sides for Saturn's rings
    Image all = GenImageColor(cell * int(destinations().size()), cell, BLANK);
    int column = -1;
    for (const Destination& d : destinations()) {
        ++column;
        Image map{};
        for (const auto& [world, blob] : maps) if (world == d.world) map = LoadImageFromMemory(".jpg", blob->data, blob->size);
        const Vec3 sun = normalize(Vec3{-0.7, 0.35, 0.6});
        const bool rings = d.world == World::Saturn, star = d.world == World::Sun;
        const double tilt = rings ? 0.35 : d.world == World::Uranus ? 1.5 : 0.2;
        for (int y = 0; y < cell; ++y) for (int x = 0; x < cell; ++x) {
            double c[3] = {}, a = 0;
            constexpr int n = 3;                    // samples each way, for smooth edges
            for (int k = 0; k < n * n; ++k) {
                const double px = (x + (k % n + 0.5) / n - cell / 2.0) / ball, py = (cell / 2.0 - y - (k / n + 0.5) / n) / ball, rr = px * px + py * py;
                double ring = 0;
                if (rings) {
                    const double qx = px * 0.97 + py * 0.24, qy = py * 0.97 - px * 0.24, far = std::hypot(qx, qy / 0.28) * 0.72;
                    ring = far > 0.8 && far < 1.06 && !(far > 0.95 && far < 0.97) && (rr > 1 || qy < 0) ? 0.55 + 0.35 * std::sin(far * 60) * std::sin(far * 23) : 0;
                }
                if (ring > 0) { c[0] += 214 * ring; c[1] += 192 * ring; c[2] += 150 * ring; a += 1; continue; }
                if (rr >= 1) continue;
                const Vec3 out{px, py, std::sqrt(1 - rr)};
                const Vec3 g = axisAngle({0, 0, 1}, tilt).rotate(out);
                Color m{226, 196, 140, 255};
                if (map.data) m = GetImageColor(map, int((0.5 + std::atan2(g.x, g.z) / (2 * kPi)) * (map.width - 1)), int((0.5 - std::asin(clamp(g.y, -1.0, 1.0)) / kPi) * (map.height - 1)));
                const double light = star ? 0.75 + 0.4 * out.z : 0.05 + 1.25 * std::max(0.0, dot(out, sun));
                c[0] += m.r * light; c[1] += m.g * light; c[2] += m.b * light; a += 1;
            }
            if (a > 0) ImageDrawPixel(&all, column * cell + x, y, {(unsigned char)std::min(255.0, c[0] / a), (unsigned char)std::min(255.0, c[1] / a), (unsigned char)std::min(255.0, c[2] / a), (unsigned char)(255 * a / 9)});
        }
        if (map.data) UnloadImage(map);
    }
    globes_ = LoadTextureFromImage(all);
    SetTextureFilter(globes_, TEXTURE_FILTER_BILINEAR);
    UnloadImage(all);
}

void Menu::drawWorlds(Hud& hud, float alpha) const {
    const float w = float(hud.width), h = float(hud.height), u = h / 1080, left = area(0, hud).x;
    DrawRectangle(0, 0, int(w), int(h), Fade(Color{4, 6, 10, 255}, 0.58f * alpha));
    hud.text("EXPLORE THE PLANETS", left, 100 * u, 84, Fade(kText, alpha), true);
    for (int i = 0; i < count(); ++i) {
        const Rectangle r = area(i, hud);
        const Destination& d = destinations()[size_t(i)];
        const bool on = i == world_;
        DrawRectangleRec(r, on ? Fade(WHITE, 0.96f * alpha) : Fade(Color{10, 13, 18, 255}, 0.74f * alpha));
        DrawRectangleLinesEx(r, 1.5f * u, Fade(WHITE, (on ? 1.0f : 0.20f) * alpha));
        const float big = 54 * u, cx = r.x + 78 * u, cy = r.y + r.height / 2;
        const float cell = float(globes_.height);
        DrawTexturePro(globes_, {cell * float(i), 0, cell, cell}, {cx - 1.5f * big, cy - 1.5f * big, 3 * big, 3 * big}, {}, 0, Fade(WHITE, alpha));
        const float x = r.x + 176 * u;
        hud.text(d.landable() ? "LAND THERE" : "FLY PAST", r.x + r.width - 22 * u, r.y + 18 * u, 21, Fade(on ? kInkDim : kDim, alpha), false, 1);
        hud.text(d.title, x, r.y + 14 * u, 40, Fade(on ? kInk : kText, alpha), true);
        hud.paragraph(d.summary, x, r.y + 64 * u, 25, r.width - 198 * u, Fade(on ? kInkDim : kDim, alpha));
    }
    hud.text(std::string("Who flies the landing: ") + (flier == Flier::You ? "YOU" : "THE CREW") + "   (Tab changes it)", left, 890 * u, 32, Fade(kText, alpha), true);
    hud.text("Enter to go, Esc to go back", left, h - 82 * u, 24, Fade(kDim, 0.85f * alpha));
}

void Menu::drawFliers(Hud& hud, float alpha) const {
    const float u = float(hud.height) / 1080;
    hud.text("WHO FLIES", flierArea(0, hud).x, 806 * u, 34, Fade(kText, alpha), true);
    for (int i = 0; i < int(std::size(kPicks)); ++i) {
        const Rectangle r = flierArea(i, hud);
        const bool on = kPicks[i].flier == flier, later = kPicks[i].flier == Flier::Salvus;
        const float a = later ? alpha * 0.55f : alpha;
        DrawRectangleRec(r, on ? Fade(WHITE, 0.96f * alpha) : Fade(Color{10, 13, 18, 255}, 0.74f * a));
        DrawRectangleLinesEx(r, 1.5f * u, Fade(WHITE, (on ? 1.0f : 0.20f) * a));
        if (on && onFliers_) DrawRectangleLinesEx({r.x - 7 * u, r.y - 7 * u, r.width + 14 * u, r.height + 14 * u}, 3 * u, Fade(WHITE, 0.9f * alpha));
        // A round mark, filled for the one that is picked
        const Vector2 dot{r.x + 38 * u, r.y + r.height / 2};
        const Color ink = Fade(on ? kInk : kText, a);
        DrawRing(dot, 10 * u, 13 * u, 0, 360, 32, ink);
        if (on) DrawCircleV(dot, 6 * u, ink);
        hud.text(kPicks[i].label, r.x + 72 * u, r.y + 16 * u, 36, ink, true);
        hud.text(kPicks[i].about, r.x + 72 * u, r.y + 58 * u, 25, Fade(on ? kInkDim : kDim, a));
    }
}

}  // namespace salvus
