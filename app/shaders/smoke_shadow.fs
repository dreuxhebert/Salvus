#version 330
// Smoke seen from the sun. Multiplies down the light that reaches the ground.
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 outColor;
void main() {
    float r = length(fragTexCoord * 2.0 - 1.0);
    outColor = vec4(0.0, 0.0, 0.0, smoothstep(1.0, 0.15, r) * fragColor.a);
}
