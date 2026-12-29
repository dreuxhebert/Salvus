// Draws a frame: shadow map, planet and sky, solid objects, glow and smoke, then
// bloom and tone mapping. Knows nothing about rockets; Scene feeds it draw calls.
#pragma once
#include <vector>
#include "raylib.h"
#include "salvus/math.hpp"

namespace salvus {

struct View {
    Vec3 pos;                  // ground frame, double precision
    Vec3 forward{0, 0, -1}, up{0, 1, 0};
    double fov = 45;           // vertical, degrees
};

struct DrawItem {
    const Mesh* mesh = nullptr;
    Vec3 pos;                  // ground frame
    Quat rot;
    Vec3 scale{1, 1, 1};
    double soot = 0, heat = 288, throttle = 0, lamp = 1;
    bool castsShadow = true;
    std::vector<Vector4> scars;
    double plasma = 0;         // re-entry glow around this part
    bool shock = false;        // draw only as a glowing shock layer
};

struct PlumeItem {
    Vec3 pos;                  // nozzle plane, ground frame
    Quat rot;
    std::vector<Vector4> jets; // x, y, z, power
    double spread = 0, length = 40, size = 0.6;
};

struct Puff {
    Vec3 pos;
    float size, alpha, heat, seed;
    unsigned char r, g, b;
};

struct Frame {
    View view;
    Vec3 sun{0, 1, 0};         // ground frame
    double time = 0;
    Vec3 wind{0, -1, 0};       // direction of travel through the air of the main vehicle
    Vec3 fireColor, firePos;   // light thrown by engines and explosions
    double flash = 0;
    Vec3 shadowCentre;
    double shadowRadius = 75;
    std::vector<DrawItem> items;
    std::vector<PlumeItem> plumes;
    std::vector<Puff> puffs;   // any order; sorted here
};

class Renderer {
public:
    void load(float renderScale);
    void draw(const Frame& frame, int width, int height);  // leaves the image on the current framebuffer
    void setDecal(Texture2D t) { decal_ = t; }
    float renderScale = 1.0f;

private:
    struct Target { unsigned int fbo = 0, color = 0, depth = 0; int w = 0, h = 0; };
    Target makeTarget(int w, int h, int format, bool depth);
    void freeTarget(Target& t);
    void resize(int w, int h);
    void bindScene(Shader& s, const Frame& f);
    void drawItems(const Frame& f, Shader& s, bool shadowPass, bool plasmaPass);
    void quad(Shader& s, unsigned int texture, const Target* out, int w, int h);
    void set(Shader& s, const char* name, float v);
    void set(Shader& s, const char* name, Vec3 v);
    void set(Shader& s, const char* name, Vector2 v);

    Shader sky_{}, lit_{}, shadow_{}, plume_{}, smoke_{}, down_{}, up_{}, final_{}, fxaa_{};
    Material litMat_{}, shadowMat_{}, plumeMat_{};
    Mesh cube_{};
    Texture2D decal_{};
    Target scene_, shadowMap_, ldr_, bloom_[6];
    Matrix shadowMatrix_{};
    int width_ = 0, height_ = 0;
};

}  // namespace salvus
