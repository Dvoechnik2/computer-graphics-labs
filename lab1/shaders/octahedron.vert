#version 450

layout(push_constant) uniform DrawData {
    mat4 mvp;
    vec4 tint;
} drawData;
layout(location = 0) out vec3 vertexColor;

// Шесть вершин на осях; каждая тройка индексов задаёт грань.
const vec3 positions[6] = vec3[](
    vec3(1,0,0), vec3(-1,0,0), vec3(0,1,0),
    vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1)
);
const int indices[24] = int[](
    2,4,0, 2,1,4, 2,5,1, 2,0,5,
    3,0,4, 3,4,1, 3,1,5, 3,5,0
);

void main() {
    vec3 position = positions[indices[gl_VertexIndex]];
    gl_Position = drawData.mvp * vec4(position, 1.0);
    // Получаем RGB из локальных координат и умножаем на выбранный цвет.
    vertexColor = ((position + 1.0) * 0.5) * drawData.tint.rgb;
}
