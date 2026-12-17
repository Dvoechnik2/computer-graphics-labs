// ЛР №4. Создаём карту теней и рисуем в неё глубину со стороны света.
#include "shadow.hpp"
#include "graphics_internal.hpp"

#include <stdexcept>
#include <vk_mem_alloc.h>

namespace application {
namespace {
using graphics::internal::check;
using graphics::internal::context;

constexpr uint32_t mapSize = 1024;
const VkImageSubresourceRange depthRange{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};

VkFormat chooseShadowFormat() {
    // Ищем формат, который можно использовать и для записи, и для сравнения глубины.
    constexpr auto features = VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT |
        VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_DEPTH_COMPARISON_BIT;
    for (const auto format : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM}) {
        VkFormatProperties3 extended{.sType=VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
        VkFormatProperties2 properties{.sType=VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, .pNext=&extended};
        vkGetPhysicalDeviceFormatProperties2(context.physical_device, format, &properties);
        if ((extended.optimalTilingFeatures & features) == features) return format;
    }
    throw std::runtime_error("No depth format for shadow map");
}
} // namespace

void createShadowMap(ShadowMap& map) {
    map.format = chooseShadowFormat();
    // Используем одну текстуру глубины размером 1024 × 1024.
    const VkImageCreateInfo image{.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType=VK_IMAGE_TYPE_2D,
        .format=map.format, .extent={mapSize, mapSize, 1}, .mipLevels=1, .arrayLayers=1,
        .samples=VK_SAMPLE_COUNT_1_BIT, .usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
    const VmaAllocationCreateInfo memory{.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE};
    check(vmaCreateImage(context.allocator, &image, &memory, &map.image, &map.memory, nullptr), "Create shadow map");
    const VkImageViewCreateInfo view{.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image=map.image,
        .viewType=VK_IMAGE_VIEW_TYPE_2D, .format=map.format, .subresourceRange=depthRange};
    check(vkCreateImageView(context.device, &view, nullptr, &map.view), "Create shadow view");

    // Сэмплер сравнивает глубину фрагмента с ближайшей глубиной, записанной от света.
    const VkSamplerCreateInfo sampler{.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter=VK_FILTER_NEAREST, .minFilter=VK_FILTER_NEAREST,
        .addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
        .addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
        .addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .compareEnable=VK_TRUE, .compareOp=VK_COMPARE_OP_LESS, .borderColor=VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE};
    check(vkCreateSampler(context.device, &sampler, nullptr, &map.sampler), "Create shadow sampler");
}

void drawShadowMap(VkCommandBuffer command, const ShadowMap& map, uint32_t indexCount, float bias) {
    constexpr VkPipelineStageFlags depthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;

    // Очищаем карту каждый кадр. Старое содержимое можно отбросить.
    VkImageMemoryBarrier barrier{.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED, .newLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .image=map.image, .subresourceRange=depthRange};
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, depthStages,
        0, 0, nullptr, 0, nullptr, 1, &barrier);

    // Передаём карту напрямую в Dynamic Rendering и сохраняем глубину после прохода.
    const VkRenderingAttachmentInfo depth{.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView=map.view, .imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp=VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue={.depthStencil={1.0f, 0}}};
    const VkRenderingInfo pass{.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea={{0, 0}, {mapSize, mapSize}}, .layerCount=1, .pDepthAttachment=&depth};
    vkCmdBeginRendering(command, &pass);
    const VkViewport viewport{0, 0, float(mapSize), float(mapSize), 0, 1};
    vkCmdSetViewport(command, 0, 1, &viewport);
    vkCmdSetScissor(command, 0, 1, &pass.renderArea);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, map.pipeline);
    // Немного увеличиваем записываемую глубину, чтобы поверхность не затеняла саму себя.
    vkCmdSetDepthBias(command, bias, 0.0f, bias);
    vkCmdDrawIndexed(command, indexCount, 1, 0, 0, 0);
    vkCmdEndRendering(command);

    // Ждём окончания записи глубины и открываем карту фрагментному шейдеру.
    barrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier.newLayout = shadowReadLayout;
    vkCmdPipelineBarrier(command, depthStages, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void destroyShadowMap(const ShadowMap& map) {
    vkDestroyPipeline(context.device, map.pipeline, nullptr);
    vkDestroySampler(context.device, map.sampler, nullptr);
    vkDestroyImageView(context.device, map.view, nullptr);
    if (map.image) vmaDestroyImage(context.allocator, map.image, map.memory);
}

} // namespace application
