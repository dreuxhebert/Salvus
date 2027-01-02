// Window, input and the main loop.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "attempts.hpp"
#include "builder.hpp"
#include "cabin.hpp"
#include "voices.hpp"
#include "director.hpp"
#include "home.hpp"
#include "hud.hpp"
#include "menu.hpp"
#include "player.hpp"
#include "salvus/autopilot.hpp"
#include "scene.hpp"
#include "speaker.hpp"
#include "voyage_view.hpp"

using namespace salvus;

namespace {

struct Options {
    std::string scenario;          // empty: start on the home page
    std::string attempts;          // a recording of the AI learning to land
    std::string to;                // a trip to another world instead of a mission
    bool build = false, test = false, expert = false;      // the rocket builder, and a test flight from it
    std::string design, look;      // which rocket, and how to look at it
    int part = -1;                 // the part that is selected
    std::string leg;               // recordings of a trip: which part to start at
    double after = 0;              // and how many seconds into it
    std::string eye;
    uint64_t seed = 1;
    bool window = false, hud = true;
    int width = 0, height = 0;
    float scale = 1.0f;
    bool fixedScale = false;
    std::string record;            // folder for a frame-by-frame recording
    double from = 0, seconds = 0, fps = 60;
    bool fixedShot = false;
    Shot shot = Shot::Count;       // Count: not asked for
    Daylight daylight = Daylight::Morning;
    int quality = 2, blur = 1;
    bool bars = false;
    double yaw = 0, pitch = 0, zoom = 1;
    bool smart = true;
    Plan plan = Plan::Judge;
    bool fixedSeed = false;
    bool calm = false;             // no hit
    bool sound = true;
    Flier flier = Flier::Crew;     // who flies
    bool preview = false;          // show Salvus in charge although the crew's pilot flies
    bool demo = false;             // a stand-in presses the keys
    bool autosteer = false;
    int seat = 0;
    std::vector<std::pair<double, int>> presses;   // keys to press by itself: when, which
    struct Mouse { double when; float x, y; char button; };
    std::vector<Mouse> mouse;      // the same for the mouse, in the seat: where it should be, 0..1, and c or r to click
};

void usage() {
    std::puts(
        "salvus [mission|random] [options]     no mission: start on the home page\n"
        "  --seed N              repeat a flight exactly\n"
        "  --plan NAME           how a hit booster is handled: judge, carry-on,\n"
        "                        escape, hold or split\n"
        "  --fly WHO             crew: watch, or you: fly it yourself\n"
        "  --autosteer           follow the guide's ring for you\n"
        "  --demo                with --fly you: the keys press themselves, for recordings\n"
        "  --in-charge salvus    preview of how the cabin will look with the AI in charge\n"
        "  --to WORLD            fly to moon, mars, venus, mercury, jupiter, saturn,\n"
        "                        uranus, neptune or sun\n"
        "  --build [DESIGN]      the rocket builder, with small, salvus, saturn, empty, guided or a file\n"
        "  --test                with --build: fly it straight away\n"
        "  --look NAME           with --build: painted, bare, inside or strength\n"
        "  --part N --expert     with --build: which part is selected, and all settings\n"
        "  --attempts FILE       watch the AI learn to land, with a file that\n"
        "                        train/watch_all.py wrote\n"
        "  --leg NAME --after S  with --to: begin at depart, cruise, arrive, orbit, lower,\n"
        "                        entry, brake, land, down or past, S seconds into it\n"
        "  --eye NAME            with --to: third, down, up, ground, rover, drone or auto\n"
        "  --calm                nothing hits the ship on this flight\n"
        "  --window              start in a window (F11 switches)\n"
        "  --size W H            window or recording size\n"
        "  --scale S             render scale: 2 is sharper, 0.5 is faster\n"
        "  --quality NAME        low, medium, high or ultra\n"
        "  --time NAME           morning, day, sunset or twilight\n"
        "  --camera NAME         third-person, body-down, body-up, engines, staging,\n"
        "                        flap, tracking, pad, cabin, cockpit, auto or free. Flights start in\n"
        "                        third-person, recordings in auto\n"
        "  --seat N              with --camera cockpit: 0 commander, 1 pilot, 2 engineer,\n"
        "                        3 specialist\n"
        "  --cinema              widescreen bars, no text\n"
        "  --no-hud              hide all text\n"
        "  --mute                start without sound (B switches)\n"
        "Recording, frame by frame, smooth on any computer:\n"
        "  --record FOLDER       save numbered PNG frames and sound.wav, then quit\n"
        "  --from T --seconds S  which part of the flight (mission seconds)\n"
        "  --fps N               frames per second (60)\n"
        "  --blur N              motion blur, N pictures averaged per frame (try 8)\n"
        "  --real-time           do not skip the quiet parts\n"
        "  --press LIST          press keys by itself, for example 2:down,3:enter\n"
        "  --mouse LIST          move and click by itself in the seat: 2:0.5:0.4c moves to\n"
        "                        the middle by second 2 and clicks, r right-clicks. In\n"
        "                        the builder d holds the button down until the next u");
}

// "2:down,3.5:enter" into times and key codes
std::vector<std::pair<double, int>> parsePresses(const std::string& list) {
    static const std::pair<const char*, int> names[] = {{"up", KEY_UP}, {"down", KEY_DOWN}, {"left", KEY_LEFT}, {"right", KEY_RIGHT}, {"enter", KEY_ENTER}, {"esc", KEY_ESCAPE}, {"space", KEY_SPACE}, {"back", KEY_BACKSPACE}, {"tab", KEY_TAB}, {"f1", KEY_F1}};
    std::vector<std::pair<double, int>> out;
    for (size_t i = 0; i < list.size();) {
        const size_t end = std::min(list.find(',', i), list.size());
        const std::string one = list.substr(i, end - i);
        i = end + 1;
        const size_t colon = one.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = one.substr(colon + 1);
        int code = key.size() == 1 ? std::toupper((unsigned char)key[0]) : 0;    // raylib uses ASCII for letters and digits
        for (auto& [name, k] : names) if (key == name) code = k;
        if (code) out.push_back({std::atof(one.c_str()), code});
    }
    return out;
}

// "2:0.5:0.4c,3:0.1:0.2" into times, places and clicks
std::vector<Options::Mouse> parseMouse(const std::string& list) {
    std::vector<Options::Mouse> out;
    for (size_t i = 0; i < list.size();) {
        const size_t end = std::min(list.find(',', i), list.size());
        Options::Mouse m{};
        if (std::sscanf(list.substr(i, end - i).c_str(), "%lf:%f:%f%c", &m.when, &m.x, &m.y, &m.button) >= 3) out.push_back(m);
        i = end + 1;
    }
    return out;
}

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const int left = argc - i - 1;
        auto num = [&] { return std::atof(argv[++i]); };
        if (a == "--seed" && left) { o.seed = std::strtoull(argv[++i], nullptr, 10); o.fixedSeed = true; }
        else if (a == "--plan" && left) { if (!parsePlan(argv[++i], o.plan)) { usage(); return false; } }
        else if (a == "--in-charge" && left) o.preview = std::string(argv[++i]) == "salvus";
        else if (a == "--fly" && left) o.flier = std::string(argv[++i]) == "you" ? Flier::You : Flier::Crew;
        else if (a == "--demo") o.demo = true;
        else if (a == "--autosteer") o.autosteer = true;
        else if (a == "--to" && left) { o.to = argv[++i]; if (!findDestination(o.to)) { usage(); return false; } }
        else if (a == "--attempts" && left) o.attempts = argv[++i];
        else if (a.ends_with(".flights")) o.attempts = a;              // dropped onto the program
        else if (a == "--build") { o.build = true; if (left && argv[i + 1][0] != '-') o.design = argv[++i]; }
        else if (a == "--test") o.build = o.test = true;
        else if (a == "--look" && left) o.look = argv[++i];
        else if (a == "--part" && left) o.part = int(num());
        else if (a == "--expert") o.expert = true;
        else if (a == "--leg" && left) o.leg = argv[++i];
        else if (a == "--after" && left) o.after = num();
        else if (a == "--eye" && left) o.eye = argv[++i];
        else if (a == "--calm") o.calm = true;
        else if (a == "--window") o.window = true;
        else if (a == "--size" && left > 1) { o.width = int(num()); o.height = int(num()); }
        else if (a == "--scale" && left) { o.scale = float(clamp(num(), 0.25, 3)); o.fixedScale = true; }
        else if (a == "--no-hud") o.hud = false;
        else if (a == "--mute") o.sound = false;
        else if (a == "--record" && left) o.record = argv[++i];
        else if (a == "--from" && left) o.from = num();
        else if (a == "--seconds" && left) o.seconds = num();
        else if (a == "--fps" && left) o.fps = clamp(num(), 0.01, 240);
        else if (a == "--real-time") o.smart = false;
        else if (a == "--orbit" && left > 2) { o.yaw = num(); o.pitch = num(); o.zoom = num(); }
        else if (a == "--camera" && left) {
            const std::string n = argv[++i];
            for (const ViewKey& v : kViews) if (n == v.id) { o.shot = v.shot; o.fixedShot = true; }
            if (o.shot == Shot::Count) { usage(); return false; }
        }
        else if (a == "--time" && left) {
            const std::string n = argv[++i];
            const char* names[] = {"morning", "day", "sunset", "twilight"};
            for (int k = 0; k < 4; ++k) if (n == names[k]) o.daylight = Daylight(k);
        }
        else if (a == "--quality" && left) {
            const std::string n = argv[++i];
            for (int k = 0; k < int(std::size(kQualities)); ++k) if (n == kQualities[k].name) o.quality = k;
        }
        else if (a == "--blur" && left) o.blur = int(clamp(num(), 1, 32));
        else if (a == "--press" && left) o.presses = parsePresses(argv[++i]);
        else if (a == "--mouse" && left) o.mouse = parseMouse(argv[++i]);
        else if (a == "--seat" && left) o.seat = int(num());
        else if (a == "--cinema") { o.bars = true; o.hud = false; }
        else if (a[0] != '-') o.scenario = a;
        else { usage(); return false; }
    }
    if (o.shot == Shot::Count) o.shot = o.record.empty() ? Shot::Orbit : Shot::Auto;
    if (!o.scenario.empty() && o.scenario != "random" && !findScenario(o.scenario)) {
        std::printf("There is no mission called '%s'. Choose from:\n", o.scenario.c_str());
        for (const Scenario& s : scenarios()) std::printf("  %-15s %s\n", s.id.c_str(), s.summary.c_str());
        return false;
    }
    return true;
}

class Game {
public:
    explicit Game(const Options& o) : opt_(o), seed_(o.seed), smart_(o.smart) {
        pilot_.plan = o.plan;
        if (!o.fixedSeed && o.record.empty()) seed_ = uint64_t(std::time(nullptr));   // new luck every time
        scene_.load();
        hud_.load();
        renderer_.load(o.scale, o.quality);
        scene_.daylight = o.daylight;
        bars_ = o.bars;
        home_.load();
        logo_ = Hud::loadLogo();
        menu_.load(logo_);
        renderer_.setDecal(logo_);
        cabin_.load(logo_);
        cabin_.takeSeat(o.seat);
        voices_.load();
        cabin_.talk.lasts = [this](Voice who, const std::string& text) { return voices_.length(who, text); };
        small_.borrow(renderer_, 0);
        voyage_.load();
        menu_.flier = o.flier;
        player_.autosteer = o.autosteer;
        director_.shot = o.shot;
        menu_.sound = o.sound;
        if (o.record.empty()) speaker_.open(); else speaker_.startFile();
        setVolume();
        if (!o.attempts.empty()) {
            goHome();
            std::string error;
            if (attempts_.load(o.attempts, error)) watchAttempts(); else { std::puts(error.c_str()); quit = failed = true; }
            attempts_.look(-o.yaw, o.pitch);
            attempts_.zoom(o.zoom);
        }
        else if (!o.to.empty()) { start(scenarios()[0]); travel(*findDestination(o.to)); beginAt(o); }
        else if (o.build) {
            goHome();
            if (!openBuilder(o.design)) { std::puts(builderError_.c_str()); quit = true; }
            const char* looks[] = {"painted", "bare", "inside", "strength"};
            for (int i = 0; i < 4; ++i) if (o.look == looks[i]) builder_.setLook(RocketModel::Look(i));
            builder_.select(o.part);
            builder_.expert(o.expert);
            if (o.test) builder_.testFlight(seed_);
            builder_.turn(o.yaw, o.pitch, o.zoom);
        }
        else if (o.scenario.empty()) goHome();
        else start(o.scenario == "random" ? randomScenario(seed_) : *findScenario(o.scenario));
        director_.orbitBy(o.yaw, o.pitch);
        if (o.yaw != 0 || o.pitch != 0) voyage_.look(-o.yaw, o.pitch);
        if (voyage_.on()) voyage_.zoom(o.zoom);
        director_.zoomBy(o.zoom);
        director_.settle();
    }

    bool openBuilder(const std::string& design) {
        start(scenarios()[0]);
        return builder_.open(design, builderError_);
    }
    void watchAttempts() {
        start(scenarios()[0]);
        setFlier(Flier::Crew);
        attempts_.open();
    }
    // Off to another world. The mission stays loaded underneath but does not run.
    void travel(const Destination& d) {
        voyage_.start(d);
        setFlier(menu_.flier);
        paused_ = atHome_ = false;
        menu_.close();
    }
    void beginAt(const Options& o) {
        const std::pair<const char*, Leg> legs[] = {{"depart", Leg::Depart}, {"cruise", Leg::Cruise}, {"arrive", Leg::Arrive}, {"orbit", Leg::Orbit}, {"lower", Leg::Lower},
            {"entry", Leg::Entry}, {"brake", Leg::Brake}, {"land", Leg::Land}, {"down", Leg::Down}, {"past", Leg::Past}};
        for (const auto& [name, leg] : legs) if (o.leg == name) voyage_.runTo(leg, o.after);
        const char* eyes[] = {"third", "down", "up", "ground", "rover", "drone", "auto"};
        for (int i = 0; i < 7; ++i) if (o.eye == eyes[i]) voyage_.eye = VoyageView::Eye(i);
    }
    void start(const Scenario& s) {
        voyage_.stop();
        builder_.close();
        attempts_.close();
        scenario_ = s;
        sim_.reset(s, seed_);
        if (opt_.calm) sim_.spare();
        pilot_.reset();
        player_.reset();
        setFlier(menu_.flier);
        cabin_.reset();
        spoken_ = 0;
        scene_.reset();
        director_.reset();
        speaker_.with([](Soundscape& s) { s.reset(); });
        owed_ = 0;
        paused_ = fast_ = false;
        atHome_ = false;
        asked_ = 0;
        menu_.close();
        // Whoever flies sits in the commander's seat, on the left
        if (byHand() && s.station && !opt_.fixedShot && opt_.record.empty()) { cabin_.takeSeat(0); if (!inSeat()) setView(Shot::Seat); }
    }
    // The same mission with different luck, unless a seed was asked for.
    void startFresh(const Scenario& s) {
        if (!opt_.fixedSeed) ++seed_;
        start(s);
    }
    // The rocket waits on the pad behind the main menu.
    void goHome() {
        start(scenarios()[0]);
        setFlier(Flier::Crew);
        director_.shot = opt_.shot;
        warp_ = 1;
        atHome_ = true;
        menu_.open(Menu::Page::Home);
    }

    void setFlier(Flier f) {
        flier_ = f;
        menu_.handsOn = f == Flier::You;
        cabin_.inCharge = f == Flier::Crew && opt_.preview ? Flier::Salvus : f;
        press_ = {};
    }
    // Hand the controls over in the middle of a flight, either way
    void swapFlier() {
        if (voyage_.on()) {
            setFlier(flier_ == Flier::You ? Flier::Crew : Flier::You);
            menu_.flier = flier_;
            say(flier_ == Flier::You ? "You have the controls from the landing on" : "The crew has the controls");
            return;
        }
        if (sim_.outcome().finished) return;
        if (flier_ == Flier::You) {
            setFlier(Flier::Crew);
            sim_.command[kStack] = sim_.command[kCapsule] = {};
            say("The crew has the controls");
        } else {
            setFlier(Flier::You);
            player_.take(sim_);
            fast_ = false;
            say("You have the controls");
        }
        menu_.flier = flier_;
    }
    bool byHand() const { return flier_ == Flier::You && !atHome_ && !voyage_.on() && !builder_.on() && !attempts_.on(); }

    // The menu fades away, then the picture goes through black to whatever `next` sets up.
    void fadeTo(std::function<void()> next) { next_ = std::move(next); leaving_ = 0; }
    static constexpr double kMenuFade = 0.6, kBlackAt = 1.25;
    float menuAlpha() const { return next_ ? float(1 - smoothstep(0, kMenuFade, leaving_)) : 1.0f; }
    float blackness() const { return float(next_ ? smoothstep(kMenuFade, kBlackAt, leaving_) : 1 - smoothstep(0, 0.9, arrived_)); }

    void act(const Choice& c) {
        switch (c.what) {
            case Choice::Nothing: break;
            case Choice::Mission: fadeTo([this, c] { warp_ = 1; startFresh(scenarios()[size_t(c.mission)]); }); break;
            case Choice::Travel: fadeTo([this, c] { start(scenarios()[0]); travel(destinations()[size_t(c.mission)]); }); break;
            case Choice::Build: fadeTo([this] { openBuilder(""); }); break;
            case Choice::Restart: fadeTo([this] { if (voyage_.on()) travel(voyage_.voyage().destination()); else startFresh(scenario_); }); break;
            case Choice::Home: fadeTo([this] { goHome(); }); break;
            case Choice::Resume: menu_.close(); break;
            case Choice::Swap: menu_.close(); swapFlier(); break;
            case Choice::Quit: fadeTo([this] { quit = true; }); break;
        }
    }

    // Let `dt` seconds pass, in the menus or in flight.
    void pass(double dt) {
        clock_ += dt;
        if (next_) {
            leaving_ += dt;
            if (leaving_ >= kBlackAt) {
                const auto next = std::exchange(next_, nullptr);
                arrived_ = 0;
                next();
            }
        } else arrived_ += dt;
        if (atHome_) { home_.update(dt); scene_.idle(sim_, dt); }
        else if (builder_.on()) builder_.pass(dt);
        else if (attempts_.on()) { if (!next_) attempts_.pass(dt); }
        else if (voyage_.on()) { if (!paused_ && !menu_.isOpen() && !next_) voyage_.pass(dt); }
        else if (!paused_ && !menu_.isOpen() && !next_) advance(dt * warp());
    }
    // A key went down, on the keyboard or in the --press list
    bool hit(int key) const {
        if (typing_ && entryKey(key)) return false;            // that one belongs to the keypad on the display
        return pressed(key);
    }
    // What a key means while a number is being typed in the cockpit. 0: nothing, it keeps its old meaning
    static char entryKey(int key) {
        if (key >= KEY_ZERO && key <= KEY_NINE) return char('0' + key - KEY_ZERO);
        if (key >= KEY_KP_0 && key <= KEY_KP_9) return char('0' + key - KEY_KP_0);
        switch (key) {
            case KEY_PERIOD: case KEY_COMMA: case KEY_KP_DECIMAL: return '.';
            case KEY_MINUS: case KEY_KP_SUBTRACT: return '-';
            case KEY_BACKSPACE: return '<';
            case KEY_ENTER: case KEY_KP_ENTER: return '\n';
            case KEY_ESCAPE: return 'E';
            default: return 0;
        }
    }
    bool pressed(int key) const {
        if (IsKeyPressed(key)) return true;
        for (const auto& [when, k] : opt_.presses) if (k == key && when > lastInput_ && when <= clock_) return true;
        return false;
    }

    // How fast the quiet stretches should pass.
    double smartWarp() const {
        const Body* b = sim_.stack() ? sim_.stack() : sim_.crewBody();
        if (!b || sim_.outcome().finished) return 1;
        const double t = sim_.time();
        const bool strike = scenario_.strike;
        if (strike && alert()) return 1;
        if (!sim_.incoming().empty() && (!strike || foreseen())) return sim_.incoming()[0].impactTime - t < 0.45 ? 0.35 : 1;
        const Emergency& e = pilot_.emergency();
        // Slow motion for the moment of impact
        for (const Event& e : sim_.events()) if (e.type == EventType::Impact && (!e.secret || foreseen()) && t >= e.time && t - e.time < 0.8) return 0.35;
        for (const Event& e : sim_.events()) if (!e.text.empty() && (!e.secret || foreseen()) && t - e.time < 7 && t >= e.time) return 1;
        if (e.active || (e.end >= 0 && t - e.end < 8)) return 1;   // every second counts
        if (t - pilot_.decisionTime() < 6 && pilot_.decisionTime() > 0) return 1;
        double next = 1e9;  // never skip past the next disaster
        for (const Hazard& h : scenario_.hazards) if (h.time > t) next = std::min(next, h.time - t);
        if (foreseen() && sim_.nextStrike() > t) next = std::min(next, sim_.nextStrike() - t);
        double w = 1;
        if (byHand()) return 1;             // nothing passes by itself while somebody is flying
        const double alt = planet::altitude(b->pos);
        if (sim_.capsule() && !sim_.capsule()->atRest()) {
            const Body& c = *sim_.capsule();
            const double ca = planet::altitude(c.pos);
            w = ca > 130000 ? 60 : ca > 9000 ? 8 : pilot_.capsulePhase() == CapsulePhase::Mains && ca > 250 ? 12 : 1;
            if (pilot_.phase() == Phase::Landing) w = 1;
        } else switch (pilot_.phase()) {
            case Phase::Orbit: w = strike && busy() ? 8 : 60; break;
            case Phase::Phasing: case Phase::Rendezvous: case Phase::Approach: case Phase::Hold: case Phase::FinalApproach:
            case Phase::Docked: case Phase::Undocking: case Phase::Departing: w = busy() ? std::min(8.0, tripWarp(false)) : tripWarp(false); break;
            case Phase::ShipBurn: w = 8; break;
            case Phase::Ascent: w = alt > 11000 ? 4 : 1; break;
            case Phase::Return: w = 3; break;
            case Phase::Entry: w = alt > 115000 ? 60 : alt > 85000 ? 6 : alt > 35000 ? 5 : clamp(untilFlip(*b, alt) / 1.5, 1, 8); break;
            default: break;
        }
        return std::min(w, std::max(1.0, next / 2));
    }
    // To the station and back: long coasts and short burns, then hours at the port. Slow enough to follow what
    // matters, and `skip`ping never stops for a burn: it only slows down for it.
    double tripWarp(bool skip, double early = 10) const {        // early: s of normal speed before a burn
        const double t = sim_.time();
        const Burn& burn = pilot_.burn();
        const bool waiting = !pilot_.polls().empty() && pilot_.polls().back().answered < 0;       // for a go
        const double far = length(sim_.station()->pos - sim_.stack()->pos), ahead = sim_.seenPort().ahead;
        double w = 1;
        switch (pilot_.phase()) {
            case Phase::Phasing: case Phase::Rendezvous: w = skip ? 400 : 60; break;
            case Phase::Approach: w = skip ? (far > 2000 ? 400 : 60) : far > 2000 ? 60 : 16; break;
            case Phase::Hold: w = skip ? 60 : 8; break;
            case Phase::FinalApproach: w = ahead > 25 ? (skip ? 30 : 6) : ahead > 4 ? (skip ? 8 : 2) : 1; break;
            case Phase::Docked: w = sim_.station()->hatchOpen || sim_.panel().check(Check::Seal).running ? (skip ? 3000 : 600) : skip ? 120 : 20; break;
            case Phase::Undocking: w = skip ? 60 : 12; break;
            case Phase::Departing: w = far < 60 ? (skip ? 12 : 3) : skip ? 60 : 16; break;
            default: break;
        }
        if (waiting) w = std::min(w, skip ? 30.0 : 3.0);
        if (!burn.name.empty() && !burn.over) {
            if (burn.burning) w = std::min(w, byHand() ? 1 : burn.engines ? (skip ? 10 : 3) : skip ? 30 : 8.0);
            else if (burn.time > t - 60) w = std::min(w, std::max(byHand() ? 1.0 : skip ? 10.0 : 3.0, (burn.time - t - early) / 2));
        }
        return w;
    }
    bool travelling() const { return sim_.scenario().station && sim_.stack() && !sim_.capsule() && pilot_.phase() >= Phase::Phasing && pilot_.phase() <= Phase::Departing; }
    // Seconds until the ship flips upright for its landing burn
    double untilFlip(const Body& b, double alt) const { return (alt - pilot_.flipHeight() - 100) / std::max(20.0, -dot(b.vel - planet::airVelocity(b.pos), normalize(b.pos))); }
    // The person outside may see the hit coming. In a seat, or with the controls in hand, nobody does.
    bool foreseen() const { return scenario_.strike && !byHand() && !inCabin(); }
    // A new alarm or a knock ends every kind of fast forward.
    bool alert() const {
        const Panel& p = sim_.panel();
        if (p.jolt() >= 0 && sim_.time() - p.jolt() < 12) return true;
        // On the way down the crew has its hands full with the landing, and an old alarm changes nothing
        const bool falling = pilot_.phase() == Phase::Entry && !byHand();
        for (const Alert& a : p.alarms()) if (sim_.time() - a.since < (falling ? 5 : 12) || (!falling && !a.acknowledged && a.active)) return true;
        return false;
    }
    // The crew is working on something
    bool busy() const {
        for (const CheckState* c : {&sim_.panel().check(Check::FindHole), &sim_.panel().check(Check::PatchHole)}) if (c->running) return true;
        const std::vector<Action>& log = sim_.panel().log();
        return !log.empty() && sim_.time() - log.back().time < 20;
    }
    double normalWarp() const { return smart_ ? smartWarp() * warp_ : warp_; }
    double warp() const { return fast_ && canSkip() ? skipWarp() : normalWarp(); }

    // A long stretch with nothing to watch: coasting, or hanging under parachutes.
    bool quiet() const {
        const double t = sim_.time();
        const Emergency& em = pilot_.emergency();
        if (scenario_.strike && alert()) return false;
        if (sim_.outcome().finished || (!sim_.incoming().empty() && (!scenario_.strike || foreseen())) || em.active || (em.end >= 0 && t - em.end < 8)) return false;
        for (const Event& e : sim_.events()) {
            const bool trouble = e.type == EventType::Impact || e.type == EventType::Damage || e.type == EventType::Explosion ||
                                 e.type == EventType::Breakup || e.type == EventType::ChuteTorn || e.type == EventType::StagingFailed;
            if (trouble && !e.text.empty() && (!e.secret || foreseen()) && t - e.time < 7) return false;
        }
        if (pilot_.phase() == Phase::Landing) return false;
        if (const Body* c = sim_.capsule(); c && !c->atRest())
            return pilot_.capsulePhase() != CapsulePhase::Escape && planet::altitude(c->pos) > 60;   // splashdown plays normally
        const Body* b = sim_.stack();
        if (!b) return false;
        const double alt = planet::altitude(b->pos);
        switch (pilot_.phase()) {
            case Phase::Ascent: case Phase::ShipBurn: return alt > 11000 && !b->has(ModuleKind::Booster);
            case Phase::Orbit: case Phase::Return: return true;
            case Phase::Phasing: case Phase::Rendezvous: case Phase::Approach: case Phase::Hold: case Phase::Docked: case Phase::Undocking: case Phase::Departing: return true;
            case Phase::FinalApproach: return sim_.seenPort().ahead > 4;       // the last metres play as they are
            case Phase::Entry: return alt > (byHand() ? 3500 : pilot_.flipHeight() + 150);
            default: return false;
        }
    }
    // Speed of the fast forward button. Slows down before the next disaster, like the automatic skip.
    double skipWarp() const {
        double next = 1e9;
        for (const Hazard& h : scenario_.hazards) if (h.time > sim_.time()) next = std::min(next, h.time - sim_.time());
        if (foreseen() && sim_.nextStrike() > sim_.time()) next = std::min(next, sim_.nextStrike() - sim_.time());
        if (byHand()) {
            const Body* b = sim_.capsule() ? sim_.capsule() : sim_.stack();
            const double alt = b ? planet::altitude(b->pos) : 0;
            // Only as fast as a person can still steer
            if (travelling()) return player_.throttle() > 0 ? 1 : std::max(1.0, std::min(tripWarp(true, 60), pilot_.phase() == Phase::Docked ? 3000.0 : player_.guide().near ? 8.0 : 400.0));
            const double w = player_.throttle() > 0 ? 4 : pilot_.phase() == Phase::Orbit || alt > 110000 ? 90 : sim_.capsule() ? 15 : 4;
            return std::min(w, std::max(1.0, next / 2));
        }
        double w = travelling() ? std::max(tripWarp(true), smartWarp()) : clamp(smartWarp() * 4, 30, sim_.scenario().station && pilot_.phase() == Phase::Orbit ? 240 : 120);
        // Brakes softly, so that the landing burn starts at normal speed
        if (const Body* b = sim_.stack(); b && !sim_.capsule() && pilot_.phase() == Phase::Entry) w = std::min(w, std::max(1.0, untilFlip(*b, planet::altitude(b->pos))));
        return std::min(w, std::max(1.0, next / 2));
    }
    // Whether to offer the button: a quiet stretch that it would really shorten.
    bool canSkip() const { return quiet() && skipWarp() > normalWarp() * 1.5; }

    void advance(double dt) {
        owed_ += dt;
        while (owed_ >= Sim::kStep) {
            if (byHand()) {
                Stick s = opt_.demo ? player_.demo() : stick();
                s.pace = std::max(1.0, warp());
                player_.fly(sim_, pilot_, s);
                press_ = {};
                // The clock stops just before the engines would light, until somebody lights them
                if (player_.waiting(sim_) && sim_.time() >= 5.5) { scene_.idle(sim_, Sim::kStep); owed_ -= Sim::kStep; continue; }
            } else {
                pilot_.update(sim_);
            }
            sim_.step();
            if (sim_.time() - logged_ >= 2 || sim_.time() < logged_) { logged_ = sim_.time(); cabin_.cockpit.update(sim_, 0, !byHand()); }     // the graphs also need the minutes that nobody watched
            scene_.afterStep(sim_, Sim::kStep);
            owed_ -= Sim::kStep;
            // Work that comes up or runs late ends the fast forward, and so can only be missed on purpose
            if (byHand()) {
                int asked = int(sim_.duties().size());
                const Duty* news = nullptr;
                for (const Duty& d : sim_.duties()) { if (d.open() && sim_.time() > d.due) { ++asked; news = &d; } else if (!d.open() && d.ended > d.due) ++asked; else if (d.open() && d.opens > sim_.time() - 0.1) news = &d; }
                if (asked > asked_ && news) {
                    say(news->title + (sim_.time() > news->due ? " is overdue" : " is due in " + std::to_string(int(std::ceil((news->due - sim_.time()) / 60))) + " min"));
                    if (fast_) { fast_ = false; owed_ = std::min(owed_, Sim::kStep); }
                }
                asked_ = std::max(asked, asked_);
            }
            if (fast_ && !quiet()) { fast_ = false; owed_ = std::min(owed_, Sim::kStep); }   // something to see: back to normal at once
        }
    }

    // The keys a person flies with. Single presses are kept in press_ until the sim takes them.
    Stick stick() const {
        Stick s = press_;
        if (director_.shot == Shot::Free) return s;            // the same keys move the free camera
        auto axis = [](int plus, int minus) { return double(IsKeyDown(plus)) - double(IsKeyDown(minus)); };
        s.pitch = axis(KEY_W, KEY_S);
        s.yaw = axis(KEY_D, KEY_A);
        s.roll = axis(KEY_E, KEY_Q);
        s.right = axis(KEY_RIGHT, KEY_LEFT);
        s.up = axis(KEY_UP, KEY_DOWN);
        s.throttle = double(IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) - double(IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL));
        return s;
    }

    void input() {
        typing_ = inSeat() && !menu_.isOpen() && !next_ && cabin_.cockpit.typing();
        if (typing_) for (int key = KEY_COMMA; key <= KEY_KP_ENTER; ++key) if (const char k = entryKey(key); k && pressed(key)) cabin_.cockpit.key(sim_, k);
        readKeys();
        lastInput_ = clock_;
    }
    // Every way of switching views goes through here.
    void setView(Shot s) {
        if (inside(s) && !cabin_.available(sim_)) return;
        if (inside(s)) {
            if (director_.shot == s) cabin_.nextAngle();
            else { cabin_.sit(false); cabin_.takeSeat(cabin_.seat()); }                   // straight there, no gliding
            cabin_.sit(s == Shot::Seat);
        }
        director_.pick(s);
    }
    static bool inside(Shot s) { return s == Shot::Cabin || s == Shot::Seat; }
    bool inCabin() const { return !atHome_ && !voyage_.on() && !builder_.on() && !attempts_.on() && inside(director_.shot) && cabin_.available(sim_); }
    bool inSeat() const { return inCabin() && director_.shot == Shot::Seat; }

    // The mouse in the seat. Pressing and letting go in one place touches what is there; dragging looks round.
    struct Pointer { Vector2 at{}; bool down = false, up = false, right = false, moved = false; float wheel = 0; };
    Pointer pointer() {
        Pointer p{GetMousePosition(), IsMouseButtonDown(MOUSE_BUTTON_LEFT), IsMouseButtonReleased(MOUSE_BUTTON_LEFT), IsMouseButtonPressed(MOUSE_BUTTON_RIGHT), false, GetMouseWheelMove()};
        const Options::Mouse *from = nullptr, *to = nullptr;
        for (const Options::Mouse& m : opt_.mouse) if (m.when <= clock_) from = &m; else if (!to) to = &m;
        if (from || to) {
            if (!from) from = to;
            if (!to) to = from;
            const float k = float(from == to ? 1 : smoothstep(std::max(from->when, to->when - 0.7), to->when, clock_));
            p.at = {(from->x + (to->x - from->x) * k) * float(hud_.width), (from->y + (to->y - from->y) * k) * float(hud_.height)};
        }
        for (const Options::Mouse& m : opt_.mouse) if (m.button && m.when > lastInput_ && m.when <= clock_) {
            p.at = {m.x * float(hud_.width), m.y * float(hud_.height)};
            (m.button == 'r' ? p.right : p.up) = true;
            dragged_ = 0;
        }
        return p;
    }
    Cockpit::Spot under(Vector2 at) const { return cabin_.aim(at.x / hud_.width, at.y / hud_.height, double(hud_.width) / hud_.height); }
    void seatMouse() {
        const Pointer p = pointer();
        const Vector2 d = GetMouseDelta();
        mouse_ = p.at;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) dragged_ = pressedButton_ ? 1e6 : 0;
        if (p.down) {
            dragged_ += std::abs(d.x) + std::abs(d.y);
            if (dragged_ > 9 && !pressedButton_) cabin_.look(d.x * 0.0026, d.y * 0.0026);
        }
        if (p.wheel != 0) cabin_.zoom(std::pow(0.90, p.wheel));
        const int place = opt_.hud && !help_ && cabin_.rowShown() ? Cabin::seatUnder(hud_, p.at) : -1;            // the row of seats lies over the cabin
        const Cockpit::Spot spot = place >= 0 || (p.down && dragged_ > 9) ? Cockpit::Spot{} : under(p.at);
        cabin_.cockpit.hover(spot);
        if (p.up && dragged_ <= 9) { if (place >= 0) cabin_.pressSeat(place); else cabin_.click(sim_, spot); }
        if (p.right) { if (cabin_.leaning()) cabin_.leanBack(); else cabin_.lean(spot); }
        // The pilot's own button on the flight page does what the keys do
        if (cabin_.cockpit.stepAsked && byHand()) press_.step = true;
        if (cabin_.cockpit.escapeAsked && byHand()) press_.escape = true;
        cabin_.cockpit.stepAsked = cabin_.cockpit.escapeAsked = false;
    }
    // The builder has its own buttons and lists, so it gets the mouse and the keyboard as they are
    void forBuilder() {
        UiInput in;
        const Pointer p = pointer();
        const bool scripted = !opt_.mouse.empty();
        in.at = p.at;
        in.moved = scripted ? Vector2{p.at.x - mouse_.x, p.at.y - mouse_.y} : GetMouseDelta();
        mouse_ = p.at;
        for (const Options::Mouse& m : opt_.mouse) if (m.when > lastInput_ && m.when <= clock_) {
            if (m.button == 'd') holding_ = in.pressed = true;
            if (m.button == 'c') in.pressed = true;
            if (m.button == 'u') holding_ = false;
        }
        in.pressed |= IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        in.down = p.down || holding_ || in.pressed;
        in.turning = IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE);
        in.wheel = p.wheel;
        in.dt = opt_.record.empty() ? std::min(0.05, double(GetFrameTime())) : 1 / opt_.fps;
        for (int c = GetCharPressed(); c; c = GetCharPressed()) { int n = 0; const char* s = CodepointToUTF8(c, &n); in.typed.append(s, size_t(n)); }
        in.ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
        in.shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        std::vector<int> keys;                 // looked at later, while the picture is drawn
        for (int k = KEY_SPACE; k <= KEY_KP_EQUAL; ++k) if (pressed(k) || IsKeyPressedRepeat(k)) keys.push_back(k);
        in.hit = [keys](int k) { return std::find(keys.begin(), keys.end(), k) != keys.end(); };
        if (next_) { in.pressed = in.down = in.turning = false; in.wheel = 0; in.typed.clear(); in.hit = [](int) { return false; }; }
        builder_.input(in);
        if (builder_.wantsHome) { builder_.wantsHome = false; act({Choice::Home, 0}); }
    }
    void readKeys() {
        if (hit(KEY_F11)) ToggleBorderlessWindowed();
        if (builder_.on()) forBuilder();
        if (builder_.on() && builder_.typing()) return;
        if (hit(KEY_B)) { menu_.sound = !menu_.sound; setVolume(); say(menu_.sound ? "Sound on" : "Sound off"); }
        if (hit(KEY_MINUS) || hit(KEY_EQUAL)) {
            menu_.volume = clamp(menu_.volume + (hit(KEY_EQUAL) ? 0.1 : -0.1), 0, 1);
            menu_.sound = true;
            setVolume();
            say("Volume " + std::to_string(int(std::lround(menu_.volume * 100))) + "%");
        }
        if (next_) return;                      // on the way somewhere else
        if (hit(KEY_L)) {
            scene_.daylight = Daylight((int(scene_.daylight) + 1) % int(Daylight::Count));
            say(std::string("Time of day: ") + name(scene_.daylight));
        }
        if (hit(KEY_G)) {
            renderer_.setQuality((renderer_.quality() + 1) % int(std::size(kQualities)));
            say(std::string("Quality: ") + kQualities[renderer_.quality()].name);
        }
        if (hit(KEY_P)) {
            char file[64];
            std::snprintf(file, sizeof file, "salvus-%d.png", int(GetTime() * 10));
            TakeScreenshot(file);
        }
        if (builder_.on()) { if (hit(KEY_H)) opt_.hud = !opt_.hud; return; }
        if (menu_.isOpen()) {
            const Vector2 d = GetMouseDelta();
            act(menu_.update({[this](int key) { return hit(key); }, GetMousePosition(), d.x != 0 || d.y != 0, IsMouseButtonPressed(MOUSE_BUTTON_LEFT), IsMouseButtonDown(MOUSE_BUTTON_LEFT)}, hud_));
            setVolume();
            return;
        }
        if (attempts_.on()) {
            if (hit(KEY_ESCAPE)) { act({Choice::Home, 0}); return; }
            if (hit(KEY_H)) opt_.hud = !opt_.hud;
            if (hit(KEY_C)) bars_ = !bars_;
            attempts_.keys([this](int key) { return hit(key); });
            if (opt_.hud && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) attempts_.click(GetMousePosition(), hud_);
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) attempts_.look(GetMouseDelta().x * 0.004, GetMouseDelta().y * 0.004);
            if (const float wheel = GetMouseWheelMove(); wheel != 0) attempts_.zoom(std::pow(0.88, wheel));
            return;
        }
        if (hit(KEY_F1)) help_ = !help_;
        if (hit(KEY_ESCAPE)) { if (help_) help_ = false; else menu_.open(Menu::Page::Paused); return; }
        if (hit(KEY_M)) { help_ = false; menu_.openMissions(); return; }
        if (voyage_.on()) {
            if (hit(KEY_R)) act({Choice::Restart, 0});
            if (hit(KEY_SPACE)) paused_ = !paused_;
            if (hit(KEY_H)) opt_.hud = !opt_.hud;
            if (hit(KEY_C)) bars_ = !bars_;
            if (hit(KEY_Y)) swapFlier();
            voyage_.keys([this](int key) { return hit(key); }, flier_ == Flier::You, std::min(0.05, double(GetFrameTime())));
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) voyage_.look(GetMouseDelta().x * 0.004, GetMouseDelta().y * 0.004);
            if (const float wheel = GetMouseWheelMove(); wheel != 0) voyage_.zoom(std::pow(0.88, wheel));
            return;
        }
        if (hit(KEY_R)) startFresh(scenario_);
        if (hit(KEY_SPACE)) paused_ = !paused_;
        if (hit(KEY_PERIOD)) warp_ = std::min(64.0, warp_ * 2);
        if (hit(KEY_COMMA)) warp_ = std::max(0.125, warp_ / 2);
        if (hit(KEY_T)) smart_ = !smart_;
        const bool offered = !paused_ && canSkip();
        const bool onButton = offered && opt_.hud && !help_ && CheckCollisionPointRec(GetMousePosition(), hud_.skipButton());
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) pressedButton_ = onButton;
        if (offered && (hit(KEY_F) || (onButton && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)))) fast_ = !fast_;
        if (hit(KEY_Y)) swapFlier();
        if (byHand()) {
            if (hit(KEY_ENTER) || hit(KEY_KP_ENTER)) press_.step = true;
            if (hit(KEY_BACKSPACE)) press_.escape = true;
            if (hit(KEY_Z)) press_.full = true;
            if (hit(KEY_X)) press_.cut = true;
            if (hit(KEY_O)) { player_.autosteer = !player_.autosteer; say(player_.autosteer ? "Steering follows the ring for you" : "You steer"); }
            if (hit(KEY_I)) { player_.safety = !player_.safety; say(player_.safety ? "Safety limits on" : "Safety limits off: you can break it now"); }
        }
        if (hit(KEY_H)) opt_.hud = !opt_.hud;
        if (hit(KEY_TAB)) director_.toggleSubject();
        const bool seated = inSeat();
        if (hit(KEY_J) && seated) cabin_.pressSeat(Cabin::kLeftKey);      // K, to the right, is in the list of views
        if (hit(KEY_V)) setView(director_.shot == Shot::Seat ? Shot::Orbit : Shot::Seat);        // your seat, or outside
        for (const ViewKey& v : kViews) if (hit(v.key)) setView(v.shot == Shot::Free && director_.shot == Shot::Free ? Shot::Orbit : v.shot);
        if (director_.shot == Shot::Free) {
            auto axis = [](int plus, int minus) { return double(IsKeyDown(plus)) - double(IsKeyDown(minus)); };
            const double speed = IsKeyDown(KEY_LEFT_SHIFT) ? 120 : IsKeyDown(KEY_LEFT_CONTROL) ? 4 : 25;
            director_.fly(Vec3{axis(KEY_D, KEY_A), axis(KEY_E, KEY_Q), axis(KEY_W, KEY_S)} * speed, std::min(0.05, double(GetFrameTime())));
        }
        if (hit(KEY_C)) bars_ = !bars_;
        if (inSeat()) seatMouse();
        else if (inCabin()) {
            const Vector2 d = GetMouseDelta();
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !pressedButton_) cabin_.look(d.x * 0.003, d.y * 0.003);
            cabin_.zoom(std::pow(0.92, GetMouseWheelMove()));
        } else if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !pressedButton_) {
            const Vector2 d = GetMouseDelta();
            if (IsKeyDown(KEY_LEFT_SHIFT) && director_.shot != Shot::Free && !byHand()) director_.slideBy(d.y * 0.001);
            else director_.orbitBy(d.x * 0.004, d.y * 0.004);
        }
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && !inCabin()) director_.slideBy(GetMouseDelta().y * 0.001);
        if (const float wheel = GetMouseWheelMove(); wheel != 0 && !inCabin()) director_.zoomBy(std::pow(0.88, wheel));
        if (!scenario_.strike && (hit(KEY_U) || (hit(KEY_J) && !seated))) {
            Rng r(uint64_t(GetTime() * 1e6));
            Hazard h;
            h.type = hit(KEY_U) ? HazardType::Meteoroid : HazardType(r.index(int(HazardType::Count)));
            h.severity = r.range(0.35, 1.0);
            h.target = r.chance(0.6) ? ModuleKind::Booster : ModuleKind::Ship;
            h.height = r.uniform();
            h.azimuth = r.range(0, 2 * kPi);
            sim_.inject(h);
        }
    }

    void setVolume() { speaker_.with([this](Soundscape& s) { s.setVolume(menu_.sound ? float(menu_.volume * menu_.volume * (3 - 2 * menu_.volume)) : 0.0f); }); }
    // What the camera at `v` hears
    void listen(const View& v, double dt) {
        // The next voice, put together before the sound is locked
        const Talk::Line* line = atHome_ || voyage_.on() || attempts_.on() ? nullptr : cabin_.talk.speaking();
        Synth::Speech next;
        if (line && line->id != spoken_) { spoken_ = line->id; next = {voices_.make(line->who, line->text), line->radio, line->who == Voice::Control}; }
        const FlightView& test = builder_.flight();
        const int tested = builder_.flying() ? test.number() : attempts_.on() ? -attempts_.number() : 0;
        const bool another = std::exchange(tested_, tested) != tested;
        const Listener ear{v.pos, v.forward, v.up, v.ear == Ear::Hull, v.ear == Ear::Cabin};
        speaker_.with([&](Soundscape& s) {
            if (next.pcm) s.say(std::move(next));
            if (line) s.setVoice(ear.inCabin ? 1.0f : line->radio ? 0.65f : 0.0f, line->who == Voice::Control ? float(1 - cabin_.talk.signal()) : 0.0f);
            if (another) s.reset();
            if (builder_.on() && !next_) { if (!tested) { s.waiting(ear, dt); if (builder_.snaps() != snaps_ && builder_.sounds()) s.lock(builder_.tune()); snaps_ = builder_.snaps(); } else if (test.paused()) s.setPaused(true); else s.update(test.seen(), ear, test.warp(), dt); }
            else if (atHome_) s.waiting(ear, dt);
            else if (attempts_.on()) { if (attempts_.paused() || next_) s.setPaused(true); else s.update(attempts_.seen(), ear, attempts_.speed(), dt); }
            else if (voyage_.on()) s.setPaused(true);       // no air out there to carry a sound
            else if (paused_ || menu_.isOpen() || next_) s.setPaused(!menu_.tuning());   // the settings hold the last sound, to judge the volume by
            else s.update(sim_, pilot_, ear, warp(), dt);
        });
    }

    // The live picture from outside for the displays: small, plain and ten times a second
    void film(double blend) {
        if (!cabin_.cockpit.wantsFeed(sim_) || (clock_ >= filmed_ && clock_ - filmed_ < 0.099)) return;
        filmed_ = clock_;
        if (!feed_.id) { feed_ = LoadRenderTexture(640, 310); SetTextureFilter(feed_.texture, TEXTURE_FILTER_BILINEAR); }
        View v;
        if (!(cabin_.cockpit.showsDocking() && Cockpit::dockingView(sim_, blend, v)) && !Director::hullView(cabin_.cockpit.feedShot(sim_), sim_, blend, v)) {
            BeginTextureMode(feed_); ClearBackground({4, 7, 11, 255}); EndTextureMode();
            return;
        }
        Frame f;
        scene_.insideCapsule = false;
        scene_.build(sim_, blend, v, f);
        scene_.insideCapsule = true;
        small_.output = feed_.id;
        small_.draw(f, feed_.texture.width, feed_.texture.height);
    }

    // One picture, or one slice of it when motion blur is on.
    void render(double dt, int slice = 0, int slices = 1) {
        const double blend = clamp(owed_ / Sim::kStep, 0, 1);
        director_.sun = Scene::sunDirection(sim_.time(), scene_.daylight);
        Frame f;
        if (atHome_) {
            View v = home_.view();
            if (next_) v.fov -= 7 * smoothstep(0, kBlackAt, leaving_);     // lean in on the way out
            scene_.build(sim_, 1, v, f);
            home_.build(f);
            listen(v, dt);
        } else if (builder_.on()) {
            if (slice == 0) { builder_.hurry = !opt_.record.empty(); builder_.photograph(home_, small_); }
            builder_.build(scene_, home_, slice == 0 ? dt : 0, f);
            listen(f.view, dt);
        } else if (attempts_.on()) {
            attempts_.build(scene_, attempts_.paused() ? 0 : dt, f);
            listen(f.view, dt);
        } else if (voyage_.on()) {
            voyage_.build(scene_, menu_.isOpen() || paused_ ? 0.0001 : dt, f);
            listen(f.view, dt);
        } else {
            director_.update(sim_, pilot_, blend, menu_.isOpen() ? 0 : dt, scene_.shake());
            const double passed = menu_.isOpen() || paused_ ? 0 : dt * std::min(1.0, warp());
            cabin_.update(sim_, pilot_, passed);
            cabin_.sit(director_.shot == Shot::Seat);
            cabin_.glide(menu_.isOpen() ? 0 : dt);
            if (inside(director_.shot) && !cabin_.available(sim_)) { setView(Shot::Orbit); say("The cabin camera is gone"); }
            scene_.insideCapsule = inCabin();
            const View v = inCabin() ? cabin_.view(sim_, blend) : director_.view();
            scene_.build(sim_, blend, v, f);
            listen(v, dt);
            if (inCabin()) cabin_.build(sim_, blend, f);
        }
        if (slice == 0) BeginDrawing();
        if (slice == 0 && inCabin()) {
            film(blend);
            cabin_.drawScreens(hud_, sim_, pilot_, byHand() ? &player_.guide() : nullptr, feed_.texture);
        }
        const double w = canvas_.id ? canvas_.texture.width : GetRenderWidth(), h = canvas_.id ? canvas_.texture.height : GetRenderHeight();
        renderer_.bars = bars_ ? std::max(0.0, 0.5 - w / h / 2.39 / 2) : 0;
        renderer_.draw(f, int(w), int(h), slice, slices);
        if (slice < slices - 1) return;
        hud_.width = canvas_.id ? int(w) : GetScreenWidth();
        hud_.height = canvas_.id ? int(h) : GetScreenHeight();
        if (canvas_.id) BeginTextureMode(canvas_);
        const bool mission = !atHome_ && !voyage_.on() && !builder_.on() && !attempts_.on();
        if (mission) hud_.drawStatic(director_, sim_.time());
        if (voyage_.on()) { if (opt_.hud && !menu_.isOpen()) voyage_.draw(hud_, flier_ == Flier::You, paused_); }
        else if (builder_.on()) { if (opt_.hud) builder_.draw(hud_); }
        else if (attempts_.on()) attempts_.draw(hud_, opt_.hud);
        else if (opt_.hud && mission && !menu_.isOpen()) {
            hud_.inside = inCabin();
            hud_.seat = inSeat();
            hud_.flier = flier_;
            if (!inSeat()) hud_.draw(sim_, pilot_, director_, warp(), paused_, sim_.time());        // in the seat the displays say it all
            if (!inSeat() && byHand() && !help_) hud_.drawFlying(sim_, player_);
            if (!paused_ && canSkip()) hud_.drawSkip(fast_, !canvas_.id && CheckCollisionPointRec(GetMousePosition(), hud_.skipButton()));
        }
        if (mission && opt_.hud && !menu_.isOpen()) cabin_.drawTalk(hud_, inCabin());
        if (inSeat() && opt_.hud && !menu_.isOpen() && !help_) cabin_.drawSeat(hud_, sim_, mouse_, canvas_.id ? !opt_.mouse.empty() : !IsCursorHidden());
        if ((inSeat() || builder_.on()) && canvas_.id && !opt_.mouse.empty()) {       // a recording has no pointer of its own
            const float u = float(hud_.height) / 1080.0f, x = mouse_.x, y = mouse_.y;
            DrawTriangle({x - 2 * u, y - 4 * u}, {x - 2 * u, y + 29 * u}, {x + 22 * u, y + 20 * u}, BLACK);
            DrawTriangle({x, y}, {x, y + 24 * u}, {x + 17 * u, y + 17 * u}, WHITE);
        }
        menu_.draw(hud_, menuAlpha());
        if (help_) hud_.drawHelp();
        if (GetTime() < noteUntil_) hud_.note(note_);
        if (blackness() > 0) DrawRectangle(0, 0, hud_.width, hud_.height, Fade(BLACK, blackness()));
        if (canvas_.id) EndTextureMode();
    }
    void say(const std::string& s) { note_ = s; noteUntil_ = GetTime() + 2; }

    // If this computer cannot keep up, trade sharpness for smoothness.
    void keepUp() {
        if (opt_.fixedScale || GetTime() < 4) return;
        slow_ = lerp(slow_, double(GetFrameTime()), 0.03);
        if (slow_ < 1 / 38.0 || renderer_.renderScale < 0.55f || GetTime() < nextLook_) return;
        renderer_.renderScale = std::max(0.5f, renderer_.renderScale * 0.85f);
        say("Lowered sharpness to stay smooth (" + std::to_string(int(renderer_.renderScale * 100)) + "%). G changes quality");
        slow_ = 0; nextLook_ = GetTime() + 2.5;
    }

    void loop() {
        double still = 0;   // hide the mouse pointer when it is not being used
        while (!WindowShouldClose() && !quit) {
            const Vector2 d = GetMouseDelta();
            still = d.x != 0 || d.y != 0 ? 0 : still + GetFrameTime();
            const bool needed = menu_.isOpen() || (builder_.on() && !builder_.flying());
            if (still > 1.5 && !needed && !IsCursorHidden()) HideCursor();
            if ((still == 0 || needed) && IsCursorHidden()) ShowCursor();
            input();
            const double dt = std::min(0.05, double(GetFrameTime()));
            pass(dt);
            render(dt);
            EndDrawing();
            keepUp();
        }
    }

    void record() {
        std::filesystem::create_directories(opt_.record);
        // Drawn off screen, so a recording can be larger than the monitor
        canvas_ = LoadRenderTexture(opt_.width ? opt_.width : 1280, opt_.height ? opt_.height : 720);
        renderer_.output = canvas_.id;
        const double dt = 1 / opt_.fps;
        arrived_ = opt_.scenario.empty() && opt_.to.empty() && !opt_.build && opt_.attempts.empty() ? 0 : 1;           // a mission starts straight away, without the fade
        if (builder_.flying()) builder_.flight().runTo(opt_.from);
        for (double t = 0; attempts_.on() && t < opt_.from; t += 1.0 / 60) attempts_.pass(1.0 / 60);
        if (attempts_.on() && opt_.seconds <= 0) opt_.seconds = attempts_.length() - opt_.from;       // all of it
        while (!atHome_ && !voyage_.on() && !builder_.on() && !attempts_.on() && sim_.time() < opt_.from && !sim_.outcome().finished) advance(Sim::kStep);
        const int frames = std::max(1, int(std::lround(opt_.seconds * opt_.fps)));
        auto run = [&](double left) {      // small slices keep smoke and warp changes smooth
            while (left > 1e-9) { const double s = std::min(left, 1.0 / 60); pass(s); left -= s; }
        };
        for (int i = 0; i < frames && !quit; ++i) {
            input();
            // Shutter open for half of each frame, like a film camera
            const int n = opt_.blur;
            for (int k = 0; k < n; ++k) {
                const double part = n == 1 ? dt : k ? dt * 0.5 / (n - 1) : dt * 0.5;
                if (i || k) run(part);
                render(i || k ? part : 0.02, k, n);
                speaker_.capture(part);
            }
            EndDrawing();
            Image img = LoadImageFromTexture(canvas_.texture);
            ImageFlipVertical(&img);
            ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
            char name[32];
            std::snprintf(name, sizeof name, "frame_%05d.png", i);
            ExportImage(img, (std::filesystem::path(opt_.record) / name).string().c_str());
            UnloadImage(img);
            if (i % 60 == 0) { std::printf("frame %d of %d, T=%.1f\n", i, frames, sim_.time()); std::fflush(stdout); }
        }
        UnloadRenderTexture(canvas_);
        if (opt_.sound && !speaker_.save((std::filesystem::path(opt_.record) / "sound.wav").string())) std::puts("Could not save the sound.");
    }

    bool quit = false, failed = false;

private:
    Options opt_;
    Scenario scenario_;
    Sim sim_;
    Autopilot pilot_;
    Player player_;
    Flier flier_ = Flier::Crew;    // of this flight
    Stick press_;                  // keys pressed since the last step
    Scene scene_;
    Renderer renderer_, small_;    // the second one only for the displays' live pictures
    RenderTexture2D feed_{};
    double filmed_ = -1, logged_ = 0;
    Vector2 mouse_{};
    double dragged_ = 0;           // how far the mouse has gone since it was pressed, pixels
    Director director_;
    Cabin cabin_;
    Voices voices_;
    int spoken_ = 0;                  // the last line that was given to the sound
    VoyageView voyage_;
    Builder builder_;
    Attempts attempts_;
    int snaps_ = 0;
    std::string builderError_;
    int tested_ = 0;               // the test flight that is being heard
    bool holding_ = false;         // the scripted mouse button
    Hud hud_;
    Speaker speaker_;
    Texture2D logo_{};
    RenderTexture2D canvas_{};     // only while recording
    uint64_t seed_;
    double owed_ = 0, warp_ = 1;
    bool bars_ = false;
    std::string note_;
    double noteUntil_ = 0, slow_ = 0, nextLook_ = 0;
    bool smart_, paused_ = false, help_ = false;
    bool fast_ = false;            // the fast forward button is on
    int asked_ = 0;                // pieces of work on the timeline the person has been told about, late ones twice
    bool typing_ = false;          // the number keys belong to the cockpit
    bool pressedButton_ = false;   // this mouse press began on it, so it does not turn the camera
    Menu menu_;
    HomeScene home_;
    bool atHome_ = false;
    std::function<void()> next_;   // set while fading out
    double leaving_ = 0, arrived_ = 0, clock_ = 0, lastInput_ = -1;
};

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parse(argc, argv, o)) return 1;
    const bool recording = !o.record.empty();
    SetTraceLogLevel(LOG_WARNING);
    unsigned flags = FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI;
    if (recording) flags = FLAG_WINDOW_HIDDEN;
    SetConfigFlags(flags);
    InitWindow(o.width && !recording ? o.width : 1280, o.height && !recording ? o.height : 720, "Salvus");
    if (!IsWindowReady()) { std::puts("Could not open a window with OpenGL 3.3."); return 1; }
    SetExitKey(KEY_NULL);
    if (!recording && !o.window) ToggleBorderlessWindowed();
    {
        Game game(o);
        if (game.failed) { CloseWindow(); return 1; }
        if (recording) game.record(); else game.loop();
    }
    CloseWindow();
    return 0;
}
