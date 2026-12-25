#pragma once

// Follower for Engine.InterpolationPoint paths as authored in the KAT-modified HP1 engine (Bezier
// StartControlPoint/EndControlPoint, PathDist, DesiredSpeed, bEndOfPath). The native
// InterpolationManager is not available, so the curve evaluation below is inferred from the
// serialized data:
//   * points of one Tag are ordered by Position (serialized Next/Prev links are
//     stale editor data and are ignored, as InterpolationPoint.BeginPlay does);
//   * a path without bEndOfPath wraps from its highest Position back to the
//     lowest one;
//   * segment i -> i+1 is the cubic Bezier
//       P_i, P_i + StartControlPoint_i, P_{i+1} + EndControlPoint_{i+1}, P_{i+1}
//     (in Lev2_RemChase every EndControlPoint is the negated StartControlPoint,
//     which makes this C1-continuous; PathDist_{i+1} is the arc length of the
//     segment arriving at point i+1, verified within 1% on all 46 IPDraco
//     segments, and PathDist of Position 0 is the closing segment's length).
// All coordinates are Unreal units with z up.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace hpvr::quest::interp {

using Point = std::array<float, 3>;

struct PathPoint {
    std::int32_t reference{};
    float position{};
    Point location{};
    Point start_control{};
    Point end_control{};
    float desired_speed{};
    float path_dist{};
    bool end_of_path{};
};

inline constexpr unsigned kSamplesPerSegment = 24;

struct Segment {
    std::size_t from{}, to{};
    float length{};
    std::array<float, kSamplesPerSegment + 1> cumulative{};
};

struct Path {
    bool valid{};
    std::string error;
    std::string tag;
    std::vector<PathPoint> points;
    std::vector<Segment> segments;
    // Index of the segment the follower re-enters after the last one; equal to
    // segments.size() for a path that ends (bEndOfPath).
    std::size_t loop_segment{};
    bool loop{};
    float length{};
};

namespace path_detail {
inline bool Finite(const Point& p) {
    return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]) &&
        std::abs(p[0]) < 1.0e6F && std::abs(p[1]) < 1.0e6F && std::abs(p[2]) < 1.0e6F;
}
inline Point Add(const Point& a, const Point& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Point Sub(const Point& a, const Point& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Point Scale(const Point& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline float Dot(const Point& a, const Point& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float Length(const Point& a) { return std::sqrt(Dot(a, a)); }
inline Point Normalize(const Point& a) {
    const float l = Length(a);
    return l > 1.0e-6F ? Scale(a, 1.0F / l) : Point{};
}
inline std::array<Point, 4> Controls(const Path& path, const Segment& segment) {
    const auto& a = path.points[segment.from];
    const auto& b = path.points[segment.to];
    return {a.location, Add(a.location, a.start_control), Add(b.location, b.end_control), b.location};
}
inline Point Bezier(const std::array<Point, 4>& c, float t) {
    const float u = 1 - t;
    const float b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
    Point out{};
    for (unsigned axis = 0; axis < 3; ++axis)
        out[axis] = b0 * c[0][axis] + b1 * c[1][axis] + b2 * c[2][axis] + b3 * c[3][axis];
    return out;
}
inline Point BezierTangent(const std::array<Point, 4>& c, float t) {
    const float u = 1 - t;
    Point out{};
    for (unsigned axis = 0; axis < 3; ++axis)
        out[axis] = 3 * u * u * (c[1][axis] - c[0][axis]) + 6 * u * t * (c[2][axis] - c[1][axis]) +
            3 * t * t * (c[3][axis] - c[2][axis]);
    return out;
}
inline Segment Measure(const Path& path, std::size_t from, std::size_t to) {
    Segment segment{from, to, 0, {}};
    const auto c = Controls(path, segment);
    Point previous = c[0];
    for (unsigned i = 1; i <= kSamplesPerSegment; ++i) {
        const auto point = Bezier(c, float(i) / float(kSamplesPerSegment));
        segment.length += Length(Sub(point, previous));
        segment.cumulative[i] = segment.length;
        previous = point;
    }
    return segment;
}
// Arc-length -> curve parameter by the sampled table.
inline float ParameterAt(const Segment& segment, float distance) {
    if (segment.length <= 0) return 1;
    distance = std::clamp(distance, 0.0F, segment.length);
    const auto it = std::lower_bound(segment.cumulative.begin() + 1, segment.cumulative.end(), distance);
    const auto index = static_cast<std::size_t>(std::min<std::ptrdiff_t>(
        it - segment.cumulative.begin(), static_cast<std::ptrdiff_t>(kSamplesPerSegment)));
    const float lo = segment.cumulative[index - 1], hi = segment.cumulative[index];
    const float local = hi > lo ? (distance - lo) / (hi - lo) : 1;
    return (float(index - 1) + local) / float(kSamplesPerSegment);
}
inline void Finish(Path& path) {
    path.segments.clear();
    path.length = 0;
    const auto count = path.points.size();
    for (std::size_t i = 0; i + 1 < count; ++i) path.segments.push_back(Measure(path, i, i + 1));
    if (path.loop) path.segments.push_back(Measure(path, count - 1, path.loop_segment));
    for (const auto& segment : path.segments) path.length += segment.length;
}
} // namespace path_detail

// Builds one path from the points that share a Tag. Positions must be unique.
[[nodiscard]] inline Path BuildPath(std::string tag, std::vector<PathPoint> points) {
    using namespace path_detail;
    Path path;
    path.tag = std::move(tag);
    std::ranges::sort(points, [](const auto& a, const auto& b) { return a.position < b.position; });
    if (points.size() < 2) {
        path.error = "Interpolation path needs at least two points: " + path.tag;
        return path;
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& p = points[i];
        if (!std::isfinite(p.position) || !Finite(p.location) || !Finite(p.start_control) ||
            !Finite(p.end_control) || !std::isfinite(p.desired_speed) || p.desired_speed < 0) {
            path.error = "Invalid interpolation point on path " + path.tag;
            return path;
        }
        if (i > 0 && points[i - 1].position == p.position) {
            path.error = "Duplicate interpolation Position on path " + path.tag;
            return path;
        }
        if (p.end_of_path && i + 1 != points.size()) {
            path.error = "bEndOfPath before the last Position on path " + path.tag;
            return path;
        }
    }
    path.points = std::move(points);
    path.loop = !path.points.back().end_of_path;
    path.loop_segment = 0;
    Finish(path);
    if (!(path.length > 0)) {
        path.error = "Degenerate interpolation path " + path.tag;
        return path;
    }
    if (!path.loop) path.loop_segment = path.segments.size();
    path.valid = true;
    return path;
}

// QuidPlayer.SplicePaths: the intro path runs into the main path. The intro's
// final point is overwritten by the main path's first point (location, speed,
// control points) and the result loops back onto the main path only.
[[nodiscard]] inline Path SplicePaths(const Path& intro, const Path& main) {
    Path path;
    if (!intro.valid || !main.valid || intro.points.empty() || main.points.empty()) {
        path.error = "Cannot splice invalid interpolation paths";
        return path;
    }
    path.tag = intro.tag + "+" + main.tag;
    path.points.assign(intro.points.begin(), intro.points.end() - 1);
    const std::size_t join = path.points.size();
    for (auto point : main.points) {
        point.end_of_path = false;
        path.points.push_back(point);
    }
    path.points.back().end_of_path = main.points.back().end_of_path;
    path.loop = main.loop;
    path.loop_segment = join;
    path_detail::Finish(path);
    if (!path.loop) path.loop_segment = path.segments.size();
    path.valid = path.length > 0;
    if (!path.valid) path.error = "Degenerate spliced interpolation path";
    return path;
}

struct Follower {
    std::size_t segment{};
    float distance{};  // within the current segment
    bool finished{};
    unsigned laps{};
};

struct Sample {
    Point location{};
    Point forward{1, 0, 0};
    float desired_speed{};
    std::size_t segment{};
};

[[nodiscard]] inline Sample Evaluate(const Path& path, const Follower& follower) {
    using namespace path_detail;
    Sample out;
    if (!path.valid || path.segments.empty()) return out;
    const auto index = std::min(follower.segment, path.segments.size() - 1);
    const auto& segment = path.segments[index];
    const auto c = Controls(path, segment);
    const float t = follower.finished ? 1.0F : ParameterAt(segment, follower.distance);
    out.location = Bezier(c, t);
    auto tangent = Normalize(BezierTangent(c, t));
    if (Length(tangent) == 0) tangent = Normalize(Sub(c[3], c[0]));
    if (Length(tangent) > 0) out.forward = tangent;
    const float a = path.points[segment.from].desired_speed, b = path.points[segment.to].desired_speed;
    out.desired_speed = a + (b - a) * t;
    out.segment = index;
    return out;
}

// Starts at the point with the given Position (QuidPlayer.FlyOnPath).
[[nodiscard]] inline Follower StartAt(const Path& path, float position = 0) {
    Follower follower;
    if (!path.valid) {
        follower.finished = true;
        return follower;
    }
    for (std::size_t i = 0; i < path.segments.size(); ++i)
        if (path.points[path.segments[i].from].position >= position) {
            follower.segment = i;
            return follower;
        }
    follower.finished = !path.loop;
    return follower;
}

// Advances by an arc length in Unreal units. Returns true on the frame the
// follower reaches the end of a bEndOfPath path (FinishedInterpolation).
inline bool Advance(const Path& path, Follower& follower, float distance) {
    if (!path.valid || follower.finished || !std::isfinite(distance) || distance <= 0) return false;
    // Bounded: one call never runs more than one full lap of segments.
    for (std::size_t guard = 0; guard <= path.segments.size() + 1; ++guard) {
        const auto& segment = path.segments[follower.segment];
        const float remaining = segment.length - follower.distance;
        if (distance < remaining) {
            follower.distance += distance;
            return false;
        }
        distance -= remaining;
        if (follower.segment + 1 < path.segments.size()) {
            ++follower.segment;
            follower.distance = 0;
            continue;
        }
        if (!path.loop) {
            follower.distance = segment.length;
            follower.finished = true;
            return true;
        }
        follower.segment = path.loop_segment;
        follower.distance = 0;
        ++follower.laps;
    }
    return false;
}

// Distance travelled along the path from its first segment (excluding laps).
[[nodiscard]] inline float Progress(const Path& path, const Follower& follower) {
    float total = 0;
    for (std::size_t i = 0; i < follower.segment && i < path.segments.size(); ++i) total += path.segments[i].length;
    return total + follower.distance;
}

// Index of the authored point nearest to a location (linear scan, as the
// referee's NearestPathPoint does).
[[nodiscard]] inline std::size_t NearestPoint(const Path& path, const Point& location) {
    std::size_t best = 0;
    float best_distance = INFINITY;
    for (std::size_t i = 0; i < path.points.size(); ++i) {
        const auto d = path_detail::Sub(path.points[i].location, location);
        const float squared = path_detail::Dot(d, d);
        if (squared < best_distance) {
            best_distance = squared;
            best = i;
        }
    }
    return best;
}

// Wrong-way rule of RemembrallReferee: with S1 the direction arriving at the
// nearest point and S2 the direction leaving it, the heading is wrong when the
// mean of heading.S1 and heading.S2 is below the threshold (-0.2 retail).
[[nodiscard]] inline bool GoingWrongWay(const Path& path, const Point& location, const Point& heading,
                                        float threshold = -0.2F) {
    using namespace path_detail;
    if (!path.valid || path.points.size() < 2 || !Finite(location) || !Finite(heading)) return false;
    const auto h = Normalize(heading);
    if (Length(h) == 0) return false;
    const auto count = path.points.size();
    const auto i = NearestPoint(path, location);
    const auto previous = i > 0 ? i - 1 : (path.loop ? count - 1 : i);
    const auto next = i + 1 < count ? i + 1 : (path.loop ? std::size_t{0} : i);
    const auto s1 = Normalize(Sub(path.points[i].location, path.points[previous].location));
    const auto s2 = Normalize(Sub(path.points[next].location, path.points[i].location));
    unsigned terms = 0;
    float sum = 0;
    if (Length(s1) > 0) { sum += Dot(h, s1); ++terms; }
    if (Length(s2) > 0) { sum += Dot(h, s2); ++terms; }
    return terms > 0 && sum / float(terms) < threshold;
}

} // namespace hpvr::quest::interp
