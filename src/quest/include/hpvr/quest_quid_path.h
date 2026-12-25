#pragma once

// InterpolationPoint path runtime for the Quidditch pawns, players and Harry's
// scripted flights (intro lift-off, catch pursuit, victory lap).
//
// Retail facts:
// - points are grouped by Tag and ordered by Position (Positions are not
//   contiguous); the serialized Next/Prev links are stale and are rebuilt;
// - segment A->B is the cubic Bezier A, A+A.StartControlPoint,
//   B+B.EndControlPoint, B;
// - DesiredSpeed is per point (uu/s); a path ends at a bEndOfPath point and
//   otherwise loops back to its first point;
// - FlyOnPath places the mover on Position 0 and heads for its Next point;
//   when Positions collide the serialized Next chain decides the order,
//   starting at the first such point in actor order (retail AllActors).
// - InterpolationPoint.uc: DesiredSpeed is kept "as average for each
//   spline" and PathDist measures the spline ending at the point, so a leg runs
//   at the speed of the point it ends on.
// Inferred (InterpolationManager is native and was not observed at runtime):
// a point without DesiredSpeed inherits the previous authored speed.
//
// Map 9 (RemChase) has a similar follower in quest_interp_path.h.

#include "hpvr/quest_quid_types.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hpvr::quest::quidditch {

struct InterpPoint {
    std::int32_t actor_reference = 0;
    int position = 0;
    Vec3 location{};
    Vec3 start_control{};
    Vec3 end_control{};
    float desired_speed = 0;
    bool speed_serialized = false;
    bool end_of_path = false;
    // Serialized Next link (actor reference), used only to order points
    // whose Positions collide (IPBludger0 has two Position-0 points).
    std::int32_t next_reference = 0;
};

struct PathSegment {
    std::array<Vec3, 4> control{};
    float speed_begin = 0, speed_end = 0;
    float length = 0;
    // Cumulative arc length at kArcSamples evenly spaced parameter values.
    std::vector<float> arc;
};

struct InterpPath {
    std::string tag;                 // folded tag
    std::vector<InterpPoint> points; // sorted by position
    std::vector<PathSegment> segments;
    bool looping = false;
    float total_length = 0;
};

inline constexpr unsigned kArcSamples = 24;
inline constexpr float kDefaultPathSpeed = 400.0F; // fallback when no point has a speed

// Sorts points, validates, resolves speeds and builds Bezier segments.
// Returns an empty optional with error text on invalid input.
[[nodiscard]] std::optional<InterpPath> BuildPath(std::string tag, std::vector<InterpPoint> points,
                                                  std::string* error = nullptr);

// Groups points by tag (case-insensitive) and builds every path.
[[nodiscard]] std::map<std::string, InterpPath> BuildPaths(const std::vector<std::pair<std::string, InterpPoint>>& tagged,
                                                           std::string* error = nullptr);

// QuidPlayer.SplicePaths: the intro path's bEndOfPath point takes the
// location, speed and controls of the main path point with the given
// Position, so the intro flows into the loop. Rebuilds the intro segments.
bool SplicePaths(InterpPath& intro, const InterpPath& main, int main_position = 0);

// QuidditchPawn/QuidPlayer GetBackOnPath: a 2-point open path from the
// current pose to the second-closest point of `path` (closest when only one
// exists). Returns the target point's Position through `return_position`.
[[nodiscard]] std::optional<InterpPath> MakeReturnPath(const InterpPath& path, const Vec3& from,
                                                       const Vec3& forward, float speed,
                                                       int* return_position = nullptr);

[[nodiscard]] Vec3 EvaluateSegment(const PathSegment& segment, float t);
[[nodiscard]] Vec3 SegmentTangent(const PathSegment& segment, float t);

struct PathCursor {
    std::size_t segment = 0;
    float distance = 0; // arc distance into the segment
    bool finished = false;
};

struct PathSample {
    Vec3 position{};
    Vec3 forward{1, 0, 0};
    float speed = 0;
};

// Cursor at the point with the given Position (default: the first point).
[[nodiscard]] PathCursor CursorAtPosition(const InterpPath& path, int position);
[[nodiscard]] PathSample Sample(const InterpPath& path, const PathCursor& cursor);

// Advances by speed*dt along the path, where speed is the interpolated
// DesiredSpeed multiplied by speed_scale. Returns true when the path ended in
// this call (open paths only); looping paths wrap.
bool Advance(const InterpPath& path, PathCursor& cursor, float delta_seconds, float speed_scale = 1.0F);

} // namespace hpvr::quest::quidditch
