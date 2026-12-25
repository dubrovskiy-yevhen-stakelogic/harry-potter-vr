// Map 10 (Lev2_HogFront_3) playthrough plug-in checks.
// Portable: the plug-in's shape, the simulator's row 10 against the HF3
// controller's constants, an HF3-shaped exit scene (ChangeLevel on the Cam
// track while Harry waits for a CutEnd nobody cues) and the dead Crabbe guard
// scene. With an install argument (or HPVR_TEST_HP1_DATA_ROOT) it drives the
// owned map from the on-load CutScene1 to CutScene3's ChangeLevel and checks
// the map controller's pieces the route relies on (the captured-walk touches,
// the dropped CutScene2, the exit stem):
//   hpvr_quest_playthrough_map10_tests "C:\Program Files\HP"
#include "hpvr/quest_hogfront3.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest;
using namespace hpvr::quest::playthrough;
using hpvr::wand::Hp1ActorVisual;
using hpvr::wand::Hp1ActorVisualCensus;
using hpvr::wand::Hp1ClassDefaultProperty;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Contains(const std::vector<std::string>& list, std::string_view text) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(text) != std::string::npos; });
}

Hp1ClassDefaultProperty Text(std::string name, std::string value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 6; p.text_value = std::move(value);
    p.text_value_serialized = true; p.array_index = index; return p;
}
Hp1ClassDefaultProperty CastSlot(std::int64_t slot, std::int32_t actor) {
    Hp1ClassDefaultProperty p; p.name = "Cast"; p.kind = 5; p.array_index = slot == 0 ? -1 : slot;
    p.object_reference = actor; p.object_reference_serialized = true; return p;
}
// A CutScene with one script per slot; a slot whose cast actor is 0 stays unbound.
Hp1ActorVisual Scene(std::int32_t ref, std::string name, const std::vector<std::pair<std::int32_t, std::vector<std::string>>>& slots) {
    Hp1ActorVisual scene;
    scene.actor_reference = ref;
    scene.qualified_class_name = "HPBase.CutScene";
    scene.object_name = std::move(name);
    scene.tag = "CutScene";
    for (std::size_t t = 0; t < slots.size(); ++t) {
        if (slots[t].first != 0) scene.serialized_properties.push_back(CastSlot(static_cast<std::int64_t>(t), slots[t].first));
        for (std::size_t i = 0; i < slots[t].second.size(); ++i)
            scene.serialized_properties.push_back(Text("Cast" + std::to_string(t) + "Script", slots[t].second[i],
                i == 0 ? -1 : static_cast<std::int64_t>(i)));
    }
    return scene;
}

void TestPortable() {
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kLev2HogFront3MapId);
    Check(plugin && plugin->map_id == 10 && !plugin->route.empty() && !plugin->auto_signal_actors,
          "map 10 ships an authored route, not an explorer hint");
    Check(plugin->route.back().kind == StepKind::touch && plugin->route.back().target == "cutscene3",
          "the HF3 route ends by walking into CutScene3");
    Check(std::ranges::none_of(plugin->route, [](const Step& s) {
              return s.kind == StepKind::learn || s.kind == StepKind::dispatch || s.kind == StepKind::signal ||
                  s.target == "cutscene2";
          }),
          "HF3 needs no runtime completion, broadcast or learn step and never touches the dead CutScene2");
    Check(plugin->gates.contains("cutscene3") && plugin->gates.at("cutscene3") == std::vector<std::string>{"scene:cutscene1"},
          "the exit waits for CutScene1 to release Harry");

    const auto* row = FindSimMap(10);
    Check(row && QuestLevelStem(row->package_path) == hogfront3::kStem && row->next_stem == hogfront3::kNextStem &&
              QuestLevelStem(hogfront3::kPackagePath) == hogfront3::kStem,
          "row 10 exits to the stem the HF3 controller expects");
    Check(MapSpells(10).contains("spellaloho"), "HF3 offers Alohomora for the fountain spellTrigger");
    Check(hogfront3::kMapId == 10, "the HF3 controller uses campaign id 10");

    // HF3-shaped CutScene3: Harry waits for CutEnd that no line cues; the Cam
    // track's ChangeLevel still fires (the Quest interpreter inserts cutend).
    Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    census.actors.push_back(Scene(707, "CutScene3", {
        {244, {"Capture", "Moveto HpLOC", "Waitfor CutEnd", "Release"}},
        {257, {"Capture", "Preface Target", "Sleep 0.8", "Changelevel lev2_fire2.unr", "Release"}},
    }));
    // HF3-shaped dead CutScene2: Harry and PotCam1 unbound, Crabbe waits for Actor0Start.
    census.actors.push_back(Scene(1265, "CutScene2", {
        {0, {"Capture", "Cue Actor0Start", "Release"}},
        {0, {"Capture", "Release"}},
        {426, {"Waitfor Actor0Start", "Talk literal line"}},
    }));
    const auto scripts = LoadCutsceneScripts(census);
    Check(scripts.size() == 2 && scripts[0].tracks.size() == 2 && scripts[1].tracks.size() == 1,
          "unbound cast slots run no track (retail handleCast)");
    const auto exit = RunCutscene(scripts[0]);
    Check(exit.completed && exit.change_level == "lev2_fire2", "CutScene3's Cam track reaches Changelevel lev2_fire2.unr");
    const auto dead = RunCutscene(scripts[1]);
    Check(!dead.completed && dead.change_level.empty() && dead.stuck_waits == std::vector<std::string>{"Actor0Start"},
          "the dead guard scene stops at Waitfor Actor0Start");

    MapPlugin route;
    route.map_id = 10;
    route.route = {{StepKind::touch, "cutscene2", {}, 0, "dead guard"}, {StepKind::touch, "cutscene3", {}, 0, "exit"}};
    RunOptions options;
    options.necessity = false;
    const auto result = RunRoute(10, census, route, options);
    Check(result.passed && result.exit.stem == "lev2_fire2" && result.expected_next == "lev2_fire2" &&
              result.exit.source == "cutscene3 ChangeLevel",
          "a CutScene3 touch reaches the row-10 exit even after the dead guard scene");
    Check(Contains(result.warnings, "cutscene2 stops at WAITFOR actor0start") || Contains(result.warnings, "WAITFOR"),
          "the simulator reports the dead guard's stuck WAITFOR");
}

void TestOwned(const std::filesystem::path& root) {
    const auto* row = FindSimMap(10);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev2_HogFront_3 census loads");
    const auto plugins = DefaultPlugins();
    const auto result = RunMap(10, census, plugins);
    std::cout << "OWNED_HOGFRONT3_PLAYTHROUGH exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " cutscenes=" << result.cutscenes_run << '/' << result.cutscenes
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& t : result.trace)
        std::cout << "  STEP " << (t.accepted ? "ok " : "REJECTED ") << t.step.target << ":" << t.effects << '\n';
    for (const auto& r : result.required_steps) std::cout << "  REQUIRED " << r << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed, "HF3 reaches its retail exit on the authored route");
    Check(result.exit.stem == "lev2_fire2" && result.exit.source == "cutscene3 ChangeLevel",
          "the exit is CutScene3's Changelevel lev2_fire2.unr");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every HF3 route step is accepted");
    Check(result.warnings.empty(), "no rejected step and no stuck WAITFOR on the HF3 route");
    Check(result.cutscenes == 3 && result.cutscenes_run == 2, "CutScene1 (on load) and CutScene3 play; CutScene2 never does");
    Check(result.required_steps.size() == 1 && Contains(result.required_steps, "touch cutscene3"),
          "only the CutScene3 touch is graph-required (nothing gates the exit)");
    Check(result.stars == 0, "HF3 places no stars");

    // The graph pieces the route relies on.
    Session session;
    std::string error;
    Check(session.Load(10, census, &error), "session loads HF3: " + error);
    const auto* one = session.graph().Find(session.Resolve("cutscene1"));
    const auto* two = session.graph().Find(session.Resolve("cutscene2"));
    const auto* three = session.graph().Find(session.Resolve("cutscene3"));
    Check(one && !one->touch_enabled, "CutScene1 only plays on level load (bTouchStarts=False)");
    Check(three && three->touch_enabled && three->active, "CutScene3 is an active, touchable scene");
    Check(two && two->touch_enabled, "CutScene2 is touchable in the graph (the port drops it at load)");
    session.StartLevel();
    Check(session.Seen("scene:cutscene1"), "CutScene1 plays from StartLevel");
    std::string effects, problem;
    Check(session.Apply({StepKind::touch, "trigger0", {}, 0, {}}, &effects, &problem) &&
              session.Seen("mover:mover13") && session.Seen("mover:mover14"),
          "Trigger0 (chasegate) swings both gate movers: " + effects + problem);

    // The map controller: profile, exit stem, captured-walk touches, dead scene.
    const auto profile = hogfront3::Inspect(census);
    Check(profile.valid, "HF3 controller profile: " + profile.error);
    Check(profile.exit_stem == row->next_stem && profile.exit.name == "cutscene3",
          "the controller's exit is CutScene3 to the row-10 next stem");
    Check(profile.opening.name == "cutscene1" && profile.dead_guard.name == "cutscene2",
          "the controller plays CutScene1 on load and drops CutScene2");
    const auto walk = hogfront3::OpeningWalkTouches(census, profile);
    std::vector<std::string> walk_names;
    for (const auto& w : walk) walk_names.push_back(w.name);
    const auto& route = plugins.Find(10)->route;
    Check(walk_names == std::vector<std::string>{route[0].target, route[1].target},
          "the captured-walk touches are exactly the route's first two steps, in order");
    std::cout << "OWNED_HOGFRONT3=PASS\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPortable();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP10_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP10_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
