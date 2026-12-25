#pragma once

// Map 9 Lev2_RemChase playthrough plug-in. The map has no Trigger, Mover,
// pickup or TriggerChangeLevel: RemembrallReferee drives the flow (GameIntro ->
// CutScene0, GamePlay/GameBump -> GameWon -> CutScene1 ChangeLevel). The
// plug-in therefore runs the shipped chase controller (hpvr/quest_remchase.h)
// headlessly on the owned census, fed by the authored cutscene lines, and the
// event-graph route may broadcast 'win' only after that controller was won.

#include "hpvr/quest_playthrough_sim.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace hpvr::quest::playthrough {

struct RemChaseProofOptions {
    std::uint32_t seed = 1234;
    float max_chase_seconds = 900;
    bool miss_first_bump_window = false;  // let the first 10 s GameBump window time out
    bool skip_intro = false;              // the runtime's forced GameReferee cues instead of CutScene0
    // CutScene0 time between the two GameReferee cues, while Draco already flies
    // IPDraco_Intro: Cam `Sleep 1.5` after DracoOff plus Draco's `Say
    // 125DracoMalfoy_Intro6` (line length not modelled; 4 s total).
    float intro_gap_seconds = 4;
    float hesitate_seconds = 0;           // Harry hovers after release before giving chase
};

struct RemChaseProof {
    RuntimeProof proof;
    std::vector<std::string> intro_graph_tags, win_graph_tags;  // Trigger lines routed to the event graph
    unsigned referee_cues{}, passive_bumps{}, bump_windows{}, bump_timeouts{}, final_bumps{};
    unsigned mines_dropped{}, mines_hit{}, wall_hits{}, wrong_way{}, taunts{};
    int health{};
    float chase_seconds{};
    bool remembrall_arrived{};
    // RemembrallReferee started in GameIntro and its TriggerEvent('Intro')
    // ran the CutScene tagged intro to its end (not the forced skip-intro cues).
    bool intro_from_referee{};
    std::string change_level;  // QuestLevelStem of the Win scene's ChangeLevel
    std::vector<std::string> timeline;  // chase events: time, remchase::EventKind ordinal, Harry-Draco distance
    std::array<float, 3> pilot_location{};
};

// Plays CutScene0 (cue/WAITFOR order) into the chase, flies an autopilot that
// follows Draco's trail through the BlockAll blockers, bumps him four times,
// presses Action in the GameBump window, then plays CutScene1 with the
// Remembrall throw and checks its ChangeLevel against the campaign row.
RemChaseProof ProveRemChase(const wand::Hp1ActorVisualCensus& census, const RemChaseProofOptions& options = {});

MapPlugin RemChasePlugin();

}  // namespace hpvr::quest::playthrough
