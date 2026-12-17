// На основе vladeemerr/vulkan-starter-app. Один проход для фигуры и ImGui.
#include "graphics_internal.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <VkBootstrap.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui_impl_vulkan.h>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4100 4189 4324)
#endif
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-completeness"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wunused-private-field"
#endif
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace graphics::internal {
Context context;

void check(VkResult result, const char* action) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(action) + ": VkResult=" + std::to_string(result));
}

Buffer makeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible) {
    // Для UBO и staging нужна память, доступная CPU. Для геометрии выбираем DEVICE_LOCAL.
    const VkBufferCreateInfo info{.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size=size, .usage=usage};
    const VmaAllocationCreateInfo allocation{
        .flags=hostVisible ? VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT : VmaAllocationCreateFlags(0),
        .usage=hostVisible ? VMA_MEMORY_USAGE_AUTO : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
        .requiredFlags=hostVisible ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT};
    Buffer buffer;
    check(vmaCreateBuffer(context.allocator, &info, &allocation, &buffer.handle, &buffer.memory, nullptr),
          "Create buffer");
    return buffer;
}

// CPU пишет во временный staging-буфер, а GPU по записанной команде копирует данные в нужный ресурс.
void upload(const void* data, std::size_t size,
            const std::function<void(VkCommandBuffer, VkBuffer)>& recordCopy) {
    const auto staging = makeBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    VkCommandBuffer command{};
    const auto cleanup = [&] {
        if (command) vkFreeCommandBuffers(context.device, context.command_pool, 1, &command);
        vmaDestroyBuffer(context.allocator, staging.handle, staging.memory);
    };
    try {
        check(vmaCopyMemoryToAllocation(context.allocator, data, staging.memory, 0, size), "Fill staging buffer");
        const VkCommandBufferAllocateInfo allocate{.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool=context.command_pool, .level=VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount=1};
        check(vkAllocateCommandBuffers(context.device, &allocate, &command), "Allocate upload commands");
        const VkCommandBufferBeginInfo begin{.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        check(vkBeginCommandBuffer(command, &begin), "Begin upload");
        recordCopy(command, staging.handle);
        check(vkEndCommandBuffer(command), "End upload");
        const VkSubmitInfo submit{.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount=1,
            .pCommandBuffers=&command};
        check(vkQueueSubmit(context.graphics_queue, 1, &submit, VK_NULL_HANDLE), "Submit upload");
        // Временный буфер можно освободить только после завершения копирования.
        check(vkQueueWaitIdle(context.graphics_queue), "Wait for upload");
    } catch (...) {
        cleanup();
        throw;
    }
    cleanup();
}

namespace {
VkShaderModule loadShader(const char* directory, const char* name) {
    // Читаем SPIR-V, который glslc собрал из GLSL.
    const std::string path = std::string(directory) + "/" + name + ".spv";
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size <= 0 || size % 4 != 0) throw std::runtime_error("Cannot open shader: " + path);
    std::vector<uint32_t> code(size_t(size) / 4);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(code.data()), size)) throw std::runtime_error("Cannot read shader: " + path);
    const VkShaderModuleCreateInfo info{.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize=size_t(size), .pCode=code.data()};
    VkShaderModule shader{};
    check(vkCreateShaderModule(context.device, &info, nullptr, &shader), "Create shader");
    return shader;
}

} // namespace

VkPipeline makeScenePipeline(const char* shaderDir, VkPipelineLayout layout, uint32_t vertexSize,
    std::span<const VkVertexInputAttributeDescription> attributes, VkFormat shadowFormat) {
    const bool depthOnly = shadowFormat != VK_FORMAT_UNDEFINED;
    const auto vertex = loadShader(shaderDir, depthOnly ? "shadow.vert" : "octahedron.vert");
    VkShaderModule fragment{};
    VkResult result{};
    VkPipeline pipeline{};
    try {
        if (!depthOnly) fragment = loadShader(shaderDir, "octahedron.frag");
        const VkPipelineShaderStageCreateInfo stages[] = {
            {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage=VK_SHADER_STAGE_VERTEX_BIT,
             .module=vertex, .pName="main"},
            {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage=VK_SHADER_STAGE_FRAGMENT_BIT,
             .module=fragment, .pName="main"},
        };
        // Один поток вершин. Сцена сообщает размер вершины и расположение её полей.
        const VkVertexInputBindingDescription binding{0, vertexSize, VK_VERTEX_INPUT_RATE_VERTEX};
        const VkPipelineVertexInputStateCreateInfo input{.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .vertexBindingDescriptionCount=1, .pVertexBindingDescriptions=&binding,
            .vertexAttributeDescriptionCount=uint32_t(attributes.size()), .pVertexAttributeDescriptions=attributes.data()};
        // Каждые три индекса образуют отдельный треугольник. Грани со стороны изнанки отбрасываем.
        const VkPipelineInputAssemblyStateCreateInfo assembly{.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        const VkPipelineViewportStateCreateInfo viewport{.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .viewportCount=1, .scissorCount=1};
        const VkPipelineRasterizationStateCreateInfo raster{.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .polygonMode=VK_POLYGON_MODE_FILL, .cullMode=VK_CULL_MODE_BACK_BIT,
            .frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE, .depthBiasEnable=depthOnly, .lineWidth=1};
        const VkPipelineMultisampleStateCreateInfo samples{.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
        // Глубина нужна, чтобы ближние грани закрывали дальние.
        const VkPipelineDepthStencilStateCreateInfo depth{.sType=VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .depthTestEnable=VK_TRUE, .depthWriteEnable=VK_TRUE, .depthCompareOp=VK_COMPARE_OP_LESS};
        const VkPipelineColorBlendAttachmentState color{.colorWriteMask=VK_COLOR_COMPONENT_R_BIT |
            VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT};
        const VkPipelineColorBlendStateCreateInfo blend{.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .attachmentCount=depthOnly ? 0u : 1u, .pAttachments=&color};
        const VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
        const VkPipelineDynamicStateCreateInfo dynamic{.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .dynamicStateCount=depthOnly ? 3u : 2u, .pDynamicStates=states};
        // Для карты теней указываем только формат глубины. Проход начнём через Dynamic Rendering.
        const VkPipelineRenderingCreateInfo rendering{.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .depthAttachmentFormat=shadowFormat};
        const VkGraphicsPipelineCreateInfo info{.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .pNext=depthOnly ? &rendering : nullptr,
            .stageCount=depthOnly ? 1u : 2u, .pStages=stages, .pVertexInputState=&input, .pInputAssemblyState=&assembly,
            .pViewportState=&viewport, .pRasterizationState=&raster, .pMultisampleState=&samples,
            .pDepthStencilState=&depth, .pColorBlendState=&blend, .pDynamicState=&dynamic,
            .layout=layout, .renderPass=depthOnly ? VK_NULL_HANDLE : context.render_pass};
        result = vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
    } catch (...) {
        vkDestroyShaderModule(context.device, vertex, nullptr);
        throw;
    }
    vkDestroyShaderModule(context.device, fragment, nullptr);
    vkDestroyShaderModule(context.device, vertex, nullptr);
    if (result != VK_SUCCESS) vkDestroyPipeline(context.device, pipeline, nullptr);
    check(result, "Create graphics pipeline");
    return pipeline;
}

VkCommandBuffer beginFrame(const FrameData& frame) {
    // Заново записываем команды для текущего кадра.
    const auto command = frame.command_buffer;
    check(vkResetCommandBuffer(command, 0), "Reset frame commands");
    const VkCommandBufferBeginInfo begin{.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    check(vkBeginCommandBuffer(command, &begin), "Begin frame");
    return command;
}

void beginScene(const FrameData& frame, uint32_t left) {
    const auto extent = context.swapchain_extent;
    const auto command = frame.command_buffer;
    const uint32_t width = extent.width - left;
    // Очищаем фон и буфер глубины основной камеры.
    const VkClearValue clear[] = {{.color={{0.034f, 0.045f, 0.065f, 1.0f}}}, {.depthStencil={1.0f, 0}}};
    const VkRenderPassBeginInfo pass{.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass=context.render_pass,
        .framebuffer=frame.framebuffer, .renderArea={.extent=extent}, .clearValueCount=2, .pClearValues=clear};
    vkCmdBeginRenderPass(command, &pass, VK_SUBPASS_CONTENTS_INLINE);

    // Viewport переводит координаты в правую часть окна. Scissor не даёт рисовать за её границами.
    const VkViewport viewport{float(left), 0, float(width), float(extent.height), 0, 1};
    const VkRect2D scissor{{int32_t(left), 0}, {width, extent.height}};
    vkCmdSetViewport(command, 0, 1, &viewport);
    vkCmdSetScissor(command, 0, 1, &scissor);
}

void endScene(VkCommandBuffer command) {
    // Рисуем ImGui поверх модели в том же проходе и отдаём готовый буфер каркасу.
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), command);
    vkCmdEndRenderPass(command);
    check(vkEndCommandBuffer(command), "End frame");
}

namespace {
vkb::Instance instance;
vkb::Device device;
VkSurfaceKHR surface{};
VkQueue presentQueue{};
uint32_t graphicsFamily{};

// Цепочка изображений, которые по очереди выводятся в окно.
vkb::Swapchain swapchain;
VkSurfaceFormatKHR surfaceFormat{};
VkExtent2D windowSize{};
std::vector<VkImageView> colorViews;
std::vector<VkFramebuffer> framebuffers;
std::vector<VkSemaphore> rendered;
uint32_t imageIndex{};
bool needsResize = false, imguiReady = false;

// Один буфер глубины на все кадры: GPU рисует по одному кадру за раз.
VkFormat depthFormat{};
VkImage depthImage{};
VmaAllocation depthMemory{};
VkImageView depthView{};

// Семафор сообщает, что изображение доступно, а fence — что GPU закончил кадр.
VkSemaphore imageAvailable{};
VkFence frameDone{};
VkCommandBuffer commands{};

template<class T>
T unwrap(vkb::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message());
    return result.value();
}

// Берём первый формат глубины, который поддерживает видеокарта.
VkFormat selectDepthFormat() {
    for (auto format : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM}) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(device.physical_device, format, &properties);
        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
            return format;
    }
    throw std::runtime_error("No supported depth format");
}

void createRenderPass() {
    // Цвет сохраняем для показа; глубину на следующем кадре очистим.
    const VkAttachmentDescription attachments[] = {
        {.format=surfaceFormat.format, .samples=VK_SAMPLE_COUNT_1_BIT,
         .loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp=VK_ATTACHMENT_STORE_OP_STORE,
         .stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,
         .finalLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR},
        {.format=depthFormat, .samples=VK_SAMPLE_COUNT_1_BIT,
         .loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,
         .stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,
         .finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}
    };
    const VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depth{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    const VkSubpassDescription subpass{.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount=1, .pColorAttachments=&color, .pDepthStencilAttachment=&depth};
    const auto stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    // Начинаем запись цвета после получения изображения окна.
    const VkSubpassDependency dependency{.srcSubpass=VK_SUBPASS_EXTERNAL, .dstSubpass=0,
        .srcStageMask=stages, .dstStageMask=stages,
        .dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    const VkRenderPassCreateInfo info{.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount=2, .pAttachments=attachments, .subpassCount=1, .pSubpasses=&subpass,
        .dependencyCount=1, .pDependencies=&dependency};
    check(vkCreateRenderPass(context.device, &info, nullptr, &context.render_pass), "Create render pass");
}

VkSemaphore createSemaphore() {
    const VkSemaphoreCreateInfo info{.sType=VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore semaphore{};
    check(vkCreateSemaphore(context.device, &info, nullptr, &semaphore), "Create semaphore");
    return semaphore;
}

void destroyWindowImages() {
    for (auto framebuffer : framebuffers) vkDestroyFramebuffer(context.device, framebuffer, nullptr);
    for (auto semaphore : rendered) vkDestroySemaphore(context.device, semaphore, nullptr);
    vkDestroyImageView(context.device, depthView, nullptr);
    if (depthImage) vmaDestroyImage(context.allocator, depthImage, depthMemory);
    depthView = VK_NULL_HANDLE;
    depthImage = VK_NULL_HANDLE;
    depthMemory = {};

    if (swapchain.swapchain) {
        swapchain.destroy_image_views(colorViews);
        vkb::destroy_swapchain(swapchain);
    }
    swapchain = {};
    framebuffers.clear();
    rendered.clear();
    colorViews.clear();
}

void createWindowImages(VkExtent2D size) {
    // Один путь для запуска и изменения размера окна.
    vkb::SwapchainBuilder builder(device);
    builder.set_desired_extent(size.width, size.height).set_desired_present_mode(VK_PRESENT_MODE_FIFO_KHR);
    if (context.render_pass) builder.set_desired_format(surfaceFormat);
    swapchain = unwrap(builder.build());

    // Проход создаём один раз, пока формат цвета не меняется.
    if (!context.render_pass) {
        surfaceFormat = {swapchain.image_format, swapchain.color_space};
        createRenderPass();
    } else if (swapchain.image_format != surfaceFormat.format) {
        throw std::runtime_error("Swapchain color format changed; restart the application");
    }
    colorViews = unwrap(swapchain.get_image_views());
    const auto extent = swapchain.extent;
    // Буфер глубины должен совпадать по размеру с изображением окна.
    const VkImageCreateInfo image{.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType=VK_IMAGE_TYPE_2D,
        .format=depthFormat, .extent={extent.width, extent.height, 1}, .mipLevels=1, .arrayLayers=1,
        .samples=VK_SAMPLE_COUNT_1_BIT, .usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT};
    const VmaAllocationCreateInfo memory{.usage=VMA_MEMORY_USAGE_AUTO};
    check(vmaCreateImage(context.allocator, &image, &memory, &depthImage, &depthMemory, nullptr), "Create depth image");
    const VkImageViewCreateInfo view{.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image=depthImage,
        .viewType=VK_IMAGE_VIEW_TYPE_2D, .format=depthFormat, .subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}};
    check(vkCreateImageView(context.device, &view, nullptr, &depthView), "Create depth view");

    // У каждого изображения свой framebuffer и семафор завершения.
    framebuffers.resize(colorViews.size());
    rendered.resize(colorViews.size());
    for (size_t i = 0; i < colorViews.size(); ++i) {
        const VkImageView views[]{colorViews[i], depthView};
        const VkFramebufferCreateInfo info{.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass=context.render_pass, .attachmentCount=2, .pAttachments=views,
            .width=extent.width, .height=extent.height, .layers=1};
        check(vkCreateFramebuffer(context.device, &info, nullptr, &framebuffers[i]), "Create framebuffer");
        rendered[i] = createSemaphore();
    }

    windowSize = size;
    context.swapchain_extent = extent;
    needsResize = false;
}

void initializeImGui() {
    const uint32_t count = uint32_t(colorViews.size());
    if (count < 2) throw std::runtime_error("ImGui needs at least two swapchain images");
    // Пул дескрипторов создаёт и удаляет сам ImGui.
    ImGui_ImplVulkan_InitInfo info{.ApiVersion=instance.api_version, .Instance=instance.instance,
        .PhysicalDevice=device.physical_device, .Device=context.device, .QueueFamily=graphicsFamily,
        .Queue=context.graphics_queue, .DescriptorPoolSize=8, .MinImageCount=2, .ImageCount=count,
        .PipelineInfoMain={.RenderPass=context.render_pass, .MSAASamples=VK_SAMPLE_COUNT_1_BIT}};
    imguiReady = ImGui_ImplVulkan_Init(&info);
    if (!imguiReady) throw std::runtime_error("Initialize ImGui Vulkan backend");
}

void createFrameCommands() {
    imageAvailable = createSemaphore();
    // Первый кадр не ждёт предыдущего.
    const VkFenceCreateInfo fence{.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags=VK_FENCE_CREATE_SIGNALED_BIT};
    check(vkCreateFence(context.device, &fence, nullptr, &frameDone), "Create fence");
    const VkCommandPoolCreateInfo pool{.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex=graphicsFamily};
    check(vkCreateCommandPool(context.device, &pool, nullptr, &context.command_pool), "Create command pool");
    const VkCommandBufferAllocateInfo buffer{.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool=context.command_pool, .level=VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount=1};
    check(vkAllocateCommandBuffers(context.device, &buffer, &commands), "Allocate command buffer");
}
} // namespace

bool initialize(GLFWwindow* window, bool dynamicRendering) {
    try {
        // Создаём Vulkan, поверхность окна и очереди GPU.
        instance = unwrap(vkb::InstanceBuilder().require_api_version(dynamicRendering ? VK_API_VERSION_1_3 : VK_API_VERSION_1_1)
            .request_validation_layers().use_default_debug_messenger().build());
        check(glfwCreateWindowSurface(instance.instance, window, nullptr, &surface), "Create window surface");
        vkb::PhysicalDeviceSelector selector(instance, surface);
        selector.require_present();
        if (dynamicRendering) {
            // Карте теней нужен Dynamic Rendering из Vulkan 1.3.
            VkPhysicalDeviceVulkan13Features features{.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
                .dynamicRendering=VK_TRUE};
            selector.set_minimum_version(1, 3).set_required_features_13(features);
        }
        const auto gpu = unwrap(selector.select());
        device = unwrap(vkb::DeviceBuilder(gpu).build());
        context.device = device.device;
        context.physical_device = device.physical_device;
        context.graphics_queue = unwrap(device.get_queue(vkb::QueueType::graphics));
        presentQueue = unwrap(device.get_queue(vkb::QueueType::present));
        graphicsFamily = unwrap(device.get_queue_index(vkb::QueueType::graphics));

        // VMA выделяет память под буфер глубины.
        const VmaAllocatorCreateInfo memory{.physicalDevice=device.physical_device, .device=context.device,
            .instance=instance.instance, .vulkanApiVersion=instance.api_version};
        check(vmaCreateAllocator(&memory, &context.allocator), "Create allocator");
        depthFormat = selectDepthFormat();
        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        createWindowImages({uint32_t(width), uint32_t(height)});
        createFrameCommands();
        initializeImGui();
        return true;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        shutdown();
        return false;
    }
}

void shutdown() {
    // Ждём GPU и освобождаем ресурсы до удаления устройства.
    if (context.device) {
        vkDeviceWaitIdle(context.device);
        if (imguiReady) ImGui_ImplVulkan_Shutdown();
        destroyWindowImages();
        vkDestroyCommandPool(context.device, context.command_pool, nullptr);
        vkDestroyFence(context.device, frameDone, nullptr);
        vkDestroySemaphore(context.device, imageAvailable, nullptr);
        vkDestroyRenderPass(context.device, context.render_pass, nullptr);
        if (context.allocator) vmaDestroyAllocator(context.allocator);
        vkb::destroy_device(device);
    }
    if (surface) vkb::destroy_surface(instance, surface);
    if (instance.instance) vkb::destroy_instance(instance);
}

FrameData prepare(uint32_t width, uint32_t height) {
    // Ждём GPU перед перезаписью командного буфера.
    check(vkWaitForFences(context.device, 1, &frameDone, VK_TRUE, UINT64_MAX), "Wait for frame");
    if (needsResize || width != windowSize.width || height != windowSize.height) {
        check(vkDeviceWaitIdle(context.device), "Wait before resize");
        const size_t oldCount = colorViews.size();
        destroyWindowImages();
        createWindowImages({width, height});
        // Если число изображений изменилось, обновляем ресурсы ImGui.
        if (colorViews.size() != oldCount) {
            ImGui_ImplVulkan_Shutdown();
            imguiReady = false;
            initializeImGui();
        }
    }

    const auto result = vkAcquireNextImageKHR(context.device, swapchain, UINT64_MAX, imageAvailable, {}, &imageIndex);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        needsResize = true;
        return {}; // Пересоздадим изображения перед следующим кадром.
    }
    if (result == VK_SUBOPTIMAL_KHR) needsResize = true;
    else check(result, "Acquire image");
    return {framebuffers[imageIndex], commands};
}

void submitAndPresent() {
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const auto finished = rendered[imageIndex];
    const VkSubmitInfo submit{.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount=1,
        .pWaitSemaphores=&imageAvailable, .pWaitDstStageMask=&stage, .commandBufferCount=1,
        .pCommandBuffers=&commands, .signalSemaphoreCount=1, .pSignalSemaphores=&finished};
    // Сбрасываем fence только перед отправкой команд нового кадра.
    check(vkResetFences(context.device, 1, &frameDone), "Reset frame fence");
    check(vkQueueSubmit(context.graphics_queue, 1, &submit, frameDone), "Submit frame");

    // Показ ждёт завершения рисования.
    const VkPresentInfoKHR present{.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount=1,
        .pWaitSemaphores=&finished, .swapchainCount=1, .pSwapchains=&swapchain.swapchain, .pImageIndices=&imageIndex};
    const auto result = vkQueuePresentKHR(presentQueue, &present);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) needsResize = true;
    else check(result, "Present image");
}
} // graphics::internal
