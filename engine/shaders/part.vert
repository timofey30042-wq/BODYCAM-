// Частицы: процедурный билборд, world-space, мягкая глубина.
#version 460
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) out vec3 vColor;
layout(location = 1) out vec2 vLocal;
layout(location = 2) out flat float vKind;
layout(location = 3) out float vFade;
const int POOL = 32768;
void main() {
    uint i = gl_InstanceIndex;
    uint o = i * PART_STRIDE;
    vec3 pos = sv3(SB_PARTICLES, o);
    float kind = sf(SB_PARTICLES, o + 12);
    float size = sf(SB_PARTICLES, o + 28);
    float age = sf(SB_PARTICLES, o + 32);
    float life = sf(SB_PARTICLES, o + 36);
    float seed = sf(SB_PARTICLES, o + 40);
    vec2 corner = vec2(float(gl_VertexIndex & 1) * 2.0 - 1.0, float(gl_VertexIndex >> 1) * 2.0 - 1.0);
    vec3 toCam = normalize(uFrame.cam.cameraPos.xyz - pos);
    vec3 right = normalize(cross(vec3(0, 1, 0), toCam));
    vec3 up = cross(toCam, right);
    // дождь вытянут вдоль скорости
    float stretch = (kind > 4.5 && kind < 5.5) ? 6.0 : 1.0;
    vec3 vdir = sv3(SB_PARTICLES, o + 16);
    vec3 axis = (stretch > 1.0) ? normalize(vdir) : up;
    vec3 side = (stretch > 1.0) ? normalize(cross(axis, toCam)) : right;
    vec3 wpos = pos + (corner.x * side + corner.y * axis * stretch) * size;
    vec4 clip = uFrame.cam.viewProj * vec4(wpos, 1.0);
    if (size <= 0.0 || age >= life) clip = vec4(2.0, 2.0, 2.0, 1.0);  // за клипом
    gl_Position = clip;
    vLocal = corner;
    vKind = kind;
    float t = age / max(life, 1e-3);
    vFade = t;
    // цвет по типу
    vec3 sunCol = uFrame.cam.sunColor.rgb * uFrame.cam.sunDir.w;
    vec3 ambient = vec3(0.25, 0.28, 0.34) * (0.4 + uFrame.cam.sunDir.w);
    vec3 dustCol = sunCol * 0.35 + ambient;
    if (kind < 0.5) vColor = dustCol;
    else if (kind < 1.5) vColor = vec3(0.32, 0.3, 0.28) * (sunCol * 0.5 + ambient) * 2.0;
    else if (kind < 2.5) vColor = vec3(6.0, 3.6, 1.4);
    else if (kind < 3.5) vColor = sunCol * 0.5 + ambient;
    else if (kind < 4.5) vColor = vec3(0.35, 0.03, 0.02);
    else if (kind < 5.5) vColor = vec3(0.45, 0.5, 0.6) * (0.35 + sunCol);
    else vColor = vec3(0.6, 0.65, 0.7);
}
