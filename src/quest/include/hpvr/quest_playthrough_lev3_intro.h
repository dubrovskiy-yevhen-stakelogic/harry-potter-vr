#pragma once

// Playthrough plug-in for campaign map 14, Lev3_Intro: the authored
// critical path and a replay of that path through lev3_intro::Flow.
#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

struct Lev3IntroReplayOptions {
    unsigned beans_at_sale{25};      // Fred0's salePrice.
    unsigned lesson_points{50};      // A perfect Lumos lesson (5+10+15+20).
    // Cutscene Sleep/Moveto timing is not simulated; each executed Trigger line
    // advances the map clock this much. Retail spaces the two FireplaceFire lines of each scene more
    // than 3 s apart.
    double seconds_per_trigger_line{3.0};
    bool expect_card{true};
    unsigned expected_fireplace_dispatches{4};  // CutScene7 x2 + CutScene3 x2 reach Dispatcher0.
};

// Replays a passed map-14 route through lev3_intro::Flow (start scene, touch
// gating, script triggers, Fred0 sale, savepoint checkpoint, lesson end,
// ChangeLevel) and checks it plays the same scenes as the graph run and
// requests travel to the graph's exit.
ControllerCheck DriveLev3IntroFlow(const wand::Hp1ActorVisualCensus& census, const SimResult& result,
                                   const Lev3IntroReplayOptions& options = {});

MapPlugin Lev3IntroPlugin();

}  // namespace hpvr::quest::playthrough
