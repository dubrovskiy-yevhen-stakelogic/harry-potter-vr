#pragma once

// Map 11: Lev2_Fire2 "Forest Edge" (walk from the grounds to Hagrid's hut).
// Entered from Lev2_HogFront_3 (CutScene3 `Changelevel lev2_fire2.unr`),
// exits through CutScene0 (touch r500) `changelevel Lev2_fire1.unr`.
// Facts below come from the owned map package; the census check re-derives them so a different install fails loudly instead of
// loading a half-wired level.

#include "hpvr/quest_maps.h"
#include "hpvr/quest_gesture.h"
#include "hpvr/hp1_gesture.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::fire2 {

// Campaign id. Persisted in saves: never renumber.
inline constexpr unsigned kMapId = ::hpvr::quest::kLev2Fire2MapId;
inline constexpr std::string_view kStem = "lev2_fire2";
inline constexpr std::string_view kPackagePath = "Maps/Lev2_Fire2.unr";
inline constexpr std::string_view kMenuTitle = "FOREST EDGE";
// Dobby.int n_lev2_fire2=15 -> hpmenu.int objective_15 ("Find Hagrid's hut.").
inline constexpr std::string_view kObjectiveKey = "objective_15=";
inline constexpr unsigned kDobbyIndex = 15;
inline constexpr std::string_view kPreviousStem = "lev2_hogfront_3";
inline constexpr std::string_view kNextStem = "lev2_fire1";
// Owned card ids from the HProps WizzardCardIcon scripts.
inline constexpr unsigned kCardBowmanWright = 35;  // HProps.WCWright, WoodChest3 (secret waterfall)
inline constexpr unsigned kCardHerpo = 11;         // HProps.WCHerpo, bronzechest0

// Owned clip names the map-11 controllers play (folded). The cast loader
// keeps only whitelisted clips, so these must be requested for this map.
inline constexpr std::array<std::string_view, 24> kCreatureClips{
    "idle", "wither",                                              // SpikyBush
    "hover", "hover_to_fly", "fly", "hover_to_spin", "spin",       // Doxie1
    "breath", "walk", "attack", "throwobject2", "flipover",        // FireCrab
    "idleonback", "flipback",
    "roll", "stop",                                                // rolllog
    "lookup", "lookaround",                                        // pig, H2Hagrid
    "idlefast", "idle2stun", "stun2idle", "stun", "stunned", "wakeup"};  // Snail/VT

// Engine.Sound objects in system/HPSounds.u the map-11 controllers play
// (looked up case-insensitively by name in the gameplay audio plan).
// The first kRequiredGameplaySounds must load as MPEG; the rest are optional.
inline constexpr std::size_t kRequiredGameplaySounds = 28;
// 11 retail cues appended (order kept, so the first 28 are unchanged):
// Doxie1 KnockBack ouch2/ouch3, FireCrab Blast_08/09, Dazed_02, PatrolForHarry
// Idle_02..06 and HarryPotter.pig pig_squeal1.
inline constexpr std::array<std::string_view, 39> kGameplaySounds{
    "wizardcard_rotate",
    "snail_slither1", "snail_slither2", "snail_ouch1", "snail_ouch2", "snail_hit_01", "snail_hit_02",
    "vt_small_attack1", "vt_small_attack2", "vt_small_attack3", "vt_small_attack4", "vt_small_attack5",
    "spiky_bush_shootlots1", "spiky_bush_shootlots2", "spiky_bush_shootlots3", "spiky_bush_shootlots4", "spiky_bush_wilt",
    "doxy_attack3", "doxy_defeated", "doxy_ouch1", "doxy_run_away",
    "Fire_Crab_SeeHarry", "Fire_Crab_Blast_07", "Fire_Crab_Hit_01", "Fire_Crab_Hit_02", "Fire_Crab_Dazed_01",
    "big_boulder_roll", "big_boulder_thump",
    "doxy_ouch2", "doxy_ouch3", "Fire_Crab_Blast_08", "Fire_Crab_Blast_09", "Fire_Crab_Dazed_02",
    "Fire_Crab_Idle_02", "Fire_Crab_Idle_03", "Fire_Crab_Idle_04", "Fire_Crab_Idle_05", "Fire_Crab_Idle_06",
    "pig_squeal1"};

// `other` is a cast spell the class table never names (Alohomora,
// Wingardium, Lumos): only an any-spell class (SpikyBush) reacts to it.
enum class TargetSpell : std::uint8_t { none, flipendo, incendio, other };

// Classes the map-11 cast loader must admit (folded).
constexpr bool IsCreatureClass(std::string_view folded_class) {
    return folded_class.starts_with("hub2.") || folded_class.starts_with("hog2.") ||
        folded_class == "harrypotter.rolllog" || folded_class == "harrypotter.pig";
}

// Spell that defeats/activates an actor class on this map (auto-aim hint and census check only;
// the runtime passes the cast spell, see Fire2CastSpell). The class defaults are not in the
// instance census, so this table carries them: eVulnerableToSpell 2 (SPELL_Incendio) for
// SpikyBush/VenomousTent1/2, 13 (SPELL_Flipendo) for Snail/Doxie1/FireCrab/rolllog/spellTrigger.
TargetSpell TargetSpellFor(std::string_view folded_class);

// The TargetSpell a cast gesture delivers to the actor it hits.
TargetSpell CastTargetSpell(GestureSpell spell);
// Retail baseChar.TakeSpellEffect: spellFlip calls HandleFlipSpell and
// spellIncendio HandleIncendioSpell, so a class reacts only to the spell its
// eVulnerableToSpell names (a Snail's gcount1 Event fires from HandleFlipSpell
// alone). Hub2.SpikyBush overrides TakeSpellEffect and wilts under any spell.
bool SpellAffects(std::string_view folded_class, TargetSpell cast);

// ChangeLevel names -> campaign stems: the shared QuestLevelStem (quest_maps.h).
using ::hpvr::quest::QuestLevelStem;
// "Lev2_fire1.unr" -> "lev2_fire1" through the campaign table's QuestLevelStem
// (the same normaliser RequestLevelTravel and TriggerChangeLevel use).
std::string NormalizeLevelStem(std::string_view map_name);

struct Audit {
    bool ok = false;
    std::vector<std::string> problems;
    std::string title;
    std::int32_t harry_actor = 0, player_start = 0;
    std::int32_t exit_scene = 0, opening_scene = 0, reveal_scene = 0;
    std::int32_t snail_counter = 0, ground_mover = 0, bridge_trigger = 0, bridge_mover = 0;
    std::string exit_stem;
    unsigned snails = 0, counted_snails = 0, venomous_roots = 0, venomous_heads = 0;
    unsigned spiky_bushes = 0, doxies = 0, fire_crabs = 0, roll_logs = 0, savepoints = 0;
    unsigned pain_zones = 0, kill_zones = 0, chests = 0;
    std::map<std::string, unsigned> doxie_wake_tags;  // Tag -> doxies woken
    std::map<std::int32_t, unsigned> card_chests;     // chest actor -> card id
    std::vector<std::int32_t> unreachable_scenes;     // interior CutScene1/2/3
    std::vector<std::int32_t> inert_movers;           // TriggerToggle with no instigator
    std::vector<std::string> dead_events;             // Gnome1-4, Doxie13
};
Audit AuditCensus(const wand::Hp1ActorVisualCensus& census);

// Engine.Mover default NumKeys=2 and InterpolateEnd only chains while
// KeyNum < NumKeys-1, so KeyPos/KeyRot[2..] are never reached unless the
// instance sets NumKeys. Returns the reachable key count (>=2).
unsigned ReachableMoverKeys(const wand::Hp1ActorVisual& mover);

}  // namespace hpvr::quest::fire2
