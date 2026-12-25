#pragma once

// Engine.Trigger touch-list behaviour that the enter-only contact test in the
// scene does not cover:
//  - RepeatTriggerTime: while a relevant actor stays inside, Timer() touches
//    again every RepeatTriggerTime seconds (Lev2_Inc_B frog ribbit triggers).
//  - OtherTriggerTurnsOn / OtherTriggerToggles: when the trigger becomes
//    active, CheckTouchList() touches whoever is already inside
//    (Lev2_Inc_B Gnomesneak1/2 wake the gnome if Harry is standing there).
// The scene keeps calling MapEventGraph::Touch on entry; Update() says when to
// call it again. Activity, ReTriggerDelay and once-only remain the graph's job.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_census_props.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace hpvr::quest::triggers {

struct RepeatEntry {
    std::int32_t actor = 0;
    float period = 0;        // RepeatTriggerTime; 0 = no repeat
    bool rechecks = false;   // OtherTriggerTurnsOn/Toggles re-touch on activation
    bool inside = false, active = false;
    float timer = 0;
};

class Repeater {
public:
    bool Load(const wand::Hp1ActorVisualCensus& source) {
        if (source.status != wand::Hp1ProfileStatus::ok) return false;
        std::vector<RepeatEntry> entries;
        for (const auto& a : source.actors) {
            const auto cls = census::Fold(a.qualified_class_name);
            if (cls != "engine.trigger") continue;
            RepeatEntry e;
            e.actor = a.actor_reference;
            e.period = census::Float(a, "RepeatTriggerTime", 0);
            const auto state = census::Fold(a.initial_state);
            e.rechecks = state == "othertriggerturnson" || state == "othertriggertoggles";
            if (!std::isfinite(e.period) || e.period < 0 || e.period > 3600) return false;
            if (census::Bool(a, "bTriggerOnceOnly", false)) e.period = 0;
            if (e.period <= 0 && !e.rechecks) continue;
            e.active = census::Bool(a, "bInitiallyActive", true);
            entries.push_back(e);
        }
        entries_ = std::move(entries);
        return true;
    }
    // inside: Harry overlaps the trigger cylinder this frame.
    // active: MapEventGraph node's current `active` flag.
    // Returns true when the scene should call MapEventGraph::Touch(actor).
    bool Update(std::int32_t actor, bool inside, bool active, float seconds) {
        const auto found = std::ranges::find(entries_, actor, &RepeatEntry::actor);
        if (found == entries_.end() || !std::isfinite(seconds) || seconds < 0) return false;
        auto& e = *found;
        bool fire = false;
        if (inside && !e.inside) e.timer = e.period;               // scene performs the entry touch
        else if (inside && e.rechecks && active && !e.active) {    // CheckTouchList on activation
            fire = true;
            e.timer = e.period;
        } else if (inside && e.period > 0 && active) {
            e.timer -= seconds;
            if (e.timer <= 0) { fire = true; e.timer = std::max(e.timer + e.period, 0.0F); }
        }
        e.inside = inside;
        e.active = active;
        return fire;
    }
    [[nodiscard]] const std::vector<RepeatEntry>& entries() const { return entries_; }

private:
    std::vector<RepeatEntry> entries_;
};

}  // namespace hpvr::quest::triggers
