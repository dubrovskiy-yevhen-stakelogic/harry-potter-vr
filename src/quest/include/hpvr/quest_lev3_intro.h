#pragma once

// Lev3_Intro ("Hogwarts Main Entrance", campaign id 14): the Lumos lesson map.
// Portable data and story flow only. Rendering, audio, cutscene playback and
// the Lumos gesture itself stay in their own systems; this layer reads the
// owned map census, validates the authored chain and answers what the runtime must do next.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_charms_lesson.h"
#include "hpvr/quest_maps.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::lev3_intro {

// Campaign row. The shared table in quest_maps.h owns the persisted id; these constants are what
// that row must contain.
inline constexpr unsigned kMapId=14;
inline constexpr std::string_view kStem="lev3_intro";
inline constexpr std::string_view kPackagePath="Maps/Lev3_Intro.unr";
inline constexpr std::string_view kMenuTitle="HOGWARTS MAIN ENTRANCE";
inline constexpr std::string_view kObjectiveKey="objective_18=";
inline constexpr unsigned kDobbyIndex=18;
inline constexpr std::string_view kNextStem="lev3_lumos";
inline constexpr std::string_view kPreviousStem="lev2_quid1";
inline constexpr unsigned kMaximumQuestStage=64;

// The shared Lumos progress slot.
inline constexpr unsigned kLumosLessonSlot=campaign::kLumosLesson;
// Owned WCBott sets ID=69 in PostBeginPlay; 25 beans from Fred.
inline constexpr unsigned kBertieBottCardId=69;

// Spells a level-select entry into id 14 must seed. Lumos itself is granted when the lesson
// starts ("We can't fail this lesson").
enum class SeedSpell : std::uint8_t { flipendo, alohomora, wingardium, incendio };
inline constexpr std::array<SeedSpell,4> kSeededSpells{
    SeedSpell::flipendo,SeedSpell::alohomora,SeedSpell::wingardium,SeedSpell::incendio};

// "Lev3_Lumos.unr" / " lev3_lumos " -> "lev3_lumos". Empty when the name is
// not a plain map stem (paths, spaces, URL options). Built on the shared
// QuestLevelStem (quest_maps.h); only the rejection rule is local.
[[nodiscard]] std::string StrictLevelStem(std::string_view name);

// Engine.Mover state TriggerToggle: Trigger opens only when KeyNum==0 or
// KeyNum<PrevKeyNum, otherwise it closes. Mover58 (DADA1) is serialized with
// KeyNum=1, so it starts open and the first DADA1 closes it.
struct ToggleMover {
    std::uint8_t key_num{}, prev_key_num{};
    [[nodiscard]] bool open() const { return key_num!=0; }
    // Returns true when this trigger opens the mover, false when it closes.
    bool Trigger();
};

// Engine.Dispatcher disables Trigger for its whole OutDelays sequence, so a
// second fire inside that window is dropped (Lev3_Intro FireplaceFire, 2.5 s).
// `now` is a caller-owned monotonic clock; a clock that runs backwards (map
// reload, checkpoint restore) clears the lockout instead of holding it.
struct DispatcherLockout {
    double sequence_seconds{}, busy_until{-1};
    bool Accept(double now);
};

struct SceneInfo {
    std::int32_t actor_reference{};
    std::string object_name, tag, change_level;
    std::vector<std::string> triggers;
    float radius{};
    bool level_load{}, touch{true}, trigger_starts{true}, play_once{true}, collide{true};
};

struct Merchant {
    std::int32_t actor_reference{};
    std::string object_name, sale_scene;
    unsigned price{};
};

// Every role the runtime needs, resolved from the owned census by data, never
// by constant export index.
struct Census {
    bool valid{};
    std::string error;
    std::int32_t harry{}, teacher{}, lesson{}, door{}, door_music{}, flip_panel{},
        card_spawner{}, savepoint{}, fireplace_dispatcher{};
    std::string lesson_tag, lesson_event, card_class;
    std::uint8_t door_key_num{};
    // Spawn is the placed harry0 pawn beside CutScene0's HPLoc, not PlayerStart1
    // (2nd floor) or the debug PlayerStart0 by the DADA room.
    std::array<float,3> harry_location{};
    std::int32_t harry_yaw{};
    float fireplace_sequence_seconds{};
    std::vector<SceneInfo> scenes;
    std::vector<Merchant> merchants;
    // Engine.Trigger actors serialized bCollideActors=False (Trigger2, Trigger5,
    // Trigger17, Trigger18): retail never touches them, the port must not either.
    std::vector<std::int32_t> inert_triggers;
    // Role names (folded object names) into scenes.
    std::string greeting, twins, fireplace, card_sale, snape, lesson_intro, exit;
    [[nodiscard]] const SceneInfo* Scene(std::string_view object_name) const;
    [[nodiscard]] const SceneInfo* SceneByTag(std::string_view tag) const;
};

[[nodiscard]] Census LoadCensus(const wand::Hp1ActorVisualCensus& census);

// Lumos lesson metadata in the existing charms lesson shape, so LessonSession,
// LessonFeedback and LessonSpeechQueue run it unchanged.
// metadata.spell is charms::Spell::lumos; lumos is a convenience flag.
struct LumosLesson {
    charms::LessonMetadata metadata;
    bool lumos{};
    std::string teacher_animation;   // per-spell teacher clip in state Template
    float vgood_threshold{.8F}, vbad_threshold{.6F};
};
[[nodiscard]] LumosLesson ParseLumosLesson(const wand::Hp1ActorVisual& actor,
                                           const charms::Properties& defaults,
                                           const charms::Properties& spell_defaults);
// Reads SpellLearnTrigger and spelllumas defaults from <root>/system/HPBase.u.
[[nodiscard]] LumosLesson LoadLumosLesson(const std::filesystem::path& root,
                                          const wand::Hp1ActorVisualCensus& census);

enum class Action : std::uint8_t {
    play_scene,        // argument = scene object name
    toggle_door,       // actor = door mover, amount = 1 open / 0 close
    music,             // actor = MusicEvent (DADA1 silence)
    start_lesson,      // actor = SpellLearnTrigger0
    grant_lumos,       // Lumos is learned when the lesson starts
    toggle_flip_panel, // actor = Mover36 enterFlip
    spawn_card,        // actor = SpawnThingy, amount = card id
    take_beans,        // amount = beans to deduct
    dispatch,          // argument = tag for the generic MapEventGraph
    request_travel     // argument = next map stem (RequestLevelTravel)
};
struct Command {
    Action action{};
    std::string argument;
    std::int32_t actor{};
    unsigned amount{};
    bool operator==(const Command&) const = default;
};

enum class Stage : std::uint8_t { arrival, exploring, lesson_intro, lesson, exit_scene, travel };

// Story reducer for the Lev3_Intro chain:
// CutScene0 (load) -> touch scenes 1/5/7 -> CutScene50 (DADA1, Quirrell_024,
// Trigger SpellLearnTrigger) -> lesson -> Event CUTFLIPBEGIN -> CutScene4
// (enterFlip, ChangeLevel Lev3_Lumos.unr) -> RequestLevelTravel("lev3_lumos").
class Flow {
public:
    bool Bind(const Census& census);
    [[nodiscard]] std::vector<Command> Start();
    // Touch volumes: play-once, bTouchStarts/bCollideActors from data, and the
    // exit scene never on touch (its r40 volume sits beside the flip panel).
    [[nodiscard]] bool AllowTouch(std::string_view scene) const;
    // A tag fired by the generic graph that would start a cutscene. The shared
    // "CutScene" tag is never fired by the map and must not start four scenes.
    [[nodiscard]] bool AllowEventStart(std::string_view scene, std::string_view tag) const;
    std::vector<Command> SceneStarted(std::string_view scene);
    std::vector<Command> SceneFinished(std::string_view scene);
    // A cast script "Trigger <tag>" command. map_seconds is the caller's map
    // clock (seconds since map 14 loaded, still running during cutscenes); it
    // times the FireplaceFire dispatcher lockout. There is no hidden clock.
    std::vector<Command> ScriptTrigger(std::string_view scene, std::string_view tag, double map_seconds);
    // A cast script "ChangeLevel <map>" command.
    std::vector<Command> ScriptChangeLevel(std::string_view scene, std::string_view argument);
    // SpellLearnTrigger.Destroyed -> TriggerNext(Event).
    std::vector<Command> LessonFinished(unsigned points);
    // baseChar merchant bump. Only a merchant that the sale scene casts may
    // sell: Fred1 also carries merchant=True but CutScene3 casts Fred0.
    std::vector<Command> Sale(std::int32_t merchant, unsigned beans);

    [[nodiscard]] Stage stage() const { return stage_; }
    [[nodiscard]] bool Played(std::string_view scene) const;
    [[nodiscard]] const ToggleMover& door() const { return door_; }
    [[nodiscard]] bool flip_panel_open() const { return flip_panel_open_; }
    [[nodiscard]] bool card_awarded() const { return card_awarded_; }
    [[nodiscard]] bool lumos_granted() const { return lumos_granted_; }
    [[nodiscard]] unsigned lesson_points() const { return lesson_points_; }
    [[nodiscard]] bool bound() const { return bound_; }

    // "LEV3_INTRO 1 ..." checkpoint text; Restore is transactional.
    [[nodiscard]] std::string Serialize() const;
    bool Restore(std::string_view state);

private:
    std::size_t Index(std::string_view scene) const;
    Census census_;
    std::vector<bool> played_;
    std::vector<bool> playing_;
    ToggleMover door_;
    DispatcherLockout fireplace_;
    Stage stage_{Stage::arrival};
    unsigned lesson_points_{};
    bool bound_{}, flip_panel_open_{}, card_awarded_{}, sale_pending_{}, lumos_granted_{}, door_music_done_{},
        lesson_started_{}, lesson_finished_{}, travel_requested_{};
};

} // namespace hpvr::quest::lev3_intro
