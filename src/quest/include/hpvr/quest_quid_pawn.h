#pragma once

// Path-following Quidditch actors.
//
// QuidditchPawn (Snitch, Bludger, Quaffle; behaviour summary of Hub2):
// - up to 8 named paths; ChooseNextPath walks to the next non-empty slot
//   (random skip when bRandomizePaths); a Trigger ends the current path when
//   bSwitchPathsOnTrigger; an open path's end also switches; fHideTime hides
//   the pawn during a switch;
// - speed changes: from fSpeedChangeFirstTime every fSpeedChangePeriod, up
//   to MaxSpeedChanges, multiply path speed and launch speed by the factor
//   (Snitch: x0.8 at 240/300/360 s of level time, intro included);
// - Seeking: launch when within fLaunchProximity and the target can see the
//   pawn (VR: head-frustum test supplied by the caller);
// - Pursue: fly at the target at fLaunchSpeed; give up beyond
//   fPursuitAbortDistance or after fPursuitTimeLimit; any touch ends it;
// - GetBackOnPath: 2-point return spline to the second-closest point.
// Bludger touch: Damage (4) to the touched pawn, Q_Bludger_Hit1/2 - except
// during Pursue, whose inherited state Touch only ends the pursuit (see the
// note in Tick).
// Deliberate deviation: after GetBackOnPath the pawn resumes from the return
// point (retail FlyOnPath on QuidditchPawn restarts at Position 0, which would
// be a visible teleport in VR).
//
// QuidPlayer (8 placed players): Path_Intro spliced into Path; role idle
// animation loops; the Seeker pursues the snitch at 250/350/700 uu/s
// (<200 / <300 / farther) once it is visible and he is off the intro path.
// Placed players have collision off, so they never touch anything.

#include "hpvr/quest_quid_path.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hpvr::quest::quidditch {

enum class PawnKind : std::uint8_t { Snitch, Bludger, Quaffle };
enum class PawnState : std::uint8_t { Cruising, Seeking, Pursue, GetBackOnPath };

struct PawnConfig {
    PawnKind kind = PawnKind::Snitch;
    std::int32_t actor_reference = 0;
    std::string name;
    std::array<std::string, 8> paths{}; // folded tags, empty = unused
    bool switch_paths_on_trigger = false;
    bool randomize_paths = false;
    float hide_time = 0;
    float speed_change_factor = 1.0F;
    float speed_change_period = 60;
    float speed_change_first_time = 180;
    int max_speed_changes = 0;
    float launch_proximity = 1000;
    float pursuit_abort_distance = 1100;
    float pursuit_time_limit = 4;
    float launch_speed = 350;
    float launch_velocity_compensation = .3F;
    float damage = 0;              // Bludger 4
    float collision_radius = 50;
    bool initial_cruising = false; // InitialState Cruising (Bludger1)
    Vec3 location{};
};

[[nodiscard]] PawnConfig SnitchDefaults();
[[nodiscard]] PawnConfig BludgerDefaults();
[[nodiscard]] PawnConfig QuaffleDefaults();

struct PawnTargetView {
    bool valid = false;
    Vec3 position{};
    Vec3 velocity{};
    float radius = 30;
    bool hidden = false;
    bool can_see_pawn = true; // VR: pawn inside the player's view frustum
    bool accepts_damage = true; // Harry only takes damage in free flight
};

struct PawnEvents {
    bool started_pursuit = false; // pursuit sound + QC_BludgerPursuit
    bool missed = false;          // QC_BludgerMiss
    bool hit_target = false;      // QC_BludgerHit
    float damage = 0;             // damage dealt to the target this tick
    bool switched_path = false;
    bool speed_changed = false;
};

class QuidPawn {
public:
    QuidPawn() = default;
    QuidPawn(PawnConfig config, const std::map<std::string, InterpPath>* paths);

    // PostBeginPlay: chooses the first path and starts flying (or hides).
    void Begin(Random& random);
    // Trigger(): switches paths when the pawn is configured to.
    void Trigger(Random& random);
    // Referee SeekTarget(Harry) / SeekTarget(None).
    void SeekTarget(bool has_target);
    // Snitch is stopped for the catch (StopFlyingOnPath + held).
    void Freeze(bool frozen) { frozen_ = frozen; }
    void SetHidden(bool hidden) { hidden_ = hidden; }

    PawnEvents Tick(float delta_seconds, double level_time, const PawnTargetView& target, Random& random);

    [[nodiscard]] const PawnConfig& config() const { return config_; }
    [[nodiscard]] PawnState state() const { return state_; }
    [[nodiscard]] bool hidden() const { return hidden_; }
    [[nodiscard]] bool has_target() const { return has_target_; }
    [[nodiscard]] const Vec3& position() const { return position_; }
    [[nodiscard]] const Vec3& forward() const { return forward_; }
    [[nodiscard]] Vec3 velocity() const { return Scale(forward_, speed_); }
    [[nodiscard]] float speed() const { return speed_; }
    [[nodiscard]] float speed_scale() const { return speed_scale_; }
    [[nodiscard]] int current_path() const { return current_path_; }
    [[nodiscard]] const std::string& current_path_tag() const;

private:
    void ChooseNextPath(Random& random);
    void FlyOnPath(int start_position);
    void SwitchPaths(Random& random);
    void BeginReturn();
    const InterpPath* ActivePath() const;
    void CheckSpeedChange(double level_time, PawnEvents& events);

    PawnConfig config_;
    const std::map<std::string, InterpPath>* paths_ = nullptr;
    PawnState state_ = PawnState::Cruising;
    int current_path_ = -1;
    bool on_path_ = false;
    bool returning_ = false;
    std::optional<InterpPath> return_path_;
    int return_position_ = 0;
    PathCursor cursor_;
    Vec3 position_{};
    Vec3 forward_{1, 0, 0};
    float speed_ = 0;
    float speed_scale_ = 1;
    float launch_speed_ = 350;
    double next_speed_change_ = 0, last_speed_change_ = 0;
    bool hidden_ = false;
    float hide_timer_ = 0;
    bool has_target_ = false;
    float pursuit_timer_ = 0;
    bool touching_ = false;
    bool frozen_ = false;
};

enum class PlayerRole : std::uint8_t { Fly, Goalie, Beater, Chaser, Seeker };
enum class PlayerMode : std::uint8_t { OnPath, SeekerPursue, SeekerReturn };

struct PlayerConfig {
    std::int32_t actor_reference = 0;
    std::string name;
    PlayerRole role = PlayerRole::Fly;
    std::string path;       // folded
    std::string intro_path; // folded, may be empty
    float damage = 2;       // QuidPlayer.Damage, dealt by Touch
    std::int32_t mesh_reference = 0;
    std::vector<std::int32_t> skins;
    Vec3 location{};
};

[[nodiscard]] std::optional<PlayerRole> ParsePlayerRole(std::string_view initial_state);

class QuidPlayerRuntime {
public:
    QuidPlayerRuntime() = default;
    // Copies the intro path and splices it into the main path.
    QuidPlayerRuntime(PlayerConfig config, const std::map<std::string, InterpPath>* paths);

    void Begin();
    void Trigger(); // referee GameIntro: restart the intro flight
    void SetLookForTarget(bool look) { look_for_target_ = look; }
    void Tick(float delta_seconds, const Vec3& snitch, bool snitch_hidden, float animation_seconds_left, Random& random);
    void Stumble(std::string animation) { animation_ = std::move(animation); }  // Touch: PlayAnim Hit_*

    [[nodiscard]] const PlayerConfig& config() const { return config_; }
    [[nodiscard]] PlayerMode mode() const { return mode_; }
    [[nodiscard]] bool on_intro() const { return on_intro_; }
    [[nodiscard]] const Vec3& position() const { return position_; }
    [[nodiscard]] const Vec3& forward() const { return forward_; }
    [[nodiscard]] const std::string& animation() const { return animation_; }
    [[nodiscard]] bool animation_changed() const { return animation_changed_; }

private:
    const InterpPath* ActivePath() const;
    void FlyOnPath(bool intro, int start_position);
    void PickIdleAnimation(Random& random);

    PlayerConfig config_;
    const std::map<std::string, InterpPath>* paths_ = nullptr;
    std::optional<InterpPath> intro_;
    std::optional<InterpPath> return_path_;
    int return_position_ = 0;
    PathCursor cursor_;
    bool on_intro_ = false;
    bool flying_ = false;
    PlayerMode mode_ = PlayerMode::OnPath;
    bool look_for_target_ = false;
    Vec3 position_{};
    Vec3 forward_{1, 0, 0};
    float speed_ = 0;
    std::string animation_ = "Fly";
    bool animation_changed_ = false;
    int chaser_step_ = 0;
    float chaser_hold_ = 0;
};

} // namespace hpvr::quest::quidditch
