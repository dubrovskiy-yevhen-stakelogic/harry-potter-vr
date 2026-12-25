#pragma once

// Tut1Gnome hide / ambush / bean-theft behaviour (Tut1Gnome.uc states
// waitforTrigger -> hide -> waitforAttack -> attackHarry -> PickupBeans ->
// FindHide -> hide). The Flipendo hit, knockback and stun stay in
// quest_gnome.h; this layer only drives the gnome while it is undefeated.
//
// Retail behaviour (owned HP1 Tut1 package):
// - waitforTrigger caches hidespot = Location of the actor whose *Name*
//   equals `safespot` (not its Tag); Trigger -> hide.
// - hide: moveto(hidespot); within 100 uu -> look 1 s -> waitforAttack.
// - waitforAttack: as soon as GnomeCanSee(Harry) (a line-of-sight trace, no
//   range limit) and fAttackDelayTime (default 0) passed -> attackHarry.
// - attackHarry: chase at GroundSpeed 150 uu/s, recording a PathTrace point
//   every 1/8 s (160 max, then give up). It steers at Harry while
//   GnomeCanSee holds (HarryAt = his location); without sight it keeps
//   running to HarryAt and gives up (FindHide) only once it reaches that
//   last-seen point (vsize(Location - HarryAt) < 1) still without sight. Bump: TakeDamage(iDamageCaused=2),
//   DropBeans(3) (clamped to Harry's beans), then PickupBeans.
// - PickupBeans: begin: laugh1/2/3/5, loopanim runnormal, bCanTaunt=false.
//   For TimeToTaunt=1 s it only faces away from Harry. Then for up to
//   TimeInPickupBeans=3 s it runs to the nearest JellyBean within 150 uu
//   (sets bCanTaunt; JellyBean.Touch destroys it for a Tut1Gnome). With no
//   bean in range: if bCanTaunt, face away, taunt1-4 + playanim tauntass once
//   (the 3 s clock is paused while tauntass plays, animend -> runnormal);
//   otherwise silently hide / FindHide.
// - FindHide: retrace PathTrace backwards, then hide.
// - Sounds are Rand() picks over the retail variants
//   (HPSounds.gnome_sfx): spoth1-4 on sight; then, still seeing Harry, one in
//   three times jump1-3 + playanim tauntjump + FinishAnim; then pant2/4/5/6
//   and attackHarry. Bump: Rand(6) over hit1/hit2/-/hit4/hit5/hit6 (case 2
//   has no sound). PickupBeans: laugh1/2/3/5, later taunt1-4.
// Space is Y-up (x/z horizontal) in the caller's unit; Tuning defaults are
// meters (0.02 m per Unreal unit).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::gnome_ambush {

enum class Phase : std::uint8_t { Waiting, Hiding, Lurking, Chasing, Taunting, Looting, Retreating, Defeated };

struct Tuning {
    float speed=3.0F;            // GroundSpeed 150 uu/s
    float loot_radius=3.0F;      // PickupBeans scan, 150 uu
    float touch_radius=.5F;      // gnome/bean and gnome/Harry contact (r20 + r~15 uu cylinders, padded for VR)
    float look_seconds=1.0F;
    float taunt_seconds=1.0F;
    float loot_seconds=3.0F;
    float taunt_anim_max=3.0F;   // tauntass safety cap when the caller never reports its end
    float attack_delay=0.0F;     // fAttackDelayTime
    float first_look=.5F,look_interval=.8F; // waitforAttack: sleep(0.5), then GnomeCanSee once per sleep(0.8)
    float point_timeout=1.0F;    // FindHide fTimeSinceLastPoint > 1 -> attackHarry TimeoutAttack
    float trail_interval=.125F;
    unsigned trail_limit=160;
    float lost_radius=.02F;      // attackHarry: vsize(Location - HarryAt) < 1 uu
    float jump_anim_max=3.0F;    // tauntjump safety cap when the caller never reports its end
    unsigned damage=2;           // iDamageCaused
    unsigned steal=3;            // DropBeans clamp
};

struct State {
    Phase phase=Phase::Waiting;
    std::array<float,3> position{};
    std::array<float,3> hidespot{};
    float yaw=0;
    float clock=0;               // time in the current phase
    float next_look=0;           // clock of the next GnomeCanSee in waitforAttack (0: just entered); not saved
    bool spotted=false;          // spoth played, sleep(fAttackDelayTime) running; not saved
    float point_clock=0;         // FindHide: time since the last PathTrace point; not saved
    float trail_clock=0;
    bool can_taunt=false;        // bCanTaunt: a bean was targeted in this PickupBeans
    bool taunt_anim=false;       // tauntass playing (PickupBeans)
    float taunt_anim_clock=0;
    std::array<float,3> last_seen{}; // HarryAt: Harry's location the last time the gnome saw him
    std::vector<std::array<float,3>> trail;
    bool jump_anim=false;        // waitforAttack tauntjump playing (FinishAnim)
    float jump_anim_clock=0;
    std::uint32_t rng=0x2545F491U; // Rand() for the sound variants and the 1-in-3 tauntjump; not saved
};

struct Input {
    std::array<float,3> harry{};
    bool sees_harry=false;       // caller's line-of-sight test (GnomeCanSee)
    unsigned harry_beans=0;
    const std::vector<std::array<float,3>>* loose_beans=nullptr; // JellyBeans in the world
    bool clip_finished=false;    // the non-looping clip from the previous Output reached its end (AnimEnd)
    bool can_jump=false;         // the gnome has a tauntjump clip (else the 1-in-3 jump is skipped)
};

enum class Sound : std::uint8_t { None, Spot, Hit, Laugh, Taunt, Pickup, Jump, Pant, Fall, Dazed };

// Retail variant names per Sound, in Tut1Gnome.uc switch order. An
// empty entry is a switch case with no PlaySound (attackHarry.bump Rand(6) case 2).
inline constexpr std::string_view kSpotSounds[]{"spoth1","spoth2","spoth3","spoth4"};
inline constexpr std::string_view kHitSounds[]{"hit1","hit2","","hit4","hit5","hit6"};
inline constexpr std::string_view kLaughSounds[]{"laugh1","laugh2","laugh3","laugh5"};
inline constexpr std::string_view kTauntSounds[]{"taunt1","taunt2","taunt3","taunt4"};
inline constexpr std::string_view kJumpSounds[]{"jump1","jump2","jump3"};
inline constexpr std::string_view kPantSounds[]{"pant2","pant4","pant5","pant6"};
inline constexpr std::string_view kPickupSound="pickup11";
// knockback begin Rand(5) fall1-5; stunned PlayDazedSound Rand(6), cases 3-5 silent.
inline constexpr std::string_view kFallSounds[]{"fall1","fall2","fall3","fall4","fall5"};
inline constexpr std::string_view kDazedSounds[]{"dazed1","dazed2","dazed3","","",""};
inline constexpr unsigned VariantCount(Sound sound){
    switch(sound){
    case Sound::Spot:return 4;case Sound::Hit:return 6;case Sound::Laugh:return 4;case Sound::Taunt:return 4;
    case Sound::Jump:return 3;case Sound::Pant:return 4;case Sound::Pickup:return 1;
    case Sound::Fall:return 5;case Sound::Dazed:return 6;case Sound::None:break;}
    return 0;
}
// Object name of one variant ("" when that variant is silent or out of range).
inline std::string_view SoundName(Sound sound,unsigned variant){
    const auto pick=[&](const auto& names)->std::string_view{return variant<std::size(names)?names[variant]:std::string_view{};};
    switch(sound){
    case Sound::Spot:return pick(kSpotSounds);case Sound::Hit:return pick(kHitSounds);case Sound::Laugh:return pick(kLaughSounds);
    case Sound::Taunt:return pick(kTauntSounds);case Sound::Jump:return pick(kJumpSounds);case Sound::Pant:return pick(kPantSounds);
    case Sound::Fall:return pick(kFallSounds);case Sound::Dazed:return pick(kDazedSounds);
    case Sound::Pickup:return variant==0?kPickupSound:std::string_view{};case Sound::None:break;}
    return {};
}

struct Output {
    const char* clip="breath";
    bool loop=true;
    bool moved=false;
    unsigned damage=0;           // apply to Harry
    unsigned beans_dropped=0;    // remove from Harry and spawn loose beans near him
    int bean_taken=-1;           // index into Input::loose_beans destroyed by the gnome
    Sound sound=Sound::None;
    unsigned variant=0;          // index into the Sound's retail variants (SoundName)
    Sound extra_sound=Sound::None; // a second cue in the same frame (spoth + jump, or spoth + pant)
    unsigned extra_variant=0;
};

inline State Make(std::array<float,3> spawn,std::array<float,3> hidespot,std::uint32_t seed=0){
    State s;s.position=spawn;s.hidespot=hidespot;if(seed)s.rng=seed;return s;
}
inline bool Wake(State& s){
    if(s.phase!=Phase::Waiting)return false;
    s.phase=Phase::Hiding;s.clock=0;return true;
}
// Flipendo hit: hand over to gnome::Motion (knockback / stun).
inline bool Defeat(State& s){
    if(s.phase==Phase::Defeated)return false;
    s.phase=Phase::Defeated;s.clock=0;s.trail.clear();return true;
}
inline bool Undefeated(const State& s){return s.phase!=Phase::Defeated;}

namespace detail {
inline float Horizontal(const std::array<float,3>& a,const std::array<float,3>& b){
    const float x=b[0]-a[0],z=b[2]-a[2];return std::sqrt(x*x+z*z);
}
// Moves at most `reach` toward target on the horizontal plane; true on arrival.
inline bool Toward(State& s,const std::array<float,3>& target,float reach,Output& out){
    const float x=target[0]-s.position[0],z=target[2]-s.position[2];
    const float d=std::sqrt(x*x+z*z);
    if(d>1e-5F)s.yaw=std::atan2(x,z);
    if(d<=reach){s.position[0]=target[0];s.position[2]=target[2];out.moved=d>0;return true;}
    s.position[0]+=x/d*reach;s.position[2]+=z/d*reach;out.moved=true;return false;
}
inline void Enter(State& s,Phase phase){s.phase=phase;s.clock=0;s.can_taunt=false;s.taunt_anim=false;s.taunt_anim_clock=0;s.jump_anim=false;s.jump_anim_clock=0;s.next_look=0;s.spotted=false;s.point_clock=0;}
// UnrealScript Rand(n) stand-in: a per-gnome xorshift, deterministic for tests.
inline unsigned Roll(State& s,unsigned n){
    s.rng^=s.rng<<13U;s.rng^=s.rng>>17U;s.rng^=s.rng<<5U;return n?s.rng%n:0;
}
inline void Cue(State& s,Output& out,Sound sound){
    const unsigned v=Roll(s,VariantCount(sound));
    if(out.sound==Sound::None){out.sound=sound;out.variant=v;}else{out.extra_sound=sound;out.extra_variant=v;}
}
inline void StartChase(State& s,const Input& in){Enter(s,Phase::Chasing);s.trail.clear();s.trail_clock=0;s.last_seen=in.harry;}
inline void FaceAway(State& s,const std::array<float,3>& harry){
    if(Horizontal(harry,s.position)>1e-5F)s.yaw=std::atan2(s.position[0]-harry[0],s.position[2]-harry[2]);
}
} // namespace detail
// One Rand() roll of a cue on this gnome's stream ("" when the case is silent):
// the knockback fall and stunned dazed cues, played after Defeat hands the pose to gnome::Motion.
inline std::string_view RollSound(State& s,Sound sound){return SoundName(sound,detail::Roll(s,VariantCount(sound)));}

inline Output Advance(State& s,const Input& in,float seconds,const Tuning& t={}){
    Output out;
    if(!std::isfinite(seconds)||seconds<=0)return out;
    const float dt=std::min(seconds,.25F);
    s.clock+=dt;
    const float reach=t.speed*dt;
    switch(s.phase){
    case Phase::Waiting:
        out.clip="breath";
        if(const float d=detail::Horizontal(s.position,in.harry);d>1e-5F)
            s.yaw=std::atan2(in.harry[0]-s.position[0],in.harry[2]-s.position[2]);
        break;
    case Phase::Hiding:
        // moveto(hidespot) completes before the 100 uu "arrived" check runs.
        if(detail::Horizontal(s.position,s.hidespot)>1e-3F){out.clip="runnormal";s.clock=0;(void)detail::Toward(s,s.hidespot,reach,out);}
        else{
            out.clip="look";
            if(s.clock>=t.look_seconds)detail::Enter(s,Phase::Lurking);
        }
        break;
    case Phase::Lurking:
        if(s.jump_anim){
            // playanim('tauntjump'); FinishAnim(); then pant and attackHarry.
            s.jump_anim_clock+=dt;
            if(!in.clip_finished&&s.jump_anim_clock<t.jump_anim_max){out.clip="tauntjump";out.loop=false;break;}
            detail::StartChase(s,in);detail::Cue(s,out,Sound::Pant);out.clip="runattackbite";
            break;
        }
        out.clip="sidestep";
        if(s.next_look<=0)s.next_look=t.first_look;
        if(s.clock<s.next_look)break;
        if(!in.sees_harry){s.spotted=false;s.next_look=s.clock+t.look_interval;break;}
        if(!s.spotted)detail::Cue(s,out,Sound::Spot);
        if(!s.spotted&&t.attack_delay>0){s.spotted=true;s.next_look=s.clock+t.attack_delay;break;}
        {
            // if (rand(3) == 0): jump1-3 + tauntjump (needs the clip), else pant now.
            if(detail::Roll(s,3)==0&&in.can_jump){
                s.jump_anim=true;s.jump_anim_clock=0;detail::Cue(s,out,Sound::Jump);out.clip="tauntjump";out.loop=false;
                break;
            }
            detail::StartChase(s,in);detail::Cue(s,out,Sound::Pant);
        }
        break;
    case Phase::Chasing:{
        out.clip="runattackbite";
        s.trail_clock+=dt;
        while(s.trail_clock>=t.trail_interval){
            s.trail_clock-=t.trail_interval;
            if(s.trail.size()>=t.trail_limit){detail::Enter(s,Phase::Retreating);return out;}
            s.trail.push_back(s.position);
        }
        if(detail::Horizontal(s.position,in.harry)<=t.touch_radius){
            out.damage=t.damage;out.beans_dropped=std::min(t.steal,in.harry_beans);detail::Cue(s,out,Sound::Hit);
            detail::Enter(s,Phase::Taunting);
            break;
        }
        if(in.sees_harry)s.last_seen=in.harry;
        else if(detail::Horizontal(s.position,s.last_seen)<t.lost_radius){detail::Enter(s,Phase::Retreating);break;}
        (void)detail::Toward(s,in.sees_harry?in.harry:s.last_seen,reach,out);
        break;}
    case Phase::Taunting:
        // PickupBeans begin: + TimeToTaunt: laugh, loop runnormal, face away.
        out.clip="runnormal";
        if(s.clock<=dt)detail::Cue(s,out,Sound::Laugh);
        detail::FaceAway(s,in.harry);
        if(s.clock>=t.taunt_seconds)detail::Enter(s,Phase::Looting);
        break;
    case Phase::Looting:{
        const Phase leave=s.trail.empty()?Phase::Hiding:Phase::Retreating;
        if(s.taunt_anim){
            // TimeInPickupBeans does not run while tauntass plays.
            s.clock-=dt;s.taunt_anim_clock+=dt;
            if(!in.clip_finished&&s.taunt_anim_clock<t.taunt_anim_max){out.clip="tauntass";out.loop=false;break;}
            s.taunt_anim=false;
        }
        out.clip="runnormal";
        if(s.clock>=t.loot_seconds){detail::Enter(s,leave);break;}
        int nearest=-1;float best=t.loot_radius;
        if(in.loose_beans)for(std::size_t i=0;i<in.loose_beans->size();++i){
            const float d=detail::Horizontal(s.position,(*in.loose_beans)[i]);
            if(d<best){best=d;nearest=static_cast<int>(i);}
        }
        if(nearest<0){
            if(s.can_taunt){
                s.can_taunt=false;s.taunt_anim=true;s.taunt_anim_clock=0;
                detail::FaceAway(s,in.harry);
                out.clip="tauntass";out.loop=false;detail::Cue(s,out,Sound::Taunt);
                break;
            }
            detail::Enter(s,leave);
            break;
        }
        s.can_taunt=true;
        const auto& bean=(*in.loose_beans)[static_cast<std::size_t>(nearest)];
        if(detail::Horizontal(s.position,bean)<=t.touch_radius||detail::Toward(s,bean,reach,out)){
            out.bean_taken=nearest;detail::Cue(s,out,Sound::Pickup);
        }
        break;}
    case Phase::Retreating:
        out.clip="runnormal";
        if(s.trail.empty()){detail::Enter(s,Phase::Hiding);break;}
        s.point_clock+=dt;
        if(s.point_clock>t.point_timeout){  // cut off from its trail: attack again, the trail goes on from here
            auto trail=std::move(s.trail);detail::StartChase(s,in);s.trail=std::move(trail);break;
        }
        if(detail::Toward(s,s.trail.back(),reach,out)){s.trail.pop_back();s.point_clock=0;}
        break;
    case Phase::Defeated:
        out.clip="downbreath";
        break;
    }
    return out;
}

} // namespace hpvr::quest::gnome_ambush
