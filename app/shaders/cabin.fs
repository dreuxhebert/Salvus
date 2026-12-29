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
uniform vec3 uScreenLight[3];
uniform vec3 uScreenAt;          // middle of the centre screen
uniform vec3 uFaceDown;          // room direction of the planet, for light from below
out vec4 outColor;

const vec3 LAMP = vec3(1.0, 0.965, 0.90);
const vec3 RED = vec3(1.0, 0.055, 0.03);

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
    if (r.z < -0.05) {
        float t = (uScreenAt.z - p.z) / r.z;
        vec3 q = p + r * t - uScreenAt;
        if (t > 0.0 && abs(q.y) < 0.155 && abs(q.x) < 0.79) {
            float k = clamp(floor((q.x + 0.79) / 0.5267), 0.0, 2.0);
            vec2 at = vec2((k + clamp((q.x + 0.79 - k * 0.5267) / 0.5267, 0.0, 1.0)) / 3.0, 0.375 + (q.y / 0.31 + 0.5) * 0.625);
            vec3 s = textureLod(uScreens, at, 1.0 + rough * 8.0).rgb;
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
    } else if (mat == 2) {                   // quilted padding on the walls
        vec2 q = vUv / 0.17, w = abs(fract(vec2(q.x + q.y, q.x - q.y) * 0.5) - 0.5);
        float edge = 0.5 - max(w.x, w.y);
        n = bumpBy(n, 0.010 * sqrt(clamp(edge * 2.2, 0.0, 1.0)) + 0.0015 * noise2(vUv * 24.0));
        albedo *= 0.62 + 0.38 * smoothstep(0.0, 0.05, edge);
        wrap = 0.12; sheen = 0.15;
    } else if (mat == 3) {                   // moulded panels, slightly worn
        float k = noise3(room * 5.0);
        rough = clamp(rough + (k - 0.5) * 0.12, 0.05, 1.0);
        albedo *= 0.93 + 0.10 * k;
        n = bumpBy(n, noise3(vLocal * 700.0) * 0.00006);
    } else if (mat == 4) {
        vec3 s = pow(texture(uScreens, vUv).rgb, vec3(2.0));
        emit = s * 1.15;
        albedo = vec3(0.006); rough = 0.10;
    } else if (mat == 5) {
        emit = LAMP * mix(0.25, 3.4, uLamps);
    } else if (mat == 6) {
        albedo *= 0.94 + 0.12 * noise3(vLocal * 260.0);
        n = bumpBy(n, noise3(vLocal * 1400.0) * 0.00005);
        wrap = 0.35; rough = 0.46;
        emit = albedo * (vec3(0.20, 0.194, 0.187) * (0.6 + 0.4 * uLamps));      // small lamps in the helmet
    } else if (mat == 7) {                   // eyeball: looks along its own -z
        vec3 d = normalize(vLocal);
        float r = length(d.xy) / max(-d.z, 0.001);
        if (d.z > 0.0) r = 9.0;
        vec3 iris = pow(vColor.rgb, vec3(2.2)) * (0.6 + 0.8 * noise2(vec2(atan(d.y, d.x) * 9.0, r * 9.0)));
        albedo = mix(vec3(0.004), iris, smoothstep(0.17, 0.21, r));
        albedo = mix(albedo, vec3(0.012), smoothstep(0.38, 0.44, r));
        albedo = mix(albedo, vec3(0.62, 0.58, 0.55), smoothstep(0.44, 0.50, r));
        rough = 0.06;
    } else if (mat == 11) {                  // printed labels, ink from the screen texture
        float ink = texture(uScreens, vUv).r;
        if (ink < 0.25) discard;
        emit = vColor.rgb * uGlow * 1.2;
    } else if (mat == 12) {                  // alarm lights
        emit = RED * (0.05 + uAlarm * 6.0);
    } else if (mat == 13) {                  // buttons that light up
        emit = albedo * (0.10 + uGlow * 5.0);
    } else if (mat == 14) {                  // hazard stripes
        albedo = mix(vec3(0.015), vec3(0.80, 0.50, 0.02), step(0.5, fract((vLocal.x + vLocal.y) * 28.0)));
    }

    vec3 lamp = LAMP * uLamps, r = reflect(-v, n);
    float nv = max(dot(n, v), 0.02);
    vec3 toRoomN = mat3(uToRoom) * n, toRoomR = mat3(uToRoom) * r, toRoomV = mat3(uToRoom) * v;

    if (uGlass > 0.5) {                      // visors and window panes
        if (texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r < gl_FragDepth) discard;
        float f = 0.035 + 0.965 * pow(1.0 - nv, 5.0);
        if (mat == 9) {
            float streaks = noise3(vec3(room.x * 7.0, room.y * 7.0, room.z * 2.0 + uTime * 14.0));
            vec3 c = plasma * (0.12 + 0.75 * streaks * streaks) * 1.2 + roomSeen(room, toRoomR, 0.05, lamp, vec3(0.0)) * f * 0.5;
            outColor = vec4(c / uExposure, 0.06);
        } else {
            vec3 c = roomSeen(room, toRoomR, 0.02, lamp, sky) * f * 1.35;
            float glint = pow(max(dot(r, uSun), 0.0), 900.0) * shadowAt(vPos + n * 0.01, 0.0008);
            outColor = vec4(c / uExposure + sun * glint * 14.0, 0.05 + 0.35 * f);
        }
        return;
    }

    vec3 f0 = mix(vec3(0.04), albedo, metal), diff = albedo * (1.0 - metal), sum = vec3(0.0);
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
    for (int i = 0; i < 3; ++i) {
        vec3 L = uScreenAt + vec3(float(i - 1) * 0.5267, 0.0, 0.02) - room;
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
        vec3 skin = mat == 6 ? vec3(1.0, 0.86, 0.80) : vec3(1.0);
        color += (diff * skin + min(a * a / (PI * D * D) * 0.25, 20.0) * f0) * sun * ndl * lit * 3.6;
    }
    // Engine fire and explosions flash in through the windows
    color += diff * fireLight(vPos, n, 0.5, 500.0) * 0.10 * w1;
    outColor = vec4(max(color, vec3(0.0)), 1.0);
}
