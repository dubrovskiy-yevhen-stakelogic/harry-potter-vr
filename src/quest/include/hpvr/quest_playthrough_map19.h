#pragma once

// Playthrough plug-in for campaign map 19, Lev3_PreTroll ("Hogwarts Main
// Entrance": follow Ron to the troll). Registered by DefaultPlugins().
#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

// The retail critical path: the CutScene0 intro (level load), Ron's touch
// steps CutScene2 and CutScene4, the two optional Flipendo vases on the stair
// landing, and the exit CutScene5 `changelevel Lev3_Troll.unr`.
MapPlugin PreTrollPlugin();

// The same walk with Ron's steps CutScene2 and CutScene4 walked around: retail
// has no ordering gate, so CutScene5 must still reach Lev3_Troll.
std::vector<Step> PreTrollSkipRoute();

}  // namespace hpvr::quest::playthrough
