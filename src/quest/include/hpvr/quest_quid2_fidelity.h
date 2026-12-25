#pragma once

// Lev3_Quid2 (map 21) retail-fidelity data read from the owned
// census: what the story chapter needs beyond the match and the cutscene
// chain (quest_quid2_story.h). Pure census-in/data-out, host-tested in
// quest_quid2_fidelity_tests.cpp; the Android glue applies it.
//
// Behaviour summary:
//  - Mover AttachTag riders: HagridHutMover (9 s yaw sweep) carries the hut
//    camera CutCameraPos4, CommonMover1 carries CutCameraPos9,
//    PostTrollCommonMover1 lifts CutMark8 (the storybook camera's Preface
//    target) and PostTrollCommonMover2 orbits CutCameraPos13. Each cutscene
//    `Trigger <MoverTag>` starts the mover; the attached marks move with it.
//  - Actor Opacity: CutHarry2 (InvisHarry, the cloak reveal) is drawn at
//    Opacity 0.4 (translucent).
//  - Authored one-shots: SpecialEvent InvisSound (magic_sfx HAR_invisible) and
//    the mover sounds, which the cutscene triggers raise through the graph.
//  - Positional loops: the 13 QuidditchCrowd AMB_crowd_loop1_mono emitters on
//    the pitch, the Fire01/TorchFire02 torch_big1 fires in the three interiors
//    and the exterior AmbientSound (AMB_generic_room). Without them the scene
//    fell back to a head-locked s_fire_loop over the whole pitch.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::quidditch::quid2 {

// Rows that apply this presentation layer. Lev3_Quid2 only: Lev2_Quid1 keeps its cook and audio.
[[nodiscard]] constexpr bool HasRetailPresentation(unsigned map_id) { return map_id == 21; }
static_assert(HasRetailPresentation(21) && IsQuidditchMap(21) && !HasRetailPresentation(13));

namespace fidelity_detail {
[[nodiscard]] inline std::string Fold(std::string_view text) {
    std::string out(text);
    for (auto& c : out) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return out;
}
[[nodiscard]] inline std::string NameProperty(const wand::Hp1ActorVisual& actor, std::string_view name) {
    for (const auto& p : actor.serialized_properties)
        if (Fold(p.name) == name && p.text_value_serialized) return Fold(p.text_value);
    return {};
}
} // namespace fidelity_detail

struct MoverRider {
    std::int32_t mover_reference = 0;  // the Mover whose AttachTag names the rider
    std::int32_t rider_reference = 0;  // CutCameraPos / CutMark / CutDest
    std::string mover_tag;             // folded Tag (the cutscene `Trigger` argument)
};
// Mover.PostBeginPlay: every actor whose Tag equals the mover's AttachTag is
// based on it. Only cutscene marks are riders here (the chapter's cameras);
// the FireGrate and chair-helper movers have no AttachTag.
[[nodiscard]] inline std::vector<MoverRider> CollectMoverRiders(const wand::Hp1ActorVisualCensus& census) {
    using fidelity_detail::Fold;
    std::vector<MoverRider> riders;
    for (const auto& mover : census.actors) {
        const auto cls = Fold(mover.qualified_class_name);
        if (!cls.starts_with("engine.") || !cls.ends_with("mover")) continue;
        const auto attach = fidelity_detail::NameProperty(mover, "attachtag");
        if (attach.empty() || attach == "none") continue;
        for (const auto& rider : census.actors) {
            const auto rider_class = Fold(rider.qualified_class_name);
            if (rider.actor_reference == mover.actor_reference || Fold(rider.tag) != attach) continue;
            if (rider_class != "hpbase.cutcamerapos" && rider_class != "hpbase.cutmark" && rider_class != "hpbase.cutdest") continue;
            riders.push_back({mover.actor_reference, rider.actor_reference, Fold(mover.tag)});
        }
    }
    return riders;
}

struct ActorOpacity {
    std::int32_t actor_reference = 0;
    float opacity = 1;
};
// Actor.Opacity (HP1 float, 1 = opaque). Only translucent actors are listed.
[[nodiscard]] inline std::vector<ActorOpacity> CollectActorOpacity(const wand::Hp1ActorVisualCensus& census) {
    std::vector<ActorOpacity> out;
    for (const auto& actor : census.actors)
        for (const auto& p : actor.serialized_properties) {
            if (fidelity_detail::Fold(p.name) != "opacity" || p.value.size() != 4) continue;
            float value = 1;
            std::memcpy(&value, p.value.data(), 4);
            if (std::isfinite(value) && value >= 0 && value < 1) out.push_back({actor.actor_reference, value});
        }
    return out;
}

// Positional ambient emitters on this chapter, beyond Engine.AmbientSound and
// plain ParticleFX: the QuidditchCrowd loops and the HPParticle fires.
[[nodiscard]] inline bool IsAmbientEmitterClass(std::string_view qualified_class) {
    const auto cls = fidelity_detail::Fold(qualified_class);
    return cls == "engine.ambientsound" || cls == "engine.particlefx" || cls == "hub2.quidditchcrowd" ||
        cls == "hpparticle.fire01" || cls == "hpparticle.torchfire02";
}

// The ambient listener. The chapter's three interiors (post-troll common room,
// Hagrid's hut, Christmas common room) are seen only through CutScene3,
// HagridHutCut and CommonRoomCut while the player's body stays on the pitch,
// so during a cutscene the loops are heard from the cinematic camera. Other
// rows, and a cutscene with no camera, keep the body (`player`).
[[nodiscard]] inline std::array<float, 3> AmbientListener(unsigned map_id, bool cutscene, const std::array<float, 3>* camera,
                                                         const std::array<float, 3>& player) {
    return HasRetailPresentation(map_id) && cutscene && camera ? *camera : player;
}
// One emitter's loop gain, the runtime AmbientLoopGains rule: (1-d/r)^2 * volume.
// `radius` is SoundRadius*25 (unserialized SoundRadius keeps Actor's 32).
[[nodiscard]] inline float AmbientEmitterGain(float distance, float radius, float volume) {
    if (radius <= 0) return 0;
    const float g = std::clamp(1 - distance / radius, 0.0F, 1.0F);
    return g * g * volume;
}

} // namespace hpvr::quest::quidditch::quid2
