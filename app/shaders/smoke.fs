in vec3 vPos;
in vec2 vUv;
in vec3 vData;
flat in vec4 vColor;
flat in vec3 vSun;
flat in vec3 vAmb;
flat in vec3 vFireDir;
flat in vec3 vFire;
flat in vec3 vT;
flat in vec3 vAir;
in float vHeight;
uniform vec3 uCamRight;
uniform vec3 uCamTop;
uniform sampler2D uDepth;
uniform float uUseDepth;
out vec4 outColor;            // premultiplied
void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float z = dot(vPos, uForward), soft = 1.0;
    if (uUseDepth > 0.5) {    // fade out where the puff meets something solid
        float d = texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r;
        float solid = d >= 1.0 ? 1e9 : exp2(d * LOG_FAR) - 1.0;
        if (solid < z) discard;
        soft = clamp((solid - z) / (0.35 * vData.z + 0.05), 0.0, 1.0);
    }
    if (vData.y > 1000.0) {   // spark: a hot streak
        float glow = exp(-p.x * p.x * 7.0) * smoothstep(1.0, 0.2, abs(p.y));
        outColor = vec4(mix(vec3(1.0, 0.24, 0.04), vec3(1.0, 0.78, 0.45), clamp(vData.x, 0.0, 1.0)) * glow * vColor.a * 16.0 * vT, 0.0);
        return;
    }
    float seed = vData.y, r = length(p);
    if (r > 1.0) discard;
    float a = noise3(vec3(p * 1.5 + seed * 7.3, seed)), b = noise3(vec3(p * 3.7 - seed * 3.1, seed * 1.7)), c1 = noise3(vec3(p * 8.5 + seed, seed * 2.3)), c2 = noise3(vec3(p * 19.0, seed * 3.1));
    float puff = a * 0.48 + b * 0.27 + c1 * 0.16 + c2 * 0.09;
    float body = smoothstep(1.0, 0.18, r + (puff - 0.5) * 1.25);
    body *= smoothstep(1.0, 0.72, r);
    float alpha = body * vColor.a * soft;
    alpha *= smoothstep(-0.1, 0.30 * vData.z, vHeight);   // melt into the ground, no hard edge
    if (alpha < 0.003) discard;
    vec3 dir = normalize(vPos);
    // Treat each puff as a lumpy ball so light wraps around it
    vec2 lump = vec2(a - 0.5 + (b - 0.5) * 0.9 + (c1 - 0.5) * 0.7, b - 0.5 + (c1 - 0.5) * 0.9 + (c2 - 0.5) * 0.6) * 1.1;
    vec2 q = p * 0.85 + lump;
    vec3 n = normalize(uCamRight * q.x + uCamTop * q.y - dir * sqrt(max(0.06, 1.0 - min(dot(q, q), 0.94))));
    float mu = dot(dir, uSun);
    float wrap = clamp(dot(n, uSun) * 0.60 + 0.40, 0.0, 1.0);
    float through = (0.35 * pow(max(mu, 0.0), 4.0) + 1.1 * pow(max(mu, 0.0), 20.0)) * (1.0 - body * 0.8);
    float crease = mix(0.62, 1.12, smoothstep(0.25, 0.70, puff));
    vec3 albedo = vec3(1.0, mix(0.90, 0.985, vColor.b), mix(0.78, 0.965, vColor.b)) * vColor.r;
#ifdef WORLD
    albedo = uGroundTint / max(uGroundTint.r, 0.01) * vColor.r;
#endif
    vec3 up = normalize(uCamUp);
    vec3 c = albedo * (vSun * (wrap * 3.0 + through * 2.0) + vAmb * (0.80 + 0.40 * dot(n, up)) * mix(0.75, 1.0, vColor.g)) * crease;
    c += albedo * vFire * (0.25 + 0.75 * max(dot(n, vFireDir) * 0.7 + 0.3, 0.0)) * crease;
    float heat = vData.x;
    if (heat > 0.01) {         // burning gas: hottest in the folds, cooling to dull red
        float t = clamp(heat * 1.35 - (1.0 - puff) * 0.85 + (b - 0.5) * 0.5, 0.0, 1.0);
        c = mix(c, c * 0.25, smoothstep(0.0, 0.4, t));
        c += (vec3(1.0, 0.13, 0.015) * t + vec3(1.0, 0.42, 0.08) * t * t * 2.6 + vec3(1.0, 0.80, 0.50) * pow(t, 5.0) * 5.0) * 5.5;
    }
    c = c * vT + vAir;
    outColor = vec4(c * alpha, alpha);
}
