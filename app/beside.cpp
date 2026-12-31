// What hangs beside the rocket: finding it with the mouse, dragging it, and the panel on the left that sets it up.
// Also the shape of a part, pulled by hand on the hull, and the screen for the inside of an own engine.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "builder.hpp"

namespace salvus {
using namespace rocket;
using namespace look;
namespace {
constexpr float kWide = 384;
bool even(const std::vector<double>& a) {               // the same step from each copy to the next
    for (size_t i = 1; i < a.size(); ++i) {
        const double off = std::fmod(a[i] - a[0] - 360.0 * double(i) / double(a.size()) + 720 + 180, 360) - 180;
        if (std::abs(off) > 0.05) return false;
    }
    return true;
}
void spreadOut(std::vector<double>& a, int n, double from) { a.clear(); for (int i = 0; i < n; ++i) a.push_back(std::fmod(from + 360.0 * i / n, 360)); }
}  // namespace

// ---- Which one ---------------------------------------------------------------------------------------

Part* Builder::part() {
    if (Branch* b = side()) return sideNo_ >= 0 && sideNo_ < int(b->parts.size()) ? &b->parts[size_t(sideNo_)] : nullptr;
    return selected_ >= 0 && selected_ < int(design_.parts.size()) ? &design_.parts[size_t(selected_)] : nullptr;
}
const Built* Builder::built() const {
    if (side_ >= 0) {
        if (side_ >= int(report_.branches.size())) return nullptr;
        const auto& v = report_.branches[size_t(side_)].built.parts;
        return sideNo_ >= 0 && sideNo_ < int(v.size()) ? &v[size_t(sideNo_)] : nullptr;
    }
    return selected_ >= 0 && selected_ < int(report_.parts.size()) ? &report_.parts[size_t(selected_)] : nullptr;
}
Part* Builder::partIn(Rocket& r, const std::string& id) {
    for (Part& p : r.parts) if (p.id == id) return &p;
    for (Branch& b : r.branches) for (Part& p : b.parts) if (p.id == id) return &p;
    return nullptr;
}
void Builder::choose(const std::string& id) {           // a part anywhere on the rocket
    selected_ = at(id); side_ = -1; hanging_ = false;
    if (selected_ >= 0) return;
    for (size_t b = 0; b < design_.branches.size(); ++b) for (size_t k = 0; k < design_.branches[b].parts.size(); ++k)
        if (!id.empty() && design_.branches[b].parts[k].id == id) { chooseSide(int(b), int(k)); return; }
}
void Builder::chooseSide(int branch, int no) {
    selected_ = slot_ = -1; flightSettings_ = false; hanging_ = false;
    side_ = branch; sideNo_ = no;
}
int Builder::shown() const { return side_ >= 0 ? 1000 + side_ * 100 + sideNo_ : selected_; }

Builder::Hit Builder::aim(Vector2 m) const {             // the first part a line from the eye through the mouse goes into
    const Vec3 right = normalize(cross(view_.forward, view_.up)), up = cross(right, view_.forward);
    const double t = std::tan(view_.fov * kDeg / 2);
    const Vec3 d = normalize(view_.forward + right * ((m.x / ui_.width() * 2 - 1) * t * aspect_) + up * ((1 - m.y / 540) * t)), o = view_.pos - foot();
    Hit best;
    auto touch = [&](const Vec3& o, const Vec3& d, const Built& b, double lift, double least) {      // m to the hull, below 0: beside it
        const double R = std::max({b.R, b.wide, least}), a = d.x * d.x + d.z * d.z, h = o.x * d.x + o.z * d.z, c = o.x * o.x + o.z * o.z - R * R, s = h * h - a * c;
        const double low = b.y0 - (b.hasEngine ? std::max(0.0, b.e.len - (b.y1 - b.y0) * 0.35) : 0);
        if (s < 0 || a < 1e-9) return -1.0;
        const double k = (-h - std::sqrt(s)) / a, y = o.y + d.y * k;
        return k > 0 && y >= low + lift && y <= b.y1 + lift ? k : -1.0;
    };
    for (size_t i = 0; i < report_.parts.size(); ++i) if (const double k = touch(o, d, report_.parts[i], lift(i), 0.4); k > 0 && k < best.far) best = {k, int(i), -1, 0};
    for (size_t b = 0; b < report_.branches.size() && b < design_.branches.size(); ++b) {
        const Hung& h = report_.branches[b];
        for (size_t s = 0; s < h.seats.size(); ++s) {
            const Quat turn = fromTo({0, 1, 0}, h.seats[s].up);
            const Vec3 from = turn.unrotate(o - h.seats[s].foot - Vec3{0, h.host >= 0 ? lift(size_t(h.host)) : 0, 0}), way = turn.unrotate(d);
            for (size_t k = 0; k < h.built.parts.size(); ++k)
                if (const double q = touch(from, way, h.built.parts[k], 0, 0.15); q > 0 && q < best.far) best = {q, int(k), int(b), int(s)};
        }
    }
    return best;
}

// ---- Hanging something on ----------------------------------------------------------------------------

std::vector<Branch> Builder::strip(Rocket& r, const std::string& id) {     // what hangs on a part goes where the part goes
    std::vector<Branch> off;
    std::vector<std::string> gone{id};
    for (size_t i = 0; i < r.branches.size();) {                            // a branch only ever hangs on an earlier one
        if (std::find(gone.begin(), gone.end(), r.branches[i].on) == gone.end()) { ++i; continue; }
        for (const Part& p : r.branches[i].parts) gone.push_back(p.id);
        off.push_back(std::move(r.branches[i]));
        r.branches.erase(r.branches.begin() + long(i));
    }
    return off;
}
std::string Builder::freeSideId() const {
    for (int k = 1; ; ++k) {
        const std::string id = "s" + std::to_string(k);
        bool used = false;
        for (const Branch& b : design_.branches) used |= b.id == id || b.id.rfind(id + "-", 0) == 0;
        for (const Part& p : design_.parts) used |= p.id.rfind(id + "-", 0) == 0;
        if (!used) return id;
    }
}
std::string Builder::freePartId(const Branch& b) const {
    for (int k = 1; ; ++k) { std::string id = b.id + "-" + std::to_string(k); bool used = false; for (const Part& p : b.parts) used |= p.id == id; if (!used && at(id) < 0) return id; }
}
void Builder::hang(int what) {
    const Part* host = part();
    const Built* on = built();
    if (!host || !on) return;
    Branch b;
    b.on = host->id; b.id = freeSideId();
    const int stage = side_ >= 0 ? report_.branches[size_t(side_)].stage : on->stage - 1;
    Fluid fuel = Fluid::Methane;
    if (stage >= 0 && stage < int(report_.stages.size())) if (const int e = report_.stages[size_t(stage)].engine; e >= 0) fuel = report_.parts[size_t(e)].e.fuel;
    const double wide = std::max(0.5, host->d);
    auto add = [&](Part p, const char* name) { p.id = freePartId(b); p.name = name; b.parts.push_back(std::move(p)); };
    auto cap = [&](double d) { Part p = make(Kind::Nose, d); p.L = d * 1.6; p.cargo = 0; return p; };
    if (what == 0) {
        const double d = std::clamp(wide * 0.45, 1.0, 4.0);
        add(cap(d), "Booster nose");
        Part ox = make(Kind::Tank, d), burn = make(Kind::Tank, d, fuel), engine = make(Kind::Engines, d, fuel);
        ox.L = d * 4; burn.L = d * 3; engine.n = 1; engine.L = std::max(1.5, d * 0.7);
        add(ox, "Booster oxygen"); add(burn, "Booster fuel"); add(engine, "Booster engine");
        Rocket alone; alone.plan = design_.plan; alone.own = design_.own; alone.parts = b.parts;
        tidy(alone);
        b.parts = balanced(alone, 0).parts;
    } else if (what == 1) {
        b.name = "Side tank"; b.feed = true;
        const double d = std::clamp(wide * 0.45, 0.6, 4.0);
        add(cap(d), "Tank nose");
        Part ox = make(Kind::Tank, d), burn = make(Kind::Tank, d, fuel);
        ox.L = d * 3; burn.L = d * 2.4;
        add(ox, "Side oxygen"); add(burn, "Side fuel");
        Part end = make(Kind::Ring, d); end.L = 0.6; add(end, "Tank tail");
    } else if (what == 2) {
        b.name = "Side engine"; b.drop = Branch::Never;
        Part e = make(Kind::Engines, std::clamp(wide * 0.3, 0.8, 2.5), fuel);
        e.n = 1; e.L = 1.5; add(e, "Side engine");
    } else if (what == 3) {
        b.name = "Pod"; b.drop = Branch::Never; b.angles = {0};
        const double d = std::clamp(wide * 0.25, 0.4, 2.0);
        Part p = make(Kind::Bay, d); p.L = d * 1.6; p.equip = 200; p.label = "Whatever you put in it";
        p.shape = {{0, 0.1}, {0.35, 0.9}, {0.6, 1}, {0.85, 0.6}, {1, 0.05}};
        add(p, "Pod");
    } else if (what == 4) {
        b.name = host->name; Part p = *host; p.real.clear(); add(p, host->name.c_str());
    } else b.name = "My own";
    later_ = [this, b] {
        edit("Hung on " + b.name, [&] { design_.branches.push_back(b); });
        refresh();
        chooseSide(int(design_.branches.size()) - 1, b.parts.empty() ? -1 : 0);
        const Hung& h = report_.branches.back();
        if (!h.seats.empty()) burst(h.seats[0].foot.y, report_.parts[size_t(std::max(0, h.host))].R, 0.7);
        ++snaps_; sinceSnap_ = 0;
    };
}
void Builder::hangMenu() {
    const Ui::Box b{12, 80, kWide - 12, 700};
    ui_.area(b); ui_.rect(b, kPanel, 10);
    float y = b.y + 14;
    ui_.text("Hang beside it", b.x + 18, y, 28, kText, true);
    if (ui_.button({b.x + b.w - 90, y, 76, 36}, "Close", Ui::Style::Quiet, true, 19)) hanging_ = false;
    y += 44;
    if (const Part* p = part()) ui_.text("On: " + ui_.cut(p->name, 20, 300), b.x + 18, y, 20, kDim);
    y += 34;
    static const char* const kWhat[][2] = {
        {"A booster", "Nose, two tanks and an engine. Falls off when it is empty."}, {"A tank", "It feeds the engines of the stage that holds it."},
        {"An engine", "Drinks from the tanks of the stage that holds it."}, {"A pod", "A small round shell for gear or cargo."},
        {"The same as this part", "Every part can also hang on the side."}, {"Nothing yet", "Struts only. You add every part yourself."}};
    for (int k = 0; k < 6; ++k) {
        const Ui::Box r{b.x + 12, y, b.w - 24, 86};
        ui_.rect(r, ui_.hover(r) ? kHover : kRaised, 8);
        ui_.text(kWhat[k][0], r.x + 14, r.y + 8, 23, kText, true);
        ui_.paragraph(kWhat[k][1], r.x + 14, r.y + 36, 18, r.w - 28, kDim);
        if (ui_.click(r)) hang(k);
        y += 94;
    }
}

// ---- The panel of one of them ------------------------------------------------------------------------

void Builder::sidePanel() {
    Branch* b = side();
    if (!b || side_ >= int(report_.branches.size())) return;
    const Ui::Box box{12, 80, kWide - 12, 988};
    ui_.area(box); ui_.rect(box, kPanel, 10);
    column_ = 12;
    const float x = 30, w = 336;
    std::string name = b->name;
    if (ui_.field("side-" + b->id, {box.x + 12, 90, 262, 42}, name) == Ui::Change::Done && !name.empty() && name != b->name) edit("Renamed " + b->name, [&] { b->name = name; });
    if (ui_.button({box.x + box.w - 88, 92, 76, 38}, "Close", Ui::Style::Quiet, true, 19)) { side_ = -1; column_ = -1; return; }
    const Ui::Box inside{box.x, 138, box.w, box.h - 66};
    ui_.scissor(inside);
    float y = 142 - sideScroll_;
    const float from = y;
    const Hung& h = report_.branches[size_t(side_)];
    const int copies = int(b->angles.size());

    // Its parts, from the nose down
    ui_.text("Its parts, from the nose down", x, y + 4, 20, kDim);
    y += 34;
    for (int k = 0; k < int(b->parts.size()); ++k) {
        const Ui::Box r{x, y, w, 40};
        const bool on = k == sideNo_;
        ui_.rect(r, on ? Color{42, 74, 112, 255} : ui_.hover(r) ? kHover : kRaised, 6);
        ui_.text(ui_.cut(b->parts[size_t(k)].name, 20, on ? 190 : 220), x + 12, y + 9, 20, kText, on);
        if (on) {
            if (ui_.button({x + w - 124, y + 4, 40, 32}, "Up", Ui::Style::Plain, k > 0, 17)) later_ = [this, k] { edit("Moved a part", [&] { auto& v = design_.branches[size_t(side_)].parts; std::swap(v[size_t(k)], v[size_t(k - 1)]); }); --sideNo_; };
            if (ui_.button({x + w - 80, y + 4, 72, 32}, "Down", Ui::Style::Plain, k + 1 < int(b->parts.size()), 17)) later_ = [this, k] { edit("Moved a part", [&] { auto& v = design_.branches[size_t(side_)].parts; std::swap(v[size_t(k)], v[size_t(k + 1)]); }); ++sideNo_; };
        } else {
            if (k < int(h.built.parts.size())) ui_.text(weight(h.built.parts[size_t(k)].dry + h.built.parts[size_t(k)].prop), x + w - 10, y + 10, 18, kDim, false, 1);
            if (ui_.click(r)) sideNo_ = k;
        }
        y += 44;
    }
    static const struct { const char* name; Kind kind; Fluid fluid; } kNew[] = {
        {"Nose", Kind::Nose, Fluid::Oxygen}, {"Oxygen", Kind::Tank, Fluid::Oxygen}, {"Fuel", Kind::Tank, Fluid::Methane}, {"Engine", Kind::Engines, Fluid::Methane},
        {"Bay", Kind::Bay, Fluid::Oxygen}, {"Tube", Kind::Ring, Fluid::Oxygen}, {"Split", Kind::Separator, Fluid::Oxygen}, {"Capsule", Kind::Capsule, Fluid::Oxygen}};
    ui_.text("Add below the one that is picked", x, y + 2, 18, kFaint);
    y += 26;
    for (int k = 0; k < 8; ++k) {
        const float bw = (w - 18) / 4;
        if (ui_.button({x + float(k % 4) * (bw + 6), y + float(k / 4) * 38, bw, 33}, kNew[k].name, Ui::Style::Plain, true, 17)) {
            const double d = part() ? part()->d : b->parts.empty() ? 1.5 : b->parts.back().d;
            Fluid fluid = kNew[k].fluid;
            for (const Part& p : b->parts) if (p.kind == Kind::Engines && fluid != Fluid::Oxygen) for (const rocket::Engine& e : engines()) if (e.id == p.engine) fluid = e.fuel;
            Part p = make(kNew[k].kind, d, fluid);
            p.id = freePartId(*b); p.d = d;
            if (p.kind == Kind::Engines) p.n = 1;
            if (p.kind == Kind::Nose) p.cargo = 0;
            const int to = b->parts.empty() ? 0 : sideNo_ + 1;
            later_ = [this, p, to] { edit("Added " + p.name, [&] { auto& v = design_.branches[size_t(side_)].parts; v.insert(v.begin() + std::clamp(to, 0, int(v.size())), p); }); sideNo_ = to; ++snaps_; sinceSnap_ = 0; };
        }
    }
    y += 82;

    heading(y, "Where it hangs");
    y += ui_.paragraph("Or drag it on the rocket: up and down along the hull, sideways around it.", x, y, 18, w, kFaint) + 6;
    number("s-at", y, "Height on its part", b->at, 0, 1, 0.01, "", "0 is its lower edge, 1 its upper edge.", 2);
    double n = copies;
    if (number("s-n", y, "How many", n, 1, 12, 1, "", "All of them are the same.", 0)) spreadOut(b->angles, std::clamp(int(std::round(n)), 1, 60), b->angles[0]);
    double turned = b->angles[0];
    if (number("s-turn", y, "Angle on the hull", turned, 0, 360, 1, "°", "Where around the hull it sits.", 0)) { const double by = turned - b->angles[0]; if (uneven_) b->angles[0] = turned; else for (double& a : b->angles) a = std::fmod(a + by + 720, 360); }
    if (copies > 1) {
        if (!even(b->angles)) uneven_ = true;
        bool same = !uneven_;
        if (ui_.check({x, y, w, 30}, "Evenly spaced", same)) { uneven_ = !same; if (same) edit("Spaced evenly", [&] { spreadOut(b->angles, copies, b->angles[0]); }); }
        ui_.hint({x, y, w, 30}, "Turn it off to put every copy where you want. If the weight is uneven the engines have to push against it, and a rocket that is too uneven tips over.");
        y += 38;
        if (uneven_) for (int k = 1; k < std::min(copies, 12); ++k) number("s-a" + std::to_string(k), y, "Number " + std::to_string(k + 1), b->angles[size_t(k)], 0, 360, 1, "°", "", 0);
    } else uneven_ = false;
    number("s-gap", y, "Gap between the hulls", b->gap, 0, 5, 0.05, "m", "Engines and noses need room. A wide gap needs longer struts.", 2);
    number("s-lean", y, "Leans outward", b->lean, -30, 30, 0.5, "°", "Its engine then pushes a little sideways too.", 1);
    number("s-roll", y, "Turned around itself", b->roll, 0, 360, 1, "°", "Matters for fins and for things that hang on it.", 0);

    heading(y, "Struts that hold it");
    number("s-area", y, "Metal in each strut", b->join.area, 1, 400, 1, "cm²", "The cut through one strut. Too thin and it tears off.", 0);
    number("s-many", y, "Struts at each end", b->join.n, 1, 12, 1, "", "They share the load.", 0);
    {
        std::vector<std::string> names;
        std::vector<std::string> ids;
        int now = 0;
        for (const Material& m : materials()) { if (m.id == b->join.mat) now = int(ids.size()); ids.push_back(m.id); names.push_back(m.name); }
        for (const Material& m : design_.own) { if (m.id == b->join.mat) now = int(ids.size()); ids.push_back(m.id); names.push_back(m.name); }
        if (ui_.list("s-mat", {x, y, w, 62}, "Made of", names, now)) edit("Struts of " + b->name, [&] { b->join.mat = ids[size_t(now)]; });
        y += 70;
    }
    line(y, "They weigh", weight(h.struts) + " a copy", kText);
    if (h.strutCan > 0 && h.strut > 0) line(y, "Hold", tenth(h.strutCan / h.strut) + " times the load", h.strut > h.strutCan ? kBad : h.strut * design_.plan.sf > h.strutCan ? kWarn : kGood);

    heading(y, "In flight");
    ui_.text("Falls off", x, y, 20, kDim); y += 28;
    const int when = ui_.choice({x, y, w, 38}, {"Never", "When empty", "At a time"}, int(b->drop), 18);
    if (when != int(b->drop)) edit("When " + b->name + " falls off", [&] { b->drop = Branch::When(when); });
    y += 48;
    if (b->drop == Branch::Time) number("s-t", y, "After liftoff", b->dropT, 0, 600, 1, "s", "", 0);
    bool feed = b->feed;
    if (ui_.check({x, y, w, 30}, "Feeds the rocket's engines", feed)) edit("Feed of " + b->name, [&] { b->feed = feed; });
    ui_.hint({x, y, w, 30}, "Pipes run across, so the rocket still has full tanks when this falls off. Hard to build for real, and no rocket has flown to orbit with it between full boosters.");
    y += 42;
    line(y, "One weighs", weight(h.kg()), kText);
    if (h.borrows) line(y, "Fuel", "from the stage that holds it", kText);
    else if (h.use > 0 && !h.built.stages.empty() && h.built.stages[0].flow > 0) line(y, "Burns for", whole(h.use / h.built.stages[0].flow) + " s", kText);
    if (std::abs(report_.tip) > 0.01) line(y, "Uneven weight uses", whole(report_.tip * 100) + "% of the steering", report_.tip > 1 ? kBad : report_.tip > 0.5 ? kWarn : kText);
    y += 8;
    if (ui_.button({x, y, w, 40}, "Take it off the rocket", Ui::Style::Bad)) removeSide(side_);
    y += 54;

    ui_.endScissor();
    const float tall = y - from, room = std::max(0.0f, tall - inside.h + 16);
    if (ui_.hover(inside) && in_.wheel != 0) sideScroll_ -= in_.wheel * 60;
    sideScroll_ = std::clamp(sideScroll_, 0.0f, room);
    if (room > 0) { const float s = inside.h * inside.h / (tall + 16); ui_.rect({box.x + box.w - 8, inside.y + (inside.h - s) * sideScroll_ / room, 4, s}, kFaint, 2); }
    column_ = -1;
}
void Builder::removeSide(int i) {
    if (i < 0 || i >= int(design_.branches.size())) return;
    later_ = [this, i] {
        const std::string what = "Took off " + design_.branches[size_t(i)].name;
        edit(what, [&] {
            const Branch b = design_.branches[size_t(i)];
            design_.branches.erase(design_.branches.begin() + i);
            for (const Part& p : b.parts) strip(design_, p.id);
        });
        side_ = -1;
        offer(what, "Undo", [this] { undo(true); });
    };
}
void Builder::removeSidePart(int k) {
    Branch* b = side();
    if (!b || k < 0 || k >= int(b->parts.size())) return;
    if (b->parts.size() == 1) { removeSide(side_); return; }
    later_ = [this, k] {
        const std::string what = "Took off " + design_.branches[size_t(side_)].parts[size_t(k)].name;
        edit(what, [&] { auto& v = design_.branches[size_t(side_)].parts; const std::string id = v[size_t(k)].id; v.erase(v.begin() + k); strip(design_, id); });
        sideNo_ = std::min(k, int(design_.branches[size_t(side_)].parts.size()) - 1);
        offer(what, "Undo", [this] { undo(true); });
    };
}

// ---- By hand ------------------------------------------------------------------------------------------

double Builder::metres(const Vec3& at) const { return dot(at - view_.pos, view_.forward) * std::tan(view_.fov * kDeg / 2) / 540; }     // of one step on the screen, that far away

void Builder::dragSide() {
    Branch* b = side();
    if (!b || side_ >= int(report_.branches.size())) return;
    const Hung& h = report_.branches[size_t(side_)];
    if (h.host < 0 || size_t(seat_) >= h.seats.size()) return;
    const Hung::Seat& s = h.seats[size_t(seat_)];
    const double m = metres(foot() + s.foot), dx = in_.moved.x / ui_.unit() * m, dy = -in_.moved.y / ui_.unit() * m;
    if (dx == 0 && dy == 0) return;
    // Up and down: from part to part along the main stack, or within the part when it hangs on another branch
    const double y = s.foot.y + dy, front = dot(s.in, view_.forward) >= 0 ? 1 : -1, away = std::max(0.5, std::hypot(s.foot.x, s.foot.z));
    const int host = at(b->on);
    edit("Moved " + b->name, [&] {
        if (host >= 0) {
            for (size_t i = 0; i < report_.parts.size(); ++i) if (const Built& o = report_.parts[i]; (y >= o.y0 || i + 1 == report_.parts.size()) && (y <= o.y1 || i == 0)) {
                b->on = design_.parts[i].id; b->at = clamp((y - o.y0) / std::max(0.01, o.y1 - o.y0), 0, 1); break;
            }
        } else b->at = clamp(b->at + dy / 5, 0, 1);
        for (double& a : b->angles) a = std::fmod(a + front * dx / away / kDeg + 720, 360);
    });
}

// Points on the hull that can be pulled
void Builder::handles() {
    Part* p = part();
    const Built* o = built();
    if (!p || !o || p->shape.size() < 2 || held_.on || !landing_.empty()) { handle_ = -1; return; }
    Vec3 base = foot() + Vec3{0, o->y0, 0}, up{0, 1, 0};
    if (side_ >= 0) {
        const Hung& h = report_.branches[size_t(side_)];
        if (h.seats.empty()) return;
        const Hung::Seat& s = h.seats[std::min(size_t(std::max(0, seat_)), h.seats.size() - 1)];
        up = s.up; base = foot() + s.foot + up * o->y0 + Vec3{0, h.host >= 0 ? lift(size_t(h.host)) : 0, 0};
    } else base.y += lift(size_t(selected_));
    const Vec3 out = normalize(cross(view_.forward, up));
    const double tall = o->y1 - o->y0;
    auto spot = [&](const Part::Point& q) { return base + up * (q.at * tall) + out * (q.r * p->d / 2); };
    // The outline
    Vector2 last{};
    bool had = false;
    for (const auto& [y, r] : sideOf(*p)) {
        Vector2 q{};
        const bool seen = project(base + up * (y / p->L * tall) + out * r, q);
        if (seen && had) ui_.line(last.x, last.y, q.x, q.y, kBlue, 2.5f);
        last = q; had = seen;
    }
    if (!in_.down) handle_ = -1;
    for (int k = 0; k < int(p->shape.size()); ++k) {
        Vector2 q{};
        if (!project(spot(p->shape[size_t(k)]), q)) continue;
        const Ui::Box b{q.x - 15, q.y - 15, 30, 30};
        ui_.area(b);
        const bool over = ui_.hover(b) || handle_ == k;
        ui_.disc(q.x, q.y, over ? 11.0f : 8.5f, kInk); ui_.disc(q.x, q.y, over ? 9.0f : 6.5f, over ? kActive : kBlue);
        ui_.hint(b, "Pull it. In and out changes the width here, up and down moves the point.");
        if (over && in_.pressed && ui_.hover(b)) { handle_ = point_ = k; }
    }
    if (handle_ >= 0 && handle_ < int(p->shape.size()) && (in_.moved.x != 0 || in_.moved.y != 0)) {
        const double m = metres(spot(p->shape[size_t(handle_)]));
        const int k = handle_, n = int(p->shape.size());
        const Vector2 by{in_.moved.x / ui_.unit(), in_.moved.y / ui_.unit()};
        edit("Shape of " + p->name, [&] {
            Part::Point& q = p->shape[size_t(k)];
            const Vec3 right = normalize(cross(view_.forward, view_.up)), move = right * (by.x * m) - cross(right, view_.forward) * (by.y * m);
            double r = q.r + dot(move, out) / (p->d / 2);
            if (k > 0 && k + 1 < n) q.at = clamp(q.at + dot(move, up) / std::max(0.1, tall), p->shape[size_t(k - 1)].at + 0.01, p->shape[size_t(k + 1)].at - 0.01);
            r = std::max(0.0, r);
            if (r > 1) {                                   // further out than the part is wide: the part grows, the other points stay
                const double grow = std::min(r, 30 / p->d);
                p->d *= grow;
                for (Part::Point& z : p->shape) z.r /= grow;
                r = 1;
            }
            q.r = r;
        });
    }
}
void Builder::shapeSettings(Part& p, float& y) {
    const float x = ui_.width() - kWide + 18, w = 336;
    heading(y, "Shape");
    if (p.shape.empty()) {
        if (ui_.button({x, y, w, 42}, "Shape it by hand")) {
            const double top = built() ? clamp(built()->top / std::max(0.05, p.d / 2), 0.02, 1) : 1;
            const bool nose = p.kind == Kind::Nose || p.kind == Kind::Capsule;
            later_ = [this, id = p.id, top, nose] {
                Part* q = partIn(design_, id);
                if (q) edit("Shape of " + q->name, [&] { if (nose) q->shape = {{0, 1}, {0.35, 0.92}, {0.7, 0.6}, {1, std::min(top, 0.08)}}; else q->shape = {{0, 1}, {0.33, 1}, {0.67, 1}, {1, top}}; });
            };
        }
        ui_.hint({x, y, w, 42}, "Puts points on its side that you can pull in any direction. Weight, strength, room inside and air drag follow the shape.");
        y += 52;
        return;
    }
    y += ui_.paragraph("Pull the blue points on the rocket, or type the numbers here. Everything follows the shape: weight, strength, room inside, drag and heat.", x, y, 18, w, kDim) + 6;
    bool smooth = p.smooth;
    if (ui_.check({x, y, w, 30}, "Smooth curve through the points", smooth)) edit("Shape of " + p.name, [&] { p.smooth = smooth; });
    y += 38;
    point_ = std::clamp(point_, 0, int(p.shape.size()) - 1);
    {
        double k = point_ + 1;
        const Ui::Change c = ui_.slider("sh-k", {x, y, w, 54}, "Point, from the bottom", k, 1, double(p.shape.size()), 1, "", 0);
        if (c != Ui::Change::None) point_ = std::clamp(int(std::round(k)) - 1, 0, int(p.shape.size()) - 1);
        y += 60;
    }
    Part::Point& q = p.shape[size_t(point_)];
    double wide = q.r * p.d, high = q.at * p.L;
    if (number("sh-r", y, "Width here", wide, 0, p.d, 0.01, "m", "The widest point sets the width of the part.", 2)) q.r = clamp(wide / p.d, 0, 1);
    if (point_ > 0 && point_ + 1 < int(p.shape.size())) if (number("sh-at", y, "Height of the point", high, 0, p.L, 0.01, "m", "", 2)) q.at = clamp(high / p.L, p.shape[size_t(point_ - 1)].at + 0.003, p.shape[size_t(point_ + 1)].at - 0.003);
    if (ui_.button({x, y, 162, 38}, "Add a point", Ui::Style::Plain, p.shape.size() < 40, 19)) {
        size_t k = std::min(size_t(point_), p.shape.size() - 2);
        const Part::Point a = p.shape[k], b = p.shape[k + 1];
        later_ = [this, id = p.id, k, a, b] { if (Part* z = partIn(design_, id)) { edit("Shape of " + z->name, [&] { z->shape.insert(z->shape.begin() + long(k) + 1, {(a.at + b.at) / 2, (a.r + b.r) / 2}); }); point_ = int(k) + 1; } };
    }
    if (ui_.button({x + 174, y, 162, 38}, "Take it out", Ui::Style::Plain, p.shape.size() > 2, 19)) later_ = [this, id = p.id, k = point_] { if (Part* z = partIn(design_, id); z && z->shape.size() > 2) edit("Shape of " + z->name, [&] { z->shape.erase(z->shape.begin() + k); }); };
    y += 44;
    if (ui_.button({x, y, w, 38}, "Back to the usual shape", Ui::Style::Quiet, true, 19)) later_ = [this, id = p.id] { if (Part* z = partIn(design_, id)) edit("Shape of " + z->name, [&] { z->shape.clear(); }); };
    y += 48;
}

}  // namespace salvus
