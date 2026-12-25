#pragma once
// Lev5_fluffy boss controller (Hub5.Fluffy body + three fluffyHead channels).
// No retail script text is reproduced.
//
// Units are Unreal units in the map's own frame (X/Y ground plane, Z up), so the
// authored constants (285 uu bite range, 1000 uu engage range) apply unchanged.
// The scene adapter converts to and from the Quest meters frame.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>

namespace hpvr::quest::fluffy {
using Vec=std::array<float,3>;
inline constexpr unsigned kHeads=3;
inline constexpr unsigned kLeft=0,kMiddle=1,kRight=2;
inline constexpr float kTau=6.283185307179586F;

// Awake/Listening/Attack/... mirror the fluffyHead states. FallingAsleep,
// Sleeping and Waking together are the retail fall_asleep state (bSleeping).
enum class HeadPhase : std::uint8_t { Awake, Listening, Attack, FallingAsleep, Sleeping, Waking, AllAsleep };
enum class BodyPhase : std::uint8_t { Awake, Attacking, Falling, Defeated };
enum class Idle : std::uint8_t { None, Bark, Growl, Blink };

struct Config {
    Vec location{};
    float yaw_units=0;
    // (ListenTime, SleepTime) per L/M/R before the load shuffle. Lev5_fluffy
    // overrides SleepTimeR to 4; the class default is 2.
    std::array<float,kHeads> listen{11,7,4},sleep{20,9,2};
    // fluffyHead.PostBeginPlay seeds _Timer from the head class default
    // before Fluffy assigns and shuffles the pairs.
    std::array<float,kHeads> initial_timer{11,7,4};
    std::array<float,kHeads> cone_degrees{20,12,20};
    // Head controller positions (bones Dummy18/09/22 at load), body local:
    // {forward, right, up}. Stand-ins for headless tests only: the scene
    // adapter (ConfigureFluffyScene) replaces them with the cooked bone sockets.
    std::array<Vec,kHeads> head_offsets{{{100,-105,120},{125,0,135},{100,105,120}}};
    float attack_distance=285,attack_timer=5,engage_distance=1000,cone_back=40;
    // Harry's CollisionRadius was not recovered from the defaults; it only
    // widens the bite/lull range (CR + 285).
    float harry_radius=15;
    float start_sleep=3,wake=1.5F;
    float bite_damage=5;
};
// Animation-driven intervals that the retail code takes from clip lengths and
// notifies. Defaults are conservative stand-ins; the adapter refines them
// from the owned skfluffyAnims clip durations when they are available.
struct Timings {
    float attack_rear=1.2F;    // rear half of fullatttack* at rate 0.5
    float attack_lunge=.6F;    // lunge half at rate 1.0 (after AttackRearFinish)
    float bite_into_lunge=.2F; // AttackDamage notify
    float idle_clip=1.F;       // fullblink (and fullbark/fullgrowl when their own length is unknown)
    float fall=2.5F;           // fullfall
    // skfluffyAnims: fullbark 1.53 s with SoundBark @.25/.5, fullgrowl 2.5 s with SoundGrowl @.1
    // (head-channel notifies -> playSound(BarkSound/SnarlSound)). <0 length: use idle_clip.
    float bark_clip=-1,growl_clip=-1;
    std::array<float,2> bark_notify{.25F,.5F};
    float growl_notify=.1F;
};

struct HeadState {
    HeadPhase phase=HeadPhase::Awake;
    float timer=0,listen=0,sleep=0,elapsed=0;
    Idle idle=Idle::None;
    float idle_left=.25F;
    bool idle_playing=false;
    bool attack_left=true;
};
struct State {
    std::array<HeadState,kHeads> heads{};
    BodyPhase body=BodyPhase::Awake;
    float attack_timer=0,elapsed=0;
    int attacker=-1;
    bool bite_done=false,flute_playing=false,initialized=false;
    std::uint32_t random=0x5eed1f1fU;
};

struct HeadCue { const char* clip="bodybreath"; float seconds=0; bool loop=true; };
struct Step {
    std::array<HeadCue,kHeads> heads{};
    const char* body_clip="bodybreath";
    float body_seconds=0;
    bool body_loop=true;
    int attack_head=-1;           // attack started this step
    const char* attack_clip=nullptr;
    int bite_head=-1;             // AttackDamage notify fired (bite sound)
    float damage=0;               // TakeDamage(5,'FluffyBite') if Harry was in the cone
    std::array<bool,kHeads> fell_asleep{},woke{},pant{};
    std::array<bool,kHeads> bark{},growl{}; // idle SoundBark / SoundGrowl notifies fired this step
    bool fall_started=false;      // falls_over2 sound + VR haptics (retail ShakeView)
    bool defeated=false;          // collision off, destroy BlockPlayers, TriggerEvent FluffySleep
};
struct PlayResult {
    bool lulled=false;            // FluffyFlute sound + FluteSleepFX, else flute_song_miss + FluteNoteFX
    int head=-1;
    Vec wind_target{};            // FluteWind moves to the lulled head
};
struct HudBar { float fill=0; bool asleep=false; unsigned head=0; };

inline float Radians(float units){return units*kTau/65536.F;}
inline Vec Forward(const Config& c){const float y=Radians(c.yaw_units);return {std::cos(y),std::sin(y),0};}
inline Vec Right(const Config& c){const float y=Radians(c.yaw_units);return {-std::sin(y),std::cos(y),0};}
inline float Dot2(const Vec& a,const Vec& b){return a[0]*b[0]+a[1]*b[1];}
inline float Size2(const Vec& a){return std::hypot(a[0],a[1]);}
inline Vec Sub(const Vec& a,const Vec& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline bool Finite(const Vec& v){return std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x)&&std::abs(x)<1.e6F;});}
inline bool Valid(const Config& c){
    if(!Finite(c.location)||!std::isfinite(c.yaw_units))return false;
    for(unsigned i=0;i<kHeads;++i){
        if(!(c.listen[i]>0&&c.listen[i]<=600&&c.sleep[i]>0&&c.sleep[i]<=600))return false;
        if(!(c.initial_timer[i]>=0&&c.initial_timer[i]<=600))return false;
        if(!(c.cone_degrees[i]>0&&c.cone_degrees[i]<90)||!Finite(c.head_offsets[i]))return false;
    }
    return c.attack_distance>0&&c.attack_distance<10000&&c.attack_timer>0&&c.attack_timer<600&&
        c.engage_distance>0&&c.harry_radius>=0&&c.harry_radius<1000&&c.start_sleep>=0&&c.wake>=0&&
        std::isfinite(c.cone_back)&&c.bite_damage>=0&&c.bite_damage<1000;
}
inline Vec HeadLocation(const Config& c,unsigned head){
    const auto f=Forward(c),r=Right(c);const auto& o=c.head_offsets[head%kHeads];
    return {c.location[0]+f[0]*o[0]+r[0]*o[1],c.location[1]+f[1]*o[0]+r[1]*o[1],c.location[2]+o[2]};
}
// Head point projected onto the plane through the dog's origin that is
// perpendicular to its forward axis: picking is by lateral position only.
inline Vec ProjectedHead(const Config& c,unsigned head){
    const auto f=Forward(c),h=HeadLocation(c,head);const float along=Dot2(Sub(h,c.location),f);
    return {h[0]-f[0]*along,h[1]-f[1]*along,h[2]};
}
inline unsigned ClosestHead(const Config& c,const Vec& harry){
    unsigned best=0;float distance=100000;
    for(unsigned h=0;h<kHeads;++h){const float d=Size2(Sub(ProjectedHead(c,h),harry));if(d<distance){distance=d;best=h;}}
    return best;
}
// Body PlayerAttackable: inside 1000 uu (2D) and less than CR+285+5 ahead
// along the dog's forward axis (a signed test, so behind also counts).
inline bool PlayerAttackable(const Config& c,const Vec& harry){
    const auto d=Sub(harry,c.location);
    return Size2(d)<c.engage_distance&&Dot2(Forward(c),d)<c.harry_radius+c.attack_distance+5;
}
// Head PlayerAttackableByHead: 2D range from the projected head and a
// half-angle cone measured from a point cone_back uu behind it.
inline bool AttackableByHead(const Config& c,unsigned head,const Vec& harry){
    const auto f=Forward(c),p=ProjectedHead(c,head);
    const Vec apex{p[0]-f[0]*c.cone_back,p[1]-f[1]*c.cone_back,p[2]};
    const Vec ray{harry[0]-apex[0],harry[1]-apex[1],0};const float length=Size2(ray);
    if(length<1.e-4F)return false;
    const float cosine=Dot2(ray,f)/length;
    return cosine>std::cos(c.cone_degrees[head%kHeads]*kTau/360.F)&&Size2(Sub(harry,p))<c.harry_radius+c.attack_distance;
}
inline bool Sleeping(const HeadState& h){return h.phase==HeadPhase::FallingAsleep||h.phase==HeadPhase::Sleeping||h.phase==HeadPhase::Waking;}
inline bool PlayingTo(const State& s,const Config& c,unsigned head,const Vec& harry){
    return s.flute_playing&&ClosestHead(c,harry)==head&&PlayerAttackable(c,harry);
}
inline float Random(State& s){s.random^=s.random<<13;s.random^=s.random>>17;s.random^=s.random<<5;return float(s.random>>8)*(1.F/16777216.F);}
inline unsigned Rand3(State& s){return std::min(2U,static_cast<unsigned>(Random(s)*3.F));}

inline bool Initialize(State& s,const Config& c,std::uint32_t seed){
    if(!Valid(c))return false;
    s={};s.random=(seed*0x9e3779b9U)^0x5eed1f1fU;if(!s.random)s.random=0x5eed1f1fU;
    for(unsigned i=0;i<4;++i)(void)Random(s);
    // Every load gives each head a random (Listen, Sleep) pair; pairs stay together.
    std::array<int,kHeads> slot{-1,-1,-1};
    for(unsigned i=0;i<kHeads;++i){unsigned j=Rand3(s);
        for(unsigned tries=0;slot[j]>=0&&tries<64;++tries)j=Rand3(s);
        while(slot[j]>=0)j=(j+1)%kHeads;
        slot[j]=static_cast<int>(i);}
    for(unsigned i=0;i<kHeads;++i){
        auto& h=s.heads[i];const auto from=static_cast<unsigned>(slot[i]);
        h.listen=c.listen[from];h.sleep=c.sleep[from];h.timer=c.initial_timer[i];h.phase=HeadPhase::Awake;
    }
    s.initialized=true;return true;
}

inline PlayResult PlayFlute(State& s,const Config& c,const Vec& harry){
    PlayResult out;
    if(!s.initialized||!Valid(c)||!Finite(harry))return out;
    s.flute_playing=true;
    if(s.body==BodyPhase::Falling||s.body==BodyPhase::Defeated)return out;
    const auto faced=ClosestHead(c,harry);
    if(AttackableByHead(c,faced,harry)){
        auto& h=s.heads[faced];
        if(h.phase==HeadPhase::Awake){h.phase=HeadPhase::Listening;h.elapsed=0;h.idle_playing=false;h.idle_left=.25F;}
        out.lulled=true;out.head=static_cast<int>(faced);out.wind_target=HeadLocation(c,faced);
    }
    return out;
}
// Returns the heads that went back to awake (each pants on entry).
inline std::array<bool,kHeads> StopFlute(State& s){
    std::array<bool,kHeads> woke{};
    s.flute_playing=false;
    for(unsigned i=0;i<kHeads;++i)if(s.heads[i].phase==HeadPhase::Listening){
        auto& h=s.heads[i];h.phase=HeadPhase::Awake;h.elapsed=0;h.idle_playing=false;h.idle_left=.25F;woke[i]=true;
    }
    return woke;
}

inline const char* IdleClip(Idle idle){
    switch(idle){case Idle::Bark:return "fullbark";case Idle::Growl:return "fullgrowl";case Idle::Blink:return "fullblink";default:return "bodybreath";}
}
inline const char* AttackClip(unsigned head,bool left){
    static constexpr std::array<std::array<const char*,2>,kHeads> clips{{
        {"fullatttackleft2","fullatttackleft"},{"fullatttackmid","fullatttackmid"},{"fullatttackright","fullatttackright2"}}};
    return clips[head%kHeads][left?0:1];
}
inline HeadCue Cue(const HeadState& h,unsigned index){
    HeadCue cue;cue.seconds=h.elapsed;
    switch(h.phase){
    case HeadPhase::Awake:case HeadPhase::Listening:
        cue.clip=h.idle_playing?IdleClip(h.idle):"bodybreath";cue.loop=!h.idle_playing;break;
    case HeadPhase::Attack:cue.clip=AttackClip(index,h.attack_left);cue.loop=false;break;
    // Retail plays the left head's fall-asleep clip on every head channel.
    case HeadPhase::FallingAsleep:cue.clip="headlfallasleep";cue.loop=false;break;
    case HeadPhase::Sleeping:cue.clip="fullsleep";cue.loop=true;break;
    case HeadPhase::Waking:cue.clip="fullwake";cue.loop=false;break;
    case HeadPhase::AllAsleep:cue.clip="fullonground";cue.loop=true;break;
    }
    return cue;
}
inline void Present(const State& s,Step& out){
    for(unsigned i=0;i<kHeads;++i)out.heads[i]=Cue(s.heads[i],i);
    out.body_seconds=s.elapsed;
    switch(s.body){
    case BodyPhase::Awake:out.body_clip="bodybreath";out.body_loop=true;break;
    case BodyPhase::Attacking:out.body_clip=AttackClip(static_cast<unsigned>(std::max(0,s.attacker)),s.heads[static_cast<unsigned>(std::max(0,s.attacker))].attack_left);out.body_loop=false;break;
    case BodyPhase::Falling:out.body_clip="fullfall";out.body_loop=false;break;
    case BodyPhase::Defeated:out.body_clip="fullonground";out.body_loop=true;break;
    }
}
inline void EnterAwake(HeadState& h,unsigned i,Step& out){h.phase=HeadPhase::Awake;h.elapsed=0;h.idle_playing=false;h.idle_left=.25F;out.pant[i]=true;}
inline void EnterFallAsleep(HeadState& h,unsigned i,Step& out){h.phase=HeadPhase::FallingAsleep;h.timer=0;h.elapsed=0;h.idle_playing=false;out.fell_asleep[i]=true;}
inline bool StartAttack(State& s,const Config& c,unsigned head,const Vec& harry,Step& out){
    auto& h=s.heads[head];
    if(Sleeping(h)||h.phase==HeadPhase::AllAsleep)return false;
    // Side is taken in the head's frame (body yaw); it ignores bCanAttack.
    h.attack_left=Dot2(Sub(harry,HeadLocation(c,head)),Right(c))<0;
    h.phase=HeadPhase::Attack;h.elapsed=0;h.idle_playing=false;
    s.body=BodyPhase::Attacking;s.elapsed=0;s.attacker=static_cast<int>(head);s.bite_done=false;
    out.attack_head=static_cast<int>(head);out.attack_clip=AttackClip(head,h.attack_left);
    return true;
}
inline void Duration(float& v,float fallback){if(!std::isfinite(v)||v<0||v>60)v=fallback;}
inline Timings Sanitized(Timings t){
    Duration(t.attack_rear,1.2F);Duration(t.attack_lunge,.6F);Duration(t.bite_into_lunge,.2F);
    Duration(t.idle_clip,1.F);Duration(t.fall,2.5F);t.bite_into_lunge=std::min(t.bite_into_lunge,t.attack_lunge);
    if(!(t.bark_clip>0&&t.bark_clip<=60))t.bark_clip=t.idle_clip;
    if(!(t.growl_clip>0&&t.growl_clip<=60))t.growl_clip=t.idle_clip;
    for(auto& f:t.bark_notify)if(!(f>=0&&f<=1))f=-1;
    if(!(t.growl_notify>=0&&t.growl_notify<=1))t.growl_notify=-1;
    return t;
}

inline Step Advance(State& s,const Config& c,const Timings& raw,const Vec& harry,float seconds){
    Step out;
    if(!s.initialized||!Valid(c)||!Finite(harry)||!std::isfinite(seconds)||seconds<=0){Present(s,out);return out;}
    const auto t=Sanitized(raw);
    float remaining=std::min(seconds,.25F);
    while(remaining>1.e-6F){
        const float dt=std::min(remaining,.01F);remaining-=dt;
        // Body.
        switch(s.body){
        case BodyPhase::Awake:{
            // Drives the looping bodybreath clip between attacks.
            s.elapsed+=dt;
            if(PlayerAttackable(c,harry))s.attack_timer-=dt;
            // The timer starts at 0, so retail lunges once on the first tick.
            // That first attack is harmless because Harry is far away.
            if(s.attack_timer<=0)
                s.attack_timer=StartAttack(s,c,ClosestHead(c,harry),harry,out)?c.attack_timer:c.attack_timer/3;
            if(s.body==BodyPhase::Awake&&std::all_of(s.heads.begin(),s.heads.end(),Sleeping)){
                s.body=BodyPhase::Falling;s.elapsed=0;out.fall_started=true;
                for(auto& h:s.heads){h.phase=HeadPhase::AllAsleep;h.elapsed=0;}
            }
            break;}
        case BodyPhase::Attacking:{
            s.elapsed+=dt;const auto a=static_cast<unsigned>(std::max(0,s.attacker));
            auto& h=s.heads[a];
            // AttackDamage is a notify on the head's own attack track; a head
            // that fell asleep mid-lunge no longer plays it.
            if(!s.bite_done&&s.elapsed>=t.attack_rear+t.bite_into_lunge){
                s.bite_done=true;
                if(h.phase==HeadPhase::Attack){out.bite_head=static_cast<int>(a);if(AttackableByHead(c,a,harry))out.damage+=c.bite_damage;}
            }
            if(s.elapsed>=t.attack_rear+t.attack_lunge){
                s.body=BodyPhase::Awake;s.elapsed=0;s.attacker=-1;
                if(h.phase==HeadPhase::Attack){
                    if(PlayingTo(s,c,a,harry)){h.phase=HeadPhase::Listening;h.elapsed=0;h.idle_playing=false;h.idle_left=.25F;}
                    else EnterAwake(h,a,out);
                }
            }
            break;}
        case BodyPhase::Falling:
            s.elapsed+=dt;
            if(s.elapsed>=t.fall){s.body=BodyPhase::Defeated;s.elapsed=0;out.defeated=true;}
            break;
        case BodyPhase::Defeated:s.elapsed+=dt;break;
        }
        // Heads.
        for(unsigned i=0;i<kHeads;++i){
            auto& h=s.heads[i];h.elapsed+=dt;
            const auto length=[&](Idle idle){return idle==Idle::Bark?t.bark_clip:idle==Idle::Growl?t.growl_clip:t.idle_clip;};
            const auto idle=[&](bool full){
                if(h.idle_playing){
                    // Head-channel notifies of the idle clip (SoundBark / SoundGrowl).
                    const float clip=length(h.idle),before=clip-h.idle_left,after=before+dt;
                    const auto crossed=[&](float mark){return mark>=0&&before<mark*clip&&after>=mark*clip;};
                    if(h.idle==Idle::Bark)for(const float mark:t.bark_notify)out.bark[i]=out.bark[i]||crossed(mark);
                    if(h.idle==Idle::Growl)out.growl[i]=out.growl[i]||crossed(t.growl_notify);
                    h.idle_left-=dt;if(h.idle_left<=0){h.idle_playing=false;h.idle_left=.25F;}return;}
                h.idle_left-=dt;if(h.idle_left>0)return;
                h.idle=Idle::None;
                if(full){if(Random(s)<.0666F)h.idle=Idle::Bark;else if(Random(s)<.1F)h.idle=Idle::Growl;else if(Random(s)<.25F)h.idle=Idle::Blink;}
                else if(Random(s)<.25F)h.idle=Idle::Blink;
                if(h.idle==Idle::None)h.idle_left=.25F;else{h.idle_playing=true;h.idle_left=length(h.idle);}
            };
            switch(h.phase){
            case HeadPhase::Awake:
                // Recovery runs at a quarter of real time and only clamps from above.
                h.timer+=dt/4;if(h.timer>=h.listen)h.timer=h.listen;idle(true);break;
            case HeadPhase::Listening:
                h.timer-=dt;if(h.timer<=0)EnterFallAsleep(h,i,out);else idle(false);break;
            case HeadPhase::Attack:
                if(PlayingTo(s,c,i,harry)){h.timer-=dt;if(h.timer<=0)EnterFallAsleep(h,i,out);}
                break;
            case HeadPhase::FallingAsleep:
                if(h.elapsed>=c.start_sleep){h.phase=HeadPhase::Sleeping;h.elapsed=0;}break;
            case HeadPhase::Sleeping:case HeadPhase::Waking:
                // Playing to a sleeping head keeps it asleep longer.
                if(PlayingTo(s,c,i,harry))h.timer=std::max(0.F,h.timer-dt);else h.timer=std::min(h.sleep,h.timer+dt);
                if(h.phase==HeadPhase::Sleeping&&h.timer>=h.sleep){h.phase=HeadPhase::Waking;h.elapsed=0;}
                else if(h.phase==HeadPhase::Waking&&h.elapsed>=c.wake){h.timer=h.listen;EnterAwake(h,i,out);out.woke[i]=true;}
                break;
            case HeadPhase::AllAsleep:break;
            }
        }
    }
    Present(s,out);return out;
}

// Retail HUD: GetSpecialHealth(2) left, (1) centre, (0) right. Fill is
// _Timer/ListenTime awake or _Timer/SleepTime asleep. The raw value can start
// above 1 (initial timer); the VR bar clamps.
inline std::array<HudBar,kHeads> HudBars(const State& s){
    std::array<HudBar,kHeads> bars{};
    for(unsigned slot=0;slot<kHeads;++slot){
        const unsigned i=kHeads-1-slot;const auto& h=s.heads[i];
        const bool asleep=Sleeping(h)||h.phase==HeadPhase::AllAsleep;
        const float denominator=asleep?h.sleep:h.listen;
        bars[slot]={denominator>0?std::clamp(h.timer/denominator,0.F,1.F):0.F,asleep,i};
    }
    return bars;
}
inline bool Defeated(const State& s){return s.body==BodyPhase::Falling||s.body==BodyPhase::Defeated;}

// Savegame restore keeps the shuffled pairs (retail shuffles only on a fresh load).
inline std::string Serialize(const State& s){
    std::ostringstream out;out.precision(9);
    out<<"fluffy1 "<<s.initialized<<' '<<unsigned(s.body)<<' '<<s.attack_timer<<' '<<s.elapsed<<' '<<s.attacker<<' '<<s.bite_done<<' '<<s.random;
    for(const auto& h:s.heads)out<<' '<<unsigned(h.phase)<<' '<<h.timer<<' '<<h.listen<<' '<<h.sleep<<' '<<h.elapsed<<' '<<h.attack_left;
    return out.str();
}
// Transactional. The flute is never restored as playing.
inline bool Restore(State& s,std::string_view text){
    if(text.size()>1024)return false;
    std::istringstream in{std::string(text)};std::string magic;State r;unsigned body=0;
    in>>magic>>r.initialized>>body>>r.attack_timer>>r.elapsed>>r.attacker>>r.bite_done>>r.random;
    if(!in||magic!="fluffy1"||body>unsigned(BodyPhase::Defeated)||r.attacker<-1||r.attacker>2||!r.random)return false;
    r.body=static_cast<BodyPhase>(body);
    for(auto& h:r.heads){
        unsigned phase=0;in>>phase>>h.timer>>h.listen>>h.sleep>>h.elapsed>>h.attack_left;
        if(!in||phase>unsigned(HeadPhase::AllAsleep)||!std::isfinite(h.timer)||!(h.listen>0&&h.listen<=600)||
           !(h.sleep>0&&h.sleep<=600)||!std::isfinite(h.elapsed)||h.timer<0||h.timer>600)return false;
        h.phase=static_cast<HeadPhase>(phase);
        if(h.phase==HeadPhase::Listening)h.phase=HeadPhase::Awake;
    }
    if(!std::isfinite(r.attack_timer)||!std::isfinite(r.elapsed)||(r.body==BodyPhase::Attacking&&r.attacker<0))return false;
    std::string extra;if(in>>extra)return false;
    s=r;return true;
}
} // namespace hpvr::quest::fluffy
