#pragma once

// Scene-facing helpers for the Winged Keys: the owned asset names each game
// event maps to, the key-bar HUD step and the actor poses the renderer needs.
// The Unreal <-> scene metre frame is shared with the map-9 broom runtime.
// No renderer dependency.

#include "hpvr/quest_flykeys.h"
#include "hpvr/quest_remchase_scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::flykeys {

using SceneFrame = remchase::SceneFrame;
inline constexpr float kMetersPerUnrealUnit = remchase::kMetersPerUnrealUnit;

// Owned sounds the game raises from code (all in Sounds/Quidditch.uax). The 15 chimes are
// Q_Through_Hoop01..15. (bludger_loop and the broom pair are looping voices of world audio.)
inline constexpr std::array<std::string_view, 3> kKeySounds{"Q_Bludger_Hit1", "Q_Bludger_Hit2", "Q_Harry_Crash"};
inline constexpr unsigned kChimeCount = 15;
// Pickup.int key of the GameCatch prompt ("catch the key").
inline constexpr std::string_view kCatchPromptKey = "flying_key_text_02";

[[nodiscard]] inline std::string ChimeSound(int tier) {
    char name[24];
    std::snprintf(name, sizeof(name), "Q_Through_Hoop%02d", std::clamp(tier, 1, int(kChimeCount)));
    return name;
}

[[nodiscard]] inline std::vector<std::string> GameplaySounds() {
    std::vector<std::string> out;
    for (const auto s : kKeySounds) out.emplace_back(s);
    for (unsigned i = 1; i <= kChimeCount; ++i) out.push_back(ChimeSound(int(i)));
    return out;
}

struct EventCue {
    std::string sound;            // gameplay effect, empty when none
    std::string_view popup;       // Pickup.int key to show, empty when none
    bool hide_popup = false;
    float haptic = 0;             // 0..1 controller pulse
};

// What the scene plays for one game event. Bludger hits alternate Hit1/Hit2.
[[nodiscard]] inline EventCue CueFor(const Event& e, unsigned hit_count = 0) {
    EventCue cue;
    switch (e.kind) {
    case EventKind::ProgressChime: cue.sound = ChimeSound(e.value); cue.haptic = .15F; break;
    case EventKind::CatchStarted: cue.popup = kCatchPromptKey; cue.haptic = .4F; break;
    case EventKind::CatchMissed: cue.haptic = .2F; break;
    case EventKind::CatchFailed: cue.hide_popup = true; break;
    case EventKind::KeyCaught: cue.hide_popup = true; cue.sound = ChimeSound(int(kChimeCount)); cue.haptic = 1; break;
    // AngryKeyLaunched: PursuitSound (bludger_loop) loops until
    // Pursue.EndState, so the state drives it (QuestScene::FlushFlightAudio), not this event.
    case EventKind::AngryKeyHit: cue.sound = hit_count % 2 ? "Q_Bludger_Hit2" : "Q_Bludger_Hit1"; cue.haptic = .8F; break;
    case EventKind::AngryKeyBrushed: cue.haptic = .3F; break;
    case EventKind::HarryHurt: cue.haptic = .6F; break;
    case EventKind::HarryDied: cue.sound = "Q_Harry_Crash"; cue.hide_popup = true; cue.haptic = 1; break;
    default: break;
    }
    return cue;
}

// Step 0..N of a segmented key-bar gauge (HPMenu.KeyBar) for the progress.
[[nodiscard]] inline unsigned KeyBarStep(float progress01, unsigned steps = 10) {
    return static_cast<unsigned>(std::clamp(std::floor(progress01 * float(steps) + 1.0e-4F), 0.0F, float(steps)));
}

// QuidHud hoop bar (BT_FlyingKeys, HPMenu.KeyBar). QuidditchReferee
// GamePlay.BeginState/EndState enable it only in GamePlay; Tick feeds
// SetHoopCounts(int(fProgressPercent), 100). BroomHud.DrawHoopBar draws KeyBar
// at (8, SizeY-156) and TimerBarEmpty over its unfilled part from x 97.
inline constexpr unsigned kKeyBarPortraitPixels = 97, kKeyBarPixels = 256;
inline constexpr float kKeyBarTop = 480.0F - 156.0F;  // SizeY-156 on the 640x480 HUD canvas
[[nodiscard]] inline bool KeyBarVisible(const Game& g) { return g.phase == Phase::Play; }
[[nodiscard]] inline unsigned KeyBarPercent(const Game& g) {
    return static_cast<unsigned>(std::clamp(g.progress, 0.0F, 100.0F));  // int(fProgressPercent) truncates
}
// First unfilled bar pixel (97 + f*(256-97)); TimerBarEmpty covers [x, 256).
[[nodiscard]] inline float KeyBarFillX(unsigned percent) {
    return float(kKeyBarPortraitPixels) + float(kKeyBarPixels - kKeyBarPortraitPixels) * float(std::min(percent, 100U)) / 100.0F;
}

// QuidditchPawn.PostBeginPlay spawns its ParticleTrail on itself
// (PHYS_Trailer, rot 0). AngryKey's class default is HPParticle.badkeys, its
// only visible part (DrawType None); FlyingKey inherits Snitch.PostBeginPlay's
// fallback HPParticle.Snitch_FX (Snitch.uc).
struct ParticleTrailClass { std::string_view pawn_class, particle_class; };
inline constexpr std::array<ParticleTrailClass, 2> kParticleTrails{{
    {"hub5.angrykey", "hpparticle.badkeys"}, {"hub5.flyingkey", "hpparticle.snitch_fx"}}};
[[nodiscard]] inline std::string_view ParticleTrailFor(std::string_view folded_pawn_class) {
    for (const auto& t : kParticleTrails) if (t.pawn_class == folded_pawn_class) return t.particle_class;
    return {};
}
struct TrailPose {
    std::int32_t reference{};
    Point location{};  // Unreal units
};
// Where each pawn's trail emitter sits this frame (pawn locations).
[[nodiscard]] inline std::vector<TrailPose> TrailPoses(const Game& g, const Metadata& m) {
    std::vector<TrailPose> out;
    out.push_back({m.key_reference, g.key_location});
    for (std::size_t i = 0; i < g.angry.size() && i < m.angry_keys.size(); ++i)
        out.push_back({m.angry_keys[i].reference, g.angry[i].location});
    return out;
}

struct ActorPose {
    std::array<float, 3> position_m{};
    float yaw = 0;
    bool visible = true;
    unsigned frame = 0;
};

// The FlyingKey pose (skflyingkeyMesh, Fly loop, DrawScale 2) relative to its
// authored location, as CharacterDraw::cutscene_offset expects.
[[nodiscard]] inline ActorPose KeyPose(const Game& g, const Metadata& m, const SceneFrame& frame) {
    ActorPose pose;
    const auto now = frame.ToScene(g.key_location), authored = frame.ToScene(m.key_location);
    for (unsigned axis = 0; axis < 3; ++axis) pose.position_m[axis] = now[axis] - authored[axis];
    pose.yaw = frame.ActorYaw(g.key_forward);
    return pose;
}

// Absolute scene positions of every AngryKey swarm member (the badkeys
// flipbook sprites AngryKeys_A00..A05; the pawn mesh is DrawType None).
[[nodiscard]] inline std::vector<ActorPose> SwarmSprites(const Game& g, const SceneFrame& frame) {
    std::vector<ActorPose> out;
    for (const auto& a : g.angry)
        for (const auto& f : a.flock) out.push_back({frame.ToScene(f.location), 0, true, f.frame});
    return out;
}

} // namespace hpvr::quest::flykeys
