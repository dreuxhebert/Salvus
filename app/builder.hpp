// The rocket builder: the design stands in an assembly hall, parts hang from the crane and snap on, and the panels tell
// what would happen if it flew. Test flights run from the pad by the sea that shows through the door.
// workshop.cpp has the shelf, the crane and the guided steps, builder.cpp the settings and the windows.
#pragma once
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <set>
#include <optional>
#include <string>
#include "flight_view.hpp"
#include "hall.hpp"
#include "home.hpp"
#include "salvus/shelf.hpp"
#include "rocket_model.hpp"
#include "ui.hpp"

namespace salvus {

class Builder {
public:
    // The name of a ready-made rocket, a file, or nothing for the last one worked on. False: there is no such design
    bool open(const std::string& what, std::string& error);
    void close();
    bool on() const { return on_; }
    bool flying() const { return flight_.on(); }
    FlightView& flight() { return flight_; }
    void testFlight(uint64_t seed);
    void select(int part) { selected_ = part; }
    void setLook(RocketModel::Look look) { model_.dress(look); refresh(); }
    void expert(bool on) { expert_ = on; }
    void turn(double yaw, double pitch, double zoom) { yaw_ += yaw; pitch_ += pitch; zoom_ = zoom; if (yaw != 0 || pitch != 0) flight_.look(yaw, pitch); flight_.zoom(zoom); }

    void input(const UiInput& in) { in_ = in; }
    void pass(double dt);
    void build(Scene& scene, const HomeScene& people, double dt, Frame& f);
    void photograph(const HomeScene& people, Renderer& small);     // the pictures on the shelf, one at a time. Before anything else is drawn
    bool hurry = false;                                    // all of them at once, for recordings
    int snaps() const { return snaps_; }                   // how many parts have locked on so far, for the sound
    int tune() const { return tune_; }                     // of the last one: parts put on in a row climb a scale
    bool sounds() const { return sounds_; }
    void start(const std::string& mode);                   // guided, free, or welcome for the choice between them
    void draw(Hud& hud);
    View view() const { return view_; }
    bool typing() const { return ui_.typing(); }           // the keyboard belongs to a text field
    bool wantsHome = false;                                // the way back to the main menu was picked
    static std::filesystem::path folder();                 // where designs are kept

private:
    struct Step { rocket::Rocket design; std::string label; };
    enum class Dialog { None, Engine, Materials, Invent, Text, Real, Before };
    enum class Mode { Welcome, Guided, Free };
    // What hangs from the crane
    struct Held {
        bool on = false, automatic = false;                // automatic: a click, so the crane does it alone
        const rocket::Ware* ware = nullptr;                // from the shelf,
        const rocket::RealPart* real = nullptr;            // or a piece of a real rocket,
        std::string from;                                  // or a part of this rocket, taken off
        rocket::Rocket before;                             // the design with it still on
        std::vector<rocket::Part> parts;
        std::vector<rocket::Branch> beside;                // what hung on it
        rocket::Report report;
        double height = 0, radius = 1, age = 0;
        Vec3 at, speed;                                    // its foot, from the middle of the stand
        int slot = -1, onto = -1;                          // in front of which part it would go, or onto which one
        bool bin = false;
        std::string what() const { return ware ? ware->name : real ? real->name : parts.empty() ? "" : parts[0].name; }
    };
    struct Spark { Vec3 pos, vel; double age, life; };

    void edit(const std::string& label, const std::function<void()>& change);
    void refresh();
    void swap(rocket::Rocket r, const std::string& label);  // a whole new design, can be undone
    void undo(bool back);
    int at(const std::string& id) const;
    // beside.cpp
    struct Hit { double far = 1e18; int part = -1, branch = -1, seat = 0; };
    rocket::Part* part();                                  // the one that is picked, on the main stack or beside it
    const rocket::Built* built() const;                    // the same, worked out
    rocket::Branch* side() { return side_ >= 0 && side_ < int(design_.branches.size()) ? &design_.branches[size_t(side_)] : nullptr; }
    static rocket::Part* partIn(rocket::Rocket& r, const std::string& id);
    void choose(const std::string& id);
    void chooseSide(int branch, int no);
    int shown() const;                                     // tells apart what is picked
    Hit aim(Vector2 mouse) const;
    static std::vector<rocket::Branch> strip(rocket::Rocket& r, const std::string& id);
    std::string freeSideId() const;
    std::string freePartId(const rocket::Branch& b) const;
    void hang(int what);
    void hangMenu();
    void sidePanel();
    void removeSide(int i);
    void removeSidePart(int k);
    double metres(const Vec3& at) const;
    void dragSide();
    void handles();
    void engineDialog(const Ui::Box& b);
    void shapeSettings(rocket::Part& p, float& y);
    bool holding() const { return ui_.dragging() || handle_ >= 0 || sideHeld_; }
    void remove(int i, bool whole = false);                // whole: everything of the real piece it belongs to
    void copy(int i);
    void move(int from, int to);
    void fix(const rocket::Note& n);
    void save();
    void keep();                                           // under its own name
    void openSaved(size_t i);
    void remember(bool write);                             // mode, sound and the like, between visits
    void findSaved();

    // workshop.cpp
    void topBar();
    void welcome();
    void emptyStand();
    void shelfPanel();
    void guidePanel();
    void footer();
    void views();
    void notes(const Ui::Box& b);
    void labels();
    void floating();
    void plusses();
    void snackbar();
    void holdingText();
    bool card(const Ui::Box& b, const std::string& picture, const std::string& name, const std::string& fact, const std::string& say, const std::string& tag, Color tone, bool lit, const std::vector<std::pair<const char*, double>>& bars = {});
    bool picture(const std::string& id, const Ui::Box& b);
    void hold(const rocket::Ware* w, const rocket::RealPart* real, bool automatic);
    void takeOff(int i);                                   // hang a part of the rocket from the crane
    void makeHeld(double width);
    double widthAt(int slot) const;
    Vec3 onPlane(Vector2 mouse) const;                     // the point under the mouse, as far away as the rocket
    void release();
    void drop();
    void letGo();                                          // put everything back as it was
    void aimCrane(double dt);
    void settleDown(double dt);
    void burst(double y, double r, double strength);
    int usual(const rocket::Ware* w, const rocket::RealPart* real) const;
    void put(const std::string& label, const std::function<void()>& change, double foot);     // what is new comes down from `foot`
    void swapPart(int i, const rocket::Ware& w);
    void attach(int i, const rocket::Ware& w);
    void bolt(int i, int more);
    void offer(const std::string& text, const std::string& button, std::function<void()> act);
    void checkFuel(int i);
    void openShelf(int slot);
    std::string freeId(const std::set<std::string>& taken = {}) const;
    const std::vector<rocket::RealPart>* realOnes();
    void setMode(Mode m);
    // Guided
    void guideTo(int step);
    void guidePick(const rocket::Ware& w, bool fromMouse);
    void guideBuild(const std::string& label, const std::set<std::string>& fresh, double foot);
    rocket::Wish guideWish(const rocket::Ware& w) const;
    std::vector<const rocket::Ware*> guideItems() const;
    bool stepDone(int step) const;
    std::string verdict(Color& tone) const;
    double cut(int side) const;                            // where the free part of the screen starts and ends

    void inspector();
    void partPanel(rocket::Part& p, float& y);
    void rocketPanel(float& y);
    void dock();
    void climb(const Ui::Box& b);
    void beforeDialog(const Ui::Box& b);
    void dialog();
    void materialsDialog(const Ui::Box& b);
    void inventDialog(const Ui::Box& b);
    void textDialog(const Ui::Box& b);
    void realDialog(const Ui::Box& b);
    void shortcuts();
    bool number(const std::string& id, float& y, const std::string& label, double& v, double lo, double hi, double step, const std::string& unit, const std::string& hint, int digits = -1);
    void heading(float& y, const std::string& s);
    void line(float& y, const std::string& a, const std::string& b, Color c);
    bool project(const Vec3& p, Vector2& out) const;
    int pick(Vector2 mouse) const;
    Vec3 foot() const { return Hall::kAt + Vec3{0, mountNow_, 0}; }
    double lift(size_t part) const { const auto it = lift_.find(design_.parts[part].id); return it == lift_.end() ? 0 : it->second; }
    int problem(int part) const;                            // 0 none, 1 something to look at, 2 it will not work

    bool on_ = false;
    rocket::Rocket design_;
    rocket::Report report_;
    RocketModel model_;
    FlightView flight_;
    Ui ui_;
    UiInput in_;
    std::deque<Step> past_, future_;
    bool live_ = false, dirty_ = false, expert_ = false, unsaved_ = false;
    std::string liveLabel_;
    double idle_ = 0;
    std::function<void()> later_;                           // a change that moves parts around waits until everything is drawn
    int selected_ = -1, hovered_ = -1;
    int side_ = -1, sideNo_ = 0, seat_ = 0;                 // a branch that is picked instead, its part, and the copy somebody clicked
    Hit over_;                                             // what is under the mouse
    bool sideHeld_ = false, hanging_ = false, uneven_ = false;
    int handle_ = -1, point_ = 0;                          // a point of the shape that is being pulled, and the one in the panel
    rocket::OwnEngine lookedAt_;                           // the engine of the window, and what came out of it
    double lookedBar_ = -1;
    rocket::InsideReport engineSeen_;
    float sideScroll_ = 0, column_ = -1;                   // column_: where the settings go, below 0: on the right

    Hall hall_;
    RocketModel padModel_, ghost_, studio_;
    Mode mode_ = Mode::Free;
    Held held_;
    std::map<std::string, double> lift_;                   // m each part is above its place
    std::set<std::string> landing_;                        // parts that have not locked on yet
    bool closing_ = false;                                 // what is above them still has to come down
    std::vector<Spark> sparks_;
    bool fuelMoved_ = false;
    double recUpper_ = 0, recLower_ = 0, fuelShown_ = 100;
    double flash_ = 0, mountNow_ = 4, sinceSnap_ = 99;
    Vec3 flashAt_, hook_{0, 20, 0}, camera_{0.5, 0.1, 0.8};
    int snaps_ = 0, tune_ = 0;
    bool sounds_ = true, walls_ = true, settled_ = true;
    int pressed_ = -1;                                     // a part under the mouse when the button went down
    const rocket::Ware* pressedWare_ = nullptr;
    const rocket::RealPart* pressedReal_ = nullptr;
    Vector2 pressedAt_{};
    bool shelfOpen_ = false, notesOpen_ = false, details_ = false, flightSettings_ = false, readyOpen_ = false;
    int tab_ = 0, slot_ = -1;                              // slot_: a joint somebody clicked, new parts go there
    float shelfScroll_ = 0;
    std::map<std::string, RenderTexture2D> pictures_;
    std::deque<std::string> wanted_;
    std::string snackText_, snackButton_;
    std::function<void()> snackAct_;
    double snackFor_ = 0;
    std::future<const std::vector<rocket::RealPart>*> realLoading_;
    const std::vector<rocket::RealPart>* real_ = nullptr;
    int step_ = 0;
    rocket::Wish wish_;
    rocket::Suggestion plan_;
    std::vector<std::pair<std::string, double>> metals_;   // what the whole rocket weighs in each
    std::string lastMode_;
    rocket::Rocket last_;                                  // from the last visit, for the welcome screen
    uint64_t seed_ = 1;

    // Camera
    double yaw_ = 3.72, pitch_ = 0.07, zoom_ = 1, look_ = 0.5, clock_ = 0, height_ = 30, wide_ = 4;
    bool turning_ = false;
    Vector2 grabbedAt_{};
    float moved_ = 0;
    View view_;
    double aspect_ = 16.0 / 9;
    float freeX_ = 0, freeY_ = 0, freeW_ = 1, freeH_ = 1;    // the part of the screen that no panel covers

    float rightScroll_ = 0, noteScroll_ = 0, dialogScroll_ = 0;
    float rightHeight_ = 0, noteHeight_ = 0;
    int seenPart_ = -2;
    Dialog dialog_ = Dialog::None;
    struct Choice { std::string id; double kg = 0, t = 0; };
    std::vector<Choice> choices_;                           // what the wall would weigh in every material
    std::string chosen_;
    bool resize_ = true;
    rocket::Material invented_;
    std::string text_, textError_;
    std::vector<std::filesystem::path> saved_;
    double thinnest_ = -1;                                  // mm, for the wall that is selected
};

}  // namespace salvus
