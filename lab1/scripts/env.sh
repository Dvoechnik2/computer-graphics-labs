#!/usr/bin/env bash
# Пути к проекту и сборке. На Mac сборка хранится вне iCloud.
LAB1_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LAB1_BUILD_DIR="$LAB1_ROOT/build"
if [[ "$(uname -s)" == Darwin ]]; then
    LAB1_BUILD_DIR="$HOME/Library/Caches/cg-lab1/build"
    export VULKAN_SDK="${VULKAN_SDK:-$HOME/Library/Caches/cg-lab1/VulkanSDK/macOS}"
    if [[ ! -x "$VULKAN_SDK/bin/glslc" ]]; then
        echo 'Не найден Vulkan SDK. Укажите путь к его папке macOS в VULKAN_SDK.' >&2
        return 1
    fi
    # MoltenVK позволяет запускать Vulkan на macOS.
    export DYLD_LIBRARY_PATH="$VULKAN_SDK/lib${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}"
    export VK_DRIVER_FILES="$VULKAN_SDK/share/vulkan/icd.d/MoltenVK_icd.json"
    export VK_LAYER_PATH="$VULKAN_SDK/share/vulkan/explicit_layer.d"
fi
if [[ -n "${VULKAN_SDK:-}" ]]; then export PATH="$VULKAN_SDK/bin:$PATH"; fi
