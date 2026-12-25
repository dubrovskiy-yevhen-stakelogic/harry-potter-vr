#pragma once

// Map 7: Lev2_Inc_B ("Incendio Challenge Two"). Map-specific facts, census checks and small
// retail formulas used by the map-7 scene.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_maps.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::inc_b {

// Campaign-table row 7 (quest_maps.h). The facts below are read from the
// row so the map, the scene and the census check agree on one source.
inline constexpr unsigned kMapId = 7;
inline constexpr const QuestMapDescriptor& kRow = *FindQuestMap(kMapId);
inline constexpr std::string_view kPackagePath = kRow.package_path;
inline constexpr std::string_view kMenuTitle = kRow.menu_title;
inline constexpr std::string_view kNextStem = kRow.next_stem;
inline constexpr std::int32_t kHarryActor = kRow.harry_actor;
inline constexpr std::string_view kStem = "lev2_inc_b";  // QuestLevelStem(kPackagePath)
static_assert(kPackagePath == "Maps/Lev2_Inc_B.unr" && kNextStem == "lev2_hogfront_2" && kHarryActor == 748,
              "campaign row 7 is Lev2_Inc_B");
inline constexpr unsigned kStroulgerCardId = 47;

using Vec3 = std::array<float, 3>;

// SpawnThingy.Trigger for a directional jelly bean:
//   vel = (96 - 32 + Rand(64), 0, 40) >> Rotation; Velocity = vel * fVelocityModifier.
// `random64` is the Rand(64) draw (0..63).
[[nodiscard]] Vec3 SpawnThingyBeanVelocity(const std::array<std::int32_t, 3>& rotation_units,
                                           unsigned random64, float velocity_modifier);
// UE1 `v >> R` (rotation units pitch, yaw, roll).
[[nodiscard]] Vec3 RotateByRotator(const Vec3& v, const std::array<std::int32_t, 3>& rotation_units);

struct BlockCylinder {
    std::int32_t actor = 0;
    Vec3 location{};
    float radius = 22, height = 22;   // uu
    bool blocks_players = true;
};
// Engine.BlockAll actors (collision-only cylinders over the large VT bodies
// and the fountain paddles).
[[nodiscard]] std::vector<BlockCylinder> BlockAllCylinders(const wand::Hp1ActorVisualCensus& census);

struct Audit {
    std::map<std::string, unsigned> classes;   // folded class -> count
    unsigned vt_roots = 0, vt_heads = 0, spiky_bushes = 0, grid_movers = 0, spell_triggers = 0, stars = 0;
    std::map<std::string, unsigned> link_heads;   // VT_1_2_LinkName -> VT2 count
    std::int32_t harry = 0, stars_trigger = 0, report_card = 0, change_level = 0, stroulger_chest = 0;
    unsigned average_stars = 0, all_stars = 0;
    std::string next_map, report_card_event;
    bool report_card_touchable = false;   // TriggerReportCard0 keeps Trigger collision
    std::vector<std::string> problems;
    [[nodiscard]] bool ok() const { return problems.empty(); }
};
// Validates the owned Lev2_Inc_B census against the known retail layout.
[[nodiscard]] Audit AuditCensus(const wand::Hp1ActorVisualCensus& census);

}  // namespace hpvr::quest::inc_b
