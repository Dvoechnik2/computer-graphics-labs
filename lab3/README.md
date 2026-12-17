# Запуск ЛР №3

Откройте терминал в общей папке `КГ`. Нужны CMake 3.24+, компилятор C++20 и Vulkan SDK с `glslc`. При первой сборке CMake загрузит библиотеки.

```bash
export VULKAN_SDK="${VULKAN_SDK:-$HOME/Library/Caches/cg-lab1/VulkanSDK/macOS}"
export VK_DRIVER_FILES="$VULKAN_SDK/share/vulkan/icd.d/MoltenVK_icd.json"
export VK_ADD_LAYER_PATH="$VULKAN_SDK/share/vulkan/explicit_layer.d"
build="$HOME/Library/Caches/cg-labs/build"
cmake -S . -B "$build"
cmake --build "$build" --target cg_lab3 --parallel 4
"$build/cg_lab3"
```

Если SDK установлен в другом месте, укажите путь к его папке `macOS` в `VULKAN_SDK`.

В разделе **Rotation** ползунок **Angle** поворачивает фигуру вручную, а **Auto rotate** включает непрерывное вращение.
