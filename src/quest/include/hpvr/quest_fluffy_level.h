#pragma once
// Lev5_fluffy level glue: census facts, BlockPlayer volumes,
// TriggerChangeActorProps, the event-less BossEncounterTrigger and the per-frame fight (boss +
// flute + HUD + win). Rendering, audio and the cutscene interpreter stay in the scene; this
// module only reports what to do. Exit: Fluffy's win fires FluffySleep -> CutScene3, whose own
// `ChangeLevel Lev5_snare.unr` goes through the generic level-travel path.
#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_fluffy.h"
#include "hpvr/quest_flute.h"
#include "hpvr/quest_maps.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::fluffy_level {
using Vec=fluffy::Vec;

inline constexpr std::string_view kMapStem="lev5_fluffy";
inline constexpr std::string_view kExitStem="lev5_snare";
inline constexpr std::string_view kSleepEvent="fluffysleep";
inline constexpr std::string_view kBlockTag="blockplayerfluffytag";
inline constexpr std::string_view kTrapdoorTag="fluffydefeated";
inline constexpr std::string_view kDoorsTag="fluffydoors";
// The campaign row (id 24, objective_31, next lev5_snare, kMapFluffyBoss) is
// data in quest_maps.h; look it up by stem, never by a literal id.
inline const QuestMapDescriptor* CampaignRow(){return FindQuestMapByStem(kMapStem);}

// Sound object names, resolved by the frontend audio table by object name.
inline constexpr std::string_view kFallSound="Fluffy_falls_over2";
inline constexpr std::array<std::string_view,4> kPantSounds{"fluffypant1","fluffypant2","fluffypant3","fluffypant4"};
inline constexpr std::array<std::string_view,fluffy::kHeads> kBarkSounds{"dog2","dog3","dog6"};
inline constexpr std::array<std::string_view,fluffy::kHeads> kSnarlSounds{"dog5","dog4","dog1"};
inline constexpr std::string_view kBiteSound="dog7";

bool IsLevelStem(std::string_view stem);
// Folded qualified class names.
inline bool IsPlayerClass(std::string_view cls){return cls=="hub5.harryl502";}
bool IsCastClass(std::string_view cls);
// Character clips the loader must keep for this map (Fluffy body/head clips and
// Harry's flute clips).
const std::vector<std::string_view>& Clips();
// ChangeLevel names -> campaign stems: the shared QuestLevelStem (quest_maps.h).
using ::hpvr::quest::QuestLevelStem;
// "Lev5_snare.unr" -> "lev5_snare": the canonical QuestLevelStem after a leading trim.
std::string NormalizeLevelStem(std::string_view name);

struct BlockBox {
    std::int32_t actor=0;
    std::string tag;
    Vec center{};
    float yaw_units=0;
    Vec half{};                   // CollisionRadius (X), CollisionWidth (Y), CollisionHeight (Z)
    bool box=true,collide_actors=true,block_actors=false,block_players=true,destroyed=false;
};
struct ChangeActorProps {
    std::int32_t actor=0;
    std::string tag,event;
    int collide_actors=0,block_actors=0,block_players=0; // 0 keep, -1 false, 1 true
};
struct Encounter {
    std::int32_t actor=0;
    std::string tag,event;
    float yaw_units=0;
    bool fixed_face=false,can_cast=false,lock_on=false,keep_fixed=false,disabled=false;
};
struct Level {
    fluffy::Config boss;
    std::int32_t fluffy_actor=0,harry_actor=0,sleep_cutscene=0,intro_cutscene=0;
    float fluffy_collision_radius=0;
    float rear_rate=.5F,lunge_rate=1.F; // fAttackRearAnimRate / fAttackLungeAnimRate
    std::vector<BlockBox> blockers;
    std::vector<ChangeActorProps> prop_changers;
    Encounter encounter;
    std::vector<std::int32_t> trapdoors,doors;
    std::string exit_stem;
};
// Reads only instance data from the owned map's census. Missing Fluffy, Harry,
// encounter trigger or exit cutscene rejects the map.
bool Load(const wand::Hp1ActorVisualCensus& census,Level& output,std::string* error=nullptr);

// BlockPlayer: player-only oriented box. Positions in uu.
bool Overlaps(const BlockBox& box,const Vec& point,float radius,float half_height);
Vec ResolvePlayer(const std::vector<BlockBox>& boxes,const Vec& point,float radius,float half_height);
unsigned DestroyTagged(std::vector<BlockBox>& boxes,std::string_view tag);
unsigned Apply(const ChangeActorProps& change,std::vector<BlockBox>& boxes);

struct FrameInput {
    Vec harry{};                  // uu, map frame
    float seconds=0;
    bool trigger_held=false,near_mouth=false,cutscene=false,released=false; // released: a cutscene just let Harry go
};
struct FrameOutput {
    fluffy::Step boss;
    fluffy::PlayResult play;
    flute::Change flute=flute::Change::None;
    std::vector<std::string> dispatch;      // map-event tags to fire
    std::vector<std::string_view> sounds;   // sound object names to play
    std::vector<Vec> sound_sources;         // uu, parallel to sounds (retail PlaySound actor)
    bool stop_flute_sound=false;            // retail stops SLOT_Talk on every PlayFlute
    float damage=0;
    bool haptic=false;                      // VR replacement for ShakeView(1.5,150,100)
    bool hud_visible=false,locomotion_locked=false,jump_allowed=true,wand_hidden=false;
    std::array<fluffy::HudBar,fluffy::kHeads> hud{};
    unsigned blockers_removed=0;
    bool collision_off=false;               // Fluffy's own collision after the fall
};
struct Runtime {
    Level level;
    fluffy::State boss;
    fluffy::Timings timings;
    flute::Config flute_config;
    flute::State flute;
    bool encounter=false,face_fixed=false,can_cast=true,won=false;
    float face_yaw_units=0;
};
bool Start(Runtime& runtime,const Level& level,std::uint32_t seed);
// Feed every actor_trigger effect from the map graph. Returns true when the
// reference belongs to this level (encounter trigger or prop changer).
bool HandleActorTrigger(Runtime& runtime,std::int32_t actor_reference,FrameOutput& output);
FrameOutput Advance(Runtime& runtime,const FrameInput& input);
std::string Serialize(const Runtime& runtime);
bool Restore(Runtime& runtime,std::string_view text);
} // namespace hpvr::quest::fluffy_level
