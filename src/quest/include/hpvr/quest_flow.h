#pragma once
// Portable campaign-flow rules shared by every walking row: retail
// BaseCam cutscene legs and the gate that holds an authored checkpoint until the
// scene that owns the cast has ended. Metres, seconds, no GPU or save access.

#include <algorithm>
#include <array>
#include <cmath>

namespace hpvr::quest::campaign_flow {

inline constexpr float kCameraMetresPerUnit = .02F;
inline constexpr float kNormalCameraProx = 15.0F;  // BaseCam NORMAL_PROXIMITY (uu)

// HPBase.BaseCam.CutState: every tick the camera covers min(1, CameraSpeed*dt) of the
// remaining way to PositionActor and sends the Moveto cue inside CutCameraProx
// (CamProx overrides it). CameraSpeed = NormalCameraSpeed (2) * CamSpeed; a scene
// that never says CamSpeed runs at 1.
inline float CameraLegSeconds(float metres, float cam_speed, float prox_units) {
    const float prox = std::max(.5F, prox_units) * kCameraMetresPerUnit;
    const float rate = 2.0F * std::max(.01F, cam_speed);
    return metres <= prox ? .05F : std::clamp(std::log(metres / prox) / rate, .05F, 60.0F);
}
// Share of the leg covered at phase (0..1) of its duration: the same exponential
// approach, scaled so the leg ends on the mark instead of prox units before it.
inline float CameraLegShare(float phase, float metres, float prox_units) {
    const float prox = std::max(.5F, prox_units) * kCameraMetresPerUnit;
    if (phase >= 1 || metres <= prox * 1.01F) return std::clamp(phase, 0.0F, 1.0F);
    return (1.0F - std::exp(-std::log(metres / prox) * std::max(0.0F, phase))) / (1.0F - prox / metres);
}

// FEBook.SaveSelectedSlot: `if (LifePotions < MaxLifePotions / 2) LifePotions = MaxLifePotions / 2`.
inline constexpr unsigned kFullHealth=100;
// baseHarry.MaxLifePotions is 50 and HPVR stores a percentage: raw Harry.TakeDamage numbers
// (creatures, trails, projectiles, zones, bolts) count double, as a frog's 10 already does.
inline constexpr unsigned kRetailMaxLifePotions=50;
constexpr unsigned HealthLoss(unsigned raw){return raw>=kRetailMaxLifePotions?kFullHealth:raw*kFullHealth/kRetailMaxLifePotions;}
constexpr unsigned SavedHealth(unsigned health){return health<kFullHealth/2?kFullHealth/2:health;}

// An authored checkpoint (level entry, SavePoint) waits for the running scene to end,
// not only for the player's release: CutScene tails still own guards (Lev4_Sneak
// CutScene2/Filch0) or owe a Teleport (Lev3_Troll CutScene0 'ron teleport
// BathroomRon'). A decorative tail (Nick, a running Ron) must not hold it for long.
// The saved pose is the one of the moment the player got control (or touched the book).
inline constexpr float kCheckpointSceneTailSeconds = 10.0F;
struct CheckpointGate {
    bool posed = false, held = false;
    float waited = 0, yaw = 0;
    std::array<float, 3> player{};
    void Reset() { posed = held = false; waited = 0; }
    // The scene hands Harry back: the headset follows only frames later (a skipped scene
    // ends within one frame), so the release itself names the pose.
    void Release(const std::array<float, 3>& at, float at_yaw) { posed = true; held = false; waited = 0; player = at; yaw = at_yaw; }
    // Harry touched a save book: retail saves right there.
    void Book(const std::array<float, 3>& at, float at_yaw) { Release(at, at_yaw); held = true; }
    // A new scene is about to start and the save still waits for the tail of the
    // last one: write it first, or the new scene is stored as used and never plays after a
    // death (Lev5_Final CutScene3 starts the potion puzzle). A scene that follows in the
    // frame of the release (the opening's own chain) is not such a case.
    [[nodiscard]] bool CommitBeforeScene() const { return posed && held; }
    // Every frame while a checkpoint is pending and the player has control.
    [[nodiscard]] bool Ready(bool scene_running, float step, const std::array<float, 3>& now, float now_yaw) {
        if (!posed) { posed = true; waited = 0; player = now; yaw = now_yaw; }
        if (!scene_running) return true;
        held = true;
        waited += step;
        return waited >= kCheckpointSceneTailSeconds;
    }
};

}  // namespace hpvr::quest::campaign_flow
