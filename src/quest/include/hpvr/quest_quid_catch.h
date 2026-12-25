#pragma once

// GameCatch phase helpers.
//
// Retail (HPBase.baseQHudGame): a snitch icon wanders on a 0..255 bar toward an aim point at 256
// units/s. On arrival there is a 1/4 chance of a new aim inside the catch zone [0, iCatchPos=48);
// otherwise the next aim is on the other side of the current position. Grab() succeeds when the
// icon is inside the zone; a miss shows the closed hand for 0.5 s. The referee allows 3 tries and
// a 10 s watchdog; on failure the match returns to GamePlay at 75 % progress.
//
// VR: the primary mode is a real grab - close the free hand's grip while the
// snitch is within reach of the palm. The timing bar stays available as an
// accessibility fallback on a button press. Both feed the same referee
// OnGrab(success).

#include "hpvr/quest_quid_types.h"

namespace hpvr::quest::quidditch {

struct CatchBar {
    float target = 128;   // iTargetPos
    float aim = 128;      // iAimPoint
    float catch_zone = 48; // iCatchPos
    float speed = 256;    // units/s
    float miss_feedback_seconds = 0; // fGrabTime after a miss
};

inline void ResetCatchBar(CatchBar& bar) { bar = {}; }

inline void AdvanceCatchBar(CatchBar& bar, Random& random, float delta_seconds) {
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0) return;
    bar.miss_feedback_seconds = std::max(0.0F, bar.miss_feedback_seconds - delta_seconds);
    const float step = bar.speed * delta_seconds;
    if (std::abs(bar.aim - bar.target) <= step) {
        bar.target = bar.aim;
        if (random.Rand(4) == 0) {
            bar.aim = random.FRand() * bar.catch_zone;
        } else if (bar.target < 128) {
            bar.aim = bar.target + random.FRand() * (255 - bar.target);
        } else {
            bar.aim = random.FRand() * bar.target;
        }
    } else {
        bar.target += bar.aim > bar.target ? step : -step;
    }
    bar.target = std::clamp(bar.target, 0.0F, 255.0F);
}

[[nodiscard]] inline bool GrabCatchBar(CatchBar& bar) {
    if (bar.target < bar.catch_zone) return true;
    bar.miss_feedback_seconds = .5F;
    return false;
}

// VR grab test in Unreal units: palm within `reach` of the snitch centre.
// 12.5 uu = 25 cm at 0.02 m/uu (a VR choice, not a retail value).
[[nodiscard]] inline bool HandGrabSucceeds(const Vec3& palm, const Vec3& snitch, float reach = 12.5F) {
    return Finite(palm) && Finite(snitch) && Distance(palm, snitch) <= reach;
}

// Retail attaches the caught snitch to Harry's RightHand bone with PrePivot
// (0, 0, 11); in VR the snitch follows the grabbing controller instead.
inline constexpr Vec3 kCaughtSnitchPrePivot{0, 0, 11};

} // namespace hpvr::quest::quidditch
