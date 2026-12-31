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


// ---- The inside of an engine ----------------------------------------------------------------------------

void Builder::engineDialog(const Ui::Box& b) {
    Part* p = part();
    if (!p || p->kind != Kind::Engines || p->engine != "custom") { dialog_ = Dialog::None; return; }
    OwnEngine& e = p->own;
    OwnEngine::Inside& in = e.inside;
    const double bar = tankBar(side_ >= 0 ? side()->parts : design_.parts, side_ >= 0 ? sideNo_ : selected_);
    if (!(lookedAt_ == e) || lookedBar_ != bar) { engineSeen_ = lookInside(e, bar); lookedAt_ = e; lookedBar_ = bar; }
    const InsideReport r = engineSeen_;                      // as it was before this picture's changes
    ui_.text("Inside of " + ui_.cut(p->name, 32, 600, true), b.x + 28, b.y + 18, 32, kText, true);
    auto pickList = [&](const std::string& id, float& y, const std::string& label, const std::vector<std::string>& options, int now, const std::function<void(int)>& set) {
        if (ui_.list(id, {column_ + 18, y, 336, 62}, label, options, now)) edit(label, [&] { set(now); });
        y += 70;
    };
    // Left: flame and pumps
    column_ = b.x + 8;
    float y = b.y + 70;
    pickList("e-fuel", y, "Burns oxygen with", {"Methane", "Kerosene", "Hydrogen"}, int(e.fuel) - 1, [&](int k) { e.fuel = Fluid(k + 1); e.mix = k == 2 ? 6 : k == 1 ? 2.6 : 3.6; });
    number("e-pc", y, "Chamber pressure", e.pc, 5, 330, 1, "bar", "How hard the gas is squeezed. Heat on the wall grows almost as fast.");
    number("e-throat", y, "Throat width", e.throat, 10, 900, 1, "mm", "The narrowest place. It sets how much gas gets through.");
    number("e-ratio", y, "Nozzle end over throat", e.ratio, 3, 250, 1, "times", "A big bell is better in space. Near the ground the flow tears off if it is too big.");
    number("e-mix", y, "Oxygen for each kg of fuel", e.mix, 1, 8, 0.05, "kg", "Less oxygen makes a cooler flame.", 2);
    number("e-lstar", y, "Chamber volume over throat", in.lstar, 0.3, 3, 0.01, "m", "Room for the flame to finish. Too little and fuel leaves unburnt, too much and there is more wall to cool.", 2);
    number("e-contr", y, "Chamber width over throat", in.contraction, 1.3, 8, 0.1, "times", "By area. A narrow chamber loses pressure.", 1);
    number("e-bell", y, "Bell length", in.bell, 50, 120, 1, "%", "Compared with a plain cone. Shorter is lighter and wastes a little.");
    number("e-inj", y, "Pressure lost in the injector", in.injector, 2, 50, 1, "%", "It keeps the flame from shaking the pipes. Below about 15 % the engine can start to pulse.");
    pickList("e-cycle", y, "Pumps are driven by", {"Nothing, the tanks push|heavy tanks", "A side burner|simple", "All of the gas|most efficient", "Heat from the wall|small engines"}, int(in.cycle), [&](int k) { in.cycle = OwnEngine::Cycle(k); });
    if (in.cycle != OwnEngine::Pressure) {
        number("e-rpm", y, "Pump speed", in.rpm, 2000, 100000, 500, "rpm", "Faster pumps are lighter, but they tear bubbles into the oxygen.");
        number("e-kpump", y, "Pump efficiency", in.kPump, 0.4, 0.85, 0.01, "", "Good big pumps reach about 0.75 to 0.8, small ones less.", 2);
        bool helper = in.helper;
        if (ui_.check({column_ + 18, y, 336, 30}, "A slow helper pump in front", helper)) edit("Helper pump", [&] { in.helper = helper; });
    }
    // Middle: what keeps the wall from melting
    column_ = b.x + 378;
    y = b.y + 70;
    bool cooled = in.cooled;
    if (ui_.check({column_ + 18, y, 336, 30}, "Fuel runs through the wall and cools it", cooled)) edit("Cooling", [&] { in.cooled = cooled; });
    y += 40;
    if (in.cooled) {
        std::vector<std::string> names;
        int now = 0;
        for (size_t k = 0; k < liners().size(); ++k) { names.push_back(liners()[k].second); if (liners()[k].first == in.liner) now = int(k); }
        pickList("e-liner", y, "Metal of the wall", names, now, [&](int k) { in.liner = liners()[size_t(k)].first; });
        const int tubes = ui_.choice({column_ + 18, y, 336, 38}, {"Milled channels", "Round tubes"}, in.tubes ? 1 : 0, 18);
        if ((tubes == 1) != in.tubes) edit("Channels or tubes", [&] { in.tubes = tubes == 1; });
        y += 48;
        number("e-n", y, "How many", in.channels, 10, 1200, 1, "", "They have to fit around the throat.", 0);
        number("e-w", y, "Width at the throat", in.width, 0.3, 10, 0.05, "mm", "Narrow channels make the fuel fast, and fast fuel cools better but loses pressure.", 2);
        number("e-h", y, "Depth", in.depth, 0.3, 25, 0.05, "mm", "Shallow cools better and costs more pressure.", 2);
        number("e-t", y, "Metal to the flame", in.wall, 0.2, 5, 0.05, "mm", "Thin stays cooler. Too thin and the fuel pressure bends it.", 2);
        const int back = ui_.choice({column_ + 18, y, 336, 38}, {"One way", "Down and back up"}, in.passes > 1.5 ? 1 : 0, 18);
        if ((back == 1) != (in.passes > 1.5)) edit("Way of the fuel", [&] { in.passes = back + 1; });
        y += 48;
        number("e-share", y, "Share of the fuel that cools", in.coolShare, 5, 100, 1, "%", "");
        number("e-to", y, "Cooled down to", in.coolTo, 1.1, std::max(20.0, e.ratio), 0.5, "x throat", "How far down the bell the channels reach.", 1);
    }
    number("e-film", y, "Fuel sprayed along the wall", in.film, 0, 20, 0.5, "%", "A cold film protects the wall. That fuel burns badly.", 1);
    if (ui_.button({column_ + 18, y + 6, 336, 40}, "Back to the short formula", Ui::Style::Quiet, true, 19)) { edit("Closed the engine", [&] { in.on = false; }); dialog_ = Dialog::None; }
    column_ = -1;

    // Right: a cut through it, to scale
    const float x = b.x + 760, w = b.w - 760 - 24;
    const Ui::Box pic{x, b.y + 70, w, 300};
    ui_.rect(pic, kDeep, 8);
    const double Dt = e.throat / 1000, De = Dt * std::sqrt(e.ratio), Dc = Dt * std::sqrt(in.contraction), At = kPi / 4 * Dt * Dt, Ac = At * in.contraction;
    const double cone = (Dc - Dt) / 2 / std::tan(35 * kDeg), pot = std::max(0.05 * Dc, (in.lstar * At - cone * (Ac + At + std::sqrt(Ac * At)) / 3) / Ac), bell = (De - Dt) / 2 / std::tan(15 * kDeg) * in.bell / 100, all = pot + cone + bell;
    auto wide = [&](double s) { return s < pot ? Dc : s < pot + cone ? lerp(Dc, Dt, (s - pot) / cone) : Dt + (De - Dt) * std::pow((s - pot - cone) / std::max(bell, 1e-6), 0.7); };
    const double k = std::min((pic.w - 60) / all, 250 / std::max(De, Dc));
    const float left = pic.x + (pic.w - float(all * k)) / 2, mid = pic.y + 146;
    const int columns = std::max(20, int(all * k));
    const bool melts = r.wallT > r.wallLimit;
    for (int i = 0; i < columns; ++i) {
        const double s = all * (i + 0.5) / columns, D = wide(s), hot = s < pot + cone ? 1 : std::pow(clamp(Dt / D, 0.0, 1.0), 1.1);
        const float half = float(D * k / 2), px = left + float(i);
        ui_.rect({px, mid - half, 1.6f, 2 * half}, {(unsigned char)(70 + 185 * hot), (unsigned char)(40 + 150 * hot * hot), (unsigned char)(60 + 50 * hot), 255});
        const bool cool = in.cooled && (s < pot + cone || D * D / (Dt * Dt) <= in.coolTo);
        const float thick = std::max(3.0f, cool ? float((in.wall * 2 + in.depth) / 1000 * k) : 2.0f);
        const Color c = std::abs(s - pot - cone - r.hotAt) < all * 0.02 && melts ? kBad : cool ? kBlue : Color{140, 148, 158, 255};
        ui_.rect({px, mid - half - thick, 1.6f, thick}, c); ui_.rect({px, mid + half, 1.6f, thick}, c);
    }
    ui_.rect({left - 8, mid - float(Dc * k / 2) - 6, 8, float(Dc * k) + 12}, {120, 128, 138, 255}, 2);
    ui_.text(tenth(all) + " m long, " + tenth(De) + " m wide at the end", pic.x + 14, pic.y + 270, 18, kDim);
    ui_.text(in.cooled ? "Blue: fuel in the wall" : "No cooling", pic.x + pic.w - 14, pic.y + 270, 18, in.cooled ? kBlue : kWarn, false, 1);
    // A piece of the wall at the throat, much larger
    if (in.cooled) {
        const Ui::Box cut{x, b.y + 380, w, 96};
        ui_.rect(cut, kDeep, 8);
        const double pitch = kPi * (e.throat + 2 * in.wall) / in.channels, deep = in.wall * 2 + in.depth;
        const float z = float(std::min(56 / deep, double(cut.w) / (3 * pitch)));
        ui_.rect({cut.x + 10, cut.y + 8, cut.w - 20, float(deep) * z}, {186, 116, 74, 255});
        for (float q = cut.x + 12; q + float(in.width) * z < cut.x + cut.w - 12; q += std::max(2.0f, float(pitch) * z)) ui_.rect({q, cut.y + 8 + float(in.wall) * z, float(in.width) * z, float(in.depth) * z}, {50, 96, 150, 255}, in.tubes ? float(in.width) * z / 2 : 0);
        ui_.text("The wall at the throat, flame below. " + (r.ribs > 0 ? tenth(r.ribs) + " mm of metal between two channels" : std::string("The channels do not fit around it")), cut.x + 14, cut.y + 70, 17, r.ribs > 0 ? kDim : kBad);
    }
    // What comes out
    y = b.y + 488;
    const float half = (w - 24) / 2;
    int cell = 0;
    auto fact = [&](const std::string& a, const std::string& v, Color c) {
        const float fx = x + float(cell % 2) * (half + 24), fy = y + float(cell / 2) * 28;
        ui_.text(a, fx, fy, 19, kDim); ui_.text(v, fx + half, fy, 19, c, false, 1);
        ++cell;
    };
    const rocket::Engine& g = r.engine;
    char t[48];
    fact("Push at sea level", g.space || g.sea <= 0 ? "only for space" : whole(g.sea / 1000) + " kN", kText);
    fact("Push in space", whole(g.vac / 1000) + " kN", kText);
    fact("Thrift (specific impulse)", whole(g.isp) + " s", kText);
    fact("Weighs", weight(g.mass), kText);
    fact("Burnt before the throat", tenth(r.burnt * 100) + "%", r.burnt < 0.97 ? kWarn : kText);
    fact("Heat at the throat", tenth(r.throatHeat / 1e6) + " MW/m²", kText);
    fact("Hottest wall", whole(r.wallT - 273) + " °C", melts ? kBad : r.wallT > r.wallLimit * 0.95 ? kWarn : kGood);
    fact("It may get", whole(r.wallLimit - 273) + " °C", kText);
    fact("Wall load over limit", tenth(r.wallStress), r.wallStress > 1 ? kBad : kText);
    fact("Lost in the channels", whole(r.coolDrop) + " bar", kText);
    fact("Fuel leaves the wall at", whole(r.coolantOut - 273) + " °C", kText);
    std::snprintf(t, sizeof t, "%.1f MW", r.power / 1e6);
    fact("Pumps need", t, r.fed ? kText : kBad);
    fact("Fuel pump", whole(r.pumpFuel) + " bar", kText);
    fact("Oxygen pump", whole(r.pumpOx) + " bar", kText);
    y += float((cell + 1) / 2) * 28 + 10;
    if (r.wrong.empty()) ui_.text("Nothing wrong. This engine should run.", x, y, 21, kGood, true);
    ui_.scissor({x, y, w, b.y + b.h - y - 12});
    for (const rocket::Note& q : r.wrong) {
        ui_.disc(x + 7, y + 12, 5, q.stop ? kBad : kWarn);
        ui_.text(ui_.cut(q.title, 20, w - 30, true), x + 22, y, 20, kText, true);
        y += 25 + ui_.paragraph(q.text, x + 22, y + 25, 17, w - 30, kDim) + 8;
    }
    ui_.endScissor();
}

}  // namespace salvus
