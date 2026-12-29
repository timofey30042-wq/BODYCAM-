// Фрагменты частиц: мягкие формы по типам, аддитивное/альфа смешение.
#version 460
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec3 vColorIn;
layout(location = 1) in vec2 vLocal;
layout(location = 2) in flat float vKind;
layout(location = 3) in float vFade;
layout(location = 0) out vec4 outColor;
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
float noise2(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
void main() {
    float r = length(vLocal);
    float alpha = 1.0;
    if (vKind < 1.5) {
        // дым/пыль: мягкое пятно с шумом
        alpha = smoothstep(1.0, 0.15, r);
        float n = noise2(vLocal * 3.0 + vFade * 2.0) * 0.5 + 0.5;
        alpha *= mix(0.9, 0.25, vFade) * (0.6 + 0.4 * n);
    } else if (vKind < 2.5) {
        // искры: горячая точка
        alpha = smoothstep(0.5, 0.0, r);
    } else if (vKind < 3.5) {
        // обломки: почти непрозрачные
        alpha = smoothstep(1.0, 0.7, r) * 0.95;
    } else if (vKind < 4.5) {
        alpha = smoothstep(1.0, 0.1, r) * (1.0 - vFade) * 0.55;
    } else {
        // дождь/брызги: вытянутое пятно
        alpha = smoothstep(1.0, 0.4, abs(vLocal.x)) * smoothstep(1.0, 0.0, abs(vLocal.y)) * 0.5;
    }
    vec3 col = (vKind >= 1.5 && vKind < 2.5) ? vColorIn * (1.0 + (1.0 - r) * 3.0) : vColorIn;
    if (alpha < 0.01) discard;
    outColor = vec4(col * alpha, alpha);
}
