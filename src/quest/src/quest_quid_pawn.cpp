#include "hpvr/quest_quid_pawn.h"

namespace hpvr::quest::quidditch {
namespace {

const std::string kEmpty;

// Pawn RotationRate defaults (pitch 18000, yaw 30000 rotation units/s).
constexpr float kPawnPitchRateUnits = 18000;
constexpr float kPawnYawRateUnits = 30000;

void TurnToward(Vec3& forward, const Vec3& direction, float dt, float pitch_units, float yaw_units) {
    float yaw = YawOf(forward), pitch = PitchOf(forward);
    const float yaw_step = RotationUnitsToRadians(yaw_units) * dt;
    const float pitch_step = RotationUnitsToRadians(pitch_units) * dt;
    yaw = WrapAngle(yaw + std::clamp(WrapAngle(YawOf(direction) - yaw), -yaw_step, yaw_step));
    pitch += std::clamp(PitchOf(direction) - pitch, -pitch_step, pitch_step);
    forward = DirectionFromYawPitch(yaw, pitch);
}

} // namespace

PawnConfig SnitchDefaults() {
    PawnConfig config;
    config.kind = PawnKind::Snitch;
    config.speed_change_factor = .8F;
    config.speed_change_first_time = 240;
    config.max_speed_changes = 3;
    config.collision_radius = 200;
    return config;
}

PawnConfig BludgerDefaults() {
    PawnConfig config;
    config.kind = PawnKind::Bludger;
    config.damage = 4;
    config.collision_radius = 50;
    return config;
}

PawnConfig QuaffleDefaults() {
    PawnConfig config;
    config.kind = PawnKind::Quaffle;
    config.collision_radius = 40;
    return config;
}

QuidPawn::QuidPawn(PawnConfig config, const std::map<std::string, InterpPath>* paths)
    : config_(std::move(config)), paths_(paths) {
    for (auto& path : config_.paths) path = Fold(path);
    position_ = config_.location;
    launch_speed_ = config_.launch_speed;
}

const std::string& QuidPawn::current_path_tag() const {
    if (current_path_ < 0 || current_path_ >= 8) return kEmpty;
    return config_.paths[static_cast<std::size_t>(current_path_)];
}

const InterpPath* QuidPawn::ActivePath() const {
    if (returning_) return return_path_ ? &*return_path_ : nullptr;
    if (!on_path_ || !paths_) return nullptr;
    const auto found = paths_->find(current_path_tag());
    return found == paths_->end() ? nullptr : &found->second;
}

void QuidPawn::ChooseNextPath(Random& random) {
    int skip = config_.randomize_paths ? static_cast<int>(random.FRand() * 7.0F) + 1 : 1;
    int bail = 8;
    do {
        bail = 8;
        do {
            ++current_path_;
            if (current_path_ >= 8) current_path_ = 0;
            --bail;
        } while (config_.paths[static_cast<std::size_t>(current_path_)].empty() && bail > 0);
        --skip;
    } while (skip > 0 && bail > 0);
}

void QuidPawn::FlyOnPath(int start_position) {
    returning_ = false;
    on_path_ = false;
    if (!paths_) return;
    const auto found = paths_->find(current_path_tag());
    if (found == paths_->end()) return;
    on_path_ = true;
    cursor_ = CursorAtPosition(found->second, start_position);
    const auto sample = Sample(found->second, cursor_);
    position_ = sample.position;
    forward_ = sample.forward;
    speed_ = sample.speed * speed_scale_;
}

void QuidPawn::SwitchPaths(Random& random) {
    ChooseNextPath(random);
    if (config_.hide_time > 0) {
        hidden_ = true;
        hide_timer_ = config_.hide_time;
        on_path_ = false;
    } else {
        FlyOnPath(0);
    }
}

void QuidPawn::Begin(Random& random) {
    next_speed_change_ = config_.speed_change_first_time;
    last_speed_change_ = config_.speed_change_period * (config_.max_speed_changes - 1) + config_.speed_change_first_time;
    current_path_ = -1;
    ChooseNextPath(random);
    if (config_.hide_time > 0) {
        hidden_ = true;
        hide_timer_ = config_.hide_time;
    } else {
        FlyOnPath(0);
        hidden_ = false;
    }
    // Both "InitialState Cruising" (Bludger1) and no initial state behave as
    // cruising until the referee calls SeekTarget.
    state_ = PawnState::Cruising;
}

void QuidPawn::Trigger(Random& random) {
    if (!config_.switch_paths_on_trigger) return;
    returning_ = false;
    SwitchPaths(random);
}

void QuidPawn::SeekTarget(bool has_target) {
    has_target_ = has_target;
    if (state_ == PawnState::Pursue) BeginReturn();
    else if (state_ != PawnState::Seeking && state_ != PawnState::GetBackOnPath) state_ = PawnState::Seeking;
}

void QuidPawn::BeginReturn() {
    state_ = PawnState::GetBackOnPath;
    const InterpPath* main = nullptr;
    if (paths_) {
        const auto found = paths_->find(current_path_tag());
        if (found != paths_->end()) main = &found->second;
    }
    if (!main) {
        state_ = has_target_ ? PawnState::Seeking : PawnState::Cruising;
        return;
    }
    return_path_ = MakeReturnPath(*main, position_, forward_, speed_, &return_position_);
    if (!return_path_) {
        FlyOnPath(0);
        state_ = has_target_ ? PawnState::Seeking : PawnState::Cruising;
        return;
    }
    returning_ = true;
    on_path_ = false;
    cursor_ = {};
}

void QuidPawn::CheckSpeedChange(double level_time, PawnEvents& events) {
    if (config_.speed_change_factor != 1.0F && config_.max_speed_changes > 0 &&
        next_speed_change_ <= last_speed_change_ && level_time >= next_speed_change_) {
        speed_scale_ *= config_.speed_change_factor;
        launch_speed_ *= config_.speed_change_factor;
        next_speed_change_ += config_.speed_change_period;
        events.speed_changed = true;
    }
}

PawnEvents QuidPawn::Tick(float delta_seconds, double level_time, const PawnTargetView& target, Random& random) {
    PawnEvents events;
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0) return events;
    CheckSpeedChange(level_time, events);
    if (frozen_) return events;
    if (hidden_ && hide_timer_ > 0) {
        hide_timer_ -= delta_seconds;
        if (hide_timer_ <= 0) {
            hide_timer_ = 0;
            FlyOnPath(0);
            hidden_ = false;
            events.switched_path = true;
        }
        return events;
    }

    const bool target_valid = has_target_ && target.valid && !target.hidden;
    const float distance = target.valid ? Distance(position_, target.position) : 1.0e30F;

    if (state_ == PawnState::Pursue) {
        if (!target_valid) {
            BeginReturn();
        } else if (distance > config_.pursuit_abort_distance) {
            events.missed = true;
            BeginReturn();
        } else {
            pursuit_timer_ += delta_seconds;
            if (config_.pursuit_time_limit != 0 && pursuit_timer_ >= config_.pursuit_time_limit) {
                events.missed = true;
                BeginReturn();
            } else {
                TurnToward(forward_, Sub(target.position, position_), delta_seconds, kPawnPitchRateUnits, kPawnYawRateUnits);
                speed_ = launch_speed_;
                position_ = Add(position_, Scale(forward_, speed_ * delta_seconds));
            }
        }
    } else if (const InterpPath* path = ActivePath()) {
        const bool ended = Advance(*path, cursor_, delta_seconds, returning_ ? 1.0F : speed_scale_);
        const auto sample = Sample(*path, cursor_);
        position_ = sample.position;
        forward_ = sample.forward;
        speed_ = sample.speed * (returning_ ? 1.0F : speed_scale_);
        if (ended) {
            if (returning_) {
                returning_ = false;
                return_path_.reset();
                FlyOnPath(return_position_);
                state_ = has_target_ ? PawnState::Seeking : PawnState::Cruising;
            } else {
                SwitchPaths(random);
                events.switched_path = true;
            }
        }
        if (state_ == PawnState::Seeking && target_valid && distance <= config_.launch_proximity &&
            target.can_see_pawn) {
            state_ = PawnState::Pursue;
            on_path_ = false;
            returning_ = false;
            pursuit_timer_ = 0;
            events.started_pursuit = true;
        }
    }

    // Touch (begin-overlap only).
    const bool overlapping = !hidden_ && target.valid && !target.hidden &&
        Distance(position_, target.position) < config_.collision_radius + target.radius;
    if (overlapping && !touching_ && config_.kind == PawnKind::Bludger) {
        if (state_ == PawnState::Pursue) {
            // QuidditchPawn's state Pursue defines Touch, and a parent-class
            // state function takes precedence over Bludger's global Touch in
            // UnrealScript: a pursuit contact only ends the pursuit (and the
            // commentator says BludgerHit); it deals no damage.
            events.hit_target = true;
            BeginReturn();
        } else if (target.accepts_damage) {
            events.damage = config_.damage;
        }
    }
    touching_ = overlapping;
    return events;
}

std::optional<PlayerRole> ParsePlayerRole(std::string_view initial_state) {
    const auto state = Fold(initial_state);
    if (state == "fly" || state.empty()) return PlayerRole::Fly;
    if (state == "goalie") return PlayerRole::Goalie;
    if (state == "beater") return PlayerRole::Beater;
    if (state == "chaser") return PlayerRole::Chaser;
    if (state == "seeker") return PlayerRole::Seeker;
    return std::nullopt;
}

QuidPlayerRuntime::QuidPlayerRuntime(PlayerConfig config, const std::map<std::string, InterpPath>* paths)
    : config_(std::move(config)), paths_(paths) {
    config_.path = Fold(config_.path);
    config_.intro_path = Fold(config_.intro_path);
    position_ = config_.location;
    if (paths_ && !config_.intro_path.empty()) {
        const auto intro = paths_->find(config_.intro_path);
        const auto main = paths_->find(config_.path);
        if (intro != paths_->end()) {
            intro_ = intro->second;
            if (main != paths_->end()) (void)SplicePaths(*intro_, main->second, 0);
        }
    }
}

const InterpPath* QuidPlayerRuntime::ActivePath() const {
    if (mode_ == PlayerMode::SeekerReturn) return return_path_ ? &*return_path_ : nullptr;
    if (!flying_) return nullptr;
    if (on_intro_) return intro_ ? &*intro_ : nullptr;
    if (!paths_) return nullptr;
    const auto found = paths_->find(config_.path);
    return found == paths_->end() ? nullptr : &found->second;
}

void QuidPlayerRuntime::FlyOnPath(bool intro, int start_position) {
    on_intro_ = intro && intro_.has_value();
    flying_ = true;
    mode_ = PlayerMode::OnPath;
    const InterpPath* path = ActivePath();
    if (!path) { flying_ = false; return; }
    cursor_ = CursorAtPosition(*path, start_position);
    const auto sample = Sample(*path, cursor_);
    position_ = sample.position;
    forward_ = sample.forward;
    speed_ = sample.speed;
}

void QuidPlayerRuntime::Begin() { FlyOnPath(intro_.has_value(), 0); }

void QuidPlayerRuntime::Trigger() { FlyOnPath(intro_.has_value(), 0); }

void QuidPlayerRuntime::PickIdleAnimation(Random& random) {
    const auto old = animation_;
    switch (config_.role) {
        case PlayerRole::Fly:
            animation_ = random.FRand() < .4F ? "Fly" : random.FRand() < .8F ? "Look" : "Hover";
            break;
        case PlayerRole::Goalie:
            animation_ = random.FRand() < .3F ? "Fly" : random.FRand() < .6F ? "Look" : "Starfish";
            break;
        case PlayerRole::Beater:
            animation_ = "Fly";
            break;
        case PlayerRole::Chaser:
            if (chaser_step_ == 1) { animation_ = "Hold_right"; chaser_step_ = 2; chaser_hold_ = 3; }
            else if (chaser_step_ == 2) { animation_ = "throw_right"; chaser_step_ = 0; }
            else if (random.FRand() < .9F) animation_ = "Fly";
            else if (random.FRand() < .92F) { animation_ = "Catch_right"; chaser_step_ = 1; }
            else animation_ = "Look";
            break;
        case PlayerRole::Seeker:
            if (random.FRand() < .3F) animation_ = "Fly";
            else if (random.FRand() < .6F) animation_ = "Look";
            break;
    }
    animation_changed_ = animation_ != old;
}

void QuidPlayerRuntime::Tick(float delta_seconds, const Vec3& snitch, bool snitch_hidden,
                             float animation_seconds_left, Random& random) {
    animation_changed_ = false;
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0) return;
    if (chaser_hold_ > 0) chaser_hold_ -= delta_seconds;
    if (animation_seconds_left <= 0 && chaser_hold_ <= 0) PickIdleAnimation(random);

    const bool seeker = config_.role == PlayerRole::Seeker;
    if (seeker && mode_ == PlayerMode::OnPath && look_for_target_ && !snitch_hidden && !on_intro_ && flying_) {
        mode_ = PlayerMode::SeekerPursue;
    }
    if (mode_ == PlayerMode::SeekerPursue) {
        if (!look_for_target_ || snitch_hidden) {
            mode_ = PlayerMode::SeekerReturn;
            const InterpPath* main = nullptr;
            if (paths_) {
                const auto found = paths_->find(config_.path);
                if (found != paths_->end()) main = &found->second;
            }
            return_path_ = main ? MakeReturnPath(*main, position_, forward_, speed_, &return_position_) : std::nullopt;
            if (!return_path_) { FlyOnPath(false, 0); return; }
            cursor_ = {};
        } else {
            const Vec3 to = Sub(snitch, position_);
            const float d = Length(to);
            speed_ = d < 200 ? 250.0F : d < 300 ? 350.0F : 700.0F;
            TurnToward(forward_, to, delta_seconds, kPawnPitchRateUnits, kPawnYawRateUnits);
            position_ = Add(position_, Scale(forward_, speed_ * delta_seconds));
            return;
        }
    }
    const InterpPath* path = ActivePath();
    if (!path) return;
    const bool ended = Advance(*path, cursor_, delta_seconds);
    const auto sample = Sample(*path, cursor_);
    position_ = sample.position;
    forward_ = sample.forward;
    speed_ = sample.speed;
    if (!ended) return;
    if (mode_ == PlayerMode::SeekerReturn) {
        return_path_.reset();
        FlyOnPath(false, return_position_);
    } else if (on_intro_) {
        FlyOnPath(false, 0); // intro end was spliced onto main Position 0
    } else {
        FlyOnPath(false, 0);
    }
}

} // namespace hpvr::quest::quidditch
