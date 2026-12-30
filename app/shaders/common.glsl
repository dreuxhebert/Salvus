// Shared by every scene shader: noise, log depth, atmosphere, clouds, shadows.
// All positions are relative to the camera and use the ground axes (x east, y up, z south).
const float PI = 3.14159265;
const float LOG_FAR = 26.575425;         // log2(1e8)
const float SUN_E = 16.0;
#ifdef WORLD                             // any other world: its size and air come from Frame::world
uniform float uWorldR;
uniform vec3 uBetaR, uBetaO, uDustTint, uAmbient, uGroundTint;
uniform float uBetaM, uAirH, uAirTop;
#define R uWorldR
#define BETA_R uBetaR
#define BETA_O uBetaO
#define BETA_M uBetaM
#define AIR_HR uAirH
#define AIR_HM uAirH
#define AIR_TOP uAirTop
#else
const float R = 6378137.0;
const vec3 BETA_R = vec3(5.8e-6, 13.5e-6, 33.1e-6);
const vec3 BETA_O = vec3(0.65e-6, 1.88e-6, 0.085e-6);
const float BETA_M = 3.0e-6;
const float AIR_HR = 8000.0;
const float AIR_HM = 1200.0;
const float AIR_TOP = 90000.0;
#endif

uniform vec3 uCamUp;     // planet centre -> camera, unit
uniform float uCamH;     // camera altitude, m
uniform vec3 uCamPos;    // camera position relative to the pad
uniform vec3 uForward;
uniform vec3 uSun;
uniform float uTime;
uniform mat4 uShadowMat;       // sharp, around the vehicle
uniform mat4 uShadowWide;      // the whole base
uniform mat4 uSmokeMat;
uniform sampler2D uShadowMap;
uniform sampler2D uShadowWideMap;
uniform sampler2D uSmokeMap;
uniform sampler2D uNoise;
uniform float uShadowOn;
uniform float uFlood;          // pad floodlights
uniform vec3 uFloodAt;         // the pad they stand around
uniform vec3 uFire;            // engine and explosion light, camera relative
uniform vec3 uFirePos;

float logDepth(float w) { return clamp(log2(1.0 + max(w, 0.0)) / LOG_FAR, 0.0, 1.0); }

// ---- noise ----
uint hashU(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v.x ^ v.z;
}
float hash3(ivec3 p) { return float(hashU(uvec3(p)) >> 8u) / 16777215.0; }
// Value noise from a table. One texel holds the four corners of a cell, so there is no
// loss of precision from texture filtering. Repeats every 256 cells.
vec4 corners(ivec2 i) { return texelFetch(uNoise, i & 255, 0); }
float noise2(vec2 p) {
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec4 c = corners(ivec2(floor(p)));
    vec2 m = mix(c.xz, c.yw, f.x);
    return mix(m.x, m.y, f.y);
}
float noise3(vec3 p) {
    ivec3 i = ivec3(floor(p));
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec4 c = mix(corners(i.xy + ivec2(37, 113) * i.z), corners(i.xy + ivec2(37, 113) * (i.z + 1)), f.z);
    vec2 m = mix(c.xz, c.yw, f.x);
    return mix(m.x, m.y, f.y);
}
float fbm3(vec3 p, int n) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < n; ++i) { s += a * noise3(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return s;
}

float fbm2(vec2 p, int n) {
    float a = 0.5, s = 0.0;
    mat2 turn = mat2(1.62, 1.22, -1.22, 1.62);
    for (int i = 0; i < n; ++i) { s += a * noise2(p); p = turn * p + 11.3; a *= 0.5; }
    return s;
}
// The exact hash version. Only for the continents, which the simulation also computes.
float worldNoise(vec3 p) {
    ivec3 i = ivec3(floor(p));
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash3(i), hash3(i + ivec3(1, 0, 0)), f.x),
                   mix(hash3(i + ivec3(0, 1, 0)), hash3(i + ivec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash3(i + ivec3(0, 0, 1)), hash3(i + ivec3(1, 0, 1)), f.x),
                   mix(hash3(i + ivec3(0, 1, 1)), hash3(i + ivec3(1, 1, 1)), f.x), f.y), f.z);
}
float worldFbm(vec3 p, int n) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < n; ++i) { s += a * worldNoise(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return s;
}
// Per-pixel offset for ray marching. Evens out over any 4 x 4 block.
float dither(vec2 px) { return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715)))); }

// ---- planet ----
// Altitude of a camera-relative point, written so that floats keep centimetres near the ground.
float altitudeOf(vec3 p) {
    float r0 = R + uCamH;
    float a = 2.0 * dot(p, uCamUp) * r0 + dot(p, p);
    return uCamH + a / (sqrt(r0 * r0 + a) + r0);
}
vec3 upAt(vec3 p) { return normalize(uCamUp * (R + uCamH) + p); }
// Where a camera ray crosses the sphere of the given altitude. x > y means a miss.
vec2 shell(vec3 dir, float alt) {
    float b = dot(uCamUp, dir) * (R + uCamH);
    float c = (uCamH - alt) * (2.0 * R + uCamH + alt);
    float d = b * b - c;
    if (d < 0.0) return vec2(1.0, -1.0);
    float q = -b - (b >= 0.0 ? 1.0 : -1.0) * sqrt(d);
    float t0 = q, t1 = c / q;
    return vec2(min(t0, t1), max(t0, t1));
}

// ---- air ----
// Schueler's approximation of the Chapman function: air mass towards a direction.
float airMass(float X, float h, float c) {
    float k = sqrt(X + h);
    if (c >= 0.0) return k / (k * c + 1.0) * exp(-h);
    float x0 = sqrt(1.0 - c * c) * (X + h);
    float k0 = sqrt(x0);
    return min(2.0 * k0 * exp(min(X - x0, 60.0)) - k / (1.0 - k * c) * exp(-h), 1e9);
}
vec3 sunlightAt(float h, vec3 up) {
    float c = dot(up, uSun);
    h = max(h, 0.0);
#ifdef WORLD
    float past = (R + h) * sqrt(max(1.0 - c * c, 0.0)) - R;        // how far sunlight misses the ground by
    float night = c < 0.0 ? smoothstep(-0.004 * R, 0.002 * R, past) : 1.0;
    if (BETA_M <= 0.0) return vec3(night);
#endif
    float odR = AIR_HR * airMass(R / AIR_HR, h / AIR_HR, c);
    float odM = AIR_HM * airMass(R / AIR_HM, h / AIR_HM, c);
    return exp(-(BETA_R * odR + BETA_O * odR + BETA_M * 1.1 * odM));
}
// A full Moon, opposite the Sun, so it is up wherever it is night. Far brighter than the real one
// compared to the Sun, as eyes that are used to the dark see it. Trips to other worlds have none.
const vec3 MOON_TINT = vec3(0.58, 0.74, 1.0);
vec3 moonDir() { return normalize(vec3(0.10, 0.0, 0.28) - uSun); }
float nightAt(float h, vec3 up) {
#ifdef WORLD
    return 0.0;
#endif
    float dip = sqrt(2.0 * max(h, 0.0) / R);       // from high up the horizon lies lower
    return smoothstep(0.02, -0.14, dot(up, uSun) + dip);
}
vec3 moonlightAt(float h, vec3 up) {
    float dip = sqrt(2.0 * max(h, 0.0) / R);
    return MOON_TINT * 0.040 * nightAt(h, up) * smoothstep(-0.03, 0.10, dot(up, moonDir()) + dip);
}
// Light scattered into the view between the camera and distance tmax. T is what survives.
vec3 airLight(vec3 dir, float tmax, int steps, out vec3 T) {
    T = vec3(1.0);
#ifdef WORLD
    if (BETA_M <= 0.0) return vec3(0.0);
#endif
    vec2 s = shell(dir, AIR_TOP);
    float a = uCamH > AIR_TOP ? s.x : 0.0;
    float b = min(s.y, tmax);
    if (s.x > s.y || b <= max(a, 0.0)) return vec3(0.0);
    a = max(a, 0.0);
    float mu = dot(dir, uSun);
    float phR = 0.0596831 * (1.0 + mu * mu);
    float g = 0.78, g2 = g * g;
    float phM = 0.1193662 * (1.0 - g2) * (1.0 + mu * mu) / ((2.0 + g2) * pow(1.0 + g2 - 2.0 * g * mu, 1.5));
    vec3 sumR = vec3(0.0), sumM = vec3(0.0), ms = vec3(0.0);
    float odR = 0.0, odM = 0.0, prev = a;
    float bend = uCamH > 60000.0 ? 1.0 : 2.0;   // crowd samples near the camera when inside the air
    for (int i = 0; i < steps; ++i) {
        float next = a + (b - a) * pow(float(i + 1) / float(steps), bend);
        float dt = next - prev, t = 0.5 * (next + prev);
        prev = next;
        vec3 p = dir * t;
        float h = max(altitudeOf(p), 0.0);
        float dR = exp(-h / AIR_HR) * dt, dM = exp(-h / AIR_HM) * dt;
        vec3 tau = (BETA_R + BETA_O) * (odR + 0.5 * dR) + BETA_M * 1.1 * (odM + 0.5 * dM);
        vec3 view = exp(-tau);
        vec3 sun = sunlightAt(h, upAt(p));
        sumR += view * sun * dR;
        sumM += view * sun * dM;
        float c = dot(upAt(p), uSun);
        ms += view * dR * (sqrt(sun) * smoothstep(-0.12, 0.15, c) + vec3(0.30, 0.36, 0.42) * smoothstep(-0.20, -0.02, c) * smoothstep(0.16, 0.0, c));   // second part: the blue hour
#ifndef WORLD
        ms += view * dR * MOON_TINT * 0.065 * smoothstep(0.0, -0.20, c);      // moonlit air
#endif
        odR += dR; odM += dM;
    }
    T = exp(-((BETA_R + BETA_O) * odR + BETA_M * 1.1 * odM));
#ifdef WORLD   // dust: forward light is bluish, the rest takes the colour of the ground
    vec3 near = mix(uDustTint, vec3(0.80, 0.92, 1.10), pow(max(mu, 0.0), 6.0) * 0.8);
    return SUN_E * (sumR * BETA_R * phR + sumM * BETA_M * phM * near + ms * BETA_M * uDustTint * 0.085);
#endif
    return SUN_E * (sumR * BETA_R * phR + sumM * BETA_M * phM + ms * BETA_R * 0.014);
}

// Light from the whole sky, for shading things. Cheap fit, not physics.
vec3 skyAmbient(float h, vec3 up) {
    float c = dot(up, uSun);
#ifdef WORLD
    return uAmbient * smoothstep(-0.15, 0.45, c) * (BETA_M > 0.0 ? exp(-max(h, 0.0) / uAirH) : 1.0) + vec3(0.012, 0.014, 0.019);
#endif
    float day = smoothstep(-0.20, 0.35, c);
    vec3 low = mix(vec3(0.25, 0.28, 0.43), vec3(0.18, 0.30, 0.62), smoothstep(0.0, 0.45, c));
    return mix(low, vec3(0.05, 0.08, 0.16), 1.0 - exp(-max(h, 0.0) / 16000.0)) * day * 1.7 + vec3(0.0022, 0.0034, 0.0075) + moonlightAt(h, up) * 0.35;
}
// What a shiny surface sees in a direction: sky gradient, glow around the sun, ground below.
vec3 surroundings(vec3 r, vec3 up, float h, float rough, vec3 sun, vec3 amb) {
    float y = dot(r, up);
    float inAir = exp(-max(h, 0.0) / 14000.0);
    float towards = max(dot(r, uSun), 0.0);
    vec3 glow = sun * (0.55 * pow(towards, 3.0) + 1.6 * pow(towards, 24.0)) * inAir;
    vec3 sky = mix(amb * 2.3 + sun * 0.20 * inAir, amb * 1.0, pow(max(y, 0.0), 0.45)) + glow * exp(-3.0 * max(y, 0.0));
    float day = max(dot(up, uSun), 0.0);
    vec3 ground = mix(vec3(0.17, 0.16, 0.12), vec3(0.10, 0.17, 0.26), smoothstep(2000.0, 40000.0, h)) * (sun * day * 2.2 + amb);
#ifdef WORLD
    ground = uGroundTint * (sun * day * 2.6 + amb) * min(1.0, 2.0 * R * R / ((R + h) * (R + h)));
    if (BETA_M <= 0.0) sky = vec3(0.004) + sun * 40.0 * smoothstep(0.9996 - 0.03 * rough, 1.0, towards);
#endif
    float w = mix(0.02, 0.6, rough);
    return mix(ground, sky, smoothstep(-w, w, y));
}

// ---- clouds ----
// Seen from far above they are a thin painted shell. Inside the air they are real volumes.
float cloudCover(vec3 q, float detail) {
    vec3 warp = vec3(fbm3(q / 520000.0 + 4.1, 3), fbm3(q / 520000.0 + 9.7, 3), fbm3(q / 520000.0 + 15.3, 3)) - 0.45;
    vec3 w = q + warp * 900000.0;
    float big = fbm3(w / 900000.0 + 1.9, 4) * 0.62 + fbm3(w / 90000.0 + 3.7, 4) * 0.38;
    float mid = detail > 0.5 ? fbm3((q + warp * 260000.0) / 15000.0 + vec3(uTime * 0.0004, 0.0, 0.0), 5) : 0.47;
    return smoothstep(0.50, 0.74, big * 0.80 + mid * 0.30);
}
const float CLOUD_LOW = 1500.0;
const float CLOUD_TOP = 3700.0;
float weather(vec2 q) {
    float patches = fbm2(q / 9000.0 + 20.7, 2) * 0.65 + fbm2(q / 2300.0 + 3.1, 3) * 0.35;
    float open = smoothstep(1200.0, 7000.0, length(q - vec2(500.0, 0.0)));      // keep the pad's own sky clear
    return smoothstep(0.42, 0.72, patches - (1.0 - open) * 0.16);
}
// The smooth outline a cloud must fit inside. Cheap.
float cloudHull(vec3 p) {   // p camera relative
    float y = (altitudeOf(p) - CLOUD_LOW) / (CLOUD_TOP - CLOUD_LOW);
    if (y <= 0.0 || y >= 1.0) return 0.0;
    float w = weather(uCamPos.xz + p.xz + vec2(uTime * 6.0, 0.0));
    return w * smoothstep(0.0, 0.10, y) * smoothstep(0.25 + 0.75 * w, 0.15, y);
}
float cloudDensity(vec3 p, int octaves) {
    float shape = cloudHull(p);
    if (shape <= 0.01) return 0.0;
    vec3 q = vec3(uCamPos.xz + p.xz + vec2(uTime * 6.0, 0.0), altitudeOf(p) * 1.2);
    float n = fbm3(q / 620.0, octaves);
    return smoothstep(0.0, 0.35, shape - (n * 1.15 - 0.02) * (1.05 - 0.55 * shape));
}
// How much of a point is hidden by cloud between it and the camera.
float cloudBetween(vec3 dir, float dist) {
#ifdef WORLD
    return 0.0;
#endif
    if (uCamH > 30000.0) {
        vec2 s = shell(dir, CLOUD_TOP);
        if (s.x > s.y || s.x <= 0.0 || s.x > dist) return 0.0;
        return cloudCover(uCamPos + dir * s.x, 1.0) * 0.9;
    }
    float h1 = altitudeOf(dir * dist);
    if (max(uCamH, h1) < CLOUD_LOW || min(uCamH, h1) > CLOUD_TOP) return 0.0;
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) sum += cloudDensity(dir * dist * (float(i) + 0.5) / 8.0, 2);
    return 1.0 - exp(-sum * dist / 8.0 * 0.010);
}

// ---- shadows ----
bool within(vec3 s) { return !(any(lessThan(s, vec3(0.004))) || any(greaterThan(s, vec3(0.996)))); }
#ifndef VERTEX
const vec2 DISC[8] = vec2[8](vec2(-0.33, -0.28), vec2(0.62, -0.18), vec2(-0.12, 0.61), vec2(0.36, 0.58),
                             vec2(-0.80, 0.22), vec2(0.10, -0.85), vec2(0.88, 0.35), vec2(-0.62, -0.70));
float shadowTaps(sampler2D map, vec3 s, float bias, float spread) {
    float a = dither(gl_FragCoord.xy) * 6.2832;
    mat2 turn = mat2(cos(a), sin(a), -sin(a), cos(a)) * (spread / float(textureSize(map, 0).x));
    float lit = 0.0;
    for (int i = 0; i < 8; ++i) lit += texture(map, s.xy + turn * DISC[i]).r + bias > s.z ? 0.125 : 0.0;
    return lit;
}
float shadowSharp(vec3 p, float bias) {     // only the one around the subject
    vec3 s = (uShadowMat * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    return within(s) ? shadowTaps(uShadowMap, s, bias, 1.8) : 1.0;
}
float shadowBase(vec3 p, float bias) {      // only the one of the launch site
    if (uShadowOn < 1.5) return 1.0;
    vec3 s = (uShadowWide * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    return within(s) ? shadowTaps(uShadowWideMap, s, bias * 1.5, 1.5) : 1.0;
}
float shadowAt(vec3 p, float bias) {
    if (uShadowOn < 0.5) return 1.0;
    vec3 s = (uShadowMat * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    if (within(s)) return shadowTaps(uShadowMap, s, bias, 1.8);
    if (uShadowOn < 1.5) return 1.0;
    s = (uShadowWide * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    return within(s) ? shadowTaps(uShadowWideMap, s, bias * 1.5, 1.5) : 1.0;
}
#endif
// Sunlight left after the smoke, for things on the ground.
float smokeShade(vec3 p) {
    vec3 s = (uSmokeMat * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    if (uShadowOn < 0.5 || !within(s)) return 1.0;
    vec2 e = min(s.xy, 1.0 - s.xy) * 12.0;
    return mix(1.0, texture(uSmokeMap, s.xy).r, clamp(min(e.x, e.y), 0.0, 1.0));
}

// ---- lamps ----
// Engine fire as a point light. Returns light arriving at p on a surface facing n.
vec3 fireLight(vec3 p, vec3 n, float wrap, float soft) {
    vec3 L = uFirePos - p;
    float d2 = dot(L, L);
    return uFire * max((dot(n, L) / sqrt(d2 + 0.01) + wrap) / (1.0 + wrap), 0.0) / (d2 + soft);
}
vec3 floodLight(vec3 p, vec3 n) {
#ifdef WORLD
    return vec3(0.0);
#endif
    if (uFlood <= 0.0) return vec3(0.0);
    vec3 sum = vec3(0.0), g = p + uCamPos - uFloodAt;
    if (dot(g, g) > 250000.0) return sum;
    const vec3 at[4] = vec3[4](vec3(60.0, 24.0, 48.0), vec3(60.0, 24.0, -48.0), vec3(-64.0, 24.0, 56.0), vec3(-64.0, 24.0, -56.0));
    for (int i = 0; i < 4; ++i) {
        vec3 L = at[i] - g;
        float d2 = dot(L, L);
        sum += max(dot(n, L) / sqrt(d2) * 0.9 + 0.1, 0.0) / (d2 + 400.0);
    }
    return sum * uFlood * vec3(1.0, 0.86, 0.66) * 2600.0;
}
