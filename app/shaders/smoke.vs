// Everything that is the same across a puff is worked out here, once per corner.
in vec3 vertexPosition;      // camera relative
in vec2 vertexTexCoord;
in vec3 vertexNormal;        // x heat, y seed (over 1000: a spark), z size
in vec4 vertexColor;         // r shade, g sunlight left after the smoke in front, b tint, a alpha
uniform mat4 mvp;
uniform vec3 uCamRight;
uniform vec3 uCamTop;
out vec3 vPos;
out vec2 vUv;
out vec3 vData;
flat out vec4 vColor;
flat out vec3 vSun;
flat out vec3 vAmb;
flat out vec3 vFireDir;
flat out vec3 vFire;
flat out vec3 vT;
flat out vec3 vAir;
out float vHeight;
void main() {
    vPos = vertexPosition; vUv = vertexTexCoord; vData = vertexNormal; vColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
    vHeight = altitudeOf(vPos);
    float dist = length(vPos), h = max(vHeight, 0.0);
    vec3 dir = vPos / max(dist, 0.01), up = upAt(vPos);
    vSun = sunlightAt(h, up) * vertexColor.g;
    vAmb = skyAmbient(h, up);
    vec3 L = uFirePos - vPos;
    float d2 = dot(L, L);
    vFireDir = L / sqrt(d2 + 0.01);
    vFire = uFire / (d2 + 1200.0 + 2.0 * vData.z * vData.z) + floodLight(vPos, up) * 0.8;
    vAir = airLight(dir, dist, 4, vT);
    vColor.a *= 1.0 - cloudBetween(dir, dist) * 0.95;
}
