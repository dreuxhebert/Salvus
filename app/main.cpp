// Window, input and the main loop.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include "director.hpp"
#include "hud.hpp"
#include "salvus/autopilot.hpp"
#include "scene.hpp"

using namespace salvus;

namespace {

struct Options {
    std::string scenario = "nominal";
    uint64_t seed = 1;
    bool window = false, hud = true;
    int width = 0, height = 0;
    float scale = 1.0f;
    bool fixedScale = false;
    std::string record;            // folder for a frame-by-frame recording
    double from = 0, seconds = 0, fps = 60;
    Shot shot = Shot::Auto;
    Daylight daylight = Daylight::Morning;
    int quality = 2, blur = 1;
    bool bars = false;
    double yaw = 0, pitch = 0, zoom = 1;
    bool smart = true;
};

void usage() {
    std::puts(
        "salvus [mission|random] [options]\n"
        "  --seed N              repeat a flight exactly\n"
        "  --window              start in a window (F11 switches)\n"
        "  --size W H            window or recording size\n"
        "  --scale S             render scale: 2 is sharper, 0.5 is faster\n"
        "  --quality NAME        low, medium, high or ultra\n"
        "  --time NAME           morning, day, sunset or twilight\n"
        "  --camera NAME         auto, tracking, chase, onboard, pad, wide,\n"
        "                        lagoon, engines, tower or flyby\n"
        "  --cinema              widescreen bars, no text\n"
        "  --no-hud              hide all text\n"
        "Recording, frame by frame, smooth on any computer:\n"
        "  --record FOLDER       save numbered PNG frames, then quit\n"
        "  --from T --seconds S  which part of the flight (mission seconds)\n"
        "  --fps N               frames per second (60)\n"
        "  --blur N              motion blur, N pictures averaged per frame (try 8)\n"
        "  --real-time           do not skip the quiet parts");
}

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const int left = argc - i - 1;
        auto num = [&] { return std::atof(argv[++i]); };
        if (a == "--seed" && left) o.seed = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--window") o.window = true;
        else if (a == "--size" && left > 1) { o.width = int(num()); o.height = int(num()); }
        else if (a == "--scale" && left) { o.scale = float(clamp(num(), 0.25, 3)); o.fixedScale = true; }
        else if (a == "--no-hud") o.hud = false;
        else if (a == "--record" && left) o.record = argv[++i];
        else if (a == "--from" && left) o.from = num();
        else if (a == "--seconds" && left) o.seconds = num();
        else if (a == "--fps" && left) o.fps = clamp(num(), 0.01, 240);
        else if (a == "--real-time") o.smart = false;
        else if (a == "--orbit" && left > 2) { o.yaw = num(); o.pitch = num(); o.zoom = num(); }
        else if (a == "--camera" && left) {
            const std::string n = argv[++i];
            const char* names[] = {"auto", "tracking", "chase", "onboard", "pad", "wide", "lagoon", "engines", "tower", "flyby"};
            for (int k = 0; k < int(std::size(names)); ++k) if (n == names[k]) o.shot = Shot(k);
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
        else if (a == "--cinema") { o.bars = true; o.hud = false; }
        else if (a[0] != '-') o.scenario = a;
        else { usage(); return false; }
    }
    if (o.scenario != "random" && !findScenario(o.scenario)) {
        std::printf("There is no mission called '%s'. Choose from:\n", o.scenario.c_str());
        for (const Scenario& s : scenarios()) std::printf("  %-15s %s\n", s.id.c_str(), s.summary.c_str());
        return false;
    }
    return true;
}

class Game {
public:
    explicit Game(const Options& o) : opt_(o), seed_(o.seed), smart_(o.smart) {
        scene_.load();
        hud_.load();
        renderer_.load(o.scale, o.quality);
        scene_.daylight = o.daylight;
        bars_ = o.bars;
        renderer_.setDecal(Hud::makeLettering(hud_.bold()));
        director_.shot = o.shot;
        start(o.scenario == "random" ? randomScenario(seed_) : *findScenario(o.scenario));
        director_.orbitBy(-o.yaw, o.pitch);
        director_.zoomBy(o.zoom);
    }

    void start(const Scenario& s) {
        scenario_ = s;
        sim_.reset(s, seed_);
        pilot_.reset();
        scene_.reset();
        const Shot keep = director_.shot;
        director_.reset();
        director_.shot = keep;
        owed_ = 0;
    }
    void randomFlight() {
        seed_ = uint64_t(GetTime() * 1000) + seed_ * 31 + 1;
        start(randomScenario(seed_));
    }

    // How fast the quiet stretches should pass.
    double smartWarp() const {
        const Body* b = sim_.stack() ? sim_.stack() : sim_.crewBody();
        if (!b || sim_.outcome().finished) return 1;
        if (!sim_.incoming().empty()) return sim_.incoming()[0].impactTime - sim_.time() < 0.45 ? 0.35 : 1;
        const double t = sim_.time();
        // Slow motion for the moment of impact
        for (const Event& e : sim_.events()) if (e.type == EventType::Impact && t >= e.time && t - e.time < 0.8) return 0.35;
        for (const Event& e : sim_.events()) if (!e.text.empty() && t - e.time < 7 && t >= e.time) return 1;
        if (t - pilot_.decisionTime() < 6 && pilot_.decisionTime() > 0) return 1;
        double next = 1e9;  // never skip past the next disaster
        for (const Hazard& h : scenario_.hazards) if (h.time > t) next = std::min(next, h.time - t);
        double w = 1;
        const double alt = planet::altitude(b->pos);
        if (sim_.capsule() && !sim_.capsule()->atRest()) {
            const Body& c = *sim_.capsule();
            const double ca = planet::altitude(c.pos);
            w = ca > 130000 ? 60 : ca > 9000 ? 8 : pilot_.capsulePhase() == CapsulePhase::Mains && ca > 250 ? 12 : 1;
            if (pilot_.phase() == Phase::Landing) w = 1;
        } else switch (pilot_.phase()) {
            case Phase::Orbit: w = 60; break;
            case Phase::ShipBurn: w = 8; break;
            case Phase::Ascent: w = alt > 11000 ? 4 : 1; break;
            case Phase::Return: w = 3; break;
            case Phase::Entry: w = alt > 115000 ? 60 : alt > 85000 ? 6 : alt > 35000 ? 5 : alt > 3500 ? 8 : 1; break;
            default: break;
        }
        return std::min(w, std::max(1.0, next / 2));
    }
    double warp() const { return smart_ ? smartWarp() * warp_ : warp_; }

    void advance(double dt) {
        owed_ += dt;
        while (owed_ >= Sim::kStep) {
            pilot_.update(sim_);
            sim_.step();
            scene_.afterStep(sim_, Sim::kStep);
            owed_ -= Sim::kStep;
        }
    }

    void input() {
        if (IsKeyPressed(KEY_F1)) help_ = !help_;
        if (IsKeyPressed(KEY_M)) menu_ = !menu_;
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
        if (IsKeyPressed(KEY_ESCAPE)) { if (menu_ || help_) menu_ = help_ = false; else quit = true; }
        if (menu_) {
            const int n = int(scenarios().size()) + 1;
            if (IsKeyPressed(KEY_DOWN)) choice_ = (choice_ + 1) % n;
            if (IsKeyPressed(KEY_UP)) choice_ = (choice_ + n - 1) % n;
            if (IsKeyPressed(KEY_ENTER)) {
                menu_ = false;
                if (choice_ == n - 1) randomFlight(); else start(scenarios()[size_t(choice_)]);
            }
            return;
        }
        if (IsKeyPressed(KEY_R)) start(scenario_);
        if (IsKeyPressed(KEY_N)) randomFlight();
        if (IsKeyPressed(KEY_SPACE)) paused_ = !paused_;
        if (IsKeyPressed(KEY_PERIOD)) warp_ = std::min(64.0, warp_ * 2);
        if (IsKeyPressed(KEY_COMMA)) warp_ = std::max(0.125, warp_ / 2);
        if (IsKeyPressed(KEY_T)) smart_ = !smart_;
        if (IsKeyPressed(KEY_H)) opt_.hud = !opt_.hud;
        if (IsKeyPressed(KEY_TAB)) director_.toggleSubject();
        for (int k = 0; k < 9; ++k) if (IsKeyPressed(KEY_ONE + k)) director_.shot = Shot(k);
        if (IsKeyPressed(KEY_ZERO)) director_.shot = Shot::Flyby;
        if (IsKeyPressed(KEY_V)) director_.shot = director_.shot == Shot::Free ? Shot::Auto : Shot::Free;
        if (director_.shot == Shot::Free) {
            auto axis = [](int plus, int minus) { return double(IsKeyDown(plus)) - double(IsKeyDown(minus)); };
            const double speed = IsKeyDown(KEY_LEFT_SHIFT) ? 120 : IsKeyDown(KEY_LEFT_CONTROL) ? 4 : 25;
            director_.fly(Vec3{axis(KEY_D, KEY_A), axis(KEY_E, KEY_Q), axis(KEY_W, KEY_S)} * speed, std::min(0.05, double(GetFrameTime())));
        }
        if (IsKeyPressed(KEY_L)) {
            scene_.daylight = Daylight((int(scene_.daylight) + 1) % int(Daylight::Count));
            say(std::string("Time of day: ") + name(scene_.daylight));
        }
        if (IsKeyPressed(KEY_G)) {
            renderer_.setQuality((renderer_.quality() + 1) % int(std::size(kQualities)));
            say(std::string("Quality: ") + kQualities[renderer_.quality()].name);
        }
        if (IsKeyPressed(KEY_C)) bars_ = !bars_;
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const Vector2 d = GetMouseDelta();
            director_.orbitBy(d.x * 0.004, d.y * 0.004);
        }
        if (const float wheel = GetMouseWheelMove(); wheel != 0) director_.zoomBy(std::pow(0.88, wheel));
        if (IsKeyPressed(KEY_X) || IsKeyPressed(KEY_Z)) {
            Rng r(uint64_t(GetTime() * 1e6));
            Hazard h;
            h.type = IsKeyPressed(KEY_X) ? HazardType::Meteoroid : HazardType(r.index(int(HazardType::Count)));
            h.severity = r.range(0.35, 1.0);
            h.target = r.chance(0.6) ? ModuleKind::Booster : ModuleKind::Ship;
            h.height = r.uniform();
            h.azimuth = r.range(0, 2 * kPi);
            sim_.inject(h);
        }
        if (IsKeyPressed(KEY_P)) {
            char file[64];
            std::snprintf(file, sizeof file, "salvus-%d.png", int(GetTime() * 10));
            TakeScreenshot(file);
        }
    }

    // One picture, or one slice of it when motion blur is on.
    void render(double dt, int slice = 0, int slices = 1) {
        const double blend = clamp(owed_ / Sim::kStep, 0, 1);
        director_.sun = Scene::sunDirection(sim_.time(), scene_.daylight);
        director_.update(sim_, pilot_, blend, dt, scene_.shake());
        Frame f;
        scene_.build(sim_, blend, director_.view(), f);
        if (slice == 0) BeginDrawing();
        const double w = canvas_.id ? canvas_.texture.width : GetRenderWidth(), h = canvas_.id ? canvas_.texture.height : GetRenderHeight();
        renderer_.bars = bars_ ? std::max(0.0, 0.5 - w / h / 2.39 / 2) : 0;
        renderer_.draw(f, int(w), int(h), slice, slices);
        if (slice < slices - 1) return;
        hud_.width = canvas_.id ? int(w) : GetScreenWidth();
        hud_.height = canvas_.id ? int(h) : GetScreenHeight();
        if (canvas_.id) BeginTextureMode(canvas_);
        if (opt_.hud && !menu_) hud_.draw(sim_, pilot_, director_, warp(), paused_, sim_.time());
        if (menu_) hud_.drawMenu(scenarios(), choice_);
        if (help_) hud_.drawHelp();
        if (GetTime() < noteUntil_) hud_.note(note_);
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
            if (still > 1.5 && !IsCursorHidden()) HideCursor();
            if (still == 0 && IsCursorHidden()) ShowCursor();
            input();
            const double dt = std::min(0.05, double(GetFrameTime()));
            if (!paused_ && !menu_) advance(dt * warp());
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
        while (sim_.time() < opt_.from && !sim_.outcome().finished) advance(Sim::kStep);
        const int frames = std::max(1, int(std::lround(opt_.seconds * opt_.fps)));
        auto run = [&](double left) {      // small slices keep smoke and warp changes smooth
            while (left > 1e-9) { const double s = std::min(left, 1.0 / 60); advance(s * warp()); left -= s; }
        };
        for (int i = 0; i < frames; ++i) {
            // Shutter open for half of each frame, like a film camera
            const int n = opt_.blur;
            for (int k = 0; k < n; ++k) {
                const double part = n == 1 ? dt : k ? dt * 0.5 / (n - 1) : dt * 0.5;
                if (i || k) run(part);
                render(i || k ? part : 0.02, k, n);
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
    }

    bool quit = false;

private:
    Options opt_;
    Scenario scenario_;
    Sim sim_;
    Autopilot pilot_;
    Scene scene_;
    Renderer renderer_;
    Director director_;
    Hud hud_;
    RenderTexture2D canvas_{};     // only while recording
    uint64_t seed_;
    double owed_ = 0, warp_ = 1;
    bool bars_ = false;
    std::string note_;
    double noteUntil_ = 0, slow_ = 0, nextLook_ = 0;
    bool smart_, paused_ = false, menu_ = false, help_ = false;
    int choice_ = 0;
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
        if (recording) game.record(); else game.loop();
    }
    CloseWindow();
    return 0;
}
