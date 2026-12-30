#version 330
in vec2 vUv;
uniform sampler2D texture0;   // luma in alpha
uniform vec2 uTexel;
uniform float uPlain;         // 1: leave it alone, it would chew up small print
out vec4 outColor;
void main() {
    if (uPlain > 0.5) { outColor = vec4(texture(texture0, vUv).rgb, 1.0); return; }
    float m = texture(texture0, vUv).a;
    float nw = texture(texture0, vUv + vec2(-1, -1) * uTexel).a, ne = texture(texture0, vUv + vec2(1, -1) * uTexel).a;
    float sw = texture(texture0, vUv + vec2(-1, 1) * uTexel).a, se = texture(texture0, vUv + vec2(1, 1) * uTexel).a;
    float lo = min(m, min(min(nw, ne), min(sw, se))), hi = max(m, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.03, hi * 0.10)) { outColor = vec4(texture(texture0, vUv).rgb, 1.0); return; }
    vec2 d = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) * 0.03125, 1.0 / 128.0);
    d = clamp(d / (min(abs(d.x), abs(d.y)) + reduce), -8.0, 8.0) * uTexel;
    vec3 a = 0.5 * (texture(texture0, vUv + d * (1.0 / 3.0 - 0.5)).rgb + texture(texture0, vUv + d * (2.0 / 3.0 - 0.5)).rgb);
    vec4 e1 = texture(texture0, vUv - d * 0.5), e2 = texture(texture0, vUv + d * 0.5);
    vec3 b = a * 0.5 + 0.25 * (e1.rgb + e2.rgb);
    float lb = dot(b, vec3(0.299, 0.587, 0.114));
    outColor = vec4(lb < lo || lb > hi ? a : b, 1.0);
}
