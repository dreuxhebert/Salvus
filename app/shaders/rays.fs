#version 330
// Shafts of sunlight: smear whatever is bright around the sun outwards from it.
in vec2 vUv;
uniform sampler2D texture0;
uniform vec2 uSunAt;
uniform float uAspect;
out vec4 outColor;
void main() {
    vec2 step = (uSunAt - vUv) / 28.0 * 0.75;
    vec2 at = vUv + step * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 sum = vec3(0.0);
    float w = 1.0, total = 0.0;
    for (int i = 0; i < 28; ++i) {
        vec2 d = (at - uSunAt) * vec2(uAspect, 1.0);
        sum += min(texture(texture0, at).rgb, vec3(24.0)) * exp(-dot(d, d) * 60.0) * w;
        total += w; w *= 0.965; at += step;
    }
    outColor = vec4(sum / total, 1.0);
}
