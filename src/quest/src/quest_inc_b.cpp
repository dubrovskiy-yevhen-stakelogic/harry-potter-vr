#include "hpvr/quest_inc_b.h"

#include "hpvr/quest_census_props.h"

#include <cmath>
#include <numbers>

namespace hpvr::quest::inc_b {
namespace {
float Radians(std::int32_t units) { return static_cast<float>(units) * 2 * std::numbers::pi_v<float> / 65536.0F; }
}  // namespace

Vec3 RotateByRotator(const Vec3& v, const std::array<std::int32_t, 3>& r) {
    const float sp = std::sin(Radians(r[0])), cp = std::cos(Radians(r[0]));
    const float sy = std::sin(Radians(r[1])), cy = std::cos(Radians(r[1]));
    const float sr = std::sin(Radians(r[2])), cr = std::cos(Radians(r[2]));
    const Vec3 x{cp * cy, cp * sy, sp};
    const Vec3 y{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    const Vec3 z{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    return {x[0] * v[0] + y[0] * v[1] + z[0] * v[2], x[1] * v[0] + y[1] * v[1] + z[1] * v[2],
            x[2] * v[0] + y[2] * v[1] + z[2] * v[2]};
}

Vec3 SpawnThingyBeanVelocity(const std::array<std::int32_t, 3>& rotation, unsigned random64, float modifier) {
    const Vec3 local{static_cast<float>(64 + (random64 % 64U)), 0, 40};
    auto v = RotateByRotator(local, rotation);
    if (!std::isfinite(modifier)) modifier = 1;
    for (auto& c : v) c *= modifier;
    return v;
}

std::vector<BlockCylinder> BlockAllCylinders(const wand::Hp1ActorVisualCensus& source) {
    std::vector<BlockCylinder> result;
    if (source.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& a : source.actors) {
        if (census::Fold(a.qualified_class_name) != "engine.blockall") continue;
        BlockCylinder b;
        b.actor = a.actor_reference;
        b.location = census::Location(a);
        if (a.collision_radius_serialized) b.radius = a.collision_radius;
        if (a.collision_height_serialized) b.height = a.collision_height;
        b.blocks_players = a.block_players_serialized ? a.block_players : true;
        if (std::isfinite(b.radius) && std::isfinite(b.height) && b.radius > 0 && b.height > 0) result.push_back(b);
    }
    return result;
}

Audit AuditCensus(const wand::Hp1ActorVisualCensus& source) {
    Audit audit;
    if (source.status != wand::Hp1ProfileStatus::ok) {
        audit.problems.push_back("census not ok: " + source.error);
        return audit;
    }
    for (const auto& a : source.actors) {
        const auto cls = census::Fold(a.qualified_class_name);
        ++audit.classes[cls];
        if (cls == "hog2.venomoustent1") ++audit.vt_roots;
        if (cls == "hog2.venomoustent2") {
            ++audit.vt_heads;
            if (const auto link = census::Name(a, "VT_1_2_LinkName"); !link.empty()) ++audit.link_heads[link];
        }
        if (cls == "hub2.spikybush") ++audit.spiky_bushes;
        if (cls == "engine.gridmover") ++audit.grid_movers;
        if (cls == "hpbase.spelltrigger") ++audit.spell_triggers;
        if (cls == "hprops.star") ++audit.stars;
        if (cls == "harrypotter.harry") audit.harry = a.actor_reference;
        if (cls == "hpbase.starstrigger") {
            audit.stars_trigger = a.actor_reference;
            audit.average_stars = static_cast<unsigned>(census::Int(a, "avgStarCount", 6));
            audit.all_stars = static_cast<unsigned>(census::Int(a, "winnerStarCount", 8));
        }
        if (cls == "hpmenu.triggerreportcard") {
            audit.report_card = a.actor_reference;
            audit.report_card_event = census::Name(a, "TriggerToSendWhenDone");
            audit.report_card_touchable = a.collide_actors_serialized ? a.collide_actors : true;
        }
        if (cls == "hpbase.triggerchangelevel") {
            audit.change_level = a.actor_reference;
            audit.next_map = census::Name(a, "NewMapName");
        }
        if (cls == "hprops.woodchest") {
            for (const auto& p : a.serialized_properties)
                if (census::Fold(p.name) == "ejectedobjects" && census::ObjectPath(&p).ends_with("wcstroulger"))
                    audit.stroulger_chest = a.actor_reference;
        }
    }
    const auto expect = [&](bool condition, const char* what) { if (!condition) audit.problems.emplace_back(what); };
    expect(audit.harry == kHarryActor, "harry actor is not export 748");
    expect(audit.vt_roots == 14 && audit.vt_heads == 25, "expected 14 VenomousTent1 and 25 VenomousTent2");
    expect(audit.link_heads["sam"] == 6 && audit.link_heads["maximillian"] == 4 && audit.link_heads["edward"] == 3 &&
           audit.link_heads["tristan"] == 2, "VT link groups differ from Sam 6 / Maximillian 4 / Edward 3 / Tristan 2");
    expect(audit.spiky_bushes == 6, "expected 6 SpikyBush");
    expect(audit.grid_movers == 2, "expected 2 GridMover");
    expect(audit.spell_triggers == 12, "expected 12 spellTrigger");
    expect(audit.stars == 3, "expected 3 Star");
    expect(audit.stars_trigger != 0 && audit.average_stars == 6 && audit.all_stars == 8, "StarsTrigger 6/8 missing");
    expect(audit.report_card != 0 && audit.report_card_event == "changelevel", "TriggerReportCard -> ChangeLevel missing");
    expect(audit.change_level != 0 && audit.next_map == "lev2_hogfront_2.unr", "TriggerChangeLevel -> Lev2_HogFront_2.unr missing");
    expect(audit.stroulger_chest != 0, "WoodChest with WCStroulger missing");
    return audit;
}

}  // namespace hpvr::quest::inc_b
