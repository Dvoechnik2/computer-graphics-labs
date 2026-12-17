cmake_minimum_required(VERSION 3.24)
project(cg_labs LANGUAGES C CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
if(POLICY CMP0168)
    cmake_policy(SET CMP0168 NEW)
endif()

add_subdirectory(lab1 EXCLUDE_FROM_ALL)

include(FetchContent)
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG f0569113c93ad095470c54bf34a17b36646bbbb5 UPDATE_DISCONNECTED TRUE)
FetchContent_MakeAvailable(stb)
configure_file(lab3/meme.jpg assets3/meme.jpg COPYONLY)

# Каждая лабораторная собирает своё приложение поверх каркаса ЛР №1.
foreach(lab IN ITEMS 2 3 4)
    set(target cg_lab${lab})
    set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/shaders${lab}")
    set(shader_target vulkan1.1)
    set(shaders lab${lab}/octahedron.vert lab${lab}/octahedron.frag)
    add_executable(${target} lab1/source/main.cpp lab${lab}/application.cpp)
    target_include_directories(${target} PRIVATE lab2)
    target_link_libraries(${target} PRIVATE cg_framework)
    target_compile_definitions(${target} PRIVATE
        CG_WINDOW_TITLE="CG Lab ${lab} - Octahedron - Variant 2" CG_SHADER_DIR="${shader_dir}")
    if(lab GREATER_EQUAL 3)
        target_sources(${target} PRIVATE lab3/texture.cpp)
        target_include_directories(${target} PRIVATE lab3 ${stb_SOURCE_DIR})
        target_compile_definitions(${target} PRIVATE CG_TEXTURE_FILE="${CMAKE_CURRENT_BINARY_DIR}/assets3/meme.jpg")
    endif()
    if(lab EQUAL 4)
        set(shader_target vulkan1.3)
        list(APPEND shaders lab4/shadow.vert)
        target_sources(${target} PRIVATE lab4/shadow.cpp)
        target_compile_definitions(${target} PRIVATE CG_SHADOWS=1)
    endif()

    # Компилируем GLSL каждой работы в отдельный каталог сборки.
    set(shader_binaries)
    foreach(shader IN LISTS shaders)
        set(source "${CMAKE_CURRENT_SOURCE_DIR}/${shader}")
        get_filename_component(shader_name "${shader}" NAME)
        set(binary "${shader_dir}/${shader_name}.spv")
        add_custom_command(OUTPUT "${binary}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${shader_dir}"
            COMMAND "${Vulkan_GLSLC_EXECUTABLE}" --target-env=${shader_target} "${source}" -o "${binary}"
            DEPENDS "${source}" VERBATIM)
        list(APPEND shader_binaries "${binary}")
    endforeach()
    add_custom_target(${target}_shaders DEPENDS ${shader_binaries})
    add_dependencies(${target} ${target}_shaders)
endforeach()
