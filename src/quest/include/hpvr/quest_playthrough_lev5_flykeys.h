#pragma once

// Playthrough plug-in for campaign map 26, Lev5_FlyKeys (Winged Keys broom
// mini-game). See src/quest_playthrough_lev5_flykeys.cpp for the route.

#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

inline constexpr unsigned kLev5FlyKeysPluginMapId = 26;
MapPlugin Lev5FlyKeysPlugin();

}  // namespace hpvr::quest::playthrough
