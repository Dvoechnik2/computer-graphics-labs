# На основе стартового кода преподавателя; упрощено для лабораторной №1.
cmake_minimum_required(VERSION 3.24)
project(cg_lab1 LANGUAGES C CXX)
if(POLICY CMP0168)
    cmake_policy(SET CMP0168 NEW)
endif()
include(FetchContent)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Путь к локальному Vulkan SDK на Mac.
if(APPLE AND NOT DEFINED ENV{VULKAN_SDK})
    set(ENV{VULKAN_SDK} "$ENV{HOME}/Library/Caches/cg-lab1/VulkanSDK/macOS")
endif()
# Ищем Vulkan и компилятор шейдеров glslc.
find_package(Vulkan REQUIRED COMPONENTS glslc)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_LIBRARY_TYPE STATIC CACHE STRING "" FORCE)
# Фиксируем версии используемых библиотек.
FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.5.1 GIT_SHALLOW TRUE UPDATE_DISCONNECTED TRUE)
FetchContent_Declare(vk-bootstrap GIT_REPOSITORY https://github.com/charles-lunarg/vk-bootstrap.git GIT_TAG v1.4.321 GIT_SHALLOW TRUE UPDATE_DISCONNECTED TRUE)
FetchContent_Declare(VulkanMemoryAllocator GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git GIT_TAG v3.4.0 GIT_SHALLOW TRUE UPDATE_DISCONNECTED TRUE)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.92.9 GIT_SHALLOW TRUE UPDATE_DISCONNECTED TRUE)
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.1 GIT_SHALLOW TRUE UPDATE_DISCONNECTED TRUE)
FetchContent_MakeAvailable(glfw vk-bootstrap VulkanMemoryAllocator imgui glm)
# Общий каркас Vulkan и ImGui для лабораторных работ.
add_library(cg_framework STATIC source/graphics_internal.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
target_include_directories(cg_framework PUBLIC source ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(cg_framework PUBLIC glfw Vulkan::Vulkan vk-bootstrap::vk-bootstrap GPUOpen::VulkanMemoryAllocator glm::glm)
target_compile_features(cg_framework PUBLIC cxx_std_20)
target_compile_definitions(cg_framework PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_FORCE_RADIANS)
add_executable(cg_lab1 source/main.cpp source/application.cpp)
if(APPLE)
    set_target_properties(cg_lab1 PROPERTIES MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER "edu.cg.lab1"
        MACOSX_BUNDLE_BUNDLE_NAME "CG Lab 1")
endif()
target_link_libraries(cg_lab1 PRIVATE cg_framework)
target_compile_definitions(cg_lab1 PRIVATE
    CG_SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders")
if(MSVC)
    target_compile_options(cg_lab1 PRIVATE /W4)
else()
    target_compile_options(cg_lab1 PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()
set(SHADER_BINARIES)
# Компилируем GLSL-шейдеры в SPIR-V при сборке.
foreach(SHADER octahedron.vert octahedron.frag)
    set(SPV "${CMAKE_CURRENT_BINARY_DIR}/shaders/${SHADER}.spv")
    add_custom_command(OUTPUT "${SPV}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}" -o "${SPV}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}" VERBATIM)
    list(APPEND SHADER_BINARIES "${SPV}")
endforeach()
add_custom_target(shaders DEPENDS ${SHADER_BINARIES})
add_dependencies(cg_lab1 shaders)
