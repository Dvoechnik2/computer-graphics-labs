#pragma once

#include "graphics_internal.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

namespace application::scene {

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
};

constexpr uint32_t octahedronVertexCount = 8 * 3;

inline std::array<Vertex, octahedronVertexCount> makeOctahedron() {
    // Задаём шесть точек на осях и собираем из них восемь граней.
    const glm::vec3 points[] = {{1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}};
    const uint16_t faces[] = {2,4,0, 2,1,4, 2,5,1, 2,0,5, 3,0,4, 3,4,1, 3,1,5, 3,5,0};
    std::array<Vertex, octahedronVertexCount> vertices{};
    for (uint32_t i = 0; i < vertices.size(); i += 3) {
        const auto a = points[faces[i]];
        const auto b = points[faces[i + 1]];
        const auto c = points[faces[i + 2]];
        // Векторное произведение рёбер даёт внешнюю нормаль.
        const auto normal = glm::normalize(glm::cross(b - a, c - a));
        // Записываем одну нормаль на три вершины, чтобы освещение менялось резко на рёбрах.
        vertices[i] = {a, normal};
        vertices[i + 1] = {b, normal};
        vertices[i + 2] = {c, normal};
    }
    return vertices;
}

inline glm::vec2 textureUv(uint32_t vertex) {
    // Повторяем фото на каждой грани. Порядок UV держит лицо вертикально сверху и снизу.
    const glm::vec2 upper[] = {{0.40f,-0.30f}, {0.03f,0.84f}, {0.77f,0.84f}};
    const glm::vec2 lower[] = {{0.40f,1.10f}, {0.77f,-0.04f}, {0.03f,-0.04f}};
    const auto& uv = vertex < octahedronVertexCount / 2 ? upper : lower;
    return uv[vertex % 3];
}

inline void uploadIndexedGeometry(graphics::internal::Buffer& geometry, const void* data, std::size_t bytes) {
    using namespace graphics::internal;
    // В одном GPU-буфере храним вершины и индексы. Заполняем его через staging.
    geometry = makeBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT |
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, false);
    upload(data, bytes, [&](VkCommandBuffer command, VkBuffer staging) {
        const VkBufferCopy copy{.size=bytes};
        vkCmdCopyBuffer(command, staging, geometry.handle, 1, &copy);
        // Разрешаем чтение вершин и индексов после записи.
        const VkBufferMemoryBarrier barrier{.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
            .srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT,
            .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
            .buffer=geometry.handle, .size=VK_WHOLE_SIZE};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
            0, 0, nullptr, 1, &barrier, 0, nullptr);
    });
}

struct Descriptors {
    VkDescriptorSetLayout setLayout{};
    VkDescriptorPool pool{};
    VkDescriptorSet set{};
    VkPipelineLayout pipelineLayout{};
};

inline void allocateDescriptors(Descriptors& descriptors, std::span<const VkDescriptorSetLayoutBinding> bindings,
    std::span<const VkDescriptorPoolSize> sizes) {
    using namespace graphics::internal;
    // Готовим схему привязок и выделяем один набор на сцену.
    const VkDescriptorSetLayoutCreateInfo layout{.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount=uint32_t(bindings.size()), .pBindings=bindings.data()};
    check(vkCreateDescriptorSetLayout(context.device, &layout, nullptr, &descriptors.setLayout), "Create descriptor layout");
    const VkDescriptorPoolCreateInfo pool{.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets=1,
        .poolSizeCount=uint32_t(sizes.size()), .pPoolSizes=sizes.data()};
    check(vkCreateDescriptorPool(context.device, &pool, nullptr, &descriptors.pool), "Create descriptor pool");
    const VkDescriptorSetAllocateInfo allocate{.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool=descriptors.pool, .descriptorSetCount=1, .pSetLayouts=&descriptors.setLayout};
    check(vkAllocateDescriptorSets(context.device, &allocate, &descriptors.set), "Allocate descriptor set");
    // Говорим конвейеру, какой набор будет доступен его шейдерам.
    const VkPipelineLayoutCreateInfo pipelineInfo{.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount=1, .pSetLayouts=&descriptors.setLayout};
    check(vkCreatePipelineLayout(context.device, &pipelineInfo, nullptr, &descriptors.pipelineLayout), "Create pipeline layout");
}

struct Camera {
    glm::vec3 eye{2.6f, 1.8f, 4.4f};
    float yaw = -31, pitch = -19, fov = 38;
};

struct Light {
    float yaw = -32, pitch = -38;
    glm::vec3 color{1.0f, 0.94f, 0.85f};
    float intensity = 1.0f;
    glm::vec3 ambient{0.2f};
};

struct Rotation {
    float angle = 0;
    bool automatic = false;
};

inline glm::vec3 direction(float yaw, float pitch) {
    // Переводим углы в направление. При нулевых углах смотрим вдоль -Z.
    const float y = glm::radians(yaw);
    const float p = glm::radians(pitch);
    return {std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)};
}

inline glm::mat4 viewProjection(const Camera& camera, uint32_t left) {
    const auto extent = graphics::internal::context.swapchain_extent;
    const auto view = glm::lookAtRH(camera.eye, camera.eye + direction(camera.yaw, camera.pitch), {0,1,0});
    // Строим перспективу по углу обзора и пропорциям области справа от панели.
    auto projection = glm::perspectiveRH_ZO(glm::radians(camera.fov), float(extent.width - left) / extent.height, 0.1f, 100.0f);
    projection[1][1] *= -1; // Экранная ось Y в Vulkan направлена вниз.
    return projection * view;
}

inline uint32_t sceneLeft(float panelWidth) {
    // Переводим ширину панели ImGui в пиксели кадра.
    const auto extent = graphics::internal::context.swapchain_extent;
    return uint32_t(panelWidth * float(extent.width) / ImGui::GetIO().DisplaySize.x);
}

inline float beginSettings() {
    // Оставляем место справа для фигуры даже на узком окне.
    const auto size = ImGui::GetIO().DisplaySize;
    const float width = std::min(355.0f, size.x * 0.46f);
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({width, size.y});
    ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);
    ImGui::PushItemWidth(-105);
    return width;
}

inline bool endSettings() {
    ImGui::PopItemWidth();
    const bool reset = ImGui::Button("Reset");
    ImGui::End();
    return reset;
}

inline void cameraControls(Camera& camera) {
    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
        constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
        ImGui::SliderFloat3("Position", &camera.eye.x, -8, 8, "%.2f", clamp);
        ImGui::SliderFloat("Yaw", &camera.yaw, -180, 180, "%.0f deg", clamp);
        // Ограничиваем наклон до 89 градусов, чтобы взгляд и вертикаль не совпали.
        ImGui::SliderFloat("Pitch", &camera.pitch, -89, 89, "%.0f deg", clamp);
        ImGui::SliderFloat("FOV", &camera.fov, 20, 90, "%.0f deg", clamp);
    }
}

inline void lightControls(Light& light) {
    if (ImGui::CollapsingHeader("Directional light", ImGuiTreeNodeFlags_DefaultOpen)) {
        constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
        // Задаём направление, яркость и цвет лучей, а также рассеянный свет.
        ImGui::SliderFloat("Light yaw", &light.yaw, -180, 180, "%.0f deg", clamp);
        ImGui::SliderFloat("Light pitch", &light.pitch, -90, 90, "%.0f deg", clamp);
        ImGui::ColorEdit3("Light color", &light.color.x);
        ImGui::SliderFloat("Intensity", &light.intensity, 0, 3, "%.2f", clamp);
        ImGui::ColorEdit3("Ambient", &light.ambient.x);
    }
}

inline void rotationControls(Rotation& rotation, double time) {
    static double lastTime = time;
    const auto elapsed = float(time - lastTime);
    lastTime = time;
    // Прибавляем 45 градусов за секунду с учётом времени между кадрами.
    if (rotation.automatic) rotation.angle = std::fmod(rotation.angle + 45.0f * elapsed, 360.0f);
    if (ImGui::CollapsingHeader("Rotation", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Auto rotate", &rotation.automatic);
        ImGui::SliderFloat("Angle", &rotation.angle, 0, 360, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
    }
}

inline void highlightControls(glm::vec3& specular, float& gloss) {
    // Задаём цвет и резкость блика.
    ImGui::ColorEdit3("Specular", &specular.x);
    ImGui::SliderFloat("Shininess", &gloss, 1, 128, "%.0f", ImGuiSliderFlags_AlwaysClamp);
}

} // namespace application::scene
