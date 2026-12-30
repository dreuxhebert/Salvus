#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec2 vertexTexCoord2;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
out vec3 vPos;               // camera relative
out vec3 vLocal;
out vec3 vNormal;
out vec2 vUv;
out vec2 vMat;
out vec4 vColor;
void main() {
    vLocal = vertexPosition;
    vNormal = normalize(mat3(matModel) * vertexNormal);
    vPos = (matModel * vec4(vertexPosition, 1.0)).xyz;
    vUv = vertexTexCoord;
    vMat = vertexTexCoord2;
    vColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
