#pragma once

// Lev3_Quid2 (map 21, Gryffindor vs Ravenclaw): the parts that differ from
// Lev2_Quid1. The match itself is the map-13 Quidditch runtime
// (quest_quid_match.h) parameterised by the map's own census and the Hub2
// class defaults; this file adds the story chapter around it.
//
// Behaviour summary:
//   level load -> CutScene3 Tag Intro (bLevelLoadStarts, bTriggerStarts=False:
//     the referee's TriggerEvent('Intro') must NOT replay it)
//   CutScene3 `Trigger QuidIntro` -> CutScene0 (3x Trigger GameReferee,
//     Trigger Snitch / Bludger) -> referee GamePlay -> GameWon
//   referee TriggerEvent('End') -> CutScene1 (pitch outro; its
//     `None ChangeLevel Lev4_Sneak` line is disabled by parseCutLine)
//   CutScene1 `Trigger HagridHutCut` -> CutScene2 (Hagrid's hut, Norbert)
//   CutScene2 `Trigger CommonRoomCut` -> CutScene4 (Hedwig, the cloak)
//   CutScene4 `ChangeLevel Lev4_Sneak` -> the level exit.
//   GameLost -> RestartGame (retail reloads the map and replays the ~25 s
//   storybook intro; VR default: restart at CutScene0).
//
// Everything here is pure logic (census in, decisions out) so it is
// host-tested; the Android glue (quest_quidditch_runtime.inl) applies it.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_quid_match.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::quidditch::quid2 {

// The identity lives in the campaign table (quest_maps.h row 21,
// developer preview); these constants are checked against it below.
inline constexpr unsigned kQuidditchTwoMapId = 21;
inline constexpr std::string_view kQuidditchTwoStem = "lev3_quid2";
inline constexpr std::string_view kQuidditchTwoPackage = "Maps/Lev3_Quid2.unr";
inline constexpr std::string_view kQuidditchTwoPreviousStem = "lev3_troll"; // CutScene3 VictoryCutscene
inline constexpr std::string_view kQuidditchTwoNextStem = "lev4_sneak";
inline constexpr std::string_view kQuidditchTwoTitleKey = "title_lev3_quid2";
inline constexpr std::string_view kQuidditchTwoObjectiveKey = "objective_lev3_quid2=";
inline constexpr unsigned kQuidditchTwoDobbyIndex = 27; // Dobby.int n_lev3_quid2=27
// CutScene0..4. LoadChallengeMetadata must see exactly this many.
inline constexpr unsigned kQuidditchTwoCutscenes = 5;
static_assert(FindQuestMap(kQuidditchTwoMapId) && FindQuestMap(kQuidditchTwoMapId)->package_path == kQuidditchTwoPackage &&
              FindQuestMap(kQuidditchTwoMapId)->next_stem == kQuidditchTwoNextStem &&
              FindQuestMap(kQuidditchTwoMapId)->dobby_index == kQuidditchTwoDobbyIndex &&
              FindQuestMap(kQuidditchTwoMapId)->counts.challenge_scenes == kQuidditchTwoCutscenes &&
              IsQuidditchMap(kQuidditchTwoMapId), "Lev3_Quid2 campaign row");

// --- CutScene line parsing (HPBase.CutScene.parseCutLine) -----------------

struct CutLine {
    std::string op;       // folded; empty for CUT_NONE (blank line or `None ...`)
    std::string argument; // text after the first space, trimmed
};
// Upper-cases (here: folds) the line and splits it at the first space. The ops
// "" and NONE map to CUT_NONE, so `None ChangeLevel Lev4_Sneak` is a no-op.
[[nodiscard]] CutLine ParseCutLine(std::string_view line);
// "Lev4_Sneak", "lev4_sneak.unr", "Maps/Lev4_Sneak.unr" -> "lev4_sneak".
[[nodiscard]] std::string MapStem(std::string_view map);

// --- Cutscene census ------------------------------------------------------

struct StoryCutscene {
    std::int32_t actor_reference = 0;
    std::string object_name;
    std::string tag;                  // folded
    bool level_load_starts = false;   // bLevelLoadStarts
    bool trigger_starts = true;       // bTriggerStarts (class default True)
    bool touch_starts = true;         // bTouchStarts (class default True)
    bool can_play = true;             // bCanPlay
    bool delay_level_fade_in = false; // bDelayLevelFadeIn
    std::vector<std::string> triggers;      // folded `Trigger <tag>` arguments, all casts
    std::vector<std::string> change_levels; // map stems of enabled ChangeLevel lines
    unsigned disabled_change_levels = 0;    // `None ChangeLevel ...` lines
    unsigned fades = 0;                     // FadeIn/FadeOut lines
    unsigned referee_triggers = 0;          // `Trigger GameReferee` lines
};

[[nodiscard]] std::vector<StoryCutscene> ParseStoryCutscenes(const wand::Hp1ActorVisualCensus& census);

// The five chapter scenes, found by Tag and checked against the authored chain.
struct Chapter {
    bool valid = false;
    std::string error;
    std::vector<StoryCutscene> scenes;
    std::int32_t storybook_intro = 0; // CutScene3 Tag Intro
    std::int32_t match_intro = 0;     // CutScene0 Tag QuidIntro
    std::int32_t outro = 0;           // CutScene1 Tag End
    std::int32_t hagrid_hut = 0;      // CutScene2 Tag HagridHutCut
    std::int32_t common_room = 0;     // CutScene4 Tag CommonRoomCut
    std::string exit_stem;            // lev4_sneak

    [[nodiscard]] const StoryCutscene* Find(std::int32_t reference) const;
    [[nodiscard]] const StoryCutscene* FindTag(std::string_view tag) const;
};

[[nodiscard]] Chapter BuildChapter(const wand::Hp1ActorVisualCensus& census);

// --- Story runtime --------------------------------------------------------

enum class Phase : std::uint8_t {
    Loading, StorybookIntro, MatchIntro, Match, Outro, HagridHut, CommonRoom, Travel
};

struct StoryOptions {
    // VR: GameLost restarts at CutScene0 instead of reloading the map and
    // replaying the storybook intro. false = retail.
    bool skip_storybook_on_restart = true;
};

class Story {
public:
    explicit Story(const Chapter* chapter, StoryOptions options = {});

    // Level load (restart=false) or story GameLost restart (restart=true).
    // Returns the scene to play, 0 if none. On restart the match level time
    // to resume from is restart_level_time() (snitch speed changes are
    // scheduled from level time, which in retail includes the intro).
    std::int32_t Begin(bool restart);
    // A CutScene start requested by the event graph or by the referee
    // ("Trigger <tag>" / TriggerEvent). Applies bTriggerStarts / bCanPlay and
    // the chapter order; returns true when the scene should start now.
    bool RequestScene(std::int32_t reference, double level_time);
    // Map event tag -> scene that a Trigger with this tag starts (0 if none
    // would start, e.g. the referee's 'Intro' against bTriggerStarts=False).
    [[nodiscard]] std::int32_t SceneForEvent(std::string_view tag) const;
    void SceneFinished(std::int32_t reference);
    // ChangeLevel from a cast script. Returns the travel stem when it is the
    // chapter exit and travel has not been requested yet.
    std::optional<std::string> ChangeLevel(std::string_view map);

    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] std::int32_t active_scene() const { return active_; }
    [[nodiscard]] double restart_level_time() const { return match_intro_level_time_; }
    [[nodiscard]] unsigned restarts() const { return restarts_; }
    [[nodiscard]] bool travel_requested() const { return phase_ == Phase::Travel; }

private:
    [[nodiscard]] Phase PhaseOf(std::int32_t reference) const;
    const Chapter* chapter_ = nullptr;
    StoryOptions options_;
    Phase phase_ = Phase::Loading;
    std::int32_t active_ = 0;
    double match_intro_level_time_ = 0;
    bool match_intro_seen_ = false;
    unsigned restarts_ = 0;
};

// --- VR comfort -----------------------------------------------------------

struct ComfortOptions {
    // IPGHarry_Intro peaks at 2500 uu/s (~50 m/s; Quid1 1500). While the view
    // follows Harry on a scripted path faster than this, fade toward black.
    float fade_start_uu_per_s = 900;
    float fade_full_uu_per_s = 1800;
    float max_alpha = .85F;
    bool enabled = true;
};

// Target fade alpha for the scripted broom paths (intro lift-off, victory
// lap). Free flight is the player's own motion and is never faded here.
[[nodiscard]] float ScriptedFlightFade(HarryMode mode, float speed_uu_per_s, const ComfortOptions& options = {});

} // namespace hpvr::quest::quidditch::quid2
