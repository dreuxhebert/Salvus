#version 330
// Puts the half-size clouds over the picture without leaking across sharp edges.
in vec2 vUv;
uniform sampler2D texture0;
uniform sampler2D uDepth;
out vec4 outColor;
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float here = texelFetch(uDepth, px, 0).r;
    ivec2 size = textureSize(texture0, 0), base = (px - 1) / 2 - 1;
    vec4 sum = vec4(0.0);
    float total = 1e-5;
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
        ivec2 at = clamp(base + ivec2(x, y), ivec2(0), size - 1);
        float w = 1.0 / (0.0005 + abs(texelFetch(uDepth, at * 2, 0).r - here));
        sum += texelFetch(texture0, at, 0) * w;
        total += w;
    }
    outColor = sum / total;
}
