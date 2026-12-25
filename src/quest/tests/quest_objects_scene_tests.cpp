// Objects and characters: map-0 fixtures and story doors, authored mesh actors, null-surface
// mover brushes, new cast in old saves.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool condition,const std::string& message){++checks;if(!condition)throw std::runtime_error(message);}
bool Near(const std::array<float,3>& a,const std::array<float,3>& b,float e=1e-4F){
    return std::abs(a[0]-b[0])<=e&&std::abs(a[1]-b[1])<=e&&std::abs(a[2]-b[2])<=e;}

void TestDoorRules(){
    using namespace tutorial_doors;
    Check(DoorForTag("d1sta")==Door::great_hall&&DoorForTag("jumpexit")==Door::jump_exit&&!DoorForTag("mover")&&!DoorForTag("grandhalldoors"),"story door tags");
    Check(DoorForTrigger("trigger14")==Door::great_hall&&DoorForTrigger("trigger19")==Door::climb_exit&&DoorForTrigger("trigger20")==Door::jump_exit&&!DoorForTrigger("trigger1"),"touch triggers");
    Check(Blocks(Door::great_hall,0)&&!Blocks(Door::great_hall,1)&&!Blocks(Door::climb_exit,0)&&Blocks(Door::climb_exit,1),"climbexit/jumpexit stand open at key 0");
    Check(OpensToKeyOne(Door::defence_class,"cutscene1")&&!OpensToKeyOne(Door::defence_class,"cutscene59"),"CutScene59 shuts the defence class door");
    Check(MayShut(true,0,0)&&MayShut(false,20,5)&&!MayShut(false,20,4),"an exit waits while the 25-bean card is still unpaid");
    Check(RestoredPhase(Door::great_hall,0,false,true)==0&&RestoredPhase(Door::great_hall,1,false,true)==1&&RestoredPhase(Door::great_hall,8,false,true)==1&&RestoredPhase(Door::great_hall,0,true,true)==1,"great hall restore");
    Check(RestoredPhase(Door::defence_class,16,false,true)==1&&RestoredPhase(Door::defence_class,20,true,true)==0&&RestoredPhase(Door::defence_class,20,false,true)==1,"defence class restore never locks Harry out");
    Check(RestoredPhase(Door::jump_exit,14,true,false)==0&&RestoredPhase(Door::jump_exit,14,true,true)==1&&RestoredPhase(Door::jump_exit,14,false,true)==0,"exit restore");
}
// Trigger14 is TT_PawnProximity: the running first-years and Ron open the great hall, nobody
// but Harry shuts an exit (Trigger19/20 are TT_PlayerProximity).
void TestPawnsOpenTheGreatHall(){
    using tutorial_doors::Door;
    TutorialDoorRuntime r;r.leaves={{0,Door::great_hall,{}},{1,Door::great_hall,{}},{2,Door::climb_exit,{}}};
    r.zones={{Door::great_hall,{10,1,0},1.6F,.8F},{Door::climb_exit,{30,1,0},5,.8F}};
    const std::array<float,3> far{-20,1.6F,0};ProgressSave p;p.card_awarded=true;
    const auto run=[&](const std::vector<CharacterDraw>& cast,const ChildSystem& kids,const std::array<float,3>& head){
        std::vector<DoorDraw> doors(3);AdvanceTutorialDoors(r,doors,{},p,head,cast,kids);
        return std::array<bool,3>{doors[0].opening,doors[1].opening,doors[2].opening};};
    CharacterDraw ron;ron.base_origin={-3,.1F,0};ron.cutscene_offset={3,0,0};
    Check(run({ron},{},far)==std::array<bool,3>{false,false,false},"Ron still walking up opens nothing");
    ron.cutscene_offset={11.6F,0,0};
    Check(run({ron},{},far)==std::array<bool,3>{true,true,false},"Ron alone in the zone opens both leaves");
    auto above=ron;above.base_origin[1]=6;Check(!run({above},{},far)[0],"a pawn a storey higher does not");
    auto gone=ron;gone.enabled=false;Check(!run({gone},{},far)[0],"a hidden pawn does not");
    ron.cutscene_offset={33,0,0};Check(!run({ron},{},far)[2],"no pawn shuts the climb exit");
    ChildSystem kids;ChildInstance kid;kid.position={9,.1F,.3F};kids.actors={kid};
    Check(run({},kids,far)[0],"a first-year running into the hall opens it");
    kids.actors[0].active=false;Check(!run({},kids,far)[0],"a destroyed one does not");
    Check(run({},{},{10,1.6F,0})[0]&&run({},{},{30,1.6F,0})[2],"Harry fires his own triggers");
}
void TestRandomFrogs(){
    using namespace random_frogs;
    for(std::uint32_t r=0;r<100;++r)Check(!RollsFrog(100,r)&&RollsFrog(0,r)==(r<30)&&RollsFrog(50,r)==(r<15),"rand(100) < 30 - health*30");
    wand::Hp1ActorVisualCensus census;const auto add=[&](std::int32_t ref,const char* cls,const char* key,bool value){
        wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;
        if(key){wand::Hp1ClassDefaultProperty q;q.name=key;q.boolean_value=value;q.boolean_value_serialized=true;a.serialized_properties.push_back(q);}
        census.actors.push_back(a);};
    add(30,"HProps.WoodChest",nullptr,false);add(20,"HProps.BronzeChest","bRandomBeans",false);add(10,"HProps.BronzeCauldron",nullptr,false);add(40,"HProps.FlipendoVase",nullptr,false);
    const auto containers=RandomBeanContainers(census);
    Check(containers==std::vector<std::int32_t>{10,30},"random by class default unless the mapper says no");
    BeanDraw frog;frog.actor_reference=kModel;frog.source_actor=kModel;frog.kind=1;frog.first=900;frog.count=30;frog.frames=5;frog.duration=2;
    BeanDraw slot;slot.actor_reference=FirstSlot(10);slot.source_actor=10;slot.first=12;slot.count=6;slot.emission={1,2,3};slot.position={2,1,3};
    auto second=slot;second.actor_reference+=1;const std::vector<BeanDraw> cooked{slot,second,frog};
    auto beans=cooked;ProgressSave p;
    Check(!RollRandomFrog(beans,p,containers,10,0)&&beans.size()==3,"a healthy Harry gets his beans");
    p.health=10;Check(!RollRandomFrog(beans,p,containers,20,0)&&!RollRandomFrog(beans,p,containers,10,99),"no frog from an authored chest or a lost roll");
    Check(RollRandomFrog(beans,p,containers,10,0)&&beans.size()==4&&RandomFrogHides(p,beans[0])&&!RandomFrogHides(p,beans[1])&&!RandomFrogHides(p,beans[3]),"the frog replaces slot 0 only");
    Check(beans[3].kind==1&&beans[3].first==900&&beans[3].source_actor==10&&Near(beans[3].position,{3,1,3}),"it borrows the cooked mesh and leaves twice as fast");
    Check(!ChallengeRewardsReady({},kModel,p),"the lending pickup itself is never shown");
    // The choice is a plain progress event: another session shows the same frog, an older save its bean.
    auto reloaded=cooked;std::vector<std::int32_t> not_beans;
    RestoreRandomFrogs(reloaded,p,containers,not_beans);RestoreRandomFrogs(reloaded,p,containers,not_beans);
    Check(reloaded.size()==4&&not_beans==std::vector<std::int32_t>{Pickup(10)},"a restore brings it back once and keeps it out of the bean count");
    Check(!RandomFrogHides(ProgressSave{},beans[0])&&RandomFrogHides(ProgressSave{},beans[3]),"without the event the bean shows");
    // A MusicEvent (and RestartLevelMusic) rewrites the music memory; the frog marker lies outside it.
    for(const std::int32_t source:{1,10,7252,kMaximumSource-1}){
        const auto marker=ChosenEvent(source);
        Check(marker>0&&!world_audio::IsPresentationMemory(marker)&&(marker<kPadlockOpened||marker>kPadlockOpened+kMaximumSource),"frog bank is free of music, warning and padlock markers");}
    world_audio::RememberLevelMusic(p.activated_events,10);world_audio::RememberLevelMusic(p.activated_events,3010);
    Check(RandomFrogHides(p,beans[0])&&!RandomFrogHides(p,beans[3])&&world_audio::RememberedLevelMusic(p.activated_events)==3010,"a music change keeps the frog and its song");
    world_audio::RememberLevelMusic(p.activated_events,0);
    Check(RandomFrogHides(p,beans[0])&&!RandomFrogHides(p,beans[3]),"falling back to the level song keeps the frog");
    // An old save has the marker at 60000 + source: the restore moves it, and leaves a song marker alone.
    ProgressSave old;old.activated_events={5,kLegacyChosenEvent+10,kLegacyChosenEvent+11};
    auto legacy=cooked;not_beans.clear();RestoreRandomFrogs(legacy,old,containers,not_beans);
    Check(old.activated_events==std::vector<std::int32_t>{5,ChosenEvent(10),kLegacyChosenEvent+11}&&legacy.size()==4&&not_beans==std::vector<std::int32_t>{Pickup(10)},
          "an older frog marker is migrated, a song marker is not");
}
void TestPlacement(){
    // Yaw only: player_start_yaw + PI - actor_yaw about the mesh origin.
    // quest_authored_pose.h owns it; the brush-frame derivation must give the same point.
    const std::array<float,3> pivot{.1F,.6F,-.2F},p{.4F,1.1F,.25F};const float scale=1.5F,yaw=.7F;
    const authored_pose::MeshFrame frame{pivot,{1,1,1},{}};
    const auto place=[&](const authored_pose::Rotator& rotation,const std::array<float,3>& q){return authored_pose::MakeMeshPose(yaw,rotation).Rotate(frame.Place(q,scale));};
    Check(Near(place({0,8000,0},p),RotateYaw(ScaleVector(SubtractVector(p,pivot),scale),yaw+kTau*.5F-8000*kTau/65536.F)),"authored yaw is player start + PI - actor yaw");
    Check(Near(place({0,8000,0},pivot),{}),"the mesh origin sits on Location");
    for(const authored_pose::Rotator r:{authored_pose::Rotator{0,8000,0},{1200,-9000,0},{-1500,300,2500},{16384,0,0}}){
        const std::array<float,3> local{-(p[0]-pivot[0])*scale,(p[1]-pivot[1])*scale,-(p[2]-pivot[2])*scale};
        Check(Near(place(r,p),movers::RotateBrushLocal(local,{float(r[0]),float(r[1]),float(r[2])},yaw)),"props and movers share one rotator");
    }
    // A pitched log keeps its length and leaves the floor plane.
    const auto up=place({16384,0,0},{.1F,.6F,.8F});
    Check(std::abs(std::abs(up[1])-1.5F)<1e-3F,"pitch 16384 stands the forward axis up");
    MoverScale m;Check(m.identity()&&!m.mirrored(),"plain mover");m.main={1,-1,1};Check(!m.identity()&&m.mirrored(),"a mirrored brush flips its winding");
}
void TestCheckpointCast(){
    std::vector<CharacterDraw> actors(2);actors[0].actor_reference=10;actors[0].class_name="HarryPotter.Hermione";
    actors[1].actor_reference=11;
    for(const auto* name:{"HarryPotter.E3Draco","HarryPotter.E3Crabbe","Hog1.H202Draco","Hub2.H2Neville","Hub2.H2Crabbe","Hub2.H2Goyle"}){
        actors[1].class_name=name;std::istringstream old("1 10 1 0 0 0 0");
        Check(ReadCheckpointCharacters(old,actors,true),std::string("an old save accepts the new cast member ")+name);
    }
    actors[1].class_name="HarryPotter.Ron";std::istringstream old("1 10 1 0 0 0 0");
    Check(!ReadCheckpointCharacters(old,actors,true),"a missing story character still rejects the save");
}
// A CHALLENGE_WORLD bank of row 14 as builds before the ambient patrol wrote it: it ends in the
// bare count of active gnomes. Same read order as RestoreTransferredProgress.
void TestOptionalCheckpointTail(){
    const auto read=[](const std::string& bank,unsigned optional,std::vector<std::string>& fields){
        std::istringstream in(bank);std::string magic,motion;unsigned version=0,doors=0;fields.clear();
        bool valid=bool(in>>magic>>version>>doors)&&magic=="CHALLENGE_WORLD";
        for(unsigned d=0;d<doors;++d){float f=0;std::int32_t ref=0;in>>ref;for(int i=0;i<11;++i)in>>f;in>>std::quoted(motion);}
        std::vector<CharacterDraw> cast(2);cast[0].actor_reference=30;cast[1].actor_reference=31;cast[1].class_name="HarryPotter.gen_male_2";
        valid=ReadCheckpointCharacters(in,cast,true)&&valid;
        unsigned barrel=0,hits=0,pending=0,active=0;float time=0;std::int32_t scene=0,complete=0,ref=0;
        in>>barrel>>time>>hits>>scene>>complete>>pending;for(unsigned i=0;i<pending;++i)in>>ref;in>>active;for(unsigned i=0;i<active;++i)in>>ref;
        valid=valid&&bool(in);
        for(unsigned i=0;i<optional;++i)if(HasOptionalCheckpointField(in)){std::string field;in>>std::quoted(field);valid=valid&&bool(in);fields.push_back(field);}
        valid=valid&&bool(in);in>>std::ws;return valid&&in.eof();
    };
    const std::string old="CHALLENGE_WORLD 3 1 12 0 0 0 0 0 0 0 0 0 0 0 \"M 1 0\" 1 30 1 0 0 0 0 0 0 0 0 0 1 77 0";
    std::vector<std::string> fields;
    Check(read(old,1,fields)&&fields.empty(),"a row 14 save from before the patrol field still loads");
    Check(read(old,3,fields)&&fields.empty(),"any number of missing optional fields is fine");
    Check(read(old+" ",2,fields)&&fields.empty(),"trailing space too");
    Check(read(old+" \"PD 1\"",1,fields)&&fields==std::vector<std::string>{"PD 1"},"a new save hands over its walkers");
    Check(read(old+" \"a\" \"b\"",2,fields)&&fields.size()==2,"two fields in order");
    Check(!read(old+" \"a\" 5",1,fields),"left-over data still rejects the save");
    Check(!read(old.substr(0,old.size()-5),1,fields),"a truncated bank is still refused");
}
void TestRows(){
    Check(HasAmbientPatrol(4)&&HasAmbientPatrol(14)&&!HasAmbientPatrol(5)&&!HasAmbientPatrol(16),"ambient patrol rows");
    for(const auto& map:kQuestMaps)if(HasAmbientPatrol(map.id))Check(!IsPreDungeonQuestMap(map.id),"one owner for the patrol layer");
    Check(IsAuthoredDecorClass("harrypotter.transteachersdesk",false)&&!IsAuthoredDecorClass("dprops.toilet",false)&&IsAuthoredDecorClass("hog1.h202gargoyle",true),"decor classes");
}
void TestGhost(){
    AmbientGhost g;CharacterDraw a;a.base_origin={0,2,0};const std::array<float,3> harry{40,2,0};
    Check(AdvanceAmbientGhost(g,a,harry,119)&&a.enabled&&Near(a.cutscene_offset,{0,0,0}),"the ghost waits idleSleep 120 s");
    (void)AdvanceAmbientGhost(g,a,harry,2);(void)AdvanceAmbientGhost(g,a,harry,1);
    Check(Near(a.cutscene_offset,{2,0,0}),"then drifts to Harry at 100 uu/s");
    for(int i=0;i<200&&g.approaching;++i)(void)AdvanceAmbientGhost(g,a,harry,.1F);
    Check(!g.approaching&&g.away[1]==0&&std::abs(a.cutscene_offset[0]-34)<.5F,"within 300 uu it leaves in a level direction");
    for(int i=0;i<900&&!g.approaching;++i)(void)AdvanceAmbientGhost(g,a,harry,.1F);
    Check(g.approaching,"beyond 5000 uu it returns");
}
void TestLooseObjectsField(){
    ChildSystem children;ChildSpawner spawner;spawner.choices={{9001,3.F}};spawner.path={{{0,0,0},0,false},{{4,0,0},0,false},{{8,0,0},0,true}};children.spawners={spawner,spawner};
    std::vector<PassingZone> zones(2);loose_beans::Field beans;
    Check(LooseObjectsField(beans,zones,children).empty(),"nothing dropped, nothing written");
    beans.Lay({1.25F,.18F,-2},3);zones[1].fired=true;
    ChildInstance walker;walker.model_reference=9001;walker.spawner=1;walker.waypoint=2;walker.position={5,.1F,0};walker.speed=3;walker.yaw=1.5F;
    auto gone=walker;gone.active=false;children.actors={gone,walker};
    const auto written=LooseObjectsField(beans,zones,children);std::istringstream in(written);std::string field;
    Check(HasOptionalCheckpointField(in)&&bool(in>>std::quoted(field))&&!HasOptionalCheckpointField(in),"one quoted field");
    loose_beans::Field b2;std::vector<PassingZone> z2(2);auto c2=children;c2.actors.clear();
    Check(RestoreLooseObjects(field,b2,z2,c2)&&b2.beans().size()==1&&Near(b2.beans()[0].position,{1.25F,.18F,-2})&&b2.beans()[0].id==3,"the bean lies where it fell");
    Check(!z2[0].fired&&z2[1].fired&&c2.actors.size()==1&&c2.actors[0].waypoint==2&&Near(c2.actors[0].position,{5,.1F,0}),"the spent trigger stays spent and the student walks on");
    const auto refused=[&](std::string text){auto b=b2;auto z=z2;auto c=c2;return !RestoreLooseObjects(text,b,z,c)&&b.beans().size()==1&&c.actors.size()==1;};
    Check(refused("")&&refused("OBJECTS2 0 0")&&refused(field+" 1")&&refused(field.substr(0,field.size()/2))&&refused("OBJECTS1 0 3 0 0 0 0"),"bad data changes nothing");
}
// Beans dropped as Harry faints fall and rest during the faint; none is collected meanwhile.
void TestLooseBeansSettleDuringFaint(){
    loose_beans::Field field;const std::array<float,3> harry{0,.84F,0},gnome{1,.84F,0};
    Check(field.Drop(harry,gnome,3)==3,"three beans dropped");
    const loose_beans::Trace floor=[](const std::array<float,3>& at,const std::array<float,3>& d,std::array<float,3>* n){
        if(n)*n={0,1,0};return d[1]<-1e-6F?at[1]/-d[1]:INFINITY;};
    for(int i=0;i<72;++i)field.Settle(.05F,floor);  // the 3.6 s faint
    Check(field.beans().size()==3,"nothing collected while fainted");
    for(const auto& b:field.beans())Check(b.resting&&std::abs(b.position[1]-loose_beans::kRadius)<.02F,"bean rests on the floor, not in the air");
}
void TestPassableMovers(){
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;std::vector<DoorDraw> doors(3);
    for(int i=0;i<3;++i){wand::Hp1ActorVisual a;a.actor_reference=doors[std::size_t(i)].actor_reference=i+1;
        if(i){wand::Hp1ClassDefaultProperty p;p.name=i==1?"bBlockPlayers":"bBlockActors";p.boolean_value=false;p.boolean_value_serialized=true;a.serialized_properties.push_back(p);}
        census.actors.push_back(a);}
    BindMoverAuthoring(doors,census);
    Check(!doors[0].passable&&doors[1].passable&&!doors[2].passable,"only bBlockPlayers/bCollideActors False lets Harry through a mover");
}
void TestPadlock(){
    ProgressSave p;ChallengeProp prop;prop.reference=77;prop.name=std::string(kHiddenPadlock);
    Check(!PadlockVisible(p,prop),"a bHidden padlock starts unseen");
    RememberChallengeEvent(p,77);Check(PadlockVisible(p,prop),"its first Trigger shows it");
    RememberChallengeEvent(p,77+kPadlockOpened);Check(!PadlockVisible(p,prop),"the second one opens it");
    prop.name="hprops.padlock";Check(PadlockVisible(p,prop),"other padlocks are untouched");
}
struct Loaded {std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;std::vector<DoorDraw> doors;};
hpvr_hp1_player_start_report Start(const std::filesystem::path& map,float& yaw){
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)==HPVR_HP1_PROFILE_OK,"player start");
    yaw=start.rotation_units[1]*kTau/65536.0F;return start;}
void TestOwned(const std::filesystem::path& root){
    {   // Map 0: 60 -> 78 fixtures, 5 -> 15 movers.
        const auto map=root/"Maps/Lev_Tut1.unr";float yaw=0;const auto start=Start(map,yaw);
        WorldMetadata world;Check(LoadWorldMetadata(root,map,start,yaw,&world),"map 0 metadata");
        // The floor snap of the old classes needs ground: a level sheet every 0.4 m is enough here.
        std::vector<GpuVertex> sheets;
        for(float y=-120;y<120;y+=.4F)for(const auto& p:{std::array{-900.F,-900.F},std::array{900.F,-900.F},std::array{0.F,1200.F},std::array{0.F,1200.F},std::array{900.F,-900.F},std::array{-900.F,-900.F}}){
            GpuVertex v{};v.position[0]=p[0];v.position[1]=y;v.position[2]=p[1];sheets.push_back(v);}
        const auto ground=BuildCollisionTriangles(sheets,static_cast<std::uint32_t>(sheets.size()));
        Loaded l;std::uint32_t fixture_vertices=0;std::size_t fixtures=0;std::vector<KnightDraw> knights;
        const auto flames=world.flames.size(),glows=world.glows.size();
        Check(LoadOwnedSceneProps(root,map,start,yaw,world.lights,ground,&l.vertices,&l.pixels,&l.layers,&fixture_vertices,&fixtures,&world.glows,&world.flames,&knights),"map 0 fixtures");
        Check(LoadIntroDoors(root,map,start,yaw,world.lights,256,256,&l.vertices,&l.pixels,&l.layers,&l.doors),"map 0 movers");
        std::cout<<"map0 fixtures="<<fixtures<<" flames="<<flames<<"->"<<world.flames.size()<<" glows="<<glows<<"->"<<world.glows.size()<<" doors="<<l.doors.size()<<" layers="<<l.layers<<'\n';
        Check(fixtures==78&&l.doors.size()==15,"all 78 fixtures and 15 movers load");
        // Trigger types straight from the map.
        const auto census=wand::inspect_hp1_actor_visuals(map);unsigned zones=0;
        for(const auto& a:census.actors)if(const auto kind=AsciiFold(a.qualified_class_name)=="engine.trigger"?tutorial_doors::DoorForTrigger(AsciiFold(a.object_name)):std::nullopt){
            unsigned type=0;for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)=="triggertype"&&p.value.size()==1)type=p.value[0];
            Check((type==1)==tutorial_doors::PawnsTouch(*kind)&&type<2,"PawnsTouch follows TriggerType");++zones;}
        Check(zones==3,"three story door triggers");
        Check(std::ranges::all_of(l.doors,[](const auto& d){return d.vertex_count>0&&!d.collision_only;}),"every map-0 mover is drawn");
        unsigned story=0;for(const auto& d:l.doors)story+=tutorial_doors::DoorForTag(d.tag)?1U:0U;
        Check(story==8,"eight story door leaves");
    }
    {   // Map 10: the chase gates keep their irongate texture only in the authored Polys.
        const auto map=root/"Maps/Lev2_HogFront_3.unr";float yaw=0;const auto start=Start(map,yaw);Loaded l;
        Check(LoadIntroDoors(root,map,start,yaw,{},256,256,&l.vertices,&l.pixels,&l.layers,&l.doors),"map 10 movers");
        unsigned gates=0;
        for(const auto& d:l.doors)if(d.tag=="chasegate"){
            Check(!d.collision_only&&d.vertex_count==36,"a chase gate leaf is drawn");++gates;
            std::set<std::uint32_t> materials;for(std::uint32_t i=0;i<d.vertex_count;++i)materials.insert(l.vertices[d.first_vertex+i].texture_layer);
            Check(materials.size()==2,"a leaf carries its iron and edge materials");
        }
        Check(gates==2,"two chase gate leaves");
    }
    {   // Map 14: TriggerSpwnBsChrOnPPnt3/4 send a girl and a boy across the corridor when Hermione passes.
        const auto map=root/"Maps/Lev3_Intro.unr";float yaw=0;const auto start=Start(map,yaw);const auto census=wand::inspect_hp1_actor_visuals(map);
        std::vector<CharacterDraw> cast(3);
        cast[0].class_name="HarryPotter.gen_fem_5";cast[1].class_name="HarryPotter.gen_male_2";cast[2].class_name="Tut1.Tut1Hermione";
        for(int i=0;i<3;++i){auto& d=cast[std::size_t(i)];d.actor_reference=9000+i;d.clips["run"];d.clips["breathe"];}
        ChildSystem children;std::vector<PassingZone> zones;
        const auto route=patrol_loop::LoadRoute(census);
        Check(route&&route->walkers.size()==14,"14 patrolling students of Lev3_Intro in spite of the blank name in PatrolPoint10");
        for(const auto& w:route->walkers)Check(patrol_loop::LoopLength(*route,w.first)>1&&w.walk_anim=="walk","a closed walk");
        Check(LoadPassingStudents(census,start,yaw,cast,children,zones)&&zones.size()==2&&children.spawners.size()==2,"two passing-student triggers");
        for(const auto& s:children.spawners)Check(s.path.size()==3&&s.path.back().destroy&&s.choices.size()==1,"a three-point walk that ends with bDestroyPawn");
        GpuVertex v{};std::vector<GpuVertex> sheet;const float y=children.spawners[0].path[0].position[1]-1;
        for(const auto& p:{std::array{-900.F,-900.F},std::array{900.F,-900.F},std::array{0.F,1200.F},std::array{0.F,1200.F},std::array{900.F,-900.F},std::array{-900.F,-900.F}}){
            v.position[0]=p[0];v.position[1]=y;v.position[2]=p[1];sheet.push_back(v);}
        const auto ground=BuildCollisionTriangles(sheet,6);std::vector<DoorDraw> doors;
        cast[2].enabled=true;cast[2].base_origin=AddVector(zones[0].position,{50,0,0});
        AdvancePassingStudents(children,zones,cast,doors,ground,.1F);Check(children.actors.empty(),"nobody walks before Hermione comes");
        cast[2].base_origin=zones[0].position;
        for(int i=0;i<3;++i)AdvancePassingStudents(children,zones,cast,doors,ground,.1F);
        Check(children.actors.size()==2&&children.actors[0].active&&children.actors[0].model_reference!=children.actors[1].model_reference,"one student each, once");
        for(int i=0;i<4000&&children.destroyed<2;++i)AdvancePassingStudents(children,zones,cast,doors,ground,.1F);
        Check(children.destroyed==2,"both leave at the end of the walk");
        ResetPassingStudents(children,zones);Check(children.actors.empty()&&!zones[0].fired,"a restore arms the triggers again");
    }
    for(const auto& [file,expected]:{std::pair<const char*,std::size_t>{"Lev2_Fire2.unr",15},{"Lev2_fire1.unr",12},{"Lev3_Troll.unr",26},{"Lev4_Sneak2.unr",57}}){
        std::set<std::int32_t> solid;const auto actors=AuthoredMeshActors(root,root/"Maps"/file,&solid);
        std::map<std::string,unsigned> classes;for(const auto& a:actors)++classes[AsciiFold(a.qualified_class_name)];
        std::cout<<file<<" mesh_actors="<<actors.size()<<" solid="<<solid.size();for(const auto& [name,n]:classes)std::cout<<' '<<name<<'='<<n;std::cout<<'\n';
        Check(actors.size()==expected,std::string("authored mesh actors of ")+file);
    }
}
}  // namespace
int main(int argc,char** argv){
    try{
        TestDoorRules();TestPawnsOpenTheGreatHall();TestPlacement();TestRandomFrogs();TestCheckpointCast();TestOptionalCheckpointTail();TestRows();TestGhost();TestLooseObjectsField();TestLooseBeansSettleDuringFaint();TestPassableMovers();TestPadlock();
        if(argc==2)TestOwned(argv[1]);
        std::cout<<"quest_objects_scene_tests passed "<<checks<<" checks"<<(argc==2?" (owned)":"")<<'\n';return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
