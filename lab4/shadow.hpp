#pragma once

#include <vulkan/vulkan_core.h>

struct VmaAllocation_T;

namespace application {

constexpr VkImageLayout shadowReadLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

struct ShadowMap {
    VkFormat format{};
    VkImage image{};
    VmaAllocation_T* memory{};
    VkImageView view{};
    VkSampler sampler{};
    VkPipeline pipeline{};
};

void createShadowMap(ShadowMap& map);
void drawShadowMap(VkCommandBuffer command, const ShadowMap& map, uint32_t indexCount, float bias);
void destroyShadowMap(const ShadowMap& map);

} // namespace application
