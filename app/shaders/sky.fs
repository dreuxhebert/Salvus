// The whole planet, sky and sea, traced per pixel. No terrain mesh, so it holds up from
// beach level to orbit. Clouds near the ground are added later by clouds.fs.
in vec2 vUv;
uniform float uClear;         // nothing is drawn nearer than this depth: keeps the sea out of the cabin
uniform vec3 uRight;      // scaled by tan(fov/2) * aspect
uniform vec3 uUpv;        // scaled by tan(fov/2)
uniform float uPixel;     // angle covered by one pixel
uniform sampler2D uMirror;   // the base and vehicle, upside down, for the water
uniform float uMirrorOn;
uniform vec2 uScreen;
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
float oval(vec2 p, vec2 c, vec2 h) { vec2 d = (p - c) / h; return (length(d) - 1.0) * min(h.x, h.y); }
// Shallow tidal pools behind the beach. Negative inside. Keep in step with lagoon() in models.cpp.
float lagoon(vec2 p) {
    float d = oval(p, vec2(10.0, 395.0), vec2(400.0, 170.0));
    d = min(d, oval(p, vec2(560.0, -260.0), vec2(230.0, 380.0)));
    d = min(d, oval(p, vec2(610.0, 250.0), vec2(120.0, 330.0)));
    d = min(d, oval(p, vec2(-120.0, -620.0), vec2(520.0, 170.0)));
    return d;
}
// Noise that fades to its average once its features are smaller than a pixel.
float detail(vec2 p, float size, float foot) {
    float k = smoothstep(0.6, 2.5, size / foot);
    return k <= 0.0 ? 0.5 : mix(0.5, noise2(p / size), k);
}
float ggx(vec3 n, vec3 v, vec3 l, float rough) {
    vec3 h = normalize(v + l);
    float a = rough * rough, nh = max(dot(n, h), 0.0);
    float d = nh * nh * (a * a - 1.0) + 1.0;
    return a * a / (PI * d * d) * 0.25 / max(0.08, max(dot(n, v), dot(n, l)));
}

vec3 land(vec2 p, float inland, float pool, float foot, float dist, out float rough) {
    rough = 0.95;
    mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
    float n1 = detail(turn * p, 340.0, foot) * 0.6 + detail(p, 130.0, foot) * 0.4;
    float n2 = detail(turn * p + 91.0, 47.0, foot) * 0.65 + detail(p, 19.0, foot) * 0.35;
    float n3 = detail(turn * p, 6.0, foot), n4 = detail(p + 13.0, 0.7, foot), n5 = detail(turn * p + 5.0, 1.9, foot);
    float shore = min(inland, pool);
    vec3 sand = mix(vec3(0.50, 0.41, 0.29), vec3(0.62, 0.53, 0.39), n3) * (0.84 + 0.18 * n4 + 0.14 * n5);
    vec3 grass = mix(vec3(0.075, 0.098, 0.034), vec3(0.205, 0.180, 0.080), n2 * 0.65 + n5 * 0.35) * (0.55 + 0.5 * n3 + 0.45 * n4);
    vec3 brush = mix(vec3(0.036, 0.052, 0.020), vec3(0.075, 0.088, 0.034), n5) * (0.7 + 0.6 * n4);
    float scrub = smoothstep(0.32, 0.60, n1 * 0.40 + n2 * 0.35 + n3 * 0.22 + n5 * 0.12 + smoothstep(40.0, 380.0, inland) * 0.22 - 0.08);
    vec3 c = mix(sand, grass, scrub * smoothstep(26.0, 85.0, inland + n2 * 40.0) * smoothstep(1.0, 16.0, pool + n3 * 10.0));
    c = mix(c, brush, smoothstep(0.50, 0.66, n1 * 0.55 + n2 * 0.45 + (n5 - 0.5) * 0.25) * scrub * 0.85 * smoothstep(20.0, 2.0, foot));
    // Reeds around the pools, then mud
    c = mix(c, vec3(0.115, 0.120, 0.045) * (0.5 + n4 * 0.7), smoothstep(26.0, 10.0, pool) * smoothstep(2.0, 7.0, pool + n3 * 4.0) * 0.8);
    float wet = max(smoothstep(26.0, 3.0, inland + (n2 - 0.5) * 12.0), smoothstep(7.0, 0.0, pool + (n3 - 0.5) * 5.0));
    c = mix(c, c * vec3(0.42, 0.40, 0.38), wet);
    rough = mix(rough, 0.28, wet);
    if (dist > 6000.0) return c;

    // The base, painted straight onto the ground.
    float aa = max(foot, 0.05);
    float stain = detail(turn * p, 11.0, foot) * 0.6 + detail(p, 3.1, foot) * 0.4;
    vec3 concrete = vec3(0.30, 0.29, 0.27) * (0.70 + 0.42 * stain + 0.12 * n4);
    vec3 asphalt = vec3(0.060, 0.060, 0.064) * (0.75 + 0.25 * n4 + 0.35 * stain);
    vec2 slab = abs(fract(p / 9.0) - 0.5) * 9.0;
    float joint = smoothstep(4.40 - aa, 4.49, max(slab.x, slab.y)) * smoothstep(1.5, 0.2, foot);
    float tone = hash3(ivec3(floor(p / 9.0), 5));
    float gravel = min(length(p) - 150.0, box(p, vec2(-330.0, -210.0), vec2(170.0, 110.0), 20.0));
    gravel = min(gravel, length(p - vec2(-900.0, 650.0)) - 95.0);
    gravel = min(gravel, box(p, vec2(-545.0, 300.0), vec2(60.0, 45.0), 12.0));
    gravel = min(gravel, box(p, vec2(25.0, -222.0), vec2(92.0, 62.0), 14.0));
    vec2 own = p - vec2(600.0, -1500.0);           // the rocket builder's own pad, rocket::kPad
    gravel = min(gravel, length(own) - 98.0);
    c = mix(c, vec3(0.34, 0.30, 0.235) * (0.55 + 0.35 * n3 + 0.35 * n4 + 0.2 * stain), smoothstep(9.0, -9.0, gravel + (n2 - 0.5) * 26.0) * 0.9);
    float r = min(road(p, vec2(0.0), vec2(-330.0, -120.0), 7.0), road(p, vec2(-330.0, -120.0), vec2(-1500.0, -190.0), 6.0));
    r = min(r, min(road(p, vec2(-330.0, -120.0), vec2(-560.0, 330.0), 5.0), road(p, vec2(-560.0, 330.0), vec2(-870.0, 630.0), 5.0)));
    r = min(r, road(p, vec2(-1500.0, -190.0), vec2(-4200.0, 500.0), 6.0));
    r = min(r, road(p, vec2(0.0, -104.0), vec2(0.0, -200.0), 5.0));
    r = min(r, abs(length(p) - 104.0) - 4.0);      // ring road round the pad
    r = min(r, min(road(p, vec2(600.0, -1500.0), vec2(-800.0, -1350.0), 5.0), road(p, vec2(-800.0, -1350.0), vec2(-900.0, -158.0), 5.0)));
    r = min(r, abs(length(own) - 66.0) - 3.5);
    float park = box(p, vec2(-545.0, 262.0), vec2(32.0, 14.0), 1.0);
    c = mix(c, asphalt, smoothstep(aa, -aa, min(r, park)));
    c = mix(c, vec3(0.50), smoothstep(aa + 0.1, 0.0, abs(r + 0.6) - 0.08) * smoothstep(0.8, 0.1, foot) * 0.6);
    c = mix(c, vec3(0.5), smoothstep(aa, -aa, max(park + 1.0, abs(fract(p.x / 3.0) - 0.5) * 3.0 - 0.07)) * smoothstep(0.8, 0.2, foot) * 0.6);
    float pads = min(box(p, vec2(0.0), vec2(62.0, 62.0), 14.0), box(p, vec2(-330.0, -210.0), vec2(120.0, 70.0), 6.0));
    pads = min(pads, box(p, vec2(25.0, -215.0), vec2(80.0, 44.0), 5.0));
    pads = min(pads, box(p, vec2(-140.0, 95.0), vec2(46.0, 34.0), 4.0));
    pads = min(pads, box(own, vec2(0.0), vec2(42.0), 9.0));
    c = mix(c, concrete * (0.90 + 0.16 * tone) * (1.0 - 0.45 * joint), smoothstep(aa, -aa, pads));
    c = mix(c, vec3(0.42, 0.25, 0.03), smoothstep(aa, -aa, abs(box(p, vec2(0.0), vec2(56.0, 56.0), 10.0)) - 0.22) * 0.8);
    // Scorching, blown out east and west from the mount
    float burn = length(p * vec2(0.55, 1.15)) + n2 * 14.0 + n3 * 5.0;
    c *= 1.0 - 0.72 * smoothstep(38.0, 8.0, burn);
    c = mix(c, vec3(0.42, 0.25, 0.03), smoothstep(aa, -aa, abs(box(own, vec2(0.0), vec2(37.0), 7.0)) - 0.20) * 0.8);
    c *= 1.0 - 0.62 * smoothstep(30.0, 6.0, length(own * vec2(0.62, 1.2)) + n2 * 12.0 + n3 * 5.0);
    // Water from the deluge still lying on the concrete
    float pud = smoothstep(0.50, 0.60, detail(turn * p, 14.0, foot) * 0.6 + detail(p, 5.0, foot) * 0.4) * smoothstep(-4.0, -10.0, pads) * smoothstep(80.0, 40.0, min(length(p), length(own) + 25.0));
    c *= 1.0 - 0.45 * pud;
    rough = mix(rough, 0.09, pud);
    // Landing pad
    float d = length(p - vec2(-900.0, 650.0));
    c = mix(c, vec3(0.095, 0.10, 0.11) * (0.75 + 0.3 * stain + 0.2 * tone), smoothstep(aa, -aa, d - 45.0));
    float ring = min(abs(d - 41.0) - 1.1, abs(d - 22.0) - 0.8);
    vec2 q = abs(p - vec2(-900.0, 650.0));
    float mark = min(ring, max(min(q.x, q.y) - 0.6, abs(max(q.x, q.y) - 9.0) - 4.0));
    float worn = 0.72 + 0.28 * smoothstep(0.35, 0.6, stain);
    c = mix(c, vec3(0.74, 0.74, 0.72), smoothstep(aa, -aa, max(mark, d - 38.0)) * worn);
    c = mix(c, vec3(0.80, 0.30, 0.06), smoothstep(aa, -aa, abs(d - 41.0) - 1.1) * worn);
    c *= 1.0 - 0.6 * smoothstep(22.0, 3.0, d + n2 * 8.0);
    return c;
}

float swell(vec2 p, float foot, float calm) {
    float t = uTime, h = 0.0;
    if (calm < 1.0) {
        h += detail(p * vec2(1.0, 0.45) + vec2(t * 2.4, 0.0), 26.0, foot) * 1.1;
        h += detail(p.yx * vec2(0.5, 1.0) + vec2(3.0, t * 1.7), 9.0, foot) * 0.42;
        h += detail(p + vec2(t * 0.9, t * 0.7), 2.7, foot) * 0.14;
        h *= 1.0 - calm;
    }
    h += detail(p + vec2(t * 0.35, t * 0.25), 3.3, foot) * 0.045 * calm;
    h += detail(p * vec2(0.8, 1.0) - vec2(t * 0.6, -t * 0.4), 0.8, foot) * mix(0.045, 0.010, calm);
    return h;
}

// Sky as seen in the water: air, a hint of cloud, no stars.
vec3 skyMirror(vec3 rel, vec3 r) {
    vec3 T;
    vec3 c = airLight(r, 1e9, 5, T);
    vec2 s = shell(r, 2600.0);
    float t = s.x > 0.0 ? s.x : s.y;
    if (uCamH < 3000.0 && t < 60000.0) {
        float w = weather((uCamPos + rel + r * t).xz + vec2(uTime * 6.0, 0.0));
        vec3 sun = sunlightAt(2600.0, uCamUp);
        c = mix(c, sun * 1.1 + skyAmbient(2000.0, uCamUp) * 1.2, w * 0.75 * exp(-t / 30000.0));
    }
    return c;
}

vec3 water(vec3 dir, vec3 rel, vec3 q, vec3 up, float t, float foot, float depth, float calm, float dist, vec3 sun, vec3 amb, float shade) {
    float e = max(0.25, foot * 0.7);
    float h0 = swell(q.xz, foot, calm), hx = swell(q.xz + vec2(e, 0), foot, calm), hz = swell(q.xz + vec2(0, e), foot, calm);
    vec3 tilt = vec3(h0 - hx, 0.0, h0 - hz) / e * 0.55;
    vec3 n = normalize(up + tilt);
    float far = smoothstep(0.5, 40.0, foot) * (1.0 - calm * 0.7);
    float rough = mix(mix(0.14, 0.05, calm), 0.36, far);
    float fres = 0.02 + 0.98 * pow(1.0 - max(dot(n, -dir), 0.0), 5.0);
    fres = mix(fres, 0.02 + 0.55 * pow(1.0 - max(dot(up, -dir), 0.0), 4.0), far);
    vec3 deep = vec3(0.004, 0.022, 0.042), shallow = vec3(0.030, 0.150, 0.155);
    float shelf = dist < 200000.0 ? exp(-depth / 130.0) : exp(-depth / 60000.0) * 0.4;
    vec3 body = mix(deep, shallow, shelf);
    body = mix(body, vec3(0.30, 0.27, 0.19), exp(-depth / 14.0) * 0.75);
    body = mix(body, mix(vec3(0.075, 0.070, 0.045), vec3(0.020, 0.038, 0.036), smoothstep(0.0, 40.0, depth)), calm);
    vec3 color = body * (sun * max(dot(up, uSun), 0.0) * shade * 4.3 + amb * 1.4);
    color += body * fireLight(rel, up, 0.2, 400.0) * 0.6;

    vec3 r = reflect(dir, n);
    r = normalize(r + up * max(0.0, 0.03 - dot(r, up)));
    vec3 sky = mix(amb * 2.1 + sun * 0.12, amb * 0.95, pow(max(dot(r, up), 0.0), 0.45));
    if (t < 60000.0) sky = mix(skyMirror(rel, r), sky, smoothstep(15000.0, 60000.0, t));
    float seen = 0.0;
    if (uMirrorOn > 0.5) {   // the base and rocket, shaken by the ripples
        vec2 at = gl_FragCoord.xy / uScreen + vec2(dot(tilt, normalize(uRight)), dot(tilt, normalize(cross(uRight, up)))) * vec2(0.10, 0.45) * mix(0.30, 1.0, calm);
        vec4 m = vec4(0.0);
        float spread = mix(0.012, 0.0035, calm);
        for (int i = -2; i <= 2; ++i) m += texture(uMirror, clamp(at + vec2(0.0, float(i) * spread), vec2(0.002), vec2(0.998))) * 0.2;
        sky = sky * (1.0 - m.a) + m.rgb;
        seen = m.a;
    }
    color = mix(color, sky, fres);
    color += sun * shade * ggx(n, -dir, uSun, rough) * mix(0.35, 0.045, far) * 4.3 * (1.0 - seen);
    vec3 moon = moonlightAt(0.0, up);
    if (moon.b > 0.0) color += moon * (body * max(dot(up, moonDir()), 0.0) * 4.3 + ggx(n, -dir, moonDir(), max(rough, 0.2)) * mix(0.35, 0.10, far) * 4.3 * (1.0 - seen));
    if (calm < 0.5 && dist < 30000.0) {   // Surf
        float waveLine = sin(depth * 0.16 - uTime * 0.7 + detail(q.xz, 30.0, foot) * 7.0);
        float surf = smoothstep(0.55, 1.0, waveLine) * exp(-depth / 42.0) + smoothstep(5.0, 0.0, depth);
        surf *= smoothstep(0.30, 0.62, detail(q.xz + uTime * 0.4, 2.2, foot) * 0.6 + detail(q.xz, 0.6, foot) * 0.4);
        surf += 0.5 * smoothstep(0.80, 0.90, detail(q.xz + vec2(uTime, 0.0), 14.0, foot) * 0.55 + detail(q.xz, 3.0, foot) * 0.45) * (1.0 - far) * (1.0 - smoothstep(2500.0, 7000.0, t));
        color = mix(color, vec3(0.85) * (sun * shade * 2.6 * max(dot(up, uSun), 0.12) * 1.6 + amb), clamp(surf, 0.0, 1.0));
    }
    return color;
}

vec3 surface(vec3 dir, float t, vec3 up) {
    vec3 rel = dir * t, q = uCamPos + rel;
    float dist = length(q);
    float foot = t * uPixel / max(0.02, abs(dot(up, dir)));
    foot = min(foot, t * uPixel * 9.0);
    vec3 sun = sunlightAt(0.0, up);
    vec3 above = q + uSun * (2400.0 / max(0.12, dot(up, uSun)));
    float cloudShade = 1.0 - 0.75 * (uCamH > 22000.0 ? cloudCover(above, 0.0) : weather(above.xz + vec2(uTime * 6.0, 0.0)));
    // Real shoreline near the base, noise continents far away.
    float wobble = (detail(q.xz, 60.0, foot) - 0.5) * 16.0 + (detail(q.xz, 11.0, foot) - 0.5) * 3.0;
    float inland = shoreline(q.z) - q.x + wobble;
    if (dist > 60000.0) {
        vec3 w = (up * R) / 2600000.0;
        float world = worldFbm(w + vec3(4.2, 1.3, 7.7), 6) + 0.12 * (worldFbm(w * 9.0, 4) - 0.5);
        inland = mix(inland, (world - 0.505) * 6.0e6, smoothstep(60000.0, 900000.0, dist));
    }
    vec3 amb = skyAmbient(0.0, up);
    float shade = shadowAt(rel, 0.0006) * cloudShade * smokeShade(rel);
    if (inland <= 0.0) return water(dir, rel, q, up, t, foot, -inland, 0.0, dist, sun, amb, shade);

    float pool = 1e6;
    if (dist < 3000.0) pool = lagoon(q.xz) + (detail(q.xz, 90.0, foot) - 0.5) * 70.0 + (detail(q.xz, 24.0, foot) - 0.5) * 22.0 + (detail(q.xz, 5.0, foot) - 0.5) * 4.0;
    if (dist < 3000.0) pool = max(pool, 168.0 - length(q.xz) + (detail(q.xz, 24.0, foot) - 0.5) * 16.0);
    if (pool <= 0.0) return water(dir, rel, q, up, t, foot, -pool, 1.0, dist, sun, amb, shade);

    float rough;
    vec3 albedo = land(q.xz, inland, pool, foot, dist, rough);
    if (dist > 30000.0) {
        float dry = fbm3(q / 900000.0 + 9.0, 5), veg = fbm3(q / 160000.0, 6);
        vec3 far = mix(vec3(0.030, 0.062, 0.020), vec3(0.30, 0.205, 0.11), smoothstep(0.42, 0.60, dry));
        far *= 0.45 + 1.1 * veg;
        float ridge = 1.0 - abs(fbm3(q / 210000.0 + 31.0, 6) * 2.0 - 0.95) * 2.4;
        far = mix(far, vec3(0.16, 0.13, 0.10), smoothstep(0.75, 1.0, ridge) * 0.7);
        far = mix(far, vec3(0.75), smoothstep(0.80, 0.90, abs(up.z) + 0.12 * veg));
        // Close by: woods, clearings, dry stream beds, so that a landing out here has a ground to look at
        if (foot < 900.0) {
            float woods = fbm3(q / 2600.0 + 17.0, 6), beds = 1.0 - abs(fbm3(q / 5200.0 + 71.0, 5) * 2.0 - 1.0);
            float grain = foot < 25.0 ? fbm3(q / 90.0, 4) : 0.5;
            vec3 near = mix(far * vec3(0.42, 0.55, 0.40), far * vec3(1.45, 1.35, 1.20), smoothstep(0.40, 0.58, woods + (grain - 0.5) * 0.22));
            near = mix(near, vec3(0.27, 0.23, 0.17), smoothstep(0.93, 0.985, beds) * 0.6) * (0.75 + 0.5 * grain);
            far = mix(near, far, smoothstep(150.0, 900.0, foot));
        }
        albedo = mix(albedo, far, smoothstep(30000.0, 160000.0, dist));
    }
    vec3 n = up;
    if (foot < 6.0) {   // gentle bumps
        float e = max(0.35, foot);
        float h0 = detail(q.xz, 6.0, foot) + 0.25 * detail(q.xz, 0.9, foot);
        float hx = detail(q.xz + vec2(e, 0), 6.0, foot) + 0.25 * detail(q.xz + vec2(e, 0), 0.9, foot);
        float hz = detail(q.xz + vec2(0, e), 6.0, foot) + 0.25 * detail(q.xz + vec2(0, e), 0.9, foot);
        n = normalize(up + (rough < 0.2 ? 0.01 : 0.30) * vec3(h0 - hx, 0.0, h0 - hz) / e);
    }
    float ndl = max(dot(n, uSun), 0.0);
    vec3 color = albedo * (sun * ndl * shade * 4.3 + amb * 0.85);
    color += sun * shade * ggx(n, -dir, uSun, max(rough, 0.12)) * 0.04 * ndl * 4.3;
    color += albedo * moonlightAt(0.0, up) * max(dot(n, moonDir()), 0.0) * 4.3;
    if (rough < 0.6) {
        float fres = 0.02 + 0.6 * pow(1.0 - max(dot(n, -dir), 0.0), 5.0);
        vec3 sky = surroundings(reflect(dir, n), up, 0.0, rough, sun, amb);
        if (uMirrorOn > 0.5) { vec4 m = texture(uMirror, gl_FragCoord.xy / uScreen); sky = sky * (1.0 - m.a) + m.rgb; }
        color = mix(color, sky, fres * smoothstep(0.6, 0.1, rough));
    }
    color += albedo * (fireLight(rel, n, 0.15, 900.0) + floodLight(rel, n));
    // Towns, once it is dark
    float dark = smoothstep(0.02, -0.12, dot(up, uSun));
    if (dark > 0.0 && dist > 40000.0) {
        float towns = smoothstep(0.52, 0.72, fbm3(q / 120000.0 + 51.0, 4)) * smoothstep(0.50, 0.80, noise3(q / 9000.0) * 0.6 + noise3(q / 2600.0) * 0.4);
        towns *= 0.4 + 1.6 * exp(-inland / 200000.0);
        color += vec3(1.0, 0.60, 0.25) * towns * dark * 0.22 * smoothstep(40000.0, 200000.0, dist);
    }
    return color;
}

vec3 stars(vec3 dir) {
    vec3 c = vec3(0.0);
    for (int k = 0; k < 2; ++k) {
        vec3 cell = dir * (k == 0 ? 260.0 : 620.0) + float(k) * 40.0;
        ivec3 id = ivec3(floor(cell));
        float pick = hash3(id);
        if (pick < (k == 0 ? 0.9965 : 0.986)) continue;
        vec3 off = fract(cell) - 0.5 - 0.5 * (vec3(hash3(id + 11), hash3(id + 23), hash3(id + 37)) - 0.5);
        float size = max(uPixel * (k == 0 ? 260.0 : 620.0) * 1.2, 0.05);
        float mag = pow(hash3(id + 5), 7.0);
        c += mix(vec3(1.0, 0.76, 0.55), vec3(0.70, 0.83, 1.0), hash3(id + 3)) * exp(-dot(off, off) / (size * size)) * (k == 0 ? 0.03 + 0.9 * mag : 0.022);
    }
    // The galaxy
    float band = dot(dir, normalize(vec3(0.42, 0.58, -0.70)));
    float dust = fbm3(dir * 5.0 + 3.0, 5);
    c += vec3(0.55, 0.60, 0.80) * exp(-band * band * 22.0) * smoothstep(0.25, 0.75, dust) * 0.0065;
    return c;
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
    vec3 air = airLight(dir, tEnd, 16, T);
    vec3 color = vec3(0.0);
    if (ground) {
        color = surface(dir, tEnd, upAt(dir * tEnd));
    } else {
        color = stars(dir) * smoothstep(0.02, 0.0004, dot(air, vec3(0.33)));
        float c = dot(dir, uSun);
        color += vec3(1.0, 0.95, 0.88) * (smoothstep(0.99995, 0.999975, c) * 900.0 + 0.9 * pow(max(c, 0.0), 1800.0) + 0.05 * pow(max(c, 0.0), 160.0));
    }
    if (!ground) {
        float m = dot(dir, moonDir()), night = nightAt(uCamH, uCamUp);
#ifndef WORLD
        float maria = m > 0.9999 ? 0.62 + 0.38 * smoothstep(0.35, 0.60, fbm3(dir * 420.0, 4)) : 1.0;
        color += vec3(1.0, 0.97, 0.90) * smoothstep(0.999986, 0.9999885, m) * mix(0.25, 1.1, night) * maria;
        color += MOON_TINT * night * (0.030 * pow(max(m, 0.0), 6000.0) + 0.0035 * pow(max(m, 0.0), 200.0));
#endif
    }
    color = color * T + air;
    // Airglow: the thin green line above the horizon at night
    vec2 a0 = shell(dir, 88000.0), a1 = shell(dir, 104000.0);
    if (!ground && a1.x < a1.y && a1.y > 0.0) {
        float path = (a1.y - max(a1.x, 0.0)) - (a0.x < a0.y ? max(a0.y - max(a0.x, 0.0), 0.0) : 0.0);
        color += vec3(0.30, 0.95, 0.42) * path * 0.5e-8;
    }

    // Clouds from far above: a painted shell
    float shellMix = smoothstep(14000.0, 34000.0, uCamH);
    vec2 cs = shell(dir, 3200.0);
    float tc = cs.x > 0.0 ? cs.x : cs.y;
    if (shellMix > 0.0 && cs.x <= cs.y && tc > 0.0 && tc < tEnd) {
        vec3 q = uCamPos + dir * tc;
        vec3 up = upAt(dir * tc);
        float cover = cloudCover(q, 1.0);
        if (cover > 0.002) {
            float slant = abs(dot(up, dir));
            float texture = fbm3(q / 5200.0, 5);
            float towards = cloudCover(q + uSun * 5000.0, 1.0);
            float thick = 1.0 - exp(-cover * (0.6 + 3.4 * texture) * 1.5 / max(slant, 0.18));
            vec3 sun = sunlightAt(3200.0, up);
            vec3 lit = sun * (max(dot(up, uSun), 0.0) * 0.8 + 0.2) * smoothstep(-0.05, 0.12, dot(up, uSun)) *
                       (3.6 * exp(-1.3 * max(towards - cover + 0.35, 0.0)) * (0.65 + 0.7 * texture) + 0.5) + skyAmbient(3200.0, up) * 0.9 + moonlightAt(3200.0, up) * (max(dot(up, moonDir()), 0.0) * 0.8 + 0.2) * 1.8;
            vec3 Tc;
            vec3 airC = airLight(dir, tc, 6, Tc);
            color = mix(color, lit * Tc + airC, thick * 0.96 * shellMix);
        }
    }
    outColor = vec4(max(color, vec3(0.0)), 1.0);
    gl_FragDepth = max(ground ? logDepth(tEnd * alongView) : 1.0, uClear);
}
