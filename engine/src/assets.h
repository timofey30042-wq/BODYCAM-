// BODYCAM ULTRA — подсистема ресурсов: чтение assets.pak, декодирование BC,
// ленивые загрузки мешей/скелетов/клипов/звуков/шрифтов, асинхронный стриминг.
#pragma once
#include "core.h"

namespace bv {

enum TexFmt : uint32_t { TF_BC1 = 0, TF_BC3 = 1, TF_BC5 = 2, TF_RGBA8 = 3 };

struct TextureAsset {
    uint32_t w = 0, h = 0, fmt = 0, srgb = 0, mipCount = 0;
    struct Mip { uint32_t off, w, h; };
    std::vector<Mip> mips;
    const uint8_t* data = nullptr;   // указатель в pak
    std::string name;
};

// статический вершинный формат (36 байт, scalar layout в шейдере)
struct SVertex { Vec3 pos; Vec4 nrm; Vec2 uv; };   // nrm.w = кривизна/маска тонировки 0..1
// скелетный вершинный формат (44 байта)
struct KVertex { Vec3 pos; Vec4 nrm; Vec2 uv; uint8_t j[4]; uint8_t w[4]; };

struct MeshAsset {
    std::vector<SVertex> verts;
    std::vector<KVertex> kverts;   // заполнен для скелетных
    std::vector<uint32_t> indices;
    AABB bounds;
    bool skinned = false;
    std::string name;
};

struct Bone {
    int parent = -1;
    Vec3 pos; Quat rot;            // поза привязки (локальная)
    std::string name;
};
struct SkeletonAsset {
    std::vector<Bone> bones;
    std::vector<Vec3> bindPos;     // мировые позиции костей в позе привязки
    std::vector<Quat> bindRot;
    std::string name;
    std::map<std::string, int> index;
};

struct ClipAsset {
    uint32_t frames = 0, boneCount = 0, transBone = 0;
    float fps = 30;
    std::vector<Vec4> rot;         // frames * boneCount кватернионов (x,y,z,w)
    std::vector<Vec3> trans;       // frames смещений корневой кости
    float duration() const { return frames / fps; }
    std::string name;
};

struct SoundAsset { uint32_t sampleRate = 44100, frames = 0; std::vector<int16_t> pcm; std::string name; };

struct Glyph { uint32_t cp; uint16_t x, y, w, h; int16_t ox, oy; float adv; };
struct FontAsset { uint32_t size = 0, w = 0, h = 0; std::vector<Glyph> glyphs; std::vector<uint8_t> alpha; std::map<uint32_t, int> index; };

// декодирование BC в RGBA8 (для GPU без поддержки BC и для предпросмотра)
void decodeBC(const TextureAsset& t, int mip, std::vector<uint8_t>& out);

class AssetSystem {
public:
    bool init(const std::string& path);
    // точки входа; декодирование ленивое, по требованию (или через prefetch в фоне)
    const TextureAsset* texture(const std::string& name);
    const MeshAsset* mesh(const std::string& name);
    const SkeletonAsset* skeleton(const std::string& name);
    const ClipAsset* clip(const std::string& name);
    const SoundAsset* sound(const std::string& name);
    const FontAsset* font(const std::string& name);
    // фоновая подготовка (стриминг): возвращает true, если ресурс уже готов
    void prefetch(const std::string& kind, const std::string& name);
    bool isTextureReady(const std::string& name);
    void* raw(const std::string& name, size_t* size = nullptr);
    std::vector<std::string> list(const std::string& prefix);
    size_t memoryUsage() const { return mem_; }
private:
    struct Entry { char name[64]; uint32_t off, size; };
    std::vector<uint8_t> pak_;
    std::map<std::string, std::pair<uint32_t, uint32_t>> toc_;
    std::map<std::string, std::unique_ptr<TextureAsset>> texs_;
    std::map<std::string, std::unique_ptr<MeshAsset>> meshes_;
    std::map<std::string, std::unique_ptr<SkeletonAsset>> skels_;
    std::map<std::string, std::unique_ptr<ClipAsset>> clips_;
    std::map<std::string, std::unique_ptr<SoundAsset>> sounds_;
    std::map<std::string, std::unique_ptr<FontAsset>> fonts_;
    std::mutex mu_;
    size_t mem_ = 0;
    const uint8_t* entry(const std::string& name, size_t* size);
};

extern AssetSystem g_assets;
std::vector<std::string> soundVariants(const std::string& key);

}  // namespace bv
