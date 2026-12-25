#pragma once
// Troll chapter (Lev3_PreTroll id 19, Lev3_Troll id 20): census loaders and the
// per-map driver that ties quest_troll_chase.h and quest_troll_boss.h to the
// authored event tags. The driver never moves the player and never touches
// the MapEventGraph directly: the runtime feeds it tags and dispatches the
// tags it returns.
#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_troll_boss.h"
#include "hpvr/quest_troll_chase.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::troll {

// Campaign ids of the chapter, from the data-driven table. The chapter runtimes are chosen by row
// flags (IsPreTrollMap / HasTrollChase), never by these ids.
inline constexpr unsigned kPreTrollMapId = 19;
inline constexpr unsigned kTrollMapId = 20;
static_assert(IsPreTrollMap(kPreTrollMapId) && HasTrollChase(kTrollMapId), "troll chapter rows");

// ChangeLevel names -> campaign stems: the shared QuestLevelStem (quest_maps.h).
using ::hpvr::quest::QuestLevelStem;

struct PainZone { Vec location{}; float damage_per_second = 0; };
// Invisible collision (Engine.BlockPlayer / Engine.BlockAll). Box fences are
// CT_Box: `radius` is the half extent along the yaw axis, `width` across it and
// `height` vertical (a 90-degree roll swaps width and height on load).
// `cylinder` fences are CT_AlignedCylinder (radius, height).
struct Fence {
    Vec center{}; float radius = 0, width = 0, height = 0, yaw_units = 0; std::string tag; bool blocking = false;
    bool cylinder = false, block_all = false;
};
// Every Engine.BlockAll plus each Engine.BlockPlayer (bBlockPlayers as
// serialized, default true) of a map. CT_Shape and pitched boxes are skipped.
std::vector<Fence> LoadBlockerFences(const wand::Hp1ActorVisualCensus& census);

struct TrollMapLayout {
    ChaseCourse course;
    ChaseConfig chase;
    Vec chase_start{};
    std::int32_t chase_reference = 0, boss_reference = 0, club_reference = 0, ron_reference = 0,
        hermione_reference = 0;
    std::size_t encounter_stop_point = 0, destroy_point = 0;
    // washroom.troll/ron/troll_yaw_units hold the fight start pose: the last
    // moveto/turnto of each cast member in the cutscene that triggers
    // `bathroomron` (CutScene1), falling back to the placed actor.
    WashroomLayout washroom;
    std::string fight_cutscene;
    // The cutscene whose script triggers `ericsezrun` (CutScene0): the chase
    // starts from its troll's last moveto (CutMark11 'TrollRoar').
    std::string chase_cutscene;
    bool chase_start_from_cutscene = false;
    // Harry's map GroundSpeed (Harry1 GroundSpeed=300): bReverseInput runs him
    // at full speed on any forward deflection.
    float harry_ground_speed = 300;
    bool troll_pose_from_cutscene = false, troll_yaw_from_cutscene = false, ron_pose_from_cutscene = false;
    Vec savepoint{};
    std::vector<PainZone> pain_zones;
    std::vector<Fence> fences;  // BlockPlayers (BlockPlayerBRoomTroll gated) + the 89 BlockAll route guides
    std::size_t blockall_fences = 0;
    std::string exit_stem;
    std::size_t jump_points = 0, patrol_points_total = 0;
    // The CutScene tagged with the washroom troll's Event (CutScene3,
    // `VictoryCutscene`). It keeps the HPBase.CutScene default bTouchStarts, so
    // a touch must not start it before the troll is knocked out.
    std::int32_t victory_scene_reference = 0;
    // Census references of washroom.sinks (same order): a sink broken by
    // Flipendo is destroyed (BaseToiletObject.explode) and no longer drawn.
    std::vector<std::int32_t> sink_references;
};
// Validates the authored structure the fight depends on (one linked chase
// chain with an encounter stop and a destroy point, door triggers, washroom
// troll, club, Ron). Returns false with `error` on any missing piece.
bool LoadTrollMapLayout(const wand::Hp1ActorVisualCensus& census, TrollMapLayout& layout, std::string* error = nullptr);

// ---- Lev3_PreTroll ---------------------------------------------------------
struct PreTrollLayout {
    std::vector<std::string> ron_steps;  // touch cutscenes in authored order, folded object names
    std::string intro_scene, exit_scene, exit_stem;
    std::int32_t ron_reference = 0;
    std::vector<std::string> inert_door_tags;  // Trigger events whose movers stay BumpOpenTimed
    std::vector<Fence> fences;                  // the 31 BlockAll blockers (stairs, benches, corridor ends)
    // retail possesses the placed HarryPotter.Harry (Harry1,
    // just inside the main doors); PlayerStart0 is ~221 uu away by the stairs.
    std::int32_t harry_reference = 0, harry_yaw_units = 0;
    Vec harry_location{};
    // Engine.Trigger actors Harry fires (TT_PlayerProximity/PawnProximity/
    // AnyProximity, or TT_ClassProximity on HarryPotter.Harry). The captured
    // Harry fires them on cutscene walks too: CutScene0 crosses the CT_Box
    // Trigger2 (MU1 music), CutScene5 ends inside Trigger1 (stageright).
    // `pawns`: PawnProximity/AnyProximity also fire for Ron, so Trigger0
    // opens the stage-right doors as he runs to ThroughDoor.
    struct HarryTrigger { std::int32_t reference = 0; bool pawns = false; };
    std::vector<HarryTrigger> harry_triggers;
};
bool LoadPreTrollLayout(const wand::Hp1ActorVisualCensus& census, PreTrollLayout& layout, std::string* error = nullptr);

// VR soft gate: retail has no ordering gate on CutScene2/4/5, and the geometry does not force
// Harry through every r140 touch cylinder. A gated step may start when it is the next step or any
// later one (never an earlier, already played one), so a walked-around step can never soft-lock
// the exit CutScene5. Skipped() names the steps a later start jumps over; the runtime must
// fast-forward Ron through them (their last moveto) before the touched scene plays, so Ron is
// where that scene expects him.
class PreTrollGate {
public:
    explicit PreTrollGate(std::vector<std::string> steps = {}) : steps_(std::move(steps)) {}
    [[nodiscard]] bool CanStart(std::string_view scene) const;
    // Folded steps between the next step and `scene` (empty when `scene` is the next step or ungated).
    [[nodiscard]] std::vector<std::string> Skipped(std::string_view scene) const;
    void Started(std::string_view scene);
    [[nodiscard]] std::size_t completed() const { return completed_; }
private:
    std::vector<std::string> steps_;
    std::size_t completed_ = 0;
};

// ---- Lev3_Troll driver -------------------------------------------------------
enum class ChapterPhase : std::uint8_t { intro, chase, washroom_cutscene, fight, victory, failed };

struct ChapterOutput {
    std::vector<std::string> dispatch;  // folded tags for MapEventGraph::Dispatch
    std::vector<ChaseEvent> chase;
    std::vector<BossEvent> boss;
    float pit_damage_per_second = 0;
    bool harry_killed = false, freeze_harry = false;
};

struct ChapterSnapshot {
    ChaseTroll troll;
    std::vector<bool> fired;
    ChapterPhase phase = ChapterPhase::intro;
    bool encounter = false;
};

// Text bank of a ChapterSnapshot ("TC1 ..."), appended to the
// Lev3_Troll CHALLENGE_WORLD record: the mid-chase savepoint1 snapshot then
// survives a Continue after an app restart, not only a death retry. Floats are
// written with 9 digits, so a bank restores the troll bit for bit.
std::string SaveChapterSnapshot(const ChapterSnapshot& snapshot);
bool RestoreChapterSnapshot(std::string_view text, ChapterSnapshot& snapshot);

class TrollChapter {
public:
    bool Load(const TrollMapLayout& layout, const BossConfig& boss = {}, std::uint32_t seed = 1);
    // Tags as the runtime sees them fired (cutscene `trigger` ops, graph relays).
    // `live` (optional): the animated troll/Ron pose when `bathroomron` fires;
    // without it the fight starts from layout().washroom (cutscene-derived).
    ChapterOutput OnEvent(std::string_view tag, const FightPose* live = nullptr);
    ChapterOutput Advance(float seconds, const Vec& harry, bool harry_dead);
    ChapterOutput Flipendo(const Vec& point, float radius);
    [[nodiscard]] ChapterSnapshot Snapshot() const;
    bool Restore(const ChapterSnapshot& snapshot);

    [[nodiscard]] ChapterPhase phase() const { return phase_; }
    // BossEncounterTrigger0 bReverseInput: drive ChaseLocomotion() while true.
    [[nodiscard]] bool chase_input() const { return encounter_; }
    // BossEncounterTrigger1 ForceSpellType=13: Flipendo only, fast cast.
    [[nodiscard]] bool force_fast_flipendo() const { return fast_flipendo_; }
    [[nodiscard]] bool fence_blocking() const { return fence_; }
    [[nodiscard]] const ChaseTroll& chase_troll() const { return troll_; }
    [[nodiscard]] const BossFight& fight() const { return fight_; }
    [[nodiscard]] const TrollMapLayout& layout() const { return layout_; }
    [[nodiscard]] const std::vector<Gap>& gaps() const { return gaps_; }
    // Single owner of the BossTrollChase class-proximity triggers: the
    // controller fires them from its own troll (TrollDoor1..11). The scene's
    // generic actor-touch pass must skip them, or each TriggerToggle door would
    // get a second toggle from the drawn troll and rise again.
    [[nodiscard]] bool OwnsTrigger(std::int32_t reference) const;
    // True while a touch of `reference` must not start it: the
    // victory CutScene before the troll's knockout broadcast.
    [[nodiscard]] bool BlocksTouchStart(std::int32_t reference) const;
    // A placed TrollThrowSink that Flipendo already destroyed.
    [[nodiscard]] bool SinkDestroyed(std::int32_t reference) const;

private:
    void Absorb(const std::vector<ChaseEvent>& events, ChapterOutput& out);
    void Absorb(const std::vector<BossEvent>& events, ChapterOutput& out);
    TrollMapLayout layout_;
    ChaseTroll troll_;
    BossFight fight_;
    std::vector<Gap> gaps_;
    ChapterPhase phase_ = ChapterPhase::intro;
    bool loaded_ = false, encounter_ = false, fast_flipendo_ = false, fence_ = false;
};

}  // namespace hpvr::quest::troll
