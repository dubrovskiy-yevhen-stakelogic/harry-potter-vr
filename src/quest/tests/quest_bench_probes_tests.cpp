// Desk bench probes (hpvr/quest_bench_probes.h): walkto / route leg outcomes and the pickup
// life-cycle events behind [hpvr.bench.pickup]. Pure logic, no game data.
#include "hpvr/quest_bench_probes.h"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest::bench_probes;
namespace {
unsigned checks = 0;
void Check(bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); }

void WalkArrives() {
    Walker walker;
    walker.Start({{{3, 0}}}, 10);
    std::array<float, 3> body{0, 1, 0};
    WalkStep step;
    for (int i = 0; i < 200 && walker.active(); ++i) {
        step = walker.Step(body, 1.0F / 50, true);
        body[0] += step.direction[0] * 4.0F / 50; body[2] += step.direction[1] * 4.0F / 50;
    }
    Check(step.status == WalkStatus::arrived && step.finished, "a clear walk arrives");
    Check(!walker.active() && std::abs(body[0] - 3) < Walker::kArriveRadius + .1F, "it stops at the point");
}
void WalkStuckAndPaused() {
    Walker walker;
    walker.Start({{{0, 5}}}, 30);
    const std::array<float, 3> wall{0, 1, 1};  // he never gets past z=1
    WalkStep step;
    // A cutscene (no control) does not count towards STUCK.
    for (int i = 0; i < 500; ++i) step = walker.Step(wall, 1.0F / 50, false);
    Check(walker.active() && step.status == WalkStatus::walking, "no STUCK while control is held by a cutscene");
    int frames = 0;
    for (; frames < 500 && walker.active(); ++frames) step = walker.Step(wall, 1.0F / 50, true);
    Check(step.status == WalkStatus::stuck && step.finished, "no progress for 2 s is STUCK");
    Check(frames >= 99 && frames <= 101, "STUCK after two seconds of control");
    Check(step.leg_seconds > 11.9F && std::abs(step.control_seconds - 2.0F) < .03F, "the leg counts its controllable seconds apart");
    Check(std::abs(step.distance - 4) < 1e-4F, "STUCK reports the distance left");
}
void WalkTimeoutAndRoute() {
    Walker walker;
    walker.Start({{{0, 50}}}, 1);
    std::array<float, 3> body{0, 0, 0};
    WalkStep step;
    for (int i = 0; i < 100 && walker.active(); ++i) { step = walker.Step(body, .1F, true); body[2] += .1F; }
    Check(step.status == WalkStatus::timeout && step.finished, "a slow walk times out");

    walker.Start({{{1, 0}}, {{1, 1}}, {{0, 1}}}, 5);
    body = {0, 0, 0};
    std::vector<WalkStep> ends;
    for (int i = 0; i < 1000 && walker.active(); ++i) {
        step = walker.Step(body, 1.0F / 50, true);
        if (step.status != WalkStatus::walking) ends.push_back(step);
        body[0] += step.direction[0] * 3.0F / 50; body[2] += step.direction[1] * 3.0F / 50;
    }
    Check(ends.size() == 3, "a route reports every leg");
    Check(ends[0].leg == 0 && !ends[0].finished && ends[2].leg == 2 && ends[2].finished && ends[2].legs == 3, "legs in order, last one ends it");

    walker.Start({{{0, 9}}, {{9, 9}}}, 5);
    for (int i = 0; i < 1000 && walker.active(); ++i) step = walker.Step({0, 0, 0}, 1.0F / 50, true);
    Check(step.status == WalkStatus::stuck && step.leg == 0 && step.finished, "STUCK on a leg ends the route");
}
PickupSample Sample(std::uint64_t key, bool shown, std::array<float, 3> p, bool taken = false) { return {key, shown, taken, p}; }
void PickupLifeCycle() {
    PickupTracker t;
    auto first = t.Observe({Sample(1, true, {0, 0.1F, 0}), Sample(2, false, {5, 1, 5})}, 1.0F / 60);
    Check(first.size() == 1 && first[0].event == PickupEvent::present_at_start && first[0].key == 1, "shown at start: one line");
    // Chest opens: key 2 appears and flies for one second, then lies still.
    std::vector<PickupChange> all;
    for (int i = 0; i <= 120; ++i) {
        const float s = std::min(1.0F, i / 60.0F);
        auto c = t.Observe({Sample(1, true, {0, 0.1F, 0}), Sample(2, true, {5 + s, 1 + s * (1 - s), 5})}, 1.0F / 60);
        all.insert(all.end(), c.begin(), c.end());
    }
    Check(all.size() == 2 && all[0].event == PickupEvent::spawned && all[1].event == PickupEvent::rested, "spawn then rest");
    Check(std::abs(all[1].airborne_seconds - 1.0F) < .05F, "airborne time ends when it stopped");
    // Taken: COLLECTED; key 1 vanishes untaken: DESPAWNED.
    auto gone = t.Observe({Sample(1, false, {0, 0.1F, 0}), Sample(2, false, {6, 1, 5}, true)}, 1.0F / 60);
    Check(gone.size() == 2, "two vanish lines");
    for (const auto& g : gone)
        Check(g.key == 1 ? g.event == PickupEvent::despawned : g.event == PickupEvent::collected, "collected vs despawned");
    Check(t.Observe({}, 1.0F / 60).empty(), "nothing repeats");
}
void PickupStuckAndMissing() {
    PickupTracker t;
    (void)t.Observe({}, .01F);
    std::vector<PickupChange> all;
    for (int i = 0; i < 60 * 8; ++i) {  // keeps moving in a circle: never rests
        const float a = i * .1F;
        auto c = t.Observe({Sample(7, true, {std::cos(a), 2, std::sin(a)})}, 1.0F / 60);
        all.insert(all.end(), c.begin(), c.end());
    }
    Check(all.size() == 2 && all[1].event == PickupEvent::stuck_airborne, "STUCK_AIRBORNE once");
    Check(all[1].airborne_seconds >= kStuckAirborneSeconds && all[1].airborne_seconds < kStuckAirborneSeconds + .05F, "after 6 s");
    // Paused world: no airborne time passes.
    PickupTracker p;
    (void)p.Observe({}, .01F);
    (void)p.Observe({Sample(9, true, {0, 3, 0})}, .01F);
    for (int i = 0; i < 1000; ++i) Check(p.Observe({Sample(9, true, {0, 3.0F + (i % 2) * .01F, 0})}, 0).empty(), "paused: nothing");
    // A loose bean removed from its field (not in the samples at all) is a vanish too.
    auto c = p.Observe({}, .01F);
    Check(c.size() == 1 && c[0].event == PickupEvent::despawned, "missing sample vanishes");
    // A rested pickup carried away and set down again rests again.
    PickupTracker m;
    (void)m.Observe({Sample(3, true, {0, 0, 0})}, .01F);
    std::vector<PickupChange> moves;
    for (int i = 0; i < 120; ++i) {
        const float y = i < 30 ? i * .01F : .3F;
        auto d = m.Observe({Sample(3, true, {0, y, 0})}, 1.0F / 60);
        moves.insert(moves.end(), d.begin(), d.end());
    }
    Check(moves.size() == 1 && moves[0].event == PickupEvent::rested && std::abs(moves[0].position[1] - .3F) < 1e-4F, "re-rest after a move");
    Check(std::string(RestStatusName(.04F)) == "RESTED" && std::string(RestStatusName(.06F)) == "FLOATING", "floating threshold");
}
struct Tri { float y, x0, x1; };
void FloorProbe() {
    const std::vector<Tri> tris{{0, -10, 10}, {1.5F, -1, 1}, {3, 5, 6}};
    const auto at = [](const Tri& t, float x, float, float* h) { if (x < t.x0 || x > t.x1) return false; *h = t.y; return true; };
    float f = 0;
    Check(FloorBelow(tris, {0, 2, 0}, at, &f) && f == 1.5F, "highest surface below");
    Check(FloorBelow(tris, {0, 1.4F, 0}, at, &f) && f == 0, "a surface above the point is not the floor");
    Check(FloorBelow(tris, {0, 1.51F, 0}, at, &f) && f == 1.5F, "a pickup just above a shelf sits on it");
    Check(FloorBelow(tris, {0, 1.49F, 0}, at, &f, 60, .02F) && f == 1.5F, "within the rise tolerance");
    Check(!FloorBelow(tris, {20, 2, 0}, at, &f), "no floor");
}
}  // namespace

int main() {
    try {
        WalkArrives();
        WalkStuckAndPaused();
        WalkTimeoutAndRoute();
        PickupLifeCycle();
        PickupStuckAndMissing();
        FloorProbe();
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << " (after " << checks << " checks)\n";
        return 1;
    }
    std::cout << "bench probes: " << checks << " checks passed\n";
    return 0;
}
