// ЛР №2, вариант 2. Окно и цикл кадров берём из ЛР №1.
#include "application.hpp"
#include "scene.hpp"

#include <cstddef>
#include <iostream>
#include <vk_mem_alloc.h>

namespace application {
namespace {
using graphics::internal::Buffer;
using graphics::internal::check;
using graphics::internal::context;
using graphics::internal::makeBuffer;

using Vertex = scene::Vertex;
constexpr uint32_t vertexCount = scene::octahedronVertexCount;

// Параметры, которые передаём шейдерам через uniform-буфер.
// Используем vec4, чтобы соблюсти выравнивание std140 по 16 байт.
struct alignas(16) Scene {
    glm::mat4 viewProjection;
    glm::vec4 eye;
    glm::vec4 albedo;
    glm::vec4 specularGloss; // RGB задаёт цвет блика, W хранит показатель блеска.
    glm::vec4 ambient;
    glm::vec4 lightDirection;
    glm::vec4 lightColor; // RGB задаёт цвет света, W хранит его интенсивность.
};
static_assert(sizeof(Scene) == 160);

// Начальные значения настроек сцены.
struct Controls {
    scene::Camera camera;
    scene::Light light;
    glm::vec3 albedo{0.16f, 0.48f, 0.83f};
    glm::vec3 specular{1.0f};
    float gloss = 32;
} controls;

Buffer geometry, uniform;
scene::Descriptors descriptors;
VkPipeline pipeline{};
float panelWidth{};

void createGeometry() {
    const auto vertices = scene::makeOctahedron();
    // В ЛР 2 один раз записываем 24 вершины в буфер, доступный CPU и GPU.
    geometry = makeBuffer(sizeof(vertices), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
    check(vmaCopyMemoryToAllocation(context.allocator, vertices.data(), geometry.memory, 0, sizeof(vertices)),
          "Upload vertices");
}

void createDescriptors() {
    constexpr auto uniformType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    // Оба шейдера читают параметры сцены через binding 0.
    const VkDescriptorSetLayoutBinding bindings[] = {
        {0, uniformType, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    const VkDescriptorPoolSize sizes[] = {
        {uniformType, 1},
    };
    scene::allocateDescriptors(descriptors, bindings, sizes);

    // Передаём буфер параметров в binding 0.
    const VkDescriptorBufferInfo data{uniform.handle, 0, sizeof(Scene)};
    const VkWriteDescriptorSet writes[] = {
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet=descriptors.set, .dstBinding=0,
         .descriptorCount=1, .descriptorType=uniformType, .pBufferInfo=&data},
    };
    vkUpdateDescriptorSets(context.device, uint32_t(std::size(writes)), writes, 0, nullptr);
}

} // namespace

void shutdown() {
    // Ждём завершения работы GPU перед удалением ресурсов фигуры.
    vkDeviceWaitIdle(context.device);
    vkDestroyPipeline(context.device, pipeline, nullptr);
    vkDestroyDescriptorPool(context.device, descriptors.pool, nullptr);
    vkDestroyDescriptorSetLayout(context.device, descriptors.setLayout, nullptr);
    vkDestroyPipelineLayout(context.device, descriptors.pipelineLayout, nullptr);
    if (uniform.handle) vmaDestroyBuffer(context.allocator, uniform.handle, uniform.memory);
    if (geometry.handle) vmaDestroyBuffer(context.allocator, geometry.handle, geometry.memory);
}

bool initialize() {
    try {
        // Готовим вершины и буфер параметров освещения.
        createGeometry();
        uniform = makeBuffer(sizeof(Scene), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        createDescriptors();
        // Указываем, где в вершине лежат позиция и нормаль.
        const VkVertexInputAttributeDescription attributes[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
        };
        pipeline = graphics::internal::makeScenePipeline(CG_SHADER_DIR, descriptors.pipelineLayout, sizeof(Vertex), attributes);
        return true;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        shutdown();
        return false;
    }
}

void update(double) {
    panelWidth = scene::beginSettings();
    scene::cameraControls(controls.camera);
    scene::lightControls(controls.light);
    if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::ColorEdit3("Albedo", &controls.albedo.x);
        scene::highlightControls(controls.specular, controls.gloss);
    }
    if (scene::endSettings()) controls = Controls{};
}

void render(const graphics::internal::FrameData& frame) {
    const auto left = scene::sceneLeft(panelWidth);
    const auto viewProjection = scene::viewProjection(controls.camera, left);
    const auto rays = scene::direction(controls.light.yaw, controls.light.pitch);
    const Scene data{viewProjection, {controls.camera.eye, 1}, {controls.albedo, 1},
        {controls.specular, controls.gloss}, {controls.light.ambient, 1},
        {rays, 0}, {controls.light.color, controls.light.intensity},
    };
    // Записываем параметры кадра в UBO после завершения предыдущего кадра.
    check(vmaCopyMemoryToAllocation(context.allocator, &data, uniform.memory, 0, sizeof(data)), "Update scene");

    const auto command = graphics::internal::beginFrame(frame);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptors.pipelineLayout, 0, 1, &descriptors.set, 0, nullptr);
    const VkDeviceSize vertexOffset = 0;
    vkCmdBindVertexBuffers(command, 0, 1, &geometry.handle, &vertexOffset);
    graphics::internal::beginScene(frame, left);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    // Рисуем по три вершины на грань в порядке их записи в буфер.
    vkCmdDraw(command, vertexCount, 1, 0, 0);

    graphics::internal::endScene(command);
}
} // namespace application
