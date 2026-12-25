#pragma once

// Generic Engine.ParticleFX / HPParticle.* emitters (fountain spray, river
// smoke, LumosPlatform glows, TorchFire01, Spawn_flash_*, Incend_fly/hit).
//
// The retail native simulator is not available; this is a deterministic,
// stateless re-evaluation of the authored emission parameters per frame:
// every particle slot has a closed-form trajectory (source box, angular
// spread, speed, gravity, per-axis attraction spring and damping), so both
// eyes and every frame agree without per-particle simulation state.
// Emission toggles (ParticleTrigger -> EnableEmission) keep already-born
// particles alive until their lifetime ends; bHidden removes them at once.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_ambient_effects.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::particle_fx {

inline constexpr std::size_t kMaximumFxEmitters = 160;
inline constexpr std::size_t kMaximumFxParticlesPerEmitter = 48;
inline constexpr float kFxCullDistanceMeters = 32.0F;
// UE1 ZoneInfo.ZoneGravity default (uu/s^2), scaled by GravityModifier.
inline constexpr float kDefaultZoneGravity = -950.0F;

struct Range {
    float base{};
    float rand{};
};

// Colours are normalised R,G,B,A (byte order settled by the Lumos colour check).
struct ColorRange {
    std::array<float, 4> base{1, 1, 1, 0};
    std::array<float, 4> rand{};
};

// Authored parameters in Unreal units, after class-default and instance merge.
struct Params {
    Range particles_per_sec{20, 0};
    Range source_width{}, source_height{}, source_depth{};
    Range angular_spread_width{}, angular_spread_height{};
    Range speed{}, lifetime{1, 0};
    ColorRange color_start{}, color_end{};
    bool color_end_serialized{};
    Range alpha_start{1, 0}, alpha_end{1, 0};
    Range size_width{4, 0}, size_end_scale{1, 0};
    // SizeLength ("or Height"); SizeEndScale/SizeDelay/SizeGrowPeriod scale both.
    Range size_length{4, 0};
    float alpha_delay{}, color_delay{}, size_delay{};
    float alpha_grow_period{}, size_grow_period{};
    float chaos{}, damping{}, gravity_modifier{};
    Range spin_rate{};  // SpinRate, radians per second in the billboard plane
    std::array<float, 3> attraction{};  // per-axis spring towards the source (UE axes)
    std::array<float, 3> gravity{};     // external acceleration (UE axes)
    std::int32_t particles_alive{};
    std::int32_t particles_max{};
    // EParticlePrimitive: 0 Line, 1 Billboard, 2 Liquid, 3 Shard, 4 TriTube.
    std::uint8_t render_primitive{1};
    // Actor.Style (ERenderStyle: 1 Normal, 2 Masked,
    // 3 Translucent, 4 Modulated) and bUnlit; the renderer picks the blend from these.
    std::uint8_t style{1};
    bool style_serialized{};
    bool emit{true};
    bool steady_state{};
    bool system_relative{};
    // Not a particle system but one DT_Sprite actor (a Halo): a single
    // steady quad of size_width and color_start at the source while emitting.
    bool sprite{};
    // A sprite that lies on the floor (Engine.ActorShadow decal): size_width
    // along the emitter's right, size_length along its forward, never camera-facing.
    bool ground{};
    std::string texture;  // dotted object path of Textures[0], folded
    // Class-default Rotation (pitch, yaw, roll in UE units), used for instances
    // that do not serialize their own Rotation.
    std::array<std::int32_t, 3> rotation{};
};

// Retail Engine.ParticleFX defaults (System/Engine.u defaultproperties; the
// owned-data test checks these against the decoded package). ResolveParams
// starts from these, so a property no layer sets keeps the engine value
// (e.g. a missing ColorEnd is (255,0,0), a missing AlphaEnd is 0).
[[nodiscard]] Params EngineParticleParams();

[[nodiscard]] bool IsParticleFxClass(std::string_view qualified_class_name);

// Later layers override earlier ones (engine base, class chain root..leaf, instance).
[[nodiscard]] Params ResolveParams(std::span<const std::vector<wand::Hp1ClassDefaultProperty>* const> layers);
[[nodiscard]] Params ResolveParams(const std::vector<wand::Hp1ClassDefaultProperty>& instance);

// Package-local frame used by the scene: UE (x,y,z) maps to (y,z,-x) metres,
// relative to the player start and rotated by the start yaw.
struct Frame {
    std::array<float, 3> origin_m{};
    float yaw{};
    float meters_per_unit{0.02F};
};
[[nodiscard]] std::array<float, 3> ToLocalPosition(const Frame& frame, const std::array<float, 3>& unreal);
[[nodiscard]] std::array<float, 3> ToLocalVector(const Frame& frame, const std::array<float, 3>& unreal);
// Unit local-frame images of the UE X, Y and Z axes (start yaw included).
using Axes = std::array<std::array<float, 3>, 3>;
[[nodiscard]] Axes UnrealAxes(const Frame& frame);

struct Emitter {
    std::int32_t actor_reference{};
    std::string tag;           // folded Actor.Tag; ParticleTrigger targets
    std::string class_name;    // folded qualified class
    std::array<float, 3> position{};
    std::array<float, 3> forward{0, 0, -1}, right{1, 0, 0}, up{0, 1, 0};
    // Gravity, ZoneGravity and the per-axis Attraction spring act along UE axes;
    // these are those axes in the scene frame (yaw 0 by default).
    Axes unreal_axes{{{0, 0, -1}, {1, 0, 0}, {0, 1, 0}}};
    Params params;
    // Emission timeline: state before and after the last toggle.
    bool emitting{true};
    bool emitting_before_toggle{true};
    double toggled_at{-1.0e9};
    bool hidden{};
    // Finite bursts (ParticlesMax > 0) start here; persistent emitters ignore it.
    double start_time{};
    // Transient spawned effects are removed after this time (< 0: permanent).
    double expires_at{-1};
    float meters_per_unit{0.02F};
    // Where a moved emitter was (oldest first). UE1 particles are world
    // space unless bSystemRelative, so a PHYS_Trailer emitter leaves them where
    // they were born; empty for the emitters that never move. See MoveEmitter.
    struct PathSample { double time{}; std::array<float, 3> position{}; };
    std::vector<PathSample> path;
};

[[nodiscard]] Emitter MakeEmitter(const Params& params, const Frame& frame,
                                  const std::array<float, 3>& unreal_location,
                                  const std::array<std::int32_t, 3>& rotation_units,
                                  std::int32_t actor_reference = 0);

// EnableEmission(b) at `time`; already-born particles finish their lifetime.
void SetEmission(Emitter& emitter, bool emitting, double time);
[[nodiscard]] bool EmittingAt(const Emitter& emitter, double time);
// Moves the source at `time` and remembers its way for the longest
// particle lifetime. A jump over kEmitterTeleportMeters (respawn, path restart)
// starts a new wake instead of smearing particles across the level.
inline constexpr std::size_t kEmitterPathSamples = 24;
inline constexpr float kEmitterTeleportMeters = 8.0F;
void MoveEmitter(Emitter& emitter, const std::array<float, 3>& position, double time);
// Source position at a particle's birth; false before the current wake began.
[[nodiscard]] bool EmitterSourceAt(const Emitter& emitter, double birth, std::array<float, 3>* source);
// Mean emission rate: UE1 rolls ParticlesPerSec.Base + Rand * FRand per emission.
[[nodiscard]] float EmissionRate(const Params& params);
// Longest lifetime a particle of this emitter can have, in seconds.
[[nodiscard]] float MaximumLifetime(const Params& params);
// One-shot spawn (Spawn_flash, Incend_hit, ...) at `time`. ParticlesMax=0 bursts
// last `fallback_duration` seconds of emission.
[[nodiscard]] Emitter MakeBurst(const Params& params, const std::array<float, 3>& position_m,
                                double time, std::int32_t seed, float fallback_duration = 0.25F);

// per-particle shape beyond ambient::Particle (whose
// size_m is the SizeWidth extent): the SizeLength extent and the closed-form
// velocity (scene frame, m/s) used by velocity-aligned Line/Liquid quads.
struct ParticleShape {
    float length_m{};
    std::array<float, 3> velocity{};
    float rotation{};  // SpinRate x age, radians (camera-facing billboards)
};

// Writes at most `capacity` particles, no heap use. `per_emitter` bounds each
// emitter's slots (default kMaximumFxParticlesPerEmitter). When `shapes` is
// given, shapes[i] describes output[i].
std::size_t BuildParticles(std::span<const Emitter> emitters, double time,
                           const std::array<float, 3>& shared_head,
                           ambient::Particle* output, std::size_t capacity,
                           std::size_t per_emitter = kMaximumFxParticlesPerEmitter,
                           ParticleShape* shapes = nullptr);

void PruneExpired(std::vector<Emitter>& emitters, double time);

// Merged class defaults for every defaults-only ParticleFX class of a package
// (HPParticle.u), keyed by folded qualified class ("hpparticle.lumosplatform").
// Superclass chains inside the package are merged root first.
// Every chain ends in the imported Engine.ParticleFX, whose own defaults (from
// System/Engine.u) are the first layer of each merged class and of plain
// Engine.ParticleFX instances.
struct ClassDefaults {
    std::map<std::string, std::vector<wand::Hp1ClassDefaultProperty>, std::less<>> classes;
    std::vector<wand::Hp1ClassDefaultProperty> engine;  // Engine.ParticleFX defaults
    bool engine_loaded{};
    std::size_t rejected{};
};
// Engine.ParticleFX's own serialized defaults (not its Actor superclass).
[[nodiscard]] std::vector<wand::Hp1ClassDefaultProperty> LoadEngineParticleDefaults(
    const std::filesystem::path& engine_package, bool* loaded = nullptr);
// `wanted` lists folded qualified classes to decode; empty decodes all.
// `engine_package` defaults to Engine.u next to `package`; when it cannot be
// decoded the built-in Params defaults (retail Engine.ParticleFX values) apply.
[[nodiscard]] ClassDefaults LoadClassDefaults(const std::filesystem::path& package,
                                              std::span<const std::string> wanted = {},
                                              const std::filesystem::path& engine_package = {});
[[nodiscard]] std::vector<std::string> CensusParticleClasses(const wand::Hp1ActorVisualCensus& census);

// Builds emitters for every placed ParticleFX actor of a map census.
struct CensusOptions {
    // Classes whose emitters another system already draws (e.g. Fire01 flames).
    std::vector<std::string> skip_classes{"hpparticle.fire01", "hpparticle.torchfire02"};
    bool include_hidden{true};
    // baseProps.PostBeginPlay spawns attachedParticleClass at
    // Location + attachedParticleOffset with the class default Rotation.
    // world_fx::Load builds those emitters for owners of these folded classes
    // only (props that are never destroyed: no Shutdown to model).
    std::vector<std::string> attached_particle_owners;
};
// Folded "package.class" of an instance-authored attachedParticleClass
// that is a particle class, else empty (the authored class; world_fx swaps the
// master cauldron to Cauldron_Blue, see attached_particle_owners).
[[nodiscard]] std::string AttachedParticleClass(const wand::Hp1ActorVisual& actor);
[[nodiscard]] std::vector<Emitter> BuildCensusEmitters(const wand::Hp1ActorVisualCensus& census,
                                                       const ClassDefaults& defaults, const Frame& frame,
                                                       const CensusOptions& options = {});

}  // namespace hpvr::quest::particle_fx
