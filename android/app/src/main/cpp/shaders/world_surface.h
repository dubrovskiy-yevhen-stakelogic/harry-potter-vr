// The light-mapped path of hogwarts.frag alone, for the static world (quest_static_world_gpu.inl):
// faces with a light map and no other style, WORLD_MASKED 1 with the alpha test, WORLD_FOG 1 with the
// abyss fog of map 1. Must give the same bits as hogwarts.frag: a change of exposure, gamma, light
// range or fog belongs in both. Its own vertex shader (world_surface.vert) feeds it: with
// hogwarts.vert, whose light loop nobody reads here, the NVIDIA compiler crashed.
#if WORLD_FOG
#include "abyss_fog.h"
#endif

layout(set = 0, binding = 0) uniform sampler2DArray map_texture;
layout(set = 0, binding = 1) uniform sampler2D lightmap_texture;

layout(location = 0) in vec2 in_uv;
layout(location = 1) flat in uint in_texture_layer;
layout(location = 4) in vec2 in_lightmap_uv;

layout(location = 0) out vec4 out_color;

void main() {
    vec4 color = texture(map_texture, vec3(in_uv, float(in_texture_layer)));
#if WORLD_MASKED
    if (color.a < 0.5) discard;
#endif
    vec4 lightmap_sample = texture(lightmap_texture, in_lightmap_uv);
    vec3 lighting = lightmap_sample.rgb * (lightmap_sample.a > 0.75 ? 1.0 : 2.0);
    vec3 linear_color = max(color.rgb * lighting, vec3(0.0));
    out_color = vec4(pow(linear_color * 1.75, vec3(0.92)), 0.0);
#if WORLD_FOG
    out_color.rgb *= abyssFogVisibility();
#endif
}
