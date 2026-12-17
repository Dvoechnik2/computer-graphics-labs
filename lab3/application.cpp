// ЛР №3, вариант 2. Окно и цикл кадров берём из ЛР №1.
#include "application.hpp"
#include "scene.hpp"
#include "texture.hpp"

#include <array>
#include <cstddef>
#include <iostream>
#include <numeric>
#include <vk_mem_alloc.h>

namespace application {
namespace {
using graphics::internal::Buffer;
using graphics::internal::check;
using graphics::internal::context;
using graphics::internal::makeBuffer;

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

constexpr uint32_t vertexCount = scene::octahedronVertexCount;
struct Mesh {
    std::array<Vertex, vertexCount> vertices;
    std::array<uint16_t, vertexCount> indices;
};

// Параметры, которые передаём шейдерам через uniform-буфер.
// Используем vec4, чтобы соблюсти выравнивание std140 по 16 байт.
struct alignas(16) Scene {
    glm::mat4 viewProjection;
    glm::mat4 model;
    glm::vec4 eye;
    glm::vec4 specularGloss; // RGB задаёт цвет блика, W хранит показатель блеска.
    glm::vec4 ambient;
    glm::vec4 lightDirection;
    glm::vec4 lightColor; // RGB задаёт цвет света, W хранит его интенсивность.
};
static_assert(sizeof(Scene) == 208);

// Мягкий свет сохраняет детали фотографии.
struct Controls {
    scene::Camera camera;
    scene::Light light{.intensity=0.45f, .ambient=glm::vec3{0.55f}};
    scene::Rotation rotation;
    glm::vec3 specular{0.3f};
    float gloss = 32;
} controls;

Buffer geometry, uniform;
scene::Descriptors descriptors;
VkPipeline pipeline{};
float panelWidth{};

Texture photo;

void createGeometry() {
    const auto octahedron = scene::makeOctahedron();
    Mesh mesh{};
    // Добавляем текстурные координаты к вершинам октаэдра.
    for (uint32_t i = 0; i < octahedron.size(); ++i) {
        mesh.vertices[i] = {octahedron[i].position, octahedron[i].normal, scene::textureUv(i)};
    }
    // Индексы следуют порядку вершин. Загружаем оба массива на GPU.
    std::iota(mesh.indices.begin(), mesh.indices.end(), uint16_t{0});
    scene::uploadIndexedGeometry(geometry, &mesh, sizeof(mesh));
}

void createDescriptors() {
    constexpr auto uniformType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    constexpr auto textureType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    // Задаём те же номера привязок, что и в шейдерах. Текстуру читает фрагментный шейдер.
    const VkDescriptorSetLayoutBinding bindings[] = {
        {0, uniformType, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, textureType, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    const VkDescriptorPoolSize sizes[] = {
        {uniformType, 1},
        {textureType, 1},
    };
    scene::allocateDescriptors(descriptors, bindings, sizes);

    // Передаём параметры в binding 0, а изображение и сэмплер в binding 1.
    const VkDescriptorBufferInfo data{uniform.handle, 0, sizeof(Scene)};
    const VkDescriptorImageInfo image{photo.sampler, photo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const VkWriteDescriptorSet writes[] = {
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet=descriptors.set, .dstBinding=0,
         .descriptorCount=1, .descriptorType=uniformType, .pBufferInfo=&data},
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet=descriptors.set, .dstBinding=1,
         .descriptorCount=1, .descriptorType=textureType, .pImageInfo=&image},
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
    destroyTexture(photo);
    if (uniform.handle) vmaDestroyBuffer(context.allocator, uniform.handle, uniform.memory);
    if (geometry.handle) vmaDestroyBuffer(context.allocator, geometry.handle, geometry.memory);
}

bool initialize() {
    try {
        // Готовим геометрию, буфер параметров и фотографию.
        createGeometry();
        uniform = makeBuffer(sizeof(Scene), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        loadTexture(photo, CG_TEXTURE_FILE);
        createDescriptors();
        // Передаём в шейдер позицию, нормаль и UV.
        const VkVertexInputAttributeDescription attributes[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
        };
        pipeline = graphics::internal::makeScenePipeline(CG_SHADER_DIR, descriptors.pipelineLayout, sizeof(Vertex), attributes);
        return true;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        shutdown();
        return false;
    }
}

void update(double time) {
    panelWidth = scene::beginSettings();
    scene::rotationControls(controls.rotation, time);
    scene::cameraControls(controls.camera);
    scene::lightControls(controls.light);
    if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextUnformatted("Albedo: meme.jpg");
        scene::highlightControls(controls.specular, controls.gloss);
    }
    if (scene::endSettings()) controls = Controls{};
}

void render(const graphics::internal::FrameData& frame) {
    const auto left = scene::sceneLeft(panelWidth);
    const auto viewProjection = scene::viewProjection(controls.camera, left);
    const auto rays = scene::direction(controls.light.yaw, controls.light.pitch);
    // Поворачиваем октаэдр вокруг оси Y через его центр.
    const auto model = glm::rotate(glm::mat4(1.0f), glm::radians(controls.rotation.angle), {0,1,0});
    const Scene data{viewProjection, model, {controls.camera.eye, 1},
        {controls.specular, controls.gloss}, {controls.light.ambient, 1},
        {rays, 0}, {controls.light.color, controls.light.intensity},
    };
    // Записываем параметры кадра в UBO после завершения предыдущего кадра.
    check(vmaCopyMemoryToAllocation(context.allocator, &data, uniform.memory, 0, sizeof(data)), "Update scene");

    const auto command = graphics::internal::beginFrame(frame);
    // Выбираем первую запись динамического UBO со смещением 0.
    const uint32_t uniformOffset = 0;
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptors.pipelineLayout, 0, 1, &descriptors.set, 1, &uniformOffset);
    // Подключаем вершины и индексы из двух участков буфера.
    const VkDeviceSize vertexOffset = offsetof(Mesh, vertices);
    vkCmdBindVertexBuffers(command, 0, 1, &geometry.handle, &vertexOffset);
    vkCmdBindIndexBuffer(command, geometry.handle, offsetof(Mesh, indices), VK_INDEX_TYPE_UINT16);
    graphics::internal::beginScene(frame, left);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdDrawIndexed(command, vertexCount, 1, 0, 0, 0);

    graphics::internal::endScene(command);
}
} // namespace application
