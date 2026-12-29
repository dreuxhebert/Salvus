in vec3 vPos;
in vec2 vUv;
in vec3 vData;
in vec4 vColor;
uniform vec3 uFire;
uniform vec3 uFirePos;
uniform vec3 uCamRight;
uniform vec3 uCamTop;
out vec4 outColor;            // premultiplied
void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float seed = vData.y * 97.0;
    float r = length(p);
    float puff = noise3(vec3(p * 1.7 + seed, seed)) * 0.55 + noise3(vec3(p * 4.1 - seed, seed * 1.7)) * 0.30 + noise3(vec3(p * 9.0, seed)) * 0.15;
    float body = smoothstep(1.0, 0.25, r + (puff - 0.5) * 0.95);
    float alpha = body * vColor.a;
    if (alpha < 0.003) discard;
    gl_FragDepth = logDepth(dot(vPos, uForward));
    alpha *= smoothstep(-0.1, 0.45 * vData.z, altitudeOf(vPos));   // melt into the ground, no hard edge
    float dist = length(vPos);
    vec3 dir = vPos / dist;
    // Pretend each puff is a ball so the light wraps around it
    vec3 n = normalize(uCamRight * (p.x + (puff - 0.5)) + uCamTop * (p.y + (puff - 0.5)) - dir * sqrt(max(0.05, 1.0 - min(r * r, 0.95))));
    float h = altitudeOf(vPos);
    vec3 up = upAt(vPos), sun = sunlightAt(h, up), amb = skyAmbient(h, up);
    float wrap = clamp(dot(n, uSun) * 0.55 + 0.45, 0.0, 1.0);
    float through = pow(max(dot(dir, uSun), 0.0), 8.0) * (1.0 - body) * 1.5;
    vec3 albedo = vColor.rgb;
    vec3 c = albedo * (sun * (wrap * 2.7 + through) + amb * (0.75 + 0.35 * dot(n, up)));
    vec3 L = uFirePos - vPos;
    c += albedo * uFire * (0.35 + 0.65 * max(dot(n, normalize(L)), 0.0)) / (dot(L, L) + 2500.0);
    float heat = vData.x;
    c += mix(vec3(1.0, 0.16, 0.02), vec3(1.0, 0.74, 0.36), clamp(heat - 0.35 + (puff - 0.5), 0.0, 1.0)) * heat * heat * 11.0 * smoothstep(0.25, 0.75, puff + heat * 0.3);
    vec3 T;
    vec3 air = airLight(dir, dist, 3, T);
    c = c * T + air;
    alpha *= 1.0 - cloudBetween(dir, dist) * 0.9;
    outColor = vec4(c * alpha, alpha);
}
