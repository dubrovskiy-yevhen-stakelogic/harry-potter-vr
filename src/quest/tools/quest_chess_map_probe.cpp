// Owned-data check for wizard chess: reads Maps/Lev5_Chess.unr from a
// user-owned installation (read-only) and verifies that the census-driven
// setup equals the retail layout and still has the 3-move win.
// Usage: hpvr_quest_chess_map_probe [<HP install root>]
#include "hpvr/quest_chess.h"
#include "hpvr/quest_chess_map.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest::chess;

int main(int argc, char** argv) {
    try {
        if (argc < 2) {
            std::cout << "CHESS_MAP_PROBE=SKIP (pass the HP install root)\n";
            return 0;
        }
        const auto map = std::filesystem::path(argv[1]) / "Maps" / "Lev5_Chess.unr";
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(map);
        if (census.status != hpvr::wand::Hp1ProfileStatus::ok) throw std::runtime_error("census: " + census.error);
        std::string error;
        const auto setup = LoadMapSetup(census, &error);
        if (!setup) throw std::runtime_error("setup: " + error);
        const auto require = [](bool v, const char* what) {
            if (!v) throw std::runtime_error(what);
        };
        const auto& b = setup->board;
        std::cout << "CHESS_BOARD ref=" << setup->board_reference << " centre=" << b.centre_x << ',' << b.centre_y
                  << ',' << b.centre_z << " width=" << b.width << " radius=" << b.radius
                  << " event=" << setup->exit_event << '\n';
        require(std::abs(b.centre_x - kLev5ChessBoard.centre_x) < 1 && std::abs(b.centre_y - kLev5ChessBoard.centre_y) < 1 &&
                    std::abs(b.centre_z - kLev5ChessBoard.centre_z) < 1,
                "board centre");
        require(b.width == 510 && b.radius == 510, "board extents");
        require(EqualsFolded(setup->exit_event, kLev5ChessExitEvent), "board Event ExitCutscene");
        require(setup->pieces.size() == kLev5ChessPlacements.size(), "8 pieces");
        Slots slots{};
        for (std::size_t i = 0; i < setup->pieces.size(); ++i) {
            const auto& p = setup->pieces[i];
            const auto sq = b.SquareAt(p.location[0], p.location[1]);
            std::cout << "CHESS_PIECE slot=" << i << " ref=" << setup->piece_references[i] << ' ' << p.object_name
                      << " square=" << sq.x << ',' << sq.y << " yaw=" << p.yaw_units << '\n';
            require(EqualsFolded(p.object_name, kLev5ChessPlacements[i].object_name), "Level.Actors order");
            require(p.id == kLev5ChessPlacements[i].id, "piece class");
            require(sq == kLev5ChessPlacements[i].square, "piece square");
            slots[i] = sq;
        }
        for (const auto entry : kLev5ChessEntrySquares) {
            const auto open = ResolvePiecesTurn(slots, entry);
            const auto win = ShortestWin(open.after, entry);
            require(!open.harry_killed && win && win->size() == 3, "3-move win");
        }
        Controller controller(b, setup->pieces, setup->exit_event);
        require(controller.healthy(), "controller from census");
        std::cout << "CHESS_MAP_PROBE=PASS pieces=8 order=level_actors shortest_win=3\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "CHESS_MAP_PROBE=FAIL " << e.what() << '\n';
        return 1;
    }
}
