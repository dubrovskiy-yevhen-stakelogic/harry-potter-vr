#version 450
// Vertex half of world_surface.h: hogwarts.vert for faces with a light map and no other style.

layout(push_constant) uniform EyeTransform {
    mat4 view_projection;
} eye;

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in uint in_texture_layer;
layout(location = 5) in vec2 in_lightmap_uv;

layout(location = 0) out vec2 out_uv;
layout(location = 1) flat out uint out_texture_layer;
layout(location = 4) out vec2 out_lightmap_uv;

// Edges shared with faces drawn by hogwarts.vert must not open.
invariant gl_Position;

void main() {
    gl_Position = eye.view_projection * vec4(in_position, 1.0);
    out_uv = in_uv;
    out_texture_layer = in_texture_layer;
    out_lightmap_uv = in_lightmap_uv;
}
