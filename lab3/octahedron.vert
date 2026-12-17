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
} scene;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
// Передаём позицию и нормаль для расчёта света между вершинами.
layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) in vec2 uv;
layout(location = 2) out vec2 textureUv;

void main() {
    // В ЛР №3 поворачиваем вершину и её нормаль. Передаём исходные UV.
    mat4 model = scene.model;
    vec4 rotated = model * vec4(position, 1.0);
    gl_Position = scene.viewProjection * rotated;
    worldPosition = rotated.xyz;
    worldNormal = mat3(model) * normal;
    textureUv = uv;
}
