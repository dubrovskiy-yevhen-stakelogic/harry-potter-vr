#pragma once

// One-call-per-frame facade over the chess controller, VR selector and piece
// presentation. The scene runtime converts its player rig / wand into Unreal
// units, calls Update, and applies the returned frame (rig anchor, draws,
// sounds, map-event dispatch, popup, death request). No engine types here.

#include "hpvr/quest_chess.h"
#include "hpvr/quest_chess_fx.h"
#include "hpvr/quest_chess_input.h"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::chess {

struct FrameInput {
    float seconds{};
    std::array<float, 3> harry{};      // player feet, Unreal units
    std::optional<Ray> wand;           // pointing ray, Unreal units
    bool trigger{};                    // select/confirm button held
};

struct PieceDraw {
    int slot{};
    std::string mesh;
    std::string_view animation;
    std::array<float, 3> position{};
    std::int32_t yaw_units{};
    bool focused{};  // the piece whose turn it is (VR stand-in for the CutState camera)
    bool trail{};
};

struct Popup {
    std::string_view key;
    float seconds{};
};

struct Frame {
    bool player_locked{};                         // block locomotion, jump and spells
    std::optional<std::array<float, 3>> anchor;   // where Harry's rig must stand
    std::vector<Highlight> highlights;            // only during Harry's turn
    std::optional<int> hovered;
    bool hovered_valid{};
    bool rejected{};                              // pressed on a blocked square
    std::vector<PieceDraw> pieces;                // living pieces only
    std::vector<AudioCue> audio;
    // explode() positions this frame (ChessExplo burst; the chunks stay in presentation()).
    std::vector<std::array<float, 3>> explosions;
    std::vector<std::string> dispatch;            // MapEventGraph::Dispatch tags
    std::optional<Popup> popup;
    bool request_death{};                         // start faint + reload, once
    bool finished{};                              // board cleared: restore walking
};

class Session {
public:
    Session() = default;
    Session(BoardGeometry board, std::vector<PieceSetup> pieces, std::string exit_event, ChessTuning tuning = {},
            std::uint32_t seed = 0x9e3779b9U)
        : controller_(board, pieces, std::move(exit_event), tuning), presentation_(seed) {}

    [[nodiscard]] bool healthy() const { return controller_.healthy(); }
    [[nodiscard]] const Controller& controller() const { return controller_; }

    void SetEntrySquares(std::span<const Square> squares) { controller_.SetEntrySquares(squares); }

    // After the reload (or a retry) the board is authored again.
    void Reset() {
        controller_.Reset();
        presentation_.Reset();
        selector_.Reset();
    }

    Frame Update(const FrameInput& in) {
        Frame frame;
        if (!controller_.healthy()) return frame;
        if (controller_.phase() == Phase::inactive) controller_.Touch(in.harry);
        const auto& board = controller_.board();
        if (controller_.phase() == Phase::harry_turn) {
            const auto harry = controller_.harry_square();
            std::optional<int> pointed;
            if (in.wand) pointed = PointedDirection(board, harry, *in.wand, board.centre_z);
            const auto selection = selector_.Update(controller_.slots(), harry, pointed, in.trigger);
            frame.hovered = selection.hovered;
            frame.hovered_valid = selection.hovered_valid;
            frame.rejected = selection.rejected;
            if (selection.commit) controller_.TryHarryMove(*selection.commit);
        } else {
            selector_.Update(controller_.slots(), controller_.harry_square(), std::nullopt, in.trigger);
        }
        controller_.Advance(in.seconds);
        const auto events = controller_.DrainEvents();
        presentation_.Consume(events, controller_);
        presentation_.Advance(in.seconds, board.centre_z);
        for (const auto& e : events) {
            if (e.kind == EventKind::help_popup)
                frame.popup = Popup{kHelpPopupKey, controller_.tuning().help_popup_seconds};
            if (e.kind == EventKind::harry_attacked) frame.request_death = true;
            if (e.kind == EventKind::piece_explode && e.piece >= 0) frame.explosions.push_back(e.position);
            if (e.kind == EventKind::board_cleared) {
                frame.finished = true;
                if (!controller_.exit_event().empty()) frame.dispatch.push_back(controller_.exit_event());
            }
        }
        if (controller_.phase() == Phase::harry_turn) {
            frame.highlights = NeighbourHighlights(board, controller_.slots(), controller_.harry_square());
        } else {
            frame.hovered.reset();
            frame.hovered_valid = false;
        }
        frame.player_locked = controller_.player_locked();
        if (frame.player_locked) {
            auto anchor = controller_.harry_position();
            anchor[2] = in.harry[2];
            frame.anchor = anchor;
        }
        const auto& pieces = controller_.pieces();
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if (pieces[i].motion == PieceMotion::destroyed) continue;
            const int slot = static_cast<int>(i);
            frame.pieces.push_back({slot, MeshName(pieces[i].setup.id), presentation_.Animation(controller_, slot),
                                    pieces[i].position, pieces[i].yaw_units,
                                    controller_.phase() == Phase::pieces_turn && controller_.active_piece() == slot,
                                    presentation_.Trail(slot)});
        }
        frame.audio = presentation_.DrainAudio();
        return frame;
    }

    void OnIdleAnimationEnd(int slot) { presentation_.OnIdleAnimationEnd(slot); }
    [[nodiscard]] const Presentation& presentation() const { return presentation_; }

private:
    Controller controller_{};
    Presentation presentation_{};
    Selector selector_{};
};

}  // namespace hpvr::quest::chess
