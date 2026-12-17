#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vulkan/vulkan_core.h>

struct GLFWwindow;
struct VmaAllocation_T;
struct VmaAllocator_T;

namespace graphics::internal {

// Ресурсы, нужные приложению для рисования.
struct Context {
    VkDevice device{};
    VkPhysicalDevice physical_device{};
    VkExtent2D swapchain_extent{};
    VkRenderPass render_pass{};
    VmaAllocator_T* allocator{};
    VkQueue graphics_queue{};
    VkCommandPool command_pool{};
};

struct FrameData {
    VkFramebuffer framebuffer{};
    VkCommandBuffer command_buffer{};
};

struct Buffer {
    VkBuffer handle{};
    VmaAllocation_T* memory{};
};

extern Context context;

void check(VkResult result, const char* action);
Buffer makeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
void upload(const void* data, std::size_t size,
            const std::function<void(VkCommandBuffer, VkBuffer)>& recordCopy);

VkPipeline makeScenePipeline(const char* shaderDir, VkPipelineLayout layout, uint32_t vertexSize,
    std::span<const VkVertexInputAttributeDescription> attributes, VkFormat shadowFormat = VK_FORMAT_UNDEFINED);
VkCommandBuffer beginFrame(const FrameData& frame);
void beginScene(const FrameData& frame, uint32_t left);
void endScene(VkCommandBuffer command);

bool initialize(GLFWwindow* window, bool dynamicRendering = false);
void shutdown();
FrameData prepare(uint32_t width, uint32_t height);
void submitAndPresent();

} // graphics::internal
