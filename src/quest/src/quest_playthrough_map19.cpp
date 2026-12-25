// Map 19 Lev3_PreTroll playthrough plug-in.
//
// Sources: hpvr_quest_playthrough_sim --dump 19 on the owned install:
// - CutScene0 bLevelLoadStarts: Harry is captured, walks to Loc0 (crossing the
//   CT_Box Trigger2 -> MU1 music), Ron says 141RonA2/A3 and runs to the top of
//   the stairs. No spell, pickup or encounter gates anything.
// - CutScene2 (foot of the stairs), CutScene4 (landing) and CutScene5 (upper
//   corridor, west end) are r140 touch scenes that move Ron one leg each;
//   CutScene5 also runs Harry's `changelevel Lev3_Troll.unr`.
// - Trigger22 -> MainDoor1 targets Mover18/19, which have no InitialState
//   (BumpOpenTimed, no Trigger function): a retail no-op.
// - Trigger11/12 wait for HarryPotter.gen_fem_1, which stands in the sealed
//   holding room: they never fire.
#include "hpvr/quest_playthrough_map19.h"

namespace hpvr::quest::playthrough {
namespace {
Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
}  // namespace

MapPlugin PreTrollPlugin() {
    MapPlugin p;
    p.map_id = 19;
    p.name = "Lev3_PreTroll follow Ron";
    p.route = {
        Touch("trigger22", "Harry spawns inside Trigger22 (r160): MainDoor1 aims at the BumpOpenTimed Mover18/19, "
                           "a retail no-op (troll::PreTrollLayout::inert_door_tags)"),
        Touch("trigger2", "CT_Box Trigger2 crossed on the CutScene0 walk to Loc0: MU1 starts JS_Quirrell3"),
        Touch("cutscene2", "foot of the stairs: Ron runs to the corner (AtCorner, TurnAtCorner)"),
        Cast("flipendovasebronze2", "spellflip", "optional: landing vase spills a GreenPurpleCheckerBean"),
        Cast("flipendovasebronze3", "spellflip", "optional: landing vase spills a RedBlackStripeBean"),
        Touch("trigger8", "landing: amb4 ghost sound (SpecialEvent5)"),
        Touch("cutscene4", "landing: Ron runs to the stage-right door (AlmostAtDoor, AtDoor, TurnAtDoor)"),
        Touch("cutscene5", "upper corridor by the HunchbackWitch: Ron through the door, Harry to LoadLevel, "
                           "changelevel Lev3_Troll.unr"),
    };
    // CutScene0 captures Harry until Ron's DoneTalking cue: nothing on the
    // map is reachable before the intro has played.
    for (const auto* target : {"trigger2", "cutscene2", "flipendovasebronze2", "flipendovasebronze3", "trigger8",
                               "trigger7", "cutscene4", "cutscene5"})
        p.gates[target].push_back("scene:cutscene0");
    p.notes = {
        "Lev3_PreTroll is a linear walk: no spell trigger, star, savepoint, enemy or secret. The only rewards are the "
        "two Flipendo vases on the landing (optional).",
        "Retail has no ordering gate on CutScene2/4/5; the VR soft gate troll::PreTrollGate must therefore let a later "
        "step start (fast-forwarding Ron through the skipped ones) so a walked-around step cannot soft-lock CutScene5.",
        "Trigger22 -> MainDoor1 opens Mover18/19 in the event graph; retail Mover18/19 are BumpOpenTimed and ignore "
        "it. The runtime must drop the tags in PreTrollLayout::inert_door_tags (not on the exit path).",
        "Trigger2 (music) is crossed only during the captured CutScene0 walk from the placed Harry1. The Quest "
        "runtime spawns at Harry1 and fires PreTroll's Harry triggers from the captured body (MarkPreTrollTriggers). "
        "Presentation only, not on the exit path.",
        "Trigger0 (AnyProximity, Ron) and Trigger1 (Harry class) toggle the stage-right doors beyond the exit; the "
        "changelevel fires at LoadLevel before the doors matter. The runtime fires Trigger0 for Ron "
        "(TouchPawnProximityTriggers) and Trigger1 at LoadLevel.",
    };
    return p;
}

std::vector<Step> PreTrollSkipRoute() {
    return {
        Touch("cutscene4", "Harry walks around CutScene2's r140 cylinder at the foot of the stairs"),
        Touch("cutscene5", "and around nothing else: the exit still plays"),
    };
}

}  // namespace hpvr::quest::playthrough
