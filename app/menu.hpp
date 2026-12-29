// Home page, mission select and pause menu. Decides nothing itself: it reports what was
// chosen and main.cpp acts on it.
#pragma once
#include <functional>
#include "hud.hpp"
#include "player.hpp"

namespace salvus {

struct Choice {
    enum What { Nothing, Mission, Travel, Resume, Restart, Home, Quit, Swap } what = Nothing;
    int mission = 0;          // index into scenarios(), or destinations() for Travel
};

class Menu {
public:
    enum class Page { None, Home, Missions, Worlds, Controls, Paused };
    struct Input {
        std::function<bool(int)> pressed;      // by raylib key code
        Vector2 mouse{-1, -1};
        bool moved = false, clicked = false;
    };

    void load(Texture2D logo);
    // The page to show first. Mission select and controls lead back to it.
    void open(Page root) { root_ = root; go(root); }
    // Mission select straight from a flight; Esc goes back to flying.
    void openMissions() { root_ = Page::None; go(Page::Missions); }
    void close() { open(Page::None); }
    Page page() const { return page_; }
    bool isOpen() const { return page_ != Page::None; }

    Choice update(const Input& in, const Hud& hud);
    void draw(Hud& hud, float alpha) const;

    Flier flier = Flier::Crew;        // who flies the next mission
    bool handsOn = false;             // the person is flying right now

private:
    void go(Page p) { page_ = p; onFliers_ = false; if (p != Page::Missions) selected_ = 0; if (p == Page::Worlds) world_ = 0; }
    int count() const;
    Rectangle area(int i, const Hud& hud) const;   // where entry i is on the screen
    Rectangle flierArea(int i, const Hud& hud) const;
    Choice choose();
    void drawWorlds(Hud& hud, float alpha) const;
    void drawFliers(Hud& hud, float alpha) const;
    void drawList(Hud& hud, float alpha) const;
    void drawMissions(Hud& hud, float alpha) const;

    Page root_ = Page::None, page_ = Page::None;
    int selected_ = 0, mission_ = 0, world_ = 0;
    bool onFliers_ = false;           // the arrow keys are on the row that says who flies
    Texture2D logo_{};
    Texture2D globes_{};           // one picture for each destination, side by side
};

}  // namespace salvus
