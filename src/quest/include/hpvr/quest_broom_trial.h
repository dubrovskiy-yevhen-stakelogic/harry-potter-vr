#pragma once
// The sound and hint side of Tut2.BroomPracticeReferee.GameTrial: Madam Hooch's
// comments (BroomHooch.SayComment), the boost/brake popups and the baseHUD.DrawCountdown ticks.
// Portable: the scene feeds one sample per tick and plays what comes back.
#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <vector>

namespace hpvr::quest::broom {

// BroomHooch.HoochComment, HC_None first; Comments[] defaults (name, bRepeatable).
enum class Comment { none, smaller_hoops, height, challenge, moving_hoops, keep_eye_on_hoop, well_done,
    natural_talent, bonus_points, gently, watch_yourself };
struct CommentSpec { std::string_view line; bool repeatable; };
inline constexpr std::array<CommentSpec, 11> kHoochComments{{{"", false},
    {"HOOCH_010", false}, {"HOOCH_011", false}, {"HOOCH_013", false}, {"HOOCH_012", false},
    {"HOOCH_004", true}, {"HOOCH_005", true}, {"HOOCH_006", true}, {"HOOCH_007", true}, {"HOOCH_008", true},
    {"HOOCH_009", true}}};
inline constexpr float kCommentSpacing = 8, kCommentRepeat = 60, kReversalPeriod = 2.5F;
inline constexpr float kFirstHintSeconds = 5, kSecondHintSeconds = 7, kHintShownSeconds = 5;

struct TrialInput {
    float remaining = 0;          // countdown seconds
    std::size_t stage = 0;        // 0-based
    std::size_t stage_hoops = 0;  // hoops in this stage
    std::size_t next_hoop = 1;    // NextHoopToHit, 1-based
    bool hoop_hit = false;        // the right hoop was flown through in this tick
    float in_line = 1;            // flight direction . hoop direction at that hoop
    float speed_ratio = 0;        // speed / AirSpeedNormal
    int steering = 0;             // sign of the turn/height input: a flip is a "reversal"
    bool wall_hit = false;        // first contact of a BSP hit
    bool boosting = false, braking = false;
    float random = 1;             // FRand
};
struct TrialCues {
    std::string_view comment;     // dialogue id, empty: nothing said
    std::string_view hint;        // pickup.int key of a popup to show for kHintShownSeconds
    unsigned timer_tick = 0;      // 1..6: menu_sfx.timer_N at volume .5
};

class TrialVoice {
public:
    // Hooch keeps bHasBeenSaid for the whole level; a new trial restarts the popups and clock.
    void BeginTrial() {
        next_hint_ = clock_ + kFirstHintSeconds; stage_ = 0; last_well_done_ = false; ever_boosted_ = ever_braked_ = false;
    }
    TrialCues Advance(const TrialInput& in, float seconds) {
        TrialCues out;
        if (!std::isfinite(seconds) || seconds <= 0) return out;
        clock_ += seconds;
        ever_boosted_ |= in.boosting; ever_braked_ |= in.braking;
        if (next_hint_ >= 0 && clock_ > next_hint_) {
            if (!ever_boosted_ && !boost_shown_) {
                out.hint = "ingame_help_18"; boost_shown_ = true; next_hint_ = clock_ + kSecondHintSeconds;
            } else {
                if (!ever_braked_ && !brake_shown_) { out.hint = "ingame_help_19"; brake_shown_ = true; }
                next_hint_ = -1;
            }
        }
        if (in.steering != 0) {
            if (steering_ != 0 && in.steering != steering_) reversals_.push_back(clock_);
            steering_ = in.steering;
        }
        std::erase_if(reversals_, [&](float at) { return clock_ - at > kReversalPeriod; });
        if (in.stage != stage_) {
            stage_ = in.stage; last_well_done_ = false;
            if (in.remaining > 3 && stage_ >= 1 && stage_ <= 4) out.comment = Say(static_cast<Comment>(stage_));
        } else if (in.hoop_hit) {
            bool well_done = false;
            if (OkayToComment(in)) {
                if (in.in_line > .98F && in.speed_ratio > 1) {
                    if (last_well_done_) out.comment = SaySpaced(Comment::well_done);
                    well_done = true;
                } else if (in.in_line <= 0) out.comment = SaySpaced(Comment::keep_eye_on_hoop);
                else if (float(reversals_.size()) / kReversalPeriod > 2) out.comment = SaySpaced(Comment::gently);
                else if (stage_ >= 3 && in.random < .1F) {
                    out.comment = SaySpaced(Comment::natural_talent);
                    if (out.comment.empty()) out.comment = SaySpaced(Comment::bonus_points);
                }
            }
            last_well_done_ = well_done;
        }
        if (in.wall_hit && out.comment.empty() && OkayToComment(in)) out.comment = SaySpaced(Comment::watch_yourself);
        if (std::abs(last_tick_ - in.remaining) > 1) {
            last_tick_ = in.remaining;
            constexpr std::array<float, 5> bands{30, 20, 15, 10, 5};
            out.timer_tick = 6;
            for (unsigned i = 0; i < bands.size(); ++i) if (in.remaining > bands[i]) { out.timer_tick = i + 1; break; }
        }
        return out;
    }

private:
    [[nodiscard]] bool OkayToComment(const TrialInput& in) const {
        return in.next_hoop > 3 && in.next_hoop < in.stage_hoops && clock_ > last_comment_ + kCommentSpacing && in.remaining > 3;
    }
    std::string_view Say(Comment comment) {
        const auto i = static_cast<std::size_t>(comment);
        if (said_[i] && !(kHoochComments[i].repeatable && clock_ > said_at_[i] + kCommentRepeat)) return {};
        said_[i] = true; said_at_[i] = clock_;
        return kHoochComments[i].line;
    }
    std::string_view SaySpaced(Comment comment) {
        const auto line = Say(comment);
        if (!line.empty()) last_comment_ = clock_;
        return line;
    }
    float clock_ = 0, next_hint_ = -1, last_tick_ = 0, last_comment_ = 0;
    std::size_t stage_ = 0;
    int steering_ = 0;
    bool last_well_done_ = false, ever_boosted_ = false, ever_braked_ = false, boost_shown_ = false, brake_shown_ = false;
    std::array<bool, 11> said_{};
    std::array<float, 11> said_at_{};
    std::vector<float> reversals_;
};

}  // namespace hpvr::quest::broom
