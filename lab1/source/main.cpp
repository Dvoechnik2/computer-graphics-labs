// На основе каркаса преподавателя: создание окна и главный цикл.
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>
#include "graphics_internal.hpp"
#include "application.hpp"

#ifndef CG_WINDOW_TITLE
#define CG_WINDOW_TITLE "CG Lab 1 - Octahedron - Variant 2"
#endif

int main() {
    glfwSetErrorCallback([](int code, const char* message) { std::cerr << "GLFW " << code << ": " << message << '\n'; });
    if (!glfwInit()) return EXIT_FAILURE;
    // Создаём окно без контекста OpenGL: за рисование отвечает Vulkan.
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    auto* window = glfwCreateWindow(1280, 800, CG_WINDOW_TITLE, nullptr, nullptr);
    if (!window) { glfwTerminate(); return EXIT_FAILURE; }
    glfwSetWindowSizeLimits(window, 800, 600, GLFW_DONT_CARE, GLFW_DONT_CARE);
    // Создаём интерфейс и задаём его внешний вид.
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(16,16);
    style.FramePadding = ImVec2(5,4);
    style.ItemSpacing = ImVec2(8,6);
    style.FrameRounding = 3;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.07f,0.085f,0.11f,1);
    ImGui::GetIO().Fonts->AddFontDefault();
    ImGui::GetStyle().FontSizeBase = 16.0f;
    // Подключаем ввод GLFW к ImGui и отмечаем, какие части запущены.
    bool backendReady = ImGui_ImplGlfw_InitForVulkan(window,true);
    bool graphicsReady = false;
    bool appReady = false;
    int status = EXIT_FAILURE;
    try {
        if (!backendReady) throw std::runtime_error("ImGui GLFW backend initialization failed");
        // Сначала запускаем Vulkan, затем создаём ресурсы фигуры.
#ifdef CG_SHADOWS
        graphicsReady = graphics::internal::initialize(window, true);
#else
        graphicsReady = graphics::internal::initialize(window);
#endif
        if (!graphicsReady) throw std::runtime_error("Vulkan initialization failed");
        appReady = application::initialize();
        if (!appReady) throw std::runtime_error("Application initialization failed");
        while (!glfwWindowShouldClose(window)) {
            glfwPollEvents();
            int w, h;
            glfwGetFramebufferSize(window, &w, &h);
            // Когда окно свёрнуто, ждём событий вместо рисования.
            if (w == 0 || h == 0) { glfwWaitEvents(); continue; }
            const auto fd = graphics::internal::prepare(uint32_t(w), uint32_t(h));
            if (!fd.command_buffer) continue;
            // Начинаем кадр ImGui и обновляем параметры фигуры.
            ImGui_ImplVulkan_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            application::update(glfwGetTime());
            ImGui::Render();
            // Записываем команды рисования и показываем кадр.
            application::render(fd);
            graphics::internal::submitAndPresent();
        }
        status = EXIT_SUCCESS;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; }
    // Освобождаем успешно созданные ресурсы в обратном порядке.
    if (appReady) application::shutdown();
    if (graphicsReady) graphics::internal::shutdown();
    if (backendReady) ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return status;
}
