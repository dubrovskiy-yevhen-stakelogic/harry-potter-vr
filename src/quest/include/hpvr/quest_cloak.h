#pragma once

// Invisibility cloak player state for the sneaking chapter (Lev4_Sneak, Lev4_Sneak2). Retail
// behaviour:
// - with the cloak and not aiming, opacity falls toward InvisibleValue;
//   otherwise (no cloak, or aiming a spell) it rises toward 1;
// - the rate is 3*(1-InvisibleValue) per second in both directions;
// - the invisible/visible cue plays once when opacity crosses the midpoint;
// - "moving" means more than FlagMovementRadius (2 uu) per original tick.
// Pure state, no engine or audio types. Unreal units throughout.

#include <algorithm>
#include <array>
#include <cmath>

namespace hpvr::quest::cloak {

using Vec3=std::array<float,3>;

// Retail hearing/sight rule: a guard who can see Harry reacts only at 0.8+.
inline constexpr float kSeenOpacity=.8F;
// The original tick is variable; 60 Hz is the reference used to turn the
// per-tick FlagMovementRadius into a speed (2 uu/tick -> 120 uu/s). The
// threshold scales with frame time in both directions, so the speed needed
// to count as moving is the same at 72, 90 and 120 Hz.
inline constexpr float kReferenceTickHz=60;

struct Config {
    float invisible_value=.5F;     // map value (class default 0.15)
    float movement_radius=2;       // FlagMovementRadius, uu per reference tick
};

enum class Cue { None, BecameInvisible, BecameVisible };

struct State {
    bool has_cloak=true;
    float opacity=.5F;
    bool visible=false;            // retail bVisible: last cue that played
    bool moving=false;
    bool have_last=false;
    Vec3 last{};
};

struct Frame {
    float opacity=1;
    bool moving=false;
    Cue cue=Cue::None;
};

inline float Clamp01(float v){return std::isfinite(v)?std::clamp(v,0.F,1.F):1.F;}
inline float InvisibleValue(const Config& c){return std::clamp(std::isfinite(c.invisible_value)?c.invisible_value:.5F,0.F,.99F);}
inline float Midpoint(const Config& c){const float iv=InvisibleValue(c);return (1-iv)/2+iv;}
inline float FadeRate(const Config& c){return 3*(1-InvisibleValue(c));}

// Starts a map: InvisibleHarry0 serializes bHasCloak and Opacity.
inline State Start(const Config& c,bool has_cloak,float opacity){
    State s;s.has_cloak=has_cloak;s.opacity=std::max(Clamp01(opacity),InvisibleValue(c));
    s.visible=s.opacity>=Midpoint(c);return s;
}
// TriggerToggleHasCloak flips the flag; RevealHarry (caught) clears it;
// the InvisibilityCloak pickup sets it.
inline void Toggle(State& s){s.has_cloak=!s.has_cloak;}
inline void Reveal(State& s){s.has_cloak=false;}
inline void Give(State& s){s.has_cloak=true;}
inline bool Seeable(float opacity){return opacity>=kSeenOpacity;}

inline bool MovedThisTick(const Config& c,float seconds,float distance){
    if(!std::isfinite(distance)||distance<=0)return false;
    const float radius=std::isfinite(c.movement_radius)&&c.movement_radius>0?c.movement_radius:2.F;
    // Teleport locomotion arrives as one large step and counts as moving.
    return distance>radius*seconds*kReferenceTickHz;
}

// One player tick. `aiming` is the VR equivalent of the retail playeraiming
// state (wand raised and a gesture in progress).
inline Frame Advance(State& s,const Config& c,float seconds,bool aiming,const Vec3& position){
    Frame out;
    if(std::isfinite(seconds)&&seconds>0){
        seconds=std::min(seconds,.25F);
        const float iv=InvisibleValue(c),mid=Midpoint(c),step=seconds*FadeRate(c);
        if(s.has_cloak&&!aiming){
            if(s.opacity!=iv){
                s.opacity=std::max(iv,s.opacity-step);
                if(s.opacity<mid&&s.visible){s.visible=false;out.cue=Cue::BecameInvisible;}
            }
        }else if(s.opacity<1){
            s.opacity=std::min(1.F,s.opacity+step);
            if(s.opacity>=mid&&!s.visible){s.visible=true;out.cue=Cue::BecameVisible;}
        }
        bool finite=true;for(const float v:position)finite=finite&&std::isfinite(v);
        if(finite){
            float d=0;
            if(s.have_last)for(unsigned i=0;i<3;++i)d+=(position[i]-s.last[i])*(position[i]-s.last[i]);
            s.moving=s.have_last&&MovedThisTick(c,seconds,std::sqrt(d));
            s.last=position;s.have_last=true;
        }
    }
    out.opacity=s.opacity;out.moving=s.moving;return out;
}

// VR presentation: hands and wand use the same opacity as the retail wand;
// keep a floor so the player never loses their own hands entirely.
inline float HandAlpha(float opacity){return std::clamp(Clamp01(opacity),.25F,1.F);}

} // namespace hpvr::quest::cloak
