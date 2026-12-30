#include "quest_quid_test_support.h"
#include "hpvr/quest_quid_match.h"

#include <algorithm>
#include <iostream>

using namespace hpvr::quest::quidditch;
using quid_test::Check;

namespace {
bool Has(const std::vector<MatchEvent>& events, MatchEventKind kind, std::string_view name = {}) {
    return std::ranges::any_of(events, [&](const auto& e) { return e.kind == kind && (name.empty() || e.name == name); });
}

struct RunResult {
    bool caught = false, ended = false, unlocked = false, restarted = false;
    double time = 0;
    int dialogue = 0;
    float max_step = 0;
};

// Plays a match with an ideal VR player: steer at the snitch, then grab it
// with the free hand whenever the presented snitch is in the catch zone.
RunResult Play(Match& match, double limit_seconds, bool grab, bool trace = false) {
    RunResult result;
    (void)match.Begin();
    for (int i = 0; i < 3; ++i) (void)match.OnEvent("GameReferee");
    MatchInput input;
    input.delta_seconds = 1.0F / 72.0F;
    while (match.level_time() < limit_seconds && !result.ended && !result.restarted) {
        input.head_position = match.harry_position();
        const Vec3 to = Sub(match.snitch().position(), match.harry_position());
        input.head_forward = Normalize(to);
        input.aim_forward = input.head_forward;
        const float distance = Length(to);
        input.boost = distance > 200;
        input.brake = distance < 100;
        input.grab_pressed = false;
        input.palm_valid = true;
        input.palm_position = match.snitch_render_position();
        if (grab && match.referee().state() == RefereeState::Catch && match.catch_bar().target < 40)
            input.grab_pressed = true;
        const Vec3 before = match.harry_position();
        const auto events = match.Tick(input);
        const float step = Distance(before, match.harry_position());
        result.max_step = std::max(result.max_step, step);
        result.caught = result.caught || Has(events, MatchEventKind::Caught);
        result.unlocked = result.unlocked || Has(events, MatchEventKind::UnlockLeague);
        result.ended = Has(events, MatchEventKind::TriggerEvent, "End");
        result.restarted = Has(events, MatchEventKind::RestartMatch);
        result.dialogue += static_cast<int>(std::ranges::count_if(events, [](const auto& e) { return e.kind == MatchEventKind::Dialogue; }));
        if (trace && static_cast<int>(match.level_time() * 72) % 72 == 0)
            std::cout << "t=" << match.level_time() << " state=" << static_cast<int>(match.referee().state())
                      << " harry=" << static_cast<int>(match.harry_mode()) << " p=" << match.referee().progress()
                      << " d=" << distance << " speed=" << match.harry_speed() << " snitch_speed=" << match.snitch().speed()
                      << " life=" << match.health().life << " b0=" << static_cast<int>(match.bludgers()[0].state()) << " b1=" << static_cast<int>(match.bludgers()[1].state()) << " pos=" << match.harry_position()[0] << ','
                      << match.harry_position()[1] << ',' << match.harry_position()[2] << '\n';
    }
    result.time = match.level_time();
    return result;
}
// A person, not a bot: sees where the snitch is from the head a quarter of a second late, moves a hand of
// limited reach and speed there and closes it when it looks near. `bar_only` watches the catch bar instead.
// Returns the catch phases it took; 0: not caught in `limit_seconds`.
int HumanCatch(const QuidMetadata& meta, std::uint32_t seed, bool bar_only, double limit_seconds, float* farthest = nullptr) {
    MatchOptions options;
    options.seed = seed;
    Match match(meta, [](std::string_view) { return 1.5F; }, options);
    (void)match.Begin();
    for (int i = 0; i < 3; ++i) (void)match.OnEvent("GameReferee");
    constexpr std::size_t kDelay = 18;
    constexpr float kArm = 27.5F, kHandSpeed = 100.0F, kLooksNear = 15.0F; // 55 cm, 2 m/s, 30 cm
    struct Seen { Vec3 offset{}; float bar = 255; };
    std::vector<Seen> seen;
    MatchInput input;
    input.delta_seconds = 1.0F / 72.0F;
    Vec3 hand{0, 0, -20};
    float rest = 0, inside = 0;
    int phases = 0;
    bool catching = false;
    while (match.level_time() < limit_seconds) {
        const Vec3 head = match.harry_position();
        const Vec3 to = Sub(match.snitch().position(), head);
        input.head_position = head;
        input.head_forward = input.aim_forward = Normalize(to);
        input.boost = Length(to) > 200;
        input.brake = Length(to) < 100;
        input.grab_pressed = false;
        const bool now = match.referee().state() == RefereeState::Catch;
        if (now && !catching) { ++phases; seen.clear(); inside = 0; }
        catching = now;
        rest -= input.delta_seconds;
        if (now) {
            inside += input.delta_seconds;
            seen.push_back({Sub(match.snitch_render_position(), head), match.catch_bar().target});
            if (farthest && inside > 2) *farthest = std::max(*farthest, Length(seen.back().offset));
            if (seen.size() > kDelay) {
                const auto& view = seen[seen.size() - 1 - kDelay];
                Vec3 want = view.offset;
                if (Length(want) > kArm) want = Scale(Normalize(want), kArm);
                const Vec3 move = Sub(want, hand);
                const float step = kHandSpeed * input.delta_seconds;
                hand = Length(move) <= step ? want : Add(hand, Scale(Normalize(move), step));
                if (rest <= 0 && (bar_only ? view.bar < 48 : Distance(hand, view.offset) < kLooksNear)) {
                    input.grab_pressed = true;
                    rest = .7F;
                }
            }
        }
        input.palm_valid = !bar_only;
        input.palm_position = Add(head, hand);
        if (Has(match.Tick(input), MatchEventKind::Caught)) return phases;
    }
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto census = quid_test::MiniPitch();
        const auto meta = ParseQuidMetadata(census);
        Check(meta.valid, meta.error.c_str());
        const auto duration = [](std::string_view) { return 1.5F; };

        // Intro hand-off: trigger #2 puts Harry on his intro path.
        {
            Match match(meta, duration);
            const auto begin = match.Begin();
            Check(Has(begin, MatchEventKind::Sound, "big_cheerstream") && Has(begin, MatchEventKind::TriggerEvent, "Intro"),
                  "begin cheers and fires Intro");
            (void)match.OnEvent("gamereferee");
            (void)match.OnEvent("gamereferee");
            Check(match.harry_mode() == HarryMode::IntroPath, "trigger #2 flies Harry's intro");
            (void)match.OnEvent("Snitch");
            Check(match.snitch().current_path_tag() == "ipsnitchcut", "cutscene Trigger Snitch switches its path");
            (void)match.OnEvent("gamereferee");
            Check(match.harry_mode() == HarryMode::FreeFlight && match.referee().state() == RefereeState::Play, "free flight");
        }

        // Ideal player wins and the End event follows the victory lap.
        {
            MatchOptions options;
            options.seed = 2;
            Match match(meta, duration, options);
            const auto run = Play(match, 400, true);
            Check(run.caught && run.unlocked && run.ended, "ideal player catches the snitch and reaches End");
            Check(match.harry_mode() == HarryMode::VictoryPath, "victory lap");
            Check(run.dialogue >= 4, "commentary played");
            Check(match.referee().gryffindor_score() >= 150, "Gryffindor wins");
            Check(run.max_step < 900.0F / 72.0F + 1, "no teleports in free flight / catch / victory lap");
        }

        // A person catches it by hand in the first tries, and also with the bar alone.
        for (const bool bar_only : {false, true}) {
            int worst = 0, total = 0;
            float farthest = 0;
            for (std::uint32_t seed = 1; seed <= 40; ++seed) {
                const int phases = HumanCatch(meta, seed, bar_only, 240, &farthest);
                Check(phases > 0, "a person catches the snitch");
                worst = std::max(worst, phases);
                total += phases;
            }
            std::cout << (bar_only ? "bar" : "hand") << " catch phases: worst " << worst << ", total " << total << " of 40, farthest " << farthest << " uu\n";
            Check(farthest < 90, "the snitch stays in front of the player while it can be caught");
            Check(total <= 40 * 3 && worst <= 12, "within a few tries");
        }

        // Never grabbing: the catch watchdog keeps returning to play at 75 %.
        {
            Match match(meta, duration);
            const auto run = Play(match, 60, false);
            Check(!run.caught && !run.ended, "no grab, no win");
            Check(match.referee().progress() >= 70 || match.referee().state() == RefereeState::Catch, "progress stays high");
        }

        // A skipped CutScene0 (all triggers in one tick) starts where the full lift-off ends.
        {
            Match played(meta, duration, {}), skipped(meta, duration, {});
            (void)played.Begin(); (void)skipped.Begin();
            for (int i = 0; i < 3; ++i) (void)skipped.OnEvent("gamereferee");
            MatchInput wait; wait.delta_seconds = 1.0F / 72.0F;
            (void)played.OnEvent("gamereferee"); (void)played.OnEvent("gamereferee");
            for (int i = 0; i < static_cast<int>(6.6F * 72); ++i) (void)played.Tick(wait);
            const auto a = played.harry_position(), b = skipped.harry_position();
            const auto f = played.harry_forward(), g = skipped.harry_forward();
            Check(skipped.harry_mode() == HarryMode::FreeFlight && std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) < 60 &&
                      std::abs(std::remainder(std::atan2(f[1], f[0]) - std::atan2(g[1], g[0]), 6.2831853F)) < .05F, "a skipped lift-off ends at the played height and heading");
        }

        // Repeated wall hits at boost speed (2 each) until Harry falls:
        // dying -> crash -> restart.
        {
            MatchOptions options;
            options.vr_dying_seconds = .5F;
            Match match(meta, duration, options);
            (void)match.Begin();
            for (int i = 0; i < 3; ++i) (void)match.OnEvent("gamereferee");
            MatchInput input;
            input.delta_seconds = 1.0F / 72.0F;
            input.boost = true;
            input.wall_contact = true;
            bool restarted = false, bumped = false;
            int lowest = 50;
            for (int i = 0; i < 72 * 60 && !restarted; ++i) {
                input.head_position = match.harry_position();
                input.head_forward = match.harry_forward();
                input.aim_forward = input.head_forward;
                // A wall straight ahead: the skipped lift-off ends on the path heading, not along +X.
                const auto ahead = match.harry_forward();
                input.wall_normal = {-ahead[0], -ahead[1], -ahead[2]};
                const auto events = match.Tick(input);
                bumped = bumped || Has(events, MatchEventKind::Haptic);
                for (const auto& e : events) if (e.kind == MatchEventKind::HudHealth) lowest = std::min(lowest, e.value);
                restarted = Has(events, MatchEventKind::RestartMatch);
            }
            Check(bumped && lowest == 0 && match.health().dying && restarted,
                  "wall damage empties health and the story match restarts");
        }

        // Map 13: a broom held against the pitch end wall (BlockAll3, CT_Box 16 x 1024 x 1280) bumps once, not every
        // 0.5 s cooldown, and still stops at the retail wall.
        {
            auto walled = meta;
            CylinderBlocker wall;
            wall.box = true; wall.center = {4080, 0, 400}; wall.radius = 16; wall.half_width = 1024; wall.half_height = 1280;
            walled.blockers.push_back(wall);
            Match match(walled, duration);
            (void)match.Begin();
            for (int i = 0; i < 3; ++i) (void)match.OnEvent("gamereferee");
            Check(match.harry_mode() == HarryMode::FreeFlight, "free flight for the wall run");
            match.SetHarryPosition({3000, 0, 400});
            MatchInput input;
            input.delta_seconds = 1.0F / 72.0F;
            int haptics = 0, late = 0;
            float closest = -1e9F;
            for (int i = 0; i < 72 * 20; ++i) {
                input.head_position = match.harry_position();
                input.head_forward = {1, 0, 0};
                input.aim_forward = input.head_forward;
                const auto events = match.Tick(input);
                const int n = static_cast<int>(std::ranges::count_if(events, [](const auto& e) { return e.kind == MatchEventKind::Haptic; }));
                haptics += n;
                if (i >= 72 * 8) late += n;
                closest = std::max(closest, match.harry_position()[0]);
            }
            std::cout << "END_WALL haptics=" << haptics << " late=" << late << " closest_x=" << closest << '\n';
            Check(haptics >= 1 && late == 0, "a broom pinned at the end wall stops bumping");
            Check(closest <= 4080 - 16 - match.options().harry_radius_uu + 1 && closest > 4080 - 16 - match.options().harry_radius_uu - 40,
                  "the broom stops at the end wall");
        }

        // Map 13: the VR head clearance holds the broom off a hedge card in front of BlockAll3, so the wall contact
        // comes and goes; the hold is no contact, but it does not make each return to the wall a fresh bump.
        for (const bool hold : {true}) {
            auto walled = meta;
            CylinderBlocker wall;
            wall.box = true; wall.center = {4080, 0, 400}; wall.radius = 16; wall.half_width = 1024; wall.half_height = 1280;
            walled.blockers.push_back(wall);
            Match match(walled, duration);
            (void)match.Begin();
            for (int i = 0; i < 3; ++i) (void)match.OnEvent("gamereferee");
            match.SetHarryPosition({3000, 0, 400});
            MatchInput input;
            input.delta_seconds = 1.0F / 72.0F;
            int haptics = 0, late = 0;
            bool held = false;
            for (int i = 0; i < 72 * 20; ++i) {
                input.head_position = match.harry_position();
                input.head_forward = {1, 0, 0};
                input.aim_forward = input.head_forward;
                input.wall_hold = hold && held;
                const auto events = match.Tick(input);
                const int n = static_cast<int>(std::ranges::count_if(events, [](const auto& e) { return e.kind == MatchEventKind::Haptic; }));
                haptics += n;
                if (i >= 72 * 8) late += n;
                // Once at the card the clamp holds every frame (head_card=HELD stays) and the wall contact behind it
                // comes and goes as the clamp pulls the broom back.
                held = held || match.harry_position()[0] > 4033;
                if (held && i % 3 == 0) { auto p = match.harry_position(); p[0] -= 20; match.SetHarryPosition(p); }
            }
            std::cout << "CARD_HOLD hold=" << hold << " haptics=" << haptics << " late=" << late << '\n';
            if (hold) Check(haptics >= 1 && late == 0, "a hold that alternates with the wall contact does not pulse");
        }

        // QuidPlayer.Touch: one hit per contact, 2 damage, not again before AnimEnd.
        {
            Match match(meta, duration);
            (void)match.Begin();
            for (int i = 0; i < 3; ++i) (void)match.OnEvent("gamereferee");
            MatchInput input;
            input.delta_seconds = 1.0F / 72.0F;
            const float life = match.health().life;
            int hits = 0;
            const auto run = [&](int frames, bool touch) {
                for (int i = 0; i < frames; ++i) {
                    const auto at = match.players()[0].position();
                    match.SetHarryPosition(touch ? Add(at, {0, 0, 50}) : Add(at, {0, 0, 900}));
                    for (const auto& e : match.Tick(input))
                        if (e.kind == MatchEventKind::Sound && e.value == 3 && e.aux == 0) ++hits;
                }
            };
            run(2, false);
            Check(hits == 0 && match.health().life == life, "a distant player does not touch");
            run(30, true);
            Check(hits == 1 && match.health().life == life - 2, "a touch hurts once");
            Check(match.players()[0].animation().starts_with("Hit_"), "the player stumbles");
            run(3, false);
            run(3, true);
            Check(hits == 1, "bHit blocks a second hit until AnimEnd");
            run(80, false);
            run(3, true);
            Check(hits == 2, "the next contact hurts again");
        }

        // BroomHoopTrail window (TrailLen 2, InitialTrailEnd 0): only the newest
        // hoop is live; the previous one glows out over 0.7 s.
        {
            Match match(meta, duration);
            (void)match.Begin();
            for (int i = 0; i < 3; ++i) (void)match.OnEvent("gamereferee");
            MatchInput input;
            input.delta_seconds = 1.0F / 72.0F;
            std::size_t max_live = 0, max_drawn = 0, laid = 0;
            bool seen_fade = false;
            for (int i = 0; i < 72 * 20; ++i) {
                input.head_position = match.harry_position();
                input.head_forward = match.harry_forward();
                input.aim_forward = input.head_forward;
                (void)match.Tick(input);
                std::size_t live = 0, drawn = 0, count = 0;
                for (const auto& hoop : match.hoop_trail()) {
                    drawn += hoop.visible;
                    live += hoop.visible && !hoop.disappearing;
                    seen_fade = seen_fade || (hoop.visible && hoop.disappearing);
                    count += hoop.laid;
                }
                max_live = std::max(max_live, live);
                max_drawn = std::max(max_drawn, drawn);
                laid = std::max(laid, count);
            }
            Check(laid >= 5, "snitch laid several hoops");
            Check(max_live == 1 && max_drawn <= 2 && seen_fade, "hoop trail shows only the newest hoop plus one fading");
        }

        if (argc >= 2) {
            const std::filesystem::path root = argv[1];
            const auto owned = LoadQuidMetadata(root, hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_Quid1.unr"));
            Check(owned.valid, owned.error.c_str());
            MatchOptions options;
            options.seed = 7;
            Match match(owned, duration, options);
            const auto run = Play(match, 900, true, argc == 3);
            Check(run.caught && run.ended, "owned Lev2_Quid1 match is winnable by an ideal player");
            Check(run.max_step < 1600.0F / 72.0F + 1, "no teleports after free flight starts (max scripted speed 1500 uu/s)");
            std::cout << "OWNED_QUID_MATCH=PASS won_at=" << run.time << "s score=" << match.referee().gryffindor_score() << '-'
                      << match.referee().opponent_score() << '\n';
        }
        std::cout << "QUID_MATCH_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_MATCH_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
