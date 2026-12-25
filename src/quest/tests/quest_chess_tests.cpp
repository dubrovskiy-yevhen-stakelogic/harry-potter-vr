#include "hpvr/quest_chess.h"
#include "hpvr/quest_chess_fx.h"
#include "hpvr/quest_chess_input.h"
#include "hpvr/quest_chess_session.h"
#include "hpvr/quest_chess_space.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace hpvr::quest::chess;

namespace {
void Check(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}

int Slot(std::string_view name) {
    for (std::size_t i = 0; i < kLev5ChessPlacements.size(); ++i)
        if (kLev5ChessPlacements[i].object_name == name) return static_cast<int>(i);
    throw std::runtime_error("unknown piece name");
}

PieceStep Move(std::string_view name, Square from, Square to) {
    return {Slot(name), from, to, StepOutcome::move, -1};
}
PieceStep Hit(std::string_view name, Square from, Square to, std::string_view defender) {
    return {Slot(name), from, to, StepOutcome::attack_piece, Slot(defender)};
}

void CheckTurn(const TurnResult& got, const std::vector<PieceStep>& want, const std::string& what) {
    Check(!got.harry_killed, what + ": Harry survives");
    Check(got.steps.size() == want.size(), what + ": step count");
    for (std::size_t i = 0; i < want.size(); ++i)
        Check(got.steps[i] == want[i], what + ": step " + std::to_string(i));
}

void GeometryTests() {
    const auto& b = kLev5ChessBoard;
    // Authored piece locations from the map dump map to the reported squares.
    struct Loc { std::string_view name; float x, y; };
    const Loc locs[] = {{"PawnWhite0", 321, 3910}, {"BishopWhite0", 446, 3139}, {"BishopBlack0", -318, 3263},
                        {"RookWhite0", -322, 3141}, {"RookBlack0", 321, 3771},  {"KingWhite0", 66, 3379},
                        {"KingBlack0", 312, 3376},  {"PawnBlack0", 64, 3137}};
    for (const auto& l : locs)
        Check(b.SquareAt(l.x, l.y) == kLev5ChessPlacements[static_cast<std::size_t>(Slot(l.name))].square,
              std::string("authored square ") + std::string(l.name));
    Check(b.SquareAt(-13, 3889) == Square{3, 7}, "WarnTrigger0 sits on (3,7)");
    Check(b.SquareAt(-322, 3392) == Square{1, 3}, "Ron sits on (1,3)");
    Check(b.SquareAt(-5000, 99999) == Square{0, 7}, "far positions clamp");
    const auto c = b.Centre({6, 7});
    Check(std::abs(c[0] - 320.75F) < .01F && std::abs(c[1] - 3901.25F) < .01F, "square centre");
    for (int x = 0; x < 8; ++x)
        for (int y = 0; y < 8; ++y) {
            const auto cc = b.Centre({x, y});
            Check(b.SquareAt(cc[0], cc[1]) == Square{x, y}, "centre round trip");
        }
    Check(b.Contains(0, 3960) && !b.Contains(0, 4100), "board box");
    Check(OctantFromYawUnits(0) == 0 && OctantFromYawUnits(16384) == 2 && OctantFromYawUnits(-16128) == 6 &&
              OctantFromYawUnits(32768) == 4 && OctantFromYawUnits(-4000) == 0 && OctantFromYawUnits(-4200) == 7,
          "retail yaw octants");
    Check(OctantFromVector(1, 0) == 0 && OctantFromVector(1, 1) == 1 && OctantFromVector(0, 1) == 2 &&
              OctantFromVector(-1, -1) == 5 && OctantFromVector(1, -1) == 7 && OctantFromVector(-1, 0) == 4 &&
              !OctantFromVector(0, 0),
          "vector octants");
}

void RuleTests() {
    // Ties: later slot first. Empty slots sink to the end.
    Slots s{};
    s[0] = Square{2, 2};
    s[2] = Square{6, 6};
    s[3] = Square{6, 2};
    const auto order = SortPieces(s, {4, 4});
    Check(order[0] == 3 && order[1] == 2 && order[2] == 0, "full tie: later slot sorts first");
    s = {};
    s[1] = Square{0, 0};
    s[4] = Square{3, 4};
    s[6] = Square{3, 0};
    const auto o2 = SortPieces(s, {4, 4});
    Check(o2[0] == 4 && o2[1] == 6 && o2[2] == 1, "longer axis then shorter axis");
    // Shorter-axis tiebreak: (2,4) has key (2,0), (2,2) has key (2,2).
    s = {};
    s[0] = Square{2, 4};
    s[1] = Square{2, 2};
    const auto o3 = SortPieces(s, {4, 4});
    Check(o3[0] == 0 && o3[1] == 1, "shorter axis tiebreak");

    s = {};
    s[0] = Square{5, 5};
    Check(PlanStep(s, 0, {4, 4}).outcome == StepOutcome::attack_harry, "adjacent piece reaches Harry");
    s[1] = Square{4, 5};
    const auto attack = PlanStep(s, 0, {3, 5});
    Check(attack.outcome == StepOutcome::attack_piece && attack.defender == 1 && attack.to == Square{4, 5},
          "any colour occupant is attacked");
    Check(CheckHarryMove(s, {7, 7}, 1) == MoveCheck::off_board, "diagonal off a corner");
    Check(CheckHarryMove(s, {7, 3}, 7) == MoveCheck::off_board, "diagonal off an edge is wholly rejected");
    Check(CheckHarryMove(s, {3, 5}, 0) == MoveCheck::occupied, "occupied square");
    Check(CheckHarryMove(s, {3, 5}, 8) == MoveCheck::invalid_direction, "direction range");
    Check(CheckHarryMove(s, {3, 5}, 4) == MoveCheck::ok, "free square");
}

void GoldenTraceTests() {
    const auto initial = Lev5ChessInitialSlots();
    // Entry (3,7), Level.Actors order.
    auto t = ResolvePiecesTurn(initial, {3, 7});
    CheckTurn(t, {Move("PawnWhite0", {6, 7}, {5, 7}), Hit("RookBlack0", {6, 6}, {5, 7}, "PawnWhite0"),
                  Move("KingWhite0", {4, 3}, {3, 4}), Move("KingBlack0", {6, 3}, {5, 4}),
                  Move("BishopBlack0", {1, 2}, {2, 3}), Move("PawnBlack0", {4, 1}, {3, 2}),
                  Move("RookWhite0", {1, 1}, {2, 2}), Move("BishopWhite0", {7, 1}, {6, 2})},
              "opening (3,7)");
    const auto win = ShortestWin(t.after, {3, 7});
    Check(win && *win == std::vector<int>{0, 7, 7}, "shortest win from (3,7)");
    Check(!ShortestWin(t.after, {3, 7}, 2), "no 1- or 2-move win from (3,7)");
    auto m1 = ResolvePiecesTurn(t.after, {4, 7});
    CheckTurn(m1, {Move("KingWhite0", {3, 4}, {4, 5}), Hit("KingBlack0", {5, 4}, {4, 5}, "KingWhite0"),
                   Move("BishopBlack0", {2, 3}, {3, 4}), Move("PawnBlack0", {3, 2}, {4, 3}),
                   Move("RookWhite0", {2, 2}, {3, 3}), Move("BishopWhite0", {6, 2}, {5, 3})},
              "(3,7) move 1");
    auto m2 = ResolvePiecesTurn(m1.after, {5, 6});
    CheckTurn(m2, {Move("BishopBlack0", {3, 4}, {4, 5}), Move("BishopWhite0", {5, 3}, {5, 4}),
                   Hit("PawnBlack0", {4, 3}, {5, 4}, "BishopWhite0"), Move("RookWhite0", {3, 3}, {4, 4})},
              "(3,7) move 2");
    auto m3 = ResolvePiecesTurn(m2.after, {6, 5});
    CheckTurn(m3, {Move("BishopBlack0", {4, 5}, {5, 5}), Hit("RookWhite0", {4, 4}, {5, 5}, "BishopBlack0")},
              "(3,7) move 3");
    Check(!PiecesRemaining(m3.after), "board cleared after 3 moves");

    // Entry (4,7).
    t = ResolvePiecesTurn(initial, {4, 7});
    CheckTurn(t, {Move("PawnWhite0", {6, 7}, {5, 7}), Hit("RookBlack0", {6, 6}, {5, 7}, "PawnWhite0"),
                  Move("KingWhite0", {4, 3}, {4, 4}), Move("KingBlack0", {6, 3}, {5, 4}),
                  Move("BishopBlack0", {1, 2}, {2, 3}), Move("PawnBlack0", {4, 1}, {4, 2}),
                  Move("RookWhite0", {1, 1}, {2, 2}), Move("BishopWhite0", {7, 1}, {6, 2})},
              "opening (4,7)");
    const auto win2 = ShortestWin(t.after, {4, 7});
    Check(win2 && *win2 == std::vector<int>{0, 6, 7}, "shortest win from (4,7)");
    m1 = ResolvePiecesTurn(t.after, {5, 7});
    CheckTurn(m1, {Move("KingBlack0", {5, 4}, {5, 5}), Hit("KingWhite0", {4, 4}, {5, 5}, "KingBlack0"),
                   Move("BishopBlack0", {2, 3}, {3, 4}), Move("BishopWhite0", {6, 2}, {5, 3}),
                   Hit("PawnBlack0", {4, 2}, {5, 3}, "BishopWhite0"), Move("RookWhite0", {2, 2}, {3, 3})},
              "(4,7) move 1");

    // Export order only swaps tied attacker/defender roles.
    const std::array<std::string_view, 8> export_order{"PawnWhite0", "BishopWhite0", "BishopBlack0", "RookWhite0",
                                                       "RookBlack0", "KingWhite0",   "KingBlack0",   "PawnBlack0"};
    Slots exported{};
    for (std::size_t i = 0; i < 8; ++i)
        exported[i] = kLev5ChessPlacements[static_cast<std::size_t>(Slot(export_order[i]))].square;
    const auto open = ResolvePiecesTurn(exported, {3, 7});
    const auto e1 = ResolvePiecesTurn(open.after, {4, 7});
    Check(e1.steps.size() > 1 && e1.steps[1].outcome == StepOutcome::attack_piece &&
              export_order[static_cast<std::size_t>(e1.steps[1].piece)] == "KingWhite0",
          "export order: KingWhite0 attacks");
    Check(ShortestWin(open.after, {3, 7}) == std::vector<int>{0, 7, 7}, "export order: same win");

    // Safe-move helper agrees with the rules.
    const auto opened = ResolvePiecesTurn(initial, {3, 7}).after;
    const auto safe = SafeMoves(opened, {3, 7});
    for (int d = 0; d < 8; ++d) {
        if (CheckHarryMove(opened, {3, 7}, d) != MoveCheck::ok) {
            Check(!safe[static_cast<std::size_t>(d)], "illegal is never safe");
            continue;
        }
        Check(safe[static_cast<std::size_t>(d)] == !ResolvePiecesTurn(opened, Step({3, 7}, d)).harry_killed,
              "safe move matches a resolved turn");
    }
}

// Advances until the phase changes away from `from` (bounded).
std::vector<Event> RunWhile(Controller& c, Phase from, float step = 1.0F / 72.0F) {
    std::vector<Event> all;
    for (int i = 0; i < 72 * 120 && c.phase() == from; ++i) {
        c.Advance(step);
        for (auto& e : c.DrainEvents()) all.push_back(e);
    }
    return all;
}

int CountKind(const std::vector<Event>& events, EventKind kind) {
    int n = 0;
    for (const auto& e : events) n += e.kind == kind;
    return n;
}

void ControllerTests() {
    Controller c(kLev5ChessBoard, Lev5ChessPieceSetups(), std::string(kLev5ChessExitEvent));
    Check(c.healthy() && c.phase() == Phase::inactive && !c.player_locked(), "controller starts inactive");
    Check(c.TryHarryMove(0) == MoveResult::not_your_turn, "no move before touch");
    Check(!c.Touch({-13, 4100, -359}), "outside the board box does not start");
    Check(c.Touch({-13, 3940, -359}), "touch starts the game");
    Check(!c.Touch({-13, 3940, -359}), "touch only once");
    Check(c.harry_square() == Square{3, 7} && c.player_locked(), "entry square (3,7), ChessMode locked");
    auto events = c.DrainEvents();
    Check(CountKind(events, EventKind::game_started) == 1, "game_started");
    events = RunWhile(c, Phase::centering);
    Check(c.phase() == Phase::pieces_turn, "pieces move first");
    Check(std::abs(c.harry_position()[0] - kLev5ChessBoard.Centre({3, 7})[0]) < .01F, "Harry centred on square");
    auto opening = RunWhile(c, Phase::pieces_turn);
    for (auto& e : events) opening.insert(opening.begin(), e);
    Check(c.phase() == Phase::harry_turn, "Harry's turn after the opening");
    Check(CountKind(opening, EventKind::piece_explode) == 2, "PawnWhite0 and RookBlack0 explode");
    Check(CountKind(opening, EventKind::help_popup) == 1, "help popup on the first real turn");
    Check(CountKind(opening, EventKind::piece_move) == 7 && CountKind(opening, EventKind::piece_arrived) == 7,
          "7 moves started and arrived; the attack is not a move");
    Check(CountKind(opening, EventKind::combat_start) == 1 && CountKind(opening, EventKind::clash) >= 8,
          "combat with clashes");
    for (const auto& e : opening)
        if (e.kind == EventKind::combat_start)
            Check(e.piece == Slot("RookBlack0") && e.other == Slot("PawnWhite0"), "RookBlack0 attacks");
    Check(PieceCount(c.slots()) == 6, "six pieces left");
    Check(c.pieces()[static_cast<std::size_t>(Slot("PawnWhite0"))].motion == PieceMotion::destroyed, "destroyed");

    // Rejected moves cost no turn.
    Check(c.TryHarryMove(2) == MoveResult::off_board, "north edge rejected");
    Check(c.TryHarryMove(9) == MoveResult::invalid_direction, "bad direction rejected");
    Check(c.phase() == Phase::harry_turn && c.harry_turns() == 1, "rejected move keeps the turn");

    int popups = 0;
    for (const int d : {0, 7, 7}) {
        Check(c.TryHarryMove(d) == MoveResult::accepted, "winning move accepted");
        auto moved = RunWhile(c, Phase::harry_moving);
        Check(CountKind(moved, EventKind::harry_move) == 1 && CountKind(moved, EventKind::harry_arrived) == 1,
              "harry move/arrive events");
        auto turn = RunWhile(c, Phase::pieces_turn);
        popups += CountKind(turn, EventKind::help_popup);
        if (c.phase() == Phase::won) Check(CountKind(turn, EventKind::board_cleared) == 1, "board_cleared once");
    }
    Check(popups == 0, "popup only once");
    Check(c.phase() == Phase::won && !PiecesRemaining(c.slots()) && !c.player_locked(), "won and unlocked");
    Check(c.harry_square() == Square{6, 5}, "Harry finished on (6,5)");
    c.Advance(1);
    Check(c.DrainEvents().empty(), "won board is quiet");

    // Reset restores the authored layout.
    c.Reset();
    Check(c.phase() == Phase::inactive && PieceCount(c.slots()) == 8 && c.slots() == Lev5ChessInitialSlots(),
          "reset restores authored layout");

    // Death: one piece on (4,4); after its opening step to (3,5), Harry
    // stepping to (3,6) is adjacent and the piece reaches him.
    const auto lone_centre = kLev5ChessBoard.Centre({4, 4});
    const std::vector<PieceSetup> lone{{{PieceKind::king, true}, "KingWhite0", {lone_centre[0], lone_centre[1], -359}, 0}};
    c = Controller(kLev5ChessBoard, lone, "ExitCutscene");
    Check(c.Touch({-13, 3940, -359}), "lone touch");
    RunWhile(c, Phase::centering);
    RunWhile(c, Phase::pieces_turn);
    Check(c.phase() == Phase::harry_turn && c.slots()[0] == Square{3, 5}, "lone piece stepped to (3,5)");
    Check(!SafeMoves(c.slots(), c.harry_square())[6], "(3,6) is unsafe");
    Check(c.TryHarryMove(6) == MoveResult::accepted, "unsafe move accepted");
    auto death = RunWhile(c, Phase::harry_moving);
    for (auto& e : RunWhile(c, Phase::pieces_turn)) death.push_back(e);
    Check(c.phase() == Phase::harry_dead && CountKind(death, EventKind::harry_attacked) == 1, "Harry attacked once");
    std::vector<Event> after;
    for (int i = 0; i < 600; ++i) {
        c.Advance(1.0F / 60.0F);
        for (auto& e : c.DrainEvents()) after.push_back(e);
    }
    Check(CountKind(after, EventKind::harry_attacked) == 0 && CountKind(after, EventKind::clash) > 0,
          "death is not re-sent; the attacker keeps fighting");
    Check(c.player_locked(), "still locked until the reload");

    // Teleport comfort: Harry snaps.
    ChessTuning snap;
    snap.teleport_harry = true;
    Controller t(kLev5ChessBoard, Lev5ChessPieceSetups(), "ExitCutscene", snap);
    Check(t.Touch({-13, 3940, -359}), "teleport touch");
    const auto centre = kLev5ChessBoard.Centre({3, 7});
    Check(t.harry_position()[0] == centre[0] && t.harry_position()[1] == centre[1], "teleport snaps to centre");

    // Entry squares: retail BlockAll admits Harry on (3,7)/(4,7) only.
    {
        Controller e(kLev5ChessBoard, Lev5ChessPieceSetups(), "ExitCutscene");
        e.SetEntrySquares(kLev5ChessEntrySquares);
        for (int x = 0; x < kBoardSize; ++x) {
            if (x == 3 || x == 4 || PieceAt(e.slots(), {x, 7}) >= 0) continue;
            const auto at = kLev5ChessBoard.Centre({x, 7});
            Check(!e.Touch({at[0], at[1], -359}) && e.phase() == Phase::inactive && e.DrainEvents().empty(),
                  "a touch off the entry squares does not start the game");
        }
        const auto five = kLev5ChessBoard.Centre({5, 7});
        Check(!e.Touch({five[0], five[1], -359}) && e.phase() == Phase::inactive, "(5,7) does not start the game");
        const auto mid = kLev5ChessBoard.Centre({3, 4});
        Check(!e.Touch({mid[0], mid[1], -359}), "an inner square does not start the game");
        e.Reset();
        Check(e.entry_squares().size() == 2, "entry squares survive Reset");
        for (const auto entry : kLev5ChessEntrySquares) {
            Controller g(kLev5ChessBoard, Lev5ChessPieceSetups(), "ExitCutscene");
            g.SetEntrySquares(kLev5ChessEntrySquares);
            const auto at = kLev5ChessBoard.Centre(entry);
            Check(g.Touch({at[0], at[1], -359}) && g.harry_square() == entry, "an entry square starts the game");
        }
    }

    // Invalid setups.
    Check(!Controller(kLev5ChessBoard, {}, "x").healthy(), "no pieces is unhealthy");
    auto dupe = Lev5ChessPieceSetups();
    dupe[1].location = dupe[0].location;
    Check(!Controller(kLev5ChessBoard, dupe, "x").healthy(), "two pieces on a square is unhealthy");
    Check(!Controller(BoardGeometry{0, 0, 0, 0, 510}, Lev5ChessPieceSetups(), "x").healthy(), "zero width");
}

void InputTests() {
    const auto& b = kLev5ChessBoard;
    const auto slots = Lev5ChessInitialSlots();
    const Ray down{{0, 4000, -200}, {0, -0.5F, -1}};
    const auto hit = HitPlane(down, b.centre_z);
    Check(hit && std::abs((*hit)[0]) < 1e-3F && std::abs((*hit)[1] - (4000 - 87)) < .01F, "plane hit");
    Check(!HitPlane({{0, 0, -200}, {0, 0, 1}}, b.centre_z), "upward ray misses");
    Check(!HitPlane({{0, 0, -200}, {1, 0, 0}}, b.centre_z), "parallel ray misses");
    const auto corner = NeighbourHighlights(b, slots, {0, 7});
    Check(corner.size() == 3, "corner shows only on-board neighbours");
    const auto mid = NeighbourHighlights(b, slots, {5, 6});
    int blocked = 0;
    for (const auto& h : mid) blocked += !h.valid;
    Check(mid.size() == 8 && blocked == 2, "occupied neighbours flagged blocked");
    const auto centre = b.Centre({3, 7});
    const auto target = b.Centre({4, 6});
    Check(DirectionFromHit(b, {3, 7}, target) == 7, "pointing at (4,6) from (3,7) is +X-Y");
    Check(!DirectionFromHit(b, {3, 7}, centre), "own square is a dead zone");
    Check(DirectionFromHit(b, {3, 7}, {centre[0] + 400, centre[1] + 3}) == 0, "far aim still picks the octant");
    Check(!DirectionFromHit(b, {3, 7}, {centre[0], centre[1] + 900}), "far off the board is ignored");

    Selector sel;
    auto o = sel.Update(slots, {3, 7}, 0, true);
    Check(o.commit == 0 && o.hovered_valid, "rising edge commits");
    o = sel.Update(slots, {3, 7}, 0, true);
    Check(!o.commit, "held trigger does not repeat");
    sel.Update(slots, {3, 7}, 0, false);
    o = sel.Update(slots, {3, 7}, 1, true);
    Check(!o.commit && o.rejected && !o.hovered_valid, "off-board press rejected without commit");
    sel.Update(slots, {5, 7}, std::nullopt, false);
    o = sel.Update(slots, {5, 7}, 0, true);
    Check(!o.commit && o.rejected, "occupied (6,7) press rejected without commit");
    sel.Update(slots, {5, 7}, std::nullopt, false);
    o = sel.Update(slots, {5, 7}, std::nullopt, true);
    Check(!o.commit && !o.rejected && !o.hovered, "press while pointing nowhere does nothing");
}

void FxTests() {
    Check(MeshName({PieceKind::bishop, false}) == "HPModels.skbishop_blackMesh", "mesh name");
    Check(AnimationSetName({PieceKind::pawn, true}) == "HPModels.skpawn_whiteAnims", "anim set name");
    Check(MotionAnimation(PieceMotion::moving, true) == "advance" &&
              MotionAnimation(PieceMotion::defending, true) == "Attack" &&
              MotionAnimation(PieceMotion::idle, false) == "gesture_right",
          "motion animations");
    Rng rng;
    bool sword = false, swipe = false;
    for (int i = 0; i < 400; ++i) {
        const auto s = ClashSound(rng);
        sword |= s == "HPSounds.Hub5_sfx.sword13";
        swipe |= s == "HPSounds.Hub5_sfx.swordswipe6";
        Check(s != "HPSounds.Hub5_sfx.sword14" && s != "HPSounds.Hub5_sfx.swordswipe7" &&
                  s != "HPSounds.Hub5_sfx.sword0",
              "clash range");
    }
    Check(sword && swipe, "clash covers both families");
    const auto chunks = SpawnChunks({0, 0, -359}, true, rng);
    for (int i = 0; i < 6; ++i) {
        const auto& c = chunks[static_cast<std::size_t>(i)];
        Check(c.mesh == ChunkMeshName(true, i) && c.position[2] == -309, "chunk spawn");
        Check(std::abs(c.velocity[0]) <= 200 && std::abs(c.velocity[1]) <= 200 && c.velocity[2] >= 50 &&
                  c.velocity[2] <= 250,
              "chunk velocity bounds");
    }
    Check(chunks[3].mesh == "HProps.ChessWhiteChunk1", "chunks 1..3 twice");
    auto c = chunks[0];
    for (int i = 0; i < 200; ++i) StepChunk(c, 1.0F / 60.0F, -374);
    Check(c.resting && c.position[2] == -374, "chunk lands on the floor");
}

void SessionTests() {
    Session s(kLev5ChessBoard, Lev5ChessPieceSetups(), std::string(kLev5ChessExitEvent));
    Check(s.healthy(), "session healthy");
    FrameInput in;
    in.seconds = 1.0F / 72.0F;
    in.harry = {-13, 4100, -359};
    auto f = s.Update(in);
    Check(!f.player_locked && !f.anchor && f.pieces.size() == 8, "idle before the board");
    in.harry = {-13, 3940, -359};
    f = s.Update(in);
    Check(f.player_locked && f.anchor && (*f.anchor)[2] == -359, "locked and anchored");
    int popups = 0, explosions = 0, deaths = 0;
    bool finished = false;
    std::vector<std::string> dispatched;
    const std::vector<Square> path{{4, 7}, {5, 6}, {6, 5}};
    std::size_t next = 0;
    bool focused_seen = false;
    for (int frame = 0; frame < 72 * 200 && !finished; ++frame) {
        in.wand.reset();
        in.trigger = false;
        if (s.controller().phase() == Phase::harry_turn && next < path.size()) {
            const auto at = kLev5ChessBoard.Centre(path[next]);
            const auto& h = *f.anchor;
            in.wand = Ray{{h[0], h[1], h[2] + 120}, {at[0] - h[0], at[1] - h[1], kLev5ChessBoard.centre_z - h[2] - 120}};
            in.trigger = (frame & 1) == 0;
        }
        const auto before = s.controller().harry_square();
        f = s.Update(in);
        if (s.controller().harry_square() != before) ++next;
        if (s.controller().phase() == Phase::harry_turn)
            Check(!f.highlights.empty(), "highlights during Harry's turn");
        for (const auto& p : f.pieces) focused_seen |= p.focused;
        popups += f.popup.has_value();
        deaths += f.request_death;
        for (const auto& a : f.audio) explosions += a.sound == kExplodeSound;
        for (auto& d : f.dispatch) dispatched.push_back(d);
        finished = f.finished;
    }
    Check(finished && deaths == 0 && next == 3, "session wins with wand pointing");
    Check(dispatched == std::vector<std::string>{"ExitCutscene"}, "ExitCutscene dispatched once");
    Check(popups == 1 && explosions == 8 && focused_seen, "popup once, 8 explosions, focus shown");
    Check(!f.player_locked && f.pieces.empty(), "unlocked; no pieces drawn");
    Check(!s.presentation().chunks().empty(), "debris still falling after the win");
    s.Reset();
    f = s.Update({1.0F / 72.0F, {-13, 4100, -359}, std::nullopt, false});
    Check(f.pieces.size() == 8 && !f.player_locked, "session reset");
}

void SpaceTests() {
    // Lev5_Chess PlayerStart (-416,5415,-578) in package metres (Y, Z, -X) * 0.02.
    const SceneFrame frame{{5415 * .02F, -578 * .02F, 416 * .02F}, -16128 * 6.28318531F / 65536};
    const std::array<float, 3> board{2, 3455, -374};
    const auto scene = frame.PointToScene(board);
    // Same formula as A/quest_scene.cpp ActorLocalPosition.
    const std::array<float, 3> package{3455 * .02F - frame.origin_m[0], -374 * .02F - frame.origin_m[1],
                                       -2 * .02F - frame.origin_m[2]};
    const float c = std::cos(frame.yaw), s = std::sin(frame.yaw);
    const std::array<float, 3> expected{c * package[0] + s * package[2], package[1], -s * package[0] + c * package[2]};
    for (int a = 0; a < 3; ++a) Check(std::abs(scene[static_cast<std::size_t>(a)] - expected[static_cast<std::size_t>(a)]) < 1e-4F, "matches ActorLocalPosition");
    const auto back = frame.PointToUnreal(scene);
    for (int a = 0; a < 3; ++a) Check(std::abs(back[static_cast<std::size_t>(a)] - board[static_cast<std::size_t>(a)]) < .05F, "point round trip");
    // A scene ray from above a square, pointing down, lands on that square.
    const auto target = kLev5ChessBoard.Centre({4, 6});
    const auto top = frame.PointToScene({target[0], target[1], -200});
    const auto bottom = frame.PointToScene({target[0], target[1], -374});
    const auto ray = frame.RayToUnreal(top, {bottom[0] - top[0], bottom[1] - top[1], bottom[2] - top[2]});
    const auto hit = HitPlane(ray, kLev5ChessBoard.centre_z);
    Check(hit && kLev5ChessBoard.SquareAt((*hit)[0], (*hit)[1]) == Square{4, 6}, "scene ray hits the square");
}
}  // namespace

int main() {
    try {
        GeometryTests();
        RuleTests();
        GoldenTraceTests();
        ControllerTests();
        InputTests();
        FxTests();
        SessionTests();
        SpaceTests();
        std::cout << "CHESS_TESTS=PASS golden_traces=2 shortest_win=3\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "CHESS_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
