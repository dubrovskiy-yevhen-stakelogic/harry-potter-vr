// Built-in playthrough plug-ins: the retail critical path of maps 0-6 and the
// runtime hints the explorer needs on the referee maps 7-13. Object names are
// folded census names; "#<ref>" addresses an actor by export reference.
//
// Sources: owned-data dumps (hpvr_quest_playthrough_sim --dump <id>), the
// Lev_Tut3 owned route in tests/quest_charms_scene_tests.cpp, the HPVR
// runtime (broom scenes, Malfoy/Peeves completions), and the retail maps.
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_playthrough_controllers.h"
#include "hpvr/quest_playthrough_dungeonb.h"
#include "hpvr/quest_playthrough_fluffy.h"
#include "hpvr/quest_playthrough_lev3_quid2.h"
#include "hpvr/quest_playthrough_lev5_final.h"
#include "hpvr/quest_playthrough_lev5_flykeys.h"
#include "hpvr/quest_playthrough_snapes_office.h"
#include "hpvr/quest_playthrough_map19.h"
#include "hpvr/quest_playthrough_lev3_intro.h"
#include "hpvr/quest_playthrough_proofs.h"
#include "hpvr/quest_playthrough_quid1.h"
#include "hpvr/quest_playthrough_remchase.h"

namespace hpvr::quest::playthrough {
namespace {
Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Done(std::string target, std::string why) { return {StepKind::signal, std::move(target), {}, 0, std::move(why)}; }
Step Broadcast(std::string tag, std::string why) { return {StepKind::dispatch, std::move(tag), {}, 0, std::move(why)}; }
// A TT_ClassProximity plate: the carried class (levitated WingardiumBlock, pushed boulder) enters it.
Step Place(std::string target, std::string spell, std::string why) {
    return {StepKind::place, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Star(std::string target, std::string why) { return {StepKind::collect_star, std::move(target), {}, 0, std::move(why)}; }

MapPlugin Make(unsigned id, std::string name) {
    MapPlugin p;
    p.map_id = id;
    p.name = std::move(name);
    return p;
}

MapPlugin Introduction() {
    auto p = Make(0, "Lev_Tut1 introduction");
    p.route = {
        Touch("cutscene51", "Ron meets Harry in the entrance hall"),
        Touch("cutscene52", "Fred and George; Ron leaves"),
        Touch("cutscene54", "the twins explain jumping"),
        Touch("cutscene55", "the twins at the stairs"),
        Touch("cutscene56", "Filch"),
        Touch("cutscene58", "Hermione"),
        Touch("cutscene1", "Malfoy, Crabbe and Goyle; Trigger DADA1 opens the DADA classroom door"),
        Touch("cutscene59", "Quirrell's classroom (Trigger DADA1)"),
        Cast("spelllearntrigger0", "spellflip", "Quirrell's Flipendo drawing lesson (Spell=HPBase.spellFlip)"),
        Done("spelllearntrigger0", "Flipendo lesson passed: Flipendo learned; Event CUTFLIPBEGIN"),
    };
    p.gates = {{"spelllearntrigger0", {"mover:mover58", "scene:cutscene59"}}};
    p.notes = {"Lev_Tut1: the corridor order follows the cutscene story; geometry between the scenes is not simulated.",
               "Gate: the lesson needs the DADA1 classroom door (Mover58) open and Quirrell's scene played."};
    return p;
}

MapPlugin FlipendoChallenge() {
    auto p = Make(1, "Lev_Tut1b Flipendo challenge");
    p.route = {
        Cast("spelltrigger9", "spellflip", "first switch: Dispatcher155 opens FlipOpen1"),
        Cast("spelltrigger1", "spellflip", "left door switch (ChlngFlipDoors1-1)"),
        Cast("spelltrigger2", "spellflip", "right door switch; Counter2 opens PortCull2"),
        Cast("spelltrigger0", "spellflip", "bridge switch (FlipBridge1Dis)"),
        Cast("gridmover0", "spellflip", "push the grid block"),
        Cast("spelltrigger6", "spellflip", "Dispatch55 raises PortCull4"),
        // Trigger2 (also GnomeLaunch) is serialized bCollideActors=False, so
        // the engine never touches it; Trigger29 is the gnome-room volume.
        Touch("trigger29", "gnome room: GnomeLaunch wakes the three gnomes"),
        Done("tut1gnome0", "gnome stunned with Flipendo"),
        Done("tut1gnome1", "gnome stunned with Flipendo"),
        Done("tut1gnome2", "gnome stunned with Flipendo; CounterGnome opens ExitFlip"),
        Star({}, "collect every challenge star"),
        Touch("starstrigger0", "Quirrell grades the stars (AllStars at 8)"),
    };
    // The StarsTrigger and its three result scenes sit past the ExitFlip doors.
    for (const auto* name : {"starstrigger0", "cutscene53", "cutscene4", "cutscene7"}) p.gates[name] = {"mover:mover62"};
    p.notes = {"Gate: StarsTrigger0 and the touchable result scenes (CutScene53/4/7) are behind the ExitFlip doors (Mover62), "
               "opened when CounterGnome counts the three gnomes (name-derived, not BSP-verified)."};
    return p;
}

MapPlugin BroomTraining() {
    auto p = Make(2, "Lev_Tut2 broom lesson");
    p.route = {
        Broadcast("intro", "BroomPracticeReferee starts the lesson (HPVR StartBroomScene intro)"),
        Broadcast("pass", "hoop run passed (referee grade scene)"),
        Broadcast("exit", "lesson complete: referee starts the Exit scene (StartBroomScene exit)"),
    };
    p.runtime_events = {"intro", "exit"};
    p.gates = {{"pass", {"scene:cutscene10"}}, {"exit", {"scene:cutscene10"}}};
    // Each referee broadcast is accepted only when broom::Session,
    // flown from the owned hoops with Tut2.u's BroomPracticeReferee defaults,
    // makes the referee send it (intro at load, pass from the MinHoopsToPass
    // pilot, exit after the passing grade scene).
    for (const auto* tag : {"intro", "pass", "exit"})
        p.rooted_runtime_proofs[tag] = [](const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& root,
                                          std::string_view sent, std::string& detail) {
            return ControllerSent(PlayBroomLesson(census, root), sent, detail);
        };
    p.notes = {"Lev_Tut2 has no player-driven graph: the broom runtime (referee) starts every scene by tag. Grades and the exit need the intro scene played.",
               "Runtime proofs: broom::Session on the owned hoops (first path, 0.18 m assist, AirSpeedBoost autopilot through each hoop "
               "centre, BSP not simulated). The pilot stops after MinHoopsToPass hoops, so the referee grades `pass`."};
    return p;
}

MapPlugin CharmsTraining() {
    auto p = Make(3, "Lev_Tut3 charms class");
    // Mirrors TestOwnedRoute in tests/quest_charms_scene_tests.cpp.
    p.route = {
        Touch("#1986", "Hermione's introduction (alohomorastart)"),
        Done("#1200", "Alohomora lesson passed (Spell=HPBase.spellAloho): Alohomora learned"),
        Cast("#1844", "spellaloho", "first lesson door"),
        Cast("#1902", "spellaloho", "second corridor door"),
        Cast("#1810", "spellaloho", "third corridor door; students enter Charms"),
        Touch("#2917", "Flitwick's introduction (charmsstart)"),
        Done("#3237", "Wingardium lesson passed (Spell=HPBase.SPELLLEV): Wingardium learned"),
        Place("#1530", "spelllev", "levitate the tutorial block onto the plate; pedestal and exit door move"),
        Place("#1543", "spelllev", "levitate a block onto the first puzzle plate"),
        Place("#1528", "spelllev", "levitate a block onto the second puzzle plate"),
        Place("#1541", "spelllev", "levitate a block onto the WingOut plate"),
        Star({}, "collect the six stars"),
        Touch("#2019", "StarsTrigger: Flitwick grades the stars"),
        Touch("#1813", "final door broadcasts ExitWing"),
    };
    p.gates = {{"spelltrigger9", {"scene:cutscene60"}},
               {"spelltrigger10", {"scene:cutscene60"}},
               {"cutscene61", {"scene:cutscene6"}},
               {"trigger1", {"scene:cutscene63"}},
               {"trigger11", {"mover:mover29"}},
               {"trigger9", {"mover:mover25"}},
               {"starstrigger0", {"scene:cutscene63", "mover:mover45"}},
               {"trigger17", {"scene:cutscene55|scene:cutscene9|scene:cutscene10"}}};
    p.notes = {"Route = the owned Lev_Tut3 route asserted by quest_charms_scene_tests (TestOwnedRoute).",
               "Gates follow that test's order: the second and third corridor doors after the first door's corridor scene (CutScene60); Flitwick's room after the students enter (CutScene6); the plates after the "
               "classroom-exit scene; the second plate behind DoorBarTwo (Mover29), WingOut behind DoorBarOne (Mover25); "
               "StarsTrigger0 after the WingOut pad (Mover45); the ExitWing trigger after one of Flitwick's star results. "
               "The placement behind those doors is inferred from the test order, not BSP-verified."};
    return p;
}

MapPlugin HogwartsReturn() {
    auto p = Make(4, "Lev_Tut3b return to Hogwarts");
    p.route = {
        Touch("trigger2", "Peeves arena: PeevesDispatcher seals the doors and starts Peeves"),
        Done("tut3peeves2", "Peeves knocked out with Flipendo (Event PeevesDies)"),
        Touch("cutscene50", "Malfoy blocks the hall; Trigger StartBossEncounter"),
        Broadcast("malfoymus", "Malfoy duel: TriggerToSendOnFirstThrow"),
        Broadcast("csdracolose", "Malfoy duel won: TrigEventWhenDefeated"),
        Touch("trigger4", "GOutside: the front door opens"),
        Touch("cutscene8", "Exitlevelcut at the main entrance"),
    };
    p.gates = {{"cutscene50", {"mover:mover17@2"}}, {"malfoymus", {"actor:bossrailmove0"}},
               {"csdracolose", {"actor:bossrailmove0"}}, {"trigger4", {"scene:cutscene52"}}, {"cutscene8", {"mover:mover4"}}};
    p.notes = {"Gates: past Peeves only after PDoor1 reopens (Mover17 triggered a second time by PeevesDies); the front door trigger after Malfoy's lose scene; "
               "the exit scene behind the front door (Mover4). The Malfoy duel itself is runtime (malfoy::Advance) and is "
               "represented by its two authored broadcasts, which need BossRailMove0 started by CutScene50 (StartBossEncounter).",
               "Runtime proofs: malfoy::State and cracker:: run the duel from the owned BossRailMove (rails, speeds, iNumHitsToBeat); "
               "Harry dodges each throw, picks the cracker up and throws it back. Flat floor, 1 s animation lengths."};
    // Both duel broadcasts come from the duel controller itself.
    for (const auto* tag : {"malfoymus", "csdracolose"})
        p.runtime_proofs[tag] = [](const wand::Hp1ActorVisualCensus& census, std::string_view sent, std::string& detail) {
            return ControllerSent(PlayMalfoyDuel(census), sent, detail);
        };
    return p;
}

MapPlugin HogwartsGrounds() {
    auto p = Make(5, "Lev2_HogFront grounds");
    p.route = {
        Touch("cutscene0", "Hagrid starts patrolling"),
        Place("trigger1", "spelllev", "levitate the Wingardium block onto the fountain plate (ClassProximity WingardiumBlock): FountDis"),
        Touch("trigger3", "green schoolhouse doors (GreenDoor -> GreenFront)"),
        Touch("cutscene6", "Schoolhouse Front exit scene"),
    };
    p.gates = {{"trigger3", {"mover:mover9"}}, {"cutscene6", {"mover:mover41"}}};
    p.notes = {"Trigger3 opens Mover41/Mover6 and CutScene6 sits behind them; the garden gate (Mover9) "
               "opens from the fountain Wingardium puzzle (gate on Trigger3 is name-derived, not BSP-verified)."};
    return p;
}

MapPlugin HerbologyClass() {
    auto p = Make(6, "Lev2_Inc_A herbology");
    p.route = {
        Done("spelllearntrigger1", "Sprout's Incendio drawing lesson passed (Spell=HPBase.spellIncendio): Incendio learned; Event EndCut"),
        Cast("spelltrigger11", "spellflip", "greenhouse 1 switch: GreenHouseFlip1 opens the glass doors, Mover30 wakes GnomeAA"),
        Done("tut1gnome0", "gnome stunned"),
        Done("tut1gnome1", "gnome stunned"),
        Done("tut1gnome2", "gnome stunned; Counter3 opens GreenhouseR2Door"),
        Touch("cutscene4", "greenhouse 2: Sprout explains the Venomous Tentacula"),
        Star("star1", "greenhouse 2 star"),
        Cast("spelltrigger0", "spellincendio", "burn the tentacula: GreenhouseVT1hit opens Mover31/Mover18"),
        Cast("spelltrigger1", "spellflip", "fountain room shelf switch 1"),
        Cast("spelltrigger10", "spellflip", "shelf switch 2"),
        Cast("spelltrigger8", "spellflip", "shelf switch 3"),
        Cast("spelltrigger9", "spellflip", "shelf switch 4; SecretCounter -> TreeDisp"),
        Star("star2", "basement star"),
        Cast("spelltrigger4", "spellaloho", "LessonDoor: AlohomoraDispatch1 -> PLock1"),
        Done("padlock0", "padlock opens (Event DoubleDoors)"),
        Touch("cutscene6", "Doxy scene in the Devil's Snare room"),
        Broadcast("vinesdown", "all five Devil's Snares burned: DevilsSnareEncounter0.TrigEventWhenDefeated"),
        Star("star0", "star on TreeBranchTwo"),
        Cast("spelltrigger6", "spellaloho", "Doxy corridor door (cvdis)"),
        Touch("trigger9", "GreenhouseR5Door"),
        Touch("trigger1", "TreeElevatorActive"),
        Cast("spelltrigger17", "spellflip", "TreeElevatorFlip: Trelevator"),
        Touch("trigger10", "GreenhouseR6Door"),
        Star("star5", "upper level star"),
        Touch("trigger22", "GnomeCC wakes four gnomes"),
        Done("tut1gnome5", "gnome stunned"),
        Done("tut1gnome6", "gnome stunned"),
        Done("tut1gnome7", "gnome stunned"),
        Done("tut1gnome8", "gnome stunned; CVcounter opens CVdoor2"),
        Cast("spelltrigger19", "spellaloho", "AlohomoraDispatch2: ALD2 doors"),
        Star("star9", "final room star"),
        Cast("spelltrigger3", "spellflip", "StartRound: carousels and OpenFinalDoors"),
        Touch("cutscene2", "exit scene: ChangeLevel Lev2_Inc_B"),
    };
    const auto gate = [&](std::initializer_list<const char*> targets, const char* key) {
        for (const auto* t : targets) p.gates[t].push_back(key);
    };
    gate({"spelltrigger11"}, "scene:cutscene1");
    gate({"cutscene4", "spelltrigger0", "star1", "ironchest0", "ironchest1", "woodchest0", "woodchest1"}, "mover:mover36");
    gate({"spelltrigger1", "spelltrigger10", "spelltrigger8", "spelltrigger9", "spelltrigger4", "spelltrigger12",
          "spelltrigger2", "spelltrigger5", "spelltrigger7", "spelltrigger18"}, "mover:mover31");
    gate({"trigger7", "star2"}, "mover:mover51");
    gate({"cutscene6", "spelltrigger6", "trigger3", "trigger11"}, "mover:mover4");
    gate({"star0"}, "mover:mover58");
    gate({"vinesdown"}, "scene:cutscene6");
    gate({"trigger9"}, "mover:mover74");
    gate({"trigger1", "spelltrigger17"}, "mover:mover23");
    gate({"spelltrigger17"}, "mover:mover45");
    gate({"trigger10", "star5"}, "mover:loopmover0");
    gate({"trigger22"}, "mover:mover25");
    gate({"spelltrigger19"}, "mover:mover60");
    gate({"spelltrigger3", "star9", "trigger5", "trigger0", "trigger16"}, "mover:mover41");
    gate({"cutscene2"}, "mover:mover53");
    p.notes = {"Gates follow the room order: each room is "
               "entered through the door the previous room opens.",
               "The Devil's Snare fight is runtime (quest_creatures.h); its authored result is the VinesDown broadcast, allowed once the Doxy scene (CutScene6) has played in that room.",
               "Runtime proof: the map-6 creature_sys::CreatureDirector burns the owned plants with one Incendio a second until "
               "DevilsSnareEncounter0 relays TrigEventWhenDefeated (default clip lengths, line of sight not traced)."};
    p.runtime_proofs["vinesdown"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view sent, std::string& detail) {
        return ControllerSent(PlayDevilsSnare(census), sent, detail);
    };
    return p;
}

// Maps 7-13: explorer plug-ins. They tell the explorer which broadcasts belong to non-graph
// runtime systems.
MapPlugin Explorer(unsigned id, std::string name, std::vector<std::string> events, std::string note) {
    auto p = Make(id, std::move(name));
    p.auto_signal_actors = true;
    p.runtime_events = std::move(events);
    p.notes = {std::move(note)};
    return p;
}
// A plate whose carrier the map controller moves (a named block, the Baron).
Step PlaceWith(std::string target, std::string spell, std::string carrier, std::string why) {
    Step step{StepKind::place, std::move(target), std::move(spell), 0, std::move(why)};
    step.carrier = std::move(carrier);
    return step;
}

// Map 17 Lev3_Dungeon: the retail critical path, driven through the map controller (dungeon::Runtime): Moly and bark pickups, the
// 3blockroom and Wingardium plates and the Baron door are the controller's, everything else the graph's.
MapPlugin PotionsDungeon() {
    auto p = Make(kLev3DungeonMapId, "Lev3_Dungeon potions lesson");
    p.gameplay = DungeonController();
    p.route = {
        Touch("cutscene2", "Snape's lesson: -5 points (RemoveHousePoints), errand assigned, Snape patrols (TriggerSetBaseCharOnPatrolPath)"),
        Touch("cutscene3", "Dittany teaser across the chasm"),
        Touch("cutscene1", "bridge collapses (Dungbridge1); Harry is teleported to CutMark9 in the lower dungeon"),
        Touch("savepoint0", "3blockroom save point"),
        PlaceWith("trigger9", "spellflip", "gridmover14", "Flipendo GridMover14 (GridMover2, Event Bob) through the Bob pit trigger"),
        PlaceWith("trigger11", "spellflip", "gridmover15", "Flipendo GridMover15 (Event Judy) through the Judy pit trigger: Doubletall counts 2, Releaseblock"),
        Cast("spelltrigger11", "spellflip", "Moly room switch: PlatformSwitch1 -> Platform1 lifts Mover25"),
        Touch("cutscene9", "Harry identifies the Moly"),
        Touch("molly0", "pick up the Moly: bHasMoly, destroy fires GotMolly -> Mover2"),
        Touch("savepoint1", "DungeonJump1 save point"),
        Cast("spelltrigger8", "spellflip", "Dungjump1: LoopMover3/4 start (lift to the upper level)"),
        Cast("spelltrigger12", "spellflip", "fred -> Mover6 -> Myrna lift Mover34"),
        Cast("spelltrigger13", "spellflip", "Jeff -> Mover7 -> Hector door Mover41"),
        Cast("spelltrigger16", "spellaloho", "Huey padlock door Mover49 (card room)"),
        Cast("spelltrigger15", "spellflip", "Mugwump -> Mover8 -> Edna door Mover45"),
        Cast("spelltrigger14", "spellflip", "Lois -> Mover5 -> Hugo door Mover46"),
        Cast("spelltrigger7", "spellaloho", "jumpAloho1 padlock door Mover39"),
        Touch("savepoint2", "upper-level save point"),
        Star("star3", "DungeonJump1 star"),
        Cast("spelltrigger9", "spellflip", "Dungjump2: LoopMover6"),
        Cast("spelltrigger0", "spellflip", "Dungjump3: LoopMover7"),
        Cast("spelltrigger5", "spellaloho", "jumpAloho2 padlock door Mover50"),
        Cast("spelltrigger4", "spellflip", "Dungjump4: LoopMover8"),
        Cast("spelltrigger6", "spellaloho", "jumpAloho3 padlock door Mover51 to the Baron corridor"),
        Touch("savepoint3", "corridor save point"),
        Star("star2", "Baron hall entry star"),
        Touch("trigger24", "CVdoor1 opens the gnome-room door Mover27"),
        Touch("trigger0", "WindDispatcher: CutScene0, the Baron patrols, wind and lights"),
        PlaceWith("trigger5", {}, "bloodybaron0", "the Baron's patrol opens Mover21 (Alamo, TriggerControl); it closes behind him"),
        Touch("trigger10", "gnome room: CVdoor1dis shuts Mover27 and wakes six gnomes (GnomeA)"),
        Done("tut1gnome0", "gnome stunned with Flipendo (Event hole)"),
        Done("tut1gnome1", "gnome stunned"),
        Done("tut1gnome2", "gnome stunned"),
        Done("tut1gnome3", "gnome stunned"),
        Done("tut1gnome4", "gnome stunned"),
        Done("tut1gnome5", "gnome stunned: Counter1 counts 6, KN2 opens Mover29/30/52 and plays CutScene8"),
        Cast("spelltrigger22", "spellflip", "dragon statue spins (GGdis1)"),
        Step{StepKind::wait, {}, {}, 5, "ReTriggerDelay 4 on GGtrig"},
        Cast("spelltrigger22", "spellflip", "dragon statue spins back and spawns 8 beans (GGdis3 disables GGtrig)"),
        Touch("cutscene7", "Harry identifies the Wiggentree bark"),
        Touch("wiggentreebark0", "pick up the bark: bHasBark, destroy fires GotWiggentreeBark -> Mover13"),
        PlaceWith("trigger16", "spelllev", "wingardiumblock0", "levitate block0 onto the wingcage2 plate: cage Mover14 frees block1"),
        PlaceWith("trigger14", "spelllev", "wingardiumblock1", "levitate block1 onto the wingcage1 plate: cage Mover28 lifts off the exit plate"),
        PlaceWith("trigger17", "spelllev", "wingardiumblock0", "move block0 onto the wingexit plate: Mover53 opens (cage Mover14 drops again)"),
        Touch("cutscene5", "exit scene: ChangeLevel Lev3_DungeonB"),
    };
    const auto gate = [&](std::initializer_list<const char*> targets, const char* key) {
        for (const auto* t : targets) p.gates[t].push_back(key);
    };
    // The bridge collapses on the errand: the authored flow puts the lesson first (CutScene2, then the bridge).
    gate({"cutscene1"}, "scene:cutscene2");
    // Lower dungeon: reachable only through the bridge-collapse teleport (CutMark9 is about 3000 uu below the classroom).
    gate({"savepoint0", "trigger9", "trigger11", "spelltrigger11", "cutscene9", "molly0"}, "ctl:landed");
    // The 3blockroom gates (Releaseblock, Mover47 X 1048 / Mover48 X 832) stand between the pit and the Moly room.
    gate({"spelltrigger11", "cutscene9", "molly0"}, "mover:mover48");
    // Moly room: the Mover25 lift (+320 Z) reaches the ledge with the Moly.
    gate({"molly0", "cutscene9"}, "mover:mover25");
    // DungeonJump1 behind the Moly door (Mover2, GotMolly).
    gate({"savepoint1", "spelltrigger8", "spelltrigger12", "spelltrigger13", "spelltrigger14", "spelltrigger15", "spelltrigger16"}, "mover:mover2");
    // Upper level (Z -880) via the Dungjump1 lift LoopMover4 (+512 Z from the Z -1393 switch level).
    gate({"spelltrigger7", "spelltrigger9", "savepoint2", "star3"}, "mover:loopmover4");
    // The upper level runs north (Y -3984 to -2224) through three padlock doors.
    gate({"spelltrigger0", "spelltrigger5", "spelltrigger4"}, "mover:mover39");
    gate({"spelltrigger6"}, "mover:mover50");
    gate({"savepoint3", "star2", "trigger24", "trigger0", "trigger4", "trigger19", "trigger6", "trigger7"}, "mover:mover51");
    // The Baron door needs the Baron patrolling; the gnome room is behind Mover27 (CVdoor1).
    gate({"trigger5"}, "scene:cutscene0");
    gate({"trigger10", "spelltrigger22"}, "mover:mover27");
    // Wiggentree room behind KN2 door Mover52; Wingpuzzle behind the bark door Mover13.
    gate({"cutscene7", "wiggentreebark0"}, "mover:mover52");
    gate({"trigger16", "trigger14", "trigger17"}, "mover:mover13");
    // WingardiumBlock1 starts inside cage Mover14 (wingcage2); the wingexit plate sits inside cage Mover28 (wingcage1).
    gate({"trigger14"}, "mover:mover14");
    gate({"trigger17"}, "mover:mover28");
    // Exit scene behind the exit door Mover53 (wingexit, TriggerControl: it must still be open).
    gate({"cutscene5"}, "mover:mover53");
    p.notes = {
        "Lev3_Dungeon route: the retail play flow. Room order and "
        "every gate come from actor positions (the door between two rooms, the lift to the next level); they are not BSP-verified.",
        "Map controller: dungeon::Runtime runs beside the graph (pickups, the six class-proximity plates, house points, the bridge "
        "relocation, travel). Plates are driven by Runtime::Advance with the carrier on the plate, as the scene hook does.",
        "DungeonJump1: the order of the Z -1384 switch chains (fred/Jeff/Lois/Mugwump/Huey) is not verified; the necessity list shows "
        "which steps the gates make required. The 3blockroom blocks pass one after the other through one pit spot.",
    };
    return p;
}

}  // namespace

PluginRegistry DefaultPlugins() {
    PluginRegistry registry;
    registry.Register(Introduction());
    registry.Register(FlipendoChallenge());
    registry.Register(BroomTraining());
    registry.Register(CharmsTraining());
    registry.Register(HogwartsReturn());
    registry.Register(HogwartsGrounds());
    registry.Register(HerbologyClass());
    registry.Register(IncendioChallengeTwo());  // map 7 (quest_playthrough_inc_b.cpp)
    registry.Register(HogwartsFront2Plugin());  // map 8 (quest_playthrough_map8.cpp)
    registry.Register(RemChasePlugin());  // map 9: quest_playthrough_remchase.cpp
    registry.Register(HogwartsFront3Plugin());  // map 10 (quest_playthrough_map10.cpp)
    registry.Register(Lev2Fire2Plugin());  // map 11 (quest_playthrough_fire2.cpp)
    registry.Register(Lev2Fire1Plugin());  // map 12 (quest_playthrough_fire1.cpp)
    registry.Register(Lev3IntroPlugin());  // map 14 (quest_playthrough_lev3_intro.cpp)
    registry.Register(Lev3LumosPlugin());  // map 15 (quest_playthrough_lev3_lumos.cpp)
    registry.Register(PreDungeonPlugin());  // map 16 (quest_playthrough_map16.cpp)
    registry.Register(PotionsDungeon());  // map 17 (routes + quest_playthrough_dungeon.cpp)
    registry.Register(DungeonBPlugin());  // map 18 with the dungeonb::Director tick controller
    registry.Register(PreTrollPlugin());  // map 19 (quest_playthrough_map19.cpp)
    registry.Register(Lev3Quid2Plugin());  // map 21 (quest_playthrough_lev3_quid2.cpp)
    registry.Register(TrollChasePlugin());  // map 20: troll::TrollChapter runtime (quest_playthrough_troll.cpp)
    registry.Register(SneakPlugin());  // map 22 (quest_playthrough_map22.cpp)
    registry.Register(Sneak2Plugin());  // map 23: sneak::Session runtime (quest_playthrough_sneak2.cpp)
    registry.Register(fluffy_run::Plugin());  // map 24 Lev5_fluffy (quest_playthrough_fluffy.cpp)
    registry.Register(SnarePlugin());  // map 25: snare::SnareRoom runtime (quest_playthrough_map25.cpp)
    registry.Register(Lev5FlyKeysPlugin());  // map 26 (quest_playthrough_lev5_flykeys.cpp)
    registry.Register(Lev5ChessPlugin());  // map 27 (quest_playthrough_chess.cpp)
    registry.Register(Lev5FinalPlugin());  // map 28: finale controllers as TagRuntime (quest_playthrough_lev5_final.cpp)
    registry.Register(SnapesOfficePlugin());  // map 29: ending::BeanBarrage + flow::FrontendFlow (quest_playthrough_snapes_office.cpp)
    registry.Register(QuidditchOnePlugin());  // map 13: real quidditch::Match (quest_playthrough_quid1.cpp)
    return registry;
}

}  // namespace hpvr::quest::playthrough
