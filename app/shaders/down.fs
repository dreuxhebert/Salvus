#version 330
in vec2 vUv;
uniform sampler2D texture0;
uniform vec2 uTexel;
uniform float uThreshold;
out vec4 outColor;
void main() {
    vec3 s = vec3(0.0);
    s += texture(texture0, vUv).rgb * 4.0;
    for (int y = -1; y <= 1; y += 2) for (int x = -1; x <= 1; x += 2) s += texture(texture0, vUv + vec2(x, y) * uTexel).rgb * 3.0;
    s /= 16.0;
    if (uThreshold > 0.0) {
        s = min(s, vec3(40.0));
        float l = max(s.r, max(s.g, s.b));
        s *= smoothstep(uThreshold * 0.6, uThreshold * 1.6, l);
    }
    outColor = vec4(s, 1.0);
}
