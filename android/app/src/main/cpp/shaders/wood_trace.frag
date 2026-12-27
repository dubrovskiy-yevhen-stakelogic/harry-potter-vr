#version 450
#extension GL_GOOGLE_include_directive : require
#include "wood_reflection.h"

layout(location = 0) in vec3 in_world_position;
layout(location = 0) out vec4 out_color;

void main() {
    vec4 reflected = woodTrace(in_world_position);
    out_color = vec4(reflected.rgb * reflected.a, reflected.a);
}
