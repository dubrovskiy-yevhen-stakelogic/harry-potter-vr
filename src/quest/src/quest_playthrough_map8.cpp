// Playthrough plug-in for campaign map 8, Lev2_HogFront_2 ("Hogwarts Front").
//
// Sources: owned dump (hpvr_quest_playthrough_sim "C:\Program Files\HP" --dump 8)
// The map is a cut-down copy of map 5's Lev_Out hub with one exit: CutScene5 (export 895, touch
// r300 h80 at (226,168,-48)), whose Harry track ends with `ChangeLevel Lev2_RemChase.unr`. It has
// no SavePoint, star, lesson, gnome, Counter, RoundRobin, StarsTrigger or TriggerChangeLevel, and
// nothing in the event graph gates CutScene5: the only required step is walking into it. The
// other steps are the retail walk from PlayerStart (-488,1384) south-east to the Neville/Malfoy
// arena, in authored order, and are expected to show as not graph-required.
#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

MapPlugin HogwartsFront2Plugin() {
    MapPlugin p;
    p.map_id = 8;
    p.name = "Lev2_HogFront_2 hogwarts front";
    const auto touch = [](std::string target, std::string why) { return Step{StepKind::touch, std::move(target), {}, 0, std::move(why)}; };
    const auto cast = [](std::string target, std::string spell, std::string why) {
        return Step{StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
    };
    p.route = {
        // CutScene4 (bLevelLoadStarts, FadeIn 1.0) plays from StartLevel.
        touch("trigger28", "start of the hub: MU1 plays JS_Fireseeds_no_loop_v2_mx once (box w150 at (-396,1401))"),
        touch("cutscene0", "Hagrid at the hedge (box r350 at (44,1176)): 121HagridB1 / HAG_012, then "
                           "Trigger SetHagridOnPatrolPath starts his PatrolPoint0 loop"),
        cast("spelltrigger12", "spellaloho", "optional: the fountain (spellTrigger12 at (-778,927)) toggles AttachMover0 Fountain1"),
        touch("cutscene1", "optional: H2Crabbe1 guards the north-east Quidditch path (r125, bPlayOnce=False, two literal Talk lines)"),
        touch("trigger1", "walking south: Silence (box w300 at (-188,136))"),
        touch("trigger0", "walking south: Silence (box w300 at (114,528))"),
        touch("cutscene5", "the Neville/Malfoy arena: Ron, Neville, Malfoy, Crabbe and Goyle; Harry chases Malfoy, "
                           "ChangeLevel Lev2_RemChase.unr"),
    };
    // No spatial gates: the event graph has no door or wall before CutScene5,
    // and the 95 BlockAll fences only ring the hub (BSP is not simulated).
    p.notes = {
        "CutScene5 is the only exit and nothing in the event graph enables or disables it; "
        "CutScene0, Trigger28, Trigger0/1, the fountain and the Crabbe guard are presentation on the way.",
        "Spatial order (start -> Hagrid hedge -> Silence triggers -> arena) is from the actor coordinates, "
        "not BSP-verified; the necessity list is expected to show only the CutScene5 touch as graph-required.",
        "CutScene5 cue keys rely on trimmed, case-folded CUE/WAITFOR names ('CUE RonVoice ', 'Waitfor Badguys' vs "
        "'Cue BadGuys'); the simulator and the Quest interpreter (dialogue::CueKey) both fold them.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
