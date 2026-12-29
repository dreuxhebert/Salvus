// The whole planet, sky, sea and clouds, traced per pixel. No terrain mesh, so it
// holds up from beach level to orbit.
in vec2 vUv;
uniform vec3 uRight;      // scaled by tan(fov/2) * aspect
uniform vec3 uUpv;        // scaled by tan(fov/2)
uniform float uPixel;     // angle covered by one pixel
uniform vec3 uFire;       // brightness of engine light on the ground
uniform vec3 uFirePos;    // camera relative
out vec4 outColor;

float shoreline(float z) {   // must match planet::shorelineX
    return 1000.0 + 130.0 * sin(z * 0.0011 + 0.6) + 45.0 * sin(z * 0.0043 + 2.0) + 900.0 * sin(z * 0.00013);
}
float box(vec2 p, vec2 c, vec2 h, float r) {
    vec2 d = abs(p - c) - h + r;
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - r;
}
float road(vec2 p, vec2 a, vec2 b, float w) {
    vec2 pa = p - a, ba = b - a;
    return length(pa - ba * clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0)) - w;
}
// Noise that fades to its average once its features are smaller than a pixel.
float detail(vec2 p, float size, float foot) {
    return mix(0.5, noise2(p / size), smoothstep(0.6, 2.5, size / foot));
}
float ggx(vec3 n, vec3 v, vec3 l, float rough) {
    vec3 h = normalize(v + l);
    float a = rough * rough, nh = max(dot(n, h), 0.0);
    float d = nh * nh * (a * a - 1.0) + 1.0;
    return a * a / (PI * d * d) * 0.25 / max(0.08, max(dot(n, v), dot(n, l)));
}

vec3 land(vec2 p, float inland, float foot, float dist, out float rough) {
    rough = 0.95;
    mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
    float n1 = detail(turn * p, 340.0, foot) * 0.6 + detail(p, 130.0, foot) * 0.4, n2 = detail(turn * p + 91.0, 47.0, foot) * 0.65 + detail(p, 19.0, foot) * 0.35, n3 = detail(p, 6.0, foot), n4 = detail(p + 13.0, 0.7, foot);
    vec3 sand = mix(vec3(0.52, 0.43, 0.30), vec3(0.62, 0.53, 0.39), n3) * (0.88 + 0.24 * n4);
    vec3 grass = mix(vec3(0.115, 0.145, 0.055), vec3(0.24, 0.225, 0.105), n2) * (0.7 + 0.6 * n3);
    float scrub = smoothstep(0.35, 0.65, n1 * 0.45 + n2 * 0.4 + n3 * 0.25 + smoothstep(60.0, 420.0, inland) * 0.25 - 0.08);
    vec3 c = mix(sand, grass, scrub * smoothstep(35.0, 90.0, inland + n2 * 40.0));
    c = mix(c, vec3(0.10, 0.12, 0.05), smoothstep(0.6, 0.75, n1) * scrub * 0.5);
    // Tidal flats and a lagoon behind the beach
    float wet = smoothstep(26.0, 4.0, inland + (n2 - 0.5) * 12.0);
    c = mix(c, c * vec3(0.50, 0.47, 0.44), wet);
    rough = mix(rough, 0.35, wet);
    if (dist > 6000.0) return c;

    // The base, painted straight onto the ground.
    float aa = max(foot, 0.05);
    vec3 concrete = vec3(0.36, 0.35, 0.33) * (0.86 + 0.18 * n3 + 0.10 * n4);
    vec3 asphalt = vec3(0.085, 0.085, 0.09) * (0.8 + 0.4 * n4);
    vec2 slab = abs(fract(p / 12.0) - 0.5) * 12.0;
    float joint = smoothstep(5.86 - aa, 5.97, max(slab.x, slab.y)) * smoothstep(1.5, 0.2, foot);
    float gravel = min(length(p) - 150.0, box(p, vec2(-330.0, -210.0), vec2(170.0, 110.0), 20.0));
    gravel = min(gravel, length(p - vec2(-900.0, 650.0)) - 95.0);
    c = mix(c, vec3(0.40, 0.36, 0.29) * (0.75 + 0.35 * n3 + 0.2 * n4), smoothstep(9.0, -9.0, gravel + (n2 - 0.5) * 26.0) * 0.85);
    float r = min(road(p, vec2(0.0), vec2(-330.0, -120.0), 6.0), road(p, vec2(-330.0, -120.0), vec2(-1500.0, -190.0), 6.0));
    r = min(r, min(road(p, vec2(-330.0, -120.0), vec2(-560.0, 330.0), 5.0), road(p, vec2(-560.0, 330.0), vec2(-870.0, 630.0), 5.0)));
    r = min(r, road(p, vec2(-1500.0, -190.0), vec2(-4200.0, 500.0), 6.0));
    c = mix(c, asphalt, smoothstep(aa, -aa, r));
    c = mix(c, vec3(0.55), smoothstep(aa + 0.1, 0.0, abs(r + 0.6) - 0.08) * smoothstep(0.8, 0.1, foot) * 0.6);
    float pads = min(box(p, vec2(0.0), vec2(62.0, 62.0), 14.0), box(p, vec2(-330.0, -210.0), vec2(120.0, 70.0), 6.0));
    pads = min(pads, box(p, vec2(-140.0, 95.0), vec2(46.0, 34.0), 4.0));
    c = mix(c, concrete * (1.0 - 0.35 * joint), smoothstep(aa, -aa, pads));
    // Scorching under the mount
    c *= 1.0 - 0.6 * smoothstep(34.0, 8.0, length(p) + n2 * 14.0);
    // Landing pad
    float d = length(p - vec2(-900.0, 650.0));
    c = mix(c, vec3(0.13, 0.135, 0.145) * (0.85 + 0.3 * n3), smoothstep(aa, -aa, d - 45.0));
    float ring = min(abs(d - 41.0) - 1.1, abs(d - 22.0) - 0.8);
    vec2 q = abs(p - vec2(-900.0, 650.0));
    float mark = min(ring, max(min(q.x, q.y) - 0.6, abs(max(q.x, q.y) - 9.0) - 4.0));
    c = mix(c, vec3(0.80, 0.34, 0.08), smoothstep(aa, -aa, abs(d - 41.0) - 1.1));
    c = mix(c, vec3(0.74, 0.74, 0.72), smoothstep(aa, -aa, max(mark, d - 38.0)));
    c *= 1.0 - 0.45 * smoothstep(20.0, 3.0, d + n2 * 8.0);
    return c;
}

float swell(vec2 p, float foot) {
    float t = uTime;
    float h = 0.0;
    h += detail(p * vec2(1.0, 0.45) + vec2(t * 2.4, 0.0), 26.0, foot) * 1.1;
    h += detail(p.yx * vec2(0.5, 1.0) + vec2(3.0, t * 1.7), 9.0, foot) * 0.42;
    h += detail(p + vec2(t * 0.9, t * 0.7), 2.7, foot) * 0.14;
    h += detail(p * vec2(0.8, 1.0) - vec2(t * 0.6, -t * 0.4), 0.8, foot) * 0.045;
    return h;
}

vec3 surface(vec3 dir, float t, vec3 up) {
    vec3 rel = dir * t, q = uCamPos + rel;
    float dist = length(q);
    float foot = t * uPixel / max(0.02, abs(dot(up, dir)));
    foot = min(foot, t * uPixel * 14.0);
    vec3 sun = sunlightAt(0.0, up);
    float cloudShade = 1.0;
    {   // cloud shadow
        vec3 above = q + uSun * (CLOUD_H / max(0.12, dot(up, uSun)));
        cloudShade = 1.0 - 0.65 * cloudCover(above, 0.0);
    }
    // Real shoreline near the base, noise continents far away.
    float wobble = (detail(q.xz, 60.0, foot) - 0.5) * 16.0 + (detail(q.xz, 11.0, foot) - 0.5) * 3.0;
    float nearInland = shoreline(q.z) - q.x + wobble;
    float inland = nearInland;
    if (dist > 60000.0) {
        vec3 w = (up * R) / 2600000.0;
        float world = fbm3(w * 1.0 + vec3(4.2, 1.3, 7.7), 6) + 0.12 * (fbm3(w * 9.0, 4) - 0.5);
        float far = (world - 0.505) * 6.0e6;
        inland = mix(nearInland, far, smoothstep(60000.0, 900000.0, dist));
    }
    vec3 amb = skyAmbient(0.0, up);
    float shade = shadowAt(rel, 0.0006) * cloudShade;
    vec3 color;
    if (inland > 0.0) {
        float rough;
        vec3 albedo = land(q.xz, inland, foot, dist, rough);
        if (dist > 30000.0) {
            float dry = fbm3(q / 900000.0 + 9.0, 5), veg = fbm3(q / 160000.0, 5);
            vec3 far = mix(vec3(0.045, 0.085, 0.030), vec3(0.27, 0.205, 0.12), smoothstep(0.44, 0.62, dry));
            far *= 0.65 + 0.8 * veg;
            far = mix(far, vec3(0.75), smoothstep(0.80, 0.90, abs(up.z) + 0.12 * veg));
            albedo = mix(albedo, far, smoothstep(30000.0, 160000.0, dist));
        }
        // Gentle bumps
        vec3 n = up;
        if (foot < 6.0) {
            float e = max(0.6, foot);
            float h0 = detail(q.xz, 6.0, foot) + 0.25 * detail(q.xz, 0.9, foot);
            float hx = detail(q.xz + vec2(e, 0), 6.0, foot) + 0.25 * detail(q.xz + vec2(e, 0), 0.9, foot);
            float hz = detail(q.xz + vec2(0, e), 6.0, foot) + 0.25 * detail(q.xz + vec2(0, e), 0.9, foot);
            n = normalize(up + 0.22 * vec3(h0 - hx, 0.0, h0 - hz) / e);
        }
        float ndl = max(dot(n, uSun), 0.0);
        color = albedo * (sun * ndl * shade * 4.3 + amb * 0.85);
        color += sun * shade * ggx(n, -dir, uSun, rough) * 0.04 * ndl * 4.3;
        vec3 L = uFirePos - rel;
        float d2 = dot(L, L);
        color += albedo * uFire * max(dot(n, normalize(L)), 0.05) / (d2 + 900.0);
    } else {
        float depth = -inland;
        float e = max(0.25, foot * 0.7);
        float h0 = swell(q.xz, foot), hx = swell(q.xz + vec2(e, 0), foot), hz = swell(q.xz + vec2(0, e), foot);
        vec3 n = normalize(up + vec3(h0 - hx, 0.0, h0 - hz) / e * 0.55);
        float far = smoothstep(0.5, 40.0, foot);
        float rough = mix(0.14, 0.36, far);
        float fres = 0.02 + 0.98 * pow(1.0 - max(dot(n, -dir), 0.0), 5.0);
        fres = mix(fres, 0.02 + 0.55 * pow(1.0 - max(dot(up, -dir), 0.0), 4.0), far);
        vec3 deep = vec3(0.004, 0.022, 0.042), shallow = vec3(0.035, 0.17, 0.17);
        float shelf = dist < 200000.0 ? exp(-depth / 130.0) : exp(-depth / 60000.0) * 0.4;
        vec3 body = mix(deep, shallow, shelf);
        body = mix(body, vec3(0.30, 0.27, 0.19), exp(-depth / 14.0) * 0.75);
        color = body * (sun * max(dot(up, uSun), 0.0) * shade * 4.3 + amb * 1.4);
        vec3 r = reflect(dir, n);
        r = normalize(r + up * max(0.0, 0.04 - dot(r, up)));
        float rise = max(dot(r, up), 0.0);
        vec3 skyRef = mix(amb * 2.1 + sun * 0.12, amb * 0.95, pow(rise, 0.45));
        color = mix(color, skyRef, fres);
        color += sun * shade * ggx(n, -dir, uSun, rough) * mix(0.35, 0.045, far) * 4.3;
        // Surf
        float waveLine = sin(depth * 0.16 - uTime * 0.7 + detail(q.xz, 30.0, foot) * 7.0);
        float surf = smoothstep(0.55, 1.0, waveLine) * exp(-depth / 42.0) + smoothstep(5.0, 0.0, depth);
        surf *= smoothstep(0.30, 0.62, detail(q.xz + uTime * 0.4, 2.2, foot) * 0.6 + detail(q.xz, 0.6, foot) * 0.4);
        surf += 0.5 * smoothstep(0.80, 0.90, detail(q.xz + vec2(uTime, 0.0), 14.0, foot) * 0.55 + detail(q.xz, 3.0, foot) * 0.45) * (1.0 - far);
        color = mix(color, vec3(0.85) * (sun * shade * 2.6 + amb), clamp(surf, 0.0, 1.0) * (dist < 30000.0 ? 1.0 : 0.0));
        vec3 L = uFirePos - rel;
        color += body * uFire * 0.6 / (dot(L, L) + 400.0);
    }
    return color;
}

void main() {
    vec2 s = vUv * 2.0 - 1.0;
    vec3 raw = uForward + uRight * s.x + uUpv * s.y;
    vec3 dir = normalize(raw);
    float alongView = 1.0 / length(raw);   // view depth per metre of ray

    vec2 g = shell(dir, 0.0);
    bool ground = g.x <= g.y && g.y > 0.0 && g.x > 0.0;
    float tEnd = ground ? g.x : 1e9;

    vec3 T;
    vec3 air = airLight(dir, tEnd, 18, T);
    vec3 color = vec3(0.0);
    if (ground) {
        color = surface(dir, tEnd, upAt(dir * tEnd));
    } else {
        // Stars and the sun's disc
        vec3 cell = dir * 420.0;
        ivec3 id = ivec3(floor(cell));
        float star = hash3(id);
        if (star > 0.9945) {
            vec3 off = fract(cell) - 0.5;
            float d = length(off - 0.25 * (vec3(hash3(id + 11), hash3(id + 23), hash3(id + 37)) - 0.5));
            float mag = pow(hash3(id + 5), 5.0);
            color += mix(vec3(1.0, 0.82, 0.65), vec3(0.75, 0.86, 1.0), hash3(id + 3)) * smoothstep(0.22, 0.0, d) * (0.05 + 1.4 * mag);
        }
        float c = dot(dir, uSun);
        color += vec3(1.0, 0.95, 0.88) * (smoothstep(0.99995, 0.999975, c) * 900.0 + 0.6 * pow(max(c, 0.0), 1800.0));
    }
    color = color * T + air;

    // Cloud shell
    vec2 cs = shell(dir, CLOUD_H);
    float tc = cs.x > 0.0 ? cs.x : cs.y;
    if (cs.x <= cs.y && tc > 0.0 && tc < tEnd) {
        vec3 q = uCamPos + dir * tc;
        vec3 up = upAt(dir * tc);
        float slant = abs(dot(up, dir));
        float cover = cloudCover(q, 1.0);
        if (cover > 0.002) {
            float towards = cloudCover(q + uSun * 1500.0, 1.0);
            float thick = 1.0 - exp(-cover * 3.2 / max(slant, 0.18));
            vec3 sun = sunlightAt(CLOUD_H, up);
            float c = max(dot(dir, uSun), 0.0);
            float under = uCamH < CLOUD_H ? mix(1.0, 0.55, cover) : 1.0;
            vec3 lit = sun * (max(dot(up, uSun), 0.0) * 0.6 + 0.4) * smoothstep(-0.05, 0.12, dot(up, uSun)) *
                       (3.4 * exp(-1.6 * towards) + 1.0) * under * (1.0 + 2.0 * pow(c, 24.0) * (1.0 - cover)) + skyAmbient(CLOUD_H, up) * 0.9;
            vec3 Tc;
            vec3 airC = airLight(dir, tc, 6, Tc);
            color = mix(color, lit * Tc + airC, thick * 0.96);
        }
    }
    outColor = vec4(max(color, vec3(0.0)), 1.0);
    gl_FragDepth = ground ? logDepth(tEnd * alongView) : 1.0;
}
