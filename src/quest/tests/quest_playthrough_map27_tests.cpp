// Campaign map 27 Lev5_Chess in the headless playthrough simulator.
// Portable: the runtime-proof mechanism on a synthetic minigame map (a dispatch
// step backed by a proof is accepted only when the proof passes and names that
// tag). Owned (argument or HPVR_TEST_HP1_DATA_ROOT; the install is only read):
// the authored route reaches CutScene2 `changelevel lev5_final`, the chess
// runtime clears the owned board from both entry columns in 3 moves, a losing
// line kills Harry without the exit, and the briefing gate holds.
#include "hpvr/quest_maps.h"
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
Hp1ClassDefaultProperty Flag(std::string name, bool value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 3; p.boolean_value = value;
    p.boolean_value_serialized = true; return p;
}
Hp1ClassDefaultProperty CastSlot(std::int32_t actor) {
    Hp1ClassDefaultProperty p; p.name = "Cast"; p.kind = 5; p.object_reference = actor;
    p.object_reference_serialized = true; p.text_value = "cast0"; p.text_value_serialized = true; return p;
}

// A board actor with Event Win and a trigger-only exit scene tagged Win.
Hp1ActorVisualCensus MinigameMap() {
    Hp1ActorVisual board;
    board.actor_reference = 10; board.qualified_class_name = "Hub5.ChessBoard"; board.object_name = "Board";
    board.tag = "ChessBoard"; board.event = "Win";
    Hp1ActorVisual scene;
    scene.actor_reference = 11; scene.qualified_class_name = "HPBase.CutScene"; scene.object_name = "ExitScene";
    scene.tag = "Win";
    scene.serialized_properties = {Flag("bTouchStarts", false), CastSlot(900), Text("Cast0Script", "changelevel lev5_final")};
    Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    census.actors = {board, scene};
    return census;
}

void TestProofMechanism() {
    const auto census = MinigameMap();
    MapPlugin plugin;
    plugin.map_id = kLev5ChessMapId;
    plugin.name = "synthetic minigame";
    plugin.route = {{StepKind::dispatch, "Win", {}, 0, "minigame won"}};
    RunOptions options;
    options.necessity = false;

    auto passing = plugin;
    unsigned calls = 0;
    passing.runtime_proofs["win"] = [&calls](const Hp1ActorVisualCensus& c, std::string_view tag, std::string& detail) {
        ++calls;
        detail = "played " + std::to_string(c.actors.size()) + " actors for " + std::string(tag);
        return true;
    };
    const auto ok = RunRoute(kLev5ChessMapId, census, passing, options);
    Check(ok.passed && ok.exit.stem == "lev5_final" && calls == 1, "a passing proof lets the broadcast reach the exit");
    Check(Contains(ok.assumptions, "runtime proof win: played 2 actors for win"), "the proof detail is reported");

    auto failing = plugin;
    failing.runtime_proofs["win"] = [](const Hp1ActorVisualCensus&, std::string_view, std::string& detail) {
        detail = "board not cleared";
        return false;
    };
    const auto blocked = RunRoute(kLev5ChessMapId, census, failing, options);
    Check(!blocked.passed && !blocked.exit.reached, "a failing proof blocks the broadcast");
    Check(Contains(blocked.warnings, "runtime proof for win failed: board not cleared"), "the failing proof is named");

    // The explorer tries runtime events through the same proof.
    auto explorer = failing;
    explorer.route.clear();
    explorer.runtime_events = {"win"};
    Check(!Explore(kLev5ChessMapId, census, options, &explorer).passed, "the explorer cannot bypass a failing proof");
    explorer.runtime_proofs = passing.runtime_proofs;
    Check(Explore(kLev5ChessMapId, census, options, &explorer).passed, "the explorer passes through a passing proof");

    // Without a census (no owned Hub5 pieces) the chess runtime proof fails cleanly.
    const auto empty = PlayChessBoard(census, 3);
    Check(!empty.won && empty.error.find("LoadMapSetup") != std::string::npos, "no chess pieces: no win");
}

void TestOwned(const std::filesystem::path& root) {
    const auto* row = FindSimMap(kLev5ChessMapId);
    Check(row && row->next_stem == "lev5_final", "row 27 leads to lev5_final");
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "Lev5_Chess census loads");

    // The chess runtime on the owned layout, from both entry columns.
    for (const int column : {3, 4}) {
        const auto run = PlayChessBoard(census, column);
        std::cout << "CHESS_PROOF " << run.Summary() << '\n';
        Check(run.board_object == "chessboard0" && run.pieces == 8 && run.exit_event == "exitcutscene",
              "ChessBoard0 with 8 pieces and Event ExitCutscene");
        Check(run.entry_square == "(" + std::to_string(column) + ",7)", "Harry enters on the board's north row");
        Check(run.won && !run.harry_died && run.moves.size() == 3 && run.explosions == 8,
              "shortest win: 3 moves, all 8 pieces explode");
        Check(run.dispatched.size() == 1 && run.dispatched.front() == "exitcutscene", "ExitCutscene fires once");
        Check(!run.locked_after && run.rejected_presses == 0, "walking restored after the win; no rejected press");
        Check(run.popups == 1, "ingame_help_25 popup once (iWait)");
    }
    // Winning lines: (3,7) +X,+X-Y,+X-Y and (4,7) +X,-Y,+X-Y.
    Check(PlayChessBoard(census, 3).moves == std::vector<int>{0, 7, 7}, "column 3 line matches the known winning line");
    Check(PlayChessBoard(census, 4).moves == std::vector<int>{0, 6, 7}, "column 4 line matches the known winning line");

    // -Y to (3,6), then +X next to both kings: KingBlack (closest) strikes Harry; no exit.
    const std::vector<int> losing{6, 0};
    const auto lost = PlayChessBoard(census, 3, &losing);
    std::cout << "CHESS_LOSS " << lost.Summary() << '\n';
    Check(lost.harry_died && !lost.won && lost.dispatched.empty(), "a losing line kills Harry and never fires ExitCutscene");
    // An occupied square is rejected without spending the turn (the line stops there).
    const std::vector<int> blocked{6, 6};
    const auto refused = PlayChessBoard(census, 3, &blocked);
    Check(!refused.won && !refused.harry_died && refused.moves.size() == 1 && refused.error == "scripted move -Y is blocked",
          "a move onto KingWhite (3,5) is refused");

    // The authored route.
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kLev5ChessMapId);
    Check(plugin && !plugin->route.empty(), "map 27 has an authored route");
    const auto result = RunMap(kLev5ChessMapId, census, plugins);
    std::cout << FormatReport({result});
    Check(result.mode == "route" && result.passed, "Lev5_Chess route passes");
    Check(result.exit.stem == "lev5_final" && result.exit.source == "cutscene2 ChangeLevel", "exit is CutScene2 changelevel lev5_final");
    Check(result.cutscenes_run == 3 && result.warnings.empty(), "CutScene0, 1 and 2 play; no warnings");
    Check(Contains(result.required_steps, "touch cutscene1") && Contains(result.required_steps, "dispatch exitcutscene"),
          "the briefing and the chess win are required");
    Check(Contains(result.assumptions, "runtime proof exitcutscene: chess::Session"), "the chess proof backs the broadcast");

    // Briefing gate: the board cannot be won before CutScene1.
    auto ungated = *plugin;
    ungated.route.erase(std::ranges::find_if(ungated.route, [](const Step& s) { return s.target == "cutscene1"; }));
    RunOptions options;
    options.necessity = false;
    const auto gated = RunRoute(kLev5ChessMapId, census, ungated, options);
    Check(!gated.passed && Contains(gated.warnings, "exitcutscene is behind a gate: needs scene:cutscene1"),
          "the board lies past the CutScene1 briefing");

    // The board is never a touch trigger: touching it does nothing in the graph.
    auto touch_board = *plugin;
    touch_board.route = {{StepKind::touch, "cutscene1", {}, 0, ""}, {StepKind::touch, "chessboard0", {}, 0, ""}};
    const auto touched = RunRoute(kLev5ChessMapId, census, touch_board, options);
    Check(!touched.passed && Contains(touched.warnings, "chessboard0 is trigger-only"), "ChessBoard0 is not a touch trigger");

    // The explorer reaches the exit only through the same proof.
    const auto explored = Explore(kLev5ChessMapId, census, options, plugin);
    Check(explored.passed && explored.exit.stem == "lev5_final", "explorer reaches lev5_final through the chess proof");
    std::cout << "OWNED_PLAYTHROUGH=PASS map=27\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestProofMechanism();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        else std::cout << "SKIP owned Lev5_Chess (no install)\n";
        std::cout << "PLAYTHROUGH_MAP27_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP27_TESTS=FAIL " << error.what() << " (after " << checks << " checks)\n";
        return 1;
    }
}
