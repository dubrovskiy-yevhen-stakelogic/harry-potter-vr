#pragma once

#include <string_view>

namespace hpvr::quest::creature_sys {

// Classes whose Trigger() the creature controllers implement (see
// quest_creature_director.h). MapEventGraph keeps them as `actor` receivers even
// without an Event, so a dispatched Tag reaches
// CreatureDirector::TriggerActor as an actor_trigger effect. Names are
// folded qualified class names.
inline bool IsTriggerReceiverClass(std::string_view c) {
    return c == "hog2.doxie1" || c == "hog2.devilssnareencounter" || c == "hog2.venomoustent2" ||
           c == "hog2.firecrab" || c == "engine.zoneinfo" ||
           // spell-hit SpikyBush and rolllog must emit actor_spell.
           c == "hub2.spikybush" || c == "harrypotter.rolllog" ||
           // Lev5_Snare 'Trigger DevilsSnareNew' toggles each Event-less snare.
           c == "hog2.devilssnarenew";
}

}  // namespace hpvr::quest::creature_sys
