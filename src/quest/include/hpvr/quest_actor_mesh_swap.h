#pragma once

// HPBase.TriggerChangeActorMesh. When triggered (or touched) it finds the
// FIRST actor whose Tag equals its Event and replaces that actor's Mesh and
// SkelAnim (each only when set). AnimToPlay is played with LoopAnim on the
// trigger itself, not on the target, so the target keeps its current clip
// name; that retail quirk is preserved (Final will need the anim later).
// Lev2_fire1: AddFireseeds / CrackTheEgg / HatchTheEgg swap CutNorbertEggShake0
// through the egg stages; TriggerChangeActorMesh (Hagrid -> skHagridNorbert)
// and ChangeCutHarryAnims (no receiver) are never triggered.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_fire1_census.h"

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::meshswap {

struct Swap {
    std::int32_t actor{};  // the TriggerChangeActorMesh
    std::string tag, target_tag, mesh, skel_anim, anim_to_play;
    std::int32_t target{};  // first actor tagged target_tag, 0 when none
};

struct Look {
    std::string mesh, skel_anim;  // folded package paths
};

class Table {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census) {
        using namespace fire1::census;
        if (census.status != wand::Hp1ProfileStatus::ok) return false;
        Table table;
        for (const auto& actor : census.actors) {
            if (Fold(actor.qualified_class_name) != "hpbase.triggerchangeactormesh") continue;
            if (actor.actor_reference <= 0 || table.swaps_.size() >= 64) return false;
            Swap swap;
            swap.actor = actor.actor_reference;
            swap.tag = ActorTag(actor);
            swap.target_tag = Fold(actor.event) == "none" ? std::string{} : Fold(actor.event);
            swap.mesh = Object(actor, "NewMesh");
            swap.skel_anim = Object(actor, "NewSkelAnim");
            swap.anim_to_play = Text(actor, "AnimToPlay");
            // foreach AllActors(class'actor', a, event) break; -> level order.
            if (!swap.target_tag.empty())
                for (const auto& other : census.actors)
                    if (other.actor_reference > 0 && ActorTag(other) == swap.target_tag) { swap.target = other.actor_reference; break; }
            table.swaps_.push_back(std::move(swap));
        }
        *this = std::move(table);
        return true;
    }
    [[nodiscard]] bool IsSwap(std::int32_t actor) const { return FindSwap(actor) != nullptr; }
    [[nodiscard]] const Swap* FindSwap(std::int32_t actor) const {
        const auto found = std::ranges::find(swaps_, actor, &Swap::actor);
        return found == swaps_.end() ? nullptr : &*found;
    }
    // ProcessTrigger. Returns the target actor whose look changed, or nullopt
    // when the swap has no receiver (retail logs and returns).
    std::optional<std::int32_t> Trigger(std::int32_t actor) {
        const auto* swap = FindSwap(actor);
        if (!swap || !swap->target) return std::nullopt;
        auto& look = looks_[swap->target];
        if (!swap->mesh.empty()) look.mesh = swap->mesh;
        if (!swap->skel_anim.empty()) look.skel_anim = swap->skel_anim;
        if (history_.size() < 256) history_.push_back(actor);
        return swap->target;
    }
    [[nodiscard]] const Look* Current(std::int32_t target) const {
        const auto found = looks_.find(target);
        return found == looks_.end() ? nullptr : &found->second;
    }
    [[nodiscard]] const std::vector<Swap>& swaps() const { return swaps_; }
    [[nodiscard]] const std::map<std::int32_t, Look>& looks() const { return looks_; }
    // Every distinct mesh/anim a cook must provide for this map's swaps.
    [[nodiscard]] std::vector<std::string> RequiredAssets() const {
        std::vector<std::string> result;
        for (const auto& swap : swaps_) for (const auto* asset : {&swap.mesh, &swap.skel_anim})
            if (!asset->empty() && std::ranges::find(result, *asset) == result.end()) result.push_back(*asset);
        return result;
    }
    // The applied triggers in order; replaying them rebuilds every look.
    [[nodiscard]] std::string Save() const {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << "MS1 " << history_.size();
        for (const auto actor : history_) out << ' ' << actor;
        return out.str();
    }
    bool Restore(std::string_view state) {
        std::istringstream in{std::string(state)};
        in.imbue(std::locale::classic());
        std::string magic;
        std::size_t count = 0;
        if (!(in >> magic >> count) || magic != "MS1" || count > 256) return false;
        Table next = *this;
        next.looks_.clear();
        next.history_.clear();
        for (std::size_t i = 0; i < count; ++i) {
            std::int32_t actor = 0;
            if (!(in >> actor) || !next.Trigger(actor)) return false;
        }
        in >> std::ws;
        if (!in.eof()) return false;
        *this = std::move(next);
        return true;
    }

private:
    std::vector<Swap> swaps_;
    std::map<std::int32_t, Look> looks_;
    std::vector<std::int32_t> history_;
};

}  // namespace hpvr::quest::meshswap
