// UI: вершины из буфера (pos.xy, uv, color rgba).
#version 460
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;
layout(location = 2) out flat uint vTex;
void main() {
    uint base = uint(gl_VertexIndex) * 9u;
    vec4 posUv = sv4(SB_UIVTX, base);
    vColor = sv4(SB_UIVTX, base + 16);
    uint misc = su(SB_UIVTX, base + 32);
    vUV = posUv.zw;
    vTex = misc;
    gl_Position = vec4(posUv.xy, 0.0, 1.0);
}
