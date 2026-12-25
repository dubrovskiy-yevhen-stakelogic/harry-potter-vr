// Portable checks of the headless playthrough simulator on synthetic maps,
// plus the owned-data proof for maps 0-6 when an install is given:
//   hpvr_quest_playthrough_sim_tests "C:\Program Files\HP"
// (or HPVR_TEST_HP1_DATA_ROOT). The install is only read.
#include "hpvr/quest_fire2.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_controllers.h"
#include "hpvr/quest_playthrough_lev3_intro.h"
#include "hpvr/quest_playthrough_remchase.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_remchase.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

using namespace hpvr::quest;
using namespace hpvr::quest::playthrough;
using hpvr::wand::Hp1ActorVisual;
using hpvr::wand::Hp1ActorVisualCensus;
using hpvr::wand::Hp1ClassDefaultProperty;

namespace {
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
Hp1ClassDefaultProperty Text(std::string name, std::string value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 6; p.text_value = std::move(value);
    p.text_value_serialized = true; p.array_index = index; return p;
}
Hp1ClassDefaultProperty Number(std::string name, float value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 4; p.array_index = index;
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8U)));
    return p;
}
Hp1ClassDefaultProperty Integer(std::string name, std::uint32_t bits) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 2;
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8U)));
    return p;
}
Hp1ClassDefaultProperty Flag(std::string name, bool value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 3; p.boolean_value = value;
    p.boolean_value_serialized = true; return p;
}
Hp1ClassDefaultProperty CastSlot(std::int64_t slot, std::int32_t actor) {
    Hp1ClassDefaultProperty p; p.name = "Cast"; p.kind = 5; p.array_index = slot == 0 ? -1 : slot;
    p.object_reference = actor; p.object_reference_serialized = true; p.text_value = "cast" + std::to_string(slot);
    p.text_value_serialized = true; return p;
}
Hp1ActorVisual Actor(std::int32_t ref, std::string cls, std::string tag, std::string event = {}) {
    Hp1ActorVisual a; a.actor_reference = ref; a.qualified_class_name = std::move(cls);
    a.object_name = "Object" + std::to_string(ref); a.tag = std::move(tag); a.event = std::move(event); return a;
}
Hp1ActorVisual Scene(std::int32_t ref, std::string tag, std::vector<std::vector<std::string>> tracks, bool touch) {
    auto a = Actor(ref, "HPBase.CutScene", std::move(tag));
    if (!touch) a.serialized_properties.push_back(Flag("bTouchStarts", false));
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        a.serialized_properties.push_back(CastSlot(static_cast<std::int64_t>(t), 900 + static_cast<std::int32_t>(t)));
        for (std::size_t i = 0; i < tracks[t].size(); ++i)
            a.serialized_properties.push_back(Text("Cast" + std::to_string(t) + "Script", tracks[t][i],
                i == 0 ? -1 : static_cast<std::int64_t>(i)));
    }
    return a;
}
Hp1ActorVisualCensus Census(std::vector<Hp1ActorVisual> actors) {
    Hp1ActorVisualCensus c; c.status = hpvr::wand::Hp1ProfileStatus::ok; c.actors = std::move(actors); return c;
}
bool Contains(const std::vector<std::string>& list, std::string_view text) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(text) != std::string::npos; });
}

// Door trigger -> mover; Alohomora lock -> delayed dispatcher -> exit scene.
Hp1ActorVisualCensus DoorMap() {
    auto lock = Actor(12, "HPBase.spellTrigger", "SpellTrigger", "LockOpen");
    lock.serialized_properties.push_back(Text("spellName", "spellAloho"));
    lock.serialized_properties.push_back(Flag("bTriggerOnceOnly", true));
    auto dispatcher = Actor(13, "Engine.Dispatcher", "LockOpen");
    dispatcher.serialized_properties = {Text("OutEvents", "StartExit"), Number("OutDelays", 2.0F)};
    return Census({
        Actor(10, "Engine.Trigger", "Trigger", "OpenDoor"),
        Actor(11, "Engine.Mover", "OpenDoor", "DoorUp"),
        lock, dispatcher,
        Scene(14, "StartExit", {{"Capture", "WAITFOR Go", "ChangeLevel Lev2_Inc_A.unr", "Trigger After"},
                                {"Sleep 1.0", "None Trigger Ignored", "Cue Go", "Trigger Trivia"}}, false),
        Actor(15, "Tut1.Tut1Gnome", "Gnomes", "GnomeDone"),
        Scene(17, "Dead", {{"WAITFOR Never", "ChangeLevel Lev_Tut1"}}, true),
    });
}

void TestCutscenes() {
    const auto scenes = LoadCutsceneScripts(DoorMap());
    Check(scenes.size() == 2 && scenes[0].object_name == "object14" && scenes[0].tag == "startexit" &&
          scenes[0].tracks.size() == 2 && scenes[0].tracks[0].size() == 4, "cutscene scripts load per cast slot");
    std::vector<std::string> fired;
    const auto run = RunCutscene(scenes[0], [&](std::string_view tag) { fired.emplace_back(tag); });
    Check(run.completed && run.change_level == "lev2_inc_a", "WAITFOR is released by the other track's CUE before ChangeLevel");
    Check(run.triggers == std::vector<std::string>{"trivia"} && fired == run.triggers,
          "the CUE track runs on to its Trigger; ChangeLevel ends the scene before Trigger After; None lines are inert");
    const auto stuck = RunCutscene(scenes[1]);
    Check(!stuck.completed && stuck.change_level.empty() && stuck.stuck_waits == std::vector<std::string>{"Never"},
          "a WAITFOR nothing sends is reported and its ChangeLevel never runs");
    auto noncast = Actor(30, "HPBase.CutScene", "X");
    noncast.serialized_properties = {Text("Cast3Script", "ChangeLevel Lev_Tut2")};
    Check(LoadCutsceneScripts(Census({noncast}))[0].tracks.empty(), "script lines without a Cast actor are dead (Quest interpreter)");
}

void TestRoute() {
    const auto census = DoorMap();
    MapPlugin plugin;
    plugin.map_id = kHogwartsGroundsMapId;
    plugin.name = "synthetic";
    plugin.gates = {{"object12", {"mover:object11"}}};
    plugin.route = {
        {StepKind::spell, "object12", "spellaloho", 0, "too early: behind the door"},
        {StepKind::touch, "object10", {}, 0, "door trigger"},
        {StepKind::spell, "object12", "spellflip", 0, "wrong spell"},
        {StepKind::spell, "object12", "spellincendio", 0, "not offered on this map"},
        {StepKind::spell, "object12", "spellaloho", 0, "unlock"},
    };
    const auto result = RunRoute(kHogwartsGroundsMapId, census, plugin);
    Check(result.loaded && result.passed && result.exit.stem == "lev2_inc_a" && result.exit.source == "object14 ChangeLevel",
          "route reaches the delayed exit scene and matches the campaign table");
    Check(result.warnings.size() == 3 && Contains(result.warnings, "behind a gate: needs mover:object11") &&
          Contains(result.warnings, "accepts spellaloho, not spellflip") && Contains(result.warnings, "spellincendio is not known"),
          "gate, wrong spell and unknown spell are rejected with reasons");
    Check(result.required_steps.size() == 2 && result.optional_steps.size() == 3 &&
          Contains(result.required_steps, "touch object10") && Contains(result.required_steps, "spellaloho"),
          "necessity: the door and the unlock are required, rejected steps are not");
    const auto minimal = MinimizeRoute(kHogwartsGroundsMapId, census, plugin.route, plugin);
    Check(minimal.size() == 2 && minimal[0].kind == StepKind::touch && minimal[1].spell == "spellaloho",
          "MinimizeRoute keeps only the steps the exit needs");

    Session session;
    Check(session.Load(kHogwartsGroundsMapId, census), "session loads");
    std::string problem;
    Check(!session.Apply({StepKind::signal, "object15", {}, 0, {}}, nullptr, &problem) && problem.find("never triggered") != std::string::npos,
          "a runtime completion needs the graph to start the actor first");
    Check(session.Apply({StepKind::dispatch, "gnomes", {}, 0, "wake"}) && session.Apply({StepKind::signal, "object15", {}, 0, "beaten"}),
          "after the graph triggers the gnome its completion is accepted");
    Check(!session.Apply({StepKind::touch, "object14", {}, 0, {}}, nullptr, &problem) && problem.find("trigger-only") != std::string::npos,
          "a bTouchStarts=False cutscene cannot be walked into");
    Check(session.Apply({StepKind::touch, "object17", {}, 0, {}}) && !session.exit().reached &&
          Contains(session.warnings(), "object17 stops at WAITFOR Never"), "a stuck exit scene does not count as an exit");
}

void TestExplorerAndBlockers() {
    const auto census = DoorMap();
    const auto open = Explore(kHogwartsGroundsMapId, census);
    Check(open.passed && open.mode == "explore", "explorer finds the exit on the synthetic map");
    MapPlugin sealed;
    sealed.map_id = kHogwartsGroundsMapId;
    sealed.gates = {{"object12", {"tag:never"}}};
    const auto blocked = Explore(kHogwartsGroundsMapId, census, {}, &sealed);
    Check(!blocked.passed && !blocked.blockers.empty(), "a sealed lock blocks the explorer");
    const auto exit = std::ranges::find_if(blocked.blockers, [](const auto& b) { return b.exit.starts_with("object14"); });
    Check(exit != blocked.blockers.end() && exit->reason.find("trigger-only; tag 'startexit'") != std::string::npos &&
          Contains(exit->chain, "object13 [dispatcher"), "the blocker names the trigger-only exit and its upstream dispatcher");

    auto referee = Census({Scene(40, "Win", {{"Capture", "ChangeLevel Lev2_HogFront_3.unr"}}, false)});
    Check(!Explore(9, referee).passed, "a referee map is blocked without its runtime broadcast");
    MapPlugin hint;
    hint.map_id = 9;
    hint.runtime_events = {"win"};
    const auto won = Explore(9, referee, {}, &hint);
    Check(won.passed && won.exit.stem == "lev2_hogfront_3" && Contains(won.assumptions, "runtime broadcasts win"),
          "a plug-in runtime event resolves the referee exit and is recorded as an assumption");
}

Hp1ClassDefaultProperty Object(std::string name, std::vector<std::string> path) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 5; p.object_reference = -100;
    p.object_reference_serialized = true; p.object_path = std::move(path); return p;
}
Hp1ClassDefaultProperty Byte(std::string name, std::uint8_t value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 1; p.value = {value}; return p;
}

// Two lessons (SpellLearnTrigger.Spell = spellAloho / SPELLLEV), an Alohomora
// door and a WingardiumBlock plate (TT_ClassProximity) that starts the exit.
Hp1ActorVisualCensus LessonMap() {
    auto aloho = Actor(60, "HPBase.SpellLearnTrigger", "Lesson", "Learned");
    aloho.serialized_properties = {Object("Spell", {"HPBase", "spellAloho"})};
    auto lev = Actor(66, "HPBase.SpellLearnTrigger", "Lesson2", "Learned2");
    lev.serialized_properties = {Object("Spell", {"HPBase", "SPELLLEV"})};
    auto door = Actor(62, "HPBase.spellTrigger", "Door", "OpenDoor");
    door.serialized_properties = {Text("spellName", "spellAloho"), Flag("bTriggerOnceOnly", true)};
    auto plate = Actor(64, "Engine.Trigger", "Trigger", "StartExit");
    plate.serialized_properties = {Byte("TriggerType", 2), Object("ClassProximityType", {"HProps", "WingardiumBlock"})};
    auto harry_plate = Actor(68, "Engine.Trigger", "Trigger", "Hello");
    harry_plate.serialized_properties = {Byte("TriggerType", 2), Object("ClassProximityType", {"HarryPotter", "Harry"})};
    return Census({Actor(61, "Engine.Trigger", "Trigger", "Lesson"), aloho, door, plate,
                   Actor(67, "Engine.Trigger", "Trigger", "Lesson2"), lev, harry_plate,
                   Scene(65, "StartExit", {{"ChangeLevel Lev_Tut3b.unr"}}, false), Scene(69, "Hello", {{"Capture"}}, false)});
}

void TestLessonsAndPlates() {
    const auto census = LessonMap();
    Session s;
    Check(s.Load(kCharmsTrainingMapId, census), "lesson map loads");
    Check(s.SpellOf(60) == "spellaloho" && s.SpellOf(66) == "spelllev", "a lesson's spell is read from SpellLearnTrigger.Spell");
    Check(!s.Knows("spellaloho") && !s.Knows("spelllev") && s.Knows("spellflip"),
          "every spell a lesson on this map teaches is unknown at load, others follow the campaign row");
    Check(s.ProximityClassOf(64) == "hprops.wingardiumblock" && !s.HarryCanTouch(64) && s.HarryCanTouch(68) && s.HarryCanTouch(61),
          "TT_ClassProximity plates are read; a HarryPotter.Harry plate stays walkable");
    std::string problem;
    Check(!s.Apply({StepKind::spell, "object62", "spellaloho", 0, {}}, nullptr, &problem) && problem.find("not known") != std::string::npos,
          "the Alohomora door needs the lesson first");
    Check(!s.Apply({StepKind::touch, "object64", {}, 0, {}}, nullptr, &problem) && problem.find("TT_ClassProximity") != std::string::npos,
          "Harry cannot walk onto a WingardiumBlock plate");
    Check(s.Apply({StepKind::touch, "object61", {}, 0, {}}), "lesson trigger");
    Check(!s.Apply({StepKind::spell, "object60", "spelllev", 0, {}}, nullptr, &problem) && problem.find("teaches spellaloho") != std::string::npos,
          "a lesson only accepts the spell it teaches");
    std::string effects;
    Check(s.Apply({StepKind::signal, "object60", {}, 0, {}}, &effects) && s.Knows("spellaloho") && !s.Knows("spelllev") &&
          effects.find("learn spellaloho") != std::string::npos, "passing a lesson grants exactly its spell");
    Check(s.Apply({StepKind::spell, "object62", "spellaloho", 0, {}}), "Alohomora works after the lesson");
    Check(!s.Apply({StepKind::place, "object64", {}, 0, {}}, nullptr, &problem) && problem.find("spelllev is not known") != std::string::npos,
          "placing a WingardiumBlock needs Wingardium");
    Check(s.Apply({StepKind::touch, "object67", {}, 0, {}}) && s.Apply({StepKind::signal, "object66", {}, 0, {}}) && s.Knows("spelllev"),
          "Wingardium lesson");
    Check(!s.Apply({StepKind::place, "object64", "spellflip", 0, {}}, nullptr, &problem) && problem.find("moved with spelllev") != std::string::npos,
          "a WingardiumBlock is not pushed with Flipendo");
    Check(!s.Apply({StepKind::place, "object68", {}, 0, {}}, nullptr, &problem) && problem.find("not a TT_ClassProximity") != std::string::npos,
          "a Harry plate is touched, not placed");
    Check(s.Apply({StepKind::place, "object64", "spelllev", 0, {}}) && s.exit().reached && s.exit().stem == "lev_tut3b",
          "the levitated block fires the plate and the exit");
    const auto explored = Explore(kCharmsTrainingMapId, census);
    Check(explored.passed && std::ranges::any_of(explored.trace, [](const auto& t) { return t.step.kind == StepKind::place; }) &&
          std::ranges::none_of(explored.trace, [](const auto& t) { return t.step.kind == StepKind::touch && t.step.target == "object64"; }) &&
          std::ranges::none_of(explored.trace, [](const auto& t) { return t.step.kind == StepKind::learn; }),
          "the explorer places blocks instead of walking onto plates and learns only through lessons");
}

void TestStarsCarry() {
    auto trigger = Actor(50, "HPBase.StarsTrigger", "StarsTrigger");
    trigger.serialized_properties = {Integer("avgStarCount", 3), Integer("winnerStarCount", 4), Text("loserTrigger", "Lose"),
                                     Text("avgTrigger", "Avg"), Text("winnerTrigger", "Win")};
    const auto census = Census({Actor(51, "HProps.Star", "Star"), Actor(52, "HProps.Star", "Star"), trigger,
        Scene(53, "Win", {{"ChangeLevel Lev2_HogFront_2.unr"}}, false), Scene(54, "Lose", {{"Capture"}}, false)});
    MapPlugin plugin;
    plugin.map_id = 7;
    plugin.route = {{StepKind::collect_star, {}, {}, 0, "stars"}, {StepKind::touch, "object50", {}, 0, "grade"}};
    RunOptions options;
    options.necessity = false;
    Check(!RunRoute(7, census, plugin, options).passed, "two stars alone choose the loser scene");
    options.carried_stars = 2;
    const auto carried = RunRoute(7, census, plugin, options);
    Check(CarriesStarsIn(7) && carried.passed && carried.stars == 2 && carried.carried_stars == 2,
          "stars carried in from the previous map reach the winner threshold");
}

void TestRegistry() {
    auto plugins = DefaultPlugins();
    for (unsigned id = 0; id <= 6; ++id) {
        const auto* plugin = plugins.Find(id);
        Check(plugin && !plugin->route.empty() && plugin->map_id == id, "maps 0-6 ship an authored route");
    }
    Check(plugins.Find(14) && !plugins.Find(14)->route.empty() && plugins.Find(14)->controller_check,
          "map 14 ships an authored route with a controller replay");
    Check(plugins.Find(kSnapesOfficeMapId) && plugins.Find(kSnapesOfficeMapId)->story_book_interludes,
          "map 29 registers the Snapes_Office end-game plug-in");
    // Every campaign map 0-29 has a plug-in, so the registry check uses an id past the table.
    Check(plugins.Find(99) == nullptr, "no plug-in for an undeclared map");
    MapPlugin later;
    later.map_id = 99;
    later.name = "Later";
    later.route = {{StepKind::touch, "object10", {}, 0, "door"}};
    plugins.Register(later);
    Check(plugins.Find(99) && plugins.Find(99)->name == "Later" && plugins.Maps().back() == 99,
          "maps 7+ plug in through PluginRegistry::Register");
    const auto report = FormatReport({RunRoute(kHogwartsGroundsMapId, DoorMap(), *plugins.Find(99))});
    Check(report.find("| 5 |") != std::string::npos && report.find("Critical path") != std::string::npos, "report renders");
    Check(MapSpells(kIntroductionMapId) == std::set<std::string>{"spellflip"} && MapSpells(kBroomstickTrainingMapId).empty() &&
          MapSpells(6).contains("spellincendio") && !MapSpells(kHogwartsGroundsMapId).contains("spellincendio"),
          "spell sets follow the campaign rows");
}

// A plug-in runtime proof (boss / referee controller) gates the result broadcast:
// the route reaches the exit only when the controller was won.
void TestRuntimeProof() {
    auto referee = Census({Scene(40, "Win", {{"Capture", "ChangeLevel Lev2_HogFront_3.unr"}}, false)});
    MapPlugin plugin;
    plugin.map_id = 9;
    plugin.name = "synthetic referee";
    plugin.route = {{StepKind::dispatch, "win", {}, 0, "controller result"}};
    plugin.gates = {{"win", {"runtime:won"}}};
    const auto ungated = RunRoute(9, referee, plugin);
    Check(!ungated.passed && !ungated.runtime_proof_ran && Contains(ungated.warnings, "needs runtime:won"),
          "without a runtime proof the gated broadcast is refused");
    plugin.runtime_proof = [](const hpvr::wand::Hp1ActorVisualCensus&) {
        RuntimeProof proof; proof.passed = false; proof.error = "Harry died"; return proof;
    };
    const auto lost = RunRoute(9, referee, plugin);
    Check(!lost.passed && lost.runtime_proof_ran && !lost.runtime_proof_passed &&
          std::ranges::any_of(lost.blockers, [](const Blocker& b) { return b.exit == "(runtime controller)" && b.reason.find("Harry died") != std::string::npos; }),
          "a lost controller blocks the route and is reported as a blocker");
    plugin.runtime_proof = [](const hpvr::wand::Hp1ActorVisualCensus&) {
        RuntimeProof proof; proof.passed = true; proof.keys = {"runtime:won"}; proof.log = {"boss beaten"}; return proof;
    };
    const auto won = RunRoute(9, referee, plugin);
    Check(won.passed && won.runtime_proof_passed && won.exit.stem == "lev2_hogfront_3" && Contains(won.runtime_log, "boss beaten") &&
          Contains(won.required_steps, "dispatch win") && FormatReport({won}).find("Runtime controller proof: WON") != std::string::npos,
          "a won controller grants its key, the gated broadcast reaches the exit and the report shows the proof");
    Check(DefaultPlugins().Find(9) && DefaultPlugins().Find(9)->runtime_proof && !DefaultPlugins().Find(9)->route.empty(),
          "map 9 registers an authored route with a chase-controller proof");
    Check(hpvr::quest::remchase::kRemChaseMapId == 9 && FindCampaignRow(9) &&
          FindCampaignRow(9)->next_stem == "lev2_hogfront_3",
          "the chase controller's exit stem matches the campaign row the simulator checks");
}

// Lev2_Fire2 shape: three Event=gcount1 snails -> Counter (3) -> ground mover
// -> touch exit scene behind it. Only Flipendo fires a snail's Event.
Hp1ActorVisualCensus SnailCounterMap() {
    auto counter = Actor(70, "Engine.Counter", "gcount1", "rise");
    counter.serialized_properties.push_back(Integer("NumToCount", 3));
    auto mover = Actor(71, "Engine.Mover", "rise");
    mover.initial_state = "TriggerToggle";
    return Census({Actor(61, "Hog2.Snail", "Snail", "gcount1"), Actor(62, "Hog2.Snail", "Snail", "gcount1"),
                   Actor(63, "Hog2.Snail", "Snail", "gcount1"), counter, mover, Actor(64, "Hub2.SpikyBush", "SpikyBush"),
                   Scene(72, "CutScene", {{"Capture", "cue go"}, {"waitfor go", "ChangeLevel Lev2_fire1.unr"}}, true)});
}

void TestCreatureSpells() {
    const auto census = SnailCounterMap();
    MapPlugin plugin;
    plugin.map_id = 11;
    plugin.gates = {{"object72", {"mover:object71"}}};
    RunOptions options;
    options.necessity = true;
    const auto step = [](const char* target, const char* spell) { return Step{StepKind::spell, target, spell, 0, {}}; };
    plugin.route = {step("object61", "spellincendio"), step("object62", "spellincendio"), step("object63", "spellincendio"),
                    {StepKind::touch, "object72", {}, 0, {}}};
    const auto burned = RunRoute(11, census, plugin, options);
    Check(!burned.passed && Contains(burned.warnings, "reacts only to spellflip"),
          "Incendio does not count a snail (HandleFlipSpell is Flipendo only)");
    plugin.route = {step("object64", "spellflip"), step("object61", "spellflip"), step("object62", "spellflip"),
                    step("object63", "spellflip"), {StepKind::touch, "object72", {}, 0, {}}};
    const auto flipped = RunRoute(11, census, plugin, options);
    Check(flipped.passed && flipped.exit.stem == "lev2_fire1" &&
          std::ranges::all_of(flipped.trace, [](const auto& t) { return t.accepted; }),
          "three Flipendo snails raise the ground; any spell wilts a spiky bush");
    Check(Contains(flipped.required_steps, "spell object61 spellflip") && Contains(flipped.required_steps, "spell object63 spellflip") &&
          !Contains(flipped.required_steps, "object64"), "each counted snail is required, the bush is not");
    plugin.route = {step("object61", "spellflip"), step("object61", "spellflip"), step("object62", "spellflip"),
                    {StepKind::touch, "object72", {}, 0, {}}};
    options.necessity = false;
    Check(!RunRoute(11, census, plugin, options).passed, "a snail counts once (bOnlySendTriggerOnce)");
    const auto explored = Explore(11, census, options, &plugin);
    Check(explored.passed && std::ranges::count_if(explored.trace, [](const auto& t) {
              return t.step.kind == StepKind::spell && t.step.spell == "spellflip" && t.step.target.starts_with("object6"); }) >= 3,
          "the explorer flips the snails from their class default");
}

// Map 9 Lev2_RemChase, authored route plus the chase controller from owned data.
void TestOwnedMap9(const std::filesystem::path& root, const PluginRegistry& plugins) {
    // Map 9 Lev2_RemChase: authored route plus the chase controller from owned data.
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(kCampaignRows[9].package_path));
    const auto result = RunMap(9, census, plugins);
    std::cout << "OWNED_PLAYTHROUGH map=9 exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " runtime=" << (result.runtime_proof_passed ? "WON" : "NOT_WON")
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& line : result.runtime_log) std::cout << "  RUNTIME " << line << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    Check(result.mode == "route" && result.passed && result.runtime_proof_passed && result.exit.stem == "lev2_hogfront_3" &&
          result.exit.source == "cutscene1 ChangeLevel", "RemChase reaches Lev2_HogFront_3 through the Win cutscene");
    Check(result.required_steps.size() == 2 && std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }),
          "RemChase: the Intro and Win broadcasts are both required");
    Check(Contains(result.runtime_log, "startmusic -> music") && Contains(result.runtime_log, "chasemusic -> music") &&
          Contains(result.runtime_log, "remendmusic -> music") && Contains(result.runtime_log, "throwsound -> sound") &&
          Contains(result.runtime_log, "catchsound -> sound"),
          "RemChase: every non-chase cutscene Trigger reaches a MusicEvent or SpecialEvent in the graph");
    const auto base = ProveRemChase(census);
    Check(base.proof.passed && base.referee_cues == 2 && base.passive_bumps == 4 && base.bump_windows == 1 &&
          base.final_bumps == 1 && base.remembrall_arrived && base.change_level == "lev2_hogfront_3",
          "RemChase: CutScene0 delivers both GameReferee cues, 4 bumps + Action win, the Win scene throws and exits");
    RemChaseProofOptions miss;
    miss.miss_first_bump_window = true;
    const auto rearmed = ProveRemChase(census, miss);
    Check(rearmed.proof.passed && rearmed.bump_timeouts == 1 && rearmed.bump_windows == 2 && rearmed.passive_bumps == 5,
          "RemChase: a timed-out GameBump window rolls back one bump and one more touch re-arms it");
    RemChaseProofOptions late;
    late.hesitate_seconds = 60;
    late.skip_intro = true;
    const auto chased = ProveRemChase(census, late);
    Check(chased.proof.passed && chased.taunts > 0 && chased.mines_dropped > 0,
          "RemChase: after a long hesitation Draco taunts and drops mines, and the chase is still won");
    Check(!DefaultPlugins().Find(9)->route.empty(), "map 9 is not an explorer preview any more");
}

// Map 11 Lev2_Fire2: authored route to CutScene0 ChangeLevel Lev2_fire1, checked
// against the map controller (fire2::AuditCensus, fire2::SpellAffects).
void TestOwnedFire2(const std::filesystem::path& root, const PluginRegistry& plugins) {
    namespace fire2 = hpvr::quest::fire2;
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(campaign::Find(11)->package_path));
    const auto audit = fire2::AuditCensus(census);
    Check(audit.ok, "Fire2 controller audit passes on the owned map");
    const auto* plugin = plugins.Find(11);
    Check(plugin && !plugin->route.empty(), "map 11 ships an authored route");
    const auto result = RunMap(11, census, plugins);
    std::cout << "OWNED_PLAYTHROUGH map=11 exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev2_fire1" &&
          result.exit.stem == fire2::kNextStem && result.exit.source == "cutscene0 ChangeLevel",
          "Lev2_Fire2 reaches CutScene0 ChangeLevel Lev2_fire1");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every Fire2 route step is accepted");
    Session session;
    Check(session.Load(11, census), "Fire2 session loads");
    Check(session.Resolve("cutscene0") == audit.exit_scene && session.Resolve("counter0") == audit.snail_counter &&
          session.Resolve("mover10") == audit.ground_mover && session.Resolve("cutscene4") == audit.reveal_scene,
          "route exit, snail counter, ground mover and reveal match the controller audit");
    for (const auto* snail : {"spell snail4 spellflip", "spell snail5 spellflip", "spell snail6 spellflip"})
        Check(Contains(result.required_steps, snail), "each gcount1 snail is graph-required");
    Check(Contains(result.required_steps, "touch cutscene0"), "the exit scene is required");
    Check(result.required_steps.size() == 4, "only the snails and the exit are graph-required");
    Check(!audit.unreachable_scenes.empty(), "the controller lists the unreachable interior scenes");
    for (const auto ref : audit.unreachable_scenes)
        Check(plugin->gates.contains(session.NameOf(ref)), "the controller's unreachable interior scenes are gated in the route");
    // Every spell step must be one the controller reacts to.
    for (const auto& t : result.trace) {
        if (t.step.kind != StepKind::spell) continue;
        const auto* node = session.graph().Find(session.Resolve(t.step.target));
        Check(node != nullptr, "spell target is a graph node");
        const auto cast = t.step.spell == "spellflip" ? fire2::TargetSpell::flipendo :
            t.step.spell == "spellincendio" ? fire2::TargetSpell::incendio : fire2::TargetSpell::other;
        Check(fire2::SpellAffects(node->class_name, cast), "the controller reacts to every route spell");
    }
    // Wrong spell on the counter snails: neither the sim nor the controller counts it.
    auto burned = *plugin;
    for (auto& step : burned.route) if (step.kind == StepKind::spell) step.spell = "spellincendio";
    RunOptions options;
    options.necessity = false;
    const auto blocked = RunRoute(11, census, burned, options);
    Check(!blocked.passed && Contains(blocked.warnings, "reacts only to spellflip") &&
          !fire2::SpellAffects("hog2.snail", fire2::TargetSpell::incendio),
          "Incendio on the gcount1 snails leaves the basin closed");
    // The interior exit (CutScene1 ChangeLevel) is not a shortcut, and the hut needs the risen ground.
    MapPlugin shortcut = *plugin;
    shortcut.route = {{StepKind::touch, "cutscene1", {}, 0, {}}};
    Check(!RunRoute(11, census, shortcut, options).passed, "the unreachable interior scene is not an exit");
    shortcut.route = {{StepKind::touch, "cutscene0", {}, 0, {}}};
    Check(!RunRoute(11, census, shortcut, options).passed, "the hut is behind the risen ground");
    const auto explored = Explore(11, census, options, plugin);
    Check(explored.passed && explored.exit.source == "cutscene0 ChangeLevel", "the gated explorer finds the same exit");
    std::cout << "OWNED_PLAYTHROUGH_FIRE2=PASS\n";
}

// Map 13 Lev2_Quid1 is completed by its own controller (quidditch::Match).
void TestOwnedQuidditchOne(const std::filesystem::path& root) {
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kLev2Quid1MapId);
    Check(plugin && plugin->tag_runtime && plugin->route.size() == 1 && plugin->route.front().kind == StepKind::runtime &&
              plugin->runtime_events.empty(),
          "map 13 ships a runtime route, not an assumed End broadcast");
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_Quid1.unr");
    RunOptions options;
    options.game_root = root;
    const auto result = RunMap(kLev2Quid1MapId, census, plugins, options);
    std::cout << "OWNED_PLAYTHROUGH map=13 exit=" << result.exit.stem << " via=" << result.exit.source
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << (result.error.empty() ? "" : " error=" + result.error) << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    for (const auto& t : result.trace) std::cout << "  STEP" << t.effects << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev3_intro" && result.exit.source == "cutscene1 ChangeLevel",
          "Lev2_Quid1 reaches lev3_intro through CutScene1 (Tag End)");
    Check(result.trace.size() == 1 && result.trace.front().accepted && result.cutscenes_run == 2,
          "one played match; CutScene0 and CutScene1 both run");
    const auto& effects = result.trace.front().effects;
    Check(effects.find("GameIntro->GameIntro2 GameIntro2->GameIntro3 GameIntro3->GamePlay") != std::string::npos &&
              effects.find("won at") != std::string::npos && effects.find("broadcast end") != std::string::npos &&
              effects.find("broadcast fanfaremusicend") != std::string::npos && effects.find("League unlocked") != std::string::npos,
          "CutScene0's GameReferee lines drive the referee to GamePlay; the win broadcasts FanfareMusicEnd and End");
    Check(Contains(result.required_steps, "runtime match"), "the match is graph-required");
    Check(std::ranges::none_of(result.assumptions, [](const auto& a) { return a.starts_with("runtime broadcasts"); }),
          "no assumed broadcast on the critical path");

    // Without CutScene0's Trigger GameReferee lines the referee never leaves GameIntro.
    auto cut = census;
    for (auto& actor : cut.actors) {
        if (actor.object_name != "CutScene0") continue;
        for (auto& p : actor.serialized_properties)
            if (p.text_value_serialized && p.text_value.find("GameReferee") != std::string::npos) p.text_value = "Sleep 0.1";
    }
    RunOptions quick = options;
    quick.necessity = false;
    const auto stuck = RunMap(kLev2Quid1MapId, cut, plugins, quick);
    Check(!stuck.passed && std::ranges::any_of(stuck.warnings, [](const auto& w) {
              return w.find("referee is in GameIntro after 0 Trigger GameReferee") != std::string::npos; }),
          "the referee needs CutScene0's three Trigger GameReferee lines");
    std::cout << "OWNED_PLAYTHROUGH_QUID1=PASS\n";
}


// A plug-in's controller replay runs on a passed route and can fail it.
void TestControllerHook() {
    MapPlugin plugin;
    plugin.map_id = kHogwartsGroundsMapId;
    plugin.name = "synthetic controller";
    plugin.route = {{StepKind::touch, "object10", {}, 0, "door"}, {StepKind::spell, "object12", "spellaloho", 0, "unlock"}};
    RunOptions options;
    options.necessity = false;
    std::size_t seen_steps = 0;
    plugin.controller_check = [&](const Hp1ActorVisualCensus&, const SimResult& r) {
        seen_steps = r.trace.size();
        ControllerCheck c;
        c.ok = r.exit.stem == "lev2_inc_a";
        c.log = {"request_travel " + r.exit.stem};
        return c;
    };
    const auto good = RunRoute(kHogwartsGroundsMapId, DoorMap(), plugin, options);
    Check(good.passed && good.controller_checked && good.controller_ok && seen_steps == 2 &&
          good.scenes_played == std::vector<std::string>{"object14"},
          "the controller replay sees the passed route and the scenes the graph played");
    plugin.controller_check = [](const Hp1ActorVisualCensus&, const SimResult&) {
        ControllerCheck c;
        c.problems = {"controller refuses the exit scene"};
        return c;
    };
    const auto bad = RunRoute(kHogwartsGroundsMapId, DoorMap(), plugin, options);
    const auto text = FormatReport({bad});
    Check(!bad.passed && bad.exit.reached && Contains(bad.warnings, "map controller does not reach the exit") &&
          text.find("PROBLEM: controller refuses the exit scene") != std::string::npos,
          "a controller that disagrees with the graph fails the run and is reported");
}

// The engine only touches colliding actors. A Trigger serialized with
// bCollideActors=False (Lev3_Intro Trigger17/18 DADA1, Trigger5 enterFlip;
// Lev_Tut1b Trigger2 beside the real GnomeLaunch volume Trigger29) fires
// from events only, so a walk-in is rejected.
void TestNonCollidingTrigger() {
    auto dead = Actor(20, "Engine.Trigger", "DADA1", "OpenDoor");
    dead.collide_actors_serialized = true;
    dead.collide_actors = false;
    auto live = Actor(21, "Engine.Trigger", "Trigger", "OpenDoor");
    live.collide_actors_serialized = true;
    live.collide_actors = true;
    const auto census = Census({dead, live, Actor(11, "Engine.Mover", "OpenDoor", "DoorUp")});
    Session session;
    std::string error, problem;
    Check(session.Load(kHogwartsGroundsMapId, census, &error), "synthetic collision map loads");
    Check(!session.Apply({StepKind::touch, "object20", {}, 0, {}}, nullptr, &problem) &&
              problem.find("trigger-only") != std::string::npos,
          "a bCollideActors=False trigger cannot be walked into");
    Check(session.Apply({StepKind::touch, "object21", {}, 0, {}}), "a colliding trigger with the same event can");
}

// Campaign map 14 (Lev3_Intro) start to exit, through the event graph
// and through its controller lev3_intro::Flow.
void TestOwnedLev3Intro(const std::filesystem::path& root) {
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kLev3IntroMapId);
    Check(plugin != nullptr, "map 14 plug-in is registered");
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(FindSimMap(kLev3IntroMapId)->package_path));
    const auto result = RunMap(kLev3IntroMapId, census, plugins);
    std::cout << "OWNED_PLAYTHROUGH map=14 exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " controller=" << (result.controller_ok ? "PASS" : "BLOCKED") << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    for (const auto& p : result.controller_problems) std::cout << "  CONTROLLER " << p << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev3_lumos" && result.exit.source == "cutscene4 ChangeLevel",
          "Lev3_Intro reaches ChangeLevel Lev3_Lumos.unr through CutScene4");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every Lev3_Intro route step is accepted");
    Check(result.required_steps == std::vector<std::string>{"11. touch cutscene50", "13. signal spelllearntrigger0"},
          "the DADA scene and the passed Lumos lesson are the graph-required steps");
    Check(result.scenes_played == std::vector<std::string>{"cutscene0", "cutscene1", "cutscene7", "cutscene3", "cutscene5",
                                                           "cutscene50", "cutscene4"},
          "all seven cutscenes play in story order, CutScene0 at load and CutScene4 from CUTFLIPBEGIN");
    Check(result.controller_checked && result.controller_ok && result.controller_problems.empty(),
          "lev3_intro::Flow replays the route and requests travel to lev3_lumos");
    Check(Contains(result.controller_log, "cutscene50 Trigger dada1: toggle_door #3633 close") &&
              Contains(result.controller_log, "spawn_card #2023 69") &&
              Contains(result.controller_log, "cutscene4 ChangeLevel Lev3_Lumos.unr: request_travel lev3_lumos"),
          "the controller closes Mover58, awards Bertie Bott and travels on the authored ChangeLevel argument");

    // Shortcuts and wrong inputs.
    RunOptions quick;
    quick.necessity = false;
    auto shortcut = *plugin;
    shortcut.controller_check = {};
    shortcut.route = {{StepKind::touch, "cutscene4", {}, 0, "walk into the exit scene"}};
    const auto walked = RunRoute(kLev3IntroMapId, census, shortcut, quick);
    Check(!walked.passed && Contains(walked.warnings, "needs learn:spelllumas"), "CutScene4 cannot be walked into before the lesson");
    shortcut.route = {{StepKind::touch, "cutscene50", {}, 0, "DADA"},
                      {StepKind::spell, "spelllearntrigger0", "spellflip", 0, "wrong lesson spell"}};
    const auto wrong = RunRoute(kLev3IntroMapId, census, shortcut, quick);
    Check(!wrong.passed && Contains(wrong.warnings, "teaches spelllumas, not spellflip"), "the lesson accepts only Lumos");
    shortcut.route = {{StepKind::signal, "spelllearntrigger0", {}, 0, "lesson without the DADA scene"}};
    Check(!RunRoute(kLev3IntroMapId, census, shortcut, quick).passed, "the lesson cannot finish before CutScene50 starts it");

    // The minimal route also passes through the controller (no card, no fireplace).
    auto minimal = *plugin;
    minimal.route = {{StepKind::touch, "cutscene50", {}, 0, "DADA"}, {StepKind::signal, "spelllearntrigger0", {}, 0, "Lumos passed"}};
    minimal.controller_check = [](const Hp1ActorVisualCensus& c, const SimResult& r) {
        Lev3IntroReplayOptions o;
        o.expect_card = false;
        o.expected_fireplace_dispatches = 0;
        return DriveLev3IntroFlow(c, r, o);
    };
    const auto shortest = RunRoute(kLev3IntroMapId, census, minimal, quick);
    for (const auto& p : shortest.controller_problems) std::cout << "  CONTROLLER(minimal) " << p << '\n';
    Check(shortest.passed && shortest.controller_ok && shortest.exit.stem == "lev3_lumos", "the two-step critical path reaches Lev3_Lumos");

    // The explorer, with the plug-in's gates, never short-cuts through CutScene4.
    const auto explored = Explore(kLev3IntroMapId, census, quick, plugin);
    Check(explored.passed && std::ranges::none_of(explored.trace, [](const auto& t) { return t.step.target == "cutscene4"; }) &&
              std::ranges::any_of(explored.trace, [](const auto& t) { return t.step.target == "cutscene50"; }) &&
              // The explorer completes the lesson as a runtime system (auto signal), not as a trace step.
              (Contains(explored.assumptions, "spelllearntrigger0 (hpbase.spelllearntrigger) -> cutflipbegin") ||
               std::ranges::any_of(explored.trace, [](const auto& t) { return t.step.kind == StepKind::signal; })),
          "the explorer reaches the exit through the lesson, not by touching CutScene4");
    std::cout << "OWNED_PLAYTHROUGH_LEV3_INTRO=PASS\n";
}

// A stand-in map controller: owns pickup #42 and plate #40 (carrier object45),
// opens mover #41 itself, and requests travel on the ChangeLevel line.
struct FakeController final : GameplayController {
    std::string travel_to;          // overrides the ChangeLevel argument when set
    bool close_on_second_place{}, fail{};
    unsigned places{};
    std::optional<std::string> travel;
    [[nodiscard]] std::unique_ptr<GameplayController> Clone() const override { return std::make_unique<FakeController>(*this); }
    bool Load(const Hp1ActorVisualCensus&, std::string*) override { return true; }
    void OnCutsceneLine(std::int32_t, bool, std::string_view op, std::string_view argument) override {
        if (op == "changelevel") travel = travel_to.empty() ? QuestLevelStem(argument) : travel_to;
    }
    ControllerOutput Pickup(std::int32_t actor) override {
        ControllerOutput out;
        if (actor != 42) return out;
        out.handled = true;
        out.signals = {42};
        return out;
    }
    [[nodiscard]] bool OwnsTrigger(std::int32_t actor) const override { return actor == 40; }
    ControllerOutput Place(std::int32_t plate, std::string_view carrier) override {
        ControllerOutput out;
        out.handled = plate == 40;
        if (carrier != "object45") { out.problem = "object45 must carry the plate"; return out; }
        (++places == 2 && close_on_second_place ? out.closed : out.opened).push_back(41);
        return out;
    }
    std::vector<std::string> DrainKeys() override { return {"ctl:fake"}; }
    [[nodiscard]] std::optional<std::string> Travel() const override { return travel; }
    [[nodiscard]] std::vector<std::string> Problems() const override {
        return fail ? std::vector<std::string>{"bank broken"} : std::vector<std::string>{};
    }
};
Hp1ActorVisualCensus ControllerMap() {
    auto plate = Actor(40, "Engine.Trigger", "Trigger", "OpenCage");
    Hp1ClassDefaultProperty type; type.name = "TriggerType"; type.value = {2};
    Hp1ClassDefaultProperty cls; cls.name = "ClassProximityType"; cls.object_reference = -1; cls.object_reference_serialized = true;
    cls.object_path = {"HPBase", "baseProps"};
    plate.serialized_properties = {type, cls};
    return Census({plate, Actor(41, "Engine.Mover", "OpenCage"), Actor(42, "HProps.Molly", "Molly", "GotMolly"),
                   Actor(43, "Engine.Mover", "GotMolly"), Actor(45, "HProps.WingardiumBlock", "Block"),
                   Scene(44, "Exit", {{"ChangeLevel Lev3_DungeonB"}}, true)});
}

void TestController() {
    MapPlugin plugin;
    plugin.map_id = kLev3DungeonMapId;
    plugin.name = "controller";
    plugin.gameplay = [] { return std::make_unique<FakeController>(); };
    plugin.gates = {{"object44", {"mover:object41", "mover:object43", "ctl:fake"}}};
    Step place{StepKind::place, "object40", "spelllev", 0, "block onto plate"};
    place.carrier = "object45";
    plugin.route = {{StepKind::touch, "object42", {}, 0, "pickup"}, place, {StepKind::touch, "object44", {}, 0, "exit"}};
    const auto census = ControllerMap();
    RunOptions options;
    options.necessity = false;
    const auto ok = RunRoute(kLev3DungeonMapId, census, plugin, options);
    Check(ok.passed && std::ranges::all_of(ok.trace, [](const auto& t) { return t.accepted; }) &&
          ok.trace[0].effects.find("signal object42") != std::string::npos && ok.trace[1].effects.find("open object41") != std::string::npos,
          "a controller pickup signals the graph, a controller plate opens its mover, the gated exit is reached");

    Session session;
    Check(session.Load(kLev3DungeonMapId, census), "controller map loads");
    session.SetGates(plugin.gates);
    session.SetGameplay(plugin.gameplay());
    std::string problem;
    auto wrong = place;
    wrong.carrier = "object42";
    Check(!session.Apply(wrong, nullptr, &problem) && problem == "object45 must carry the plate", "a controller refusal rejects the step");
    wrong = place;
    wrong.spell = "spellflip";
    Check(!session.Apply(wrong, nullptr, &problem) && problem.find("moved with spelllev") != std::string::npos,
          "an owned baseProps plate still needs Wingardium");
    Check(!session.Apply({StepKind::touch, "object40", {}, 0, {}}, nullptr, &problem), "Harry cannot walk onto an owned class plate");
    Check(session.Apply(place) && session.Seen("mover:object41") && session.Seen("ctl:fake"), "controller keys and movers are progress");
    Session fork = session;  // copies the controller state too
    Check(fork.gameplay() && fork.gameplay() != session.gameplay(), "a copied session forks its controller");

    auto closing = plugin;
    closing.gameplay = [] { auto c = std::make_unique<FakeController>(); c->close_on_second_place = true; return c; };
    closing.route.insert(closing.route.begin() + 2, place);
    const auto closed = RunRoute(kLev3DungeonMapId, census, closing, options);
    Check(!closed.passed && Contains(closed.warnings, "needs mover:object41"),
          "a TriggerControl door the controller closes again blocks the gate behind it");

    auto travel = plugin;
    travel.gameplay = [] { auto c = std::make_unique<FakeController>(); c->travel_to = "lev3_pretroll"; return c; };
    const auto mismatch = RunRoute(kLev3DungeonMapId, census, travel, options);
    Check(mismatch.exit.reached && !mismatch.passed && Contains(mismatch.warnings, "map controller travel lev3_pretroll"),
          "the run fails when the controller's travel request disagrees with the exit");
    auto broken = plugin;
    broken.gameplay = [] { auto c = std::make_unique<FakeController>(); c->fail = true; return c; };
    const auto failed = RunRoute(kLev3DungeonMapId, census, broken, options);
    Check(!failed.passed && Contains(failed.warnings, "map controller: bank broken"), "controller problems fail the run");
}

// Map 17 Lev3_Dungeon: start to the Lev3_DungeonB exit through dungeon::Runtime.
void TestOwnedDungeon(const std::filesystem::path& root, const PluginRegistry& plugins) {
    const auto* row = FindQuestMap(kLev3DungeonMapId);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
    const auto result = RunMap(kLev3DungeonMapId, census, plugins);
    std::cout << "OWNED_PLAYTHROUGH map=17 exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev3_dungeonb" && result.exit.source == "cutscene5 ChangeLevel",
          "Lev3_Dungeon reaches CutScene5 ChangeLevel Lev3_DungeonB");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }) && result.warnings.empty(),
          "every Lev3_Dungeon route step is accepted, no warnings");
    for (const auto* step : {"touch cutscene2", "touch cutscene1", "place trigger9 spellflip", "place trigger11 spellflip",
                             "spell spelltrigger11 spellflip", "touch molly0", "spell spelltrigger8 spellflip",
                             "spell spelltrigger7 spellaloho", "spell spelltrigger5 spellaloho", "spell spelltrigger6 spellaloho",
                             "touch trigger24", "touch trigger10", "signal tut1gnome5", "touch wiggentreebark0",
                             "place trigger16 spelllev", "place trigger14 spelllev", "place trigger17 spelllev", "touch cutscene5"})
        Check(Contains(result.required_steps, std::string(". ") + step), step);
    Check(Contains(result.assumptions, "controller: house points applied -5") &&
          Contains(result.assumptions, "controller: travel flags set: bHasMoly, bHasBark") &&
          Contains(result.assumptions, "still missing for the next map: bHasDittany, bHasMucus") &&
          Contains(result.assumptions, "bridge relocation to (1506.7, -5191.1, -2262.0)") &&
          Contains(result.assumptions, "controller: travel request: lev3_dungeonb") &&
          Contains(result.assumptions, "restored into a fresh runtime at 4 savepoint(s)"),
          "dungeon::Runtime: -5 points, Moly and bark flags, CutMark9 landing, travel, four save-bank round trips");
    Check(Contains(result.optional_steps, "place trigger5") && Contains(result.optional_steps, "spell spelltrigger22"),
          "the Baron door and the dragon statue are off the critical path");

    // Direct controller checks on the owned map.
    Session session;
    Check(session.Load(kLev3DungeonMapId, census), "owned Lev3_Dungeon session");
    session.SetGates(plugins.Find(kLev3DungeonMapId)->gates);
    auto controller = DungeonController()();
    Check(controller->Load(census, nullptr), "owned dungeon controller");
    session.SetGameplay(std::move(controller));
    session.StartLevel();
    std::string problem;
    Check(!session.Apply({StepKind::touch, "dittany1", {}, 0, {}}, nullptr, &problem) && problem.find("not collectable") != std::string::npos,
          "the Dittany teaser cannot be picked up (bCollideActors=False)");
    Check(!session.Apply({StepKind::touch, "trigger16", {}, 0, {}}, nullptr, &problem) &&
          problem.find("needs mover:mover13") != std::string::npos, "the Wingpuzzle plates are behind the bark door Mover13");
    {
        // Without the route gates the plate refuses Harry on its class, not on a gate.
        Session ungated;
        Check(ungated.Load(kLev3DungeonMapId, census), "ungated owned Lev3_Dungeon session");
        auto ungated_controller = DungeonController()();
        Check(ungated_controller->Load(census, nullptr), "ungated owned dungeon controller");
        ungated.SetGameplay(std::move(ungated_controller));
        ungated.StartLevel();
        Check(!ungated.Apply({StepKind::touch, "trigger16", {}, 0, {}}, nullptr, &problem) &&
              problem.find("hpbase.baseprops") != std::string::npos, "Harry cannot press a Wingardium plate himself");
    }
    Check(!session.Apply({StepKind::place, "trigger5", {}, 0, {}}, nullptr, &problem) && problem.find("gate") != std::string::npos,
          "the Baron door is gated behind CutScene0");
    Check(session.Apply({StepKind::touch, "cutscene2", {}, 0, {}}) && session.Apply({StepKind::touch, "cutscene1", {}, 0, {}}) &&
          session.Seen("ctl:landed") && session.Seen("ctl:errand"), "lesson assigns the errand; the bridge drains the CutMark9 relocation");
    Step wrong{StepKind::place, "trigger11", "spellflip", 0, {}};
    wrong.carrier = "gridmover14";
    Check(!session.Apply(wrong, nullptr, &problem) && problem.find("gridmover14 is not relevant to trigger11") != std::string::npos,
          "bTT_CP_EventMustMatchTag: GridMover14 (Event Bob) does not count on the Judy trigger");

    const auto explored = Explore(kLev3DungeonMapId, census, {}, plugins.Find(kLev3DungeonMapId));
    Check(explored.passed, "the gated explorer also reaches the Lev3_Dungeon exit through the controller");
}

// A map runtime (boss controller) that hears cutscene tags first and wins its
// fight only after the scene armed it, then broadcasts the exit tag.
class FakeBoss final : public MapRuntime {
public:
    std::vector<std::string> OnTag(std::string_view tag) override {
        heard.emplace_back(tag);
        if (tag == "arm") { armed = true; return {"armed"}; }
        return {};
    }
    bool Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary, std::string& problem) override {
        if (action != "boss" || !armed) { problem = "boss not armed"; return false; }
        dispatch.push_back("Victory");
        summary = "won";
        return true;
    }
    [[nodiscard]] std::unique_ptr<MapRuntime> Clone() const override { return std::make_unique<FakeBoss>(*this); }
    std::vector<std::string> heard;
    bool armed = false;
};

void TestRuntime() {
    // Intro scene (load) triggers Arm; the runtime answers "armed", which opens a
    // mover; its Victory broadcast plays the exit scene.
    auto intro = Scene(60, "Intro", {{"Capture", "Trigger Arm", "Release"}}, false);
    intro.serialized_properties.push_back(Flag("bLevelLoadStarts", true));
    const auto census = Census({intro, Actor(61, "Engine.Mover", "Armed"),
        Scene(62, "Victory", {{"ChangeLevel Lev2_Inc_A.unr"}}, true)});
    MapPlugin plugin;
    plugin.map_id = kHogwartsGroundsMapId;
    plugin.runtime = [](const Hp1ActorVisualCensus&, std::string*) -> std::unique_ptr<MapRuntime> { return std::make_unique<FakeBoss>(); };
    plugin.route = {{StepKind::drive, "boss", {}, 0, "fight"}};
    plugin.gates = {{"object62", {"tag:victory"}}};
    const auto result = RunRoute(kHogwartsGroundsMapId, census, plugin);
    Check(result.passed && result.trace.size() == 1 && result.trace[0].accepted && Contains(result.required_steps, "drive boss"),
          "a drive step runs the map runtime and its broadcast reaches the exit scene");
    Check(Contains(result.assumptions, "map runtime drives boss"), "drive steps are recorded as runtime assumptions");

    Session session;
    Check(session.Load(kHogwartsGroundsMapId, census), "runtime map loads");
    session.SetRuntime(plugin.runtime(census, nullptr));
    session.SetGates(plugin.gates);
    session.StartLevel();
    const auto* boss = dynamic_cast<const FakeBoss*>(session.runtime());
    Check(boss && boss->armed && boss->heard == std::vector<std::string>{"arm"} && session.Seen("mover:object61"),
          "cutscene Trigger lines reach the runtime first and its answers reach the graph");
    Session fork = session;
    Check(fork.runtime() != nullptr && fork.runtime() != session.runtime(), "a copied session clones its runtime");
    std::string problem;
    Check(!session.Apply({StepKind::touch, "object62", {}, 0, "walk in"}, nullptr, &problem) && Contains({problem}, "gate"),
          "the exit scene cannot be walked into before the runtime's victory");

    auto broken = plugin;
    broken.runtime = [](const Hp1ActorVisualCensus&, std::string* error) -> std::unique_ptr<MapRuntime> {
        if (error) *error = "no boss";
        return nullptr;
    };
    const auto failed = RunRoute(kHogwartsGroundsMapId, census, broken);
    Check(!failed.loaded && Contains({failed.error}, "no boss"), "a runtime that fails to load fails the map");
    auto bare = plugin;
    bare.runtime = nullptr;
    Check(!RunRoute(kHogwartsGroundsMapId, census, bare).passed, "a drive step without a runtime is rejected");
}

// Map 20 Lev3_Troll: the plug-in drives the real troll::TrollChapter controller.
void TestOwnedTroll(const std::filesystem::path& root) {
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kLev3TrollMapId);
    Check(plugin && plugin->runtime && !plugin->route.empty(), "map 20 has a route plug-in with the troll controller");
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(FindSimMap(kLev3TrollMapId)->package_path));
    const auto result = RunMap(kLev3TrollMapId, census, plugins);
    std::cout << "OWNED_PLAYTHROUGH map=20 exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev3_quid2" && result.exit.source == "cutscene3 ChangeLevel",
          "Lev3_Troll reaches CutScene3 ChangeLevel Lev3_Quid2");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every Lev3_Troll route step is accepted");
    Check(result.cutscenes_run == 4, "CutScene0, CutScene1, CutScene5 (SayUseSpell) and CutScene3 all play");
    Check(Contains(result.required_steps, "drive chase") && Contains(result.required_steps, "drive fight"),
          "the chase and the washroom fight are both required for the exit");
    std::size_t doors = 0;
    for (const auto& t : result.trace)
        for (auto at = t.effects.find("->trolldoor"); at != std::string::npos; at = t.effects.find("->trolldoor", at + 1)) ++doors;
    Check(doors == 11, "the chase troll drops all 11 TrollDoor movers");

    // The fight is gated on CutScene1: without the chase nothing starts it.
    auto no_chase = *plugin;
    std::erase_if(no_chase.route, [](const Step& s) { return s.kind == StepKind::drive && s.target.starts_with("chase"); });
    RunOptions quick;
    quick.necessity = false;
    const auto stuck = RunRoute(kLev3TrollMapId, census, no_chase, quick);
    Check(!stuck.passed && Contains(stuck.warnings, "drive fight") && !stuck.blockers.empty(),
          "without the chase the fight never starts and the exit is blocked");

    // Death and retry: caught after the savepoint, restored, then completed.
    auto retry = *plugin;
    for (auto it = retry.route.begin(); it != retry.route.end(); ++it)
        if (it->kind == StepKind::touch && it->target == "savepoint1") {
            retry.route.insert(it + 1, {{StepKind::drive, "save", {}, 0, "savepoint1 checkpoint"},
                                        {StepKind::drive, "caught", {}, 0, "Harry stops and is clubbed; retry"}});
            break;
        }
    const auto retried = RunRoute(kLev3TrollMapId, census, retry, quick);
    for (const auto& w : retried.warnings) std::cout << "  RETRY WARNING " << w << '\n';
    Check(retried.passed && std::ranges::all_of(retried.trace, [](const auto& t) { return t.accepted; }),
          "a club death after savepoint1 restores the chase and the map still completes");

    // CutScene3 keeps bTouchStarts=True; the explorer (plug-in gates, no
    // runtime drives) must not walk into the exit.
    const auto explored = Explore(kLev3TrollMapId, census, quick, plugin);
    Check(!explored.passed && std::ranges::none_of(explored.trace, [](const auto& t) { return t.step.target == "cutscene3"; }),
          "the exit scene is not reachable by walking in");
    std::cout << "OWNED_PLAYTHROUGH=PASS map=20 lev3_troll\n";
}

// A runtime that owns event-less receivers (a sneak guard) hears the graph's
// actor_trigger effects; tags it returns reach the graph.
class FakeGuards final : public MapRuntime {
public:
    std::vector<std::string> OnTag(std::string_view) override { return {}; }
    std::vector<std::string> OnActorTrigger(std::int32_t reference, std::string_view name) override {
        triggered.push_back(reference);
        names.emplace_back(name);
        return {"GuardAwake"};
    }
    bool Drive(std::string_view, std::vector<std::string>&, std::string&, std::string& problem) override {
        problem = "no drive";
        return false;
    }
    [[nodiscard]] std::unique_ptr<MapRuntime> Clone() const override { return std::make_unique<FakeGuards>(*this); }
    std::vector<std::int32_t> triggered;
    std::vector<std::string> names;
};

void TestRuntimeActorTrigger() {
    auto intro = Scene(70, "Intro", {{"Capture", "Trigger WakeFilch", "Release"}}, false);
    intro.serialized_properties.push_back(Flag("bLevelLoadStarts", true));
    const auto census = Census({intro, Actor(71, "Hub4.SneakFilch", "WakeFilch"), Actor(72, "Engine.Mover", "GuardAwake"),
        Scene(73, "Exit", {{"ChangeLevel Lev2_Inc_A.unr"}}, true)});
    Session session;
    Check(session.Load(kHogwartsGroundsMapId, census), "guard map loads");
    session.SetRuntime(std::make_unique<FakeGuards>());
    session.SetGates({{"object73", {"mover:object72"}}});
    session.StartLevel();
    const auto* guards = dynamic_cast<const FakeGuards*>(session.runtime());
    Check(guards && guards->triggered == std::vector<std::int32_t>{71} && guards->names == std::vector<std::string>{"object71"},
          "a cutscene Trigger on an event-less sneak guard reaches the runtime's OnActorTrigger");
    Check(session.Seen("actor:object71") && session.Seen("tag:guardawake") && session.Seen("mover:object72"),
          "tags the runtime returns for an actor trigger reach the graph");
    std::string problem;
    Check(session.Apply({StepKind::touch, "object73", {}, 0, "exit"}, nullptr, &problem) && session.exit().reached,
          "the gate the runtime's answer opened lets Harry reach the exit");
}

// Map 23 Lev4_Sneak2: the plug-in drives the real sneak::Session controller.
void TestOwnedSneak2(const std::filesystem::path& root) {
    constexpr unsigned kMap = 23;
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kMap);
    Check(plugin && plugin->runtime && !plugin->route.empty(), "map 23 has a route plug-in with the sneak controller");
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(FindSimMap(kMap)->package_path));
    const auto result = RunMap(kMap, census, plugins);
    std::cout << "OWNED_PLAYTHROUGH map=23 exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev5_fluffy" && result.exit.source == "cutscene0 ChangeLevel",
          "Lev4_Sneak2 reaches CutScene0 ChangeLevel Lev5_Fluffy");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every Lev4_Sneak2 route step is accepted");
    Check(result.warnings.empty(), "Lev4_Sneak2 runs without warnings");
    for (const auto* step : {"drive patrol:bridge_norris1_cut@playerstart1", "spell spelltrigger9 spellaloho",
                             "spell spelltrigger8 spellaloho", "spell spelltrigger12 spellaloho", "touch trigger12",
                             "spell spelltrigger1 spellaloho", "place trigger3 spelllev", "place trigger5 spelllev",
                             "place trigger6 spelllev", "place trigger7 spelllev", "touch trigger17", "touch trigger22",
                             "touch trigger23", "touch trigger20", "touch cutscene0"})
        Check(Contains(result.required_steps, step), step);
    Check(Contains(result.assumptions, "cloak off") && Contains(result.assumptions, "cloak on") &&
              Contains(result.assumptions, "TakeAllBeans x1: 30 -> 5") && Contains(result.assumptions, "37 sneak triggers"),
          "the controller toggles the cloak off/on/off, takes 25 beans once and receives every sneak trigger");

    // Without Filch's patrol nothing plays CutScene2: the bridge door stays shut.
    auto no_patrol = *plugin;
    std::erase_if(no_patrol.route, [](const Step& s) { return s.kind == StepKind::drive && s.target.starts_with("patrol:"); });
    RunOptions quick;
    quick.necessity = false;
    const auto stuck = RunRoute(kMap, census, no_patrol, quick);
    Check(!stuck.passed && Contains(stuck.warnings, "spelltrigger9") && !stuck.blockers.empty(),
          "without the bridge patrol the map is blocked at the bridge door");

    // Three weights are not enough: CutScene16 (RoundRobin3's 4th call) arms the room-4 exit triggers.
    auto three = *plugin;
    std::erase_if(three.route, [](const Step& s) { return s.kind == StepKind::place && s.target == "trigger6"; });
    Check(!RunRoute(kMap, census, three, quick).passed, "all four room-4 weights are needed");

    // The explorer, with the plug-in's gates but no runtime drives, cannot shortcut to the exit.
    const auto explored = Explore(kMap, census, quick, plugin);
    Check(!explored.passed && std::ranges::none_of(explored.trace, [](const auto& t) { return t.step.target == "cutscene0"; }),
          "the exit is not reachable without the guard AI");
    std::cout << "OWNED_PLAYTHROUGH=PASS map=23 lev4_sneak2\n";
}

void TestOwned(const std::filesystem::path& root) {
    const auto plugins = DefaultPlugins();
    std::uint32_t stars = 0;
    for (unsigned id = 0; id <= 6; ++id) {
        const auto* row = FindQuestMap(id);
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
        RunOptions options;
        options.carried_stars = stars;
        options.game_root = root;
        const auto result = RunMap(id, census, plugins, options);
        stars = (CarriesStarsIn(id) ? stars : 0) + result.stars;
        std::cout << "OWNED_PLAYTHROUGH map=" << id << " exit=" << result.exit.stem << " via=" << result.exit.source
                  << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
                  << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
        for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
        for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
        Check(result.mode == "route" && result.passed && result.exit.stem == row->next_stem, "owned map reaches its retail exit");
        Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every authored route step is accepted");
        Check(!result.required_steps.empty(), "the route has graph-required steps");
        if (id == 1) Check(result.stars == 8, "Flipendo challenge collects all eight stars");
        if (id == 3) Check(result.stars == 6, "Charms class collects all six stars");
        if (id == 6) Check(result.stars == 5 && Contains(result.required_steps, "spellincendio"), "Inc_A needs Incendio and has five stars");
        if (id == 3) Check(Contains(result.required_steps, "signal #1200") && Contains(result.required_steps, "signal #3237") &&
                           Contains(result.required_steps, "place #1541 spelllev"),
                           "Charms: both lessons and the levitated WingOut block are graph-required");
        if (id == 5) Check(Contains(result.required_steps, "place trigger1 spelllev"), "HogFront: the fountain block plate is required");
        Check(std::ranges::none_of(result.trace, [](const auto& t) { return t.step.kind == StepKind::learn; }),
              "routes learn spells only through their lessons");
    }
    // One simulator, every campaign plug-in. Maps 0-28 each run their registered plug-in (route,
    // controller or runtime) from the owned install, carrying stars the way the campaign does, and
    // must reach the exit the campaign table names. Map 29 (Snapes_Office, the end) has no plug-in
    // yet and runs as an explorer preview.
    std::uint32_t carried = 0;
    unsigned passed = 0;
    for (unsigned id = 0; id < kQuestMaps.size(); ++id) {
        const auto* row = FindQuestMap(id);
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
        Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned campaign map census loads");
        RunOptions options;
        options.necessity = false;
        options.carried_stars = carried;
        options.game_root = root;
        const auto* plugin = plugins.Find(id);
        const auto result = RunMap(id, census, plugins, options);
        carried = (CarriesStarsIn(id) ? carried : 0) + result.stars;
        // dispatch steps no controller hook proves (no
        // runtime_proofs entry, no tag_runtime hearing them) are broadcast-only:
        // the run proves the graph from that tag to the exit, not the win.
        std::string broadcast_only;
        if (plugin && !plugin->tag_runtime)
            for (const auto& step : plugin->route)
                if (step.kind == StepKind::dispatch && !plugin->ProvesDispatch(step.target))
                    broadcast_only += (broadcast_only.empty() ? "" : ",") + step.target;
        std::cout << "OWNED_CAMPAIGN_PLAYTHROUGH map=" << id << " stem=" << result.map_stem << " plugin="
                  << (plugin ? plugin->name : std::string("(none)")) << " mode=" << result.mode << " exit=" << result.exit.stem
                  << " via=" << result.exit.source << " broadcast_only=" << (broadcast_only.empty() ? "-" : broadcast_only)
                  << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
        // Maps 2, 4, 6, 9, 14 and 16 joined 21, 24, 26 and 27; no
        // campaign route reaches its exit through an unproved broadcast.
        Check(broadcast_only.empty(), "every dispatch step of maps 0-29 is sent by a controller won from owned data");
        for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
        for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
        Check(plugin != nullptr && plugin->map_id == id, "every campaign map 0-29 registers a plug-in");
        // Snapes_Office has no next map: its end game returns to the front end
        // (startup.unr) through the credits, never through TriggerChangeLevel1.
        const std::string expected = id == kSnapesOfficeMapId ? std::string("startup") : std::string(row->next_stem);
        Check(result.loaded && result.passed && result.exit.reached && result.exit.stem == expected,
              "every campaign plug-in 0-29 reaches the exit its row names (29: the front end)");
        if (id == kSnapesOfficeMapId)
            Check(result.exit.source.find("end game") != std::string::npos, "Snapes_Office leaves through the end game, not TriggerChangeLevel1");
        ++passed;
    }
    Check(passed == kLastCampaignMapId + 1, "30 plug-ins (maps 0-29) reach their exits");
    std::cout << "OWNED_CAMPAIGN_PLAYTHROUGH=PASS plugins=" << passed << " maps=0-" << (passed - 1) << '\n';
    TestOwnedMap9(root, plugins);
    TestOwnedSneak2(root);
    TestOwnedTroll(root);
    TestOwnedDungeon(root, plugins);
    TestOwnedLev3Intro(root);
    TestOwnedQuidditchOne(root);
    TestOwnedFire2(root, plugins);
    std::cout << "OWNED_PLAYTHROUGH=PASS maps=0-29\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestCutscenes();
        TestRoute();
        TestExplorerAndBlockers();
        TestLessonsAndPlates();
        TestStarsCarry();
        TestRegistry();
        TestRuntimeProof();
        TestRuntimeActorTrigger();
        TestRuntime();
        TestController();
        TestNonCollidingTrigger();
        TestControllerHook();
        TestCreatureSpells();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_SIM_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_SIM_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
