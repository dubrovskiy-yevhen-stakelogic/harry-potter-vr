#pragma once

// Hub2.SpikyBush KillMaimDestroy: the bush is destroyed and a
// SpikyBushNoThorns (HPModels.skspikybushnothornsMesh) is spawned at the same
// Location/Rotation/DrawScale. It plays 'wither' once, does not collide and is
// no spell target (class scripts Hub2.SpikyBush / SpikyBushNoThorns). On rows with
// kMapBushWitherMesh the cook adds one hidden draw per bush with that mesh; the scene shows it
// once the director reports the bush Withered. Portable: no scene types.
//
// The draw uses the mesh-variant reference convention (0x38000000 + actor * 8 + variant,
// quest_projectile_visuals_runtime.inl), so MeshSwapBoard would find the same draw as variant 0.

#include <cstdint>
#include <string_view>

namespace hpvr::quest::bush_wither {

inline constexpr std::int32_t kVariantReferenceBase = 0x38000000;
inline constexpr std::string_view kBushClass = "hub2.spikybush";
inline constexpr std::string_view kNoThornsClass = "Hub2.SpikyBushNoThorns";
inline constexpr std::string_view kNoThornsMesh = "skspikybushnothornsmesh";  // folded HPModels export name
inline constexpr std::string_view kNoThornsMeshPath = "HPModels.skspikybushnothornsMesh";
inline constexpr std::string_view kWitherClip = "wither";

[[nodiscard]] constexpr std::int32_t VariantReference(std::int32_t bush) { return kVariantReferenceBase + bush * 8; }
// True for every mesh-variant draw (any variant index), never for a placed actor,
// a cutscene child prototype (0x10000000 + n) or a SpawnThingy pickup (0x30000000 + n).
[[nodiscard]] constexpr bool IsVariantReference(std::int32_t reference) { return reference >= kVariantReferenceBase; }
[[nodiscard]] constexpr std::int32_t VariantActor(std::int32_t reference) { return (reference - kVariantReferenceBase) / 8; }

// Where the no-thorns 'wither' is in its one-shot playback. Withering starts at
// 0 the first time the scene shows it; a checkpoint restore of an already
// withered bush shows the last frame (retail restarts the level instead, the
// replacement is long finished by then).
[[nodiscard]] constexpr float WitherStartTime(bool restored, float clip_duration) { return restored ? clip_duration : 0.0F; }

}  // namespace hpvr::quest::bush_wither
