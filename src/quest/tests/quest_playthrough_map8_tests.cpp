// Map 8 (Lev2_HogFront_2) playthrough plug-in checks.
// Portable: the plug-in's shape, the simulator's campaign rows against the
// tree's kQuestMaps, and an HF2-shaped CutScene5 (trailing-space and
// mixed-case cue names) run by both the simulator and the Quest interpreter's
// key rule (dialogue::CueKey). With an install argument (or
// HPVR_TEST_HP1_DATA_ROOT) it drives the owned map from start to the
// CutScene5 ChangeLevel and checks the map controller's exit decision:
//   hpvr_quest_playthrough_map8_tests "C:\Program Files\HP"
#include "hpvr/quest_hogfront2.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <set>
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
bool Contains(const std::vector<std::string>& list, std::string_view text) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(text) != std::string::npos; });
}
std::string Fold(std::string_view text) {
    std::string out(text);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return out;
}
std::pair<std::string, std::string> Split(std::string_view line) {
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
    const auto space = line.find_first_of(" \t");
    if (space == std::string_view::npos) return {Fold(line), {}};
    return {Fold(line.substr(0, space)), std::string(line.substr(space + 1))};
}
// The Quest interpreter releases a WAITFOR when CueKey(wait) was cued
// (quest_scene.cpp AdvanceIntroCutscene). True when every wait of the scene
// has a matching CUE under that rule.
bool ControllerCuesMatch(const CutsceneScript& scene, std::string* missing) {
    std::set<std::string> cues;
    for (const auto& track : scene.tracks)
        for (const auto& line : track)
            if (const auto [op, arg] = Split(line); op == "cue") cues.insert(dialogue::CueKey(arg));
    for (const auto& track : scene.tracks)
        for (const auto& line : track)
            if (const auto [op, arg] = Split(line); op == "waitfor" && !cues.contains(dialogue::CueKey(arg))) {
                if (missing) *missing = arg;
                return false;
            }
    return true;
}

Hp1ClassDefaultProperty Text(std::string name, std::string value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 6; p.text_value = std::move(value);
    p.text_value_serialized = true; p.array_index = index; return p;
}
Hp1ClassDefaultProperty CastSlot(std::int64_t slot, std::int32_t actor) {
    Hp1ClassDefaultProperty p; p.name = "Cast"; p.kind = 5; p.array_index = slot == 0 ? -1 : slot;
    p.object_reference = actor; p.object_reference_serialized = true; return p;
}

void TestPortable() {
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kLev2HogFront2MapId);
    Check(plugin && plugin->map_id == 8 && !plugin->route.empty() && !plugin->auto_signal_actors,
          "map 8 ships an authored route, not an explorer hint");
    Check(plugin->route.back().kind == StepKind::touch && plugin->route.back().target == "cutscene5",
          "the HF2 route ends by walking into CutScene5");
    Check(std::ranges::none_of(plugin->route, [](const Step& s) {
              return s.kind == StepKind::learn || s.kind == StepKind::dispatch || s.kind == StepKind::signal;
          }),
          "HF2 needs no runtime completion, broadcast or learn step");

    // The simulator's own rows must agree with the tree's campaign table wherever it has the id.
    for (const auto& row : kSimCampaign)
        if (const auto* map = FindQuestMap(row.id))
            Check(QuestLevelStem(map->package_path) == QuestLevelStem(row.package_path), "simulator rows match kQuestMaps");
    Check(SimMap(8) && SimMap(8)->next_stem == hogfront2::kExitStem &&
              QuestLevelStem(SimMap(8)->package_path) == hogfront2::kStem,
          "row 8 exits to the stem the HF2 controller expects");
    Check(MapSpells(8).contains("spellaloho") && MapSpells(8).contains("spellflip"),
          "HF2 offers Alohomora for the fountain spellTrigger");

    // HF2-shaped exit scene: "CUE RonVoice " (trailing blank) and "Waitfor Badguys" against "Cue BadGuys".
    Hp1ActorVisual scene;
    scene.actor_reference = 895;
    scene.qualified_class_name = "HPBase.CutScene";
    scene.object_name = "CutScene5";
    scene.tag = "CutScene";
    const std::vector<std::vector<std::string>> tracks{
        {"Capture", "Waitfor WatchNev", "Waitfor BadGuys", "Waitfor HarryMove", "Cue CutEnd", "Release", "ChangeLevel Lev2_RemChase.unr"},
        {"CUE RonVoice "},
        {"Waitfor Badguys", "Cue HarryMove"},
        {"Waitfor RonVoice ", "Say 121RonA5", "Cue WatchNev", "Cue BadGuys"},
    };
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        scene.serialized_properties.push_back(CastSlot(static_cast<std::int64_t>(t), 900 + static_cast<std::int32_t>(t)));
        for (std::size_t i = 0; i < tracks[t].size(); ++i)
            scene.serialized_properties.push_back(Text("Cast" + std::to_string(t) + "Script", tracks[t][i],
                i == 0 ? -1 : static_cast<std::int64_t>(i)));
    }
    Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    census.actors = {scene};
    const auto scripts = LoadCutsceneScripts(census);
    Check(scripts.size() == 1, "synthetic CutScene5 loads");
    const auto run = RunCutscene(scripts[0]);
    Check(run.completed && run.change_level == "lev2_remchase", "the simulator folds HF2's cue names and reaches ChangeLevel");
    std::string missing;
    Check(ControllerCuesMatch(scripts[0], &missing), "dialogue::CueKey releases every HF2-style WAITFOR");
    Check(dialogue::CueKey("Badguys") == dialogue::CueKey("BadGuys "), "CueKey trims and folds");
    MapPlugin route;
    route.map_id = 8;
    route.route = {{StepKind::touch, "cutscene5", {}, 0, "exit"}};
    RunOptions options;
    options.necessity = false;
    const auto result = RunRoute(8, census, route, options);
    Check(result.passed && result.exit.stem == "lev2_remchase" && result.expected_next == "lev2_remchase",
          "a CutScene5 touch reaches the row-8 exit");
}

void TestOwned(const std::filesystem::path& root) {
    const auto* row = SimMap(8);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev2_HogFront_2 census loads");
    const auto plugins = DefaultPlugins();
    const auto result = RunMap(8, census, plugins);
    std::cout << "OWNED_HOGFRONT2_PLAYTHROUGH exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " cutscenes=" << result.cutscenes_run << '/' << result.cutscenes
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed, "HF2 reaches its retail exit on the authored route");
    Check(result.exit.stem == "lev2_remchase" && result.exit.source == "cutscene5 ChangeLevel",
          "the exit is CutScene5's ChangeLevel Lev2_RemChase.unr");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every HF2 route step is accepted");
    Check(result.warnings.empty(), "no rejected step and no stuck WAITFOR on HF2");
    Check(result.cutscenes == hogfront2::kCutscenes && result.cutscenes_run == hogfront2::kCutscenes,
          "all four HF2 cutscenes play (CutScene4 on load, 0, 1 and 5 on touch)");
    Check(result.required_steps.size() == 1 && Contains(result.required_steps, "touch cutscene5"),
          "only the CutScene5 touch is graph-required (nothing gates the exit)");
    Check(result.stars == 0, "HF2 places no stars");

    // The map controller's pieces the route relies on.
    Session session;
    std::string error;
    Check(session.Load(8, census, &error), "session loads HF2");
    const auto* five = session.graph().Find(session.Resolve("cutscene5"));
    const auto* one = session.graph().Find(session.Resolve("cutscene1"));
    const auto* four = session.graph().Find(session.Resolve("cutscene4"));
    Check(five && five->touch_enabled && five->active && five->once, "CutScene5 is an active, touchable play-once scene");
    Check(one && one->touch_enabled && !one->once && grounds_profile::ReplaysNonOnceScenes(8),
          "CutScene1 (bPlayOnce=False) stays replayable in the graph and in the HF2 runtime profile");
    Check(four && !four->touch_enabled, "CutScene4 only plays on level load (bTouchStarts=False)");
    for (const auto& scene : session.cutscenes()) {
        std::string missing;
        if (!ControllerCuesMatch(scene, &missing)) {
            std::cout << "  CUE MISMATCH " << scene.object_name << " WAITFOR '" << missing << "'\n";
            Check(false, "every HF2 WAITFOR is released under the Quest interpreter's CueKey rule");
        }
        for (const auto& track : scene.tracks)
            for (const auto& line : track)
                if (const auto [op, arg] = Split(line); op == "changelevel") {
                    const auto decision = hogfront2::ResolveLevelExit(arg);
                    Check(scene.object_name == "cutscene5" && decision.stem == row->next_stem,
                          "the controller resolves CutScene5's ChangeLevel to the row-8 next stem");
                    Check(decision.action == hogfront2::ExitAction::end_notice || IsShippedQuestMap(decision.map_id),
                          "the controller ends at the end notice while Lev2_RemChase is unshipped");
                }
    }
    Check(HasGroundsRuntime(8) && IsWalkingSpellMap(8),
          "HF2 runs on the grounds runtime, so a ChangeLevel line completes the challenge and requests the exit");
    std::cout << "OWNED_HOGFRONT2=PASS\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPortable();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP8_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP8_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
