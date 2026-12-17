#version 450

// Читаем параметры в том же порядке, в котором C++ записал Scene.
layout(set = 0, binding = 0, std140) uniform Scene {
    mat4 viewProjection;
    mat4 model;
    vec4 eye;
    vec4 specularGloss;
    vec4 ambient;
    vec4 lightDirection;
    vec4 lightColor;
    mat4 lightViewProjection;
} scene;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
// Передаём позицию и нормаль для расчёта света между вершинами.
layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) in vec2 uv;
layout(location = 2) out vec2 textureUv;
layout(location = 3) in uint isFloor;
layout(location = 3) out vec4 lightPosition;
layout(location = 4) flat out uint floorSurface;

void main() {
    // У октаэдра поворачиваем вершину и её нормаль, сохраняя исходные UV.
    // Пол оставляем на месте. Для обеих фигур считаем координаты в пространстве света.
    mat4 model = isFloor == 0u ? scene.model : mat4(1.0);
    floorSurface = isFloor;
    vec4 rotated = model * vec4(position, 1.0);
    gl_Position = scene.viewProjection * rotated;
    worldPosition = rotated.xyz;
    worldNormal = mat3(model) * normal;
    textureUv = uv;
    lightPosition = scene.lightViewProjection * rotated;
}
