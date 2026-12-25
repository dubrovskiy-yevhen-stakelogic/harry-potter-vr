#pragma once

// Which eye shows an authored cutscene shot.
//
// The default VR setting plays cutscenes from the player pawn's own eye. That
// works while the scene is staged around the pawn. Retail also stages scenes
// somewhere else (the Quidditch storybook, the Lev4_Sneak2 tower, the finale's
// chamber, camera beats that show a door opening two rooms away) and parks the
// pawn, which leaves the player looking at a wall. Such a shot is "staged
// away" and is shown from the authored camera instead.
//
// Comfort rules for an authored shot in the first-person setting: the horizon
// stays level, the heading is fixed at the cut (the head is never turned), and
// every change of eye is covered by a short dip to black. The authored dolly
// translation is kept. Retail pitches its cameras; a level eye would lose a
// subject far above or below, so the eye is raised or lowered instead ("lift")
// until the subject is within kLevelPitchRadians of the horizon.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <string_view>

namespace hpvr::quest::cutscene_view {

using Point = std::array<float, 3>;

// A subject this close is in front of the pawn, whatever a ray test says
// (furniture, a door leaf, the speaker's own body).
inline constexpr float kConversationMeters = 8.0F;
// Without a line of sight the subject is behind a wall. In sight, the pawn's
// eye still shows it up to here, or further when the pawn faces it.
inline constexpr float kSightMeters = 20.0F;
inline constexpr float kFacingSightMeters = 40.0F;
inline constexpr float kFacingRadians = std::numbers::pi_v<float> / 3;
// The focus may drift this far from the locked heading before a new cut.
inline constexpr float kReaimRadians = std::numbers::pi_v<float> * 40 / 180;
inline constexpr float kReaimHoldSeconds = 1.5F;
inline constexpr float kVeilSeconds = .25F;
// A change of eye stays black this long and is decided again before the black
// lifts: scripts place the camera, the subject and the pawn on separate ticks.
inline constexpr float kSettleSeconds = .25F;
inline constexpr float kSettleLimitSeconds = .6F;
// Closer than this the subject is the pawn himself (a mark under his feet).
inline constexpr float kSelfMeters = 1.0F;
// A shot of Harry himself while he stands with his nose to the set: his own eye
// shows a wall for the length of the shot (Lev4_Sneak's opening, 9 s).
inline constexpr float kBlankAheadMeters = 5.0F;
// Near subjects: the pawn may still be turning, so a change waits this long.
inline constexpr float kBehindSeconds = .6F;
inline constexpr float kBackInViewSeconds = 1.0F;
inline constexpr float kMinimumStaySeconds = 2.0F;
inline constexpr float kBackInViewRadians = std::numbers::pi_v<float> / 4;
// Level-horizon framing of a pitched retail camera.
inline constexpr float kPitchToleranceRadians = std::numbers::pi_v<float> * 13 / 180;
inline constexpr float kLevelPitchRadians = std::numbers::pi_v<float> * 7 / 180;
inline constexpr float kMaximumLiftMeters = 5.0F;
inline constexpr float kLiftReachMeters = 25.0F;  // a wide shot shows its subject anyway
inline constexpr float kLiftMetersPerSecond = .5F;
inline constexpr float kLiftCheckSeconds = .5F;
// A cast member whose axis is this close to the pawn's eye surrounds it.
inline constexpr float kInsideMeters = 0.4F;
// An actor or camera that moves further than this in one tick was teleported.
inline constexpr float kCutMeters = 1.0F;

[[nodiscard]] inline float Distance(const Point& a, const Point& b) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}
// Scene heading of an actor yaw is (sin, cos) on (x, z).
[[nodiscard]] inline float Heading(const Point& from, const Point& to) {
    return std::atan2(to[0] - from[0], to[2] - from[2]);
}
[[nodiscard]] inline float AngleBetween(float a, float b) {
    return std::abs(std::remainder(a - b, 2 * std::numbers::pi_v<float>));
}

struct Shot {
    Point pawn_eye{};
    float pawn_yaw = 0;
    bool pawn_present = false;
    bool pawn_moving = false;  // walking or flying an authored path now
    Point camera{};
    bool camera_ready = false;  // the camera track is captured and placed
    Point focus{};
    bool focus_known = false;
    bool focus_visible = false;  // from the pawn's eye
    bool blank_ahead = false;    // something solid close in front of the pawn's eye
    // Who the shot is about at conversation range: the actor speaking now, else
    // the camera's focus.
    Point subject{};
    bool subject_known = false;
    bool double_on_stage = false;  // another actor plays Harry and the pawn is parked
};

// Retail often plays Harry with a CutHarry (or CutPotionHarry) double while the
// pawn waits out of the shot. The Mirror of Erised's reflection is not him, and
// CutHarry actors named Ron or Herm are other people.
// Either name in any case: character draws keep the package's spelling.
[[nodiscard]] inline bool PlaysHarry(std::string_view class_name, std::string_view alias) {
    const auto fold = [](std::string_view text) {
        std::string out(text);
        for (char& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return out;
    };
    const auto dot = class_name.rfind('.');
    const auto cls = fold(dot == std::string_view::npos ? class_name : class_name.substr(dot + 1)), name = fold(alias);
    return cls.starts_with("cut") && cls.ends_with("harry") &&
           name.find("harry") != std::string::npos && name.find("mirror") == std::string::npos;
}

// True when the pawn's eye cannot show this shot.
[[nodiscard]] inline bool StagedAway(const Shot& s) {
    if (!s.camera_ready) return false;
    if (!s.pawn_present || s.double_on_stage) return true;
    if (!s.focus_known) return Distance(s.pawn_eye, s.camera) > kFacingSightMeters;
    const float distance = Distance(s.pawn_eye, s.focus);
    if (!std::isfinite(distance) || distance <= kConversationMeters) return false;
    if (distance > kFacingSightMeters) return true;
    if (s.pawn_moving) return false;  // the walk itself is the shot
    if (!s.focus_visible) return true;
    if (distance <= kSightMeters) return false;
    return AngleBetween(Heading(s.pawn_eye, s.focus), s.pawn_yaw) > kFacingRadians;
}

// The camera films Harry, and he looks at a wall.
[[nodiscard]] inline bool FilmsHarryAtAWall(const Shot& s) {
    if (!s.camera_ready || !s.pawn_present || !s.focus_known || !s.subject_known || s.pawn_moving || !s.blank_ahead) return false;
    const float camera = Distance(s.camera, s.focus);
    return Distance(s.pawn_eye, s.focus) <= kSelfMeters && Distance(s.pawn_eye, s.subject) <= kSelfMeters &&  // nobody else is speaking
           camera > .7F && camera <= kSightMeters;
}
// The subject stands next to the pawn but behind his back: his eye shows a wall.
[[nodiscard]] inline bool BehindPawn(const Shot& s) {
    if (!s.pawn_present || !s.subject_known || s.pawn_moving) return false;
    const float distance = Distance(s.pawn_eye, s.subject);
    return distance > kSelfMeters && distance <= kConversationMeters &&
           AngleBetween(Heading(s.pawn_eye, s.subject), s.pawn_yaw) > kFacingRadians;
}
// The subject stands next to the pawn and in front of him.
[[nodiscard]] inline bool BeforePawn(const Shot& s) {
    if (!s.pawn_present || s.double_on_stage || !s.subject_known || s.pawn_moving) return false;
    const float distance = Distance(s.pawn_eye, s.subject);
    return distance > kSelfMeters && distance <= kConversationMeters &&
           AngleBetween(Heading(s.pawn_eye, s.subject), s.pawn_yaw) < kBackInViewRadians;
}
// The authored camera looks at its focus; it helps only when that shows the subject.
[[nodiscard]] inline bool CameraShowsSubject(const Shot& s) {
    if (!s.focus_known || !s.subject_known) return false;
    const float distance = Distance(s.camera, s.subject);
    return distance > .7F && distance <= kSightMeters &&
           AngleBetween(Heading(s.camera, s.subject), Heading(s.camera, s.focus)) < kBackInViewRadians;
}
// Metres to raise (+) or lower (-) a level camera so that its focus is in view.
[[nodiscard]] inline float WantedLift(const Point& camera, const Point& focus) {
    const float flat = std::hypot(focus[0] - camera[0], focus[2] - camera[2]), rise = focus[1] - camera[1];
    if (!std::isfinite(flat) || !std::isfinite(rise) || flat < .4F || flat > kLiftReachMeters) return 0;  // straight up or down has no heading either
    if (std::abs(std::atan2(rise, flat)) <= kPitchToleranceRadians) return 0;
    const float keep = flat * std::tan(kLevelPitchRadians);
    return std::clamp(rise > 0 ? rise - keep : rise + keep, -kMaximumLiftMeters, kMaximumLiftMeters);
}
// The largest part of the wanted lift that stays in the camera's room and does
// not hide a focus the authored place shows. clear(a, b, slack): nothing solid
// between a and b, ignoring the last `slack` metres.
template <class Clear>
[[nodiscard]] float RoomForLift(const Shot& s, float wanted, Clear&& clear) {
    if (wanted == 0) return 0;
    const bool shown = clear(s.camera, s.focus, 1.0F);
    for (const float part : {1.0F, .75F, .5F, .25F}) {
        const Point eye{s.camera[0], s.camera[1] + wanted * part, s.camera[2]};
        const Point margin{eye[0], eye[1] + std::copysign(.35F, wanted), eye[2]};
        if (clear(s.camera, margin, 0.0F) && (!shown || clear(eye, s.focus, 1.0F))) return wanted * part;
    }
    return 0;
}

// Holds one decision from cut to cut.
class Director {
public:
    struct Decision {
        bool cut = false;       // a new shot was evaluated
        bool switched = false;  // the eye changed (cover it)
    };
    void Reset() { *this = Director{}; }
    // `cut`: the script changed the shot this tick (camera placed or captured,
    // new focus, pawn placed, scene started).
    template <class Clear>
    Decision Update(const Shot& given, bool cut, float seconds, Clear&& clear) {
        Decision out;
        const float step = std::isfinite(seconds) && seconds > 0 ? seconds : 0;
        since_cut_ += step; since_switch_ += step;
        bool settled = false;
        if (settle_ > 0) {
            settle_ -= step; covered_ += step; veil_ = 1;
            settled = settle_ <= 0;
        } else {
            veil_ = std::max(0.0F, veil_ - step / kVeilSeconds); covered_ = 0;
        }
        if (!given.camera_ready) {  // no authored eye: back to the pawn
            behind_ = before_ = lift_ = 0;
            if (authored_) { Switch(false); out.cut = out.switched = true; }
            return out;
        }
        Shot shot = given;
        const auto look = [&] {
            if (shot.pawn_present && shot.focus_known && Distance(shot.pawn_eye, shot.focus) <= kFacingSightMeters)
                shot.focus_visible = clear(shot.pawn_eye, shot.focus, 1.0F);
            if (shot.pawn_present && shot.focus_known && Distance(shot.pawn_eye, shot.focus) <= kSelfMeters)
                shot.blank_ahead = !clear(shot.pawn_eye, Point{shot.pawn_eye[0] + std::sin(shot.pawn_yaw) * kBlankAheadMeters, shot.pawn_eye[1],
                    shot.pawn_eye[2] + std::cos(shot.pawn_yaw) * kBlankAheadMeters}, 0.0F);
        };
        behind_ = !authored_ && BehindPawn(shot) && CameraShowsSubject(shot) ? behind_ + step : 0;
        before_ = authored_ && BeforePawn(shot) ? before_ + step : 0;
        if (cut || settled) {
            out.cut = true;
            look();
            // Inside one scene the authored eye stays until the pawn is really in
            // the shot again, so a tour of marks does not flip back and forth.
            const bool authored = StagedAway(shot) || FilmsHarryAtAWall(shot) ||
                (authored_ && BehindPawn(shot) && CameraShowsSubject(shot)) ||
                (authored_ && shot.focus_known && !shot.pawn_moving && Distance(shot.pawn_eye, shot.focus) > kConversationMeters) ||
                (authored_ && shot.focus_known && shot.pawn_moving &&  // his walk is the shot only when it leads there
                 AngleBetween(Heading(shot.pawn_eye, shot.focus), shot.pawn_yaw) > kFacingRadians);
            out.switched = authored != authored_;
            const bool placed = authored && (out.switched || Distance(shot.camera, camera_) > kCutMeters);
            if (out.switched) Switch(authored);
            if (authored) Aim(shot, clear);
            if (placed) veil_ = 1;
        } else if (since_switch_ >= kMinimumStaySeconds && behind_ >= kBehindSeconds) {
            Switch(true); Aim(shot, clear); out.cut = out.switched = true;
        } else if (since_switch_ >= kMinimumStaySeconds && before_ >= kBackInViewSeconds) {
            before_ = 0;
            if (clear(shot.pawn_eye, shot.subject, 1.0F)) { Switch(false); out.cut = out.switched = true; }
        } else if (authored_ && shot.focus_known && since_cut_ >= kReaimHoldSeconds &&
                   AngleBetween(Heading(shot.camera, shot.focus), heading_) > kReaimRadians &&
                   std::hypot(shot.focus[0] - shot.camera[0], shot.focus[2] - shot.camera[2]) > .5F) {
            Aim(shot, clear); veil_ = 1; out.cut = true;  // the subject left the view: a covered cut, no pan
        } else if (authored_ && shot.focus_known) {
            // The authored dolly changes the pitch: follow like a slow crane. A
            // dolly that itself comes down (Lev5_FlyKeys) uses the lift up as fast.
            const float wanted = WantedLift(shot.camera, shot.focus);
            if (wanted * lift_goal_ <= 0 || std::abs(wanted) < std::abs(lift_goal_)) lift_goal_ = wanted * lift_goal_ > 0 ? wanted : 0;
            if ((lift_check_ += step) >= kLiftCheckSeconds) {
                lift_check_ = 0;
                if (std::abs(wanted) > std::abs(lift_goal_) + .25F) lift_goal_ = RoomForLift(shot, wanted, clear);
                if (lift_ != 0 && !clear(shot.camera, Point{shot.camera[0], shot.camera[1] + lift_, shot.camera[2]}, 0.0F)) {
                    Aim(shot, clear); veil_ = 1; out.cut = true;  // the dolly carried the raised eye into the set
                }
            }
            const float pace = kLiftMetersPerSecond * step + std::abs(shot.camera[1] - camera_[1]);
            lift_ += std::clamp(lift_goal_ - lift_, -pace, pace);
        }
        camera_ = shot.camera;
        return out;
    }
    [[nodiscard]] bool authored() const { return authored_; }
    [[nodiscard]] float heading() const { return heading_; }
    [[nodiscard]] float veil() const { return veil_; }
    [[nodiscard]] float lift() const { return lift_; }

private:
    // Black at once, then decided again after kSettleSeconds; a script that keeps
    // changing its mind cannot hold the view black past kSettleLimitSeconds.
    void Switch(bool authored) {
        authored_ = authored; veil_ = 1; since_switch_ = behind_ = before_ = 0;
        settle_ = std::clamp(kSettleLimitSeconds - covered_, 0.0F, kSettleSeconds);
    }
    template <class Clear>
    void Aim(const Shot& shot, Clear&& clear) {
        since_cut_ = lift_check_ = 0;
        lift_ = lift_goal_ = shot.focus_known ? RoomForLift(shot, WantedLift(shot.camera, shot.focus), clear) : 0;
        if (shot.focus_known && std::hypot(shot.focus[0] - shot.camera[0], shot.focus[2] - shot.camera[2]) > .05F)
            heading_ = Heading(shot.camera, shot.focus);
    }
    bool authored_ = false;
    float heading_ = 0, veil_ = 0, since_cut_ = 0;
    float settle_ = 0, covered_ = 0, since_switch_ = kMinimumStaySeconds, behind_ = 0, before_ = 0;
    float lift_ = 0, lift_goal_ = 0, lift_check_ = 0;
    Point camera_{};
};

} // namespace hpvr::quest::cutscene_view
