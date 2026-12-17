#version 450

// Читаем параметры в том же порядке, в котором C++ записал Scene.
layout(set = 0, binding = 0, std140) uniform Scene {
    mat4 viewProjection;
    vec4 eye;
    vec4 albedo;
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

void main() {
    // Умножаем мировую позицию на матрицы вида и проекции.
    // Передаём исходную позицию и нормаль для освещения.
    gl_Position = scene.viewProjection * vec4(position, 1.0);
    worldPosition = position;
    worldNormal = normal;
}
