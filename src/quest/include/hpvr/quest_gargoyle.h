#pragma once

// HarryPotter.gargoyle ("used in Lumos Animations and elsewhere"). There is no
// LumosGargoyle class. Retail script:
//   auto state lookaround: loopanim('red')          (eyes red)
//   Trigger(): gotostate('green'); fire own Event   (no map sets one)
//   state green: playanim('change2green'); Sleep(1.0);
//                PlaySound(gargoyle_eyes_growl); finishanim; loopanim('green')
// The BaseCam cut after that is dead (class default ignoreCutCam=True, no
// instance overrides it), so it is not modelled.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace hpvr::quest::gargoyle {

inline constexpr std::string_view kClass = "harrypotter.gargoyle";
inline constexpr std::string_view kRedClip = "red";
inline constexpr std::string_view kChangeClip = "change2green";
inline constexpr std::string_view kGreenClip = "green";
inline constexpr float kGrowlDelaySeconds = 1.0F;

enum class Phase : std::uint8_t { red, changing, green };

struct State {
    Phase phase = Phase::red;
    float seconds = 0;
    bool growled = false;
};

struct Pose {
    std::string_view clip = kRedClip;
    bool loop = true;
    bool restarted = false;  // the clip changed this step: reset animation time
    bool growl = false;      // play gargoyle_eyes_growl now
};

// Starts the red -> green change. True means the caller fires the gargoyle's
// own Event (empty on every retail instance). A spellTrigger is once-only, so
// a second Trigger while changing or green is ignored rather than replaying.
inline bool Trigger(State& state) {
    if (state.phase != Phase::red) return false;
    state = {Phase::changing, 0, false};
    return true;
}

[[nodiscard]] inline Pose Current(const State& state) {
    switch (state.phase) {
    case Phase::red: return {kRedClip, true};
    case Phase::changing: return {kChangeClip, false};
    case Phase::green: return {kGreenClip, true};
    }
    return {};
}

// change_seconds is the change2green clip length. Green starts at
// max(1 s, clip end) because finishanim follows Sleep(1.0).
inline Pose Advance(State& state, float seconds, float change_seconds) {
    if (state.phase != Phase::changing) return Current(state);
    const bool fresh = state.seconds == 0;
    if (std::isfinite(seconds) && seconds > 0) state.seconds += std::min(seconds, 1.0F);
    Pose pose{kChangeClip, false, fresh, false};
    if (!state.growled && state.seconds >= kGrowlDelaySeconds) {
        state.growled = true;
        pose.growl = true;
    }
    const float clip = std::isfinite(change_seconds) ? std::clamp(change_seconds, 0.0F, 10.0F) : 0.0F;
    if (state.growled && state.seconds >= std::max(kGrowlDelaySeconds, clip)) {
        state.phase = Phase::green;
        pose.clip = kGreenClip;
        pose.loop = true;
        pose.restarted = true;
    }
    return pose;
}

// Save restore: an already revealed gargoyle is shown green without a replay.
inline void Settle(State& state) { state = {Phase::green, 0, true}; }

}  // namespace hpvr::quest::gargoyle
