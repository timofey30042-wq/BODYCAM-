// Запись кадра: полный пайплайн проходов.
#include "renderer.h"
namespace bv {

static void dispatch(VkCommandBuffer cb, VkPipeline pipe, int gx, int gy, int gz, VkContext* vk) {
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    VkDescriptorSet sets[2] = { vk->bindlessSet(), vk->frameSet(0) };
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, vk->commonLayout(), 0, 2, sets, 0, nullptr);
    vkCmdDispatch(cb, gx, gy, gz);
}
void Renderer::recordFrame(VkCommandBuffer cb, int frame, bool renderUI) {
    static VkViewport svp_shadow{ 0, 0, 2048, 2048, 0, 1 };
    (void)svp_shadow;
    VkContext* vk_ = vk;
    int rw = (int)(w_ * quality_.renderScale), rh = (int)(h_ * quality_.renderScale);
    int cur = hdrIndex_, prev = (hdrIndex_ + 2) % 3;

    // ---------- загрузка данных кадра ----------
    // UBO камеры
    static VkBufferRef camUbo[3];
    if (!camUbo[frame].buf) camUbo[frame] = vk->createBuffer(1024, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, false);
    {
        struct CamData {
            Mat4 viewProj, invViewProj, prevViewProj, shadowVP[4];
            Vec4 cascadeDepths, sunDir, sunColor, cameraPos, resolution, fog, exposure, misc;
        } cd;
        cd.viewProj = camParams_.viewProj;
        cd.invViewProj = camParams_.invViewProj;
        cd.prevViewProj = camParams_.prevViewProj;
        for (int i = 0; i < 4; i++) cd.shadowVP[i] = camParams_.shadowVP[i];
        cd.cascadeDepths = Vec4(8, 22, 50, 110);
        cd.sunDir = Vec4(camParams_.sunDir, camParams_.sunIntensity);
        cd.sunColor = Vec4(camParams_.sunColor, camParams_.ambient);
        cd.cameraPos = Vec4(camParams_.pos, camParams_.time);
        cd.resolution = Vec4((float)rw, (float)rh, 1.f / rw, 1.f / rh);
        cd.fog = Vec4(camParams_.fogDensity, camParams_.chroma * 100.0f, camParams_.distortion, camParams_.rain);
        cd.exposure = Vec4(exposureCur_, 0, 0, 0);
        cd.misc = Vec4(quality_.shadowsOn ? 1.0f : 0.0f, (float)quality_.shadows, camParams_.zFar, camParams_.time);
        memcpy(camUbo[frame].mapped, &cd, sizeof cd);
    }
    // инстансы
    static VkBufferRef instHost;
    if (!instHost.buf) instHost = vk->createBuffer(MAX_INSTANCES * sizeof(GPUInstance) + 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    if (!instances_.empty()) memcpy(instHost.mapped, instances_.data(), instances_.size() * sizeof(GPUInstance));
    // материалы
    static VkBufferRef matHost;
    if (!matHost.buf) matHost = vk->createBuffer(MAX_MATERIALS * sizeof(GPUMaterial), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    if (!mats_.empty()) memcpy(matHost.mapped, mats_.data(), mats_.size() * sizeof(GPUMaterial));
    // mesh-таблица (+ счётчики)
    static VkBufferRef meshHost;
    if (!meshHost.buf) meshHost = vk->createBuffer(MAX_MESHES * sizeof(GPUMeshInfo) + 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    {
        std::vector<GPUMeshInfo> mi;
        for (auto& m : meshes_) mi.push_back(GPUMeshInfo{ m.vbOff, m.ibOff, m.indexCount, m.vertexCount, m.center, m.radius, m.flags, m.pad0 });
        memcpy(meshHost.mapped, mi.data(), mi.size() * sizeof(GPUMeshInfo));
        uint32_t* u32h = (uint32_t*)meshHost.mapped + MAX_MESHES * 14;
        u32h[0] = (uint32_t)instances_.size();
        u32h[1] = (uint32_t)meshes_.size();
    }
    // skin list + palettes
    static VkBufferRef skinHost, skinVHost, skinListHost;
    if (!skinHost.buf) skinHost = vk->createBuffer(MAX_SKINNED * MAX_BONES * 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    if (!skinVHost.buf) skinVHost = vk->createBuffer(MAX_SKINNED * 30000 * 32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    if (!skinListHost.buf) skinListHost = vk->createBuffer(MAX_SKINNED * 16 + 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    {
        uint32_t* sl = (uint32_t*)skinListHost.mapped;
        sl[0] = (uint32_t)skinList_.size();
        for (size_t i = 0; i < skinList_.size(); i++) memcpy(&sl[1 + i * 4], skinList_[i].data(), 16);
        if (!skinData_.empty()) memcpy(skinHost.mapped, skinData_.data(), std::min(skinData_.size() * 4, skinHost.size));
    }
    // lights
    static VkBufferRef lightHost;
    if (!lightHost.buf) lightHost = vk->createBuffer(MAX_LIGHTS * 48 + 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    {
        uint32_t* lh = (uint32_t*)lightHost.mapped;
        lh[0] = (uint32_t)lights_.size();
        memcpy(&lh[1], lights_.data(), lights_.size() * sizeof(GPULight));
    }
    // emitters
    static VkBufferRef emitHost;
    if (!emitHost.buf) emitHost = vk->createBuffer(MAX_EMITTERS * sizeof(GPUEmitter) + 128, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    {
        uint32_t* eh = (uint32_t*)emitHost.mapped;
        // курсор пула хранится на GPU в partBuf? эмиттеры кладём с offs 4
        eh[1] = (uint32_t)emitters_.size();
        memcpy(&eh[2], emitters_.data(), emitters_.size() * sizeof(GPUEmitter));
    }
    // cullinfo
    static VkBufferRef cullHost;
    if (!cullHost.buf) cullHost = vk->createBuffer(64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    {
        uint32_t* ch = (uint32_t*)cullHost.mapped;
        ch[0] = (uint32_t)instances_.size();
        ch[1] = (uint32_t)meshes_.size();
        ch[2] = (uint32_t)rw;
        ch[3] = 0;
    }
    // UI вершины
    static VkBufferRef uiHost;
    if (!uiHost.buf) uiHost = vk->createBuffer(1 << 22, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    if (!uivtxData_.empty()) memcpy(uiHost.mapped, uivtxData_.data(), uivtxData_.size());

    // 3D-загрузки (воксели, зонд GI)
    if (voxelDirty_ && !voxelData_.empty()) {
        VkDeviceSize off; void* d = vk->ring().alloc(voxelData_.size(), &off);
        memcpy(d, voxelData_.data(), voxelData_.size());
        vk->imageBarrier(cb, voxelImg_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
        VkBufferImageCopy c{ off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { 128, 128, 1 } };
        c.imageSubresource.layerCount = 1;
        (void)c;
        // 3D-копия: extent.z = глубина
        VkBufferImageCopy c3{ off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { 128, 128, 128 } };
        vkCmdCopyBufferToImage(cb, vk->ring().buf.buf, voxelImg_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c3);
        vk->imageBarrier(cb, voxelImg_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
        voxelDirty_ = false;
    }
    if (irrDirty_ && !irrData_.empty()) {
        VkDeviceSize off; void* d = vk->ring().alloc(irrData_.size() * 4, &off);
        memcpy(d, irrData_.data(), irrData_.size() * 4);
        vk->imageBarrier(cb, irradianceImg_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
        VkBufferImageCopy c{ off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { (uint32_t)IRR_DIMS[0], (uint32_t)IRR_DIMS[1], (uint32_t)IRR_DIMS[2] } };
        vkCmdCopyBufferToImage(cb, vk->ring().buf.buf, irradianceImg_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);   // 3D-образ: z = глубина
        vk->imageBarrier(cb, irradianceImg_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        irrDirty_ = false;
    }

    // ---------- обновление дескрипторов ----------
    auto imgF = [&](VkImageView v) { return VkDescriptorImageInfo{ VK_NULL_HANDLE, v, VK_IMAGE_LAYOUT_GENERAL }; };
    auto imgS = [&](VkImageView v) { return VkDescriptorImageInfo{ vk->texSampler(), v, VK_IMAGE_LAYOUT_GENERAL }; };
    VkContext::FrameBindings fb;
    fb.frameUbo = { camUbo[frame].buf, 0, VK_WHOLE_SIZE };
    fb.ssbos = {
        { instHost.buf, 0, VK_WHOLE_SIZE },          // 0 instances (хост -> читается напрямую, coherent)
        { matHost.buf, 0, VK_WHOLE_SIZE },           // 1 materials
        { visibleBuf_.buf, 0, VK_WHOLE_SIZE },       // 2 visible
        { drawBuf_.buf, 0, VK_WHOLE_SIZE },          // 3 draws
        { meshHost.buf, 0, VK_WHOLE_SIZE },          // 4 meshes
        { skinHost.buf, 0, VK_WHOLE_SIZE },          // 5 skin palettes
        { skinVHost.buf, 0, VK_WHOLE_SIZE },         // 6 skin vertices out
        { partBuf_.buf, 0, VK_WHOLE_SIZE },          // 7 particles
        { partBuf_.buf, 0, VK_WHOLE_SIZE },          // 8 (резерв)
        { lightHost.buf, 0, VK_WHOLE_SIZE },         // 9 lights
        { clusterBuf_.buf, 0, VK_WHOLE_SIZE },       // 10 clusters
        { uiHost.buf, 0, VK_WHOLE_SIZE },            // 11 ui vertices
        { drawBuf_.buf, 0, VK_WHOLE_SIZE },          // 12 part draw (не используется)
        { emitHost.buf, 0, VK_WHOLE_SIZE },          // 13 emitters (slot SB_EMIT=19? нет: SB slot 19)
        { emitHost.buf, 0, VK_WHOLE_SIZE },          // 14 (slot 14 unused)
        { cullHost.buf, 0, VK_WHOLE_SIZE },          // 15 cullinfo (slot SB_CULLINFO=18)
        { skinSrcBuf_.buf, 0, VK_WHOLE_SIZE },       // 16 skinsrc (slot 16)
    };
    // поправка: SB_EMIT=19 и SB_SKINLIST=17 — сдвинем под фактические слоты
    fb.ssbos.resize(20);
    fb.ssbos[17] = { skinListHost.buf, 0, VK_WHOLE_SIZE };
    fb.ssbos[18] = { cullHost.buf, 0, VK_WHOLE_SIZE };
    fb.ssbos[19] = { emitHost.buf, 0, VK_WHOLE_SIZE };
    // skin palettes на слот 5 (SB_SKIN) — оставляем как выше
    fb.imgF = { imgF(g0_.view), imgF(hdr_[cur].view), imgF(ssrImg_.view), imgF(auxImg_[cur].view) };
    for (int i = 1; i <= 5; i++) fb.imgF.push_back(imgF(bloomViews_[i]));
    for (int i = 9; i < 16; i++) fb.imgF.push_back(imgF(g0_.view));   // массив должен быть заполнен полностью
    fb.imgU8 = { imgF(g1_.view), imgF(g3_.view), imgF(outImg_.view) };
    for (int i = 3; i < 8; i++) fb.imgU8.push_back(imgF(g1_.view));
    fb.imgR8 = { imgF(ssaoImg_.view) };
    for (int i = 1; i < 4; i++) fb.imgR8.push_back(imgF(ssaoImg_.view));
    fb.imgR32F = { imgF(hizImg_.view) };
    for (int i = 1; i < 4; i++) fb.imgR32F.push_back(imgF(hizImg_.view));
    fb.sampled = { imgS(depthImg_.view), imgS(hdr_[prev].view), imgS(hizImg_.view), imgS(ssaoImg_.view), imgS(auxImg_[cur].view), imgS(bloomImg_.view) };
    fb.volTex = imgS(volImg_.view);
    fb.volImg = imgF(volImg_.view);
    fb.voxelTex = imgS(voxelImg_.view);
    fb.cubeImg = imgF(envCube2_.view);
    fb.irrTex = imgS(irradianceImg_.view);
    fb.envTex = imgS(envCube_.view);
    fb.brdfTex = imgS(brdfImg_.view);
    fb.shadowTex = VkDescriptorImageInfo{ vk->shadowSampler(), shadowImg_.view, VK_IMAGE_LAYOUT_GENERAL };
    vk->updateFrameSet(frame, fb);

    // ---------- выпечка IBL при первом кадре ----------
    if (needShadowBake_) {
        needShadowBake_ = false;
        // BRDF LUT
        dispatch(cb, pBrdf_, 16, 16, 1, vk);
        // небо в куб (6 граней)
        for (int f = 0; f < 6; f++) {
            uint32_t pc[2] = { (uint32_t)f, 0 };
            vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, 8, pc);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pSkyBake_);
            VkDescriptorSet sets[2] = { vk->bindlessSet(), vk->frameSet(frame) };
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, vk->commonLayout(), 0, 2, sets, 0, nullptr);
            vkCmdDispatch(cb, 16, 16, 1);
        }
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    }

    // ---------- GPU-скиннинг ----------
    if (!skinList_.empty()) {
        uint32_t total = 0;
        for (auto& e : skinList_) total += e[2];
        dispatch(cb, pSkin_, (total + 63) / 64, 1, 1, vk);
    }

    // ---------- тени ----------
    if (quality_.shadowsOn)
    for (int cascade = 0; cascade < 4; cascade++) {
        VkRect2D sc{ { 0, 0 }, { (uint32_t)quality_.shadows, (uint32_t)quality_.shadows } };
        VkClearDepthStencilValue clear{ 0.0f, 0 };
        VkRenderingAttachmentInfo depthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAtt.imageView = shadowImg_.view; depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAtt.clearValue.depthStencil = clear;
        VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea = sc; ri.layerCount = 1;
        ri.pDepthAttachment = &depthAtt;
        vk->imageBarrier(cb, shadowImg_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, 4);
        vkCmdBeginRendering(cb, &ri);
        vkCmdSetViewport(cb, 0, 1, &svp_shadow);
        vkCmdSetScissor(cb, 0, 1, &sc);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pShadow_);
        vkCmdBindIndexBuffer(cb, indexBuf_.buf, 0, VK_INDEX_TYPE_UINT32);
        VkDescriptorSet sets[2] = { vk->bindlessSet(), vk->frameSet(frame) };
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, vk->commonLayout(), 0, 2, sets, 0, nullptr);
        struct ShadowPC { Mat4 lightVP; uint32_t mode; } spc;
        spc.lightVP = camParams_.shadowVP[cascade];
        spc.mode = 0;
        vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, sizeof spc, &spc);
        if (!instances_.empty()) {
            uint32_t maxDraws = (uint32_t)meshes_.size();
            vkCmdDrawIndexedIndirectCount(cb, drawBuf_.buf, 4, drawBuf_.buf, 4 + MAX_MESHES * 5 * 4, maxDraws, 20);
        }
        vkCmdEndRendering(cb);
        vk->imageBarrier(cb, shadowImg_.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, 4);
    }

    // ---------- кулинг ----------
    {
        // HiZ: копия depth в R32F через compute (без blit глубины)
        vk->imageBarrier(cb, hizImg_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, 1);
        {
            uint32_t pc[2] = { 0, 0 };
            vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, 8, pc);
            dispatch(cb, pHizCopy_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
        }
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        // сброс счётчиков кластеров
        uint32_t tilesX0 = (rw + 15) / 16, tilesY0 = (rh + 15) / 16;
        vkCmdFillBuffer(cb, clusterBuf_.buf, 0, clusterBuf_.size, 0);
        vk->bufferBarrier(cb, clusterBuf_.buf, clusterBuf_.size, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        vkCmdFillBuffer(cb, drawBuf_.buf, 0, drawBuf_.size, 0);
        vk->bufferBarrier(cb, drawBuf_.buf, drawBuf_.size, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        uint32_t maxDraws = (uint32_t)meshes_.size();
        dispatch(cb, pCull_, (std::max((uint32_t)instances_.size(), maxDraws) + 63) / 64, 1, 1, vk);
        dispatch(cb, pBuildCmds_, (std::max(maxDraws, 1u) + 63) / 64, 1, 1, vk);
        vk->bufferBarrier(cb, drawBuf_.buf, drawBuf_.size, 0, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT);
        vk->bufferBarrier(cb, visibleBuf_.buf, visibleBuf_.size, 0, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT);
        dispatch(cb, pCull_, (std::max((uint32_t)instances_.size(), (uint32_t)meshes_.size()) + 63) / 64, 1, 1, vk);
        dispatch(cb, pBuildCmds_, (std::max(maxDraws, 1u) + 63) / 64, 1, 1, vk);
        vk->bufferBarrier(cb, drawBuf_.buf, drawBuf_.size, 0, VK_ACCESS_2_SHADER_WRITE_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT);
        vk->bufferBarrier(cb, visibleBuf_.buf, visibleBuf_.size, 0, VK_ACCESS_2_SHADER_WRITE_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT);
        int tilesX = (rw + 15) / 16, tilesY = (rh + 15) / 16;
        dispatch(cb, pCluster_, tilesX, tilesY, 1, vk);
    }

    // ---------- gbuffer ----------
    {
        VkClearDepthStencilValue clear{ 0.0f, 0 };
        VkRenderingAttachmentInfo depthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAtt.imageView = depthImg_.view; depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAtt.clearValue.depthStencil = clear;
        VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea = { { 0, 0 }, { (uint32_t)rw, (uint32_t)rh } };
        ri.layerCount = 1;
        ri.pDepthAttachment = &depthAtt;
        vk->imageBarrier(cb, depthImg_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        vkCmdBeginRendering(cb, &ri);
        VkViewport vp{ 0, 0, (float)rw, (float)rh, 0, 1 };
        VkRect2D sc{ { 0, 0 }, { (uint32_t)rw, (uint32_t)rh } };
        vkCmdSetViewport(cb, 0, 1, &vp);
        vkCmdSetScissor(cb, 0, 1, &sc);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pGbuffer_);
        vkCmdBindIndexBuffer(cb, indexBuf_.buf, 0, VK_INDEX_TYPE_UINT32);
        VkDescriptorSet sets[2] = { vk->bindlessSet(), vk->frameSet(frame) };
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, vk->commonLayout(), 0, 2, sets, 0, nullptr);
        uint32_t pc[2] = { 0, 0 };   // mode 0 = indirect
        vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, 8, pc);
        if (!instances_.empty()) vkCmdDrawIndexedIndirectCount(cb, drawBuf_.buf, 4, drawBuf_.buf, 4 + MAX_MESHES * 5 * 4, (uint32_t)meshes_.size(), 20);
        vkCmdEndRendering(cb);
        vk->imageBarrier(cb, depthImg_.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    }

    // ---------- SSAO ----------
    if (quality_.ssao) {
        dispatch(cb, pSSAO_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
        uint32_t pc[2] = { 1, 0 };
        vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, 8, pc);
        dispatch(cb, pSSAO_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
        pc[0] = 0;
        vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, 8, pc);
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    }

    // ---------- SSR ----------
    if (quality_.ssr) dispatch(cb, pSSR_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);

    // ---------- объёмный туман ----------
    if (quality_.volumetrics) {
        dispatch(cb, pVolFog_, (VOL_DIMS[0] + 3) / 4, (VOL_DIMS[1] + 3) / 4, (VOL_DIMS[2] + 3) / 4, vk);
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        dispatch(cb, pVolComp_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    }

    // ---------- освещение ----------
    dispatch(cb, pLight_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
    vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);

    // ---------- частицы ----------
    if (quality_.particles && !emitters_.empty()) {
        uint32_t pool = (uint32_t)std::min(PARTICLE_POOL, quality_.particlePool);
        uint32_t pc[2] = { 0, 0 };
        vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, 8, pc);
        dispatch(cb, pEmit_, (MAX_EMITTERS * 64 + 63) / 64, 1, 1, vk);
        dispatch(cb, pSim_, (pool + 63) / 64, 1, 1, vk);
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
        VkRenderingAttachmentInfo colorAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colorAtt.imageView = hdr_[cur].view; colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingAttachmentInfo depthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAtt.imageView = depthImg_.view; depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
        VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea = { { 0, 0 }, { (uint32_t)rw, (uint32_t)rh } };
        ri.colorAttachmentCount = 1; ri.pColorAttachments = &colorAtt;
        ri.pDepthAttachment = &depthAtt;
        vk->imageBarrier(cb, hdr_[cur].image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
        vkCmdBeginRendering(cb, &ri);
        VkViewport vp{ 0, 0, (float)rw, (float)rh, 0, 1 };
        VkRect2D sc{ { 0, 0 }, { (uint32_t)rw, (uint32_t)rh } };
        vkCmdSetViewport(cb, 0, 1, &vp);
        vkCmdSetScissor(cb, 0, 1, &sc);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pParticles_);
        VkDescriptorSet sets[2] = { vk->bindlessSet(), vk->frameSet(frame) };
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, vk->commonLayout(), 0, 2, sets, 0, nullptr);
        vkCmdDraw(cb, 4, pool, 0, 0);
        vkCmdEndRendering(cb);
        vk->imageBarrier(cb, hdr_[cur].image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    }

    // ---------- TAA ----------
    if (quality_.taa) {
        dispatch(cb, pTAA_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        // TAA результат в AUX; HDR для пост-обработки = AUX
    }

    // ---------- bloom ----------
    if (quality_.bloom) {
        // bind AUX как SP_PREVHDR (сэмплер) уже сделан; цепочка мипов bloomImg_
        for (int pass = 0; pass <= 4; pass++) {
            uint32_t pc[2] = { (uint32_t)pass, 0 };
            vkCmdPushConstants(cb, vk->commonLayout(), VK_SHADER_STAGE_ALL, 0, 8, pc);
            int w2 = std::max(rw >> (pass + 1), 1), h2 = std::max(rh >> (pass + 1), 1);
            dispatch(cb, pBloom_, (w2 + 7) / 8, (h2 + 7) / 8, 1, vk);
        }
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    }

    // ---------- экспозиция (упрощённая: по яркости AUX) ----------
    dispatch(cb, pExposure_, ((rw / 8) + 7) / 8, ((rh / 8) + 7) / 8, 1, vk);

    // ---------- пост-обработка ----------
    dispatch(cb, pPost_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
    vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);

    // ---------- FXAA ----------
    if (quality_.fxaa) {
        // fxaa читает SI_OUT через SP_PREVHDR (CPU биндит outImg сэмплером — см. sampled слот 4)
        dispatch(cb, pFxaa_, (rw + 7) / 8, (rh + 7) / 8, 1, vk);
        vk->memoryBarrierAll(cb, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    }

    // ---------- UI (в outImg) ----------
    if (renderUI && uiVertexCount_) {
        uint32_t count = uiVertexCount_;
        VkRenderingAttachmentInfo colorAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colorAtt.imageView = outImg_.view; colorAtt.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea = { { 0, 0 }, { (uint32_t)w_, (uint32_t)h_ } };
        ri.colorAttachmentCount = 1; ri.pColorAttachments = &colorAtt;
        vkCmdBeginRendering(cb, &ri);
        VkViewport vp{ 0, 0, (float)w_, (float)h_, 0, 1 };
        VkRect2D sc{ { 0, 0 }, { (uint32_t)w_, (uint32_t)h_ } };
        vkCmdSetViewport(cb, 0, 1, &vp);
        vkCmdSetScissor(cb, 0, 1, &sc);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pUI_);
        VkDescriptorSet sets[2] = { vk->bindlessSet(), vk->frameSet(frame) };
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, vk->commonLayout(), 0, 2, sets, 0, nullptr);
        vkCmdDraw(cb, uiVertexCount_, 1, 0, 0);
        vkCmdEndRendering(cb);
    }

    // ---------- вывод ----------
    if (!headless_) {
        // копия outImg_ -> swapchain (устанавливается game через present())
    }
}

void Renderer::endFrame(bool renderUI) {
    int frame = frameIndex_ % 3;
    VkCommandBuffer cb = vk->beginFrame(frame);
    recordFrame(cb, frame, renderUI);
    VkFence f = vk->fenceAt(frame);
    vk->endFrame(frame, cb, nullptr, nullptr, &f);
    vk->waitForFence(f);
    vk->resetFence(f);
    // автоэкспозиция: усреднение из histBuf_ (host-visible)
    {
        uint32_t* h = (uint32_t*)histBuf_.mapped;
        uint64_t sum = h[0]; uint64_t cnt = h[1];
        if (cnt > 0) {
            float avg = (float)(sum >> 6) / (float)cnt;
            float target = clampf(1.25f / powf(std::max(avg, 0.02f), 0.7f), 0.3f, 3.2f);
            exposureCur_ = lerpf(exposureCur_, target, 0.12f);
        }
        h[0] = 0; h[1] = 0;
    }
    // динамическое разрешение: держим ~45-58 FPS подстройкой renderScale
    if (dynamicRes && perfDt_ > 0.001f) {
        perfAcc_ += perfDt_; perfFrames_++;
        if (perfFrames_ >= 30) {
            float avg = perfAcc_ / perfFrames_;
            if (avg > 1.0f / 40.0f && quality_.renderScale > 0.45f)
                quality_.renderScale = std::max(0.45f, quality_.renderScale * 0.88f);
            else if (avg < 1.0f / 58.0f && quality_.renderScale < quality_.renderScaleCap)
                quality_.renderScale = std::min(quality_.renderScaleCap, quality_.renderScale * 1.06f);
            perfAcc_ = 0; perfFrames_ = 0;
        }
    }
    frameIndex_++;
    hdrIndex_ = (hdrIndex_ + 1) % 3;
}

bool Renderer::grabFrame(std::vector<uint8_t>& rgba) {
    // читает outImg_ в память (хедлесс-тест)
    VkCommandBuffer cb = vk->beginFrame(2);
    vk->imageBarrier(cb, outImg_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    VkBufferRef rb = vk->createBuffer((size_t)w_ * h_ * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
    VkBufferImageCopy c{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { (uint32_t)w_, (uint32_t)h_, 1 } };
    vkCmdCopyImageToBuffer(cb, outImg_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &c);
    vk->bufferBarrier(cb, rb.buf, rb.size, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_HOST_BIT);
    vk->endFrame(2, cb, nullptr, nullptr, nullptr);
    vk->waitForFence(vk->fenceAt(2));
    vk->resetFence(vk->fenceAt(2));
    rgba.resize((size_t)w_ * h_ * 4);
    memcpy(rgba.data(), rb.mapped, rgba.size());
    vk->destroyBuffer(rb);
    return true;
}

void Renderer::shutdown() {
    for (auto& m : meshes_) (void)m;
    meshes_.clear();
    mats_.clear();
}

void Renderer::present() {
    if (headless_) return;
    uint32_t idx = 0;
    if (vk->acquireSwapSync(&idx) != 0) return;
    VkImageRef dst = vk->swapImage(idx);
    VkCommandBuffer cb = vk->beginFrame(2);
    vk->imageBarrier(cb, outImg_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    vk->imageBarrier(cb, dst.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    VkImageCopy c{ { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { (uint32_t)w_, (uint32_t)h_, 1 } };
    vkCmdCopyImage(cb, outImg_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    vk->imageBarrier(cb, dst.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT);
    vk->endFrame(2, cb, nullptr, nullptr, nullptr);
    vk->queuePresent(idx);
}

}  // namespace bv
