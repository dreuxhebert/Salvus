// Exhaust, marched as glowing gas. Local space: nozzle exits at y = 0, flow towards -y.
in vec3 vLocal;
in vec3 vPos;
uniform vec3 uBoxMin;
uniform vec3 uBoxMax;
uniform vec3 uEye;           // camera in local space
uniform vec4 uJets[9];       // x, y, z, power
uniform int uJetCount;
uniform float uSpread;       // 0 at sea level, 1 in vacuum
uniform float uLength;
uniform float uReach;        // radius of the engine cluster
uniform float uSize;         // nozzle exit radius
out vec4 outColor;

void main() {
    vec3 dir = normalize(vLocal - uEye);
    vec3 inv = 1.0 / (dir + vec3(equal(dir, vec3(0.0))) * 1e-6);
    vec3 a = (uBoxMin - uEye) * inv, b = (uBoxMax - uEye) * inv;
    vec3 lo = min(a, b), hi = max(a, b);
    float t0 = max(max(lo.x, lo.y), max(lo.z, 0.0)), t1 = min(hi.x, min(hi.y, hi.z));
    if (t1 <= t0) discard;
    // Depth test against the part of the plume nearest the ray, not the box.
    float tm = clamp(-dot(uEye.xz, dir.xz) / max(dot(dir.xz, dir.xz), 1e-5), t0, t1);
    float back = length(vLocal - uEye);
    gl_FragDepth = logDepth(dot(vPos * (tm / back), uForward));

    // Only march where there is gas: a slice around the point nearest the axis.
    float yNear = clamp(-(uEye.y + dir.y * tm), 0.0, uLength);
    float wide = (uReach + uSize * 2.5 + yNear * (uSpread * 0.5 + 0.03)) * 2.3 / max(length(dir.xz), 0.06);
    t0 = max(t0, tm - wide); t1 = min(t1, tm + wide);
    const int N = 44;
    float dt = (t1 - t0) / float(N);
    float jitter = hash3(ivec3(gl_FragCoord.xy, int(uTime * 60.0)));
    vec3 sum = vec3(0.0);
    float veil = 0.0;
    for (int i = 0; i < N; ++i) {
        vec3 p = uEye + dir * (t0 + (float(i) + jitter) * dt);
        float s = -p.y;                       // metres behind the nozzles
        if (s < -0.5) continue;
        float along = s / uLength;
        if (along > 1.0) continue;
        float fade = pow(1.0 - along, 1.6);
        float swirl = noise3(vec3(p.x * 0.55, p.y * 0.22 + uTime * 42.0, p.z * 0.55) / max(uSize, 0.6));
        for (int j = 0; j < uJetCount; ++j) {
            float power = uJets[j].w;
            if (power < 0.02) continue;
            // Jets lean together as they mix into one
            vec2 c = uJets[j].xz * mix(1.0, 0.45, smoothstep(0.0, 0.5, along));
            float r = length(p.xz - c);
            float width = uSize * (0.80 + s * 0.028 / uSize * 0.5) + s * uSpread * 0.50 + along * uSize * 1.7;
            float x = r / width;
            if (x > 2.6) continue;
            float thin = uSize / width;       // same gas spread over a wider disc
            float shell = exp(-x * x * 2.4);
            float core = exp(-x * x * 9.0);
            float cell = s / (uSize * 3.4);
            float shock = pow(max(0.0, cos(cell * PI * 2.0)), 6.0) * exp(-cell * 0.42) * core * (1.0 - uSpread);
            vec3 edge = mix(vec3(1.0, 0.36, 0.10), vec3(0.32, 0.45, 1.0), uSpread);
            vec3 heart = mix(vec3(1.0, 0.76, 0.46), vec3(0.62, 0.72, 1.0), uSpread);
            float body = shell * (0.45 + 0.9 * swirl);
            sum += power * fade * pow(thin, 1.4) * (edge * body * 1.1 + heart * core * 3.6 * exp(-along * 2.5) + vec3(1.0, 0.86, 0.72) * shock * 12.0) * dt / uSize;
        }
    }
    vec3 T;
    float dist = length(vPos) * tm / back;
    airLight(normalize(vPos), dist, 3, T);
    sum *= T * (1.0 - cloudBetween(normalize(vPos), dist)) * mix(0.75, 0.62, uSpread);
    outColor = vec4(min(sum, vec3(60.0)), 0.0);
}
