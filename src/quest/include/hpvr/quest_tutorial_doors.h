#pragma once
// Lev_Tut1 story doors: the ten Movers of map 0.
//
// Retail actors (all Engine.Mover, InitialState TriggerToggle unless noted):
//   D1stA     Mover31/59   closed at key 0; Trigger14 (once) opens both leaves. It is the one
//                          TT_PawnProximity trigger here: the first-years running into the hall
//                          in the opening (KidPath patrols end inside its radius) or Ron open it.
//   DADA1     Mover58      closed at key 0; CutScene1 opens it, CutScene59 shuts it behind Harry.
//   enterFlip Mover36      closed at key 0; CutScene60 opens it for the walk to Lev_Tut1b.
//   climbexit Mover19/42   authored with WorldRaytraceKey 1: OPEN at key 0, shut at key 1.
//   jumpexit  Mover47/48   the same. Trigger19 / Trigger20 (once) shut them behind Harry.
//   Mover40/41             no tag, no keys: static wood geometry.
// Phase 0 is key 0 and phase 1 is key 1 for all of them.
#include <array>
#include <cmath>
#include <optional>
#include <string_view>

namespace hpvr::quest::tutorial_doors {
enum class Door { great_hall, defence_class, flipendo_exit, climb_exit, jump_exit };

// Folded Mover tags.
constexpr std::optional<Door> DoorForTag(std::string_view tag) {
    if (tag == "d1sta") return Door::great_hall;
    if (tag == "dada1") return Door::defence_class;
    if (tag == "enterflip") return Door::flipendo_exit;
    if (tag == "climbexit") return Door::climb_exit;
    if (tag == "jumpexit") return Door::jump_exit;
    return std::nullopt;
}
// The key at which the leaf stands in its frame and blocks the way.
constexpr float ClosedPhase(Door door) {
    return door == Door::climb_exit || door == Door::jump_exit ? 1.0F : 0.0F;
}
constexpr bool Blocks(Door door, float phase) {
    return ClosedPhase(door) > .5F ? phase > .5F : phase < .5F;
}
// Folded object names of the touch Triggers (bTriggerOnceOnly) that move a door.
constexpr std::optional<Door> DoorForTrigger(std::string_view object) {
    if (object == "trigger14") return Door::great_hall;
    if (object == "trigger19") return Door::climb_exit;
    if (object == "trigger20") return Door::jump_exit;
    return std::nullopt;
}
// TriggerType TT_PawnProximity: any pawn fires it. Trigger19/20 keep the class default
// TT_PlayerProximity, so nobody shuts an exit but Harry.
constexpr bool PawnsTouch(Door door) { return door == Door::great_hall; }
// Where a scripted `Trigger <tag>` leaves the door. The retail toggle runs once
// per scene, so a replayed or skipped scene must not flip it a second time.
constexpr bool OpensToKeyOne(Door door, std::string_view scene) {
    return door == Door::defence_class ? scene != "cutscene59" : true;
}
// Side of the doorway the route leads to, as an Unreal axis: Harry (pivot-relative
// Unreal position) has passed the door when this is positive.
constexpr float RouteSide(Door door, const std::array<float, 3>& from_pivot) {
    switch (door) {
    case Door::great_hall: case Door::climb_exit: return from_pivot[0];
    case Door::defence_class: case Door::flipendo_exit: return -from_pivot[0];
    case Door::jump_exit: return -from_pivot[1];
    }
    return 0.0F;
}
// The port holds the story until the Weasleys have been paid 25 beans (retail
// lets Harry go on without the card), so an exit may only shut behind him while
// the beans he holds and those ahead of the door still make up the price.
constexpr bool MayShut(bool card_awarded, unsigned held, unsigned ahead) {
    return card_awarded || held + ahead >= 25U;
}
// Phase after a restore. `passed` = Harry stands on the route side. A door never
// shuts between Harry and the rest of the route.
constexpr float RestoredPhase(Door door, unsigned stage, bool passed, bool may_shut) {
    switch (door) {
    // Once the opening (CutScene4, stage 1) is over the first-years have opened it for good.
    case Door::great_hall: return passed || stage >= 1 ? 1.0F : 0.0F;
    // CutScene1 (stage 16) opens it; CutScene59 (stage 19) shuts it behind Harry.
    case Door::defence_class: return stage >= 16 && !(stage >= 20 && passed) ? 1.0F : 0.0F;
    case Door::flipendo_exit: return 0.0F;
    case Door::climb_exit: return passed && stage >= 10 && may_shut ? 1.0F : 0.0F;
    case Door::jump_exit: return passed && stage >= 12 && may_shut ? 1.0F : 0.0F;
    }
    return 0.0F;
}
}  // namespace hpvr::quest::tutorial_doors
