// Playthrough plug-in for campaign map 11, Lev2_Fire2 "Forest Edge": the walk
// from the grounds along the forest edge to Hagrid's hut, exit CutScene0
// `changelevel Lev2_fire1.unr`.
//
// Sources: owned-data dump (hpvr_quest_playthrough_sim --dump 11) and the map controller
// descriptor (quest_fire2.h: fire2::AuditCensus, fire2::TargetSpellFor).
#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {
namespace {
Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
}  // namespace

// The interior box at (-5150..-5620, -8770..-9240) has no teleport into it and
// no door from the hut grounds: its scenes need a key nothing ever produces.
const char* const kFire2InteriorKey = "unreachable:hagrid_hut_interior";

MapPlugin Lev2Fire2Plugin() {
    MapPlugin p;
    p.map_id = 11;
    p.name = "Lev2_Fire2 forest edge";
    p.route = {
        Touch("cutscene5", "opening fade-in at the PlayerStart (Fadein 1.0)"),
        Touch("trigger0", "first slope: MU1 starts JS_Fireseeds_no_loop_v2_mx"),
        Touch("trigger3", "first ridge, spiky bushes and tentacula: MU4 JS_GreenCauldron_24"),
        Touch("trigger8", "gnome-hill basin: Gnomehill dispatcher (its Gnome1-4 outputs have no receivers)"),
        Cast("snail6", "spellflip", "Flipendo the first gcount1 snail in the basin (HandleFlipSpell -> Event once)"),
        Cast("snail4", "spellflip", "second gcount1 snail"),
        Cast("snail5", "spellflip",
             "third gcount1 snail: Counter0 -> griseDis -> CutScene4 reveal (blacklightcut) and Mover10 groundrise +1 s"),
        Touch("trigger5", "over the risen ground out of the basin: MU5 Fireseeds music"),
        Touch("trigger10", "hut gate: FirstGate swings Mover8"),
        Touch("cutscene0", "Hagrid's hut: CutScene0 ChangeLevel Lev2_fire1"),
    };
    // The basin exit is the ground Mover10 raises (BasePos (-2432,456,-96), +96 UU);
    // CutScene4's camera looks at target2 (CutMark6, (-2376,403)) right next to it.
    // Everything west of it (MU5, the hut gate and the exit scene) is behind it.
    for (const auto* target : {"trigger5", "trigger10", "trigger11", "cutscene0"}) p.gates[target] = {"mover:mover10"};
    for (const auto* target : {"cutscene1", "cutscene2", "cutscene3"}) p.gates[target] = {kFire2InteriorKey};
    p.notes = {
        "Lev2_Fire2: the only graph-gated step is the snail counter: Snail4/5/6 (Event gcount1, bOnlySendTriggerOnce) -> "
        "Counter0 (NumToCount 3) -> Dispatcher1 griseDis -> blacklightcut (CutScene4, 4 s reveal) and groundrise (Mover10, +1 s).",
        "Gate: the basin exit is Mover10's risen ground. Inferred from the reveal camera (CutMark6 next to Mover10) and the "
        "MU5 trigger just past it; BSP is not simulated.",
        "Gate: the interior Hagrid scenes CutScene1/2/3 (CutScene1 also carries ChangeLevel Lev2_Fire1) are unreachable "
        "leftovers: nothing teleports Harry into the interior box. The real Hagrid request plays in Lev2_fire1.",
        "Optional content, not on the exit path: spellTrigger1 big log (Mover2 -> biglog), spellTrigger0 / spellTrigger2 log "
        "bridges (Mover7 -> DoxF wakes Doxie0/1/4; Mover64), rolllog1/rolllog5, cave doxie triggers 7/9, savepoints, 10 chests "
        "(WCWright in WoodChest3, WCHerpo in bronzechest0), 16 spiky bushes and 10 tentacula (Incendio), FireCrab0.",
        "Hazards (spiky bush volleys, tentacula, doxies, fire crab, pain and kill zones) are runtime controllers "
        "(quest_fire2_scene.inl) and are not simulated; the route assumes Harry survives them.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
