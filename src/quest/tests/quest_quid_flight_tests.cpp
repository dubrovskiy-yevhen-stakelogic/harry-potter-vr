#include "hpvr/quest_quid_catch.h"
#include "hpvr/quest_quid_flight.h"

#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using namespace hpvr::quest::quidditch;
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
bool Near(float a, float b, float eps) { return std::abs(a - b) <= eps; }
} // namespace

int main() {
    try {
        const BroomConfig config;
        // Constant forward flight at AirSpeedNormal.
        BroomState state;
        Vec3 moved{};
        for (int i = 0; i < 100; ++i) moved = Add(moved, AdvanceBroom(state, {}, config, .01F));
        Check(Near(moved[0], 400, 1) && Near(moved[1], 0, .01F), "1 s forward at 400 uu/s");

        // Boost and brake.
        BroomInput boost; boost.boost = true;
        (void)AdvanceBroom(state, boost, config, .01F);
        Check(state.air_speed == 800, "boost selects AirSpeedBoost");
        BroomInput brake; brake.boost = true; brake.brake = true;
        for (int i = 0; i < 400; ++i) (void)AdvanceBroom(state, brake, config, .01F);
        Check(Near(state.air_speed, 200, 1), "brake ramps deceleration to half AirSpeedNormal (2.5 s)");
        for (int i = 0; i < 300; ++i) (void)AdvanceBroom(state, {}, config, .01F);
        Check(Near(state.air_speed, 400, .5F), "deceleration decays when released");

        // Hard turns slow the broom; yaw rate 20000 u/s (~110 deg/s).
        BroomState turning;
        BroomInput right; right.yaw_control = 1;
        for (int i = 0; i < 100; ++i) (void)AdvanceBroom(turning, right, config, .01F);
        Check(Near(turning.yaw, RotationUnitsToRadians(20000), .01F), "yaw rate");
        Check(turning.air_speed < 400, "hard turn decelerates");

        // Pitch clamps at 60 deg and returns to level without input.
        BroomState climb;
        BroomInput up; up.pitch_control = 1;
        for (int i = 0; i < 200; ++i) (void)AdvanceBroom(climb, up, config, .01F);
        Check(Near(climb.pitch, kPi / 3, .001F), "pitch limit up 60 deg");
        for (int i = 0; i < 200; ++i) (void)AdvanceBroom(climb, {}, config, .01F);
        Check(Near(climb.pitch, 0, .001F), "auto-level without pitch input");

        // VR aim mapping.
        BroomState aim;
        const auto left_up = ControlsFromAim(aim, DirectionFromYawPitch(-kPi / 4, kPi / 12));
        Check(left_up.yaw_control == -1 && left_up.pitch_control > .4F && left_up.pitch_control < .6F, "aim -> controls");
        const Vec3 raised = DirectionFromYawPitch(1, kPi / 6);
        Check(SteerDirection(raised, false, .1F, 45) == raised, "a resting stick leaves the hand alone");
        const Vec3 upward = SteerDirection(raised, false, 1, 45), dive = SteerDirection(raised, false, -1, 45);
        Check(std::abs(YawOf(upward) - 1) < 1.0e-4F && std::abs(PitchOf(upward) - kPi / 4) < 1.0e-4F &&
            std::abs(PitchOf(dive) + kPi / 4) < 1.0e-4F, "the stick climbs and dives, the hand keeps the heading");
        Check(std::abs(PitchOf(SteerDirection(raised, true, 0, 45))) < 1.0e-4F &&
            std::abs(PitchOf(SteerDirection(raised, true, 1, 45)) - kPi / 4) < 1.0e-4F, "by look: level without the stick");
        const auto ahead = ControlsFromAim(aim, {1, 0, .001F});
        Check(ahead.yaw_control == 0 && ahead.pitch_control == 0, "aim ahead -> no input (auto-level)");

        // GameIntro3 hand-off.
        BroomState start;
        BeginFreeFlight(start, config);
        Check(start.air_speed == 10 && start.deceleration == 390, "AirSpeed 10 with matching Deceleration");
        for (int i = 0; i < 300; ++i) (void)AdvanceBroom(start, {}, config, .01F);
        Check(Near(start.air_speed, 400, .5F), "eases into normal speed");

        // Pursue autopilot speed bands.
        Check(PursueSpeed(100, 350) == 350 && PursueSpeed(200, 400) == 500 && Near(PursueSpeed(500, 300), 570, .01F),
              "pursue 1.0/1.25/1.9x");
        BroomState pursue;
        Vec3 position{};
        for (int i = 0; i < 200; ++i)
            position = Add(position, AdvancePursue(pursue, position, {0, 1000, 0}, 300, config, .01F));
        Check(Distance(position, {0, 1000, 0}) < 900, "pursue closes on the target");

        // Wall damage scales with speed; flat ceiling ignored.
        Check(WallHitDamage(400, {1, 0, 0}, config) == 1 && WallHitDamage(800, {1, 0, 0}, config) == 2, "wall damage");
        Check(WallHitDamage(399, {1, 0, 0}, config) == 0, "int truncation below normal speed");
        Check(WallHitDamage(800, {0, 0, -1}, config) == 0, "ceiling contact is free");

        // Health: damage only in free flight; 0 -> dying once.
        BroomHealth health;
        Check(!health.TakeDamage(4, false) && health.life == 50, "no damage outside PlayerWalking");
        for (int i = 0; i < 12; ++i) (void)health.TakeDamage(4, true);
        Check(health.life == 2 && !health.dying, "12 bludgers leave 2");
        Check(health.TakeDamage(4, true) && health.dying && !health.TakeDamage(4, true), "13th starts dying once");

        // Oriented hoop disc (pitch 16288) blocks along x; aligned stand along z.
        const auto axis = OrientedAxis({16288, 0, 0});
        Check(std::abs(axis[0]) > .99F && std::abs(axis[2]) < .02F, "oriented cylinder axis is horizontal");
        std::vector<CylinderBlocker> blockers{{1, {2560, 0, -362}, axis, 88, 5, true}};
        Vec3 inside{2562, 0, -362};
        Vec3 normal{};
        Check(ResolveBlockers(inside, 10, blockers, &normal), "flying into the hoop disc collides");
        Check(std::abs(inside[0] - 2560) >= 14.9F && std::abs(normal[0]) > .99F, "pushed out along the disc axis");
        Vec3 beside{2560, 120, -362};
        Check(!ResolveBlockers(beside, 10, blockers), "outside the disc radius");
        std::vector<CylinderBlocker> ceiling{{2, {16, 0, 624}, {0, 0, 1}, 4096, 16, true}};
        Vec3 high{0, 0, 620};
        Check(ResolveBlockers(high, 30, ceiling, &normal) && high[2] <= 624 - 16 - 30 + .01F && normal[2] < -.99F,
              "ceiling pushes down");

        // Catch bar: deterministic wander, zone test, miss feedback.
        CatchBar bar;
        Random random(42);
        bool entered = false;
        for (int i = 0; i < 2000; ++i) {
            AdvanceCatchBar(bar, random, .01F);
            Check(bar.target >= 0 && bar.target <= 255, "bar in range");
            if (bar.target < bar.catch_zone) entered = true;
        }
        Check(entered, "icon visits the catch zone");
        bar.target = 100;
        Check(!GrabCatchBar(bar) && bar.miss_feedback_seconds == .5F, "miss outside zone");
        bar.target = 10;
        Check(GrabCatchBar(bar), "grab inside zone");
        Check(HandGrabSucceeds({0, 0, 0}, {10, 0, 0}) && !HandGrabSucceeds({0, 0, 0}, {20, 0, 0}), "hand reach 12.5 uu");

        std::cout << "QUID_FLIGHT_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_FLIGHT_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
