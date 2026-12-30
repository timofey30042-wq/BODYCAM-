// BODYCAM ULTRA — низкоуровневый Vulkan-слой собственного движка.
// Динамическая загрузка, устройство, аллокатор памяти, буферы/изображения,
// пайплайны с vertex pulling, bindless-текстуры, кадры в полёте.
#pragma once
#include "core.h"
#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>
// указатели на Win32-surface функции (статические объявления из заголовка не используются)
typedef VkResult (VKAPI_PTR *PFN_vkCreateWin32SurfaceEXT_t)(VkInstance, const VkWin32SurfaceCreateInfoKHR*, const VkAllocationCallbacks*, VkSurfaceKHR*);
typedef VkBool32 (VKAPI_PTR *PFN_vkGetPhysicalDeviceWin32PresentationSupportKHR_t)(VkPhysicalDevice, uint32_t);
#else
#include <vulkan/vulkan.h>
#endif

namespace bv {

// глобальные указатели на функции Vulkan (загружаются в vk.cpp)
#define VKD_EXTERN(name) extern PFN_##name name;
VKD_EXTERN(vkDestroyDevice) VKD_EXTERN(vkGetDeviceQueue) VKD_EXTERN(vkCreateCommandPool) VKD_EXTERN(vkDestroyCommandPool) VKD_EXTERN(vkAllocateCommandBuffers) VKD_EXTERN(vkResetCommandPool)
VKD_EXTERN(vkBeginCommandBuffer) VKD_EXTERN(vkEndCommandBuffer) VKD_EXTERN(vkCreateFence) VKD_EXTERN(vkDestroyFence) VKD_EXTERN(vkResetFences) VKD_EXTERN(vkWaitForFences)
VKD_EXTERN(vkCreateSemaphore) VKD_EXTERN(vkDestroySemaphore) VKD_EXTERN(vkQueueSubmit2) VKD_EXTERN(vkQueueSubmit) VKD_EXTERN(vkQueuePresentKHR) VKD_EXTERN(vkAcquireNextImageKHR)
VKD_EXTERN(vkCreateBuffer) VKD_EXTERN(vkDestroyBuffer) VKD_EXTERN(vkAllocateMemory) VKD_EXTERN(vkFreeMemory) VKD_EXTERN(vkMapMemory) VKD_EXTERN(vkUnmapMemory) VKD_EXTERN(vkBindBufferMemory)
VKD_EXTERN(vkCreateImage) VKD_EXTERN(vkDestroyImage) VKD_EXTERN(vkBindImageMemory) VKD_EXTERN(vkCreateImageView) VKD_EXTERN(vkDestroyImageView)
VKD_EXTERN(vkCmdPipelineBarrier2) VKD_EXTERN(vkCmdPipelineBarrier) VKD_EXTERN(vkCmdBeginRendering) VKD_EXTERN(vkCmdEndRendering)
VKD_EXTERN(vkCreateShaderModule) VKD_EXTERN(vkDestroyShaderModule) VKD_EXTERN(vkCreateGraphicsPipelines) VKD_EXTERN(vkCreateComputePipelines) VKD_EXTERN(vkDestroyPipeline)
VKD_EXTERN(vkCreatePipelineLayout) VKD_EXTERN(vkDestroyPipelineLayout) VKD_EXTERN(vkCreatePipelineCache) VKD_EXTERN(vkDestroyPipelineCache) VKD_EXTERN(vkGetPipelineCacheData)
VKD_EXTERN(vkCreateDescriptorPool) VKD_EXTERN(vkDestroyDescriptorPool) VKD_EXTERN(vkCreateDescriptorSetLayout) VKD_EXTERN(vkDestroyDescriptorSetLayout)
VKD_EXTERN(vkAllocateDescriptorSets) VKD_EXTERN(vkUpdateDescriptorSets) VKD_EXTERN(vkCreateSampler) VKD_EXTERN(vkDestroySampler)
VKD_EXTERN(vkCmdBindPipeline) VKD_EXTERN(vkCmdBindDescriptorSets) VKD_EXTERN(vkCmdDispatch) VKD_EXTERN(vkCmdDraw) VKD_EXTERN(vkCmdDrawIndexed) VKD_EXTERN(vkCmdDrawIndexedIndirect)
VKD_EXTERN(vkCmdDrawIndexedIndirectCount) VKD_EXTERN(vkCmdSetViewport) VKD_EXTERN(vkCmdSetScissor) VKD_EXTERN(vkCmdClearColorImage) VKD_EXTERN(vkCmdFillBuffer) VKD_EXTERN(vkCmdCopyBuffer)
VKD_EXTERN(vkCmdCopyBufferToImage) VKD_EXTERN(vkCmdCopyImage) VKD_EXTERN(vkCmdBlitImage) VKD_EXTERN(vkCmdBindIndexBuffer) VKD_EXTERN(vkCmdPushConstants) VKD_EXTERN(vkCmdSetDepthBias)
VKD_EXTERN(vkGetBufferDeviceAddress) VKD_EXTERN(vkDeviceWaitIdle) VKD_EXTERN(vkFreeCommandBuffers)
VKD_EXTERN(vkGetImageMemoryRequirements) VKD_EXTERN(vkGetBufferMemoryRequirements) VKD_EXTERN(vkCmdCopyImageToBuffer)

#define VKCHECK(x) do { VkResult _r = (x); if (_r != VK_SUCCESS) { LOGE("Vulkan ошибка %d в %s:%d (%s)", (int)_r, __FILE__, __LINE__, #x); } } while (0)
#define VKFATAL(x) do { VkResult _r = (x); if (_r != VK_SUCCESS) { LOGE("Vulkan fatal %d в %s:%d (%s)", (int)_r, __FILE__, __LINE__, #x); abort(); } } while (0)

struct VkImageRef {
    VkImage image = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE;
    int w = 0, h = 0, layers = 1, mips = 1; VkFormat fmt = VK_FORMAT_UNDEFINED;
};

struct VkBufferRef {
    VkBuffer buf = VK_NULL_HANDLE; VkDeviceAddress addr = 0; VkDeviceMemory mem = VK_NULL_HANDLE;
    void* mapped = nullptr; size_t size = 0; bool deviceLocal = false;
};

// кольцевой хост-стейджинг для загрузок
struct UploadRing {
    VkBufferRef buf; size_t capacity = 0, head = 0; std::vector<VkFence> inflight; int frames = 3;
    void* alloc(size_t size, VkDeviceSize* offsetOut);
};

struct ShaderSet {
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE, cs = VK_NULL_HANDLE;
};

class VkContext {
public:
    bool init(const char* appName, void* hwnd, int w, int h, bool headless);
    void shutdown();
    VkDevice device() const { return device_; }
    VkPhysicalDevice physical() const { return phys_; }
    uint32_t queueFamily() const { return qfam_; }
    VkQueue queue() const { return queue_; }
    uint32_t apiVersion() const { return apiVer_; }
    int swapW() const { return sw_; }
    int swapH() const { return sh_; }
    bool headless() const { return headless_; }
    bool bcSupported() const { return bcn_; }
    const char* gpuName() const { return gpuName_.c_str(); }

    // --- память ---
    VkBufferRef createBuffer(size_t size, VkBufferUsageFlags usage, bool deviceLocal, const void* initial = nullptr);
    void destroyBuffer(VkBufferRef& b);
    VkImageRef createImage(int w, int h, int layers, int mips, VkFormat fmt, VkImageUsageFlags usage, bool cubemap = false, bool color = true);
    VkImageRef createImage3D(int w, int h, int d, VkFormat fmt, VkImageUsageFlags usage);   // настоящий 3D-текстурный образ
    void destroyImage(VkImageRef& im);
    size_t gpuUsed() const { return devUsed_; }
    size_t gpuTotal() const { return devTotal_; }

    // --- ресурсы кадра ---
    VkCommandPool cmdPool(int frame) const { return cmdPools_[frame]; }
    VkCommandBuffer beginFrame(int frame);      // сброс и начало cmd
    void endFrame(int frame, VkCommandBuffer cb, VkSemaphore* waitSem, VkSemaphore* sigSem, VkFence* fence);
    // хедлесс: чтение результата в память CPU
    void readbackImage(VkCommandBuffer cb, VkImageRef src, int w, int h, VkFormat fmt, void* dst);

    UploadRing& ring() { return ring_; }
    uint32_t findMemoryPub(uint32_t typeBits, VkMemoryPropertyFlags props) { return findMemory(typeBits, props); }
    VkFence fenceAt(int frame) const { return fences_[frame]; }
    void waitForFence(VkFence f) { VKFATAL(vkWaitForFences(device_, 1, &f, true, 1e10)); }
    void resetFence(VkFence f) { VKFATAL(vkResetFences(device_, 1, &f)); }
    VkImageView depthView() const { return depthViewPub_; }
    void setDepthView(VkImageView v) { depthViewPub_ = v; }
    VkFormat depthFormat() const { return VK_FORMAT_D32_SFLOAT; }

    // --- утилиты барьеров ---
    static void imageBarrier(VkCommandBuffer cb, VkImage img, VkImageLayout oldL, VkImageLayout newL, VkAccessFlags2 srcA, VkAccessFlags2 dstA,
        VkPipelineStageFlags2 srcS, VkPipelineStageFlags2 dstS, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT, int layers = 1, int mips = 1, int baseLevel = 0);
    static void bufferBarrier(VkCommandBuffer cb, VkBuffer buf, size_t size, size_t offset, VkAccessFlags2 srcA, VkAccessFlags2 dstA, VkPipelineStageFlags2 srcS, VkPipelineStageFlags2 dstS);
    static void memoryBarrierAll(VkCommandBuffer cb, VkAccessFlags2 srcA, VkAccessFlags2 dstA, VkPipelineStageFlags2 srcS, VkPipelineStageFlags2 dstS);

    // --- шейдеры и пайплайны ---
    VkShaderModule loadShader(const std::string& path);   // SPIR-V из файла
    // полный графический пайплайн (vertex pulling: top-of-pipe все данные из SSBO)
    VkPipeline graphicsPipeline(const std::string& vsPath, const std::string& fsPath, const VkFormat* colorFormats, int colorCount, VkFormat depthFormat,
        VkCullModeFlags cull, bool depthTest, bool depthWrite, VkPrimitiveTopology topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, bool blend = false, int samples = 1);
    VkPipeline computePipeline(const std::string& csPath);
    VkPipelineLayout commonLayout() const { return commonLayout_; }
    void savePipelineCache(const std::string& path);
    VkPipelineCache pipelineCache() const { return cache_; }

    // дескрипторы
    uint32_t addTexture(VkImageView view);               // возвращает индекс в bindless-массиве (текстурный сэмплер)
    uint32_t addTextureSampler(VkImageView view, VkSampler sampler);
    void prefillBindless(VkImageView dummy);
    VkDescriptorSet bindlessSet() const { return set0_; }
    VkDescriptorSet frameSet(int frame) const { return frameSets_[frame]; }
    // полный набор биндингов кадра (set1)
    struct FrameBindings {
        VkDescriptorBufferInfo frameUbo{};
        std::vector<VkDescriptorBufferInfo> ssbos;
        std::vector<VkDescriptorImageInfo> imgF, imgU8, imgR8, imgR32F;
        std::vector<VkDescriptorImageInfo> sampled;      // sampler2D combined
        VkDescriptorImageInfo volTex{}, volImg{}, voxelTex{}, cubeImg{}, irrTex{}, envTex{}, brdfTex{}, shadowTex{};
    };
    void updateFrameSet(int frame, const FrameBindings& b);
    VkSampler texSampler() const { return texSampler_; }
    VkSampler shadowSampler() const { return shadowSampler_; }

    // swapchain
    void recreateSwapchain(int w, int h);
    VkImageRef swapImage(uint32_t idx) const { return swapImages_[idx]; }
    uint32_t swapCount() const { return (uint32_t)swapImages_.size(); }
    uint32_t acquireSwap(VkSemaphore sig, uint32_t* idxOut);
    uint32_t acquireSwapSync(uint32_t* idxOut);   // синхронный вариант через fence
    void queuePresent(uint32_t idx);

    // хедлесс-вывод
    void setHeadlessTarget(int w, int h, VkFormat fmt) { headW_ = w; headH_ = h; headFmt_ = fmt; }
    int headW() const { return headW_; } int headH() const { return headH_; }
    VkFormat headFormat() const { return headFmt_; }

    struct Caps { bool bcn = false; bool sync2 = false; bool dynRender = false; bool descIndexing = false; bool bufAddr = false; uint32_t maxTexBindless = 0; uint32_t maxComputeWG = 0; };
    const Caps& caps() const { return caps_; }

private:
    bool createInstance(const char* appName, bool headless);
    void pickDevice();
    void createDevice(bool headless);
    void createSwapchain(int w, int h);
    uint32_t findMemory(uint32_t typeBits, VkMemoryPropertyFlags props);
    VkInstance inst_ = VK_NULL_HANDLE; VkPhysicalDevice phys_ = VK_NULL_HANDLE; VkDevice device_ = VK_NULL_HANDLE;
    uint32_t qfam_ = 0; VkQueue queue_ = VK_NULL_HANDLE; uint32_t apiVer_ = 0;
    VkDebugUtilsMessengerEXT dbg_ = VK_NULL_HANDLE;
    std::string gpuName_ = "?";
    bool headless_ = false; bool bcn_ = false;
    Caps caps_;
    // память
    VkPhysicalDeviceMemoryProperties memProps_{};
    size_t devUsed_ = 0, devTotal_ = 0;
    // swapchain
    VkSwapchainKHR swap_ = VK_NULL_HANDLE; int sw_ = 0, sh_ = 0; VkFormat swapFmt_ = VK_FORMAT_B8G8R8A8_SRGB;
    std::vector<VkImageRef> swapImages_;
    void* hwnd_ = nullptr; VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    int headW_ = 0, headH_ = 0; VkFormat headFmt_ = VK_FORMAT_R8G8B8A8_UNORM;
    // кадры
    std::vector<VkCommandPool> cmdPools_; std::vector<VkCommandBuffer> cmds_;
    std::vector<VkSemaphore> acqSems_, doneSems_; std::vector<VkFence> fences_;
    UploadRing ring_;
    // пайплайны
    VkPipelineCache cache_ = VK_NULL_HANDLE; VkPipelineLayout commonLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descPool_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set0Layout_ = VK_NULL_HANDLE, set1Layout_ = VK_NULL_HANDLE;
    VkDescriptorSet set0_ = VK_NULL_HANDLE; std::vector<VkDescriptorSet> frameSets_;
    VkImageView depthViewPub_ = VK_NULL_HANDLE;
    uint32_t texCount_ = 0; VkSampler texSampler_ = VK_NULL_HANDLE, shadowSampler_ = VK_NULL_HANDLE;
    static const uint32_t MAX_BINDLESS = 2048;
    void createDescriptorLayouts();
};

extern VkContext g_vk;
extern void* g_mainHwnd;   // HWND главного окна (ставится платформенным слоем до init)

}  // namespace bv
