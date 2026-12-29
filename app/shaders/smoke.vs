#version 330
in vec3 vertexPosition;      // camera relative
in vec2 vertexTexCoord;
in vec3 vertexNormal;        // x heat, y seed, z size
in vec4 vertexColor;
uniform mat4 mvp;
out vec3 vPos;
out vec2 vUv;
out vec3 vData;
out vec4 vColor;
void main() {
    vPos = vertexPosition; vUv = vertexTexCoord; vData = vertexNormal; vColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
