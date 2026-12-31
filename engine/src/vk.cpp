#include "vk.h"
#include <vulkan/vulkan.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace bv {

VkContext g_vk;

static PFN_vkGetInstanceProcAddr g_vkGetInstanceProcAddr = nullptr;
static PFN_vkGetDeviceProcAddr g_vkGetDeviceProcAddr = nullptr;
#define VKFN(name) static PFN_##name name = nullptr;
VKFN(vkCreateInstance) VKFN(vkEnumerateInstanceLayerProperties) VKFN(vkEnumerateInstanceExtensionProperties)
VKFN(vkEnumeratePhysicalDevices) VKFN(vkGetPhysicalDeviceProperties) VKFN(vkGetPhysicalDeviceFeatures2) VKFN(vkGetPhysicalDeviceMemoryProperties)
VKFN(vkGetPhysicalDeviceQueueFamilyProperties) VKFN(vkCreateDevice) VKFN(vkDestroyInstance) VKFN(vkGetPhysicalDeviceSurfaceSupportKHR)
VKFN(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) VKFN(vkGetPhysicalDeviceSurfaceFormatsKHR) VKFN(vkGetPhysicalDeviceSurfacePresentModesKHR)
VKFN(vkDestroySurfaceKHR) VKFN(vkEnumerateDeviceExtensionProperties)
#define VKD(name) PFN_##name name = nullptr;
VKD(vkDestroyDevice) VKD(vkGetDeviceQueue) VKD(vkCreateCommandPool) VKD(vkDestroyCommandPool) VKD(vkAllocateCommandBuffers) VKD(vkResetCommandPool)
VKD(vkBeginCommandBuffer) VKD(vkEndCommandBuffer) VKD(vkCreateFence) VKD(vkDestroyFence) VKD(vkResetFences) VKD(vkWaitForFences)
VKD(vkCreateSemaphore) VKD(vkDestroySemaphore) VKD(vkQueueSubmit2) VKD(vkQueueSubmit) VKD(vkQueuePresentKHR) VKD(vkAcquireNextImageKHR)
VKD(vkCreateBuffer) VKD(vkDestroyBuffer) VKD(vkAllocateMemory) VKD(vkFreeMemory) VKD(vkMapMemory) VKD(vkUnmapMemory) VKD(vkBindBufferMemory)
VKD(vkCreateImage) VKD(vkDestroyImage) VKD(vkBindImageMemory) VKD(vkCreateImageView) VKD(vkDestroyImageView)
VKD(vkCmdPipelineBarrier2) VKD(vkCmdPipelineBarrier) VKD(vkCmdBeginRendering) VKD(vkCmdEndRendering)
VKD(vkCreateShaderModule) VKD(vkDestroyShaderModule) VKD(vkCreateGraphicsPipelines) VKD(vkCreateComputePipelines) VKD(vkDestroyPipeline)
VKD(vkCreatePipelineLayout) VKD(vkDestroyPipelineLayout) VKD(vkCreatePipelineCache) VKD(vkDestroyPipelineCache) VKD(vkGetPipelineCacheData)
VKD(vkCreateDescriptorPool) VKD(vkCreateDescriptorSetLayout) VKD(vkDestroyDescriptorSetLayout)
VKD(vkAllocateDescriptorSets) VKD(vkUpdateDescriptorSets) VKD(vkDestroyDescriptorPool) VKD(vkCreateSampler) VKD(vkDestroySampler)
VKD(vkCmdBindPipeline) VKD(vkCmdBindDescriptorSets) VKD(vkCmdDispatch) VKD(vkCmdDraw) VKD(vkCmdDrawIndexed) VKD(vkCmdDrawIndexedIndirect)
VKD(vkCmdDrawIndexedIndirectCount) VKD(vkCmdSetViewport) VKD(vkCmdSetScissor) VKD(vkCmdClearColorImage) VKD(vkCmdFillBuffer) VKD(vkCmdCopyBuffer)
VKD(vkCmdCopyBufferToImage) VKD(vkCmdCopyImageToBuffer) VKD(vkGetImageMemoryRequirements) VKD(vkGetBufferMemoryRequirements) VKD(vkCmdCopyImage) VKD(vkCmdBlitImage) VKD(vkCmdBindIndexBuffer) VKD(vkCmdPushConstants) VKD(vkCmdSetDepthBias)
VKD(vkCmdWriteTimestamp2) VKD(vkGetBufferDeviceAddress) VKD(vkWaitSemaphores) VKD(vkSignalSemaphore) VKD(vkCreateQueryPool) VKD(vkDestroyQueryPool)
VKD(vkGetQueryPoolResults) VKD(vkCmdResetQueryPool) VKD(vkSetDebugUtilsObjectNameEXT) VKD(vkCreateSwapchainKHR) VKD(vkDestroySwapchainKHR)
VKD(vkGetSwapchainImagesKHR) VKD(vkDeviceWaitIdle) VKD(vkFreeCommandBuffers) VKD(vkCmdSetDepthBiasEnable) VKD(vkCmdSetCullMode) VKD(vkCmdSetDepthTestEnable)

static void* g_vkLib = nullptr;   // хэндл vulkan-1.dll — для запасной загрузки функций

void* loadVulkanLibrary() {
#if defined(_WIN32)
    g_vkLib = (void*)LoadLibraryA("vulkan-1.dll");
    return g_vkLib;
#else
    const char* names[] = { "libvulkan.so.1", "libvulkan.so", nullptr };
    for (int i = 0; names[i]; i++) { void* h = dlopen(names[i], RTLD_NOW | RTLD_LOCAL); if (h) { g_vkLib = h; return h; } }
    return nullptr;
#endif
}

bool VkContext::createInstance(const char* appName, bool headless) {
    void* lib = loadVulkanLibrary();
    if (!lib) { LOGE("Vulkan не найден (vulkan-1.dll / libvulkan.so.1)"); return false; }
#if defined(_WIN32)
    g_vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)(void(*)(void))GetProcAddress((HMODULE)lib, "vkGetInstanceProcAddr");
#else
    g_vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
#endif
    if (!g_vkGetInstanceProcAddr) return false;
    // входные точки уровня лоадера
    vkEnumerateInstanceLayerProperties = (PFN_vkEnumerateInstanceLayerProperties)g_vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceLayerProperties");
    vkEnumerateInstanceExtensionProperties = (PFN_vkEnumerateInstanceExtensionProperties)g_vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
    vkCreateInstance = (PFN_vkCreateInstance)g_vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance");

    uint32_t n = 0; VkResult er = vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> exts;
    if (er == VK_SUCCESS && n) { exts.resize(n); vkEnumerateInstanceExtensionProperties(nullptr, &n, exts.data()); }
    { std::string lst; for (auto& e : exts) lst += std::string(e.extensionName) + " "; LOGI("instance extensions (%u): %s", (uint32_t)exts.size(), lst.c_str()); }
    auto hasExt = [&exts](const char* nm) { for (auto& e : exts) if (!strcmp(e.extensionName, nm)) return true; return false; };
    const char* platformSurf =
#if defined(_WIN32)
        "VK_KHR_win32_surface";
#else
        "VK_KHR_xlib_surface";
#endif
    std::vector<const char*> want;
    if (hasExt(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME)) want.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
    if (!headless && hasExt(VK_KHR_SURFACE_EXTENSION_NAME)) want.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    if (!headless && hasExt(platformSurf)) want.push_back(platformSurf);
    // отладочные расширения НЕ запрашиваем (мы ими не пользуемся; старые ICD на них падают)
    { std::sort(want.begin(), want.end()); want.erase(std::unique(want.begin(), want.end()), want.end()); }

    VkApplicationInfo ai{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; ai.pApplicationName = appName;
    // версия 1.1 в appInfo: старые лоадеры/драйверы падают на запросе 1.3.
    // Возможности 1.3 (dynamic rendering и т.д.) включаются при создании устройства, если GPU их умеет.
    ai.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ci{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ci.pApplicationInfo = &ai;
    ci.enabledExtensionCount = (uint32_t)want.size(); ci.ppEnabledExtensionNames = want.data();
    ci.enabledLayerCount = 0; ci.ppEnabledLayerNames = nullptr;
    { std::string w; for (const char* x : want) w += std::string(x) + " "; LOGI("vkCreateInstance: exts=%u [%s]", (uint32_t)want.size(), w.c_str()); }
    VkResult ir = vkCreateInstance(&ci, nullptr, &inst_);
    if (ir != VK_SUCCESS) {
        // совсем старый лоадер без props2 — повтор с минимальным набором (только поверхность)
        LOGE("vkCreateInstance: %d — retry with minimal set", (int)ir);
        want.clear();
        if (!headless) {
            if (hasExt(VK_KHR_SURFACE_EXTENSION_NAME)) want.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
            if (hasExt(platformSurf)) want.push_back(platformSurf);
        }
        { std::sort(want.begin(), want.end()); want.erase(std::unique(want.begin(), want.end()), want.end()); }
        ci.enabledExtensionCount = (uint32_t)want.size(); ci.ppEnabledExtensionNames = want.data();
        VKFATAL(vkCreateInstance(&ci, nullptr, &inst_));
    }
    LOGI("createInstance: загрузка функций");
#define GETINST(fn) fn = (PFN_##fn)g_vkGetInstanceProcAddr(inst_, #fn);
    GETINST(vkCreateInstance) GETINST(vkEnumerateInstanceExtensionProperties) GETINST(vkDestroyInstance) GETINST(vkEnumeratePhysicalDevices)
    GETINST(vkGetPhysicalDeviceProperties) GETINST(vkGetPhysicalDeviceFeatures2) GETINST(vkGetPhysicalDeviceMemoryProperties)
    GETINST(vkGetPhysicalDeviceQueueFamilyProperties) GETINST(vkCreateDevice) GETINST(vkEnumerateDeviceExtensionProperties)
    GETINST(vkGetPhysicalDeviceSurfaceSupportKHR) GETINST(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) GETINST(vkGetPhysicalDeviceSurfaceFormatsKHR)
    GETINST(vkGetPhysicalDeviceSurfacePresentModesKHR) GETINST(vkDestroySurfaceKHR)
    GETINST(vkCreateSwapchainKHR) GETINST(vkDestroySwapchainKHR) GETINST(vkGetSwapchainImagesKHR) GETINST(vkAcquireNextImageKHR) GETINST(vkQueuePresentKHR)
#if defined(_WIN32)
    if (!headless) {
        // если лоадер почему-то не отдал функцию поверхности при включённом расширении —
        // пересоздаём instance со ВСЕМИ перечисленными расширениями и проверяем снова
        if (!g_vkGetInstanceProcAddr(inst_, "vkCreateWin32SurfaceEXT")) {
            LOGE("loader returned NULL for vkCreateWin32SurfaceEXT despite enabled ext — recreating instance with ALL exts");
            vkDestroyInstance(inst_, nullptr); inst_ = VK_NULL_HANDLE;
            want.clear();
            for (auto& e : exts) want.push_back(e.extensionName);
            { std::sort(want.begin(), want.end()); want.erase(std::unique(want.begin(), want.end()), want.end()); }
            ci.enabledExtensionCount = (uint32_t)want.size(); ci.ppEnabledExtensionNames = want.data();
            VKFATAL(vkCreateInstance(&ci, nullptr, &inst_));
            GETINST(vkCreateInstance) GETINST(vkEnumerateInstanceExtensionProperties) GETINST(vkDestroyInstance) GETINST(vkEnumeratePhysicalDevices)
            GETINST(vkGetPhysicalDeviceProperties) GETINST(vkGetPhysicalDeviceFeatures2) GETINST(vkGetPhysicalDeviceMemoryProperties)
            GETINST(vkGetPhysicalDeviceQueueFamilyProperties) GETINST(vkCreateDevice) GETINST(vkEnumerateDeviceExtensionProperties)
            GETINST(vkGetPhysicalDeviceSurfaceSupportKHR) GETINST(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) GETINST(vkGetPhysicalDeviceSurfaceFormatsKHR)
            GETINST(vkGetPhysicalDeviceSurfacePresentModesKHR) GETINST(vkDestroySurfaceKHR)
            GETINST(vkCreateSwapchainKHR) GETINST(vkDestroySwapchainKHR) GETINST(vkGetSwapchainImagesKHR) GETINST(vkAcquireNextImageKHR) GETINST(vkQueuePresentKHR)
            LOGI("instance recreated with %u exts", (uint32_t)want.size());
        }
        void* p1 = (void*)(void(*)(void))g_vkGetInstanceProcAddr(inst_, "vkCreateWin32SurfaceEXT");
        void* p2 = g_vkLib ? (void*)GetProcAddress((HMODULE)g_vkLib, "vkCreateWin32SurfaceEXT") : nullptr;
        LOGI("surface proc: GetInstanceProcAddr=%p GetProcAddress=%p", p1, p2);
        if (!p1 && !p2) { LOGE("surface proc unavailable in both ways — Vulkan loader is broken"); return false; }
    }
#endif
    return true;
}

void VkContext::pickDevice() {
    uint32_t n = 0; VKFATAL(vkEnumeratePhysicalDevices(inst_, &n, nullptr));
    std::vector<VkPhysicalDevice> devs(n); VKFATAL(vkEnumeratePhysicalDevices(inst_, &n, devs.data()));
    int best = -1, bestScore = -1;
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(devs[i], &p);
        int score = p.limits.maxImageDimension2D;
        if (p.apiVersion < VK_API_VERSION_1_3) continue;
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score += 100000;
        else if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score += 50000;
        if (!headless_ && surface_ != VK_NULL_HANDLE) {
            VkBool32 sup = VK_FALSE; vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], 0, surface_, &sup);
            if (!sup) continue;
        }
        if (score > bestScore) { bestScore = score; best = (int)i; }
    }
    if (best < 0) { LOGE("Не найден GPU с Vulkan 1.3"); return; }
    phys_ = devs[best];
    VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(phys_, &p);
    gpuName_ = p.deviceName; apiVer_ = p.apiVersion;
    vkGetPhysicalDeviceMemoryProperties(phys_, &memProps_);
    LOGI("GPU: %s (API %d.%d)", gpuName_.c_str(), VK_API_VERSION_MAJOR(apiVer_), VK_API_VERSION_MINOR(apiVer_));
}

void VkContext::createDevice(bool headless) {
    uint32_t qn = 0; vkGetPhysicalDeviceQueueFamilyProperties(phys_, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qs(qn); vkGetPhysicalDeviceQueueFamilyProperties(phys_, &qn, qs.data());
    for (uint32_t i = 0; i < qn; i++) {
        if (!(qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) || !(qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) continue;
        if (!headless && surface_ != VK_NULL_HANDLE) { VkBool32 sup = VK_FALSE; vkGetPhysicalDeviceSurfaceSupportKHR(phys_, i, surface_, &sup); if (!sup) continue; }
        qfam_ = i; break;
    }
    float prio = 1;
    VkDeviceQueueCreateInfo qc{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; qc.queueFamilyIndex = qfam_; qc.queueCount = 1; qc.pQueuePriorities = &prio;
    // возможности
    VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    f13.dynamicRendering = true; f13.synchronization2 = true;
    VkPhysicalDeviceVulkan12Features f12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    f12.pNext = &f13;
    f12.descriptorIndexing = true; f12.shaderSampledImageArrayNonUniformIndexing = true; f12.descriptorBindingSampledImageUpdateAfterBind = true;
    f12.descriptorBindingStorageImageUpdateAfterBind = true; f12.descriptorBindingPartiallyBound = true; f12.descriptorBindingVariableDescriptorCount = true;
    f12.runtimeDescriptorArray = true; f12.bufferDeviceAddress = true; f12.timelineSemaphore = true; f12.shaderOutputLayer = true; f12.shaderOutputViewportIndex = true;
    VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 }; f2.pNext = &f12;
    f2.features.samplerAnisotropy = true; f2.features.depthClamp = true; f2.features.shaderInt16 = false; f2.features.multiDrawIndirect = true;
    f2.features.drawIndirectFirstInstance = true; f2.features.fillModeNonSolid = true;
    VkPhysicalDeviceScalarBlockLayoutFeatures scalarF{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SCALAR_BLOCK_LAYOUT_FEATURES };
    scalarF.scalarBlockLayout = true;
    f2.pNext = &scalarF;
    scalarF.pNext = &f12;
    vkGetPhysicalDeviceFeatures2(phys_, &f2);
    if (!scalarF.scalarBlockLayout) { LOGE("GPU не поддерживает scalarBlockLayout"); }
    if (!f12.descriptorIndexing || !f13.dynamicRendering || !f13.synchronization2 || !f12.bufferDeviceAddress) {
        LOGE("GPU не поддерживает необходимые возможности (descriptorIndexing/dynamicRendering/sync2)"); return;
    }
    caps_.sync2 = caps_.dynRender = caps_.descIndexing = caps_.bufAddr = true;
    uint32_t extn = 0; vkEnumerateDeviceExtensionProperties(phys_, nullptr, &extn, nullptr);
    std::vector<VkExtensionProperties> de(extn); if (extn) vkEnumerateDeviceExtensionProperties(phys_, nullptr, &extn, de.data());
    std::vector<const char*> devExt = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    bcn_ = false;
    for (auto& e : de) {
        if (!strcmp(e.extensionName, "VK_EXT_texture_compression_bc")) { bcn_ = true; devExt.push_back(e.extensionName); }
    }
    // фактическая поддержка BC по свойствам формата (надёжнее расширения)
    {
        static PFN_vkGetPhysicalDeviceFormatProperties gPfp = nullptr;
        if (!gPfp) gPfp = (PFN_vkGetPhysicalDeviceFormatProperties)g_vkGetInstanceProcAddr(inst_, "vkGetPhysicalDeviceFormatProperties");
        VkFormatProperties fp{};
        const VkFormat bcFmts[] = { VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC1_RGBA_SRGB_BLOCK, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC5_UNORM_BLOCK };
        // программные растеризаторы сообщают поддержку BC, но падают на ней — декодируем на CPU
        bool soft = strstr(gpuName_.c_str(), "llvmpipe") || strstr(gpuName_.c_str(), "lavapipe") || strstr(gpuName_.c_str(), "softpipe") || strstr(gpuName_.c_str(), "SwiftShader");
        bcn_ = gPfp != nullptr && !soft;
        for (VkFormat bf : bcFmts) {
            if (!bcn_) break;
            gPfp(phys_, bf, &fp);
            if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) bcn_ = false;
        }
        caps_.bcn = bcn_;
    }
    VkDeviceCreateInfo dc{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; dc.pNext = &f2; dc.queueCreateInfoCount = 1; dc.pQueueCreateInfos = &qc;
    dc.enabledExtensionCount = (uint32_t)devExt.size(); dc.ppEnabledExtensionNames = devExt.data();
    dc.pEnabledFeatures = nullptr;
    VKFATAL(vkCreateDevice(phys_, &dc, nullptr, &device_));
#define GETDEV_UNUSED(fn) fn = (PFN_##fn)g_vkGetInstanceProcAddr(inst_, #fn); if (!fn) fn = (PFN_##fn)g_vkGetDeviceProcAddr_(device_, #fn);
    // device-level функции
#define LOADDEV(fn) fn = (PFN_##fn)g_vkGetInstanceProcAddr(inst_, #fn);
    LOADDEV(vkDestroyDevice) LOADDEV(vkGetDeviceQueue) LOADDEV(vkCreateCommandPool) LOADDEV(vkDestroyCommandPool) LOADDEV(vkAllocateCommandBuffers)
    LOADDEV(vkResetCommandPool) LOADDEV(vkBeginCommandBuffer) LOADDEV(vkEndCommandBuffer) LOADDEV(vkCreateFence) LOADDEV(vkDestroyFence)
    LOADDEV(vkResetFences) LOADDEV(vkWaitForFences) LOADDEV(vkCreateSemaphore) LOADDEV(vkDestroySemaphore) LOADDEV(vkQueueSubmit2) LOADDEV(vkQueueSubmit)
    LOADDEV(vkQueuePresentKHR) LOADDEV(vkAcquireNextImageKHR) LOADDEV(vkCreateBuffer) LOADDEV(vkDestroyBuffer) LOADDEV(vkAllocateMemory)
    LOADDEV(vkFreeMemory) LOADDEV(vkMapMemory) LOADDEV(vkUnmapMemory) LOADDEV(vkBindBufferMemory) LOADDEV(vkCreateImage) LOADDEV(vkDestroyImage)
    LOADDEV(vkBindImageMemory) LOADDEV(vkCreateImageView) LOADDEV(vkDestroyImageView) LOADDEV(vkCmdPipelineBarrier2) LOADDEV(vkCmdPipelineBarrier)
    LOADDEV(vkCmdBeginRendering) LOADDEV(vkCmdEndRendering) LOADDEV(vkCreateShaderModule) LOADDEV(vkDestroyShaderModule) LOADDEV(vkCreateGraphicsPipelines)
    LOADDEV(vkCreateComputePipelines) LOADDEV(vkDestroyPipeline) LOADDEV(vkCreatePipelineLayout) LOADDEV(vkDestroyPipelineLayout) LOADDEV(vkCreatePipelineCache)
    LOADDEV(vkDestroyPipelineCache) LOADDEV(vkGetPipelineCacheData) LOADDEV(vkCreateDescriptorPool) LOADDEV(vkDestroyDescriptorPool)
    LOADDEV(vkCreateDescriptorSetLayout) LOADDEV(vkDestroyDescriptorSetLayout) LOADDEV(vkAllocateDescriptorSets) LOADDEV(vkUpdateDescriptorSets)
    LOADDEV(vkCreateSampler) LOADDEV(vkDestroySampler) LOADDEV(vkCmdBindPipeline) LOADDEV(vkCmdBindDescriptorSets) LOADDEV(vkCmdDispatch)
    LOADDEV(vkCmdDraw) LOADDEV(vkCmdDrawIndexed) LOADDEV(vkCmdDrawIndexedIndirect) LOADDEV(vkCmdDrawIndexedIndirectCount) LOADDEV(vkCmdSetViewport)
    LOADDEV(vkCmdSetScissor) LOADDEV(vkCmdClearColorImage) LOADDEV(vkCmdFillBuffer) LOADDEV(vkCmdCopyBuffer) LOADDEV(vkCmdCopyBufferToImage)
    LOADDEV(vkCmdCopyImage) LOADDEV(vkCmdBlitImage) LOADDEV(vkCmdBindIndexBuffer) LOADDEV(vkCmdPushConstants) LOADDEV(vkCmdSetDepthBias)
    LOADDEV(vkGetBufferDeviceAddress) LOADDEV(vkWaitSemaphores) LOADDEV(vkSignalSemaphore) LOADDEV(vkCmdResetQueryPool) LOADDEV(vkDeviceWaitIdle)
    LOADDEV(vkGetImageMemoryRequirements) LOADDEV(vkGetBufferMemoryRequirements) LOADDEV(vkCmdCopyImageToBuffer) LOADDEV(vkCmdDrawIndexed)
    LOADDEV(vkFreeCommandBuffers)
    // запасные KHR/EXT-имена: старый лоадер может не знать ядр-1.3/1.2 имена команд
#define LOADALT(fn, alt) if (!fn) fn = (PFN_##fn)(void(*)(void))g_vkGetInstanceProcAddr(inst_, alt);
    LOADALT(vkCmdBeginRendering, "vkCmdBeginRenderingKHR")
    LOADALT(vkCmdEndRendering, "vkCmdEndRenderingKHR")
    LOADALT(vkCmdPipelineBarrier2, "vkCmdPipelineBarrier2KHR")
    LOADALT(vkQueueSubmit2, "vkQueueSubmit2KHR")
    LOADALT(vkCmdWriteTimestamp2, "vkCmdWriteTimestamp2KHR")
    LOADALT(vkGetBufferDeviceAddress, "vkGetBufferDeviceAddressEXT")
    LOADALT(vkWaitSemaphores, "vkWaitSemaphoresKHR")
    LOADALT(vkSignalSemaphore, "vkSignalSemaphoreKHR")
    if (!vkCmdBeginRendering || !vkQueueSubmit2 || !vkCmdPipelineBarrier2)
        LOGE("createDevice: команды dynamic rendering/synchronization2 не найдены — лоадер Vulkan слишком старый");
    vkGetDeviceQueue(device_, qfam_, 0, &queue_);
}

uint32_t VkContext::findMemory(uint32_t typeBits, VkMemoryPropertyFlags props) {
    for (uint32_t i = 0; i < memProps_.memoryTypeCount; i++)
        if ((typeBits & (1u << i)) && (memProps_.memoryTypes[i].propertyFlags & props) == props) return i;
    return 0xFFFFFFFFu;
}

VkBufferRef VkContext::createBuffer(size_t size, VkBufferUsageFlags usage, bool deviceLocal, const void* initial) {
    VkBufferRef r; r.size = size; r.deviceLocal = deviceLocal;
    VkBufferCreateInfo ci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; ci.size = size;
    ci.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (caps_.bufAddr) ci.usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VKFATAL(vkCreateBuffer(device_, &ci, nullptr, &r.buf));
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(device_, r.buf, &mr);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = mr.size;
    uint32_t memIdx = findMemory(mr.memoryTypeBits, deviceLocal ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT));
    ai.memoryTypeIndex = memIdx;
    if (caps_.bufAddr && (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)) {
        VkMemoryAllocateFlagsInfo af{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO }; af.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT; ai.pNext = &af;
    }
    VKFATAL(vkAllocateMemory(device_, &ai, nullptr, &r.mem));
    VKFATAL(vkBindBufferMemory(device_, r.buf, r.mem, 0));
    if (deviceLocal) devUsed_ += mr.size;
    if (!deviceLocal) { VKFATAL(vkMapMemory(device_, r.mem, 0, size, 0, &r.mapped)); if (initial) memcpy(r.mapped, initial, size); }
    else if (initial) {
        // временный хост-буфер + копия (нужна очередь — отложим в ring: простая версия — прямая команда)
        VkBufferRef tmp = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false, initial);
        VkCommandBuffer cb = beginFrame(0);
        VkBufferCopy c{ 0, 0, size }; vkCmdCopyBuffer(cb, tmp.buf, r.buf, 1, &c);
        bufferBarrier(cb, r.buf, size, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_INDEX_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
        endFrame(0, cb, nullptr, nullptr, nullptr);
        destroyBuffer(tmp);
    }
    if (caps_.bufAddr) { VkBufferDeviceAddressInfo ad{ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO }; ad.buffer = r.buf; r.addr = vkGetBufferDeviceAddress(device_, &ad); }
    return r;
}
void VkContext::destroyBuffer(VkBufferRef& b) {
    if (!device_ || !b.buf) return;
    vkDestroyBuffer(device_, b.buf, nullptr);
    if (b.mem) { if (b.deviceLocal) devUsed_ -= b.size; vkFreeMemory(device_, b.mem, nullptr); }
    b = {};
}

VkImageRef VkContext::createImage(int w, int h, int layers, int mips, VkFormat fmt, VkImageUsageFlags usage, bool cubemap, bool color) {
    VkImageRef r; r.w = w; r.h = h; r.layers = layers; r.mips = mips; r.fmt = fmt;
    VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt; ci.extent = { (uint32_t)w, (uint32_t)h, 1 };
    ci.mipLevels = mips; ci.arrayLayers = layers; ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (cubemap) ci.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    VKFATAL(vkCreateImage(device_, &ci, nullptr, &r.image));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(device_, r.image, &mr);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = mr.size;
    ai.memoryTypeIndex = findMemory(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VKFATAL(vkAllocateMemory(device_, &ai, nullptr, &r.mem));
    VKFATAL(vkBindImageMemory(device_, r.image, r.mem, 0));
    devUsed_ += mr.size;
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = r.image; vi.viewType = cubemap ? VK_IMAGE_VIEW_TYPE_CUBE : (layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D);
    vi.format = fmt; vi.subresourceRange.aspectMask = color ? VK_IMAGE_ASPECT_COLOR_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
    vi.subresourceRange.levelCount = mips; vi.subresourceRange.layerCount = layers;
    VKFATAL(vkCreateImageView(device_, &vi, nullptr, &r.view));
    return r;
}
VkImageRef VkContext::createImage3D(int w, int h, int d, VkFormat fmt, VkImageUsageFlags usage) {
    VkImageRef r; r.w = w; r.h = h; r.fmt = fmt;
    VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_3D; ci.format = fmt;
    ci.extent = { (uint32_t)w, (uint32_t)h, (uint32_t)d };
    ci.mipLevels = 1; ci.arrayLayers = 1; ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VKFATAL(vkCreateImage(device_, &ci, nullptr, &r.image));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(device_, r.image, &mr);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = mr.size;
    ai.memoryTypeIndex = findMemory(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VKFATAL(vkAllocateMemory(device_, &ai, nullptr, &r.mem));
    VKFATAL(vkBindImageMemory(device_, r.image, r.mem, 0));
    devUsed_ += mr.size;
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = r.image; vi.viewType = VK_IMAGE_VIEW_TYPE_3D; vi.format = fmt;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VKFATAL(vkCreateImageView(device_, &vi, nullptr, &r.view));
    return r;
}
void VkContext::destroyImage(VkImageRef& im) {
    if (!device_ || !im.image) return;
    vkDestroyImageView(device_, im.view, nullptr); vkDestroyImage(device_, im.image, nullptr); vkFreeMemory(device_, im.mem, nullptr);
    devUsed_ -= (size_t)((size_t)im.w * im.h * im.layers * 4); im = {};
}

// ---------------------------------------------------------------- кадры
void* UploadRing::alloc(size_t size, VkDeviceSize* offsetOut) {
    if (head + size > capacity) head = 0;
    *offsetOut = head; head += (size + 255) & ~255ull;
    return (uint8_t*)buf.mapped + *offsetOut;
}

VkCommandBuffer VkContext::beginFrame(int frame) {
    VKFATAL(vkResetCommandPool(device_, cmdPools_[frame], 0));
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VKFATAL(vkBeginCommandBuffer(cmds_[frame], &bi));
    return cmds_[frame];
}

void VkContext::endFrame(int frame, VkCommandBuffer cb, VkSemaphore* waitSem, VkSemaphore* sigSem, VkFence* fence) {
    VKFATAL(vkEndCommandBuffer(cb));
    VkCommandBufferSubmitInfo ci{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO }; ci.commandBuffer = cb;
    VkSubmitInfo2 si{ VK_STRUCTURE_TYPE_SUBMIT_INFO_2 }; si.commandBufferInfoCount = 1; si.pCommandBufferInfos = &ci;
    VkSemaphoreSubmitInfo w{}, s{};
    if (waitSem) { w.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO; w.semaphore = *waitSem; w.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; si.waitSemaphoreInfoCount = 1; si.pWaitSemaphoreInfos = &w; }
    if (sigSem) { s.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO; s.semaphore = *sigSem; s.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; si.signalSemaphoreInfoCount = 1; si.pSignalSemaphoreInfos = &s; }
    VkFence f = fence ? *fence : VK_NULL_HANDLE;
    if (f) VKFATAL(vkResetFences(device_, 1, &f));   // сброс до submit: иначе wait возвращает мгновенно
    VKFATAL(vkQueueSubmit2(queue_, 1, &si, f));
}

void VkContext::readbackImage(VkCommandBuffer cb, VkImageRef src, int w, int h, VkFormat fmt, void* dst) {
    static thread_local VkBufferRef rb;
    if (!rb.buf || rb.size < (size_t)w * h * 4) { if (rb.buf) destroyBuffer(rb); rb = createBuffer((size_t)w * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, false); }
    VkBufferImageCopy c{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { (uint32_t)w, (uint32_t)h, 1 } };
    vkCmdCopyImageToBuffer(cb, src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &c);
    bufferBarrier(cb, rb.buf, rb.size, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT);
    // после submit и ожидания fence: копируем
    endFrame(0, cb, nullptr, nullptr, nullptr);
    VKFATAL(vkWaitForFences(device_, 1, &fences_[0], true, 1e9));
    memcpy(dst, rb.mapped, (size_t)w * h * 4);
    // NOTE: fence остаётся сигнальным — beginFrame не сбрасывает
}

// ---------------------------------------------------------------- барьеры
void VkContext::imageBarrier(VkCommandBuffer cb, VkImage img, VkImageLayout oldL, VkImageLayout newL, VkAccessFlags2 srcA, VkAccessFlags2 dstA,
    VkPipelineStageFlags2 srcS, VkPipelineStageFlags2 dstS, VkImageAspectFlags aspect, int layers, int mips, int baseLevel) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = srcS; b.srcAccessMask = srcA; b.dstStageMask = dstS; b.dstAccessMask = dstA;
    b.oldLayout = oldL; b.newLayout = newL; b.image = img;
    b.subresourceRange = { aspect, (uint32_t)baseLevel, (uint32_t)mips, 0, (uint32_t)layers };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}
void VkContext::bufferBarrier(VkCommandBuffer cb, VkBuffer buf, size_t size, size_t offset, VkAccessFlags2 srcA, VkAccessFlags2 dstA, VkPipelineStageFlags2 srcS, VkPipelineStageFlags2 dstS) {
    VkBufferMemoryBarrier2 b{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
    b.srcStageMask = srcS; b.srcAccessMask = srcA; b.dstStageMask = dstS; b.dstAccessMask = dstA;
    b.buffer = buf; b.offset = offset; b.size = size;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.bufferMemoryBarrierCount = 1; d.pBufferMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}
void VkContext::memoryBarrierAll(VkCommandBuffer cb, VkAccessFlags2 srcA, VkAccessFlags2 dstA, VkPipelineStageFlags2 srcS, VkPipelineStageFlags2 dstS) {
    VkMemoryBarrier2 b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 }; b.srcStageMask = srcS; b.srcAccessMask = srcA; b.dstStageMask = dstS; b.dstAccessMask = dstA;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.memoryBarrierCount = 1; d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}

// ---------------------------------------------------------------- шейдеры и пайплайны
VkShaderModule VkContext::loadShader(const std::string& path) {
    std::string code = loadFile(appDir() + "/shaders/" + path + ".spv");
    if (code.empty()) code = loadFile(appDir() + "/" + path + ".spv");
    if (code.empty()) code = loadFile(path + ".spv");
    if (code.empty() || code.size() % 4) { LOGE("шейдер не читается: %s", path.c_str()); return VK_NULL_HANDLE; }
    VkShaderModuleCreateInfo ci{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    ci.codeSize = code.size(); ci.pCode = (const uint32_t*)code.data();
    VkShaderModule m; VKFATAL(vkCreateShaderModule(device_, &ci, nullptr, &m)); return m;
}

VkPipeline VkContext::graphicsPipeline(const std::string& vsPath, const std::string& fsPath, const VkFormat* colorFormats, int colorCount, VkFormat depthFormat,
    VkCullModeFlags cull, bool depthTest, bool depthWrite, VkPrimitiveTopology topo, bool blend, int samples) {
    VkShaderModule vs = loadShader(vsPath), fs = loadShader(fsPath);
    if (!vs || !fs) return VK_NULL_HANDLE;
    VkPipelineShaderStageCreateInfo st[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" } };
    VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO }; ia.topology = topo;
    VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO }; vp.viewportCount = 1; vp.scissorCount = 1;
    VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO }; ds.dynamicStateCount = 2; ds.pDynamicStates = dyn;
    VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = cull; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = samples == 4 ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo dp{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    dp.depthTestEnable = depthTest; dp.depthWriteEnable = depthWrite; dp.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;  // обратная глубина
    dp.maxDepthBounds = 0;
    VkPipelineColorBlendAttachmentState att{};
    att.colorWriteMask = 0xF; att.blendEnable = blend; att.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    att.colorBlendOp = VK_BLEND_OP_ADD; att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO }; cb.attachmentCount = 1; cb.pAttachments = &att;
    VkGraphicsPipelineCreateInfo pi{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    pi.stageCount = 2; pi.pStages = st; pi.pVertexInputState = &vi; pi.pInputAssemblyState = &ia; pi.pViewportState = &vp;
    pi.pDynamicState = &ds; pi.pRasterizationState = &rs; pi.pMultisampleState = &ms; pi.pDepthStencilState = &dp; pi.pColorBlendState = &cb;
    pi.layout = commonLayout_;
    std::vector<VkFormat> fmts(colorFormats, colorFormats + colorCount);
    VkPipelineRenderingCreateInfo ri{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    ri.colorAttachmentCount = (uint32_t)fmts.size(); ri.pColorAttachmentFormats = fmts.data(); ri.depthAttachmentFormat = depthFormat;
    pi.pNext = &ri;
    VkPipeline p = VK_NULL_HANDLE;
    VkResult gr = vkCreateGraphicsPipelines(device_, cache_, 1, &pi, nullptr, &p);
    if (gr != VK_SUCCESS) { LOGE("graphicsPipeline %s / %s не создан: %d", vsPath.c_str(), fsPath.c_str(), (int)gr); }
    if (gr != VK_SUCCESS) return VK_NULL_HANDLE;
    vkDestroyShaderModule(device_, vs, nullptr); vkDestroyShaderModule(device_, fs, nullptr);
    return p;
}

VkPipeline VkContext::computePipeline(const std::string& csPath) {
    VkShaderModule cs = loadShader(csPath);
    if (!cs) return VK_NULL_HANDLE;
    VkComputePipelineCreateInfo pi{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    VkPipelineShaderStageCreateInfo st{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
    pi.stage = st; pi.layout = commonLayout_;
    VkPipeline p = VK_NULL_HANDLE;
    VkResult cr = vkCreateComputePipelines(device_, cache_, 1, &pi, nullptr, &p);
    if (cr != VK_SUCCESS) LOGE("computePipeline %s не создан: %d", csPath.c_str(), (int)cr);
    if (cr != VK_SUCCESS) return VK_NULL_HANDLE;
    vkDestroyShaderModule(device_, cs, nullptr);
    return p;
}

void VkContext::savePipelineCache(const std::string& path) {
    size_t sz = 0; vkGetPipelineCacheData(device_, cache_, &sz, nullptr);
    std::vector<uint8_t> d(sz); if (sz && vkGetPipelineCacheData(device_, cache_, &sz, d.data()) == VK_SUCCESS) saveFile(path, d.data(), sz);
}

// ---------------------------------------------------------------- дескрипторы
static const uint32_t B_FRAME0 = 0;    // frame data (камера и прочее)
static const uint32_t B_SSBOS = 1;     // массив SSBO
static const uint32_t B_STORE0 = 2;    // массив storage images
static const uint32_t B_SAMPLE0 = 3;   // массив sampled images (тени, cubemap и др.)
static const uint32_t B_INPUT0 = 4;    // массив input attachment-подобных sampled depth

void VkContext::createDescriptorLayouts() {
    // set0: bindless-текстуры (updateAfterBind, partial bound)
    VkDescriptorBindingFlags flags = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;
    VkDescriptorSetLayoutBindingFlagsCreateInfo bf{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO };
    bf.bindingCount = 1; bf.pBindingFlags = &flags;
    // отдельные image+sampler: надёжнее для программных растеризаторов и современных GPU
    VkDescriptorSetLayoutBinding b0{ 0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAX_BINDLESS, VK_SHADER_STAGE_ALL, nullptr };
    VkDescriptorSetLayoutBinding b1{ 1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr };
    VkDescriptorSetLayoutBinding bb[2] = { b0, b1 };
    VkDescriptorBindingFlags bflags[2] = { flags, 0 };
    bf.bindingCount = 2; bf.pBindingFlags = bflags;
    VkDescriptorSetLayoutCreateInfo l0{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    l0.pNext = &bf; l0.bindingCount = 2; l0.pBindings = bb;
    l0.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    VKFATAL(vkCreateDescriptorSetLayout(device_, &l0, nullptr, &set0Layout_));
    // set1: uniforms + массивы SSBO/изображений (все биндинги из common.glsl)
    VkDescriptorSetLayoutBinding b[15] = {};
    b[0] = { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr };
    b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 32, VK_SHADER_STAGE_ALL, nullptr };
    b[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 16, VK_SHADER_STAGE_ALL, nullptr };
    b[3] = { 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8, VK_SHADER_STAGE_ALL, nullptr };
    b[4] = { 5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr };   // irradiance sampler3D
    b[5] = { 6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr };   // env samplerCube
    b[6] = { 7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr };   // brdf
    b[7] = { 8, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr };   // shadow sampler2DArrayShadow
    b[8] = { 9, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 8, VK_SHADER_STAGE_ALL, nullptr };            // rgba8
    b[9] = { 10, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4, VK_SHADER_STAGE_ALL, nullptr };           // r8
    b[10] = { 11, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4, VK_SHADER_STAGE_ALL, nullptr };          // r32f
    b[11] = { 12, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr }; // volTex sampler3D
    b[12] = { 13, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_ALL, nullptr };          // volImg image3D
    b[13] = { 14, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr }; // voxel sampler3D
    b[14] = { 15, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_ALL, nullptr };          // cubeImg
    VkDescriptorSetLayoutCreateInfo l1{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    l1.bindingCount = 15; l1.pBindings = b;
    VKFATAL(vkCreateDescriptorSetLayout(device_, &l1, nullptr, &set1Layout_));
    // layouts
    VkDescriptorSetLayout sets[2] = { set0Layout_, set1Layout_ };
    VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pl.setLayoutCount = 2; pl.pSetLayouts = sets;
    VkPushConstantRange pc{ VK_SHADER_STAGE_ALL, 0, 128 };
    pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pc;
    VKFATAL(vkCreatePipelineLayout(device_, &pl, nullptr, &commonLayout_));
    // пул
    VkDescriptorPoolSize ps[6] = { {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAX_BINDLESS + 64}, {VK_DESCRIPTOR_TYPE_SAMPLER, 8}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 160}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 128}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16} };
    VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dp.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    dp.maxSets = 16; dp.poolSizeCount = 5; dp.pPoolSizes = ps;
    VKFATAL(vkCreateDescriptorPool(device_, &dp, nullptr, &descPool_));
    // set0 + наборы кадров
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; ai.descriptorPool = descPool_; ai.descriptorSetCount = 2; ai.pSetLayouts = sets;
    std::vector<VkDescriptorSet> out(6);
    // фреймы: 5 аллокаций одним вызовом нельзя с разными layout? можно — pSetLayouts массив
    std::vector<VkDescriptorSetLayout> lay5 = { set0Layout_, set1Layout_, set1Layout_, set1Layout_, set1Layout_, set1Layout_ };
    ai.descriptorSetCount = 6; ai.pSetLayouts = lay5.data();
    VKFATAL(vkAllocateDescriptorSets(device_, &ai, out.data()));
    set0_ = out[0];
    frameSets_.assign(out.begin() + 1, out.end());
    // сэмплеры
    VkSamplerCreateInfo sc{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sc.magFilter = sc.minFilter = VK_FILTER_LINEAR; sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sc.anisotropyEnable = true; sc.maxAnisotropy = 8; sc.maxLod = 1000;
    VKFATAL(vkCreateSampler(device_, &sc, nullptr, &texSampler_));
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sc.compareEnable = true; sc.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; sc.anisotropyEnable = false;
    sc.maxLod = 8;
    VKFATAL(vkCreateSampler(device_, &sc, nullptr, &shadowSampler_));
}
uint32_t VkContext::addTextureSampler(VkImageView view, VkSampler sampler) {
    uint32_t idx = texCount_ == 0 ? 0 : texCount_++;
    VkDescriptorImageInfo di{ VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = set0_; w.dstBinding = 0; w.dstArrayElement = idx; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; w.pImageInfo = &di;
    vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
    return idx;
}
uint32_t VkContext::addTexture(VkImageView view) { return addTextureSampler(view, texSampler_); }
// заполнить весь bindless-массив dummy-текстурой: обход частичной привязки в lavapipe
void VkContext::prefillBindless(VkImageView dummy) {
    std::vector<VkDescriptorImageInfo> di(MAX_BINDLESS, { VK_NULL_HANDLE, dummy, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL });
    std::vector<VkWriteDescriptorSet> w(MAX_BINDLESS);
    for (uint32_t i = 0; i < MAX_BINDLESS; i++) {
        w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w[i].dstSet = set0_; w[i].dstBinding = 0; w[i].dstArrayElement = i;
        w[i].descriptorCount = 1; w[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        w[i].pImageInfo = &di[i];
    }
    vkUpdateDescriptorSets(device_, MAX_BINDLESS, w.data(), 0, nullptr);
    VkDescriptorImageInfo si{ texSampler_, dummy, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet ws{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    ws.dstSet = set0_; ws.dstBinding = 1; ws.dstArrayElement = 0;
    ws.descriptorCount = 1; ws.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER; ws.pImageInfo = &si;
    vkUpdateDescriptorSets(device_, 1, &ws, 0, nullptr);
    texCount_ = 1;   // slot 0 занят dummy
}
void VkContext::updateFrameSet(int frame, const FrameBindings& fb) {
    std::vector<VkWriteDescriptorSet> w;
    auto addBuf = [&](uint32_t binding, uint32_t elem, VkDescriptorType t, const VkDescriptorBufferInfo& bi) {
        VkWriteDescriptorSet wr{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wr.dstSet = frameSets_[frame]; wr.dstBinding = binding; wr.dstArrayElement = elem;
        wr.descriptorCount = 1; wr.descriptorType = t; wr.pBufferInfo = &bi; w.push_back(wr);
    };
    auto addImg = [&](uint32_t binding, uint32_t elem, VkDescriptorType t, const VkDescriptorImageInfo& ii) {
        VkWriteDescriptorSet wr{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wr.dstSet = frameSets_[frame]; wr.dstBinding = binding; wr.dstArrayElement = elem;
        wr.descriptorCount = 1; wr.descriptorType = t; wr.pImageInfo = &ii; w.push_back(wr);
    };
    addBuf(0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, fb.frameUbo);
    for (size_t i = 0; i < fb.ssbos.size() && i < 32; i++) addBuf(1, (uint32_t)i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, fb.ssbos[i]);
    for (size_t i = 0; i < fb.imgF.size() && i < 16; i++) addImg(2, (uint32_t)i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, fb.imgF[i]);
    for (size_t i = 0; i < fb.sampled.size() && i < 8; i++) addImg(3, (uint32_t)i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, fb.sampled[i]);
    addImg(5, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, fb.irrTex);
    addImg(6, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, fb.envTex);
    addImg(7, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, fb.brdfTex);
    addImg(8, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, fb.shadowTex);
    for (size_t i = 0; i < fb.imgU8.size() && i < 8; i++) addImg(9, (uint32_t)i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, fb.imgU8[i]);
    for (size_t i = 0; i < fb.imgR8.size() && i < 4; i++) addImg(10, (uint32_t)i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, fb.imgR8[i]);
    for (size_t i = 0; i < fb.imgR32F.size() && i < 4; i++) addImg(11, (uint32_t)i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, fb.imgR32F[i]);
    addImg(12, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, fb.volTex);
    addImg(13, 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, fb.volImg);
    addImg(14, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, fb.voxelTex);
    addImg(15, 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, fb.cubeImg);
    vkUpdateDescriptorSets(device_, (uint32_t)w.size(), w.data(), 0, nullptr);
}


// ---------------------------------------------------------------- swapchain
void VkContext::createSwapchain(int w, int h) {
    VkSurfaceCapabilitiesKHR cap{}; vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys_, surface_, &cap);
    w = std::min(w, (int)cap.currentExtent.width); h = std::min(h, (int)cap.currentExtent.height);
    if (w == 0 || h == 0) return;
    sw_ = w; sh_ = h;
    uint32_t fn = 0; vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &fn, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fn); if (fn) vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &fn, fmts.data());
    VkSurfaceFormatKHR fmt = fmts[0];
    for (auto& f : fmts) { if (f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) { fmt = f; break; } }
    swapFmt_ = fmt.format;
    uint32_t pm = 0; vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &pm, nullptr);
    std::vector<VkPresentModeKHR> modes(pm); if (pm) vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &pm, modes.data());
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    for (auto m : modes) if (m == VK_PRESENT_MODE_MAILBOX_KHR) mode = m;
    if (swap_ != VK_NULL_HANDLE) { vkDestroySwapchainKHR(device_, swap_, nullptr); swapImages_.clear(); }
    VkSwapchainCreateInfoKHR ci{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = surface_; ci.minImageCount = std::max(3u, cap.minImageCount); ci.imageFormat = fmt.format; ci.imageColorSpace = fmt.colorSpace;
    ci.imageExtent = { (uint32_t)w, (uint32_t)h }; ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.preTransform = cap.currentTransform; ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    ci.presentMode = mode; ci.clipped = true;
    VKFATAL(vkCreateSwapchainKHR(device_, &ci, nullptr, &swap_));
    uint32_t n = 0; vkGetSwapchainImagesKHR(device_, swap_, &n, nullptr);
    std::vector<VkImage> imgs(n); vkGetSwapchainImagesKHR(device_, swap_, &n, imgs.data());
    swapImages_.resize(n);
    for (uint32_t i = 0; i < n; i++) {
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = imgs[i]; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt.format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        swapImages_[i].image = imgs[i]; vkCreateImageView(device_, &vi, nullptr, &swapImages_[i].view);
        swapImages_[i].w = w; swapImages_[i].h = h; swapImages_[i].fmt = fmt.format;
    }
}
void VkContext::recreateSwapchain(int w, int h) { createSwapchain(w, h); }
static VkFence s_acqFence = VK_NULL_HANDLE;
uint32_t VkContext::acquireSwapSync(uint32_t* idxOut) {
    if (!s_acqFence) { VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; VKFATAL(vkCreateFence(device_, &fi, nullptr, &s_acqFence)); }
    VKFATAL(vkResetFences(device_, 1, &s_acqFence));
    uint32_t idx = 0;
    VkResult r = vkAcquireNextImageKHR(device_, swap_, 1e9, VK_NULL_HANDLE, s_acqFence, &idx);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return (uint32_t)-1;
    vkWaitForFences(device_, 1, &s_acqFence, true, 1e9);
    *idxOut = idx; return 0;
}
void VkContext::queuePresent(uint32_t idx) {
    VkPresentInfoKHR pi{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    pi.swapchainCount = 1; pi.pSwapchains = &swap_; pi.pImageIndices = &idx;
    vkQueuePresentKHR(queue_, &pi);
}
uint32_t VkContext::acquireSwap(VkSemaphore sig, uint32_t* idxOut) {
    uint32_t idx = 0;
    VkResult r = vkAcquireNextImageKHR(device_, swap_, 1e9, sig, VK_NULL_HANDLE, &idx);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return (uint32_t)-1;
    *idxOut = idx; return 0;
}

// ---------------------------------------------------------------- init/shutdown
void* g_mainHwnd = nullptr;

bool VkContext::init(const char* appName, void* hwnd, int w, int h, bool headless) {
    headless_ = headless; hwnd_ = hwnd ? hwnd : g_mainHwnd;
    LOGI("init: hwnd=%p headless=%d", hwnd_, (int)headless);
    if (!createInstance(appName, headless)) return false;
    if (!headless) {
        // surface нужен ДО pickDevice: без него не проверить поддержку презентации
#if defined(_WIN32)
        PFN_vkCreateWin32SurfaceEXT_t pCreateSurface = (PFN_vkCreateWin32SurfaceEXT_t)g_vkGetInstanceProcAddr(inst_, "vkCreateWin32SurfaceEXT");
        if (!pCreateSurface && g_vkLib) pCreateSurface = (PFN_vkCreateWin32SurfaceEXT_t)(void(*)(void))GetProcAddress((HMODULE)g_vkLib, "vkCreateWin32SurfaceEXT");
        if (!pCreateSurface) {
            std::string en;
            uint32_t ec = 0; vkEnumerateInstanceExtensionProperties(nullptr, &ec, nullptr);
            std::vector<VkExtensionProperties> ev(ec); if (ec) vkEnumerateInstanceExtensionProperties(nullptr, &ec, ev.data());
            for (auto& e : ev) en += std::string(e.extensionName) + " ";
            LOGE("init: vkCreateWin32SurfaceEXT не загружен (instance extensions: %s)", en.c_str());
            return false;
        }
        VkWin32SurfaceCreateInfoKHR sc{ VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
        sc.hinstance = GetModuleHandleA(nullptr); sc.hwnd = (HWND)hwnd_;
        VkResult sr = pCreateSurface(inst_, &sc, nullptr, &surface_);
        if (sr != VK_SUCCESS || !surface_) { LOGE("init: surface не создан (%d)", (int)sr); return false; }
        LOGI("init: surface создан");
#endif
    }
    pickDevice();
    if (!phys_) return false;
    createDevice(headless);
    if (!device_) { LOGE("init: устройство не создано (см. ошибку выше)"); return false; }
    if (!headless) createSwapchain(w, h);
    else { headW_ = w; headH_ = h; }
    caps_.maxComputeWG = 65535;
    uint32_t noMask = getenv("BV_NO") ? (uint32_t)strtoul(getenv("BV_NO"), nullptr, 0) : 0;
    // кадровые ресурсы
    const int FRAMES = 3;
    for (int i = 0; i < FRAMES && !(noMask & 1); i++) {
        VkCommandPoolCreateInfo pc{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex = qfam_;
        VkCommandPool pool; VKFATAL(vkCreateCommandPool(device_, &pc, nullptr, &pool)); cmdPools_.push_back(pool);
        VkCommandBuffer cb; VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; ai.commandPool = pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
        VKFATAL(vkAllocateCommandBuffers(device_, &ai, &cb)); cmds_.push_back(cb);
        VkFence f; VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VKFATAL(vkCreateFence(device_, &fi, nullptr, &f)); fences_.push_back(f);
        VkSemaphore s; VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VKFATAL(vkCreateSemaphore(device_, &si, nullptr, &s)); acqSems_.push_back(s);
    }
    for (int i = 0; i < FRAMES; i++) { VkSemaphore s; VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; VKFATAL(vkCreateSemaphore(device_, &si, nullptr, &s)); doneSems_.push_back(s); }
    // стейджинг
    ring_.frames = FRAMES; ring_.capacity = 128ull << 20;
    if (!(noMask & 2)) ring_.buf = createBuffer(ring_.capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
    // пайплайн-кэш
    std::string cachedata;   // кэш с диска можно включить: пока начинаем чистым (надёжность)
    VkPipelineCacheCreateInfo pci{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    pci.initialDataSize = cachedata.size(); pci.pInitialData = cachedata.data();
    VKFATAL(vkCreatePipelineCache(device_, &pci, nullptr, &cache_));
    if (!(noMask & 4)) createDescriptorLayouts();
    LOGI("Vulkan готов: %s, headless=%d, BC=%d", gpuName_.c_str(), (int)headless_, (int)bcn_);
    return true;
}
void VkContext::shutdown() {
    if (!device_) return;
    vkDeviceWaitIdle(device_);
    savePipelineCache(appDir() + "/pipeline.cache");
    for (auto& im : swapImages_) if (im.view) vkDestroyImageView(device_, im.view, nullptr);
    if (swap_) vkDestroySwapchainKHR(device_, swap_, nullptr);
    if (surface_) vkDestroySurfaceKHR(inst_, surface_, nullptr);
    for (auto p : cmdPools_) vkDestroyCommandPool(device_, p, nullptr);
    for (auto f : fences_) vkDestroyFence(device_, f, nullptr);
    for (auto s : acqSems_) vkDestroySemaphore(device_, s, nullptr);
    for (auto s : doneSems_) vkDestroySemaphore(device_, s, nullptr);
    if (ring_.buf.buf) destroyBuffer(ring_.buf);
    if (cache_) vkDestroyPipelineCache(device_, cache_, nullptr);
    if (descPool_) vkDestroyDescriptorPool(device_, descPool_, nullptr);
    if (set0Layout_) vkDestroyDescriptorSetLayout(device_, set0Layout_, nullptr);
    if (set1Layout_) vkDestroyDescriptorSetLayout(device_, set1Layout_, nullptr);
    if (commonLayout_) vkDestroyPipelineLayout(device_, commonLayout_, nullptr);
    if (texSampler_) vkDestroySampler(device_, texSampler_, nullptr);
    if (shadowSampler_) vkDestroySampler(device_, shadowSampler_, nullptr);
    vkDestroyDevice(device_, nullptr);
    if (inst_) vkDestroyInstance(inst_, nullptr);
    device_ = VK_NULL_HANDLE; inst_ = VK_NULL_HANDLE;
}

}  // namespace bv
