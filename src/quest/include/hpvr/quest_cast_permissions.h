#pragma once

#include "hpvr/quest_flykeys.h"
#include "hpvr/quest_maps.h"

namespace hpvr::quest {

enum class SpellInputPath { Basic, Gesture, Voice };

constexpr bool MapAllowsSpellInput(unsigned map_id, SpellInputPath path) {
    if (IsWalkingSpellMap(map_id)) return true;
    return map_id == kIntroductionMapId && path != SpellInputPath::Voice;
}

constexpr bool BasicSpellGameplayAllowed(unsigned map_id, unsigned quest_stage,
                                         bool challenge_complete) {
    if (!MapAllowsSpellInput(map_id, SpellInputPath::Basic)) return false;
    if (IsWalkingSpellMap(map_id)) return !challenge_complete;
    return quest_stage < 20 || quest_stage == 23;
}

// Levels flown on a broom from start to end: there is nothing to cast, so no wand is drawn, and the VR menu stops the flight.
constexpr bool FlownOnBroom(unsigned map_id) {
    return IsBroomMap(map_id) || IsRemembrallChase(map_id) || IsQuidditchMap(map_id) || map_id == flykeys::kFlyKeysMapId;
}

} // namespace hpvr::quest
