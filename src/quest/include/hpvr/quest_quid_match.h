#pragma once

// One Quidditch match: referee + commentator + snitch/bludgers/quaffle +
// eight players + Harry's broom (scripted paths, free flight, catch
// autopilot, victory lap) + health + the snitch hoop trail. This is the
// single object the Android scene glue drives (A/quest_quidditch_runtime.inl).
//
// Coordinates are Unreal units/axes; the glue converts poses in and out.
// Events are returned per tick; the glue plays sounds/dialogue, triggers map
// events and cutscenes, updates HUD panels and haptics.

#include "hpvr/quest_quid_catch.h"
#include "hpvr/quest_quid_metadata.h"

#include <memory>

namespace hpvr::quest::quidditch {

enum class HarryMode : std::uint8_t { Parked, IntroPath, FreeFlight, Pursue, Catching, VictoryPath, Dying, Crashed };

struct MatchOptions {
    // VR steering source: true = dominant controller aim, false = head.
    bool steer_with_controller = true;
    float steer_full_deflection_degrees = 30;
    float climb_stick_degrees = 45; // flight angle at full stick
    // Catch: true = the grip counts with the hand at the snitch or with the bar in its zone, false = bar only.
    bool hand_grab = true;
    float hand_reach_uu = 20;   // 40 cm around the presented snitch
    float present_near_uu = 25; // snitch distance from the head in the catch zone
    float present_far_uu = 75;  // ... at the far end of the bar
    // Comfort: replace the BroomDying fall with a fixed hold (glue fades).
    float vr_dying_seconds = 2.5F;
    float harry_radius_uu = 30;
    float wall_hit_cooldown_seconds = .5F;
    // VR comfort: wall damage uses the speed into the wall (scrapes are free);
    // false = retail total-speed rule.
    bool glancing_wall_hits_free = true;
    float minimum_bump_speed_uu = 50;
    // VR comfort rule, not retail: a wall bump (sound, haptic, Bump anim, damage) needs a fresh contact or a
    // broom that moved this far along the wall since the last bump, so a broom held still against a wall does not pulse.
    // Retail BroomHarry.HitWall runs on every blocked move and bumps again once AnimEnd clears bHitWall (end of Bump);
    // a pinned broom has fSpeed ~0, so its damage WallDamage*fSpeed/AirSpeedNormal truncates to 0 and only the sound,
    // Bump and haptic repeat there.
    float bump_repeat_travel_uu = 50;
    std::uint32_t seed = 1;
    // Level time at Begin(). Snitch speed changes are scheduled
    // from level time, which includes the story intro; a VR restart that
    // skips the Lev3_Quid2 storybook resumes from the first run's value.
    double initial_level_time = 0;
};

enum class MatchEventKind : std::uint8_t {
    Sound,          // name: HPSounds.Quidditch_sfx sound (e.g. Q_Through_Hoop05), value: 0 world / 1 at snitch / 2 at bludger (aux: bludger index) / 3 at player (aux)
    Dialogue,       // name: DlgName (commentator), via the narrator/dialogue lookup
    TriggerEvent,   // name: map event tag (FanfareMusicEnd, End, Intro)
    HudProgress,    // value: percent
    HudBar,         // value: visible
    HudHealth,      // value: life (rounded)
    CatchPopup,     // value: 1 show (all.catch_snitch_text_02), 0 hide
    CatchTry,       // value: tries left
    Haptic,         // value: 1 light (bludger near), 2 bump (wall), 3 hit (bludger), 4 catch
    PlayerAnimation,// value: player index, name: animation
    HarryAnimation, // name: Miss / Catch / Bump / Fall
    UnlockLeague,
    RestartMatch,
    FinishLeagueGame, // value/aux scores
    Caught,
};

struct MatchEvent {
    MatchEventKind kind{};
    std::string name;
    int value = 0;
    int aux = 0;
};

struct MatchInput {
    float delta_seconds = 0;
    Vec3 head_position{};      // Unreal space
    Vec3 head_forward{1, 0, 0};
    float view_cos = .5F;      // cos(half FOV) for "camera can see" tests
    Vec3 aim_forward{1, 0, 0}; // dominant controller pointing direction
    bool steer_by_look = false; // fly level where the head faces instead; the stick climbs
    float climb_stick = 0;     // right stick, +1 up: climbs and dives with both ways of steering
    bool boost = false;
    bool brake = false;
    bool grab_pressed = false; // edge: grip closed this frame (or catch button)
    Vec3 palm_position{};
    bool palm_valid = false;
    // Scene BSP contact reported by the glue for this frame's broom move.
    bool wall_contact = false;
    // The VR head clearance held the broom at a hedge card (no wall in retail): not a contact, no bump, but a
    // contact already under way stays the same contact (no fresh bump each time the hold and a wall alternate).
    bool wall_hold = false;
    Vec3 wall_normal{};
    bool ground_contact = false;
};

struct HoopTrailHoop {
    Vec3 position{};
    Vec3 forward{1, 0, 0};
    int stage = 1;
    bool visible = false;      // drawn: HoopNextToHit or HoopDisappearing
    float age = 0;
    bool disappearing = false; // BroomHoop.HoopDisappearing (fading out)
    float fade = 0;            // seconds left in the fade
    bool laid = false;         // placed by the current TrailOn emitter
};

class Match {
public:
    Match(const QuidMetadata& metadata, Commentator::DurationLookup dialogue_duration, MatchOptions options = {});

    std::vector<MatchEvent> Begin();
    // Map event dispatched by a cutscene "Trigger <tag>" (gamereferee,
    // snitch, bludger) or by the event graph.
    std::vector<MatchEvent> OnEvent(std::string_view tag);
    std::vector<MatchEvent> Tick(const MatchInput& input);

    [[nodiscard]] const Referee& referee() const { return *referee_; }
    [[nodiscard]] const Commentator& commentator() const { return *commentator_; }
    [[nodiscard]] HarryMode harry_mode() const { return harry_mode_; }
    [[nodiscard]] const Vec3& harry_position() const { return harry_position_; }
    [[nodiscard]] Vec3 harry_forward() const { return BroomForward(broom_); }
    [[nodiscard]] float harry_speed() const { return broom_.air_speed; }
    [[nodiscard]] const BroomHealth& health() const { return health_; }
    [[nodiscard]] const QuidPawn& snitch() const { return snitch_; }
    [[nodiscard]] Vec3 snitch_render_position() const { return snitch_render_; }
    [[nodiscard]] const std::vector<QuidPawn>& bludgers() const { return bludgers_; }
    [[nodiscard]] const std::vector<QuidPawn>& quaffles() const { return quaffles_; }
    [[nodiscard]] const std::vector<QuidPlayerRuntime>& players() const { return players_; }
    [[nodiscard]] const std::vector<HoopTrailHoop>& hoop_trail() const { return hoops_; }
    [[nodiscard]] const CatchBar& catch_bar() const { return bar_; }
    [[nodiscard]] double level_time() const { return time_; }
    [[nodiscard]] const MatchOptions& options() const { return options_; }
    // Teleport-free resync (e.g. after the glue resolved BSP collision).
    void SetHarryPosition(const Vec3& position) { if (Finite(position)) harry_position_ = position; }

private:
    void Apply(const std::vector<RefereeEvent>& events, std::vector<MatchEvent>& out);
    void Drain(std::vector<MatchEvent>& out);
    void StartHarryPath(const std::string& tag, bool victory);
    void FinishLiftOff();
    void TickHarry(const MatchInput& input, std::vector<MatchEvent>& out);
    void TickTrail(float dt);
    void StartTrail();
    void SetTrailEnd(std::size_t trail_end);
    [[nodiscard]] Vec3 PresentedOffset(const MatchInput& input) const;

    const QuidMetadata* metadata_ = nullptr;
    MatchOptions options_;
    Random random_;
    std::unique_ptr<Commentator> commentator_;
    std::unique_ptr<Referee> referee_;
    QuidPawn snitch_;
    std::vector<QuidPawn> bludgers_;
    std::vector<QuidPawn> quaffles_;
    std::vector<QuidPlayerRuntime> players_;
    std::vector<float> player_animation_left_;
    struct PlayerTouch { bool touching = false; float hit_left = 0; };  // bHit until AnimEnd
    std::vector<PlayerTouch> player_touch_;
    std::size_t seeker_index_ = static_cast<std::size_t>(-1);

    HarryMode harry_mode_ = HarryMode::Parked;
    BroomState broom_;
    BroomHealth health_;
    Vec3 harry_position_{};
    std::optional<InterpPath> harry_path_;
    std::string harry_path_after_;
    int harry_resume_position_ = 0;
    PathCursor harry_cursor_;
    static constexpr float kIntroLiftOffSeconds = 6.6F;
    float intro_seconds_ = 0;  // time on IPGHarry_Intro
    bool harry_on_victory_ = false;
    float catching_timer_ = 0;
    float dying_timer_ = 0;
    float wall_cooldown_ = 0;
    bool wall_touching_ = false;   // in wall contact on the previous free-flight tick
    Vec3 last_bump_position_{};
    int last_health_ = 50;

    CatchBar bar_;
    bool catch_active_ = false;
    Vec3 snitch_render_{};
    Vec3 catch_offset_{};             // presented snitch from the head, so it flies along with the broom
    bool catch_offset_valid_ = false;
    bool snitch_caught_ = false;

    std::vector<HoopTrailHoop> hoops_;
    std::size_t next_hoop_ = 0;   // BroomHoopTrail.NextHoopToUse
    std::size_t valid_hoops_ = 0; // ValidHoops
    std::size_t trail_end_ = 0;   // TrailEnd
    bool trail_running_ = false;  // TrailOn state entered
    float hoop_timer_ = 0;
    int trail_stage_ = 1;
    bool trail_on_ = true;

    double time_ = 0;
};

} // namespace hpvr::quest::quidditch
