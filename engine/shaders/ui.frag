// UI: сплошной цвет или шрифтовой атлас (индекс в bindless).
#version 460
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in flat uint vTex;
layout(location = 0) out vec4 outColor;
void main() {
    vec4 c = vColor;
    if (vTex != 0xFFFFFFFFu) {
        float a = texture(uTex(vTex), vUV).r;
        c.a *= a;
    }
    if (c.a <= 0.002) discard;
    outColor = c;
}
