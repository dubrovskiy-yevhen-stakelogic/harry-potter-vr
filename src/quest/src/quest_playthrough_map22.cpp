// Playthrough plug-in for campaign map 22, Lev4_Sneak ("Sneak Up To The
// Tower": invisibility cloak, Filch, Norbert hand-off).
//
// Source: the owned graph dump (hpvr_quest_playthrough_sim --dump 22).
//
// Retail critical path: CutScene2 (bLevelLoadStarts) walks Harry in and wakes
// Filch0; the room 1 padlock (Alohomora) opens room1_door and lures Filch0 to
// it; Trigger2 plays the bookcase scene that sends Filch0 away. Room 2: the
// padlocked room2door1, then both Flipendo plates (RoundRobin0: CutScene4
// opens room2bar, CutScene5 opens room2door2). Room 3: padlocked room3door1,
// the side-room padlocks and plates that open the upper doors and finally
// room3bars (CutScene10) into room 4. Room 4: the plates and the three Lumos
// gargoyles raise the LumosPlatforms up to the padlocked room4door4 on the
// bridge level. Tower: the Flipendo plate spellTrigger21 turns the bridge
// (CutScene1), Peeves smashes a vase (CutScene16), and CutScene0 at the lift
// (touch) rides up and triggers CutScene17 freeNorbert, whose Cast0Script[39]
// is `ChangeLevel Lev4_Sneak2`. TriggerGotoStoryBook1 / TriggerChangeLevel1
// are orphans (bCollideActors False, no sender) and are not the exit.
//
// The event graph gates nothing on the way to CutScene0: the gates below
// stand in for the doors, bars and platform climbs the graph cannot see. They are inferred from
// actor coordinates, not BSP-verified. The detection AI (catch -> reload the last save) is not on
// the graph and is assumed evaded: every Filch is either dormant or lured away on this route.
#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {
namespace {
Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
}  // namespace

MapPlugin SneakPlugin() {
    MapPlugin p;
    p.map_id = kLev4SneakMapId;
    p.name = "Lev4_Sneak sneak up to the tower";
    p.route = {
        // CutScene2 (level load) already walked Harry in, opened/closed StartDoor and woke Filch0 (room1_filch).
        Cast("spelltrigger6", "spellaloho", "room 1 padlock: Dispatcher0 breaks PadLock0, then room1_door opens Mover8 and lures Filch0 to SneakBaseStation0"),
        Touch("trigger2", "corridor: CutScene3, the double leaves through the bookcase; room1_door shuts, Filch0 is toggled off"),
        Touch("savepoint0", "savepoint in the room 1 corridor"),
        Cast("spelltrigger11", "spellaloho", "room 2 padlock: Dispatcher3 breaks PadLock1 and opens room2door1 (Mover10)"),
        Touch("trigger1", "inside room 2: room2_filch wakes Filch1"),
        Touch("trigger3", "room2door1 shuts behind Harry"),
        Cast("spelltrigger0", "spellflip", "room2plate1: Mover4 -> Dispatcher2 lures Filch1 to station 3; RoundRobin0 plays CutScene4 (room2bar)"),
        Cast("spelltrigger1", "spellflip", "room2plate2: Mover23 -> Dispatcher1 lures Filch1 to station 1; RoundRobin0 plays CutScene5 (room2door2)"),
        Touch("trigger4", "past room2door2: CutScene6 shuts it, the double leaves, Filch1 is toggled off"),
        Touch("savepoint1", "savepoint before room 3"),
        Cast("spelltrigger10", "spellaloho", "room 3 padlock: Dispatcher5 breaks PadLock2 and opens room3door1 (Mover12)"),
        Touch("trigger0", "inside room 3: room3_filch wakes Filch2"),
        Touch("trigger7", "Dispatcher10 shuts room3door1 and switches Trigger7/Trigger11 off (OtherTriggerTurnsOff)"),
        Cast("spelltrigger8", "spellaloho", "west padlock: PadLock4, room3door2 (Mover17) opens and lures Filch2 to station 2"),
        Cast("spelltrigger13", "spellflip", "west side room plate room3plate4: CutScene7 opens room3door5 (upper floor)"),
        Cast("spelltrigger9", "spellaloho", "east padlock: PadLock5, room3door3 (Mover13) opens and lures Filch2 to station 5"),
        Cast("spelltrigger2", "spellflip", "east side room plate room3plate3: CutScene8 opens room3door6 (upper floor)"),
        Cast("spelltrigger4", "spellflip", "upper plate room3plate1: CutScene9 opens the room3door4 bars (Mover29 lures Filch2 to station 4)"),
        Cast("spelltrigger12", "spellflip", "the bookcase tips over (Mover15) and lures Filch2 to station 6"),
        Cast("spelltrigger3", "spellflip", "upper plate room3plate2: CutScene10 raises room3bars (Mover42) into room 4 and lures Filch2 to station 7"),
        Cast("spelltrigger14", "spellflip", "room 4 plate room4plate1: CutScene11 opens room3door8 (the gargoyle alcove)"),
        Cast("spelltrigger7", "spelllumas", "Lumos on gargoyle1 (room3garg): AttachMover0/1/2 raise LumosPlatform1-3, CutScene12"),
        Cast("spelltrigger19", "spellflip", "room4plate3: Mover3 opens room4door3 (Mover32)"),
        Cast("spelltrigger15", "spellflip", "room4plate2: CutScene13 opens room4door2, shuts room3bars, the double leaves, Filch2 is toggled off"),
        Cast("goldchest0", "spellaloho", "room 4 gold chest: 1 bean and the Hufflepuff card"),
        Cast("spelltrigger18", "spelllumas", "Lumos on gargoyle0 (room4garg1): AttachMover4/5/6/8 raise LumosPlatform4-8, CutScene14"),
        Cast("spelltrigger16", "spelllumas", "Lumos on gargoyle4 (room4garg2) from the platforms: CutScene15 raises AttachMover9"),
        Cast("spelltrigger20", "spellaloho", "bridge-level padlock: Dispatcher4 breaks PadLock3 and opens room4door4 (Mover39)"),
        Touch("trigger6", "room4door4 shuts behind Harry"),
        Touch("savepoint2", "savepoint on the bridge level"),
        Cast("spelltrigger5", "spellaloho", "the aspen painting secret: Mover14/Mover21 slide (Dispatcher8 OutEvents have no receivers)"),
        Cast("bronzechest0", "spellaloho", "bronze chest behind the painting"),
        Touch("trigger9", "tower floor: tower_filch wakes Filch3"),
        Touch("trigger8", "tower_r1garg1: AttachMover10-15, ParticleTrigger0 and Mover35 (nomoreLumosBA moves away)"),
        Cast("spelltrigger21", "spellflip", "tower plate tower_r1plate1: Mover46 -> CutScene1 turns the bridge, Peeves starts, Filch3 RIP, Filch7 on"),
        Touch("trigger10", "on the bridge: CutScene16, Peeves smashes FlipendoVaseMing0; Filch7 toggled twice (staged lure)"),
        Touch("cutscene0", "the lift: Filch7 off, Trigger updatower lifts Mover22, Trigger freeNorbert -> CutScene17 ChangeLevel Lev4_Sneak2"),
    };
    const auto gate = [&](std::initializer_list<const char*> targets, const char* key) {
        for (const auto* t : targets) p.gates[t].push_back(key);
    };
    // Zones, west to east and up (from the actor coordinates).
    // Room 1 corridor (y < -800): through room1_door.
    gate({"trigger2", "savepoint0", "spelltrigger11"}, "mover:mover8");
    // Room 2 (x 1200..2240): through the padlocked room2door1.
    gate({"trigger1", "trigger3", "spelltrigger0", "spelltrigger1"}, "mover:mover10");
    // Past room 2 (x > 2240): both RoundRobin scenes, the bars and room2door2.
    for (const auto* key : {"mover:mover5", "mover:mover11"})
        gate({"trigger4", "savepoint1", "spelltrigger10"}, key);
    // Room 3 lower floor: through the padlocked room3door1.
    gate({"trigger0", "trigger7", "trigger11", "spelltrigger8", "spelltrigger9", "spelltrigger12"}, "mover:mover12");
    // Side rooms behind the room 3 padlocks.
    gate({"spelltrigger13"}, "mover:mover17");
    gate({"spelltrigger2"}, "mover:mover13");
    // Room 3 upper floor (z 448..512): through room3door5 or room3door6.
    gate({"spelltrigger4", "spelltrigger3"}, "mover:mover26|mover:mover18");
    // Room 4 (y > -1424): through room3bars.
    gate({"spelltrigger14", "spelltrigger19"}, "mover:mover42");
    // The room 3 gargoyle alcove (y < -2560): through room3door8.
    gate({"spelltrigger7"}, "mover:mover19");
    // Room 4 north part: through room4door3.
    gate({"spelltrigger15", "spelltrigger18", "goldchest0"}, "mover:mover32");
    // The room4garg2 ledge (z 709): the room3garg and room4garg1 platforms.
    for (const auto* key : {"mover:attachmover2", "mover:attachmover5"}) gate({"spelltrigger16"}, key);
    // The bridge-level padlock (z 728): the AttachMover9 platform (CutScene15).
    gate({"spelltrigger20"}, "mover:attachmover9");
    // Bridge level and tower floor (z 672..1205): through room4door4.
    gate({"trigger6", "savepoint2", "spelltrigger5", "trigger9", "trigger8", "spelltrigger21"}, "mover:mover39");
    gate({"bronzechest0"}, "mover:mover14");
    // Across the gap (y > 1150): the turned bridge (CutScene1 tower_r1bridge).
    gate({"trigger10", "cutscene0", "flipendovaseming1", "flipendovaseming3"}, "mover:mover7");
    p.notes = {
        "Lev4_Sneak: CutScene0 is touchable from load in the event graph; the gates encode the doors, bars, the room 3 "
        "upper floor, the Lumos platform climb and the turned bridge from the actor coordinates. BSP is not simulated.",
        "Sneak AI (sneak::World) is not part of the graph. The route assumes Harry is never caught (a catch reloads the "
        "last savepoint); the owned test drives sneak::Session from the graph's actor_trigger effects in parallel.",
        "Vase lures are dead in retail: FlipendoVaseMing never fires its Event.",
        "TriggerGotoStoryBook1 (book 15) and TriggerChangeLevel1 (lev4_Sneak2.unr) have no sender; the live exit is "
        "CutScene17 `ChangeLevel Lev4_Sneak2`.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
