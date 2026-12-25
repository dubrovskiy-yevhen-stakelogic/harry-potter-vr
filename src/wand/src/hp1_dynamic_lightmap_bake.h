#pragma once
#include "hp1_lightmap_baker.h"
#include "hpvr/hp1_dynamic_lightmap.h"

namespace hpvr::wand::detail {
// Load-time half of hp1_dynamic_lightmap.h: the static merge and the per-light shades of
// every tile a changing light touches, with the arithmetic of BakeLightmapTile.
struct DynamicBakeOptions {
    bool legacy_dark{};  // Lev_Tut1b: the signed sum its cook uses
    const Hp1AuthoredZoneAmbient *authored_ambient{};
};

inline Hp1DynamicLightmaps BakeDynamicLightmaps(const Hp1BspTopology &topology, const LightmapLayout &layout,
                                                const Hp1ActorVisualCensus &actors,
                                                const DarkZoneAmbient &dark_zone_ambient,
                                                const DynamicBakeOptions &options) {
    Hp1DynamicLightmaps result;
    LightSources lights = GatherLightSources(actors);
    std::map<std::int32_t, std::uint32_t> changing;
    // GatherLightSources leaves the TriggerLights out of the static light map; they emit here.
    std::vector<Hp1ActorVisual> triggers;
    triggers.reserve(actors.actors.size());
    for (const auto &actor : actors.actors) {
        const bool trigger = actor.qualified_class_name == "Engine.TriggerLight";
        const bool none = actor.light_type_serialized && actor.light_type == 0;
        if (!actor.location_serialized || none) continue;
        const Hp1ActorVisual *source = nullptr;
        if (trigger) {
            auto light = actor;
            if (!light.light_brightness_serialized) light.light_brightness = 64;
            if (!light.light_saturation_serialized) light.light_saturation = 255;
            if (!light.light_radius_serialized) light.light_radius = 64;
            if (!light.light_brightness || !light.light_radius) continue;
            triggers.push_back(std::move(light));
            source = &triggers.back();
            lights[actor.actor_reference] = {source, IsDarkLight(actor)};
        } else if (const auto found = lights.find(actor.actor_reference);
                   found != lights.end() && (dynamic_lightmap::TypeAnimates(actor.light_type) ||
                                             dynamic_lightmap::EffectAnimates(actor.light_effect))) {
            source = found->second.actor;
        }
        if (!source) continue;
        Hp1DynamicLight light;
        light.actor_reference = actor.actor_reference;
        light.trigger = trigger;
        light.dark = lights.at(actor.actor_reference).dark;
        light.type = source->light_type_serialized ? source->light_type : std::uint8_t{1};
        light.effect = source->light_effect;
        light.period = LightByte(*source, "LightPeriod", 32);
        light.phase = LightByte(*source, "LightPhase", 0);
        light.color = hsb_light_color(source->light_hue, source->light_saturation);
        for (float &channel : light.color)
            channel *= static_cast<float>(source->light_brightness) / 255.0F * kDirectLightGain;
        light.retail = RetailLightColor(*source);
        if (light.dark && options.legacy_dark) {  // the signed sum of that map's cook
            light.dark = false;
            for (float &channel : light.color) channel = -channel;
        }
        changing.emplace(actor.actor_reference, static_cast<std::uint32_t>(result.lights.size()));
        result.lights.push_back(light);
    }
    for (std::size_t index = 0; index < layout.placements.size() && !changing.empty(); ++index) {
        const auto &placement = layout.placements[index];
        if (placement.surface < 0) continue;
        const LightmapSampler sampler(topology, placement, index);
        std::vector<std::pair<std::size_t, std::int32_t>> list;  // ordinal, actor
        bool touched = false, dark = false;
        for (auto i = sampler.light_map->light_actor_index;
             i >= 0 && topology.light_references[static_cast<std::size_t>(i)] != 0; ++i) {
            const auto reference = topology.light_references[static_cast<std::size_t>(i)];
            const auto found = lights.find(reference);
            if (found == lights.end()) continue;
            list.emplace_back(static_cast<std::size_t>(i - sampler.light_map->light_actor_index), reference);
            touched = touched || changing.contains(reference);
            dark = dark || found->second.dark;
        }
        if (!touched) continue;
        dark = dark && !options.legacy_dark;
        const std::size_t count = sampler.width * sampler.height;
        Hp1DynamicTile tile;
        tile.x = placement.x; tile.y = placement.y;
        tile.width = static_cast<std::uint32_t>(sampler.width);
        tile.height = static_cast<std::uint32_t>(sampler.height);
        tile.base.resize(count);
        if (dark) { tile.retail_positive.resize(count); tile.retail_static.resize(count); }
        std::vector<Hp1DynamicTileLight> entries(list.size());
        for (std::size_t y = 0; y < sampler.height; ++y)
            for (std::size_t x = 0; x < sampler.width; ++x) {
                const std::size_t i = y * sampler.width + x;
                const auto world = sampler.World(x, y);
                std::array<float, 3> lighting{0.085F, 0.080F, 0.070F};
                float abyss = 1.0F;
                if (world) {
                    if (options.authored_ambient)
                        if (const auto ambient = options.authored_ambient->Sample(*world, sampler.unit_normal)) lighting = *ambient;
                    if (dark_zone_ambient.Suppress(static_cast<std::size_t>(placement.surface), *world, sampler.unit_normal)) lighting = {};
                    abyss = dark_zone_ambient.FullLightVisibility(static_cast<std::size_t>(placement.surface), *world, sampler.unit_normal);
                    if (x == sampler.width / 2 && y == sampler.height / 2) tile.centre_unreal = {world->x, world->y, world->z};
                }
                auto merged = dark ? RetailAmbient(lighting) : std::array<float, 3>{};
                auto positive = merged;
                for (std::size_t n = 0; world && n < list.size(); ++n) {
                    const auto &source = lights.at(list[n].second);
                    const auto &actor = *source.actor;
                    const float dx = actor.location_unreal.x - world->x, dy = actor.location_unreal.y - world->y,
                                dz = actor.location_unreal.z - world->z;
                    const auto shade = ShadeLight(actor, dx, dy, dz, sampler.unit_normal);
                    if (!(shade.distance > 0.0F)) continue;
                    const float visible = sampler.Visibility(list[n].first, static_cast<int>(x), static_cast<int>(y));
                    if (!(visible > 0.0F)) continue;
                    if (changing.contains(list[n].second)) {
                        auto &entry = entries[n];
                        if (entry.shade.empty()) {
                            entry.shade.resize(count); entry.retail.resize(count);
                            if (actor.light_effect == 5 || actor.light_effect == 16) entry.wave.resize(count);
                        }
                        entry.shade[i] = visible * shade.falloff * shade.angle * abyss;
                        entry.retail[i] = visible * shade.retail;
                        if (actor.light_effect == 5) entry.wave[i] = shade.distance / 64.0F;
                        if (actor.light_effect == 16) entry.wave[i] = 11.0F * std::atan2(dx * dx + dy * dy, -dz) / dynamic_lightmap::kPi2;
                        continue;
                    }
                    const auto retail = RetailLightColor(actor);
                    const auto color = hsb_light_color(actor.light_hue, actor.light_saturation);
                    for (std::size_t c = 0; c < 3; ++c) {
                        if (dark) {
                            const float add = std::min(1.0F, retail[c] * shade.retail * visible);
                            merged[c] = source.dark ? std::max(0.0F, merged[c] - add) : std::min(1.0F, merged[c] + add);
                            if (!source.dark) positive[c] = std::min(1.0F, positive[c] + add);
                        }
                        if (!source.dark || options.legacy_dark)
                            lighting[c] += color[c] * visible * shade.falloff * shade.angle *
                                           (static_cast<float>(actor.light_brightness) / 255.0F) * kDirectLightGain * (source.dark ? -1.0F : 1.0F);
                    }
                }
                for (float &channel : lighting) channel *= abyss;
                tile.base[i] = lighting;
                if (dark) { tile.retail_positive[i] = positive; tile.retail_static[i] = merged; }
            }
        for (std::size_t n = 0; n < entries.size(); ++n)
            if (!entries[n].shade.empty()) {
                entries[n].light = changing.at(list[n].second);
                tile.wavering = tile.wavering || dynamic_lightmap::EffectAnimates(result.lights[entries[n].light].effect);
                tile.lights.push_back(std::move(entries[n]));
            }
        if (tile.lights.empty()) continue;
        result.texels += count;
        result.tiles.push_back(std::move(tile));
    }
    result.status = Hp1ProfileStatus::ok;
    return result;
}
} // namespace hpvr::wand::detail
