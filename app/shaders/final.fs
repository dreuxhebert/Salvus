#version 330
in vec2 vUv;
uniform sampler2D texture0;
uniform sampler2D uBloom;
uniform sampler2D uRays;
uniform float uRayPower;
uniform float uExposure;
uniform float uTime;
uniform float uFlash;
uniform float uShare;        // 1 / number of motion-blur slices
uniform float uBars;         // height of the cinema bars, 0..0.5
out vec4 outColor;
// Filmic curve fitted to the ACES reference (Stephen Hill)
vec3 film(vec3 c) {
    c = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777) * c;
    c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);
    return clamp(mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602) * c, 0.0, 1.0);
}
void main() {
    vec3 c = texture(texture0, vUv).rgb;
    c += texture(uBloom, vUv).rgb * 0.10 + texture(uRays, vUv).rgb * uRayPower;
    c += vec3(1.0, 0.7, 0.4) * uFlash;
    c *= uExposure;
    vec2 q = vUv - 0.5;
    c *= 1.0 - 0.55 * dot(q, q);
    c *= vec3(1.035, 0.985, 1.02);
    c = film(c * 1.6);
    c = pow(c, vec3(1.0 / 2.2));
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(l), c, 1.10);
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.22);      // a touch more contrast
    c += mix(vec3(-0.004, 0.0, 0.010), vec3(0.012, 0.004, -0.010), l);   // cool shadows, warm lights
    float g = fract(sin(dot(gl_FragCoord.xy + fract(uTime) * 61.0, vec2(12.9898, 78.233))) * 43758.5453);
    c += (g - 0.5) / 130.0;      // hides banding in the sky
    if (abs(q.y) > 0.5 - uBars) c = vec3(0.0);
    outColor = vec4(c, dot(c, vec3(0.299, 0.587, 0.114))) * uShare;
}
