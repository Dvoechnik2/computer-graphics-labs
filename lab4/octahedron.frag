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

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(set = 0, binding = 1) uniform sampler2D albedoTexture;
layout(location = 2) in vec2 textureUv;
layout(set = 0, binding = 2) uniform sampler2DShadow shadowMap;
layout(location = 3) in vec4 lightPosition;
layout(location = 4) flat in uint floorSurface;
layout(location = 0) out vec4 color;

void main() {
    // Берём основной цвет фото по UV.
    vec3 albedo = texture(albedoTexture, textureUv).rgb;
    // Задаём полу однотонный цвет, чтобы тень была заметнее.
    if (floorSurface != 0u) albedo = vec3(0.29, 0.34, 0.39);
    // Приводим нормаль к единичной длине после интерполяции.
    vec3 n = normalize(worldNormal);
    // Меняем знак направления лучей, чтобы получить вектор к свету.
    vec3 l = normalize(-scene.lightDirection.xyz);
    vec3 v = normalize(scene.eye.xyz - worldPosition);
    // Считаем диффузный свет по углу падения. На обратной стороне берём ноль.
    float diffuse = max(dot(n, l), 0.0);
    float highlight = 0.0;
    // Блик считаем только там, куда падает прямой свет.
    if (diffuse > 0.0) {
        // Находим направление между светом и камерой. Показатель блеска сужает блик.
        vec3 h = normalize(l + v);
        highlight = pow(max(dot(n, h), 0.0), scene.specularGloss.w);
    }
    // Складываем рассеянный, диффузный свет и блик.
    vec3 direct = scene.lightColor.rgb * scene.lightColor.a;
    // Переводим XY из диапазона [-1, 1] в UV. Глубина Vulkan уже лежит в [0, 1].
    vec3 projected = lightPosition.xyz / lightPosition.w;
    projected.xy = projected.xy * 0.5 + 0.5;
    // Затемняем прямой свет внутри области карты, сохраняя рассеянный.
    if (all(greaterThanEqual(projected, vec3(0.0))) && all(lessThan(projected, vec3(1.0)))) {
        direct *= texture(shadowMap, projected);
    }
    vec3 lit = scene.ambient.rgb * albedo
             + direct * (diffuse * albedo + highlight * scene.specularGloss.rgb);
    color = vec4(lit, 1.0);
}
