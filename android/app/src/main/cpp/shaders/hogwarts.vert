#version 450

layout(push_constant) uniform EyeTransform {
    mat4 view_projection;
    vec4 dark_position_radius[2];
    vec4 dark_color_strength[2];
} eye;

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in uint in_texture_layer;
layout(location = 3) in uint in_polygon_flags;
layout(location = 4) in uint in_packed_light;
layout(location = 5) in vec2 in_lightmap_uv;
layout(location = 6) in uint in_has_lightmap;

// The variants of this shader draw on top of each other with equal depth.
invariant gl_Position;
layout(location = 0) out vec2 out_uv;
layout(location = 1) flat out uint out_texture_layer;
layout(location = 2) flat out uint out_polygon_flags;
layout(location = 3) out vec3 out_light;
layout(location = 4) out vec2 out_lightmap_uv;
layout(location = 5) flat out uint out_has_lightmap;
layout(location = 6) out vec3 out_world_position;
layout(location = 7) flat out float out_actor_opacity;
layout(location = 8) flat out float out_surface_time;

// Indexed meshes (quest_mesh_cache_gpu.inl) set these; everything else keeps the defaults.
layout(constant_id = 8) const bool MESH = false;       // no light map, menu or sky room: the outputs for them are unused
layout(constant_id = 10) const bool DARK_LIGHTS = true; // a mover may be in reach of a subtractive light
layout(constant_id = 1) const uint SKIPPED_FLAGS = 1u; // faces another pass draws

void main() {
    gl_Position = eye.view_projection * vec4(in_position, 1.0);
    if (!MESH && (in_polygon_flags & 0x08000000u)!=0u) {
        gl_Position=eye.view_projection*vec4(in_position+eye.dark_position_radius[0].xyz,1.0);
        gl_Position.z=gl_Position.w*0.99999;
    }
    // Collision-only and separately blended faces never reach the rasterizer.
    if ((in_polygon_flags & SKIPPED_FLAGS) != 0u) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    out_uv = in_uv;
    out_texture_layer = in_texture_layer;
    // Slot 1 colour is the surface clock when no light uses it: seconds, fire frame.
    out_surface_time = eye.dark_position_radius[1].w <= 0.0 ? eye.dark_color_strength[1].x : 0.0;
    if (eye.dark_position_radius[1].w <= 0.0 && (in_polygon_flags & 0x01000000u) != 0u)
        out_texture_layer += uint(eye.dark_color_strength[1].y);
    // PF_AutoUPan/VPan: such faces are lightmapped or unlit, packed_light carries their zone speed.
    if ((in_polygon_flags & 0x600u) != 0u && (in_has_lightmap != 0u || (in_polygon_flags & 0x88000000u) != 0u))
        out_uv += vec2(float(int(in_packed_light << 16u) >> 16), float(int(in_packed_light) >> 16)) *
                  (out_surface_time / 2048.0);
    out_polygon_flags = in_polygon_flags;
    out_actor_opacity = eye.dark_position_radius[1].w < 0.0 ? clamp(-eye.dark_position_radius[1].w, 0.0, 1.0) : -1.0;
    out_lightmap_uv = MESH ? vec2(0.0) : in_lightmap_uv;
    out_has_lightmap = MESH ? 0u : in_has_lightmap;
    out_world_position = MESH ? vec3(0.0) : in_position; // Reflective BSP is already world-space.
    out_light = vec3(
        float(in_packed_light & 0xffu),
        float((in_packed_light >> 8u) & 0xffu),
        float((in_packed_light >> 16u) & 0xffu)) * (1.25 / 255.0);
    if (!MESH && (in_polygon_flags & 0x40000000u)!=0u) out_light /= 1.25;
    else if (DARK_LIGHTS && (MESH || in_has_lightmap == 0u)) {
        // Authored subtractive lights follow world positions on moving brushes.
        // Their centers are already in this brush's rigid local coordinate frame.
        // Non-movers/UI receive zero radii; BSP darkness is baked into its atlas.
        for (int i = 0; i < 2; ++i) {
            vec4 source = eye.dark_position_radius[i];
            vec4 color = eye.dark_color_strength[i];
            if (source.w <= 0.0) continue;
            float ratio = distance(in_position, source.xyz) / source.w;
            if (ratio >= 1.0) continue;
            float falloff;
            if (color.w < 0.0) {
                falloff = clamp((1.0 + 2.0 * ratio * ratio * ratio - 3.0 * ratio * ratio) /
                                max(ratio, 0.0001), 0.0, 1.0) * 1.55;
            } else {
                float linear = 1.0 - ratio;
                falloff = linear * linear * 1.85;
            }
            out_light -= color.rgb * (abs(color.w) * falloff);
        }
        out_light = max(out_light, vec3(0.0));
    }
}
