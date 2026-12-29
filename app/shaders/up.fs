#version 330
in vec2 vUv;
uniform sampler2D texture0;
uniform vec2 uTexel;
out vec4 outColor;
void main() {
    vec3 s = vec3(0.0);
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        float w = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0);
        s += texture(texture0, vUv + vec2(x, y) * uTexel).rgb * w;
    }
    outColor = vec4(s / 16.0 * 0.85, 1.0);
}
