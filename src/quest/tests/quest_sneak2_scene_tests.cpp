#define HPVR_QUEST_CPU_ONLY
// Lev4_Sneak2 (campaign row 23) retail-fidelity checks: the room-4
// counterweights (ElevatorTrigger -> ElevatorMover.MoveKeyframe), the levitating
// weight blocks (kMapCharmsScene), the story cast and the cutscene fades.
// Synthetic checks always; owned-data checks with an install root argument or
// HPVR_TEST_HP1_DATA_ROOT (read only).
#include "hpvr/quest_sneak2.h"
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace hpvr;
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}

wand::Hp1ClassDefaultProperty IntP(std::string n,std::int32_t v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.kind=2;p.value.resize(4);std::memcpy(p.value.data(),&v,4);return p;
}
wand::Hp1ClassDefaultProperty FloatP(std::string n,float v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.kind=4;p.value.resize(4);std::memcpy(p.value.data(),&v,4);return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string tag,std::string event={}){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name="A"+std::to_string(ref);
    a.tag=std::move(tag);a.event=std::move(event);return a;
}
DoorDraw ElevatorDoor(std::int32_t ref,std::string tag){
    DoorDraw d;d.actor_reference=ref;d.tag=std::move(tag);d.duration=3;d.motion.count=3;
    d.motion.keys[1].offset_unreal={0,0,80};d.motion.keys[2].offset_unreal={0,0,176};(void)movers::Settle(d.motion,0);return d;
}
void Run(ElevatorRuntime& e,std::vector<DoorDraw>& doors,float seconds){
    for(float t=0;t<seconds;t+=1.F/60){for(auto& d:doors)(void)movers::Advance(d.motion,1.F/60);(void)StepElevators(e,doors);}
}

void TestElevatorRules(){
    Check(sneak2::AcceptMoveKeyframe(0,false,1,3)==1U,"MoveKeyframe from rest");
    Check(!sneak2::AcceptMoveKeyframe(0,true,2,3),"bMoveKey: ignored while moving");
    Check(!sneak2::AcceptMoveKeyframe(1,false,1,3),"same key ignored");
    Check(!sneak2::AcceptMoveKeyframe(0,false,3,3),"key beyond NumKeys ignored");
    Check(sneak2::ElevatorStep(0,2)==1&&sneak2::ElevatorStep(2,0)==-1&&sneak2::ElevatorStep(1,1)==0,"ChangeFrame direction");

    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto t1=Actor(1,"HPBase.ElevatorTrigger","w1_trig1","w1");t1.serialized_properties={IntP("GotoKeyframe",1),FloatP("MoveTime",3)};
    auto t2=Actor(2,"HPBase.ElevatorTrigger","w1_trig2","w1");t2.serialized_properties={IntP("GotoKeyframe",2),FloatP("MoveTime",3)};
    auto t0=Actor(3,"HPBase.ElevatorTrigger","w1_home","w1");  // GotoKeyframe class default 0
    auto dead=Actor(4,"HPBase.ElevatorTrigger","dead");          // no Event: retail does nothing
    auto mover=Actor(10,"Engine.ElevatorMover","w1");
    for(const std::int64_t k:{1,2}){wand::Hp1ClassDefaultProperty p;p.name="KeyPos";p.array_index=k;p.value.resize(12);mover.serialized_properties.push_back(p);}
    census.actors={t1,t2,t0,dead,mover,Actor(11,"Engine.Mover","w1")};
    const auto found=sneak2::LoadElevators(census);
    Check(found.triggers.size()==3&&found.movers.size()==1&&found.triggers[0].key==1&&found.triggers[1].key==2&&found.triggers[2].key==0,
          "census: Event-less ElevatorTrigger dropped, keys read");
    Check(found.movers[0].key_count==3,"KeyPos[2] authored: three keys");
    std::vector<DoorDraw> doors{ElevatorDoor(10,"w1"),ElevatorDoor(11,"w1")};
    doors[0].motion.count=2;  // retail NumKeys default; InterpolateTo still reads KeyPos[2]
    ElevatorRuntime e;
    Check(LoadElevatorRuntime(census,doors,e)&&e.loaded()&&!doors[0].motion.chain&&doors[1].motion.chain&&doors[0].motion.count==3,
          "glue binds only ElevatorMovers and opens their authored keys");
    std::vector<DoorDraw> missing{ElevatorDoor(11,"w1")};ElevatorRuntime none;
    Check(!LoadElevatorRuntime(census,missing,none),"an uncooked ElevatorMover rejects the map");
    Check(TriggerElevator(e,doors,1)&&doors[0].motion.moving&&!doors[1].motion.moving,"trig1 moves the ElevatorMover, not the plain Mover");
    Check(TriggerElevator(e,doors,2)&&e.goals.at(10)==1,"a second call while moving is ignored (bMoveKey)");
    Run(e,doors,3.1F);
    Check(!doors[0].motion.moving&&doors[0].motion.current==1&&doors[0].motion.pose.offset_unreal[2]==80,"weight at +80 after the mover's MoveTime");
    Check(TriggerElevator(e,doors,2),"trig2 accepted at rest");Run(e,doors,3.1F);
    Check(doors[0].motion.current==2&&doors[0].motion.pose.offset_unreal[2]==176,"weight at +176");
    Check(TriggerElevator(e,doors,3),"home trigger");Run(e,doors,3.05F);
    Check(doors[0].motion.current==1&&doors[0].motion.moving,"ChangeFrame steps one key per MoveTime (2 -> 1 -> 0)");
    RestoreElevatorGoals(e,doors);Check(e.goals.at(10)==0,"a restored mid-step mover keeps that step");
    Run(e,doors,3.1F);Check(doors[0].motion.current==0&&e.goals.empty(),"settled at key 0");
    Check(!TriggerElevator(e,doors,99),"other actors fall through");
    Check(e.started_steps==4,"four single-key steps");
}

void TestPeeves(){
    sneak2::PeevesRoute r;r.start={0,0,0};r.points={{100,0,0},{100,100,0}};
    Check(sneak2::PeevesRouteLength(r)==200&&sneak2::PeevesRoutePoint(r,150)==sneak2::Vec3{100,50,0}&&
          sneak2::PeevesRoutePoint(r,999)==sneak2::Vec3{100,100,0},"route: firstPath, then the station");
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto peeves=Actor(7,"Hub4.hub4Peeves","Peeves");peeves.location_unreal={0,0,0};
    wand::Hp1ClassDefaultProperty first;first.name="firstPath";first.text_value="Path1";first.text_value_serialized=true;
    auto station=first;station.name="stationDestination";station.text_value="Station1";
    peeves.serialized_properties={first,station};
    auto path=Actor(8,"HarryPotter.HPath_A","");path.object_name="Path1";path.location_unreal={300,0,0};
    auto stop=Actor(9,"HPBase.baseStation","");stop.object_name="Station1";stop.location_unreal={300,400,0};
    census.actors={peeves,path,stop};
    std::vector<CharacterDraw> draws(1);draws[0].actor_reference=7;draws[0].clips["look"].duration=1;draws[0].clips["fly"].duration=1;
    Hub4PeevesRuntime p;LoadHub4Peeves(census,draws,p);SneakRuntime frame;IntroCutscene scene;
    Check(p.entries.size()==1&&p.entries[0].route.points.size()==2,"hub4Peeves route from firstPath/stationDestination names");
    AdvanceHub4Peeves(p,.1F,draws,frame,{0,0,5},scene);
    Check(draws[0].active_clip=="look"&&draws[0].cutscene_offset==std::array<float,3>{},"waitforTrigger: looks, stays");
    Check(!TriggerHub4Peeves(p,"other")&&TriggerHub4Peeves(p,"peeves")&&!TriggerHub4Peeves(p,"peeves"),"only waitforTrigger answers Trigger");
    AdvanceHub4Peeves(p,.5F,draws,frame,{0,0,5},scene);
    Check(draws[0].active_clip=="fly"&&p.entries[0].phase==Hub4PeevesRuntime::Phase::Flying,"patrol: flies at AirSpeed");
    AdvanceHub4Peeves(p,1,draws,frame,{0,0,5},scene);
    const auto end=frame.ToScene({300,400,0}),start=frame.ToScene({0,0,0});
    Check(p.entries[0].phase==Hub4PeevesRuntime::Phase::Arrived&&std::abs(draws[0].cutscene_offset[0]-(end[0]-start[0]))<1e-4F&&
          std::abs(draws[0].cutscene_offset[2]-(end[2]-start[2]))<1e-4F,"arrives at the baseStation (700 uu at 500 uu/s)");
    {   const float yaw=draws[0].desired_yaw;AdvanceHub4Peeves(p,1,draws,frame,{-500,0,-500},scene);
        Check(draws[0].active_clip=="fly"&&draws[0].desired_yaw==yaw,"at the station: idleAnimName None keeps the flight loop, no turn toward Harry");}
    RestoreHub4Peeves(p,draws);Check(p.entries[0].phase==Hub4PeevesRuntime::Phase::Arrived,"restored away from home: arrived");
    draws[0].active_clip="look";AdvanceHub4Peeves(p,.1F,draws,frame,{0,0,5},scene);
    Check(draws[0].active_clip=="fly","restored at the station: flight loop");
}

void TestStoryCastClips(){
    // Retail names go through the cast cook renames; unmatched names are not bound.
    CharacterDraw twin;twin.actor_reference=5;for(const auto* c:{"run","talk2","breathe"})twin.clips[c].duration=1;
    Check(CookedStoryCastClip("trot",twin,false)=="run"&&CookedStoryCastClip("talk",twin,false)=="talk2"&&
          CookedStoryCastClip("breath",twin,true)=="breathe","twin trot/talk/breath -> run/talk2/breathe");
    twin.clips["talk1"].duration=1;Check(CookedStoryCastClip("talk",twin,false)=="talk1","talk beside an authored talk2 -> talk1");
    Check(CookedStoryCastClip("walk",twin,false).empty()&&CookedStoryCastClip("none",twin,false).empty(),"absent names are not bound");
    Check(CookedStoryCastClip("idlelook",twin,true)=="breathe","a renamed idle sequence binds the cooked breathe");
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto fred=Actor(5,"HarryPotter.Fred","Fred");
    for(const auto& [n,v]:{std::pair{"CutWalkAnim","trot"},{"CutTalkAnim","Talk"},{"CutIdleAnim","breath"}}){
        wand::Hp1ClassDefaultProperty p;p.name=n;p.kind=6;p.text_value=v;p.text_value_serialized=true;fred.serialized_properties.push_back(p);}
    census.actors={fred,Actor(6,"Hub4.Filch","Filch")};
    ChallengeRuntime challenge;auto& scene=challenge.scenes[1];scene.tracks.resize(2);
    scene.tracks[0].actor_reference=5;scene.tracks[1].actor_reference=6;
    std::vector<CharacterDraw> draws{twin};draws.emplace_back().actor_reference=6;
    Check(BindSneakStoryCastClips(challenge,census,draws)==1,"only the story cast is bound");
    const auto& t=scene.tracks[0];
    Check(draws[0].clips.contains(t.walk_clip)&&draws[0].clips.contains(t.talk_clip)&&draws[0].clips.contains(t.idle_clip)&&t.walk_clip=="run",
          "bound clips exist in the cooked draw");
    Check(scene.tracks[1].walk_clip.empty()&&scene.tracks[1].idle_clip=="breathe","guards keep their defaults");
}

void TestRowAndHooks(){
    const auto* row=FindQuestMap(kLev4Sneak2MapId);
    Check(row&&HasCharmsScene(kLev4Sneak2MapId)&&row->counts.charms_blocks==4&&IsSneakQuestMap(kLev4Sneak2MapId)&&row->shipped==kShipFullCampaign,
          "row 23: sneak map with the 4-block charms scene");
    Check(!HasCharmsScene(kLev4SneakMapId),"row 22 unchanged");
    Check(cache::CookRevision(kLev4Sneak2MapId)==53&&cache::CookRevision(kLev4SneakMapId)==55,"cook revision bumped for 23 only");
    for(unsigned id=0;id<=5;++id)Check(!HasCharmsScene(id)||id==3||id==5,"shipped charms rows unchanged");
}

void TestOwned(const std::filesystem::path& root){
    const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Lev4_Sneak2.unr");
    Check(census.status==wand::Hp1ProfileStatus::ok,"Lev4_Sneak2 census");
    // Counterweights.
    const auto el=sneak2::LoadElevators(census);
    Check(el.triggers.size()==4&&el.movers.size()==2,"4 ElevatorTriggers, 2 ElevatorMovers");
    Check(std::ranges::all_of(el.movers,[](const auto& m){return m.key_count==3;}),"ElevatorMovers author KeyPos[1..2]");
    for(const auto& t:el.triggers){
        const bool w1=t.event=="room4_weight1",w2=t.event=="room4_weight2";
        Check((w1||w2)&&t.tag==std::string(w1?"room4_weight1_trig":"room4_weight2_trig")+std::to_string(t.key)&&t.seconds==3,
              "trigK -> GotoKeyframe K, MoveTime 3");
    }
    MapEventGraph graph;Check(graph.Load(census,true),"Sneak2 graph");
    for(const auto* tag:{"room4_weight1_trig1","room4_weight1_trig2","room4_weight2_trig1","room4_weight2_trig2"}){
        Check(graph.Dispatch(tag),"cutscene Trigger room4_weightN_trigK has a receiver");
        bool elevator=false;
        for(const auto& e:graph.DrainEffects())if(e.kind==MapEventKind::actor_trigger)
            elevator=elevator||std::ranges::any_of(el.triggers,[&](const auto& t){return t.actor_reference==e.actor_reference;});
        Check(elevator,"the ElevatorTrigger reaches the actor_trigger hook");
    }
    // Weight blocks and their class-proximity plates (kMapCharmsScene).
    std::vector<ChallengeProp> props;
    for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="hprops.wingardiumblock"){
        ChallengeProp p;p.reference=a.actor_reference;p.name="hprops.wingardiumblock";
        p.minimum={-.7F,0,-.7F};p.maximum={.7F,1.28F,.7F};props.push_back(p);
    }
    CharmsRuntime charms;hpvr_hp1_player_start_report start{};
    Check(LoadCharmsMetadata(root,census,start,0,props,charms,nullptr,false,FindQuestMap(kLev4Sneak2MapId)->counts.charms_blocks)&&
          charms.blocks.size()==4&&charms.valid_plates.size()==4,"4 levitating blocks, 4 WingardiumBlock plates");
    // Each plate starts its floor button (room4_blockplatN), the head of the weight chain.
    auto plates=graph;unsigned buttons=0;
    for(const auto plate:charms.valid_plates){
        Check(plates.Touch(plate),"plate touch");
        for(const auto& e:plates.DrainEffects())buttons+=e.kind==MapEventKind::mover_trigger;
    }
    Check(buttons>=4,"every plate drives its button mover");
    // Story cast admitted by the sneak cast gate and staged by the cutscenes.
    std::set<std::string> cast_classes;
    for(const auto& a:census.actors){const auto c=AsciiFold(a.qualified_class_name);
        if(c=="harrypotter.fred"||c=="harrypotter.george"||c=="tut1.tut1dumbledore")cast_classes.insert(c);}
    Check(cast_classes.size()==3,"Fred, George and Tut1Dumbledore are placed");
    {   // The bound CutWalk/Talk/IdleAnim names exist in the cooked cast draws.
        const auto map=root/"Maps/Lev4_Sneak2.unr";hpvr_hp1_player_start_report ps{};
        Check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&ps)==HPVR_HP1_PROFILE_OK,"Sneak2 player start");
        const float yaw=ps.rotation_units[1]*kTau/65536.0F;
        WorldMetadata world;Check(LoadWorldMetadata(root,map,ps,yaw,&world),"Sneak2 world metadata");
        PreparedGeometry geometry;Check(PrepareGeometryFromOwnedData(root,kLev4Sneak2MapId,ps,yaw,world,geometry),"Sneak2 geometry prepares");
        ChallengeRuntime challenge;auto& scene=challenge.scenes[0];
        for(const auto& a:census.actors){const auto c=AsciiFold(a.qualified_class_name);
            if(c=="harrypotter.fred"||c=="harrypotter.george"||c=="tut1.tut1dumbledore")scene.tracks.emplace_back().actor_reference=a.actor_reference;}
        Check(BindSneakStoryCastClips(challenge,census,geometry.characters)==scene.tracks.size(),"every story cast member is cooked and bound");
        for(const auto& t:scene.tracks){
            const auto d=std::ranges::find(geometry.characters,t.actor_reference,&CharacterDraw::actor_reference);
            const auto cls=AsciiFold(std::ranges::find(census.actors,t.actor_reference,&wand::Hp1ActorVisual::actor_reference)->qualified_class_name);
            Check(!t.walk_clip.empty()&&d->clips.contains(t.walk_clip)&&d->clips.contains(t.idle_clip)&&
                  (t.talk_clip.empty()||d->clips.contains(t.talk_clip)),"bound walk/talk/idle clips are cooked");
            if(cls!="tut1.tut1dumbledore")Check(t.walk_clip=="run"&&!t.talk_clip.empty(),"twins walk with the cooked trot and talk");
        }
    }
    unsigned fades=0;
    for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="hpbase.cutscene")for(const auto& p:a.serialized_properties)
        if(p.text_value_serialized&&AsciiFold(p.name).starts_with("cast")){
            const auto line=AsciiFold(p.text_value);if(line.starts_with("fadein")||line.starts_with("fadeout"))++fades;}
    Check(fades==24,"24 FadeIn/FadeOut lines drive the sneak fade");
    // Data-driven safety: the chapter-1 maps place no ElevatorTrigger.
    for(unsigned id=0;id<=kLastChapterOneMapId;++id)if(const auto* row=FindQuestMap(id)){
        const auto shipped=wand::inspect_hp1_actor_visuals(root/row->package_path);
        Check(shipped.status==wand::Hp1ProfileStatus::ok&&sneak2::LoadElevators(shipped).empty(),"maps 0-5 have no elevators");
    }
    const auto routes=sneak2::LoadPeevesRoutes(census);
    Check(routes.size()==1&&routes[0].tag=="peeves"&&routes[0].points.size()==2&&
          sneak2::PeevesRouteLength(routes[0])>380&&sneak2::PeevesRouteLength(routes[0])<430,"hub4Peeves2: HPath_A1 -> baseStation1");
    std::cout<<"OWNED_SNEAK2=PASS elevators=4/2 blocks=4 plates=4 buttons="<<buttons<<" story_cast=3 fades="<<fades<<'\n';
}
}  // namespace

int main(int argc,char** argv){try{
    TestElevatorRules();TestPeeves();TestStoryCastClips();TestRowAndHooks();
    std::filesystem::path root;
    if(argc>1)root=argv[1];
    else if(const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT"))root=env;
    if(!root.empty()&&std::filesystem::exists(root/"Maps/Lev4_Sneak2.unr"))TestOwned(root);
    std::cout<<"SNEAK2_SCENE=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"SNEAK2_SCENE=FAIL "<<e.what()<<'\n';return 1;}}
