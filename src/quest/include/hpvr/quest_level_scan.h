#pragma once

// Data-driven scanners over an owned map census. They identify authored
// gameplay chains by class, Tag and Event (never by map id) so later story
// maps can reuse them: level-load scenes, ChangeLevel targets, Flipendo
// reward statues driven by RoundRobins, spell reveals, mutually exclusive
// scene triggers, gnome safespots and parked (off-map) actors.

#include "hpvr/hp1_gesture.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::level_scan {

struct ScriptLine {
    unsigned track=0;          // CastNScript digit
    unsigned index=0;          // array index
    std::string op;            // folded first word
    std::string argument;      // folded remainder, trimmed
};
// CutScene Cast0Script..Cast9Script lines in (track, index) order. Lines that
// start with "None " are CUT_NONE in CutScene.uc and are dropped.
std::vector<ScriptLine> ScriptLines(const wand::Hp1ActorVisual& scene);

// "Lev3_Dungeon", "lev2_fire2.unr", "Maps/Lev2_Fire1.unr" -> "lev3_dungeon" etc.
std::string NormalizeStem(std::string_view map_name);

struct LevelExit { std::int32_t scene=0; std::string object_name, stem; };
std::vector<LevelExit> ChangeLevelScenes(const wand::Hp1ActorVisualCensus& census);
std::vector<std::int32_t> LevelLoadScenes(const wand::Hp1ActorVisualCensus& census);

// spellTrigger --Event--> RoundRobin --OutEvents[i]--> Dispatcher(s) whose
// outputs spawn beans (SpawnThingy *bean) and flashes, and whose last stage
// switches the spellTrigger off (OtherTriggerTurnsOff).
struct RewardStage {
    std::string tag;                        // RoundRobin OutEvents[i]
    std::vector<std::int32_t> bean_spawners; // SpawnThingy with a *Bean SpawnClass
    std::vector<std::int32_t> other_spawners;// flashes and other SpawnThingys
    std::vector<std::int32_t> sounds;        // SpecialEvents
    bool disables_trigger=false;
};
struct RewardRobin {
    std::int32_t spell_trigger=0, round_robin=0;
    std::string trigger_tag, robin_tag;
    bool loop=false;                         // RoundRobin.bLoop (default False)
    std::vector<RewardStage> stages;
    [[nodiscard]] unsigned Beans() const;
    // Flipendo hits that still award something. With bLoop False the robin
    // stops after its last OutEvent (RoundRobin.uc).
    [[nodiscard]] std::size_t Hits() const;
};
std::vector<RewardRobin> RewardRobins(const wand::Hp1ActorVisualCensus& census);

// spellTrigger --Event--> receivers grouped by kind.
struct SpellReveal {
    std::int32_t spell_trigger=0;
    std::string tag;
    std::vector<std::int32_t> movers, padlocks, music, spawners, others;
};
std::vector<SpellReveal> SpellReveals(const wand::Hp1ActorVisualCensus& census);

// Triggers that share a Tag with InitialState OtherTriggerTurnsOff and start
// a CutScene that later runs "trigger <that Tag>": whichever is touched
// first plays, then every trigger in the group is switched off.
struct ExclusiveScene { std::int32_t trigger=0, scene=0; std::string scene_object; };
struct ExclusiveSceneGroup { std::string tag; std::vector<ExclusiveScene> members; };
std::vector<ExclusiveSceneGroup> ExclusiveSceneGroups(const wand::Hp1ActorVisualCensus& census);

// Tut1Gnome safespot: matched by the target's object *Name* (Tut1Gnome.uc).
struct GnomeHome {
    std::int32_t gnome=0, safespot=0;
    std::string tag, safespot_name;
    wand::Hp1BspVector spawn{}, hidespot{};
};
// Fails when a gnome names a safespot that does not exist.
std::optional<std::vector<GnomeHome>> GnomeHomes(const wand::Hp1ActorVisualCensus& census);
// Movers whose Event (sent from Mover.FinishedOpening) wakes the given tag.
std::vector<std::int32_t> MoversWithEvent(const wand::Hp1ActorVisualCensus& census,std::string_view tag);

// Pawns placed far from every authored navigation, cutscene and start point
// (designer storage). They are never drawn or simulated.
bool IsCharacterClass(std::string_view folded_class);
std::vector<std::int32_t> ParkedCharacters(const wand::Hp1ActorVisualCensus& census,float threshold_unreal=1500.F);

// Sound assets authored on SpecialEvent.Sound and Mover Opening/Opened/
// Closing/Closed/MoveAmbientSound, as dotted package paths
// ("HPSounds.Hub1_sfx.statue_gregory2"), sorted and unique. A cooker can load
// exactly these per map instead of a hand-written list.
std::vector<std::string> AuthoredSounds(const wand::Hp1ActorVisualCensus& census);

// HPConsole reads Dobby.int [text] secret_<map>="C/S/": character 0 is the
// wizard-card count and character 2 the secret count.
struct SecretCounts { unsigned cards=0, secrets=0; };
std::optional<SecretCounts> ParseSecretCounts(std::string_view value);

} // namespace hpvr::quest::level_scan
