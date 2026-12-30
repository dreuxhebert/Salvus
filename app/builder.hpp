// The rocket builder: the design on its own launch pad by the sea, the parts and their settings around it, and what
// would happen if it flew. Test flights run from the same pad.
#pragma once
#include <deque>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include "flight_view.hpp"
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
    void build(Scene& scene, double dt, Frame& f);
    void draw(Hud& hud);
    View view() const { return view_; }
    bool typing() const { return ui_.typing(); }           // the keyboard belongs to a text field
    bool wantsHome = false;                                // the way back to the main menu was picked
    static std::filesystem::path folder();                 // where designs are kept

private:
    struct Step { rocket::Rocket design; std::string label; };
    enum class Dialog { None, Materials, Invent, Text, Real };

    void edit(const std::string& label, const std::function<void()>& change);
    void refresh();
    void swap(rocket::Rocket r, const std::string& label);  // a whole new design, can be undone
    void undo(bool back);
    int at(const std::string& id) const;
    rocket::Part* part() { return selected_ >= 0 && selected_ < int(design_.parts.size()) ? &design_.parts[size_t(selected_)] : nullptr; }
    void add(int tile);
    void remove(int i);
    void move(int from, int to);
    void fix(const rocket::Note& n);
    void save();
    void findSaved();

    void topBar();
    void leftPanel();
    void inspector();
    void partPanel(rocket::Part& p, float& y);
    void rocketPanel(float& y);
    void dock();
    void climb(const Ui::Box& b);
    void labels();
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
    int selected_ = -1, hovered_ = -1, dragged_ = -1;
    float grabbed_ = 0;
    uint64_t seed_ = 1;

    // Camera
    double yaw_ = 3.72, pitch_ = 0.07, zoom_ = 1, look_ = 0.5, clock_ = 0, height_ = 30, wide_ = 4;
    bool turning_ = false;
    Vector2 grabbedAt_{};
    float moved_ = 0;
    View view_;
    double aspect_ = 16.0 / 9;
    float freeX_ = 0, freeY_ = 0, freeW_ = 1, freeH_ = 1;    // the part of the screen that no panel covers

    float leftScroll_ = 0, rightScroll_ = 0, noteScroll_ = 0, dialogScroll_ = 0;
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
