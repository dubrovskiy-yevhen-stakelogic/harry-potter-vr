#include "hpvr/quest_world_fx.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace hpvr::quest::world_fx {
namespace {
constexpr std::size_t kMaximumBursts = 16;

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}

std::string SpawnClass(const wand::Hp1ActorVisual& actor) {
    for (const auto& p : actor.serialized_properties) {
        if (Fold(p.name) != "spawnclass" || !p.object_reference_serialized) continue;
        std::string result;
        for (const auto& part : p.object_path) {
            if (!result.empty()) result += '.';
            result += Fold(part);
        }
        return result;
    }
    return {};
}

// baseProps attachedParticleClass (folded "hpparticle.x"), empty when
// the actor is not an owner the scene asked for. PotionsMasterCauldron's auto
// state blueState replaces it with Cauldron_Blue 3 s after PostBeginPlay
// (killAttachedParticleFX(3), Sleep(3), changeAttachedParticleFX); Harry
// cannot reach the classroom that soon, so the master starts blue.
std::string AttachedParticleClass(const wand::Hp1ActorVisual& actor, const particle_fx::CensusOptions& options) {
    const auto owner = Fold(actor.qualified_class_name);
    if (std::ranges::find(options.attached_particle_owners, owner) == options.attached_particle_owners.end()) return {};
    for (const auto& p : actor.serialized_properties) {
        if (Fold(p.name) != "attachedparticleclass" || !p.object_reference_serialized || p.object_path.size() < 2) continue;
        auto result = Fold(p.object_path[p.object_path.size() - 2]) + '.' + Fold(p.object_path.back());
        if (!particle_fx::IsParticleFxClass(result)) return {};
        if (owner == "hprops.potionsmastercauldron") result = "hpparticle.cauldron_blue";
        return result;
    }
    return {};
}
std::array<float, 3> AttachedParticleOffset(const wand::Hp1ActorVisual& actor) {
    std::array<float, 3> offset{};
    for (const auto& p : actor.serialized_properties)
        if (Fold(p.name) == "attachedparticleoffset" && p.value.size() == 12) {
            std::memcpy(offset.data(), p.value.data(), 12);
            if (!std::ranges::all_of(offset, [](float v) { return std::isfinite(v) && std::abs(v) < 4096; })) offset = {};
        }
    return offset;
}
}  // namespace

LoadReport Load(World& world, const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& particle_package,
                const particle_fx::Frame& frame, const particle_fx::CensusOptions& options) {
    world = World{};
    LoadReport report;
    if (census.status != wand::Hp1ProfileStatus::ok) return report;
    auto wanted = particle_fx::CensusParticleClasses(census);
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "hpbase.spawnthingy") continue;
        const auto spawn = SpawnClass(actor);
        if (particle_fx::IsParticleFxClass(spawn) && std::ranges::find(wanted, spawn) == wanted.end()) wanted.push_back(spawn);
    }
    for (const auto& actor : census.actors)
        if (const auto attached = AttachedParticleClass(actor, options);
            !attached.empty() && std::ranges::find(wanted, attached) == wanted.end()) wanted.push_back(attached);
    particle_fx::ClassDefaults defaults;
    if (!particle_package.empty() && !wanted.empty()) defaults = particle_fx::LoadClassDefaults(particle_package, wanted);
    world.unreal_axes = particle_fx::UnrealAxes(frame);
    world.engine_defaults_loaded = defaults.engine_loaded;
    report.classes = defaults.classes.size();
    report.rejected_classes = defaults.rejected;
    world.emitters = particle_fx::BuildCensusEmitters(census, defaults, frame, options);
    // attached emitters, keyed by their owner prop (never a ParticleFX node).
    for (const auto& actor : census.actors) {
        const auto attached = AttachedParticleClass(actor, options);
        if (attached.empty() || !actor.location_serialized || world.emitters.size() >= particle_fx::kMaximumFxEmitters) continue;
        std::vector<const std::vector<wand::Hp1ClassDefaultProperty>*> layers;
        if (const auto found = defaults.classes.find(attached); found != defaults.classes.end()) layers.push_back(&found->second);
        else layers.push_back(&defaults.engine);
        const auto params = particle_fx::ResolveParams(layers);
        const auto offset = AttachedParticleOffset(actor);
        auto e = particle_fx::MakeEmitter(params, frame, {actor.location_unreal.x + offset[0], actor.location_unreal.y + offset[1],
                                                          actor.location_unreal.z + offset[2]}, params.rotation, actor.actor_reference);
        e.tag = attached.substr(attached.find_last_of('.') + 1);
        e.class_name = attached;
        world.emitters.push_back(std::move(e));
    }
    for (std::size_t i = 0; i < world.emitters.size(); ++i) world.emitter_by_reference[world.emitters[i].actor_reference] = i;
    for (const auto& actor : census.actors) {
        const auto name = Fold(actor.qualified_class_name);
        if (name == "hpbase.spawnthingy" && actor.location_serialized) {
            const auto spawn = SpawnClass(actor);
            if (!particle_fx::IsParticleFxClass(spawn)) continue;
            SpawnSource source;
            source.actor_reference = actor.actor_reference;
            source.position = particle_fx::ToLocalPosition(frame, {actor.location_unreal.x, actor.location_unreal.y,
                                                                   actor.location_unreal.z});
            if (const auto found = defaults.classes.find(spawn); found != defaults.classes.end())
                source.params = particle_fx::ResolveParams(found->second);
            else
                source.params = particle_fx::ResolveParams(defaults.engine);
            world.spawners.emplace(actor.actor_reference, source);
        } else if (name == "engine.triggerlight") {
            auto light = trigger_light::FromActor(actor);
            world.light_by_reference[light.actor_reference] = world.lights.size();
            world.lights.push_back(light);
            LightGlow glow;
            glow.actor_reference = actor.actor_reference;
            glow.position = particle_fx::ToLocalPosition(frame, {actor.location_unreal.x, actor.location_unreal.y,
                                                                 actor.location_unreal.z});
            glow.color = HueColor(actor.light_hue, actor.light_saturation);
            // LightRadius 10-15 on the Lumos gargoyle lights; keep the halo modest.
            glow.size_m = std::clamp(0.05F * static_cast<float>(actor.light_radius_serialized ? actor.light_radius : 12), 0.2F, 1.2F);
            glow.strength = 0.35F * (actor.light_brightness_serialized ? static_cast<float>(actor.light_brightness) / 255.0F : 1.0F);
            world.light_glows.push_back(glow);
        }
    }
    world.zones = texture_pan::ZonesFromCensus(census);
    report.emitters = world.emitters.size();
    report.spawners = world.spawners.size();
    report.lights = world.lights.size();
    report.zones = world.zones.size();
    return report;
}

void SyncFromGraph(World& world, const MapEventGraph& graph) {
    for (auto& e : world.emitters) {
        const auto* node = graph.Find(e.actor_reference);
        if (!node || node->kind != MapEventNodeKind::particle) continue;
        e.emitting = e.emitting_before_toggle = node->active;
        e.toggled_at = -1.0e9;
        e.hidden = node->initial_hidden != node->parity;
    }
    for (auto& light : world.lights) {
        const auto* node = graph.Find(light.actor_reference);
        light.alpha = light.initially_on ? 1.0F : 0.0F;
        light.direction = light.initially_on ? 1.0F : -1.0F;
        if (node) trigger_light::RestoreSettled(light, node->triggered, node->parity);
    }
}

bool HandleEffect(World& world, const MapEventGraph& graph, const MapEventEffect& effect) {
    if (effect.kind != MapEventKind::actor_trigger) return false;
    const auto* node = graph.Find(effect.actor_reference);
    if (!node) return false;
    if (node->kind == MapEventNodeKind::particle) {
        const auto found = world.emitter_by_reference.find(effect.actor_reference);
        if (found == world.emitter_by_reference.end()) return true;
        auto& e = world.emitters[found->second];
        particle_fx::SetEmission(e, node->active, world.clock);
        e.hidden = node->initial_hidden != node->parity;
        return true;
    }
    if (node->class_name == "engine.triggerlight") {
        if (const auto found = world.light_by_reference.find(effect.actor_reference); found != world.light_by_reference.end())
            trigger_light::Trigger(world.lights[found->second]);
        return true;
    }
    if (node->class_name == "hpbase.triggeredviewflash") {
        view_flash::TriggerViewFlash(world.flash);
        return true;
    }
    if (node->class_name == "hpbase.spawnthingy") {
        const auto found = world.spawners.find(effect.actor_reference);
        if (found == world.spawners.end()) return false;  // bean/card spawners belong to the pickup system
        if (world.bursts.size() >= kMaximumBursts) world.bursts.erase(world.bursts.begin());
        const auto seed = static_cast<std::int32_t>(0x50000000U ^ (static_cast<std::uint32_t>(effect.actor_reference) * 2654435761U) ^
                                                    world.bursts_spawned++);
        world.bursts.push_back(particle_fx::MakeBurst(found->second.params, found->second.position, world.clock, seed));
        world.bursts.back().unreal_axes = world.unreal_axes;
        return true;
    }
    return false;
}

void Advance(World& world, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    seconds = std::min(seconds, 3600.0F);
    world.clock += seconds;
    for (auto& light : world.lights) trigger_light::Advance(light, seconds);
    view_flash::Advance(world.flash, seconds);
    particle_fx::PruneExpired(world.bursts, world.clock);
    particle_fx::PruneExpired(world.gameplay, world.clock);
}

std::array<float, 3> HueColor(std::uint8_t hue, std::uint8_t saturation) {
    const float h = static_cast<float>(hue) * 6.0F / 255.0F;
    const float chroma = 1.0F - static_cast<float>(saturation) / 255.0F;
    const float x = chroma * (1.0F - std::fabs(std::fmod(h, 2.0F) - 1.0F));
    std::array<float, 3> rgb{};
    if (h < 1.0F) rgb = {chroma, x, 0.0F};
    else if (h < 2.0F) rgb = {x, chroma, 0.0F};
    else if (h < 3.0F) rgb = {0.0F, chroma, x};
    else if (h < 4.0F) rgb = {0.0F, x, chroma};
    else if (h < 5.0F) rgb = {x, 0.0F, chroma};
    else rgb = {chroma, 0.0F, x};
    for (auto& c : rgb) c += 1.0F - chroma;
    return rgb;
}

float LightScale(const World& world, std::int32_t actor_reference) {
    const auto found = world.light_by_reference.find(actor_reference);
    return found == world.light_by_reference.end() ? 1.0F : trigger_light::Brightness(world.lights[found->second]);
}

void SetEmitterPosition(World& world, std::int32_t actor_reference, const std::array<float, 3>& position) {
    const auto found = world.emitter_by_reference.find(actor_reference);
    if (found != world.emitter_by_reference.end()) particle_fx::MoveEmitter(world.emitters[found->second], position, world.clock);
}

// runtime-spawned HPParticle classes (QuidditchPawn ExplosionFX / ParticleTrail).
namespace {
bool RuntimeClassParams(const std::filesystem::path& package, std::string_view class_name, particle_fx::Params& out) {
    const auto name = Fold(class_name);
    if (package.empty() || !particle_fx::IsParticleFxClass(name)) return false;
    const std::vector<std::string> wanted{name};
    const auto defaults = particle_fx::LoadClassDefaults(package, wanted);
    const auto found = defaults.classes.find(name);
    if (found == defaults.classes.end()) return false;
    out = particle_fx::ResolveParams(found->second);
    return true;
}
}  // namespace

bool AddClassSpawner(World& world, const std::filesystem::path& particle_package, std::string_view class_name,
                     std::int32_t reference) {
    SpawnSource source;
    source.actor_reference = reference;
    if (!RuntimeClassParams(particle_package, class_name, source.params)) return false;
    world.spawners[reference] = source;
    return true;
}

bool AddClassEmitter(World& world, const std::filesystem::path& particle_package, std::string_view class_name,
                     std::int32_t reference) {
    particle_fx::Emitter e;
    if (world.emitter_by_reference.contains(reference) || !RuntimeClassParams(particle_package, class_name, e.params)) return false;
    e.actor_reference = reference;
    e.class_name = Fold(class_name);
    e.forward = {0, 1, 0};
    e.right = {1, 0, 0};
    e.up = {0, 0, 1};
    e.unreal_axes = world.unreal_axes;
    e.emitting = e.emitting_before_toggle = false;
    world.emitter_by_reference[reference] = world.emitters.size();
    world.emitters.push_back(std::move(e));
    return true;
}

// runtime-spawned classes and marker glows.
std::size_t LoadRuntimeClasses(World& world, const std::filesystem::path& particle_package,
                               std::span<const std::string> classes) {
    if (particle_package.empty() || classes.empty()) return 0;
    std::vector<std::string> wanted;
    for (const auto& c : classes) wanted.push_back(Fold(c));
    const auto defaults = particle_fx::LoadClassDefaults(particle_package, wanted);
    std::size_t loaded = 0;
    for (const auto& name : wanted)
        if (const auto found = defaults.classes.find(name); found != defaults.classes.end()) {
            world.runtime_classes[name] = particle_fx::ResolveParams(found->second);
            ++loaded;
        }
    return loaded;
}

bool SpawnClassBurst(World& world, std::string_view qualified_class, const std::array<float, 3>& position_m) {
    const auto found = world.runtime_classes.find(Fold(qualified_class));
    if (found == world.runtime_classes.end()) return false;
    if (world.bursts.size() >= kMaximumBursts) world.bursts.erase(world.bursts.begin());
    const auto seed = static_cast<std::int32_t>(0x60000000U ^ world.bursts_spawned++ * 2654435761U);
    world.bursts.push_back(particle_fx::MakeBurst(found->second, position_m, world.clock, seed));
    world.bursts.back().unreal_axes = world.unreal_axes;
    return true;
}

bool AddClassEmitter(World& world, std::string_view qualified_class, std::int32_t actor_reference,
                     const std::array<float, 3>& position_m) {
    const auto found = world.runtime_classes.find(Fold(qualified_class));
    if (found == world.runtime_classes.end() || world.emitter_by_reference.contains(actor_reference)) return false;
    particle_fx::Emitter e;
    e.actor_reference = actor_reference;
    e.class_name = Fold(qualified_class);
    e.params = found->second;
    e.params.particles_max = 0;  // a trailer emits for as long as it is switched on
    e.position = position_m;
    e.unreal_axes = world.unreal_axes;
    e.emitting = e.emitting_before_toggle = false;
    world.emitter_by_reference[actor_reference] = world.emitters.size();
    world.emitters.push_back(std::move(e));
    return true;
}

bool SpawnBurstAt(World& world, std::int32_t reference, const std::array<float, 3>& position) {
    const auto found = world.spawners.find(reference);
    if (found == world.spawners.end()) return false;
    if (world.bursts.size() >= kMaximumBursts) world.bursts.erase(world.bursts.begin());
    const auto seed = static_cast<std::int32_t>(0x50000000U ^ (static_cast<std::uint32_t>(reference) * 2654435761U) ^
                                                world.bursts_spawned++);
    world.bursts.push_back(particle_fx::MakeBurst(found->second.params, position, world.clock, seed));
    world.bursts.back().unreal_axes = world.unreal_axes;
    return true;
}

void SetEmitterEmission(World& world, std::int32_t actor_reference, bool emitting) {
    const auto found = world.emitter_by_reference.find(actor_reference);
    if (found != world.emitter_by_reference.end()) particle_fx::SetEmission(world.emitters[found->second], emitting, world.clock);
}

std::size_t BuildParticles(const World& world, const std::array<float, 3>& head, ambient::Particle* output,
                           std::size_t capacity) {
    if (!output || !world.draw_enabled) return 0;
    std::size_t count = particle_fx::BuildParticles(world.emitters, world.clock, head, output, capacity);
    if (count < capacity)
        count += particle_fx::BuildParticles(world.bursts, world.clock, head, output + count, capacity - count);
    if (count < capacity)
        count += particle_fx::BuildParticles(world.gameplay, world.clock, head, output + count, capacity - count);
    if (world.draw_light_glows)
        for (std::size_t i = 0; i < world.light_glows.size() && i < world.lights.size() && count < capacity; ++i) {
            const float brightness = trigger_light::Brightness(world.lights[i]);
            if (brightness <= 0.01F) continue;
            const auto& g = world.light_glows[i];
            ambient::Particle p;
            p.position = g.position;
            p.size_m = g.size_m;
            p.color = {g.color[0], g.color[1], g.color[2], std::clamp(g.strength * brightness, 0.0F, 1.0F)};
            output[count++] = p;
        }
    // Runtime marker glows (drawn whenever world fx draw).
    for (std::size_t i = 0; i < world.markers.size() && i < kMaximumMarkers && count < capacity; ++i) {
        const auto& g = world.markers[i];
        ambient::Particle p;
        p.position = g.position;
        p.size_m = g.size_m;
        p.color = {g.color[0], g.color[1], g.color[2], std::clamp(g.strength, 0.0F, 1.0F)};
        output[count++] = p;
    }
    return count;
}

std::array<float, 4> FlashTint(const World& world) {
    if (!world.draw_enabled) return {};
    return view_flash::OverlayTint(world.flash, world.comfort);
}

std::size_t ParticleCapacity(const World& world, std::size_t maximum_bursts) {
    return (std::min(world.emitters.size(), particle_fx::kMaximumFxEmitters) + std::min(maximum_bursts, kMaximumBursts)) *
        particle_fx::kMaximumFxParticlesPerEmitter + world.light_glows.size() + kMaximumMarkers;  // markers
}

}  // namespace hpvr::quest::world_fx
