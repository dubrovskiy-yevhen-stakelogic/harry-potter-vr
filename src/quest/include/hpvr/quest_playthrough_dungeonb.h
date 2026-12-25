#pragma once

// Playthrough plug-in for campaign map 18, Lev3_DungeonB. Its map controller is
// dungeonb::Director.

#include "hpvr/quest_playthrough_sim.h"

#include <memory>

namespace hpvr::quest::playthrough {

[[nodiscard]] std::unique_ptr<TickController> MakeDungeonBController();
[[nodiscard]] MapPlugin DungeonBPlugin();

}  // namespace hpvr::quest::playthrough
