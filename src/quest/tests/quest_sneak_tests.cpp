#include "hpvr/quest_campaign_travel.h"
#include "hpvr/quest_cloak.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_sneak_ai.h"
#include "hpvr/quest_floor_surface.h"
#include "hpvr/quest_sneak_session.h"

#include <bit>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr;
using namespace hpvr::quest;

namespace {
unsigned checks=0;
void Check(bool value,const std::string& message){++checks;if(!value)throw std::runtime_error(message);}

wand::Hp1ClassDefaultProperty NameP(std::string n,std::string v,std::int64_t index=-1){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.array_index=index;p.text_value=std::move(v);p.text_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty FloatP(std::string n,float v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);const auto b=std::bit_cast<std::uint32_t>(v);
    for(unsigned i=0;i<4;++i)p.value.push_back(static_cast<std::uint8_t>(b>>(8*i)));return p;
}
wand::Hp1ClassDefaultProperty IntP(std::string n,std::int32_t v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);const auto b=static_cast<std::uint32_t>(v);
    for(unsigned i=0;i<4;++i)p.value.push_back(static_cast<std::uint8_t>(b>>(8*i)));return p;
}
wand::Hp1ClassDefaultProperty BoolP(std::string n,bool v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.boolean_value=v;p.boolean_value_serialized=true;return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string object,sneak::Vec3 at,std::string tag={},std::int32_t yaw=0){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name=std::move(object);
    a.location_unreal={at[0],at[1],at[2]};a.location_serialized=true;a.rotation_units={0,yaw,0};a.tag=std::move(tag);
    a.tag_serialized=!a.tag.empty();return a;
}

constexpr std::int32_t kFilch=10,kNorris=11,kStation=20,kCloakToggle=30,kBeans=31,kHarry=1,kDoorTrigger=40;

wand::Hp1ActorVisualCensus Fixture(){
    wand::Hp1ActorVisualCensus c;c.status=wand::Hp1ProfileStatus::ok;
    auto harry=Actor(kHarry,"Hub4.InvisibleHarry","InvisibleHarry0",{-500,0,0});
    harry.serialized_properties={FloatP("InvisibleValue",.5F),BoolP("bHasCloak",true),FloatP("Opacity",.5F)};
    c.actors.push_back(harry);
    auto filch=Actor(kFilch,"Hub4.SneakFilch","SneakFilch0",{0,0,0},"room1_filch");
    filch.serialized_properties={IntP("RunningSpeed",180),BoolP("bSneakActive",false),BoolP("bFollowPatrolPoints",true),
        NameP("firstPatrolPointTag","pp0")};
    c.actors.push_back(filch);
    auto a=Actor(100,"Engine.PatrolPoint","PatrolPoint0",{200,0,0},"pp0");a.serialized_properties={NameP("Nextpatrol","pp1")};
    auto b=Actor(101,"Engine.PatrolPoint","PatrolPoint1",{200,200,0},"pp1");b.serialized_properties={NameP("Nextpatrol","pp0"),NameP("EventToSend","filch_corner")};
    auto idle=Actor(102,"Engine.PatrolPoint","PatrolPointIdle",{600,-500,0},"PatrolPoint",16384);idle.serialized_properties={NameP("PatrolAnim","breathe")};
    c.actors.insert(c.actors.end(),{a,b,idle});
    auto station=Actor(kStation,"Hub4.SneakBaseStation","SneakBaseStation0",{600,-300,0},"door_base",16384);
    station.serialized_properties={NameP("SneakActorName","SneakFilch0"),NameP("NextPatrolPoint","PatrolPointIdle")};
    c.actors.push_back(station);
    auto n0=Actor(50,"Hub4.SneakToStationNavPoint","SneakToStationNavPoint0",{0,-300,0},"SneakToStationNavPoint");
    n0.serialized_properties={NameP("szSneakBaseStationDest","SneakBaseStation0"),NameP("szNextPathToBaseStation","SneakToStationNavPoint1")};
    auto n1=Actor(51,"Hub4.SneakToStationNavPoint","SneakToStationNavPoint1",{400,-300,0},"SneakToStationNavPoint");
    n1.serialized_properties={NameP("szSneakBaseStationDest","Other"),NameP("szNextPathToBaseStation","Other"),
        NameP("szSneakBaseStationDest","SneakBaseStation0",1),NameP("szNextPathToBaseStation","SneakBaseStation0",1)};
    c.actors.insert(c.actors.end(),{n0,n1});
    c.actors.push_back(Actor(kCloakToggle,"Hub4.TriggerToggleHasCloak","TriggerToggleHasCloak0",{0,0,-500}));
    c.actors.push_back(Actor(kBeans,"Hub4.TakeAllBeansTrigger","TakeAllBeansTrigger0",{0,0,-500},"TakeAllBeans"));
    auto norris=Actor(kNorris,"Hub4.SneakNorris","SneakNorris0",{2000,2000,0},"cat");
    norris.serialized_properties={BoolP("bSneakActive",true),BoolP("bFollowPatrolPoints",true),NameP("firstPatrolPointTag","jp0"),
        FloatP("fOnStoneDistance",128),FloatP("fOnWoodDistance",128)};
    norris.collision_radius=25;norris.collision_radius_serialized=true;
    c.actors.push_back(norris);
    auto j0=Actor(110,"Engine.PatrolPoint","PatrolPoint10",{2050,2000,0},"jp0");
    j0.serialized_properties={NameP("PatrolAnim","Jump"),NameP("NextPatrol_ObjectName","PatrolPoint11")};
    auto j1=Actor(111,"Engine.PatrolPoint","PatrolPoint11",{2150,2000,96},"jp1");
    j1.serialized_properties={NameP("Nextpatrol","jp2")};
    auto j2=Actor(112,"Engine.PatrolPoint","PatrolPoint12",{2300,2000,96},"jp2");
    j2.serialized_properties={NameP("Nextpatrol","jp1")};
    c.actors.insert(c.actors.end(),{j0,j1,j2});
    auto door=Actor(kDoorTrigger,"Engine.Trigger","Trigger0",{0,0,0},"Trigger");door.event="door_base";door.event_serialized=true;
    c.actors.push_back(door);
    return c;
}

sneak::PlayerView Hidden(sneak::Vec3 at){sneak::PlayerView p;p.position=at;p.opacity=.5F;return p;}
void Run(sneak::World& w,const sneak::PlayerView& p,float seconds,std::vector<sneak::Event>* events=nullptr,
         const sneak::SightFn& sight={}){
    for(float t=0;t<seconds;t+=1.F/60)w.Advance(1.F/60,p,events,sight);
}
bool Has(const std::vector<sneak::Event>& events,sneak::EventKind kind,std::string_view key={}){
    for(const auto& e:events)if(e.kind==kind&&(key.empty()||e.key==key))return true;
    return false;
}
unsigned Zero(unsigned){return 0;}

void Cloak(){
    cloak::Config c;
    auto s=cloak::Start(c,true,.5F);
    Check(s.opacity==.5F&&!s.visible&&cloak::Midpoint(c)==.75F&&cloak::FadeRate(c)==1.5F,"cloak start values");
    cloak::Toggle(s);
    unsigned visible=0;
    for(unsigned i=0;i<15;++i)visible+=cloak::Advance(s,c,1.F/60,false,{0,0,0}).cue==cloak::Cue::BecameVisible;
    Check(visible==1&&s.visible&&s.opacity<1,"visible cue once at midpoint");
    for(unsigned i=0;i<20;++i)(void)cloak::Advance(s,c,1.F/60,false,{0,0,0});
    Check(s.opacity==1&&cloak::Seeable(s.opacity),"full fade takes one third of a second");
    cloak::Give(s);
    unsigned invisible=0;
    for(unsigned i=0;i<30;++i)invisible+=cloak::Advance(s,c,1.F/60,false,{0,0,0}).cue==cloak::Cue::BecameInvisible;
    Check(invisible==1&&s.opacity==.5F&&!cloak::Seeable(s.opacity),"cloak fades back to InvisibleValue");
    for(unsigned i=0;i<30;++i)(void)cloak::Advance(s,c,1.F/60,true,{0,0,0});
    Check(s.opacity==1,"aiming forces visible even with the cloak");
    s=cloak::Start(c,true,.5F);
    (void)cloak::Advance(s,c,1.F/60,false,{0,0,0});
    Check(!cloak::Advance(s,c,1.F/60,false,{1,0,0}).moving,"under 2 uu per tick is silent");
    Check(cloak::Advance(s,c,1.F/60,false,{4,0,0}).moving,"3 uu per tick is moving");
    Check(!cloak::Advance(s,c,1.F/30,false,{7,0,0}).moving,"threshold is frame rate independent");
    // 120 uu/s threshold holds at Quest refresh rates (VR walk is 200 uu/s).
    s=cloak::Start(c,true,.5F);(void)cloak::Advance(s,c,1.F/120,false,{0,0,0});
    Check(cloak::Advance(s,c,1.F/120,false,{1.5F,0,0}).moving,"180 uu/s at 120 Hz is moving");
    Check(!cloak::Advance(s,c,1.F/120,false,{2.3F,0,0}).moving,"96 uu/s at 120 Hz is silent");
    Check(cloak::Advance(s,c,1.F/90,false,{3.9F,0,0}).moving,"144 uu/s at 90 Hz is moving");
    Check(cloak::Advance(s,c,1.F/72,false,{6.7F,0,0}).moving,"200 uu/s at 72 Hz is moving");
    Check(cloak::Advance(s,c,1.F/90,false,{300,0,0}).moving,"teleport step counts as moving");
    Check(cloak::HandAlpha(.5F)==.5F&&cloak::HandAlpha(0)==.25F,"hand alpha keeps a floor");
    const float before=s.opacity;
    (void)cloak::Advance(s,c,std::nanf(""),false,{0,0,0});
    Check(s.opacity==before,"invalid clock ignored");
}

void Synthetic(){
    const auto census=Fixture();
    sneak::World w;std::string error;
    Check(w.Load(census,&error),"fixture loads: "+error);
    Check(w.guards().size()==2&&w.points().size()==6&&w.stations().size()==1&&w.nav_points().size()==2,"fixture counts");
    Check(w.points()[w.FindPointByTag("pp0")].next==w.FindPointByTag("pp1"),"Nextpatrol resolves by Tag");
    Check(w.points()[w.FindPointByName("PatrolPoint10")].next==w.FindPointByName("PatrolPoint11"),"NextPatrol_ObjectName resolves by Name");
    Check(w.stations()[0].guard==0&&w.stations()[0].next_point==w.FindPointByName("PatrolPointIdle"),"station links resolve");
    const auto& f0=w.guards()[0];
    Check(f0.kind==sneak::Kind::Filch&&!f0.active&&f0.run_speed==180&&f0.walk_speed==50&&f0.radius==40&&f0.hear_rug==64,"filch values");
    const auto& n0=w.guards()[1];
    Check(n0.kind==sneak::Kind::Norris&&n0.walk_speed==60&&n0.hear_stone==128&&n0.hear_rug==128&&n0.radius==25,"norris values");
    Check(n0.hear_wood==128&&n0.cat_gravity==750&&n0.calc_trajectory&&n0.jump_horizontal==400&&n0.jump_vertical==700,
          "norris class defaults: gravity 750, solved arc, 400/700");
    Check(f0.hear_wood==192&&f0.hear_stone==192,"filch BaseSneakActor hearing defaults");
    Check(w.warnings().size()==1,"only the deliberate unknown route warns");

    // Dormant until its Tag fires; the toggle starts the patrol.
    const auto far=Hidden({-3000,0,0});
    Run(w,far,1);
    Check(w.guards()[0].mode==sneak::Mode::Dormant&&w.guards()[0].location[0]==0,"dormant guard stays put");
    Check(w.Trigger(kFilch)==sneak::TriggerResult::GuardToggled,"guard Tag toggles");
    std::vector<sneak::Event> events;
    Run(w,far,4.5F,&events);
    Check(w.guards()[0].mode==sneak::Mode::Patrol&&w.guards()[0].point==w.FindPointByTag("pp1"),"walked to first point");
    Run(w,far,4.5F,&events);
    Check(Has(events,sneak::EventKind::PatrolEvent,"filch_corner"),"PatrolPoint EventToSend dispatched");

    // Perception: Filch is now walking back toward pp0 (facing -Y).
    sneak::World base=w;
    const auto g=w.guards()[0];
    const sneak::Vec3 ahead{g.location[0]+std::cos(g.yaw)*300,g.location[1]+std::sin(g.yaw)*300,g.location[2]};
    const sneak::Vec3 behind{g.location[0]-std::cos(g.yaw)*150,g.location[1]-std::sin(g.yaw)*150,g.location[2]};
    auto seen=Hidden(ahead);
    Check(!w.CanSee(g,Hidden(behind),{})&&w.CanSee(g,seen,{}),"peripheral vision 0.85");
    Check(!w.CanSee(g,seen,[](const sneak::Vec3&,const sneak::Vec3&){return false;}),"line of sight required");
    Check(!w.CanSee(g,Hidden({g.location[0]+std::cos(g.yaw)*1100,g.location[1]+std::sin(g.yaw)*1100,0}),{}),"sight radius 1000");
    events.clear();w.Advance(1.F/60,seen,&events);
    Check(w.guards()[0].mode!=sneak::Mode::RunLocation&&!Has(events,sneak::EventKind::Detected),"cloaked player in view is not seen");
    seen.opacity=.8F;w.Advance(1.F/60,seen,&events);
    Check(w.guards()[0].mode==sneak::Mode::RunLocation&&Has(events,sneak::EventKind::Detected),"uncloaked player in view is chased");
    Run(w,Hidden({-3000,0,0}),3,&events);
    Check(w.guards()[0].mode==sneak::Mode::LookAround&&Has(events,sneak::EventKind::Sound,sneak::kLanternCreak),"run ends in a lantern look");
    Run(w,Hidden({-3000,0,0}),6,&events);
    Check(w.guards()[0].mode==sneak::Mode::Patrol,"look returns to patrol");

    w=base;
    auto heard=Hidden(behind);heard.moving=true;
    heard.surface=sneak::Surface::Unknown;w.Advance(1.F/60,heard,nullptr);
    Check(w.guards()[0].mode==sneak::Mode::RunLocation,"unknown surface reads as stone (FOOTSTEP_Stone default)");
    w=base;
    {auto far_unknown=Hidden({behind[0]-std::cos(g.yaw)*100,behind[1]-std::sin(g.yaw)*100,behind[2]});
     far_unknown.moving=true;far_unknown.surface=sneak::Surface::Unknown;w.Advance(1.F/60,far_unknown,nullptr);
     Check(w.guards()[0].mode==sneak::Mode::Patrol,"unknown surface beyond stone range is silent");}
    heard.surface=sneak::Surface::Grass;w.Advance(1.F/60,heard,nullptr);
    Check(w.guards()[0].mode==sneak::Mode::Patrol,"grass is silent");
    heard.surface=sneak::Surface::Rug;w.Advance(1.F/60,heard,nullptr);
    Check(w.guards()[0].mode==sneak::Mode::Patrol,"rug carries only 64 uu");
    heard.moving=false;heard.surface=sneak::Surface::Stone;w.Advance(1.F/60,heard,nullptr);
    Check(w.guards()[0].mode==sneak::Mode::Patrol,"standing still is silent");
    heard.moving=true;w.Advance(1.F/60,heard,nullptr);
    Check(w.guards()[0].mode==sneak::Mode::RunLocation,"stone footsteps heard within 192 uu");

    // Casting in view is an instant catch, then a single restart request.
    w=base;
    auto aiming=Hidden(ahead);aiming.aiming=true;
    events.clear();w.Advance(1.F/60,aiming,&events);
    Check(w.caught()&&w.guards()[0].mode==sneak::Mode::Caught,"aiming in view is caught");
    Run(w,aiming,5,&events);
    Check(Has(events,sneak::EventKind::Caught)&&!Has(events,sneak::EventKind::Restart),"scolding before reload");
    Check(Has(events,sneak::EventKind::Bark,"142FilchC6")||Has(events,sneak::EventKind::Bark,"142FilchB2"),"caught bark");
    Run(w,aiming,4,&events);
    unsigned restarts=0;for(const auto& e:events)restarts+=e.kind==sneak::EventKind::Restart;
    Check(restarts==1&&w.restart_requested(),"restart requested exactly once");

    // Filch waits while Harry is in a cutscene.
    w=base;
    auto touching=Hidden(w.guards()[0].location);touching.in_cutscene=true;
    events.clear();Run(w,touching,2,&events);
    Check(w.caught()&&!Has(events,sneak::EventKind::Caught),"catch waits for the cutscene");
    touching.in_cutscene=false;Run(w,touching,.1F,&events);
    Check(Has(events,sneak::EventKind::Caught),"bump catch after the cutscene");
    // Filch turns to Harry and scolds from arm's length, not from inside the player's eye.
    touching.position[0]=w.guards()[0].location[0]+10;touching.position[1]=w.guards()[0].location[1];Run(w,touching,1.5F,&events);
    Check(std::hypot(w.guards()[0].location[0]-touching.position[0],w.guards()[0].location[1]-touching.position[1])>60&&std::cos(w.guards()[0].yaw)>.95F,"scolds from arm's length");

    // Lure: Trigger on a station runs the named guard along the nav graph.
    w=base;
    Check(w.Trigger(kStation)==sneak::TriggerResult::StationLured,"station Tag lures");
    events.clear();w.Advance(1.F/60,far,&events,{},{},Zero);
    Check(w.guards()[0].mode==sneak::Mode::RunToStation&&w.guards()[0].route==w.FindNav("SneakToStationNavPoint0"),"nearest nav node first");
    Check(Has(events,sneak::EventKind::Bark,"142FilchD1"),"run grunt");
    for(unsigned i=0;i<60*12&&w.guards()[0].mode==sneak::Mode::RunToStation;++i)w.Advance(1.F/60,far,nullptr);
    Check(w.guards()[0].mode==sneak::Mode::LookAround&&std::abs(w.guards()[0].location[0]-600)<13,"arrives at station and looks");
    Check(std::abs(w.guards()[0].yaw-1.5707964F)<1e-3F,"faces station rotation");
    Run(w,far,12);
    Check(w.guards()[0].mode==sneak::Mode::Idle&&w.guards()[0].follow_patrol,"station NextPatrolPoint (breathe) idles");

    // A lure with no traceable node falls back to patrol.
    w=base;(void)w.Lure("SneakBaseStation0");
    w.Advance(1.F/60,far,nullptr,[](const sneak::Vec3&,const sneak::Vec3&){return false;});
    Check(w.guards()[0].mode==sneak::Mode::Patrol,"untraceable lure falls back to patrol");

    // Retail quirk: lure on a dormant guard clears bFollowPatrolPoints, so the
    // next activation idles until he notices Harry, then he goes to the station.
    sneak::World fresh;(void)fresh.Load(census);
    (void)fresh.Trigger(kStation);Run(fresh,far,.5F);
    Check(fresh.guards()[0].mode==sneak::Mode::Dormant,"dormant guard ignores a lure");
    (void)fresh.Trigger(kFilch);Run(fresh,far,.5F);
    Check(fresh.guards()[0].mode==sneak::Mode::Idle&&!fresh.guards()[0].follow_patrol,"lured-while-dormant guard idles");
    auto noise=Hidden({fresh.guards()[0].location[0]-100,0,0});noise.moving=true;noise.surface=sneak::Surface::Wood;
    fresh.Advance(1.F/60,noise,nullptr);
    Check(fresh.guards()[0].mode==sneak::Mode::RunLocation,"idle guard still hears");
    Run(fresh,far,10);
    Check(fresh.guards()[0].mode==sneak::Mode::RunToStation||fresh.guards()[0].mode==sneak::Mode::LookAround,"after looking he resumes the lure");

    // Toggling off returns any state to Dormant.
    w=base;(void)w.Trigger(kFilch);w.Advance(1.F/60,far,nullptr);
    Check(w.guards()[0].mode==sneak::Mode::Dormant,"DormantCheckTick");

    // Mrs Norris jumps between authored points.
    w=base;
    double max_z=-1;
    for(unsigned i=0;i<60*8;++i){w.Advance(1.F/60,far,nullptr,{},{},Zero);max_z=std::max<double>(max_z,w.guards()[1].location[2]);}
    Check(max_z>=96,"norris reaches the raised point");
    Check(w.guards()[1].point==w.FindPointByTag("jp1")||w.guards()[1].point==w.FindPointByTag("jp2"),"norris continues patrol after jump");

    // Checkpoint round trip.
    w=base;(void)w.Trigger(kStation);Run(w,far,1);
    const auto saved=w.Serialize();
    sneak::World restored;(void)restored.Load(census);
    Check(restored.Restore(saved)&&restored.Serialize()==saved,"sneak state round trip");
    Check(!restored.Restore("SNEAK 1 1 2 -1 0 0\n")&&!restored.Restore("garbage")&&restored.Serialize()==saved,"restore is transactional");

    // Session: cloak toggles, beans, bark filtering, event graph wiring.
    sneak::Session session;
    Check(session.Load(census)&&session.has_player()&&session.cloak().has_cloak&&session.cloak().opacity==.5F,"session reads InvisibleHarry");
    MapEventGraph graph;
    Check(graph.Load(census),"event graph loads sneak receivers");
    Check(graph.Dispatch("TriggerToggleHasCloak"),"cloak trigger dispatch");
    bool cloak_effect=false;
    for(const auto& e:graph.DrainEffects())if(e.kind==MapEventKind::actor_trigger)cloak_effect=session.OnActorTrigger(e.actor_reference)||cloak_effect;
    Check(cloak_effect&&!session.cloak().has_cloak,"TriggerToggleHasCloak through the graph");
    sneak::PlayerInput input;input.position={-3000,0,0};
    auto out=session.Advance(.25F,input);
    Check(out.sounds.size()==1&&out.sounds[0]==sneak::kCloakVisibleSound,"visible cue sound");
    out=session.Advance(.25F,input);
    Check(out.opacity==1&&out.sounds.empty(),"cue plays once");
    Check(graph.Dispatch("room1_filch"),"guard dispatch");
    bool guard_effect=false;
    for(const auto& e:graph.DrainEffects())guard_effect=e.actor_reference==kFilch&&session.OnActorTrigger(e.actor_reference);
    Check(guard_effect&&session.world().guards()[0].active,"guard Tag through the graph");
    Check(graph.Touch(kDoorTrigger),"door trigger touch");
    bool lure_effect=false;
    for(const auto& e:graph.DrainEffects())lure_effect=e.actor_reference==kStation&&session.OnActorTrigger(e.actor_reference);
    Check(lure_effect,"Trigger Event reaches the station");
    Check(graph.Dispatch("TakeAllBeans"),"beans dispatch");
    for(const auto& e:graph.DrainEffects())(void)session.OnActorTrigger(e.actor_reference);
    out=session.Advance(1.F/60,input);
    Check(out.take_beans==1&&sneak::TakeAllBeans(10)==0&&sneak::TakeAllBeans(30)==5,"TakeAllBeans clamps at zero");
    const sneak::Vec3 uu{-512.6F,128.8F,-80};
    const auto m=sneak::ToSceneMeters(uu);const auto back=sneak::FromSceneMeters(m);
    Check(std::abs(m[0]-2.576F)<1e-4F&&std::abs(m[1]+1.6F)<1e-4F&&std::abs(m[2]-10.252F)<1e-4F&&
          std::abs(back[0]-uu[0])<1e-3F&&std::abs(back[1]-uu[1])<1e-3F&&std::abs(back[2]-uu[2])<1e-3F,"scene metre conversion");
    Check(!sneak::FilchKeyExists("142FilchB5")&&sneak::FilchKeyExists("142filchc6"),"missing barks stay silent");
    const auto session_state=session.Serialize();
    sneak::Session reloaded;(void)reloaded.Load(census);
    Check(reloaded.Restore(session_state)&&reloaded.Serialize()==session_state,"session round trip");
    // Caught through the session reveals Harry and freezes input.
    sneak::Session caught;(void)caught.Load(census);(void)caught.OnActorTrigger(kFilch);
    input.position={0,0,0};
    out=caught.Advance(1.F/60,input);
    Check(out.freeze_player&&out.face_guard==0&&!caught.cloak().has_cloak,"bump catch freezes and reveals");
    bool restart=false;for(unsigned i=0;i<60*7;++i)restart=caught.Advance(1.F/60,input).restart||restart;
    Check(restart,"session restart request");
}

// Campaign wiring: rows 22/23 are castle rows
// with the sneak runtime, and Lev4_Sneak's exit travels into Lev4_Sneak2.
void Campaign(){
    const auto* up=FindQuestMap(kLev4SneakMapId);const auto* down=FindQuestMap(kLev4Sneak2MapId);
    Check(up&&down&&up->package_path=="Maps/Lev4_Sneak.unr"&&down->package_path=="Maps/Lev4_Sneak2.unr","sneak rows declared");
    Check(up->shipped==kShipFullCampaign&&down->shipped==kShipFullCampaign&&HasDeveloperPreviewRules(22)&&HasDeveloperPreviewRules(23),"sneak rows ship with the campaign");
    for(unsigned id=0;id<kQuestMaps.size();++id)
        Check(IsSneakQuestMap(id)==(id==22||id==23)&&sneak::IsSneakMap(id)==IsSneakQuestMap(id),"only 22/23 run the sneak runtime");
    Check(IsWalkingSpellMap(22)&&IsWalkingSpellMap(23)&&HasLumosSpellProfile(22)&&UsesSharedLevelExit(22),"sneak rows walk, cast Lumos, use the shared exit");
    Check(campaign::TravelTarget(*up,"Lev4_Sneak2")==down&&campaign::TravelTarget(*up,{})==down,"CutScene17 ChangeLevel Lev4_Sneak2 targets row 23");
    Check(campaign::TravelTarget(*down,"Lev5_Fluffy")==FindQuestMap(24)&&IsShippedQuestMap(24)==kShipFullCampaign&&HasDeveloperPreviewRules(24)&&
          IsReachableQuestMap(24)==(kShipFullCampaign||DeveloperQuestMapsEnabled()),
          "Lev5_Fluffy (row 24) is the next map");
    Check(QuestHarryActor(22)==291&&QuestHarryActor(23)==484,"InvisibleHarry0 exports");
    Check(IsReachableQuestMap(22)==kShipFullCampaign,"release flows reach the sneak maps with the campaign");
    SetDeveloperQuestMaps(true);
    Check(IsReachableQuestMap(22)&&IsReachableQuestMap(23),"the developer switch reaches both sneak maps");
    SetDeveloperQuestMaps(false);
}

void Owned(const std::filesystem::path& root){
    { // Textures/GenFX.utx is a v61 package used by Lev4_Sneak2's BSP; its P8 textures
      // store mip lazy arrays without the v62 skip offset and must still decode.
        const auto package=root/"Textures/GenFX.utx";
        const auto table=wand::inspect_hp1_package_link_table(package);
        Check(table.status==wand::Hp1ProfileStatus::ok&&table.package_version==61,"GenFX v61 link table: "+table.error);
        std::size_t decoded=0;
        for(const auto& e:table.exports)if(e.qualified_class_name=="Engine.Texture"){
            const auto t=wand::load_hp1_p8_texture(package,e.reference,false);
            if(t.status==wand::Hp1ProfileStatus::ok&&!t.mips.empty())++decoded;
            else Check(t.error.find("lazy-array")==std::string::npos,"GenFX v61 texture decodes: "+t.error);
        }
        Check(decoded>0,"GenFX v61 decodes at least one P8 texture");
        std::cout<<"GENFX_V61_TEXTURES decoded="<<decoded<<'\n';
    }
    for(const auto& [map,harry]:{std::pair{"Lev4_Sneak.unr",291},std::pair{"Lev4_Sneak2.unr",484}}){
        const auto census=wand::inspect_hp1_actor_visuals(root/"Maps"/map);
        Check(census.status==wand::Hp1ProfileStatus::ok&&campaign::CensusHarryActor(census)==harry,
              std::string("census resolves Hub4.InvisibleHarry0 as the player: ")+map);
    }
    struct Expect{const char* map;std::size_t filch,norris,stations,nav,points;};
    for(const auto& e:{Expect{"Lev4_Sneak.unr",8,0,10,20,35},Expect{"Lev4_Sneak2.unr",6,5,19,31,110}}){
        const auto census=wand::inspect_hp1_actor_visuals(root/"Maps"/e.map);
        Check(census.status==wand::Hp1ProfileStatus::ok,std::string("census ")+e.map+": "+census.error);
        sneak::Session session;std::string error;
        Check(session.Load(census,&error),std::string("sneak load ")+e.map+": "+error);
        const auto& w=session.world();
        std::size_t filch=0,norris=0;
        for(const auto& g:w.guards())(g.kind==sneak::Kind::Filch?filch:norris)++;
        Check(filch==e.filch&&norris==e.norris&&w.stations().size()==e.stations&&w.nav_points().size()==e.nav&&w.points().size()==e.points,
              std::string("owned counts ")+e.map);
        Check(session.has_player()&&session.cloak().has_cloak&&session.cloak_config().invisible_value==.5F,"InvisibleHarry0 cloak values");
        for(const auto& s:w.stations())Check(s.guard>=0,"station guard resolves "+s.name);
        if(e.norris>0){
            // SneakNorris class defaults fill what the map leaves unset.
            for(const auto& g:w.guards())if(g.kind==sneak::Kind::Norris)
                Check(g.cat_gravity==750&&g.hear_rug==128,"norris gravity and rug default "+g.name);
            const auto norris=[&](std::string_view n)->const sneak::Guard*{
                for(const auto& g:w.guards())if(g.name==n)return &g;return nullptr;};
            const auto* n3=norris("sneaknorris3");const auto* n1=norris("sneaknorris1");
            Check(n3&&n3->hear_wood==384&&n3->calc_trajectory,"SneakNorris3 hears wood at 384 and solves arcs");
            Check(n1&&!n1->calc_trajectory,"SneakNorris1 uses authored jump speeds");
        }
        // Every nav route reaches its station within a bounded number of hops.
        std::size_t routes=0;
        for(const auto& n:w.nav_points())for(const auto& r:n.routes){
            std::string at=n.name;unsigned hops=0;
            while(at!=r.station&&hops<64){
                const int i=w.FindNav(at);if(i<0)break;
                const auto& rs=w.nav_points()[i].routes;
                const auto it=std::ranges::find_if(rs,[&](const sneak::NavRoute& x){return x.station==r.station;});
                if(it==rs.end())break;
                at=it->next;++hops;
            }
            Check(at==r.station,std::string(e.map)+" route "+n.name+" -> "+r.station+" ends at "+at);
            ++routes;
        }
        // Lure every station from its guard's spawn (no BSP sight: nearest node).
        unsigned arrived=0;
        for(const auto& s:w.stations()){
            sneak::World sim=w;
            if(!sim.guards()[s.guard].active)(void)sim.Trigger(w.guards()[s.guard].actor_reference);  // wake the guard first
            sim.Advance(1.F/60,{},nullptr);
            (void)sim.Lure(s.name);
            sneak::PlayerView far;far.position={1e6F,1e6F,0};far.opacity=.5F;
            bool ok=false;
            for(unsigned i=0;i<60*120&&!ok;++i){
                sim.Advance(1.F/60,far,nullptr,{},{},Zero);
                const auto& g=sim.guards()[s.guard];
                ok=g.mode==sneak::Mode::LookAround&&g.target_is_station;
            }
            arrived+=ok;
        }
        // Every guard with an authored patrol walks it (no geometry clipping here).
        unsigned patrolling=0,with_patrol=0;
        for(std::size_t gi=0;gi<w.guards().size();++gi){
            const auto& g0=w.guards()[gi];
            if(!g0.follow_patrol||(g0.first_patrol_tag.empty()&&g0.first_patrol_object.empty()))continue;
            ++with_patrol;
            sneak::World sim=w;
            if(!sim.guards()[gi].active)(void)sim.Trigger(g0.actor_reference);
            sneak::PlayerView far;far.position={1e6F,1e6F,0};far.opacity=.5F;
            std::vector<int> visited;
            for(unsigned i=0;i<60*180;++i){
                sim.Advance(1.F/60,far,nullptr,{},{},Zero);
                const int at=sim.guards()[gi].last_point;
                if(at>=0&&std::ranges::find(visited,at)==visited.end())visited.push_back(at);
            }
            const auto& end=sim.guards()[gi];
            if(visited.size()>=3||end.mode==sneak::Mode::Idle)++patrolling;
            else std::cout<<"  stalled patrol "<<g0.name<<" visited="<<visited.size()<<" mode="<<sneak::ModeName(end.mode)<<'\n';
        }
        std::cout<<"OWNED_SNEAK_PATROL map="<<e.map<<" patrolling="<<patrolling<<"/"<<with_patrol<<'\n';
        Check(patrolling==with_patrol,std::string("every authored patrol runs ")+e.map);
        MapEventGraph graph;
        Check(graph.Load(census),std::string("owned graph ")+e.map);
        std::size_t receivers=0;
        for(const auto& n:graph.nodes())receivers+=n.class_name.starts_with("hub4.sneak")||n.class_name=="hub4.triggertogglehascloak";
        std::cout<<"OWNED_SNEAK map="<<e.map<<" guards="<<w.guards().size()<<" stations="<<w.stations().size()
                 <<" nav="<<w.nav_points().size()<<" points="<<w.points().size()<<" routes="<<routes
                 <<" lures_arrived="<<arrived<<"/"<<w.stations().size()<<" graph_receivers="<<receivers
                 <<" warnings="<<w.warnings().size()<<'\n';
        for(const auto& warning:w.warnings())std::cout<<"  warning: "<<warning<<'\n';
        Check(arrived==w.stations().size(),std::string("every lure reaches its station ")+e.map);
        Check(receivers==e.filch+e.norris+e.stations+1,"graph admits every sneak receiver");
    }
    // Texture.FootstepSound under Harry, straight from the level BSP.
    for(const char* map:{"Lev4_Sneak.unr","Lev4_Sneak2.unr"}){
        const auto package=root/"Maps"/map;
        sneak::FloorSurfaces floors;
        floors.Load(wand::load_hp1_bsp_topology(package),wand::inspect_hp1_package_link_table(package));
        std::cout<<"OWNED_SNEAK_FLOORS map="<<map<<" floors="<<floors.size()<<" rug="<<floors.Count(sneak::Surface::Rug)
                 <<" wood="<<floors.Count(sneak::Surface::Wood)<<'\n';
        Check(floors.Count(sneak::Surface::Rug)>0&&floors.Count(sneak::Surface::Wood)>0&&floors.Count(sneak::Surface::Stone)>0,"carpets, wood and stone floors");
        std::size_t standing=0,placed=0;
        for(const auto& a:wand::inspect_hp1_actor_visuals(package).actors){
            if(a.qualified_class_name!="Hub4.SneakFilch"&&a.qualified_class_name!="hub4.SneakFilch"&&a.qualified_class_name!="Engine.PlayerStart")continue;
            ++placed;standing+=floors.Under({a.location_unreal.x,a.location_unreal.y,a.location_unreal.z})!=sneak::Surface::Unknown;
        }
        std::cout<<"  standing="<<standing<<"/"<<placed<<'\n';
        Check(placed>0&&standing*4>=placed*3,"placed actors stand on a classified floor");
        for(const auto& floor:floors.floors())if(floor.surface==sneak::Surface::Rug){
            float x=0,y=0;for(const auto& p:floor.outline){x+=p[0];y+=p[1];}
            x/=float(floor.outline.size());y/=float(floor.outline.size());
            const float z=(floor.plane[3]-floor.plane[0]*x-floor.plane[1]*y)/floor.plane[2];
            Check(floors.Under({x,y,z+2},4)==sneak::Surface::Rug,"a carpet is found from just above it");break;
        }
    }
    // Lev4_Sneak: the intro cutscene's 'Trigger room1_filch' reaches SneakFilch0.
    const auto census=wand::inspect_hp1_actor_visuals(root/"Maps"/"Lev4_Sneak.unr");
    sneak::Session session;(void)session.Load(census);
    MapEventGraph graph;(void)graph.Load(census);
    Check(graph.Dispatch("room1_filch"),"owned dispatch");
    bool woke=false;
    for(const auto& e:graph.DrainEffects())if(session.OnActorTrigger(e.actor_reference))woke=true;
    bool any_active=false;for(const auto& g:session.world().guards())any_active=any_active||(g.active&&g.name=="sneakfilch0");
    Check(woke&&any_active,"room1_filch wakes SneakFilch0");
    std::cout<<"OWNED_SNEAK=PASS\n";
}
}  // namespace

int main(int argc,char** argv){
    try{
        Cloak();
        Synthetic();
        Campaign();
        if(argc==2)Owned(std::filesystem::path(argv[1]));
        std::cout<<"SNEAK_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"SNEAK_TESTS=FAIL "<<e.what()<<'\n';return 1;}
}
