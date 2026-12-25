#pragma once

// Wizard chess (Lev5_Chess, campaign id 27): turn rules of the retail Hub5.ChessBoard trigger.
// Pure logic, no rendering, audio or engine types; Unreal units throughout.
//
// Rules summary (not script text):
// - 8x8 board centred on the board actor; X squares use CollisionWidth and
//   Y squares use CollisionRadius (both 510 on the retail map).
// - Harry and the pieces alternate; the pieces move first.
// - Each piece in turn order takes one king-step toward Harry (sign of dx and
//   of dy independently). Stepping into any occupied square explodes both
//   pieces whatever their colour; stepping onto Harry kills him.
// - Turn order: insertion sort by (longer axis, shorter axis) distance to
//   Harry; on a full tie the later slot moves first; empty slots sink.
// - Harry moves one square in one of 8 directions; off-board or occupied
//   squares are rejected and do not use the turn.
// - The board is won when no piece remains; the board then fires its Event.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace hpvr::quest::chess {

inline constexpr int kBoardSize = 8;
inline constexpr int kMaxPieces = 8;

struct Square {
    int x{};
    int y{};
    friend constexpr bool operator==(Square, Square) = default;
};

using Slots = std::array<std::optional<Square>, kMaxPieces>;

// Direction index = retail yaw octant: 0 +X, 1 +X+Y, 2 +Y, 3 -X+Y, 4 -X,
// 5 -X-Y, 6 -Y, 7 +X-Y.
inline constexpr std::array<Square, 8> kDirections{{
    {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}};

constexpr bool OnBoard(Square s) {
    return s.x >= 0 && s.x < kBoardSize && s.y >= 0 && s.y < kBoardSize;
}
constexpr int Sign(int v) { return (v > 0) - (v < 0); }
constexpr int Chebyshev(Square a, Square b) {
    const int dx = a.x > b.x ? a.x - b.x : b.x - a.x;
    const int dy = a.y > b.y ? a.y - b.y : b.y - a.y;
    return dx > dy ? dx : dy;
}
constexpr Square Step(Square s, int direction) {
    const auto d = kDirections[static_cast<std::size_t>(direction & 7)];
    return {s.x + d.x, s.y + d.y};
}
// Retail ChessBoard octant of a 16-bit Unreal yaw (rounds to the nearest 45 degrees).
constexpr int OctantFromYawUnits(std::int32_t yaw) {
    return static_cast<int>(((static_cast<std::uint32_t>(yaw) + 0xfffU) & 0xffffU) * 8U / 0x10000U);
}
// Direction from a planar Unreal-space vector (+X = 0, +Y = 2).
inline std::optional<int> OctantFromVector(float dx, float dy) {
    if (!std::isfinite(dx) || !std::isfinite(dy) || (dx == 0 && dy == 0)) return std::nullopt;
    constexpr float kOctant = 0.78539816F;
    const int octant = static_cast<int>(std::lround(std::atan2(dy, dx) / kOctant));
    return ((octant % 8) + 8) % 8;
}

struct BoardGeometry {
    float centre_x{}, centre_y{}, centre_z{};
    float width{510};   // CollisionWidth: X half-extent
    float radius{510};  // CollisionRadius: Y half-extent

    [[nodiscard]] bool Valid() const {
        return std::isfinite(centre_x) && std::isfinite(centre_y) && std::isfinite(centre_z) &&
               std::isfinite(width) && std::isfinite(radius) && width > 0 && radius > 0;
    }
    // Retail GetPiecePosition: truncating float->int, clamped to the board.
    [[nodiscard]] Square SquareAt(float x, float y) const {
        const auto axis = [](float rel, float half) {
            const float v = rel / half * 4.0F + 4.0F;
            if (!std::isfinite(v)) return 0;
            return std::clamp(static_cast<int>(std::clamp(v, -16.0F, 16.0F)), 0, kBoardSize - 1);
        };
        return {axis(x - centre_x, width), axis(y - centre_y, radius)};
    }
    // Retail square centre (note the W/8 offset applies on both axes as authored).
    [[nodiscard]] std::array<float, 2> Centre(Square s) const {
        return {(static_cast<float>(s.x) - 4.0F) / 4.0F * width + width / 8.0F + centre_x,
                (static_cast<float>(s.y) - 4.0F) / 4.0F * radius + radius / 8.0F + centre_y};
    }
    [[nodiscard]] bool Contains(float x, float y, float margin = 0) const {
        return std::abs(x - centre_x) <= width + margin && std::abs(y - centre_y) <= radius + margin;
    }
    [[nodiscard]] float SquareSize() const { return width / 4.0F; }
};

inline int PieceAt(const Slots& slots, Square s) {
    for (int i = 0; i < kMaxPieces; ++i)
        if (slots[static_cast<std::size_t>(i)] && *slots[static_cast<std::size_t>(i)] == s) return i;
    return -1;
}
inline bool PiecesRemaining(const Slots& slots) {
    return std::ranges::any_of(slots, [](const auto& s) { return s.has_value(); });
}
inline int PieceCount(const Slots& slots) {
    return static_cast<int>(std::ranges::count_if(slots, [](const auto& s) { return s.has_value(); }));
}

// Retail PieceIsCloser(a, b): true when slot a should move no later than b.
inline bool PieceIsCloser(const Slots& slots, int a, int b, Square harry) {
    const auto& pb = slots[static_cast<std::size_t>(b)];
    const auto& pa = slots[static_cast<std::size_t>(a)];
    if (!pb) return true;
    if (!pa) return false;
    const auto key = [harry](Square p) {
        const int dx = std::abs(p.x - harry.x), dy = std::abs(p.y - harry.y);
        return dx > dy ? std::array<int, 2>{dx, dy} : std::array<int, 2>{dy, dx};
    };
    const auto ka = key(*pa), kb = key(*pb);
    if (ka[0] > kb[0]) return false;
    if (ka[0] < kb[0]) return true;
    return !(ka[1] > kb[1]);
}

// Retail SortPieces insertion sort, including its tie and empty-slot behaviour.
inline std::array<int, kMaxPieces> SortPieces(const Slots& slots, Square harry) {
    std::array<int, kMaxPieces> order{};
    for (int i = 1; i < kMaxPieces; ++i) {
        if (!slots[static_cast<std::size_t>(i)]) {
            order[static_cast<std::size_t>(i)] = i;
            continue;
        }
        for (int c = i - 1; c >= 0; --c) {
            if (!PieceIsCloser(slots, i, order[static_cast<std::size_t>(c)], harry)) {
                for (int k = i - 1; k > c; --k)
                    order[static_cast<std::size_t>(k + 1)] = order[static_cast<std::size_t>(k)];
                order[static_cast<std::size_t>(c + 1)] = i;
                break;
            }
            if (c == 0) {
                for (int k = i - 1; k >= 0; --k)
                    order[static_cast<std::size_t>(k + 1)] = order[static_cast<std::size_t>(k)];
                order[0] = i;
            }
        }
    }
    return order;
}

enum class StepOutcome : std::uint8_t { move, attack_piece, attack_harry };

struct PieceStep {
    int piece{-1};
    Square from{}, to{};
    StepOutcome outcome{StepOutcome::move};
    int defender{-1};
    friend bool operator==(const PieceStep&, const PieceStep&) = default;
};

// Retail MovePiece decision for one piece (does not change the slots).
inline PieceStep PlanStep(const Slots& slots, int piece, Square harry) {
    PieceStep step;
    step.piece = piece;
    step.from = *slots[static_cast<std::size_t>(piece)];
    step.to = {step.from.x + Sign(harry.x - step.from.x), step.from.y + Sign(harry.y - step.from.y)};
    const int occupant = PieceAt(slots, step.to);
    if (occupant >= 0 && occupant != piece) {
        step.outcome = StepOutcome::attack_piece;
        step.defender = occupant;
    } else if (step.to == harry) {
        step.outcome = StepOutcome::attack_harry;
    }
    return step;
}

inline void ApplyStep(Slots& slots, const PieceStep& step) {
    if (step.outcome == StepOutcome::move) {
        slots[static_cast<std::size_t>(step.piece)] = step.to;
    } else if (step.outcome == StepOutcome::attack_piece) {
        slots[static_cast<std::size_t>(step.piece)].reset();
        slots[static_cast<std::size_t>(step.defender)].reset();
    }
}

struct TurnResult {
    std::vector<PieceStep> steps;
    Slots after{};
    bool harry_killed{};
};

// Whole pieces' turn at once (golden traces, solver, AI preview).
inline TurnResult ResolvePiecesTurn(const Slots& slots, Square harry) {
    TurnResult result;
    result.after = slots;
    for (const int piece : SortPieces(slots, harry)) {
        if (!result.after[static_cast<std::size_t>(piece)]) continue;
        const auto step = PlanStep(result.after, piece, harry);
        result.steps.push_back(step);
        if (step.outcome == StepOutcome::attack_harry) {
            result.harry_killed = true;
            return result;
        }
        ApplyStep(result.after, step);
    }
    return result;
}

enum class MoveCheck : std::uint8_t { ok, invalid_direction, off_board, occupied };

// Retail ValidHarryMove: the whole step (a diagonal included) must stay on the board.
inline MoveCheck CheckHarryMove(const Slots& slots, Square harry, int direction) {
    if (direction < 0 || direction > 7) return MoveCheck::invalid_direction;
    const auto target = Step(harry, direction);
    if (!OnBoard(target)) return MoveCheck::off_board;
    if (PieceAt(slots, target) >= 0) return MoveCheck::occupied;
    return MoveCheck::ok;
}

// Moves Harry may make that the following pieces' turn does not punish.
inline std::array<bool, 8> SafeMoves(const Slots& slots, Square harry) {
    std::array<bool, 8> safe{};
    for (int d = 0; d < 8; ++d)
        safe[static_cast<std::size_t>(d)] = CheckHarryMove(slots, harry, d) == MoveCheck::ok &&
            !ResolvePiecesTurn(slots, Step(harry, d)).harry_killed;
    return safe;
}

inline std::uint64_t EncodeState(const Slots& slots, Square harry) {
    std::uint64_t key = static_cast<std::uint64_t>(harry.x * 8 + harry.y);
    for (const auto& s : slots)
        key = (key << 7) | (s ? 64U + static_cast<std::uint64_t>(s->x * 8 + s->y) : 0U);
    return key;
}

// Shortest winning line for Harry (directions), BFS from the position where
// it is Harry's turn. Empty vector when the board is already clear.
inline std::optional<std::vector<int>> ShortestWin(const Slots& slots, Square harry, int max_moves = 12) {
    struct Node { Slots slots; Square harry; std::vector<int> path; };
    std::deque<Node> queue{{slots, harry, {}}};
    std::unordered_set<std::uint64_t> seen{EncodeState(slots, harry)};
    while (!queue.empty()) {
        auto node = std::move(queue.front());
        queue.pop_front();
        if (!PiecesRemaining(node.slots)) return node.path;
        if (static_cast<int>(node.path.size()) >= max_moves) continue;
        for (int d = 0; d < 8; ++d) {
            if (CheckHarryMove(node.slots, node.harry, d) != MoveCheck::ok) continue;
            const auto next = Step(node.harry, d);
            const auto turn = ResolvePiecesTurn(node.slots, next);
            if (turn.harry_killed || !seen.insert(EncodeState(turn.after, next)).second) continue;
            auto path = node.path;
            path.push_back(d);
            queue.push_back({turn.after, next, std::move(path)});
        }
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// Piece identity and the retail Lev5_Chess layout.

enum class PieceKind : std::uint8_t { pawn, king, rook, bishop };

struct PieceIdentity {
    PieceKind kind{PieceKind::pawn};
    bool white{};
    friend constexpr bool operator==(PieceIdentity, PieceIdentity) = default;
};

inline bool EqualsFolded(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char l, char r) {
        const auto fold = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return fold(l) == fold(r);
    });
}

// Accepts "Hub5.PawnWhite" or "PawnWhite" in any case.
inline std::optional<PieceIdentity> PieceClass(std::string_view qualified_class) {
    if (const auto dot = qualified_class.rfind('.'); dot != std::string_view::npos) {
        if (!EqualsFolded(qualified_class.substr(0, dot), "hub5")) return std::nullopt;
        qualified_class.remove_prefix(dot + 1);
    }
    struct Entry { std::string_view name; PieceIdentity id; };
    static constexpr std::array<Entry, 8> kClasses{{
        {"pawnwhite", {PieceKind::pawn, true}},     {"pawnblack", {PieceKind::pawn, false}},
        {"kingwhite", {PieceKind::king, true}},     {"kingblack", {PieceKind::king, false}},
        {"rookwhite", {PieceKind::rook, true}},     {"rookblack", {PieceKind::rook, false}},
        {"bishopwhite", {PieceKind::bishop, true}}, {"bishopblack", {PieceKind::bishop, false}}}};
    for (const auto& e : kClasses)
        if (EqualsFolded(qualified_class, e.name)) return e.id;
    return std::nullopt;
}

struct PiecePlacement {
    std::string_view object_name;
    PieceIdentity id;
    Square square;
};

// Level.Actors order (slots 276-283), which is the retail AllActors order and
// therefore the ChessSet slot order. Export order differs and only swaps
// attacker/defender roles in tied collisions.
inline constexpr std::array<PiecePlacement, 8> kLev5ChessPlacements{{
    {"BishopBlack0", {PieceKind::bishop, false}, {1, 2}},
    {"PawnBlack0", {PieceKind::pawn, false}, {4, 1}},
    {"BishopWhite0", {PieceKind::bishop, true}, {7, 1}},
    {"KingBlack0", {PieceKind::king, false}, {6, 3}},
    {"KingWhite0", {PieceKind::king, true}, {4, 3}},
    {"PawnWhite0", {PieceKind::pawn, true}, {6, 7}},
    {"RookBlack0", {PieceKind::rook, false}, {6, 6}},
    {"RookWhite0", {PieceKind::rook, true}, {1, 1}}}};
inline constexpr BoardGeometry kLev5ChessBoard{2, 3455, -374, 510, 510};
// The BlockAll gap on the north edge admits Harry only on column 3 or 4.
inline constexpr std::array<Square, 2> kLev5ChessEntrySquares{{{3, 7}, {4, 7}}};
inline constexpr std::string_view kLev5ChessExitEvent = "ExitCutscene";

inline Slots Lev5ChessInitialSlots() {
    Slots slots{};
    for (std::size_t i = 0; i < kLev5ChessPlacements.size(); ++i) slots[i] = kLev5ChessPlacements[i].square;
    return slots;
}

// ---------------------------------------------------------------------------
// Real-time board controller (Inactive -> GameActive -> HarrysMove <->
// ChessPiecesMove -> EndGame). The caller owns rendering and the player rig;
// it feeds Harry's touch and chosen directions and drains events.

struct ChessTuning {
    float piece_speed{100};           // ChessPiece GroundSpeed (uu/s)
    float harry_speed{200};           // VR rig glide speed between squares (uu/s)
    bool teleport_harry{};            // comfort: snap Harry instead of gliding
    float min_combat_seconds{4};      // PieceAttacking ends after fCombatTime > 4
    float attacker_clash_seconds{0.75F};
    float defender_clash_seconds{1.0F};
    float help_popup_seconds{10};     // HarrysMove iWait popup lifespan
    float touch_margin{0};            // Harry collision radius added to the CT_Box test
};

enum class Phase : std::uint8_t { inactive, centering, pieces_turn, harry_turn, harry_moving, won, harry_dead };
enum class PieceMotion : std::uint8_t { idle, moving, attacking, defending, destroyed };

enum class EventKind : std::uint8_t {
    game_started,   // locomotion/spells now locked (ChessMode)
    harry_turn,     // Harry may choose a square
    pieces_turn,    // pieces' pass begins
    piece_focus,    // VR replacement for the per-piece CutState camera
    piece_move,     // chess_piece_move sound + ChessTrail
    piece_arrived,  // trail shuts down
    combat_start,   // piece -> attacker, other -> defender
    clash,          // one sword/swordswipe sound for `piece`
    piece_explode,  // ChessExplo, 6 chunks, chess_piece_explode, piece removed
    harry_attacked, // ChessDeath: start the faint + reload (sent once)
    harry_move,     // Harry leaves his square
    harry_arrived,
    help_popup,     // ingame_help_25 for help_popup_seconds (first real turn)
    board_cleared,  // fire `exit_event` (ExitCutscene) and restore walking
};

struct Event {
    EventKind kind{};
    int piece{-1};
    int other{-1};
    Square square{};
    std::array<float, 3> position{};
    friend bool operator==(const Event&, const Event&) = default;
};

enum class MoveResult : std::uint8_t { accepted, not_your_turn, invalid_direction, off_board, occupied };

struct PieceSetup {
    PieceIdentity id;
    std::string object_name;
    std::array<float, 3> location{};
    std::int32_t yaw_units{};
};

struct PieceActor {
    PieceSetup setup;
    std::array<float, 3> position{};
    std::int32_t yaw_units{};
    PieceMotion motion{PieceMotion::idle};
    std::array<float, 2> target{};
    float combat_time{};
    float clash_timer{};
};

class Controller {
public:
    Controller() = default;
    Controller(BoardGeometry board, std::span<const PieceSetup> pieces, std::string exit_event,
               ChessTuning tuning = {})
        : board_(board), exit_event_(std::move(exit_event)), tuning_(tuning) {
        healthy_ = board_.Valid() && !pieces.empty() && pieces.size() <= static_cast<std::size_t>(kMaxPieces);
        if (!healthy_) return;
        setups_.assign(pieces.begin(), pieces.end());
        Reset();
    }

    // Squares Harry may first step on (empty = any). Kept across Reset().
    void SetEntrySquares(std::span<const Square> squares) { entry_squares_.assign(squares.begin(), squares.end()); }
    [[nodiscard]] const std::vector<Square>& entry_squares() const { return entry_squares_; }

    // Reload / retry: everything back to the authored layout.
    void Reset() {
        phase_ = Phase::inactive;
        pieces_.clear();
        slots_ = {};
        for (std::size_t i = 0; i < setups_.size(); ++i) {
            PieceActor actor;
            actor.setup = setups_[i];
            actor.position = setups_[i].location;
            actor.yaw_units = setups_[i].yaw_units;
            const auto square = board_.SquareAt(actor.position[0], actor.position[1]);
            if (PieceAt(slots_, square) >= 0) healthy_ = false;
            slots_[i] = square;
            pieces_.push_back(actor);
        }
        events_.clear();
        order_ = {};
        cursor_ = 0;
        active_ = -1;
        wait_ = 2;
        harry_square_ = {};
        harry_position_ = {};
        harry_target_ = {};
        current_ = {};
        turns_ = 0;
    }

    // Retail touch (baseHarry only, Inactive only). Returns true when the game starts.
    bool Touch(const std::array<float, 3>& harry) {
        if (!healthy_ || phase_ != Phase::inactive) return false;
        if (!std::isfinite(harry[0]) || !std::isfinite(harry[1]) || !std::isfinite(harry[2])) return false;
        if (!board_.Contains(harry[0], harry[1], tuning_.touch_margin)) return false;
        const auto square = board_.SquareAt(harry[0], harry[1]);
        // Retail level geometry (BlockAll) only lets Harry step on at the
        // authored entry squares; a touch anywhere else never starts the game.
        if (!entry_squares_.empty() && std::ranges::find(entry_squares_, square) == entry_squares_.end()) return false;
        // A piece standing on the touched square would be retail-undefined; refuse.
        if (PieceAt(slots_, square) >= 0) return false;
        harry_position_ = harry;
        harry_square_ = square;
        harry_target_ = board_.Centre(harry_square_);
        phase_ = Phase::centering;
        Push({EventKind::game_started, -1, -1, harry_square_, harry_position_});
        if (tuning_.teleport_harry) SnapHarry();
        return true;
    }

    MoveResult TryHarryMove(int direction) {
        if (phase_ != Phase::harry_turn) return MoveResult::not_your_turn;
        switch (CheckHarryMove(slots_, harry_square_, direction)) {
        case MoveCheck::invalid_direction: return MoveResult::invalid_direction;
        case MoveCheck::off_board: return MoveResult::off_board;
        case MoveCheck::occupied: return MoveResult::occupied;
        case MoveCheck::ok: break;
        }
        harry_square_ = Step(harry_square_, direction);
        harry_target_ = board_.Centre(harry_square_);
        phase_ = Phase::harry_moving;
        Push({EventKind::harry_move, -1, direction, harry_square_, harry_position_});
        if (tuning_.teleport_harry) SnapHarry();
        return MoveResult::accepted;
    }

    void Advance(float seconds) {
        if (!healthy_ || !std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.1F);
        switch (phase_) {
        case Phase::centering:
            if (MoveHarry(seconds)) {
                // GameActive -> HarrysMove: bHarrysMove was cleared on arrival,
                // so this entry only spends iWait and hands over to the pieces.
                --wait_;
                BeginPiecesTurn();
            }
            break;
        case Phase::harry_moving:
            if (MoveHarry(seconds)) {
                Push({EventKind::harry_arrived, -1, -1, harry_square_, harry_position_});
                BeginPiecesTurn();
            }
            break;
        case Phase::pieces_turn: AdvancePieces(seconds); break;
        case Phase::harry_dead: AdvanceAttackOnHarry(seconds); break;
        case Phase::inactive:
        case Phase::harry_turn:
        case Phase::won: break;
        }
    }

    [[nodiscard]] std::vector<Event> DrainEvents() { return std::exchange(events_, {}); }

    [[nodiscard]] bool healthy() const { return healthy_; }
    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] const Slots& slots() const { return slots_; }
    [[nodiscard]] const std::vector<PieceActor>& pieces() const { return pieces_; }
    [[nodiscard]] const BoardGeometry& board() const { return board_; }
    [[nodiscard]] const ChessTuning& tuning() const { return tuning_; }
    [[nodiscard]] const std::string& exit_event() const { return exit_event_; }
    [[nodiscard]] Square harry_square() const { return harry_square_; }
    [[nodiscard]] const std::array<float, 3>& harry_position() const { return harry_position_; }
    [[nodiscard]] int active_piece() const { return active_; }
    [[nodiscard]] int harry_turns() const { return turns_; }
    // ChessMode: no free locomotion, jumping or spells while the game runs.
    [[nodiscard]] bool player_locked() const {
        return phase_ != Phase::inactive && phase_ != Phase::won;
    }

private:
    void Push(Event e) { events_.push_back(e); }

    void SnapHarry() {
        harry_position_[0] = harry_target_[0];
        harry_position_[1] = harry_target_[1];
    }

    // True on arrival.
    bool MoveHarry(float seconds) {
        return MoveTowards(harry_position_, harry_target_, tuning_.harry_speed * seconds);
    }

    static bool MoveTowards(std::array<float, 3>& position, const std::array<float, 2>& target, float distance) {
        const float dx = target[0] - position[0], dy = target[1] - position[1];
        const float length = std::hypot(dx, dy);
        if (length <= distance || length < 1e-3F) {
            position[0] = target[0];
            position[1] = target[1];
            return true;
        }
        position[0] += dx / length * distance;
        position[1] += dy / length * distance;
        return false;
    }

    static std::int32_t YawTowards(const std::array<float, 3>& from, const std::array<float, 2>& to,
                                   std::int32_t fallback) {
        const float dx = to[0] - from[0], dy = to[1] - from[1];
        if (std::hypot(dx, dy) < 1e-3F) return fallback;
        return static_cast<std::int32_t>(std::lround(std::atan2(dy, dx) * 32768.0F / 3.14159265F)) & 0xffff;
    }

    void BeginPiecesTurn() {
        phase_ = Phase::pieces_turn;
        order_ = SortPieces(slots_, harry_square_);
        cursor_ = 0;
        Push({EventKind::pieces_turn, -1, -1, harry_square_, harry_position_});
        StartNextPiece();
    }

    void BeginHarryTurn() {
        active_ = -1;
        // HarrysMove.BeginState: spend iWait, then check the win.
        --wait_;
        if (!PiecesRemaining(slots_)) {
            phase_ = Phase::won;
            Push({EventKind::board_cleared, -1, -1, harry_square_, harry_position_});
            return;
        }
        phase_ = Phase::harry_turn;
        ++turns_;
        if (wait_ == 0) Push({EventKind::help_popup, -1, -1, harry_square_, harry_position_});
        Push({EventKind::harry_turn, -1, -1, harry_square_, harry_position_});
    }

    void StartNextPiece() {
        while (cursor_ < kMaxPieces && !slots_[static_cast<std::size_t>(order_[static_cast<std::size_t>(cursor_)])])
            ++cursor_;
        if (cursor_ >= kMaxPieces) {
            BeginHarryTurn();
            return;
        }
        active_ = order_[static_cast<std::size_t>(cursor_)];
        current_ = PlanStep(slots_, active_, harry_square_);
        auto& attacker = Piece(active_);
        const auto to = board_.Centre(current_.to);
        Push({EventKind::piece_focus, active_, -1, current_.from, attacker.position});
        if (current_.outcome == StepOutcome::move) {
            attacker.motion = PieceMotion::moving;
            attacker.target = to;
            Push({EventKind::piece_move, active_, -1, current_.to, attacker.position});
        } else {
            // The attacker walks halfway toward the target square.
            const auto from = board_.Centre(current_.from);
            attacker.motion = PieceMotion::attacking;
            attacker.target = {(from[0] + to[0]) * 0.5F, (from[1] + to[1]) * 0.5F};
            attacker.combat_time = 0;
            attacker.clash_timer = 0;
            if (current_.outcome == StepOutcome::attack_piece) {
                auto& defender = Piece(current_.defender);
                defender.motion = PieceMotion::defending;
                defender.combat_time = 0;
                defender.clash_timer = 0;
                defender.yaw_units = YawTowards(defender.position, from, defender.yaw_units);
                Push({EventKind::combat_start, active_, current_.defender, current_.to, attacker.position});
            } else {
                // Harry dies as soon as the attack starts; the reload must
                // only be requested once even though retail sends it twice.
                phase_ = Phase::harry_dead;
                Push({EventKind::harry_attacked, active_, -1, current_.to, harry_position_});
            }
        }
        attacker.yaw_units = YawTowards(attacker.position, attacker.target, attacker.yaw_units);
    }

    void Clash(PieceActor& actor, int index, float seconds, float interval) {
        actor.clash_timer += seconds;
        if (interval > 0 && actor.clash_timer >= interval) {
            actor.clash_timer -= interval;
            Push({EventKind::clash, index, -1, current_.to, actor.position});
        }
    }

    void AdvancePieces(float seconds) {
        if (active_ < 0) return;
        auto& attacker = Piece(active_);
        const bool arrived = MoveTowards(attacker.position, attacker.target, tuning_.piece_speed * seconds);
        if (current_.outcome == StepOutcome::move) {
            if (!arrived) return;
            attacker.motion = PieceMotion::idle;
            ApplyStep(slots_, current_);
            Push({EventKind::piece_arrived, active_, -1, current_.to, attacker.position});
        } else {
            attacker.combat_time += seconds;
            Clash(attacker, active_, seconds, tuning_.attacker_clash_seconds);
            auto& defender = Piece(current_.defender);
            defender.combat_time += seconds;
            Clash(defender, current_.defender, seconds, tuning_.defender_clash_seconds);
            if (!arrived || attacker.combat_time <= tuning_.min_combat_seconds) return;
            attacker.motion = PieceMotion::destroyed;
            defender.motion = PieceMotion::destroyed;
            Push({EventKind::piece_explode, active_, current_.defender, current_.to, attacker.position});
            Push({EventKind::piece_explode, current_.defender, active_, current_.to, defender.position});
            ApplyStep(slots_, current_);
        }
        ++cursor_;
        StartNextPiece();
    }

    void AdvanceAttackOnHarry(float seconds) {
        if (active_ < 0) return;
        auto& attacker = Piece(active_);
        MoveTowards(attacker.position, attacker.target, tuning_.piece_speed * seconds);
        attacker.combat_time += seconds;
        Clash(attacker, active_, seconds, tuning_.attacker_clash_seconds);
    }

    PieceActor& Piece(int index) { return pieces_[static_cast<std::size_t>(index)]; }

    BoardGeometry board_{};
    std::string exit_event_;
    ChessTuning tuning_{};
    std::vector<PieceSetup> setups_;
    std::vector<Square> entry_squares_;
    std::vector<PieceActor> pieces_;
    Slots slots_{};
    std::vector<Event> events_;
    std::array<int, kMaxPieces> order_{};
    int cursor_{};
    int active_{-1};
    int wait_{2};
    int turns_{};
    PieceStep current_{};
    Square harry_square_{};
    std::array<float, 3> harry_position_{};
    std::array<float, 2> harry_target_{};
    Phase phase_{Phase::inactive};
    bool healthy_{};
};

inline std::vector<PieceSetup> Lev5ChessPieceSetups() {
    std::vector<PieceSetup> setups;
    for (const auto& p : kLev5ChessPlacements) {
        const auto c = kLev5ChessBoard.Centre(p.square);
        setups.push_back({p.id, std::string(p.object_name), {c[0], c[1], -359}, 16384});
    }
    return setups;
}

}  // namespace hpvr::quest::chess
