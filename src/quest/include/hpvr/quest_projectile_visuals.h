#pragma once

// render-side state for gameplay projectiles that the
// controllers simulate headless (SpikyBush spikes, FireCrab spellFire shots)
// and the Incendio cast visuals (projectile light, SpellShape_Incend gesture
// particles). Portable and render-free: the Android adapter
// (A/quest_projectile_visuals_runtime.inl) turns the instances into draws and
// routes the FX requests to the particle system.
//
// Frame: original Unreal units and axes (X forward, Y right, Z up), like the
// creature controllers (quest_creature_common.h).
//
// Retail behaviour (independent re-implementation; no script text is shipped):
// - Hub2.SpikeyPlantSpike: spawned with Rotation (aim pitch + 3/4 turn, yaw
//   i*8192, 0); flies along (aim pitch, yaw). While falling, Tick sets
//   Rotation = rotator(location delta) with start_pitch ADDED to its pitch
//   (start_pitch = the spawn Rotation pitch), so the thorn mesh tilts twice
//   the travel pitch minus a quarter turn. It spawns a SpikyBushSmoke
//   (SB_FlyingLeaves) trailer that follows it and is never destroyed, and has
//   no hit effect (the avifors_hit spawn is commented out).
// - HPBase.spellFire (FireCrab): Mesh None, fly HPParticle.Crabfire, hit
//   HPParticle.SmokeExplo_01 spawned ONLY in Flying.ProcessTouch (touching an
//   actor). A wall hit (Projectile.HitWall -> Explode -> Destroy) and the
//   LifeSpan expiry spawn no particle.
// - HPBase.spellIncendio: Mesh None, fly Incend_fly, hit Incend_hit, gesture
//   SpellShape_Incend; the baseSpell dynamic light (LightHue 165, LightSat 72,
//   LightBrightness 201, LightRadius 10) is inherited.

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::projectile_visuals {

using Vec3 = std::array<float, 3>;

inline constexpr float kTau = 6.283185307179586F;
inline constexpr std::int32_t kQuarterTurn = 16384;
// Engine.ZoneInfo ZoneGravity.Z default and SpikeyPlantSpike Lift.
inline constexpr float kDefaultZoneGravity = -950.0F;
inline constexpr float kSpikeLift = 400.0F;
inline constexpr std::size_t kMaximumTrackedProjectiles = 128;

enum class ProjectileKind : std::uint8_t { spiky_bush_spike, crab_fire };

// Per-class presentation, from the retail class defaults.
struct ProjectileClass {
    ProjectileKind kind{};
    std::string_view mesh;            // folded HPModels mesh, empty = particles only
    std::string_view trail_particle;  // emitter attached while flying
    std::string_view hit_particle;    // burst where the projectile dies, empty = none
    bool trail_outlives_projectile{};  // retail never destroys the trailer
    bool retail_spike_pitch{};         // SpikeyPlantSpike start_pitch quirk
    bool hit_only_on_touch{};          // hit_particle only for deaths reported as touches
    // Constant vertical acceleration used to recover the launch velocity
    // (zone gravity + Lift for spikes). NaN-free; 0 disables the recovery.
    float vertical_acceleration{};
};
[[nodiscard]] ProjectileClass SpikeClass(float zone_gravity = kDefaultZoneGravity);
[[nodiscard]] ProjectileClass CrabFireClass();

// One simulated projectile as a controller reports it (both spiky::Field and
// creature_sys::SpikyBushField spikes, creature_sys::FireCrabField shots).
struct ProjectileSample {
    std::int32_t owner{};
    Vec3 position{}, velocity{};
    float age{};
};

// UE rotator in rotation units (pitch, yaw, roll), wrapped to 0..65535.
using Rotator = std::array<std::int32_t, 3>;
[[nodiscard]] Rotator RotatorFromVector(const Vec3& direction);
// UE1 `v >> R`.
[[nodiscard]] Vec3 Rotate(const Vec3& v, const Rotator& rotation);

// SpikeyPlantSpike.BeginState / ShootSpikes: the spawn Rotation whose pitch
// becomes start_pitch, for a launch velocity.
[[nodiscard]] Rotator SpikeSpawnRotation(const Vec3& launch_velocity);
// SpikeyPlantSpike.Tick: rotator(travel) with start_pitch added.
[[nodiscard]] Rotator SpikeFlightRotation(const Vec3& travel, std::int32_t start_pitch);
// Launch velocity of a projectile under a constant vertical acceleration.
[[nodiscard]] Vec3 LaunchVelocity(const ProjectileSample& sample, float vertical_acceleration);

// A projectile that died by touching an actor this step (spellFire
// ProcessTouch), e.g. from the director's DamageHarry effect (actor = shot
// owner, position = HitLocation).
struct ProjectileTouch {
    std::int32_t owner{};
    Vec3 position{};
};

struct ProjectileInstance {
    std::uint32_t id{};         // stable while the projectile lives
    std::int32_t owner{};
    ProjectileKind kind{};
    Vec3 position{}, velocity{};
    Rotator rotation{};         // mesh rotation (retail rules per class)
    Vec3 forward{1, 0, 0}, up{0, 0, 1};  // mesh X and Z axes after rotation
    float age{};
};

// What the particle side must do; positions in Unreal units. An attached
// trail follows instances() by id every frame until release_trail.
struct FxRequest {
    enum class Kind : std::uint8_t { attach_trail, release_trail, burst };
    Kind kind{};
    std::uint32_t id{};         // projectile id (trail requests) or burst serial
    std::string particle_class; // folded "hpparticle.crabfire" etc.
    Vec3 position{};
    double time{};
};

// Matches controller samples frame to frame (owner, age continuity and
// position prediction), keeps stable ids, applies the retail mesh rotation
// and reports trail/hit particle requests. Bounded: at most
// kMaximumTrackedProjectiles per tracker.
class ProjectileTracker {
public:
    explicit ProjectileTracker(ProjectileClass cls = SpikeClass()) : class_(cls) {}
    void SetClass(const ProjectileClass& cls) { class_ = cls; }
    [[nodiscard]] const ProjectileClass& projectile_class() const { return class_; }
    // `clock` is monotonic scene seconds; samples are the controller's live
    // projectiles after its Advance. `touches` are this step's touch deaths:
    // a vanished projectile bursts its hit particle only when it matches one
    // (same owner, near its predicted position) if the class says
    // hit_only_on_touch; otherwise every death bursts.
    void Update(double clock, std::span<const ProjectileSample> samples, std::span<const ProjectileTouch> touches = {});
    void Clear();
    [[nodiscard]] const std::vector<ProjectileInstance>& instances() const { return live_; }
    [[nodiscard]] std::vector<FxRequest> DrainFx();
    // Positions of the last `count` trail points at `spacing` seconds,
    // newest first, reconstructed from the flight (no per-frame history).
    [[nodiscard]] std::vector<Vec3> TrailPoints(const ProjectileInstance& instance, unsigned count, float spacing) const;

private:
    struct Tracked {
        ProjectileInstance instance;
        std::int32_t start_pitch{};
        Vec3 launch{};
    };
    ProjectileClass class_;
    std::vector<Tracked> tracked_;
    std::vector<ProjectileInstance> live_;
    std::vector<FxRequest> fx_;
    std::uint32_t next_id_{1};
    double clock_{};
};

// Copies any controller projectile vector (fields owner/position/velocity/age).
template <class Projectile>
std::vector<ProjectileSample> Samples(const std::vector<Projectile>& projectiles) {
    std::vector<ProjectileSample> out;
    out.reserve(projectiles.size());
    for (const auto& p : projectiles) out.push_back({p.owner, {p.position[0], p.position[1], p.position[2]},
                                                     {p.velocity[0], p.velocity[1], p.velocity[2]}, p.age});
    return out;
}

// Owned assets these visuals need cooked (for quest_prepare_assets'
// per-map descriptors). Folded object paths; packages HPModels/HPParticle.
struct VisualAsset {
    std::string_view object;  // e.g. "hpmodels.skspikybushthornmesh"
    std::string_view use;
};
inline constexpr std::array<VisualAsset, 9> kProjectileVisualAssets{{
    {"hpmodels.skspikybushthornmesh", "SpikeyPlantSpike mesh (maps 6, 7, 11)"},
    {"hpmodels.skspikybushnothornsmesh", "SpikyBushNoThorns wither mesh (maps 6, 7, 11)"},
    {"hpparticle.hp_fx.general.spikybush_leaf", "SB_FlyingLeaves texture (spike trail)"},
    {"hpparticle.hp_fx.particles.flare4", "Spawn_flash_1/2/3 texture"},
    {"hpparticle.hp_fx.particles.les_sparkle_01", "Spawn_flash_4 (PadLock) texture"},
    {"hpmodels.sknorberteggshakemesh", "Lev2_fire1 AddFireseeds"},
    {"hpmodels.sknorberteggshakecrackedmesh", "Lev2_fire1 CrackTheEgg"},
    {"hpmodels.sknorbertegghatchedmesh", "Lev2_fire1 HatchTheEgg"},
    {"hpmodels.skhagridnorbertmesh", "Lev2_fire1 TriggerChangeActorMesh0 (never triggered in retail)"},
}};

// ---------------------------------------------------------------- spells --

// Dynamic light of a spell projectile (UE1 LightHue/LightSaturation/
// LightBrightness/LightRadius, WorldLightRadius = 25 * (LightRadius + 1) uu).
struct ProjectileLight {
    std::array<float, 3> color{};  // linear 0..1
    float radius_units{};
    bool enabled{};
};
[[nodiscard]] std::array<float, 3> UnrealLightColor(std::uint8_t hue, std::uint8_t saturation, std::uint8_t brightness);
// spell: folded spell class ("spellincendio", "spellflip", "spellfire").
[[nodiscard]] ProjectileLight SpellProjectileLight(std::string_view spell_class);

// Gesture particle FX (curSpell.default.GestureParticleEffectClass, e.g.
// SpellShape_Incend), as HPBase's `target` state draws it (DrawSpellFX): the
// emitter is spawned at the locked target, SpellLoc = HitLocation -
// (TargetDepth/2, 0, 0) >> player Rotation, with Rotation = player Rotation,
// DrawScale = TargetSize (target collision width, uu), Pattern = the spell's
// Gesture template (IncendioPattern) and ParticlesMax overridden by script:
// 0 when drawn on lock acquisition, 200 when EndState draws it for a baseChar
// victim with bGestureOnTargeting false. It does NOT trace the player's stroke.
// Class defaults kept: ParticlesPerSec 1000, EmitDelay 0.792 s, Lifetime 1+1 s,
// SizeWidth 1+8 uu, end scale 0+2, colour white -> (44,34,221).
// ASSUMED (native ParticleFX pattern emission is not decoded): each particle
// is born at a point on the template polyline (uniform by arc length), the
// template's unit square maps to a DrawScale-wide square centred on SpellLoc
// in the emitter's local Y (right, template x) / Z (up, template y) plane,
// and particle sizes are not multiplied by DrawScale.
struct GestureParticle {
    Vec3 position{};                    // Unreal units
    std::array<float, 4> color{1, 1, 1, 1};
    float size{};                       // uu
    bool operator==(const GestureParticle&) const = default;
};
struct GestureShapeStyle {
    float rate = 1000, emit_delay = 0.792F, life = 1, life_range = 1;
    float size = 1, size_range = 8, end_scale = 0, end_scale_range = 2;
    std::array<float, 3> end_color{44.0F / 255, 34.0F / 255, 221.0F / 255};
};
inline constexpr GestureShapeStyle kSpellShapeIncend{};

// When DrawSpellFX runs (HPBase target state).
enum class GestureShapeMoment : std::uint8_t {
    target_lock,  // lock acquired: drawn for non-baseChar victims or bGestureOnTargeting
    lock_end,     // EndState: drawn for baseChar victims with bGestureOnTargeting false
};
struct GestureShapeSpawn {
    bool spawn{};        // DrawSpellFX runs at this moment
    unsigned maximum{};  // ParticlesMax after the script override
};
// `fx_visible_from_lock` = an FX was already drawn on lock (EndState then only
// stops it).
[[nodiscard]] GestureShapeSpawn GestureShapeSpawnFor(GestureShapeMoment moment, bool victim_is_basechar,
                                                     bool gesture_on_targeting, bool fx_visible_from_lock = false);

struct GestureShapePlacement {
    Vec3 location{};      // SpellLoc
    Rotator rotation{};   // player Rotation
    float draw_scale{};   // TargetSize (uu)
};
// SpellLoc = HitLocation - (TargetDepth / 2, 0, 0) >> player Rotation.
[[nodiscard]] GestureShapePlacement GestureShapePlacementFor(const Vec3& hit_location, float target_width,
                                                             float target_depth, const Rotator& player_rotation);

// Particles `elapsed` seconds after the emitter spawned. `pattern` is the
// spell's Gesture template in its unit square (wand::Hp1Profile
// template_points); `maximum` comes from GestureShapeSpawnFor. Deterministic
// for a given serial (both eyes see the same particles).
[[nodiscard]] std::vector<GestureParticle> BuildGestureShapeParticles(
    std::span<const std::array<float, 2>> pattern, const GestureShapePlacement& placement, float elapsed,
    unsigned maximum, std::uint64_t serial, const GestureShapeStyle& style = kSpellShapeIncend);

}  // namespace hpvr::quest::projectile_visuals
