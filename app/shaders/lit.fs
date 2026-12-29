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
uniform float uSoot;         // 0..1
uniform float uHeat;         // skin temperature, K
uniform float uThrottle;     // engine glow
uniform vec3 uWind;
uniform float uPlasma;       // > 0 when drawing the re-entry glow
uniform vec3 uFire;
uniform vec3 uFirePos;
uniform float uLamp;
uniform float uShock;
out vec4 outColor;

vec3 blackbody(float t) {    // rough glow colour, zero below about 750 K
    float x = max(0.0, (t - 750.0) / 1000.0);
    return vec3(1.0, 0.22 + 0.25 * min(x, 1.6), 0.04 + 0.12 * x * x) * x * x * 6.0;
}
float hexTiles(vec2 p, out vec2 id) {
    vec2 s = vec2(1.0, 1.7320508);
    vec4 c = floor(vec4(p, p - vec2(0.5, 1.0)) / s.xyxy) + 0.5;
    vec4 h = vec4(p - c.xy * s, p - (c.zw + 0.5) * s);
    bool a = dot(h.xy, h.xy) < dot(h.zw, h.zw);
    vec2 q = abs(a ? h.xy : h.zw);
    id = a ? c.xy : c.zw + 7.5;
    return 0.5 - max(dot(q, s * 0.5), q.x);
}
vec3 environment(vec3 r, vec3 up, float h, float rough, vec3 sun, vec3 amb) {
    float y = dot(r, up);
    float inAir = exp(-max(h, 0.0) / 14000.0);
    vec3 sky = mix(amb * 2.2 + sun * 0.18 * inAir, amb * 1.1, pow(max(y, 0.0), 0.5));
    float day = max(dot(up, uSun), 0.0);
    vec3 ground = mix(vec3(0.20, 0.19, 0.15), vec3(0.10, 0.17, 0.26), smoothstep(2000.0, 40000.0, h)) * (sun * day * 2.2 + amb);
    float w = mix(0.03, 0.6, rough);
    return mix(ground, sky, smoothstep(-w, w, y));
}

void main() {
    float dist = length(vPos);
    vec3 dir = vPos / dist, v = -dir;
    gl_FragDepth = logDepth(dot(vPos, uForward));
    vec3 n = normalize(vNormal);
    if (dot(n, v) < 0.0) n = -n;     // seen from inside (engine bells, canopies)

    if (uPlasma > 0.0) {
        float facing = dot(n, uWind);
        float rim = pow(1.0 - abs(dot(n, v)), 2.0);
        float flick = noise3(vLocal * vec3(1.5, 0.7, 1.5) + uWind * uTime * -26.0);
        float front = smoothstep(-0.15, 0.95, facing);
        if (uShock > 0.5) {      // the smooth shock layer standing off the hull
            float soft = pow(abs(dot(n, v)), 0.8);
            outColor = vec4(mix(vec3(1.0, 0.24, 0.10), vec3(1.0, 0.66, 0.50), front * front) * uPlasma * front * (0.35 + 0.65 * (1.0 - soft)) * smoothstep(0.0, 0.25, soft) * (0.7 + 0.5 * flick) * 0.9, 0.0);
            return;
        }
        vec3 c = mix(vec3(1.0, 0.20, 0.06), vec3(1.0, 0.62, 0.42), front);
        c = mix(c, vec3(0.75, 0.45, 1.0), 0.25 * (1.0 - front));
        outColor = vec4(c * uPlasma * (front * 1.3 + rim * front * 0.8 + 0.03) * (0.55 + 0.7 * flick), 0.0);
        return;
    }

    int mat = int(vColor.a * 255.0 + 0.5);
    vec3 albedo = pow(vColor.rgb, vec3(2.2));
    float metal = vMat.x, rough = vMat.y;
    vec3 emit = vec3(0.0);
    float fine = smoothstep(0.03, 0.004, fwidth(vUv.y));   // drop tiny lines when far away

    if (mat == 6) mat = vNormalLocal.z > 0.12 ? 2 : 1;       // ship: tiles on the belly only
    if (mat == 1 || mat == 8) {
        if (mat == 8) {
            vec4 d = texture(uDecal, vec2(vUv.x, vUv.y));
            albedo = mix(albedo, vec3(0.012, 0.014, 0.02), d.a);
        } else {
            // Welded rings, vertical seams and slightly mismatched panels
            vec2 cell = vec2(vUv.x / 3.14, vUv.y / 1.85);
            vec2 f = abs(fract(cell) - 0.5);
            float line = max(smoothstep(0.492, 0.498, f.y), smoothstep(0.494, 0.499, f.x));
            float tone = hash3(ivec3(floor(cell), 3));
            albedo *= 0.94 + 0.09 * tone;
            albedo *= 1.0 - 0.45 * line * fine;
            rough = clamp(rough + (tone - 0.5) * 0.10, 0.05, 1.0);
            float streak = noise2(vec2(vUv.x * 2.5, vUv.y * 0.12));
            albedo *= 0.93 + 0.10 * streak;
        }
    } else if (mat == 2) {
        vec2 id;
        float e = hexTiles(vUv * 2.6, id);
        float tone = hash3(ivec3(floor(id * 2.0), 9));
        albedo = vec3(0.020, 0.021, 0.024) * (0.7 + 0.9 * tone);
        albedo = mix(albedo, vec3(0.055), smoothstep(0.035, 0.0, e) * fine * 1.4);
        rough = 0.55 + 0.2 * tone; metal = 0.0;
    } else if (mat == 3) {
        emit += vec3(1.0, 0.28, 0.06) * uThrottle * smoothstep(0.75, 0.0, vUv.y) * 1.6;
    } else if (mat == 4) {
        emit += vec3(1.0, 0.72, 0.38) * 0.9;
    } else if (mat == 5) {
        float k = noise3(vLocal * 0.7) * 0.6 + noise3(vLocal * 4.0) * 0.4;
        albedo *= 0.72 + 0.5 * k;
    } else if (mat == 7) {
        emit += albedo * uLamp * 14.0;
    }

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
    float ndl = max(dot(n, uSun), 0.0);
    float lit = ndl > 0.0 ? shadowAt(vPos + n * 0.12, 0.0004) : 0.0;
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 H = normalize(v + uSun);
    float a = max(rough * rough, 0.004), nh = max(dot(n, H), 0.0), nv = max(dot(n, v), 0.02);
    float D = nh * nh * (a * a - 1.0) + 1.0;
    D = a * a / (PI * D * D);
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float G = 0.25 / ((ndl * (1.0 - k) + k) * (nv * (1.0 - k) + k));
    vec3 F = f0 + (1.0 - f0) * pow(1.0 - max(dot(v, H), 0.0), 5.0);
    vec3 color = ((1.0 - F) * (1.0 - metal) * albedo + min(D * G, 60.0) * F) * sun * ndl * lit * 4.3;

    // Everything that is not direct sun
    float skyward = 0.5 + 0.5 * dot(n, up);
    vec3 bounce = mix(vec3(0.24, 0.21, 0.16), vec3(0.14, 0.24, 0.40), smoothstep(2000.0, 40000.0, h)) * (sun * max(dot(up, uSun), 0.0) * 1.7 + amb * 0.5);
    color += albedo * (1.0 - metal) * mix(bounce, amb * 1.15, skyward);
    vec3 Fr = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - nv, 5.0);
    color += environment(reflect(-v, n), up, h, rough, sun, amb) * Fr * mix(1.0, 0.55, rough);
    vec3 L = uFirePos - vPos;
    float d2 = dot(L, L);
    color += (albedo * 0.8 + f0 * 0.4) * uFire * max(dot(n, normalize(L)) * 0.8 + 0.2, 0.0) / (d2 + 500.0);
    color += emit;

    vec3 T;
    vec3 air = airLight(dir, dist, 5, T);
    color = color * T + air;
    float cloud = cloudBetween(dir, dist);
    color = mix(color, air + sun * 1.6 + amb, cloud);
    outColor = vec4(max(color, vec3(0.0)), 1.0);
}
