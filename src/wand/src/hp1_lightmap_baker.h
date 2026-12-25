#pragma once
#include "hp1_zone_ambient.h"
#include "hpvr/hp1_authored_environment.h"
#include <initializer_list>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace hpvr::wand::detail {
// Shared CPU-only lightmap preparation. Atlas packing and positive-light
// arithmetic intentionally retain the existing prepared-cache byte layout.
constexpr std::uint32_t kLightmapGutter{1};

[[nodiscard]] inline float dot(Hp1BspVector a, Hp1BspVector b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] inline Hp1BspVector cross(Hp1BspVector a, Hp1BspVector b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

[[nodiscard]] inline std::optional<Hp1BspVector>
solve_plane_coordinates(Hp1BspVector u, Hp1BspVector v, Hp1BspVector n, float u_value,
                        float v_value, float n_value) {
    const auto vx_n = cross(v, n);
    const auto nx_u = cross(n, u);
    const auto ux_v = cross(u, v);
    const float determinant = dot(u, vx_n);
    if (!std::isfinite(determinant) || std::abs(determinant) < 1.0e-10F) {
        return std::nullopt;
    }
    const float inverse = 1.0F / determinant;
    return Hp1BspVector{(u_value * vx_n.x + v_value * nx_u.x + n_value * ux_v.x) * inverse,
                        (u_value * vx_n.y + v_value * nx_u.y + n_value * ux_v.y) * inverse,
                        (u_value * vx_n.z + v_value * nx_u.z + n_value * ux_v.z) * inverse};
}

[[nodiscard]] inline std::array<float, 3> hsb_light_color(std::uint8_t hue,
                                                          std::uint8_t saturation) {
    const float h = static_cast<float>(hue) * 6.0F / 255.0F;
    const float s = 1.0F - static_cast<float>(saturation) / 255.0F;
    const float x = s * (1.0F - std::abs(std::fmod(h, 2.0F) - 1.0F));
    std::array<float, 3> rgb{};
    if (h < 1.0F)
        rgb = {s, x, 0.0F};
    else if (h < 2.0F)
        rgb = {x, s, 0.0F};
    else if (h < 3.0F)
        rgb = {0.0F, s, x};
    else if (h < 4.0F)
        rgb = {0.0F, x, s};
    else if (h < 5.0F)
        rgb = {x, 0.0F, s};
    else
        rgb = {s, 0.0F, x};
    for (float &channel : rgb)
        channel += 1.0F - s;
    return rgb;
}

[[nodiscard]] inline std::uint8_t encode_linear(float value) noexcept {
    value = std::clamp(value, 0.0F, 1.0F);
    const float srgb =
        value <= 0.0031308F ? value * 12.92F : 1.055F * std::pow(value, 1.0F / 2.4F) - 0.055F;
    return static_cast<std::uint8_t>(std::lround(srgb * 255.0F));
}

inline bool IsDarkLight(const Hp1ActorVisual &actor) noexcept {
    for (const auto &property : actor.serialized_properties) {
        constexpr std::string_view name = "bDarkLight";
        if (property.name.size() != name.size())
            continue;
        bool same = true;
        for (std::size_t i = 0; i < name.size(); ++i) {
            const auto fold = [](char c) {
                return c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : c;
            };
            same = same && fold(property.name[i]) == fold(name[i]);
        }
        if (same && property.boolean_value_serialized)
            return property.boolean_value;
    }
    return false;
}
struct LightSource {
    const Hp1ActorVisual *actor{};
    bool dark{};
};
using LightSources = std::map<std::int32_t, LightSource>;
inline LightSources GatherLightSources(const Hp1ActorVisualCensus &actors) {
    LightSources result;
    for (const auto &actor : actors.actors)
        // A TriggerLight is switched by scripts: the renderer adds it at run time
        // (quest_surface_pass.inl), so the static light map never contains it.
        if (actor.location_serialized && actor.light_brightness > 0 && actor.light_radius > 0 &&
            actor.qualified_class_name != "Engine.TriggerLight")
            result.emplace(actor.actor_reference, LightSource{&actor, IsDarkLight(actor)});
    return result;
}
struct LightmapPlacement {
    std::uint32_t x{};
    std::uint32_t y{};
    std::int32_t surface{-1};
};

struct LightmapLayout {
    std::uint32_t size{};
    std::vector<LightmapPlacement> placements;
};
inline LightmapLayout MakeLightmapLayout(const Hp1BspTopology &topology,
                                         const Hp1BspTriangleMesh &mesh,
                                         std::size_t selected_count) {
    LightmapLayout layout;
    if (selected_count > mesh.triangles.size())
        throw std::runtime_error("lightmap triangle span is invalid");
    auto &placements = layout.placements;
    placements.resize(topology.light_maps.size());
    for (std::size_t index = 0; index < selected_count; ++index) {
        const auto &triangle = mesh.triangles[index];
        if (triangle.surface_index >= topology.surfaces.size())
            throw std::runtime_error("invalid lightmap surface");
        const auto &surface = topology.surfaces[triangle.surface_index];
        if (surface.light_map_index >= 0) {
            if (static_cast<std::size_t>(surface.light_map_index) >= placements.size())
                throw std::runtime_error("invalid surface lightmap index");
            placements[static_cast<std::size_t>(surface.light_map_index)].surface =
                static_cast<std::int32_t>(triangle.surface_index);
        }
    }
    for (std::size_t index = 0; index < placements.size(); ++index) {
        if (placements[index].surface < 0)
            continue;
        const auto &light_map = topology.light_maps[index];
        if (light_map.u_clamp <= 0 || light_map.v_clamp <= 0 || light_map.u_clamp > 4096 ||
            light_map.v_clamp > 4096)
            throw std::runtime_error("invalid lightmap dimensions");
    }
    // Shelf packing over `order`; placements are written only for the atlas
    // size that fits.
    const auto shelf_pack = [&](const std::vector<std::size_t> &order,
                                std::initializer_list<std::uint32_t> sizes) {
        for (const std::uint32_t atlas_size : sizes) {
            std::uint32_t cursor_x = kLightmapGutter;
            std::uint32_t cursor_y = kLightmapGutter;
            std::uint32_t row_height = 0;
            bool fits = true;
            for (const auto index : order) {
                const auto &light_map = topology.light_maps[index];
                const auto width = static_cast<std::uint32_t>(light_map.u_clamp) + kLightmapGutter * 2U;
                const auto height =
                    static_cast<std::uint32_t>(light_map.v_clamp) + kLightmapGutter * 2U;
                if (width + 1U > atlas_size || height + 1U > atlas_size) {
                    fits = false;
                    break;
                }
                if (cursor_x + width > atlas_size) {
                    cursor_x = kLightmapGutter;
                    cursor_y += row_height;
                    row_height = 0;
                }
                if (cursor_y + height > atlas_size) {
                    fits = false;
                    break;
                }
                placements[index].x = cursor_x + kLightmapGutter;
                placements[index].y = cursor_y + kLightmapGutter;
                cursor_x += width;
                row_height = std::max(row_height, height);
            }
            if (fits)
                return atlas_size;
        }
        return 0U;
    };
    std::vector<std::size_t> order;
    for (std::size_t index = 0; index < placements.size(); ++index)
        if (placements[index].surface >= 0)
            order.push_back(index);
    // Light maps in index order, as every existing cook was packed.
    layout.size = shelf_pack(order, {512U, 1024U, 2048U});
    if (layout.size == 0) {
        // An atlas the index-order shelf pack cannot
        // fit in 2048x2048 is packed tallest-first (height, then width, then
        // index) before falling back to 4096. Atlases that fit 2048 in index
        // order (every shipped map) keep their layout; Lev2_RemChase drops from
        // a 4096 atlas at 5 % use. Build and repair share this function, so a
        // map's cook and its load-time repair always agree.
        std::vector<std::size_t> tallest = order;
        std::ranges::stable_sort(tallest, [&](std::size_t a, std::size_t b) {
            const auto &la = topology.light_maps[a];
            const auto &lb = topology.light_maps[b];
            if (la.v_clamp != lb.v_clamp)
                return la.v_clamp > lb.v_clamp;
            return la.u_clamp > lb.u_clamp;
        });
        layout.size = shelf_pack(tallest, {512U, 1024U, 2048U});
        if (layout.size == 0)
            layout.size = shelf_pack(order, {4096U});
    }
    if (layout.size == 0) {
        throw std::runtime_error("BSP light maps do not fit the 4096 atlas cap");
    }

    return layout;
}
using LightmapPixels = std::vector<std::array<std::uint8_t, 4>>;
// Empirical gain on a light's direct contribution. Measured against
// the retail engine's own output (software renderer, shipped Brightness 0.400)
// on Lev2_HogFront: normalised to the unlit sky, retail warm stone runs from
// 0.120 of sky in shadow to 1.016 in full light - a span of 8.5x - while the
// 1.55 gain with the full authored zone ambient gave 0.200..0.773, a span of
// 3.9x. The scene read flat and grey because the ambient floor was about twice
// what the original carries and the direct term about a third short: in the
// retail image the ambient is 9.8% of a fully lit surface, here it was 23%.
// This gain and kZoneAmbientScale (hp1_authored_environment.h) were moved
// together; neither is meaningful without the other.
inline constexpr float kDirectLightGain = 2.45F;
// The lightmap is an 8-bit sRGB atlas, so a texel used to clamp at
// 1.0 - and that clamp is what capped our highlights. Against the retail
// capture our brightest stone reached 0.773 of sky where the original reaches
// 1.016, and raising the direct gain by 58% moved that top end by only 9%,
// because those texels already sat at the clamp. Store lighting/kLightmapRange
// and let the shader multiply it back. The alpha channel records which range a
// cache was baked with - alpha stays linear even in an sRGB format - and 255
// means the legacy 1.0, so caches cooked before this keep rendering unchanged.
inline constexpr float kLightmapRange = 2.0F;
inline constexpr std::uint8_t kLightmapRangeAlpha = 128;

// One texel grid of a light map: world positions and the filtered shadow bits.
struct LightmapSampler {
    const Hp1BspTopology &topology;
    const Hp1LightMapIndex *light_map{};
    Hp1BspVector texture_u{}, texture_v{}, normal{}, unit_normal{};
    float base_u{}, base_v{}, plane{};
    std::size_t width{}, height{}, pitch{};

    LightmapSampler(const Hp1BspTopology &source, const LightmapPlacement &placement,
                    std::size_t map_index)
        : topology(source) {
        if (map_index >= topology.light_maps.size() || placement.surface < 0 ||
            static_cast<std::size_t>(placement.surface) >= topology.surfaces.size())
            throw std::runtime_error("invalid lightmap tile");
        light_map = &topology.light_maps[map_index];
        const auto &surface = topology.surfaces[static_cast<std::size_t>(placement.surface)];
        const auto valid = [](std::int32_t i, std::size_t size) {
            return i >= 0 && static_cast<std::size_t>(i) < size;
        };
        if (!valid(surface.base_point_index, topology.points.size()) ||
            !valid(surface.texture_u_vector_index, topology.vectors.size()) ||
            !valid(surface.texture_v_vector_index, topology.vectors.size()) ||
            !valid(surface.normal_vector_index, topology.vectors.size()) ||
            light_map->u_clamp <= 0 || light_map->v_clamp <= 0 || light_map->u_clamp > 4096 ||
            light_map->v_clamp > 4096 || !(light_map->u_scale > 0) || !(light_map->v_scale > 0) ||
            !std::isfinite(light_map->u_scale) || !std::isfinite(light_map->v_scale) ||
            light_map->data_offset < 0 || light_map->light_actor_index < -1)
            throw std::runtime_error("invalid lightmap sampling data");
        const auto &base = topology.points[static_cast<std::size_t>(surface.base_point_index)];
        texture_u = topology.vectors[static_cast<std::size_t>(surface.texture_u_vector_index)];
        texture_v = topology.vectors[static_cast<std::size_t>(surface.texture_v_vector_index)];
        normal = topology.vectors[static_cast<std::size_t>(surface.normal_vector_index)];
        const float normal_length = std::sqrt(std::max(dot(normal, normal), 1.0e-12F));
        unit_normal = {normal.x / normal_length, normal.y / normal_length,
                       normal.z / normal_length};
        base_u = dot(texture_u, base) + light_map->pan.x - 0.5F * light_map->u_scale;
        base_v = dot(texture_v, base) + light_map->pan.y - 0.5F * light_map->v_scale;
        plane = dot(normal, base);
        width = static_cast<std::size_t>(light_map->u_clamp);
        height = static_cast<std::size_t>(light_map->v_clamp);
        pitch = (width + 7U) / 8U;
        const std::size_t bytes_per_light = pitch * height;
        if (light_map->light_actor_index >= 0) {
            auto end = static_cast<std::size_t>(light_map->light_actor_index);
            const auto begin = end;
            while (end < topology.light_references.size() && topology.light_references[end] != 0)
                ++end;
            const auto offset = static_cast<std::size_t>(light_map->data_offset);
            if (end >= topology.light_references.size() || offset > topology.light_bits.size() ||
                end - begin > (topology.light_bits.size() - offset) / bytes_per_light)
                throw std::runtime_error("invalid lightmap visibility span");
        }
    }
    [[nodiscard]] bool HasDark(const LightSources &lights) const {
        for (auto i = light_map->light_actor_index;
             i >= 0 && topology.light_references[static_cast<std::size_t>(i)] != 0; ++i) {
            const auto found = lights.find(topology.light_references[static_cast<std::size_t>(i)]);
            if (found != lights.end() && found->second.dark) return true;
        }
        return false;
    }
    [[nodiscard]] std::optional<Hp1BspVector> World(std::size_t x, std::size_t y) const {
        return solve_plane_coordinates(
            texture_u, texture_v, normal,
            base_u + (static_cast<float>(x) + 0.5F) * light_map->u_scale,
            base_v + (static_cast<float>(y) + 0.5F) * light_map->v_scale, plane);
    }
    [[nodiscard]] float Visibility(std::size_t light_ordinal, int x, int y) const {
        static constexpr int kernel[3][3] = {{1, 2, 1}, {2, 4, 2}, {1, 2, 1}};
        int sum = 0;
        for (int ky = -1; ky <= 1; ++ky) {
            for (int kx = -1; kx <= 1; ++kx) {
                const int sx = std::clamp(x + kx, 0, light_map->u_clamp - 1);
                const int sy = std::clamp(y + ky, 0, light_map->v_clamp - 1);
                const auto byte = static_cast<std::size_t>(light_map->data_offset) +
                                  light_ordinal * pitch * height +
                                  static_cast<std::size_t>(sy) * pitch +
                                  static_cast<std::size_t>(sx >> 3);
                if ((topology.light_bits[byte] & (1U << static_cast<unsigned>(sx & 7))) != 0) {
                    sum += kernel[ky + 1][kx + 1];
                }
            }
        }
        return static_cast<float>(sum) / 16.0F;
    }
};

// Retail light merge, read from the owned Render.dll. A light map holds 7-bit
// display units (127 = full); the engine adds the lights in list order and saturates at every
// step, static ones first. A bDarkLight is subtracted with the same shade as a positive one.
inline constexpr float kRetailLightScale = 255.0F * 0.8214F / 127.0F;  // FGetHSV(.., 255) tops out at 0.8214
inline constexpr float kRetailAmbient = 19.2F / 127.0F;                // FGetHSV(.., 35)*64: the courtyards
inline constexpr float kDisplayExponent = 2.2F / 0.92F;                // lighting -> displayed brightness, hogwarts.frag

inline std::uint8_t LightByte(const Hp1ActorVisual &actor, std::string_view name,
                              std::uint8_t fallback) {
    for (const auto &property : actor.serialized_properties)
        if (property.kind == 1 && property.value.size() == 1 &&
            Hp1EnvironmentNameEquals(property.name, name))
            return property.value[0];
    return fallback;
}

struct LightShade {
    float falloff{}, angle{1.0F};  // this port's shade of a positive light is their product
    float retail{};  // the engine's shade, 0..1
    float distance{};
};
// delta = light - texel. LightEffect shapes: 8 StaticSpot, 12 Spotlight, 13 NonIncidence, 17 Cylinder.
inline LightShade ShadeLight(const Hp1ActorVisual &actor, float dx, float dy, float dz,
                             Hp1BspVector unit_normal) {
    LightShade result;
    const float squared = dx * dx + dy * dy + dz * dz;
    const float radius = static_cast<float>(actor.light_radius) * 25.0F;
    if (!(squared < radius * radius)) return result;
    result.distance = std::sqrt(std::max(squared, 1.0e-8F));
    const float ratio = result.distance / radius;
    const float curve = 1.0F + 2.0F * ratio * ratio * ratio - 3.0F * ratio * ratio;
    float falloff = std::min(curve / std::max(ratio, 1.0e-4F), 1.0F);
    float gain = 1.0F;
    if (actor.light_radius_inner_serialized) {
        // LightRadiusInner: the share of LightRadius that stays at full brightness.
        const float inner = static_cast<float>(actor.light_radius_inner) / 255.0F;
        const float shoulder = ratio <= inner || inner >= 1.0F
                                   ? 1.0F
                                   : 1.0F - (ratio - inner) / (1.0F - inner);
        const float clamped = std::clamp(shoulder, 0.0F, 1.0F);
        falloff = clamped * clamped * (3.0F - 2.0F * clamped);
        gain = 256.0F / (256.0F - static_cast<float>(actor.light_radius_inner));
    }
    const float angle = std::abs(
        (dx * unit_normal.x + dy * unit_normal.y + dz * unit_normal.z) / result.distance);
    const bool radial = actor.light_effect == 13;
    result.falloff = std::max(falloff, 0.0F);
    if (!radial) result.angle = angle;
    result.retail = std::min(gain * curve * (radial ? 1.0F : angle), 1.0F);
    if (actor.light_effect == 17) {
        result.angle = 1.0F;
        result.falloff = result.retail =
            std::max(0.0F, 1.0F - (dx * dx + dy * dy) / (radius * radius));
    } else if (actor.light_effect == 8 || actor.light_effect == 12) {
        constexpr float kTurn = 6.28318530718F / 65536.0F;
        const float pitch = static_cast<float>(actor.rotation_units[0]) * kTurn;
        const float yaw = static_cast<float>(actor.rotation_units[1]) * kTurn;
        const float along = -(dx * std::cos(pitch) * std::cos(yaw) +
                              dy * std::cos(pitch) * std::sin(yaw) + dz * std::sin(pitch)) /
                            result.distance;
        const float edge = 1.0F - static_cast<float>(LightByte(actor, "LightCone", 128)) / 256.0F;
        const float cone = along > edge ? (along - edge) / std::max(1.0F - edge, 1.0e-3F) : 0.0F;
        result.falloff *= cone * cone;
        result.retail *= cone * cone;
    }
    return result;
}

// What the dark lights of a texel leave of its lighting: the ratio of the displayed brightness
// retail reaches with them to the one without, as a factor on this port's linear lighting.
inline float DarkFactor(float with_dark, float without_dark) {
    if (with_dark >= without_dark || without_dark <= 0.0F) return 1.0F;
    return std::pow(std::max(with_dark, 0.0F) / without_dark, kDisplayExponent);
}

// The engine's ambient behind this port's: the courtyards' 35 is 0.58*35/255 here.
inline std::array<float, 3> RetailAmbient(std::array<float, 3> ambient) {
    for (float &channel : ambient)
        channel = kRetailAmbient * std::pow(channel / (kZoneAmbientScale * 35.0F / 255.0F),
                                            1.0F / kDisplayExponent);
    return ambient;
}

inline std::array<float, 3> RetailLightColor(const Hp1ActorVisual &actor) {
    auto color = hsb_light_color(actor.light_hue, actor.light_saturation);
    for (float &channel : color)
        channel *= kRetailLightScale * static_cast<float>(actor.light_brightness) / 255.0F;
    return color;
}

// `retail_dark`: bDarkLight follows the engine (above). Without it the old signed sum is kept;
// Lev_Tut1b and the validation of its older caches use that.
inline LightmapPixels BakeLightmapTile(const Hp1BspTopology &topology,
                                       const LightSources &light_actors,
                                       const DarkZoneAmbient &dark_zone_ambient,
                                       const LightmapPlacement &placement, std::size_t map_index,
                                       bool signed_lights, bool dark_non_incidence = true,
                                       bool abyss_lighting = true,
                                       const Hp1AuthoredZoneAmbient* authored_ambient = nullptr,
                                       bool retail_dark = false) {
    const LightmapSampler sampler(topology, placement, map_index);
    const auto &light_map = *sampler.light_map;
    const auto unit_normal = sampler.unit_normal;
    const std::size_t width = sampler.width, height = sampler.height;
    std::vector<std::array<std::uint8_t, 4>> pixels(width * height);
    retail_dark = retail_dark && sampler.HasDark(light_actors);
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            std::array<float, 3> lighting{0.085F, 0.080F, 0.070F};
            const auto world = sampler.World(x, y);
            if (world && authored_ambient) {
                const auto ambient = authored_ambient->Sample(*world, unit_normal);
                if (ambient) lighting = *ambient;
            }
            if (world.has_value() &&
                dark_zone_ambient.Suppress(static_cast<std::size_t>(placement.surface), *world,
                                           unit_normal)) {
                lighting = {0.0F, 0.0F, 0.0F};
            }
            std::array<float, 3> retail{};
            if (retail_dark) retail = RetailAmbient(lighting);
            std::array<float, 3> without_dark = retail;
            bool darkened = false;
            if (world.has_value() && light_map.light_actor_index >= 0) {
                std::size_t ordinal = 0;
                for (std::size_t reference_index =
                         static_cast<std::size_t>(light_map.light_actor_index);
                     reference_index < topology.light_references.size() &&
                     topology.light_references[reference_index] != 0;
                     ++reference_index, ++ordinal) {
                    const auto found =
                        light_actors.find(topology.light_references[reference_index]);
                    if (found == light_actors.end())
                        continue;
                    const auto &actor = *found->second.actor;
                    const float dx = actor.location_unreal.x - world->x;
                    const float dy = actor.location_unreal.y - world->y;
                    const float dz = actor.location_unreal.z - world->z;
                    const bool dark = found->second.dark;
                    auto shade = ShadeLight(actor, dx, dy, dz, unit_normal);
                    if (!(shade.distance > 0.0F)) continue;
                    // Validates caches older than the radial dark light.
                    if (dark && !dark_non_incidence && actor.light_effect == 13)
                        shade.angle = std::abs((dx * unit_normal.x + dy * unit_normal.y +
                                                dz * unit_normal.z) / shade.distance);
                    const float visible =
                        sampler.Visibility(ordinal, static_cast<int>(x), static_cast<int>(y));
                    if (retail_dark) {
                        const auto step = RetailLightColor(actor);
                        for (std::size_t channel = 0; channel < 3; ++channel) {
                            const float add = std::min(step[channel] * shade.retail * visible, 1.0F);
                            if (!dark) without_dark[channel] = std::min(1.0F, without_dark[channel] + add);
                            retail[channel] = dark ? std::max(0.0F, retail[channel] - add)
                                                   : std::min(1.0F, retail[channel] + add);
                        }
                        darkened = darkened || dark;
                        if (dark) continue;
                    }
                    const float amount = visible * shade.falloff * shade.angle *
                        (static_cast<float>(actor.light_brightness) / 255.0F) *
                        kDirectLightGain;
                    const auto color = hsb_light_color(actor.light_hue, actor.light_saturation);
                    for (std::size_t channel = 0; channel < 3; ++channel) {
                        lighting[channel] += color[channel] * amount *
                                             ((signed_lights && dark) ? -1.0F : 1.0F);
                    }
                }
            }
            if (darkened)
                for (std::size_t channel = 0; channel < 3; ++channel)
                    lighting[channel] *= DarkFactor(retail[channel], without_dark[channel]);
            if (abyss_lighting && world.has_value()) {
                const float abyss_visibility = dark_zone_ambient.FullLightVisibility(
                    static_cast<std::size_t>(placement.surface), *world, unit_normal);
                for (float& channel : lighting) channel *= abyss_visibility;
            }
            pixels[y * width + x] = {encode_linear(lighting[0] / kLightmapRange),
                                     encode_linear(lighting[1] / kLightmapRange),
                                     encode_linear(lighting[2] / kLightmapRange),
                                     kLightmapRangeAlpha};
        }
    }

    return pixels;
}
template <class Visit>
void VisitLightmapTile(const Hp1LightMapIndex &light_map, const LightmapPlacement &placement,
                       const LightmapPixels &pixels, Visit visit) {
    for (int y = -1; y <= light_map.v_clamp; ++y)
        for (int x = -1; x <= light_map.u_clamp; ++x) {
            const auto sx = static_cast<std::size_t>(std::clamp(x, 0, light_map.u_clamp - 1));
            const auto sy = static_cast<std::size_t>(std::clamp(y, 0, light_map.v_clamp - 1));
            visit(static_cast<std::uint32_t>(static_cast<int>(placement.x) + x),
                  static_cast<std::uint32_t>(static_cast<int>(placement.y) + y),
                  pixels[sy * static_cast<std::size_t>(light_map.u_clamp) + sx]);
        }
}
} // namespace hpvr::wand::detail
