#include "hpvr/quest_quid_referee.h"

namespace hpvr::quest::quidditch {
namespace {

RefereeEvent Event(RefereeEventKind kind, int value = 0) { return {kind, value, 0, Team::Gryffindor, {}}; }
RefereeEvent Named(std::string name) { return {RefereeEventKind::TriggerEvent, 0, 0, Team::Gryffindor, std::move(name)}; }

constexpr int kStepDone = 99;

} // namespace

Referee::Referee(RefereeConfig config, CommentSink* commentator, std::uint32_t seed)
    : config_(config), commentator_(config.needs_commentator ? commentator : nullptr), random_(seed) {}

float Referee::Proximity(const RefereeConfig& config, float progress, const Vec3& harry, const Vec3& harry_forward,
                         const Vec3& snitch) {
    const float offset = (1.0F - progress / 100.0F) * config.tracking_offset;
    const Vec3 test = Sub(snitch, Scale(Normalize(harry_forward), offset));
    return Distance(harry, test);
}

float Referee::ProgressRate(const RefereeConfig& config, float progress, float proximity, bool snitch_hidden) {
    const float compression = config.neutral_radius_at0 > 0
        ? 1.0F - (progress / 100.0F) * ((config.neutral_radius_at0 - config.neutral_radius_at100) / config.neutral_radius_at0)
        : 1.0F;
    const float gain_radius = compression * config.gain_radius_at0;
    const float neutral_radius = compression * config.neutral_radius_at0;
    const float loss_radius = compression * config.loss_radius_at0;
    if (snitch_hidden || proximity >= loss_radius) return -config.loss_rate;
    if (proximity <= gain_radius) return config.gain_rate;
    if (proximity > neutral_radius)
        return -config.loss_rate * (proximity - neutral_radius) / (loss_radius - neutral_radius);
    return config.gain_rate * (proximity - neutral_radius) / (gain_radius - neutral_radius);
}

bool Referee::Say(Comment comment, Team team, bool no_gap, double now) {
    // "Commentator == None || SayComment(...)": without a commentator the
    // state flags advance as if the line was said.
    return !commentator_ || commentator_->Say(comment, team, no_gap, now);
}

std::vector<RefereeEvent> Referee::Begin(double now) {
    std::vector<RefereeEvent> out;
    out.push_back(Event(RefereeEventKind::BigCheer));
    state_ = RefereeState::Intro;
    out.push_back(Named("Intro"));
    if (league_mode()) {
        state_ = RefereeState::Intro3;
        out.push_back(Event(RefereeEventKind::TriggerAllPlayers));
        out.push_back(Event(RefereeEventKind::HarryFlyIntroPath));
    }
    next_cheer_ = now;
    return out;
}

std::vector<RefereeEvent> Referee::OnCutsceneTrigger(double now) {
    std::vector<RefereeEvent> out;
    switch (state_) {
        case RefereeState::Intro:
            out.push_back(Event(RefereeEventKind::TriggerAllPlayers));
            state_ = RefereeState::Intro2;
            break;
        case RefereeState::Intro2:
            out.push_back(Event(RefereeEventKind::HarryFlyIntroPath));
            state_ = RefereeState::Intro3;
            break;
        case RefereeState::Intro3:
            out.push_back(Event(RefereeEventKind::BeginFreeFlight));
            next_cheer_ = now;
            progress_ = 0;
            hud_percent_ = 0;
            EnterPlay(out);
            break;
        default:
            break; // later cutscene triggers are ignored by the match states
    }
    return out;
}

void Referee::EnterPlay(std::vector<RefereeEvent>& out) {
    state_ = RefereeState::Play;
    out.push_back(Event(RefereeEventKind::BludgersSeekHarry));
    hud_percent_ = static_cast<int>(progress_);
    out.push_back(Event(RefereeEventKind::HudProgress, hud_percent_));
    out.push_back(Event(RefereeEventKind::HudBarVisible, 1));
}

void Referee::EnterCatch(std::vector<RefereeEvent>& out, double now) {
    out.push_back(Event(RefereeEventKind::HudBarVisible, 0)); // GamePlay.EndState
    state_ = RefereeState::Catch;
    tries_left_ = config_.catch_tries;
    catch_deadline_ = now + config_.catch_watchdog_seconds;
    out.push_back(Event(RefereeEventKind::BludgersStop));
    out.push_back(Event(RefereeEventKind::EnterCatch));
}

void Referee::LeaveCatch(std::vector<RefereeEvent>& out) {
    // GameCatch.EndState runs on every exit (also on success, where it is moot).
    progress_ = config_.catch_reset_percent;
    out.push_back(Event(RefereeEventKind::ExitCatch));
}

void Referee::ComputeScore(bool won) {
    gryffindor_score_ = random_.Rand(14) * 10;
    opponent_score_ = random_.Rand(14) * 10;
    if (won) gryffindor_score_ += 150;
    else opponent_score_ += 150;
}

void Referee::ScheduleStep(double now, bool no_gap) {
    const float wait = commentator_ ? commentator_->TimeLeftUntilSafe(no_gap, now) : 0.0F;
    step_time_ = now + std::max(0.0F, wait);
}

void Referee::EnterWon(std::vector<RefereeEvent>& out, double now) {
    state_ = RefereeState::Won;
    ComputeScore(true);
    out.push_back(Event(RefereeEventKind::BigCheer));
    out.push_back(Named("FanfareMusicEnd"));
    step_ = 0;
    if (commentator_) ScheduleStep(now, true);
    else step_time_ = now + 12.0;
}

void Referee::Cheer(std::vector<RefereeEvent>& out, double now, bool comment) {
    if (now <= next_cheer_) return;
    const Team team = random_.Rand(2) == 0 ? Team::Gryffindor : Team::Opponent;
    const bool chain = config_.crowd_counts[static_cast<std::size_t>(team)] > 0 ||
        (config_.cheer_neutral_crowds && config_.crowd_counts[2] > 0);
    if (chain) { auto e = Event(RefereeEventKind::CrowdCheer); e.team = team; out.push_back(e); }
    next_cheer_ = now + 8.0 + 3.0 * static_cast<double>(random_.FRand());
    if (!comment || !commentator_) return;
    switch (random_.Rand(4)) {
        case 0: (void)commentator_->Say(Comment::HasQuaffle, team, false, now); break;
        case 1:
            if (commentator_->HasBeenSaid(Comment::HasQuaffle)) (void)commentator_->Say(Comment::Scores, team, false, now);
            break;
        case 2: (void)commentator_->Say(Comment::KeeperDives, Team::Gryffindor, false, now); break;
        default: (void)commentator_->Say(Comment::Block, Team::Gryffindor, false, now); break;
    }
}

void Referee::TickPlay(float dt, double now, const RefereeInputs& in, std::vector<RefereeEvent>& out) {
    bool to_catch = false;
    if (config_.mechanic != PlayMechanic::Hoops) {
        float proximity = Proximity(config_, progress_, in.harry_position, in.harry_forward, in.snitch_position);
        progress_ = std::clamp(progress_ + ProgressRate(config_, progress_, proximity, in.snitch_hidden) * dt, 0.0F, 100.0F);
        const int last = hud_percent_;
        hud_percent_ = static_cast<int>(progress_);
        if (hud_percent_ != last) out.push_back(Event(RefereeEventKind::HudProgress, hud_percent_));
        // Tier = percent / (100/15), computed in integers so 100 % is tier 15.
        constexpr int kTiers = static_cast<int>(kProgressSoundCount);
        const int tier = hud_percent_ * kTiers / 100;
        if (tier > last * kTiers / 100 && tier >= 1)
            out.push_back(Event(RefereeEventKind::ProgressSound, std::min(tier, kTiers)));
        if (config_.mechanic == PlayMechanic::ProximityWithHoops) {
            const int stage = static_cast<int>(5.0F * progress_ / 105.0F) + 1;
            if (stage != trail_stage_) { trail_stage_ = stage; out.push_back(Event(RefereeEventKind::TrailStage, stage)); }
            const bool visible = proximity >= config_.trail_hide_distance;
            if (visible != trail_visible_) { trail_visible_ = visible; out.push_back(Event(RefereeEventKind::TrailVisible, visible)); }
        }
        if (progress_ >= 100.0F) to_catch = true;

        // Commentary on Harry's pursuit.
        if (!harry_joined_) {
            if (!in.snitch_hidden && proximity < config_.neutral_radius_at0 &&
                Say(Comment::HereComesSeeker, Team::Gryffindor, false, now))
                harry_joined_ = true;
        } else if (in.snitch_hidden || proximity > config_.loss_radius_at0) {
            if (harry_reaching_) {
                if (Say(Comment::MissedSnitch, Team::Gryffindor, true, now)) { harry_reaching_ = false; harry_joined_ = false; }
            } else if (Say(Comment::DontGiveUp, Team::Gryffindor, false, now)) {
                harry_joined_ = false;
            }
        } else if (proximity < config_.neutral_radius_at0) {
            proximity = Distance(in.harry_position, in.snitch_position);
            const bool in_front = Dot(Sub(in.snitch_position, in.harry_position), in.harry_forward) > 0;
            if (!harry_reaching_) {
                if (proximity < 75.0F || progress_ > 95.0F) {
                    if (commentator_) (void)commentator_->Say(Comment::ReachingForSnitch, Team::Gryffindor, true, now);
                    harry_reaching_ = true;
                }
            } else if (!in_front && proximity > 90.0F && progress_ < 92.0F) {
                out.push_back(Event(RefereeEventKind::HarryMissAnimation));
                if (Say(Comment::MissedSnitch, Team::Gryffindor, true, now)) harry_reaching_ = false;
            }
            if (commentator_ && progress_ < 95.0F)
                (void)commentator_->Say(random_.Rand(2) == 0 ? Comment::ClosingOnSnitch : Comment::ClosingOnSnitch2,
                                        Team::Gryffindor, false, now);
        }
    }

    // Crowd cheer and filler lines when Harry is away from the snitch.
    const bool far = Distance(in.harry_position, in.snitch_position) > config_.neutral_radius_at0;
    Cheer(out, now, far);

    if (in.snitch_hidden) snitch_visible_ = false;
    else if (!snitch_visible_ && Say(Comment::TheresTheSnitch, Team::Gryffindor, false, now)) snitch_visible_ = true;

    if (in.snitch_hidden || !in.seeker_valid) seeker_joined_ = false;
    else {
        const float seeker = Distance(in.seeker_position, in.snitch_position);
        if (!seeker_joined_) {
            if (seeker < 500 && Say(Comment::HereComesSeeker, Team::Opponent, false, now)) seeker_joined_ = true;
        } else if (seeker > 1200) {
            seeker_joined_ = false;
        }
    }
    if (to_catch) EnterCatch(out, now);
}

void Referee::TickSequence(double now, const RefereeInputs& in, std::vector<RefereeEvent>& out) {
    if (step_ == kStepDone || now < step_time_) return;
    const bool league = league_mode();
    if (state_ == RefereeState::Won) {
        if (!commentator_ && step_ == 0) step_ = 4;
        switch (step_) {
            case 0: (void)commentator_->Say(Comment::Positive, Team::Gryffindor, true, now); step_ = 1; ScheduleStep(now, true); return;
            case 1: (void)commentator_->Say(Comment::CaughtSnitch, Team::Gryffindor, true, now); step_ = 2; ScheduleStep(now, true); return;
            case 2: {
                const Comment line = league ? Comment::WinsMatch
                    : config_.opponent == House::Slytherin ? Comment::WinsSlyth : Comment::WinsAgain;
                (void)commentator_->Say(line, Team::Gryffindor, true, now);
                step_ = 3; ScheduleStep(now, false); return;
            }
            case 3: (void)commentator_->Say(Comment::SigningOff, Team::Gryffindor, false, now); step_ = 4; ScheduleStep(now, true); return;
            case 4:
                if (league) {
                    auto e = Event(RefereeEventKind::FinishLeagueGame, gryffindor_score_);
                    e.aux = opponent_score_;
                    out.push_back(e);
                    step_ = kStepDone;
                } else {
                    out.push_back(Event(RefereeEventKind::UnlockLeague));
                    step_ = 5;
                }
                return;
            case 5:
                if (in.harry_on_victory_path) { out.push_back(Named("End")); step_ = kStepDone; }
                else step_time_ = now + 0.2;
                return;
            default: step_ = kStepDone; return;
        }
    }
    if (state_ == RefereeState::Losing) {
        if (step_ == 0 && commentator_) (void)commentator_->Say(Comment::Dying, Team::Gryffindor, true, now);
        step_ = kStepDone;
        return;
    }
    if (state_ == RefereeState::Lost) {
        if (step_ == 0 && commentator_) {
            (void)commentator_->Say(Comment::Dead, Team::Gryffindor, true, now);
            if (league) {
                step_ = 2;
            } else {
                step_ = 1;
            }
            ScheduleStep(now, true);
            return;
        }
        if (step_ == 2) {
            (void)commentator_->Say(Comment::WinsMatch, Team::Opponent, true, now);
            step_ = 3; ScheduleStep(now, false); return;
        }
        if (step_ == 3) {
            (void)commentator_->Say(Comment::SigningOff, Team::Gryffindor, false, now);
            step_ = 1; ScheduleStep(now, true); return;
        }
        if (league) {
            auto e = Event(RefereeEventKind::FinishLeagueGame, gryffindor_score_);
            e.aux = opponent_score_;
            out.push_back(e);
        } else {
            out.push_back(Event(RefereeEventKind::RestartMatch));
        }
        step_ = kStepDone;
    }
}

std::vector<RefereeEvent> Referee::Tick(float delta_seconds, double now, const RefereeInputs& inputs) {
    std::vector<RefereeEvent> out;
    if (!std::isfinite(delta_seconds) || delta_seconds < 0) return out;
    switch (state_) {
        case RefereeState::Play:
            TickPlay(delta_seconds, now, inputs, out);
            break;
        case RefereeState::Catch:
            if (commentator_)
                (void)commentator_->Say(random_.Rand(2) == 0 ? Comment::ClosingOnSnitch : Comment::ClosingOnSnitch2,
                                        Team::Gryffindor, false, now);
            Cheer(out, now, false);
            if (now >= catch_deadline_) {
                LeaveCatch(out);
                EnterPlay(out);
            }
            break;
        case RefereeState::Won:
        case RefereeState::Losing:
        case RefereeState::Lost:
            TickSequence(now, inputs, out);
            break;
        default:
            break;
    }
    return out;
}

std::vector<RefereeEvent> Referee::OnGrab(bool success, double now) {
    std::vector<RefereeEvent> out;
    if (state_ != RefereeState::Catch) return out;
    if (success) {
        out.push_back(Event(RefereeEventKind::SnitchCaught));
        LeaveCatch(out);
        EnterWon(out, now);
        return out;
    }
    --tries_left_;
    out.push_back(Event(RefereeEventKind::CatchFailedTry, tries_left_));
    if (tries_left_ <= 0) {
        LeaveCatch(out);
        EnterPlay(out);
    }
    return out;
}

std::vector<RefereeEvent> Referee::OnPlayerDying(double now) {
    std::vector<RefereeEvent> out;
    if (state_ != RefereeState::Play) return out;
    out.push_back(Event(RefereeEventKind::HudBarVisible, 0));
    state_ = RefereeState::Losing;
    out.push_back(Event(RefereeEventKind::BludgersStop));
    step_ = 0;
    ScheduleStep(now, true);
    return out;
}

std::vector<RefereeEvent> Referee::OnPlayersDeath(double now) {
    std::vector<RefereeEvent> out;
    if (state_ != RefereeState::Play && state_ != RefereeState::Losing) return out;
    if (state_ == RefereeState::Play) out.push_back(Event(RefereeEventKind::HudBarVisible, 0));
    state_ = RefereeState::Lost;
    ComputeScore(false);
    step_ = 0;
    if (commentator_) ScheduleStep(now, true);
    else step_time_ = now + 0.2;
    return out;
}

} // namespace hpvr::quest::quidditch
