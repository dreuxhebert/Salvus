// Exhaust, marched as glowing gas. Local space: nozzle exits at y = 0, flow towards -y.
in vec3 vLocal;
in vec3 vPos;
flat in vec3 vT;
flat in float vClear;
uniform vec3 uBoxMin;
uniform vec3 uBoxMax;
uniform vec3 uEye;           // camera in local space
uniform vec4 uJets[9];       // x, y, z, power
uniform int uJetCount;
uniform float uSpread;       // 0 at sea level, 1 in vacuum
uniform float uLength;
uniform float uReach;        // radius of the engine cluster
uniform float uSize;         // nozzle exit radius
uniform float uGround;       // metres from the nozzles to the ground along the flow
uniform sampler2D uDepth;
uniform float uUseDepth;
uniform vec3 uColor;
out vec4 outColor;

void main() {
    float back = length(vLocal - uEye);
    vec3 dir = (vLocal - uEye) / back;
    vec3 inv = 1.0 / (dir + vec3(equal(dir, vec3(0.0))) * 1e-6);
    vec3 a = (uBoxMin - uEye) * inv, b = (uBoxMax - uEye) * inv;
    vec3 lo = min(a, b), hi = max(a, b);
    float t0 = max(max(lo.x, lo.y), max(lo.z, 0.0)), t1 = min(hi.x, min(hi.y, hi.z));
    if (uUseDepth > 0.5) {   // stop at anything solid
        float d = texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r;
        if (d < 1.0) t1 = min(t1, (exp2(d * LOG_FAR) - 1.0) * back / max(dot(vPos, uForward), 0.01));
    }
    if (t1 <= t0) discard;

    // Only march where there is gas: a slice around the point nearest the axis.
    float tm = clamp(-dot(uEye.xz, dir.xz) / max(dot(dir.xz, dir.xz), 1e-5), t0, t1);
    float yNear = clamp(-(uEye.y + dir.y * tm), 0.0, uLength);
    float wide = (uReach + uSize * 2.5 + yNear * (uSpread * 0.5 + 0.05)) * 2.3 / max(length(dir.xz), 0.06);
    t0 = max(t0, tm - wide); t1 = min(t1, tm + wide);
    const int N = 40;
    float dt = (t1 - t0) / float(N);
    float jitter = fract(dither(gl_FragCoord.xy) + uTime * 7.31);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < N; ++i) {
        vec3 p = uEye + dir * (t0 + (float(i) + jitter) * dt);
        float s = -p.y;                       // metres behind the nozzles
        if (s < -0.5 || s > uGround) continue;
        float along = s / uLength;
        if (along > 1.0) continue;
        float fade = pow(1.0 - along, 1.5);
        // Turbulence races down the jet and eats into it further out
        vec3 np = vec3(p.x * 0.50, p.y * 0.16 + uTime * 46.0 * 0.5, p.z * 0.50) / max(uSize, 0.6);
        float swirl = noise3(np) * 0.62 + noise3(np * 2.7 + 9.0) * 0.38;
        float rag = (swirl - 0.5) * 2.0 * smoothstep(0.02, 0.55, along);
        for (int j = 0; j < uJetCount; ++j) {
            float power = uJets[j].w;
            if (power < 0.02) continue;
            // Jets lean together as they mix into one
            vec2 c = uJets[j].xz * mix(1.0, 0.45, smoothstep(0.0, 0.5, along));
            float r = length(p.xz - c);
            float width = uSize * 0.86 + max(s, 0.0) * (0.016 + uSpread * 0.50) + along * along * uSize * 2.6;
            float x = r / width * (1.0 + rag * 0.75);
            if (x > 2.6) continue;
            float thin = uSize / width;       // same gas spread over a wider disc
            float shell = exp(-x * x * 2.0);
            float core = exp(-x * x * 7.0);
            float cell = s / (uSize * 3.6);
            // Shock diamonds: bright where the cone closes, dark in between
            float phase = fract(cell);
            float cone = smoothstep(0.55, 0.0, x - (1.0 - phase) * 0.45) * smoothstep(0.0, 0.25, phase) * smoothstep(1.0, 0.72, phase);
            float shock = cone * exp(-cell * 0.30) * (1.0 - uSpread) * smoothstep(0.0, 0.4, cell);
            vec3 edge = mix(vec3(1.0, 0.27, 0.055), vec3(0.30, 0.42, 1.0), uSpread);
            vec3 heart = mix(vec3(1.0, 0.56, 0.22), vec3(0.60, 0.70, 1.0), uSpread);
            float body = shell * (0.35 + 1.1 * swirl);
            sum += power * fade * pow(thin, 1.35) * (edge * body * 1.35 + heart * core * 1.35 * exp(-along * 2.2) + vec3(1.0, 0.80, 0.58) * shock * 3.6) * dt / uSize;
        }
    }
    sum *= uColor * vT * vClear * mix(0.85, 0.62, uSpread);
    outColor = vec4(min(sum, vec3(60.0)), 0.0);
}
