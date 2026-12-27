#version 450

// The VR menu: one textured rectangle.
layout(push_constant) uniform Panel { mat4 mvp; vec2 half_size; } panel;
layout(location = 0) out vec2 out_uv;

void main() {
    const vec2 corners[6] = vec2[](vec2(0, 0), vec2(0, 1), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(1, 0));
    out_uv = corners[gl_VertexIndex];
    gl_Position = panel.mvp * vec4((out_uv.x * 2.0 - 1.0) * panel.half_size.x, (1.0 - out_uv.y * 2.0) * panel.half_size.y, 0.0, 1.0);
}
