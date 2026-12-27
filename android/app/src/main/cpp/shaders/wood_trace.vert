#version 450

layout(push_constant) uniform EyeTransform { mat4 view_projection; } eye;
layout(location = 0) in vec3 in_position;
layout(location = 0) out vec3 out_world_position;

void main() {
    gl_Position = eye.view_projection * vec4(in_position, 1.0);
    out_world_position = in_position;
}
