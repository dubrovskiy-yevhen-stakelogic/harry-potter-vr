// Playthrough plug-in for campaign map 16, Lev3_PreDungeon ("First Floor
// Landing", objective_21: find Snape's Potions classroom in the dungeon).
//
// Source: the owned graph dump (hpvr_quest_playthrough_sim --dump 16).
//
// Retail critical path: the level-load walk-in (CutScene5, stageleft doors),
// down one of the two staircases where Ron's guide scene starts (Trigger4 ->
// CutScene6 or Trigger5 -> CutScene0, mutually exclusive through
// TurnOffCutscene), Ron walks out through MainDoor1 (Trigger3 is a
// TT_ClassProximity plate for Hog1.H202Ron), then the exit scene CutScene4 at
// the main door: `trigger MainDoor1`, `cue changelevel`, `ChangeLevel
// Lev3_Dungeon`. Nothing in the event graph gates CutScene4; the gates below
// stand in for the doors and floors the graph cannot see.
//
// The route also plays the optional content (Fred's peephole greeting and
// card sale, both Flipendo statues, the knights and vases, the Alohomora
// panel, the secret mirror passage and the padlocked gnome room with its two
// gnomes and the gold chest, the bronze chest card). Those steps exercise the
// map controller's chains (quest_predungeon.h LoadMetadata) and show up in the
// necessity report as not graph-required.
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_proofs.h"
#include "hpvr/quest_playthrough_sim.h"

namespace hpvr::quest::playthrough {
namespace {
Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Done(std::string target, std::string why) { return {StepKind::signal, std::move(target), {}, 0, std::move(why)}; }
Step Broadcast(std::string tag, std::string why) { return {StepKind::dispatch, std::move(tag), {}, 0, std::move(why)}; }
Step Place(std::string target, std::string why) { return {StepKind::place, std::move(target), {}, 0, std::move(why)}; }
}  // namespace

MapPlugin PreDungeonPlugin() {
    MapPlugin p;
    p.map_id = kLev3PreDungeonMapId;
    p.name = "Lev3_PreDungeon first floor landing";
    p.route = {
        // CutScene5 (bLevelLoadStarts) already walked Harry in: stageleft opened and closed Mover61/62.
        Touch("trigger6", "MU1: Crabbe_Goyle2 music by the entry doors"),
        Touch("cutscene1", "Fred and George's peephole greeting on the landing (PeepHole, Frame)"),
        Cast("spelltrigger20", "spellflip", "Gregory Smarmy statue, 1st hit: gregdis1 bean"),
        Cast("spelltrigger20", "spellflip", "Gregory, 2nd hit: gregdis2 bean"),
        Cast("spelltrigger20", "spellflip", "Gregory, 3rd hit: gregdis3 bean and Greg1 switches the statue off"),
        Cast("spelltrigger0", "spellflip", "Hunchback Witch statue, 1st hit"),
        Cast("spelltrigger0", "spellflip", "Witch, 2nd hit"),
        Cast("spelltrigger0", "spellflip", "Witch, 3rd hit"),
        Cast("spelltrigger0", "spellflip", "Witch, 4th hit: 3 beans and vuch1 switches the statue off"),
        Cast("spelltrigger10", "spellaloho", "NotMongo panel (Mover0) reveals IronChest0"),
        Cast("ironchest0", "spellaloho", "IronChest0: 3 beans"),
        Broadcast("wizardcardcut", "Fred's merchant bump with 25 beans (fred.bump: TriggerEvent(saleScene)): CutScene3 spawns WCWildsmith"),
        Cast("spelltrigger23", "spellflip", "stair hall knight 1 (knight1dis bean)"),
        Cast("spelltrigger24", "spellflip", "stair hall knight 2 (knightdis2 bean)"),
        Cast("flipendovasebronze2", "spellflip", "stair hall vase: GreenPurpleChecker bean"),
        Cast("flipendovasebronze3", "spellflip", "stair hall vase: RedBlackStripe bean"),
        Cast("spelltrigger2", "spellaloho", "SecretMirrorThree: the mirror (Mover4) rises, secret 1"),
        Touch("trigger9", "MU2 at the top of the shaft"),
        Touch("trigger10", "MU3 silences the music on the way down"),
        Cast("spelltrigger1", "spellaloho", "cvsec55: padlock breaks, Mover10/12 open, Phoenix music; Mover10 Event Gnome1 wakes the gnomes"),
        Done("tut1gnome0", "gnome knocked out with Flipendo"),
        Done("tut1gnome1", "gnome knocked out with Flipendo"),
        Cast("goldchest0", "spellaloho", "GoldChest0 in the gnome room: 8 beans, secret 2"),
        Touch("trigger4", "left staircase: StageLeftCutscene, Ron's guide line RON_004; ends with TurnOffCutscene"),
        Cast("bronzechest0", "spellaloho", "bronze chest on the lower floor: WCOllerton card"),
        Place("trigger3", "Ron runs out through the main door (ClassProximity Hog1.H202Ron opens MainDoor1)"),
        Touch("cutscene4", "exit scene at the main door: trigger MainDoor1, cue changelevel, ChangeLevel Lev3_Dungeon"),
    };
    const auto gate = [&](std::initializer_list<const char*> targets, const char* key) {
        for (const auto* t : targets) p.gates[t].push_back(key);
    };
    // Harry starts east of the entry doors (x=912); everything else is past them.
    gate({"cutscene1", "spelltrigger20", "spelltrigger0", "spelltrigger10", "ironchest0", "trigger7",
          "spelltrigger23", "spelltrigger24", "flipendovasebronze2", "flipendovasebronze3", "spelltrigger2",
          "trigger4", "trigger5", "trigger8"}, "scene:cutscene5");
    // The IronChest sits behind the NotMongo panel.
    gate({"ironchest0"}, "mover:mover0");
    // Fred stands behind the sliding portrait (Frame, Mover5) that his greeting opens.
    gate({"wizardcardcut"}, "scene:cutscene1");
    gate({"wizardcardcut"}, "mover:mover5");
    // The secret shaft starts behind the mirror; the padlocked door at its foot leads to the gnome room.
    gate({"trigger9", "trigger10", "spelltrigger1"}, "mover:mover4");
    gate({"goldchest0"}, "mover:mover10");
    // The lower floor (z about -270: bronze chest, main door, exit) is reached down a staircase,
    // where Trigger4 or Trigger5 starts Ron's guide scene.
    gate({"bronzechest0", "trigger3", "trigger2", "cutscene4"}, "scene:cutscene6|scene:cutscene0");
    // Ron reaches Trigger3 only by walking his cutscene path (cutmark8 -> cutmark2).
    gate({"trigger3"}, "tag:turnoffcutscene");
    p.notes = {
        "Lev3_PreDungeon: CutScene4 is touchable from load in the event graph; the gates encode the floors "
        "(entry doors x=912, the secret mirror, the padlocked door, the staircases to z -270) from the actor "
        "coordinates. BSP is not simulated.",
        "Fred's sale needs 25 beans (salePrice). The map itself holds 24 fixed beans (Gregory 3, Witch 6, knights 2, "
        "vases 2, IronChest 3, GoldChest 8); the rest carry in from earlier maps. The simulator does not count beans: "
        "the sale is the runtime broadcast of saleScene WizardCardCut (merchant::DecideBumpSale gates it in the VR runtime).",
        "Runtime proof: `dispatch wizardcardcut` needs Fred's bump through the shipped gate "
        "(merchant::DecideBumpSale on predungeon::LoadMetadata's sale: fresh approach, salePrice beans, no cutscene, "
        "one sale) to send saleScene; that its scene spawns WCWildsmith is a census check (FindSaleReward).",
        "Chests (iron, gold, bronze) open with Alohomora (HProps chest class default eVulnerableToSpell=1).",
        "Gnomes are woken by Mover10's Event Gnome1 when the padlocked door finishes opening; their defeat is "
        "runtime (gnome_ambush::Defeat after a Flipendo hit).",
    };
    p.runtime_proofs["wizardcardcut"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view sent, std::string& detail) {
        return ControllerSent(PlayWizardCardSale(census, kLev3PreDungeonMapId), sent, detail);
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
