#pragma once

// SpawnThingy presentation. Beans and wizard cards get
// their retail launch arc, and particle spawners (HPParticle.Spawn_flash_1..4,
// PadLock's flash) become timed bursts. Portable and render-free; Unreal
// units and axes (X forward, Y right, Z up).
//
// Retail behaviour:
// - HPBase.SpawnThingy.Trigger spawns SpawnClass at its Location (SpawnTag
//   as Tag) on EVERY trigger. Only a JellyBean with bDirectional gets a
//   velocity: (96 - 32 + Rand(64), 0, 40) >> Rotation, times fVelocityModifier.
// - HProps.Jellybean.Spawned: PHYS_Falling, bBounce. HitWall halves the
//   velocity and mirrors it by the normal; bean_bounce plays when |Vz| > 5
//   during the 5 s after the first hit. State beano spins Yaw 30000 u/s.
// - Every spawned Jellybean (directional or not) gets PHYS_Falling; a
//   non-directional one drops from rest.
// - HProps.WizzardCardIcon.Spawned (WCScamander, WCSlytherin, ...):
//   PHYS_Falling from rest, bBounce, state bouncing (HitWall halves and
//   mirrors the velocity; yaw spins 50000 u/s), spawns WizCard_explo and
//   Spawn_Flash_1 at its location, plays pickup_wizardcard and
//   wizardcard_rotate. Collision 30 uu: WizzardCardIcon serializes no
//   collision size and inherits HPBase.baseProps CollisionRadius =
//   CollisionHeight = 30 (HPBase.u class 23).
// - HProps.PadLock (flash = HPParticle.Spawn_flash_4) spawns its flash when
//   triggered, then destroys itself after timetoUnlock (0.1 s).

#include "hpvr/hp1_gesture.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::spawn_visuals {

using Vec3 = std::array<float, 3>;

inline constexpr float kDefaultZoneGravity = -950.0F;
inline constexpr float kBeanSpinUnitsPerSecond = 30000.0F;
inline constexpr float kBeanBounceSoundSpeed = 5.0F;
inline constexpr float kBeanBounceSoundWindow = 5.0F;
inline constexpr float kBeanCollisionRadius = 10.0F;  // Jellybean CollisionRadius/Height
inline constexpr float kCardSpinUnitsPerSecond = 50000.0F;
inline constexpr float kCardCollisionRadius = 30.0F;  // HPBase.baseProps default (WizzardCardIcon does not override)
inline constexpr std::array<std::string_view, 2> kCardSpawnParticles{"hpparticle.wizcard_explo",
                                                                      "hpparticle.spawn_flash_1"};
inline constexpr std::array<std::string_view, 2> kCardSpawnSounds{"HPSounds.magic_sfx.pickup_wizardcard",
                                                                   "HPSounds.magic_sfx.wizardcard_rotate"};
inline constexpr std::size_t kArcPoints = 17;          // BeanDraw::emission_path size
inline constexpr std::string_view kBeanBounceSound = "HPSounds.Magic_sfx.bean_bounce";
inline constexpr std::string_view kPadLockFlash = "hpparticle.spawn_flash_4";

enum class SpawnKind : std::uint8_t { bean, card, particle, other };

struct Spawner {
    std::int32_t actor{};
    std::string tag;          // folded Actor.Tag (the graph's trigger name)
    std::string spawn_class;  // folded "hprops.greenjellybean", "hpparticle.spawn_flash_1"
    std::string spawn_tag;    // folded SpawnTag
    SpawnKind kind{SpawnKind::other};
    Vec3 location{};
    std::array<std::int32_t, 3> rotation{};
    float velocity_modifier{1};
    bool directional{};
};

[[nodiscard]] SpawnKind ClassifySpawnClass(std::string_view folded_class);
// Every HPBase.SpawnThingy of a map census, plus one particle spawner per
// HProps.PadLock (its flash class, at the padlock).
[[nodiscard]] std::vector<Spawner> LoadSpawners(const wand::Hp1ActorVisualCensus& census);

// Ground probe: the highest floor Z at or below `point` (uu), if any.
using FloorProbe = std::function<std::optional<float>(const Vec3& point)>;
// The first wall a bean centre crosses from `from` to `to` (uu). `fraction` is
// along the segment, `normal` a unit vector facing `from`. Floors are the FloorProbe's; a WallProbe answers
// the other surfaces (walls, cabinet sides, ceilings).
struct WallHit {
    float fraction{};
    Vec3 normal{};
};
using WallProbe = std::function<std::optional<WallHit>(const Vec3& from, const Vec3& to)>;

struct ArcBounce {
    float time{};
    Vec3 position{};
    float vertical_speed{};  // |Vz| before the bounce
    bool sound{};            // bean_bounce plays
};
struct SpawnArc {
    std::array<Vec3, kArcPoints> path{};  // evenly spaced in time, bean centre
    float duration{};                      // seconds from spawn to rest (0 = static)
    std::vector<ArcBounce> bounces;
    Vec3 launch_velocity{};
    float spin_units_per_second{};         // beano 30000, card bouncing 50000, 0 = none
    std::vector<std::string_view> spawn_sounds;  // played once at spawn (cards)
    [[nodiscard]] Vec3 At(float seconds) const;
    // Retail spin: yaw (rotation units) after `seconds` (default: beano).
    [[nodiscard]] static std::int32_t SpinYaw(std::int32_t start_yaw, float seconds,
                                              float units_per_second = kBeanSpinUnitsPerSecond);
};

// `random64` is the Rand(64) draw (0..63). Directional beans launch; other
// beans and wizard cards drop from rest; particle/other spawners yield a
// static arc at their location. The flight is integrated at
// 120 Hz for at most `max_seconds` and settles once a bounce leaves less than
// `rest_speed` uu/s vertically.
// With a `wall` probe the bean also bounces off walls (Jellybean.HitWall: Velocity *= 0.5, mirrored by the
// wall normal), as UE1 PHYS_Falling collides with the BSP; without one it only meets floors.
[[nodiscard]] SpawnArc BuildSpawnArc(const Spawner& spawner, unsigned random64, const FloorProbe& floor,
                                     float zone_gravity = kDefaultZoneGravity, float max_seconds = 3.0F,
                                     float rest_speed = 20.0F, const WallProbe* wall = nullptr);

// Spawned particle bursts (Spawn_flash_*, PadLock flash). Time is scene seconds.
struct Burst {
    std::uint32_t serial{};
    std::int32_t spawner{};
    std::string particle_class;
    Vec3 position{};
    double start{};
};
class SpawnFlashBoard {
public:
    void Load(std::vector<Spawner> spawners);
    // MapEventGraph actor_trigger for a spawner (or PadLock). Returns the new
    // bursts: the spawned particle class, or for a card spawner the card's own
    // WizCard_explo + Spawn_Flash_1; empty when the actor spawns no particle.
    std::vector<Burst> Trigger(std::int32_t actor, double time);
    // Bursts started since the last drain.
    [[nodiscard]] std::vector<Burst> Drain();
    // Bursts still alive after `lifetime` seconds are dropped.
    void Prune(double time, float lifetime);
    [[nodiscard]] const std::vector<Burst>& active() const { return active_; }
    [[nodiscard]] const std::vector<Spawner>& spawners() const { return spawners_; }
    [[nodiscard]] const Spawner* Find(std::int32_t actor) const;
    void Clear() { active_.clear(); pending_.clear(); }

private:
    std::vector<Spawner> spawners_;
    std::vector<Burst> active_, pending_;
    std::uint32_t next_serial_{1};
};

// Fallback sprites for a Spawn_flash burst when the generic ParticleFX path has no draw:
// ParticlesMax 5 flare4 sprites, SizeDelay 2, Chaos 3 with ChaosDelay 0.5 (class defaults). The
// FloatParams (rate, speed, lifetime, colours, size) are not decoded, so this uses ASSUMED
// values: 1 s life, 40 uu spread, 24 uu sprites, white-gold fading.
struct FlashSprite {
    Vec3 position{};
    std::array<float, 4> color{1, 1, 1, 1};
    float size{};  // uu
};
[[nodiscard]] std::vector<FlashSprite> BuildFlashSprites(const Burst& burst, double time);

}  // namespace hpvr::quest::spawn_visuals
