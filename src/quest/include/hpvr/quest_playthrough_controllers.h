#pragma once

// Map controllers for the headless playthrough simulator: adapters that put a
// map's real gameplay layer (the code the Quest scene calls beside the
// MapEventGraph) behind playthrough::GameplayController.

#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

// Lev3_Dungeon / Lev3_DungeonB: dungeon::LoadLayout + dungeon::Runtime, wired like the scene
// (effects to OnEffect, cutscene commands, ingredient Collect + Signal, class-proximity plates
// through Runtime::Advance with the carrier on the plate, DrainTravel). Progress keys:
// "ctl:landed" (bridge relocation drained), "ctl:errand" (lesson assigned the errand),
// "ctl:has:<flag>" (travel flag set).
GameplayFactory DungeonController();

}  // namespace hpvr::quest::playthrough
