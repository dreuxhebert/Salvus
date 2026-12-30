#include "builder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace salvus {
using namespace rocket;
using namespace look;
namespace fs = std::filesystem;
namespace {
struct Tile { const char* name; const char* hint; };
const Tile kAdd[] = {
    {"Capsule", "Where the crew sits. The only part that comes home."},
    {"Cargo nose", "A smooth cover for a satellite or supplies."},
    {"Oxygen tank", "There is no air in space, so a rocket carries its own oxygen to burn the fuel with."},
    {"Fuel tank", "What the engines burn. It gets the fuel that the engines of this stage need."},
    {"Engines", "One to two hundred of them, with the frame that carries their push."},
    {"Separator", "Splits the rocket in two, so that an empty stage can be left behind."},
    {"Equipment", "Computers and batteries."},
    {"Ring", "A plain tube between two parts. It can change the width."},
    {"Fins", "Keep the rocket straight in thick air, like the feathers of an arrow. They go on the part you picked."},
    {"Thrusters", "Small rockets around the hull, to turn it or to push along. They go on the part you picked."}};

fs::path pathOf(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
std::string textOf(const fs::path& p) { const std::u8string s = p.u8string(); return {s.begin(), s.end()}; }
Color tone(unsigned c) { return {(unsigned char)(c >> 16 & 255), (unsigned char)(c >> 8 & 255), (unsigned char)(c & 255), 255}; }
bool readFile(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}
std::string safeName(const std::string& s) {     // for a file, on every system
    std::string o;
    for (char c : s) o += static_cast<unsigned char>(c) < 32 || std::string("<>:\"/\\|?*").find(c) != std::string::npos ? '-' : c;
    while (!o.empty() && (o.back() == '.' || o.back() == ' ')) o.pop_back();
    return o.empty() ? "rocket" : o;
}
}  // namespace

fs::path Builder::folder() {
    auto env = [](const char* n) { const char* v = std::getenv(n); return std::string(v ? v : ""); };
    if (const std::string s = env("SALVUS_ROCKETS"); !s.empty()) return s;
#ifdef _WIN32
    if (const std::string s = env("APPDATA"); !s.empty()) return fs::path(s) / "Salvus" / "rockets";
#endif
    if (const std::string s = env("XDG_DATA_HOME"); !s.empty()) return fs::path(s) / "salvus" / "rockets";
    if (const std::string s = env("HOME"); !s.empty()) return fs::path(s) / ".local" / "share" / "salvus" / "rockets";
    return "rockets";
}

void Builder::findSaved() {
    saved_.clear();
    std::error_code e;
    for (fs::directory_iterator it(folder(), e), end; !e && it != end; it.increment(e))
        if (it->path().extension() == ".json" && it->path().filename() != "last.json") saved_.push_back(it->path());
    std::sort(saved_.begin(), saved_.end());
}

bool Builder::open(const std::string& what, std::string& error) {
    Rocket r;
    std::string text;
    bool found = false;
    if (what.empty()) {
        std::string ignore;
        found = readFile(folder() / "last.json", text) && read(text, r, ignore);
        if (!found) { r = ready("small"); found = true; }
    } else {
        for (const Ready& q : readyMade()) if (what == q.id) { r = ready(what); found = true; }
        if (what == "empty") { r = {}; found = true; }
        if (!found) {
            if (!readFile(pathOf(what), text)) { error = "There is no design called '" + what + "'."; return false; }
            if (!read(text, r, error)) return false;
        }
    }
    design_ = r;
    past_.clear(); future_.clear();
    selected_ = -1; yaw_ = 3.72; pitch_ = 0.07; zoom_ = 1; look_ = 0.5;
    on_ = true; wantsHome = false; unsaved_ = false; dialog_ = Dialog::None;
    flight_.stop();
    ui_.letGo();
    findSaved();
    refresh();
    height_ = std::max(16.0, report_.height + model_.mount() * 0.6); wide_ = 5;
    freeX_ = -0.042f; freeY_ = 0.119f; freeW_ = 0.63f; freeH_ = 0.637f;       // of a 16:9 screen, until the first picture is drawn
    return true;
}
void Builder::close() {
    if (on_ && unsaved_) save();
    on_ = false;
    flight_.stop();
}
void Builder::save() {                          // what is on the table, so that nothing is ever lost
    std::error_code e;
    fs::create_directories(folder(), e);
    std::ofstream(folder() / "last.json", std::ios::binary) << write(design_);
    unsaved_ = false;
}

void Builder::refresh() {
    tidy(design_);
    if (selected_ >= int(design_.parts.size())) selected_ = -1;
    report_ = analyze(design_);
    model_.make(design_, report_);
    dirty_ = false;
    thinnest_ = -1;
}

// ---- Changing things -----------------------------------------------------------------------------

void Builder::edit(const std::string& label, const std::function<void()>& change) {
    if (!(live_ && ui_.dragging() && liveLabel_ == label)) {
        past_.push_back({design_, label});
        if (past_.size() > 200) past_.pop_front();
        future_.clear();
    }
    live_ = ui_.dragging(); liveLabel_ = label;
    change();
    dirty_ = unsaved_ = true; idle_ = 0;
}
void Builder::swap(Rocket r, const std::string& label) { later_ = [this, r = std::move(r), label] { edit(label, [&] { design_ = r; }); selected_ = -1; zoom_ = 1; look_ = 0.5; }; }
void Builder::undo(bool back) {
    std::deque<Step>&a = back ? past_ : future_, &b = back ? future_ : past_;
    if (a.empty()) return;
    Step s = std::move(a.back());
    a.pop_back();
    b.push_back({design_, s.label});
    const std::string id = part() ? part()->id : "";
    design_ = std::move(s.design);
    selected_ = at(id);
    dirty_ = unsaved_ = true; idle_ = 0;
    ui_.toast((back ? "Undid: " : "Again: ") + s.label);
}
int Builder::at(const std::string& id) const {
    for (size_t i = 0; i < design_.parts.size(); ++i) if (!id.empty() && design_.parts[i].id == id) return int(i);
    return -1;
}

void Builder::add(int tile) {
    later_ = [this, tile] {
        std::vector<Part>& v = design_.parts;
        const int n = int(v.size());
        if (tile >= 8) {                          // fins and thrusters go on a part
            int on = selected_;
            if (on < 0) for (int i = 0; i < n; ++i) if (tile == 8 ? v[size_t(i)].kind == Kind::Engines : v[size_t(i)].kind == Kind::Bay || v[size_t(i)].kind == Kind::Ring || v[size_t(i)].kind == Kind::Separator) { on = i; if (tile == 9) break; }
            if (on < 0) { ui_.toast("Pick the part that should get them first"); return; }
            Part& p = v[size_t(on)];
            if (tile == 8) edit("Fins on " + p.name, [&] { if (p.fins.n < 1) { p.fins.n = 4; p.fins.span = std::round(p.d * 3) / 10; p.fins.root = std::min(p.L, std::round(p.d * 7) / 10); p.fins.tip = std::round(p.d * 3.5) / 10; } else p.fins.n += 1; });
            else edit("Thrusters on " + p.name, [&] { p.jets.n = p.jets.n < 1 ? 4 : p.jets.n + 4; });
            selected_ = on;
            return;
        }
        const Kind kinds[] = {Kind::Capsule, Kind::Nose, Kind::Tank, Kind::Tank, Kind::Engines, Kind::Separator, Kind::Bay, Kind::Ring};
        const Kind k = kinds[tile];
        // A sensible place: noses on top, everything else under the part that is picked, or into the lowest stage
        int to = n;
        if (k == Kind::Capsule || k == Kind::Nose) to = 0;
        else if (selected_ >= 0) to = selected_ + (v[size_t(selected_)].kind == Kind::Engines && k != Kind::Separator && k != Kind::Engines ? 0 : 1);       // nothing goes under engines but the next stage
        else if (k == Kind::Engines) to = n;
        else if (k == Kind::Separator) to = n;
        else { to = n; if (n && v.back().kind == Kind::Engines) to = n - 1; }
        const double d = n ? v[size_t(clamp(to - 1, 0, n - 1))].kind == Kind::Capsule && to < n ? v[size_t(to)].d : v[size_t(clamp(to - 1, 0, n - 1))].d : 4;
        Fluid f = tile == 3 ? Fluid::Methane : Fluid::Oxygen;
        if (tile == 3) { for (int i = to; i < n; ++i) if (v[size_t(i)].kind == Kind::Engines) { f = engineOf(v[size_t(i)]).fuel; break; } }
        if (k == Kind::Engines) { for (int i = to - 1; i >= 0 && v[size_t(i)].kind != Kind::Separator && v[size_t(i)].kind != Kind::Engines; --i) if (v[size_t(i)].kind == Kind::Tank && v[size_t(i)].fluid != Fluid::Oxygen) f = v[size_t(i)].fluid; if (f == Fluid::Oxygen) f = Fluid::Methane; }
        Part p = make(k, d, f);
        for (int i = 1; ; ++i) { p.id = "n" + std::to_string(i); if (at(p.id) < 0) break; }
        edit("Added " + p.name, [&] { v.insert(v.begin() + to, p); });
        selected_ = to;
    };
}
void Builder::remove(int i) {
    if (i < 0 || i >= int(design_.parts.size())) return;
    later_ = [this, i] { edit("Took out " + design_.parts[size_t(i)].name, [&] { design_.parts.erase(design_.parts.begin() + i); }); selected_ = std::min(i, int(design_.parts.size()) - 1); };
}
void Builder::move(int from, int to) {           // to: in front of which part, before it is taken out
    const int n = int(design_.parts.size());
    if (from < 0 || from >= n || to < 0 || to > n || to == from || to == from + 1) return;
    later_ = [this, from, to] {
        edit("Moved " + design_.parts[size_t(from)].name, [&] { Part p = design_.parts[size_t(from)]; design_.parts.erase(design_.parts.begin() + from); design_.parts.insert(design_.parts.begin() + (to > from ? to - 1 : to), p); });
        selected_ = to > from ? to - 1 : to;
    };
}
void Builder::fix(const rocket::Note& n) {
    later_ = [this, n] {
        const double before = report_.dry;
        edit(label(n.fix.what), [&] { apply(design_, n); });
        refresh();
        const double d = report_.dry - before;
        ui_.toast(std::abs(d) < 3 ? "Done" : "Done. " + weight(std::abs(d)) + (d > 0 ? " heavier" : " lighter"));
    };
}

void Builder::testFlight(uint64_t seed) {
    if (!report_.canFly()) {
        for (const rocket::Note& n : report_.notes) if (n.blocks) { ui_.toast(n.title); return; }
        ui_.toast("It needs engines, and tanks with oxygen and fuel for them");
        return;
    }
    dialog_ = Dialog::None;
    if (model_.look() != RocketModel::Look::Painted) { model_.dress(RocketModel::Look::Painted); refresh(); }
    ui_.letGo();
    flight_.start(design_, report_, seed, model_);
}

int Builder::problem(int i) const {
    int worst = 0;
    for (const rocket::Note& n : report_.notes) if (n.part == design_.parts[size_t(i)].id) worst = std::max(worst, n.stop ? 2 : 1);
    return worst;
}

// ---- The picture ----------------------------------------------------------------------------------

void Builder::pass(double dt) {
    clock_ += dt;
    idle_ += dt;
    if (flight_.on()) flight_.pass(dt);
    else if (unsaved_ && idle_ > 1.5) save();
}

void Builder::build(Scene& scene, double dt, Frame& f) {
    if (flight_.on()) { flight_.build(scene, model_, dt, f); view_ = f.view; return; }
    // The camera walks round the rocket. What is in the middle of the free part of the screen stays there
    const double tall = std::max(16.0, report_.height + model_.mount() * 0.6);
    double most = 2;
    for (const Part& p : design_.parts) most = std::max(most, p.d + (p.fins.n > 0 ? 2 * p.fins.span : 0));
    height_ += (tall - height_) * std::min(1.0, dt * 6);
    wide_ += (most - wide_) * std::min(1.0, dt * 6);
    View v;
    v.fov = 38;
    const double t = std::tan(v.fov * kDeg / 2);
    const double d = std::max(height_ / (2 * t * freeH_ * 0.86), (wide_ * 1.5 + 4) / (2 * t * aspect_ * freeW_)) * zoom_ + wide_ / 2;
    const Vec3 aim = kPad + Vec3{0, model_.mount() * 0.4 + height_ * look_, 0};
    const Vec3 dir{std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_), -std::cos(pitch_) * std::cos(yaw_)};
    v.pos = aim + dir * d;
    if (v.pos.y < 1.5) v.pos.y = 1.5;
    const Vec3 to = normalize(aim - v.pos), right = normalize(cross(to, {0, 1, 0})), up = cross(right, to);
    v.forward = normalize(to - right * (freeX_ * t * aspect_) - up * (freeY_ * t));
    f.view = view_ = v;
    f.base = kPad;
    f.time = clock_;
    scene.place(v, f);
    f.flood *= 0.45;                                        // the camera looks down on the lit concrete here
    f.shadowCentre = kPad + Vec3{0, tall * 0.45, 0};
    f.shadowRadius = std::max(34.0, model_.tower() * 0.75);
    model_.addPad(f, 1);
    const RocketModel::Look look = model_.look();
    const double cut = std::atan2(v.pos.z - kPad.z, v.pos.x - kPad.x);
    model_.add(f, {kPad + Vec3{0, model_.mount(), 0}, {}}, 0, 0, int(design_.parts.size()) - 1, model_.motors(), cut, [&](int i, DrawItem& d) {
        if (look == RocketModel::Look::Strength) { d.tint = report_.climb.any ? RocketModel::color(std::min(9.0, report_.parts[size_t(i)].worst * 1.4)) : Vec3{0.2, 0.2, 0.22}; d.tinted = 0.88; }
        else if (i == selected_) { d.tint = {0.16, 0.42, 0.85}; d.tinted = 0.20; }
        else if (i == hovered_) { d.tint = {0.5, 0.6, 0.8}; d.tinted = 0.14; }
    });
}

bool Builder::project(const Vec3& p, Vector2& out) const {
    const Vec3 right = normalize(cross(view_.forward, view_.up)), up = cross(right, view_.forward), q = p - view_.pos;
    const double z = dot(q, view_.forward), t = std::tan(view_.fov * kDeg / 2);
    if (z < 0.1) return false;
    out = {float((dot(q, right) / z / t / aspect_ * 0.5 + 0.5) * ui_.width()), float((0.5 - dot(q, up) / z / t * 0.5) * 1080)};
    return true;
}
int Builder::pick(Vector2 m) const {              // the first part a line from the eye through the mouse goes into
    const Vec3 right = normalize(cross(view_.forward, view_.up)), up = cross(right, view_.forward);
    const double t = std::tan(view_.fov * kDeg / 2);
    const Vec3 d = normalize(view_.forward + right * ((m.x / ui_.width() * 2 - 1) * t * aspect_) + up * ((1 - m.y / 540) * t)), o = view_.pos - kPad - Vec3{0, model_.mount(), 0};
    int best = -1;
    double near = 1e18;
    for (size_t i = 0; i < report_.parts.size(); ++i) {
        const Built& b = report_.parts[i];
        const double R = std::max(b.R, 0.4), a = d.x * d.x + d.z * d.z, h = o.x * d.x + o.z * d.z, c = o.x * o.x + o.z * o.z - R * R, s = h * h - a * c;
        const double low = b.y0 - (b.hasEngine ? std::max(0.0, b.e.len - (b.y1 - b.y0) * 0.35) : 0);
        if (s < 0) continue;
        const double k = (-h - std::sqrt(s)) / a, y = o.y + d.y * k;
        if (k > 0 && k < near && y >= low && y <= b.y1) { near = k; best = int(i); }
    }
    return best;
}

// ---- The screen -------------------------------------------------------------------------------------

void Builder::draw(Hud& hud) {
    aspect_ = double(hud.width) / hud.height;
    ui_.begin(hud, in_);
    if (!ui_.dragging()) live_ = false;
    if (flight_.on()) {
        flight_.keys([&](int k) { return in_.hit(k); });
        const FlightView::Wish w = in_.hit(KEY_ESCAPE) || in_.hit(KEY_BACKSPACE) ? FlightView::Wish::Back : in_.hit(KEY_R) ? FlightView::Wish::Again : flight_.draw(ui_);
        if ((in_.down || in_.turning) && ui_.onNothing()) flight_.look(in_.moved.x * 0.005 / ui_.unit(), in_.moved.y * 0.005 / ui_.unit());
        if (in_.wheel != 0 && ui_.onNothing()) flight_.zoom(std::pow(0.88, in_.wheel));
        ui_.end();
        if (w == FlightView::Wish::Again) flight_.start(design_, report_, seed_, model_);
        if (w == FlightView::Wish::Back || w == FlightView::Wish::Fix) {
            const TestFlight::Ending e = flight_.flight()->ending();
            flight_.stop();
            if (e.over && e.part >= 0) selected_ = e.part;
            if (w == FlightView::Wish::Fix && e.fix.what != Fix::None) { rocket::Note n; n.part = design_.parts[size_t(e.part)].id; n.fix = e.fix; fix(n); }
        }
    } else {
        const float W = ui_.width(), x0 = 316, x1 = W - 396;       // between the panels
        freeW_ = (x1 - x0) / W; freeH_ = (820.0f - 132) / 1080;
        freeX_ = float((x0 + x1) / W - 1); freeY_ = 1 - (820.0f + 132) / 1080;
        const bool open = dialog_ != Dialog::None;                 // the click that opens a window is not one inside it
        labels();
        leftPanel();
        inspector();
        dock();
        topBar();
        if (open) dialog();
        else if (!ui_.typing() && !ui_.listOpen()) shortcuts();
        // The space in between belongs to the rocket
        const bool free = ui_.onNothing() && dialog_ == Dialog::None;
        hovered_ = free && !turning_ ? pick(ui_.mouse()) : -1;
        if (in_.pressed && free) { turning_ = true; moved_ = 0; grabbedAt_ = in_.at; }
        if (turning_ || (in_.turning && free)) {
            moved_ += std::abs(in_.moved.x) + std::abs(in_.moved.y);
            if (moved_ > 5 || in_.turning) {
                yaw_ += in_.moved.x * 0.006 / ui_.unit();
                if (in_.turning) look_ = clamp(look_ + in_.moved.y * 0.0012 * zoom_ / ui_.unit(), 0, 1); else pitch_ = clamp(pitch_ + in_.moved.y * 0.005 / ui_.unit(), -0.12, 1.45);
            }
        }
        if (turning_ && !in_.down) { turning_ = false; if (moved_ <= 5) { selected_ = pick({grabbedAt_.x / ui_.unit(), grabbedAt_.y / ui_.unit()}); } }
        if (in_.wheel != 0 && free) zoom_ = clamp(zoom_ * std::pow(0.88, in_.wheel), 0.06, 6);
        ui_.end();
    }
    if (later_) { const std::function<void()> f = std::move(later_); later_ = nullptr; f(); }
    if (dirty_) refresh();
}

void Builder::shortcuts() {
    if (in_.ctrl) {
        if (in_.hit(KEY_Z)) undo(!in_.shift);
        if (in_.hit(KEY_Y)) undo(false);
        if (in_.hit(KEY_D) && part()) { const int i = selected_; later_ = [this, i] { Part p = design_.parts[size_t(i)]; for (int k = 1; ; ++k) { p.id = "n" + std::to_string(k); if (at(p.id) < 0) break; } edit("Copied " + p.name, [&] { design_.parts.insert(design_.parts.begin() + i + 1, p); }); selected_ = i + 1; }; }
        return;
    }
    const int n = int(design_.parts.size());
    if (in_.hit(KEY_DOWN) && n) selected_ = std::min(n - 1, selected_ + 1);
    if (in_.hit(KEY_UP) && n) selected_ = std::max(0, selected_ - 1);
    if (in_.hit(KEY_DELETE)) remove(selected_);
    if (in_.hit(KEY_ENTER)) testFlight(++seed_);
    if (in_.hit(KEY_ESCAPE)) { if (selected_ >= 0) selected_ = -1; else wantsHome = true; }
}

void Builder::labels() {
    // Rings around the part that is picked, with its name
    for (int which : {hovered_, selected_}) {
        if (which < 0 || which >= int(report_.parts.size()) || (which == hovered_ && which == selected_)) continue;
        const Built& b = report_.parts[size_t(which)];
        const bool main = which == selected_;
        const Color c = main ? kBlue : Fade(kText, 0.7f);
        const Vec3 foot = kPad + Vec3{0, model_.mount(), 0}, eye = view_.pos - foot;
        float right = 0, mid = 0;
        for (int e = 0; e < 2; ++e) {
            const double r = (e ? b.top : b.R) * 1.012 + 0.02, y = e ? b.y1 : b.y0;
            Vector2 last{};
            bool had = false;
            for (int k = 0; k <= 72; ++k) {
                const double a = 2 * kPi * k / 72;
                const Vec3 q{r * std::cos(a), y, r * std::sin(a)};
                Vector2 at{};
                const bool seen = dot(Vec3{q.x, 0, q.z}, Vec3{eye.x, 0, eye.z}) > r * r * 0.98 && project(foot + q, at);
                if (seen && had) ui_.line(last.x, last.y, at.x, at.y, c, main ? 2.5f : 1.5f);
                if (seen) right = std::max(right, at.x);
                last = at; had = seen;
            }
        }
        Vector2 m{};
        if (!project(foot + Vec3{0, (b.y0 + b.y1) / 2, 0}, m) || right <= 0) continue;
        mid = std::clamp(m.y, 150.0f, 800.0f);
        const std::string name = design_.parts[size_t(which)].name, w = weight(b.dry + b.prop) + (b.prop > 0 ? " with what is in it" : "");
        const float wide = std::max(ui_.wide(name, 23, true), ui_.wide(w, 18)) + 28, x = std::min(right + 34, ui_.width() - 396 - wide - 6);
        ui_.line(right + 5, mid, x, mid, c, 1.5f);
        ui_.rect({x, mid - 28, wide, 56}, kPanel, 7);
        ui_.text(name, x + 14, mid - 25, 23, kText, true);
        ui_.text(w, x + 14, mid + 2, 18, kDim);
    }
}

void Builder::topBar() {
    const float W = ui_.width();
    const Ui::Box bar{12, 12, W - 24, 56};
    ui_.area(bar); ui_.rect(bar, kPanel, 10);
    ui_.text("ROCKET BUILDER", 32, 25, 27, kText, true);
    // Designs
    std::vector<std::string> options;
    for (const Ready& r : readyMade()) options.push_back(std::string(r.name) + "|" + (std::string(r.id) == "small" ? "easy start" : std::string(r.id) == "saturn" ? "a real rocket" : "ready-made"));
    options.push_back("Start from scratch|empty pad");
    for (const fs::path& p : saved_) options.push_back(textOf(p.stem()) + "|saved");
    int now = -1;
    ui_.rect({236, 22, 330, 36}, kRaised, 6);
    if (ui_.list("designs", {236, 22, 330, 36}, "", options, now) && now >= 0) {
        const int ready = int(readyMade().size());
        if (now < ready) swap(rocket::ready(readyMade()[size_t(now)].id), std::string("Opened ") + readyMade()[size_t(now)].name);
        else if (now == ready) swap({}, "Started from scratch");
        else {
            std::string text, error;
            Rocket r;
            if (readFile(saved_[size_t(now - ready - 1)], text) && read(text, r, error)) swap(r, "Opened " + r.name);
            else ui_.toast("That file is not a design. " + error);
        }
    }
    ui_.text(ui_.cut(design_.name, 23, 270, true), 250, 28, 23, kText, true);
    ui_.hint({236, 22, 330, 36}, "Ready-made rockets, an empty pad, and the designs you saved.");
    if (ui_.button({576, 22, 70, 36}, "Undo", Ui::Style::Plain, !past_.empty(), 20)) undo(true);
    if (!past_.empty()) ui_.hint({576, 22, 70, 36}, "Takes back: " + past_.back().label + ". Ctrl Z");
    if (ui_.button({652, 22, 70, 36}, "Redo", Ui::Style::Plain, !future_.empty(), 20)) undo(false);
    if (ui_.button({728, 22, 70, 36}, "Save", Ui::Style::Plain, true, 20)) {
        std::error_code e;
        fs::create_directories(folder(), e);
        const fs::path p = folder() / pathOf(safeName(design_.name) + ".json");
        std::ofstream f(p, std::ios::binary);
        f << write(design_);
        ui_.toast(f ? "Saved as " + design_.name : "Could not write " + textOf(p));
        f.close();
        findSaved();
    }
    ui_.hint({728, 22, 70, 36}, "Keeps this rocket in the list under its name. Click the name at the top right to change it.");
    const float r = W - 24;
    if (ui_.button({r - 170, 20, 160, 40}, "TEST FLIGHT", Ui::Style::Main, report_.canFly(), 24)) testFlight(++seed_);
    ui_.hint({r - 170, 20, 160, 40}, "Fly it for real from here. The builder does not stop you if something is wrong: you will see what happens. Enter");
    if (ui_.button({r - 258, 22, 78, 36}, "Menu", Ui::Style::Plain, true, 20)) wantsHome = true;
    if (ui_.button({r - 372, 22, 106, 36}, "As text", Ui::Style::Plain, true, 20)) { dialog_ = Dialog::Text; text_ = write(design_); textError_.clear(); dialogScroll_ = 0; }
    ui_.hint({r - 372, 22, 106, 36}, "The whole rocket as plain text, to copy, share, or hand to an AI. An AI builds with exactly this.");
    if (ui_.button({r - 510, 22, 130, 36}, "How real is it?", Ui::Style::Plain, true, 20)) { dialog_ = Dialog::Real; dialogScroll_ = 0; }
    const int level = ui_.choice({r - 688, 21, 168, 38}, {"Basic", "Expert"}, expert_ ? 1 : 0, 20);
    expert_ = level == 1;
    ui_.hint({r - 688, 21, 168, 38}, "Expert shows every number there is: ribs, seams, throttle limits, wind.");

    // How to look at it
    const float mid = (316 + W - 396) / 2;
    const Ui::Box modes{mid - 270, 80, 540, 42};
    ui_.area(modes);
    const int look = ui_.choice({modes.x, modes.y, 470, 42}, {"Painted", "Bare metal", "Inside", "Strength"}, int(model_.look()), 20);
    if (look != int(model_.look())) { model_.dress(RocketModel::Look(look)); dirty_ = true; }
    ui_.hint({modes.x, modes.y, 470, 42}, "Inside cuts it open. Strength colours every part by its weakest spot: blue and green have room to spare, amber is close to the limit, red breaks.");
    if (ui_.button({modes.x + 478, modes.y, 62, 42}, "Fit", Ui::Style::Plain, true, 20)) { zoom_ = 1; look_ = 0.5; pitch_ = 0.07; yaw_ = 3.72; }
}

// ---- Left: parts --------------------------------------------------------------------------------------

namespace {
void icon(Ui& ui, int k, float x, float y) {      // 24 x 24
    const Color c{205, 211, 219, 255};
    auto l = [&](float a, float b, float d, float e) { ui.line(x + a, y + b, x + d, y + e, c, 1.8f); };
    auto box = [&](float a, float b, float w, float h) { ui.frame({x + a, y + b, w, h}, c, 1, 1.8f); };
    switch (k) {
        case 0: l(8, 3, 16, 3); l(8, 3, 3, 20); l(16, 3, 21, 20); l(3, 20, 21, 20); ui.disc(x + 12, y + 11, 2.2f, c); break;
        case 1: l(12, 1, 6, 11); l(12, 1, 18, 11); l(6, 11, 6, 22); l(18, 11, 18, 22); l(6, 22, 18, 22); break;
        case 2: ui.rect({x + 5, y + 9, 14, 12}, tone(info(Fluid::Oxygen).color), 3); ui.frame({x + 5, y + 2, 14, 19}, c, 6, 1.8f); break;
        case 3: ui.rect({x + 5, y + 9, 14, 12}, tone(info(Fluid::Kerosene).color), 3); ui.frame({x + 5, y + 2, 14, 19}, c, 6, 1.8f); break;
        case 4: box(3, 2, 18, 7); l(7, 9, 4, 21); l(10, 9, 11, 21); l(4, 21, 11, 21); l(14, 9, 13, 21); l(17, 9, 20, 21); l(13, 21, 20, 21); break;
        case 5: box(4, 2, 16, 7); box(4, 15, 16, 7); l(12, 10, 12, 14); break;
        case 6: box(3, 5, 18, 14); box(6, 9, 4, 6); box(14, 9, 4, 6); break;
        case 7: box(3, 7, 18, 10); l(3, 7, 9, 17); l(9, 17, 15, 7); l(15, 7, 21, 17); break;
        case 8: box(9, 1, 6, 21); l(9, 9, 2, 17); l(2, 17, 2, 22); l(2, 22, 9, 20); l(15, 9, 22, 17); l(22, 17, 22, 22); l(22, 22, 15, 20); break;
        default: box(9, 2, 6, 20); l(9, 10, 5, 7); l(9, 12, 5, 15); l(5, 7, 5, 15); l(15, 10, 19, 7); l(15, 12, 19, 15); l(19, 7, 19, 15); break;
    }
}
}  // namespace

void Builder::leftPanel() {
    const Ui::Box b{12, 80, 292, 988};
    ui_.area(b); ui_.rect(b, kPanel, 10);
    ui_.text("Add a part", 28, 92, 22, kDim);
    for (int i = 0; i < 10; ++i) {
        const Ui::Box t{24.0f + float(i % 2) * 137, 122.0f + float(i / 2) * 44, 131, 39};
        const bool over = ui_.hover(t);
        ui_.rect(t, over ? kHover : kRaised, 6);
        icon(ui_, i, t.x + 9, t.y + 7);
        ui_.text(kAdd[i].name, t.x + 41, t.y + 9, 19, kText);
        ui_.hint(t, kAdd[i].hint);
        if (ui_.click(t)) add(i);
    }
    float top = 350;
    ui_.text("The rocket, top to bottom", 28, top, 22, kDim);
    const Ui::Box area{16, top + 30, 284, 988 + 80 - top - 40};
    const int n = int(design_.parts.size());
    if (!n) ui_.paragraph("Nothing yet. A rocket needs a nose or a capsule, an oxygen tank, a fuel tank and engines, in that order from the top.", 28, area.y + 6, 20, 256, kDim);
    float y = area.y - leftScroll_, whole = 0;
    ui_.scissor(area);
    int into = -1;
    for (int i = 0; i < n; ++i) {
        const Part& p = design_.parts[size_t(i)];
        const Built& o = report_.parts[size_t(i)];
        if (report_.stages.size() > 1 && (i == 0 || o.stage != report_.parts[size_t(i - 1)].stage)) { ui_.text("Stage " + std::to_string(o.stage), 28, y + 5, 18, kFaint); y += 28; whole += 28; }
        const Ui::Box r{20, y, 276, 36};
        const bool over = ui_.hover(r);
        if (i == selected_) ui_.rect(r, kActive, 6); else if (over || i == hovered_) ui_.rect(r, kRaised, 6);
        const Color ink = i == selected_ ? kInk : kText;
        ui_.rect({r.x + 9, r.y + 9, 9, 18}, tone(materialOf(design_, p.wall.mat).color), 2);
        const int bad = problem(i);
        ui_.text(ui_.cut(p.name, 21, bad ? 142.0f : 160.0f), r.x + 27, r.y + 7, 21, ink);
        if (bad) ui_.disc(r.x + 186, r.y + 18, 5, bad == 2 ? kBad : kWarn);
        ui_.text(weight(o.dry), r.x + 267, r.y + 9, 18, i == selected_ ? Color{70, 74, 80, 255} : kDim, false, 1);
        if (over && in_.pressed) { selected_ = i; dragged_ = i; grabbed_ = ui_.mouse().y; }
        if (ui_.mouse().y < y + 18 && into < 0) into = i;
        y += 38; whole += 38;
    }
    if (into < 0) into = n;
    if (dragged_ >= 0 && in_.down && std::abs(ui_.mouse().y - grabbed_) > 14) {     // dragging it to another place
        float ly = area.y - leftScroll_;
        for (int i = 0; i < into; ++i) { if (report_.stages.size() > 1 && (i == 0 || report_.parts[size_t(i)].stage != report_.parts[size_t(i - 1)].stage)) ly += 28; ly += 38; }
        ui_.rect({24, ly - 2, 268, 4}, kBlue, 2);
    }
    ui_.endScissor();
    if (dragged_ >= 0 && !in_.down) { if (std::abs(ui_.mouse().y - grabbed_) > 14) move(dragged_, into); dragged_ = -1; }
    if (ui_.hover(area) && in_.wheel != 0) leftScroll_ -= in_.wheel * 50;
    leftScroll_ = std::clamp(leftScroll_, 0.0f, std::max(0.0f, whole - area.h + 10));
}

// ---- Right: settings ------------------------------------------------------------------------------------

bool Builder::number(const std::string& id, float& y, const std::string& label, double& v, double lo, double hi, double step, const std::string& unit, const std::string& hint, int digits) {
    const float x = ui_.width() - 384 + 18, w = 372 - 36;
    if (v > hi) hi = v * 1.2;                     // typed further than the slider goes
    double q = v;
    const Ui::Change c = ui_.slider(id, {x, y, w, 54}, label, q, lo, hi, step, unit, digits);
    ui_.hint({x, y, 210, 28}, hint);
    y += 60;
    if (c == Ui::Change::None) return false;
    edit(label + (part() ? " of " + part()->name : ""), [&] { v = q; });
    return true;
}
void Builder::heading(float& y, const std::string& s) {
    const float x = ui_.width() - 384;
    y += 8;
    ui_.line(x + 18, y, x + 354, y, kLine);
    ui_.text(s, x + 18, y + 10, 23, kText, true);
    y += 44;
}
void Builder::line(float& y, const std::string& a, const std::string& b, Color c) {
    const float x = ui_.width() - 384;
    ui_.text(a, x + 18, y, 20, kDim);
    ui_.text(b, x + 354, y, 20, c, false, 1);
    y += 26;
}

void Builder::inspector() {
    const float x = ui_.width() - 384;
    const Ui::Box b{x, 80, 372, 988};
    ui_.area(b); ui_.rect(b, kPanel, 10);
    if (selected_ != seenPart_) { rightScroll_ = 0; seenPart_ = selected_; }
    Part* p = part();
    std::string name = p ? p->name : design_.name;
    if (ui_.field(p ? "part-" + p->id : "rocket", {x + 12, 90, 348, 42}, name) == Ui::Change::Done && !name.empty() && name != (p ? p->name : design_.name))
        edit("Renamed " + (p ? p->name : design_.name), [&] { (p ? p->name : design_.name) = name; });
    const Ui::Box inside{x, 138, 372, 988 - 66};
    ui_.scissor(inside);
    float y = 142 - rightScroll_;
    const float from = y;
    if (p) partPanel(*p, y); else rocketPanel(y);
    ui_.endScissor();
    rightHeight_ = y - from;
    if (ui_.hover(inside) && in_.wheel != 0) rightScroll_ -= in_.wheel * 60;
    const float room = std::max(0.0f, rightHeight_ - inside.h + 16);
    rightScroll_ = std::clamp(rightScroll_, 0.0f, room);
    if (room > 0) { const float h = inside.h * inside.h / (rightHeight_ + 16); ui_.rect({x + 364, inside.y + (inside.h - h) * rightScroll_ / room, 4, h}, kFaint, 2); }
}

void Builder::rocketPanel(float& y) {
    const float x = ui_.width() - 384;
    rocket::Plan& f = design_.plan;
    y += ui_.paragraph(design_.note.empty() ? "Click a part to see what it does and to change it. With nothing picked, the settings of the whole flight are here." : design_.note, x + 18, y, 20, 336, kDim) + 6;
    heading(y, "The flight");
    number("orbit", y, "Orbit height", f.orbit, 160, 1200, 10, "km", "How high it should circle the Earth. The space station is at about 400 km.");
    number("wind", y, "Wind high up", f.wind, 0, 100, 1, "m/s", "The storm that every wall has to stand, 11 to 14 km up. 75 is a rare bad day over Florida. Wind bends the whole rocket.");
    if (expert_) {
        number("gmax", y, "Most push allowed", f.gMax, 1.5, 12, 0.1, "g", "The engines throttle down to stay under this. Less is easier on the crew and the walls, more wastes less fuel.");
        number("qmax", y, "Slow down at air push", f.qMax, 10, 100, 1, "kPa", "The engines ease off when the air presses harder than this.");
        bool warm = f.warm;
        if (ui_.check({x + 18, y, 336, 30}, "Warm coast air, denser high up", warm)) edit("Air on launch day", [&] { f.warm = warm; });
        y += 38;
    }
    number("sf", y, "Every wall must hold", f.sf, 1, 2.5, 0.05, "times", "Times the worst load it will ever see. NASA uses 1.4 for metal. Lower is lighter and riskier. It is only the rule: a wall really breaks below 1.", 2);
    if (ui_.button({x + 18, y, 336, 42}, "Make every wall as light as is safe", Ui::Style::Plain, report_.canFly())) later_ = [this] { const double was = report_.dry; edit("Lightest safe walls", [&] { design_ = lightest(design_); }); refresh(); const double d = report_.dry - was; ui_.toast(std::abs(d) < 3 ? "They already are" : (d < 0 ? "Saved " : "Added ") + weight(std::abs(d))); };
    ui_.hint({x + 18, y, 336, 42}, "Works out how thick every wall has to be and no thicker. Every kilogram saved at the top is one more to orbit.");
    y += 52;
    heading(y, "Whole rocket");
    line(y, "Empty", weight(report_.dry), kText);
    line(y, "Fuel and oxygen", weight(report_.mass - report_.dry - report_.cargo), kText);
    line(y, "Cargo aboard", weight(report_.cargo), kText);
    line(y, "Speed it can gain", whole(report_.dv) + " m/s", kText);
    if (report_.climb.any) {
        line(y, "Lost to gravity and air", whole(report_.climb.lostGravity + report_.climb.lostDrag) + " m/s", kText);
        line(y, "Hardest air push", tenth(report_.climb.maxQ / 1000) + " kPa", kText);
        line(y, "Steering", report_.steer > 90 ? "fine" : tenth(report_.steer) + " times the wind", report_.steer < 1 ? kBad : report_.steer < 1.5 ? kWarn : kText);
    }
    for (const std::string& s : report_.madeUp) line(y, "Made up", s, {180, 160, 240, 255});
    y += 6;
    heading(y, "New to this?");
    y += ui_.paragraph("A rocket burns fuel with oxygen and throws the gas out backwards. To stay in space it has to reach 28,000 km/h, so almost all of it is fuel, and every wall is as thin as it can be. When a stage is empty it drops off.", x + 18, y, 20, 336, kDim) + 8;
    y += ui_.paragraph("Try it: pick a tank, make its wall thinner, and press Test flight.", x + 18, y, 20, 336, kText) + 8;
}

void Builder::partPanel(Part& p, float& y) {
    const float x = ui_.width() - 384, ix = x + 18, iw = 336;
    const int i = selected_;
    const Built& o = report_.parts[size_t(i)];
    ui_.text(std::string(name(p.kind)) + (report_.stages.size() > 1 ? ", stage " + std::to_string(o.stage) : ""), ix, y + 4, 19, kFaint);
    const float bx = x + 354;
    if (ui_.button({bx - 72, y, 72, 30}, "Delete", Ui::Style::Quiet, true, 19)) remove(i);
    if (ui_.button({bx - 134, y, 58, 30}, "Copy", Ui::Style::Quiet, true, 19)) later_ = [this, i] { Part q = design_.parts[size_t(i)]; for (int k = 1; ; ++k) { q.id = "n" + std::to_string(k); if (at(q.id) < 0) break; } edit("Copied " + q.name, [&] { design_.parts.insert(design_.parts.begin() + i + 1, q); }); selected_ = i + 1; };
    y += 36;
    y += ui_.paragraph(about(p), ix, y, 20, iw, kText) + 5;
    y += ui_.paragraph(whatIf(p), ix, y, 20, iw, kDim) + 4;

    const char* wide = "Wider holds more and is stiffer against the wind, but meets more air.";
    auto pickList = [&](const std::string& id, const std::string& label, std::vector<std::string> options, int now, const std::function<void(int)>& set, const std::string& hint) {
        if (ui_.list(id, {ix, y, iw, 62}, label, options, now)) edit(label, [&] { set(now); });
        ui_.hint({ix, y, iw, 62}, hint);
        y += 70;
    };
    // ---- what it is
    if (p.kind == Kind::Tank) {
        heading(y, "Tank");
        pickList("fluid", "Holds", {"Liquid oxygen|-183 °C", "Liquid methane|-162 °C", "Kerosene|warm", "Liquid hydrogen|-253 °C"}, int(p.fluid), [&](int k) { p.fluid = Fluid(k); if (p.fluid == Fluid::Hydrogen) p.foam = true; }, "Engines burn oxygen with one kind of fuel. The tanks of a stage have to match its engines.");
        number("L", y, "Length", p.L, std::ceil(p.d * 7.1) / 10, 45, 0.05, "m", "Longer holds more.");
        number("d", y, "Width", p.d, 1, 12, 0.1, "m", wide);
        number("p", y, "Gas pressure on top", p.p, 1, 8, 0.1, "bar", "Pushes the liquid into the pumps and keeps the thin wall stiff, like the air in a can. Too much and the wall tears.");
        if (expert_) {
            number("fill", y, "Filled", p.fill, 0, 100, 1, "%", "How full it is at launch.");
            bool foam = p.foam, share = p.share;
            if (ui_.check({ix, y, iw, 28}, "Foam insulation", foam)) edit("Foam on " + p.name, [&] { p.foam = foam; });
            y += 32;
            if (ui_.check({ix, y, iw, 28}, "Share one end with the tank below", share)) edit("Shared end of " + p.name, [&] { p.share = share; });
            ui_.hint({ix, y, iw, 28}, "One wall between two liquids saves weight and length. Real upper stages do it.");
            y += 36;
        }
    } else if (p.kind == Kind::Engines) {
        heading(y, "Engines");
        std::vector<std::string> names;
        int now = int(engines().size());
        for (size_t k = 0; k < engines().size(); ++k) { const auto& e = engines()[k]; names.push_back(e.name + "|" + info(e.fuel).brief + (e.space ? ", for space" : "")); if (p.engine == e.id) now = int(k); }
        names.push_back("Design your own|anything");
        pickList("engine", "Engine", names, now, [&](int k) { p.engine = k < int(engines().size()) ? engines()[size_t(k)].id : "custom"; }, "Real engines have their published numbers.");
        number("n", y, "How many", p.n, 1, std::max(40.0, p.n), 1, "", "As many as you like, up to 200. If they do not fit under the rocket it tells you, and you can make it wider.", 0);
        if (p.engine == "custom") {
            pickList("ownfuel", "Burns oxygen with", {"Methane", "Kerosene", "Hydrogen"}, int(p.own.fuel) - 1, [&](int k) { p.own.fuel = Fluid(k + 1); p.own.mix = k == 2 ? 6 : k == 1 ? 2.6 : 3.6; }, "Hydrogen gets the most out of each kilogram, kerosene packs the tightest.");
            number("pc", y, "Chamber pressure", p.own.pc, 10, 330, 1, "bar", "How hard the gas is squeezed before it leaves. More push from the same size, and harder to build. The best real engines reach about 300.");
            number("throat", y, "Throat width", p.own.throat, 40, 900, 1, "mm", "The narrowest place of the nozzle. Twice as wide pushes four times as hard and drinks four times as fast.");
            number("ratio", y, "Nozzle end over throat", p.own.ratio, 5, 200, 1, "times", "A big bell uses the gas better in space. Near the ground the air pushes into a bell that is too big, and the flow tears off.");
            if (expert_) {
                number("mix", y, "Oxygen for each kg of fuel", p.own.mix, 1, 8, 0.05, "kg", "Every fuel has a best mixture.", 2);
                pickList("cycle", "Pumps driven by", {"All of the fuel (most efficient)", "A small side burner (simple)"}, p.own.simple ? 1 : 0, [&](int k) { p.own.simple = k == 1; }, "The simple way throws a little fuel overboard.");
            }
        }
        const rocket::Engine& e = o.e;
        line(y, "Push at sea level", e.space || e.sea <= 0 ? (e.torn ? "the flow tears off" : "only for space") : whole(e.sea / 1000) + " kN each", e.torn ? kWarn : kText);
        line(y, "Push in space", whole(e.vac / 1000) + " kN each", kText);
        line(y, "Lifts at the ground", weight(e.sea * p.n / 9.80665), kText);
        line(y, "Uses", weight(e.vac * p.n / (e.isp * 9.80665)) + " a second", kText);
        line(y, "Weighs", weight(e.mass) + " each", kText);
        y += 4;
        y += ui_.paragraph(p.engine == "custom" ? "Worked out from the equations of a rocket nozzle. Its weight is a rough estimate and can be off by half." : e.note, ix, y, 18, iw, kFaint) + 6;
        number("d", y, "Bay width", p.d, 1, 12, 0.1, "m", "The engines have to fit under it.");
        if (expert_) number("L", y, "Bay length", p.L, 1, 10, 0.1, "m", "Room for the frame and the pipes.");
    } else if (p.kind == Kind::Capsule) {
        heading(y, "Capsule");
        number("crew", y, "Crew", p.crew, 0, 7, 1, "", "Each one weighs about 100 kg with a suit.", 0);
        number("cargo", y, "Cargo", p.cargo, 0, 6000, 50, "kg", "What it brings up besides the people.");
        number("d", y, "Width at the base", p.d, 2.5, 7, 0.1, "m", "A wide blunt base slows it down high up, where the air is thin. That keeps it cooler on the way home.");
        if (expert_) { number("L", y, "Height", p.L, 2, 8, 0.1, "m", "More room, more wall."); number("equip", y, "Seats, air and computers", p.equip, 1000, 15000, 100, "kg", "Everything the crew needs to live."); }
        heading(y, "Coming home");
        std::vector<std::string> names;
        int now = 0;
        for (size_t k = 0; k < shields().size(); ++k) { names.push_back(shields()[k].name); if (p.shield == shields()[k].id) now = int(k); }
        pickList("shield", "Heat shield", names, now, [&](int k) { p.shield = shields()[size_t(k)].id; }, shields()[size_t(now)].note);
        number("shieldT", y, "Shield thickness", p.shieldT, 10, 150, 1, "mm", "It has to keep the glue behind it cool for several minutes.");
        number("chutes", y, "Parachutes", p.chutes, 0, 6, 1, "", "More parachutes land softer.", 0);
        number("chuteD", y, "Parachute width", p.chuteD, 10, 50, 0.5, "m", "Twice as wide lands at half the speed.");
        if (expert_) { number("escP", y, "Escape engines push", p.escapePush, 0, 1500, 10, "kN", "They pull the crew off a rocket that is coming apart. They need to be much stronger than its weight."); number("escF", y, "Escape fuel", p.escapeFuel, 0, 4000, 50, "kg", "Enough for a few seconds."); }
    } else {
        heading(y, "Size and load");
        if (p.kind == Kind::Nose) number("cargo", y, "Cargo", p.cargo, 0, 30000, 100, "kg", "What it carries to orbit. This is what the whole rocket is for.");
        if (p.kind == Kind::Bay) number("equip", y, "Equipment", p.equip, 0, 20000, 50, "kg", p.label);
        number("L", y, "Length", p.L, 0.5, p.kind == Kind::Nose ? 25 : 15, 0.1, "m", p.kind == Kind::Separator ? "The engines of the stage above have to fit inside." : "Longer weighs more.");
        number("d", y, "Width at the bottom", p.d, 1, 12, 0.1, "m", wide);
    }

    // ---- what it is made of
    heading(y, "Wall");
    const Material& m = materialOf(design_, p.wall.mat);
    const Ui::Box mb{ix, y, iw, 54};
    const bool over = ui_.hover(mb);
    ui_.rect(mb, over ? kHover : kRaised, 7);
    ui_.rect({ix + 10, y + 11, 32, 32}, tone(m.color), 5);
    ui_.text(ui_.cut(m.name, 21, 250), ix + 54, y + 6, 21, kText);
    ui_.text(m.made ? "made up" : "tears at " + whole(m.uc > 0 && o.T < 120 ? m.uc : m.u) + " MPa, " + whole(m.rho) + " kg/m³", ix + 54, y + 30, 18, kDim);
    ui_.hint(mb, m.use + " Click to compare all materials for this part.");
    if (over && in_.pressed) { chosen_ = m.id; choices_.clear(); dialog_ = Dialog::Materials; dialogScroll_ = 0; }
    y += 62;
    const int build = ui_.choice({ix, y, iw, 38}, {"Plain sheet", "Ribbed", "Sandwich"}, int(p.wall.build), 19);
    ui_.hint({ix, y, iw, 38}, "Plain sheet is simple. Ribs cut into a thicker plate stop it from crumpling. A sandwich has a light honeycomb between two thin sheets.");
    if (build != int(p.wall.build)) edit("rocket::Wall type of " + p.name, [&] { p.wall.build = Build(build); });
    y += 48;
    if (!ui_.dragging() && thinnest_ < 0 && report_.canFly()) thinnest_ = lightest(design_, p.id).parts[size_t(i)].wall.t;
    {
        double t = p.wall.t;
        const Ui::Change c = ui_.slider("t", {ix, y, iw, 54}, p.wall.build == Build::Sandwich ? "Each sheet" : p.wall.build == Build::Ribbed ? "Skin between the ribs" : "Thickness", t, 0.3, std::max(12.0, std::ceil(p.wall.t * 1.3)), 0.1, "mm", -1, p.wall.build == Build::Ribbed ? -1 : thinnest_);
        ui_.hint({ix, y, 210, 28}, "Thicker is stronger and heavier. A drink can is 0.1 mm, a big rocket tank about 3 to 5.");
        if (c != Ui::Change::None) edit("rocket::Wall of " + p.name, [&] { if (p.wall.skirt > 0) p.wall.skirt *= t / p.wall.t; p.wall.t = t; });
        y += 60;
    }
    if (p.wall.build == Build::Ribbed && expert_) {
        number("rib", y, "Rib height", p.wall.rib, 5, 100, 1, "mm", "Taller ribs stop crumpling for very little weight, until the ribs themselves fold.");
        number("ribW", y, "Rib width", p.wall.ribW, 1, 12, 0.1, "mm", "Thicker ribs do not fold as easily.");
        number("cell", y, "Rib spacing", p.wall.cell, 60, 400, 5, "mm", "The skin between two ribs can buckle on its own if they are far apart.");
    }
    if (p.wall.build == Build::Sandwich) number("core", y, "Honeycomb between them", p.wall.core, 5, 80, 1, "mm", "A thicker core makes it much stiffer for almost no weight.");
    if (expert_) {
        if (p.kind == Kind::Tank) { double s = p.wall.skirt > 0 ? p.wall.skirt : p.wall.t; const Ui::Change c = ui_.slider("skirt", {ix, y, iw, 54}, "Skirts over the round ends", s, 0.3, std::max(12.0, std::ceil(s * 1.3)), 0.1, "mm"); ui_.hint({ix, y, 230, 28}, "The hull goes on past the round ends to the next part. There is no pressure to help it there, so it is often thicker."); if (c != Ui::Change::None) edit("Skirts of " + p.name, [&] { p.wall.skirt = s; }); y += 60; }
        pickList("weld", "Seams", {"Thicker metal along every weld", "Stir welded, same thickness", "Arc welded, same thickness"}, int(p.wall.weld), [&](int k) { p.wall.weld = Weld(k); }, "Welding softens metal. Thicker edges make up for it.");
    }
    if (p.kind != Kind::Tank && (expert_ || p.cork > 0)) number("cork", y, "Cork against the heat", p.cork, 0, 30, 1, "mm", "The air rubs so hard on the way up that the nose gets hotter than an oven. Real rockets use cork for this.");
    {   // a slice through the wall, to scale
        const Ui::Box s{ix, y, iw, 76};
        ui_.rect(s, kDeep, 6);
        const rocket::Wall& w = p.wall;
        const double deep = w.t + (w.build == Build::Ribbed ? w.rib : w.build == Build::Sandwich ? w.core + w.t : 0), span = w.build == Build::Ribbed ? std::max(90.0, w.cell * 1.15) : w.build == Build::Sandwich ? 90 : 60;
        const float k = float(std::min((iw - 20) / span, 38 / deep)), t = std::max(1.5f, float(w.t) * k), sx = ix + 10, sw = std::min(iw - 20, float(span) * k * 1.0f), top = y + 8;
        const float full = std::max(sw, iw - 20);
        const Color c = tone(m.color);
        ui_.rect({sx, top, full, t}, c);
        if (w.build == Build::Ribbed) for (float q = float(w.cell) * k * 0.2f; q < full; q += std::max(8.0f, float(w.cell) * k)) ui_.rect({sx + q, top + t, std::min(full - q, std::max(1.5f, float(w.ribW) * k)), float(w.rib) * k}, c);
        if (w.build == Build::Sandwich) { for (float q = 0; q < full; q += std::max(4.0f, 5 * k)) ui_.line(sx + q, top + t, sx + q, top + t + float(w.core) * k, {110, 118, 126, 255}, 1); ui_.rect({sx, top + t + float(w.core) * k, full, t}, c); }
        ui_.text("A slice through it, " + tenth(deep) + " mm deep", ix + 10, y + 54, 16, kFaint);
        ui_.text(tenth(o.w.area) + " kg/m²", ix + iw - 10, y + 54, 16, kFaint, false, 1);
        y += 84;
    }
    if (ui_.button({ix, y, iw, 42}, "Lightest wall that is safe", Ui::Style::Plain, report_.canFly())) { rocket::Note n; n.part = p.id; n.fix.what = Fix::Size; fix(n); }
    ui_.hint({ix, y, iw, 42}, "Finds the thinnest wall that still passes the safety rule.");
    y += 50;

    // ---- what is bolted on
    if (p.fins.n > 0) {
        heading(y, "Fins");
        number("finN", y, "How many", p.fins.n, 0, 8, 1, "", "Three or four are usual. Zero takes them off.", 0);
        number("finS", y, "Stick out", p.fins.span, 0.2, 6, 0.1, "m", "Bigger fins at the bottom keep it straight. Fins near the top turn it over.");
        if (expert_) { number("finR", y, "Length at the hull", p.fins.root, 0.3, 10, 0.1, "m", ""); number("finT", y, "Length at the tip", p.fins.tip, 0.1, 8, 0.1, "m", ""); number("finH", y, "Thickness", p.fins.t, 10, 200, 1, "mm", ""); }
    }
    if (p.jets.n > 0) {
        heading(y, "Thrusters");
        number("jetN", y, "How many", p.jets.n, 0, 40, 1, "", "Around the hull. Zero takes them off.", 0);
        std::vector<std::string> names;
        int now = 0;
        for (size_t k = 0; k < thrusters().size(); ++k) { names.push_back(thrusters()[k].name); if (p.jets.kind == thrusters()[k].id) now = int(k); }
        pickList("jet", "Kind", names, now, [&](int k) { p.jets.kind = thrusters()[size_t(k)].id; }, thrusters()[size_t(now)].note);
        const int way = ui_.choice({ix, y, iw, 38}, {"Turn the rocket", "Push it up"}, p.jets.down ? 1 : 0, 19);
        ui_.hint({ix, y, iw, 38}, "Sideways they steer, best far from the middle. Pointing down they help the engines a little.");
        if ((way == 1) != p.jets.down) edit("Thrusters of " + p.name, [&] { p.jets.down = way == 1; });
        y += 48;
        number("jetF", y, "Their own fuel", p.jets.fuel, 0, 2000, 10, "kg", "They burn something else than the big engines, from small tanks next to them.");
        const Thruster& t = thrusterOf(p);
        line(y, "Push together", t.push * p.jets.n < 10000 ? whole(t.push * p.jets.n) + " N" : whole(t.push * p.jets.n / 1000) + " kN", kText);
        line(y, "Lasts", p.jets.fuel > 0 ? whole(p.jets.fuel / (t.push * p.jets.n / (t.isp * 9.80665))) + " s with all on" : "nothing in it", kText);
        y += 4;
    }

    // ---- whether it holds
    heading(y, "Will it hold?");
    if (o.checks.empty()) y += ui_.paragraph("Checked as soon as the rocket has engines and fuel.", ix, y, 20, iw, kDim) + 6;
    for (const rocket::Check& c : o.checks) {
        const bool stress = c.what == rocket::Check::Burst || c.what == rocket::Check::Crush;
        const Color tone = c.ratio >= 0.995 ? kGood : stress && c.real >= 1 ? kWarn : c.what == rocket::Check::Heat && !c.broke ? kWarn : kBad;
        char s[64];
        if (stress) std::snprintf(s, sizeof s, c.real > 20 ? "20+ times" : "%.2f times", c.real);
        else if (c.what == rocket::Check::Chute) std::snprintf(s, sizeof s, "%.1f m/s", c.load);
        else if (c.what == rocket::Check::Escape) std::snprintf(s, sizeof s, "%.1f g", c.can);
        else std::snprintf(s, sizeof s, "%.0f °C", c.load);
        ui_.text(c.name, ix, y, 21, kText);
        ui_.text(s, ix + iw, y, 21, tone, true, 1);
        ui_.rect({ix, y + 27, iw, 8}, kLine, 4);
        ui_.rect({ix, y + 27, float(iw * clamp(c.ratio * 0.5, 0.02, 1)), 8}, tone, 4);
        ui_.rect({ix + iw / 2 - 1.5f, y + 23, 3, 16}, kText, 1);
        y += 41;
        const std::string more = stress ? "Carries " + whole(c.load) + " of " + whole(c.can) + " " + c.unit + " " + c.when + ", " + c.more + "."
                               : c.what == rocket::Check::Chute ? "Lands at this speed. The limit is " + tenth(c.can) + "." : c.what == rocket::Check::Escape ? "How hard the escape engines pull the crew away."
                               : std::string(c.what == rocket::Check::Shield ? "Behind the shield" : "The wall") + ", limit " + whole(c.can) + " °C, " + c.more + ".";
        y += ui_.paragraph(more, ix, y, 18, iw, kDim) + 10;
    }
    if (!o.checks.empty()) y += ui_.paragraph("The white line is what the safety rule asks for. It really breaks below 1.", ix, y, 18, iw, kFaint) + 6;
    heading(y, "Weight");
    for (const Item& q : o.items) if (q.kg > 0.5) line(y, q.name, weight(q.kg), kText);
    ui_.line(ix, y + 1, ix + iw, y + 1, kLine); y += 6;
    line(y, "Empty", weight(o.dry), kText);
    if (o.prop > 0) line(y, info(p.fluid).name, weight(o.prop), kText);
    y += 14;
}

// ---- Below: what would happen -----------------------------------------------------------------------------

void Builder::dock() {
    const float x = 316, w = ui_.width() - 396 - 316 + 0, y = 832;
    const Ui::Box b{x, y, w, 236};
    ui_.area(b); ui_.rect(b, kPanel, 10);
    const Report& R = report_;
    std::string verdict = "Reaches orbit";
    Color tone = kGood;
    if (!R.canFly()) { verdict = "Not ready"; tone = kDim; }
    else if (R.breaks >= 0) { verdict = "Breaks up"; tone = kBad; }
    else if (R.climb.noLift) { verdict = "Cannot lift off"; tone = kBad; }
    else if (!R.climb.ok) { verdict = "Falls short"; tone = kBad; }
    else if (R.state == Report::Stop) { verdict = "Not safe"; tone = kBad; }
    else if (R.state == Report::Warn) tone = kWarn;
    char push[32], g[32];
    std::snprintf(push, sizeof push, "%.2f times", R.stages.empty() ? 0.0 : R.stages[0].twr);
    std::snprintf(g, sizeof g, "%.1f g", R.climb.maxG);
    struct Fact { std::string value; const char* name; const char* hint; Color c; };
    const Fact facts[] = {
        {verdict, "this design", "What the calculation says would happen. A test flight shows it.", tone},
        {weight(R.mass), "at liftoff", "Everything together, full of fuel.", kText},
        {R.canFly() && R.climb.ok ? weight(R.climb.left) : "none", "cargo to spare", "How much more it could carry and still reach that orbit.", kText},
        {push, "its own weight in push", "Below 1 it does not leave the ground. Below about 1.2 it creeps away and wastes fuel.", !R.stages.empty() && R.stages[0].twr < 1 ? kBad : kText},
        {g, "hardest push", "What the crew and the walls feel at the worst moment.", kText},
        {tenth(R.height) + " m", "tall", "A ten-storey house is about 30 m.", kText}};
    const float cell = (w - 24) / 6;
    for (int i = 0; i < 6; ++i) {
        ui_.text(facts[i].value, x + 18 + cell * float(i), y + 9, 28, facts[i].c, true);
        ui_.text(facts[i].name, x + 18 + cell * float(i), y + 38, 18, kDim);
        ui_.hint({x + 12 + cell * float(i), y + 6, cell, 52}, facts[i].hint);
    }
    ui_.line(x + 14, y + 66, x + w - 14, y + 66, kLine);

    // Problems
    const float pw = w * 0.45f, top = y + 72;
    const int n = int(R.notes.size());
    ui_.text(n ? std::to_string(n) + (n == 1 ? " thing to look at" : " things to look at") : "Nothing wrong", x + 18, top, 20, n ? kText : kGood, true);
    const Ui::Box list{x + 8, top + 26, pw - 14, 132};
    ui_.scissor(list);
    float ny = list.y - noteScroll_;
    const float from = ny;
    if (!n) ui_.paragraph(design_.parts.empty() ? "Add parts on the left, or open a ready-made rocket at the top." : "Every wall holds with the safety rule, the engines get the right fuel, and it reaches orbit. Try to break it: thinner walls, more cargo, other metal.", x + 18, ny + 2, 19, pw - 40, kDim);
    for (int i = 0; i < n; ++i) {
        const rocket::Note& q = R.notes[size_t(i)];
        const float fx = q.fix.what != Fix::None ? 138.0f : 0.0f, tw = pw - 54 - fx;
        const float h = ui_.paragraph(q.text, 0, 0, 18, tw, BLANK) + 30;
        const Ui::Box r{x + 10, ny, pw - 20 - fx, h};
        if (ui_.hover(r) && !q.part.empty()) { ui_.rect({x + 10, ny, pw - 20, h}, {40, 45, 51, 255}, 6); if (in_.pressed) selected_ = at(q.part); }
        ui_.disc(x + 21, ny + 14, 5, q.stop ? kBad : kWarn);
        ui_.text(ui_.cut(q.title, 20, tw, true), x + 34, ny + 3, 20, kText, true);
        ui_.paragraph(q.text, x + 34, ny + 25, 18, tw, kDim);
        if (q.fix.what != Fix::None && ui_.button({x + pw - 12 - fx + 2, ny + 6, fx - 12, 32}, label(q.fix.what), Ui::Style::Plain, true, 18)) fix(q);
        ny += h + 6;
    }
    ui_.endScissor();
    noteHeight_ = ny - from;
    if (ui_.hover(list) && in_.wheel != 0) noteScroll_ -= in_.wheel * 40;
    const float room = std::max(0.0f, noteHeight_ - list.h);
    noteScroll_ = std::clamp(noteScroll_, 0.0f, room);
    if (room > 0) { const float h = list.h * list.h / noteHeight_; ui_.rect({x + pw - 8, list.y + (list.h - h) * noteScroll_ / room, 4, h}, kFaint, 2); }

    // Stages
    const float sx = x + pw + 14, sw = w * 0.27f;
    ui_.line(sx - 8, top + 4, sx - 8, y + 224, kLine);
    const float col[] = {sx + 4, sx + sw * 0.34f, sx + sw * 0.56f, sx + sw * 0.75f, sx + sw - 14};
    const char* heads[] = {"Stage", "Empty", "Fuel", "Push", "Speed"};
    const char* hints[] = {"Counted from the ground up.", "Weight without fuel. The lighter, the better.", "Oxygen and fuel that it burns.", "Its push over the weight it has to lift at that moment. The first stage needs clearly more than 1.", "What it adds, in m/s, without gravity and air. Orbit takes about 9,300 together."};
    for (int i = 0; i < 5; ++i) { ui_.text(heads[i], col[i], top, 18, kDim, false, i ? 1.0f : 0.0f); ui_.hint({i ? col[i] - 60 : col[i], top - 2, 62, 24}, hints[i]); }
    float ty = top + 26;
    for (int i = int(R.stages.size()) - 1; i >= 0 && ty < y + 214; --i) {
        const Stage& s = R.stages[size_t(i)];
        std::snprintf(push, sizeof push, "%.2f", s.twr);
        ui_.text(std::to_string(s.no), col[0], ty, 20, kText);
        ui_.text(weight(s.dry), col[1], ty, 20, kText, false, 1); ui_.text(weight(s.use), col[2], ty, 20, kText, false, 1);
        ui_.text(push, col[3], ty, 20, i == 0 && s.twr < 1 ? kBad : kText, false, 1); ui_.text(whole(s.dv), col[4], ty, 20, kText, false, 1);
        ty += 26;
    }
    if (R.stages.empty()) ui_.text("Needs engines and tanks.", col[0], ty, 19, kDim);
    climb({sx + sw + 4, top, w - pw - sw - 30, 156});
}

void Builder::climb(const Ui::Box& b) {
    ui_.line(b.x - 8, b.y + 4, b.x - 8, b.y + b.h - 4, kLine);
    ui_.text("The climb, height in km", b.x + 4, b.y, 18, kDim);
    const Climb& c = report_.climb;
    if (c.track.size() < 5 || c.noLift) { ui_.text(c.noLift ? "It stays on the ground." : "Shows once it can fly.", b.x + 4, b.y + 26, 19, kDim); return; }
    double most = 50;
    for (const Moment& m : c.track) most = std::max(most, m.h / 1000);
    most *= 1.12;
    const float x0 = b.x + 34, x1 = b.x + b.w - 6, y0 = b.y + b.h - 22, y1 = b.y + 26;
    auto X = [&](double t) { return x0 + float(t / std::max(1.0, c.t)) * (x1 - x0); };
    auto Y = [&](double h) { return y0 - float(std::max(0.0, h) / 1000 / most) * (y0 - y1); };
    const double step = most > 900 ? 400 : most > 450 ? 200 : most > 180 ? 100 : 25;
    for (double h = 0; h < most * 0.98; h += step) { ui_.line(x0, Y(h * 1000), x1, Y(h * 1000), kLine, 1); ui_.text(whole(h), x0 - 5, Y(h * 1000) - 9, 16, kFaint, false, 1); }
    const size_t skip = std::max<size_t>(1, c.track.size() / 90);
    for (size_t i = skip; i < c.track.size(); i += skip) ui_.line(X(c.track[i - skip].t), Y(c.track[i - skip].h), X(c.track[i].t), Y(c.track[i].h), kBlue, 2.2f);
    auto dot = [&](double t, double h, Color k, const std::string& s) {
        ui_.disc(X(t), Y(h), 4, k);
        const bool right = X(t) > x1 - 90;
        ui_.text(s, X(t) + (right ? -8.0f : 8.0f), Y(h) + 1, 16, k, false, right ? 1.0f : 0.0f);
    };
    for (size_t i = 0; i < c.drops.size(); ++i) dot(c.drops[i].t, c.drops[i].h, kText, "stage " + std::to_string(i + 1) + " drops");
    if (report_.breaks >= 0) { double h = 0; for (const Moment& m : c.track) if (m.t <= report_.breaksAt) h = m.h; dot(report_.breaksAt, h, kBad, "breaks"); }
    ui_.text("0 s", x0, y0 + 3, 16, kFaint); ui_.text(whole(c.t) + " s", x1, y0 + 3, 16, kFaint, false, 1);
}

// ---- Windows over it all -------------------------------------------------------------------------------------

void Builder::dialog() {
    ui_.layer(50);
    const float W = ui_.width();
    ui_.area({0, 0, W, 1080}, 50);
    ui_.rect({0, 0, W, 1080}, {0, 0, 0, 150});
    const float w = dialog_ == Dialog::Materials || dialog_ == Dialog::Real ? 1180.0f : 900.0f, h = dialog_ == Dialog::Real ? 550.0f : dialog_ == Dialog::Invent ? 640.0f : 800.0f;
    const Ui::Box b{W / 2 - w / 2, 140, w, h};
    ui_.rect(b, {24, 27, 31, 255}, 12);
    if (ui_.button({b.x + b.w - 100, b.y + 18, 80, 36}, "Close") || (in_.hit(KEY_ESCAPE) && !ui_.typing()) || (in_.pressed && !ui_.hover(b))) { dialog_ = Dialog::None; ui_.layer(0); return; }
    switch (dialog_) {
        case Dialog::Materials: materialsDialog(b); break;
        case Dialog::Invent: inventDialog(b); break;
        case Dialog::Text: textDialog(b); break;
        case Dialog::Real: realDialog(b); break;
        default: break;
    }
    ui_.layer(0);
}

void Builder::materialsDialog(const Ui::Box& b) {
    Part* p = part();
    if (!p) { dialog_ = Dialog::None; return; }
    const int i = selected_;
    std::vector<const Material*> all;
    for (const Material& m : materials()) all.push_back(&m);
    for (const Material& m : design_.own) all.push_back(&m);
    if (choices_.size() != all.size()) {          // the same wall in every material, just thick enough
        choices_.clear();
        for (const Material* m : all) {
            Choice c{m->id};
            if (report_.canFly()) {
                Rocket r = design_;
                r.parts[size_t(i)].wall.mat = m->id;
                r = lightest(r, p->id);
                const Report R = analyze(r);
                bool ok = true;
                for (const rocket::Check& k : R.parts[size_t(i)].checks) if (k.what == rocket::Check::Burst || k.what == rocket::Check::Crush) ok &= k.ratio >= 0.99;
                if (ok) { c.kg = R.parts[size_t(i)].dry; c.t = r.parts[size_t(i)].wall.t; }
            }
            choices_.push_back(c);
        }
        std::stable_sort(choices_.begin(), choices_.end(), [](const Choice& a, const Choice& c) { return (a.kg > 0 ? a.kg : 1e12) < (c.kg > 0 ? c.kg : 1e12); });
    }
    ui_.text("What should the " + ui_.cut(p->name, 32, 500, true) + " be made of?", b.x + 28, b.y + 20, 32, kText, true);
    ui_.text("The bars show how heavy the part gets in each material, once its wall is just thick enough to be safe.", b.x + 28, b.y + 58, 20, kDim);
    double most = 1;
    for (const Choice& c : choices_) most = std::max(most, c.kg);
    const Ui::Box list{b.x + 20, b.y + 96, 640, b.h - 170};
    ui_.scissor(list);
    float y = list.y - dialogScroll_;
    for (const Choice& c : choices_) {
        const Material& m = materialOf(design_, c.id);
        const Ui::Box r{list.x, y, list.w - 8, 50};
        const bool on = c.id == chosen_;
        if (on || ui_.hover(r)) ui_.rect(r, on ? kHover : kRaised, 6);
        ui_.rect({r.x + 10, r.y + 10, 30, 30}, tone(m.color), 5);
        ui_.text(m.name, r.x + 52, r.y + 4, 21, kText);
        ui_.text(m.kind + (c.t > 0 ? ", " + tenth(c.t) + " mm" : "") + (c.id == p->wall.mat ? ", in use" : ""), r.x + 52, r.y + 27, 17, kDim);
        if (c.kg > 0) ui_.rect({r.x + 330, r.y + 20, float(200 * c.kg / most), 11}, on ? kBlue : Color{120, 130, 142, 255}, 4);
        ui_.text(c.kg > 0 ? weight(c.kg) : !report_.canFly() ? "" : p->kind == Kind::Tank && !m.welds ? "cannot be welded" : "too weak", r.x + r.w - 12, r.y + 13, 21, c.kg > 0 ? kText : kFaint, false, 1);
        if (ui_.click(r)) chosen_ = c.id;
        y += 54;
    }
    ui_.endScissor();
    if (ui_.hover(list) && in_.wheel != 0) dialogScroll_ -= in_.wheel * 54;
    dialogScroll_ = std::clamp(dialogScroll_, 0.0f, std::max(0.0f, 54 * float(choices_.size()) - list.h));
    if (ui_.button({b.x + 28, b.y + b.h - 60, 220, 42}, "Invent a material")) { invented_ = {}; invented_.name = "My material"; invented_.rho = 2000; invented_.E = 120; invented_.y = 900; invented_.u = 1100; invented_.tmax = 300; invented_.made = true; dialog_ = Dialog::Invent; return; }

    const Material& m = materialOf(design_, chosen_);
    const float x = b.x + 690, w = b.w - 690 - 28;
    y = b.y + 100;
    ui_.text(m.name, x, y, 26, kText, true); y += 34;
    y += ui_.paragraph(m.use, x, y, 20, w, kDim) + 10;
    auto fact = [&](const std::string& a, const std::string& v, const char* hint) { ui_.text(a, x, y, 20, kDim); ui_.text(v, x + w, y, 20, kText, false, 1); ui_.hint({x, y - 2, w, 26}, hint); y += 28; };
    fact("Weight", whole(m.rho) + " kg/m³", "Water weighs 1,000.");
    fact("Bends for good, warm", whole(m.y) + " MPa", "One MPa is the weight of a car on a postcard, roughly.");
    fact("Tears, warm", whole(m.u) + " MPa", "The most it can take.");
    fact("Bends for good at -196 °C", m.yc > 0 ? whole(m.yc) + " MPa" : "not found", "Most metals get stronger in the cold.");
    fact("Tears at -196 °C", m.uc > 0 ? whole(m.uc) + " MPa" : "not found", "Where no value could be found, the builder uses the warm one, which is on the safe side.");
    fact("Stiffness", whole(m.E) + " GPa", "How hard it is to bend at all. Stiff walls do not crumple as easily.");
    fact("Strength for its weight", whole((m.uc > 0 ? m.uc : m.u) * 1000 / m.rho), "This is what counts for a rocket. Higher is better.");
    fact("Hottest it can work", whole(m.tmax) + " °C", "Above this it goes soft.");
    fact("Left in a weld", !m.welds ? "cannot be welded" : m.kind == "Composite" ? "glued, not welded" : whole(m.stir[0] * 100) + "%", "Welding softens most metals.");
    if (m.made) { y += 6; y += ui_.paragraph("This does not exist. The rocket is marked, so that results stay honest.", x, y, 19, w, {180, 160, 240, 255}); }
    y = b.y + b.h - 104;
    ui_.check({x, y, w, 30}, "Also set the lightest safe wall", resize_);
    bool ok = p->kind != Kind::Tank || m.welds;
    if (ui_.button({x, b.y + b.h - 62, w, 44}, chosen_ == p->wall.mat ? "Keep it" : "Use " + ui_.cut(m.name, 21, w - 80), Ui::Style::Main, ok)) {
        const std::string id = chosen_;
        dialog_ = Dialog::None;
        later_ = [this, i, id] {
            const double was = report_.dry;
            edit(design_.parts[size_t(i)].name + ": " + materialOf(design_, id).name, [&] { design_.parts[size_t(i)].wall.mat = id; if (resize_ && report_.canFly()) design_ = lightest(design_, design_.parts[size_t(i)].id); });
            refresh();
            const double d = report_.dry - was;
            ui_.toast(materialOf(design_, id).name + (std::abs(d) < 3 ? ". Same weight" : ". " + weight(std::abs(d)) + (d < 0 ? " lighter" : " heavier")));
        };
    }
}

void Builder::inventDialog(const Ui::Box& b) {
    Material& m = invented_;
    ui_.text("Invent a material", b.x + 28, b.y + 20, 32, kText, true);
    ui_.text("Give it the numbers any real material has. The rocket is then marked as using something made up.", b.x + 28, b.y + 58, 20, kDim);
    const float x = b.x + 28, w = 400;
    float y = b.y + 104;
    ui_.field("own-name", {x, y, w, 42}, m.name, 24); y += 58;
    ui_.slider("own-rho", {x, y, w, 54}, "Weight", m.rho, 200, 9000, 10, "kg/m³"); y += 64;
    ui_.slider("own-E", {x, y, w, 54}, "Stiffness", m.E, 1, 500, 1, "GPa"); y += 64;
    ui_.slider("own-y", {x, y, w, 54}, "Bends for good at", m.y, 10, 4000, 10, "MPa"); y += 64;
    ui_.slider("own-u", {x, y, w, 54}, "Tears at", m.u, 10, 5000, 10, "MPa"); y += 64;
    ui_.slider("own-t", {x, y, w, 54}, "Hottest it can work", m.tmax, 0, 2000, 10, "°C"); y += 70;
    m.u = std::max(m.u, m.y);
    const float rx = b.x + 470, rw = b.w - 470 - 28;
    ui_.text("How far from reality? Strength for its weight", rx, b.y + 104, 20, kDim);
    std::vector<std::pair<double, std::string>> bars{{m.u * 1000 / std::max(1.0, m.rho), ""}};
    for (const Material& q : materials()) if (!q.made) bars.push_back({(q.uc > 0 ? q.uc : q.u) * 1000 / q.rho, q.name});
    std::sort(bars.rbegin(), bars.rend());
    float ry = b.y + 138;
    double real = 0;
    for (const auto& [v, n] : bars) {
        if (!n.empty()) real = std::max(real, v);
        ui_.text(ui_.cut(n.empty() ? m.name : n, 19, 190), rx, ry, 19, n.empty() ? kText : kDim, n.empty());
        ui_.rect({rx + 200, ry + 6, float((rw - 200) * v / bars[0].first), 10}, n.empty() ? Color{164, 139, 224, 255} : Color{110, 118, 128, 255}, 3);
        ry += 28;
    }
    const double mine = m.u * 1000 / std::max(1.0, m.rho);
    char s[96];
    std::snprintf(s, sizeof s, mine > real ? "About %.1f times better than anything real in the list." : "Within the range of real materials.", mine / std::max(1.0, real));
    ui_.paragraph(s, rx, ry + 10, 21, rw, mine > real ? Color{180, 160, 240, 255} : kText);
    if (ui_.button({x, b.y + b.h - 62, 200, 44}, "Add it", Ui::Style::Main, !m.name.empty())) {
        for (int k = 1; ; ++k) { m.id = "own-" + std::to_string(k); if (materialOf(design_, m.id).id != m.id) break; }
        const Material add = m;
        chosen_ = m.id;
        edit("Invented " + m.name, [&] { design_.own.push_back(add); });
        choices_.clear();
        dialog_ = Dialog::Materials;
    }
    if (ui_.button({x + 212, b.y + b.h - 62, 120, 44}, "Back")) dialog_ = Dialog::Materials;
}

void Builder::textDialog(const Ui::Box& b) {
    ui_.text("The rocket as text", b.x + 28, b.y + 20, 32, kText, true);
    ui_.paragraph("Everything about it, in a form that a person can read and an AI can write. Copy it into any editor, change a number, copy it back and press Paste.", b.x + 28, b.y + 60, 20, b.w - 60, kDim);
    const Ui::Box t{b.x + 24, b.y + 118, b.w - 48, b.h - 218};
    ui_.rect(t, kDeep, 8);
    ui_.scissor({t.x, t.y + 6, t.w, t.h - 12});
    float y = t.y + 10 - dialogScroll_, all = 0;
    std::stringstream lines(text_);
    for (std::string s; std::getline(lines, s);) {
        // Long lines go on below
        while (!s.empty()) {
            size_t n = std::min<size_t>(s.size(), 104);
            if (n < s.size()) { const size_t c = s.rfind(',', n); if (c != std::string::npos && c > 40) n = c + 1; }
            if (y > t.y - 24 && y < t.y + t.h) ui_.text(s.substr(0, n), t.x + 14, y, 18, {190, 205, 220, 255});
            s = n < s.size() ? "      " + s.substr(n) : "";
            y += 22; all += 22;
        }
    }
    ui_.endScissor();
    if (ui_.hover(t) && in_.wheel != 0) dialogScroll_ -= in_.wheel * 66;
    dialogScroll_ = std::clamp(dialogScroll_, 0.0f, std::max(0.0f, all - t.h + 24));
    if (!textError_.empty()) ui_.text(textError_, b.x + 28, b.y + b.h - 92, 19, kBad);
    if (ui_.button({b.x + 24, b.y + b.h - 62, 130, 44}, "Copy", Ui::Style::Main)) { SetClipboardText(text_.c_str()); ui_.toast("Copied"); }
    if (ui_.button({b.x + 166, b.y + b.h - 62, 130, 44}, "Paste")) {
        const char* c = GetClipboardText();
        Rocket r;
        std::string error;
        if (c && read(c, r, error)) { swap(r, "Pasted " + r.name); dialog_ = Dialog::None; ui_.toast("That is on the pad now"); }
        else textError_ = c && *c ? "That is not a design yet. " + error : "There is nothing to paste.";
    }
    ui_.text("Saved designs: " + ui_.cut(textOf(folder()), 17, 480), b.x + b.w - 24, b.y + b.h - 46, 17, kFaint, false, 1);
}

void Builder::realDialog(const Ui::Box& b) {
    ui_.text("How real is it?", b.x + 28, b.y + 20, 32, kText, true);
    ui_.text("Everything is worked out from the design. These are the limits.", b.x + 28, b.y + 58, 20, kDim);
    const float w = (b.w - 84) / 2, x0 = b.x + 28, x1 = x0 + w + 28;
    float l = b.y + 100, r = b.y + 100;
    auto part = [&](float x, float& y, const char* head, const std::vector<const char*>& list) {
        ui_.text(head, x, y, 23, kText, true); y += 32;
        for (const char* s : list) { ui_.disc(x + 5, y + 11, 3, kDim); y += ui_.paragraph(s, x + 18, y, 19, w - 18, kDim) + 5; }
        y += 12;
    };
    part(x0, l, "Worked out with the real formulas", {"How much each wall can carry before it tears or crumples, with NASA's methods and measured strengths of real metals.", "The load on every wall in every moment of the climb: the weight above, the pressure inside, and wind bending the rocket.", "Engines, from their pressure and nozzle, or the published numbers of real ones.", "The flight itself, 50 times a second: gravity, air, wind with gusts, steering, throttle, stages. When a wall gets more than it can take, the rocket comes apart right there.", "The heat of coming home soaking through the shield."});
    part(x0, l, "Checked against real rockets", {"A Saturn V with the real sizes: its first stage weighs what the real one did, the second comes out 8% too heavy and the third 6% too light. Liftoff weight and the hardest air push fit within a few percent.", "Five stages kept aside as a fair test are off by 9% on average, the worst by 26%. Some first stages come out 13 to 23% too light."});
    part(x1, r, "Simpler than in reality", {"Pipes, cables, pumps and frames weigh what they weigh on other real rockets, scaled to size.", "Stages with thin steel balloon tanks come out about 15% too heavy.", "Nose covers stay on until orbit. Real ones drop off early.", "The frames and small tanks of thrusters are our estimate."});
    part(x1, r, "Not in it yet", {"Rockets strapped to the side.", "Stages that fly home and land.", "Liquid sloshing about, and the rocket shaking along its length.", "Your own rocket on the missions with a crew. Those still fly the Salvus rocket."});
}

}  // namespace salvus
