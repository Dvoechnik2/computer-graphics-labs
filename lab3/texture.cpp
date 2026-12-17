// ЛР №3. Загрузка фотографии и создание текстуры Vulkan.
#include "graphics_internal.hpp"
#include "texture.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <vk_mem_alloc.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#include <stb_image.h>

namespace application {
using graphics::internal::check;
using graphics::internal::context;
using graphics::internal::upload;

void loadTexture(Texture& texture, const char* filename) {
    // Читаем JPEG с диска. stb_image выдаёт четыре байта RGBA на пиксель.
    int width, height;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load(filename, &width, &height, nullptr, STBI_rgb_alpha), stbi_image_free);
    if (!pixels) throw std::runtime_error(std::string("Cannot load texture: ") + filename);
    const VkExtent3D extent{uint32_t(width), uint32_t(height), 1};
    // Создаём текстуру в формате sRGB, чтобы шейдер получал линейный цвет.
    const VkFormat format = VK_FORMAT_R8G8B8A8_SRGB;
    const VkImageCreateInfo image{.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType=VK_IMAGE_TYPE_2D,
        .format=format, .extent=extent, .mipLevels=1, .arrayLayers=1, .samples=VK_SAMPLE_COUNT_1_BIT,
        .usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
    const VmaAllocationCreateInfo allocation{.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
        .requiredFlags=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT};
    check(vmaCreateImage(context.allocator, &image, &allocation, &texture.image, &texture.memory, nullptr), "Create texture");

    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    // Передаём пиксели через временный staging-буфер.
    upload(pixels.get(), size_t(width) * height * 4, [&](VkCommandBuffer command, VkBuffer staging) {
        // Переводим пустое изображение в раскладку для записи.
        VkImageMemoryBarrier barrier{.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT, .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
            .image=texture.image, .subresourceRange=range};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &barrier);
        const VkBufferImageCopy copy{.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent=extent};
        vkCmdCopyBufferToImage(command, staging, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        // После копирования переводим текстуру в раскладку для чтения в шейдере.
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &barrier);
    });

    // Создаём view на весь цветовой слой. Его передадим в дескриптор.
    const VkImageViewCreateInfo view{.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image=texture.image,
        .viewType=VK_IMAGE_VIEW_TYPE_2D, .format=format, .subresourceRange=range};
    check(vkCreateImageView(context.device, &view, nullptr, &texture.view), "Create texture view");
    // Смешиваем соседние тексели. За пределами фото берём цвет края.
    const VkSamplerCreateInfo sampling{.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter=VK_FILTER_LINEAR, .minFilter=VK_FILTER_LINEAR,
        .addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
    check(vkCreateSampler(context.device, &sampling, nullptr, &texture.sampler), "Create sampler");
}

void destroyTexture(const Texture& texture) {
    // Удаляем сэмплер и view, затем изображение вместе с памятью.
    vkDestroySampler(context.device, texture.sampler, nullptr);
    vkDestroyImageView(context.device, texture.view, nullptr);
    if (texture.image) vmaDestroyImage(context.allocator, texture.image, texture.memory);
}

} // namespace application
