#include "renderer.hpp"

#include <algorithm>
#include <string>
#include "assets.hpp"
#include "models.hpp"
#include "raymath.h"
#include "rlgl.h"

namespace salvus {
namespace {

constexpr int kShadowSize = 2048;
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

Shader compile(const assets::Blob* vs, const assets::Blob& fs, bool common) {
    const std::string v = vs->text();
    const std::string f = common ? "#version 330\n" + assets::common_glsl.text() + fs.text() : fs.text();
    return LoadShaderFromMemory(v.c_str(), f.c_str());
}

}  // namespace

void Renderer::set(Shader& s, const char* n, float v) {
    const int loc = GetShaderLocation(s, n);
    if (loc >= 0) SetShaderValue(s, loc, &v, SHADER_UNIFORM_FLOAT);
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
        t.depth = rlLoadTextureDepth(t.w, t.h, false);
        rlFramebufferAttach(t.fbo, t.depth, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    }
    if (!format) rlActiveDrawBuffers(0);
    if (!rlFramebufferComplete(t.fbo)) TraceLog(LOG_WARNING, "SALVUS: framebuffer %dx%d is incomplete", t.w, t.h);
    rlDisableFramebuffer();
    return t;
}

void Renderer::freeTarget(Target& t) {
    if (t.color) rlUnloadTexture(t.color);
    if (t.depth) rlUnloadTexture(t.depth);
    if (t.fbo) rlUnloadFramebuffer(t.fbo);
    t = {};
}

void Renderer::load(float scale) {
    using namespace assets;
    renderScale = scale;
    sky_ = compile(&quad_vs, sky_fs, true);
    lit_ = compile(&lit_vs, lit_fs, true);
    plume_ = compile(&plume_vs, plume_fs, true);
    smoke_ = compile(&smoke_vs, smoke_fs, true);
    shadow_ = compile(&shadow_vs, shadow_fs, false);
    down_ = compile(&quad_vs, down_fs, false);
    up_ = compile(&quad_vs, up_fs, false);
    final_ = compile(&quad_vs, final_fs, false);
    fxaa_ = compile(&quad_vs, fxaa_fs, false);

    lit_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(lit_, "matModel");
    lit_.locs[SHADER_LOC_MAP_METALNESS] = GetShaderLocation(lit_, "uShadowMap");
    lit_.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(lit_, "uDecal");
    plume_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(plume_, "matModel");
    litMat_ = LoadMaterialDefault(); litMat_.shader = lit_;
    shadowMat_ = LoadMaterialDefault(); shadowMat_.shader = shadow_;
    plumeMat_ = LoadMaterialDefault(); plumeMat_.shader = plume_;

    shadowMap_ = makeTarget(kShadowSize, kShadowSize, 0, true);
    MeshBuilder b;
    b.box({0.5, 0.5, 0.5}, {0.5, 0.5, 0.5}, {});
    cube_ = b.upload();
}

void Renderer::resize(int w, int h) {
    if (w == width_ && h == height_) return;
    width_ = w; height_ = h;
    freeTarget(scene_); freeTarget(ldr_);
    for (Target& t : bloom_) freeTarget(t);
    const int sw = std::max(16, int(w * renderScale)), sh = std::max(16, int(h * renderScale));
    scene_ = makeTarget(sw, sh, kHdr, true);
    ldr_ = makeTarget(sw, sh, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    for (int i = 0; i < 6; ++i) bloom_[i] = makeTarget(sw >> (i + 1), sh >> (i + 1), kHdr, false);
}

void Renderer::bindScene(Shader& s, const Frame& f) {
    const Vec3 centre = f.view.pos + Vec3{0, 6371000.0, 0};
    set(s, "uCamUp", normalize(centre));
    set(s, "uCamH", float(std::max(0.3, length(centre) - 6371000.0)));
    set(s, "uCamPos", f.view.pos);
    set(s, "uForward", f.view.forward);
    set(s, "uSun", f.sun);
    set(s, "uTime", float(std::fmod(f.time, 3600.0)));
    set(s, "uFire", f.fireColor);
    set(s, "uFirePos", f.firePos - f.view.pos);
    set(s, "uShadowOn", 1.0f);
    const int loc = GetShaderLocation(s, "uShadowMat");
    if (loc >= 0) SetShaderValueMatrix(s, loc, shadowMatrix_);
}

void Renderer::quad(Shader& s, unsigned int texture, const Target* out, int w, int h) {
    if (out) { rlEnableFramebuffer(out->fbo); rlViewport(0, 0, out->w, out->h); }
    else { rlDisableFramebuffer(); rlViewport(0, 0, w, h); }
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

void Renderer::drawItems(const Frame& f, Shader& s, bool shadowPass, bool plasmaPass) {
    Material& mat = shadowPass ? shadowMat_ : litMat_;
    if (!shadowPass) {
        mat.maps[MATERIAL_MAP_METALNESS].texture = {shadowMap_.depth, kShadowSize, kShadowSize, 1, PIXELFORMAT_UNCOMPRESSED_R32};
        mat.maps[MATERIAL_MAP_NORMAL].texture = decal_;
    }
    for (const DrawItem& d : f.items) {
        if (shadowPass && !d.castsShadow) continue;
        if (plasmaPass ? d.plasma <= 0.01 : d.shock) continue;
        if (!shadowPass) {
            set(s, "uSoot", float(d.soot));
            set(s, "uHeat", float(d.heat));
            set(s, "uThrottle", float(d.throttle));
            set(s, "uLamp", float(d.lamp));
            set(s, "uPlasma", plasmaPass ? float(d.plasma) : 0.0f);
            set(s, "uInflate", plasmaPass && !d.shock ? 0.06f : 0.0f);
            set(s, "uShock", d.shock ? 1.0f : 0.0f);
            const int n = std::min<int>(6, int(d.scars.size()));
            SetShaderValue(s, GetShaderLocation(s, "uScarCount"), &n, SHADER_UNIFORM_INT);
            if (n) SetShaderValueV(s, GetShaderLocation(s, "uScars"), d.scars.data(), SHADER_UNIFORM_VEC4, n);
        }
        DrawMesh(*d.mesh, mat, place(d.pos - f.view.pos, d.rot, d.scale));
    }
}

void Renderer::draw(const Frame& f, int width, int height) {
    rlDrawRenderBatchActive();
    resize(width, height);
    const Matrix oldProj = rlGetMatrixProjection(), oldView = rlGetMatrixModelview();
    rlDisableColorBlend();
    rlDisableBackfaceCulling();
    rlEnableDepthTest();
    rlEnableDepthMask();

    // Shadows, seen from the sun, around whatever we are looking at
    const Vec3 centre = f.shadowCentre - f.view.pos;
    const double r = f.shadowRadius;
    const Vec3 side = anyPerpendicular(f.sun);
    const Matrix lightView = MatrixLookAt(f3(centre + f.sun * (r * 3)), f3(centre), f3(side));
    const Matrix lightProj = MatrixOrtho(-r, r, -r, r, 1.0, r * 6);
    shadowMatrix_ = MatrixMultiply(lightView, lightProj);
    rlEnableFramebuffer(shadowMap_.fbo);
    rlViewport(0, 0, kShadowSize, kShadowSize);
    rlClearScreenBuffers();
    rlSetMatrixProjection(lightProj);
    rlSetMatrixModelview(lightView);
    drawItems(f, shadow_, true, false);

    // Planet and sky
    const double fov = f.view.fov * kDeg, aspect = double(width) / height, tanHalf = std::tan(fov / 2);
    const Vec3 fwd = normalize(f.view.forward), right = normalize(cross(fwd, f.view.up)), up = cross(right, fwd);
    rlEnableFramebuffer(scene_.fbo);
    rlViewport(0, 0, scene_.w, scene_.h);
    rlClearColor(0, 0, 0, 255);
    rlClearScreenBuffers();
    bindScene(sky_, f);
    set(sky_, "uRight", right * (tanHalf * aspect));
    set(sky_, "uUpv", up * tanHalf);
    set(sky_, "uPixel", float(2 * tanHalf / scene_.h));
    rlEnableShader(sky_.id);
    const int shadowUnit = 1;
    rlActiveTextureSlot(1);
    rlEnableTexture(shadowMap_.depth);
    rlSetUniform(GetShaderLocation(sky_, "uShadowMap"), &shadowUnit, SHADER_UNIFORM_INT, 1);
    rlLoadDrawQuad();
    rlActiveTextureSlot(1);
    rlDisableTexture();
    rlActiveTextureSlot(0);

    // Solid things. The camera sits at the origin so floats stay precise anywhere.
    const Matrix proj = openProjection(fov, aspect, 0.15);
    const Matrix view = MatrixLookAt({0, 0, 0}, f3(fwd), f3(up));
    rlSetMatrixProjection(proj);
    rlSetMatrixModelview(view);
    bindScene(lit_, f);
    set(lit_, "uWind", f.wind);
    drawItems(f, lit_, false, false);

    // Glow and smoke: blended, no depth writes
    rlEnableColorBlend();
    rlSetBlendMode(RL_BLEND_ALPHA_PREMULTIPLY);
    rlDisableDepthMask();
    drawItems(f, lit_, false, true);

    if (!f.puffs.empty()) {
        std::vector<std::pair<float, int>> order;
        order.reserve(f.puffs.size());
        for (size_t i = 0; i < f.puffs.size(); ++i) {
            const double z = dot(f.puffs[i].pos - f.view.pos, fwd);
            if (z > -f.puffs[i].size) order.push_back({float(z), int(i)});
        }
        std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first > b.first; });
        bindScene(smoke_, f);
        set(smoke_, "uCamRight", right);
        set(smoke_, "uCamTop", up);
        BeginShaderMode(smoke_);
        rlSetTexture(rlGetTextureIdDefault());
        for (const auto& [z, i] : order) {
            const Puff& p = f.puffs[size_t(i)];
            rlCheckRenderBatchLimit(4);
            const Vec3 c = p.pos - f.view.pos;
            const float turn = p.seed * 6.2832f;
            const Vec3 x = (right * std::cos(turn) + up * std::sin(turn)) * p.size, y = (up * std::cos(turn) - right * std::sin(turn)) * p.size;
            rlSetTexture(rlGetTextureIdDefault());
            rlBegin(RL_QUADS);
            rlColor4ub(p.r, p.g, p.b, (unsigned char)(clamp(p.alpha, 0, 1) * 255));
            rlNormal3f(p.heat, p.seed, p.size);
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

    for (const PlumeItem& p : f.plumes) {
        double reach = 0;
        for (const Vector4& j : p.jets) reach = std::max(reach, std::hypot(double(j.x), double(j.z)));
        const double wide = reach + p.size * 4 + p.length * (0.08 + 0.75 * p.spread);
        bindScene(plume_, f);
        set(plume_, "uBoxMin", Vec3{-wide, -p.length, -wide});
        set(plume_, "uBoxMax", Vec3{wide, 0.4, wide});
        set(plume_, "uEye", p.rot.unrotate(f.view.pos - p.pos));
        set(plume_, "uSpread", float(p.spread));
        set(plume_, "uLength", float(p.length));
        set(plume_, "uSize", float(p.size));
        set(plume_, "uReach", float(reach));
        const int n = std::min<int>(9, int(p.jets.size()));
        SetShaderValue(plume_, GetShaderLocation(plume_, "uJetCount"), &n, SHADER_UNIFORM_INT);
        SetShaderValueV(plume_, GetShaderLocation(plume_, "uJets"), p.jets.data(), SHADER_UNIFORM_VEC4, n);
        // Draw only the far side of the box, so it still works with the camera inside it.
        rlEnableBackfaceCulling();
        rlSetCullFace(RL_CULL_FACE_FRONT);
        DrawMesh(cube_, plumeMat_, place(p.pos - f.view.pos, p.rot, {1, 1, 1}));
        rlSetCullFace(RL_CULL_FACE_BACK);
        rlDisableBackfaceCulling();
    }

    // Bloom, tone map, smooth edges
    rlDisableColorBlend();
    rlDisableDepthTest();
    for (int i = 0; i < 6; ++i) {
        const Target& in = i ? bloom_[i - 1] : scene_;
        set(down_, "uTexel", Vector2{1.0f / in.w, 1.0f / in.h});
        set(down_, "uThreshold", i ? 0.0f : 2.2f);
        quad(down_, in.color, &bloom_[i], 0, 0);
    }
    rlEnableColorBlend();
    rlSetBlendMode(RL_BLEND_ADD_COLORS);
    for (int i = 5; i > 0; --i) {
        set(up_, "uTexel", Vector2{1.0f / bloom_[i].w, 1.0f / bloom_[i].h});
        quad(up_, bloom_[i].color, &bloom_[i - 1], 0, 0);
    }
    rlDrawRenderBatchActive();
    rlDisableColorBlend();

    // Above the haze everything is brighter, so stop the lens down.
    const double camAlt = length(f.view.pos + Vec3{0, 6371000.0, 0}) - 6371000.0;
    set(final_, "uExposure", float(lerp(0.62, 0.40, smoothstep(3000, 45000, camAlt))));
    set(final_, "uTime", float(std::fmod(f.time, 100.0)));
    set(final_, "uFlash", float(f.flash));
    rlEnableShader(final_.id);
    const int bloomUnit = 1;
    rlActiveTextureSlot(1);
    rlEnableTexture(bloom_[0].color);
    rlSetUniform(GetShaderLocation(final_, "uBloom"), &bloomUnit, SHADER_UNIFORM_INT, 1);
    quad(final_, scene_.color, &ldr_, 0, 0);
    rlActiveTextureSlot(1);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    set(fxaa_, "uTexel", Vector2{1.0f / ldr_.w, 1.0f / ldr_.h});
    quad(fxaa_, ldr_.color, nullptr, width, height);

    // Hand the state back for 2D drawing
    rlEnableColorBlend();
    rlSetBlendMode(RL_BLEND_ALPHA);
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    rlSetMatrixProjection(oldProj);
    rlSetMatrixModelview(oldView);
}

}  // namespace salvus
