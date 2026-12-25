#pragma once

// Generic mesh swaps. Portable and render-free.
//
// 1. HPBase.TriggerChangeActorMesh (Lev2_fire1 Norbert egg stages, Hagrid's
//    Norbert mesh; also on Inc_A, Sneak, fluffy, Final). Retail Trigger and
//    Touch both run ProcessTrigger: the FIRST actor whose Tag equals the
//    trigger's Event (AllActors order) gets Mesh = NewMesh and SkelAnim =
//    NewSkelAnim when those are set. Quirk kept: LoopAnim(AnimToPlay) runs
//    on the TRIGGER itself, so the target keeps its current sequence name.
//    No target -> nothing happens (fire1 ChangeCutHarryAnims -> CutHarry).
// 2. Class replacements spawned by a script, e.g. Hub2.SpikyBush
//    KillMaimDestroy -> SpikyBushNoThorns at the same Location/Rotation,
//    DrawScale and collision size, playing 'wither' once, no collision.
//
// The board only tracks which mesh each actor shows and reports changes;
// the scene owns the loaded geometry (one draw per variant).

#include "hpvr/hp1_gesture.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::mesh_swap {

struct MeshSwapRule {
    std::int32_t trigger{};    // TriggerChangeActorMesh actor
    std::string trigger_tag;   // folded Tag (what the graph dispatches)
    std::string target_tag;    // folded Event
    std::int32_t target{};     // resolved actor, 0 = none in the map
    std::string mesh;          // folded NewMesh object path, empty = unchanged
    std::string skel_anim;     // folded NewSkelAnim object path, empty = unchanged
    std::string anim_to_play;  // folded AnimToPlay (plays on the trigger: no effect on target)
};

struct ClassReplacement {
    std::string_view from_class;
    std::string_view to_class;
    std::string_view mesh;  // folded replacement mesh
    std::string_view clip;  // played once on the replacement
    bool loop{};
    bool collides{};
    bool targetable{};
};
inline constexpr ClassReplacement kSpikyBushNoThorns{
    "hub2.spikybush", "hub2.spikybushnothorns", "hpmodels.skspikybushnothornsmesh", "wither", false, false, false};
[[nodiscard]] const ClassReplacement* FindClassReplacement(std::string_view folded_class);

struct MeshChange {
    std::int32_t actor{};
    std::string mesh;       // empty = keep the current mesh
    std::string skel_anim;  // empty = keep
    std::string clip;       // empty = keep the current sequence
    bool restart_clip{};
    std::optional<bool> loop, collides, targetable;
    std::string replacement_class;  // set by a class replacement
};

class MeshSwapBoard {
public:
    // Reads every TriggerChangeActorMesh and the original mesh of every
    // actor that is a rule target or a replaceable class.
    bool Load(const wand::Hp1ActorVisualCensus& census);
    void Clear();

    // actor_trigger (or touch) for a TriggerChangeActorMesh actor.
    std::optional<MeshChange> Trigger(std::int32_t trigger_actor);
    // A script replaced `actor` (e.g. a burnt SpikyBush). Idempotent: a
    // second call returns nothing.
    std::optional<MeshChange> Replace(std::int32_t actor);
    // Convenience for controllers that only report a clip: a SpikyBush pose
    // asking for 'wither' means KillMaimDestroy already ran.
    std::optional<MeshChange> ReplaceForClip(std::int32_t actor, std::string_view clip);

    [[nodiscard]] const std::vector<MeshSwapRule>& rules() const { return rules_; }
    [[nodiscard]] std::string CurrentMesh(std::int32_t actor) const;
    [[nodiscard]] bool Replaced(std::int32_t actor) const { return replaced_.contains(actor); }
    // Every mesh the scene must cook for the swaps of this map (folded).
    [[nodiscard]] std::vector<std::string> RequiredMeshes() const;
    // Changes that reproduce the current state from a fresh load (checkpoint
    // restore / level restart replays these on the scene draws).
    [[nodiscard]] std::vector<MeshChange> CurrentChanges() const;

    // "MSW1 <fingerprint> <n> {actor mesh|- skel|- replaced}..." - text, no spaces in values.
    [[nodiscard]] std::string Serialize() const;
    // Transactional: a foreign fingerprint or corrupt text leaves the board as it was.
    bool Restore(std::string_view text);
    [[nodiscard]] std::uint64_t fingerprint() const { return fingerprint_; }

private:
    struct Shown {
        std::string mesh, skel_anim;
    };
    std::vector<MeshSwapRule> rules_;
    std::map<std::int32_t, std::string> original_mesh_;   // actor -> census mesh (folded) or class
    std::map<std::int32_t, std::string> actor_class_;     // replaceable / target actors
    std::map<std::int32_t, Shown> shown_;                 // swapped actors only
    std::map<std::int32_t, std::string> replaced_;        // actor -> replacement class
    std::uint64_t fingerprint_{};
};

}  // namespace hpvr::quest::mesh_swap
