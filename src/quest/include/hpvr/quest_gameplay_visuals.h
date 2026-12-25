#pragma once

// Presentation of gameplay objects that the map controllers only
// simulate: RemChase bludger mines and the thrown Remembrall (map 9), Fire2
// SpikyBush spikes, FireCrab blasts and doxies (map 11), CreatureDirector
// spikes, crab shots and doxies (maps 6, 7, 12, 15) and DragonBush bean arcs
// (map 7). Each object is drawn through the ParticleFX GPU path (world_fx::World::gameplay,
// quest_particle_render.h) with the HPParticle classes retail attaches to it:
//
//   object              follows the object      trail (left behind)      end burst
//   Bludger mine        Bludger_Halo + mesh     Bludger_FX               Bludger_Explo (touch)
//   ThrownRemembrall    RememberAllMesh (9)     Quaffle_FX               -
//   SpikeyPlantSpike    core glow               Hub2.SpikyBushSmoke      -
//                                               (else SB_FlyingLeaves)
//   spellFire (crab)    Crabfire                -                        SmokeExplo_01 (touch)
//   Doxie1              -                       Doxie_fx                 -
//   JellyBean arc       core glow               -                        -
//
// Class parameters come from the owned HPParticle.u / Hub2.u defaults; a class that does not
// resolve falls back to a small soft glow ("core") so the object is never invisible.
//
// Frame: scene metres (the Android scene's local frame). Portable, no Vulkan.
//
// "Follow" emitters move with the object like a retail PHYS_Trailer emitter:
// particle_fx::MoveEmitter keeps the recent path, so particles stay
// where they were born. Trails are short bursts dropped every `trail_interval`
// seconds where the object is, for objects whose trail has its own class.

#include "hpvr/quest_particle_fx.h"
#include "hpvr/quest_world_fx.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hpvr::quest::gameplay_visuals {

using Vec3 = std::array<float, 3>;

enum class Kind : std::uint8_t { bludger_mine, remembrall, spike, crab_blast, doxie, bean,
    fire_seed, fire_plant, plant_steam, boulder,  // Lev2_fire1
    vold_straight, vold_tracking, vold_fireball, vold_circling, potion_flash, potion_sparkle, vold_lob,  // Lev5_Final
    spell_aloho, spell_wing };  // Harry's spellAloho / SPELLLEV
inline constexpr std::size_t kKindCount = 19;
[[nodiscard]] constexpr bool IsFinaleKind(Kind kind) { return kind >= Kind::vold_straight && kind <= Kind::vold_lob; }
[[nodiscard]] constexpr bool IsSpellKind(Kind kind) { return kind >= Kind::spell_aloho; }
[[nodiscard]] constexpr bool IsFire1Kind(Kind kind) { return kind >= Kind::fire_seed && kind <= Kind::boulder; }

struct Style {
    Kind kind{};
    std::string_view label;
    // Folded qualified class names; each list is tried in order, first resolved wins.
    std::array<std::string_view, 2> follow;  // emitter glued to the object
    std::array<std::string_view, 2> trail;   // segments dropped along the path
    std::string_view end;                    // burst on an explicit `burst` ending
    bool core{};                             // add the core glow unless a cooked mesh draws the body
    std::array<float, 4> core_color{1, 1, 1, 1};
    float core_size_uu{8};
    float trail_interval{0.1F};              // seconds between trail segments
};
[[nodiscard]] const std::array<Style, kKindCount>& Styles();
[[nodiscard]] const Style& StyleFor(Kind kind);
// Every class name the styles can use, folded, de-duplicated (load list).
[[nodiscard]] std::vector<std::string> RequiredClasses();

// Core glow: a steady, unlit soft sprite of the style colour (empty texture,
// so the atlas glow fallback tile draws it).
[[nodiscard]] particle_fx::Params CoreParams(const std::array<float, 4>& color, float size_uu);
// A trail segment: the class with emission limited to one interval's worth.
[[nodiscard]] particle_fx::Params SegmentParams(const particle_fx::Params& cls, float interval);

// Resolved Params per folded class name (only classes that decoded).
struct ClassTable {
    std::map<std::string, particle_fx::Params, std::less<>> params;
    [[nodiscard]] const particle_fx::Params* Find(std::string_view folded) const;
    // First resolved class of a candidate list, or nullptr.
    [[nodiscard]] const particle_fx::Params* First(std::span<const std::string_view> candidates) const;
};
// Resolves RequiredClasses() from already-decoded defaults (HPParticle.u plus
// any extra package such as Hub2.u). Missing classes are simply absent.
[[nodiscard]] ClassTable ResolveClasses(std::span<const particle_fx::ClassDefaults* const> packages);
// Decodes HPParticle.u and Hub2.u under `data_root` (System/ or system/).
[[nodiscard]] ClassTable LoadClasses(const std::filesystem::path& data_root);

struct Sample {
    Kind kind{};
    std::uint64_t key{};  // stable per object while it lives
    Vec3 position{};      // scene metres
    bool meshed{};        // a cooked mesh draws the body: no core glow (GameplayMeshesFor)
};
enum class End : std::uint8_t { fade, burst };
struct Ending {
    Kind kind{};
    std::uint64_t key{};
    Vec3 position{};
    End end{End::fade};
};

// Stable key for an object that never moves (a lying mine): its location bits.
[[nodiscard]] std::uint64_t LocationKey(const Vec3& location);

struct PresenterStats {
    std::size_t tracked{}, follow_emitters{}, segments{}, bursts{}, evicted{};
};

inline constexpr std::size_t kMaximumGameplayEmitters = 192;
inline constexpr std::size_t kMaximumTracked = 160;

class Presenter {
public:
    // Registers the resolved classes; world.gameplay_classes gets every class
    // (and the core) so the load-time atlas holds their textures.
    void Load(ClassTable classes, world_fx::World& world);
    [[nodiscard]] bool loaded() const { return loaded_; }
    // One frame. `alive` lists every object present now; a tracked object that
    // is missing ends with `fade` unless `endings` names it. Endings for
    // untracked keys still burst (an object that lived less than a frame).
    void Update(world_fx::World& world, std::span<const Sample> alive, std::span<const Ending> endings = {});
    // Removes every presenter emitter (map restart, checkpoint restore).
    void Clear(world_fx::World& world);
    [[nodiscard]] const PresenterStats& stats() const { return stats_; }
    [[nodiscard]] std::size_t tracked() const { return tracks_.size(); }
    [[nodiscard]] const ClassTable& classes() const { return classes_; }

private:
    struct Track {
        Vec3 position{};
        double last_segment{-1.0e9};
        std::int32_t follow{}, core{};  // emitter ids in world.gameplay (0 = none)
        bool seen{};
    };
    using Key = std::pair<std::uint8_t, std::uint64_t>;
    std::int32_t Spawn(world_fx::World& world, const particle_fx::Params& params, const Vec3& position, bool persistent);
    void Release(world_fx::World& world, std::int32_t id);
    void Move(world_fx::World& world, std::int32_t id, const Vec3& position);
    void Bound(world_fx::World& world);

    ClassTable classes_;
    std::array<const particle_fx::Params*, kKindCount> follow_{}, trail_{}, end_{};
    std::array<particle_fx::Params, kKindCount> core_{};
    std::map<Key, Track> tracks_;
    std::uint32_t serial_{1};
    PresenterStats stats_;
    bool loaded_{};
};

// ---- Mesh variants (SpikyBushNoThorns) -------------------------------------
// A mesh an actor switches to at runtime is cooked as its own hidden
// CharacterDraw at the actor's origin; its actor_reference encodes the actor
// and a slot (same encoding as A/quest_projectile_visuals_runtime.inl).
inline constexpr std::int32_t kMeshVariantReferenceBase = 0x38000000;
[[nodiscard]] constexpr std::int32_t MeshVariantReference(std::int32_t actor, unsigned slot) {
    return kMeshVariantReferenceBase + actor * 8 + static_cast<std::int32_t>(slot & 7U);
}
[[nodiscard]] constexpr bool IsMeshVariantReference(std::int32_t reference) {
    return reference >= kMeshVariantReferenceBase && reference < kMeshVariantReferenceBase + (0x07ffffff & ~7);
}
[[nodiscard]] constexpr std::int32_t MeshVariantActor(std::int32_t reference) {
    return (reference - kMeshVariantReferenceBase) / 8;
}
// Campaign rows whose cook carries the variants (a row joins with a re-cook and
// a CookRevision bump). Lev2_Inc_B (7): its 6 SpikyBush wither into
// SpikyBushNoThorns. Rows 6, 11, 12 and 15 also place bushes or
// TriggerChangeActorMesh targets; they keep their cooks for now.
// TriggerChangeActorMesh targets (rows 12 and 28) belong to hpvr/quest_mesh_variants.h.
inline constexpr std::array<unsigned, 1> kMeshVariantRows{7};
[[nodiscard]] constexpr bool CooksMeshVariants(unsigned map_id) {
    for (const auto row : kMeshVariantRows) if (row == map_id) return true;
    return false;
}
struct MeshVariant {
    std::int32_t actor{};
    unsigned slot{};
    std::string mesh;   // folded "hpmodels.skspikybushnothornsmesh"
    std::string clip;   // played once when shown ("wither"), empty = keep
};
// Every (actor, mesh) the map can switch to: class replacements
// (mesh_swap::kSpikyBushNoThorns) and TriggerChangeActorMesh targets, in
// census order, slots numbered per actor. Bounded at 8 per actor.
[[nodiscard]] std::vector<MeshVariant> MeshVariantsFor(const wand::Hp1ActorVisualCensus& census);

// ---- Gameplay object meshes (retail meshes of simulated objects) ----------
// An object the controller only simulates (a lying Bludger mine, the thrown
// Remembrall) gets a pool of hidden cast draws of its retail mesh, cooked at
// the anchor actor's placement with actor_reference MeshVariantReference(
// anchor, slot); the scene moves them by cutscene_offset (yaw-only draws, so
// only round bodies go here) and hides the core glow (Sample::meshed).
// Per row, data-driven; a row joins with a re-cook and a CookRevision bump.
struct GameplayMesh {
    unsigned map_id{};
    Kind kind{};
    std::string_view anchor_class;  // folded class of the placed actor the pool is cooked at
    std::string_view cast_class;    // class name the pool draws carry
    std::string_view package;       // System/<package> holding the SkeletalMesh export
    std::string_view mesh;          // folded export name
    unsigned first_slot{}, count{};
};
// Lev2_RemChase (9): Hub2.ThrownRemembrall's runtime mesh HProps.RememberAllMesh
// and Hub2.Bludger's default mesh HProps.QuidditchBludgerMesh (DeployAsMine;
// one mine every 5-9 s for 20 s, so at most 4 lie at once).
inline constexpr std::array<GameplayMesh, 2> kGameplayMeshes{{
    {9, Kind::remembrall, "hub2.thrownremembrall", "Hub2.ThrownRemembrall", "HProps.u", "rememberallmesh", 0, 1},
    {9, Kind::bludger_mine, "hub2.thrownremembrall", "Hub2.Bludger", "HProps.u", "quidditchbludgermesh", 1, 6},
}};
[[nodiscard]] constexpr bool CooksGameplayMeshes(unsigned map_id) {
    for (const auto& m : kGameplayMeshes) if (m.map_id == map_id) return true;
    return false;
}
struct GameplayMeshDraw {
    const GameplayMesh* mesh{};
    std::int32_t anchor{};     // census actor the draw is cooked at
    std::int32_t reference{};  // MeshVariantReference(anchor, slot)
};
// Every pool draw of the row (empty when the row has none or the anchor is
// not placed exactly once), in kGameplayMeshes order.
[[nodiscard]] std::vector<GameplayMeshDraw> GameplayMeshesFor(unsigned map_id, const wand::Hp1ActorVisualCensus& census);
// Stable pool slots: an object keeps its slot while it is alive; a slot freed
// by an object that is gone is reused. `slots` holds one key per slot (0 =
// free). Returns the slot per `alive` entry (nullopt when the pool is full).
[[nodiscard]] std::vector<std::optional<std::size_t>> AssignPoolSlots(std::vector<std::uint64_t>& slots,
                                                                      std::span<const std::uint64_t> alive);

// ---- DragonBush / SpawnThingy bean flight (visual only) --------------------
// A bean that flies a precomputed arc (spawn_visuals::BuildSpawnArc path,
// converted to scene metres), rests where it landed for `rest_seconds`, then
// fades. Used where the row has no bean pickup for the spawner.
struct BeanFlight {
    std::uint64_t key{};
    std::vector<Vec3> path;  // evenly spaced in time
    float duration{};
    double start{};
    float rest_seconds{6};
};
// Position at `clock`, nullopt once the flight and its rest are over.
[[nodiscard]] std::optional<Vec3> BeanFlightPosition(const BeanFlight& flight, double clock);

}  // namespace hpvr::quest::gameplay_visuals
