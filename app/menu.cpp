#include "menu.hpp"

#include <algorithm>
#include <cstdio>
#include "models.hpp"

namespace salvus {
namespace {
const Color kText{242, 243, 245, 255}, kDim{196, 202, 210, 255}, kInk{14, 15, 17, 255}, kInkDim{84, 88, 94, 255};

struct Entry { const char* label; const char* about; };
const Entry kHome[] = {{"PLAY", "A good day"},
                       {"MISSION SELECT", ""},
                       {"CONTROLS", ""},
                       {"QUIT", ""}};
const Entry kPaused[] = {{"RESUME", ""}, {"RESTART MISSION", ""}, {"MISSION SELECT", ""}, {"CONTROLS", ""}, {"MAIN MENU", ""}};
constexpr int kColumns = 4;

// What to expect, under the cards. Three columns: heading and text.
struct Brief { const char* id; const char* columns[3][2]; };
const Brief kBriefs[] = {
    {"nominal", {{"WHAT HAPPENS", "Nine engines lift the rocket off the coast. The ship leaves the booster behind, circles the planet once and lands back at the base."},
                 {"THE DANGER", "None. This is how a flight should go."},
                 {"SUCCESS", "The ship stands on its pad and the crew walks out."}}},
    {"meteor-ascent", {{"WHAT HAPPENS", "About a minute after liftoff a 20 kg rock hits the booster at 500 m/s. It opens the oxygen tank, kills three of nine engines and starts a fire."},
                       {"THE CHOICE", "Escape at once: the crew lives, the ship is lost. Or hold on until the air is thin, split off and save both, if the booster lasts that long."},
                       {"SUCCESS", "The crew alive is worth 60 points and the ship home another 40. Carry on as if nothing happened and everyone dies."}}}};

// Only finished missions are offered. The rest still run by name from the command line.
const std::vector<int>& missions() {
    static const std::vector<int> list = [] {
        std::vector<int> ready;
        for (size_t i = 0; i < scenarios().size(); ++i) if (scenarios()[i].ready) ready.push_back(int(i));
        return ready;
    }();
    return list;
}
}  // namespace

int Menu::count() const {
    switch (page_) {
        case Page::Home: return int(std::size(kHome));
        case Page::Paused: return int(std::size(kPaused));
        case Page::Missions: return int(missions().size());
        default: return 0;
    }
}

Rectangle Menu::area(int i, const Hud& hud) const {
    const float w = float(hud.width), h = float(hud.height), u = h / 1080;
    if (page_ == Page::Missions) {
        const float gap = 22 * u, wide = std::min(w - 160 * u, 1720 * u), cw = (wide - gap * (kColumns - 1)) / kColumns, ch = 224 * u;
        return {w / 2 - wide / 2 + float(i % kColumns) * (cw + gap), 236 * u + float(i / kColumns) * (ch + gap), cw, ch};
    }
    return {104 * u, (page_ == Page::Home ? 500 : 400) * u + float(i) * 84 * u, 560 * u, 76 * u};
}

Choice Menu::choose() {
    if (page_ == Page::Missions) return {Choice::Mission, missions()[size_t(mission_)]};
    if (page_ == Page::Home) switch (selected_) {
        case 0: return {Choice::Mission, 0};
        case 1: go(Page::Missions); return {};
        case 2: go(Page::Controls); return {};
        default: return {Choice::Quit, 0};
    }
    if (page_ == Page::Paused) switch (selected_) {
        case 0: return {Choice::Resume, 0};
        case 1: return {Choice::Restart, 0};
        case 2: go(Page::Missions); return {};
        case 3: go(Page::Controls); return {};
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
    if (page_ == Page::Controls) {
        if (in.clicked || in.pressed(KEY_ENTER)) go(root_);
        return {};
    }
    const int n = count();
    int& at = page_ == Page::Missions ? mission_ : selected_;
    const int row = page_ == Page::Missions ? kColumns : 1;
    const int step = row < n ? row : 0;  // one row of missions: up and down have nowhere to go
    if (in.pressed(KEY_DOWN) || in.pressed(KEY_S)) at = (at + step) % n;
    if (in.pressed(KEY_UP) || in.pressed(KEY_W)) at = (at + n - step) % n;
    if (page_ == Page::Missions) {
        if (in.pressed(KEY_RIGHT) || in.pressed(KEY_D)) at = (at + 1) % n;
        if (in.pressed(KEY_LEFT) || in.pressed(KEY_A)) at = (at + n - 1) % n;
    }
    if (in.moved || in.clicked) for (int i = 0; i < n; ++i) {
        if (!CheckCollisionPointRec(in.mouse, area(i, hud))) continue;
        at = i;
        if (in.clicked) return choose();
    }
    if (in.pressed(KEY_ENTER) || in.pressed(KEY_KP_ENTER) || in.pressed(KEY_SPACE)) return choose();
    return {};
}

void Menu::draw(Hud& hud, float alpha) const {
    if (alpha <= 0 || !isOpen()) return;
    if (page_ == Page::Missions) drawMissions(hud, alpha);
    else if (page_ == Page::Controls) hud.drawHelp();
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
        if (on) DrawRectangleRec(r, Fade(WHITE, 0.95f * alpha));
        hud.text(e.label, r.x + (on ? 26 : 4) * u, r.y + 12 * u, 52, Fade(on ? kInk : kText, alpha), true);
        if (e.about[0]) hud.text(e.about, r.x + r.width - 26 * u, r.y + 23 * u, 28, Fade(on ? kInkDim : kDim, alpha), false, 1);
    }
    hud.text("Mouse or arrow keys, Enter to choose", 108 * u, h - 82 * u, 24, Fade(kDim, 0.85f * alpha));
}

void Menu::drawMissions(Hud& hud, float alpha) const {
    const float w = float(hud.width), h = float(hud.height), u = h / 1080;
    DrawRectangle(0, 0, int(w), int(h), Fade(Color{4, 6, 10, 255}, 0.58f * alpha));
    const float left = area(0, hud).x;
    hud.text("MISSION SELECT", left, 112 * u, 84, Fade(kText, alpha), true);
    for (int i = 0; i < count(); ++i) {
        const Rectangle r = area(i, hud);
        const bool on = i == mission_;
        DrawRectangleRec(r, on ? Fade(WHITE, 0.96f * alpha) : Fade(Color{10, 13, 18, 255}, 0.74f * alpha));
        DrawRectangleLinesEx(r, 1.5f * u, Fade(WHITE, (on ? 1.0f : 0.20f) * alpha));
        const Color main = Fade(on ? kInk : kText, alpha), soft = Fade(on ? kInkDim : kDim, alpha);
        char number[16];
        std::snprintf(number, sizeof number, "%02d", i + 1);
        const float x = r.x + 24 * u;
        hud.text(number, x, r.y + 18 * u, 26, soft, true);
        const Scenario& s = scenarios()[size_t(missions()[size_t(i)])];
        hud.text(s.start == StartPoint::Pad ? "FROM THE PAD" : "FROM ORBIT", r.x + r.width - 24 * u, r.y + 20 * u, 22, soft, false, 1);
        hud.text(s.title, x, r.y + 60 * u, 37, main, true);
        hud.paragraph(s.summary, x, r.y + 112 * u, 26, r.width - 48 * u, soft);
    }
    const Scenario& chosen = scenarios()[size_t(missions()[size_t(mission_)])];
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
    hud.text(root_ == Page::None ? "Enter to launch, Esc to go back to the flight" : "Enter to launch, Esc to go back", left, h - 82 * u, 24, Fade(kDim, 0.85f * alpha));
}

}  // namespace salvus
