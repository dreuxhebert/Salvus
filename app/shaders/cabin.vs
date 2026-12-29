#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec2 vertexTexCoord2;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform vec3 uFace;          // jaw open, brows up, brows together: 0..1
out vec3 vPos;               // camera relative
out vec3 vLocal;
out vec3 vNormal;
out vec2 vUv;
out vec2 vMat;
out vec4 vColor;
void main() {
    vec3 p = vertexPosition;
    if (int(vertexColor.a * 255.0 + 0.5) == 6) {          // skin: move the face
        float front = smoothstep(-0.045, -0.075, p.z);
        float jaw = smoothstep(-0.0555, -0.0590, p.y) * smoothstep(-0.135, -0.085, p.y);
        p.y -= uFace.x * 0.013 * jaw * front * smoothstep(0.034, 0.012, abs(p.x));
        float brow = smoothstep(0.018, 0.028, p.y) * smoothstep(0.052, 0.036, p.y) * front;
        p.y += (uFace.y * 0.006 - uFace.z * 0.004 * smoothstep(0.045, 0.008, abs(p.x))) * brow;
        p.x -= sign(p.x) * uFace.z * 0.003 * brow;
    }
    vLocal = vertexPosition;
    vNormal = normalize(mat3(matModel) * vertexNormal);
    vPos = (matModel * vec4(p, 1.0)).xyz;
    vUv = vertexTexCoord;
    vMat = vertexTexCoord2;
    vColor = vertexColor;
    gl_Position = mvp * vec4(p, 1.0);
}
