#pragma once

// Effects a retail pawn carries with it: the PHYS_Trailer ParticleFX its
// script spawns and the Halo sprite, on the shared ParticleFX renderer.
//
//   pawn                 trail (class)      halo (sprite, DrawScale)  retail source
//   Hub2.Snitch          Snitch_FX          Snitch_Halo  0.125        ParticleTrail / HaloClass defaults
//   Hub2.Bludger         Bludger_FX         Bludger_Halo 0.25         "
//   Hub2.Quaffle         Quaffle_FX         -                         "
//   Hub5.FlyingKey       Snitch_FX          Snitch_Halo  0.125        extends Snitch
//   Hub5.AngryKey        badkeys            -                         HaloClass=None
//   Tut1/Tut3 Peeves     PeevesTrail        -                         state patrol startup(), EndState Shutdown()
//   Hub3.BathroomClub    PeevesTrail        -                         Levitating.Tick, FallingState Shutdown()
//   HarryPotter.BroomHarry BroomTrail_02    -                         PostBeginPlay, AttachToOwner('BroomTail')
//
// Hub4.hub4Peeves, Hub2.h2barron and Hub3.BloodyBaron spawn none.
// Harry on a broom and the QuidPlayers also throw HarryPotter.BroomShadow on the
// ground: an ActorShadow decal of 0.9 x the body's length, STY_Modulated.
// QuidditchPawn.Hide()/Show(): the trail stops and starts emitting, the halo is
// hidden and shown. Emitters start switched off; the map runtime moves them.

#include "hpvr/quest_particle_fx.h"
#include "hpvr/quest_world_fx.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace hpvr::quest::pawn_fx {

struct Attachment {
    std::string_view pawn_class;    // folded
    std::string_view trail_class;   // folded HPParticle class, empty = none
    std::string_view halo_texture;  // folded texture path, empty = none
    float halo_size_uu{};           // texture USize x Halo DrawScale (owner DrawScale 1)
    std::array<float, 3> source_uu{};  // SourceWidth/Height/Depth.base set by the script, 0 = class value
};
inline constexpr std::array<Attachment, 9> kAttachments{{
    {"hub2.snitch", "hpparticle.snitch_fx", "hp_fx.general.snitch_halo", 256 * 0.125F, {}},
    {"hub2.bludger", "hpparticle.bludger_fx", "hp_fx.general.bludger_halo", 256 * 0.25F, {}},
    {"hub2.quaffle", "hpparticle.quaffle_fx", {}, 0, {}},
    {"hub5.flyingkey", "hpparticle.snitch_fx", "hp_fx.general.snitch_halo", 256 * 0.125F, {}},
    {"hub5.angrykey", "hpparticle.badkeys", {}, 0, {}},
    {"tut1.tut1peeves", "hpparticle.peevestrail", {}, 0, {}},
    {"tut3.tut3peeves", "hpparticle.peevestrail", {}, 0, {}},
    {"hub3.bathroomclub", "hpparticle.peevestrail", {}, 0, {70, 30, 30}},
    {"harrypotter.broomharry", "hpparticle.broomtrail_02", {}, 0, {}},
}};
[[nodiscard]] const Attachment* AttachmentFor(std::string_view folded_pawn_class);

// Emitter key of a pawn's halo (its trail is keyed by the actor reference itself).
[[nodiscard]] constexpr std::int32_t HaloReference(std::int32_t actor) { return -0x20000000 - actor; }

// Emitter key of a pawn's BroomShadow, and which pawns have one.
[[nodiscard]] constexpr std::int32_t ShadowReference(std::int32_t actor) { return -0x28000000 - actor; }
[[nodiscard]] constexpr bool HasBroomShadow(std::string_view folded_pawn_class) {
    return folded_pawn_class == "harrypotter.broomharry" || folded_pawn_class == "harrypotter.quidplayer";
}
// ASSUMED: GetRenderExtent() is the full mounted body, 1.78 m = 89 uu.
inline constexpr float kBroomShadowUnits = 89 * 0.9F;
inline constexpr float kShadowDropMeters = 8192 * 0.02F;  // MaxShadowDist

// An Actor sprite (DT_Sprite, STY_Translucent): one steady camera-facing quad.
[[nodiscard]] particle_fx::Params SpriteParams(std::string_view folded_texture, float size_uu,
                                               const std::array<float, 4>& color = {1, 1, 1, 1});

struct Report { std::size_t trails{}, halos{}, rejected{}, shadows{}; };
// Adds the emitters of every placed pawn of `census` in kAttachments (switched
// off). Pawns that already own a trail emitter keep it. Call after
// world_fx::Load and before the particle atlas is built.
Report Attach(world_fx::World& world, const std::filesystem::path& particle_package,
              const wand::Hp1ActorVisualCensus& census, const particle_fx::Frame& frame);

// The shadow of `actor` on the floor at `floor`, along `heading` (unit, horizontal).
void MoveShadow(world_fx::World& world, std::int32_t actor, const std::array<float, 3>& floor,
                const std::array<float, 3>& heading, bool visible);

// One frame of a pawn: the trail and halo follow; Hide()/Show() from `visible`.
void Move(world_fx::World& world, std::int32_t actor, const std::array<float, 3>& position, bool visible);

}  // namespace hpvr::quest::pawn_fx
