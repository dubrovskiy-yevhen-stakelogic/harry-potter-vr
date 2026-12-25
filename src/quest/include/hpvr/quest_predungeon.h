#pragma once

// Lev3_PreDungeon ("First Floor Landing", objective_21: find Snape's
// Potions classroom).
//
// Everything below is discovered from the owned map census through the
// generic scanners in quest_level_scan.h / quest_merchant.h /
// quest_patrol_loop.h. This header only names the map and validates that
// the authored chains it depends on are present and well formed.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_level_scan.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_merchant.h"
#include "hpvr/quest_patrol_loop.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::predungeon {

// Campaign row 16 of kQuestMaps. The static_asserts below keep this header and the table row in
// step.
inline constexpr unsigned kMapId=16;
inline constexpr std::string_view kPackagePath="Maps/Lev3_PreDungeon.unr";
inline constexpr std::string_view kStem="lev3_predungeon";
inline constexpr std::string_view kMenuTitle="FIRST FLOOR LANDING";   // title_lev3_predungeon
inline constexpr std::string_view kObjectiveKey="objective_21=";
inline constexpr std::string_view kNextStem="lev3_dungeon";
inline constexpr unsigned kWildsmithCard=62, kOllertonCard=57;
inline constexpr std::string_view kSecretKey="secret_lev3_predungeon=";   // Dobby.int, value "2/2/"
// Spell set the map needs (spellTrigger eVulnerableToSpell 1 = Alohomora,
// 13 = Flipendo); no Wingardium, Incendio or Lumos targets are authored.
inline constexpr bool kNeedsFlipendo=true, kNeedsAlohomora=true;

struct ChestCard { std::int32_t chest=0; unsigned card_id=0; };

struct Metadata {
    // CutScene5: bLevelLoadStarts walk-in through the stageleft doors.
    std::int32_t opening_scene=0;
    std::vector<std::string> opening_triggers;           // "trigger X" tags of the opening scene
    // Fred (Tut1Fred0) sells WCWildsmith for 25 beans via WizardCardCut.
    merchant::Sale sale;
    merchant::SaleReward sale_reward;
    std::vector<ChestCard> chest_cards;                  // bronzechest0 -> WCOllerton
    // Gregory Smarmy (3 beans) and Hunchback Witch (6 beans).
    std::vector<level_scan::RewardRobin> statues;
    level_scan::SpellReveal secret_mirror;               // spellTrigger2 -> SecretMirrorThree (Mover4)
    level_scan::SpellReveal padlock_door;                // spellTrigger1 -> cvsec55: doors, PadLock0, Phoenix music
    std::vector<std::int32_t> gnome_wake_doors;          // Mover10 Event=Gnome1
    std::vector<level_scan::GnomeHome> gnomes;
    level_scan::ExclusiveSceneGroup staircase;           // Trigger4/5 -> CutScene6/0, TurnOffCutscene
    level_scan::LevelExit exit;                          // CutScene4 ChangeLevel Lev3_Dungeon
    std::vector<std::int32_t> parked;                    // Crabbe, Goyle and 4 students off-map
    patrol_loop::Route patrol;                           // 14-point loop, 3 walkers
    std::vector<std::string> sounds;                     // SpecialEvent and Mover sounds to cook
};

// Strict: returns nullopt (and a reason) if any chain differs from the
// verified retail layout, so a different or modified map is never half-run.
std::optional<Metadata> LoadMetadata(const wand::Hp1ActorVisualCensus& census,std::string* error=nullptr);

// Character classes this map draws, before the parked-actor filter.
bool CastClassAllowed(std::string_view folded_class);
inline bool IsPreDungeonStem(std::string_view folded_stem){return folded_stem==kStem;}

static_assert(IsPreDungeonQuestMap(kMapId));
// The row's menu_title is the level-select label (TO THE DUNGEONS); kMenuTitle is the owned title.
static_assert(FindQuestMap(kMapId)->package_path==kPackagePath&&
    FindQuestMap(kMapId)->objective_key==kObjectiveKey&&FindQuestMap(kMapId)->next_stem==kNextStem);

} // namespace hpvr::quest::predungeon
