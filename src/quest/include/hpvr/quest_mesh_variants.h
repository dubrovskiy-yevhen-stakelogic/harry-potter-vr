#pragma once

// HPBase.TriggerChangeActorMesh drawn. The cook appends one
// hidden variant draw per distinct NewMesh of a placed target (same Location,
// Rotation and DrawScale); the runtime exchanges the target's geometry with the
// variant's when meshswap::Table says its look changed, so cutscene tracks,
// checkpoints and controllers keep addressing the placed actor.
// Lev2_fire1: the Norbert egg shakes, cracks and hatches. Lev5_Final: Quirrell
// becomes skvoldemort_al when the turban comes off.

#include "hpvr/quest_actor_mesh_swap.h"
#include "hpvr/quest_bush_wither.h"

#include <set>

namespace hpvr::quest::mesh_variants {

// Inside bush_wither's variant range (so no other code takes one for a child
// prototype) and above every other variant of a map with less than 0x800000 actors.
inline constexpr std::int32_t kReferenceBase = 0x3C000000;
inline constexpr std::string_view kDrawClass = "hpvr.meshvariant";
static_assert(bush_wither::IsVariantReference(kReferenceBase));

struct Variant {
    std::int32_t reference{}, target{};
    std::string mesh;  // folded "package.name"
};

[[nodiscard]] constexpr bool IsReference(std::int32_t reference) { return reference >= kReferenceBase; }
[[nodiscard]] constexpr std::int32_t TargetOf(std::int32_t reference) { return (reference - kReferenceBase) / 8; }

// Swaps nobody can trigger (Lev2_fire1's Hagrid -> skHagridNorbert, whose tag
// no Event or cutscene line names) cook nothing.
[[nodiscard]] inline std::vector<Variant> Plan(const meshswap::Table& table, const std::set<std::string>& fired_tags) {
    std::vector<Variant> plan;
    for (const auto& swap : table.swaps()) {
        if (!swap.target || swap.mesh.empty() || !fired_tags.contains(swap.tag)) continue;
        if (std::ranges::any_of(plan, [&](const Variant& v) { return v.target == swap.target && v.mesh == swap.mesh; })) continue;
        const auto index = std::ranges::count(plan, swap.target, &Variant::target);
        if (index >= 8) continue;
        plan.push_back({kReferenceBase + swap.target * 8 + static_cast<std::int32_t>(index), swap.target, swap.mesh});
    }
    return plan;
}
// Tags an actor's Event or a cutscene "trigger" line fires.
[[nodiscard]] inline std::set<std::string> FiredTags(const wand::Hp1ActorVisualCensus& census) {
    std::set<std::string> tags;
    for (const auto& actor : census.actors) {
        if (const auto event = fire1::census::Fold(actor.event); !event.empty() && event != "none") tags.insert(event);
        for (const auto& p : actor.serialized_properties) {
            if (!p.text_value_serialized || !fire1::census::Fold(p.name).starts_with("cast")) continue;
            const auto line = fire1::census::Fold(p.text_value);
            if (!line.starts_with("trigger ")) continue;
            const auto begin = line.find_first_not_of(' ', 8);
            if (begin != std::string::npos) tags.insert(line.substr(begin, line.find_last_not_of(' ') + 1 - begin));
        }
    }
    return tags;
}
// The variant that shows `target` now: 0 for its own mesh.
[[nodiscard]] inline std::int32_t Wanted(const std::vector<Variant>& plan, const meshswap::Table& table, std::int32_t target) {
    const auto* look = table.Current(target);
    if (!look) return 0;
    for (const auto& v : plan) if (v.target == target && v.mesh == look->mesh) return v.reference;
    return 0;
}

} // namespace hpvr::quest::mesh_variants
