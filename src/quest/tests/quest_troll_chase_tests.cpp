#include "hpvr/quest_troll_chase.h"

#include <iostream>
#include <stdexcept>

namespace t = hpvr::quest::troll;

namespace {
t::PatrolPointData Point(const char* name, t::Vec at, bool head = false, const char* tag = "trollchasepoints") {
    t::PatrolPointData p;
    p.object_name = name; p.link_tag = tag; p.location = at; p.start_of_chain = head;
    return p;
}
bool Has(const std::vector<t::ChaseEvent>& events, t::ChaseEventKind kind) {
    for (const auto& e : events) if (e.kind == kind) return true;
    return false;
}
// Straight corridor along +X at z 48 every 400 uu.
t::ChaseCourse Corridor(unsigned count) {
    t::ChaseCourse course;
    for (unsigned i = 0; i < count; ++i) course.chain.push_back(Point("p", {static_cast<float>(i) * 400, 0, 48}));
    return course;
}
}  // namespace

int main() {
    try {
        unsigned checks = 0;
        const auto check = [&](bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); };

        // --- PatrolPoint.InitNextPatrolPoint greedy linking ---------------------------------------
        std::vector<t::PatrolPointData> raw{
            Point("pp3", {900, 0, 0}), Point("pp1", {100, 0, 0}), Point("ron", {120, 0, 0}, true, "ronchasepoints"),
            Point("pp65", {0, 0, 0}, true), Point("pp2", {400, 10, 0}), Point("pp4", {905, 0, 0})};
        const auto order = t::LinkPatrolChain(raw, 3);
        check(order.size() == 5 && order[0] == 3 && order[1] == 1 && order[2] == 4 && order[3] == 0 && order[4] == 5,
              "chain links nearest unlinked points with the same tag and stops at the self-linked tail");
        check(t::LinkPatrolChain(raw, 99).empty(), "missing head yields no chain");

        // --- rubber band, swing and kill -------------------------------------------------------------
        t::ChaseConfig c;
        c.min_ground_speed = 175;
        auto course = Corridor(40);
        t::ChaseTroll troll;
        check(t::BeginChase(troll, course, {-200, 0, 48}, c), "chase begins");
        auto events = t::AdvanceChase(troll, course, c, .1F, {1000, 0, 48}, false);
        check(troll.state == t::ChaseState::idle && t::Vec{troll.position} == t::Vec{-200, 0, 48}, "idle troll waits for its trigger");
        check(t::TriggerChase(troll), "trigger enters the roar state");
        events = t::AdvanceChase(troll, course, c, .25F, {1000, 0, 48}, false);
        check(troll.state == t::ChaseState::roar, "stateDoRoar sleeps one second");
        for (int i = 0; i < 4; ++i) events = t::AdvanceChase(troll, course, c, .25F, {3000, 0, 48}, false);
        check(troll.state == t::ChaseState::patrol, "roar hands over to patrol");
        events = t::AdvanceChase(troll, course, c, .02F, {3000, 0, 48}, false);
        check(std::abs(troll.ground_speed - 800) < .01F, "a far Harry is chased at the 800 uu/s cap");
        events = t::AdvanceChase(troll, course, c, .01F, {troll.position[0] + 300, 0, 48}, false);
        check(std::abs(troll.ground_speed - 275) < 2, "speed is MinGroundSpeed + (d - 200)");

        // Harry running flat out at 300 uu/s settles about 325 uu ahead.
        t::Vec harry{troll.position[0] + 600, 0, 48};
        for (int i = 0; i < 1000; ++i) {
            harry[0] += 300 * .02F;
            events = t::AdvanceChase(troll, course, c, .02F, harry, false);
            check(!Has(events, t::ChaseEventKind::club_kill), "a fleeing Harry is never clubbed");
        }
        const float gap = harry[0] - troll.position[0];
        check(gap > 315 && gap < 335, "steady chase gap is about 325 uu");

        // Harry stops: the troll closes, swings, and the 2.45 s check kills inside 165 uu.
        bool swung = false, killed = false;
        for (int i = 0; i < 600 && !killed; ++i) {
            events = t::AdvanceChase(troll, course, c, .02F, harry, false);
            swung = swung || Has(events, t::ChaseEventKind::swing_started);
            killed = Has(events, t::ChaseEventKind::club_kill) || Has(events, t::ChaseEventKind::kill_harry);
        }
        check(swung && killed, "a standing Harry is clubbed");
        check(troll.state == t::ChaseState::stomp || troll.state == t::ChaseState::club_approach, "the kill ends in the stomp sequence");

        // X-axis pass: freeze, approach to about 100 uu, swing, forced kill.
        course = Corridor(40);
        t::BeginChase(troll, course, {0, 0, 48}, c);
        t::TriggerChase(troll);
        for (int i = 0; i < 60; ++i) t::AdvanceChase(troll, course, c, .02F, {2000, 0, 48}, false);
        const t::Vec frozen{troll.position[0] - 400, 0, 48};
        events = t::AdvanceChase(troll, course, c, .02F, frozen, false);
        check(Has(events, t::ChaseEventKind::freeze_harry) && troll.state == t::ChaseState::club_approach,
              "passing Harry in X freezes him and starts the scripted approach");
        bool executed = false;
        for (int i = 0; i < 800 && !executed; ++i) {
            events = t::AdvanceChase(troll, course, c, .02F, frozen, false);
            executed = Has(events, t::ChaseEventKind::club_kill) || Has(events, t::ChaseEventKind::kill_harry);
        }
        check(executed && t::Length2d(t::Sub(troll.position, frozen)) < 101, "the approach ends about 100 uu away with a kill");

        // --- jumps, door triggers, point events, stop and destroy --------------------------------------
        t::ChaseCourse special;
        special.chain = {Point("a", {0, 0, 48}), Point("jump", {400, 0, 48}), Point("land", {900, 0, -198}),
                         Point("stop", {1400, 0, -198}), Point("end", {1800, 0, -198})};
        special.chain[1].jump = true; special.chain[1].jump_horizontal = 350;
        special.chain[3].stop_encounter = true; special.chain[3].event_to_send = "starttrollbosscutscene";
        special.chain[4].destroy_pawn = true;
        special.triggers.push_back({{200, 0, 40}, 50, 40, "trolldoor1"});
        special.triggers.push_back({{1600, 0, -214}, 50, 40, "trolldoor2"});
        t::BeginChase(troll, special, {0, 0, 48}, c);
        t::TriggerChase(troll);
        std::vector<std::string> sent;
        bool took_off = false, landed = false, stopped = false, destroyed = false;
        float air_speed = 0;
        for (int i = 0; i < 2000 && !destroyed; ++i) {
            events = t::AdvanceChase(troll, special, c, .02F, {troll.position[0] + 5000, 0, 48}, false);
            for (const auto& e : events) {
                if (e.kind == t::ChaseEventKind::send_event) sent.push_back(e.tag);
                if (e.kind == t::ChaseEventKind::jump_takeoff) took_off = true;
                if (e.kind == t::ChaseEventKind::jump_landing) landed = true;
                if (e.kind == t::ChaseEventKind::stop_encounter) stopped = true;
                if (e.kind == t::ChaseEventKind::destroyed) destroyed = true;
            }
            if (troll.state == t::ChaseState::jump) air_speed = t::Length2d(troll.velocity);
        }
        check(took_off && landed && std::abs(air_speed - 350) < .1F, "PatrolAnim Jump launches at the point's fJumpHorizSpeed");
        check(sent.size() == 3 && sent[0] == "trolldoor1" && sent[1] == "starttrollbosscutscene" && sent[2] == "trolldoor2",
              "class-proximity doors and EventToSend fire in route order, once each");
        check(stopped && troll.ignore_harry && destroyed, "bStopBossEncounter ignores Harry and bDestroyPawn removes the troll");
        check(t::AdvanceChase(troll, special, c, .1F, {0, 0, 0}, false).empty(), "a destroyed troll is inert");

        // --- Harry side ----------------------------------------------------------------------------
        auto v = t::ChaseLocomotion(-1, 0);
        check(std::abs(v[0] - 300) < .01F && v[1] == 0, "backward stick still runs forward (retail abs)");
        v = t::ChaseLocomotion(.5F, 0);
        check(std::abs(v[0] - 300) < .01F, "half deflection is full speed (aForward*2)");
        v = t::ChaseLocomotion(0, 1);
        check(v[0] == 0 && std::abs(v[1] - 300) < .01F, "strafe keeps its sign in first person");
        {
            // The VR request (4 m/s walk) is rescaled to Harry1's
            // GroundSpeed 300: a half-deflected stick holds the retail ~325 uu gap.
            const float step = 1.F / 72;
            const auto r = t::ChaseRequest(.5F * 4 * step, 0, 4, step, 300);
            check(std::abs(r[0] / t::kMetersPerUnrealUnit / step - 300) < .1F && r[1] == 0, "half stick runs at 300 uu/s");
            const auto back = t::ChaseRequest(-.3F * 4 * step, 0, 4, step, 300);
            check(back[0] > 0, "a backward request still runs toward +X (retail abs)");
            check(t::ChaseRequest(0, 0, 4, step)[0] == 0, "no input, no motion");
            t::ChaseTroll chaser;
            auto run_course = Corridor(40);
            check(t::BeginChase(chaser, run_course, {-200, 0, 48}, c) && t::TriggerChase(chaser), "fresh chase");
            t::Vec runner{50, 0, 48};
            bool clubbed = false;
            for (int i = 0; i < 72 * 25; ++i) {
                runner[0] += t::ChaseRequest(.5F * 4 * step, 0, 4, step, 300)[0] / t::kMetersPerUnrealUnit;
                clubbed = clubbed || Has(t::AdvanceChase(chaser, run_course, c, step, runner, false), t::ChaseEventKind::club_kill);
            }
            const float held = runner[0] - chaser.position[0];
            check(!clubbed && held > 315 && held < 335, "a 0.5 stick deflection holds the ~325 uu steady-state gap");
        }
        check(t::RearCueIntensity({0, 0, 0}, {100, 0, 0}) == 1 && t::RearCueIntensity({0, 0, 0}, {900, 0, 0}) == 0,
              "rear cue spans the swing range to 800 uu");
        const auto gaps = t::JumpGaps(special.chain);
        check(gaps.size() == 1 && gaps[0].start_x == 400 && std::abs(gaps[0].end_x - (400 + 350 * 1.2546F)) < 1,
              "jump points define the vault gaps out to the troll's landing spot");
        t::Vault vault;
        check(!t::MaybeStartVault(vault, gaps, {370, 0, 88}, 0) && !t::MaybeStartVault(vault, gaps, {290, 0, 88}, 300) &&
                  t::MaybeStartVault(vault, gaps, {314, 0, 88}, 300),
              "vault starts only when moving forward, up to the lip that stops the capsule 86 uu early");
        t::Vec p{};
        float peak = 0;
        // The ground line under the arc runs from the lip to the landing, no apex.
        check(std::abs(t::VaultGroundPoint(vault)[2] - vault.from[2]) < .01F, "vault ground line starts at the take-off");
        while (vault.active) {
            p = t::AdvanceVault(vault, .02F); peak = std::max(peak, p[2]);
            const auto ground = t::VaultGroundPoint(vault);
            check(ground[2] <= std::max(vault.from[2], vault.to[2]) + .01F && std::abs(ground[0] - p[0]) < .01F, "vault ground line tracks Harry below the arc");
        }
        check(p[0] > gaps[0].end_x && std::abs(p[2] - (88 - 246)) < .01F && peak > 88, "vault arcs over the gap and lands at the far height");
        {
            // The pit reaches past the troll's ballistic landing; the vault must land on the floor beyond it.
            const float pit_end = gaps[0].end_x + 20;  // the next patrol point is at end_x + 61
            const t::LandingProbe probe = [&](float x, float y) -> std::optional<float> {
                if (x < pit_end) return std::nullopt;
                if (y > 100 && x < pit_end + 200) return std::nullopt;  // longer pit beside the route
                return -158.F;
            };
            t::Vault late;
            check(t::MaybeStartVault(late, gaps, {314, 0, 88}, 300) && t::SettleVaultLanding(late, gaps, probe),
                  "a pit past the troll's landing moves the vault target");
            check(late.to[0] >= pit_end + 30 && late.to[0] <= pit_end + 40 && late.to[2] == -158.F && late.to[1] == 0,
                  "the landing is the first x where the whole capsule stands past the pit");
            t::Vec q{};
            while (late.active) q = t::AdvanceVault(late, .02F);
            check(q[0] == late.to[0] && std::abs(q[2] + 158) < .01F, "the arc ends on the settled landing");
            t::Vault side;
            check(t::MaybeStartVault(side, gaps, {314, 150, 88}, 300) && t::SettleVaultLanding(side, gaps, probe) &&
                      side.to[1] == 0 && side.to[0] < pit_end + 50,
                  "beside the route with no stand on Harry's own line, the route line is used");
            t::Vault own;
            check(t::MaybeStartVault(own, gaps, {314, 60, 88}, 300) && t::SettleVaultLanding(own, gaps, probe) && own.to[1] == 60,
                  "with a stand on his own line Harry keeps it");
            t::Vault none;
            check(t::MaybeStartVault(none, gaps, {314, 0, 88}, 300) &&
                      !t::SettleVaultLanding(none, gaps, [](float, float) -> std::optional<float> { return std::nullopt; }) &&
                      none.to[0] == gaps[0].end_x + 20,
                  "without a safe stand the troll's landing is kept");
            check(gaps[0].limit_x >= gaps[0].end_x, "the search stops at the next patrol point");
        }
        check(t::PitDamagePerSecond(special.chain, {650, 0, -400}) == 200 && t::PitDamagePerSecond(special.chain, {650, 0, 60}) == 0,
              "pain zone applies only well below the route");
        const auto meters = t::PackageMeters({100, 50, 25});
        check(std::abs(meters[0] - 1) < 1e-5F && std::abs(meters[1] - .5F) < 1e-5F && std::abs(meters[2] + 2) < 1e-5F,
              "package meters match ActorLocalPosition axes");
        const auto back = t::UnrealFromPackageMeters(meters);
        check(std::abs(back[0] - 100) < 1e-3F && std::abs(back[1] - 50) < 1e-3F && std::abs(back[2] - 25) < 1e-3F, "axis mapping round-trips");
        check(t::AdvanceChase(troll, special, c, NAN, {0, 0, 0}, false).empty(), "non-finite time is rejected");

        std::cout << "TROLL_CHASE_TESTS=PASS checks=" << checks << " gap=" << gap << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "TROLL_CHASE_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
