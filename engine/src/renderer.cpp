#include "renderer.h"
#include <set>

namespace bv {

Renderer g_r;

void QualitySettings::applyProfile(int p) {
    profile = p;
    switch (p) {
        case 0:  // СЛАБЫЙ ПК: без теней/SSAO/SSR/объёмного тумана/bloom/DoF/MB/CA
            shadows = 1024; shadowsOn = false; ssao = false; ssr = false; volumetrics = false;
            taa = true; bloom = true; dof = false; motionBlur = false; chroma = false;
            grain = true; fxaa = true; particles = true;
            particlePool = 8192; renderScale = 0.6f; renderScaleCap = 0.8f; break;
        case 1:  // СРЕДНЕЕ: тени 1024, SSAO, без SSR/DoF/CA
            shadows = 1024; shadowsOn = true; ssao = true; ssr = false; volumetrics = true;
            taa = true; bloom = true; dof = false; motionBlur = true; chroma = false;
            grain = true; fxaa = true; particles = true;
            particlePool = 16384; renderScale = 0.8f; renderScaleCap = 0.9f; break;
        case 2:  // ВЫСОКОЕ
            shadows = 2048; shadowsOn = true; ssao = true; ssr = true; volumetrics = true;
            taa = true; bloom = true; dof = true; motionBlur = true; chroma = true;
            grain = true; fxaa = true; particles = true;
            particlePool = 32768; renderScale = 0.9f; renderScaleCap = 1.0f; break;
        default: // УЛЬТРА
            shadows = 2048; shadowsOn = true; ssao = true; ssr = true; volumetrics = true;
            taa = true; bloom = true; dof = true; motionBlur = true; chroma = true;
            grain = true; fxaa = true; particles = true;
            particlePool = 32768; renderScale = 1.0f; renderScaleCap = 1.0f; break;
    }
}

// -------------------------------------------------------------------- init
bool Renderer::init(int w, int h, bool headless) {
    vk = &g_vk;
    w_ = w; h_ = h; headless_ = headless;
    if (!g_vk.init("BODYCAM ULTRA", g_mainHwnd, w, h, headless)) return false;
    // автовыбор профиля по GPU (settings.autoQuality=1): встроенная графика -> СЛАБЫЙ ПК
    if (autoQuality) {
        const char* n = g_vk.gpuName();
        bool weak = strstr(n, "Intel") || strstr(n, "Radeon(TM)") || strstr(n, "Radeon(R)") ||
                    strstr(n, "Radeon Graphics") || strstr(n, "UHD Graphics") || strstr(n, "Iris") ||
                    strstr(n, "llvmpipe") || strstr(n, "lavapipe") || strstr(n, "SwiftShader");
        quality_.applyProfile(weak ? 0 : 3);
        LOGI(weak ? "Встроенный/слабый GPU (%s) — профиль СЛАБЫЙ ПК" : "Дискретный GPU (%s) — профиль УЛЬТРА", n);
        autoQuality = false;   // выбор сделан один раз за запуск
    }
    // большие буферы
    instBuf_ = vk->createBuffer(MAX_INSTANCES * sizeof(GPUInstance), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    matBuf_ = vk->createBuffer(MAX_MATERIALS * sizeof(GPUMaterial), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    meshBuf_ = vk->createBuffer(MAX_MESHES * sizeof(GPUMeshInfo) + 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    visibleBuf_ = vk->createBuffer(size_t(MAX_MESHES) * MAX_PER_MESH * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    drawBuf_ = vk->createBuffer(size_t(MAX_MESHES) * 5 * 4 + 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, true);
    skinBuf_ = vk->createBuffer(size_t(MAX_SKINNED) * MAX_BONES * 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    skinVBuf_ = vk->createBuffer(size_t(MAX_SKINNED) * 30000 * 32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    lightBuf_ = vk->createBuffer((MAX_LIGHTS * 48 + 16), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    clusterBuf_ = vk->createBuffer(240 * 136 * 32 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    partBuf_ = vk->createBuffer(PARTICLE_POOL * sizeof(GPUParticle), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    emitBuf_ = vk->createBuffer((MAX_EMITTERS * sizeof(GPUEmitter) + 64), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    uivtxBuf_ = vk->createBuffer(1 << 22, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    cullInfoBuf_ = vk->createBuffer(64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    skinListBuf_ = vk->createBuffer(MAX_SKINNED * 16 + 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    // хост-массивы
    VkBufferRef zero = vk->createBuffer(visibleBuf_.size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
    memset(zero.mapped, 0, visibleBuf_.size);
    VkCommandBuffer cb = vk->beginFrame(0);
    VkBufferCopy bc{ 0, 0, visibleBuf_.size }; vkCmdCopyBuffer(cb, zero.buf, visibleBuf_.buf, 1, &bc);
    bc = { 0, 0, drawBuf_.size }; vkCmdCopyBuffer(cb, zero.buf, drawBuf_.buf, 1, &bc);
    bc = { 0, 0, clusterBuf_.size }; vkCmdCopyBuffer(cb, zero.buf, clusterBuf_.buf, 1, &bc);
    bc = { 0, 0, partBuf_.size }; vkCmdCopyBuffer(cb, zero.buf, partBuf_.buf, 1, &bc);
    if (!histBuf_.buf) { histBuf_ = vk->createBuffer(256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false); ((uint32_t*)histBuf_.mapped)[0] = 0; ((uint32_t*)histBuf_.mapped)[1] = 0; }
    // зануляем частицы (size=0 => не рисуются)
    vk->memoryBarrierAll(cb, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    // BRDF LUT
    brdfImg_ = vk->createImage(128, 128, 1, 1, VK_FORMAT_R32G32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    // изображения gbuffer
    g0_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    g1_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    g2_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT);
    g3_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    depthImg_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, false, false);
    for (int i = 0; i < 3; i++) {
        hdr_[i] = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        auxImg_[i] = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }
    ssaoImg_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    ssrImg_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    volImg_ = vk->createImage(VOL_DIMS[0], VOL_DIMS[1], 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, false, false);
    vk->destroyImage(volImg_);
    // volume: 3D
    volImg_ = {};
    {
        VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        ci.imageType = VK_IMAGE_TYPE_3D; ci.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        ci.extent = { (uint32_t)VOL_DIMS[0], (uint32_t)VOL_DIMS[1], (uint32_t)VOL_DIMS[2] };
        ci.mipLevels = 1; ci.arrayLayers = 1; ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VKFATAL(vkCreateImage(vk->device(), &ci, nullptr, &volImg_.image));
        volImg_.w = VOL_DIMS[0]; volImg_.h = VOL_DIMS[1]; volImg_.fmt = ci.format;
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(vk->device(), volImg_.image, &mr);
        VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = mr.size;
        ai.memoryTypeIndex = vk->findMemoryPub(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VKFATAL(vkAllocateMemory(vk->device(), &ai, nullptr, &volImg_.mem));
        vkBindImageMemory(vk->device(), volImg_.image, volImg_.mem, 0);
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = volImg_.image; vi.viewType = VK_IMAGE_VIEW_TYPE_3D; vi.format = ci.format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VKFATAL(vkCreateImageView(vk->device(), &vi, nullptr, &volImg_.view));
    }
    irradianceImg_ = vk->createImage3D(IRR_DIMS[0], IRR_DIMS[1], IRR_DIMS[2], VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    voxelImg_ = vk->createImage3D(128, 128, 128, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    outImg_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    bloomImg_ = vk->createImage(w_, h_, 1, 6, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    for (int i = 0; i < 6; i++) {
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = bloomImg_.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = bloomImg_.fmt;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)i, 1, 0, 1 };
        VKFATAL(vkCreateImageView(vk->device(), &vi, nullptr, &bloomViews_[i]));
    }
    hizImg_ = vk->createImage(w_, h_, 1, 1, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    shadowImg_ = vk->createImage(quality_.shadows, quality_.shadows, 4, 1, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, false, false);
    envCube_ = vk->createImage(128, 128, 6, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, true);
    // вью для слоёв куба как 2DArray (для записи в skybake)
    // отдельно: view с типом 2D array поверх куба — Vulkan запрещает; используем image2DArray view через другой image.
    envCube2_ = vk->createImage(128, 128, 6, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    // --- пайплайны ---
    VkFormat cf1 = VK_FORMAT_R8G8B8A8_UNORM;
    pGbuffer_ = vk->graphicsPipeline("geo.vert", "geo.frag", nullptr, 0, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_BACK_BIT, true, true);
    (void)cf1;
    // gbuffer пишется через storage images — фрагмент не выводит цвет: colorCount 0 допустимо при depth
    pShadow_ = vk->graphicsPipeline("shadow.vert", "shadow.frag", nullptr, 0, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_BACK_BIT, true, true);
    pParticles_ = vk->graphicsPipeline("part.vert", "part.frag", &cf1, 1, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_NONE, true, false, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, true);
    pUI_ = vk->graphicsPipeline("ui.vert", "ui.frag", &cf1, 1, VK_FORMAT_UNDEFINED, VK_CULL_MODE_NONE, false, false, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true);
    pSkin_ = vk->computePipeline("skin.comp");
    pHiz_ = vk->computePipeline("hiz.comp");
    pCull_ = vk->computePipeline("cull.comp");
    pBuildCmds_ = vk->computePipeline("buildcmds.comp");
    pCluster_ = vk->computePipeline("cluster.comp");
    pLight_ = vk->computePipeline("light.comp");
    pSSAO_ = vk->computePipeline("ssao.comp");
    pSSR_ = vk->computePipeline("ssr.comp");
    pVolFog_ = vk->computePipeline("volfog.comp");
    pVolComp_ = vk->computePipeline("volcomp.comp");
    pTAA_ = vk->computePipeline("taa.comp");
    pBloom_ = vk->computePipeline("bloom.comp");
    pExposure_ = vk->computePipeline("exposure.comp");
    pPost_ = vk->computePipeline("post.comp");
    pFxaa_ = vk->computePipeline("fxaa.comp");
    pSkyBake_ = vk->computePipeline("skybake.comp");
    pBrdf_ = vk->computePipeline("brdf.comp");
    pEmit_ = vk->computePipeline("part_emit.comp");
    pHizCopy_ = vk->computePipeline("hizcopy.comp");
    pSim_ = vk->computePipeline("part_sim.comp");
    vk->setDepthView(depthImg_.view);
    // биндинги bindless: g1/g3 как текстуры не нужны; depth, prevHDR и hiz в set1.sampled
    // шрифты
    for (const char* f : { "ui", "mono" }) {
        const FontAsset* fa = g_assets.font(f);
        if (!fa) continue;
        // альфа -> R8 изображение
        VkImageRef img = vk->createImage((int)fa->w, (int)fa->h, 1, 1, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        size_t sz = fa->alpha.size();
        VkDeviceSize off; void* dst = vk->ring().alloc(sz, &off);
        memcpy(dst, fa->alpha.data(), sz);
        vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
        VkBufferImageCopy c{ off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { fa->w, fa->h, 1 } };
        vkCmdCopyBufferToImage(cb, vk->ring().buf.buf, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
        fonts_[f] = { (int)vk->addTexture(img.view), fa };
    }
    // начальная загрузка текстур уровней (полный список материалов известен игре)
    return true;
}

// -------------------------------------------------------------------- текстуры
uint32_t Renderer::uploadTexFile(const std::string& name) {
    if (bindlessIds_.count(name)) return bindlessIds_[name];
    const TextureAsset* t = g_assets.texture(name);
    if (!t) return 0;
    VkFormat fmt = VK_FORMAT_R8G8B8A8_UNORM;
    VkImageRef img = vk->createImage(t->w, t->h, 1, 1, fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    size_t sz = (size_t)t->w * t->h * 4;
    std::vector<uint8_t> rgba;
    decodeBC(*t, 0, rgba);
    VkDeviceSize off; void* dst = vk->ring().alloc(sz, &off);
    memcpy(dst, rgba.data(), sz);
    VkCommandBuffer cb = vk->beginFrame(0);
    vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    VkBufferImageCopy c{ off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { (uint32_t)t->w, (uint32_t)t->h, 1 } };
    vkCmdCopyBufferToImage(cb, vk->ring().buf.buf, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    VkFence f = vk->fenceAt(0);
    vk->endFrame(0, cb, nullptr, nullptr, &f);
    vk->waitForFence(f); vk->resetFence(f);
    bindlessIds_[name] = vk->addTexture(img.view);
    return bindlessIds_[name];
}

bool Renderer::uploadTexture(const std::string& name) {
    if (bindlessIds_.count(name)) return true;
    const TextureAsset* t = g_assets.texture(name);
    if (!t) return false;
    if (!g_vk.bcSupported() && (t->fmt == TF_BC1 || t->fmt == TF_BC3 || t->fmt == TF_BC5)) {
        // декодирование BC -> RGBA8 (для GPU без аппаратного BC)
        VkFormat fmt = t->srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
        std::vector<uint8_t> rgba;
        decodeBC(*t, 0, rgba);
        VkImageRef img = vk->createImage(t->w, t->h, 1, 1, fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        VkDeviceSize off; void* dst = vk->ring().alloc(rgba.size(), &off);
        memcpy(dst, rgba.data(), rgba.size());
        VkCommandBuffer cb = vk->beginFrame(0);
        vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
        VkBufferImageCopy c{ off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { (uint32_t)t->w, (uint32_t)t->h, 1 } };
        vkCmdCopyBufferToImage(cb, vk->ring().buf.buf, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
        VkFence f = vk->fenceAt(0);
        vk->endFrame(0, cb, nullptr, nullptr, &f);
        vk->waitForFence(f); vk->resetFence(f);
        bindlessIds_[name] = vk->addTexture(img.view);
        return true;
    }
    static const VkFormat fmts[4] = { VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC5_UNORM_BLOCK, VK_FORMAT_R8G8B8A8_UNORM };
    VkFormat fmt = fmts[t->fmt];
    LOGI("tex upload: %s fmt=%d mips=%d", name.c_str(), t->fmt, t->mipCount);
    if (t->srgb && t->fmt == TF_BC1) fmt = VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
    VkImageRef img = vk->createImage(t->w, t->h, 1, t->mipCount, fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    // потоковая загрузка: сначала верхние mips, затем остальные (бюджет за кадр)
    VkCommandBuffer cb = vk->beginFrame(0);
    vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, t->mipCount);
    for (uint32_t m = 0; m < t->mipCount; m++) {
        const auto& mp = t->mips[m];
        size_t sz = 0;
        if (t->fmt == TF_BC1) sz = (size_t)((mp.w + 3) / 4) * ((mp.h + 3) / 4) * 8;
        else if (t->fmt == TF_BC5) sz = (size_t)((mp.w + 3) / 4) * ((mp.h + 3) / 4) * 16;
        else if (t->fmt == TF_BC3) sz = (size_t)((mp.w + 3) / 4) * ((mp.h + 3) / 4) * 16;
        else sz = (size_t)mp.w * mp.h * 4;
        VkDeviceSize off; void* dst = vk->ring().alloc(sz, &off);
        memcpy(dst, t->data + mp.off, sz);
        VkBufferImageCopy c{ off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1 }, { 0, 0, 0 }, { mp.w, mp.h, 1 } };
        vkCmdCopyBufferToImage(cb, vk->ring().buf.buf, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    }
    vk->imageBarrier(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, t->mipCount);
    VkFence f = vk->fenceAt(0);
    vk->endFrame(0, cb, nullptr, nullptr, &f);
    vk->waitForFence(f); vk->resetFence(f);
    bindlessIds_[name] = vk->addTexture(img.view);
    return true;
}

// -------------------------------------------------------------------- меши
void Renderer::uploadMeshData(int meshId, const MeshAsset* asset, bool skinned) {
    MeshGPU& m = meshes_[meshId];
    m.indexCount = (uint32_t)asset->indices.size();
    m.vertexCount = skinned ? (uint32_t)asset->kverts.size() : (uint32_t)asset->verts.size();
    m.bounds = asset->bounds;
    m.center = asset->bounds.center();
    m.radius = asset->bounds.radius();
    size_t vbytes = skinned ? (size_t)m.vertexCount * 44 : (size_t)m.vertexCount * 36;
    size_t ibytes = (size_t)m.indexCount * 4;
    size_t vOff = 0, iOff = 0, kOff = 0;
    // хост-билд данных
    std::vector<uint8_t> vdata(vbytes);
    if (skinned) {
        KVertex* kv = (KVertex*)vdata.data();
        for (size_t i = 0; i < asset->kverts.size(); i++) {
            const KVertex& s = asset->kverts[i];
            kv[i] = s;
        }
        kOff = (uint32_t)skinSrcUsed_.size; skinSrcUsed_.size += vbytes;
        // копия в скин-источник позже (ниже, одним буфером)
    } else {
        SVertex* sv = (SVertex*)vdata.data();
        for (size_t i = 0; i < asset->verts.size(); i++) {
            const SVertex& s = asset->verts[i];
            sv[i] = s;
        }
    }
    std::vector<uint8_t> idata(ibytes);
    memcpy(idata.data(), asset->indices.data(), ibytes);
    VkCommandBuffer cb = vk->beginFrame(0);
    if (skinned) {
        // выделение места в skinSrcBuf_ (динамический рост)
        if (!skinSrcAllocated_) { skinSrcCap_ = 1 << 20; skinSrcUsed_.size = 0; skinSrcBuf_ = vk->createBuffer(skinSrcCap_, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true); skinSrcAllocated_ = true; }
        while (skinSrcUsed_.size + vbytes > skinSrcCap_) {
            VkBufferRef bigger = vk->createBuffer(skinSrcCap_ * 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
            { VkBufferCopy bc{ 0, 0, skinSrcUsed_.size }; vkCmdCopyBuffer(cb, skinSrcBuf_.buf, bigger.buf, 1, &bc); }
            skinSrcCap_ *= 2;
            skinSrcBuf_ = bigger;
        }
        size_t off = skinSrcUsed_.size;
        size_t rem = vbytes; size_t pos = 0;
        while (rem > 0) {
            size_t chunk = std::min(rem, vk->ring().capacity - 4096);
            VkDeviceSize dst; void* d = vk->ring().alloc(chunk, &dst);
            memcpy(d, vdata.data() + pos, chunk);
            VkBufferCopy bc{ dst, off + pos, chunk };
            vkCmdCopyBuffer(cb, vk->ring().buf.buf, skinSrcBuf_.buf, 1, &bc);
            pos += chunk; rem -= chunk;
        }
        vk->memoryBarrierAll(cb, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        m.pad0 = (uint32_t)off;
        m.vbOff = 0;
        m.flags = 1;
    } else {
        // рост vertBuf_/indexBuf_
        if (vUsed_ + vbytes > vertCap_) {
            size_t nc = vertCap_ ? vertCap_ * 2 : 64 << 20;
            VkBufferRef bigger = vk->createBuffer(nc, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
            { VkBufferCopy bc{ 0, 0, vUsed_ }; if (vUsed_) vkCmdCopyBuffer(cb, vertBuf_.buf, bigger.buf, 1, &bc); }
            vertCap_ = nc; vertBuf_ = bigger;
        }
        if (iUsed_ + ibytes > indexCap_) {
            size_t nc = indexCap_ ? indexCap_ * 2 : 16 << 20;
            VkBufferRef bigger = vk->createBuffer(nc, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
            { VkBufferCopy bc{ 0, 0, iUsed_ }; if (iUsed_) vkCmdCopyBuffer(cb, indexBuf_.buf, bigger.buf, 1, &bc); }
            indexCap_ = nc; indexBuf_ = bigger;
        }
        {
            size_t rem = vbytes, pos = 0;
            while (rem > 0) {
                size_t chunk = std::min(rem, vk->ring().capacity - 4096);
                VkDeviceSize dst; void* d = vk->ring().alloc(chunk, &dst);
                memcpy(d, vdata.data() + pos, chunk);
                VkBufferCopy bc{ dst, vUsed_ + pos, chunk };
                vkCmdCopyBuffer(cb, vk->ring().buf.buf, vertBuf_.buf, 1, &bc);
                pos += chunk; rem -= chunk;
            }
            rem = ibytes; pos = 0;
            while (rem > 0) {
                size_t chunk = std::min(rem, vk->ring().capacity - 4096);
                VkDeviceSize dst; void* d = vk->ring().alloc(chunk, &dst);
                memcpy(d, idata.data() + pos, chunk);
                VkBufferCopy bc{ dst, iUsed_ + pos, chunk };
                vkCmdCopyBuffer(cb, vk->ring().buf.buf, indexBuf_.buf, 1, &bc);
                pos += chunk; rem -= chunk;
            }
        }
        m.vbOff = (uint32_t)vUsed_;
        m.ibOff = (uint32_t)(iUsed_ / 4);
        vUsed_ += vbytes; iUsed_ += ibytes;
        m.flags = 0;
    }
    vk->memoryBarrierAll(cb, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INDEX_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
    VkFence f = vk->fenceAt(0);
    vk->endFrame(0, cb, nullptr, nullptr, &f);
    vk->waitForFence(f); vk->resetFence(f);
}

int Renderer::addMeshFromAsset(const std::string& name, bool skinned) {
    const MeshAsset* a = g_assets.mesh(name);
    if (!a) return -1;
    MeshGPU m; m.name = name;
    meshes_.push_back(m);
    int id = (int)meshes_.size() - 1;
    uploadMeshData(id, a, skinned);
    meshIds_[name] = id;
    return id;
}

int Renderer::addMeshFromBlob(const void* blob, size_t size) {
    // формат .bcm: {vc, ic, sk} + bounds(6f) + pos f32x3 + nrm i8x4 + uv f32x2 + [j,w u8x4] + idx
    const uint8_t* d = (const uint8_t*)blob;
    if (size < 36) return -1;
    uint32_t header[3]; memcpy(header, d, 12);
    uint32_t vc = header[0], ic = header[1];
    MeshAsset a; a.skinned = header[2] != 0;
    if (vc > 100000 || ic > 400000 || size < 36) { LOGW("blob мусорный (%u/%u, %zu байт) — пропуск", vc, ic, size); return -1; }
    float bnd[6]; memcpy(bnd, d + 12, 24); a.bounds.mn = { bnd[0], bnd[1], bnd[2] }; a.bounds.mx = { bnd[3], bnd[4], bnd[5] };
    const uint8_t* p = d + 36;
    const Vec3* pos = (const Vec3*)p; p += (size_t)vc * 12;
    const int8_t* nrm = (const int8_t*)p; p += (size_t)vc * 4;
    const Vec2* uv = (const Vec2*)p; p += (size_t)vc * 8;
    const uint8_t* jnt = nullptr; const uint8_t* wgt = nullptr;
    if (a.skinned) { jnt = p; p += (size_t)vc * 4; wgt = p; p += (size_t)vc * 4; }
    if (a.skinned) {
        a.kverts.resize(vc);
        for (uint32_t i = 0; i < vc; i++) {
            KVertex& v = a.kverts[i];
            v.pos = pos[i]; v.uv = uv[i];
            v.nrm = Vec4(nrm[i * 4] / 127.f, nrm[i * 4 + 1] / 127.f, nrm[i * 4 + 2] / 127.f, nrm[i * 4 + 3] / 255.f);
            for (int k = 0; k < 4; k++) { v.j[k] = jnt[i * 4 + k]; v.w[k] = wgt[i * 4 + k]; }
        }
    } else {
        a.verts.resize(vc);
        for (uint32_t i = 0; i < vc; i++) {
            SVertex& v = a.verts[i];
            v.pos = pos[i]; v.uv = uv[i];
            v.nrm = Vec4(nrm[i * 4] / 127.f, nrm[i * 4 + 1] / 127.f, nrm[i * 4 + 2] / 127.f, nrm[i * 4 + 3] / 255.f);
        }
    }
    a.indices.resize(ic);
    if (vc < 65536) { for (uint32_t i = 0; i < ic; i++) { uint16_t v; memcpy(&v, p + (size_t)i * 2, 2); a.indices[i] = v; } }
    else memcpy(a.indices.data(), p, (size_t)ic * 4);
    meshes_.push_back(MeshGPU{});
    meshes_.back().name = "blob";
    int id = (int)meshes_.size() - 1;
    uploadMeshData(id, &a, a.skinned);
    return id;
}

int Renderer::addProceduralMesh(MeshBuilder& b, int lod2From) {
    std::vector<MeshBuilder*> lods;
    b.computeNormals();
    b.computeCurvature();
    b.optimizeVertexCache();
    lods.push_back(&b);
    MeshBuilder l1;
    if (b.idx.size() / 3 > (size_t)lod2From) {
        l1 = b; l1.simplify(0.5f); lods.push_back(&l1);
    }
    return addProceduralMeshLODs(b, lods);
}

int Renderer::addProceduralMeshLODs(MeshBuilder& base, const std::vector<MeshBuilder*>& lods) {
    int first = -1;
    for (size_t li = 0; li < lods.size(); li++) {
        const MeshBuilder& b = *lods[li];
        if (b.idx.empty()) continue;
        MeshAsset a;
        a.skinned = false;
        a.bounds = b.bounds();
        a.verts.resize(b.v.size());
        for (size_t i = 0; i < b.v.size(); i++) {
            a.verts[i].pos = b.v[i].p;
            a.verts[i].nrm = Vec4(b.v[i].n, b.v[i].curvature / 255.0f);
            a.verts[i].uv = b.v[i].uv;
        }
        a.indices = b.idx;
        meshes_.push_back(MeshGPU{});
        meshes_.back().name = "proc";
        int id = (int)meshes_.size() - 1;
        uploadMeshData(id, &a, false);
        if (first < 0) { first = id; meshIds_["proc" + std::to_string(first)] = id; }
        else if (li == 1) meshes_[first].lod1 = id;
        else if (li == 2) meshes_[first].lod2 = id;
    }
    return first;
}

// -------------------------------------------------------------------- материалы
int Renderer::createMaterialFromAsset(const std::string& base, Vec4 colorFactor, Vec4 params, Vec4 params2, uint32_t extraFlags) {
    if (matIds_.count(base)) return matIds_[base];
    uploadTexture(base + "_c");
    uploadTexture(base + "_n");
    uploadTexture(base + "_r");
    uint32_t ac = bindlessIds_.count(base + "_c") ? bindlessIds_[base + "_c"] : 0;
    uint32_t an = bindlessIds_.count(base + "_n") ? bindlessIds_[base + "_n"] : 0;
    uint32_t ar = bindlessIds_.count(base + "_r") ? bindlessIds_[base + "_r"] : 0;
    // wear — общая текстура износа (в паке лежит как wear_r)
    uint32_t aw = uploadTexFile("wear_r");
    if (!aw) aw = ac;  // wear: только rough-канал
    uint32_t dt = uploadTexFile("detail_n");
    params2.w = (float)dt;
    GPUMaterial m{ ac, an, ar, aw, colorFactor, params, params2 };
    mats_.push_back(m);
    int id = (int)mats_.size() - 1;
    matIds_[base] = id;
    (void)extraFlags;
    return id;
}
int Renderer::createSolidMaterial(const std::string& albedoTex, Vec4 colorFactor, Vec4 params, Vec4 params2, uint32_t flags) {
    std::string key = albedoTex + "@" + std::to_string((int)(colorFactor.x * 100)) + std::to_string(flags);
    if (matIds_.count(key)) return matIds_[key];
    uploadTexture(albedoTex);
    uint32_t ac = bindlessIds_.count(albedoTex) ? bindlessIds_[albedoTex] : 0;
    uploadTexture("wear");
    uint32_t aw = bindlessIds_.count("wear") ? bindlessIds_["wear"] : ac;
    params2.z = (float)((uint32_t)params2.z | flags);
    GPUMaterial m{ ac, ac, ac, aw, colorFactor, params, params2 };
    mats_.push_back(m);
    int id = (int)mats_.size() - 1;
    matIds_[key] = id;
    return id;
}

// -------------------------------------------------------------------- кадр
void Renderer::beginFrame(const CameraParams& cam) {
    camParams_ = cam;
    instances_.clear();
    skinIndices_.clear();
    lights_.clear();
    emitters_.clear();
    uivtxData_.clear();
    uiVertexCount_ = 0;
}

int Renderer::addInstance(int mesh, int material, const Mat4& transform, uint32_t flags, uint32_t userData, const Mat4* prev) {
    if (mesh < 0 || material < 0 || (int)instances_.size() >= MAX_INSTANCES) return -1;
    // LOD по дистанции
    float dist = length(meshes_[mesh].center * 0.0f + Vec3(transform.m[12], transform.m[13], transform.m[14]) - camParams_.pos);
    const MeshGPU& mg = meshes_[mesh];
    int useMesh = mesh;
    if (dist > lodDist2 && mg.lod2 >= 0) useMesh = mg.lod2;
    else if (dist > lodDist1 && mg.lod1 >= 0) useMesh = mg.lod1;
    GPUInstance gi;
    gi.transform = transform;
    gi.prevTransform = prev ? *prev : transform;
    gi.mesh = useMesh;
    gi.material = material;
    gi.flags = flags;
    gi.userData = userData;
    instances_.push_back(gi);
    return (int)instances_.size() - 1;
}

void Renderer::addLight(Vec3 pos, Vec3 color, float range, float intensity) {
    if ((int)lights_.size() >= MAX_LIGHTS) return;
    GPULight l;
    l.posType = Vec4(pos, 0);
    l.colorRange = Vec4(color * intensity, range);
    l.dirAngle = Vec4(0, 1, 0, 0);
    lights_.push_back(l);
}

void Renderer::emitParticles(const GPUEmitter& e) { if ((int)emitters_.size() < MAX_EMITTERS) emitters_.push_back(e); }
void Renderer::setSkinPalette(int instanceId, const Mat4* bones, int count) {
    if (instanceId < 0 || instanceId >= MAX_SKINNED || !bones || count <= 0 || count > MAX_BONES) return;
    skinIndices_.resize(std::max(skinIndices_.size(), (size_t)(instanceId + 1)));
    skinIndices_[instanceId] = 1;
    // пишем в skinData_ (host copy), загрузка в endFrame
    skinData_.resize(std::max(skinData_.size(), (size_t)(instanceId + 1) * MAX_BONES * 16));
    memcpy(&skinData_[(size_t)instanceId * MAX_BONES * 16], bones, sizeof(Mat4) * count);
}
void Renderer::setSkinList(const std::vector<std::array<uint32_t, 4>>& list) { skinList_ = list; }

void Renderer::updateVoxelGrid(const std::vector<uint8_t>& voxels, int w, int h, int d) {
    (void)w; (void)h; (void)d;
    voxelData_ = voxels;
    voxelDirty_ = true;
}
void Renderer::updateIrradiance(const std::vector<float>& rgb, int w, int h, int d) {
    (void)w; (void)h; (void)d;
    irrData_ = rgb;
    irrDirty_ = true;
}

void Renderer::uiRect(float x, float y, float w, float h, Vec4 color, float) {
    float u0 = 0, v0 = 0;
    uint32_t texIdx = 0xFFFFFFFFu;
    std::array<float, 8> vs[4] = {
        { x, y, u0, v0, color.x, color.y, color.z, color.w },
        { x + w, y, u0, v0, color.x, color.y, color.z, color.w },
        { x + w, y + h, u0, v0, color.x, color.y, color.z, color.w },
        { x, y + h, u0, v0, color.x, color.y, color.z, color.w } };
    const uint32_t order[6] = { 0, 1, 2, 0, 2, 3 };
    for (int oi = 0; oi < 6; oi++) {
        auto& v = vs[order[oi]];
        uint32_t misc = texIdx;
        for (int k = 0; k < 8; k++) { float f = v[k]; uint32_t b; memcpy(&b, &f, 4); for (int by = 0; by < 4; by++) uivtxData_.push_back(((uint8_t*)&b)[by]); }
        for (int by = 0; by < 4; by++) uivtxData_.push_back(((uint8_t*)&misc)[by]);
        uiVertexCount_++;
    }
}

Vec2 Renderer::measureText(const std::string& text, float size, const std::string& font) {
    auto it = fonts_.find(font);
    if (it == fonts_.end()) return { 0, 0 };
    float scale = size / it->second.asset->size;
    float w = 0;
    for (char c : text) {
        auto g = it->second.asset->index.find((uint8_t)c == 0xD0 ? 0 : (uint8_t)c);
        if (g == it->second.asset->index.end()) continue;
        w += it->second.asset->glyphs[g->second].adv * scale;
    }
    return { w, size };
}

void Renderer::uiText(float x, float y, const std::string& text, float size, Vec4 color, const std::string& font) {
    auto it = fonts_.find(font);
    if (it == fonts_.end()) return;
    const FontAsset* fa = it->second.asset;
    float scale = size / fa->size;
    uint32_t texIdx = it->second.bindless;
    float cx = x;
    // UTF-8
    std::vector<uint32_t> cps;
    for (size_t i = 0; i < text.size();) {
        uint8_t c = text[i];
        if (c < 0x80) { cps.push_back(c); i += 1; }
        else if ((c & 0xE0) == 0xC0) { cps.push_back(((c & 0x1F) << 6) | (text[i + 1] & 0x3F)); i += 2; }
        else { cps.push_back(((c & 0x0F) << 12) | ((text[i + 1] & 0x3F) << 6) | (text[i + 2] & 0x3F)); i += 3; }
    }
    for (uint32_t cp : cps) {
        auto g = fa->index.find(cp);
        if (g == fa->index.end()) g = fa->index.find('?');
        if (g == fa->index.end()) continue;
        const Glyph& gl = fa->glyphs[g->second];
        float px = cx + gl.ox * scale;
        float py = y + gl.oy * scale;
        float pw = gl.w * scale, ph = gl.h * scale;
        float u0 = gl.x / (float)fa->w, v0 = gl.y / (float)fa->h;
        float u1 = (gl.x + gl.w) / (float)fa->w, v1 = (gl.y + gl.h) / (float)fa->h;
        std::array<float, 8> vs[4] = {
            { px, py, u0, v0, color.x, color.y, color.z, color.w },
            { px + pw, py, u1, v0, color.x, color.y, color.z, color.w },
            { px + pw, py + ph, u1, v1, color.x, color.y, color.z, color.w },
            { px, py + ph, u0, v1, color.x, color.y, color.z, color.w } };
        const uint32_t order2[6] = { 0, 1, 2, 0, 2, 3 };
        for (int oi = 0; oi < 6; oi++) {
            auto& v = vs[order2[oi]];
            uint32_t misc = texIdx;
            for (int k = 0; k < 8; k++) { float f = v[k]; uint32_t b; memcpy(&b, &f, 4); for (int by = 0; by < 4; by++) uivtxData_.push_back(((uint8_t*)&b)[by]); }
            for (int by = 0; by < 4; by++) uivtxData_.push_back(((uint8_t*)&misc)[by]);
            uiVertexCount_++;
        }
        cx += gl.adv * scale;
    }
}

}  // namespace bv
