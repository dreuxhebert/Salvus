// Shared by every scene shader: noise, log depth, atmosphere, clouds, shadows.
// All positions are relative to the camera and use the ground axes (x east, y up, z south).
const float PI = 3.14159265;
const float R = 6371000.0;
const float LOG_FAR = 26.575425;         // log2(1e8)
const vec3 BETA_R = vec3(5.8e-6, 13.5e-6, 33.1e-6);
const vec3 BETA_O = vec3(0.65e-6, 1.88e-6, 0.085e-6);
const float BETA_M = 3.0e-6;
const float SUN_E = 16.0;
const float CLOUD_H = 3800.0;

uniform vec3 uCamUp;     // planet centre -> camera, unit
uniform float uCamH;     // camera altitude, m
uniform vec3 uCamPos;    // camera position relative to the pad
uniform vec3 uForward;
uniform vec3 uSun;
uniform float uTime;
uniform mat4 uShadowMat;
uniform sampler2D uShadowMap;
uniform float uShadowOn;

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
float noise3(vec3 p) {
    ivec3 i = ivec3(floor(p));
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash3(i), hash3(i + ivec3(1, 0, 0)), f.x),
                   mix(hash3(i + ivec3(0, 1, 0)), hash3(i + ivec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash3(i + ivec3(0, 0, 1)), hash3(i + ivec3(1, 0, 1)), f.x),
                   mix(hash3(i + ivec3(0, 1, 1)), hash3(i + ivec3(1, 1, 1)), f.x), f.y), f.z);
}
float noise2(vec2 p) {
    ivec2 i = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash3(ivec3(i, 7)), hash3(ivec3(i + ivec2(1, 0), 7)), f.x),
               mix(hash3(ivec3(i + ivec2(0, 1), 7)), hash3(ivec3(i + ivec2(1, 1), 7)), f.x), f.y);
}
float fbm3(vec3 p, int n) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < n; ++i) { s += a * noise3(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return s;
}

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
    float odR = 8000.0 * airMass(R / 8000.0, h / 8000.0, c);
    float odM = 1200.0 * airMass(R / 1200.0, h / 1200.0, c);
    return exp(-(BETA_R * odR + BETA_O * odR + BETA_M * 1.1 * odM));
}
// Light scattered into the view between the camera and distance tmax. T is what survives.
vec3 airLight(vec3 dir, float tmax, int steps, out vec3 T) {
    T = vec3(1.0);
    vec2 s = shell(dir, 90000.0);
    float a = uCamH > 90000.0 ? s.x : 0.0;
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
        float dR = exp(-h / 8000.0) * dt, dM = exp(-h / 1200.0) * dt;
        vec3 tau = (BETA_R + BETA_O) * (odR + 0.5 * dR) + BETA_M * 1.1 * (odM + 0.5 * dM);
        vec3 view = exp(-tau);
        vec3 sun = sunlightAt(h, upAt(p));
        sumR += view * sun * dR;
        sumM += view * sun * dM;
        ms += view * sqrt(sun) * dR * smoothstep(-0.12, 0.15, dot(upAt(p), uSun));
        odR += dR; odM += dM;
    }
    T = exp(-((BETA_R + BETA_O) * odR + BETA_M * 1.1 * odM));
    return SUN_E * (sumR * BETA_R * phR + sumM * BETA_M * phM + ms * BETA_R * 0.014);
}

// Light from the whole sky, for shading things. Cheap fit, not physics.
vec3 skyAmbient(float h, vec3 up) {
    float day = smoothstep(-0.12, 0.35, dot(up, uSun));
    return mix(vec3(0.18, 0.30, 0.62), vec3(0.05, 0.08, 0.16), 1.0 - exp(-max(h, 0.0) / 16000.0)) * day * 1.7 + vec3(0.002, 0.003, 0.006);
}

// ---- clouds: one thin shell, shaped by noise ----
float cloudCover(vec3 q, float detail) {
    float big = fbm3(q / 330000.0 + 1.9, 3) * 0.55 + fbm3(q / 42000.0 + 3.7, 3) * 0.45;
    float mid = fbm3(q / 6500.0 + vec3(uTime * 0.0008, 0.0, 0.0), detail > 0.5 ? 5 : 3);
    float near = smoothstep(4000.0, 16000.0, length(q.xz + vec2(200.0, 0.0)));  // keep the pad's own sky open
    return smoothstep(0.53, 0.80, big * 0.78 + mid * 0.46 + (near - 1.0) * 0.12);
}
// How much of a point is hidden by cloud between it and the camera.
float cloudBetween(vec3 dir, float dist) {
    vec2 s = shell(dir, CLOUD_H);
    if (s.x > s.y) return 0.0;
    float t = s.x > 0.0 ? s.x : s.y;
    if (t <= 0.0 || t > dist) return 0.0;
    return cloudCover(uCamPos + dir * t, 0.0) * 0.9;
}

// ---- shadow from the launch vehicle and base ----
float shadowAt(vec3 p, float bias) {
    if (uShadowOn < 0.5) return 1.0;
    vec4 c = uShadowMat * vec4(p, 1.0);
    vec3 s = c.xyz * 0.5 + 0.5;
    if (any(lessThan(s, vec3(0.002))) || any(greaterThan(s, vec3(0.998)))) return 1.0;
    float lit = 0.0;
    vec2 px = 1.3 / vec2(textureSize(uShadowMap, 0));
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
        lit += texture(uShadowMap, s.xy + vec2(x, y) * px).r + bias > s.z ? 1.0 : 0.0;
    return lit / 9.0;
}
