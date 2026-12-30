// Volumetric cumulus around the base, marched at half resolution and stopped by whatever
// solid thing is in the way. Output is premultiplied light and coverage.
in vec2 vUv;
uniform vec3 uRight;
uniform vec3 uUpv;
uniform sampler2D uDepth;
uniform int uSteps;
out vec4 outColor;

void main() {
    outColor = vec4(0.0);
    float fade = 1.0 - smoothstep(14000.0, 34000.0, uCamH);
    vec2 s = vUv * 2.0 - 1.0;
    vec3 raw = uForward + uRight * s.x + uUpv * s.y;
    float stretch = length(raw);
    vec3 dir = raw / stretch;
    float d = texelFetch(uDepth, ivec2(gl_FragCoord.xy) * 2, 0).r;
    float tSolid = d >= 1.0 ? 1e9 : (exp2(d * LOG_FAR) - 1.0) * stretch;

    vec2 top = shell(dir, CLOUD_TOP), low = shell(dir, CLOUD_LOW);
    if (fade <= 0.0 || top.x > top.y || top.y <= 0.0) return;
    float a, b;
    if (uCamH < CLOUD_LOW) { a = low.y; b = top.y; }
    else {
        a = max(top.x, 0.0);
        b = low.x < low.y && low.x > 0.0 ? low.x : top.y;
    }
    b = min(b, min(tSolid, 75000.0));
    if (a >= b) return;

    float grow = pow(b / max(a, 60.0), 1.0 / float(uSteps)) - 1.0;
    float jitter = dither(gl_FragCoord.xy);
    vec3 sun = sunlightAt(2600.0, uCamUp), amb = skyAmbient(2600.0, uCamUp) + moonlightAt(2600.0, uCamUp) * 0.8;
    float mu = dot(dir, uSun);
    float phase = 0.55 * (1.0 - 0.36) / pow(1.36 - 1.2 * mu, 1.5) + 0.45 * (1.0 - 0.04) / pow(1.04 + 0.4 * mu, 1.5);
    float T = 1.0, meanT = 0.0, w = 0.0;
    vec3 sum = vec3(0.0);
    // Long strides through clear air, short ones inside cloud
    float t = a, stride = max(a, 60.0) * grow;
    t += stride * jitter * 0.35;
    for (int i = 0; i < uSteps * 2 && T > 0.02 && t < b; ++i) {
        vec3 p = dir * t;
        stride = max(max(t, 60.0) * grow, 25.0);
        if (cloudHull(p) <= 0.0) { t += stride; continue; }
        float dt = stride * 0.35;
        t += dt;
        float rho = cloudDensity(p, t < 9000.0 ? 6 : 4);
        if (rho <= 0.003) continue;
        float tau = 0.0, last = 0.0;
        for (int k = 0; k < 4; ++k) {
            float at = 60.0 * pow(2.6, float(k));
            tau += cloudDensity(p + uSun * at, 2) * (at - last);
            last = at;
        }
        float y = clamp((altitudeOf(p) - CLOUD_LOW) / (CLOUD_TOP - CLOUD_LOW), 0.0, 1.0);
        float light = exp(-tau * 0.011) + 0.32 * exp(-tau * 0.0026);
        vec3 c = sun * light * phase * 2.5 + amb * mix(0.55, 1.35, y);
        vec3 L = uFirePos - p;
        c += uFire * 0.5 / (dot(L, L) + 40000.0);
        float pass = exp(-rho * 0.010 * dt);
        sum += c * T * (1.0 - pass);
        meanT += t * T * (1.0 - pass); w += T * (1.0 - pass);
        T *= pass;
    }
    if (w <= 0.0) return;
    vec3 Ta;
    vec3 air = airLight(dir, meanT / w, 6, Ta);
    float far = 1.0 - smoothstep(35000.0, 75000.0, meanT / w);
    outColor = vec4(sum * Ta + air * (1.0 - T), 1.0 - T) * fade * far;
}
