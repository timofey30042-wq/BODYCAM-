// BODYCAM ULTRA — общие биндинги, структуры и утилиты всех шейдеров.
// (каждый шейдер начинается с #version 460 и двух #extension, затем include этого файла)

#define MAX_BINDLESS 2048

layout(set = 0, binding = 0) uniform texture2D uTexImg[MAX_BINDLESS];
layout(set = 0, binding = 1) uniform sampler uTexSamp;
#define uTex(i) sampler2D(uTexImg[(i)], uTexSamp)

// set1 binding 0: данные кадра
struct Camera {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 prevViewProj;
    mat4 shadowVP[4];
    vec4 cascadeDepths;      // границы каскадов (линейная дистанция)
    vec4 sunDir;
    vec4 sunColor;
    vec4 cameraPos;
    vec4 resolution;
    vec4 fog;
    vec4 exposure;
    vec4 misc;
};
layout(set = 1, binding = 0, scalar) uniform FrameData { Camera cam; } uFrame;

layout(set = 1, binding = 1, scalar) buffer SBs { uint data[]; } SB[32];

// SSBO-слоты
#define SB_INSTANCES   0
#define SB_MATERIALS   1
#define SB_VISIBLE     2
#define SB_DRAWS       3
#define SB_MESHES      4
#define SB_SKIN        5
#define SB_SKINV       6
#define SB_PARTICLES   7
#define SB_LIGHTS      9
#define SB_CLUSTERS    10
#define SB_UIVTX       11
#define SB_PARTDRAW    12
#define SB_VERTS       14
#define SB_INDICES     15
#define SB_SKINSRC     16
#define SB_SKINLIST    17
#define SB_CULLINFO    18
#define SB_EMIT        19

// структуры (все смещения в байтах)
// Instance: mat4 transform, mat4 prevTransform, mesh, material, flags, userData  → 144 байта
// Material: albedo, normal, rmah, wear, colorFactor(4), params(4), params2(4) → 64 байта
// MeshInfo: vbOff, ibOff, indexCount, vertexCount, center(3), radius, flags, pad → 56 байт
// Light:    posType(4), colorRange(4), dirAngle(4) → 48 байт
// Particle: pos(3), kind, vel(3), size, age, life, seed, pad → 48 байт
const int INS_STRIDE = 144;
const int MAT_STRIDE = 64;
const int MESH_STRIDE = 56;
const int LIGHT_STRIDE = 48;
const int PART_STRIDE = 48;
const int MAXBONES = 64;
const int MAX_PER_MESH = 256;

uint su(uint sb, uint byteOff) { return SB[sb].data[byteOff >> 2]; }
float sf(uint sb, uint byteOff) { return uintBitsToFloat(SB[sb].data[byteOff >> 2]); }
vec2 sv2(uint sb, uint byteOff) { return vec2(uintBitsToFloat(SB[sb].data[byteOff >> 2]), uintBitsToFloat(SB[sb].data[(byteOff >> 2) + 1])); }
vec3 sv3(uint sb, uint byteOff) { return vec3(uintBitsToFloat(SB[sb].data[byteOff >> 2]), uintBitsToFloat(SB[sb].data[(byteOff >> 2) + 1]), uintBitsToFloat(SB[sb].data[(byteOff >> 2) + 2])); }
vec4 sv4(uint sb, uint byteOff) { return vec4(uintBitsToFloat(SB[sb].data[byteOff >> 2]), uintBitsToFloat(SB[sb].data[(byteOff >> 2) + 1]), uintBitsToFloat(SB[sb].data[(byteOff >> 2) + 2]), uintBitsToFloat(SB[sb].data[(byteOff >> 2) + 3])); }
mat4 smat(uint sb, uint byteOff) { return mat4(sv4(sb, byteOff), sv4(sb, byteOff + 16), sv4(sb, byteOff + 32), sv4(sb, byteOff + 48)); }

mat4 instanceTransform(uint inst) { return smat(SB_INSTANCES, inst * INS_STRIDE); }
mat4 instancePrevTransform(uint inst) { return smat(SB_INSTANCES, inst * INS_STRIDE + 64); }
uint instanceMesh(uint inst) { return su(SB_INSTANCES, inst * INS_STRIDE + 128); }
uint instanceMaterial(uint inst) { return su(SB_INSTANCES, inst * INS_STRIDE + 132); }
uint instanceFlags(uint inst) { return su(SB_INSTANCES, inst * INS_STRIDE + 136); }
uint instanceUserData(uint inst) { return su(SB_INSTANCES, inst * INS_STRIDE + 140); }

// storage images
#define SI_G0    0
#define SI_G1    1
#define SI_G2    2
#define SI_G3    3
#define SI_HDR   4
#define SI_SSAO  5
#define SI_SSR   6
#define SI_VOL   7
#define SI_BLOOM 8
#define SI_OUT   2
#define SI_AUX   10
// storage-изображения разбиты по форматам (требование Vulkan)
layout(set = 1, binding = 2, rgba16f) uniform image2D uImgF[16];   // float: g0, hdr, ssr, vol, bloom, aux
layout(set = 1, binding = 9, rgba8) uniform image2D uImgU8[8];     // 8bit: g1, g3, итоговый кадр
layout(set = 1, binding = 10, r8) uniform image2D uImgR8[4];       // r8: ssao
layout(set = 1, binding = 11, r32f) uniform image2D uImgR32F[4];   // r32f: hiz и scratch

// sampled
#define SP_DEPTH 0
#define SP_PREVHDR 1
#define SP_HIZ 2
#define SP_SSAO 3
#define SP_BLOOM 5
layout(set = 1, binding = 3) uniform sampler2D uSampled[8];   // 0 depth, 1 prevHDR, 2 hiz, 3 ssaoBlur, 4 volFogHalf
layout(set = 1, binding = 5) uniform sampler3D uIrradiance;
layout(set = 1, binding = 12) uniform sampler3D uVolTex;   // фроксельный туман (sampled)
layout(set = 1, binding = 13, rgba16f) uniform image3D uVolImg; // фроксельный туман (storage, read/write)
layout(set = 1, binding = 14) uniform sampler3D uVoxel;    // воксельная сетка столкновений частиц
layout(set = 1, binding = 15, rgba16f) uniform image2DArray uCubeImg; // выпечка неба (слой = грань)
layout(set = 1, binding = 6) uniform samplerCube uEnv;
layout(set = 1, binding = 7) uniform sampler2D uBrdfLut;
layout(set = 1, binding = 8) uniform sampler2DArrayShadow uShadow;



// ------------------------------------------------------------- утилиты
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 ACESFilm(vec3 x) {
    x *= 0.6;
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}
uint pcg(uint v) { uint state = v * 747796405u + 2891336453u; uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u; return (word >> 22u) ^ word; }
float pcgf(uint v) { return float(pcg(v)) / 4294967296.0; }
vec3 hash3(uint s) { return vec3(pcgf(s), pcgf(s + 1), pcgf(s + 2)); }
vec3 srgbToLinear(vec3 c) { return pow(c, vec3(2.2)); }
float D_GGX(float NoH, float a) { float a2 = a * a; float d = NoH * NoH * (a2 - 1.0) + 1.0; return a2 / (3.14159265 * d * d); }
float G_Smith(float NoV, float NoL, float a) { float a2 = a * a; float g1v = NoV + sqrt(NoV * (NoV - NoV * a2) + a2); float g1l = NoL + sqrt(NoL * (NoL - NoL * a2) + a2); return (g1v * g1l > 0.0) ? 1.0 / (g1v * g1l) : 0.0; }
vec3 F_Schlick(float u, vec3 f0) { return f0 + (1.0 - f0) * pow(1.0 - u, 5.0); }

vec3 shadeSurface(vec3 N, vec3 V, vec3 L, vec3 albedo, float rough, float metal, vec3 radiance, vec3 ambient, float ao) {
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0), NoV = max(dot(N, V), 1e-4), NoH = max(dot(N, H), 0.0), VoH = max(dot(V, H), 0.0);
    float a = max(rough * rough, 0.002);
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 spec = (D_GGX(NoH, a) * G_Smith(NoV, NoL, a)) * F_Schlick(VoH, f0) / max(4.0 * NoV * NoL, 1e-4);
    vec3 kd = (1.0 - F_Schlick(VoH, f0)) * (1.0 - metal);
    vec3 diffuse = kd * albedo / 3.14159265;
    return (diffuse + spec) * radiance * NoL + ambient * albedo * ao;
}

float linearDepth(float d, float zNear, float zFar) { return (zFar * zNear) / max(zNear - d * (zFar - zNear), 1e-6); }
