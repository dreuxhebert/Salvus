// Other worlds: the ground at a landing site from baked height maps, the rest of the globe
// from maps with craters added, and every other planet, the rings and the Sun in the sky.
in vec2 vUv;
uniform float uClear;
uniform vec3 uRight, uUpv;
uniform float uPixel;
uniform int uKind;               // the world we are near, numbered as in World
uniform mat3 uGlobe;             // our axes -> its own (y = north pole)
uniform mat3 uToSky;             // our axes -> ecliptic, for the stars
uniform sampler2D uTerrain;      // four height maps in one: 128 m, 1 km, 8 km and 65 km to the edge
uniform vec2 uFocus;             // middle of the finest one
uniform float uTerrainOn, uTop, uLow;
uniform sampler2DArray uMaps;
uniform sampler2D uTracks;       // wheel marks, 102.4 m wide
uniform vec2 uTracksAt;
uniform vec3 uShip;              // where the ship stands or hovers: x, z, how much dust it has blown away
uniform int uBodies;
uniform vec4 uBody[10];          // camera relative middle, radius
uniform int uBodyKind[10];
uniform mat3 uBodyAxes[10];
out vec4 outColor;

const float EDGE[4] = float[4](128.0, 1024.0, 8192.0, 65536.0);

float level(int i, vec2 q) {
    vec2 c = i == 0 ? q - uFocus : q;
    vec2 uv = clamp(c / EDGE[i] * 0.5 + 0.5, 0.0006, 0.9994) * 0.5 + vec2(float(i & 1), float(i >> 1)) * 0.5;
    return textureLod(uTerrain, uv, 0.0).r;
}
// Height of the ground, and the size of the texels it came from
float ground(vec2 q, out float cell) {
    float far = max(abs(q.x), abs(q.y)), near = max(abs(q.x - uFocus.x), abs(q.y - uFocus.y));
    int i = near < 124.0 ? 0 : far < 1000.0 ? 1 : far < 8000.0 ? 2 : 3;
    cell = EDGE[i] / 512.0;
    float h = level(i, q);
    if (i < 3) {
        float k = smoothstep(0.75, 0.965, (i == 0 ? near : far) / EDGE[i]);
        if (k > 0.0) h = mix(h, level(i == 0 && far > 1000.0 ? 2 : i + 1, q), k);
    }
    return h * smoothstep(62000.0, 44000.0, length(q));
}
float ground(vec2 q) { float c; return ground(q, c); }

float detail(vec2 p, float size, float foot) {
    float k = smoothstep(0.6, 2.5, size / foot);
    return k <= 0.0 ? 0.5 : mix(0.5, noise2(p / size), k);
}

// ---- craters all over the globe, one per cell of a 3D grid ----
vec3 pits(vec3 p, float size, float share, float foot, inout float ray) {
    float k = smoothstep(0.8, 4.0, size * 0.2 / foot);
    if (k <= 0.0) return vec3(0.0);
    ivec3 id = ivec3(floor(p / size));
    if (hash3(id) > share) return vec3(0.0);
    float a = hash3(id + 7), r = size * (0.10 + 0.17 * a);
    vec3 c = (vec3(id) + 0.32 + 0.36 * vec3(hash3(id + 11), hash3(id + 23), hash3(id + 41))) * size;
    vec3 d = p - c;
    float l = length(d) / r;
    if (l > 1.85) return vec3(0.0);
    float age = 0.35 + 0.65 * hash3(id + 5);
    float slope = l < 1.0 ? 0.75 * l * smoothstep(0.35, 0.75, l) * smoothstep(1.04, 0.90, l) * 1.5 : -0.55 * exp(-(l - 1.0) * 4.5) * smoothstep(1.0, 1.12, l);
    ray += (l < 1.0 ? 0.10 : 0.16 * (1.85 - l)) * smoothstep(0.75, 1.0, age) * k;
    return d / (l * r + 1e-3) * slope * age * k;
}

vec4 atlas(int kind, vec3 n, float footOnUnit) {
    vec2 uv = vec2(0.5 + atan(n.x, n.z) / (2.0 * PI), 0.5 - asin(clamp(n.y, -1.0, 1.0)) / PI);
    return textureLod(uMaps, vec3(uv, float(kind)), max(0.0, log2(footOnUnit * 2048.0 / (2.0 * PI))));
}
vec3 mapOf(int kind, vec3 n, float foot) { vec3 c = atlas(kind, n, foot).rgb; return c * c; }

// Moon dust throws light straight back, so the full Moon has no dark rim
float dusty(float mu0, float mu, float phase) {
    float s = mu0 / (mu0 + max(mu, 0.02) + 0.02);
    return s * (1.0 + 0.7 * exp((phase - 1.0) * 14.0)) * 1.25;
}

// ---- the planets as globes ----
float ringAt(float r) {          // brightness of Saturn's rings by distance from its middle, in its radii
    if (r < 1.24 || r > 2.27) return 0.0;
    float fine = 0.75 + 0.35 * noise2(vec2(r * 140.0, 0.5)) * (0.4 + noise2(vec2(r * 37.0, 7.5)));
    float c = smoothstep(1.24, 1.50, r) * 0.28;
    float b = smoothstep(1.52, 1.56, r) * 0.95, a = smoothstep(2.025, 2.03, r) * 0.62;
    float gap = smoothstep(1.945, 1.955, r) * smoothstep(2.03, 2.022, r);
    float encke = smoothstep(0.006, 0.002, abs(r - 2.214));
    return (r < 1.52 ? c : r < 1.99 ? b : a) * fine * (1.0 - gap * 0.94) * (1.0 - encke * 0.9) * smoothstep(2.27, 2.262, r);
}
vec3 globe(int kind, vec3 n, vec3 v, vec3 up, vec3 sun, float foot, mat3 axes) {
    // n: surface point in its own axes, up: the same in ours, v: towards the eye, foot: pixel size over radius
    float mu0 = dot(up, sun), mu = max(dot(up, v), 0.0);
    if (kind == 0) {                               // the Sun
        vec3 c = mapOf(0, n, foot);
        float grain = foot < 0.01 ? fbm3(n * 60.0 + uTime * 0.02, 5) * 0.6 + fbm3(n * 240.0 - uTime * 0.05, 3) * 0.4 : 0.47;
        float limb = 0.35 + 0.65 * pow(mu, 0.55);
        return mix(vec3(1.0, 0.42, 0.10), vec3(1.0, 0.80, 0.50), limb) * (0.35 + dot(c, vec3(0.5, 0.6, 0.2)) * 1.6) * (0.5 + grain) * limb * 9.0;
    }
    if (kind == 3) {                               // Earth
        vec3 c = mapOf(3, n, foot);
        float sea = smoothstep(0.02, 0.09, c.b - max(c.r, c.g) * 0.9);
        c = mix(c * 1.1, vec3(0.006, 0.030, 0.075), sea * 0.9);
        vec3 w = n * 3.0 + (vec3(fbm3(n * 2.6 + 4.0, 4), fbm3(n * 2.6 + 9.0, 4), fbm3(n * 2.6 + 17.0, 4)) - 0.47) * 2.4;
        float cloud = smoothstep(0.47, 0.72, fbm3(w * vec3(1.0, 1.7, 1.0) + 2.0, 6) + 0.05 * abs(n.y));
        vec3 h = normalize(sun + v);
        vec3 lit = mix(c, vec3(0.80), cloud) * smoothstep(-0.05, 1.0, mu0) * 1.15;
        lit += vec3(1.0, 0.9, 0.7) * pow(max(dot(up, h), 0.0), 90.0) * sea * (1.0 - cloud) * 0.5 * step(0.0, mu0);
        float rim = pow(1.0 - mu, 3.0);
        return (lit * (1.0 - 0.4 * rim) + vec3(0.18, 0.40, 1.0) * (rim * 0.75 + 0.05) * smoothstep(-0.15, 0.45, mu0)) * 3.4;
    }
    vec3 c;
    if (kind == 2) {                               // Venus: nothing but cloud
        float bend = abs(n.y);
        vec3 q = n * vec3(2.0, 6.5, 2.0) + vec3(bend * 2.4, 0.0, -bend * 1.6);
        float k = fbm3(q + (fbm3(n * 4.0 + 7.0, 4) - 0.5) * 2.2, 6);
        c = mix(vec3(0.62, 0.47, 0.27), vec3(0.93, 0.85, 0.68), smoothstep(0.30, 0.65, k));
    } else if (kind >= 6) {
        vec3 q = n;                                // give the bands eddies finer than the map
        float e = smoothstep(0.02, 0.0005, foot);
        if (e > 0.0) {
            float s1 = fbm3(n * vec3(26.0, 70.0, 26.0), 5) - 0.47, s2 = fbm3(n * vec3(90.0, 260.0, 90.0) + s1 * 6.0, 4) - 0.47;
            q = normalize(n + vec3(s1 * 0.012, s2 * 0.006, -s1 * 0.012) * e * (kind == 6 ? 1.0 : 0.4));
            c = mapOf(kind, q, foot) * (1.0 + s2 * 0.35 * e * (kind == 6 ? 1.0 : 0.3));
        } else c = mapOf(kind, q, foot);
        if (kind == 9) c = mix(c, vec3(0.16, 0.34, 0.62), 0.45);
        if (kind == 8) c = mix(c, vec3(0.50, 0.74, 0.78), 0.4);
    } else c = mapOf(kind, n, foot);
    if (kind == 5) c = mix(vec3(dot(c, vec3(0.33))), c, 0.72) * vec3(1.0, 1.05, 1.1);
    bool rocky = kind == 1 || kind == 4 || kind == 5;
    if (rocky) {
        vec3 bumps = vec3(0.0); float ray = 0.0;
        for (int i = 0; i < 4; ++i) bumps += pits(n, 0.16 * pow(0.45, float(i)), kind == 5 ? 0.25 : 0.75, foot, ray);
        mu0 = max(dot(normalize(n - (bumps - n * dot(bumps, n))), axes * sun), 0.0) * smoothstep(-0.02, 0.04, mu0);
        if (kind == 5) return c * mu0 * 3.4 + vec3(1.0, 0.70, 0.45) * pow(1.0 - mu, 4.0) * smoothstep(-0.1, 0.4, mu0) * 0.35;
        return c * 0.50 * (1.0 + ray) * dusty(mu0, mu, dot(v, sun)) * 4.3;
    }
    float day = smoothstep(-0.06, 1.0, mu0);
    float rim = pow(1.0 - mu, 2.5);
    vec3 haze = kind == 2 ? vec3(1.0, 0.86, 0.60) : kind == 6 ? vec3(0.75, 0.62, 0.50) : kind == 7 ? vec3(0.80, 0.68, 0.45) : vec3(0.35, 0.60, 1.0);
    return c * day * (0.45 + 0.55 * pow(mu, 0.45)) * 3.5 + haze * rim * day * 0.55;
}

// Rings and the shadow they throw. `m`: the planet's middle from the eye, all in units of its radius.
vec4 rings(vec3 dir, vec3 m, vec3 axis, vec3 sun, float limit) {
    float d = dot(dir, axis);
    if (abs(d) < 1e-5) return vec4(0.0);
    float t = dot(m, axis) / d;
    if (t <= 0.0 || t > limit) return vec4(0.0);
    vec3 p = dir * t - m;
    float b = ringAt(length(p));
    if (b <= 0.0) return vec4(0.0);
    float along = dot(p, sun);
    float shade = along < 0.0 && length(p - sun * along) < 1.0 ? 0.03 : 1.0;
    bool front = dot(-dir, axis) * dot(sun, axis) > 0.0;
    vec3 c = mix(vec3(0.78, 0.66, 0.50), vec3(0.88, 0.80, 0.68), noise2(vec2(length(p) * 24.0, 3.3)));
    return vec4(c * b * shade * (front ? 1.7 : 0.45 * (1.2 - b)), clamp(b * 1.15, 0.0, 0.97));
}

vec3 stars(vec3 d) {
    vec3 c = vec3(0.0);
    for (int k = 0; k < 3; ++k) {
        float grid = k == 0 ? 90.0 : k == 1 ? 240.0 : 560.0;
        vec3 cell = d * grid + float(k) * 40.0;
        ivec3 id = ivec3(floor(cell));
        if (hash3(id) < (k == 0 ? 0.990 : k == 1 ? 0.985 : 0.955)) continue;
        vec3 off = fract(cell) - 0.5 - 0.5 * (vec3(hash3(id + 11), hash3(id + 23), hash3(id + 37)) - 0.5);
        float size = max(uPixel * grid * 0.85, k == 0 ? 0.03 : 0.05);
        float mag = pow(hash3(id + 5), 5.0);
        c += mix(vec3(1.0, 0.72, 0.48), vec3(0.68, 0.82, 1.0), hash3(id + 3)) * exp(-dot(off, off) / (size * size)) * (k == 0 ? 0.35 + 1.5 * mag : k == 1 ? 0.10 + 0.5 * mag : 0.05);
    }
    // The galaxy, with its dark lanes. Brightest towards its middle.
    vec3 pole = vec3(-0.0868, 0.4971, 0.8633), mid = vec3(-0.0545, -0.9938, -0.0965);
    float band = dot(d, pole), core = max(dot(d, mid), 0.0);
    float cloud = fbm3(d * 5.0 + 3.0, 6), lane = fbm3(d * vec3(7.0) + 21.0, 6);
    float glow = exp(-band * band * mix(55.0, 18.0, core * core)) * (0.35 + 1.5 * pow(core, 3.0));
    glow *= smoothstep(0.22, 0.75, cloud) * (1.0 - 0.85 * smoothstep(0.42, 0.60, lane) * exp(-band * band * 160.0));
    c += mix(vec3(0.60, 0.68, 0.95), vec3(1.0, 0.80, 0.58), core) * glow * 0.055;
    return c;
}

vec3 sunGlow(float c, float size) {          // around the Sun as the lens sees it
    float off = acos(clamp(c, -1.0, 1.0)) / size;
    return vec3(1.0, 0.95, 0.88) * (0.9 * pow(max(c, 0.0), 1800.0) + 0.04 * pow(max(c, 0.0), 160.0)) + vec3(1.0, 0.75, 0.5) * 0.5 / (1.0 + off * off * 0.25) * step(0.02, size);
}

// ---- the ground we fly over or stand on ----
vec3 near(vec3 dir, float t, bool local) {
    vec3 rel = dir * t, up = upAt(rel), v = -dir;
    vec2 q = uCamPos.xz + rel.xz;
    vec3 body = uGlobe * up;
    float foot = t * uPixel, slant = min(foot / max(0.05, abs(dot(up, dir))), foot * 8.0);
    float blend = local ? smoothstep(40000.0, 24000.0, length(q)) : 0.0;
    float footU = slant / R;
    vec3 sun = sunlightAt(0.0, up), amb = skyAmbient(0.0, up);

    // The globe: its map, and craters finer than the map shows
    vec3 far = mapOf(uKind, body, footU);
    float ray = 0.0;
    vec3 bumps = vec3(0.0);
    if (blend < 1.0) {
        float share = uKind == 5 ? 0.16 : 0.80;
        float size = 90000.0;
        for (int i = 0; i < 8; ++i) { bumps += pits(body * R + float(i) * 977.0, size, share, slant, ray); size *= 0.46; }
        float e = max(slant, 900.0) / R;                        // rough ground between them
        vec3 a = normalize(cross(body, vec3(0.31, 0.2, 0.93))), b = cross(body, a);
        float g0 = fbm3(body * R / 26000.0, 6), ga = fbm3((body + a * e) * R / 26000.0, 6), gb = fbm3((body + b * e) * R / 26000.0, 6);
        bumps += (a * (ga - g0) + b * (gb - g0)) / (e * R) * (uKind == 5 ? 6500.0 : 6500.0);
    }
    bumps *= 1.5;
    vec3 n = normalize(up - transpose(uGlobe) * (bumps - body * dot(bumps, body)));
    vec3 farAlbedo = uKind == 5 ? mix(vec3(dot(far, vec3(0.33))), far, 0.62) * vec3(0.92, 1.0, 1.05) * (0.8 + 0.4 * fbm3(body * R / 9000.0, 5)) : far * 0.34 * (1.0 + 1.6 * ray);
    vec3 albedo = farAlbedo;
    float lit = 1.0;
    if (blend > 0.0) {
        float cell, h = ground(q, cell);
        float e = max(cell, slant * 0.7);
        vec2 g = vec2(ground(q + vec2(e, 0.0)) - ground(q - vec2(e, 0.0)), ground(q + vec2(0.0, e)) - ground(q - vec2(0.0, e))) / (2.0 * e);
        float slope = length(g);
        // Grit finer than the maps
        float fine = 0.0, sharp = sqrt(foot * slant), stone = 0.0, stoneTone = 0.5, shaded = 0.0;
        vec2 away = -uSun.xz / max(length(uSun.xz), 0.05);
        vec2 f = vec2(0.0);
        for (int i = 0; i < 6; ++i) {
            float size = (i == 0 ? 2.6 : i == 1 ? 0.83 : i == 2 ? 0.27 : i == 3 ? 0.09 : i == 4 ? 0.032 : 0.011);
            float k = smoothstep(0.8, 3.0, size / sharp);
            if (k <= 0.0) break;
            mat2 m = mat2(0.8, 0.6, -0.6, 0.8);
            vec2 p = (i % 2 == 0 ? m * q : q) / size;
            float w = noise2(p), wx = noise2(p + vec2(0.35, 0.0)), wz = noise2(p + vec2(0.0, 0.35));
            vec2 d = vec2(wx - w, wz - w) / 0.35;
            if (i % 2 == 0) d = d * m;
            f += d * k * (i == 0 ? 0.10 : i < 3 ? 0.17 : 0.24);
            fine += (w - 0.5) * k * 0.25;
            // Stones: rough lumps that stick out, and the shadow each one throws
            if (i > 0 && i < 5) {
                vec2 pc = floor(p * 0.9), pf = fract(p * 0.9) - 0.5 - 0.42 * (vec2(hash3(ivec3(pc, i)), hash3(ivec3(pc, i + 9))) - 0.5);
                float pick = hash3(ivec3(pc, i + 29)), rr = 0.07 + 0.15 * hash3(ivec3(pc, i + 19));
                float seen = smoothstep(1.5, 5.0, rr * size / sharp);
                if (seen > 0.0 && pick > (uKind == 5 ? 0.66 : 0.82)) {
                    vec2 w2 = i % 2 == 0 ? m * away : away;
                    float turn = pick * 77.0, wob = 1.0 + 0.22 * sin(atan(pf.y, pf.x) * 3.0 + turn) + 0.10 * sin(atan(pf.y, pf.x) * 7.0 - turn);
                    vec2 sq = pf * vec2(1.0 + 0.5 * fract(pick * 31.0), 1.0);
                    float pd = length(sq) / (rr * wob);
                    if (pd < 1.0) {
                        vec2 lump = pf / rr * (0.5 + 1.5 * pd * pd) + (vec2(noise2(p * 9.0 + turn), noise2(p * 9.0 - turn)) - 0.5) * 1.2;
                        if (i % 2 == 0) lump = lump * m;
                        f = mix(f, -lump, seen);
                        stone = max(stone, seen * smoothstep(1.0, 0.86, pd)); stoneTone = fract(pick * 53.0); shaded *= 1.0 - seen;
                    } else {
                        float along = dot(pf, w2), across = abs(dot(pf, vec2(-w2.y, w2.x)));
                        if (along > 0.0) shaded = max(shaded, seen * smoothstep(rr, rr * 0.7, across) * smoothstep(rr * 2.7, rr * 1.4, along));
                    }
                }
            }
        }
        if (uKind != 5) f *= mix(0.55, 1.0, stone);         // moon dust lies softer
        // Wheel marks
        vec2 tu = (q - uTracksAt) / 102.4 + 0.5;
        float track = 0.0;
        if (all(greaterThan(tu, vec2(0.01))) && all(lessThan(tu, vec2(0.99))) && slant < 0.8) {
            float te = 1.0 / 1024.0;
            track = texture(uTracks, tu).r;
            f = mix(f, f * 0.3, track);
            f -= vec2(texture(uTracks, tu + vec2(te, 0.0)).r - texture(uTracks, tu - vec2(te, 0.0)).r, texture(uTracks, tu + vec2(0.0, te)).r - texture(uTracks, tu - vec2(0.0, te)).r) * 0.35;
        }
        vec3 east = normalize(cross(up, vec3(0.0, 0.0, 1.0))), south = cross(east, up);
        vec3 nl = normalize(up - (vec3(g.x, 0.0, g.y) + vec3(f.x, 0.0, f.y)));
        n = normalize(mix(n, nl, blend));

        float patch1 = detail(q, 310.0, slant) * 0.6 + detail(q.yx + 31.0, 47.0, slant) * 0.4, patch2 = detail(q + 91.0, 9.0, slant);
        vec3 a;
        if (uKind == 5) {
            vec3 dust = mix(vec3(0.40, 0.205, 0.105), vec3(0.52, 0.30, 0.165), patch1);
            vec3 sand = vec3(0.20, 0.125, 0.085), rock = mix(vec3(0.20, 0.105, 0.065), vec3(0.34, 0.185, 0.11), detail(q, 21.0, slant));
            a = mix(dust, sand, smoothstep(0.50, 0.75, patch2 * 0.5 + patch1 * 0.6) * 0.45);
            // Hard and soft layers in the cliffs
            float bed = h + 22.0 * noise2(q / 420.0) + 5.0 * noise2(q / 60.0);
            float layer = noise2(vec2(bed * 0.05, 0.5)) * 0.5 + noise2(vec2(bed * 0.17, 4.5)) * 0.32 + noise2(vec2(bed * 0.8, 8.5)) * 0.18;
            vec3 cliff = mix(rock * 0.75, mix(vec3(0.50, 0.33, 0.21), vec3(0.42, 0.20, 0.11), noise2(vec2(bed * 0.07, 2.5))), smoothstep(0.35, 0.65, layer) * (0.35 + 0.5 * noise2(q / 130.0 + bed * 0.02)));
            a = mix(a, cliff, smoothstep(0.30, 0.75, slope + 0.25 * (patch2 - 0.5)));
        } else {
            a = mix(vec3(0.105, 0.102, 0.098), vec3(0.165, 0.160, 0.150), patch1 * 0.6 + patch2 * 0.4);
            a = mix(a, vec3(0.21, 0.205, 0.195), smoothstep(0.30, 0.75, slope) * 0.7);      // fresh ground on steep slopes
        }
        a *= 1.0 + fine * 0.8;
        vec3 rubble = uKind == 5 ? mix(vec3(0.13, 0.085, 0.07), vec3(0.42, 0.25, 0.16), stoneTone) : mix(vec3(0.10), vec3(0.24, 0.235, 0.225), stoneTone);
        a = mix(a, rubble, stone * 0.85);
        a *= 1.0 - 0.38 * track;
        // Swept clean under the engines
        float blown = uShip.z * smoothstep(26.0, 3.0, length(q - uShip.xy) + 7.0 * noise2(q / 3.0) + 3.0 * noise2(q * 1.3));
        a = mix(a, a * (uKind == 5 ? vec3(0.60, 0.56, 0.55) : vec3(1.35)), blown);
        albedo = mix(farAlbedo, a, blend);

        // Shadow of the land: walk towards the Sun over the height maps
        float elev = dot(up, uSun);
        if (elev > 0.0) {
            float s = max(cell * 1.5, slant * 1.5);
            vec3 start = rel + up * (0.02 + 0.3 * cell * 0.1);
            float s0 = altitudeOf(start);
            for (int i = 0; i < 34; ++i) {
                vec3 p = start + uSun * s;
                float alt = altitudeOf(p);
                if (alt > uTop) break;
                float gap = alt - ground(uCamPos.xz + p.xz);
                lit = min(lit, 0.5 + 0.5 * gap / (s * 0.006 + 0.02));
                if (lit <= 0.0) { lit = 0.0; break; }
                s += max(gap * 0.7, s * 0.16);
            }
            lit = mix(1.0, lit, blend);
        }
        lit *= 1.0 - 0.85 * shaded * (1.0 - track);
        lit *= shadowAt(rel + n * 0.05, 0.0005) * smokeShade(rel);
    }
    float mu0 = max(dot(n, uSun), 0.0) * smoothstep(-0.03, 0.03, dot(up, uSun) + 0.02), mu = max(dot(n, v), 0.02);
    vec3 color;
    if (uKind == 5) color = albedo * (sun * mu0 * lit * 4.3 + amb * (0.55 + 0.45 * n.y));
    else {
        color = albedo * sun * lit * dusty(mu0, mu, dot(v, uSun)) * 1.45 * 4.3 * mix(1.0, clamp(mu0 / max(dot(up, uSun), 0.08), 0.0, 2.2), 0.65);
        color += albedo * (sun * max(dot(up, uSun), 0.0) * 0.10 * uGroundTint * 4.0 + amb);       // light from the ground around
    }
    color += albedo * fireLight(rel, n, 0.15, 600.0);
    return color;
}

void main() {
    vec2 s = vUv * 2.0 - 1.0;
    vec3 raw = uForward + uRight * s.x + uUpv * s.y, dir = normalize(raw);
    float alongView = 1.0 / length(raw);
    vec3 color = vec3(0.0);
    float tEnd = 1e30;
    bool hit = false, local = false;
    bool solid = uKind == 1 || uKind == 4 || uKind == 5;
    bool close = uKind > 0 && uCamH < 6.0 * R;

    if (close && solid) {
        vec2 g = shell(dir, 0.0);
        hit = g.x <= g.y && g.x > 0.0;
        tEnd = hit ? g.x : 1e30;
        if (uTerrainOn > 0.5 && uCamH < 400000.0) {
            // Walk along the ray through the layer that holds hills
            vec2 lid = shell(dir, uTop);
            bool under = uCamH < uTop;
            float t = under ? 0.05 : lid.x, stop = lid.x > lid.y || (!under && lid.x < 0.0) ? -1.0 : lid.y;
            vec2 deep = shell(dir, uLow - 5.0);
            if (deep.x <= deep.y && deep.x > 0.0) stop = min(stop, deep.x);
            if (length(uCamPos.xz) < 90000.0 || !under) {
                float before = t;
                if (stop > 0.0) for (int i = 0; i < 300 && t < stop; ++i) {
                    vec3 p = dir * t;
                    vec2 q = uCamPos.xz + p.xz;
                    float r = length(q);
                    if (r > 64000.0 && dot(q, dir.xz) > 0.0) break;
                    float gap = altitudeOf(p) - ground(q);
                    if (gap < 0.0) {
                        float a = before, b = t;
                        for (int k = 0; k < 7; ++k) { float m = 0.5 * (a + b); if (altitudeOf(dir * m) < ground(uCamPos.xz + (dir * m).xz)) b = m; else a = m; }
                        tEnd = b; hit = local = true;
                        break;
                    }
                    before = t;
                    t += max(gap * 0.7, t * mix(mix(0.07, 0.011, smoothstep(120.0, 400.0, t)), 0.06, smoothstep(190.0, 260.0, float(i))) + 0.01);   // small steps in the distance, so that ridges keep their edges
                }
                if (!local && hit && length(uCamPos.xz + dir.xz * tEnd) < 40000.0) local = true;
            }
        }
        if (hit) color = near(dir, tEnd, local);
    }

    vec3 behind = vec3(0.0);
    if (!hit) {
        vec3 sky = uToSky * dir;
        behind = stars(sky);
        float nearest = 1e30;
        // The other worlds, nearest first wins
        for (int i = 0; i < uBodies; ++i) {
            vec3 m = uBody[i].xyz;
            float r = uBody[i].w, b = dot(m, dir), far = length(m);
            int kind = uBodyKind[i];
            if (kind == 0) behind += sunGlow(b / far, r / far);
            vec3 off = m - dir * b;
            float miss = length(off) / r, px = far * uPixel / r;     // pixel size over the radius
            if (b < 0.0 && far > r) continue;
            vec4 ring = vec4(0.0), front = vec4(0.0);
            vec3 axis = transpose(uBodyAxes[i])[1];
            if (kind == 7 && px < 1.0) ring = rings(dir, m / r, axis, normalize(uSun), 1e30);
            float cover = clamp((1.0 - miss) / max(px, 1e-6) + 0.5, 0.0, 1.0);
            if (cover > 0.0 && px < 0.8) {
                float t = b - sqrt(max(r * r - miss * miss * r * r, 0.0));
                vec3 up = normalize(dir * t - m);
                vec3 sun = kind == 0 ? up : i > 0 && uBodyKind[0] == 0 ? normalize(uBody[0].xyz - m) : uSun;
                vec3 c = globe(kind, uBodyAxes[i] * up, -dir, up, sun, px / max(dot(up, -dir), 0.12), uBodyAxes[i]);
                if (kind == 7) {       // shadow of the rings on the clouds
                    float k = dot(up, axis) / dot(sun, axis);
                    if (k < 0.0) c *= 1.0 - 0.75 * ringAt(length(up - sun * k));
                    front = rings(dir, m / r, axis, sun, t / r);
                }
                if (t < nearest) { behind = mix(behind, c, cover); nearest = t; }
                behind = behind * (1.0 - front.a) + front.rgb;
            } else {
                behind = behind * (1.0 - ring.a) + ring.rgb;
                if (px >= 0.8 && kind != 0) behind += vec3(1.0, 0.95, 0.85) * exp(-miss * miss * r * r / (far * far * uPixel * uPixel) * 0.7) * min(4.0, 6.0 / px + 0.6);
                // Thin glow of air round the edge
                float edge = kind == 3 ? 0.030 : kind == 2 ? 0.02 : 0.0;
                if (edge > 0.0 && px < 0.5) behind += vec3(0.25, 0.50, 1.0) * exp(-(miss - 1.0) / edge * 2.0) * smoothstep(-0.3, 0.4, dot(normalize(-off), uSun)) * 1.2;
            }
        }
    }
    vec3 T;
    vec3 air = close ? airLight(dir, hit ? tEnd : 1e9, 12, T) : vec3(0.0);
    if (!close) T = vec3(1.0);
    if (!hit) {
        behind *= mix(1.0, smoothstep(0.05, 0.0, dot(air, vec3(0.33))), 0.999 * step(dot(behind, vec3(0.33)), 2.0));
        color = behind;
    }
    color = color * T + air;
    gl_FragDepth = hit ? max(logDepth(tEnd * alongView), uClear) : 1.0;
    outColor = vec4(max(color, vec3(0.0)), 1.0);
}
