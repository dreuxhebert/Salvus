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
};

struct PlumeItem {
    Vec3 pos;                  // nozzle plane, ground frame
    Quat rot;
    std::vector<Vector4> jets; // x, y, z, power
    double spread = 0, length = 40, size = 0.6;
    double ground = 1e9;       // metres of flow before it hits the ground
};

struct Puff {
    Vec3 pos;
    float size, alpha, heat, seed;
    float shade = 0.9f, clean = 1;   // brightness, and white rather than brown
    Vec3 streak;               // non-zero for a spark: half its length and direction
    float light = 1;           // filled in by the renderer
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
    std::vector<DrawItem> items;
    std::vector<PlumeItem> plumes;
    std::vector<Puff> puffs;   // any order; sorted here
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
    void lightPuffs(Frame& f);
    void drawPuffs(const Frame& f, const Lens& lens, bool useDepth);
    void drawPlumes(const Frame& f, const Lens& lens, bool useDepth);
    void quad(Shader& s, unsigned int texture, const Target* out, int w, int h);
    void set(Shader& s, const char* name, float v);
    void set(Shader& s, const char* name, int v);
    void set(Shader& s, const char* name, Vec3 v);
    void set(Shader& s, const char* name, Vector2 v);
    void set(Shader& s, const char* name, const Matrix& v);

    Shader sky_{}, clouds_{}, cloudsMix_{}, lit_{}, shadow_{}, plume_{}, smoke_{}, smokeShadow_{}, rays_{}, down_{}, up_{}, final_{}, fxaa_{};
    Material litMat_{}, shadowMat_{}, plumeMat_{};
    Mesh cube_{};
    Texture2D decal_{};
    unsigned int noise_ = 0;
    Target solid_;             // half-float colour and depth
    unsigned int openFbo_ = 0; // the same colour without depth, for see-through things
    unsigned int multiFbo_ = 0, multiColor_ = 0, multiDepth_ = 0;
    Target shadowMap_, shadowWide_, smokeMap_, mirror_, cloud_, ray_, ldr_, sum_, bloom_[6];
    Matrix shadowMatrix_{}, wideMatrix_{}, smokeMatrix_{};
    Vec3 wideSun_;             // sun direction when the wide map was last drawn
    int width_ = 0, height_ = 0, quality_ = 2, samples_ = 0;
    float builtScale_ = 0;
};

}  // namespace salvus
