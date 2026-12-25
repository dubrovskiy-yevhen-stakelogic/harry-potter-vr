#pragma once

// Scene-facing glue for the generic world effects: placed ParticleFX emitters,
// ParticleTrigger toggles, HPParticle spawn bursts (SpawnThingy SpawnClass =
// HPParticle.*), TriggerLight ramps, TriggeredViewFlash and zone texture pan.
// The Android scene owns one WorldFx per map; it forwards map-event effects,
// advances it with the effects clock and draws BuildParticles() as sprites.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_particle_fx.h"
#include "hpvr/quest_texture_pan.h"
#include "hpvr/quest_trigger_light.h"
#include "hpvr/quest_view_flash.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::world_fx {

struct SpawnSource {
    std::int32_t actor_reference{};
    std::array<float, 3> position{};
    particle_fx::Params params;
};

// Visible stand-in for a TriggerLight while the lighting stays baked: one soft
// glow sprite at the light, coloured by LightHue/LightSaturation, scaled by the ramp.
struct LightGlow {
    std::int32_t actor_reference{};
    std::array<float, 3> position{};
    std::array<float, 3> color{1, 1, 1};
    float size_m{0.6F};
    float strength{0.35F};
};

// ChessSelectFlaredSquareMesh is a 100-unit square of 30-unit walls that flare to
// 120 units at the top, skin ChessSelectFlaredSquareTex0 (masked). `position` is the floor centre.
inline constexpr std::string_view kSquareMarkerTexture = "hprops.skins.chessselectflaredsquaretex0";
struct SquareMarker : LightGlow {
    std::array<float, 3> side{1, 0, 0}, ahead{0, 0, 1};  // the board's axes in the scene
};
inline constexpr float kSquareMarkerFlare = 1.2F, kSquareMarkerHeight = 0.3F;  // of size_m, the floor side

struct World {
    std::vector<particle_fx::Emitter> emitters;  // placed actors, index-stable
    std::vector<particle_fx::Emitter> bursts;    // transient spawned effects
    std::map<std::int32_t, std::size_t> emitter_by_reference;
    std::map<std::int32_t, SpawnSource> spawners;
    std::vector<trigger_light::Light> lights;
    std::map<std::int32_t, std::size_t> light_by_reference;
    std::vector<LightGlow> light_glows;  // same order as `lights`
    bool draw_light_glows{true};
    // Visual output gate (sprites and view-flash tint). Simulation always runs.
    // Off by default; the scene enables it per map (DrawEnabledForMap).
    bool draw_enabled{};
    particle_fx::Axes unreal_axes{{{0, 0, -1}, {1, 0, 0}, {0, 1, 0}}};  // load frame, for bursts
    bool engine_defaults_loaded{};
    std::vector<texture_pan::ZonePan> zones;
    view_flash::State flash;
    view_flash::Comfort comfort;
    double clock{};
    std::uint32_t bursts_spawned{};
    // Emitters owned by gameplay_visuals::Presenter (projectile and
    // creature FX: bludger halos, Crabfire, trail segments, hit bursts). Drawn,
    // pruned and textured like `bursts`, but never evicted by spawner bursts.
    std::vector<particle_fx::Emitter> gameplay;
    // Classes the presenter may spawn, known at load so the atlas holds their textures.
    std::vector<particle_fx::Params> gameplay_classes;
    // HPParticle classes a map runtime spawns by name with no placed
    // actor (Hub5.ChessPiece explode() ChessExplo, PieceMoving ChessTrail), and
    // per-frame marker glows a runtime owns (the chess ChessSelectFlaredSquare).
    std::map<std::string, particle_fx::Params, std::less<>> runtime_classes;
    // Four flared walls around the square (HProps.ChessSelectFlaredSquareMesh).
    std::vector<SquareMarker> markers;
};
// Upper bound of World::markers drawn per frame.
inline constexpr std::size_t kMaximumMarkers = 9;

struct LoadReport {
    std::size_t emitters{}, spawners{}, lights{}, zones{}, classes{}, rejected_classes{};
};

// `particle_package` is the owned System/HPParticle.u (may be empty: instance
// properties only). `frame` is the scene's player-start frame.
LoadReport Load(World& world, const wand::Hp1ActorVisualCensus& census,
                const std::filesystem::path& particle_package, const particle_fx::Frame& frame,
                const particle_fx::CensusOptions& options = {});

// Rebuild emission/hidden/light state from a (restored) event graph.
void SyncFromGraph(World& world, const MapEventGraph& graph);

// Returns true when the effect belonged to a world-fx actor (the caller may
// still forward it to its other systems; nothing else reacts to these refs).
bool HandleEffect(World& world, const MapEventGraph& graph, const MapEventEffect& effect);

void Advance(World& world, float seconds);

// Every map draws its authored effects: maps 0-5 were held back until the
// per-texture particle batches existed (map 5 fountains and river smoke, the map 2
// fountain, Spawn_flash of the chest and secret spawners, PeevesTrail).
[[nodiscard]] constexpr bool DrawEnabledForMap(unsigned map_id) { (void)map_id; return true; }
// The TriggerLight stand-in glow replaces the missing dynamic light on maps 6+;
// the retail light itself has no sprite, and maps 0-5 bake theirs.
[[nodiscard]] constexpr bool LightGlowsForMap(unsigned map_id) { return !UsesChapterOneRules(map_id); }

// View-flash overlay tint (premultiplied RGBA), zero while drawing is disabled.
[[nodiscard]] std::array<float, 4> FlashTint(const World& world);

// UE1 LightHue/LightSaturation to RGB (same mapping as the scene's HsvLightColor).
[[nodiscard]] std::array<float, 3> HueColor(std::uint8_t hue, std::uint8_t saturation);

// Light brightness factor in [0,1] for a TriggerLight actor, 1 for others.
[[nodiscard]] float LightScale(const World& world, std::int32_t actor_reference);

// Moves a placed emitter (e.g. an AttachTag rider following its mover).
void SetEmitterPosition(World& world, std::int32_t actor_reference, const std::array<float, 3>& position);

// Effects a script spawns at runtime (QuidditchPawn ExplosionFX and
// ParticleTrail): `class_name` is a folded HPParticle class ("hpparticle.bludger_explo").
// AddClassSpawner registers it as a burst source under `reference` (a caller-chosen
// id no map actor uses, e.g. negative); AddClassEmitter adds a persistent emitter
// that starts with emission off. Both feed the particle atlas, so call them before
// the scene builds it. They return false when the class is not in the package.
bool AddClassSpawner(World& world, const std::filesystem::path& particle_package, std::string_view class_name,
                     std::int32_t reference);
bool AddClassEmitter(World& world, const std::filesystem::path& particle_package, std::string_view class_name,
                     std::int32_t reference);
// One burst of a registered spawner at a scene position (Spawn(ExplosionFX)).
bool SpawnBurstAt(World& world, std::int32_t reference, const std::array<float, 3>& position);
// Runtime-spawned classes. Load after Load() (it resets the world) and
// before the particle atlas is built, so their textures join the atlas.
// `classes` are folded qualified names ("hpparticle.chessexplo"); returns how many decoded.
std::size_t LoadRuntimeClasses(World& world, const std::filesystem::path& particle_package,
                               std::span<const std::string> classes);
// One-shot burst of a runtime class at a scene-frame position (false: class not loaded).
bool SpawnClassBurst(World& world, std::string_view qualified_class, const std::array<float, 3>& position_m);
// A persistent emitter of a runtime class keyed by `actor_reference` (an actor it
// follows, PHYS_Trailer), initially off; move it with SetEmitterPosition.
bool AddClassEmitter(World& world, std::string_view qualified_class, std::int32_t actor_reference,
                     const std::array<float, 3>& position_m);
// EnableEmission on a placed, runtime or keyed emitter; born particles finish their lifetime.
void SetEmitterEmission(World& world, std::int32_t actor_reference, bool emitting);

std::size_t BuildParticles(const World& world, const std::array<float, 3>& head,
                           ambient::Particle* output, std::size_t capacity);
// Upper bound for the particle vertex buffer: placed + burst slots.
[[nodiscard]] std::size_t ParticleCapacity(const World& world, std::size_t maximum_bursts = 16);

}  // namespace hpvr::quest::world_fx
