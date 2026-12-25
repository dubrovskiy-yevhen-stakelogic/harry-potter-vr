#pragma once

// Hub5.BossQuirrel, the Lev5_Final Voldemort fight. Voldemort strafes around
// the Mirror of Erised on a ring of slots, fires volleys of straight spells
// and (phase two) homing tracking spells. He is only hurt by a reflected
// straight spell or by a column toppled onto him: 80 health, 10 per hit.
#include "hpvr/quest_final_spells.h"

#include <string>
#include <vector>

namespace hpvr::quest::finale {

enum class BossState : std::uint8_t {Idle,Pause,Run,Attack,HitByColumn,Dead,HarryDead};

enum class BossActionKind : std::uint8_t {
    Speech,Emote,Sound,Anim,ShootStraight,ShootTracking,CirclingFx,LobFx,FireBalls,
    HousePoints,Defeated,PhaseCheck,Decide,ToPause,Restart
};
struct BossAction {
    float at=0;
    BossActionKind kind=BossActionKind::Anim;
    std::string name;
    int value=0;
};

struct BossConfig {
    Vec3 mirror{},radius_nav{},start{};
    int num_columns=6,points_between_columns=1;
    float ground_speed=150,walk_anim_rate=1.6F;
    int health=80;
    float hit_anim_seconds=1.0F,cast2_anim_seconds=1.0F,emote_seconds=1.0F;
    // baseWand.ProjectileFire: CalcDrawOffset (BossQuirrel EyeHeight 45) + FireOffset -50.
    Vec3 muzzle_offset{0,0,45-50};
    float stop_distance=120;
    std::string defeated_event="GotoStoryBook";
    std::string midgame_event;        // EventToSendAtMidGameTag, unset in the owned map
};

struct BossEvents {
    std::vector<VoldSpell> spells;
    std::vector<std::string> speech;  // dialog ids (AllDialog)
    std::vector<std::string> emotes;  // emote ids (AllEmote)
    std::vector<std::string> sounds;  // HPSounds identities
    std::vector<std::string> anims;
    std::vector<std::string> triggers;
    unsigned circling_fx=0,lob_fx=0,fireballs=0,house_points=0;
    std::vector<Vec3> fireball_directions;
    bool phase_two_started=false;     // scene disintegrates every Hub5Column
    bool defeated=false;
};

struct Boss {
    BossConfig config;
    BossState state=BossState::Idle;
    Vec3 position{};
    int facing_yaw=0;
    int yaw_to_first_column=0,slots=12,columns_left=6;
    float run_radius=206,yaw_rate=0;  // rotation units per second
    int current_yaw=0,destination_yaw=0;
    bool clockwise=false,phase_one=true,last_shot_tracking=false,was_just_shooting=true,did_first_talk=false;
    int health=80;
    float pause_time=0,pause_tick=0,clock=0,level_time=0;
    float last_speech=-1000,last_harry_hurt=-1000;
    std::vector<BossAction> script;
    std::size_t next_action=0;
    unsigned cast_speech=0,cast_emote=0,hurt_sfx=0,hurt_speech=0,hurt_harry=0;
    std::string walk_anim="Breathe";
};

inline const std::array<const char*,9> kCastSpeech{"147QuirrelMisc2","BlankVoldermort1","147Voldermort22","BlankVoldermort2",
    "147Voldermort23","BlankVoldermort3","147Voldermort21","BlankVoldermort4","147Voldermort16"};
inline const std::array<const char*,6> kCastEmotes{"EmotiveVoldermort1","EmotiveVoldermort3","EmotiveVoldermort4",
    "EmotiveVoldermort5","EmotiveVoldermort7","EmotiveVoldermort9"};
inline const std::array<const char*,9> kHurtHarryEmotes{"EmotiveVoldermort10","EmotiveVoldermort35","EmotiveVoldermort19",
    "EmotiveVoldermort36","EmotiveVoldermort20","EmotiveVoldermort21","EmotiveVoldermort37","EmotiveVoldermort22","EmotiveVoldermort38"};
// Even slots were commented out in retail (troll placeholders): they stay silent.
inline const std::array<const char*,16> kGetsHurtSfx{"","EmotiveVoldermort2","","EmotiveVoldermort6","","EmotiveVoldermort8","",
    "EmotiveVoldermort11","","EmotiveVoldermort12","EmotiveVoldermort13","EmotiveVoldermort14","EmotiveVoldermort15",
    "EmotiveVoldermort16","EmotiveVoldermort17","EmotiveVoldermort18"};
inline const std::array<const char*,3> kGetsHurtSpeech{"147Voldemort5","147Voldermort16","147Voldermort21"};
inline constexpr const char* kFirstTalk="147Voldermort22";
inline constexpr const char* kDieSpeech="147Voldermort31";

inline bool InitializeBoss(Boss& b,const BossConfig& c){
    if(!Finite(c.mirror)||!Finite(c.radius_nav)||!Finite(c.start)||c.num_columns<=0||c.num_columns>32||
        c.points_between_columns<0||c.points_between_columns>8||!(c.ground_speed>0)||c.health<=0)return false;
    b=Boss{};b.config=c;b.health=c.health;
    const Vec3 v=Flat(Sub(c.radius_nav,c.mirror));
    b.run_radius=Length(v);if(b.run_radius<1)return false;
    b.yaw_to_first_column=YawOf(v);
    b.yaw_rate=c.ground_speed*kFullTurn/(2*kPi*b.run_radius);
    b.slots=(c.points_between_columns+1)*c.num_columns;b.columns_left=c.num_columns;
    const Vec3 dir=Normal(Flat(Sub(c.start,c.mirror)));
    b.position=Add(c.mirror,Scale(dir,b.run_radius));b.position[2]=c.start[2];
    b.current_yaw=YawOf(Sub(b.position,c.mirror));
    return true;
}

inline float BossHealthFraction(const Boss& b){return static_cast<float>(b.health)/static_cast<float>(b.config.health);}

// FindYawToHarry: choose the slot beside Harry, preferring a column slot when
// Voldemort stands in the open and an open slot when he stands at a column.
inline int FindYawToHarry(const Boss& b,const Vec3& harry){
    const int n=b.slots,period=b.config.points_between_columns+1;
    const float step=static_cast<float>(kFullTurn)/static_cast<float>(n);
    const int harry_rel=WrapYaw(YawOf(Sub(harry,b.config.mirror))-b.yaw_to_first_column);
    int i1=static_cast<int>(static_cast<float>(harry_rel)+step/2);
    i1=static_cast<int>(static_cast<float>(i1)/step)%n;
    int i2=static_cast<int>(static_cast<float>(WrapYaw(YawOf(Sub(b.position,b.config.mirror))-b.yaw_to_first_column))+step/2);
    i2=static_cast<int>(static_cast<float>(i2)/step)%n;
    const bool harry_left=(i1-i2+n)%n<n/2;
    const bool vold_at_column=i2%period==0,harry_at_column=i1%period==0;
    int i=i1;
    if(vold_at_column==harry_at_column)i=harry_left?(i1-1+n)%n:(i1+1)%n;
    return WrapYaw(static_cast<std::int64_t>(static_cast<float>(i)*step)+b.yaw_to_first_column);
}

inline void BeginScript(Boss& b,BossState s){b.state=s;b.script.clear();b.next_action=0;b.clock=0;}
inline void Push(Boss& b,float at,BossActionKind k,std::string name={},int value=0){b.script.push_back({at,k,std::move(name),value});}

inline void EnterPause(Boss& b){b.state=BossState::Pause;b.pause_tick=0;b.script.clear();b.walk_anim="Breathe";}

inline void PlayCastSpeech(Boss& b,BossEvents& e){
    if(b.level_time-b.last_speech<4)return;
    b.last_speech=b.level_time;e.speech.emplace_back(kCastSpeech[b.cast_speech]);
    b.cast_speech=(b.cast_speech+1)%kCastSpeech.size();
}

inline void EnterAttack(Boss& b,Rng& rng,BossEvents& e){
    BeginScript(b,BossState::Attack);b.walk_anim="Breathe";
    if(rng.Frand()<.2F)PlayCastSpeech(b,e);
    float t=0;
    if(b.phase_one||b.last_shot_tracking){
        b.last_shot_tracking=false;
        for(int volley=b.phase_one?1:2;volley>0;--volley){
            const float wear=(1-BossHealthFraction(b))*3;
            const int shots=b.phase_one?static_cast<int>(3+static_cast<float>(rng.Rand(2))+wear):static_cast<int>(4+wear);
            if(!b.phase_one){
                if(volley==1){
                    Push(b,t,BossActionKind::Anim,"cast2");t+=.5F;
                    Push(b,t,BossActionKind::Sound,"hub3_sfx.wind_violent_burst1");Push(b,t,BossActionKind::CirclingFx);
                    t+=std::max(0.F,b.config.cast2_anim_seconds-.5F);
                }else t+=1;
            }
            float pause=1.1F;
            for(int shot=0;shot<shots;++shot){
                float timer=pause;
                Push(b,t,BossActionKind::Anim,"cast");
                if(shot>0&&rng.Frand()<.25F)Push(b,t,BossActionKind::Emote);
                if(timer<.8F){t+=timer-.4F;timer=.4F;}else{t+=.4F;timer-=.4F;}
                Push(b,t,BossActionKind::ShootStraight);
                t+=timer;pause=std::max(.4F,pause*.875F);
            }
        }
        b.pause_time=b.phase_one?2.F:.5F;
    }else{
        b.last_shot_tracking=true;t=.505F;
        Push(b,t,BossActionKind::Anim,"cast");t+=.4F;
        Push(b,t,BossActionKind::ShootTracking,{},-kFullTurn/12+rng.Rand(kFullTurn/6));
        b.pause_time=2;
    }
    Push(b,t,BossActionKind::ToPause);
}

inline void Decide(Boss& b,const Vec3& harry,Rng& rng,BossEvents& e){
    if(b.was_just_shooting){
        b.was_just_shooting=false;b.destination_yaw=FindYawToHarry(b,harry);
        if(!b.did_first_talk){b.last_speech=b.level_time;e.speech.emplace_back(kFirstTalk);}
        else if(rng.Frand()<.2F)PlayCastSpeech(b,e);
        b.did_first_talk=true;
        b.state=BossState::Run;b.script.clear();
        b.clockwise=WrapYaw(b.destination_yaw-b.current_yaw)<32768;
    }else{b.was_just_shooting=true;EnterAttack(b,rng,e);}
}

inline void StartPhaseTwo(Boss& b,BossEvents& e){
    if(!b.phase_one)return;
    b.phase_one=false;e.phase_two_started=true;
    if(!b.config.midgame_event.empty())e.triggers.push_back(b.config.midgame_event);
}

inline void EnterDead(Boss& b){
    BeginScript(b,BossState::Dead);
    using K=BossActionKind;
    Push(b,0,K::HousePoints,{},60);Push(b,0,K::Anim,"die");Push(b,0,K::CirclingFx);
    Push(b,0,K::Sound,"hub3_sfx.wind_violent_burst1");Push(b,0,K::LobFx);
    struct Beat{float at;int fireballs,circling;const char* sound;};
    // Scripted ~10 s death burst. The defeat event fires 2 s in, so the
    // storybook cutscene starts while the burst continues.
    const std::array<Beat,7> beats{{{1,0,1,"hub5_sfx.troll_smasher"},{2,1,1,"hub3_sfx.wind_violent_burst1"},
        {3,2,1,"hub5_sfx.troll_smasher"},{4,3,2,"hub3_sfx.wind_violent_burst1"},{5,3,2,"hub5_sfx.troll_smasher"},
        {6,4,2,"hub5_sfx.rock_breaking"},{7,4,3,"hub3_sfx.wind_violent_burst1"}}};
    Push(b,.5F,K::LobFx);
    for(const auto& beat:beats){
        if(beat.at==2)Push(b,2,K::Defeated);
        if(beat.at==1)Push(b,1,K::Sound,"hub2_sfx.fireplace_flare");
        if(beat.fireballs)Push(b,beat.at,K::FireBalls,{},beat.fireballs);
        Push(b,beat.at,K::CirclingFx,{},beat.circling);Push(b,beat.at,K::Sound,beat.sound);
        Push(b,beat.at,K::LobFx);Push(b,beat.at+.5F,K::LobFx);
    }
    Push(b,7.7F,K::LobFx);Push(b,7.9F,K::Sound,"hub5_sfx.troll_smasher");Push(b,7.9F,K::FireBalls,{},3);
    Push(b,8.9F,K::FireBalls,{},1);Push(b,8.9F,K::Sound,"hub5_sfx.rock_breaking");
    for(float t:{8.9F,9.0F,9.1F,9.2F})Push(b,t,K::LobFx);
    Push(b,9.2F,K::Sound,"hub5_sfx.voldemart_fire2");Push(b,9.2F,K::FireBalls,{},10);
    for(float t:{9.2F,9.3F,9.4F,9.5F,9.6F})Push(b,t,K::LobFx);
}

inline void EnterHarryDead(Boss& b){
    BeginScript(b,BossState::HarryDead);
    using K=BossActionKind;const float d=b.config.emote_seconds;
    Push(b,0,K::Anim,"mad");Push(b,0,K::Emote,"EmotiveVoldermort37");
    Push(b,1.5F,K::Anim,"cast2");Push(b,1.5F,K::Emote,"EmotiveVoldermort35");
    for(int i=0;i<4;++i){Push(b,1.5F+.25F*static_cast<float>(i),K::Sound,"hub3_sfx.wind_violent_burst1");Push(b,1.5F+.25F*static_cast<float>(i),K::CirclingFx);}
    const float t36=1.5F+.75F+std::max(0.F,d-.75F);
    Push(b,t36,K::Emote,"EmotiveVoldermort36");Push(b,t36+d+.25F,K::Restart);
}

inline void EnterHit(Boss& b,BossEvents& e){
    BeginScript(b,BossState::HitByColumn);
    using K=BossActionKind;
    b.health-=10;
    if(b.health<=0){e.speech.emplace_back(kDieSpeech);EnterDead(b);return;}
    e.anims.emplace_back("hit");
    if(*kGetsHurtSfx[b.hurt_sfx])e.emotes.emplace_back(kGetsHurtSfx[b.hurt_sfx]);
    b.hurt_sfx=(b.hurt_sfx+1)%kGetsHurtSfx.size();
    Push(b,1.75F,K::Speech,"hurt");
    const float end=std::max(1.75F,b.config.hit_anim_seconds)+1;
    Push(b,end,K::PhaseCheck);Push(b,end,K::Decide);
}

inline void TriggerBoss(Boss& b){
    if(b.state==BossState::Dead||b.state==BossState::HarryDead)return;
    if(b.state==BossState::Idle){EnterPause(b);return;}
    b.state=BossState::Idle;b.script.clear();
}

// A spell touches Voldemort. Only a straight bolt no longer owned by him
// (cleared by the mirror) counts, and not while he is already reeling.
// Deviation: retail would also restart the hit state after death; the port
// ignores hits once he is dead.
inline bool BossTakeSpell(Boss& b,const VoldSpell& s,BossEvents& e){
    if(s.kind!=VoldSpellKind::Straight||s.from_boss)return false;
    if(b.state==BossState::Dead||b.state==BossState::Idle)return true;
    if(b.state!=BossState::HitByColumn)EnterHit(b,e);
    return true;
}
// Column.isFalling timer -> HandleHitByColumn (re-enters even mid-hit, as retail).
inline void BossHitByColumn(Boss& b,BossEvents& e){
    if(b.state==BossState::Dead||b.state==BossState::Idle)return;
    EnterHit(b,e);
}
inline void BossColumnDestroyed(Boss& b,BossEvents& e){
    --b.columns_left;
    if(b.columns_left<=0&&b.phase_one)StartPhaseTwo(b,e);
}
inline void BossHarryHurt(Boss& b,bool killed,Rng& rng,BossEvents& e){
    if(b.state==BossState::Dead)return;
    if(killed){EnterHarryDead(b);return;}
    if(b.level_time-b.last_harry_hurt>2&&rng.Frand()<.5F){
        b.last_speech=b.last_harry_hurt=b.level_time;
        e.emotes.emplace_back(kHurtHarryEmotes[b.hurt_harry]);b.hurt_harry=(b.hurt_harry+1)%kHurtHarryEmotes.size();
    }
}

inline Vec3 BossMuzzle(const Boss& b){return Add(b.position,RotateByRotator(b.config.muzzle_offset,0,b.facing_yaw,0));}

inline void RunAction(Boss& b,const BossAction& a,const Vec3& harry,bool harry_dead,Rng& rng,BossEvents& e){
    using K=BossActionKind;
    switch(a.kind){
    case K::Speech:
        if(a.name=="hurt"){
            if(rng.Frand()<.5F&&b.level_time-b.last_speech>=4){
                b.last_speech=b.level_time;e.speech.emplace_back(kGetsHurtSpeech[b.hurt_speech]);
                b.hurt_speech=(b.hurt_speech+1)%kGetsHurtSpeech.size();
            }
        }else e.speech.push_back(a.name);
        break;
    case K::Emote:
        if(!a.name.empty())e.emotes.push_back(a.name);
        else{e.emotes.emplace_back(kCastEmotes[b.cast_emote]);b.cast_emote=(b.cast_emote+1)%kCastEmotes.size();}
        break;
    case K::Sound:e.sounds.push_back(a.name);break;
    case K::Anim:if(a.name!="cast"||!harry_dead)e.anims.push_back(a.name);break;
    case K::ShootStraight:
        // Cast along Rotation: yaw at Harry, pitch 0 (Tick flattens the aim),
        // so a mirror reflection returns level and can reach Voldemort.
        if(!harry_dead){(void)harry;e.spells.push_back(CastStraight(BossMuzzle(b),YawVector(b.facing_yaw),false));}
        break;
    case K::ShootTracking:e.spells.push_back(CastTracking(BossMuzzle(b),b.facing_yaw+a.value,0));break;
    case K::CirclingFx:e.circling_fx+=static_cast<unsigned>(std::max(1,a.value));break;
    case K::LobFx:++e.lob_fx;break;
    case K::FireBalls:
        for(int i=0;i<a.value;++i){
            const int yaw=YawOf(Sub(harry,b.position))+static_cast<int>(rng.Frand()*20000-10000);
            const int pitch=static_cast<int>(rng.Frand()*4000);
            e.fireball_directions.push_back(RotateByRotator({1,0,0},pitch,yaw,0));++e.fireballs;
        }
        break;
    case K::HousePoints:e.house_points+=static_cast<unsigned>(a.value);break;
    case K::Defeated:e.defeated=true;if(!b.config.defeated_event.empty())e.triggers.push_back(b.config.defeated_event);break;
    case K::PhaseCheck:if(b.phase_one&&b.health<=40)StartPhaseTwo(b,e);break;
    case K::Decide:Decide(b,harry,rng,e);break;
    case K::ToPause:EnterPause(b);break;
    case K::Restart:EnterHarryDead(b);break;
    }
}

inline void AdvanceBoss(Boss& b,float dt,const Vec3& harry,bool harry_dead,Rng& rng,BossEvents& e){
    if(!std::isfinite(dt)||dt<=0||!Finite(harry))return;
    dt=std::min(dt,.25F);b.level_time+=dt;
    if(b.state!=BossState::Dead)b.facing_yaw=YawOf(Flat(Sub(harry,b.position)));
    switch(b.state){
    case BossState::Idle:return;
    case BossState::Pause:
        b.pause_tick+=dt;
        while(b.pause_tick>=.1F&&b.state==BossState::Pause){
            b.pause_tick-=.1F;b.pause_time-=.1F;
            if(b.pause_time<=0)Decide(b,harry,rng,e);
        }
        return;
    case BossState::Run:{
        if(Length2d(Sub(harry,b.position))<b.config.stop_distance){b.pause_time=0;EnterPause(b);return;}
        const auto step=static_cast<std::int64_t>(std::lround(b.yaw_rate*dt));
        const Vec3 before=b.position;
        b.current_yaw=WrapYaw(b.current_yaw+(b.clockwise?step:-step));
        if((WrapYaw(b.destination_yaw-b.current_yaw)<32768)!=b.clockwise){
            b.current_yaw=b.destination_yaw;b.pause_time=.5F+.5F*static_cast<float>(rng.Rand(3));
        }
        const float z=b.position[2];
        b.position=Add(b.config.mirror,Scale(YawVector(b.current_yaw),b.run_radius));b.position[2]=z;
        const Vec3 vel=Normal(Flat(Sub(b.position,before))),face=YawVector(b.facing_yaw);
        const float dp=Dot(vel,face);
        b.walk_anim=dp>.707F?"walk":dp<-.707F?"walk_b":(vel[0]*face[1]-vel[1]*face[0])>0?"strafe_r":"strafe_l";
        if(b.current_yaw==b.destination_yaw)EnterPause(b);
        return;
    }
    default:break;
    }
    b.clock+=dt;
    const auto state=b.state;
    while(b.state==state&&b.next_action<b.script.size()&&b.script[b.next_action].at<=b.clock){
        const auto action=b.script[b.next_action++];
        RunAction(b,action,harry,harry_dead,rng,e);
        if(action.kind==BossActionKind::Decide||action.kind==BossActionKind::ToPause||action.kind==BossActionKind::Restart)break;
    }
}

} // namespace hpvr::quest::finale
