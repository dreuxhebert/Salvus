in vec3 vertexPosition;
uniform mat4 mvp;
uniform mat4 matModel;
uniform vec3 uBoxMin;
uniform vec3 uBoxMax;
out vec3 vLocal;
out vec3 vPos;
flat out vec3 vT;
flat out float vClear;
void main() {
    vLocal = mix(uBoxMin, uBoxMax, vertexPosition);
    vPos = (matModel * vec4(vLocal, 1.0)).xyz;
    vec3 c = (matModel * vec4(0.0, uBoxMin.y * 0.2, 0.0, 1.0)).xyz;
    float dist = max(length(c), 0.1);
    airLight(c / dist, dist, 4, vT);
    vClear = 1.0 - cloudBetween(c / dist, dist);
    gl_Position = mvp * vec4(vLocal, 1.0);
}
