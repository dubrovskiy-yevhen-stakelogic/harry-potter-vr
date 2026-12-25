// Playthrough plug-in for campaign map 10, Lev2_HogFront_3 ("Hogwarts Front II").
//
// Sources: owned dump (hpvr_quest_playthrough_sim "C:\Program Files\HP" --dump 10)
// A story walk with no stars, lessons, chests, Counters or TriggerChangeLevel:
//   1. CutScene1 (#635, bLevelLoadStarts) captures Harry, walks him from the
//      placed harry0 (1199,-126) via HPpath1 (960,128) to HPLOC (-125,198)
//      for the Remembrall handover and McGonagall's Quidditch news, then
//      releases him. No Trigger line, no ChangeLevel.
//   2. On that captured walk retail's moved pawn crosses Trigger29 (MU1, a
//      10x200 tripwire yawed -8576, on harry0 -> HPpath1) and Trigger0
//      (chasegate, a 10x150 tripwire on the HPpath1 -> HPLOC
//      leg), which swings Mover13/Mover14 once. The port fires both from the
//      cutscene body (hogfront3::OpeningWalkTouches / MarkHogFront3WalkTouches).
//   3. Free roam. The only exit is CutScene3 (#707, touch r250 h50 at
//      (-1681,1000)); its Cam track runs `Sleep 0.8`, `Changelevel lev2_fire2.unr`.
// CutScene2 (#1265, the Crabbe guard copied from HF2) has null Harry/PotCam1
// slots: in retail it captures nobody and Crabbe waits forever at
// `Waitfor Actor0Start`; the port drops it (DropHogFront3DeadScene). The route
// never touches it.
#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {

MapPlugin HogwartsFront3Plugin() {
    MapPlugin p;
    p.map_id = 10;
    p.name = "Lev2_HogFront_3 hogwarts front II";
    const auto touch = [](std::string target, std::string why) { return Step{StepKind::touch, std::move(target), {}, 0, std::move(why)}; };
    const auto cast = [](std::string target, std::string spell, std::string why) {
        return Step{StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
    };
    p.route = {
        // CutScene1 plays from StartLevel (bLevelLoadStarts); the next two touches
        // happen while it holds control, from the captured Harry's walk.
        touch("trigger29", "captured walk, Moveto HPpath1 crosses Trigger29 (tripwire w200 yaw -8576 at (1179,-42)): "
                           "MU1 plays JS_Fireseeds_no_loop_v2_mx once"),
        touch("trigger0", "captured walk, Moveto HPLOC crosses Trigger0 (box w150 at (539,128)): chasegate swings "
                          "Mover13/Mover14 once (MoveTime 2, no open sound)"),
        cast("spelltrigger12", "spellaloho", "optional: the fountain (spellTrigger12 at (-825,1012)) toggles AttachMover0 Fountain1"),
        touch("cutscene3", "free roam west from HPLOC to the exit (touch r250 at (-1681,1000)): Sleep 0.8, "
                           "Changelevel lev2_fire2.unr"),
    };
    // Spatial gates: the captured walk happens inside CutScene1, and Harry has
    // control (and stands at HPLOC, west of the chasegate) only after its Release.
    p.gates["trigger0"] = {"scene:cutscene1"};
    p.gates["spelltrigger12"] = {"scene:cutscene1"};
    p.gates["cutscene3"] = {"scene:cutscene1"};
    p.notes = {
        "CutScene3 is the only exit and nothing in the event graph enables or disables it; "
        "MU1, the chasegate and the fountain are presentation on the way. The necessity list is expected to show only the "
        "CutScene3 touch as graph-required.",
        "Trigger29 and Trigger0 fire during CutScene1 from the captured Harry's walk (retail moves the real pawn). The port "
        "gates player triggers while a cutscene holds control; MarkHogFront3WalkTouches flags exactly these two zones "
        "(swept from OpeningWalkTouches) so they fire from the cutscene body.",
        "CutScene2 is dead in retail (null Harry and PotCam1 casts, Crabbe stuck at Waitfor Actor0Start) and dropped by the "
        "port; the route does not touch it.",
        "Gates are inferred from CutScene1's capture/release and the actor coordinates, not BSP-verified.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
