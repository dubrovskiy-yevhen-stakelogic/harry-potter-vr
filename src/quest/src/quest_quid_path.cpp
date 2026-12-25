#include "hpvr/quest_quid_path.h"

#include <algorithm>
#include <set>

namespace hpvr::quest::quidditch {
namespace {

bool Fail(std::string* error, std::string text) {
    if (error) *error = std::move(text);
    return false;
}

PathSegment MakeSegment(const InterpPoint& a, const InterpPoint& b) {
    PathSegment segment;
    segment.control = {a.location, Add(a.location, a.start_control), Add(b.location, b.end_control), b.location};
    segment.speed_begin = a.desired_speed;
    segment.speed_end = b.desired_speed;
    segment.arc.resize(kArcSamples + 1);
    Vec3 previous = segment.control[0];
    float total = 0;
    segment.arc[0] = 0;
    for (unsigned i = 1; i <= kArcSamples; ++i) {
        const Vec3 point = EvaluateSegment(segment, static_cast<float>(i) / static_cast<float>(kArcSamples));
        total += Distance(point, previous);
        segment.arc[i] = total;
        previous = point;
    }
    segment.length = total;
    return segment;
}

float ParameterAt(const PathSegment& segment, float distance) {
    if (segment.length <= 0 || segment.arc.size() < 2) return 1.0F;
    distance = std::clamp(distance, 0.0F, segment.length);
    const auto upper = std::upper_bound(segment.arc.begin(), segment.arc.end(), distance);
    if (upper == segment.arc.end()) return 1.0F;
    const auto index = static_cast<std::size_t>(std::max<std::ptrdiff_t>(1, upper - segment.arc.begin()));
    const float a = segment.arc[index - 1], b = segment.arc[index];
    const float local = b > a ? (distance - a) / (b - a) : 0.0F;
    return (static_cast<float>(index - 1) + local) / static_cast<float>(segment.arc.size() - 1);
}

// InterpolationPoint.DesiredSpeed: "try to maintain as average for each spline",
// and PathDist is the "length of spline path ending at this point": the whole leg runs at
// the speed of the point it ends on (InterpolationManager.Dest). The first point's speed is
// never used, which is why IPGHarry_Intro can start at 10 and still lift off in 3 s.
float SpeedAt(const PathSegment& segment) {
    return std::max(segment.speed_end, 5.0F);  // floor: an authored 0 would never arrive
}

void RebuildSegments(InterpPath& path) {
    path.segments.clear();
    path.total_length = 0;
    const std::size_t count = path.points.size();
    const std::size_t segments = path.looping ? count : count - 1;
    for (std::size_t i = 0; i < segments; ++i) {
        path.segments.push_back(MakeSegment(path.points[i], path.points[(i + 1) % count]));
        path.total_length += path.segments.back().length;
    }
}

// Positions are normally unique. When they collide, follow the serialized
// Next links from the first lowest-Position point (in actor order) and
// renumber; returns false when the chain cannot order every point.
bool OrderByNextChain(std::vector<InterpPoint>& points) {
    std::set<int> seen;
    bool duplicate = false;
    for (const auto& point : points) duplicate = !seen.insert(point.position).second || duplicate;
    if (!duplicate) return true;
    std::size_t start = 0;
    for (std::size_t i = 1; i < points.size(); ++i)
        if (points[i].position < points[start].position) start = i;
    std::vector<InterpPoint> ordered;
    std::set<std::int32_t> visited;
    std::size_t current = start;
    while (ordered.size() < points.size()) {
        if (!visited.insert(points[current].actor_reference).second) break;
        ordered.push_back(points[current]);
        if (points[current].end_of_path) break;
        const auto next = std::ranges::find_if(points, [&](const auto& p) {
            return p.actor_reference != 0 && p.actor_reference == points[current].next_reference;
        });
        if (next == points.end()) break;
        current = static_cast<std::size_t>(next - points.begin());
    }
    if (ordered.size() < 2) return false;
    for (std::size_t i = 0; i < ordered.size(); ++i) ordered[i].position = static_cast<int>(i);
    points = std::move(ordered);
    return true;
}

} // namespace

Vec3 EvaluateSegment(const PathSegment& segment, float t) {
    t = std::clamp(t, 0.0F, 1.0F);
    const float u = 1 - t;
    const float b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
    Vec3 result{};
    for (std::size_t axis = 0; axis < 3; ++axis)
        result[axis] = b0 * segment.control[0][axis] + b1 * segment.control[1][axis] +
                       b2 * segment.control[2][axis] + b3 * segment.control[3][axis];
    return result;
}

Vec3 SegmentTangent(const PathSegment& segment, float t) {
    t = std::clamp(t, 0.0F, 1.0F);
    const float u = 1 - t;
    Vec3 result{};
    for (std::size_t axis = 0; axis < 3; ++axis)
        result[axis] = 3 * u * u * (segment.control[1][axis] - segment.control[0][axis]) +
                       6 * u * t * (segment.control[2][axis] - segment.control[1][axis]) +
                       3 * t * t * (segment.control[3][axis] - segment.control[2][axis]);
    return Normalize(result, Normalize(Sub(segment.control[3], segment.control[0])));
}

std::optional<InterpPath> BuildPath(std::string tag, std::vector<InterpPoint> points, std::string* error) {
    InterpPath path;
    path.tag = Fold(tag);
    if (path.tag.empty()) { Fail(error, "Interpolation path without tag"); return std::nullopt; }
    if (!OrderByNextChain(points)) {
        Fail(error, "Duplicate interpolation Position in " + path.tag);
        return std::nullopt;
    }
    std::ranges::stable_sort(points, [](const auto& a, const auto& b) { return a.position < b.position; });
    std::set<int> positions;
    for (const auto& point : points) {
        if (!positions.insert(point.position).second) {
            Fail(error, "Duplicate interpolation Position in " + path.tag);
            return std::nullopt;
        }
        if (!Finite(point.location) || !Finite(point.start_control) || !Finite(point.end_control) ||
            !std::isfinite(point.desired_speed) || point.desired_speed < 0) {
            Fail(error, "Non-finite interpolation point in " + path.tag);
            return std::nullopt;
        }
    }
    const auto end = std::ranges::find_if(points, [](const auto& point) { return point.end_of_path; });
    path.looping = end == points.end();
    if (!path.looping) points.erase(end + 1, points.end());
    if (points.size() < 2) { Fail(error, "Interpolation path " + path.tag + " has fewer than 2 points"); return std::nullopt; }
    // Resolve speeds: inherit the previous authored speed; leading gaps take
    // the first authored speed; a path with no speed uses the fallback.
    float first = kDefaultPathSpeed;
    for (const auto& point : points) if (point.speed_serialized) { first = point.desired_speed; break; }
    float current = first;
    for (auto& point : points) {
        if (point.speed_serialized) current = point.desired_speed;
        else point.desired_speed = current;
    }
    path.points = std::move(points);
    RebuildSegments(path);
    if (!std::isfinite(path.total_length) || path.total_length <= 0) {
        Fail(error, "Degenerate interpolation path " + path.tag);
        return std::nullopt;
    }
    return path;
}

std::map<std::string, InterpPath> BuildPaths(const std::vector<std::pair<std::string, InterpPoint>>& tagged,
                                             std::string* error) {
    std::map<std::string, std::vector<InterpPoint>> grouped;
    for (const auto& [tag, point] : tagged) grouped[Fold(tag)].push_back(point);
    std::map<std::string, InterpPath> result;
    for (auto& [tag, points] : grouped) {
        std::string local;
        auto path = BuildPath(tag, std::move(points), &local);
        if (!path) {
            if (error) *error = local;
            return {};
        }
        result.emplace(tag, std::move(*path));
    }
    return result;
}

bool SplicePaths(InterpPath& intro, const InterpPath& main, int main_position) {
    if (intro.looping || intro.points.empty()) return false;
    const auto splice = std::ranges::find_if(main.points, [&](const auto& p) { return p.position == main_position; });
    if (splice == main.points.end()) return false;
    auto& end = intro.points.back();
    end.location = splice->location;
    end.desired_speed = splice->desired_speed;
    end.start_control = splice->start_control;
    end.end_control = splice->end_control;
    RebuildSegments(intro);
    return intro.total_length > 0;
}

std::optional<InterpPath> MakeReturnPath(const InterpPath& path, const Vec3& from, const Vec3& forward,
                                         float speed, int* return_position) {
    if (path.points.empty() || !Finite(from)) return std::nullopt;
    const InterpPoint* closest = nullptr;
    const InterpPoint* second = nullptr;
    float closest_distance = 1.0e30F, second_distance = 1.0e30F;
    for (const auto& point : path.points) {
        const float d = Distance(from, point.location);
        if (d < closest_distance) {
            second = closest; second_distance = closest_distance;
            closest = &point; closest_distance = d;
        } else if (d < second_distance) {
            second = &point; second_distance = d;
        }
    }
    if (!second) second = closest;
    InterpPoint start;
    start.position = 0;
    start.location = from;
    const Vec3 heading = Normalize(forward);
    start.start_control = Scale(heading, 1000.0F);
    start.end_control = Scale(heading, -1000.0F);
    start.desired_speed = std::isfinite(speed) && speed > 0 ? speed : second->desired_speed;
    start.speed_serialized = true;
    InterpPoint target = *second;
    target.position = 1;
    target.end_of_path = true;
    target.speed_serialized = true;
    if (return_position) *return_position = second->position;
    return BuildPath("returnpath", {start, target});
}

PathCursor CursorAtPosition(const InterpPath& path, int position) {
    PathCursor cursor;
    for (std::size_t i = 0; i < path.points.size(); ++i)
        if (path.points[i].position == position) {
            cursor.segment = std::min(i, path.segments.empty() ? 0 : path.segments.size() - 1);
            if (!path.looping && i >= path.segments.size()) {
                cursor.distance = path.segments.empty() ? 0 : path.segments.back().length;
                cursor.finished = true;
            }
            return cursor;
        }
    return cursor;
}

PathSample Sample(const InterpPath& path, const PathCursor& cursor) {
    PathSample sample;
    if (path.segments.empty()) {
        if (!path.points.empty()) sample.position = path.points.front().location;
        return sample;
    }
    const auto& segment = path.segments[std::min(cursor.segment, path.segments.size() - 1)];
    const float t = ParameterAt(segment, cursor.distance);
    sample.position = EvaluateSegment(segment, t);
    sample.forward = SegmentTangent(segment, t);
    sample.speed = SpeedAt(segment);
    return sample;
}

bool Advance(const InterpPath& path, PathCursor& cursor, float delta_seconds, float speed_scale) {
    if (cursor.finished || path.segments.empty() || !std::isfinite(delta_seconds) || delta_seconds <= 0 ||
        !std::isfinite(speed_scale) || speed_scale <= 0)
        return false;
    float remaining_time = std::min(delta_seconds, 1.0F);
    for (unsigned guard = 0; guard < 4096 && remaining_time > 0; ++guard) {
        if (cursor.segment >= path.segments.size()) cursor.segment = 0;
        const auto& segment = path.segments[cursor.segment];
        const float speed = SpeedAt(segment) * speed_scale;
        const float left = segment.length - cursor.distance;
        const float step_limit = std::max(segment.length / 8.0F, 1.0F);
        const float step = std::min({speed * remaining_time, left, step_limit});
        if (step <= 0 && left <= 0) {
            // Move to the next segment.
            if (cursor.segment + 1 < path.segments.size()) {
                ++cursor.segment;
                cursor.distance = 0;
                continue;
            }
            if (path.looping) {
                cursor.segment = 0;
                cursor.distance = 0;
                continue;
            }
            cursor.distance = segment.length;
            cursor.finished = true;
            return true;
        }
        cursor.distance += step;
        remaining_time -= speed > 0 ? step / speed : remaining_time;
    }
    if (!path.looping && cursor.segment + 1 == path.segments.size() &&
        cursor.distance >= path.segments.back().length) {
        cursor.finished = true;
        return true;
    }
    return false;
}

} // namespace hpvr::quest::quidditch
