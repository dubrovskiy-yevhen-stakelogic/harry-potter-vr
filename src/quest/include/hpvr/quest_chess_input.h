#pragma once

// VR replacement for the retail ChessMode turn input (yaw octant + forward
// key + ChessSelectFlaredSquare marker). The player points the wand at the
// board; the neighbour square closest to the pointed direction is hovered and
// a trigger press commits it. Unreal units; the caller converts the wand ray
// from scene space.

#include "hpvr/quest_chess.h"

#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace hpvr::quest::chess {

struct Ray {
    std::array<float, 3> origin{};
    std::array<float, 3> direction{};
};

// Intersection with the horizontal plane z = plane_z; only forward hits.
inline std::optional<std::array<float, 2>> HitPlane(const Ray& ray, float plane_z, float max_distance = 4000) {
    const auto& o = ray.origin;
    const auto& d = ray.direction;
    for (float v : {o[0], o[1], o[2], d[0], d[1], d[2], plane_z})
        if (!std::isfinite(v)) return std::nullopt;
    if (std::abs(d[2]) < 1e-6F) return std::nullopt;
    const float t = (plane_z - o[2]) / d[2];
    const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (t <= 0 || t * length > max_distance) return std::nullopt;
    return std::array<float, 2>{o[0] + d[0] * t, o[1] + d[1] * t};
}

struct Highlight {
    int direction{};
    Square square{};
    std::array<float, 2> centre{};
    bool valid{};  // false: occupied (draw as blocked, cannot be committed)
};

// Only on-board neighbours are listed, so the VR marker never shows the
// clamped, unreachable square the retail marker could show on an edge.
inline std::vector<Highlight> NeighbourHighlights(const BoardGeometry& board, const Slots& slots, Square harry) {
    std::vector<Highlight> out;
    for (int d = 0; d < 8; ++d) {
        const auto check = CheckHarryMove(slots, harry, d);
        if (check == MoveCheck::off_board || check == MoveCheck::invalid_direction) continue;
        const auto s = Step(harry, d);
        out.push_back({d, s, board.Centre(s), check == MoveCheck::ok});
    }
    return out;
}

// Direction pointed at by a board-plane hit: the octant from Harry's square
// centre to the hit, provided the hit is on (or just beyond) the board and
// far enough from Harry's own square to be unambiguous.
inline std::optional<int> DirectionFromHit(const BoardGeometry& board, Square harry,
                                           const std::array<float, 2>& hit, float dead_zone_squares = 0.35F) {
    if (!board.Contains(hit[0], hit[1], board.SquareSize())) return std::nullopt;
    const auto c = board.Centre(harry);
    const float dx = hit[0] - c[0], dy = hit[1] - c[1];
    if (std::hypot(dx, dy) < dead_zone_squares * board.SquareSize()) return std::nullopt;
    return OctantFromVector(dx, dy);
}

inline std::optional<int> PointedDirection(const BoardGeometry& board, Square harry, const Ray& ray,
                                           float plane_z) {
    const auto hit = HitPlane(ray, plane_z);
    if (!hit) return std::nullopt;
    return DirectionFromHit(board, harry, *hit);
}

// Hover + commit with a rising trigger edge. A blocked or off-board hover is
// shown but never committed, so it cannot cost Harry the turn.
class Selector {
public:
    struct Output {
        std::optional<int> hovered;  // direction drawn highlighted
        bool hovered_valid{};
        std::optional<int> commit;   // pass to Controller::TryHarryMove
        bool rejected{};             // trigger pressed on a blocked square (play a soft "no")
    };

    Output Update(const Slots& slots, Square harry, std::optional<int> pointed, bool trigger) {
        Output out;
        out.hovered = pointed;
        if (pointed) out.hovered_valid = CheckHarryMove(slots, harry, *pointed) == MoveCheck::ok;
        const bool pressed = trigger && !trigger_;
        trigger_ = trigger;
        if (pressed && pointed) {
            if (out.hovered_valid) out.commit = pointed;
            else out.rejected = true;
        }
        return out;
    }
    void Reset() { trigger_ = false; }

private:
    bool trigger_{};
};

}  // namespace hpvr::quest::chess
