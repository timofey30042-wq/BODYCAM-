// BODYCAM ULTRA — рендерер: forward+ (clustered) с отложенным сбором,
// CSM-тени, SSAO, SSR, объёмный туман, TAA, bloom, автоэкспозиция, пост-обработка,
// GPU-скиннинг, GPU-кулинг (фрустум + HiZ-окклюзия), GPU-частицы, UI.
#pragma once
#include "core.h"
#include "vk.h"
#include "assets.h"
#include "geom.h"

namespace bv {

// размеры/константы
static constexpr int MAX_INSTANCES = 8192;
static constexpr int MAX_MESHES = 2048;
static constexpr int MAX_MATERIALS = 512;
static constexpr int MAX_LIGHTS = 96;
static constexpr int MAX_BONES = 64;
static constexpr int MAX_SKINNED = 96;
static constexpr int PARTICLE_POOL = 32768;
static constexpr int MAX_EMITTERS = 32;
static constexpr int VOL_DIMS[3] = { 64, 32, 32 };
static constexpr int FOG_COVERAGE = 80;      // метры XY
static constexpr int FOG_HEIGHT = 24;
static constexpr int IRR_DIMS[3] = { 64, 16, 64 };
static constexpr float IRR_EXTENTS[3] = { 128.0f, 32.0f, 128.0f };

// совпадает с шейдером (scalar layout)
struct GPUInstance {
    Mat4 transform, prevTransform;
    uint32_t mesh, material, flags, userData;
};
struct GPUMaterial {
    uint32_t albedo, normal, rmah, wear;
    Vec4 colorFactor;
    Vec4 params;     // uvScale, roughness, metalness, normalScale
    Vec4 params2;    // parallax, emissive, flags, detailTex
};
struct GPUMeshInfo {
    uint32_t vbOff, ibOff, indexCount, vertexCount;
    Vec3 center; float radius;
    uint32_t flags, pad0;   // pad0 = смещение скин-источника (байты)
};
struct GPULight {
    Vec4 posType;       // xyz pos, w тип
    Vec4 colorRange;    // rgb, радиус
    Vec4 dirAngle;
};
struct GPUParticle {
    Vec3 pos; float kind;
    Vec3 vel; float size;
    float age, life; uint32_t seed; uint32_t pad;
};
struct GPUEmitter {
    Vec3 pos; float spread;
    Vec3 vel; float size;
    float life; float count; float kind; uint32_t seed;
};

struct CameraParams {
    Mat4 view, proj, viewProj, invViewProj, prevViewProj;
    Mat4 shadowVP[4];
    Vec3 pos;
    Vec3 sunDir;      // к солнцу
    Vec3 sunColor;
    float sunIntensity, ambient, fogDensity, fogHeight, rain, time, zNear, zFar;
    float distortion, chroma;
    int frameIndex;
};

struct QualitySettings {
    int shadows = 2048;       // размер теневой карты (применяется после перезапуска)
    bool shadowsOn = true;    // теневой проход целиком (СЛАБЫЙ ПК — без теней)
    bool ssao = true, ssr = true, volumetrics = true, taa = true, bloom = true;
    bool dof = true, motionBlur = true, chroma = true, grain = true, fxaa = true;
    bool particles = true;
    int volRes = 1;           // 1 = полное, 2 = половина (композит)
    float renderScale = 1.0f;
    float renderScaleCap = 1.0f;   // верхний предел динамического разрешения
    int particlePool = 32768;      // активный пул частиц
    int profile = 3;          // 0 СЛАБЫЙ ПК, 1 СРЕДНЕЕ, 2 ВЫСОКОЕ, 3 УЛЬТРА
    void applyProfile(int p);
};

class Renderer {
public:
    bool init(int w, int h, bool headless);
    void shutdown();

    // ---- материалы и меши ----
    int createMaterialFromAsset(const std::string& texBase, Vec4 colorFactor, Vec4 params, Vec4 params2, uint32_t extraFlags = 0);
    int createSolidMaterial(const std::string& albedoTex, Vec4 colorFactor, Vec4 params, Vec4 params2, uint32_t flags = 0);
    int addMeshFromAsset(const std::string& name, bool skinned);       // возвращает meshId
    int addProceduralMesh(MeshBuilder& b, int lod2From = 800);         // с LOD-генерацией
    int addProceduralMeshLODs(MeshBuilder& b, const std::vector<MeshBuilder*>& lods);
    int addMeshFromBlob(const void* blob, size_t size);                // blob формата .bcm
    uint32_t meshSkinSrc(int mesh) const { return mesh >= 0 && mesh < (int)meshes_.size() ? meshes_[mesh].pad0 : 0; }
    uint32_t meshVertexCount(int mesh) const { return mesh >= 0 && mesh < (int)meshes_.size() ? meshes_[mesh].vertexCount : 0; }
    void setInstanceUserData(int inst, uint32_t v) { if (inst >= 0 && inst < (int)instances_.size()) instances_[inst].userData = v; }
    int materialByName(const std::string& name) const { auto it = matIds_.find(name); return it == matIds_.end() ? -1 : it->second; }
    int meshByName(const std::string& name) const { auto it = meshIds_.find(name); return it == meshIds_.end() ? -1 : it->second; }
    bool registerMeshName(const std::string& name, int id) { meshIds_[name] = id; return true; }
    int meshCount() const { return (int)meshes_.size(); }
    float meshRadius(int mesh) const { return mesh < (int)meshes_.size() ? meshes_[mesh].radius : 0; }

    // ---- кадр ----
    void beginFrame(const CameraParams& cam);
    int addInstance(int mesh, int material, const Mat4& transform, uint32_t flags = 0, uint32_t userData = 0, const Mat4* prev = nullptr);
    void addLight(Vec3 pos, Vec3 color, float range, float intensity);
    void emitParticles(const GPUEmitter& e);
    void setSkinPalette(int instanceId, const Mat4* bones, int count);
    void setSkinList(const std::vector<std::array<uint32_t, 4>>& list);  // {instanceIdx, skinSrcOff, vertCount, skinBase}
    void updateVoxelGrid(const std::vector<uint8_t>& voxels, int w, int h, int d);
    void updateIrradiance(const std::vector<float>& rgb, int w, int h, int d);
    void updateAABBsDebug(const std::vector<Vec4>&) {}
    // UI: прямоугольники/текст копятся в буфер
    void uiRect(float x, float y, float w, float h, Vec4 color, float radius = 0);
    void uiText(float x, float y, const std::string& text, float size, Vec4 color, const std::string& font = "ui");
    Vec2 measureText(const std::string& text, float size, const std::string& font = "ui");
    void endFrame(bool renderUI = true);
    void setPerfDt(float dt) { perfDt_ = dt; }   // dt кадра для динамического разрешения
    bool dynamicRes = true;
    bool autoQuality = false;   // один раз за запуск: выбрать профиль по имени GPU

    // хедлесс-вывод
    bool grabFrame(std::vector<uint8_t>& rgba);   // читает SI_OUT
    void present();

    // контент-помощники
    int bindlessCount() const { return texCount_; }
    QualitySettings& quality() { return quality_; }
    CameraParams& cam() { return camParams_; }
    size_t gpuMemUsed() const { return g_vk.gpuUsed(); }
    const char* gpuName() const { return g_vk.gpuName(); }

private:
    struct MeshGPU {
        uint32_t vbOff, ibOff, indexCount, vertexCount;
        Vec3 center; float radius;
        uint32_t flags, pad0;
        int lod1 = -1, lod2 = -1;   // альтернативные meshId
        AABB bounds;
        std::string name;
    };
    struct TextureUpload { std::string name; int stage = 0; };

    bool uploadTexture(const std::string& name);
    uint32_t uploadTexFile(const std::string& name);   // текстура с полным именем (wear_r, detail_n)
    void uploadMeshData(int meshId, const MeshAsset* asset, bool skinned);
    void recordFrame(VkCommandBuffer cb, int frame, bool renderUI);

    VkContext* vk = nullptr;
    int w_ = 0, h_ = 0;
    bool headless_ = false;
    QualitySettings quality_;
    CameraParams camParams_;

    // буферы
    VkBufferRef instBuf_, prevInstBuf_, matBuf_, meshBuf_, visibleBuf_, drawBuf_, skinBuf_, skinVBuf_, skinSrcBuf_, skinListBuf_;
    VkBufferRef lightBuf_, clusterBuf_, partBuf_, emitBuf_, uivtxBuf_, cullInfoBuf_, histBuf_;
    // изображения
    VkImageRef g0_, g1_, g2_, g3_, hdr_[3], ssaoImg_, ssrImg_, volImg_, bloomImg_, auxImg_[3], outImg_, depthImg_, shadowImg_, hizImg_;
    VkImageRef irradianceImg_, voxelImg_, brdfImg_, envCube_;
    VkImageView bloomViews_[6] = {};
    int hdrIndex_ = 0;
    // пайплайны
    VkPipeline pGbuffer_ = VK_NULL_HANDLE, pShadow_ = VK_NULL_HANDLE, pParticles_ = VK_NULL_HANDLE, pUI_ = VK_NULL_HANDLE;
    VkPipeline pSkin_, pHiz_, pCull_, pBuildCmds_, pCluster_, pLight_, pSSAO_, pSSAOBlur_, pSSR_, pVolFog_, pVolComp_, pTAA_, pBloom_, pExposure_, pPost_, pFxaa_, pSkyBake_, pBrdf_, pEmit_, pSim_, pHizCopy_;
    // меши/материалы
    std::vector<MeshGPU> meshes_;
    std::map<std::string, int> meshIds_;
    std::vector<GPUMaterial> mats_;
    std::map<std::string, int> matIds_;
    // ресурсы
    size_t vUsed_ = 0, iUsed_ = 0, kUsed_ = 0;
    VkBufferRef vertBuf_, indexBuf_, skinSrcUsed_;
    std::vector<uint32_t> texIds_;
    uint32_t texCount_ = 0;
    std::map<std::string, uint32_t> bindlessIds_;
    std::vector<TextureUpload> texQueue_;
    int shadowSamplerBind_ = -1;
    // шрифты
    struct FontGpu { int bindless; const FontAsset* asset; };
    std::map<std::string, FontGpu> fonts_;
    // состояние загрузки/кадра
    bool skinSrcAllocated_ = false;
    size_t skinSrcCap_ = 0, vertCap_ = 0, indexCap_ = 0;
    VkImageRef envCube2_ = {};
    bool needShadowBake_ = true;
    float exposureCur_ = 1.0f;
    float perfDt_ = 0, perfAcc_ = 0;
    int perfFrames_ = 0;
    std::vector<float> skinData_;
    std::vector<uint8_t> voxelData_;
    std::vector<float> irrData_;
    bool voxelDirty_ = false, irrDirty_ = false;
    static constexpr int MAX_PER_MESH = 256;
    // состояние кадра
    std::vector<GPUInstance> instances_;
    std::vector<uint32_t> skinIndices_;
    std::vector<std::array<uint32_t, 4>> skinList_;
    std::vector<GPULight> lights_;
    std::vector<GPUEmitter> emitters_;
    std::vector<uint8_t> uivtxData_;
    uint32_t uiVertexCount_ = 0;
    int frameIndex_ = 0;
    // LOD по дистанции делается CPU-стороной при addInstance
public:
    float lodDist1 = 18, lodDist2 = 40;
};

extern Renderer g_r;

}  // namespace bv
