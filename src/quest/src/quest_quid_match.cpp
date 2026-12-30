#include "hpvr/quest_quid_match.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace hpvr::quest::quidditch {
namespace {

MatchEvent E(MatchEventKind kind, int value = 0, std::string name = {}) { return {kind, std::move(name), value, 0}; }

std::string ProgressSoundName(int index) {
    std::string digits = std::to_string(index);
    if (digits.size() < 2) digits = "0" + digits;
    return "Q_Through_Hoop" + digits;
}

} // namespace

Match::Match(const QuidMetadata& metadata, Commentator::DurationLookup dialogue_duration, MatchOptions options)
    : metadata_(&metadata), options_(options), random_(options.seed) {
    commentator_ = std::make_unique<Commentator>(metadata.comments, metadata.referee.opponent,
                                                 std::move(dialogue_duration), options.seed * 3U + 1U);
    referee_ = std::make_unique<Referee>(metadata.referee, commentator_.get(), options.seed * 5U + 2U);
    snitch_ = QuidPawn(metadata.snitch, &metadata.paths);
    for (const auto& config : metadata.bludgers) bludgers_.emplace_back(config, &metadata.paths);
    for (const auto& config : metadata.quaffles) quaffles_.emplace_back(config, &metadata.paths);
    for (std::size_t i = 0; i < metadata.players.size(); ++i) {
        players_.emplace_back(metadata.players[i], &metadata.paths);
        if (metadata.players[i].actor_reference == metadata.seeker_reference) seeker_index_ = i;
    }
    player_animation_left_.assign(players_.size(), 0);
    player_touch_.assign(players_.size(), {});
    harry_position_ = metadata.harry_location;
    broom_.yaw = metadata.harry_yaw;
    hoops_.resize(metadata.hoop_pool_size);
    last_health_ = static_cast<int>(health_.life);
}

void Match::Drain(std::vector<MatchEvent>& out) {
    for (auto& line : commentator_->TakeUtterances()) out.push_back(E(MatchEventKind::Dialogue, 0, line.dialogue));
}

std::vector<MatchEvent> Match::Begin() {
    std::vector<MatchEvent> out;
    time_ = std::isfinite(options_.initial_level_time) ? std::max(0.0, options_.initial_level_time) : 0.0;
    snitch_.Begin(random_);
    for (auto& pawn : bludgers_) pawn.Begin(random_);
    for (auto& pawn : quaffles_) pawn.Begin(random_);
    for (auto& player : players_) player.Begin();
    snitch_render_ = snitch_.position();
    Apply(referee_->Begin(time_), out);
    out.push_back(E(MatchEventKind::HudHealth, last_health_));
    return out;
}

std::vector<MatchEvent> Match::OnEvent(std::string_view tag) {
    std::vector<MatchEvent> out;
    const auto name = Fold(tag);
    if (name == "gamereferee") Apply(referee_->OnCutsceneTrigger(time_), out);
    else if (name == Fold(metadata_->snitch.name) || name == "snitch") snitch_.Trigger(random_);
    else if (name == "bludger") for (auto& pawn : bludgers_) pawn.Trigger(random_);
    else if (name == "quaffle") for (auto& pawn : quaffles_) pawn.Trigger(random_);
    Drain(out);
    return out;
}

void Match::StartHarryPath(const std::string& tag, bool victory) {
    const auto found = metadata_->paths.find(Fold(tag));
    if (found == metadata_->paths.end()) return;
    if (victory) {
        // BroomHarry.GetOnPath: transition from the current pose onto the lap.
        int position = 0;
        harry_path_ = MakeReturnPath(found->second, harry_position_, BroomForward(broom_),
                                     std::max(broom_.air_speed, 400.0F), &position);
        harry_path_after_ = found->first;
        harry_resume_position_ = position; // FlyOnPath(PathAfterCatch, iTransPoint)
        if (!harry_path_) { harry_path_ = found->second; harry_path_after_.clear(); }
    } else {
        harry_path_ = found->second;
        harry_path_after_.clear();
    }
    harry_cursor_ = {};
    const auto sample = Sample(*harry_path_, harry_cursor_);
    if (!victory) harry_position_ = sample.position;
}

void Match::FinishLiftOff() {
    // Retail time between the scene's two `Trigger GameReferee` lines (talk 14/15 + sleeps).
    for (; intro_seconds_ < kIntroLiftOffSeconds; intro_seconds_ += .1F) (void)Advance(*harry_path_, harry_cursor_, .1F);
    const auto sample = Sample(*harry_path_, harry_cursor_);
    harry_position_ = sample.position;
    broom_.yaw = YawOf(sample.forward);
    broom_.pitch = 0;
}

void Match::Apply(const std::vector<RefereeEvent>& events, std::vector<MatchEvent>& out) {
    for (const auto& event : events) {
        switch (event.kind) {
            case RefereeEventKind::TriggerEvent: out.push_back(E(MatchEventKind::TriggerEvent, 0, event.name)); break;
            case RefereeEventKind::TriggerAllPlayers: for (auto& player : players_) player.Trigger(); break;
            case RefereeEventKind::HarryFlyIntroPath:
                harry_mode_ = HarryMode::IntroPath;
                StartHarryPath("ipgharry_intro", false);
                intro_seconds_ = 0;
                break;
            case RefereeEventKind::BeginFreeFlight:
                // Skipping CutScene0 fires both referee triggers in one tick; finish
                // the lift-off first, or the match starts on the grass at Position 0.
                if (harry_mode_ == HarryMode::IntroPath && harry_path_) FinishLiftOff();
                harry_mode_ = HarryMode::FreeFlight;
                harry_path_.reset();
                BeginFreeFlight(broom_, metadata_->broom, 10);
                if (seeker_index_ < players_.size()) players_[seeker_index_].SetLookForTarget(true);
                break;
            case RefereeEventKind::BludgersSeekHarry: for (auto& pawn : bludgers_) pawn.SeekTarget(true); break;
            case RefereeEventKind::BludgersStop: for (auto& pawn : bludgers_) pawn.SeekTarget(false); break;
            case RefereeEventKind::HudProgress: out.push_back(E(MatchEventKind::HudProgress, event.value)); break;
            case RefereeEventKind::HudBarVisible: out.push_back(E(MatchEventKind::HudBar, event.value)); break;
            case RefereeEventKind::ProgressSound:
                out.push_back(E(MatchEventKind::Sound, 1, ProgressSoundName(event.value)));
                break;
            case RefereeEventKind::TrailStage: trail_stage_ = event.value; break;
            case RefereeEventKind::TrailVisible: trail_on_ = event.value != 0; break;
            case RefereeEventKind::EnterCatch:
                harry_mode_ = HarryMode::Pursue;
                catch_active_ = true;
                catch_offset_valid_ = false;
                ResetCatchBar(bar_);
                out.push_back(E(MatchEventKind::CatchPopup, 1, "catch_snitch_text_02"));
                break;
            case RefereeEventKind::ExitCatch:
                catch_active_ = false;
                out.push_back(E(MatchEventKind::CatchPopup, 0));
                if (harry_mode_ == HarryMode::Pursue) harry_mode_ = HarryMode::FreeFlight;
                break;
            case RefereeEventKind::CatchFailedTry: out.push_back(E(MatchEventKind::CatchTry, event.value)); break;
            case RefereeEventKind::SnitchCaught:
                snitch_caught_ = true;
                snitch_.Freeze(true);
                trail_on_ = false;
                for (auto& hoop : hoops_) { hoop.visible = false; hoop.disappearing = false; hoop.fade = 0; }
                trail_running_ = false;
                if (seeker_index_ < players_.size()) players_[seeker_index_].SetLookForTarget(false);
                harry_mode_ = HarryMode::Catching;
                catching_timer_ = 0;
                out.push_back(E(MatchEventKind::HarryAnimation, 0, "Catch"));
                out.push_back(E(MatchEventKind::Haptic, 4));
                out.push_back(E(MatchEventKind::Caught));
                break;
            case RefereeEventKind::HarryMissAnimation: out.push_back(E(MatchEventKind::HarryAnimation, 0, "Miss")); break;
            case RefereeEventKind::CrowdCheer:
                out.push_back(E(MatchEventKind::Sound, 0, "Q_Hurrah" + std::to_string(1 + random_.Rand(4))));
                break;
            case RefereeEventKind::BigCheer: out.push_back(E(MatchEventKind::Sound, 0, "big_cheerstream")); break;
            case RefereeEventKind::UnlockLeague: out.push_back(E(MatchEventKind::UnlockLeague)); break;
            case RefereeEventKind::FinishLeagueGame: {
                auto e = E(MatchEventKind::FinishLeagueGame, event.value);
                e.aux = event.aux;
                out.push_back(e);
                break;
            }
            case RefereeEventKind::RestartMatch: out.push_back(E(MatchEventKind::RestartMatch)); break;
        }
    }
}

Vec3 Match::PresentedOffset(const MatchInput& input) const {
    // The catch bar position maps to reach: inside the retail catch zone the
    // snitch hovers at arm's length in front of the player, otherwise it
    // darts farther away. Same odds as the 2D timing bar.
    const float t = std::clamp(bar_.target / 255.0F, 0.0F, 1.0F);
    const float distance = options_.present_near_uu + (options_.present_far_uu - options_.present_near_uu) * t;
    const Vec3 forward = Normalize(input.head_forward);
    const Vec3 side = Normalize(Vec3{-forward[1], forward[0], 0}, {0, 1, 0});
    const float wobble = std::sin(static_cast<float>(time_) * 5.0F) * 6.0F;
    return Add(Scale(forward, distance), Add(Scale(side, wobble), Vec3{0, 0, -8}));
}

void Match::TickHarry(const MatchInput& input, std::vector<MatchEvent>& out) {
    const float dt = input.delta_seconds;
    wall_cooldown_ = std::max(0.0F, wall_cooldown_ - dt);
    switch (harry_mode_) {
        case HarryMode::Parked:
        case HarryMode::Crashed:
            break;
        case HarryMode::IntroPath:
        case HarryMode::VictoryPath: {
            if (!harry_path_) break;
            intro_seconds_ += dt;
            const bool ended = Advance(*harry_path_, harry_cursor_, dt);
            const auto sample = Sample(*harry_path_, harry_cursor_);
            harry_position_ = sample.position;
            broom_.yaw = YawOf(sample.forward);
            broom_.pitch = PitchOf(sample.forward);
            broom_.air_speed = sample.speed;
            if (ended && !harry_path_after_.empty()) {
                const auto found = metadata_->paths.find(harry_path_after_);
                harry_path_after_.clear();
                if (found != metadata_->paths.end()) {
                    harry_path_ = found->second;
                    harry_cursor_ = CursorAtPosition(*harry_path_, harry_resume_position_);
                }
            }
            break;
        }
        case HarryMode::FreeFlight: {
            const bool by_look = input.steer_by_look || !options_.steer_with_controller;
            BroomInput controls = ControlsFromAim(broom_, SteerDirection(by_look ? input.head_forward : input.aim_forward,
                                                      by_look, input.climb_stick, options_.climb_stick_degrees),
                                                  options_.steer_full_deflection_degrees);
            controls.boost = input.boost;
            controls.brake = input.brake;
            harry_position_ = Add(harry_position_, AdvanceBroom(broom_, controls, metadata_->broom, dt));
            Vec3 normal{};
            const bool blocked = ResolveBlockers(harry_position_, options_.harry_radius_uu, metadata_->blockers, &normal);
            const bool contact = blocked || input.wall_contact;
            // see MatchOptions::bump_repeat_travel_uu
            const bool fresh_contact = contact && (!wall_touching_ ||
                Length(Sub(harry_position_, last_bump_position_)) > options_.bump_repeat_travel_uu);
            wall_touching_ = contact || (wall_touching_ && input.wall_hold);
            if (input.wall_contact && !blocked) normal = input.wall_normal;
            // VR: retail scales damage by total speed but also yaws Harry off
            // the wall; without that camera yank a scrape would hit every
            // cooldown, so only the speed into the wall counts by default.
            const float impact = options_.glancing_wall_hits_free
                ? std::max(0.0F, -Dot(broom_.velocity, normal)) : broom_.air_speed;
            if (fresh_contact && wall_cooldown_ <= 0 && impact > options_.minimum_bump_speed_uu) {
                wall_cooldown_ = options_.wall_hit_cooldown_seconds;
                last_bump_position_ = harry_position_;
                const int damage = WallHitDamage(impact, normal, metadata_->broom);
                if (normal[2] >= -.9999F) {
                    out.push_back(E(MatchEventKind::Sound, 0, "Q_Collision" + std::to_string(1 + random_.Rand(3))));
                    out.push_back(E(MatchEventKind::Haptic, 2));
                    out.push_back(E(MatchEventKind::HarryAnimation, 0, "Bump"));
                }
                if (damage > 0 && health_.TakeDamage(static_cast<float>(damage), true)) {
                    harry_mode_ = HarryMode::Dying;
                    dying_timer_ = 0;
                    out.push_back(E(MatchEventKind::HarryAnimation, 0, "Fall"));
                }
            }
            break;
        }
        case HarryMode::Pursue:
            harry_position_ = Add(harry_position_, AdvancePursue(broom_, harry_position_, snitch_.position(),
                                                                 snitch_.speed(), metadata_->broom, dt));
            break;
        case HarryMode::Catching:
            catching_timer_ += dt;
            harry_position_ = Add(harry_position_, Scale(broom_.velocity, std::min(dt, .05F)));
            if (catching_timer_ >= .4F) {
                harry_mode_ = HarryMode::VictoryPath;
                harry_on_victory_ = true;
                StartHarryPath("ipharry_win", true);
            }
            break;
        case HarryMode::Dying:
            dying_timer_ += dt;
            if (options_.vr_dying_seconds <= 0) {
                broom_.velocity[2] -= 950.0F * dt; // fall (retail PHYS_Falling)
                harry_position_ = Add(harry_position_, Scale(broom_.velocity, dt));
            }
            if ((options_.vr_dying_seconds > 0 && dying_timer_ >= options_.vr_dying_seconds) ||
                (options_.vr_dying_seconds <= 0 && input.ground_contact) || dying_timer_ >= 10.0F) {
                harry_mode_ = HarryMode::Crashed;
                out.push_back(E(MatchEventKind::Sound, 0, "Q_Harry_Crash"));
                Apply(referee_->OnPlayersDeath(time_), out);
            }
            break;
    }
}

// BroomHoopTrail.TrailOn as driven by Snitch (HoopTrailLen=2,
// InitialHoopTrailEnd=0): each emission moves the trail end up to the newest
// laid hoop, so only that hoop is shown while older ones glow out (0.7 s).
void Match::StartTrail() {
    next_hoop_ = 0;
    valid_hoops_ = 0;
    const auto n = hoops_.size();
    const auto setback = static_cast<std::size_t>(std::max(0, metadata_->hoop_initial_trail_end)) % n;
    trail_end_ = (n - setback) % n;
    for (auto& hoop : hoops_) hoop.laid = false;
    SetTrailEnd(trail_end_);
    trail_running_ = true;
}

void Match::SetTrailEnd(std::size_t trail_end) {
    const auto n = hoops_.size();
    const auto len = static_cast<std::size_t>(std::clamp(metadata_->hoop_trail_length, 0, static_cast<int>(n)));
    // Hoops outside the trail window disappear.
    std::size_t i = trail_end;
    for (std::size_t todo = n - len; todo > 0; --todo) {
        i = (i + n - 1) % n;
        auto& hoop = hoops_[i];
        if (hoop.visible && !hoop.disappearing) {
            hoop.disappearing = true;
            hoop.fade = metadata_->hoop_fade_seconds;
        }
    }
    // Laid hoops inside the window (up to the emitter head) become visible.
    i = trail_end;
    for (std::size_t todo = len; todo > 0 && i != next_hoop_; --todo) {
        auto& hoop = hoops_[i];
        if (hoop.laid && (!hoop.visible || hoop.disappearing)) {
            hoop.stage = trail_stage_;
            hoop.visible = true;
            hoop.disappearing = false;
            hoop.fade = 0;
        }
        i = (i + 1) % n;
    }
}

void Match::TickTrail(float dt) {
    for (auto& hoop : hoops_) {
        if (!hoop.visible) continue;
        hoop.age += dt;
        if (hoop.disappearing) {
            hoop.fade -= dt;
            if (hoop.fade <= 0) { hoop.visible = false; hoop.disappearing = false; hoop.fade = 0; }
        }
    }
    if (hoops_.empty()) return;
    const bool emitting = trail_on_ && !snitch_.hidden() && !snitch_caught_;
    if (!emitting) {
        // Snitch hide -> TrailOff: every hoop goes HoopInvisible at once.
        if (trail_running_ && (!trail_on_ || snitch_.hidden()))
            for (auto& hoop : hoops_) { hoop.visible = false; hoop.disappearing = false; hoop.fade = 0; }
        if (!trail_on_ || snitch_.hidden()) trail_running_ = false;
        hoop_timer_ = 0;
        return;
    }
    if (!trail_running_) StartTrail();
    hoop_timer_ += dt;
    if (hoop_timer_ < metadata_->hoop_spacing_seconds) return;
    hoop_timer_ = 0;
    const auto n = hoops_.size();
    // TrailOn.Timer: lay a hidden hoop at the emitter.
    auto& hoop = hoops_[next_hoop_];
    hoop = {snitch_.position(), snitch_.forward(), trail_stage_, false, 0, false, 0, true};
    ++valid_hoops_;
    next_hoop_ = (next_hoop_ + 1) % n;
    const auto newest = (next_hoop_ + n - 1) % n;
    const auto setback = (newest + n - trail_end_) % n;
    const auto initial = static_cast<std::size_t>(std::max(0, metadata_->hoop_initial_trail_end));
    if (setback > initial) {
        trail_end_ = (newest + n - initial % n) % n;
        SetTrailEnd(trail_end_);
    } else if (setback < static_cast<std::size_t>(std::max(0, metadata_->hoop_trail_length))) {
        SetTrailEnd(trail_end_);
    }
}

std::vector<MatchEvent> Match::Tick(const MatchInput& input) {
    std::vector<MatchEvent> out;
    const float dt = input.delta_seconds;
    if (!std::isfinite(dt) || dt <= 0) return out;
    time_ += dt;

    TickHarry(input, out);
    const bool free_flight = harry_mode_ == HarryMode::FreeFlight;

    // Pawns.
    PawnTargetView harry;
    harry.valid = true;
    harry.position = harry_position_;
    harry.velocity = broom_.velocity;
    harry.radius = options_.harry_radius_uu;
    harry.accepts_damage = free_flight;
    (void)snitch_.Tick(dt, time_, {}, random_);
    for (auto& pawn : bludgers_) {
        // aux of a value-2 Sound = the bludger that plays it (retail PlaySound on self).
        const int bludger_index = static_cast<int>(&pawn - bludgers_.data());
        const Vec3 to = Normalize(Sub(pawn.position(), input.head_position));
        harry.can_see_pawn = Dot(to, Normalize(input.head_forward)) >= input.view_cos;
        const auto events = pawn.Tick(dt, time_, harry, random_);
        if (events.started_pursuit) {
            (void)commentator_->Say(Comment::BludgerPursuit, Team::Gryffindor, true, time_);
            out.push_back(E(MatchEventKind::Sound, 2, "bludger_loop"));
            out.back().aux = bludger_index;
            out.push_back(E(MatchEventKind::Haptic, 1));
        }
        if (events.missed) (void)commentator_->Say(Comment::BludgerMiss, Team::Gryffindor, true, time_);
        if (events.hit_target) (void)commentator_->Say(Comment::BludgerHit, Team::Gryffindor, true, time_);
        if (events.damage > 0) {
            out.push_back(E(MatchEventKind::Sound, 2, "Q_Bludger_Hit" + std::to_string(1 + random_.Rand(2))));
            out.back().aux = bludger_index;
            out.push_back(E(MatchEventKind::Haptic, 3));
            if (health_.TakeDamage(events.damage, free_flight)) {
                harry_mode_ = HarryMode::Dying;
                dying_timer_ = 0;
                out.push_back(E(MatchEventKind::HarryAnimation, 0, "Fall"));
            }
        }
    }
    for (auto& pawn : quaffles_) (void)pawn.Tick(dt, time_, {}, random_);
    if (harry_mode_ == HarryMode::Dying && referee_->state() == RefereeState::Play && health_.dying)
        Apply(referee_->OnPlayerDying(time_), out);

    // Players.
    for (std::size_t i = 0; i < players_.size(); ++i) {
        player_animation_left_[i] -= dt;
        players_[i].Tick(dt, snitch_.position(), snitch_.hidden(), player_animation_left_[i], random_);
        if (player_animation_left_[i] <= 0) player_animation_left_[i] = 1.0F + random_.FRand();
        if (players_[i].animation_changed())
            out.push_back(E(MatchEventKind::PlayerAnimation, static_cast<int>(i), players_[i].animation()));
        // QuidPlayer.Touch: the cylinders (22/22 and Harry's 15/42) start to touch. The
        // player stumbles and hurts Harry with its Damage; bHit blocks the next one until AnimEnd.
        auto& touch = player_touch_[i];
        touch.hit_left -= dt;
        const Vec3 gap = Sub(players_[i].position(), harry_position_);
        const bool touching = std::hypot(gap[0], gap[1]) < 22 + 15 && std::abs(gap[2]) < 22 + 42;
        if (free_flight && touching && !std::exchange(touch.touching, touching) && touch.hit_left <= 0) {
            players_[i].Stumble(random_.FRand() < .8F ? "Hit_Small" : "Hit_Big");
            touch.hit_left = player_animation_left_[i] = 1;
            out.push_back(E(MatchEventKind::PlayerAnimation, static_cast<int>(i), players_[i].animation()));
            out.push_back(E(MatchEventKind::Sound, 3, "Q_Collision" + std::to_string(1 + random_.Rand(3))));
            out.back().aux = static_cast<int>(i);
            out.push_back(E(MatchEventKind::Haptic, 3));
            if (health_.TakeDamage(players_[i].config().damage, true)) {
                harry_mode_ = HarryMode::Dying;
                dying_timer_ = 0;
                out.push_back(E(MatchEventKind::HarryAnimation, 0, "Fall"));
            }
        }
        touch.touching = touching;
    }

    // Catch phase.
    if (catch_active_) {
        AdvanceCatchBar(bar_, random_, dt);
        // Eased from the head, not in the world: the broom flies at 350 uu/s here and would leave it metres behind.
        if (!std::exchange(catch_offset_valid_, true)) catch_offset_ = Sub(snitch_render_, input.head_position);
        catch_offset_ = Lerp(catch_offset_, PresentedOffset(input), std::min(1.0F, dt * 4.0F));
        snitch_render_ = Add(input.head_position, catch_offset_);
        if (input.grab_pressed) {
            // Either one is enough: the hand at the snitch, or the retail bar in its zone.
            const bool reach = options_.hand_grab && input.palm_valid &&
                HandGrabSucceeds(input.palm_position, snitch_render_, options_.hand_reach_uu);
            const bool success = reach || GrabCatchBar(bar_);
            Apply(referee_->OnGrab(success, time_), out);
        }
    } else if (snitch_caught_) {
        snitch_render_ = input.palm_valid ? input.palm_position : Add(harry_position_, kCaughtSnitchPrePivot);
    } else {
        snitch_render_ = snitch_.position();
    }

    // Referee.
    RefereeInputs referee_input;
    referee_input.harry_position = harry_position_;
    referee_input.harry_forward = BroomForward(broom_);
    referee_input.snitch_position = snitch_.position();
    referee_input.snitch_hidden = snitch_.hidden();
    if (seeker_index_ < players_.size()) {
        referee_input.seeker_valid = true;
        referee_input.seeker_position = players_[seeker_index_].position();
    }
    referee_input.harry_on_victory_path = harry_on_victory_;
    Apply(referee_->Tick(dt, time_, referee_input), out);

    TickTrail(dt);

    const int life = static_cast<int>(std::lround(health_.life));
    if (life != last_health_) { last_health_ = life; out.push_back(E(MatchEventKind::HudHealth, life)); }
    Drain(out);
    return out;
}

} // namespace hpvr::quest::quidditch
