// Draws a frame: shadows, the reflection in the water, solid objects, planet and sky,
// clouds, smoke and fire, then sun shafts, bloom and film grading. Knows nothing about
// rockets; Scene feeds it draw calls.
#pragma once
#include <vector>
#include "raylib.h"
#include "salvus/math.hpp"

namespace salvus {

enum class Ear { Outside, Hull, Cabin };   // where a view listens from: open air, bolted to the hull, inside with the crew
struct View {
    Vec3 pos;                  // ground frame, double precision
    Vec3 forward{0, 0, -1}, up{0, 1, 0};
    double fov = 45;           // vertical, degrees
    double lamp = 0;           // a light on the camera, for dark places
    Ear ear = Ear::Outside;
};

struct DrawItem {
    const Mesh* mesh = nullptr;
    Vec3 pos;                  // ground frame
    Quat rot;
    Vec3 scale{1, 1, 1};
    double soot = 0, heat = 288, throttle = 0, lamp = 1, frost = 0;
    bool castsShadow = true;
    bool fixed = false;        // part of the base: never moves
    std::vector<Vector4> scars;
    std::vector<Vector4> gaps; // where heat shield tiles have come off: local position, radius
    double plasma = 0;         // re-entry glow around this part
    Vec3 tint;                 // painted over in this colour,
    double tinted = 0;         // this much, 0..1
};

struct PlumeItem {
    Vec3 pos;                  // nozzle plane, ground frame
    Quat rot;
    std::vector<Vector4> jets; // x, y, z, power
    double spread = 0, length = 40, size = 0.6;
    double ground = 1e9;       // metres of flow before it hits the ground
    Vec3 color{1, 1, 1};       // against the yellow flame of the usual engines
};

struct Puff {
    Vec3 pos;
    float size, alpha, heat, seed;
    float shade = 0.9f, clean = 1;   // brightness, and white rather than brown
    Vec3 streak;               // non-zero for a spark: half its length and direction
    float light = 1;           // filled in by the renderer
};

// The room the camera is in, if it is inside the capsule. Its parts are placed in the room's own axes.
struct Interior {
    struct Item {
        const Mesh* mesh = nullptr;
        Vec3 pos;
        Quat rot;
        float glow = 0;            // for buttons and printed labels
        bool castsShadow = true;
        float stretch = 1;         // along its own y
    };
    bool on = false;
    Vec3 pos;                      // of the room, ground frame
    Quat rot;                      // room -> ground
    std::vector<Item> items, glass;
    unsigned int screens = 0;      // texture with what the displays show
    struct Screen { Vec3 at, right, up, light; };   // right and up reach from the middle to the edges
    Screen screen[5];
    double alarm = 0, lamps = 1, plasma = 0;
};

// Another world than the Earth: what world.fs needs to draw it. Everything is in the frame's axes.
struct Planetscape {
    struct Globe { Vec3 middle; double radius = 1; int kind = 0; Quat axes; };   // axes: its own (y north) -> frame
    bool on = false;
    int kind = 0;                 // World we are near
    double radius = 1;            // its middle is straight below the origin, this far down
    Quat axes;                    // its own axes -> frame
    Quat fromSky;                 // ecliptic -> frame
    Vec3 betaR, betaO, dustTint{1, 1, 1}, ambient, ground{0.2, 0.2, 0.2};
    double betaM = 0, airHeight = 10000, airTop = 100000;
    double exposure = 0.5;
    unsigned int terrain = 0, tracks = 0;
    double top = 0, low = 0;      // highest and lowest ground, m
    Vec3 focus, tracksAt;
    Vec3 ship;                    // x, z of the landing, and how much dust the engines have cleared
    std::vector<Globe> globes;    // the Sun first
};

// A building around the subject. Inside it lamps under the roof take over from the sun, and metal mirrors its walls.
struct Indoors {
    bool on = false;
    bool plain = false;           // nothing around at all, only the lamps: for pictures of single parts
    Vec3 at;                      // ground frame. The rest is measured from here
    double x0 = 0, x1 = 0, z0 = 0, z1 = 0, height = 10;
    double doorA = 0, doorB = 0, doorH = 0;     // open, in the wall at x1
    double lampGap = 8;
};

struct Frame {
    View view;
    Vec3 sun{0, 1, 0};         // ground frame
    double time = 0;
    Vec3 wind{0, -1, 0};       // direction of travel through the air of the main vehicle
    Vec3 fireColor, firePos;   // light thrown by engines and explosions
    double flood = 0;          // pad floodlights
    double flash = 0;
    Vec3 shadowCentre;
    double shadowRadius = 75;
    bool nearBase = false;     // the base is close enough for wide shadows and reflections
    Vec3 base;                 // which launch pad the floodlights and the wide shadows belong to
    std::vector<DrawItem> items;
    std::vector<PlumeItem> plumes;
    std::vector<Puff> puffs;   // any order; sorted here
    Interior inside;
    Planetscape world;
    Indoors hall;
};

struct Quality {
    const char* name;
    int samples, cloudSteps, shadowSize;
    bool mirror, rays;
};
constexpr Quality kQualities[] = {
    {"low", 0, 18, 1024, false, false},
    {"medium", 2, 28, 2048, true, true},
    {"high", 4, 44, 2048, true, true},
    {"ultra", 8, 80, 4096, true, true},
};

class Renderer {
public:
    void load(float renderScale, int quality);
    // A second, small picture of the same scene: borrows everything but the buffers from `main`.
    void borrow(const Renderer& main, int quality);
    // Leaves the image on the current framebuffer. For motion blur, call it once per slice.
    void draw(const Frame& frame, int width, int height, int slice = 0, int slices = 1);
    void setDecal(Texture2D t) { decal_ = t; }
    void setQuality(int q);
    int quality() const { return quality_; }
    float renderScale = 1.0f;
    unsigned int output = 0;   // framebuffer that gets the finished picture, 0 for the window
    double bars = 0;           // cinema bars, 0..0.5 of the height each
    double exposureBias = 1;

private:
    struct Target { unsigned int fbo = 0, color = 0, depth = 0; int w = 0, h = 0; };
    struct Lens { Vec3 pos, fwd, right, up; double tanHalf = 0.4, aspect = 1.7; Matrix view, proj; };
    Target makeTarget(int w, int h, int format, bool depth);
    void freeTarget(Target& t);
    void resize(int w, int h);
    void bindScene(Shader& s, const Frame& f, const Lens& lens);
    void bindTexture(int unit, unsigned int id);
    void use(const Lens& lens);
    void shadowPass(const Frame& f, const Target& map, const Matrix& view, const Matrix& proj, bool fixedOnly);
    void drawItems(const Frame& f, const Lens& lens, Shader& s, bool shadow, bool plasma, bool fixedOnly = false);
    void drawInside(const Frame& f, const Lens& lens, bool shadow, bool glass);
    void lightPuffs(Frame& f);
    void drawPuffs(const Frame& f, const Lens& lens, bool useDepth);
    void drawPlumes(const Frame& f, const Lens& lens, bool useDepth);
    void quad(Shader& s, unsigned int texture, const Target* out, int w, int h);
    void set(Shader& s, const char* name, float v);
    void set(Shader& s, const char* name, int v);
    void set(Shader& s, const char* name, Vec3 v);
    void set(Shader& s, const char* name, Vector2 v);
    void set(Shader& s, const char* name, const Matrix& v);

    Shader sky_{}, clouds_{}, cloudsMix_{}, lit_{}, shadow_{}, plume_{}, smoke_{}, smokeShadow_{}, rays_{}, down_{}, up_{}, final_{}, fxaa_{}, cabin_{}, ao_{};
    Shader world_{}, litEarth_{}, plumeEarth_{}, smokeEarth_{}, litWorld_{}, plumeWorld_{}, smokeWorld_{};   // two sets: the plain names point at the one in use
    unsigned int maps_ = 0;    // the planets' pictures
    void loadWorlds();
    void setWorld(Shader& s, const Planetscape& w);
    Material litMat_{}, shadowMat_{}, plumeMat_{}, cabinMat_{};
    Mesh cube_{};
    Texture2D decal_{};
    unsigned int noise_ = 0;
    Target solid_;             // half-float colour and depth
    unsigned int openFbo_ = 0; // the same colour without depth, for see-through things
    unsigned int multiFbo_ = 0, multiColor_ = 0, multiDepth_ = 0;
    Target keyMap_;            // shadows of the cabin's own lamps
    Target shadowMap_, shadowWide_, smokeMap_, mirror_, cloud_, ray_, ldr_, sum_, bloom_[6];
    Matrix shadowMatrix_{}, wideMatrix_{}, smokeMatrix_{}, keyMatrix_{};
    double exposure_ = 1;
    Vec3 wideSun_, wideAt_;    // sun direction and place when the wide map was last drawn
    int width_ = 0, height_ = 0, quality_ = 2, samples_ = 0;
    float builtScale_ = 0;
};

}  // namespace salvus
