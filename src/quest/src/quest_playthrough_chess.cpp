// Playthrough plug-in for campaign map 27, Lev5_Chess (wizard chess).
//
// Retail critical path: CutScene0 plays on load (Hermione sends Harry on, Ron is teleported off
// the board), Trigger1 silences the music in the corridor, savepoint0 saves before the board,
// CutScene1 (touch, CT_Box at the board entrance) is the briefing and triggers ChessStartMusic,
// WarnTrigger0 on square (3,7) shows ingame_help_25, then Harry touches Hub5.ChessBoard0. The
// board is not an event-graph trigger (it is an actor node with Event ExitCutscene): its runtime,
// quest::chess (Controller / Session), plays the game and fires ExitCutscene only when every
// piece is gone. CutScene2 (Tag ExitCutscene, trigger-start) then runs `changelevel lev5_final`.
//
// The ExitCutscene broadcast is backed by a runtime proof: the plug-in loads the
// board and the 8 pieces from the owned census with chess::LoadMapSetup and plays
// chess::Session frame by frame, entering from the corridor on both entry
// columns, pointing the wand ray at the next square of the shortest win and
// pulling the trigger. The step is accepted only if that session clears the
// board without killing Harry and dispatches exactly the broadcast tag, once.
#include "hpvr/quest_chess_map.h"
#include "hpvr/quest_chess_session.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cstdio>

namespace hpvr::quest::playthrough {
namespace {
std::string FoldText(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
const char* DirectionName(int direction) {
    static constexpr const char* kNames[8] = {"+X", "+X+Y", "+Y", "-X+Y", "-X", "-X-Y", "-Y", "+X-Y"};
    return kNames[direction & 7];
}
}  // namespace

std::string ChessRunProof::Moves() const {
    std::string text;
    for (const auto m : moves) text += (text.empty() ? "" : ",") + std::string(DirectionName(m));
    return "[" + text + "]";
}

ChessRunProof PlayChessBoard(const wand::Hp1ActorVisualCensus& census, int entry_column,
                             const std::vector<int>* scripted_moves) {
    ChessRunProof proof;
    proof.entry_column = entry_column;
    std::string error;
    const auto setup = chess::LoadMapSetup(census, &error);
    if (!setup) { proof.error = "chess::LoadMapSetup: " + error; return proof; }
    proof.board_object = setup->board.Valid() ? "" : "invalid";
    for (const auto& actor : census.actors)
        if (actor.actor_reference == setup->board_reference) proof.board_object = FoldText(actor.object_name);
    proof.pieces = static_cast<unsigned>(setup->pieces.size());
    proof.exit_event = FoldText(setup->exit_event);
    chess::Session session(setup->board, setup->pieces, setup->exit_event);
    if (!session.healthy()) { proof.error = "chess::Session rejected the owned layout"; return proof; }

    const auto& board = setup->board;
    // Harry walks in from the corridor (CutScene1 sits at y ~4111, north of the
    // board) along the entry column's centre line, toward -Y.
    const auto lane = board.Centre({entry_column, chess::kBoardSize - 1});
    std::array<float, 3> harry{lane[0], board.centre_y + board.radius + 150.0F, board.centre_z + 40.0F};
    constexpr float kFrame = 1.0F / 30.0F;
    constexpr float kWalkSpeed = 200.0F;  // uu/s, any approach speed works: the board centres Harry.
    std::size_t scripted_index = 0;
    std::optional<int> planned;
    bool trigger = false;
    int after_win = 0;
    for (int frame_index = 0; frame_index < 30 * 900; ++frame_index) {
        const auto& controller = session.controller();
        chess::FrameInput input{kFrame, harry, std::nullopt, false};
        if (controller.phase() == chess::Phase::harry_turn) {
            if (!planned) {
                if (scripted_moves) {
                    if (scripted_index >= scripted_moves->size()) { proof.error = "scripted moves ran out"; break; }
                    planned = (*scripted_moves)[scripted_index++];
                    if (chess::CheckHarryMove(controller.slots(), controller.harry_square(), *planned) != chess::MoveCheck::ok) {
                        proof.error = "scripted move " + std::string(DirectionName(*planned)) + " is blocked";
                        break;
                    }
                } else {
                    const auto win = chess::ShortestWin(controller.slots(), controller.harry_square());
                    if (!win || win->empty()) { proof.error = "no winning line from this position"; break; }
                    planned = win->front();
                }
            }
            // Point the wand from chest height at the centre of the chosen square.
            const auto& at = controller.harry_position();
            const auto target = board.Centre(chess::Step(controller.harry_square(), *planned));
            const std::array<float, 3> origin{at[0], at[1], board.centre_z + 120.0F};
            input.wand = chess::Ray{origin, {target[0] - origin[0], target[1] - origin[1], board.centre_z - origin[2]}};
            trigger = !trigger;  // press, release, press...: the selector commits on the rising edge
            input.trigger = trigger;
        }
        const auto before = controller.phase();
        const auto frame = session.Update(input);
        proof.seconds += kFrame;
        if (before == chess::Phase::inactive && controller.phase() != chess::Phase::inactive)
            proof.entry_square = "(" + std::to_string(controller.harry_square().x) + "," +
                std::to_string(controller.harry_square().y) + ")";
        if (before == chess::Phase::harry_turn && controller.phase() != chess::Phase::harry_turn && planned) {
            proof.moves.push_back(*planned);
            planned.reset();
        }
        if (frame.rejected) ++proof.rejected_presses;
        if (frame.popup) ++proof.popups;
        for (const auto& tag : frame.dispatch) proof.dispatched.push_back(FoldText(tag));
        for (const auto& cue : frame.audio)
            if (cue.sound.find("explode") != std::string_view::npos) ++proof.explosions;
        if (frame.request_death) { proof.harry_died = true; break; }
        if (frame.finished) proof.won = true;
        if (controller.phase() == chess::Phase::inactive) harry[1] -= kWalkSpeed * kFrame;
        else if (frame.anchor) harry = *frame.anchor;
        // Keep ticking 2 s after the win: a second ExitCutscene would show up here.
        if (proof.won && ++after_win > 60) break;
        if (harry[1] < board.centre_y - board.radius - 200.0F) { proof.error = "Harry walked past the board without a touch"; break; }
    }
    proof.harry_turns = static_cast<unsigned>(session.controller().harry_turns());
    proof.locked_after = session.controller().player_locked();
    if (!proof.won && proof.error.empty() && !proof.harry_died) proof.error = "the game did not finish within 900 s";
    return proof;
}

std::string ChessRunProof::Summary() const {
    char seconds_text[32];
    std::snprintf(seconds_text, sizeof seconds_text, "%.1f", seconds);
    std::string text = "column " + std::to_string(entry_column) + " enters " + entry_square + ": " +
        (won ? "board cleared" : harry_died ? "Harry killed" : "not finished (" + error + ")") + " after " +
        std::to_string(moves.size()) + " moves " + Moves() + ", " + std::to_string(explosions) + " piece explosions, " +
        seconds_text + " s";
    if (!dispatched.empty()) {
        text += ", dispatches";
        for (const auto& tag : dispatched) text += " " + tag;
    }
    return text;
}

MapPlugin Lev5ChessPlugin() {
    MapPlugin p;
    p.map_id = kLev5ChessMapId;
    p.name = "Lev5_Chess wizard chess";
    p.route = {
        // CutScene0 (bLevelLoadStarts) runs in StartLevel: Hermione's RonTroll4 line, Ron teleported to CutMark4.
        {StepKind::touch, "trigger1", {}, 0, "corridor before the board: MU2 silences the level song"},
        {StepKind::touch, "savepoint0", {}, 0, "checkpoint by the corridor east wall (optional: a chess death reloads it only if touched)"},
        {StepKind::touch, "cutscene1", {}, 0, "board entrance briefing (Ron hurt, Hermione RonChess23-27); triggers ChessStartMusic"},
        {StepKind::touch, "warntrigger0", {}, 0, "square (3,7): ingame_help_25 marker help"},
        {StepKind::dispatch, "exitcutscene", {}, 0,
         "Hub5.ChessBoard0 touched; quest::chess clears all 8 pieces and fires its Event ExitCutscene (CutScene2)"},
    };
    // The board lies past the CutScene1 volume: the BlockAll gap on the board's
    // north edge (x ~ +-128) is the only way in, and CutScene1 (CT_Box r150 at
    // (1,4111)) spans it. WarnTrigger0 sits on the board's first row.
    p.gates = {
        {"warntrigger0", {"scene:cutscene1"}},
        {"exitcutscene", {"scene:cutscene1"}},
    };
    p.runtime_proofs["exitcutscene"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view tag,
                                          std::string& detail) {
        bool ok = true;
        for (const int column : {3, 4}) {
            const auto run = PlayChessBoard(census, column);
            detail += (detail.empty() ? "" : "; ") + run.Summary();
            const bool once = run.dispatched.size() == 1 && run.dispatched.front() == tag;
            if (!run.won || run.harry_died || !once || run.locked_after || run.pieces != 8) {
                ok = false;
                if (run.won && !once) detail += " (expected exactly one " + std::string(tag) + ")";
                if (run.locked_after) detail += " (player still locked after the win)";
            }
        }
        detail = "chess::Session on the owned ChessBoard0 layout: " + detail;
        return ok;
    };
    p.runtime_events = {"exitcutscene"};  // the explorer goes through the same proof
    p.notes = {
        "CutScene1 is touch-start and plays once; CutScene2 is trigger-start only, so it can play only after the board's Event.",
        "The chess game itself is quest::chess (Controller/Session), proven by the runtime proof on the ExitCutscene step; "
        "the event graph sees ChessBoard0 only as an actor node with Event exitcutscene (never a touch trigger).",
        "Trigger0 (TT_ClassProximity Tut1Ron, Event MU1) is dead in retail: Ron's scripted path never reaches it.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
