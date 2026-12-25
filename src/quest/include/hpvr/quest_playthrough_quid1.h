#pragma once
// Playthrough plug-in for map 13 Lev2_Quid1 (Gryffindor vs. Slytherin).
// The match is played by the map's own controller (quidditch::Match, the
// object the Android glue drives), not assumed: CutScene0's Trigger lines reach
// the referee, an ideal VR player wins, the referee's TriggerEvent('End')
// starts CutScene1, and its ChangeLevel goes through the glue's exit rule.

#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

// The registered plug-in (route: runtime "match").
MapPlugin QuidditchOnePlugin();

// Factory used by the plug-in: LoadQuidMetadata(game_root, census) when a root
// is given, otherwise ParseQuidMetadata(census) with built-in class defaults.
std::shared_ptr<TagRuntime> MakeQuidditchOneRuntime(const wand::Hp1ActorVisualCensus& census,
                                                    const std::filesystem::path& game_root, std::string* error);

}  // namespace hpvr::quest::playthrough
