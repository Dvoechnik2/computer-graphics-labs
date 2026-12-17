# Запуск ЛР №4

Выполняйте команды на macOS из общей папки проекта `КГ`. Нужны CMake 3.24+, компилятор C++20 и Vulkan SDK с `glslc`. ЛР №4 использует Vulkan 1.3 с поддержкой Dynamic Rendering.

```bash
export VULKAN_SDK="${VULKAN_SDK:-$HOME/Library/Caches/cg-lab1/VulkanSDK/macOS}"
export VK_DRIVER_FILES="$VULKAN_SDK/share/vulkan/icd.d/MoltenVK_icd.json"
export VK_ADD_LAYER_PATH="$VULKAN_SDK/share/vulkan/explicit_layer.d"
build="$HOME/Library/Caches/cg-labs/build"
cmake -S . -B "$build"
cmake --build "$build" --target cg_lab4 --parallel 4
"$build/cg_lab4"
```

Если SDK установлен в другом месте, задайте путь к его папке `macOS` в `VULKAN_SDK`.
