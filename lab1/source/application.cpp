// На основе vladeemerr/vulkan-starter-app. Лабораторная №1, вариант 2.
#include "application.hpp"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace application {
namespace {
// Начальные значения параметров панели управления.
struct State {
    glm::vec3 position{0}, rotationDegrees{0}, scale{1}, tint{1};
    bool perspective = true;
    // Угол обзора для перспективы и высота области для ортографической проекции.
    float fovDegrees = 45, orthoHeight = 6;
    bool animationEnabled = false, playing = false;
    double phase = 0;
    // Скорость движения, радиус круга, высота волны и скорость вращения.
    float speed = 1, radius = 1.6f, height = 0.7f, spin = 1;
} state;
float panelWidth = 380.0f;
VkPipelineLayout pipelineLayout{};
VkPipeline pipeline{};

// Параметры, которые передаём шейдеру при рисовании.
struct alignas(16) DrawData { glm::mat4 mvp; glm::vec4 tint; };
static_assert(sizeof(DrawData) == 80);

void check(VkResult result, const char* action) {
    if (result != VK_SUCCESS) throw std::runtime_error(std::string(action) + ": VkResult=" + std::to_string(result));
}
// Читаем скомпилированный шейдер из файла SPIR-V.
VkShaderModule loadShader(const char* name) {
    const std::string path = std::string(CG_SHADER_DIR) + "/" + name + ".spv";
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open shader: " + path);
    const auto bytes = file.tellg();
    if (bytes <= 0 || bytes % 4 != 0) throw std::runtime_error("Invalid SPIR-V: " + path);
    std::vector<uint32_t> code(static_cast<size_t>(bytes) / 4);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(code.data()), bytes)) throw std::runtime_error("Cannot read shader: " + path);
    const VkShaderModuleCreateInfo info{.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize=static_cast<size_t>(bytes), .pCode=code.data()};
    VkShaderModule module{};
    check(vkCreateShaderModule(graphics::internal::context.device, &info, nullptr, &module), "Create shader");
    return module;
}
// Собираем графический конвейер для октаэдра.
void createPipeline() {
    auto& c = graphics::internal::context;
    VkShaderModule vert = loadShader("octahedron.vert");
    VkShaderModule frag{};
    try {
        frag = loadShader("octahedron.frag");
        // Подключаем вершинный и фрагментный шейдеры.
        const VkPipelineShaderStageCreateInfo stages[] = {
            {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage=VK_SHADER_STAGE_VERTEX_BIT, .module=vert, .pName="main"},
            {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage=VK_SHADER_STAGE_FRAGMENT_BIT, .module=frag, .pName="main"}
        };
        // Вершины и индексы уже заданы в шейдере.
        const VkPipelineVertexInputStateCreateInfo input{
            .sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        // Собираем независимые треугольники по три индекса.
        const VkPipelineInputAssemblyStateCreateInfo assembly{.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        const VkPipelineViewportStateCreateInfo viewport{.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .viewportCount=1, .scissorCount=1};
        // Закрашиваем треугольники
        const VkPipelineRasterizationStateCreateInfo raster{.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .polygonMode=VK_POLYGON_MODE_FILL, .cullMode=VK_CULL_MODE_BACK_BIT,
            .frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth=1.0f};
        const VkPipelineMultisampleStateCreateInfo sample{.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
        // Проверяем и записываем глубину, чтобы ближние грани скрывали дальние.
        const VkPipelineDepthStencilStateCreateInfo depth{.sType=VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .depthTestEnable=VK_TRUE, .depthWriteEnable=VK_TRUE, .depthCompareOp=VK_COMPARE_OP_LESS};
        const VkPipelineColorBlendAttachmentState attachment{.colorWriteMask=VK_COLOR_COMPONENT_R_BIT |
            VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT};
        const VkPipelineColorBlendStateCreateInfo blend{.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .attachmentCount=1, .pAttachments=&attachment};
        // Задаём область рисования при записи кадра, чтобы она могла менять размер.
        const VkDynamicState dynamicStates[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        const VkPipelineDynamicStateCreateInfo dynamic{.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .dynamicStateCount=2, .pDynamicStates=dynamicStates};
        const VkGraphicsPipelineCreateInfo info{.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .stageCount=2, .pStages=stages, .pVertexInputState=&input, .pInputAssemblyState=&assembly,
            .pViewportState=&viewport, .pRasterizationState=&raster, .pMultisampleState=&sample,
            .pDepthStencilState=&depth, .pColorBlendState=&blend, .pDynamicState=&dynamic,
            .layout=pipelineLayout, .renderPass=c.render_pass, .subpass=0};
        check(vkCreateGraphicsPipelines(c.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline), "Create pipeline");
    } catch (...) {
        if (frag) vkDestroyShaderModule(c.device, frag, nullptr);
        vkDestroyShaderModule(c.device, vert, nullptr);
        throw;
    }
    vkDestroyShaderModule(c.device, frag, nullptr);
    vkDestroyShaderModule(c.device, vert, nullptr);
}
// Панель ImGui меняет параметры фигуры напрямую через state.
void drawControls() {
    const auto& io = ImGui::GetIO();
    // Оставляем место справа под фигуру даже на узком окне.
    panelWidth = std::min(380.0f, io.DisplaySize.x * 0.48f);
    ImGui::SetNextWindowPos(ImVec2(0,0));
    ImGui::SetNextWindowSize(ImVec2(panelWidth, io.DisplaySize.y));
    ImGui::Begin("Lab 1", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(ImVec4(0.45f,0.8f,1.0f,1), "CG LAB 1 / VARIANT 2");
    ImGui::Text("Regular octahedron");
    ImGui::TextDisabled("6 vertices / 12 edges / 8 faces");
    ImGui::Separator();
    ImGui::PushItemWidth(-110.0f);
    // Выбираем проекцию и настраиваем её масштаб.
    if (ImGui::CollapsingHeader("1. Projection", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::RadioButton("Perspective", state.perspective)) state.perspective = true;
        ImGui::SameLine();
        if (ImGui::RadioButton("Orthographic", !state.perspective)) state.perspective = false;
        if (state.perspective) ImGui::SliderFloat("FOV", &state.fovDegrees, 20, 80, "%.0f deg");
        else ImGui::SliderFloat("View height", &state.orthoHeight, 3, 16, "%.1f");
    }
    // Задаём позицию, поворот и масштаб отдельно по каждой оси.
    if (ImGui::CollapsingHeader("2. Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat3("Position", &state.position.x, -3, 3, "%.2f");
        ImGui::SliderFloat3("Rotation", &state.rotationDegrees.x, -180, 180, "%.0f");
        ImGui::SliderFloat3("Scale", &state.scale.x, 0.1f, 3, "%.2f");
    }
    // Управляем запуском, паузой и параметрами траектории.
    if (ImGui::CollapsingHeader("3. Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Enable trajectory", &state.animationEnabled);
        ImGui::BeginDisabled(!state.animationEnabled);
        if (ImGui::Button(state.playing ? "Pause" : "Play")) state.playing = !state.playing;
        ImGui::SameLine();
        if (ImGui::Button("Restart")) state.phase = 0.0;
        ImGui::SliderFloat("Speed", &state.speed, 0, 3, "%.2f rad/s");
        ImGui::SliderFloat("Radius", &state.radius, 0, 3, "%.2f");
        ImGui::SliderFloat("Wave height", &state.height, 0, 2, "%.2f");
        ImGui::SliderFloat("Spin", &state.spin, 0, 3, "%.2f");
        ImGui::TextDisabled("Circle in XZ + wave along Y");
        ImGui::TextDisabled("Phase: %.2f rad", state.phase);
        ImGui::EndDisabled();
    }
    // Задаём цветовой множитель. Белый сохраняет цвета вершин.
    if (ImGui::CollapsingHeader("4-5. Vertex color x tint", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::ColorEdit3("Tint", &state.tint.x);
        if (ImGui::Button("White tint")) state.tint = glm::vec3(1);
        ImGui::TextDisabled("Vertex RGB = (local XYZ + 1) / 2");
    }
    ImGui::PopItemWidth();
    ImGui::Separator();
    // Возвращаем все параметры к начальным значениям.
    if (ImGui::Button("Reset all")) state = State{};
    ImGui::End();
}
} // Конец внутренних данных и вспомогательных функций.
bool initialize() {
    try {
        auto& c = graphics::internal::context;
        // Матрицу и цвет передаём напрямую через push constants.
        const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(DrawData)};
        const VkPipelineLayoutCreateInfo pipelineInfo{.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .pushConstantRangeCount=1, .pPushConstantRanges=&range};
        check(vkCreatePipelineLayout(c.device, &pipelineInfo, nullptr, &pipelineLayout), "Create pipeline layout");
        createPipeline();
        return true;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        shutdown();
        return false;
    }
}
void shutdown() {
    auto& c = graphics::internal::context;
    // Ждём завершения работы GPU перед удалением ресурсов фигуры.
    vkDeviceWaitIdle(c.device);
    if (pipeline) vkDestroyPipeline(c.device, pipeline, nullptr);
    if (pipelineLayout) vkDestroyPipelineLayout(c.device, pipelineLayout, nullptr);
}
void update(double time) {
    // Считаем время в секундах, прошедшее с прошлого кадра.
    static double previous = time;
    const double dt = time - previous;
    previous = time;
    drawControls();
    // На паузе фаза не растёт, поэтому движение продолжается с того же места.
    if (state.animationEnabled && state.playing) state.phase += dt * state.speed;
}
void render(const graphics::internal::FrameData& fd) {
    auto& c = graphics::internal::context;
    // Переводим ширину панели в пиксели и считаем пропорции правой области.
    const float ratio = float(c.swapchain_extent.width) / ImGui::GetIO().DisplaySize.x;
    const uint32_t left = std::min(uint32_t(panelWidth * ratio), c.swapchain_extent.width - 1);
    const uint32_t width = c.swapchain_extent.width - left;
    const float aspect = float(width) / c.swapchain_extent.height;
    glm::vec3 position = state.position;
    glm::vec3 rotation = glm::radians(state.rotationDegrees);
    // Движемся по кругу в XZ и дважды поднимаемся и опускаемся за оборот.
    if (state.animationEnabled) {
        const float t = float(state.phase);
        position += glm::vec3(state.radius * std::cos(t), state.height * std::sin(2*t), state.radius * std::sin(t));
        rotation.y += t * state.spin;
    }
    // Матрица модели: сначала масштаб, затем повороты, затем перенос.
    glm::mat4 model = glm::translate(glm::mat4(1), position);
    model = glm::rotate(model, rotation.z, glm::vec3(0,0,1));
    model = glm::rotate(model, rotation.y, glm::vec3(0,1,0));
    model = glm::rotate(model, rotation.x, glm::vec3(1,0,0));
    model = glm::scale(model, state.scale);
    // Камера смотрит на центр сцены из точки (3.5, 2.5, 7).
    const glm::mat4 view = glm::lookAtRH(glm::vec3(3.5f,2.5f,7), glm::vec3(0), glm::vec3(0,1,0));
    // Строим выбранную проекцию с ближней плоскостью 0.1 и дальней 100.
    glm::mat4 projection;
    if (state.perspective) {
        projection = glm::perspectiveRH_ZO(glm::radians(state.fovDegrees), aspect, 0.1f, 100.0f);
    } else {
        const float half = state.orthoHeight / 2;
        projection = glm::orthoRH_ZO(-half*aspect, half*aspect, -half, half, 0.1f, 100.0f);
    }
    // Меняем знак Y: экранная ось Vulkan направлена вниз.
    projection[1][1] *= -1;
    const DrawData data{projection * view * model, glm::vec4(state.tint,1)};
    // Заново записываем команды для текущего кадра.
    check(vkResetCommandBuffer(fd.command_buffer, 0), "Reset command buffer");
    const VkCommandBufferBeginInfo begin{.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    check(vkBeginCommandBuffer(fd.command_buffer, &begin), "Begin command buffer");
    // Очищаем цвет фоном, а глубину — дальним значением 1.
    const VkClearValue clear[] = {{.color={{0.035f,0.045f,0.065f,1.0f}}}, {.depthStencil={1.0f,0}}};
    const VkRenderPassBeginInfo pass{.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass=c.render_pass, .framebuffer=fd.framebuffer, .renderArea={.extent=c.swapchain_extent},
        .clearValueCount=2, .pClearValues=clear};
    vkCmdBeginRenderPass(fd.command_buffer, &pass, VK_SUBPASS_CONTENTS_INLINE);
    // Ограничиваем рисование фигуры областью справа от панели.
    const VkViewport viewport{float(left),0,float(width),float(c.swapchain_extent.height),0,1};
    const VkRect2D scissor{{int32_t(left),0},{width,c.swapchain_extent.height}};
    vkCmdSetViewport(fd.command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(fd.command_buffer, 0, 1, &scissor);
    vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdPushConstants(fd.command_buffer, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(data), &data);
    // Восемь граней по три вершины.
    vkCmdDraw(fd.command_buffer, 24, 1, 0, 0);
    // В том же проходе рисуем интерфейс поверх сцены.
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), fd.command_buffer);
    vkCmdEndRenderPass(fd.command_buffer);
    check(vkEndCommandBuffer(fd.command_buffer), "End command buffer");
}
} // application
