// Тени: тот же vertex pulling, depth-only.
#version 460
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(push_constant) uniform ShadowPC { mat4 lightVP; uint mode; } uS;

void main() {
    uint inst;
    if (uS.mode == 0) inst = SB[SB_VISIBLE].data[uint(gl_BaseInstance) * MAX_PER_MESH + gl_InstanceIndex];
    else inst = uint(gl_InstanceIndex);
    uint mesh = instanceMesh(inst);
    uint flags = instanceFlags(inst);
    uint mi = mesh * MESH_STRIDE;
    uint vIdx = su(SB_INDICES, su(SB_MESHES, mi + 4) + uint(gl_VertexIndex) * 4);
    vec3 pos;
    if ((flags & 1u) != 0u) {
        pos = sv3(SB_SKINV, (instanceUserData(inst) + vIdx) * 8 * 4);
    } else {
        pos = sv3(SB_VERTS, su(SB_MESHES, mi) + vIdx * 36);
    }
    gl_Position = uS.lightVP * instanceTransform(inst) * vec4(pos, 1.0);
}
