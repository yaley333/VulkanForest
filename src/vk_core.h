#pragma once
#include <vulkan/vulkan.h>
#include <vma/vk_mem_alloc.h>
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#define VK_CHECK(x)                                                                      \
    do {                                                                                 \
        VkResult r_ = (x);                                                               \
        if (r_ != VK_SUCCESS) {                                                          \
            std::fprintf(stderr, "Vulkan error %d at %s:%d\n", (int)r_, __FILE__, __LINE__); \
            std::abort();                                                                \
        }                                                                                \
    } while (0)

struct Buffer {
    VkBuffer buf = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

struct Image {
    VkImage img = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    std::vector<VkImageView> layerViews;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    uint32_t w = 0, h = 0, layers = 1, mips = 1;
};

class VkCore {
public:
    SDL_Window* window = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties props{};
    VkDevice device = VK_NULL_HANDLE;
    uint32_t qfam = 0;
    VkQueue queue = VK_NULL_HANDLE;
    VmaAllocator vma = nullptr;
    bool hasDepthClamp = false;
    bool hasAniso = false;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D swapExtent{};
    std::vector<VkImage> swapImages;
    std::vector<VkImageView> swapViews;

    VkCommandPool uploadPool = VK_NULL_HANDLE;
    VkFence uploadFence = VK_NULL_HANDLE;

    void init(SDL_Window* win, bool validation);
    void createSwapchain(uint32_t w, uint32_t h, bool vsync);
    void destroySwapchain();
    void shutdown();

    Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
    Buffer createDeviceBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage);
    void destroyBuffer(Buffer& b);
    void flush(Buffer& b) { vmaFlushAllocation(vma, b.alloc, 0, VK_WHOLE_SIZE); }

    Image createImage(uint32_t w, uint32_t h, uint32_t layers, uint32_t mips, VkFormat fmt, VkImageUsageFlags usage,
                      VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT, bool arrayView = false, bool perLayerViews = false);
    void destroyImage(Image& im);
    // data: mip-major, each mip contains all layers tightly packed
    void uploadImage(Image& im, const void* data, size_t size, uint32_t bytesPerPixel);

    void immediate(const std::function<void(VkCommandBuffer)>& fn);
    VkShaderModule loadShader(const std::string& path);
};

void imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to);

struct BarrierBatch {
    std::vector<VkImageMemoryBarrier2> b;
    void add(VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to);
    void flush(VkCommandBuffer cmd);
};
