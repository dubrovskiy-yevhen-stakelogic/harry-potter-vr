#version 450
#extension GL_GOOGLE_include_directive : require
#include "wood_reflection.h"
#include "abyss_fog.h"

layout(set = 0, binding = 0) uniform sampler2DArray map_texture;
layout(set = 0, binding = 1) uniform sampler2D lightmap_texture;
layout(set = 0, binding = 7) uniform sampler2D wood_trace;

layout(location = 0) in vec2 in_uv;
layout(location = 1) flat in uint in_texture_layer;
layout(location = 2) flat in uint in_polygon_flags;
layout(location = 3) in vec3 in_light;
layout(location = 4) in vec2 in_lightmap_uv;
layout(location = 5) flat in uint in_has_lightmap;
layout(location = 6) in vec3 in_world_position;
layout(location = 7) flat in float in_actor_opacity;
layout(location = 8) flat in float in_surface_time;

layout(location = 0) out vec4 out_color;

const uint PF_MASKED = 0x00000002u;

// Indexed meshes (quest_mesh_cache_gpu.inl): what their faces never have is left out, the rest gives the same bits.
layout(constant_id = 8) const bool MESH = false;   // no light map, floor, menu or sky room
layout(constant_id = 9) const bool FOG = true;     // the abyss of Lev_Tut1b
layout(constant_id = 11) const bool CUTOUT = true; // some faces are masked; without them nothing is discarded

// 0: trace here. 1 and 2: read the trace of the left or right eye that wood_trace.frag made at half size.
// 3: this pipeline never draws wood.
layout(constant_id = 0) const int WOOD_SOURCE = 0;
vec3 woodReflection(vec3 base){
    vec4 reflected;
    if(WOOD_SOURCE==0){
        reflected=woodTrace(in_world_position);
        return mix(base,reflected.rgb,reflected.a);
    }
    if(WOOD_SOURCE==3||history.wood_uv.w<=0.0)return base;
    vec2 uv=gl_FragCoord.xy*history.wood_uv.xy;
    if(WOOD_SOURCE==2)uv.x+=history.wood_uv.z;
    reflected=textureLod(wood_trace,uv,0.0); // colour already multiplied by its share
    return base*(1.0-reflected.a)+reflected.rgb;
}

// PF_Translucent: UE1 blends source + destination*(1-source) and brightens the finished
// picture afterwards. Here every surface is brightened first, so what it hides comes from the value
// before that step. It travels in alpha; the blended pipelines never write it to the target.
float translucentCover(vec3 source) {
    return (in_polygon_flags & 0x4u) != 0u ? clamp(dot(source, vec3(1.0/3.0)), 0.0, 1.0) : 0.0;
}

void main() {
    // Collision-only BSP ramps must not cover the authored stair treads.
    if (CUTOUT && (in_polygon_flags & 0x00000001u) != 0u) discard;
    bool ui=!MESH && (in_polygon_flags & 0x40000000u)!=0u;
    vec2 uv=ui?clamp(in_uv,vec2(0.5/256.0),vec2(255.5/256.0)):in_uv;
    // Fire.WetTexture stand-in: a slow whole-period ripple of about two texels.
    if ((in_polygon_flags & 0x02000000u)!=0u)
        uv+=vec2(sin(in_uv.y*25.1327+in_surface_time*2.2089),cos(in_uv.x*25.1327+in_surface_time*1.7671))*.008;
    vec4 color = texture(map_texture, vec3(uv, float(in_texture_layer)));
    if (!MESH && (in_polygon_flags & 0x08000000u)!=0u) {
        // Masked sky decals (Lev4_Sneak's moon) keep their cut-out.
        if ((in_polygon_flags & PF_MASKED) != 0u && color.a < 0.5) discard;
        // Lit sky rooms (Lev5_Final's rock, Lev4_Sneak's star sheets) keep their light map.
        if (in_has_lightmap != 0u) {
            vec4 sky_light = texture(lightmap_texture, in_lightmap_uv);
            color.rgb = pow(max(color.rgb * sky_light.rgb * (sky_light.a > 0.75 ? 1.75 : 3.5), vec3(0.0)), vec3(0.92));
        }
        out_color=vec4(color.rgb,(in_polygon_flags & 0x4u) != 0u ? translucentCover(color.rgb) : 1.0);
        return;
    }
    if (CUTOUT && (in_polygon_flags & PF_MASKED) != 0u && color.a < 0.5) {
        discard;
    }
    // PF_Unlit and light-less BSP faces show the plain texel, like the sky above.
    // The modulated pipeline computes 2*source*destination: 2.316 makes texel 128 neutral.
    if ((in_polygon_flags & 0x80000000u) != 0u && in_actor_opacity < 0.0) {
        bool modulated=(in_polygon_flags & 0x44u) == 0x40u;
        out_color=vec4(modulated ? min(color.rgb*2.316,vec3(1.0)) : color.rgb*(FOG ? abyssFogVisibility() : 1.0),translucentCover(color.rgb));
        return;
    }
    // The lightmap alpha says which range the cache was baked
    // with: 255 is the legacy clamp at 1.0, 128 the 2.0 range that keeps
    // UE1's highlights instead of flattening them. Alpha is linear even in
    // an sRGB format, and every tile of one cache carries the same value,
    // so bilinear filtering never mixes the two.
    vec4 lightmap_sample = MESH ? vec4(0.0) : texture(lightmap_texture, in_lightmap_uv);
    vec3 lighting = !MESH && in_has_lightmap != 0u
        ? lightmap_sample.rgb * (lightmap_sample.a > 0.75 ? 1.0 : 2.0)
        : in_light;
    if (ui) {
        out_color=vec4(color.rgb*in_light,1.0);
        return;
    }
    const float fog_visibility = FOG ? abyssFogVisibility() : 1.0;
    // UE1 applies its display brightness/gamma after texture * lightmap.
    // The Quest swapchain is sRGB, but without this pass the upper half of
    // the Great Hall histogram is substantially darker than the PC capture.
    // Keep saturation untouched: Quest is already more saturated than PC.
    vec3 linear_color = max(color.rgb * lighting, vec3(0.0));
    // 1.35 -> 1.75. Measured against the retail capture of
    // Lev2_HogFront: our lit stone and foliage came out 13-33% darker than
    // the original, while the sky - which returns above, before this
    // exposure - matched it exactly, so the whole deficit is in the lit
    // path. The authored light data was ruled out first: reading HP1's
    // LightRadiusInner and dropping incidence on every LE_NonIncidence
    // light (not only the dark ones) moved the picture by under 1%.
    const float ue1_exposure = 1.75;
    const float ue1_display_gamma = 0.92;
    linear_color = pow(linear_color * ue1_exposure,
                       vec3(ue1_display_gamma));
    if (in_actor_opacity >= 0.0) {
        out_color=vec4(linear_color,in_actor_opacity);
    } else if ((in_polygon_flags & 0x20000000u)!=0u) {
        out_color=vec4(mix(linear_color,vec3(0.55,0.75,1.0),0.45),0.48);
    } else {
        bool wood=!MESH && (in_polygon_flags & 0x10000000u)!=0u;
        out_color=vec4(wood?woodReflection(linear_color):linear_color,
                       wood?.25:translucentCover(color.rgb*lighting));
    }
    out_color.rgb *= fog_visibility;
}
