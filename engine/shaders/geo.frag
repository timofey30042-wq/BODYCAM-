// GBuffer: PBR (albedo/normal/roughness/metal/height), POM, трипланар,
// деталь-нормали, износ (царапины/пыль), тонировка по маске, velocity, emissive.
#version 460
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(push_constant) uniform PC { uvec2 pc; } uPC;

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNrm;
layout(location = 2) in vec2 vUV;
layout(location = 3) in float vCurv;
layout(location = 4) in flat uint vMat;
layout(location = 5) in vec3 vPrevWorld;
layout(location = 6) in flat uint vFlags;

float sampleHeight(uint tex, vec2 uv) { return texture(uTex(tex), uv).a; }

void main() {
    uint mo = vMat * MAT_STRIDE;
    uint albedoT = su(SB_MATERIALS, mo + 0);
    uint normalT = su(SB_MATERIALS, mo + 4);
    uint rmahT = su(SB_MATERIALS, mo + 8);
    uint wearT = su(SB_MATERIALS, mo + 12);
    vec4 colorFactor = sv4(SB_MATERIALS, mo + 16);
    vec4 params = sv4(SB_MATERIALS, mo + 32);
    vec4 params2 = sv4(SB_MATERIALS, mo + 48);
    uint fflags = uint(params2.z);
    uint detailT = uint(params2.w);
    bool triplanar = (fflags & 1u) != 0u;
    bool usePOM = (fflags & 2u) != 0u;
    bool tintMask = (fflags & 8u) != 0u;
    bool isWet = (fflags & 16u) != 0u;
    bool unlit = (fflags & 32u) != 0u;

    vec3 N = normalize(vNrm);
    vec3 V = normalize(uFrame.cam.cameraPos.xyz - vWorld);
    float uvScale = params.x;

    vec2 uv = vUV * uvScale;
    vec3 tw = vWorld * uvScale;
    vec3 blend = pow(abs(N), vec3(4.0));
    blend /= (blend.x + blend.y + blend.z);
    vec2 uvX = tw.zy, uvY = tw.xz, uvZ = tw.xy;

    // --- Parallax Occlusion Mapping по карте высот ---
    float pom = params2.x;
    if (usePOM && pom > 0.0 && !triplanar) {
        float steps = 8.0;
        vec2 dt = -(V.xy / max(abs(V.z), 0.2)) * pom * 0.08 / steps;
        float layer = 1.0 / steps;
        float h = 1.0;
        vec2 p = uv;
        float prev = 1.0, cur = sampleHeight(rmahT, p);
        for (int i = 0; i < 8; i++) {
            if (cur >= h) {
                float t = (prev - h) / max(prev - cur + layer, 1e-4);
                p = p + dt * t * steps;
                break;
            }
            prev = cur; cur = sampleHeight(rmahT, p + dt);
            h -= layer; p += dt;
        }
        uv = p;
    }

    // --- альбедо / rmah ---
    vec3 albedo;
    vec4 rm;
    if (triplanar) {
        albedo = texture(uTex(albedoT), uvX).rgb * blend.x + texture(uTex(albedoT), uvY).rgb * blend.y + texture(uTex(albedoT), uvZ).rgb * blend.z;
        rm = texture(uTex(rmahT), uvX) * blend.x + texture(uTex(rmahT), uvY) * blend.y + texture(uTex(rmahT), uvZ) * blend.z;
    } else {
        albedo = texture(uTex(albedoT), uv).rgb;
        rm = texture(uTex(rmahT), uv);
    }
    albedo = srgbToLinear(albedo);
    float ao = rm.r, rough = rm.g * params.y, metal = rm.b * params.z, height = rm.a;

    // --- нормаль ---
    vec3 nMap;
    if (triplanar) {
        vec3 nX = texture(uTex(normalT), uvX).rgb * 2.0 - 1.0;
        vec3 nY = texture(uTex(normalT), uvY).rgb * 2.0 - 1.0;
        vec3 nZ = texture(uTex(normalT), uvZ).rgb * 2.0 - 1.0;
        nMap = normalize(nX * blend.x + nY * blend.y + nZ * blend.z);
        vec3 nXw = normalize(vec3(0, 0, 1) * nMap.x + vec3(0, 1, 0) * nMap.y + vec3(1, 0, 0) * nMap.z);
        vec3 nYw = normalize(vec3(1, 0, 0) * nMap.x + vec3(0, 0, 1) * nMap.y + vec3(0, 1, 0) * nMap.z);
        vec3 nZw = normalize(vec3(1, 0, 0) * nMap.x + vec3(0, 1, 0) * nMap.y + vec3(0, 0, 1) * nMap.z);
        nMap = nXw * blend.x + nYw * blend.y + nZw * blend.z;
    } else {
        nMap = texture(uTex(normalT), uv).rgb * 2.0 - 1.0;
        nMap.y = -nMap.y;
        vec3 dpdx = dFdx(vWorld), dpdy = dFdy(vWorld);
        vec2 duvdx = dFdx(uv), duvdy = dFdy(uv);
        vec3 T = normalize(duvdx.x * dpdy - duvdy.x * dpdx + vec3(1e-5, 1e-5, 1e-5));
        vec3 B = normalize(cross(N, T) + vec3(1e-5, 1e-5, 1e-5));
        T = normalize(cross(B, N) + vec3(1e-5, 1e-5, 1e-5));
        nMap = normalize(mat3(T, B, N) * nMap);
    }
    // деталь-нормаль мелким тайлом
    if (detailT != 0u) {
        vec3 dn = texture(uTex(detailT), uv * 6.0).rgb * 2.0 - 1.0;
        nMap = normalize(nMap + dn * 0.35);
    }
    vec3 worldN = normalize(mix(N, nMap, clamp(params.w, 0.0, 1.0)));
    if (vFlags != 0u && (vFlags & 4u) != 0u) { /* двухсторонние */ }

    // --- износ: царапины, пыль, каверны ---
    if (wearT != albedoT) {
        vec3 wear = texture(uTex(wearT), uv * 0.7).rgb;
        float edge = smoothstep(0.5, 0.75, vCurv);
        float scratch = wear.r * clamp(edge * 1.6 + 0.25, 0.0, 1.0);
        metal = clamp(metal + scratch * 0.7, 0.0, 1.0);
        rough = clamp(rough + wear.g * 0.18 - scratch * 0.15, 0.05, 1.0);
        float dustMask = wear.g * clamp(1.0 - max(worldN.y, 0.0) * 1.4 + (1.0 - vCurv) * 0.5, 0.0, 1.0);
        albedo = mix(albedo, albedo * vec3(1.25, 1.18, 1.02) * 0.55 + vec3(0.06), clamp(dustMask, 0.0, 0.65));
        rough = clamp(rough + dustMask * 0.2, 0.0, 1.0);
    }
    // --- тонировка по маске (tmask) ---
    if (tintMask && colorFactor.a > 0.0) {
        float l = luma(albedo);
        vec3 tinted = colorFactor.rgb * (l * 4.0 + 0.02);
        albedo = mix(albedo, tinted, colorFactor.a * smoothstep(0.3, 0.7, vCurv));
    }
    // --- дождь: темнее и глянцевее, лужи в углублениях ---
    if (isWet && uFrame.cam.fog.w > 0.0) {
        float puddle = smoothstep(0.6, 0.72, height) * clamp(worldN.y, 0.0, 1.0);
        float wet = uFrame.cam.fog.w;
        albedo *= 1.0 - 0.35 * wet * (0.6 + puddle);
        rough = mix(rough, 0.04, wet * (0.7 + 0.3 * puddle));
    }

    // --- velocity ---
    vec4 cur = uFrame.cam.viewProj * vec4(vWorld, 1.0);
    vec4 prev = uFrame.cam.prevViewProj * vec4(vPrevWorld, 1.0);
    vec2 vel = (cur.xy / max(cur.w, 1e-6) - prev.xy / max(prev.w, 1e-6)) * 0.5;

    if (unlit) {
        float em = params2.y;
        imageStore(uImgU8[SI_G1], ivec2(gl_FragCoord.xy), vec4(albedo, 1.0));
        imageStore(uImgF[SI_G0], ivec2(gl_FragCoord.xy), vec4(worldN, 1.0));
        imageStore(uImgF[SI_G2], ivec2(gl_FragCoord.xy), vec4(vel, 0.0, 0.0));
        imageStore(uImgU8[SI_G3], ivec2(gl_FragCoord.xy), vec4(clamp(albedo * em, 0.0, 1.0), 1.0));
        return;
    }
    float emissive = params2.y;
    imageStore(uImgF[SI_G0], ivec2(gl_FragCoord.xy), vec4(worldN, clamp(rough, 0.04, 1.0)));
    imageStore(uImgU8[SI_G1], ivec2(gl_FragCoord.xy), vec4(albedo, metal));
    imageStore(uImgF[SI_G2], ivec2(gl_FragCoord.xy), vec4(vel, 0.0, 0.0));
    imageStore(uImgU8[SI_G3], ivec2(gl_FragCoord.xy), vec4(clamp(albedo * emissive, 0.0, 1.0), ao));
}
