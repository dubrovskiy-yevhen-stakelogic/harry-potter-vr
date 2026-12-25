#pragma once

// Builds the wizard chess setup from a map's actor census (data-driven: any
// map with one Hub5.ChessBoard and up to 8 Hub5 chess pieces). Census order
// is Level.Actors order, which is the retail AllActors / ChessSet order.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_chess.h"

#include <cmath>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace hpvr::quest::chess {

struct MapSetup {
    BoardGeometry board{};
    std::string exit_event;
    std::int32_t board_reference{};
    std::vector<PieceSetup> pieces;
    std::vector<std::int32_t> piece_references;  // actor refs, same order as pieces
};

inline std::optional<float> SerializedFloat(const wand::Hp1ActorVisual& actor, std::string_view name) {
    for (const auto& p : actor.serialized_properties) {
        if (!EqualsFolded(p.name, name) || p.value.size() != 4) continue;
        float v = 0;
        std::memcpy(&v, p.value.data(), 4);
        if (std::isfinite(v)) return v;
    }
    return std::nullopt;
}

inline bool IsChessBoardClass(std::string_view qualified) {
    return EqualsFolded(qualified, "Hub5.ChessBoard");
}

inline std::optional<MapSetup> LoadMapSetup(const wand::Hp1ActorVisualCensus& census, std::string* error = nullptr) {
    const auto fail = [error](const char* what) -> std::optional<MapSetup> {
        if (error) *error = what;
        return std::nullopt;
    };
    MapSetup setup;
    const wand::Hp1ActorVisual* board = nullptr;
    for (const auto& actor : census.actors) {
        if (!IsChessBoardClass(actor.qualified_class_name)) continue;
        if (board) return fail("more than one ChessBoard");
        board = &actor;
    }
    if (!board) return fail("no ChessBoard");
    if (!board->location_serialized) return fail("ChessBoard has no location");
    setup.board_reference = board->actor_reference;
    setup.board.centre_x = board->location_unreal.x;
    setup.board.centre_y = board->location_unreal.y;
    setup.board.centre_z = board->location_unreal.z;
    // Trigger defaults would be tiny; the retail board serializes both.
    if (!board->collision_radius_serialized) return fail("ChessBoard has no CollisionRadius");
    setup.board.radius = board->collision_radius;
    setup.board.width = SerializedFloat(*board, "CollisionWidth").value_or(board->collision_radius);
    if (!setup.board.Valid()) return fail("ChessBoard extent invalid");
    setup.exit_event = board->event;
    Slots occupied{};
    for (const auto& actor : census.actors) {
        const auto id = PieceClass(actor.qualified_class_name);
        if (!id) continue;
        if (setup.pieces.size() >= static_cast<std::size_t>(kMaxPieces)) return fail("more than 8 chess pieces");
        if (!actor.location_serialized) return fail("chess piece has no location");
        PieceSetup piece;
        piece.id = *id;
        piece.object_name = actor.object_name;
        piece.location = {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
        piece.yaw_units = actor.rotation_units[1];
        const auto square = setup.board.SquareAt(piece.location[0], piece.location[1]);
        if (PieceAt(occupied, square) >= 0) return fail("two chess pieces on one square");
        occupied[setup.pieces.size()] = square;
        setup.pieces.push_back(std::move(piece));
        setup.piece_references.push_back(actor.actor_reference);
    }
    if (setup.pieces.empty()) return fail("no chess pieces");
    return setup;
}

}  // namespace hpvr::quest::chess
