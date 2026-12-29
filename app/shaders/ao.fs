#version 330
// Darkens corners and contact points inside the cabin, from depth alone.
in vec2 vUv;
uniform sampler2D uDepth;
uniform vec2 uTan;           // half size of the picture at one metre
out vec4 outColor;
const float LOG_FAR = 26.575425;
float metres(vec2 uv) { return exp2(textureLod(uDepth, uv, 0.0).r * LOG_FAR) - 1.0; }
vec3 at(vec2 uv) { float w = metres(uv); return vec3((uv * 2.0 - 1.0) * uTan * w, -w); }
void main() {
    float w = metres(vUv);
    if (w > 6.0) { outColor = vec4(1.0); return; }
    vec2 px = 1.0 / vec2(textureSize(uDepth, 0));
    vec3 p = at(vUv), a = at(vUv + vec2(px.x, 0.0)) - p, b = p - at(vUv - vec2(px.x, 0.0)), c = at(vUv + vec2(0.0, px.y)) - p, d = p - at(vUv - vec2(0.0, px.y));
    vec3 n = normalize(cross(abs(a.z) < abs(b.z) ? a : b, abs(c.z) < abs(d.z) ? c : d));
    float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832, dark = 0.0;
    for (int i = 0; i < 20; ++i) {
        float t = (float(i) + 0.5) / 20.0, g = turn + float(i) * 2.39996;
        float reach = mix(0.015, 0.22, t * t);
        vec3 q = at(vUv + vec2(cos(g), sin(g)) * reach / (w * uTan * 2.0)) - p;
        float l = length(q) + 1e-4;
        dark += max(dot(n, q) / l - 0.10, 0.0) * smoothstep(0.34, 0.08, l);
    }
    float k = 1.0 - clamp(dark / 20.0 * 2.3, 0.0, 0.82);
    outColor = vec4(k, k, k, 1.0);
}
