#include "hpvr/quest_quid_path.h"

#include <iostream>
#include <stdexcept>

namespace {
using namespace hpvr::quest::quidditch;
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
bool Near(float a, float b, float eps = .5F) { return std::abs(a - b) <= eps; }

InterpPoint Point(int position, Vec3 location, float speed = 100, bool end = false) {
    InterpPoint point;
    point.position = position;
    point.location = location;
    point.desired_speed = speed;
    point.speed_serialized = speed > 0;
    point.end_of_path = end;
    return point;
}
} // namespace

int main() {
    try {
        // Straight open path with Positions out of order and a gap (0, 10, 40).
        auto line = BuildPath("IPTest", {Point(40, {200, 0, 0}, 100, true), Point(0, {0, 0, 0}), Point(10, {100, 0, 0})});
        Check(line.has_value() && !line->looping && line->points.front().position == 0, "sorted open path");
        Check(line->segments.size() == 2 && Near(line->total_length, 200), "two straight segments");
        PathCursor cursor;
        Check(!Advance(*line, cursor, 1.0F), "1 s at 100 uu/s does not finish");
        Check(Near(Sample(*line, cursor).position[0], 100, 1), "advanced 100 uu");
        Check(Advance(*line, cursor, 1.5F) && cursor.finished, "open path ends at bEndOfPath point");
        Check(Near(Sample(*line, cursor).position[0], 200, .1F), "finished on the end point");

        // Speed interpolation and inheritance: missing DesiredSpeed inherits.
        auto inherit = BuildPath("x", {Point(0, {0, 0, 0}, 300), Point(1, {300, 0, 0}, 0), Point(2, {600, 0, 0}, 0, true)});
        Check(inherit && inherit->points[1].desired_speed == 300 && inherit->points[2].desired_speed == 300,
              "unspecified DesiredSpeed inherits the previous authored speed");
        auto none = BuildPath("y", {Point(0, {0, 0, 0}, 0), Point(1, {10, 0, 0}, 0, true)});
        Check(none && none->points[0].desired_speed == kDefaultPathSpeed, "speedless path uses fallback");

        // DesiredSpeed belongs to the leg that ends on the point: IPGHarry_Intro's
        // 10/150/1500 start lifts off in seconds instead of crawling at 10.
        auto lift = BuildPath("lift", {Point(0, {0, 0, 0}, 10), Point(5, {300, 0, 0}, 150), Point(10, {1050, 0, 0}, 1500, true)});
        Check(lift.has_value(), "lift-off path builds");
        PathCursor lifting;
        for (int i = 0; i < 20; ++i) (void)Advance(*lift, lifting, .1F);
        Check(lifting.segment <= 1 && Near(Sample(*lift, lifting).position[0], 300, 2), "first leg runs at its end point's 150 uu/s");
        for (int i = 0; i < 6; ++i) (void)Advance(*lift, lifting, .1F);
        Check(lifting.finished, "second leg runs at 1500 uu/s");

        // Closed loop wraps.
        auto loop = BuildPath("loop", {Point(0, {0, 0, 0}), Point(1, {100, 0, 0}), Point(2, {100, 100, 0}), Point(3, {0, 100, 0})});
        Check(loop && loop->looping && loop->segments.size() == 4 && Near(loop->total_length, 400), "closed square loop");
        PathCursor around;
        for (int i = 0; i < 50; ++i) Check(!Advance(*loop, around, .1F), "loops never finish");
        Check(Near(Sample(*loop, around).position[0], 100, 2) && Near(Sample(*loop, around).position[1], 0, 2),
              "500 uu around a 400 uu loop wraps to (100,0)");

        // Bezier controls: A, A+Start, B+End, B; midpoint bulges.
        auto curve = Point(0, {0, 0, 0}, 100);
        curve.start_control = {0, 100, 0};
        auto curve_end = Point(1, {100, 0, 0}, 100, true);
        curve_end.end_control = {0, 100, 0};
        auto arc = BuildPath("arc", {curve, curve_end});
        Check(arc && Near(EvaluateSegment(arc->segments[0], .5F)[1], 75, .01F), "cubic Bezier midpoint 0.75*h");
        Check(arc->total_length > 140, "curved arc is longer than the chord");

        // Splice: intro end point takes main Position 0.
        auto intro = BuildPath("intro", {Point(0, {-500, 0, 0}), Point(5, {-100, 0, 0}, 100, true)});
        Check(intro && SplicePaths(*intro, *loop, 0), "splice succeeds");
        Check(Near(intro->points.back().location[0], 0, .01F) && Near(intro->total_length, 500), "intro ends on main point 0");

        // Return path to second-closest point.
        int target = -1;
        auto back = MakeReturnPath(*loop, {120, -10, 0}, {0, 1, 0}, 250, &target);
        Check(back && !back->looping && back->points.size() == 2, "2-point return path");
        Check(target == 0 || target == 2, "return target is the second-closest point (0 or 2, not 1)");
        Check(back->points[0].desired_speed == 250, "return starts at current speed");

        // Cursor at a later Position and duplicate Position rejection.
        auto at = CursorAtPosition(*loop, 2);
        Check(at.segment == 2 && Near(Sample(*loop, at).position[1], 100, .1F), "cursor at Position 2");
        std::string error;
        Check(!BuildPath("dup", {Point(0, {0, 0, 0}), Point(0, {1, 0, 0})}, &error) && !error.empty(), "unordered duplicate Position rejected");
        // IPBludger0 shape: Positions 0, 1, 0 with Next chain a -> b -> c -> a.
        auto a = Point(0, {0, 0, 0}), b = Point(1, {100, 0, 0}), c = Point(0, {100, 100, 0});
        a.actor_reference = 51; b.actor_reference = 17; c.actor_reference = 65;
        a.next_reference = 17; b.next_reference = 65; c.next_reference = 51;
        auto chained = BuildPath("ipbludger0", {a, c, b});
        Check(chained && chained->looping && chained->points.size() == 3 && chained->points[0].actor_reference == 51 &&
              chained->points[1].actor_reference == 17 && chained->points[2].actor_reference == 65,
              "colliding Positions ordered by the Next chain");
        Check(!BuildPath("one", {Point(0, {0, 0, 0}, 100, true)}), "single point path rejected");

        // Zero authored start speed still progresses (IPSRight_Intro).
        auto still = Point(0, {0, 0, 0}, 0);
        still.speed_serialized = true;
        auto rebuilt = BuildPath("z", {still, Point(1, {100, 0, 0}, 600, true)});
        Check(rebuilt && rebuilt->points[0].desired_speed == 0, "authored 0 speed kept");
        PathCursor z;
        (void)Advance(*rebuilt, z, .5F);
        Check(z.distance > 0, "0 uu/s start point does not stall");

        std::cout << "QUID_PATH_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_PATH_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
