#version 450

// UE1 ParticleFX billboards (quest_particle_render.h).
// One shader, three pipelines selected by the blend-mode specialization
// constant; destination alpha (the SSR mask) is preserved by every pipeline.
//   0 translucent  STY_Translucent  blend ONE, ONE_MINUS_SRC_COLOR
//   1 modulated    STY_Modulated    blend DST_COLOR, SRC_COLOR (2x modulate, 0.5 = neutral)
//   2 alpha        STY_Normal/Masked blend SRC_ALPHA, ONE_MINUS_SRC_ALPHA (palette index 0 masked)
layout(constant_id = 0) const uint kBlendMode = 0u;

layout(set = 0, binding = 0) uniform sampler2DArray map_texture;

layout(location = 0) in vec2 in_uv;
layout(location = 1) in vec4 in_tint;
layout(location = 2) flat in uint in_texture_layer;
layout(location = 0) out vec4 out_color;

void main() {
    vec4 texel = texture(map_texture, vec3(in_uv, float(in_texture_layer)));
    float alpha = clamp(in_tint.a, 0.0, 1.0);
    if (kBlendMode == 1u) {
        // The texture is sampled as sRGB: palette value 128, retail's "no change", arrives as 0.216.
        vec3 colour = min(texel.rgb * in_tint.rgb * 2.316, vec3(1.0));
        out_color = vec4(mix(vec3(0.5), colour, alpha), 1.0);
    } else if (kBlendMode == 2u) {
        float coverage = texel.a * alpha;
        if (coverage < 0.004) discard;
        out_color = vec4(texel.rgb * in_tint.rgb, coverage);
    } else {
        out_color = vec4(texel.rgb * in_tint.rgb * alpha, 1.0);
    }
}
