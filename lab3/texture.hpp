#pragma once

#include <vulkan/vulkan_core.h>

struct VmaAllocation_T;

namespace application {

// Изображение, память и объекты для чтения фото в шейдере.
struct Texture {
    VkImage image{};
    VmaAllocation_T* memory{};
    VkImageView view{};
    VkSampler sampler{};
};

void loadTexture(Texture& texture, const char* filename);
void destroyTexture(const Texture& texture);

} // namespace application
