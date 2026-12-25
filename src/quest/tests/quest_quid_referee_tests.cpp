#include "hpvr/quest_quid_referee.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace hpvr::quest::quidditch;
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
bool Has(const std::vector<RefereeEvent>& events, RefereeEventKind kind, std::string_view name = {}) {
    return std::ranges::any_of(events, [&](const auto& e) { return e.kind == kind && (name.empty() || e.name == name); });
}
int Count(const std::vector<RefereeEvent>& events, RefereeEventKind kind) {
    return static_cast<int>(std::ranges::count_if(events, [&](const auto& e) { return e.kind == kind; }));
}

RefereeConfig Quid1() {
    RefereeConfig config;
    config.opponent = House::Slytherin;
    config.play_mode = PlayMode::InHubFlow;
    config.gain_rate = 25;
    config.loss_rate = 5;
    config.crowd_counts = {0, 0, 26};
    return config;
}

void IntroToPlay(Referee& referee, double& now) {
    (void)referee.Begin(now);
    Check(referee.state() == RefereeState::Intro, "story mode starts in GameIntro");
    Check(Has(referee.OnCutsceneTrigger(now), RefereeEventKind::TriggerAllPlayers), "trigger #1 starts players");
    Check(Has(referee.OnCutsceneTrigger(now), RefereeEventKind::HarryFlyIntroPath), "trigger #2 flies Harry's intro");
    const auto play = referee.OnCutsceneTrigger(now);
    Check(Has(play, RefereeEventKind::BeginFreeFlight) && Has(play, RefereeEventKind::BludgersSeekHarry) &&
          referee.state() == RefereeState::Play && referee.progress() == 0, "trigger #3 starts GamePlay");
}
} // namespace

int main() {
    try {
        const auto config = Quid1();
        // Progress-rate shape.
        Check(Referee::ProgressRate(config, 0, 50, false) == 25, "inside gain radius -> +25 %/s");
        Check(Referee::ProgressRate(config, 0, 1300, false) == -5, "beyond loss radius -> -5 %/s");
        Check(Referee::ProgressRate(config, 0, 50, true) == -5, "hidden snitch loses");
        Check(std::abs(Referee::ProgressRate(config, 0, 500, false)) < 1e-4F, "neutral radius -> 0");
        Check(std::abs(Referee::ProgressRate(config, 0, 300, false) - 12.5F) < 1e-3F, "linear gain between");
        Check(std::abs(Referee::ProgressRate(config, 0, 850, false) + 2.5F) < 1e-3F, "linear loss between");
        // Compression at 100 %: neutral 150, gain 30.
        Check(Referee::ProgressRate(config, 100, 29, false) == 25 && Referee::ProgressRate(config, 100, 200, false) < 0,
              "radii compress toward the snitch");
        // Tracking offset 150 behind the snitch along Harry's heading at 0 %.
        Check(std::abs(Referee::Proximity(config, 0, {-150, 0, 0}, {1, 0, 0}, {0, 0, 0})) < 1e-3F, "test point offset");
        Check(std::abs(Referee::Proximity(config, 100, {-150, 0, 0}, {1, 0, 0}, {0, 0, 0}) - 150) < 1e-3F, "no offset at 100 %");

        // Full story match without a commentator.
        Referee referee(config, nullptr, 3);
        double now = 0;
        IntroToPlay(referee, now);
        RefereeInputs close;
        close.harry_position = {-150, 0, 0};
        close.harry_forward = {1, 0, 0};
        close.snitch_position = {0, 0, 0};
        int sounds = 0;
        std::vector<int> tiers;
        bool caught_phase = false;
        for (int i = 0; i < 1000 && !caught_phase; ++i) {
            now += .01;
            close.harry_position = {-150.0F * (1 - referee.progress() / 100.0F), 0, 0};
            const auto events = referee.Tick(.01F, now, close);
            for (const auto& e : events) if (e.kind == RefereeEventKind::ProgressSound) { ++sounds; tiers.push_back(e.value); }
            caught_phase = Has(events, RefereeEventKind::EnterCatch);
        }
        Check(caught_phase && referee.state() == RefereeState::Catch && now < 4.2, "25 %/s fills in about 4 s");
        Check(sounds == 15 && tiers.front() == 1 && tiers.back() == 15, "15 hoop tier sounds in order");

        // Catch failures: 3 tries -> back to play at 75 %.
        (void)referee.OnGrab(false, now);
        (void)referee.OnGrab(false, now);
        const auto out = referee.OnGrab(false, now);
        Check(Has(out, RefereeEventKind::ExitCatch) && Has(out, RefereeEventKind::BludgersSeekHarry) &&
              referee.state() == RefereeState::Play && referee.progress() == 75, "3 misses -> GamePlay at 75 %");
        // Back to catch, then the watchdog.
        for (int i = 0; i < 300 && referee.state() == RefereeState::Play; ++i) { now += .01; (void)referee.Tick(.01F, now, close); }
        Check(referee.state() == RefereeState::Catch && referee.catch_tries_left() == 3, "re-enter catch with 3 tries");
        for (int i = 0; i < 1001; ++i) { now += .01; (void)referee.Tick(.01F, now, close); }
        Check(referee.state() == RefereeState::Play && referee.progress() <= 76, "10 s watchdog returns to play");
        for (int i = 0; i < 300 && referee.state() == RefereeState::Play; ++i) { now += .01; (void)referee.Tick(.01F, now, close); }

        // Success -> won -> (no commentator: 12 s) -> unlock -> wait for lap -> End.
        const auto won = referee.OnGrab(true, now);
        Check(Has(won, RefereeEventKind::SnitchCaught) && Has(won, RefereeEventKind::TriggerEvent, "FanfareMusicEnd") &&
              Has(won, RefereeEventKind::BigCheer) && referee.state() == RefereeState::Won, "catch -> GameWon");
        Check(referee.gryffindor_score() >= 150 && referee.gryffindor_score() <= 280 && referee.opponent_score() <= 130 &&
              referee.gryffindor_score() % 10 == 0, "score rand(14)*10 + 150");
        bool unlocked = false, ended = false;
        RefereeInputs lap = close;
        for (int i = 0; i < 1500 && !ended; ++i) {
            now += .01;
            lap.harry_on_victory_path = i > 1400;
            const auto events = referee.Tick(.01F, now, lap);
            unlocked = unlocked || Has(events, RefereeEventKind::UnlockLeague);
            ended = Has(events, RefereeEventKind::TriggerEvent, "End");
            Check(!ended || lap.harry_on_victory_path, "End waits for the victory lap");
        }
        Check(unlocked && ended, "story win unlocks the league and triggers End");

        // Losing path.
        Referee loser(config, nullptr, 4);
        double t = 0;
        IntroToPlay(loser, t);
        Check(Has(loser.OnPlayerDying(t), RefereeEventKind::BludgersStop) && loser.state() == RefereeState::Losing, "GameLosing");
        (void)loser.OnPlayersDeath(t);
        bool restart = false;
        for (int i = 0; i < 100 && !restart; ++i) { t += .01; restart = Has(loser.Tick(.01F, t, close), RefereeEventKind::RestartMatch); }
        Check(restart && loser.opponent_score() >= 150, "story loss restarts the match");

        // League mode (PM_Auto outside the hub flow) skips straight to GameIntro3.
        auto league = config;
        league.play_mode = PlayMode::Auto;
        league.in_hub_flow = false;
        Referee menu(league, nullptr, 5);
        const auto begin = menu.Begin(0);
        Check(menu.league_mode() && menu.state() == RefereeState::Intro3 && Has(begin, RefereeEventKind::TriggerAllPlayers) &&
              Has(begin, RefereeEventKind::HarryFlyIntroPath), "league intro is one step");
        (void)menu.OnCutsceneTrigger(0);
        Check(menu.state() == RefereeState::Play, "one referee trigger in league mode");

        // With a commentator: the win sequence speaks four lines in order.
        Commentator lee(FallbackCommentTable(), House::Slytherin, [](std::string_view) { return 1.0F; }, 8);
        Referee story(config, &lee, 6);
        double s = 0;
        IntroToPlay(story, s);
        RefereeInputs far;
        far.harry_position = {5000, 0, 0};
        far.snitch_position = {0, 0, 0};
        int cheers = 0;
        for (int i = 0; i < 3000; ++i) { s += .01; cheers += Count(story.Tick(.01F, s, far), RefereeEventKind::CrowdCheer); }
        Check(cheers == 0, "retail crowd chains are empty: no Hurrah cheers");
        Check(story.progress() == 0, "far from the snitch never gains");
        (void)lee.TakeUtterances();
        // Force catch: move next to the snitch.
        for (int i = 0; i < 2000 && story.state() == RefereeState::Play; ++i) {
            s += .01;
            close.harry_position = {-150.0F * (1 - story.progress() / 100.0F), 0, 0};
            (void)story.Tick(.01F, s, close);
        }
        (void)lee.TakeUtterances();
        (void)story.OnGrab(true, s);
        for (int i = 0; i < 2000; ++i) { s += .01; lap.harry_on_victory_path = true; (void)story.Tick(.01F, s, lap); }
        const auto lines = lee.TakeUtterances();
        std::vector<Comment> order;
        for (const auto& line : lines) order.push_back(line.comment);
        const std::vector<Comment> expected{Comment::Positive, Comment::CaughtSnitch, Comment::WinsSlyth, Comment::SigningOff};
        Check(order == expected, "win commentary Positive, CaughtSnitch, WinsSlyth, SigningOff");

        // Neutral-crowd cheer toggle (VR improvement).
        auto loud = config;
        loud.cheer_neutral_crowds = true;
        Referee cheering(loud, nullptr, 9);
        double c = 0;
        IntroToPlay(cheering, c);
        int heard = 0;
        for (int i = 0; i < 2500; ++i) { c += .01; heard += Count(cheering.Tick(.01F, c, far), RefereeEventKind::CrowdCheer); }
        Check(heard >= 2 && heard <= 4, "cheer every 8-11 s when enabled");

        std::cout << "QUID_REFEREE_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_REFEREE_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
