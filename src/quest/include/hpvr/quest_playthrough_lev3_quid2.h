#pragma once

// Playthrough plug-in for campaign map 21, Lev3_Quid2 (Gryffindor vs
// Ravenclaw plus the Hagrid's hut and Christmas common-room story scenes).
// See src/quest_playthrough_lev3_quid2.cpp for the route and its sources.

#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

inline constexpr unsigned kLev3Quid2PluginMapId = 21;
MapPlugin Lev3Quid2Plugin();

}  // namespace hpvr::quest::playthrough
