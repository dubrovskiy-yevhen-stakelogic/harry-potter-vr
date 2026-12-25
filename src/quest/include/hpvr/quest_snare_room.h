#pragma once

// Lev5_Snare (The Devil's Snare, campaign id 25) room director.
// Owns the map-specific gameplay on top of the generic controllers:
//   - 5 Hog2.DevilsSnareNew + 2 Hog2.SausageRollKidOnAStick (quest_snare_new.h)
//   - HPBase.BossEncounterTrigger in encounter mode (bDontNeedABoss, no Event):
//     one-shot (bDisabled), fixed facing from the trigger yaw, casting allowed,
//     bExtendedTargetting -> 1024 uu target trace instead of 512
//   - HPBase.TriggerChangeActorProps: tri-state SetCollision on Tag == Event
//   - Engine.BlockPlayer pen walls (CT_Box) reused from quest_hazards.h
//   - plain Engine.Mover AttachTag carriers (MoveBlockAlls sinks the pen walls)
//   - the exit stem from the win cutscene's ChangeLevel line
//   - a VR comfort fade when the player's head leaves the pen physically
// Unreal units and axes (see quest_creature_common.h). Render-free and
// host-tested; the Android adapter is A/quest_snare_room_runtime.inl.
//
// Event routing:
//   MapEventGraph actor_trigger / mover_trigger(ref) -> SnareRoom::TriggerActor
//   SnareRoom effects: TriggerEvent (EndCutScene) -> MapEventGraph::Dispatch,
//   DamageHarry -> health, Sound -> world effect, BossEncounter -> hold/aim.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_creature_common.h"
#include "hpvr/quest_hazards.h"
#include "hpvr/quest_snare_new.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <filesystem>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::snare {

using creature_sys::Context;
using creature_sys::Effect;
using creature_sys::EffectKind;
using creature_sys::Pose;
using creature_sys::Spell;
using creature_sys::Vec3;

// Campaign row 25 of quest_maps.h: the stems come from the table, Lev5_fluffy's row names this
// map as its exit.
using quest::kSnareMapId;  // 25
static_assert(FindQuestMap(kSnareMapId) != nullptr && FindQuestMap(kSnareMapId - 1) != nullptr);
inline constexpr std::string_view kSnareMapStem = "lev5_snare";
inline constexpr std::string_view kSnareEnteredFrom = "lev5_fluffy";
inline constexpr std::string_view kSnareExitStem = FindQuestMap(kSnareMapId)->next_stem;
static_assert(FindQuestMap(kSnareMapId)->package_path == "Maps/Lev5_Snare.unr" &&
              FindQuestMap(kSnareMapId - 1)->next_stem == kSnareMapStem && kSnareExitStem == "lev5_flykeys");

struct EncounterConfig {
    std::int32_t actor = 0;
    std::string tag, event;
    Vec3 position{};
    float yaw = 0;
    bool can_cast = false, fixed_face = false, extended_targeting = false, dont_need_boss = false, lock_onto_boss = false;
};
struct EncounterState {
    bool active = false;          // baseHarry.StartBossEncounter ran
    bool disabled = false;        // BossEncounterTrigger.bDisabled (one-shot)
    float face_yaw = 0;           // vFixedFaceDirection (VR: aim default, never a yaw lock)
    float target_range = 512;     // HPBase target trace: 1024 with bExtendedTargetting
    bool can_cast = true;
};

struct ActorPropsConfig {          // HPBase.TriggerChangeActorProps
    std::int32_t actor = 0;
    std::string tag, event;
    int collide = 0, block_actors = 0, block_players = 0;   // 1 true, -1 false, 0 keep
};

struct AttachMoverConfig {         // Engine.Mover with AttachTag (TriggerToggle)
    std::int32_t actor = 0;
    std::string tag, attach_tag;
    Vec3 key1{};
    float move_time = 1;
    bool toggle = true;
};
struct AttachMover {
    AttachMoverConfig config;
    float alpha = 0;              // 0 = KeyPos[0], 1 = KeyPos[1]
    bool opening = false, moving = false;
};

struct SnareRoomCensus {
    std::vector<creature_sys::SnareNewConfig> snares;
    std::vector<creature_sys::SnareKidConfig> kids;
    std::vector<EncounterConfig> encounters;
    std::vector<ActorPropsConfig> props;
    std::vector<AttachMoverConfig> movers;
    std::vector<creature_sys::BlockerConfig> blockers;
    std::map<std::int32_t, std::string> class_of;
    std::string exit_stem;            // win cutscene ChangeLevel, folded, ".unr" stripped
    std::string intro_cutscene;       // bLevelLoadStarts scene (object name, folded)
    std::int32_t player_actor = 0;    // level-placed HarryPotter.Harry
};

// ChangeLevel names -> campaign stems: the shared QuestLevelStem (quest_maps.h).
using ::hpvr::quest::QuestLevelStem;
// ChangeLevel argument -> campaign stem ("Lev5_snare.unr" -> "lev5_snare").
// Same rule as quest_maps.h QuestLevelStem.
std::string NormalizeLevelStem(std::string_view name);

bool LoadSnareRoomCensus(const wand::Hp1ActorVisualCensus& census, SnareRoomCensus& output, std::string* error = nullptr);

// Samples BonePos(TENT_Bone17/21/25/27) over 'grow' and 'retract' from the
// owned skdevilplant2Mesh (bone-weighted centroid of each bone's points).
bool BuildSnareRig(const wand::Hp1SkeletalSkin& skin, const wand::Hp1Animation& animation,
                   creature_sys::SnareRig& rig, std::string* error = nullptr);
// BonePos('Ron' / 'Hermione') at idle1 frame 0, actor space before yaw.
std::optional<Vec3> KidHeadOffset(const wand::Hp1SkeletalSkin& skin, const wand::Hp1Animation& animation,
                                  std::string_view bone);
// Owned clip durations by folded sequence name (track_time, as CharacterDraw).
creature_sys::ClipTable ClipsFromAnimation(const wand::Hp1Animation& animation);

// Owned set-up the scene loader and the prepare read-back share:
// census, the skdevilplant2Mesh rig (fallback rig when it cannot be sampled),
// both kid head bones and the owned clip durations, all from
// <root>/System/HPModels.u. `room` is loaded on success.
struct OwnedSnareRoomReport {
    bool owned_rig = false;
    unsigned kid_heads = 0;      // kids whose head offset came from the owned bone
    std::size_t snares = 0, kids = 0, blockers = 0, movers = 0;
};
class SnareRoom;
bool LoadOwnedSnareRoom(const std::filesystem::path& root, const wand::Hp1ActorVisualCensus& census, SnareRoom& room,
                        std::uint32_t seed, OwnedSnareRoomReport* report = nullptr, std::string* error = nullptr);

struct SpellTarget {
    std::int32_t actor = 0;     // the snare / kid actor (its spawned head has no map reference)
    Vec3 position{};
    float radius = 0, height = 0;
    bool targetable = true;
};

class SnareRoom {
public:
    bool Load(const SnareRoomCensus& census, std::uint32_t seed = 1);
    void Clear();
    void SetSnareClips(const creature_sys::ClipTable& clips) { if (!clips.seconds.empty()) snares_.SetClips(clips); }
    void SetKidClips(const creature_sys::ClipTable& clips) { if (!clips.seconds.empty()) kids_.SetClips(clips); }
    void SetRig(const creature_sys::SnareRig& rig) { snares_.SetRig(rig); }

    [[nodiscard]] bool Owns(std::int32_t actor) const { return class_of_.contains(actor); }
    // MapEventGraph actor_trigger / mover_trigger for `actor`.
    bool TriggerActor(std::int32_t actor, const Context& context);
    // A Tag dispatched outside the graph (tests, cutscene ops on a non-graph path).
    bool Trigger(std::string_view tag, const Context& context);
    // Incendio-hit hook: true when `actor` belongs to the room (projectile consumed).
    bool ApplySpell(std::int32_t actor, Spell spell, const Context& context);

    void Advance(float seconds, const Context& context);
    [[nodiscard]] std::vector<Effect> DrainEffects();
    [[nodiscard]] std::vector<Pose> Poses() const;
    [[nodiscard]] std::vector<SpellTarget> SpellTargets() const;

    // Harry's collision cylinder against the enabled pen walls.
    bool ResolvePlayer(Vec3& centre, float radius = 15, float half_height = 42) const {
        return blockers_.ResolvePlayer(centre, radius, half_height);
    }
    // 0 inside the pen (or when no pen is closed), rising to 1 when the head is
    // 40 uu (~0.8 m) outside it: the VR replacement for the retail yaw lock.
    [[nodiscard]] float PenFade(const Vec3& head) const;
    [[nodiscard]] bool PenClosed() const;

    [[nodiscard]] const EncounterState& encounter() const { return encounter_; }
    [[nodiscard]] bool complete() const { return kids_.freed(); }
    [[nodiscard]] const std::string& exit_stem() const { return exit_stem_; }
    [[nodiscard]] const creature_sys::Blockers& blockers() const { return blockers_; }
    [[nodiscard]] creature_sys::SnareNewField& snares() { return snares_; }
    [[nodiscard]] const creature_sys::SnareNewField& snares() const { return snares_; }
    [[nodiscard]] creature_sys::SnareKidField& kids() { return kids_; }
    [[nodiscard]] const creature_sys::SnareKidField& kids() const { return kids_; }
    [[nodiscard]] const std::vector<AttachMover>& movers() const { return movers_; }

    // Checkpoint (SN2): kid stages, DevilsSnareNew toggles/state, encounter flag
    // and pen state. Transactional;
    // a foreign fingerprint is rejected.
    [[nodiscard]] std::string Serialize() const;
    bool Restore(std::string_view state);

private:
    void ApplyProps(const ActorPropsConfig& props);
    void StartEncounter(const EncounterConfig& config);
    void RebuildBlockers();
    void ToggleMover(AttachMover& mover);

    creature_sys::SnareNewField snares_;
    creature_sys::SnareKidField kids_;
    std::vector<EncounterConfig> encounters_;
    std::vector<ActorPropsConfig> props_;
    std::vector<AttachMover> movers_;
    std::vector<creature_sys::BlockerConfig> blocker_configs_;
    creature_sys::Blockers blockers_;
    EncounterState encounter_;
    std::map<std::int32_t, std::string> class_of_;
    std::vector<Effect> effects_;
    std::string exit_stem_;
    creature_sys::Rng rng_;
    std::uint64_t fingerprint_ = 0;
    bool win_sent_ = false;
};

}  // namespace hpvr::quest::snare
