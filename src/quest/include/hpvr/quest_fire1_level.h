#pragma once

// Map 12, Lev2_fire1 ("Fireseed Caves"/"Hagrid's Hut"): bundles the map's
// bespoke gameplay so the scene runtime needs one Load, one Flipendo route,
// one Step and one effect hook. The authored trigger/cutscene chain (gates,
// gear log doors, stalactites, wizard-card branch, Norbert hatch cutscene,
// changelevel to Lev2_Quid1) stays in MapEventGraph and the cutscene runner.
//
// Frame outputs map onto existing systems:
//   dispatch -> MapEventGraph::Dispatch (FireSeedTrigger events: FireSeedPlant1
//               opens the Mover17 drawbridge, TurnOnWizardCard arms Trigger8/12)
//   touch    -> MapEventGraph::Touch (boulder class-proximity Trigger0/1 ->
//               CrunchyRockDoor1Dis/2Dis -> Mover3/Mover10 + smoke)
//   removed  -> hide the character draw (boulder BH_Die, crab in a pain zone)
//   mesh_changed -> rebind the draw to meshes.Current(target)
//   damage   -> Harry health (the host applies its own hurt cooldown)
//   pit_death -> Harry's instant pit death (zone pain with DamageType
//               ''/'ZonePain'/'pit', Harry.uc hit_InstantPitDeath): run the
//               host's pit-death/respawn path instead of only subtracting damage

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_actor_mesh_swap.h"
#include "hpvr/quest_boulders.h"
#include "hpvr/quest_fire1_fire_crab.h"
#include "hpvr/quest_fire_seeds.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_pain_zones.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::fire1 {

// Campaign row 12 (quest_maps.h) owns the id, package, objective
// and exit; the loader gates on HasFire1Runtime / IsReachableQuestMap.
inline constexpr unsigned kMapId = 12;
static_assert(FindQuestMap(kMapId) != nullptr && (FindQuestMap(kMapId)->flags & kMapFire1Runtime) != 0,
              "campaign row 12 is Lev2_fire1 with the fire1 runtime");
inline constexpr std::string_view kPackagePath = FindQuestMap(kMapId)->package_path;  // Maps/Lev2_fire1.unr
inline constexpr std::string_view kNextStem = FindQuestMap(kMapId)->next_stem;        // lev2_quid1
inline constexpr std::string_view kObjectiveKey = FindQuestMap(kMapId)->objective_key; // "Collect the Fireseeds."

enum class SpellTarget : std::uint8_t { none, plant, boulder, crab };

struct Sound {
    std::string name;  // HPSounds "<group>.<sound>", folded
    census::Vec3 position{};
};

struct Frame {
    std::uint32_t damage{};
    bool pit_death{};
    std::uint32_t seeds_collected{};
    std::vector<std::string> dispatch;
    std::vector<std::int32_t> touch;
    std::vector<std::int32_t> removed;
    std::vector<std::int32_t> mesh_changed;
    std::vector<Sound> sounds;
    std::vector<census::Vec3> bolt_touches;  // FireCrab bolts that burst on Harry
};

struct Probes {
    std::function<std::optional<float>(const census::Vec3&)> ground;
    std::function<bool(const census::Vec3&, const census::Vec3&)> line_of_sight;
    std::function<std::optional<std::uint8_t>(const census::Vec3&)> zone_at;  // BSP zone index
};

struct LevelExit {
    std::int32_t cutscene{};
    std::string tag;   // folded CutScene Tag
    std::string stem;  // folded map stem without ".unr"
};

// Every `changelevel` command in a CutScene track, in census order.
[[nodiscard]] std::vector<LevelExit> FindLevelExits(const wand::Hp1ActorVisualCensus& census);

class Level {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, const std::vector<std::int32_t>& zone_actor_references = {});
    // Routes a Flipendo hit on `actor`. Unknown or exhausted targets: none.
    SpellTarget Flipendo(std::int32_t actor, const census::Vec3& player, Frame* frame = nullptr);
    [[nodiscard]] bool Targetable(std::int32_t actor) const;
    Frame Step(float seconds, const census::Vec3& player, const Probes& probes, bool cinematic = false);
    // MapEventGraph effects owned by this map (TriggerChangeActorMesh).
    bool HandleEffect(const MapEventEffect& effect, Frame* frame = nullptr);
    // Feeds dispatch/touch outputs into the graph. False if the graph failed.
    static bool Apply(MapEventGraph& graph, const Frame& frame);

    [[nodiscard]] std::string Save() const;
    bool Restore(std::string_view state);

    fireseed::Field seeds;
    boulder::Set boulders;
    firecrab::Pack crabs;
    meshswap::Table meshes;
    pain::Table pain_zones;
    pain::Exposure harry_pain;
    // False when the host already runs TT_ClassProximity tests on the boulder
    // character draws (A/quest_challenge_runtime.inl c.spatial loop); then
    // Frame::touch stays empty and the host's loop fires Trigger0/Trigger1.
    bool report_boulder_triggers = true;
    // Foot and head offsets from the capsule centre for the PainTimer depth
    // (FootRegion at Location - CollisionHeight, HeadRegion at + EyeHeight);
    // the scene capsule is 42 uu half height, 40.75 uu eye.
    float harry_collision_height = 42.0F;
    float harry_eye_height = 40.75F;
    [[nodiscard]] bool loaded() const { return loaded_; }

private:
    bool loaded_{};
};

}  // namespace hpvr::quest::fire1
