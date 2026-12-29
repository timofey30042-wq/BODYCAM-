#include "assets.h"
#include <fstream>

namespace bv {

AssetSystem g_assets;

// ------------------------------------------------------------- BC-декодер
static void decodeBC1Block(const uint8_t* b, uint8_t* out, int stride) {
    auto ex565 = [](uint16_t c, uint8_t* col) { col[0] = uint8_t((((c >> 11) & 31) * 255 + 15) / 31); col[1] = uint8_t((((c >> 5) & 63) * 255 + 31) / 63); col[2] = uint8_t(((c & 31) * 255 + 15) / 31); };
    uint16_t c0 = uint16_t(b[0] | (b[1] << 8)), c1 = uint16_t(b[2] | (b[3] << 8));
    uint8_t p0[3], p1[3]; ex565(c0, p0); ex565(c1, p1);
    uint8_t pal[4][3];
    for (int i = 0; i < 3; i++) { pal[0][i] = p0[i]; pal[1][i] = p1[i]; pal[2][i] = (2 * p0[i] + p1[i] + 1) / 3; pal[3][i] = (p0[i] + 2 * p1[i] + 1) / 3; }
    uint32_t bits = b[4] | (b[5] << 8) | (b[6] << 16) | (b[7] << 24);
    for (int py = 0; py < 4; py++) for (int px = 0; px < 4; px++) {
        int idx = (bits >> (2 * (py * 4 + px))) & 3;
        uint8_t* o = out + py * stride + px * 4; o[0] = pal[idx][0]; o[1] = pal[idx][1]; o[2] = pal[idx][2]; o[3] = 255;
    }
}
static void decodeBC4Block(const uint8_t* b, uint8_t* out, int stride, int which) {
    uint8_t p0 = b[0], p1 = b[1]; uint8_t pal[8];
    for (int i = 0; i < 8; i++) pal[i] = p0 > p1 && i < 6 ? uint8_t((p0 * (7 - i) + p1 * i + 3) / 7) : p0 <= p1 && i < 4 ? uint8_t((p0 * (3 - i) + p1 * i + 1) / 3) : (i == 6 ? (p0 > p1 ? 0 : 255) : (p0 > p1 ? 255 : 0));
    uint64_t bits = 0; for (int i = 0; i < 6; i++) bits |= uint64_t(b[2 + i]) << (8 * i);
    for (int py = 0; py < 4; py++) for (int px = 0; px < 4; px++) {
        int idx = (bits >> (3 * (py * 4 + px))) & 7;
        out[py * stride + px * 4 + which] = pal[idx];
    }
}
static void decodeBC3Block(const uint8_t* b, uint8_t* out, int stride) {
    uint8_t alpha[16];
    {  // BC4-альфа-блок -> 16 значений
        uint8_t p0 = b[0], p1 = b[1]; uint8_t pal[8];
        for (int i = 0; i < 8; i++) pal[i] = p0 > p1 && i < 6 ? uint8_t((p0 * (7 - i) + p1 * i + 3) / 7) : p0 <= p1 && i < 4 ? uint8_t((p0 * (3 - i) + p1 * i + 1) / 3) : (i == 6 ? (p0 > p1 ? 0 : 255) : (p0 > p1 ? 255 : 0));
        uint64_t bits = 0; for (int i = 0; i < 6; i++) bits |= uint64_t(b[2 + i]) << (8 * i);
        for (int i = 0; i < 16; i++) alpha[i] = pal[(bits >> (3 * i)) & 7];
    }
    decodeBC1Block(b + 8, out, stride);
    for (int i = 0; i < 16; i++) out[(i / 4) * stride + (i % 4) * 4 + 3] = alpha[i];
}
void decodeBC(const TextureAsset& t, int mip, std::vector<uint8_t>& out) {
    const auto& m = t.mips[mip];
    out.resize((size_t)m.w * m.h * 4);
    const uint8_t* src = t.data + m.off;
    int bw = (m.w + 3) / 4, bh = (m.h + 3) / 4;
    if (t.fmt == TF_RGBA8) { for (uint32_t i = 0; i < (size_t)m.w * m.h; i++) { const uint8_t* s = src + i * 4; uint8_t* o = &out[i * 4]; o[0] = s[2]; o[1] = s[1]; o[2] = s[0]; o[3] = s[3]; } return; }
    for (int by = 0; by < bh; by++) for (int bx = 0; bx < bw; bx++) {
        const uint8_t* b = src;
        if (t.fmt == TF_BC1) b += (size_t)(by * bw + bx) * 8;
        else if (t.fmt == TF_BC5) b += (size_t)(by * bw + bx) * 16;
        else b += (size_t)(by * bw + bx) * 16;
        uint8_t* dst = out.data() + (size_t)by * 16 * m.w + (size_t)bx * 16;
        if (t.fmt == TF_BC1) decodeBC1Block(b, dst, m.w * 4);
        else if (t.fmt == TF_BC3) decodeBC3Block(b, dst, m.w * 4);
        else {
            auto bc4chan = [&](const uint8_t* blk) -> uint8_t {
                uint8_t p0 = blk[0], p1 = blk[1]; uint8_t pal[8];
                for (int i = 0; i < 8; i++) pal[i] = p0 > p1 && i < 6 ? uint8_t((p0 * (7 - i) + p1 * i + 3) / 7) : p0 <= p1 && i < 4 ? uint8_t((p0 * (3 - i) + p1 * i + 1) / 3) : (i == 6 ? (p0 > p1 ? 0 : 255) : (p0 > p1 ? 255 : 0));
                uint64_t bits = 0; for (int i = 0; i < 6; i++) bits |= uint64_t(blk[2 + i]) << (8 * i);
                (void)bits; (void)pal;
                return 0;
            };
            (void)bc4chan;
            // BC5: два BC4-блока (R и G), распаковка по текселям
            for (int i = 0; i < 16; i++) {
                uint8_t r = 0, g = 0;
                for (int ch = 0; ch < 2; ch++) {
                    const uint8_t* blk = ch == 0 ? b : b + 8;
                    uint8_t p0 = blk[0], p1 = blk[1]; uint8_t pal[8];
                    for (int q = 0; q < 8; q++) pal[q] = p0 > p1 && q < 6 ? uint8_t((p0 * (7 - q) + p1 * q + 3) / 7) : p0 <= p1 && q < 4 ? uint8_t((p0 * (3 - q) + p1 * q + 1) / 3) : (q == 6 ? (p0 > p1 ? 0 : 255) : (p0 > p1 ? 255 : 0));
                    uint64_t bits = 0; for (int wq = 0; wq < 6; wq++) bits |= uint64_t(blk[2 + wq]) << (8 * wq);
                    uint8_t v = pal[(bits >> (3 * i)) & 7];
                    if (ch == 0) r = v; else g = v;
                }
                uint8_t* o = dst + (i / 4) * m.w * 4 + (i % 4) * 4;
                o[0] = r; o[1] = g; o[2] = 0; o[3] = 255;
            }
        }
    }
}

// ------------------------------------------------------------- pak
bool AssetSystem::init(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { LOGE("assets: pak не открыт: %s", path.c_str()); return false; }
    f.seekg(0, std::ios::end); size_t sz = (size_t)f.tellg(); f.seekg(0);
    pak_.resize(sz); f.read((char*)pak_.data(), sz);
    uint32_t magic, count; memcpy(&magic, pak_.data(), 4); memcpy(&count, pak_.data() + 4, 4);
    if (magic != 0x4243414D) { LOGE("assets: неверный magic"); return false; }
    for (uint32_t i = 0; i < count; i++) {
        Entry e; memcpy(&e, pak_.data() + 8 + (size_t)i * 72, 72);
        char nm[65]; memcpy(nm, e.name, 64); nm[64] = 0;
        toc_[nm] = { e.off, e.size };
    }
    LOGI("assets: %zu записей, %.1f МБ", toc_.size(), sz / 1e6);
    return true;
}
const uint8_t* AssetSystem::entry(const std::string& name, size_t* size) {
    auto it = toc_.find(name); if (it == toc_.end()) return nullptr;
    if (size) *size = it->second.second; return pak_.data() + it->second.first;
}
void* AssetSystem::raw(const std::string& name, size_t* size) { return (void*)entry(name, size); }
std::vector<std::string> AssetSystem::list(const std::string& prefix) {
    std::vector<std::string> r; for (auto& [k, v] : toc_) if (k.rfind(prefix, 0) == 0) r.push_back(k); return r;
}

const TextureAsset* AssetSystem::texture(const std::string& name) {
    std::lock_guard<std::mutex> l(mu_);
    auto it = texs_.find(name); if (it != texs_.end()) return it->second.get();
    size_t sz; const uint8_t* d = entry("tex/" + name + ".bct", &sz); if (!d) { LOGW("tex нет: %s", name.c_str()); return nullptr; }
    auto t = std::make_unique<TextureAsset>();
    memcpy(&t->w, d, 20); t->name = name;
    for (uint32_t m = 0; m < t->mipCount; m++) { TextureAsset::Mip mp; memcpy(&mp, d + 20 + (size_t)m * 12, 12); t->mips.push_back(mp); }
    t->data = d + 20 + (size_t)t->mipCount * 12;
    mem_ += sz; auto* r = t.get(); texs_[name] = std::move(t); return r;
}
const MeshAsset* AssetSystem::mesh(const std::string& name) {
    std::lock_guard<std::mutex> l(mu_);
    auto it = meshes_.find(name); if (it != meshes_.end()) return it->second.get();
    size_t sz; const uint8_t* d = entry("mesh/" + name + ".bcm", &sz);
    if (!d) {
        // LOD-суффиксы могут отсутствовать в паке (единый меш)
        std::string base = name;
        size_t us = base.rfind("_hi"); if (us == std::string::npos) us = base.rfind("_lo");
        if (us != std::string::npos && us + 3 == base.size()) base = base.substr(0, us);
        d = entry("mesh/" + base + ".bcm", &sz);
    }
    if (!d) { LOGW("mesh нет: %s", name.c_str()); return nullptr; }
    auto m = std::make_unique<MeshAsset>(); m->name = name;
    uint32_t header[3]; memcpy(header, d, 12);
    uint32_t vc = header[0], ic = header[1]; m->skinned = header[2] != 0;
    float bnd[6]; memcpy(bnd, d + 12, 24); m->bounds.mn = { bnd[0], bnd[1], bnd[2] }; m->bounds.mx = { bnd[3], bnd[4], bnd[5] };
    const uint8_t* p = d + 36;
    // секции: pos f32x3, nrm i8x4, uv f32x2, [j u8x4, w u8x4], idx u16/u32
    const Vec3* pos = (const Vec3*)p; p += (size_t)vc * 12;
    const int8_t* nrm = (const int8_t*)p; p += (size_t)vc * 4;
    const Vec2* uv = (const Vec2*)p; p += (size_t)vc * 8;
    const uint8_t* jnt = nullptr; const uint8_t* wgt = nullptr;
    if (m->skinned) { jnt = p; p += (size_t)vc * 4; wgt = p; p += (size_t)vc * 4; }
    auto idxOf = [&](uint32_t i) -> uint32_t {
        if (vc < 65536) { uint16_t v; memcpy(&v, p + (size_t)i * 2, 2); return v; }
        uint32_t v; memcpy(&v, p + (size_t)i * 4, 4); return v;
    };
    if (m->skinned) {
        m->kverts.resize(vc);
        for (uint32_t i = 0; i < vc; i++) {
            KVertex& v = m->kverts[i];
            v.pos = pos[i]; v.uv = uv[i];
            v.nrm = Vec4(nrm[i * 4] / 127.f, nrm[i * 4 + 1] / 127.f, nrm[i * 4 + 2] / 127.f, nrm[i * 4 + 3] / 255.f);
            for (int k = 0; k < 4; k++) { v.j[k] = jnt[i * 4 + k]; v.w[k] = wgt[i * 4 + k]; }
        }
    } else {
        m->verts.resize(vc);
        for (uint32_t i = 0; i < vc; i++) {
            SVertex& v = m->verts[i];
            v.pos = pos[i]; v.uv = uv[i];
            v.nrm = Vec4(nrm[i * 4] / 127.f, nrm[i * 4 + 1] / 127.f, nrm[i * 4 + 2] / 127.f, nrm[i * 4 + 3] / 255.f);
        }
    }
    m->indices.resize(ic);
    for (uint32_t i = 0; i < ic; i++) m->indices[i] = idxOf(i);
    mem_ += sz; auto* r = m.get(); meshes_[name] = std::move(m); return r;
}

const SkeletonAsset* AssetSystem::skeleton(const std::string& name) {
    std::lock_guard<std::mutex> l(mu_);
    auto it = skels_.find(name); if (it != skels_.end()) return it->second.get();
    size_t sz; const uint8_t* d = entry("skel/" + name + ".bsk", &sz); if (!d) return nullptr;
    auto s = std::make_unique<SkeletonAsset>(); s->name = name;
    uint32_t n; memcpy(&n, d, 4);
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t* b = d + 4 + (size_t)i * 32;
        Bone bo; int32_t par; memcpy(&par, b, 4); bo.parent = par == -1 ? -1 : (int)par;
        memcpy(&bo.pos, b + 4, 12); memcpy(&bo.rot, b + 16, 16);
        s->bones.push_back(bo);
    }
    // имена костей (единый Mixamo-порядок для всех персонажей пакета)
    static const char* BONE_NAMES[52] = { "root", "pelvis", "hips", "spine_01", "spine_02", "spine_03", "neck_01", "Head",
        "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "thumb_01_l", "thumb_02_l", "thumb_03_l",
        "index_01_l", "index_02_l", "index_03_l", "middle_01_l", "middle_02_l", "middle_03_l",
        "ring_01_l", "ring_02_l", "ring_03_l", "pinky_01_l", "pinky_02_l", "pinky_03_l",
        "thigh_l", "calf_l", "foot_l", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r",
        "thumb_01_r", "thumb_02_r", "thumb_03_r", "index_01_r", "index_02_r", "index_03_r",
        "middle_01_r", "middle_02_r", "middle_03_r", "ring_01_r", "ring_02_r", "ring_03_r",
        "pinky_01_r", "pinky_02_r", "pinky_03_r", "thigh_r", "calf_r", "foot_r" };
    for (uint32_t i = 0; i < n && i < 52; i++) s->bones[i].name = BONE_NAMES[i];
    // мировые позы привязки
    s->bindPos.resize(n); s->bindRot.resize(n);
    for (uint32_t i = 0; i < n; i++) {
        const Bone& bo = s->bones[i];
        if (bo.parent < 0) { s->bindPos[i] = bo.pos; s->bindRot[i] = bo.rot; }
        else { s->bindPos[i] = s->bindPos[bo.parent] + s->bindRot[bo.parent].rotate(bo.pos); s->bindRot[i] = s->bindRot[bo.parent] * bo.rot; }
    }
    for (uint32_t i = 0; i < n; i++) s->index[s->bones[i].name] = (int)i;
    mem_ += sz; auto* r = s.get(); skels_[name] = std::move(s); return r;
}
const ClipAsset* AssetSystem::clip(const std::string& name) {
    std::lock_guard<std::mutex> l(mu_);
    auto it = clips_.find(name); if (it != clips_.end()) return it->second.get();
    size_t sz; const uint8_t* d = entry("anim/" + name + ".bcl", &sz); if (!d) return nullptr;
    auto c = std::make_unique<ClipAsset>(); c->name = name;
    memcpy(&c->frames, d, 12); memcpy(&c->fps, d + 12, 4);
    uint32_t n = c->frames * c->boneCount;
    c->rot.resize(n); memcpy(c->rot.data(), d + 20, (size_t)n * 16);
    c->trans.resize(c->frames); memcpy(c->trans.data(), d + 20 + (size_t)n * 16, (size_t)c->frames * 12);
    mem_ += sz; auto* r = c.get(); clips_[name] = std::move(c); return r;
}
const SoundAsset* AssetSystem::sound(const std::string& name) {
    std::lock_guard<std::mutex> l(mu_);
    auto it = sounds_.find(name); if (it != sounds_.end()) return it->second.get();
    // имена: snd/<key>.bwm или snd/<key>_<n>.bwm
    size_t sz; const uint8_t* d = entry("snd/" + name + ".bwm", &sz);
    if (!d) return nullptr;
    auto s = std::make_unique<SoundAsset>(); s->name = name;
    memcpy(&s->sampleRate, d, 8);
    s->pcm.resize(s->frames); memcpy(s->pcm.data(), d + 8, (size_t)s->frames * 2);
    mem_ += sz; auto* r = s.get(); sounds_[name] = std::move(s); return r;
}
std::vector<std::string> soundVariants(const std::string& key) {
    std::vector<std::string> r;
    for (int i = 0;; i++) {
        std::string n = key + "_" + std::to_string(i);
        if (!g_assets.raw("snd/" + n + ".bwm")) break;
        r.push_back(n);
    }
    if (r.empty() && g_assets.raw("snd/" + key + ".bwm")) r.push_back(key);
    return r;
}
const FontAsset* AssetSystem::font(const std::string& name) {
    std::lock_guard<std::mutex> l(mu_);
    auto it = fonts_.find(name); if (it != fonts_.end()) return it->second.get();
    size_t sz; const uint8_t* d = entry("font_" + name + ".bft", &sz); if (!d) return nullptr;
    auto f = std::make_unique<FontAsset>();
    memcpy(&f->size, d, 16);
    const uint8_t* g = d + 16;
    uint32_t vals[4]; memcpy(vals, d, 16); f->size = vals[0]; f->w = vals[1]; f->h = vals[2];
    uint32_t count = vals[3];
    f->glyphs.resize(count);
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* b = g + (size_t)i * 20;
        Glyph gl; memcpy(&gl.cp, b, 4); memcpy(&gl.x, b + 4, 8); memcpy(&gl.ox, b + 12, 4); memcpy(&gl.adv, b + 24, 4);
        f->glyphs[i] = gl; f->index[gl.cp] = (int)i;
    }
    f->alpha.resize((size_t)f->w * f->h);
    memcpy(f->alpha.data(), g + (size_t)count * 20, (size_t)f->w * f->h);
    mem_ += sz; auto* r = f.get(); fonts_[name] = std::move(f); return r;
}
void AssetSystem::prefetch(const std::string& kind, const std::string& name) {
    g_jobs.submit([kind, name] {
        if (kind == "tex") g_assets.texture(name);
        else if (kind == "mesh") g_assets.mesh(name);
        else if (kind == "snd") g_assets.sound(name);
    });
}
bool AssetSystem::isTextureReady(const std::string& name) {
    std::lock_guard<std::mutex> l(mu_); return texs_.count(name) != 0;
}

}  // namespace bv
