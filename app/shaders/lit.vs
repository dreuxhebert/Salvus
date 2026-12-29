#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec2 vertexTexCoord2;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform float uInflate;      // used by the plasma pass
out vec3 vPos;               // camera relative
out vec3 vLocal;
out vec3 vNormal;
out vec3 vNormalLocal;
out vec2 vUv;
out vec2 vMat;
out vec4 vColor;
void main() {
    vLocal = vertexPosition;
    vNormalLocal = vertexNormal;
    vNormal = normalize(mat3(matModel) * vertexNormal);
    vec3 shift = vNormal * uInflate;
    vPos = (matModel * vec4(vertexPosition, 1.0)).xyz + shift;
    vUv = vertexTexCoord;
    vMat = vertexTexCoord2;
    vColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0) + (uInflate > 0.0 ? mvp * vec4(transpose(mat3(matModel)) * shift, 0.0) : vec4(0.0));
}
