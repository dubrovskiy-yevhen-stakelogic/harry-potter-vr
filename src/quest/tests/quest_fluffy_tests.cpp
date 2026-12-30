#include "hpvr/quest_fluffy.h"
#include "hpvr/quest_fluffy_level.h"
#include "hpvr/quest_flute.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_frontend.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <bit>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace f=hpvr::quest::fluffy;
namespace fl=hpvr::quest::flute;
namespace lv=hpvr::quest::fluffy_level;
namespace w=hpvr::wand;

namespace {
unsigned checks=0;
void Check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
bool Near(float a,float b,float e=.02F){return std::abs(a-b)<=e;}

// Harry standing straight in front of a head, `ahead` uu from the dog's lateral plane.
f::Vec InFront(const f::Config& c,unsigned head,float ahead){
    const auto p=f::ProjectedHead(c,head);const auto fw=f::Forward(c);
    return {p[0]+fw[0]*ahead,p[1]+fw[1]*ahead,c.location[2]};
}
// Runs until `predicate` or `limit` seconds; returns accumulated damage.
template<class P> float Run(f::State& s,const f::Config& c,const f::Timings& t,const f::Vec& harry,float limit,P predicate,f::Step* last=nullptr){
    float damage=0;
    for(float time=0;time<limit;time+=.05F){
        const auto step=f::Advance(s,c,t,harry,.05F);damage+=step.damage;if(last)*last=step;
        if(predicate(step))break;
    }
    return damage;
}

void Shuffle(){
    f::Config c;std::set<std::array<float,3>> layouts;
    for(std::uint32_t seed=1;seed<64;++seed){
        f::State s;Check(f::Initialize(s,c,seed),"initialize");
        std::array<std::pair<float,float>,3> pairs{};
        for(unsigned i=0;i<3;++i){
            pairs[i]={s.heads[i].listen,s.heads[i].sleep};
            Check(s.heads[i].timer==c.initial_timer[i],"head timer starts at class default, not shuffled value");
            Check(s.heads[i].phase==f::HeadPhase::Awake,"heads start awake");
        }
        auto sorted=pairs;std::ranges::sort(sorted);
        Check(sorted[0]==std::pair{4.F,2.F}&&sorted[1]==std::pair{7.F,9.F}&&sorted[2]==std::pair{11.F,20.F},"pairs stay together");
        layouts.insert({pairs[0].first,pairs[1].first,pairs[2].first});
    }
    Check(layouts.size()>=4,"shuffle varies with seed");
    f::Config bad=c;bad.listen[1]=0;f::State s;Check(!f::Initialize(s,bad,1)&&!s.initialized,"invalid config rejected");
}

void Geometry(){
    f::Config c;c.location={769.6F,2107.3F,86.1F};c.yaw_units=-136;
    for(unsigned h=0;h<3;++h){
        const auto p=f::ProjectedHead(c,h);
        Check(Near(f::Dot2(f::Sub(p,c.location),f::Forward(c)),0,.01F),"projection lies in lateral plane");
        Check(f::ClosestHead(c,InFront(c,h,200))==h,"closest head by lateral position");
        Check(f::AttackableByHead(c,h,InFront(c,h,200)),"in range straight ahead");
        Check(!f::AttackableByHead(c,h,InFront(c,h,320)),"beyond CR+285 from projected head");
    }
    // Middle cone is 12 degrees: a lateral step that the 20-degree heads accept fails for M.
    auto side=InFront(c,f::kMiddle,160);const auto r=f::Right(c);side[0]+=r[0]*50;side[1]+=r[1]*50;
    Check(!f::AttackableByHead(c,f::kMiddle,side),"middle head uses the narrow cone");
    auto left=InFront(c,f::kLeft,160);left[0]+=r[0]*50;left[1]+=r[1]*50;
    Check(f::AttackableByHead(c,f::kLeft,left),"side heads use 20 degrees");
    Check(f::PlayerAttackable(c,InFront(c,1,200))&&!f::PlayerAttackable(c,InFront(c,1,400)),"body forward range");
    auto behind=c.location;behind[0]-=900;
    Check(f::PlayerAttackable(c,behind),"signed forward test also accepts behind the dog");
    auto far=c.location;far[0]-=1100;Check(!f::PlayerAttackable(c,far),"engage radius");
}

void Lull(){
    f::Config c;f::Timings t;f::State s;Check(f::Initialize(s,c,7),"init");
    const auto far=InFront(c,1,5000);
    auto first=f::Advance(s,c,t,far,.01F);
    Check(first.attack_head>=0,"timer starts at zero: harmless first lunge on load");
    Run(s,c,t,far,10,[](const f::Step&){return false;});
    Check(s.body==f::BodyPhase::Awake&&s.attack_timer==c.attack_timer,"no further attacks while Harry is out of range");
    unsigned head=0;for(unsigned i=0;i<3;++i)if(s.heads[i].listen<s.heads[head].listen)head=i;
    const auto at=InFront(c,head,200);
    const float start_timer=std::min(s.heads[head].timer,s.heads[head].listen);
    auto miss=f::PlayFlute(s,c,InFront(c,head,500));
    Check(!miss.lulled&&s.flute_playing,"out of reach plays the miss");
    (void)f::StopFlute(s);
    auto hit=f::PlayFlute(s,c,at);
    Check(hit.lulled&&hit.head==int(head)&&s.heads[head].phase==f::HeadPhase::Listening,"faced head starts listening");
    Check(Near(hit.wind_target[0],f::HeadLocation(c,head)[0])&&Near(hit.wind_target[1],f::HeadLocation(c,head)[1]),"flute wind moves to the head");
    float elapsed=0;f::Step step;
    for(;elapsed<30&&!step.fell_asleep[head];elapsed+=.05F)step=f::Advance(s,c,t,at,.05F);
    Check(step.fell_asleep[head]&&Near(elapsed,start_timer,.12F),"head falls asleep after its listen timer");
    Check(f::Sleeping(s.heads[head])&&s.heads[head].timer==0,"sleep counter restarts at zero");
    const auto bars=f::HudBars(s);
    Check(bars[2-head].asleep&&bars[2-head].head==head,"HUD bar order is R, M, L");
    // Release after falling asleep: the head stays asleep (StopSleeping only affects listening).
    (void)f::StopFlute(s);Check(f::Sleeping(s.heads[head]),"release keeps a sleeping head asleep");
    float window=0;
    for(;window<60&&!step.woke[head];window+=.05F)step=f::Advance(s,c,t,InFront(c,head,2000),.05F);
    Check(Near(window,c.start_sleep+s.heads[head].sleep+c.wake,.15F),"sleep window = 3 + SleepTime + 1.5");
    Check(s.heads[head].phase==f::HeadPhase::Awake&&s.heads[head].timer==s.heads[head].listen&&step.pant[head],"head wakes with a full listen timer");
}

void AbandonAndRecover(){
    f::Config c;f::Timings t;f::State s;(void)f::Initialize(s,c,11);
    unsigned head=0;for(unsigned i=0;i<3;++i)if(s.heads[i].listen>s.heads[head].listen)head=i;
    s.heads[head].timer=s.heads[head].listen;s.attack_timer=100;
    const auto at=InFront(c,head,200);
    (void)f::PlayFlute(s,c,at);
    Run(s,c,t,at,2,[](const f::Step&){return false;});
    const float after=s.heads[head].timer;
    Check(Near(after,s.heads[head].listen-2,.06F),"listening drains in real time");
    const auto woke=f::StopFlute(s);
    Check(woke[head]&&s.heads[head].phase==f::HeadPhase::Awake,"release returns a listening head to awake");
    Run(s,c,t,InFront(c,head,2000),4,[](const f::Step&){return false;});
    Check(Near(s.heads[head].timer,after+1,.06F),"abandoned head recovers at a quarter of real time");
}

// fluffyHead awake idles: fullbark fires SoundBark twice (@.25/.5), fullgrowl SoundGrowl once
// (@.1); the attack clips carry no bark, so the level only barks/snarls from these notifies.
void IdleNotifies(){
    f::Config c;f::Timings t;t.idle_clip=1.F/3;t.bark_clip=1.533F;t.growl_clip=2.5F;
    f::State s;(void)f::Initialize(s,c,11);
    const f::Vec far{c.location[0]+5000,c.location[1],c.location[2]};
    std::array<unsigned,3> barks{},growls{},bark_idles{},growl_idles{};
    std::array<f::Idle,3> last{};
    for(float time=0;time<240;time+=.05F){
        const auto step=f::Advance(s,c,t,far,.05F);
        for(unsigned i=0;i<3;++i){
            barks[i]+=step.bark[i];growls[i]+=step.growl[i];
            const auto& h=s.heads[i];
            if(h.idle_playing&&h.idle!=last[i]){bark_idles[i]+=h.idle==f::Idle::Bark;growl_idles[i]+=h.idle==f::Idle::Growl;}
            last[i]=h.idle_playing?h.idle:f::Idle::None;
        }
    }
    for(unsigned i=0;i<3;++i){
        Check(bark_idles[i]>0&&growl_idles[i]>0,"each head idles with bark and growl");
        // A clip still playing at the end may not have reached its notifies yet.
        Check(barks[i]<=2*bark_idles[i]&&barks[i]+2>=2*bark_idles[i],"two SoundBark notifies per fullbark");
        Check(growls[i]<=growl_idles[i]&&growls[i]+1>=growl_idles[i],"one SoundGrowl notify per fullgrowl");
    }
    // Unknown notify times keep the head silent rather than guessing.
    f::Timings quiet=t;quiet.bark_notify={-1,-1};quiet.growl_notify=-1;f::State q;(void)f::Initialize(q,c,11);
    unsigned noise=0;for(float time=0;time<60;time+=.05F){const auto step=f::Advance(q,c,quiet,far,.05F);for(unsigned i=0;i<3;++i)noise+=step.bark[i]+step.growl[i];}
    Check(noise==0,"no notify, no idle sound");
    // fluffy_level: the attack start plays no bark; idle barks and growls are positional at the head.
    lv::Level level;level.boss=c;level.sleep_cutscene=1;level.exit_stem="lev5_snare";
    lv::Runtime r;Check(lv::Start(r,level,11),"level runtime");r.timings=t;
    unsigned attack_barks=0,idle_cues=0;
    for(float time=0;time<240;time+=.05F){
        lv::FrameInput in;in.harry=far;in.seconds=.05F;
        const auto out=lv::Advance(r,in);
        for(std::size_t k=0;k<out.sounds.size();++k){
            const bool bark=std::ranges::find(lv::kBarkSounds,out.sounds[k])!=lv::kBarkSounds.end();
            const bool snarl=std::ranges::find(lv::kSnarlSounds,out.sounds[k])!=lv::kSnarlSounds.end();
            if(out.boss.attack_head>=0&&bark&&!out.boss.bark[static_cast<unsigned>(out.boss.attack_head)])++attack_barks;
            if(bark||snarl){++idle_cues;bool at_head=false;for(unsigned h=0;h<3;++h){const auto p=f::HeadLocation(c,h);at_head=at_head||(p==out.sound_sources[k]);}
                Check(at_head,"idle cue plays at a head");}
        }
    }
    Check(attack_barks==0&&idle_cues>0,"barks come from idle notifies only");
}

void Bite(){
    f::Config c;f::Timings t;f::State s;(void)f::Initialize(s,c,3);
    const auto at=InFront(c,1,200);
    float damage=0;unsigned attacks=0;
    for(float time=0;time<10.6F;time+=.05F){const auto step=f::Advance(s,c,t,at,.05F);damage+=step.damage;attacks+=step.attack_head>=0;}
    // Immediate lunge at t=0, then every 5 s of attackable time plus the 1.8 s attack itself.
    Check(attacks==2,"5 s attack timer counted only while awake");
    Check(Near(damage,10,.001F),"each bite does 5 damage in the cone");
    f::State side;(void)f::Initialize(side,c,3);
    auto out=InFront(c,1,200);out[1]+=250;
    float missed=0;for(float time=0;time<3;time+=.05F)missed+=f::Advance(side,c,t,out,.05F).damage;
    Check(missed==0,"bite misses outside the head cone");
}

void SleepExtension(){
    f::Config c;f::Timings t;f::State s;(void)f::Initialize(s,c,5);s.attack_timer=1000;
    const unsigned head=0;s.heads[head].timer=.1F;const auto at=InFront(c,head,200);
    (void)f::PlayFlute(s,c,at);
    Run(s,c,t,at,5,[](const f::Step&){return false;});
    Check(s.heads[head].phase==f::HeadPhase::Sleeping&&s.heads[head].timer==0,"playing to a sleeping head holds its timer at zero");
    (void)f::StopFlute(s);
    Run(s,c,t,at,1,[](const f::Step&){return false;});
    Check(Near(s.heads[head].timer,1,.06F),"sleep timer counts up after release");
}

f::Vec Win(f::State& s,const f::Config& c,const f::Timings& t,float& damage,float& total,unsigned& falls){
    std::array<unsigned,3> order{0,1,2};
    std::ranges::sort(order,[&](unsigned a,unsigned b){return s.heads[a].sleep>s.heads[b].sleep;});
    f::Vec at{};
    for(const auto head:order){
        at=InFront(c,head,200);
        (void)f::PlayFlute(s,c,at);
        for(float time=0;time<20;time+=.05F){
            const auto step=f::Advance(s,c,t,at,.05F);damage+=step.damage;total+=.05F;falls+=step.fall_started;
            if(step.fell_asleep[head])break;
        }
        (void)f::StopFlute(s);
    }
    return at;
}

void AllAsleep(){
    f::Config c;f::Timings t;
    for(std::uint32_t seed:{1U,9U,77U,1234U}){
        f::State s;(void)f::Initialize(s,c,seed);
        float damage=0,total=0;unsigned falls=0,defeats=0;const auto at=Win(s,c,t,damage,total,falls);
        for(float time=0;time<8;time+=.05F){const auto step=f::Advance(s,c,t,at,.05F);falls+=step.fall_started;defeats+=step.defeated;damage+=step.damage;}
        Check(falls==1&&defeats==1&&s.body==f::BodyPhase::Defeated,"three sleeping heads topple Fluffy once");
        Check(std::ranges::all_of(s.heads,[](const auto& h){return h.phase==f::HeadPhase::AllAsleep;}),"heads go to all_asleep");
        Check(damage<50,"the intended route is survivable");
        Check(!f::PlayFlute(s,c,at).lulled,"defeated dog ignores the flute");
        for(unsigned i=0;i<100;++i)Check(f::Advance(s,c,t,at,.25F).attack_head<0,"defeated dog never attacks");
    }
}

void SaveRestore(){
    f::Config c;f::Timings t;f::State s;(void)f::Initialize(s,c,42);
    const auto at=InFront(c,2,200);(void)f::PlayFlute(s,c,at);Run(s,c,t,at,1.3F,[](const f::Step&){return false;});
    const auto text=f::Serialize(s);f::State r;
    Check(f::Restore(r,text),"restore");
    for(unsigned i=0;i<3;++i)Check(r.heads[i].listen==s.heads[i].listen&&r.heads[i].sleep==s.heads[i].sleep&&
        Near(r.heads[i].timer,s.heads[i].timer,1e-4F),"shuffle and timers survive a save");
    Check(!r.flute_playing&&r.heads[2].phase!=f::HeadPhase::Listening,"flute is never restored as playing");
    const auto before=f::Serialize(r);
    Check(!f::Restore(r,"fluffy1 1 9")&&!f::Restore(r,text+" junk")&&f::Serialize(r)==before,"invalid save changes nothing");
}

void Flute(){
    fl::Config c;fl::State s;const f::Vec dog{0,0,0};
    Check(!fl::CutRelease(s,c,{1000,0,0},dog)&&!s.equipped,"no flute at 1000 uu");
    Check(fl::CutRelease(s,c,{600,600,0},dog)&&s.equipped&&!fl::CutRelease(s,c,{1,0,0},dog),"flute swaps in once within 1000 uu (3D)");
    Check(!fl::JumpAllowed(c,{1400,0,900},dog)&&fl::JumpAllowed(c,{1501,0,0},dog),"jump blocked within 1500 uu (2D)");
    Check(fl::Update(s,c,true,false,false)==fl::Change::None,"VR needs the flute at the mouth");
    Check(fl::Update(s,c,true,true,true)==fl::Change::None,"cutscenes ignore the flute");
    Check(fl::Update(s,c,true,true,false)==fl::Change::Started&&fl::LocomotionLocked(s),"hold to play locks locomotion");
    Check(fl::NearMouth(c,{0,0,.2F},{0,0,.6F},{0,0,0},true)&&!fl::NearMouth(c,{0,0,.2F},{0,0,.6F},{0,0,0},false),"mouth hysteresis");
    // The hand 15 cm before the mouth, however it is turned: forward as a recorder, back at the face, to the side.
    for(const f::Vec way:{f::Vec{0,0,-1},f::Vec{0,-.5F,-.866F},f::Vec{0,0,1},f::Vec{1,0,0}}){
        const f::Vec hand{0,0,-.15F};
        const auto end=[&](float at){return std::array<float,3>{hand[0]+way[0]*at,hand[1]+way[1]*at,hand[2]+way[2]*at};};
        Check(fl::NearMouth(c,end(fl::kHandToMiddle-fl::kHalfLength),end(fl::kHandToMiddle+fl::kHalfLength),{0,0,0},false),"any way round plays");
    }
    Check(!fl::NearMouth(c,{.2F,-.5F,-.2F},{.2F,-.5F,-.67F},{0,0,0},true),"not from a lowered hand");
    Check(fl::Update(s,c,true,true,true)==fl::Change::Stopped,"a cutscene ends the tune");
    (void)fl::Update(s,c,true,true,false);
    Check(fl::Update(s,c,false,true,false)==fl::Change::Stopped&&!fl::LocomotionLocked(s),"release stops");
    fl::State none;Check(fl::Update(none,c,true,true,false)==fl::Change::None,"no flute, no tune");
    c.require_mouth=false;fl::State seated;seated.equipped=true;
    Check(fl::Update(seated,c,true,false,false)==fl::Change::Started,"trigger-only option");
}

void Put(w::Hp1ActorVisual& a,const char* name,float value){
    w::Hp1ClassDefaultProperty p;p.name=name;p.value.resize(4);const auto bits=std::bit_cast<std::uint32_t>(value);
    std::memcpy(p.value.data(),&bits,4);a.serialized_properties.push_back(p);
}
void PutInt(w::Hp1ActorVisual& a,const char* name,std::int32_t value){
    w::Hp1ClassDefaultProperty p;p.name=name;p.value.resize(4);std::memcpy(p.value.data(),&value,4);a.serialized_properties.push_back(p);
}
void PutBool(w::Hp1ActorVisual& a,const char* name,bool value){
    w::Hp1ClassDefaultProperty p;p.name=name;p.boolean_value=value;p.boolean_value_serialized=true;a.serialized_properties.push_back(p);
}
void PutText(w::Hp1ActorVisual& a,const char* name,std::int64_t index,const char* value){
    w::Hp1ClassDefaultProperty p;p.name=name;p.array_index=index;p.text_value=value;p.text_value_serialized=true;a.serialized_properties.push_back(p);
}
w::Hp1ActorVisual Actor(std::int32_t ref,const char* cls,float x,float y,float z,const char* tag="",std::int32_t yaw=0){
    w::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;a.location_unreal={x,y,z};a.rotation_units={0,yaw,0};a.tag=tag;return a;
}
w::Hp1ActorVisualCensus Census(){
    w::Hp1ActorVisualCensus census;census.status=w::Hp1ProfileStatus::ok;
    auto dog=Actor(10,"Hub5.fluffy",769.6F,2107.3F,86.1F,"",-136);Put(dog,"SleepTimeR",4);
    dog.collision_radius=136;dog.collision_radius_serialized=true;census.actors.push_back(dog);
    census.actors.push_back(Actor(11,"Hub5.HarryL502",2082,-871,128,"HarryL502"));
    auto bp=Actor(20,"Engine.BlockPlayer",912.8F,2114.1F,147.6F,"BlockPlayerFluffyTag");
    bp.collision_radius=20;bp.collision_radius_serialized=true;bp.collision_height=200;bp.collision_height_serialized=true;
    Put(bp,"CollisionWidth",320);PutInt(bp,"CollideType",2);census.actors.push_back(bp);
    auto bp2=bp;bp2.actor_reference=21;bp2.location_unreal={1409,1966,147};census.actors.push_back(bp2);
    auto other=bp;other.actor_reference=22;other.tag="SomethingElse";other.location_unreal={0,0,0};census.actors.push_back(other);
    auto enc=Actor(30,"HPBase.BossEncounterTrigger",1200,2344,0,"BossEncounterTrigger",-32816);
    PutBool(enc,"bFixedFaceDirection",true);PutBool(enc,"bCanCast",true);census.actors.push_back(enc);
    auto tcap=Actor(31,"HPBase.TriggerChangeActorProps",832,2384,16,"WalkthisWay");tcap.event="BlockPlayerFluffyTag";
    PutInt(tcap,"iNewColActors",-1);PutInt(tcap,"iNewBlockActors",-1);PutInt(tcap,"iNewBlockPlayers",-1);census.actors.push_back(tcap);
    census.actors.push_back(Actor(40,"Engine.Mover",864,2176,0,"FluffyDefeated"));
    census.actors.push_back(Actor(41,"Engine.Mover",736,2048,0,"FluffyDefeated"));
    census.actors.push_back(Actor(42,"Engine.Mover",1392,2240,0,"FluffyDoors"));
    auto intro=Actor(50,"HPBase.CutScene",1655,2110,16);PutText(intro,"Cast1Script",33,"Trigger BossEncounterTrigger");census.actors.push_back(intro);
    auto win=Actor(51,"HPBase.CutScene",0,0,0,"FluffySleep");PutText(win,"Cast1Script",35,"ChangeLevel Lev5_snare.unr");census.actors.push_back(win);
    return census;
}

void Level(){
    lv::Level level;std::string error;
    Check(lv::Load(Census(),level,&error),error.empty()?"level load":error.c_str());
    Check(level.fluffy_actor==10&&level.harry_actor==11&&level.boss.sleep[2]==4&&level.boss.listen[0]==11&&level.boss.yaw_units==-136,"fluffy facts");
    Check(level.blockers.size()==3&&level.blockers[0].half==f::Vec{20,320,200}&&level.blockers[0].box,"blockplayer box extents");
    Check(level.encounter.actor==30&&level.encounter.event.empty()&&level.encounter.fixed_face&&level.encounter.can_cast&&level.encounter.yaw_units==-32816,"encounter facts");
    Check(level.trapdoors.size()==2&&level.doors.size()==1&&level.sleep_cutscene==51&&level.intro_cutscene==50,"movers and cutscenes");
    Check(level.exit_stem==lv::kExitStem,"exit stem normalized");
    Check(lv::QuestLevelStem(" Maps/Lev5_Chess.unr ")=="lev5_chess"&&lv::IsLevelStem("Lev5_Fluffy"),"stem helpers");
    Check(lv::NormalizeLevelStem(" Maps/Lev5_Chess.unr ")=="lev5_chess"&&lv::IsLevelStem("Lev5_Fluffy"),"stem helpers");
    // Campaign row 24 drives the map.
    const auto* row=lv::CampaignRow();
    Check(row&&row->id==24&&row->objective_key=="objective_31="&&row->next_stem==lv::kExitStem&&row->dobby_index==31&&
          row->harry_actor==480&&row->shipped==hpvr::quest::kShipFullCampaign&&hpvr::quest::HasDeveloperPreviewRules(24)&&hpvr::quest::HasFluffyBoss(24)&&
          hpvr::quest::IsWalkingSpellMap(24)&&hpvr::quest::UsesSharedLevelExit(24)&&row->counts.challenge_scenes==7,"campaign row 24");
    for(const auto& map:hpvr::quest::kQuestMaps)Check(hpvr::quest::HasFluffyBoss(map.id)==(map.id==24),"only Lev5_fluffy runs the Fluffy boss");
    Check(lv::IsPlayerClass("hub5.harryl502")&&!lv::IsPlayerClass("harrypotter.harry")&&lv::IsCastClass("hub5.fluffy")&&
          lv::IsCastClass("harrypotter.gen_male_6")&&!lv::IsCastClass("hub2.snail"),"cast classes");
    auto broken=Census();broken.actors.erase(broken.actors.begin()+1);
    lv::Level untouched=level;Check(!lv::Load(broken,untouched,&error)&&untouched.harry_actor==11,"missing HarryL502 rejects transactionally");
    auto two=Census();two.actors.push_back(two.actors[0]);two.actors.back().actor_reference=99;Check(!lv::Load(two,untouched),"two fluffies rejected");

    // BlockPlayer geometry: BP1 fences the front of the dog.
    const auto& box=level.blockers[0];
    Check(lv::Overlaps(box,{912,2114,100},15,50)&&!lv::Overlaps(box,{960,2114,100},15,50),"oriented box overlap");
    Check(!lv::Overlaps(box,{912,2114,500},15,50),"box height");
    const auto pushed=lv::ResolvePlayer(level.blockers,{920,2114,100},15,50);
    Check(pushed[0]>=912.8F+20+15&&Near(pushed[1],2114,.01F),"player pushed out along the thin axis");
    lv::BlockBox turned=box;turned.yaw_units=16384;
    Check(lv::Overlaps(turned,{912+300,2114,100},15,50)&&!lv::Overlaps(turned,{912,2114+300,100},15,50),"box yaw");

    lv::Runtime r;Check(lv::Start(r,level,1234),"runtime start");
    lv::FrameOutput side;
    Check(lv::HandleActorTrigger(r,31,side)&&!r.level.blockers[0].block_players&&!r.level.blockers[1].block_players&&
          r.level.blockers[2].block_players,"TriggerChangeActorProps clears only Event-tagged actors");
    r.level.blockers[0].block_players=r.level.blockers[1].block_players=true;
    Check(!lv::HandleActorTrigger(r,999,side),"foreign references ignored");
    Check(lv::HandleActorTrigger(r,30,side)&&r.encounter&&r.face_fixed&&r.can_cast&&r.face_yaw_units==-32816&&side.hud_visible,"encounter starts");
    r.encounter=false;Check(lv::HandleActorTrigger(r,30,side)&&!r.encounter,"encounter trigger is one-shot");
    r.encounter=true;

    // Full fight through the level runtime.
    const auto& c=r.level.boss;
    lv::FrameInput in;in.seconds=.05F;in.harry={1177,2115,40};in.released=true;
    auto out=lv::Advance(r,in);
    Check(out.flute==fl::Change::Equipped&&out.wand_hidden&&!out.jump_allowed&&out.hud_visible,"intro release swaps in the flute");
    in.released=false;
    std::array<unsigned,3> order{0,1,2};
    std::ranges::sort(order,[&](unsigned a,unsigned b){return r.boss.heads[a].sleep>r.boss.heads[b].sleep;});
    unsigned hits=0,misses=0,sleeps=0,removed=0,haptics=0;float damage=0;std::vector<std::string> fired;
    const auto frame=[&](){
        out=lv::Advance(r,in);damage+=out.damage;removed+=out.blockers_removed;haptics+=out.haptic;
        for(const auto& s:out.sounds){hits+=s==fl::kHitSound;misses+=s==fl::kMissSound;}
        for(const auto& d:out.dispatch)fired.push_back(d);
    };
    in.harry=InFront(c,order[0],600);in.trigger_held=in.near_mouth=true;frame();
    Check(misses==1&&out.flute==fl::Change::Started&&out.locomotion_locked,"playing out of reach is a miss");
    in.trigger_held=false;frame();
    for(const auto head:order){
        in.harry=lv::ResolvePlayer(r.level.blockers,InFront(c,head,200),15,40);
        in.trigger_held=true;
        for(unsigned i=0;i<400;++i){frame();if(out.boss.fell_asleep[head]){++sleeps;break;}}
        in.trigger_held=false;frame();
    }
    for(unsigned i=0;i<200&&fired.empty();++i)frame();
    Check(hits==3&&sleeps==3,"each head lulled in turn");
    Check(haptics==1&&removed==2&&fired==std::vector<std::string>{std::string(lv::kSleepEvent)}&&r.won,"win fires FluffySleep once and removes the fence");
    Check(std::ranges::all_of(r.level.blockers,[](const auto& b){return b.destroyed==(b.tag==lv::kBlockTag);}),"only BlockPlayerFluffyTag destroyed");
    Check(!out.hud_visible&&damage<50,"HUD hides after the win; fight survivable");
    for(unsigned i=0;i<100;++i)frame();
    Check(fired.size()==1,"FluffySleep never repeats");

    const auto save=lv::Serialize(r);lv::Runtime restored;Check(lv::Start(restored,level,1),"start");
    Check(lv::Restore(restored,save)&&restored.won&&restored.flute.equipped&&restored.level.encounter.disabled&&
          std::ranges::count_if(restored.level.blockers,[](const auto& b){return b.destroyed;})==2,"level save round trip");
    Check(!lv::Restore(restored,"fluffylevel1 1 1 1 1 7\nfluffy1"),"bad level save rejected");
}

void Owned(const std::filesystem::path& root){
    const auto census=w::inspect_hp1_actor_visuals(root/"Maps"/"Lev5_fluffy.unr");
    Check(census.status==w::Hp1ProfileStatus::ok,"owned Lev5_fluffy census");
    lv::Level level;std::string error;
    Check(lv::Load(census,level,&error),error.empty()?"owned level load":error.c_str());
    Check(Near(level.boss.location[0],769.6F,.1F)&&Near(level.boss.location[1],2107.3F,.1F)&&level.boss.yaw_units==-136,"owned fluffy placement");
    Check(level.boss.sleep==std::array<float,3>{20,9,4}&&level.boss.listen==std::array<float,3>{11,7,4},"owned SleepTimeR override, class defaults kept");
    Check(Near(level.fluffy_collision_radius,136),"owned collision override");
    Check(level.harry_actor==hpvr::quest::QuestHarryActor(24),"owned HarryL0 is campaign row 24's placed Harry");
    Check(level.blockers.size()==5&&std::ranges::all_of(level.blockers,[](const auto& b){return b.tag==lv::kBlockTag&&b.box&&b.half[2]==200;}),"owned five BlockPlayers");
    Check(level.encounter.event.empty()&&level.encounter.fixed_face&&level.encounter.can_cast&&!level.encounter.lock_on&&
          level.encounter.yaw_units==-32816,"owned event-less BossEncounterTrigger");
    Check(level.prop_changers.size()==1&&level.prop_changers[0].event==lv::kBlockTag&&level.prop_changers[0].tag=="walkthisway"&&
          level.prop_changers[0].block_players==-1,"owned TriggerChangeActorProps");
    Check(level.trapdoors.size()==2&&level.doors.size()==2,"owned trapdoor and door movers");
    Check(level.exit_stem==lv::kExitStem&&level.sleep_cutscene&&level.intro_cutscene,"owned exit cutscene");

    hpvr::quest::MapEventGraph graph;Check(graph.Load(census),"owned map graph");
    (void)graph.DrainEffects();
    Check(graph.Dispatch(lv::kSleepEvent),"dispatch FluffySleep");
    auto effects=graph.DrainEffects();
    Check(std::ranges::any_of(effects,[&](const auto& e){return e.kind==hpvr::quest::MapEventKind::cutscene_start&&e.actor_reference==level.sleep_cutscene;}),
          "FluffySleep starts the exit cutscene");
    Check(graph.Dispatch(lv::kTrapdoorTag),"dispatch trapdoor");
    effects=graph.DrainEffects();
    Check(std::ranges::count_if(effects,[](const auto& e){return e.kind==hpvr::quest::MapEventKind::mover_trigger;})==2,"trapdoor opens both leaves");
    Check(graph.Dispatch(level.encounter.tag),"dispatch encounter");
    effects=graph.DrainEffects();
    Check(std::ranges::any_of(effects,[&](const auto& e){return e.kind==hpvr::quest::MapEventKind::actor_trigger&&e.actor_reference==level.encounter.actor;}),
          "event-less BossEncounterTrigger reports itself");
    Check(graph.Dispatch("walkthisway"),"dispatch TCAP");
    effects=graph.DrainEffects();
    Check(std::ranges::any_of(effects,[&](const auto& e){return e.actor_reference==level.prop_changers[0].actor;}),"TCAP reaches the runtime");

    // Owned layout: the fence leaves every head reachable for the lull.
    lv::Runtime r;Check(lv::Start(r,level,99),"owned runtime");
    for(unsigned h=0;h<3;++h){
        const auto spot=lv::ResolvePlayer(r.level.blockers,InFront(r.level.boss,h,200),15,40);
        Check(f::ClosestHead(r.level.boss,spot)==h&&f::AttackableByHead(r.level.boss,h,spot),"owned fence leaves each head lullable");
    }
    // The map-24 front-end plan loads (cutscene dialogue, menus) and carries the boss cues.
    hpvr::quest::FrontAssets assets;
    Check(hpvr::quest::LoadFrontAssets(root,&assets,24),assets.error.empty()?"owned map-24 front-end assets":assets.error.c_str());
    unsigned cues=0;
    for(const auto name:{lv::kBiteSound,lv::kFallSound,hpvr::quest::flute::kHitSound,hpvr::quest::flute::kMissSound,lv::kBarkSounds[0],lv::kSnarlSounds[0],lv::kPantSounds[0]})
        cues+=std::ranges::any_of(assets.gameplay_audio,[&](const auto& sound){
            std::string a=sound.object_name,b(name);for(auto& c:a)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            for(auto& c:b)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return a==b;})?1U:0U;
    std::cout<<"OWNED_FLUFFY_FRONTEND=PASS gameplay_audio="<<assets.gameplay_audio.size()<<" boss_cues="<<cues<<"/7"<<std::endl;
    // HPHud.DrawFluffyEnemyHealth: three 128x128 FluffyHeadM* bars over EnemyBarEmpty, 38 px head cap.
    Check(cues==7,"every Fluffy boss cue resolves on map 24");
    Check(assets.has_fluffy_art&&assets.fluffy_bar_size==128,"FluffyHeadMAwake/Asleep are the owned 128x128 bars");
    Check(assets.fluffy_awake!=assets.fluffy_asleep&&assets.fluffy_band[0]<assets.fluffy_band[1]&&
          assets.boss_empty_band[0]<assets.boss_empty_band[1],"Fluffy bar art has an opaque band");
    hpvr::quest::QuestFrontEnd front;front.assets=assets;
    const unsigned span=hpvr::quest::FluffyBarPixelSpan(assets.fluffy_bar_size);
    Check(span==90&&hpvr::quest::FluffyBarPixels(1.F,assets.fluffy_bar_size)==90&&hpvr::quest::FluffyBarPixels(-3.F,128)==0&&
          hpvr::quest::FluffyBarPixels(.5F,128)==45&&hpvr::quest::FluffyBarPixels(7.F,128)==90,"bar fill is (USize-38)*clamp(health)");
    const std::array<float,3> xs{8,256,504};
    for(unsigned slot=0;slot<3;++slot){
        const auto full=front.FluffyBarQuads(slot,span,false),empty=front.FluffyBarQuads(slot,0,true),back=front.FluffyBarEmptyQuads(slot);
        Check(full.size()==1&&empty.size()==1&&back.size()==1,"one quad per Fluffy bar layer");
        Check(full[0].x==xs[slot]&&full[0].y==480-64-36&&full[0].w==128&&full[0].h==128&&full[0].uw==1&&full[0].texture==assets.fluffy_awake,
              "full awake bar at the retail slot position");
        Check(empty[0].w==38&&std::abs(empty[0].uw-38.F/128)<1e-6F&&empty[0].texture==assets.fluffy_asleep,"empty asleep bar keeps only the head cap");
        const float band_top=full[0].y+assets.fluffy_band[0]*128,band_bottom=full[0].y+assets.fluffy_band[1]*128;
        Check(back[0].texture==assets.boss_empty&&back[0].x==xs[slot]&&back[0].w==128&&
              std::abs(back[0].y+assets.boss_empty_band[0]*back[0].h-band_top)<.01F&&
              std::abs(back[0].y+assets.boss_empty_band[1]*back[0].h-band_bottom)<.01F,"EnemyBarEmpty band sits behind the bar band");
    }
    Check(front.FluffyBarQuads(3,0,false).empty()&&front.FluffyBarEmptyQuads(3).empty(),"no fourth Fluffy bar");
    hpvr::quest::FrontAssets other;
    Check(hpvr::quest::LoadFrontAssets(root,&other,23)&&!other.has_fluffy_art,"the Fluffy bars load on map 24 only");
    std::cout<<"OWNED_FLUFFY_HUD=PASS bar="<<assets.fluffy_bar_size<<" span="<<span<<" band="<<assets.fluffy_band[0]<<','<<assets.fluffy_band[1]
             <<" empty_band="<<assets.boss_empty_band[0]<<','<<assets.boss_empty_band[1]<<std::endl;
}
}  // namespace

int main(int argc,char** argv){try{
    Shuffle();Geometry();Lull();AbandonAndRecover();Bite();IdleNotifies();SleepExtension();AllAsleep();SaveRestore();Flute();Level();
    if(argc==2){
        if(std::filesystem::exists(std::filesystem::path(argv[1])/"Maps"/"Lev5_fluffy.unr"))Owned(argv[1]);
        else std::cout<<"FLUFFY_OWNED=SKIPPED\n";
    }
    std::cout<<"FLUFFY_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"FLUFFY_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
