#version 450

// Порядок полей совпадает со структурой Scene и основными шейдерами.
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
layout(location = 3) in uint isFloor;

void main() {
    // Поворачиваем октаэдр, оставляем пол на месте и смотрим на сцену со стороны света.
    vec4 world = vec4(position, 1.0);
    if (isFloor == 0u) world = scene.model * world;
    gl_Position = scene.lightViewProjection * world;
}
