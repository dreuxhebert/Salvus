// Inside the capsule. Lamps and screens are bright enough for any time of day, so their
// light is divided by the exposure; sunlight comes in through the real holes in the wall.
// "Room" axes: x to the crew's right, y over their heads, -z where they face.
in vec3 vPos;
in vec3 vLocal;
in vec3 vNormal;
in vec2 vUv;
in vec2 vMat;
in vec4 vColor;
uniform mat4 uToRoom;
uniform mat4 uKeyMat;            // shadows of the ceiling lamps
uniform sampler2D uKeyMap;
uniform sampler2D uScreens;
uniform sampler2D uDepth;         // the solid cabin, for the see-through pass
uniform float uExposure;
uniform float uAlarm;            // red light, 0..1, already pulsing
uniform float uLamps;            // ceiling lamps, 0..1
uniform float uGlow;             // this part's own light
uniform float uPlasma;           // re-entry fire outside, 0..1
uniform float uGlass;            // 1 in the see-through pass
uniform vec3 uScreenLight[5];
uniform vec3 uScreenAt[5];       // middle of each display
uniform vec3 uScreenX[5];        // from there to its right edge, and to its top edge
uniform vec3 uScreenY[5];
uniform vec3 uFaceDown;          // room direction of the planet, for light from below
out vec4 outColor;

const vec3 LAMP = vec3(1.0, 0.965, 0.90);
const vec3 RED = vec3(1.0, 0.055, 0.03);
const float SCREENS = 1280.0 / 2304.0;   // share of the picture that is displays, the rest is printed words

float keyShade(vec3 p) {
    vec3 s = (uKeyMat * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    if (!within(s)) return 1.0;
    float a = dither(gl_FragCoord.xy) * 6.2832, lit = 0.0;
    mat2 turn = mat2(cos(a), sin(a), -sin(a), cos(a));
    for (int i = 0; i < 8; ++i) {
        lit += texture(uKeyMap, s.xy + turn * DISC[i] * 0.006).r + 0.0025 > s.z ? 0.0625 : 0.0;
        lit += texture(uKeyMap, s.xy + turn * DISC[i].yx * 0.018).r + 0.0045 > s.z ? 0.0625 : 0.0;
    }
    return lit;
}
vec3 bumpBy(vec3 n, float h) {   // tilt the normal by a height in metres
    vec3 sx = dFdx(vPos), sy = dFdy(vPos), r1 = cross(sy, n), r2 = cross(n, sx);
    float det = dot(sx, r1);
    vec3 g = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
    return normalize(abs(det) * n - g);
}
float stripe(vec3 q, float side) {      // distance to a ceiling lamp, on its plane
    vec2 d = max(abs(vec2(q.x - side * 0.62, q.z + 0.33)) - vec2(0.022, 0.52), 0.0);
    return length(d);
}
// What a shiny surface sees of the room.
vec3 roomSeen(vec3 p, vec3 r, float rough, vec3 lamp, vec3 sky) {
    vec3 c = mix(vec3(0.030, 0.032, 0.036), vec3(0.17, 0.175, 0.18), smoothstep(-0.6, 0.8, r.y)) * (0.35 + 0.65 * uLamps);
    c = mix(c, RED * 0.16, uAlarm * 0.5);
    float soft = 0.012 + rough * 0.35;
    if (r.y > 0.05) {
        vec3 q = p + r * ((1.38 - p.y) / r.y);
        for (float s = -1.0; s < 2.0; s += 2.0) c += lamp * 2.6 * smoothstep(soft, 0.0, stripe(q, s)) * (0.03 / (0.022 + soft));
    }
    if (r.z < -0.05) for (int i = 0; i < 5; ++i) {
        vec3 n = normalize(cross(uScreenX[i], uScreenY[i]));
        float t = dot(uScreenAt[i] - p, n) / dot(r, n);
        vec3 q = p + r * t - uScreenAt[i];
        vec2 k = vec2(dot(q, uScreenX[i]) / dot(uScreenX[i], uScreenX[i]), dot(q, uScreenY[i]) / dot(uScreenY[i], uScreenY[i]));
        if (t > 0.01 && dot(r, n) < 0.0 && max(abs(k.x), abs(k.y)) < 1.0) {
            vec3 s = textureLod(uScreens, vec2((float(i) + 0.5 + 0.5 * k.x) / 5.0, 1.0 - SCREENS * (0.5 - 0.5 * k.y)), 1.0 + rough * 8.0).rgb;
            c += s * s * 0.9;
        }
    }
    // The four windows over the crew's heads
    float a = atan(r.y, r.x), band = smoothstep(0.30, 0.12, abs(r.z + 0.60));
    for (int i = 0; i < 4; ++i) {
        float at = 1.5708 + vec4(-1.15, -0.45, 0.45, 1.15)[i];
        c += sky * band * smoothstep(0.20, 0.10, abs(a - at)) * 0.8;
    }
    return c;
}

void main() {
    gl_FragDepth = logDepth(dot(vPos, uForward));
    int mat = int(vColor.a * 255.0 + 0.5);
    float dist = length(vPos);
    vec3 v = -vPos / dist, n = normalize(vNormal);
    if (dot(n, v) < 0.0) n = -n;
    vec3 albedo = pow(vColor.rgb, vec3(2.2));
    float metal = vMat.x, rough = vMat.y, wrap = 0.0, sheen = 0.0;
    vec3 emit = vec3(0.0);
    vec3 room = (uToRoom * vec4(vPos, 1.0)).xyz;
    vec3 up = upAt(vPos), sun = sunlightAt(uCamH, up), amb = skyAmbient(uCamH, up);
    vec3 plasma = vec3(1.0, 0.36, 0.12) * uPlasma * (0.65 + 0.7 * noise2(vec2(uTime * 9.0, 3.0)));
    float day = max(dot(up, uSun), 0.0);
    vec3 below = vec3(0.10, 0.17, 0.26) * (sun * day * 2.2 + amb);
    vec3 sky = (amb * 1.6 + below * 0.8) * uExposure * 0.9 + plasma * 1.8;       // through the windows, as seen in the picture

    if (mat == 1 || mat == 10) {             // cloth and webbing
        float weave = mat == 10 ? sin(vLocal.y * 2400.0) * sin((vLocal.x + vLocal.z) * 1800.0) : noise3(vLocal * 900.0);
        float seen = smoothstep(0.0012, 0.0004, fwidth(vLocal.y) + fwidth(vLocal.x));
        float folds = mat == 10 ? 0.0 : noise3(vLocal * vec3(9.0, 34.0, 9.0) + 3.0) * 0.6 + noise3(vLocal * vec3(26.0, 60.0, 26.0)) * 0.4;
        n = bumpBy(n, folds * 0.0085 + weave * 0.00012 * seen);
        albedo *= (0.84 + 0.30 * folds) * (1.0 + 0.10 * weave * seen);
        wrap = 0.18; sheen = 0.35;
    } else if (mat == 2) {                   // fireproof blankets on the walls, sewn along the edges and held by snaps
        vec2 size = vec2(0.46, 0.36), q = vUv / size;
        q.x += 0.5 * mod(floor(q.y), 2.0);
        vec2 cell = floor(q), f = (fract(q) - 0.5) * size, e = size * 0.5 - abs(f);
        float edge = min(e.x, e.y), own = hash3(ivec3(cell, 7));
        float near = smoothstep(0.004, 0.001, fwidth(vUv.x) + fwidth(vUv.y));
        float puff = 0.010 * (1.0 - exp(-edge * 34.0));
        float creases = noise3(vec3(vUv * 9.0, own * 40.0)) * 0.55 + noise3(vec3(vUv * vec2(26.0, 18.0), own * 90.0)) * 0.30;
        float stitch = smoothstep(0.0012, 0.0004, abs(edge - 0.016)) * step(0.35, fract((e.x < e.y ? f.y : f.x) * 130.0));
        n = bumpBy(n, puff + creases * 0.0045 * smoothstep(0.0, 0.06, edge) - stitch * 0.0008 * near);
        albedo *= (0.90 + 0.12 * own) * (0.92 + 0.12 * creases) * (0.45 + 0.55 * smoothstep(0.0, 0.010, edge)) * (1.0 - 0.35 * stitch * near);
        albedo *= 1.0 + 0.07 * near * sin(vUv.x * 2600.0) * sin(vUv.y * 2600.0);
        float snap = length(e - vec2(0.030));
        if (snap < 0.0075) { albedo = vec3(0.30, 0.31, 0.33) * (0.7 + 0.5 * smoothstep(0.0075, 0.004, snap)); metal = 0.9; rough = 0.30; }
        else { wrap = 0.12; sheen = 0.15; }
    } else if (mat == 3) {                   // moulded panels, slightly worn
        float k = noise3(room * 5.0);
        rough = clamp(rough + (k - 0.5) * 0.12, 0.05, 1.0);
        albedo *= 0.93 + 0.10 * k;
        n = bumpBy(n, noise3(vLocal * 700.0) * 0.00006);
    } else if (mat == 4) {
        vec3 s = pow(texture(uScreens, vUv, -0.6).rgb, vec3(2.0));
        emit = s * 1.15;
        albedo = vec3(0.006); rough = 0.10;
    } else if (mat == 5) {
        emit = LAMP * mix(0.25, 3.4, uLamps);
    } else if (mat == 8) {                   // black visor: a dark mirror
        albedo = vec3(0.002); rough = 0.03;
    } else if (mat == 11) {                  // printed labels, ink from the screen texture
        float ink = texture(uScreens, vUv, -0.4).r;
        if (ink < 0.25) discard;
        emit = vColor.rgb * uGlow * 1.2;
    } else if (mat == 12) {                  // alarm lights
        emit = RED * (0.012 + uAlarm * 6.0);
    } else if (mat == 13) {                  // buttons that light up
        emit = albedo * (0.10 + uGlow * 5.0);
    } else if (mat == 14) {                  // hazard stripes
        albedo = mix(vec3(0.015), vec3(0.80, 0.50, 0.02), step(0.5, fract((vLocal.x + vLocal.y) * 28.0)));
    }

    vec3 lamp = LAMP * uLamps, r = reflect(-v, n);
    float nv = max(dot(n, v), 0.02);
    vec3 toRoomN = mat3(uToRoom) * n, toRoomR = mat3(uToRoom) * r, toRoomV = mat3(uToRoom) * v;

    if (uGlass > 0.5) {                      // window panes
        if (texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r < gl_FragDepth) discard;
        float f = 0.035 + 0.965 * pow(1.0 - nv, 5.0);
        float streaks = noise3(vec3(room.x * 7.0, room.y * 7.0, room.z * 2.0 + uTime * 14.0));
        vec3 c = plasma * (0.12 + 0.75 * streaks * streaks) * 1.2 + roomSeen(room, toRoomR, 0.05, lamp, vec3(0.0)) * f * 0.5;
        outColor = vec4(c / uExposure, 0.06);
        return;
    }

    vec3 f0 = mix(vec3(mat == 8 ? 0.11 : 0.04), albedo, metal), diff = albedo * (1.0 - metal), sum = vec3(0.0);
    float shade = keyShade(vPos + n * 0.012);
    // Ceiling lamps, two long tubes standing in for eight small ones
    for (int i = 0; i < 6; ++i) {
        vec3 L = vec3(i < 3 ? -0.62 : 0.62, 1.32, -0.80 + 0.47 * float(i % 3)) - room;
        float d2 = dot(L, L), d = sqrt(d2);
        L /= d;
        float nl = max((dot(toRoomN, L) + wrap) / (1.0 + wrap), 0.0);
        vec3 H = normalize(L + toRoomV);
        float a = max(rough * rough, 0.02), nh = max(dot(toRoomN, H), 0.0), D = nh * nh * (a * a - 1.0) + 1.0;
        float spec = min(a * a / (PI * D * D) * 0.25, 12.0);
        vec3 on = lamp * 0.50 / (d2 + 0.12) * mix(0.10, 1.0, shade);
        sum += (diff + spec * f0 * 1.2) * on * nl;
    }
    // Screens light faces, hands and laps
    for (int i = 0; i < 5; ++i) {
        vec3 L = uScreenAt[i] + vec3(0.0, 0.0, 0.02) - room;
        float d2 = dot(L, L), d = sqrt(d2);
        L /= d;
        float nl = max((dot(toRoomN, L) + 0.15 + wrap) / (1.15 + wrap), 0.0) * smoothstep(-0.1, 0.5, -L.z);
        sum += diff * uScreenLight[i] * nl * 0.17 / (d2 + 0.05);
    }
    // Light that has bounced around the cabin, darker towards the footwell
    float high = 0.5 + 0.5 * toRoomN.y;
    vec3 bounce = mix(vec3(0.13, 0.127, 0.122), vec3(0.23, 0.232, 0.24), high) * uLamps + vec3(0.022, 0.025, 0.032);
    bounce *= smoothstep(-1.5, 0.5, room.y) * 0.75 + 0.25;
    // Soft light from the windows, both rows
    float w1 = max(dot(toRoomN, normalize(vec3(0.0, 1.0, -0.75))) * 0.6 + 0.4, 0.0), w2 = max(dot(toRoomN, normalize(vec3(0.0, -1.0, -0.75))) * 0.6 + 0.4, 0.0);
    bounce += sky * (w1 * smoothstep(-1.2, 1.4, room.y) + w2 * 0.6 * smoothstep(1.2, -1.4, room.y)) * 0.20;
    sum += diff * bounce;
    // Alarm: red from both sides of the floor and the console
    if (uAlarm > 0.0) for (float s = -1.0; s < 2.0; s += 2.0) {
        vec3 L = vec3(s * 1.15, 0.95, -0.95) - room;
        float d2 = dot(L, L);
        sum += diff * RED * uAlarm * 0.72 * max((dot(toRoomN, L) / sqrt(d2) + 0.25) / 1.25, 0.0) / (d2 + 0.25);
    }
    sum += diff * sheen * pow(1.0 - nv, 3.0) * 0.18 * lamp;
    vec3 Fr = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - nv, 5.0);
    sum += roomSeen(room, toRoomR, rough, lamp, sky) * Fr * mix(1.0, 0.45, rough);
    vec3 color = (sum + emit) / uExposure;

    // The sun, only where it really gets in
    float ndl = max((dot(n, uSun) + wrap) / (1.0 + wrap), 0.0);
    if (ndl > 0.0) {
        float lit = shadowAt(vPos + n * 0.008, 0.0006);
        vec3 H = normalize(v + uSun);
        float a = max(rough * rough, 0.01), nh = max(dot(n, H), 0.0), D = nh * nh * (a * a - 1.0) + 1.0;
        color += (diff + min(a * a / (PI * D * D) * 0.25, 20.0) * f0) * sun * ndl * lit * 3.6;
    }
    // Engine fire and explosions flash in through the windows
    color += diff * fireLight(vPos, n, 0.5, 500.0) * 0.10 * w1;
    outColor = vec4(max(color, vec3(0.0)), 1.0);
}
