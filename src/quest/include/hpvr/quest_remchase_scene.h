#pragma once

// Scene-facing helpers for the Remembrall chase: the Unreal <-> scene metre
// frame used by the Quest scene (y up, origin at PlayerStart, yaw-rotated), and
// the owned asset names each chase event maps to. No renderer dependency.

#include "hpvr/quest_remchase.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace hpvr::quest::remchase {

inline constexpr float kMetersPerUnrealUnit = .02F;

// Matches ActorLocalPosition() in the Android scene: package (y, z, -x) metres,
// minus the PlayerStart position, rotated by the PlayerStart yaw.
struct SceneFrame {
    std::array<float, 3> origin_m{};
    float yaw = 0;

    [[nodiscard]] std::array<float, 3> ToScene(const Point& uu) const {
        const std::array<float, 3> p{uu[1] * kMetersPerUnrealUnit - origin_m[0], uu[2] * kMetersPerUnrealUnit - origin_m[1],
                                     -uu[0] * kMetersPerUnrealUnit - origin_m[2]};
        const float c = std::cos(yaw), s = std::sin(yaw);
        return {c * p[0] + s * p[2], p[1], -s * p[0] + c * p[2]};
    }
    [[nodiscard]] std::array<float, 3> DirectionToScene(const Point& uu) const {
        const std::array<float, 3> p{uu[1], uu[2], -uu[0]};
        const float c = std::cos(yaw), s = std::sin(yaw);
        return {c * p[0] + s * p[2], p[1], -s * p[0] + c * p[2]};
    }
    [[nodiscard]] Point ToUnreal(const std::array<float, 3>& scene) const {
        const float c = std::cos(yaw), s = std::sin(yaw);
        const std::array<float, 3> p{c * scene[0] - s * scene[2] + origin_m[0], scene[1] + origin_m[1],
                                     s * scene[0] + c * scene[2] + origin_m[2]};
        return {-p[2] / kMetersPerUnrealUnit, p[0] / kMetersPerUnrealUnit, p[1] / kMetersPerUnrealUnit};
    }
    [[nodiscard]] Point DirectionToUnreal(const std::array<float, 3>& scene) const {
        const float c = std::cos(yaw), s = std::sin(yaw);
        const std::array<float, 3> p{c * scene[0] - s * scene[2], scene[1], s * scene[0] + c * scene[2]};
        return {-p[2], p[0], p[1]};
    }
    // CharacterDraw yaw for an Unreal forward direction, matching the scene's
    // base_yaw = start_yaw + pi - Rotation.Yaw.
    [[nodiscard]] float ActorYaw(const Point& uu_forward) const {
        return yaw + 3.14159265358979F - std::atan2(uu_forward[1], uu_forward[0]);
    }
};

// HPHud.DrawEnemyHealth draws BroomDraco's bar at (USize-97)*GetHealth()+97
// pixels of the 256-wide MalfoyHead tile: 159 bar pixels after the portrait.
inline constexpr unsigned kDracoBarPixels = 159;
[[nodiscard]] inline unsigned DracoBarPixels(float health) {
    if (!std::isfinite(health)) return 0;
    return static_cast<unsigned>(std::lround(std::clamp(health, 0.0F, 1.0F) * float(kDracoBarPixels)));
}
// Harry.BossTarget = Draco only while the referee is in GamePlay (Harry may be
// dying there; GameLost does not clear it). GameBump and GameWon clear it.
[[nodiscard]] inline bool DracoBarVisible(const Chase& c) {
    return c.phase == Phase::Play || c.phase == Phase::Dying || c.phase == Phase::Lost;
}

// Owned sounds and lines the chase needs beyond cutscene `Say` lines. They belong to the map's
// gameplay audio plan. (The Flying_Broom_Loop / broomlp_nl3 pair loops in world audio.)
inline constexpr std::array<std::string_view, 10> kChaseSounds{
    "Q_Collision1", "Q_Collision2", "Q_Collision3", "Q_Harry_Crash",
    "bludger_loop", "MAL_candy_explodes", "rememberall_throw", "rememberall_catch",
    "broom_accel", "Q_Whistle_Short"};
inline constexpr std::array<std::string_view, 5> kChaseDialogue{
    "125DracoMalfoy_Intro7", "EmotiveDracoMalfoy11", "EmotiveDracoMalfoy12", "EmotiveDracoMalfoy13",
    "EmotiveDracoMalfoy14"};
inline constexpr std::string_view kWrongWayKey = "ingame_help_28";
inline constexpr std::string_view kBumpPromptKey = "hit_malfoy_text";

struct EventCue {
    std::string_view sound;      // gameplay effect, empty when none
    std::string_view dialogue;   // Draco line, empty when none
    std::string_view popup;      // Pickup.int key to show, empty when none
    bool hide_popup = false;
    float gain = .8F;            // effect gain (HitWall scales by speed)
};

// The two RemembrallReferee popups (QuidHud basewarning), in show order.
inline constexpr std::array<std::string_view, 2> kChasePopupKeys{kWrongWayKey, kBumpPromptKey};
// VR wording of a Pickup.int popup line: the retail key-binding name becomes the
// controller button that the scene maps to OnActionKeyPressed (the trigger).
[[nodiscard]] inline std::string PopupText(std::string_view retail) {
    std::string text(retail);
    for (const std::string_view key : {std::string_view("CONTROL key"), std::string_view("JUMP key")})
        if (const auto at = text.find(key); at != std::string::npos) text.replace(at, key.size(), "TRIGGER");
    while (!text.empty() && (text.back() == ' ' || text.back() == '\r' || text.back() == '\t')) text.pop_back();
    for (auto& ch : text) if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
    return text;
}

// QuidditchPawn.LyingInWait.Tick bob around DeployedLocation (UU).
[[nodiscard]] inline Point MineBob(double seconds) {
    return {float(2.5 * std::sin(4.5 * seconds)), float(2.5 * std::sin(3.5 * seconds)), float(11.0 * std::sin(8.0 * seconds))};
}

// What the scene plays for one chase event. Collision sounds rotate by bump.
[[nodiscard]] inline EventCue CueFor(const Event& e) {
    static constexpr std::array<std::string_view, 3> kCollision{"Q_Collision1", "Q_Collision2", "Q_Collision3"};
    EventCue cue;
    switch (e.kind) {
    case EventKind::DracoBumped:
        cue.sound = kCollision[static_cast<std::size_t>(std::max(0, e.value - 1)) % kCollision.size()];
        cue.dialogue = e.line;
        break;
    case EventKind::HarryHitWall:
        cue.sound = kCollision[static_cast<std::size_t>(std::max(0, e.value - 1)) % kCollision.size()];
        cue.gain = std::clamp(std::isfinite(e.amount) ? e.amount : 0.0F, 0.0F, 1.0F);
        break;
    case EventKind::BumpPhaseStarted: cue.popup = kBumpPromptKey; break;
    case EventKind::BumpPhaseTimedOut: cue.hide_popup = true; break;
    case EventKind::FinalBump: cue.sound = "Q_Collision3"; cue.dialogue = e.line; cue.hide_popup = true; break;
    case EventKind::BludgerDropped: cue.dialogue = e.line; break;
    case EventKind::BludgerExploded: cue.sound = "MAL_candy_explodes"; break;
    case EventKind::HarryDied: cue.sound = "Q_Harry_Crash"; break;
    case EventKind::WrongWayShown: cue.popup = kWrongWayKey; break;
    case EventKind::WrongWayHidden: cue.hide_popup = true; break;
    // GameIntro2 -> GamePlay plays nothing in retail (the whistle was a
    // map-2 lesson cue); PlayStarted stays silent.
    default: break;
    }
    return cue;
}

} // namespace hpvr::quest::remchase
