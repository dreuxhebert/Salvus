#include "renderer.hpp"

#include <algorithm>
#include <string>
#include "assets.hpp"
#include "models.hpp"
#include "raymath.h"
#include "rlgl.h"
#include "external/glad.h"

namespace salvus {
namespace {

constexpr double kEarth = 6378137.0;
// Texture units that raylib leaves alone
enum Unit { kScreens = 6, kRays = 7, kBloom = 8, kKeyShadow = 9, kDepth = 10, kMirror = 11, kNoise = 12, kShadow = 13, kShadowWide = 14, kSmoke = 15 };
constexpr int kHdr = PIXELFORMAT_UNCOMPRESSED_R16G16B16A16;

Vector3 f3(Vec3 v) { return {float(v.x), float(v.y), float(v.z)}; }

Matrix place(const Vec3& pos, const Quat& q, const Vec3& s) {
    const Vec3 x = q.rotate({s.x, 0, 0}), y = q.rotate({0, s.y, 0}), z = q.rotate({0, 0, s.z});
    Matrix m{};
    m.m0 = float(x.x); m.m1 = float(x.y); m.m2 = float(x.z);
    m.m4 = float(y.x); m.m5 = float(y.y); m.m6 = float(y.z);
    m.m8 = float(z.x); m.m9 = float(z.y); m.m10 = float(z.z);
    m.m12 = float(pos.x); m.m13 = float(pos.y); m.m14 = float(pos.z);
    m.m15 = 1;
    return m;
}

// Perspective with no far plane. Depth itself is written logarithmically by the shaders.
Matrix openProjection(double fovy, double aspect, double nearPlane) {
    const float f = float(1.0 / std::tan(fovy * 0.5));
    Matrix m{};
    m.m0 = f / float(aspect);
    m.m5 = f;
    m.m10 = -0.999999f;
    m.m11 = -1;
    m.m14 = float(-2 * nearPlane);
    return m;
}

Shader compile(const assets::Blob& vs, const assets::Blob& fs, bool commonVs, bool commonFs, bool world = false) {
    const std::string common = (world ? "#define WORLD\n" : "") + assets::common_glsl.text();
    const std::string v = commonVs ? "#version 330\n#define VERTEX\n" + common + vs.text() : vs.text();
    const std::string f = commonFs ? "#version 330\n" + common + fs.text() : fs.text();
    Shader s = LoadShaderFromMemory(v.c_str(), f.c_str());
    if (s.id == rlGetShaderIdDefault()) TraceLog(LOG_ERROR, "SALVUS: a shader did not compile");
    rlEnableShader(s.id);
    const std::pair<const char*, int> samplers[] = {{"uRays", kRays}, {"uBloom", kBloom}, {"uDepth", kDepth}, {"uMirror", kMirror},
        {"uNoise", kNoise}, {"uShadowMap", kShadow}, {"uShadowWideMap", kShadowWide}, {"uSmokeMap", kSmoke},
        {"uScreens", kScreens}, {"uKeyMap", kKeyShadow},
        {"uTerrain", kMirror}, {"uMaps", kScreens}, {"uTracks", kKeyShadow}};
    for (const auto& [name, unit] : samplers) {
        const int loc = rlGetLocationUniform(s.id, name);
        if (loc >= 0) rlSetUniform(loc, &unit, SHADER_UNIFORM_INT, 1);
    }
    rlDisableShader();
    return s;
}

// Random corners for value noise: each texel holds itself and its three neighbours.
unsigned int makeNoise() {
    Rng rng(20261229);
    std::vector<unsigned char> v(256 * 256), px(256 * 256 * 4);
    for (auto& c : v) c = (unsigned char)rng.index(256);
    for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; ++x) {
        unsigned char* p = &px[size_t(y * 256 + x) * 4];
        const int x1 = (x + 1) & 255, y1 = (y + 1) & 255;
        p[0] = v[size_t(y * 256 + x)]; p[1] = v[size_t(y * 256 + x1)]; p[2] = v[size_t(y1 * 256 + x)]; p[3] = v[size_t(y1 * 256 + x1)];
    }
    return rlLoadTexture(px.data(), 256, 256, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
}

// How bright the scene is, so the camera can expose for it.
const Vec3 kHallLight = normalize(Vec3{-0.42, 0.86, 0.30});       // from the rows of lamps nearest to the usual camera

double exposureFor(double altitude, double sunHeight, double fire) {
    const double mass = 1 / (std::max(sunHeight, 0.0) + 0.045) * std::exp(-altitude / 8000);
    const double sun = std::exp(-0.115 * mass) * smoothstep(-0.05 - 0.02 * altitude / 10000, 0.06, sunHeight);
    const double light = 4.3 * sun * (0.45 + 0.55 * std::max(sunHeight, 0.0)) + 0.55 * smoothstep(-0.2, 0.35, sunHeight) + 0.05 + fire;
    const double ground = 0.62 * std::pow(2.35 / light, 0.72);
    return lerp(std::min(ground, 4.2), 0.40, smoothstep(3000, 45000, altitude) * smoothstep(-0.25, 0.1, sunHeight));
}

}  // namespace

void Renderer::set(Shader& s, const char* n, float v) {
    const int loc = GetShaderLocation(s, n);
    if (loc >= 0) SetShaderValue(s, loc, &v, SHADER_UNIFORM_FLOAT);
}
void Renderer::set(Shader& s, const char* n, int v) {
    const int loc = GetShaderLocation(s, n);
    if (loc >= 0) SetShaderValue(s, loc, &v, SHADER_UNIFORM_INT);
}
void Renderer::set(Shader& s, const char* n, const Matrix& v) {
    const int loc = GetShaderLocation(s, n);
    if (loc >= 0) SetShaderValueMatrix(s, loc, v);
}
void Renderer::set(Shader& s, const char* n, Vec3 v) {
    const Vector3 f = f3(v);
    const int loc = GetShaderLocation(s, n);
    if (loc >= 0) SetShaderValue(s, loc, &f, SHADER_UNIFORM_VEC3);
}
void Renderer::set(Shader& s, const char* n, Vector2 v) {
    const int loc = GetShaderLocation(s, n);
    if (loc >= 0) SetShaderValue(s, loc, &v, SHADER_UNIFORM_VEC2);
}

Renderer::Target Renderer::makeTarget(int w, int h, int format, bool depth) {
    Target t;
    t.w = std::max(1, w); t.h = std::max(1, h);
    t.fbo = rlLoadFramebuffer();
    rlEnableFramebuffer(t.fbo);
    if (format) {
        t.color = rlLoadTexture(nullptr, t.w, t.h, format, 1);
        rlTextureParameters(t.color, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
        rlTextureParameters(t.color, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
        rlTextureParameters(t.color, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
        rlTextureParameters(t.color, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
        rlFramebufferAttach(t.fbo, t.color, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    }
    if (depth) {
        // Made by hand so that its format matches the multisampled one exactly.
        glGenTextures(1, &t.depth);
        glBindTexture(GL_TEXTURE_2D, t.depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, t.w, t.h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST);
        for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        rlFramebufferAttach(t.fbo, t.depth, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    }
    rlEnableFramebuffer(t.fbo);     // attaching unbinds it
    if (!format) { glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE); }
    if (!rlFramebufferComplete(t.fbo)) TraceLog(LOG_WARNING, "SALVUS: framebuffer %dx%d is incomplete", t.w, t.h);
    rlDisableFramebuffer();
    return t;
}

void Renderer::freeTarget(Target& t) {
    if (t.color) rlUnloadTexture(t.color);
    if (t.depth) rlUnloadTexture(t.depth);
    if (t.fbo) glDeleteFramebuffers(1, &t.fbo);
    t = {};
}

void Renderer::load(float scale, int quality) {
    using namespace assets;
    renderScale = scale;
    sky_ = compile(quad_vs, sky_fs, false, true);
    clouds_ = compile(quad_vs, clouds_fs, false, true);
    cloudsMix_ = compile(quad_vs, clouds_mix_fs, false, false);
    lit_ = compile(lit_vs, lit_fs, false, true);
    plume_ = compile(plume_vs, plume_fs, true, true);
    smoke_ = compile(smoke_vs, smoke_fs, true, true);
    shadow_ = compile(shadow_vs, shadow_fs, false, false);
    rays_ = compile(quad_vs, rays_fs, false, false);
    down_ = compile(quad_vs, down_fs, false, false);
    up_ = compile(quad_vs, up_fs, false, false);
    final_ = compile(quad_vs, final_fs, false, false);
    fxaa_ = compile(quad_vs, fxaa_fs, false, false);
    cabin_ = compile(cabin_vs, cabin_fs, false, true);
    ao_ = compile(quad_vs, ao_fs, false, false);
    smokeShadow_ = LoadShaderFromMemory(nullptr, smoke_shadow_fs.text().c_str());

    world_ = compile(quad_vs, world_fs, false, true, true);
    litWorld_ = compile(lit_vs, lit_fs, false, true, true);
    plumeWorld_ = compile(plume_vs, plume_fs, true, true, true);
    smokeWorld_ = compile(smoke_vs, smoke_fs, true, true, true);
    loadWorlds();

    lit_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(lit_, "matModel");
    lit_.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(lit_, "uDecal");
    plume_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(plume_, "matModel");
    cabin_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(cabin_, "matModel");
    litWorld_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(litWorld_, "matModel");
    litWorld_.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(litWorld_, "uDecal");
    plumeWorld_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(plumeWorld_, "matModel");
    litEarth_ = lit_; plumeEarth_ = plume_; smokeEarth_ = smoke_;
    cabinMat_ = LoadMaterialDefault(); cabinMat_.shader = cabin_;
    litMat_ = LoadMaterialDefault(); litMat_.shader = lit_;
    shadowMat_ = LoadMaterialDefault(); shadowMat_.shader = shadow_;
    plumeMat_ = LoadMaterialDefault(); plumeMat_.shader = plume_;

    keyMap_ = makeTarget(1024, 1024, 0, true);
    noise_ = makeNoise();
    smokeMap_ = makeTarget(512, 512, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    MeshBuilder b;
    b.box({0.5, 0.5, 0.5}, {0.5, 0.5, 0.5}, {});
    cube_ = b.upload();
    setQuality(quality);
}

void Renderer::borrow(const Renderer& main, int quality) {
    *this = main;
    output = 0;
    renderScale = 1;
    bars = 0;
    for (Target* t : {&solid_, &shadowMap_, &shadowWide_, &mirror_, &cloud_, &ray_, &ldr_, &sum_, &bloom_[0], &bloom_[1], &bloom_[2], &bloom_[3], &bloom_[4], &bloom_[5]}) *t = {};
    openFbo_ = multiFbo_ = multiColor_ = multiDepth_ = 0;
    builtScale_ = 0;
    setQuality(quality);
}

// All maps in one array texture, one layer per World. Venus has none: it is all cloud.
void Renderer::loadWorlds() {
    const std::pair<int, const assets::Blob*> maps[] = {{0, &assets::sun_jpg}, {1, &assets::mercury_jpg}, {3, &assets::earth_jpg}, {4, &assets::moon_jpg},
        {5, &assets::mars_jpg}, {6, &assets::jupiter_jpg}, {7, &assets::saturn_jpg}, {8, &assets::uranus_jpg}, {9, &assets::neptune_jpg}};
    glGenTextures(1, &maps_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, maps_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGB8, 2048, 1024, 10, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    for (const auto& [layer, blob] : maps) {
        Image img = LoadImageFromMemory(".jpg", blob->data, blob->size);
        if (!img.data) { TraceLog(LOG_WARNING, "SALVUS: a planet map did not load"); continue; }
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        if (img.width != 2048) ImageResize(&img, 2048, 1024);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, 2048, 1024, 1, GL_RGB, GL_UNSIGNED_BYTE, img.data);
        UnloadImage(img);
    }
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

// What every shader needs to know about the world we are at
void Renderer::setWorld(Shader& s, const Planetscape& w) {
    set(s, "uWorldR", float(w.radius));
    set(s, "uBetaR", w.betaR);
    set(s, "uBetaO", w.betaO);
    set(s, "uBetaM", float(w.betaM));
    set(s, "uDustTint", w.dustTint);
    set(s, "uAmbient", w.ambient);
    set(s, "uGroundTint", w.ground);
    set(s, "uAirH", float(w.airHeight));
    set(s, "uAirTop", float(w.airTop));
}

void Renderer::setQuality(int q) {
    quality_ = int(clamp(q, 0, int(std::size(kQualities)) - 1));
    width_ = 0;                // rebuild everything sized by it
    freeTarget(shadowMap_); freeTarget(shadowWide_);
    shadowMap_ = makeTarget(kQualities[quality_].shadowSize, kQualities[quality_].shadowSize, 0, true);
    shadowWide_ = makeTarget(kQualities[quality_].shadowSize, kQualities[quality_].shadowSize, 0, true);
    wideSun_ = {};
}

void Renderer::resize(int w, int h) {
    if (w == width_ && h == height_ && renderScale == builtScale_) return;
    width_ = w; height_ = h; builtScale_ = renderScale;
    for (Target* t : {&solid_, &ldr_, &sum_, &mirror_, &cloud_, &ray_}) freeTarget(*t);
    for (Target& t : bloom_) freeTarget(t);
    if (openFbo_) glDeleteFramebuffers(1, &openFbo_);
    if (multiFbo_) { glDeleteFramebuffers(1, &multiFbo_); glDeleteRenderbuffers(1, &multiColor_); glDeleteRenderbuffers(1, &multiDepth_); }
    openFbo_ = multiFbo_ = 0;

    const int sw = std::max(16, int(w * renderScale)), sh = std::max(16, int(h * renderScale));
    solid_ = makeTarget(sw, sh, kHdr, true);
    openFbo_ = rlLoadFramebuffer();
    rlEnableFramebuffer(openFbo_);
    rlFramebufferAttach(openFbo_, solid_.color, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    rlDisableFramebuffer();
    ldr_ = makeTarget(sw, sh, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    sum_ = makeTarget(sw, sh, kHdr, false);
    cloud_ = makeTarget((sw + 1) / 2, (sh + 1) / 2, kHdr, false);
    mirror_ = makeTarget(sw / 2, sh / 2, kHdr, true);
    ray_ = makeTarget(sw / 4, sh / 4, kHdr, false);
    for (int i = 0; i < 6; ++i) bloom_[i] = makeTarget(sw >> (i + 1), sh >> (i + 1), kHdr, false);

    GLint most = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
    samples_ = std::min<int>(kQualities[quality_].samples, most);
    if (samples_ > 1) {
        glGenRenderbuffers(1, &multiColor_);
        glBindRenderbuffer(GL_RENDERBUFFER, multiColor_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, GL_RGBA16F, sw, sh);
        glGenRenderbuffers(1, &multiDepth_);
        glBindRenderbuffer(GL_RENDERBUFFER, multiDepth_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, GL_DEPTH_COMPONENT32F, sw, sh);
        glGenFramebuffers(1, &multiFbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, multiFbo_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, multiColor_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, multiDepth_);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            TraceLog(LOG_WARNING, "SALVUS: no multisampling on this graphics card");
            glDeleteFramebuffers(1, &multiFbo_); glDeleteRenderbuffers(1, &multiColor_); glDeleteRenderbuffers(1, &multiDepth_);
            multiFbo_ = 0;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

void Renderer::bindTexture(int unit, unsigned int id) {
    rlActiveTextureSlot(unit);
    if (id) rlEnableTexture(id); else rlDisableTexture();
    rlActiveTextureSlot(0);
}

void Renderer::bindScene(Shader& s, const Frame& f, const Lens& lens) {
    const double radius = f.world.on ? f.world.radius : kEarth;
    const Vec3 centre = lens.pos + Vec3{0, radius, 0};
    const double h = length(centre) - radius;
    if (f.world.on) setWorld(s, f.world);
    if (s.id == lit_.id) {
        const Indoors& h = f.hall;
        const Vector4 state{h.on ? 1.0f : 0.0f, float(h.height), float(h.lampGap), h.plain ? 1.0f : 0.0f}, box{float(h.x0), float(h.x1), float(h.z0), float(h.z1)};
        SetShaderValue(s, GetShaderLocation(s, "uHall"), &state, SHADER_UNIFORM_VEC4);
        SetShaderValue(s, GetShaderLocation(s, "uHallBox"), &box, SHADER_UNIFORM_VEC4);
        set(s, "uHallAt", h.at);
        set(s, "uDoor", Vec3{h.doorA, h.doorB, h.doorH});
        set(s, "uKeyDir", kHallLight);
    }
    set(s, "uCamUp", normalize(centre));
    set(s, "uCamH", float(h >= 0 ? std::max(0.3, h) : h));   // below ground only for the reflection
    set(s, "uCamPos", lens.pos);
    set(s, "uForward", lens.fwd);
    set(s, "uSun", f.sun);
    set(s, "uTime", float(std::fmod(f.time, 3600.0)));
    set(s, "uFire", f.fireColor);
    set(s, "uFirePos", f.firePos - lens.pos);
    set(s, "uFlood", float(f.flood));
    set(s, "uFloodAt", f.base);
    set(s, "uShadowOn", f.nearBase ? 2.0f : 1.0f);
    // The matrices were made around the real camera
    const Vec3 shift = lens.pos - f.view.pos;
    const Matrix move = MatrixTranslate(float(shift.x), float(shift.y), float(shift.z));
    set(s, "uShadowMat", MatrixMultiply(move, shadowMatrix_));
    set(s, "uShadowWide", MatrixMultiply(move, wideMatrix_));
    set(s, "uSmokeMat", MatrixMultiply(move, smokeMatrix_));
    set(s, "uRight", lens.right * (lens.tanHalf * lens.aspect));
    set(s, "uUpv", lens.up * lens.tanHalf);
}

void Renderer::use(const Lens& lens) {
    rlSetMatrixProjection(lens.proj);
    rlSetMatrixModelview(lens.view);
}

void Renderer::quad(Shader& s, unsigned int texture, const Target* out, int w, int h) {
    if (out) { rlEnableFramebuffer(out->fbo); rlViewport(0, 0, out->w, out->h); }
    else if (w) { rlEnableFramebuffer(output); rlViewport(0, 0, w, h); }
    rlEnableShader(s.id);
    if (texture) {
        const int unit = 0;
        rlActiveTextureSlot(0);
        rlEnableTexture(texture);
        rlSetUniform(GetShaderLocation(s, "texture0"), &unit, SHADER_UNIFORM_INT, 1);
    }
    rlLoadDrawQuad();
    rlDisableTexture();
    rlDisableShader();
}

void Renderer::drawItems(const Frame& f, const Lens& lens, Shader& s, bool shadow, bool plasma, bool fixedOnly) {
    Material& mat = shadow ? shadowMat_ : litMat_;
    mat.shader = s;
    if (!shadow) mat.maps[MATERIAL_MAP_NORMAL].texture = decal_;
    for (const DrawItem& d : f.items) {
        if (shadow && !d.castsShadow) continue;
        if (fixedOnly && !d.fixed) continue;
        if (shadow && !fixedOnly && f.hall.on && d.fixed) continue;
        if (plasma && d.plasma <= 0.01) continue;
        if (!shadow) {
            set(s, "uFixed", d.fixed ? 1.0f : 0.0f);
            set(s, "uSoot", float(d.soot));
            set(s, "uHeat", float(d.heat));
            set(s, "uFrost", float(d.frost));
            const float over[4] = {float(d.tint.x), float(d.tint.y), float(d.tint.z), float(d.tinted)};
            SetShaderValue(s, GetShaderLocation(s, "uTint"), over, SHADER_UNIFORM_VEC4);
            set(s, "uThrottle", float(d.throttle));
            set(s, "uLamp", float(d.lamp));
            set(s, "uPlasma", plasma ? float(d.plasma) : 0.0f);
            set(s, "uInflate", plasma ? 0.06f : 0.0f);
            const int n = std::min<int>(6, int(d.scars.size()));
            set(s, "uScarCount", n);
            const int g = std::min<int>(4, int(d.gaps.size()));
            set(s, "uGapCount", g);
            if (g) SetShaderValueV(s, GetShaderLocation(s, "uGaps"), d.gaps.data(), SHADER_UNIFORM_VEC4, g);
            if (n) SetShaderValueV(s, GetShaderLocation(s, "uScars"), d.scars.data(), SHADER_UNIFORM_VEC4, n);
        }
        DrawMesh(*d.mesh, mat, place(d.pos - lens.pos, d.rot, d.scale));
    }
}

void Renderer::drawInside(const Frame& f, const Lens& lens, bool shadow, bool glass) {
    const Interior& in = f.inside;
    if (!shadow) {
        bindScene(cabin_, f, lens);
        // Camera-relative ground axes to room axes, and on to the lamps' shadow map
        const Vec3 x = in.rot.unrotate({1, 0, 0}), y = in.rot.unrotate({0, 1, 0}), z = in.rot.unrotate({0, 0, 1}), t = in.rot.unrotate(lens.pos - in.pos);
        Matrix m{};
        m.m0 = float(x.x); m.m1 = float(x.y); m.m2 = float(x.z);
        m.m4 = float(y.x); m.m5 = float(y.y); m.m6 = float(y.z);
        m.m8 = float(z.x); m.m9 = float(z.y); m.m10 = float(z.z);
        m.m12 = float(t.x); m.m13 = float(t.y); m.m14 = float(t.z);
        m.m15 = 1;
        set(cabin_, "uToRoom", m);
        set(cabin_, "uKeyMat", keyMatrix_);
        set(cabin_, "uExposure", float(exposure_));
        set(cabin_, "uAlarm", float(in.alarm));
        set(cabin_, "uLamps", float(in.lamps));
        set(cabin_, "uPlasma", float(in.plasma));
        set(cabin_, "uGlass", glass ? 1.0f : 0.0f);
        Vector3 at[5], right[5], up[5], light[5];
        for (int i = 0; i < 5; ++i) { const Interior::Screen& s = in.screen[i]; at[i] = f3(s.at); right[i] = f3(s.right); up[i] = f3(s.up); light[i] = f3(s.light); }
        const std::pair<const char*, const Vector3*> lists[] = {{"uScreenAt", at}, {"uScreenX", right}, {"uScreenY", up}, {"uScreenLight", light}};
        for (const auto& [name, v] : lists) SetShaderValueV(cabin_, GetShaderLocation(cabin_, name), v, SHADER_UNIFORM_VEC3, 5);
    }
    for (const Interior::Item& d : glass ? in.glass : in.items) {
        if (shadow && !d.castsShadow) continue;
        if (!shadow) {
            set(cabin_, "uGlow", d.glow);
        }
        DrawMesh(*d.mesh, shadow ? shadowMat_ : cabinMat_, place(in.pos - lens.pos + in.rot.rotate(d.pos), in.rot * d.rot, {1, d.stretch, 1}));
    }
}

void Renderer::shadowPass(const Frame& f, const Target& map, const Matrix& view, const Matrix& proj, bool fixedOnly) {
    rlEnableFramebuffer(map.fbo);
    rlViewport(0, 0, map.w, map.h);
    glClear(GL_DEPTH_BUFFER_BIT);
    rlSetMatrixProjection(proj);
    rlSetMatrixModelview(view);
    Lens lens;
    lens.pos = f.view.pos;
    if (f.inside.on && !fixedOnly) drawInside(f, lens, true, false);    // walls and crew are all that can shade the room
    else drawItems(f, lens, shadow_, true, false, fixedOnly);
}

// Smoke shades itself: walk the puffs from the sunny side to the dark side, adding up how
// much smoke each patch of sunlight has already been through.
void Renderer::lightPuffs(Frame& f) {
    if (f.puffs.empty()) return;
    const Vec3 e1 = anyPerpendicular(f.sun), e2 = cross(f.sun, e1);
    std::vector<std::pair<double, int>> order;
    order.reserve(f.puffs.size());
    std::vector<double> sizes;
    for (size_t i = 0; i < f.puffs.size(); ++i) {
        if (dot(f.puffs[i].streak, f.puffs[i].streak) > 0) continue;
        order.push_back({-dot(f.puffs[i].pos - f.view.pos, f.sun), int(i)});
        sizes.push_back(f.puffs[i].size);
    }
    if (order.empty()) return;
    std::sort(order.begin(), order.end());
    std::nth_element(sizes.begin(), sizes.begin() + long(sizes.size() / 2), sizes.end());
    const double cell = std::max(0.4, sizes[sizes.size() / 2] * 0.45);
    constexpr int kGrid = 256;                 // wraps round; far-apart puffs rarely share a cell
    static std::vector<float> grid;
    grid.assign(kGrid * kGrid, 0.0f);
    for (const auto& [depth, i] : order) {
        Puff& p = f.puffs[size_t(i)];
        const Vec3 at = p.pos - f.view.pos;
        const double u = dot(at, e1) / cell, v = dot(at, e2) / cell, r = std::max(0.7, p.size * 0.62 / cell);
        const int reach = std::min(6, int(std::ceil(r)));
        const double stride = std::max(1.0, r / reach);
        double tau = 0, total = 0;
        for (int y = -reach; y <= reach; ++y) for (int x = -reach; x <= reach; ++x) {
            const double w = 1 - (x * x + y * y) * stride * stride / (r * r + 0.5);
            if (w <= 0) continue;
            float& g = grid[size_t((int(std::floor(v + y * stride)) & (kGrid - 1)) * kGrid + (int(std::floor(u + x * stride)) & (kGrid - 1)))];
            tau += g * w; total += w;
            g += float(p.alpha * 0.85 * w * std::min(1.0, p.size * p.size / (cell * cell)));
        }
        p.light = float(std::exp(-0.62 * tau / std::max(total, 1e-6)));
    }
}

void Renderer::drawPuffs(const Frame& f, const Lens& lens, bool useDepth) {
    if (f.puffs.empty()) return;
    std::vector<std::pair<float, int>> order;
    order.reserve(f.puffs.size());
    for (size_t i = 0; i < f.puffs.size(); ++i) {
        const double z = dot(f.puffs[i].pos - lens.pos, lens.fwd);
        if (z > -f.puffs[i].size) order.push_back({float(z), int(i)});
    }
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first > b.first; });
    bindScene(smoke_, f, lens);
    set(smoke_, "uCamRight", lens.right);
    set(smoke_, "uCamTop", lens.up);
    set(smoke_, "uUseDepth", useDepth ? 1.0f : 0.0f);
    BeginShaderMode(smoke_);
    for (const auto& [z, i] : order) {
        const Puff& p = f.puffs[size_t(i)];
        rlCheckRenderBatchLimit(4);
        const Vec3 c = p.pos - lens.pos;
        Vec3 x, y;
        float seed = p.seed;
        const bool spark = dot(p.streak, p.streak) > 0;
        if (spark) {
            y = p.streak;
            x = normalize(cross(y, c)) * std::max(double(p.size), length(c) * lens.tanHalf * 0.0022);
            seed = 2000;
        } else {
            const float turn = p.seed * 6.2832f;   // also turns slowly, since the seed drifts
            x = (lens.right * std::cos(turn) + lens.up * std::sin(turn)) * p.size;
            y = (lens.up * std::cos(turn) - lens.right * std::sin(turn)) * p.size;
        }
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        auto byte = [](double v) { return (unsigned char)(clamp(v, 0, 1) * 255 + 0.5); };
        rlColor4ub(byte(p.shade), byte(p.light), byte(p.clean), byte(p.alpha));
        rlNormal3f(p.heat, seed, p.size);
        const Vec3 v[4] = {c - x - y, c + x - y, c + x + y, c - x + y};
        const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int k = 0; k < 4; ++k) { rlTexCoord2f(uv[k][0], uv[k][1]); rlVertex3f(float(v[k].x), float(v[k].y), float(v[k].z)); }
        rlEnd();
    }
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    EndShaderMode();
    rlSetBlendMode(RL_BLEND_ALPHA_PREMULTIPLY);
}

void Renderer::drawPlumes(const Frame& f, const Lens& lens, bool useDepth) {
    for (const PlumeItem& p : f.plumes) {
        double reach = 0;
        for (const Vector4& j : p.jets) reach = std::max(reach, std::hypot(double(j.x), double(j.z)));
        const double wide = reach + p.size * 6 + p.length * (0.10 + 0.75 * p.spread);
        bindScene(plume_, f, lens);
        set(plume_, "uBoxMin", Vec3{-wide, -p.length, -wide});
        set(plume_, "uBoxMax", Vec3{wide, 0.4, wide});
        set(plume_, "uEye", p.rot.unrotate(lens.pos - p.pos));
        set(plume_, "uSpread", float(p.spread));
        set(plume_, "uLength", float(p.length));
        set(plume_, "uSize", float(p.size));
        set(plume_, "uReach", float(reach));
        set(plume_, "uGround", float(p.ground));
        set(plume_, "uColor", p.color);
        set(plume_, "uUseDepth", useDepth ? 1.0f : 0.0f);
        const int n = std::min<int>(9, int(p.jets.size()));
        set(plume_, "uJetCount", n);
        SetShaderValueV(plume_, GetShaderLocation(plume_, "uJets"), p.jets.data(), SHADER_UNIFORM_VEC4, n);
        // Draw only the far side of the box, so it still works with the camera inside it.
        const bool flipped = dot(cross(lens.right, lens.up), lens.fwd) > 0;
        rlEnableBackfaceCulling();
        rlSetCullFace(flipped ? RL_CULL_FACE_BACK : RL_CULL_FACE_FRONT);
        plumeMat_.shader = plume_;
        DrawMesh(cube_, plumeMat_, place(p.pos - lens.pos, p.rot, {1, 1, 1}));
        rlSetCullFace(RL_CULL_FACE_BACK);
        rlDisableBackfaceCulling();
    }
}

void Renderer::draw(const Frame& input, int width, int height, int slice, int slices) {
    Frame f = input;
    const Quality& q = kQualities[quality_];
    lit_ = f.world.on ? litWorld_ : litEarth_;
    plume_ = f.world.on ? plumeWorld_ : plumeEarth_;
    smoke_ = f.world.on ? smokeWorld_ : smokeEarth_;
    rlDrawRenderBatchActive();
    resize(width, height);
    const Matrix oldProj = rlGetMatrixProjection(), oldView = rlGetMatrixModelview();
    rlDisableColorBlend();
    rlDisableBackfaceCulling();
    rlEnableDepthTest();
    rlEnableDepthMask();
    bindTexture(kDepth, 0);
    bindTexture(kMirror, 0);
    bindTexture(kNoise, noise_);

    // The camera, and its reflection in the water
    Lens lens;
    lens.pos = f.view.pos;
    lens.fwd = normalize(f.view.forward);
    lens.right = normalize(cross(lens.fwd, f.view.up));
    lens.up = cross(lens.right, lens.fwd);
    lens.tanHalf = std::tan(f.view.fov * kDeg / 2);
    lens.aspect = double(width) / height;
    auto finish = [&](Lens& l) {
        l.proj = openProjection(f.view.fov * kDeg, l.aspect, f.inside.on ? 0.03 : 0.15);
        const Vector3 r = f3(l.right), u = f3(l.up), b = f3(-l.fwd);
        l.view = {r.x, r.y, r.z, 0, u.x, u.y, u.z, 0, b.x, b.y, b.z, 0, 0, 0, 0, 1};
    };
    finish(lens);
    Lens under = lens;
    for (Vec3* v : {&under.pos, &under.fwd, &under.right, &under.up}) v->y = -v->y;
    finish(under);

    // How bright the picture will be
    const double radius = f.world.on ? f.world.radius : kEarth;
    const double camAlt = length(f.view.pos + Vec3{0, radius, 0}) - radius;
    const double sunHeight = dot(f.sun, normalize(f.view.pos + Vec3{0, radius, 0}));
    const double away = length(f.firePos - f.view.pos);
    const double fire = 1.1 * (f.fireColor.x + f.fireColor.y) / (away * away * 0.25 + 40000) * (1 - smoothstep(-0.02, 0.2, sunHeight));
    exposure_ = exposureFor(std::max(0.0, camAlt), sunHeight, f.inside.on ? 0 : fire) * exposureBias;
    if (f.world.on) exposure_ = f.world.exposure * exposureBias;
    if (f.hall.on) exposure_ = exposureFor(0, 0.6, 0) * exposureBias * (f.hall.plain ? 1.0 : 1.12);      // the eye gets used to the lamps, whatever time it is

    // Shadows, seen from the sun: a sharp map around the subject and a wide one of the base
    auto sunView = [&](const Vec3& centre, double r, Matrix& view, Matrix& proj, bool lamps = false) {
        const Vec3 c = centre - f.view.pos, from = lamps ? kHallLight : f.sun;
        view = MatrixLookAt(f3(c + from * (r * 3)), f3(c), f3(anyPerpendicular(from)));
        proj = MatrixOrtho(-r, r, -r, r, 1.0, r * 6);
        return MatrixMultiply(view, proj);
    };
    Matrix view, proj;
    shadowMatrix_ = sunView(f.shadowCentre, f.shadowRadius, view, proj, f.hall.on);      // indoors the lamps make the shadows
    shadowPass(f, shadowMap_, view, proj, false);
    if (f.nearBase) {
        wideMatrix_ = sunView(f.base + Vec3{-60, 0, 60}, 760, view, proj);
        if (length(wideSun_ - f.sun) > 0.0008 || length(wideAt_ - f.base) > 1) {
            wideAt_ = f.base;
            shadowPass(f, shadowWide_, view, proj, true);
            wideSun_ = f.sun;
        }
    }
    if (f.inside.on) {         // the ceiling lamps shine from over the console down on the seats
        const Vec3 c = f.inside.pos + f.inside.rot.rotate({0, 0.2, -0.4}) - f.view.pos, from = f.inside.rot.rotate(normalize(Vec3{0.12, 1.0, -0.55}));
        view = MatrixLookAt(f3(c + from * 1.45), f3(c), f3(f.inside.rot.rotate({1, 0, 0})));
        proj = MatrixOrtho(-1.75, 1.75, -1.75, 1.75, 0.15, 3.6);
        keyMatrix_ = MatrixMultiply(view, proj);
        shadowPass(f, keyMap_, view, proj, false);
    }
    bindTexture(kKeyShadow, f.inside.on ? keyMap_.depth : 0);
    bindTexture(kScreens, f.inside.on ? f.inside.screens : 0);
    bindTexture(kShadow, shadowMap_.depth);
    bindTexture(kShadowWide, shadowWide_.depth);

    lightPuffs(f);
    {   // Smoke shadow: sunlight multiplied down puff by puff
        smokeMatrix_ = sunView({f.shadowCentre.x, 0, f.shadowCentre.z}, 420, view, proj);
        rlEnableFramebuffer(smokeMap_.fbo);
        rlViewport(0, 0, smokeMap_.w, smokeMap_.h);
        rlClearColor(255, 255, 255, 255);
        glClear(GL_COLOR_BUFFER_BIT);
        const double low = camAlt;
        if (!f.puffs.empty() && low < 8000 && f.sun.y > 0.01) {
            rlDisableDepthTest();
            rlEnableColorBlend();
            rlSetBlendFactors(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA, GL_FUNC_ADD);
            rlSetBlendMode(RL_BLEND_CUSTOM);
            rlSetMatrixProjection(proj);
            rlSetMatrixModelview(view);
            const Vec3 e1 = anyPerpendicular(f.sun), e2 = cross(f.sun, e1);
            BeginShaderMode(smokeShadow_);
            for (const Puff& p : f.puffs) {
                if (p.size < 1.5 || dot(p.streak, p.streak) > 0) continue;
                rlCheckRenderBatchLimit(4);
                const Vec3 c = p.pos - f.view.pos, x = e1 * p.size, y = e2 * p.size;
                rlSetTexture(rlGetTextureIdDefault());
                rlBegin(RL_QUADS);
                rlColor4ub(0, 0, 0, (unsigned char)(clamp(p.alpha * 0.45, 0, 1) * 255));
                const Vec3 v[4] = {c - x - y, c + x - y, c + x + y, c - x + y};
                const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
                for (int k = 0; k < 4; ++k) { rlTexCoord2f(uv[k][0], uv[k][1]); rlVertex3f(float(v[k].x), float(v[k].y), float(v[k].z)); }
                rlEnd();
            }
            rlSetTexture(0);
            rlDrawRenderBatchActive();
            EndShaderMode();
            rlDisableColorBlend();
            rlEnableDepthTest();
        }
        bindTexture(kSmoke, smokeMap_.color);
    }

    auto startBlend = [] {
        rlEnableColorBlend();
        rlSetBlendMode(RL_BLEND_ALPHA_PREMULTIPLY);
        rlDisableDepthMask();
        rlDisableDepthTest();
    };
    auto stopBlend = [] {
        rlDrawRenderBatchActive();
        rlDisableColorBlend();
        rlEnableDepthMask();
        rlEnableDepthTest();
    };

    // What the water sees
    const bool mirror = q.mirror && f.nearBase && lens.pos.y < 700;
    if (mirror) {
        rlEnableFramebuffer(mirror_.fbo);
        rlViewport(0, 0, mirror_.w, mirror_.h);
        rlClearColor(0, 0, 0, 0);
        rlClearScreenBuffers();
        use(under);
        bindScene(lit_, f, under);
        set(lit_, "uWind", f.wind);
        drawItems(f, under, lit_, false, false);
        startBlend();
        drawPuffs(f, under, false);
        use(under);
        drawPlumes(f, under, false);
        stopBlend();
        bindTexture(kMirror, mirror_.color);
    }

    // Solid things, then planet and sky behind them. The camera sits at the origin so
    // floats stay precise anywhere.
    rlEnableFramebuffer(multiFbo_ ? multiFbo_ : solid_.fbo);
    rlViewport(0, 0, solid_.w, solid_.h);
    rlClearColor(0, 0, 0, 255);
    rlClearScreenBuffers();
    use(lens);
    bindScene(lit_, f, lens);
    set(lit_, "uWind", f.wind);
    drawItems(f, lens, lit_, false, false);
    if (f.inside.on) drawInside(f, lens, false, false);
    Shader& sky = f.world.on ? world_ : sky_;
    bindScene(sky, f, lens);
    if (f.world.on) {
        const Planetscape& w = f.world;
        auto turn = [&](const char* n, const Quat& q, int i = -1) {      // rows are its axes: takes ours to its own
            const Vec3 x = q.rotate({1, 0, 0}), y = q.rotate({0, 1, 0}), z = q.rotate({0, 0, 1});
            const float m[9] = {float(x.x), float(y.x), float(z.x), float(x.y), float(y.y), float(z.y), float(x.z), float(y.z), float(z.z)};
            const std::string full = i < 0 ? n : std::string(n) + "[" + std::to_string(i) + "]";
            const int loc = GetShaderLocation(world_, full.c_str());
            if (loc >= 0) { rlEnableShader(world_.id); glUniformMatrix3fv(loc, 1, GL_FALSE, m); }
        };
        set(world_, "uKind", w.kind);
        turn("uGlobe", w.axes);
        turn("uToSky", w.fromSky);
        set(world_, "uTerrainOn", w.terrain ? 1.0f : 0.0f);
        set(world_, "uTop", float(w.top));
        set(world_, "uLow", float(w.low));
        set(world_, "uFocus", Vector2{float(w.focus.x), float(w.focus.z)});
        set(world_, "uTracksAt", Vector2{float(w.tracksAt.x), float(w.tracksAt.z)});
        set(world_, "uShip", w.ship);
        const int n = std::min<int>(10, int(w.globes.size()));
        set(world_, "uBodies", n);
        for (int i = 0; i < n; ++i) {
            const Planetscape::Globe& g = w.globes[size_t(i)];
            const Vec3 at = g.middle - lens.pos;
            const std::string k = "[" + std::to_string(i) + "]";
            const Vector4 v{float(at.x), float(at.y), float(at.z), float(g.radius)};
            SetShaderValue(world_, GetShaderLocation(world_, ("uBody" + k).c_str()), &v, SHADER_UNIFORM_VEC4);
            set(world_, ("uBodyKind" + k).c_str(), g.kind);
            turn("uBodyAxes", g.axes, i);
        }
        bindTexture(kMirror, w.terrain);
        bindTexture(kKeyShadow, w.tracks);
        glActiveTexture(GL_TEXTURE0 + kScreens);
        glBindTexture(GL_TEXTURE_2D_ARRAY, maps_);
        glActiveTexture(GL_TEXTURE0);
    }
    set(sky, "uPixel", float(2 * lens.tanHalf / solid_.h));
    set(sky, "uScreen", Vector2{float(solid_.w), float(solid_.h)});
    set(sky, "uClear", f.inside.on ? float(std::log2(1.0 + 4.0) / 26.575425) : 0.0f);
    set(sky, "uMirrorOn", mirror ? 1.0f : 0.0f);
    glDepthFunc(GL_LEQUAL);
    if (!f.hall.plain) quad(sky, 0, nullptr, 0, 0);
    if (f.world.on) {
        glActiveTexture(GL_TEXTURE0 + kScreens);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    if (multiFbo_) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, multiFbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, solid_.fbo);
        glBlitFramebuffer(0, 0, solid_.w, solid_.h, 0, 0, solid_.w, solid_.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBlitFramebuffer(0, 0, solid_.w, solid_.h, 0, 0, solid_.w, solid_.h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
    rlEnableFramebuffer(openFbo_);
    bindTexture(kDepth, solid_.depth);
    Target open = solid_;
    open.fbo = openFbo_;

    if (f.inside.on) {         // darker corners in the cabin
        rlDisableDepthTest();
        rlEnableColorBlend();
        rlSetBlendFactors(GL_ZERO, GL_SRC_COLOR, GL_FUNC_ADD);
        rlSetBlendMode(RL_BLEND_CUSTOM);
        set(ao_, "uTan", Vector2{float(lens.tanHalf * lens.aspect), float(lens.tanHalf)});
        quad(ao_, 0, &open, 0, 0);
        rlDisableColorBlend();
    }

    // Clouds
    if (camAlt < 34000 && !f.world.on && !f.hall.plain) {
        rlDisableDepthTest();
        bindScene(clouds_, f, lens);
        set(clouds_, "uSteps", q.cloudSteps);
        quad(clouds_, 0, &cloud_, 0, 0);
        startBlend();
        quad(cloudsMix_, cloud_.color, &open, 0, 0);
    }
    startBlend();
    rlEnableFramebuffer(openFbo_);
    rlViewport(0, 0, open.w, open.h);
    use(lens);
    bindScene(lit_, f, lens);
    drawItems(f, lens, lit_, false, true);
    drawPuffs(f, lens, true);
    use(lens);
    drawPlumes(f, lens, true);
    if (f.inside.on) {         // visors and window panes, in front of everything else
        rlDrawRenderBatchActive();
        use(lens);
        drawInside(f, lens, false, true);
    }
    stopBlend();
    rlDisableDepthTest();

    // Bloom
    for (int i = 0; i < 6; ++i) {
        const Target& in = i ? bloom_[i - 1] : solid_;
        set(down_, "uTexel", Vector2{1.0f / in.w, 1.0f / in.h});
        set(down_, "uThreshold", i ? 0.0f : 2.2f);
        quad(down_, in.color, &bloom_[i], 0, 0);
    }
    // Sun shafts, if the sun is in or near the picture
    const double ahead = dot(f.sun, lens.fwd);
    const Vector2 sunAt{float(0.5 + 0.5 * dot(f.sun, lens.right) / (std::max(ahead, 0.01) * lens.tanHalf * lens.aspect)),
                        float(0.5 + 0.5 * dot(f.sun, lens.up) / (std::max(ahead, 0.01) * lens.tanHalf))};
    const double off = std::max(std::abs(sunAt.x - 0.5), std::abs(sunAt.y - 0.5));
    const double rayPower = q.rays && ahead > 0.05 ? 1 - smoothstep(0.5, 1.0, off) : 0;
    if (rayPower > 0) {
        set(rays_, "uSunAt", sunAt);
        set(rays_, "uAspect", float(lens.aspect));
        quad(rays_, bloom_[1].color, &ray_, 0, 0);
    }
    rlEnableColorBlend();
    rlSetBlendMode(RL_BLEND_ADD_COLORS);
    for (int i = 5; i > 0; --i) {
        set(up_, "uTexel", Vector2{1.0f / bloom_[i].w, 1.0f / bloom_[i].h});
        quad(up_, bloom_[i].color, &bloom_[i - 1], 0, 0);
    }
    rlDrawRenderBatchActive();
    rlDisableColorBlend();

    // Film
    set(final_, "uExposure", float(exposure_));
    set(final_, "uTime", float(std::fmod(f.time, 100.0)));
    set(final_, "uFlash", float(f.flash));
    set(final_, "uRayPower", float(rayPower * 0.55));
    set(final_, "uBars", float(bars));
    set(final_, "uShare", 1.0f / float(slices));
    bindTexture(kBloom, bloom_[0].color);
    bindTexture(kRays, ray_.color);
    const Target* graded = &ldr_;
    if (slices > 1) {          // average the slices
        graded = &sum_;
        rlEnableFramebuffer(sum_.fbo);
        if (slice == 0) { rlClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
        rlEnableColorBlend();
        rlSetBlendMode(RL_BLEND_ADD_COLORS);
    }
    quad(final_, solid_.color, graded, 0, 0);
    rlDisableColorBlend();
    set(fxaa_, "uTexel", Vector2{1.0f / ldr_.w, 1.0f / ldr_.h});
    set(fxaa_, "uPlain", f.inside.on && samples_ > 1 ? 1.0f : 0.0f);
    if (slice == slices - 1) quad(fxaa_, graded->color, nullptr, width, height);

    // Hand the state back for 2D drawing
    rlDisableFramebuffer();
    for (int unit : {int(kRays), int(kBloom), int(kDepth), int(kMirror), int(kNoise), int(kShadow), int(kShadowWide), int(kSmoke), int(kScreens), int(kKeyShadow)}) bindTexture(unit, 0);
    rlViewport(0, 0, width, height);
    rlEnableColorBlend();
    rlSetBlendMode(RL_BLEND_ALPHA);
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    rlSetMatrixProjection(oldProj);
    rlSetMatrixModelview(oldView);
}

}  // namespace salvus
