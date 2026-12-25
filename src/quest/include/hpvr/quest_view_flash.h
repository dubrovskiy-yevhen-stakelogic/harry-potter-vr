#pragma once

// HPBase.TriggeredViewFlash -> PlayerPawn.ClientFlash(1, vect(980,808,300)).
// Engine.uc PlayerPawn.ViewFlash (HP1 variant): DesiredFlashFog = (0.001*fog, scale);
// each frame (delta = min(0.1, dt)):
//   goal = DesiredFlashFog (+ glow/zone fog, zero here); goal.W += 1
//   DesiredFlashFog -= DesiredFlashFog * 2*delta
//   FlashFog += (goal - FlashFog) * 10*delta, snapping W>0.981 to 1 and RGB<0.019 to 0.
// FlashFog.RGB is added to the frame and FlashFog.W scales it. A full-field,
// near-instant brightening is uncomfortable in a headset, so the VR output is
// capped and converted into one additive tint for a full-FOV overlay quad.

#include <algorithm>
#include <array>
#include <cmath>

namespace hpvr::quest::view_flash {

inline constexpr std::array<float, 3> kTriggeredViewFlashFog{980.0F, 808.0F, 300.0F};

struct State {
    std::array<float, 4> desired{};             // RGB fog, W scale (excluding the +1 base)
    std::array<float, 4> flash{0, 0, 0, 1.0F};  // current FlashFog
};

struct Comfort {
    float maximum_additive = 0.55F;  // cap on the additive tint per channel
    float maximum_scale = 1.35F;     // cap on the brightness multiplier
    float strength = 1.0F;           // user setting; 0 disables flashes
};

inline void ClientFlash(State& state, float scale, const std::array<float, 3>& fog) {
    if (!std::isfinite(scale)) return;
    for (unsigned i = 0; i < 3; ++i) state.desired[i] = std::isfinite(fog[i]) ? 0.001F * fog[i] : 0.0F;
    state.desired[3] = scale;
}

inline void TriggerViewFlash(State& state) { ClientFlash(state, 1.0F, kTriggeredViewFlashFog); }

inline void Advance(State& state, float dt) {
    if (!std::isfinite(dt) || dt <= 0) return;
    // Sub-step so the 10x approach rate stays close to the retail 30-60 Hz behaviour.
    float remaining = std::min(dt, 10.0F);
    while (remaining > 0) {
        const float delta = std::min({0.1F, remaining, 1.0F / 60.0F});
        remaining -= delta;
        std::array<float, 4> goal = state.desired;
        goal[3] += 1.0F;
        for (unsigned i = 0; i < 4; ++i) {
            state.desired[i] -= state.desired[i] * (2.0F * delta);
            state.flash[i] += (goal[i] - state.flash[i]) * (10.0F * delta);
        }
        // Retail snaps every W above 0.981 to 1, so ClientFlash's scale never
        // brightens; only the fog colour is visible.
        if (state.flash[3] > 0.981F) state.flash[3] = 1;
        for (unsigned i = 0; i < 3; ++i) if (state.flash[i] < 0.019F) state.flash[i] = 0;
    }
}

[[nodiscard]] inline bool Active(const State& state) {
    return state.flash[0] > 0 || state.flash[1] > 0 || state.flash[2] > 0 || std::fabs(state.flash[3] - 1.0F) > 0.002F ||
        std::fabs(state.desired[3]) > 0.002F;
}

// Additive RGB tint (premultiplied, alpha = coverage) for an overlay quad drawn
// over the whole view after the scene. Includes the brightness-scale part as
// extra white so a single additive draw reproduces "scene * W + fog" closely
// for mid-grey scenes.
[[nodiscard]] inline std::array<float, 4> OverlayTint(const State& state, const Comfort& comfort = {}) {
    const float strength = std::clamp(comfort.strength, 0.0F, 1.0F);
    const float scale = std::clamp(state.flash[3], 1.0F, std::max(1.0F, comfort.maximum_scale)) - 1.0F;
    std::array<float, 4> tint{};
    for (unsigned i = 0; i < 3; ++i)
        tint[i] = std::clamp((state.flash[i] + 0.5F * scale) * strength, 0.0F, comfort.maximum_additive);
    tint[3] = std::max({tint[0], tint[1], tint[2]});
    return tint;
}

}  // namespace hpvr::quest::view_flash
