#version 330
in vec2 vUv;
uniform sampler2D texture0;
uniform sampler2D uBloom;
uniform float uExposure;
uniform float uTime;
uniform float uFlash;
out vec4 outColor;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
    vec3 c = texture(texture0, vUv).rgb + texture(uBloom, vUv).rgb * 0.12;
    c += vec3(1.0, 0.7, 0.4) * uFlash;
    c *= uExposure;
    vec2 q = vUv - 0.5;
    c *= 1.0 - 0.45 * dot(q, q);
    c = aces(c);
    c = pow(c, vec3(1.0 / 2.2));
    float g = fract(sin(dot(gl_FragCoord.xy + fract(uTime) * 61.0, vec2(12.9898, 78.233))) * 43758.5453);
    c += (g - 0.5) / 160.0;      // hides banding in the sky
    outColor = vec4(c, dot(c, vec3(0.299, 0.587, 0.114)));
}
