#pragma once

// Hub2.QuidditchReferee behaviour summary :
//
// GameIntro --cutscene trigger #1--> all QuidPlayers restart intro paths
//   (league mode skips to GameIntro3); TriggerEvent('Intro') on entry.
// GameIntro2 --#2--> Harry flies IPGHarry_Intro.
// GameIntro3 --#3--> Harry free flight (AirSpeed 10), Harry and the opposing
//   seeker look for the snitch, progress 0, cheer timer starts -> GamePlay.
// GamePlay: bludgers seek Harry; PM_ProximityWithHoops progress model:
//   compression = 1 - p/100*(N0-N100)/N0; the gain/neutral/loss radii scale
//   by it; the test point is the snitch minus (1-p/100)*offset along Harry's
//   heading; rate is +gain inside the gain radius, -loss outside the loss
//   radius or while the snitch is hidden, linear in between (0 at neutral).
//   Each 1/15 progress tier plays Q_Through_Hoop<tier>; hoop-trail stage is
//   int(5p/105)+1; the trail is hidden within 480 uu. p >= 100 -> GameCatch.
//   Commentary and a crowd cheer every 8-11 s (chains are empty in retail).
// GameCatch: 3 tries, 10 s watchdog; success -> GameWon; failure or timeout
//   -> GamePlay at 75 %.
// GameWon: score, big cheer, FanfareMusicEnd, commentary (Positive,
//   CaughtSnitch, WinsSlyth/WinsAgain, SigningOff); story mode unlocks the
//   league, waits for Harry's victory-lap path, then TriggerEvent('End').
// GameLosing (Harry falling) / GameLost (crash): bludgers stop, QC_Dying /
//   QC_Dead, story mode restarts the match.
//
// The referee is pure logic: it consumes poses and returns events for the
// scene glue (sounds, HUD, music, cutscene triggers, pawn commands).

#include "hpvr/quest_quid_commentator.h"

#include <vector>

namespace hpvr::quest::quidditch {

enum class RefereeState : std::uint8_t { Intro, Intro2, Intro3, Play, Catch, Won, Losing, Lost };
enum class PlayMode : std::uint8_t { Auto = 0, InHubFlow = 1, MenuDirect = 2 };
enum class PlayMechanic : std::uint8_t { Hoops = 0, Proximity = 1, ProximityWithHoops = 2 };

inline constexpr unsigned kProgressSoundCount = 15;

struct RefereeConfig {
    House opponent = House::Ravenclaw;
    PlayMode play_mode = PlayMode::Auto;
    PlayMechanic mechanic = PlayMechanic::ProximityWithHoops;
    int hoops_to_hit = 3;
    float tracking_offset = 150;
    float gain_radius_at0 = 100;
    float neutral_radius_at0 = 500;
    float neutral_radius_at100 = 150;
    float loss_radius_at0 = 1200;
    float gain_rate = 20; // %/s (Lev2_Quid1 overrides 25)
    float loss_rate = 10; // %/s (Lev2_Quid1 overrides 5)
    int catch_tries = 3;
    float catch_watchdog_seconds = 10;
    float catch_reset_percent = 75;
    bool needs_commentator = true;
    // PM_Auto resolves to story mode while in the campaign (bInHubFlow).
    bool in_hub_flow = true;
    // Crowds linked per team by Affiliation (all HA_Neutral in retail).
    std::array<int, 3> crowd_counts{};
    // VR improvement toggle: cheer neutral crowds too (retail: silent).
    bool cheer_neutral_crowds = false;
    float trail_hide_distance = 480;
};

[[nodiscard]] inline bool LeagueMode(const RefereeConfig& config) {
    switch (config.play_mode) {
        case PlayMode::InHubFlow: return false;
        case PlayMode::MenuDirect: return true;
        case PlayMode::Auto: default: return !config.in_hub_flow;
    }
}

enum class RefereeEventKind : std::uint8_t {
    TriggerEvent,        // name: Intro / FanfareMusicEnd / End
    TriggerAllPlayers,   // QuidPlayer.Trigger on every player
    HarryFlyIntroPath,   // Harry.FlyOnPath('IPGHarry_Intro')
    BeginFreeFlight,     // AirSpeed 10, look-for-target snitch (Harry and seeker)
    BludgersSeekHarry,
    BludgersStop,
    HudProgress,         // value: percent 0..100
    HudBarVisible,       // value: 0/1
    ProgressSound,       // value: Q_Through_Hoop index 1..15
    TrailStage,          // value: 1..5
    TrailVisible,        // value: 0/1
    EnterCatch,          // Harry Pursue, catch HUD game on, popup catch_snitch_text_02
    ExitCatch,           // catch HUD off, Harry back to free flight
    CatchFailedTry,      // value: tries left
    SnitchCaught,        // stop snitch, attach to hand, fly IPHarry_Win; seeker stops looking
    HarryMissAnimation,
    CrowdCheer,          // team
    BigCheer,
    UnlockLeague,
    FinishLeagueGame,    // league mode: value = Gryffindor score, aux = opponent score
    RestartMatch,
};

struct RefereeEvent {
    RefereeEventKind kind{};
    int value = 0;
    int aux = 0;
    Team team = Team::Gryffindor;
    std::string name;
};

struct RefereeInputs {
    Vec3 harry_position{};
    Vec3 harry_forward{1, 0, 0};
    Vec3 snitch_position{};
    bool snitch_hidden = false;
    bool seeker_valid = false;
    Vec3 seeker_position{};
    bool harry_on_victory_path = false; // Harry.IsInState('FlyingOnPath') after the catch
};

class Referee {
public:
    explicit Referee(RefereeConfig config, CommentSink* commentator = nullptr, std::uint32_t seed = 7);

    std::vector<RefereeEvent> Begin(double now);
    std::vector<RefereeEvent> OnCutsceneTrigger(double now);
    std::vector<RefereeEvent> Tick(float delta_seconds, double now, const RefereeInputs& inputs);
    std::vector<RefereeEvent> OnGrab(bool success, double now);
    std::vector<RefereeEvent> OnPlayerDying(double now);
    std::vector<RefereeEvent> OnPlayersDeath(double now);

    [[nodiscard]] RefereeState state() const { return state_; }
    [[nodiscard]] float progress() const { return progress_; }
    [[nodiscard]] int catch_tries_left() const { return tries_left_; }
    [[nodiscard]] int gryffindor_score() const { return gryffindor_score_; }
    [[nodiscard]] int opponent_score() const { return opponent_score_; }
    [[nodiscard]] bool league_mode() const { return LeagueMode(config_); }
    [[nodiscard]] const RefereeConfig& config() const { return config_; }

    // Pure progress-rate function (exposed for tests and HUD previews).
    [[nodiscard]] static float ProgressRate(const RefereeConfig& config, float progress, float proximity,
                                            bool snitch_hidden);
    [[nodiscard]] static float Proximity(const RefereeConfig& config, float progress, const Vec3& harry,
                                         const Vec3& harry_forward, const Vec3& snitch);

    // Save/restore: the match restarts on load (retail RestartGame), so only
    // the outcome is persisted by the scene; nothing to serialize here.

private:
    void EnterPlay(std::vector<RefereeEvent>& out);
    void EnterCatch(std::vector<RefereeEvent>& out, double now);
    void LeaveCatch(std::vector<RefereeEvent>& out);
    void EnterWon(std::vector<RefereeEvent>& out, double now);
    void ComputeScore(bool won);
    bool Say(Comment comment, Team team, bool no_gap, double now);
    void Cheer(std::vector<RefereeEvent>& out, double now, bool comment);
    void TickPlay(float dt, double now, const RefereeInputs& in, std::vector<RefereeEvent>& out);
    void TickSequence(double now, const RefereeInputs& in, std::vector<RefereeEvent>& out);
    void ScheduleStep(double now, bool no_gap);

    RefereeConfig config_;
    CommentSink* commentator_ = nullptr;
    Random random_;
    RefereeState state_ = RefereeState::Intro;
    float progress_ = 0;
    int hud_percent_ = 0;
    int trail_stage_ = 1;
    bool trail_visible_ = true;
    int tries_left_ = 0;
    double catch_deadline_ = 0;
    double next_cheer_ = 0;
    bool snitch_visible_ = false;
    bool harry_joined_ = false;
    bool harry_reaching_ = false;
    bool seeker_joined_ = false;
    int gryffindor_score_ = 0;
    int opponent_score_ = 0;
    // Latent sequence for GameWon / GameLosing / GameLost.
    int step_ = 0;
    double step_time_ = 0;
};

} // namespace hpvr::quest::quidditch
