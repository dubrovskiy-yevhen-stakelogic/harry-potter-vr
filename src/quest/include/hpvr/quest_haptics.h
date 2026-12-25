#pragma once

// One controller pulse per frame, on both hands: the headset's stand-in for
// PlayerPawn.ShakeView (Fluffy.asleep: ShakeView(1.5,150,100)) and the hits, catches and
// near misses of the broom games. The scene queues it, the XR loop takes it.

#include <algorithm>
#include <cmath>

namespace hpvr::quest::haptics {

struct Pulse {
    float amplitude = 0;  // 0..1
    float seconds = 0;
};
inline constexpr float kShakeViewSeconds = 1.5F;

// The stronger pulse wins; a weaker one of the same frame is not felt.
inline void Queue(Pulse& pending, float amplitude, float seconds) {
    if (!std::isfinite(amplitude) || !std::isfinite(seconds) || amplitude <= 0 || seconds <= 0) return;
    amplitude = std::min(amplitude, 1.0F);
    if (amplitude < pending.amplitude) return;
    pending = {amplitude, std::min(seconds, 2.0F)};
}
inline Pulse Take(Pulse& pending) {
    const auto out = pending;
    pending = {};
    return out;
}
// Quidditch MatchEventKind::Haptic: 1 bludger near, 2 wall bump, 3 bludger hit, 4 catch.
inline Pulse MatchPulse(int level) {
    switch (level) {
        case 1: return {0.2F, 0.08F};
        case 2: return {0.45F, 0.12F};
        case 3: return {0.8F, 0.25F};
        case 4: return {1.0F, 0.4F};
        default: return {};
    }
}

}  // namespace hpvr::quest::haptics
