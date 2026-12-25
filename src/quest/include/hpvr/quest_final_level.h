#pragma once

// Reads the finale controllers' configuration from the owned Lev5_Final and
// Snapes_Office actor censuses. Nothing is copied from the game: positions,
// tags and counts are decoded at runtime and validated against the known retail layout, so a
// different or modified install fails loudly.
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_final_arena.h"
#include "hpvr/quest_final_boss.h"
#include "hpvr/quest_final_ending.h"
#include "hpvr/quest_final_flip.h"
#include "hpvr/quest_final_potion.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hpvr::quest::finale {

// Census classes the scene draws as challenge props on finale rows
// (folded qualified names). Their walking collision is the runtime's live
// blocker set (standing columns, live gargoyles), not the static prop mesh.
[[nodiscard]] inline bool IsFinalePropClass(std::string_view cls){
    return cls=="hub4.dummypotionbottle"||cls=="hub4.magicpotionbottle"||cls=="hub5.hub5column"||cls=="hub5.hub5gargoyle";
}
// DummyPotionBottle.state Bottleflash sets Mesh=PotionBottleBlueMesh
// (the Hub4.DummyPotionBottle class default that MagicPotionBottle0 keeps), so
// all six bottles look the same from the first shuffle on. The scene cooks it
// as an alternate range on every dummy bottle prop (folded names).
inline constexpr std::string_view kDummyPotionBottleClass="hub4.dummypotionbottle";
inline constexpr std::string_view kPotionBlueMeshName="potionbottlebluemesh";
// The dummies draw the blue mesh from Bottleflash's mesh switch (1 s after the
// first PotionShuffeStart) on; it persists for the rest of the level.
[[nodiscard]] inline bool PotionDummiesBlue(const PotionPuzzle& p){return p.blue||p.flash_clock>=1;}

struct MeshSwap {
    std::string tag,target_tag;       // TriggerChangeActorMesh Tag / Event
    std::string mesh,skel_anim;       // object names, empty when unset
};
struct StoryBookTrigger {std::string tag;int book=0;std::string event_when_done;};
struct ChangeLevelTrigger {std::string tag,stem;};
struct BeanSpawner {
    std::string tag,spawn_class,spawn_tag;
    Vec3 position{};
    int pitch=0,yaw=0,roll=0;
    float velocity_modifier=1;
    bool directional=false;
};
struct BossEncounter {std::string tag,event;bool can_cast=false,initially_active=true,once=false;};

struct FinaleLevel {
    std::string stem;
    // Lev5_Final
    PotionConfig potion;
    std::string potion_controller_tag;
    BossConfig boss;
    std::string boss_tag;
    Mirror mirror;
    std::vector<Column> arena_columns,other_columns;   // arena = around the mirror
    std::vector<Gargoyle> arena_gargoyles,other_gargoyles;
    FlipConfig flip;
    std::string flip_tag;
    std::vector<Vec3> flip_blocks;
    std::vector<MeshSwap> mesh_swaps;
    std::vector<std::string> view_flash_tags,shake_tags;
    std::map<std::string,std::vector<std::string>> destroy_triggers;
    std::vector<BossEncounter> encounters;
    // both maps
    std::vector<StoryBookTrigger> storybooks;
    std::vector<ChangeLevelTrigger> change_levels;
    std::vector<BeanSpawner> spawners;
};

// Accepts "lev5_final" or "snapes_office"; returns false with a reason when
// the owned map does not match the expected layout.
bool LoadFinaleLevel(const wand::Hp1ActorVisualCensus& census,std::string_view stem,FinaleLevel& out,std::string* error);

// Generic StoryBook table decoded from HPMenu.FEStoryBookPage defaults
// (NumStoryPages[i] and BookPages<i>[j]).
bool LoadStoryBooks(const std::vector<wand::Hp1ClassDefaultProperty>& defaults,StoryBooks& out,std::string* error);

// The map exit chain after a storybook trigger: book idx and the level the
// chained TriggerChangeLevel sends Harry to (empty when book 16 ends the game).
struct FinaleExit {int book=0;std::string next_stem;bool end_game=false;};
std::optional<FinaleExit> ResolveStoryBookExit(const FinaleLevel& level,std::string_view storybook_tag);

} // namespace hpvr::quest::finale
