// The rocket builder's workshop: the shelf, the crane that parts hang from, the part screen and the guided steps.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "builder.hpp"

namespace salvus {
using namespace rocket;
using namespace look;
namespace {
constexpr float kShelf = 404, kScreen = 584, kGuide = 424, kRight = 372;
constexpr int kReal = int(Shelf::Count);                    // the tab after the shelf's own
const char* const kSteps[8][2] = {
    {"What are you carrying?", "Start with the reason for the trip. It sits on top, and everything below is there to carry it."},
    {"An engine for space", "Rockets fly in two parts. This engine takes over high up, where there is no air. It can be small, because most of the weight is gone by then."},
    {"Fuel for space", "There is no air up there, so you bring oxygen in one tank and fuel in the other."},
    {"A place to split", "When the bottom half runs empty it is dead weight. This ring lets go of it."},
    {"Engines for liftoff", "These have to push harder than the whole rocket weighs, or it stays on the pad."},
    {"Fuel for liftoff", "The biggest part of any rocket. More fuel burns longer, but the engines must lift it first."},
    {"What is it made of?", "Lighter walls leave more for cargo. How thick each one has to be is worked out for you."},
    {"Look it over", "Turn it around, click any part to change it, then fly."}};
const std::vector<std::string> kIds[8] = {{"top"}, {"ue"}, {"uf", "uo"}, {"sep"}, {"be"}, {"bf", "bo"}, {}, {}};
const std::pair<const char*, const char*> kMetals[] = {{"2219", "Easy to weld, light enough"}, {"alli", "Lighter, harder to make"}, {"304l", "Tough, cheap, heavy"},
    {"301efh", "Very strong thin steel"}, {"cfrp", "Lightest, hates heat"}, {"ti64", "Strong, very costly"}};
Color toneOf(unsigned c) { return {(unsigned char)(c >> 16 & 255), (unsigned char)(c >> 8 & 255), (unsigned char)(c & 255), 255}; }
double steps(double now, double to, double rate, double least) {       // fast when far away, and never slower than `least`
    const double d = to - now, by = std::abs(d) * std::min(1.0, rate) + least;
    return std::abs(d) <= by ? to : now + (d > 0 ? by : -by);
}
std::string lower(std::string s) { if (s.size() > 1 && !(s[1] >= 'A' && s[1] <= 'Z') && s[0] >= 'A' && s[0] <= 'Z') s[0] = char(s[0] - 'A' + 'a'); return s; }
std::string factOf(const Ware& w) {
    static std::map<std::string, std::string> known;
    auto it = known.find(w.id);
    if (it != known.end()) return it->second;
    std::string s;
    if (w.shelf == Shelf::Engines) { const rocket::Engine e = engineOf(w); s = "Pushes " + weight(std::max(e.vac, e.sea) / 9.80665); }
    else if (w.make) {
        Rocket r;
        r.parts = w.make(3);
        tidy(r);
        const Report R = analyze(r);
        s = w.shelf == Shelf::Tanks ? "3 m wide: " + weight(R.mass) + " full" : weight(R.mass);
    } else s = "Goes on a part";
    return known[w.id] = s;
}
}  // namespace

// ---- Opening ------------------------------------------------------------------------------------------

void Builder::setMode(Mode m) {
    letGo();
    mode_ = m;
    selected_ = slot_ = -1;
    shelfOpen_ = m == Mode::Free && !design_.parts.empty();
    readyOpen_ = notesOpen_ = details_ = flightSettings_ = false;
    shelfScroll_ = 0;
    if (m == Mode::Guided) step_ = design_.parts.empty() ? 0 : 7;
}
void Builder::start(const std::string& mode) {
    if (mode == "guided") { design_ = {}; design_.name = "My first rocket"; wish_ = {}; walls_ = true; refresh(); setMode(Mode::Guided); }
    else if (mode == "free") setMode(Mode::Free);
    else { last_ = design_; lastMode_ = mode_ == Mode::Guided ? "guided" : "free"; design_ = {}; refresh(); setMode(Mode::Welcome); }
}
double Builder::cut(int side) const {
    const float W = ui_.width();
    if (mode_ == Mode::Welcome) return side ? W : 0;
    if (side) return selected_ >= 0 || side_ >= 0 || flightSettings_ ? W - kRight - 24 : design_.parts.empty() ? W : W - 60;
    if (side_ >= 0 || hanging_) return 396;
    if (mode_ == Mode::Guided && selected_ < 0 && slot_ < 0) return kGuide + 24;
    if (selected_ >= 0 || slot_ >= 0) return kScreen + 24;
    return shelfOpen_ ? kShelf + 24 : 0;
}
const std::vector<RealPart>* Builder::realOnes() {          // takes a second to work out, so it happens next door
    if (!real_ && realLoading_.valid() && realLoading_.wait_for(std::chrono::seconds(hurry ? 20 : 0)) == std::future_status::ready) real_ = realLoading_.get();
    return real_;
}
std::string Builder::freeId(const std::set<std::string>& taken) const {
    for (int k = 1; ; ++k) { std::string id = "n" + std::to_string(k); if (at(id) < 0 && !taken.count(id) && id != held_.from) return id; }
}

// ---- Pictures ----------------------------------------------------------------------------------------

bool Builder::picture(const std::string& id, const Ui::Box& b) {
    const auto it = pictures_.find(id);
    if (it != pictures_.end()) { ui_.picture(it->second.texture, b); return true; }
    if (std::find(wanted_.begin(), wanted_.end(), id) == wanted_.end()) wanted_.push_back(id);
    return false;
}
void Builder::photograph(const HomeScene& people, Renderer& small) {
    if (flight_.on()) return;
    for (int n = 0; !wanted_.empty() && (n < 1 || hurry); ++n) {
        const std::string id = wanted_.front();
        wanted_.pop_front();
        Rocket r;
        bool person = false;
        if (id.rfind("ready-", 0) == 0) r = rocket::ready(id.substr(6));
        else if (id.rfind("real-", 0) == 0) addReal(r, 0, id.substr(5));
        else if (const Ware* w = item(id)) {
            if (w->make) r.parts = w->make(3);
            else { r.parts = {make(Kind::Ring, 3)}; r.parts[0].L = 3.4; w->attach(r.parts[0]); }
            person = w->shelf == Shelf::Engines;
        }
        if (r.parts.empty()) continue;
        tidy(r);
        const Report R = analyze(r);
        const RocketModel::Look look = RocketModel::Look::Painted;
        studio_.dress(look);
        studio_.make(r, R, false);
        double wide = 1, low = 0;
        for (const Part& p : r.parts) wide = std::max(wide, p.d / 2 + (p.fins.n > 0 ? p.fins.span : 0) + (p.jets.n > 0 ? 0.4 : 0));
        if (R.parts.back().hasEngine) low = std::max(0.0, R.parts.back().e.len - (R.parts.back().y1 - R.parts.back().y0) * 0.35);
        double left = -wide, right = wide;
        const Vec3 at = Hall::kAt;
        Frame f;
        f.hall.on = f.hall.plain = true;
        f.hall.at = at; f.hall.x0 = f.hall.z0 = -30; f.hall.x1 = f.hall.z1 = 30; f.hall.height = std::max(30.0, R.height * 1.4); f.hall.lampGap = 9;
        View v;
        v.fov = 24;
        const double yaw = 0.62, pitch = 0.10, aspect = 1.5;
        const Vec3 dir{std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)}, side{std::cos(yaw), 0, -std::sin(yaw)};
        if (person) people.people({{HomeScene::Job::Tablet, side * (-R.parts.back().e.d / 2 - 0.75), 60, 1, {}, 1, 0}}, 2, at, f);
        const rocket::Engine& e = R.parts.back().e;
        if (person) { wide = e.d / 2; left = -wide - 1.3; right = wide; }
        const double tall = person ? e.len : R.height + low, t = std::tan(v.fov * kDeg / 2);
        const double far = std::max((std::max(tall, person ? 1.95 : 0) / 2 + 0.25) / t, ((right - left) / 2 + 0.2) / (t * aspect)) * 1.06 + wide;
        const Vec3 aim = at + side * ((left + right) / 2) + Vec3{0, std::max(tall, person ? 1.9 : 0) / 2, 0};
        v.pos = aim + dir * far; v.forward = -dir;
        f.view = v; f.time = 1; f.base = kPad; f.sun = normalize(Vec3{-0.4, 0.8, 0.4});
        f.shadowCentre = aim; f.shadowRadius = std::max(tall, right - left) * 0.8 + 2;
        studio_.add(f, {at + Vec3{0, low, 0}, {}}, 0, 0, int(r.parts.size()) - 1, studio_.motors(), 0, [&](int, DrawItem& d) { if (person && !d.mesh) d.scale = {}; });      // engines without the bay around them
        static const Mesh backdrop = [] { MeshBuilder b; b.box({}, {1, 1, 0.01}, {{128, 138, 150, 255}, 0, 0.9f, kPlain}); return b.upload(); }();
        DrawItem wall;
        wall.mesh = &backdrop; wall.castsShadow = false;
        wall.pos = aim - dir * (std::max(tall, right - left) * 1.2 + 2); wall.rot = axisAngle({0, 1, 0}, yaw);
        wall.scale = {(tall + right - left) * 6 + 20, (tall + right - left) * 6 + 20, 1};
        f.items.push_back(wall);
        RenderTexture2D t2 = LoadRenderTexture(360, 240);
        SetTextureFilter(t2.texture, TEXTURE_FILTER_BILINEAR);
        const double bias = small.exposureBias;
        small.output = t2.id; small.exposureBias = person ? 2.6 : 1.3;
        small.draw(f, t2.texture.width, t2.texture.height);
        small.exposureBias = bias;
        pictures_[id] = t2;
    }
}

// ---- The crane ---------------------------------------------------------------------------------------

double Builder::widthAt(int slot) const {
    const std::vector<Part>& v = design_.parts;
    if (v.empty()) return 3.2;
    const int n = int(v.size());
    const Part& p = v[size_t(slot >= 0 && slot < n && !(slot > 0 && v[size_t(slot)].kind == Kind::Capsule) ? slot : slot > 0 ? slot - 1 : 0)];
    return p.d;
}
void Builder::makeHeld(double width) {
    Held& h = held_;
    if (h.ware && h.ware->make) h.parts = h.ware->make(width);
    if (h.parts.empty()) { h.height = 0; h.radius = 1; return; }
    Rocket r;
    r.own = design_.own;
    if (h.real) addReal(r, 0, h.real->id); else r.parts = h.parts;
    for (size_t i = 0; i < r.parts.size(); ++i) if (!h.real) r.parts[i].id = "h" + std::to_string(i);
    tidy(r);
    h.report = analyze(r);
    h.height = h.report.height;
    h.radius = 0.5;
    for (const Part& p : r.parts) h.radius = std::max(h.radius, p.d / 2);
    ghost_.dress(model_.look() == RocketModel::Look::Strength ? RocketModel::Look::Painted : model_.look());
    ghost_.make(r, h.report, false);
}
void Builder::hold(const Ware* w, const RealPart* real, bool automatic) {
    if (held_.on) { if (held_.automatic) drop(); else return; }
    Held h;
    h.on = true; h.automatic = automatic; h.ware = w; h.real = real;
    if (real) h.parts = real->parts;
    held_ = std::move(h);
    held_.slot = automatic ? usual(w, real) : -1;
    makeHeld(widthAt(held_.slot >= 0 ? held_.slot : usual(w, real)));
    held_.at = automatic ? Vec3{hook_.x, std::max(report_.height, hook_.y - mountNow_ - held_.height - 2), hook_.z} : onPlane(ui_.mouse()) - Vec3{0, held_.height / 2, 0};
    if (!automatic) selected_ = -1;
}
void Builder::takeOff(int i) {
    Held h;
    h.on = true;
    h.from = design_.parts[size_t(i)].id;
    h.before = design_;
    h.parts = {design_.parts[size_t(i)]};
    const double was = report_.parts[size_t(i)].y0;
    std::map<std::string, double> seen;
    for (size_t k = 0; k < design_.parts.size(); ++k) seen[design_.parts[k].id] = report_.parts[k].y0 + lift(k);
    held_ = std::move(h);
    held_.beside = strip(design_, held_.from);
    design_.parts.erase(design_.parts.begin() + i);
    selected_ = side_ = -1;
    const bool kept = settled_;
    settled_ = true;
    refresh();
    settled_ = kept;
    for (size_t k = 0; k < design_.parts.size(); ++k) lift_[design_.parts[k].id] = std::max(0.0, seen[design_.parts[k].id] - report_.parts[k].y0);
    makeHeld(0);
    held_.at = {0, was, 0};
    held_.slot = i;
}
void Builder::letGo() {
    if (!held_.on) return;
    const bool moved = !held_.from.empty();
    if (moved) { design_ = held_.before; }
    held_ = {};
    if (moved) { const bool kept = settled_; settled_ = true; refresh(); settled_ = kept; }
}

// Changes the rocket and lets whatever is new come down from the height it was held at
void Builder::put(const std::string& label, const std::function<void()>& change, double from) {
    std::map<std::string, double> seen;
    for (size_t k = 0; k < design_.parts.size(); ++k) seen[design_.parts[k].id] = report_.parts[k].y0 + lift(k);
    edit(label, change);
    refresh();
    lift_.clear(); landing_.clear();
    double low = 1e9;
    for (size_t k = 0; k < design_.parts.size(); ++k) if (!seen.count(design_.parts[k].id)) low = std::min(low, report_.parts[k].y0);
    double under = 0;
    for (int k = int(design_.parts.size()) - 1; k >= 0; --k) {
        const std::string& id = design_.parts[size_t(k)].id;
        const double y0 = report_.parts[size_t(k)].y0;
        const bool fresh = !seen.count(id);
        const double up = std::max(under, fresh ? std::max(0.05, from - low) : seen[id] - y0);
        lift_[id] = up; under = up;
        if (fresh) landing_.insert(id);
    }
    closing_ = false;
    if (landing_.empty()) burst(report_.height * 0.4, 1, 0.3);
}
void Builder::drop() {
    const Held h = std::move(held_);
    held_ = {};
    if (!h.on) return;
    const int n = int(design_.parts.size()), slot = std::clamp(h.slot, 0, n);
    if (h.onto >= 0 && h.onto < n) {
        const std::string id = design_.parts[size_t(h.onto)].id;
        if (h.ware && h.ware->attach) attach(h.onto, *h.ware);
        else if (h.ware) { if (itemOf(design_.parts[size_t(h.onto)]) == h.ware->id) bolt(h.onto, 1); else swapPart(h.onto, *h.ware); }
        return;
    }
    if (h.ware && h.ware->attach) return;
    if (mode_ == Mode::Guided && step_ < 7 && h.ware && slot_ < 0) { guidePick(*h.ware, true); return; }
    auto change = [&] {
        if (h.real) { addReal(design_, size_t(slot), h.real->id); return; }
        std::vector<Part> v = h.parts;
        std::set<std::string> taken;
        for (Part& p : v) { p.id = !h.from.empty() ? h.from : freeId(taken); taken.insert(p.id); }
        design_.parts.insert(design_.parts.begin() + slot, v.begin(), v.end());
        design_.branches.insert(design_.branches.end(), h.beside.begin(), h.beside.end());
    };
    const std::string what = h.what();
    if (design_.parts.empty() && design_.name.empty()) design_.name = "My rocket";
    put((h.from.empty() ? "Added " : "Moved ") + lower(what), change, h.at.y);
    if (!h.from.empty() && !past_.empty()) past_.back().design = h.before;
    slot_ = -1;
    if (h.ware && h.ware->shelf == Shelf::Engines) for (size_t i = 0; i < design_.parts.size(); ++i) if (landing_.count(design_.parts[i].id)) checkFuel(int(i));
}
void Builder::release() {
    if (held_.bin) {
        if (held_.from.empty()) { held_ = {}; return; }
        const std::string what = held_.what();
        past_.push_back({held_.before, "Took off " + lower(what)});
        future_.clear();
        held_ = {};
        settled_ = false; dirty_ = unsaved_ = true; idle_ = 0;
        offer("Took off " + lower(what), "Undo", [this] { undo(true); });
    } else if (held_.slot >= 0 || held_.onto >= 0) drop();
    else letGo();
}

Vec3 Builder::onPlane(Vector2 m) const {
    const Vec3 right = normalize(cross(view_.forward, view_.up)), up = cross(right, view_.forward);
    const double t = std::tan(view_.fov * kDeg / 2);
    const Vec3 d = normalize(view_.forward + right * ((m.x / ui_.width() * 2 - 1) * t * aspect_) + up * ((1 - m.y / 540) * t)), o = view_.pos - foot(), n = normalize(Vec3{o.x, 0, o.z});
    const double k = -dot(o, n) / std::min(-0.05, dot(d, n));
    return o + d * k;
}

// Where the thing on the hook would go, and the hook with it
void Builder::aimCrane(double dt) {
    Held& h = held_;
    if (!h.on) return;
    h.age += dt;
    const int n = int(design_.parts.size());
    const double air = std::max(0.6, report_.height * 0.028);
    const bool body = !h.parts.empty();
    if (!h.automatic) {
        const Vector2 m = ui_.mouse();
        const Vec3 p = onPlane(m);
        h.bin = m.x < float(cut(0)) && cut(0) > 0;
        const int before = h.slot;
        h.slot = h.onto = -1;
        if (!h.bin && ui_.onNothing()) {
            Vector2 mid{};
            project(foot() + Vec3{0, p.y, 0}, mid);
            const double metre = 540 / (std::tan(view_.fov * kDeg / 2) * std::max(1.0, length(view_.pos - foot() - Vec3{0, p.y, 0})));
            const int over = pick(m);
            if (h.ware && h.ware->attach) { if (over >= 0 && takes(design_.parts[size_t(over)])) h.onto = over; }
            else if (h.ware && h.ware->shelf == Shelf::Engines && over >= 0 && design_.parts[size_t(over)].kind == Kind::Engines && mode_ == Mode::Free) h.onto = over;
            else if (std::abs(m.x - mid.x) < std::max(190.0, (std::max(wide_ / 2, h.radius) + 1) * metre * 1.7)) {
                h.slot = 0;
                for (int i = 0; i < n; ++i) if ((report_.parts[size_t(i)].y0 + report_.parts[size_t(i)].y1) / 2 + lift(size_t(i)) > p.y) h.slot = i + 1;
                if (mode_ == Mode::Guided && step_ < 7) h.slot = usual(h.ware, nullptr);
            }
        }
        if (body && h.slot >= 0 && h.slot != before && h.ware && std::abs(widthAt(h.slot) - h.parts[0].d) > 0.01 && h.ware->shelf != Shelf::Top) makeHeld(widthAt(h.slot));
        if (h.slot < 0) {
            const Vec3 to = p - Vec3{0, h.height / 2, 0};
            const Vec3 next = h.at + (to - h.at) * std::min(1.0, dt * 20);
            h.speed = lerp(h.speed, (next - h.at) * (1 / std::max(0.001, dt)), std::min(1.0, dt * 8));
            h.at = next;
        }
    }
    if (h.slot >= 0) {
        const double y = (h.slot < n ? report_.parts[size_t(h.slot)].y1 + lift(size_t(h.slot)) : 0) + air;
        h.at += (Vec3{0, y, 0} - h.at) * std::min(1.0, dt * (h.automatic ? 9 : 14));
        h.speed *= std::max(0.0, 1 - dt * 6);
        if (h.automatic && h.age > 0.3 && length(h.at - Vec3{0, y, 0}) < 0.3 + 0.01 * report_.height) { drop(); return; }
        if (h.automatic && h.age > 1.4) { drop(); return; }
    } else if (h.automatic) { drop(); return; }
    if (!h.automatic && !in_.down) release();
}
void Builder::settleDown(double dt) {
    const int n = int(design_.parts.size());
    const double air = std::max(0.6, report_.height * 0.028);
    double under = 0;
    for (int i = n - 1; i >= 0; --i) {
        const std::string& id = design_.parts[size_t(i)].id;
        const double to = held_.on && held_.slot > i && !held_.parts.empty() ? held_.height + air * 2 : 0;
        double y = lift(size_t(i));
        y = std::max(under, steps(y, to, dt * 8, dt * (to > y ? 1.5 : 2.6)));
        lift_[id] = under = y;
        if (landing_.count(id) && y <= 0) {
            landing_.erase(id);
            const Built& o = report_.parts[size_t(i)];
            burst(o.y0, o.R, 1);
            closing_ = i > 0 && !landing_.count(design_.parts[size_t(i - 1)].id);
            if (sinceSnap_ > 0.12) {
                tune_ = sinceSnap_ < 6 ? tune_ + 1 : 0;
                ++snaps_;
                sinceSnap_ = 0;
            }
        } else if (closing_ && y <= 0 && i + 1 < n && landing_.empty() && lift(size_t(i + 1)) <= 0 && sinceSnap_ > 0.02) {
            closing_ = false;
            burst(report_.parts[size_t(i)].y0, report_.parts[size_t(i)].R, 0.6);
        }
    }
    sinceSnap_ += dt;
    // Sparks fall, bounce once or twice and burn out
    for (Spark& s : sparks_) {
        s.age += dt;
        s.vel.y -= 9.8 * dt; s.vel *= std::max(0.0, 1 - 0.7 * dt);
        s.pos += s.vel * dt;
        if (s.pos.y < hall_.floor() + 0.02 && s.vel.y < 0) { s.pos.y = hall_.floor() + 0.02; s.vel.y *= -0.35; s.vel.x *= 0.6; s.vel.z *= 0.6; }
    }
    sparks_.erase(std::remove_if(sparks_.begin(), sparks_.end(), [](const Spark& s) { return s.age > s.life; }), sparks_.end());
    flash_ *= std::exp(-dt * 11);
    // The hook hangs over what it carries, or waits beside the nose
    const double sling = std::max(1.5, held_.radius * 0.9);
    Vec3 to;
    double rate = 5;
    if (held_.on && !held_.parts.empty()) { to = held_.at + Vec3{0, held_.height + sling + mountNow_, 0}; rate = 40; }
    else {
        const double up = std::max(report_.height + mountNow_ + 3 + 0.05 * height_, 9.0);
        to = {-wide_ * 0.5 - 1.5, std::min(hall_.height() - 8, up), -1};
        for (int i = 0; i < n; ++i) if (landing_.count(design_.parts[size_t(i)].id)) { to = {0, report_.parts[size_t(i)].y1 + lift(size_t(i)) + sling + mountNow_, 0}; rate = 40; break; }
    }
    hook_ += (to - hook_) * std::min(1.0, dt * rate);
    hook_.y = std::min(hook_.y, hall_.height() - 6);
}
void Builder::burst(double y, double r, double strength) {
    Rng rng(uint64_t(snaps_ * 131 + int(y * 10)) + 9);
    const double far = clamp(length(view_.pos - foot() - Vec3{0, y, 0}) / 26, 1, 5);
    const Vec3 c = Hall::kAt + Vec3{0, mountNow_ + y, 0};
    const int n = int(clamp((130 + r * 60) * strength, 30, 420));
    for (int i = 0; i < n; ++i) {
        const double a = rng.range(0, 2 * kPi), out = rng.range(1.2, 6.5) * std::sqrt(far), turn = rng.range(-2.0, 2.0) * std::sqrt(far);
        const Vec3 o{std::cos(a), 0, std::sin(a)}, s{-o.z, 0, o.x};
        sparks_.push_back({c + o * (r * 1.01), o * out + s * turn + Vec3{0, rng.range(-0.8, 5.0) * std::sqrt(far), 0}, 0, rng.range(0.3, 1.2)});
    }
    const Vec3 eye = view_.pos - c;
    flash_ = std::max(flash_, strength);
    flashAt_ = c + normalize(Vec3{eye.x, 0.15 * length(eye), eye.z}) * (r + 1.2);
}

// ---- Changes ------------------------------------------------------------------------------------------

int Builder::usual(const Ware* w, const RealPart* real) const {
    const std::vector<Part>& v = design_.parts;
    const int n = int(v.size());
    if (mode_ == Mode::Guided && step_ < 7 && slot_ < 0) {
        static const char* order[] = {"top", "uf", "uo", "ue", "sep", "bf", "bo", "be"};
        auto rank = [&](const std::string& id) { for (int i = 0; i < 8; ++i) if (id == order[i]) return i; return -1; };
        if (kIds[step_].empty()) return n;
        int to = 0;
        for (int i = 0; i < n; ++i) if (rank(v[size_t(i)].id) >= 0 && rank(v[size_t(i)].id) < rank(kIds[step_][0])) to = i + 1;
        return to;
    }
    if (slot_ >= 0) return std::min(slot_, n);
    if (real) return real->what == RealPart::Fairing ? 0 : n;
    if (!w) return n;
    switch (w->shelf) {
        case Shelf::Top: return 0;
        case Shelf::Tanks: return n && v.back().kind == Kind::Engines ? n - 1 : n;
        case Shelf::Between: if (w->id.rfind("sep", 0) == 0) return n; return n && (v[0].kind == Kind::Nose || v[0].kind == Kind::Capsule) ? 1 : 0;
        default: return n;
    }
}
void Builder::bolt(int i, int more) {
    Part& p = design_.parts[size_t(i)];
    const double to = clamp(p.n + more, 1, 200);
    if (to == p.n) return;
    edit(more > 0 ? "One more " + lower(p.name) : "One less " + lower(p.name), [&] { p.n = to; });
    refresh();
    const Built& o = report_.parts[size_t(i)];
    burst(o.y0 - o.e.len * 0.2, o.R * 0.7, 0.45);
    if (more > 0) { tune_ = sinceSnap_ < 6 ? tune_ + 1 : 0; ++snaps_; sinceSnap_ = 0; }
}
void Builder::swapPart(int i, const Ware& w) {
    if (!w.make) { attach(i, w); return; }
    const Part old = design_.parts[size_t(i)];
    if (itemOf(old) == w.id) { ui_.toast("That is the one on the rocket"); return; }
    std::vector<Part> v = w.make(old.d);
    const std::string id = old.id;
    edit(lower(old.name) + " became " + lower(w.name), [&] {
        std::set<std::string> taken;
        for (Part& p : v) { p.id = freeId(taken); taken.insert(p.id); if (p.kind == old.kind && old.kind != Kind::Nose && old.kind != Kind::Capsule) p.wall.mat = old.wall.mat; }
        v[0].id = id;
        if (old.kind == Kind::Engines) { v[0].n = old.n; v[0].fins = old.fins; v[0].jets = old.jets; v[0].d = old.d; }
        else if (takes(v[0])) { v[0].fins = old.fins; v[0].jets = old.jets; }
        design_.parts.erase(design_.parts.begin() + i);
        design_.parts.insert(design_.parts.begin() + i, v.begin(), v.end());
    });
    refresh();
    selected_ = at(id);
    const Built& o = report_.parts[size_t(selected_)];
    burst(o.y0, o.R, 0.8); burst(o.y1, o.top, 0.5);
    tune_ = sinceSnap_ < 6 ? tune_ + 1 : 0; ++snaps_; sinceSnap_ = 0;
    if (w.shelf == Shelf::Engines) checkFuel(selected_);
}
void Builder::attach(int i, const Ware& w) {
    Part& p = design_.parts[size_t(i)];
    if (!takes(p)) { ui_.toast("Those go on a tank, a ring or the engines"); return; }
    edit(w.name + " on " + lower(p.name), [&] { w.attach(p); });
    refresh();
    burst(report_.parts[size_t(i)].y0 + 0.5, report_.parts[size_t(i)].R, 0.8);
    tune_ = sinceSnap_ < 6 ? tune_ + 1 : 0; ++snaps_; sinceSnap_ = 0;
}
void Builder::offer(const std::string& text, const std::string& button, std::function<void()> act) { snackText_ = text; snackButton_ = button; snackAct_ = std::move(act); snackFor_ = 8; }
void Builder::checkFuel(int i) {                             // engines that got the wrong tanks
    const rocket::Engine e = report_.parts[size_t(i)].e;
    const int stage = report_.parts[size_t(i)].stage;
    bool wrong = false;
    for (size_t k = 0; k < design_.parts.size(); ++k) { const Part& p = design_.parts[k]; wrong |= p.kind == Kind::Tank && report_.parts[k].stage == stage && p.fluid != Fluid::Oxygen && p.fluid != e.fuel; }
    if (!wrong) return;
    offer("These engines burn " + lower(info(e.fuel).brief) + ", and the tank above holds something else.", "Change the tanks", [this, stage, e] {
        edit("Changed the tanks to " + lower(info(e.fuel).brief), [&] { refuel(design_, stage, e); });
        refresh();
    });
}
void Builder::remove(int i, bool whole) {
    if (i < 0 || i >= int(design_.parts.size())) return;
    later_ = [this, i, whole] {
        const RealPart* piece = whole ? report_.parts[size_t(i)].real : nullptr;
        int a = i, b = i;
        while (piece && a > 0 && report_.parts[size_t(a - 1)].real == piece) --a;
        while (piece && b + 1 < int(design_.parts.size()) && report_.parts[size_t(b + 1)].real == piece) ++b;
        const std::string what = "Took off " + (piece ? piece->name : lower(design_.parts[size_t(i)].name));
        put(what, [&] { for (int k = a; k <= b; ++k) strip(design_, design_.parts[size_t(k)].id); design_.parts.erase(design_.parts.begin() + a, design_.parts.begin() + b + 1); }, 0);
        selected_ = -1;
        offer(what, "Undo", [this] { undo(true); });
    };
}
void Builder::copy(int i) {
    later_ = [this, i] {
        Part p = design_.parts[size_t(i)];
        p.id = freeId();
        p.real.clear();
        put("Copied " + lower(p.name), [&] { design_.parts.insert(design_.parts.begin() + i + 1, p); }, (report_.parts[size_t(i)].y0) + 2);
        selected_ = i + 1;
    };
}
void Builder::move(int from, int to) {           // to: in front of which part, before it is taken out
    const int n = int(design_.parts.size());
    if (from < 0 || from >= n || to < 0 || to > n || to == from || to == from + 1) return;
    later_ = [this, from, to] {
        const std::string id = design_.parts[size_t(from)].id;
        edit("Moved " + lower(design_.parts[size_t(from)].name), [&] { Part p = design_.parts[size_t(from)]; design_.parts.erase(design_.parts.begin() + from); design_.parts.insert(design_.parts.begin() + (to > from ? to - 1 : to), p); });
        refresh();
        selected_ = at(id);
        burst(report_.parts[size_t(selected_)].y0, report_.parts[size_t(selected_)].R, 0.7);
        tune_ = sinceSnap_ < 6 ? tune_ + 1 : 0; ++snaps_; sinceSnap_ = 0;
    };
}
void Builder::openShelf(int slot) { slot_ = slot; selected_ = side_ = -1; shelfOpen_ = true; shelfScroll_ = 0; if (slot == int(design_.parts.size())) tab_ = int(Shelf::Engines); else if (slot == 0) tab_ = 0; else tab_ = int(Shelf::Tanks); }

// ---- What lies over the picture --------------------------------------------------------------------------

void Builder::topBar() {
    const float W = ui_.width();
    const bool empty = design_.parts.empty();
    const Ui::Box bar{12, 12, W - 24, 56};
    ui_.area(bar); ui_.rect(bar, kPanel, 10);
    ui_.text("ROCKET BUILDER", 32, 25, 27, kText, true);
    const float r = W - 24;
    if (ui_.button({r - 74, 22, 78, 36}, "Exit", Ui::Style::Plain, true, 20)) wantsHome = true;
    ui_.hint({r - 74, 22, 78, 36}, "Back to the main menu. Your rocket is kept.");
    if (ui_.button({r - 194, 22, 110, 36}, sounds_ ? "Sound on" : "Sound off", Ui::Style::Plain, true, 20)) { sounds_ = !sounds_; unsaved_ = true; if (sounds_) { ++snaps_; tune_ = 0; } }
    ui_.hint({r - 194, 22, 110, 36}, "The sound when a part locks on. B turns off everything.");
    if (mode_ == Mode::Welcome) return;
    const int m = ui_.choice({236, 20, 216, 40}, {"Guided", "Free build"}, mode_ == Mode::Free ? 1 : 0, 20);
    ui_.hint({236, 20, 216, 40}, "Guided goes step by step and warns you before you fly. Free build has no rules, and you can always fly.");
    if ((m == 1) != (mode_ == Mode::Free)) { later_ = [this, m] { setMode(m ? Mode::Free : Mode::Guided); }; return; }
    if (empty && past_.empty() && mode_ == Mode::Free) return;             // nothing to save, undo or fly yet

    if (ui_.button({464, 22, 70, 36}, "Undo", Ui::Style::Plain, !past_.empty(), 20)) undo(true);
    if (!past_.empty()) ui_.hint({464, 22, 70, 36}, "Takes back: " + past_.back().label + ". Ctrl Z");
    if (ui_.button({540, 22, 70, 36}, "Redo", Ui::Style::Plain, !future_.empty(), 20)) undo(false);
    if (empty) return;
    std::string name = design_.name;
    if (ui_.field("rocket", {622, 20, 268, 40}, name, 23) == Ui::Change::Done && !name.empty() && name != design_.name) edit("Renamed the rocket", [&] { design_.name = name; });
    // Everything that is not needed all the time
    enum { Save, Settings, Text, Real, Level, Bare, Whole, First };
    std::vector<std::string> options{"Save it", "Flight settings|orbit, wind", "As text|to copy or hand to an AI", "How real is it?", expert_ ? "Show fewer numbers" : "Show every number|expert", "Empty the stand", "New guided rocket"};
    for (const Ready& q : readyMade()) options.push_back(std::string(q.name) + "|ready-made");
    for (const std::filesystem::path& p : saved_) { const std::u8string s = p.stem().u8string(); options.push_back(std::string(s.begin(), s.end()) + "|saved"); }
    int now = -1;
    if (ui_.list("more", {900, 22, 340, 36}, "", options, now) && now >= 0) {
        const int ready = int(readyMade().size());
        if (now == Save) keep();
        else if (now == Settings) { selected_ = slot_ = side_ = -1; flightSettings_ = true; }
        else if (now == Text) { dialog_ = Dialog::Text; text_ = write(design_); textError_.clear(); dialogScroll_ = 0; }
        else if (now == Real) { dialog_ = Dialog::Real; dialogScroll_ = 0; }
        else if (now == Level) expert_ = !expert_;
        else if (now == Bare) { swap({}, "Emptied the stand"); walls_ = true; shelfOpen_ = false; }
        else if (now == Whole) later_ = [this] { edit("Started a guided rocket", [&] { design_ = {}; design_.name = "My first rocket"; }); wish_ = {}; walls_ = true; refresh(); setMode(Mode::Guided); };
        else if (now < First + ready) { const Ready& q = readyMade()[size_t(now - First)]; swap(rocket::ready(q.id), std::string("Opened ") + q.name); walls_ = false; }
        else openSaved(size_t(now - First - ready));
    }
    ui_.text("Save, open and more", 914, 29, 21, kText);
    if (ui_.button({r - 366, 18, 160, 44}, "FLY", Ui::Style::Main, true, 26)) {
        Color c{};
        if (mode_ == Mode::Guided && (report_.state != Report::Good || !report_.canFly())) { dialog_ = Dialog::Before; dialogScroll_ = 0; (void)c; }
        else testFlight(++seed_);
    }
    ui_.hint({r - 366, 18, 160, 44}, mode_ == Mode::Free ? "Takes it to the pad and lights the engines, whatever it looks like. Enter" : "Takes it to the pad by the sea and flies it. Enter");
}

void Builder::welcome() {
    const float W = ui_.width(), w = 500, h = 300, y = 420, x0 = W / 2 - w - 14, x1 = W / 2 + 14;
    ui_.text("Build a rocket", W / 2, y - 112, 54, kText, true, 0.5f);
    ui_.text("Pick how you want to work. You can switch at any time.", W / 2, y - 46, 25, kText, false, 0.5f);
    auto side = [&](float x, const char* name, const char* say, const char* button, const char* mode) {
        const Ui::Box b{x, y, w, h};
        ui_.area(b); ui_.rect(b, kPanel, 12);
        ui_.text(name, x + 32, y + 26, 38, kText, true);
        ui_.paragraph(say, x + 32, y + 82, 24, w - 64, kDim);
        if (ui_.button({x + 32, y + h - 86, w - 64, 56}, button, Ui::Style::Main, true, 25)) { const std::string m = mode; later_ = [this, m] { walls_ = true; start(m); }; }
    };
    side(x0, "Guided", "For your first rocket. One step at a time, with every choice explained and a check before you fly.", "Start guided", "guided");
    side(x1, "Free build", "No rules. Put on anything, as many as you like, and fly whenever you want. Whatever happens, happens.", "Start with an empty stand", "free");
    if (!last_.parts.empty()) {
        const std::string s = "Carry on with " + ui_.cut(last_.name, 23, 420);
        const float bw = ui_.wide(s, 23) + 60;
        const Ui::Box b{W / 2 - bw / 2, y + h + 26, bw, 50};
        ui_.area(b);
        if (ui_.button(b, s, Ui::Style::Plain, true, 23)) later_ = [this] { design_ = last_; settled_ = true; refresh(); setMode(lastMode_ == "guided" ? Mode::Guided : Mode::Free); };
    }
}

// Nothing on the stand yet: the hall, a glowing ring, and two ways to begin
void Builder::emptyStand() {
    const float W = ui_.width();
    const double glow = 0.55 + 0.45 * std::sin(clock_ * 2.4), r = 1.75;
    Vector2 last{};
    bool had = false;
    for (int k = 0; k <= 64; ++k) {
        const double a = 2 * kPi * k / 64;
        Vector2 p{};
        const bool ok = project(foot() + Vec3{r * std::cos(a), 0.06, r * std::sin(a)}, p);
        if (ok && had) { ui_.line(last.x, last.y, p.x, p.y, Fade(kBlue, float(0.25 * glow)), 11); ui_.line(last.x, last.y, p.x, p.y, Fade(kBlue, float(0.35 + 0.6 * glow)), 3); }
        last = p; had = ok;
    }
    if (shelfOpen_) return;
    if (!readyOpen_) {
        const Ui::Box a{W / 2 - 330, 930, 320, 60}, b{W / 2 + 10, 930, 320, 60};
        ui_.area(a); ui_.area(b);
        if (ui_.button(a, "Pick the first part", Ui::Style::Main, true, 25)) { shelfOpen_ = true; tab_ = 0; shelfScroll_ = 0; }
        ui_.rect({b.x, b.y, b.w, b.h}, kPanel, 6);
        if (ui_.button(b, "Open a ready-made rocket", Ui::Style::Plain, true, 23)) readyOpen_ = true;
        return;
    }
    const float cw = 226, gap = 12, all = 6 * cw + 5 * gap, x0 = W / 2 - all / 2, y = 690;
    const Ui::Box back{x0 - 20, y - 62, all + 40, 372};
    ui_.area(back); ui_.rect(back, kPanel, 12);
    ui_.text("Ready-made rockets", x0, y - 48, 26, kText, true);
    if (ui_.button({x0 + all - 90, y - 50, 90, 36}, "Close", Ui::Style::Plain, true, 20)) readyOpen_ = false;
    int i = 0;
    for (const Ready& q : readyMade()) {
        const Ui::Box c{x0 + float(i++) * (cw + gap), y, cw, 290};
        const bool over = ui_.hover(c);
        ui_.rect(c, over ? kHover : kRaised, 8);
        picture(std::string("ready-") + q.id, {c.x + 6, c.y + 6, cw - 12, (cw - 12) / 1.5f});
        ui_.text(q.name, c.x + 12, c.y + 154, 22, kText, true);
        ui_.paragraph(q.note, c.x + 12, c.y + 182, 17, cw - 22, kDim);
        if (over && in_.pressed) { swap(rocket::ready(q.id), std::string("Opened ") + q.name); walls_ = false; shelfOpen_ = false; readyOpen_ = false; }
    }
}

bool Builder::card(const Ui::Box& b, const std::string& id, const std::string& name, const std::string& fact, const std::string& say, const std::string& tag, Color tone, bool lit, const std::vector<std::pair<const char*, double>>& bars) {
    const bool over = ui_.hover(b);
    ui_.rect(b, over ? kHover : kRaised, 8);
    if (lit) ui_.frame(b, kBlue, 8, 2.5f);
    const float ph = (b.w - 12) / 1.5f;
    picture(id, {b.x + 6, b.y + 6, b.w - 12, ph});
    if (!tag.empty()) { const float tw = ui_.wide(tag, 16, true) + 16; ui_.rect({b.x + 6, b.y + ph - 18, tw, 24}, {12, 14, 17, 225}, 4); ui_.text(tag, b.x + 14, b.y + ph - 15, 16, tone, true); }
    float y = b.y + ph + 12;
    ui_.text(ui_.cut(name, 20, b.w - 22, true), b.x + 12, y, 20, kText, true);
    y += 24;
    ui_.text(fact, b.x + 12, y, 18, kDim);
    y += 24;
    if (!say.empty()) y += ui_.paragraph(say, b.x + 12, y, 17, b.w - 22, kDim) + 6;
    y = b.y + b.h - 10 - 22 * float(bars.size());
    for (const auto& [n, v] : bars) {
        ui_.text(n, b.x + 12, y, 16, kDim);
        ui_.rect({b.x + 66, y + 6, b.w - 80, 6}, kDeep, 3); ui_.rect({b.x + 66, y + 6, std::max(4.0f, float((b.w - 80) * clamp(v, 0, 1))), 6}, kText, 3);
        y += 22;
    }
    return over;
}

// The shelf. With a part picked it shows what could go there instead, with a joint picked what could go in between
void Builder::shelfPanel() {
    const bool on = selected_ >= 0, wide = on || slot_ >= 0;
    const float w = wide ? kScreen : kShelf;
    const Ui::Box b{12, 80, w, 988};
    ui_.area(b); ui_.rect(b, kPanel, 10);
    float y = b.y + 14;
    const Part* p = on ? part() : nullptr;
    if (wide) {
        if (ui_.button({b.x + w - 96, y, 82, 36}, "Close", Ui::Style::Plain, true, 20)) { selected_ = slot_ = -1; return; }
        ui_.text(on ? "What could go here" : "Put something here", b.x + 20, y - 2, 30, kText, true);
        ui_.text(on ? "Now: " + ui_.cut(p->name, 20, 340) + ". Click another to swap it." : "Click one, and the crane puts it into this joint.", b.x + 20, y + 34, 20, kDim);
        y += 68;
    } else {
        ui_.text("Parts", b.x + 20, y - 2, 30, kText, true);
        ui_.text("Drag one to the rocket, or click it.", b.x + 20, y + 34, 20, kDim);
        if (ui_.button({b.x + w - 90, y, 76, 36}, "Hide", Ui::Style::Quiet, true, 19)) shelfOpen_ = false;
        y += 68;
    }
    if (on) {                                                 // its own kind, and what can be bolted to it
        const int own = int(shelfOf(*p));
        if (shown() != seenPart_) { tab_ = own; shelfScroll_ = 0; }
        if (takes(*p)) { const int k = ui_.choice({b.x + 14, y, w - 28, 40}, {std::string(name(Shelf(own))), "Fins and thrusters"}, tab_ == int(Shelf::AddOns) ? 1 : 0, 20); if (k != (tab_ == int(Shelf::AddOns))) { tab_ = k ? int(Shelf::AddOns) : own; shelfScroll_ = 0; } y += 52; }
        else tab_ = own;
    } else {
        const int k = ui_.choice({b.x + 12, y, w - 24, 40}, {"Top", "Tanks", "Engines", "Between", "Fins", "Real"}, tab_, wide ? 20.0f : 17.5f);
        ui_.hint({b.x + 12 + (w - 24) * 5 / 6, y, (w - 24) / 6, 40}, "Whole pieces of real rockets, with the weight the makers published.");
        if (k != tab_) { tab_ = k; shelfScroll_ = 0; }
        y += 52;
    }
    // Every card is one thing
    struct Card { const Ware* ware; const RealPart* real; };
    std::vector<Card> cards;
    if (tab_ == kReal) { if (const auto* all = realOnes()) for (const RealPart& q : *all) cards.push_back({nullptr, &q}); else ui_.text("Weighing them...", b.x + 20, y + 10, 21, kDim); }
    else for (const Ware& q : shelf()) if (int(q.shelf) == tab_ && !(on && q.pair)) cards.push_back({&q, nullptr});
    const Ui::Box list{b.x + 10, y, w - 20, b.y + b.h - y - 10};
    const int columns = wide ? 3 : 2;
    const bool engines = tab_ == int(Shelf::Engines);
    const float cw = (list.w - 8 - 10 * float(columns - 1)) / float(columns), ph = (cw - 12) / 1.5f, ch = ph + 62 + (wide || tab_ == kReal ? engines ? 138.0f : 86.0f : 0);
    std::set<Fluid> fuels;
    if (on && engines) for (size_t i = 0; i < design_.parts.size(); ++i) if (design_.parts[i].kind == Kind::Tank && design_.parts[i].fluid != Fluid::Oxygen && report_.parts[i].stage == report_.parts[size_t(selected_)].stage) fuels.insert(design_.parts[i].fluid);
    const std::string now = p ? itemOf(*p) : "";
    ui_.scissor(list);
    for (size_t i = 0; i < cards.size(); ++i) {
        const Ui::Box c{list.x + float(i % size_t(columns)) * (cw + 10), list.y + float(i / size_t(columns)) * (ch + 10) - shelfScroll_, cw, ch};
        if (c.y > list.y + list.h || c.y + c.h < list.y) continue;
        bool over = false;
        if (const RealPart* q = cards[i].real) over = card(c, "real-" + q->id, q->name, weight(q->kg) + " empty", q->about, "", kText, false);
        else {
            const Ware& it = *cards[i].ware;
            std::string tag;
            Color tone = kDim;
            std::vector<std::pair<const char*, double>> bars;
            if (on && it.id == now) { tag = "On the rocket"; tone = kBlue; }
            else if (engines) {
                const rocket::Engine e = engineOf(it);
                if (!fuels.empty() && !fuels.count(e.fuel)) { tag = std::string("Needs ") + lower(info(e.fuel).brief); tone = kWarn; }
                else if (spaceOnly(e)) { tag = "For space"; tone = kDim; }
                else if (!fuels.empty()) { tag = "Fits your tanks"; tone = kGood; }
            }
            if (engines && wide) { const rocket::Engine e = engineOf(it); bars = {{"Push", std::sqrt(e.vac / 8.2e6)}, {"Weight", std::sqrt(e.mass / 9800)}, {"Thrift", (e.isp - 240) / 225}}; }
            over = card(c, it.id, it.name, factOf(it), wide ? it.say : "", tag, tone, on && it.id == now, bars);
            if (it.shelf == Shelf::Tanks) { ui_.disc(c.x + c.w - 22, c.y + ph - 10, 8, {12, 14, 17, 255}); ui_.disc(c.x + c.w - 22, c.y + ph - 10, 6, toneOf(info(it.fluid).color)); }
            if (!wide) ui_.hint(c, it.say);
        }
        if (over && in_.pressed) { pressedWare_ = cards[i].ware; pressedReal_ = cards[i].real; pressedAt_ = ui_.mouse(); }
    }
    ui_.endScissor();
    const float whole = float((cards.size() + size_t(columns) - 1) / size_t(columns)) * (ch + 10), room = std::max(0.0f, whole - list.h);
    if (ui_.hover(list) && in_.wheel != 0) shelfScroll_ -= in_.wheel * 90;
    shelfScroll_ = std::clamp(shelfScroll_, 0.0f, room);
    if (room > 0) { const float h = list.h * list.h / whole; ui_.rect({b.x + b.w - 8, list.y + (list.h - h) * shelfScroll_ / room, 4, h}, kFaint, 2); }
    if (held_.on && held_.bin && !held_.from.empty()) { ui_.rect(b, {120, 26, 22, 236}, 10); ui_.text("Let go to take it off", b.x + w / 2, 520, 30, kText, true, 0.5f); }
}

void Builder::holdingText() {
    // A press on a card is a click if it is let go right there, and picks the part up if the mouse moves
    if (pressedWare_ || pressedReal_) {
        const Vector2 m = ui_.mouse();
        const bool moved = std::hypot(m.x - pressedAt_.x, m.y - pressedAt_.y) > 9;
        if (moved && in_.down) {
            const Ware* w = pressedWare_; const RealPart* q = pressedReal_;
            pressedWare_ = nullptr; pressedReal_ = nullptr;
            slot_ = -1;
            hold(w, q, false);
        } else if (!in_.down) {
            const Ware* w = pressedWare_; const RealPart* q = pressedReal_;
            pressedWare_ = nullptr; pressedReal_ = nullptr;
            if (mode_ == Mode::Guided && step_ < 7 && w) {
                if (stepDone(step_) || kIds[step_].empty()) later_ = [this, w] { guidePick(*w, false); };
                else hold(w, nullptr, true);
            } else if (selected_ >= 0) { const int i = selected_; later_ = [this, i, w] { if (w->attach) attach(i, *w); else swapPart(i, *w); }; }
            else if (w && w->attach) {
                int on = -1;
                for (int i = 0; i < int(design_.parts.size()); ++i) if (takes(design_.parts[size_t(i)])) on = i;      // the lowest one
                if (on < 0) ui_.toast("There is nothing to put those on yet"); else later_ = [this, on, w] { attach(on, *w); };
            } else if (w && slot_ < 0 && w->shelf == Shelf::Engines && !design_.parts.empty() && itemOf(design_.parts.back()) == w->id) { const int i = int(design_.parts.size()) - 1; later_ = [this, i] { bolt(i, 1); }; }
            else hold(w, q, true);
        }
    }
    if (!held_.on || held_.automatic) return;
    const Held& h = held_;
    std::string s;
    if (h.bin) s = h.from.empty() ? "Let go to put it back" : "";
    else if (h.onto >= 0) s = h.ware->attach ? "Let go to bolt them on" : itemOf(design_.parts[size_t(h.onto)]) == h.ware->id ? "Let go to add one more" : "Let go to swap the engines";
    else if (h.slot >= 0) s = "Let go to lock it on";
    else s = h.ware && h.ware->attach ? "Hold them over a tank, a ring or the engines" : "Bring it to the rocket";
    const Vector2 m = ui_.mouse();
    if (h.parts.empty() && h.ware) picture(h.ware->id, {m.x - 90, m.y - 60, 180, 120});
    if (s.empty()) return;
    const float w = ui_.wide(s, 21) + 28;
    ui_.rect({m.x + 26, m.y + 18, w, 36}, kPanel, 6);
    ui_.text(s, m.x + 40, m.y + 25, 21, h.slot >= 0 || h.onto >= 0 ? kText : kDim);
}

void Builder::labels() {
    if (held_.on) return;
    const size_t n = design_.parts.size();
    // Rings around the part that is picked or under the mouse
    for (int which : {hovered_, selected_}) {
        if (which < 0 || which >= int(n) || (which == hovered_ && which == selected_)) continue;
        const Built& b = report_.parts[size_t(which)];
        const bool main = which == selected_;
        const Color c = main ? kBlue : Fade(kText, 0.7f);
        const Vec3 f = foot() + Vec3{0, lift(size_t(which)), 0}, eye = view_.pos - f;
        for (int e = 0; e < 2; ++e) {
            const double r = (e ? b.top : b.R) * 1.012 + 0.02, y = e ? b.y1 : b.y0;
            Vector2 last{};
            bool had = false;
            for (int k = 0; k <= 72; ++k) {
                const double a = 2 * kPi * k / 72;
                const Vec3 q{r * std::cos(a), y, r * std::sin(a)};
                Vector2 to{};
                const bool seen = dot(Vec3{q.x, 0, q.z}, Vec3{eye.x, 0, eye.z}) > r * r * 0.98 && project(f + q, to);
                if (seen && had) ui_.line(last.x, last.y, to.x, to.y, c, main ? 2.5f : 1.5f);
                last = to; had = seen;
            }
        }
    }
    if (selected_ >= 0 || side_ >= 0 || !landing_.empty()) return;
    // Names beside the rocket. Click one to open it
    struct Name { size_t i; float at, y, edge; int branch = -1; };
    std::vector<Name> all;
    const Vec3 right = normalize(cross(view_.forward, view_.up));
    float edge = 0;
    for (size_t i = 0; i < n; ++i) {
        const Built& b = report_.parts[i];
        Vector2 m{}, side{};
        const double y = (b.y0 + b.y1) / 2 + lift(i);
        if (!project(foot() + Vec3{0, y, 0}, m) || !project(foot() + Vec3{0, y, 0} + right * b.R, side) || m.y < 90 || m.y > 985) continue;
        all.push_back({i, m.y, m.y, side.x});
        edge = std::max(edge, side.x);
    }
    for (size_t b = 0; b < report_.branches.size() && b < design_.branches.size(); ++b) {        // the copy furthest to the right
        const Hung& h = report_.branches[b];
        Name best{b, 0, 0, -1e9f, int(b)};
        for (const Hung::Seat& s : h.seats) {
            double wide = 0;
            for (const Built& o : h.built.parts) wide = std::max(wide, o.R);
            Vector2 m{};
            if (project(foot() + s.foot + s.up * (h.built.height / 2) + right * wide, m) && m.x > best.edge) { best.at = best.y = m.y; best.edge = m.x; }
        }
        if (best.edge > -1e8f && best.at > 90 && best.at < 985) { all.push_back(best); edge = std::max(edge, best.edge); }
    }
    std::stable_sort(all.begin(), all.end(), [](const Name& a, const Name& b) { return a.at < b.at; });
    const float gap = 44, x = std::min(edge + 74, float(cut(1)) - 236);
    for (int k = 0; k < 60; ++k) for (size_t i = 0; i + 1 < all.size(); ++i) if (const float d = gap - (all[i + 1].y - all[i].y); d > 0.2f) { all[i].y -= d / 2; all[i + 1].y += d / 2; }
    for (const Name& q : all) {
        const bool beside = q.branch >= 0;
        const Branch* const br = beside ? &design_.branches[q.i] : nullptr;
        const Part none, &p = beside ? none : design_.parts[q.i];
        const std::string name = beside ? ui_.cut((br->angles.size() > 1 ? whole(double(br->angles.size())) + " x " : "") + br->name, 20, 210) : ui_.cut(p.kind == Kind::Engines && p.n > 1 && !p.name.empty() && p.name.back() != 's' ? whole(p.n) + " x " + p.name : p.name, 20, 210);
        const Ui::Box b{x - 8, q.y - 21, 236, 42};
        ui_.area(b);
        const bool over = ui_.hover(b);
        if (over || (beside ? q.branch == over_.branch : int(q.i) == hovered_)) ui_.rect(b, kPanel, 7);
        ui_.line(q.edge + 5, q.at, x - 30, q.y, Fade(kText, 0.45f)); ui_.line(x - 30, q.y, x - 8, q.y, Fade(kText, 0.45f));
        for (float o : {1.5f, 0.0f}) {                          // a shadow keeps it readable on light walls
            ui_.text(name, x + 4 + o, q.y - 20 + o, 20, o > 0 ? Fade(BLACK, 0.8f) : kText, true);
            ui_.text(beside ? weight(report_.branches[q.i].kg()) + (br->angles.size() > 1 ? " each" : "") : weight(report_.parts[q.i].dry + report_.parts[q.i].prop), x + 4 + o, q.y + 1 + o, 17, o > 0 ? Fade(BLACK, 0.8f) : Color{205, 211, 219, 255});
        }
        if (const int bad = !beside && report_.canFly() ? problem(int(q.i)) : 0) ui_.disc(x - 8, q.y, 5, bad == 2 ? kBad : kWarn);
        if (over && beside) { over_.branch = q.branch; if (in_.pressed && !(mode_ == Mode::Guided && step_ < 7)) { chooseSide(q.branch, 0); break; } }
        else if (over) { hovered_ = int(q.i); if (in_.pressed && !(mode_ == Mode::Guided && step_ < 7)) { selected_ = int(q.i); flightSettings_ = false; } }
    }
}

// What can be done with the part that is picked, right beside it
void Builder::floating() {
    if (selected_ < 0 || held_.on || shown() != seenPart_) return;       // the click that picked it must not land on a button that comes up under the mouse
    const int i = selected_, n = int(design_.parts.size());
    const Built& o = report_.parts[size_t(i)];
    const Vec3 right = normalize(cross(view_.forward, view_.up));
    Vector2 m{};
    if (!project(foot() + Vec3{0, (o.y0 + o.y1) / 2 + lift(size_t(i)), 0} + right * std::max(o.R, o.top), m)) return;
    const bool real = o.real != nullptr && o.real->parts.size() > 1;
    const float w = 236, h = real ? 192.0f : 148.0f, x = std::clamp(m.x + 44, float(cut(0)) + 8, float(cut(1)) - w - 8), y = std::clamp(m.y - h / 2, 140.0f, 990.0f - h);
    const Ui::Box b{x, y, w, h};
    ui_.line(m.x + 4, m.y, x, std::clamp(m.y, y + 8, y + h - 8), kBlue, 2);
    ui_.area(b); ui_.rect(b, kPanel, 9);
    ui_.text(ui_.cut(design_.parts[size_t(i)].name, 22, w - 28, true), x + 14, y + 10, 22, kText, true);
    ui_.text(weight(o.dry + o.prop) + (o.prop > 0 ? " with what is in it" : ""), x + 14, y + 35, 18, kDim);
    if (ui_.button({x + 12, y + 62, w - 24, 38}, "Delete", Ui::Style::Bad, true, 22)) remove(i);
    ui_.hint({x + 12, y + 62, w - 24, 38}, "Takes it off the rocket. The Delete key does the same, and Undo brings it back.");
    const float bw = (w - 24 - 12) / 3;
    if (ui_.button({x + 12, y + 106, bw, 32}, "Copy", Ui::Style::Plain, true, 19)) copy(i);
    if (ui_.button({x + 18 + bw, y + 106, bw, 32}, "Up", Ui::Style::Plain, i > 0, 19)) move(i, i - 1);
    if (ui_.button({x + 24 + bw * 2, y + 106, bw, 32}, "Down", Ui::Style::Plain, i + 1 < n, 19)) move(i, i + 2);
    if (real && ui_.button({x + 12, y + 146, w - 24, 34}, "Delete the whole real piece", Ui::Style::Plain, true, 18)) remove(i, true);
}

void Builder::plusses() {
    if (held_.on || selected_ >= 0 || side_ >= 0 || slot_ >= 0 || !landing_.empty() || mode_ != Mode::Free) return;
    const int n = int(design_.parts.size());
    const Vec3 left = -normalize(cross(view_.forward, view_.up));
    float edge = 1e9f, before = -100;
    std::vector<float> ys(size_t(n) + 1, -1);
    for (int i = 0; i <= n && n; ++i) {
        const double y = (i < n ? report_.parts[size_t(i)].y1 : 0) + (i < n ? lift(size_t(i)) : 0), r = i < n ? report_.parts[size_t(i)].R : report_.parts.back().R;
        Vector2 p{};
        if (!project(foot() + Vec3{0, y, 0} + left * r, p)) continue;
        edge = std::min(edge, p.x);
        ys[size_t(i)] = p.y;
    }
    const float x = std::max(edge - 44, float(cut(0)) + 26);
    for (int i = 0; i <= n && n; ++i) {
        const float y = ys[size_t(i)];
        if (y < 90 || y > 985 || y - before < 27) continue;
        before = y;
        const Ui::Box b{x - 14, y - 14, 28, 28};
        ui_.area(b);
        const bool over = ui_.hover(b);
        ui_.disc(x, y, 13, over ? kActive : Color{24, 27, 31, 215});
        ui_.line(x - 6, y, x + 6, y, over ? kInk : kText, 2); ui_.line(x, y - 6, x, y + 6, over ? kInk : kText, 2);
        ui_.hint(b, i == 0 ? "Put something on top" : i == n ? "Put something underneath" : "Put something in between");
        if (over) ui_.line(x + 14, y, edge + 40, y, kBlue, 2);
        if (over && in_.pressed) openShelf(i);
    }
}

std::string Builder::verdict(Color& tone) const {
    const Report& R = report_;
    tone = kBad;
    if (!R.canFly()) { tone = kDim; return "Nothing to burn yet"; }
    if (R.breaks >= 0) return "It breaks up on the way";
    if (R.climb.noLift) return "Too heavy to lift off";
    if (!R.climb.ok) return "Falls back before orbit";
    if (R.state == Report::Stop) return "Gets there, but not safely";
    tone = R.state == Report::Warn ? kWarn : kGood;
    return "Should reach orbit";
}

void Builder::notes(const Ui::Box& list) {
    const Report& R = report_;
    const int n = int(R.notes.size());
    ui_.scissor(list);
    float y = list.y - noteScroll_;
    const float from = y;
    if (!n) y += ui_.paragraph("Every wall holds, the engines get the right fuel, and it reaches orbit. Try to break it: thinner walls, more cargo, other metal.", list.x + 10, y + 4, 20, list.w - 20, kDim) + 8;
    for (int i = 0; i < n; ++i) {
        const rocket::Note& q = R.notes[size_t(i)];
        const float bx = q.fix.what != Fix::None ? 156.0f : 0.0f, sx = q.part.empty() ? 0.0f : 92.0f, tw = list.w - 50 - bx - sx;
        const float h = std::max(40.0f, ui_.paragraph(q.text, 0, 0, 18, tw, BLANK) + 32);
        ui_.disc(list.x + 14, y + 15, 5, q.stop ? kBad : kWarn);
        ui_.text(ui_.cut(q.title, 21, tw, true), list.x + 30, y + 3, 21, kText, true);
        ui_.paragraph(q.text, list.x + 30, y + 28, 18, tw, kDim);
        const float r = list.x + list.w - 12;
        if (bx > 0 && ui_.button({r - 148, y + 5, 148, 34}, label(q.fix.what), Ui::Style::Main, true, 18)) { dialog_ = Dialog::None; fix(q); }
        if (sx > 0 && ui_.button({r - bx - 84, y + 5, 84, 34}, "Show me", Ui::Style::Plain, true, 18)) { dialog_ = Dialog::None; choose(q.part); notesOpen_ = false; if (mode_ == Mode::Guided) step_ = 7; }
        y += h + 8;
    }
    ui_.endScissor();
    const float whole = y - from, room = std::max(0.0f, whole - list.h);
    if (ui_.hover(list) && in_.wheel != 0) noteScroll_ -= in_.wheel * 50;
    noteScroll_ = std::clamp(noteScroll_, 0.0f, room);
    if (room > 0) { const float h = list.h * list.h / whole; ui_.rect({list.x + list.w - 5, list.y + (list.h - h) * noteScroll_ / room, 4, h}, kFaint, 2); }
}

// One quiet line under the rocket. It opens up to the problems, or to all the numbers
void Builder::footer() {
    if (design_.parts.empty() || (mode_ == Mode::Guided && step_ < 7)) return;
    const float x0 = std::max(12.0f, float(cut(0))), x1 = std::min(ui_.width() - 12, float(cut(1))), w = std::min(1060.0f, x1 - x0 - 8), x = (x0 + x1) / 2 - w / 2;
    if (details_) dock();
    const Ui::Box b{x, 1012, w, 56};
    ui_.area(b); ui_.rect(b, kPanel, 10);
    Color tone{};
    const std::string v = verdict(tone);
    ui_.disc(x + 24, 1040, 7, tone);
    ui_.text(v, x + 42, 1027, 24, kText, true);
    float fx = x + 42 + ui_.wide(v, 24, true) + 34;
    const int n = report_.canFly() ? int(report_.notes.size()) : 0;           // half a rocket is not a problem
    const std::string look = n ? std::to_string(n) + (n == 1 ? " thing to look at" : " things to look at") : "No problems";
    const float lw = ui_.wide(look, 20) + 32, end = x + w - 12;
    if (ui_.button({end - 88, 1021, 88, 38}, details_ ? "Less" : "Details", Ui::Style::Plain, true, 20)) { details_ = !details_; notesOpen_ = false; }
    if (report_.canFly() && ui_.button({end - 96 - lw, 1021, lw, 38}, look, Ui::Style::Plain, true, 20)) { notesOpen_ = !notesOpen_; details_ = false; noteScroll_ = 0; }
    for (const auto& [a, c] : {std::pair<std::string, const char*>{weight(report_.mass), "at liftoff"}, {tenth(report_.height) + " m", "tall"}, {report_.climb.ok && report_.canFly() ? weight(report_.climb.left) : "", "cargo to spare"}}) {
        if (a.empty()) continue;
        const float need = ui_.wide(a, 21, true) + 7 + ui_.wide(c, 19);
        if (fx + need > end - 104 - lw) break;
        ui_.text(a, fx, 1029, 21, kText, true); ui_.text(c, fx + ui_.wide(a, 21, true) + 7, 1030, 19, kDim);
        fx += need + 26;
    }
    if (notesOpen_ && report_.canFly()) {
        const float h = std::min(420.0f, 24 + std::max(1.0f, float(n)) * 92);
        const Ui::Box p{x, 1004 - h, w, h};
        ui_.area(p); ui_.rect(p, kPanel, 10);
        notes({p.x + 6, p.y + 10, p.w - 12, p.h - 20});
    }
}
void Builder::snackbar() {
    if (snackFor_ <= 0) return;
    snackFor_ -= in_.dt;
    const float bw = ui_.wide(snackButton_, 21, true) + 36, w = ui_.wide(snackText_, 21) + bw + 48, x = float(cut(0) + cut(1)) / 2 - w / 2, y = details_ || notesOpen_ ? 100.0f : 944.0f;
    const Ui::Box b{x, y, w, 52};
    ui_.area(b, 5); ui_.layer(5);
    ui_.rect(b, kActive, 9);
    ui_.text(snackText_, x + 18, y + 15, 21, kInk);
    const Ui::Box q{x + w - bw - 8, y + 8, bw, 36};
    ui_.rect(q, ui_.hover(q) ? Color{70, 76, 84, 255} : kInk, 6);
    ui_.text(snackButton_, q.x + bw / 2, q.y + 7, 21, kText, true, 0.5f);
    if (ui_.click(q)) { later_ = snackAct_; snackFor_ = 0; }
    ui_.layer(0);
}

// ---- Guided ----------------------------------------------------------------------------------------------

bool Builder::stepDone(int s) const {
    for (const std::string& id : kIds[s]) if (at(id) < 0) return false;
    if (kIds[s].empty()) return step_ > s;
    return true;
}
std::vector<const Ware*> Builder::guideItems() const {
    std::vector<const Ware*> v;
    auto all = [&](std::initializer_list<const char*> ids) { for (const char* id : ids) v.push_back(item(id)); };
    if (step_ == 0) all({"sat", "cargo", "heavy", "module", "cap2", "cap4", "cap7"});
    if (step_ == 3) all({"sep-s", "sep-m"});
    if (step_ == 1 || step_ == 4) {
        for (const Ware& w : shelf()) if (w.shelf == Shelf::Engines && (step_ == 1 ? engineOf(w).vac < 3e6 : !spaceOnly(engineOf(w)))) v.push_back(&w);
        const std::string best = "eng-" + (step_ == 1 ? plan_.wish.upper : plan_.wish.lower);
        std::stable_sort(v.begin(), v.end(), [&](const Ware* a, const Ware* b) { return (a->id == best) > (b->id == best); });
    }
    if (step_ == 2 || step_ == 5) for (const Ware& w : shelf()) if (w.pair && w.fluid == engineOf(*item("eng-" + (step_ == 2 ? plan_.wish.upper : plan_.wish.lower))).fuel) v.push_back(&w);
    return v;
}
Wish Builder::guideWish(const Ware& w) const {
    Wish q = wish_;
    if (step_ == 0) { q = {}; q.top = w.id; q.metal = wish_.metal; if (stepDone(1)) q.upper = wish_.upper; }
    if (step_ == 1) { q.upper = w.engine; q.nUpper = q.upperFuel = q.nLower = q.lowerFuel = 0; }
    if (step_ == 4) { q.lower = w.engine; q.nLower = q.lowerFuel = 0; }
    return q;
}
void Builder::guideBuild(const std::string& label, const std::set<std::string>& fresh, double from) {
    plan_ = suggest(wish_);
    if (wish_.upperFuel <= 0) recUpper_ = plan_.wish.upperFuel;
    if (wish_.lowerFuel <= 0) recLower_ = plan_.wish.lowerFuel;
    std::set<std::string> keep = fresh;
    for (const Part& p : design_.parts) keep.insert(p.id);
    std::string name = design_.name;
    const double sep = at("sep") >= 0 ? design_.parts[size_t(at("sep"))].L : 0;
    put(label, [&] {
        Rocket r = plan_.rocket;
        r.parts.clear();
        for (const Part& p : plan_.rocket.parts) if (keep.count(p.id)) r.parts.push_back(p);
        for (Part& p : r.parts) if (p.id == "sep") p.L = std::max(p.L, sep);
        r.name = name.empty() ? "My first rocket" : name;
        design_ = r;
    }, from);
    settled_ = true;                                            // the walls come out of the plan, for the whole rocket
}
void Builder::guidePick(const Ware& w, bool fromMouse) {
    (void)fromMouse;
    const std::vector<std::string>& ids = kIds[step_];
    const bool there = stepDone(step_);
    double from = 2;
    const int slot = usual(&w, nullptr), n = int(design_.parts.size());
    if (slot < n) from += report_.parts[size_t(slot)].y1;
    wish_ = guideWish(w);
    if (step_ == 0) design_.name = w.name + " rocket";
    if (step_ == 3 && there) { Part& p = design_.parts[size_t(at("sep"))]; const Part q = w.make(p.d)[0]; edit("Changed the separator", [&] { p.L = q.L; p.name = q.name; }); refresh(); burst(report_.parts[size_t(at("sep"))].y0, p.d / 2, 0.7); return; }
    guideBuild("Picked " + lower(w.name), std::set<std::string>(ids.begin(), ids.end()), from);
    if (step_ == 3 && w.id == "sep-m") { Part& p = design_.parts[size_t(at("sep"))]; const Part q = w.make(p.d)[0]; p.L = std::max(p.L, q.L); p.name = q.name; refresh(); }
    if (there) {
        for (const std::string& id : ids) { const Built& o = report_.parts[size_t(at(id))]; burst(o.y0, o.R, 0.7); }
        tune_ = sinceSnap_ < 6 ? tune_ + 1 : 0; ++snaps_; sinceSnap_ = 0;
    }
    fuelShown_ = 100;
}
void Builder::guideTo(int s) {
    step_ = std::clamp(s, 0, 7);
    shelfScroll_ = 0; selected_ = slot_ = -1;
    if (!wish_.top.empty() && plan_.rocket.parts.empty()) { plan_ = suggest(wish_); recUpper_ = plan_.wish.upperFuel; recLower_ = plan_.wish.lowerFuel; }
    const double now = step_ == 2 ? wish_.upperFuel / std::max(1.0, recUpper_) : wish_.lowerFuel / std::max(1.0, recLower_);
    fuelShown_ = now > 0 ? std::round(now * 20) * 5 : 100;
    if (step_ == 6) metals_.clear();
}

void Builder::guidePanel() {
    const Ui::Box b{12, 80, kGuide, 988};
    ui_.area(b); ui_.rect(b, kPanel, 10);
    const float x = b.x + 20, w = b.w - 40;
    float y = b.y + 18;
    for (int i = 0; i < 8; ++i) {                              // how far along
        const float dw = (w - 7 * 6) / 8;
        const Ui::Box d{x + float(i) * (dw + 6), y, dw, 18};
        const bool open = i == 0 || !wish_.top.empty();
        ui_.rect({d.x, d.y + 6, d.w, 6}, i == step_ ? kActive : stepDone(i) && open ? kGood : kLine, 3);
        ui_.hint(d, kSteps[i][0]);
        if (open && ui_.click(d)) { const int to = i; later_ = [this, to] { guideTo(to); }; }
    }
    y += 32;
    const bool own = wish_.top.empty() && !design_.parts.empty();     // a rocket that was not built this way
    ui_.text(own ? "Look it over" : kSteps[step_][0], x, y, 32, kText, true); y += 42;
    y += ui_.paragraph(own ? "Click any part to change it, or start a new one step by step from the menu at the top." : kSteps[step_][1], x, y, 20, w, kDim) + 12;
    const float bottom = b.y + b.h - 76;
    const bool done = stepDone(step_);
    const std::vector<const Ware*> all = own ? std::vector<const Ware*>{} : guideItems();
    const bool engines = step_ == 1 || step_ == 4;
    if (engines && done && !own) {                                    // one more, one less
        const std::string id = step_ == 1 ? "ue" : "be";
        const Part& p = design_.parts[size_t(at(id))];
        const Ui::Box r{x - 6, y, w + 12, 92};
        ui_.rect(r, kRaised, 8);
        ui_.text(ui_.cut(p.name, 21, 210, true), r.x + 14, r.y + 12, 21, kText, true);
        const double best = step_ == 1 ? plan_.wish.nUpper : plan_.wish.nLower;
        const bool ours = step_ == 1 ? wish_.nUpper <= 0 : wish_.nLower <= 0;
        ui_.text(ours ? "as many as we suggest" : whole(best) + " on now", r.x + 14, r.y + 40, 18, kDim);
        const Built& o = report_.parts[size_t(at(id))];
        ui_.text(o.outside > 0 ? whole(o.outside) + " stick out at the sides" : "They fit under the rocket", r.x + 14, r.y + 62, 18, o.outside > 0 ? kWarn : kDim);
        const float bx = r.x + r.w - 146;
        ui_.text(whole(p.n), bx + 66, r.y + 28, 30, kText, true, 0.5f);
        for (int s : {-1, 1}) if (ui_.button({s < 0 ? bx : bx + 92, r.y + 24, 42, 42}, s < 0 ? "-" : "+", Ui::Style::Plain, p.n + s >= 1, 28)) {
            const double to = p.n + s;
            const bool up = step_ == 1;
            later_ = [this, to, up, s] { (up ? wish_.nUpper : wish_.nLower) = to; if (up) wish_.upperFuel = plan_.wish.upperFuel; else wish_.lowerFuel = plan_.wish.lowerFuel; guideBuild(s > 0 ? "One more engine" : "One less engine", {}, 0); if (s > 0) { ++snaps_; tune_ = sinceSnap_ < 6 ? tune_ + 1 : 0; sinceSnap_ = 0; } };
        }
        y += 104;
    }
    auto meter = [&] {
        Color tone{};
        const std::string v = verdict(tone);
        ui_.text("Speed it can gain", x, y, 20, kDim); ui_.text(whole(report_.dv * 3.6) + " km/h", x + w, y, 20, kText, true, 1); y += 28;
        ui_.rect({x, y, w, 12}, kDeep, 6); ui_.rect({x, y, float(w * clamp(report_.dv / 9300 * 0.75, 0.02, 1)), 12}, tone, 6); ui_.rect({x + w * 0.75f, y - 4, 3, 20}, kText, 1); y += 24;
        ui_.text(v, x, y, 22, tone, true); y += 28;
        y += ui_.paragraph("The white line is about what it takes to stay in space.", x, y, 18, w, kDim) + 14;
    };
    if (!own && (step_ == 2 || step_ == 5) && done) {
        const Ui::Change c = ui_.slider("fuel", {x, y, w, 54}, "How much, 100 is our advice", fuelShown_, 30, 200, 5, "%", 0);
        y += 68;
        if (c == Ui::Change::Done || (c == Ui::Change::Moving && !in_.down)) fuelMoved_ = true;
        if (c == Ui::Change::Moving) fuelMoved_ = true;
        if (fuelMoved_ && !ui_.dragging()) { fuelMoved_ = false; later_ = [this] { (step_ == 2 ? wish_.upperFuel : wish_.lowerFuel) = (step_ == 2 ? recUpper_ : recLower_) * fuelShown_ / 100; if (step_ == 5) wish_.nLower = plan_.wish.nLower; guideBuild("Changed how much fuel", {}, 0); }; }
        if (at("be") >= 0 && at("bf") >= 0) meter();
        ui_.paragraph(step_ == 2 ? "You can come back to this once the bottom half is on." : "Too much, and the engines cannot lift it. Too little, and it falls back.", x, y, 19, w, kDim);
    } else if (!own && step_ == 6) {
        if (metals_.empty()) for (const auto& [id, say] : kMetals) metals_.push_back({id, 0});
        for (auto& [id, kg] : metals_) if (kg <= 0) {           // one metal per picture, so nothing stutters
            Rocket r = design_;
            for (Part& p : r.parts) if (p.kind == Kind::Tank || p.kind == Kind::Engines || p.kind == Kind::Bay || p.kind == Kind::Ring) p.wall.mat = id;
            settle(r, true);
            kg = std::max(1.0, analyze(r).dry);
            break;
        }
        ui_.text("The number is the whole rocket, empty.", x, y, 18, kDim); y += 30;
        const int tank = at("bf");
        const std::string now = tank >= 0 ? design_.parts[size_t(tank)].wall.mat : "";
        for (size_t i = 0; i < metals_.size(); ++i) {
            const Material& m = materialOf(design_, metals_[i].first);
            const Ui::Box r{x - 6, y, w + 12, 66};
            ui_.rect(r, ui_.hover(r) ? kHover : kRaised, 8);
            if (m.id == now) ui_.frame(r, kBlue, 8, 2.5f);
            ui_.rect({r.x + 12, r.y + 13, 40, 40}, toneOf(m.color), 6);
            ui_.text(ui_.cut(m.name, 20, 210, true), r.x + 64, r.y + 11, 20, kText, true);
            ui_.text(kMetals[i].second, r.x + 64, r.y + 36, 18, kDim);
            ui_.text(metals_[i].second > 0 ? weight(metals_[i].second) : "...", r.x + r.w - 14, r.y + 21, 21, kText, true, 1);
            if (ui_.click(r)) { const std::string id = m.id; later_ = [this, id] {
                wish_.metal = id;
                edit("Made of " + lower(materialOf(design_, id).name), [&] { for (Part& p : design_.parts) if (p.kind == Kind::Tank || p.kind == Kind::Engines || p.kind == Kind::Bay || p.kind == Kind::Ring) p.wall.mat = id; });
                refresh(); burst(report_.height * 0.5, report_.parts.back().R, 0.6); ++snaps_; tune_ = 0;
            }; }
            y += 74;
        }
    } else if (own || step_ == 7) {
        meter();
        int missing = -1;
        if (!own) for (int i = 5; i >= 0; --i) if (!stepDone(i)) missing = i;
        if (missing >= 0) {
            ui_.text(std::string("Missing: ") + lower(kSteps[missing][0]), x, y, 21, kWarn, true); y += 30;
            if (ui_.button({x, y, 130, 38}, "Go there")) { const int to = missing; later_ = [this, to] { guideTo(to); }; }
        } else notes({x - 10, y, w + 20, bottom - y - 10});
    } else {
        const Ui::Box list{x - 8, y, w + 16, bottom - y - 8};
        const float cw = (list.w - 18) / 2, ph = (cw - 12) / 1.5f, ch = ph + 62 + 66;
        const std::string now = done && !kIds[step_].empty() ? itemOf(design_.parts[size_t(at(kIds[step_][0]))]) : "";
        ui_.scissor(list);
        for (size_t i = 0; i < all.size(); ++i) {
            const Ware& q = *all[i];
            const Ui::Box c{list.x + float(i % 2) * (cw + 10), list.y + float(i / 2) * (ch + 10) - shelfScroll_, cw, ch};
            if (c.y > list.y + list.h || c.y + c.h < list.y) continue;
            const bool lit = done && (step_ == 0 ? wish_.top == q.id : q.id == now);
            std::string tag;
            Color tone = kGood;
            if ((engines && i == 0) || (step_ == 3 && i == 0)) tag = "Good match";
            else if (engines && plan_.report.stages.size() > 1) {
                const rocket::Engine e = engineOf(q);
                const double kg = plan_.report.stages[step_ == 1 ? 1 : 0].m0, n = std::ceil((step_ == 1 ? 0.62 : 1.3) * kg * 9.80665 / std::max(1.0, step_ == 1 ? e.vac : e.sea));
                if (n > 9) { tag = "Takes about " + whole(n); tone = kDim; }
            }
            if (card(c, q.id, q.name, q.pair ? "We suggest " + weight(step_ == 2 ? plan_.wish.upperFuel : plan_.wish.lowerFuel) : factOf(q), q.say, tag, tone, lit) && in_.pressed) { pressedWare_ = &q; pressedReal_ = nullptr; pressedAt_ = ui_.mouse(); }
        }
        ui_.endScissor();
        const float whole = float((all.size() + 1) / 2) * (ch + 10), room = std::max(0.0f, whole - list.h);
        if (ui_.hover(list) && in_.wheel != 0) shelfScroll_ -= in_.wheel * 90;
        shelfScroll_ = std::clamp(shelfScroll_, 0.0f, room);
        if (room > 0) { const float h = list.h * list.h / whole; ui_.rect({b.x + b.w - 8, list.y + (list.h - h) * shelfScroll_ / room, 4, h}, kFaint, 2); }
    }
    if (own) return;
    ui_.line(x, bottom, x + w, bottom, kLine);
    if (step_ > 0 && ui_.button({x, bottom + 14, 110, 48}, "Back", Ui::Style::Plain, true, 22)) { const int to = step_ - 1; later_ = [this, to] { guideTo(to); }; }
    if (step_ < 7) {
        if (done || step_ == 6) { if (ui_.button({x + w - 200, bottom + 14, 200, 48}, "Next", Ui::Style::Main, true, 24)) { const int to = step_ + 1; later_ = [this, to] { guideTo(to); }; } }
        else ui_.paragraph("Drag one to the rocket, or click it.", x + (step_ > 0 ? 130 : 0), bottom + 26, 20, w - 130, kDim);
    }
}

}  // namespace salvus
