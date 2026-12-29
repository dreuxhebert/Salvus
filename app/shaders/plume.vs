#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
uniform mat4 matModel;
uniform vec3 uBoxMin;
uniform vec3 uBoxMax;
out vec3 vLocal;
out vec3 vPos;
void main() {
    vLocal = mix(uBoxMin, uBoxMax, vertexPosition);
    vPos = (matModel * vec4(vLocal, 1.0)).xyz;
    gl_Position = mvp * vec4(vLocal, 1.0);
}
