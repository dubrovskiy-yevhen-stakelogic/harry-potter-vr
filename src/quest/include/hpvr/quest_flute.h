#pragma once
// Lev5_fluffy flute (Hub5.HarryL502 + HProps.Flute), VR version.
// Retail: after any cutscene releases Harry within 1000 uu (3D) of Fluffy the
// wand is hidden and a flute spawned. Holding AltFire enters FlutePlay
// (stationary), which calls Fluffy.PlayFlute once on entry and StopFlute on
// exit. Jumping is suppressed within 1500 uu (2D) of Fluffy.
// VR: the flute replaces the wand in the casting hand; hold the trigger with the
// flute near the mouth to play. Only artificial locomotion is locked.
#include "hpvr/quest_fluffy.h"

#include <array>
#include <cmath>
#include <string_view>

namespace hpvr::quest::flute {
using Vec=fluffy::Vec;

inline constexpr std::string_view kHitSound="FluffyFlute";        // HPSounds.hub5_sfx
inline constexpr std::string_view kMissSound="flute_song_miss";   // HPSounds.hub5_sfx
inline constexpr std::string_view kPlayClip="fluteplay";
inline constexpr std::string_view kRaiseClip="trans2flute";
inline constexpr std::string_view kLowerClip="transfromflute";

struct Config {
    float equip_distance=1000;     // uu, 3D (VSize)
    float jump_block_distance=1500;// uu, 2D (VSize2D)
    float mouth_distance_m=.15F;   // VR: flute tip to head
    float mouth_release_m=.25F;    // hysteresis while already playing
    bool require_mouth=true;       // false: trigger alone plays (seated/accessibility)
};
struct State { bool equipped=false,playing=false; };
enum class Change : unsigned char { None, Equipped, Started, Stopped };

inline float Distance3(const Vec& a,const Vec& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
inline float Distance2(const Vec& a,const Vec& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}

// Called whenever a cutscene releases Harry. There is no bHasFlute check.
inline bool CutRelease(State& s,const Config& c,const Vec& harry,const Vec& fluffy_location){
    if(s.equipped||!fluffy::Finite(harry)||!fluffy::Finite(fluffy_location))return false;
    if(Distance3(harry,fluffy_location)>=c.equip_distance)return false;
    s.equipped=true;return true;
}
inline bool JumpAllowed(const Config& c,const Vec& harry,const Vec& fluffy_location){
    return Distance2(harry,fluffy_location)>c.jump_block_distance;
}
inline bool LocomotionLocked(const State& s){return s.playing;}
inline bool WandHidden(const State& s){return s.equipped;}
// Positions in meters in any shared frame (tracking space).
inline bool NearMouth(const Config& c,const std::array<float,3>& flute_tip,const std::array<float,3>& head,bool playing){
    const float d=std::sqrt((flute_tip[0]-head[0])*(flute_tip[0]-head[0])+(flute_tip[1]-head[1])*(flute_tip[1]-head[1])+
                            (flute_tip[2]-head[2])*(flute_tip[2]-head[2]));
    return std::isfinite(d)&&d<(playing?c.mouth_release_m:c.mouth_distance_m);
}
// Cutscenes ignore AltFire; a cutscene that starts mid-tune ends the tune.
inline Change Update(State& s,const Config& c,bool trigger_held,bool near_mouth,bool cutscene){
    if(!s.equipped){s.playing=false;return Change::None;}
    const bool want=trigger_held&&!cutscene&&(!c.require_mouth||near_mouth);
    if(want==s.playing)return Change::None;
    s.playing=want;return want?Change::Started:Change::Stopped;
}
} // namespace hpvr::quest::flute
