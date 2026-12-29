// Вершины: pulling из SSBO, indirect-инстансы, скиннинг читается из готового буфера.
#version 460
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(push_constant) uniform PC { uvec2 pc; } uPC;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNrm;
layout(location = 2) out vec2 vUV;
layout(location = 3) out float vCurv;
layout(location = 4) out flat uint vMat;
layout(location = 5) out vec3 vPrevWorld;
layout(location = 6) out flat uint vFlags;

// SVert: pos(3), nrm+curv(4), uv(2) = 9 float'ов; KVert: +j/w packed = 2 uint = 11 float'ов
void main() {
    uint mode = uPC.pc.x;               // 0/2 = indirect (firstInstance = mesh), 1 = direct (gl_InstanceIndex = instance)
    uint inst;
    if (mode == 1) inst = gl_InstanceIndex;
    else inst = SB[SB_VISIBLE].data[uint(gl_BaseInstance) * MAX_PER_MESH + gl_InstanceIndex];

    uint mesh = instanceMesh(inst);
    uint flags = instanceFlags(inst);
    uint mi = mesh * MESH_STRIDE;
    uint indexCount = su(SB_MESHES, mi + 8);
    uint iIdx = su(SB_MESHES, mi + 4) + uint(gl_VertexIndex) * 4;

    uint vIdx = su(SB_INDICES, iIdx);   // SB_INDICES = 15

    vec3 pos; vec4 nrm; vec2 uv;
    if ((flags & 1u) != 0u) {
        // скинненный: готовые вершины из буфера скиннинга (8 float'ов на вершину)
        uint skinBase = instanceUserData(inst);
        uint o = (skinBase + vIdx) * 8 * 4;
        pos = sv3(SB_SKINV, o);
        nrm = sv4(SB_SKINV, o + 16);
        // uv читаем из исходного скинненного меша (KVert: pos 12, nrm 16, uv 8 → uv по смещению 28)
        uint src = su(SB_MESHES, mi + 36) + uint(gl_VertexIndex) * 44;
        uv = vec2(sf(SB_SKINSRC, src + 28), sf(SB_SKINSRC, src + 32));
    } else {
        uint o = su(SB_MESHES, mi) + vIdx * 36;
        pos = sv3(SB_VERTS, o);
        nrm = sv4(SB_VERTS, o + 12);
        uv = sv2(SB_VERTS, o + 28);
    }
    mat4 tr = instanceTransform(inst);
    vec4 wp = tr * vec4(pos, 1.0);
    mat3 nm = mat3(tr);
    vec3 wn = normalize(nm * nrm.xyz);

    gl_Position = uFrame.cam.viewProj * wp;
    if ((flags & 2u) != 0u) {          // viewmodel: всегда перед сценой
        gl_Position.z = gl_Position.w * 0.99999;
    }
    vWorld = wp.xyz;
    vPrevWorld = (instancePrevTransform(inst) * vec4(pos, 1.0)).xyz;
    vNrm = wn;
    vUV = uv;
    vCurv = nrm.w;
    vMat = instanceMaterial(inst);
    vFlags = flags;
}
