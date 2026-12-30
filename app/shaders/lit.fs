#ifndef WORLD
const vec3 uGroundTint = vec3(0.3, 0.25, 0.2);
#endif
in vec3 vPos;
in vec3 vLocal;
in vec3 vNormal;
in vec3 vNormalLocal;
in vec2 vUv;
in vec2 vMat;
in vec4 vColor;
uniform sampler2D uDecal;
uniform vec4 uScars[6];      // hits on this part: local position, radius
uniform int uScarCount;
uniform vec4 uGaps[4];       // where tiles have come off: local position, radius
uniform int uGapCount;
uniform float uSoot;         // 0..1
uniform float uHeat;         // skin temperature, K
uniform float uThrottle;     // engine glow
uniform vec3 uWind;
uniform float uPlasma;       // > 0 when drawing the re-entry glow
uniform float uLamp;
uniform sampler2D uDepth;     // solid scene, for the glow pass
uniform float uFrost;         // ice on the cold tanks, 0..1
uniform vec4 uTint;           // a colour painted over it, and how thick
uniform float uFixed;         // 1 for what belongs to the base: plants, roads. None of that grows inside the hall
uniform vec4 uHall;           // on, height, between lamps, nothing around but lamps
uniform vec4 uHallBox;        // x from, x to, z from, z to, measured from uHallAt
uniform vec3 uHallAt;
uniform vec3 uDoor;           // z from, z to, height, in the wall at x to
uniform vec3 uKeyDir;         // where most of the lamp light comes from
out vec4 outColor;

const vec3 LAMPS = vec3(1.0, 0.93, 0.82);
// What a shiny thing at p sees of the hall in direction r
vec3 hallAround(vec3 r, vec3 p, float rough, vec3 daylight) {
    vec3 lo = vec3(uHallBox.x, 0.0, uHallBox.z), hi = vec3(uHallBox.y, uHall.y, uHallBox.w);
    vec3 t = max((lo - p) / r, (hi - p) / r);
    float d = min(t.x, min(t.y, t.z));
    vec3 q = p + r * d;
    float soft = 0.01 + rough * rough * 0.5;
    vec3 wall = LAMPS * mix(0.16, 0.42, smoothstep(0.0, 0.8, q.y / uHall.y));
    vec3 c;
    if (d == t.y) {
        if (r.y > 0.0) {
            vec2 e = vec2(abs(fract((uHallBox.y - q.x) / uHall.z + 0.5) - 0.5), abs(fract((q.z - uHallBox.z) / uHall.z) - 0.5));
            float on = (1.0 - smoothstep(0.05 - soft * 0.5, 0.05 + soft, e.x)) * (1.0 - smoothstep(0.21 - soft * 0.5, 0.21 + soft, e.y));
            c = LAMPS * (0.10 + 11.0 * on / (1.0 + 7.0 * soft));
        } else c = LAMPS * 0.26;
    } else c = wall * (d == t.x ? 1.0 : 0.85);
    if (uHall.w < 0.5) {
        float z = smoothstep(uDoor.x - 6.0 * soft, uDoor.x + 6.0 * soft, q.z) * (1.0 - smoothstep(uDoor.y - 6.0 * soft, uDoor.y + 6.0 * soft, q.z));
        c = mix(c, daylight, z * (1.0 - smoothstep(uDoor.z - 6.0 * soft, uDoor.z + 6.0 * soft, q.y)) * step(0.0, r.x) * smoothstep(0.6, 1.0, d / max(t.x, 0.01)));
    }
    return c;
}

vec3 blackbody(float t) {    // rough glow colour, zero below about 750 K
    float x = max(0.0, (t - 750.0) / 1000.0);
    return vec3(1.0, 0.22 + 0.25 * min(x, 1.6), 0.04 + 0.12 * x * x) * x * x * 6.0;
}
float hexTiles(vec2 p, out vec2 id, out vec2 centre) {
    vec2 s = vec2(1.0, 1.7320508);
    vec4 c = floor(vec4(p, p - vec2(0.5, 1.0)) / s.xyxy) + 0.5;
    vec4 h = vec4(p - c.xy * s, p - (c.zw + 0.5) * s);
    bool a = dot(h.xy, h.xy) < dot(h.zw, h.zw);
    vec2 q = abs(a ? h.xy : h.zw);
    id = a ? c.xy : c.zw + 7.5;
    centre = p - (a ? h.xy : h.zw);
    return 0.5 - max(dot(q, s * 0.5), q.x);
}
// Bend the normal by a height field sampled around the point.
vec3 bump(vec3 n, vec3 p, float size, float amount) {
    float e = 0.25 * size;
    float h0 = noise3(p / size);
    vec3 g = vec3(noise3((p + vec3(e, 0, 0)) / size), noise3((p + vec3(0, e, 0)) / size), noise3((p + vec3(0, 0, e)) / size)) - h0;
    return normalize(n - (g - n * dot(g, n)) * amount / 0.25);
}

void main() {
    float dist = length(vPos);
    vec3 dir = vPos / dist, v = -dir;
    gl_FragDepth = logDepth(dot(vPos, uForward));
    if (uFixed > 0.5 && uHall.x > 0.5) {
        vec3 q = vPos + uCamPos - uHallAt;
        if (q.x > uHallBox.x - 12.0 && q.x < uHallBox.y + 22.0 && q.z > uHallBox.z - 12.0 && q.z < uHallBox.w + 12.0) discard;
    }
    vec3 n = normalize(vNormal);
    if (dot(n, v) < 0.0) n = -n;     // seen from inside (engine bells, canopies)

    if (uPlasma > 0.0) {
        if (texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r < gl_FragDepth) discard;
        float facing = dot(n, uWind);
        float rim = pow(1.0 - abs(dot(n, v)), 2.0);
        float flick = noise3(vLocal * vec3(1.5, 0.7, 1.5) + uWind * uTime * -26.0);
        float front = smoothstep(-0.15, 0.95, facing);
        vec3 c = mix(vec3(1.0, 0.16, 0.04), vec3(1.0, 0.42, 0.18), front * front);
        c = mix(c, vec3(0.75, 0.45, 1.0), 0.25 * (1.0 - front));
        outColor = vec4(c * uPlasma * (front * front * 0.34 + rim * front * 0.7 + 0.01) * (0.55 + 0.7 * flick), 0.0);
        return;
    }

    int mat = int(vColor.a * 255.0 + 0.5);
    float pixel = max(fwidth(vLocal.x), max(fwidth(vLocal.y), fwidth(vLocal.z)));   // metres per pixel
    float wet = 0.0, coat = 0.0, leaf = 0.0;
    vec3 albedo = pow(vColor.rgb, vec3(2.2));
    float metal = vMat.x, rough = vMat.y;
    vec3 emit = vec3(0.0);
    float fine = smoothstep(0.03, 0.004, fwidth(vUv.y));   // drop tiny lines when far away

    if (mat == 6) mat = vNormalLocal.z > 0.12 ? 2 : 1;       // ship: tiles on the belly only
    if (mat == 1 || mat == 8 || mat == 12) {
        coat = 1.0;
        if (mat == 8) {
            float ink = texture(uDecal, vUv).a;
            if (ink < 0.02) discard;     // only the logo itself, so the panels show round it
            albedo = mix(albedo, vec3(0.012), ink);
        } else {
            // Welded rings, vertical seams, rivets and slightly mismatched panels
            vec2 cell = vec2(vUv.x / 3.14, vUv.y / 1.85);
            vec2 f = abs(fract(cell) - 0.5);
            float line = max(smoothstep(0.492, 0.498, f.y), smoothstep(0.494, 0.499, f.x));
            float tone = hash3(ivec3(floor(cell), 3));
            albedo *= 0.95 + 0.07 * tone;
            albedo *= 1.0 - 0.5 * line * fine;
            vec2 rv = abs(fract(vec2(vUv.x / 0.157, cell.y)) - vec2(0.5, 0.5));
            float rivet = smoothstep(0.30, 0.18, length(vec2(rv.x, (0.472 - rv.y) * 11.8))) * smoothstep(0.012, 0.004, pixel);
            albedo *= 1.0 - 0.22 * rivet;
            rough = clamp(rough + (tone - 0.5) * 0.10, 0.05, 1.0);
            float streak = noise2(vec2(vUv.x * 2.5, vUv.y * 0.10)) * 0.6 + noise2(vec2(vUv.x * 9.0, vUv.y * 0.25)) * 0.4;
            albedo *= 0.88 + 0.17 * streak;
            n = normalize(n + 0.012 * (noise2(vUv * 0.9) - 0.5) * vec3(0.0, 1.0, 0.0));   // faint oil-canning
        }
        if (mat == 12 && uFrost > 0.0) {   // rime on the cold tank, thicker in patches and thin at the ends
            float k = noise3(vLocal * vec3(0.9, 0.35, 0.9)) * 0.6 + noise3(vLocal * vec3(4.0, 1.4, 4.0)) * 0.4;
            float ice = smoothstep(0.36, 0.62, k + 0.10) * uFrost;
            albedo = mix(albedo, vec3(0.80, 0.85, 0.90) * (0.86 + 0.2 * noise3(vLocal * 11.0)), ice * 0.8);
            rough = mix(rough, 0.95, ice); coat *= 1.0 - ice;
        }
    } else if (mat == 2) {
        vec2 id, mid;
        float e = hexTiles(vUv * 2.6, id, mid);
        float tone = hash3(ivec3(floor(id * 2.0), 9));
        albedo = vec3(0.020, 0.021, 0.024) * (0.7 + 0.9 * tone);
        albedo = mix(albedo, vec3(0.055), smoothstep(0.035, 0.0, e) * fine * 1.4);
        rough = 0.55 + 0.2 * tone; metal = 0.0;
        // Whole tiles are missing: bare steel with glue left on it, set back behind its neighbours
        mid /= 2.6;
        float r = length(vLocal.xz), bare = 0.0;
        vec3 at = vec3(cos(mid.x / 3.0) * r, mid.y, sin(mid.x / 3.0) * r);
        for (int i = 0; i < uGapCount; ++i)
            bare = max(bare, step(length(at - uGaps[i].xyz), uGaps[i].w * (0.55 + 0.75 * hash3(ivec3(floor(id * 2.0), 31 + i)))));
        if (bare > 0.0) {
            float glue = noise3(vLocal * 9.0) * 0.6 + noise3(vLocal * 27.0) * 0.4;
            albedo = mix(vec3(0.50, 0.49, 0.47), vec3(0.30, 0.09, 0.045), smoothstep(0.42, 0.62, glue));
            albedo *= mix(0.12, 1.0, smoothstep(0.02, 0.09, e));      // shadow of the tiles around it
            rough = 0.5; metal = 0.35;
            emit += blackbody(uHeat * 1.25) * 1.6;                    // the heat gets in here first
        }
    } else if (mat == 3) {
        float rib = abs(fract(atan(vLocal.z, vLocal.x) * 14.0) - 0.5) * 2.0;     // cooling channels
        albedo *= mix(1.0, 0.72 + 0.5 * rib, smoothstep(0.02, 0.005, pixel));
        albedo = mix(albedo, albedo * vec3(0.75, 0.62, 0.95), smoothstep(0.25, 0.75, noise3(vec3(vLocal.y * 3.0, 0.0, 2.0))) * 0.6);   // heat tint
        emit += vec3(1.0, 0.26, 0.05) * uThrottle * smoothstep(0.9, 0.0, vUv.y) * 2.6;
    } else if (mat == 4) {
        emit += vec3(1.0, 0.72, 0.38) * 0.9;
    } else if (mat == 5) {
        float k = noise3(vLocal * 0.35) * 0.5 + noise3(vLocal * 1.7) * 0.3 + noise3(vLocal * 6.0) * 0.2;
        albedo *= 0.55 + 0.85 * k;
        float run = noise3(vLocal * vec3(1.6, 0.09, 1.6));                       // rain streaks
        albedo *= 1.0 - 0.35 * smoothstep(0.55, 0.85, run) * (1.0 - abs(vNormalLocal.y));
        if (pixel < 0.12) n = bump(n, vLocal, 0.5, 0.05);
    } else if (mat == 7) {
        emit += albedo * uLamp * 14.0;
    } else if (mat == 9) {           // leaves and bushes: ragged edges, light through the leaves
        float k = noise3(vLocal * 3.1) * 0.55 + noise3(vLocal * 9.0) * 0.45;
        if (pixel < 0.5 && k < 0.30 + 0.35 * (1.0 - abs(dot(n, v)))) discard;
        albedo *= 0.45 + 1.1 * k;
        n = normalize(n + (vec3(noise3(vLocal * 5.0), noise3(vLocal * 5.0 + 40.0), noise3(vLocal * 5.0 + 80.0)) - 0.5) * 1.3);
        leaf = 1.0;
    } else if (mat == 10) {          // ribbed metal cladding
        vec3 a = abs(vNormalLocal);
        float across = a.x > a.z ? vLocal.z : vLocal.x;
        float rib = fract(across / 0.9);
        float seen = smoothstep(0.35, 0.08, pixel);
        vec3 side = a.x > a.z ? vec3(0, 0, 1) : vec3(1, 0, 0);
        if (a.y < 0.5) n = normalize(n + side * cos(rib * 6.2832) * 0.28 * seen);
        vec2 sheet = vec2(across / 7.2, vLocal.y / 9.0);
        albedo *= 0.88 + 0.16 * hash3(ivec3(floor(sheet), 11));
        vec2 f = abs(fract(sheet) - 0.5);
        albedo *= 1.0 - 0.35 * max(smoothstep(0.490, 0.498, f.x), smoothstep(0.492, 0.498, f.y)) * smoothstep(0.3, 0.05, pixel);
        albedo *= 1.0 - 0.30 * smoothstep(0.5, 0.9, noise3(vLocal * vec3(0.8, 0.05, 0.8)));
    } else if (mat == 11) {          // painted steelwork with some rust
        float k = noise3(vLocal * 0.9) * 0.6 + noise3(vLocal * 5.0) * 0.4;
        albedo = mix(albedo * (0.75 + 0.5 * k), vec3(0.13, 0.055, 0.025), smoothstep(0.62, 0.78, k) * 0.6);
    } else if (mat == 14) {          // loose rock: lumpy, dusty on top
        float k = noise3(vLocal * 2.3) * 0.5 + noise3(vLocal * 7.0) * 0.3 + noise3(vLocal * 23.0) * 0.2;
        n = bump(bump(n, vLocal, 0.45, 0.22), vLocal, 0.10, 0.07);
        albedo *= 0.55 + 0.9 * k;
        albedo = mix(albedo, uGroundTint, smoothstep(0.35, 0.9, n.y + 0.4 * (k - 0.5)) * 0.65);
        rough = 1.0;
    } else if (mat == 15) {          // gold foil
        n = normalize(n + (vec3(noise3(vLocal * 11.0), noise3(vLocal * 11.0 + 31.0), noise3(vLocal * 11.0 + 67.0)) - 0.5) * 0.9);
    } else if (mat == 16) {          // solar cells: small squares in strings, held by a pale frame
        vec2 cell = vUv / 0.18, f = abs(fract(cell) - 0.5);
        float seen = smoothstep(0.09, 0.03, pixel);
        float line = max(f.x, f.y);
        albedo *= 0.80 + 0.35 * mix(0.5, hash3(ivec3(floor(cell), 5)), seen);
        albedo = mix(albedo, vec3(0.34, 0.30, 0.24), smoothstep(0.44, 0.49, line) * seen * 0.7);
        vec2 strip = abs(fract(vUv / vec2(2.3, 1.08)) - 0.5);
        albedo = mix(albedo, vec3(0.40, 0.36, 0.30), max(smoothstep(0.482, 0.490, strip.x), smoothstep(0.470, 0.485, strip.y)) * smoothstep(0.35, 0.08, pixel) * 0.8);
        n = normalize(n + 0.03 * (noise2(vUv * vec2(0.4, 0.9)) - 0.5) * vec3(1.0, 1.0, 1.0));
        coat = vColor.b > vColor.r ? 1.0 : 0.0;
    } else if (mat == 17) {          // quilted cloth panels over the pressure shell
        vec2 cell = vec2(vUv.x / 1.05, vUv.y / 1.30);
        vec2 f = abs(fract(cell) - 0.5);
        float seen = smoothstep(0.05, 0.012, pixel), tone = hash3(ivec3(floor(cell), 13));
        albedo *= 0.84 + 0.18 * tone;
        albedo *= 1.0 - 0.45 * max(smoothstep(0.478, 0.492, f.x), smoothstep(0.482, 0.494, f.y)) * smoothstep(0.12, 0.03, pixel);
        vec2 q = fract(vUv / 0.21) - 0.5;
        n = normalize(n + (vec3(noise3(vLocal * 3.7), noise3(vLocal * 3.7 + 31.0), noise3(vLocal * 3.7 + 67.0)) - 0.5) * 0.16 * seen);
        albedo *= 1.0 - 0.10 * smoothstep(0.36, 0.5, max(abs(q.x), abs(q.y))) * seen;
    } else if (mat == 13) {          // dark glazing
        coat = 1.0;
        vec2 cell = floor(vec2(vLocal.x + vLocal.z, vLocal.y) / vec2(2.4, 3.0));
        emit += vec3(1.0, 0.70, 0.40) * step(0.66, hash3(ivec3(cell, 21))) * uLamp * uLamp * 0.38;
    }

    albedo = mix(albedo, uTint.rgb, uTint.a);
    metal *= 1.0 - uTint.a; rough = mix(rough, 0.55, uTint.a);
    // Soot creeping up from the engines, and the marks of whatever hit us
    float dirt = noise3(vLocal * vec3(1.2, 0.25, 1.2));
    albedo *= 1.0 - uSoot * smoothstep(14.0, 0.0, vLocal.y) * (0.35 + 0.6 * dirt);
    for (int i = 0; i < uScarCount; ++i) {
        float d = length(vLocal - uScars[i].xyz) / uScars[i].w;
        d += (noise3(vLocal * 2.6 / max(uScars[i].w, 0.4)) - 0.5) * 0.75;
        float burn = smoothstep(1.9, 0.75, d);
        albedo = mix(albedo, vec3(0.012), burn * 0.93);
        rough = mix(rough, 0.95, burn); metal = mix(metal, 0.0, burn);
        emit += vec3(1.0, 0.30, 0.05) * smoothstep(0.75, 0.4, d) * smoothstep(0.05, 0.4, d) * (1.4 + 1.2 * noise3(vLocal * 6.0 + uTime));
        if (d < 0.42) albedo = vec3(0.001);
    }
    float side = clamp(0.35 + 0.75 * dot(n, uWind), 0.0, 1.0);
    emit += blackbody(uHeat) * side;

    float h = altitudeOf(vPos);
    vec3 up = upAt(vPos);
    vec3 sun = sunlightAt(h, up), amb = skyAmbient(h, up);
    vec3 inHall = vPos + uCamPos - uHallAt;
    if (uHall.x > 0.5 && (uHall.w > 0.5 || (inHall.x > uHallBox.x - 0.6 && inHall.x < uHallBox.y + 0.4 && inHall.z > uHallBox.z - 0.6 && inHall.z < uHallBox.w + 0.6 && inHall.y < uHall.y + 0.6))) {
        if (mat == 10) rough = 0.85;
        vec3 f0 = mix(vec3(0.04), albedo, metal), H = normalize(v + uKeyDir), outside = amb * 2.6 + sun * 0.35;
        float a = max(rough * rough, 0.01), nh = max(dot(n, H), 0.0), nv = max(dot(n, v), 0.02), key = max(dot(n, uKeyDir), 0.0);
        if (key > 0.0) key *= shadowSharp(vPos + n * (0.03 + 0.0007 * dist), 0.0004);
        float D = nh * nh * (a * a - 1.0) + 1.0;
        vec3 F = f0 + (1.0 - f0) * pow(1.0 - max(dot(v, H), 0.0), 5.0);
        vec3 light = LAMPS * (1.15 * key + mix(0.26, 0.62, 0.5 + 0.5 * n.y));       // the lamps, and what floor and walls send back
        if (uHall.w < 0.5) {                                                        // daylight through the door
            vec3 to = vec3(uHallBox.y, uDoor.z * 0.45, 0.5 * (uDoor.x + uDoor.y)) - inHall;
            float area = uDoor.z * (uDoor.y - uDoor.x), far = dot(to, to);
            to /= sqrt(far);
            light += outside * area * max(to.x, 0.0) * max(dot(n, to) * 0.8 + 0.2, 0.0) / (3.1416 * far + area);
        }
        light *= mix(1.0, 0.62, exp(-max(inHall.y, 0.0) * 0.55) * (1.0 - max(n.y, 0.0)));      // darker in the corner between wall and floor
        vec3 c = (1.0 - metal) * albedo * light + min(a * a / (PI * D * D) * 0.25, 12.0) * F * LAMPS * key;
        vec3 r = reflect(-v, n), Fr = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - nv, 5.0);
        r += vec3(1e-4);
        c += hallAround(r, inHall, max(rough, 0.28), outside * 1.4) * Fr * mix(1.0, 0.6, rough);
        if (coat > 0.0) c += hallAround(r, inHall, 0.30, outside * 1.4) * (0.04 + 0.96 * pow(1.0 - nv, 5.0)) * 0.6 * coat;
        c += (albedo * 0.8 + f0 * 0.4) * fireLight(vPos, n, 0.25, 2.0) + emit;
        outColor = vec4(max(c, vec3(0.0)), 1.0);
        return;
    }
    float ndl = max(leaf > 0.0 ? dot(n, uSun) * 0.55 + 0.45 : dot(n, uSun), 0.0);
    float lit = ndl > 0.0 ? (uHall.x > 0.5 ? shadowBase(vPos + n * (0.06 + 0.0007 * dist), 0.0004) : shadowAt(vPos + n * (0.06 + 0.0007 * dist), 0.0004)) : 0.0;
    if (h < 60.0) lit *= smokeShade(vPos);
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 H = normalize(v + uSun);
    float a = max(rough * rough, 0.004), nh = max(dot(n, H), 0.0), nv = max(dot(n, v), 0.02);
    float D = nh * nh * (a * a - 1.0) + 1.0;
    D = a * a / (PI * D * D);
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float G = 0.25 / ((ndl * (1.0 - k) + k) * (nv * (1.0 - k) + k));
    vec3 F = f0 + (1.0 - f0) * pow(1.0 - max(dot(v, H), 0.0), 5.0);
    vec3 color = ((1.0 - F) * (1.0 - metal) * albedo + min(D * G, 60.0) * F) * sun * ndl * lit * 4.3;

    vec3 moon = moonlightAt(h, up);
    if (moon.b > 0.0) {               // no shadows from the Moon, only a side that is dark
        vec3 m = moonDir();
        float ml = max(dot(n, m), 0.0), mh = max(dot(n, normalize(v + m)), 0.0);
        float md = mh * mh * (a * a - 1.0) + 1.0;
        color += (albedo * (1.0 - metal) + min(a * a / (PI * md * md) * 0.25, 20.0) * f0) * moon * ml * 4.3;
    }

    // Everything that is not direct sun
    float skyward = 0.5 + 0.5 * dot(n, up);
    vec3 floorTint = mix(vec3(0.24, 0.21, 0.16), vec3(0.14, 0.24, 0.40), smoothstep(2000.0, 40000.0, h));
#ifdef WORLD
    floorTint = uGroundTint * min(1.0, 2.0 * R * R / ((R + h) * (R + h)));
#endif
    vec3 bounce = floorTint * (sun * max(dot(up, uSun), 0.0) * 1.7 + amb * 0.5);
    color += albedo * (1.0 - metal) * mix(bounce, amb * 1.15, skyward);
    color *= mix(1.0, smoothstep(-0.5, 6.0, h) * 0.45 + 0.55, 1.0 - skyward);   // darker close to the ground
    vec3 Fr = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - nv, 5.0);
    vec3 r = reflect(-v, n);
    color += surroundings(r, up, h, rough, sun, amb) * Fr * mix(1.0, 0.55, rough) * (1.0 - leaf * 0.9);
    if (coat > 0.0) {                 // lacquer over the paint
        float cf = 0.04 + 0.96 * pow(1.0 - nv, 5.0);
        color += surroundings(r, up, h, 0.05, sun, amb) * cf * 0.55 * coat;
        float d = nh * nh * (0.0016 - 1.0) + 1.0;
        color += sun * lit * ndl * min(0.0016 / (PI * d * d) * 0.25, 40.0) * 0.06 * coat * 4.3;
    }
    color += (albedo * 0.8 + f0 * 0.4) * (fireLight(vPos, n, 0.25, 500.0) + floodLight(vPos, n));
    color += emit;

    vec3 T;
    vec3 air = airLight(dir, dist, 5, T);
    color = color * T + air;
    if (uCamH > 30000.0) color = mix(color, air + sun * 1.6 + amb, cloudBetween(dir, dist));
    outColor = vec4(max(color, vec3(0.0)), 1.0);
}
