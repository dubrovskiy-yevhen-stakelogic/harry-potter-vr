// Engine.BlockAll / BlockPlayer volumes, chests on every row,
// the 25 uu walking step, broken-sink collision and cast riders.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <bit>
#include <set>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& message){++checks;if(!value)throw std::runtime_error(message);}
bool Near(float a,float b,float e=.001F){return std::abs(a-b)<=e;}
constexpr float kUu=kMetersPerUnrealUnit;
wand::Hp1ActorVisual Actor(std::int32_t ref,const char* cls,float x,float y,float z,std::int32_t yaw=0){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;a.object_name=std::string(cls)+std::to_string(ref);
    a.location_unreal={x,y,z};a.location_serialized=true;a.rotation_units={0,yaw,0};return a;
}
void Bytes(wand::Hp1ActorVisual& a,const char* name,std::vector<std::uint8_t> value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.value=std::move(value);a.serialized_properties.push_back(std::move(p));
}
void Float(wand::Hp1ActorVisual& a,const char* name,float value){
    std::vector<std::uint8_t> bytes(4);std::memcpy(bytes.data(),&value,4);Bytes(a,name,bytes);
}
void Flag(wand::Hp1ActorVisual& a,const char* name,bool value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.boolean_value=value;p.boolean_value_serialized=true;a.serialized_properties.push_back(p);
}
void Size(wand::Hp1ActorVisual& a,float r,float h){a.collision_radius=r;a.collision_height=h;a.collision_radius_serialized=a.collision_height_serialized=true;}
wand::Hp1ActorVisual Box(std::int32_t ref,float x,float y,float z,float r,float w,float h,std::int32_t yaw=0){
    auto a=Actor(ref,"Engine.BlockAll",x,y,z,yaw);Size(a,r,h);Bytes(a,"CollideType",{2});if(w>0)Float(a,"CollisionWidth",w);return a;
}
std::vector<block_volumes::Volume> Load(std::vector<wand::Hp1ActorVisual> actors,bool block_alls=true){
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;census.actors=std::move(actors);
    auto v=LoadBlockVolumes(census,{},0,block_alls);Check(v.has_value(),"volumes load");return *v;
}
// The per-frame rule of ResolvePlayerMovement, without the world geometry.
std::array<float,3> Walk(const std::vector<block_volumes::Volume>& volumes,std::array<float,3> p,std::array<float,3> step,unsigned frames){
    for(unsigned i=0;i<frames;++i){auto s=step;(void)block_volumes::Slide(volumes,kHarryBlockBody,p,s);
        (void)block_volumes::Limit(volumes,kHarryBlockBody,p,s);p=AddVector(p,s);}
    return p;
}
std::array<float,3> At(float x,float y,float z){return {y*kUu,z*kUu,-x*kUu};}  // Unreal -> scene, start at the origin

void TestShapes(){
    auto bare=Actor(1,"Engine.BlockAll",0,0,0);
    auto shape=block_volumes::ReadShape(bare);
    Check(shape.radius==10&&shape.height==10&&shape.width==10&&!shape.box()&&shape.blocks_players&&!shape.movable,
        "Engine.Keypoint defaults: an upright 10/10 cylinder");
    shape=block_volumes::ReadShape(Box(2,0,0,0,768,0,256));
    Check(shape.box()&&shape.width==768,"a box without CollisionWidth is square (Lev_Tut2 ring)");
    shape=block_volumes::ReadShape(Box(3,0,0,0,768,64,256));
    Check(shape.width==64,"the authored CollisionWidth is the local Y half extent");
    auto cylinder=Actor(4,"Engine.BlockAll",0,0,0);Size(cylinder,32,64);Float(cylinder,"CollisionWidth",8);
    Check(!block_volumes::ReadShape(cylinder).box()&&block_volumes::ReadShape(cylinder).width==32,"a width on a cylinder is inert");
    auto ghost=Box(5,0,0,0,16,16,16);Flag(ghost,"bBlockPlayers",false);
    auto off=Box(6,0,0,0,16,16,16);Flag(off,"bCollideActors",false);
    auto actors_only=Box(7,0,0,0,16,16,16);Flag(actors_only,"bBlockActors",false);
    auto player=Actor(8,"Engine.BlockPlayer",0,0,0);Size(player,50,96);
    const auto volumes=Load({ghost,off,actors_only,player,Actor(9,"Engine.BlockMonsters",0,0,0),Actor(10,"Engine.Trigger",0,0,0)});
    Check(volumes.size()==2&&volumes[0].actor==7&&volumes[1].actor==8&&volumes[0].block_all&&!volumes[1].block_all,
        "bBlockPlayers / bCollideActors decide; bBlockActors and BlockMonsters do not concern Harry");
    Check(Load({actors_only,player},false).size()==1,"row 16 takes only its BlockPlayer");
    // Yaw 16384: local X looks along +Y (scene +x), local Y along -X (scene +z).
    const auto turned=Load({Box(11,0,0,0,100,10,50,16384)});
    Check(Near(std::abs(turned[0].axes[0][0]),1)&&Near(std::abs(turned[0].axes[1][2]),1)&&Near(turned[0].axes[2][1],1),"box axes follow the actor yaw");
    auto rolled=Box(12,0,0,0,128,16,160);rolled.rotation_units={0,0,-4208};
    const auto tilted=Load({rolled});
    Check(tilted[0].axes[2][1]>.90F&&tilted[0].axes[2][1]<.93F,"Lev4_Sneak BlockAll1 keeps its roll");
}
void TestSolver(){
    // A gate 256 x 32 x 256 uu across the way, 10 m high like Lev2_HogFront BlockAll3/4.
    const auto gate=Load({Box(1,200,0,0,16,128,512)});
    const float r=kPlayerCapsuleRadiusMeters;
    auto p=Walk(gate,{0,0,0},{0,0,-.05F},200);
    Check(Near(p[2],-(200-16)*kUu+r,.004F)&&Near(p[0],0),"a straight walk stops at the gate face");
    p=Walk(gate,{0,0,0},{.03F,0,-.05F},200);
    Check(p[2]>-(200-16)*kUu+r-.004F||p[0]>128*kUu+r-.004F,"an oblique walk slides, it never crosses the gate");
    // Creeping slower than the resting slack must not leak through.
    p=Walk(gate,{0,0,-(200-16)*kUu+r+.01F},{0,0,-.0012F},4000);
    Check(p[2]>-(200-16)*kUu+r-.004F,"a creeping stick does not leak through");
    // Never deepen instead of forbid: inside, every way out is open.
    const std::array<float,3> inside{0,0,-200*kUu};
    p=Walk(gate,inside,{0,0,.05F},40);Check(Near(p[2],inside[2]+2,.01F),"a player placed inside walks out");
    auto step=std::array<float,3>{0,-.5F,0};
    (void)block_volumes::Slide(gate,kHarryBlockBody,{0,512*kUu+kPlayerCapsuleHalfHeightMeters+.1F,-200*kUu},step);
    Check(step==std::array<float,3>{0,-.5F,0},"a fall onto a top is not the walker's fault");
    Check(Walk(gate,{0,20,0},{0,0,-.05F},200)[2]<-9,"above the volume the way is free");
    // A corner of two boxes stops, it does not oscillate through.
    const auto corner=Load({Box(1,200,0,0,16,128,200),Box(2,150,120,0,64,16,200)});
    p=Walk(corner,{0,0,0},{.04F,0,-.05F},400);
    Check(block_volumes::Depth(corner[0],kHarryBlockBody,p)<.005F&&block_volumes::Depth(corner[1],kHarryBlockBody,p)<.005F&&p[2]>-(200-16)*kUu,"a corner holds");
    // Limit only shortens a move that another solver made.
    step={.05F,.1F,-.05F};
    Check(block_volumes::Limit(gate,kHarryBlockBody,{0,0,-(200-16)*kUu+r+.001F},step)&&step[2]==0&&step[0]==.05F&&step[1]==.1F,"limit keeps the free axis");
    // Tilted guard: blocks a walker and lets one pass well beside it.
    auto roll=Box(3,200,0,0,16,128,160);roll.rotation_units={0,0,-4208};const auto tilted=Load({roll});
    Check(Walk(tilted,{0,0,0},{0,0,-.05F},200)[2]>-(200-16)*kUu-.01F,"a banked box blocks");
    Check(Walk(tilted,{6,0,0},{0,0,-.05F},200)[2]<-9,"and is no wider than authored");
    // Broom flight: tops and undersides stop it too (Lev_Tut2 BlockAll0).
    const auto lid=Load({Box(4,0,0,500,3072,0,32)});
    const auto under=At(0,0,500-32);std::array<float,3> from{0,under[1]-kPlayerCapsuleHalfHeightMeters-.01F,0},to=from;to[1]+=.04F;
    Check(block_volumes::Blocks(lid,kHarryBlockBody,from,to)&&!block_volumes::Blocks(lid,kHarryBlockBody,to,from),"the lid stops a climb and lets the broom sink");
}
void TestCarriedAndClimb(){
    auto mover=Actor(6,"Engine.Mover",0,0,0);
    {wand::Hp1ClassDefaultProperty p;p.name="AttachTag";p.text_value="plat";p.text_value_serialized=true;mover.serialized_properties.push_back(p);}
    auto carried=Box(7,200,0,0,16,64,32);carried.tag="plat";Flag(carried,"bStatic",false);
    auto fixed=Box(8,200,0,0,16,64,32);fixed.tag="plat";
    auto volumes=Load({mover,carried,fixed});
    Check(volumes.size()==2&&volumes[0].carrier==6&&volumes[1].carrier==0,"Mover.AttachTag carries the bStatic=False block only");
    DoorDraw door;door.actor_reference=6;door.open_offset={0,-3,0};door.phase=1;std::vector<DoorDraw> doors{door};
    PoseBlockVolumes(volumes,doors);
    Check(Near(volumes[0].center[1],volumes[0].authored_center[1]-3)&&Near(volumes[0].axes[2][1],1)&&volumes[1].center==volumes[1].authored_center,
        "the carried block follows its mover");
    doors[0].phase=0;PoseBlockVolumes(volumes,doors);Check(Near(volumes[0].center[1],volumes[0].authored_center[1]),"and returns with it");
    const auto gate=Load({Box(1,50,0,100,2,64,60)});
    ClimbMotion climb{true,{0,0,0},{0,1.5F,0},{0,1.5F,-.7F}};
    Check(!ClimbClearOfVolumes(gate,climb)&&!climb.active,"a mantle does not lead through a thin invisible wall");
    climb={true,{3,0,0},{3,1.5F,0},{3,1.5F,-.7F}};
    Check(ClimbClearOfVolumes(gate,climb)&&climb.active,"a clear mantle stays");
}
void TestRows(){
    for(unsigned id=0;id<30;++id){
        const bool expected=id==0||id==1||id==2||id==3||id==4||id==5||id==11||id==14||id==16||id==17||id==22||id==23||id==28;
        Check(UsesBlockVolumes(id)==expected,"block volume rows "+std::to_string(id));
        Check(!(UsesBlockVolumes(id)&&(HasCreatureRuntime(id)||UsesBlockAllFences(id)||HasTrollChapter(id)||HasChessBoard(id)||HasFluffyBoss(id))),
            "one owner per map "+std::to_string(id));
    }
}
std::vector<CollisionTriangle> Quad(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c,std::array<float,3> d){
    std::vector<GpuVertex> v;for(const auto& p:{a,b,c,a,c,d})v.push_back({{p[0],p[1],p[2]},{0,0},{0,0},0,0,0,0});
    return BuildCollisionTriangles(v,6);
}
// Lev5_Chess start-hall walkway: a tread 25 uu up is walked, a higher one is not.
void TestStepHeight(){
    const auto world=[](float rise,bool lid){
        std::vector<CollisionTriangle> t;const auto add=[&](auto q){t.insert(t.end(),q.begin(),q.end());};
        add(Quad({-5,0,5},{5,0,5},{5,0,-2},{-5,0,-2}));add(Quad({-5,0,-2},{5,0,-2},{5,rise,-2},{-5,rise,-2}));
        add(Quad({-5,rise,-2},{5,rise,-2},{5,rise,-8},{-5,rise,-8}));
        if(lid)add(Quad({-5,2.0F,-1.9F},{5,2.0F,-1.9F},{5,2.0F,-8},{-5,2.0F,-8}));
        return t;};
    const auto walk=[](const std::vector<CollisionTriangle>& t){
        std::array<float,3> p{0,kPlayerCapsuleHalfHeightMeters,0};
        for(unsigned i=0;i<120;++i){LocomotionMove m;Check(ResolveCollisionMovement(t,p,{0,0,-.04F},&m),"walk resolves");p=AddVector(p,m.displacement);}
        return p;};
    Check(kWalkStepUpMeters==.5F,"Engine.Pawn MaxStepHeight 25 uu");
    auto p=walk(world(.44F,false));Check(p[2]<-4&&Near(p[1],.44F+kPlayerCapsuleHalfHeightMeters,.01F),"a 22 uu step is walked up");
    p=walk(world(.60F,false));Check(p[2]>-2&&Near(p[1],kPlayerCapsuleHalfHeightMeters,.01F),"a 30 uu step is not");
    p=walk(world(.44F,true));Check(p[2]>-2.2F,"no step without head room");
    // A drop beside a tread rests on it (the axis has no floor within reach).
    for(const float gap:{.05F,.15F,.25F}){
        JumpMotion jump{true,0,0,{0,0,0}};std::array<float,3> q{0,.44F+kPlayerCapsuleHalfHeightMeters+.3F,-2+gap};
        const auto t=world(.44F,false);LocomotionMove m;
        for(unsigned i=0;i<90&&jump.active;++i){Check(StepJump(t,jump,q,{0,0,0},1/72.F,&m),"drop resolves");q=AddVector(q,m.displacement);}
        Check(!jump.active&&q[1]>kPlayerCapsuleHalfHeightMeters-.01F&&q[1]<.44F+kPlayerCapsuleHalfHeightMeters+.01F,"a drop beside a tread lands");
    }
    // A ramp that ends against the hidden riser of the next slab, as the wedges of the walkway do.
    std::vector<CollisionTriangle> ramp;const auto add=[&](auto q){ramp.insert(ramp.end(),q.begin(),q.end());};
    add(Quad({-5,0,5},{5,0,5},{5,0,-1},{-5,0,-1}));add(Quad({-5,0,-1},{5,0,-1},{5,.16F,-1.3F},{-5,.16F,-1.3F}));
    add(Quad({-5,0,-1.3F},{5,0,-1.3F},{5,.16F,-1.3F},{-5,.16F,-1.3F}));add(Quad({-5,.16F,-1.3F},{5,.16F,-1.3F},{5,.16F,-8},{-5,.16F,-8}));
    p=walk(ramp);Check(p[2]<-4&&Near(p[1],.16F+kPlayerCapsuleHalfHeightMeters,.01F),"a slope leads over its own hidden riser");
}
void TestSinksAndRiders(){
    std::vector<GpuVertex> v;const auto quad=[&](float x){for(const auto& p:std::array<std::array<float,3>,6>{{{x,0,0},{x,1,0},{x,1,1},{x,0,0},{x,1,1},{x,0,1}}})v.push_back({{p[0],p[1],p[2]},{0,0},{0,0},0,0,0,0});};
    quad(0);quad(5);
    auto collision=BuildCollisionTriangles(v,12);
    ChallengeProp sink;sink.reference=42;sink.name="hprops.trollthrowsink";sink.first=6;sink.count=6;
    ChallengeProp pipe=sink;pipe.reference=43;pipe.name="hprops.pipe";pipe.first=0;
    auto runs=BindPropCollision("hprops.trollthrowsink",{pipe,sink},v,collision);
    Check(runs.size()==1&&runs[0].reference==42&&runs[0].first==2&&runs[0].triangles.size()==2,"the sink's own triangles are found");
    const std::array<float,3> at{5,1,.5F};
    Check(OverlapsCollisionWall(collision,at),"an intact sink blocks");
    bool broken=true;const auto gone=[&](std::int32_t){return broken;};
    Check(SyncPropCollision(runs,collision,gone)==1&&!OverlapsCollisionWall(collision,at)&&collision.size()==4,"a broken sink does not");
    Check(OverlapsCollisionWall(collision,{0,1,.5F}),"its neighbours stay");
    broken=false;Check(SyncPropCollision(runs,collision,gone)==1&&OverlapsCollisionWall(collision,at)&&SyncPropCollision(runs,collision,gone)==0,"a retry restores it");
    // An actor that arrived on a mover-carried mark rides down with it.
    NpcRuntime rt;rt.riders.push_back({6,7,{0,2,0}});
    DoorDraw door;door.actor_reference=6;door.open_offset={0,-.5F,0};std::vector<DoorDraw> doors{door};
    IntroCutscene cut;cut.playing=true;cut.locations.push_back({7,"Harry1",{0,2,0}});
    CutsceneTrack track;track.actor_reference=1;track.position={.1F,2,.1F};track.commands[0]="Moveto Harry1";track.commands[1]="Sleep 3";track.next_command=2;cut.tracks.push_back(track);
    std::vector<CharacterDraw> cast(1);cast[0].actor_reference=1;cast[0].base_origin={0,0,0};cast[0].cutscene_offset={.1F,2,.1F};
    doors[0].phase=1;(void)FollowMoverNavRiders(rt,doors,cut);
    Check(cut.tracks[0].position[1]==2,"without a cast only the mark moves (grounds rows carry riders themselves)");
    doors[0].phase=0;(void)FollowMoverNavRiders(rt,doors,cut);
    doors[0].phase=1;(void)FollowMoverNavRiders(rt,doors,cut,&cast);
    Check(Near(cut.tracks[0].position[1],1.5F)&&Near(cast[0].cutscene_offset[1],1.5F)&&Near(cast[0].cutscene_offset[0],.1F),"the arrived actor rides the mover");
}
// APawn::Mount: only PolyFlags 0x1000 walls lead up, by at most 96.5 uu, and only in their direction.
void TestMountWalls(){
    const auto ledge=[](float rise,std::uint32_t flags){
        std::vector<GpuVertex> v;const auto quad=[&](std::array<std::array<float,3>,4> q,std::uint32_t f){
            for(const unsigned i:{0U,1U,2U,0U,2U,3U})v.push_back({{q[i][0],q[i][1],q[i][2]},{0,0},{0,0},0,f,0,0});};
        quad({{{-5,0,5},{5,0,5},{5,0,-2},{-5,0,-2}}},0);quad({{{-5,0,-2},{5,0,-2},{5,rise,-2},{-5,rise,-2}}},flags);
        quad({{{-5,rise,-2},{5,rise,-2},{5,rise,-8},{-5,rise,-8}}},kPolyMountable);
        return v;};
    const auto climbs=[&](float rise,std::uint32_t flags,std::array<float,3> request,float height=0,float minimum=.34F,float z=-1.69F,bool finish=false){
        const auto v=ledge(rise,flags);const auto t=BuildCollisionTriangles(v,static_cast<std::uint32_t>(v.size()));
        auto walls=BindMountWalls(v,v.size(),{},5);ClimbMotion climb;
        std::array<float,3> at{0,kPlayerCapsuleHalfHeightMeters+height,z};
        if(!BeginClimb(t,at,request,&climb,minimum,&NearMountWalls(walls,{},at),finish||z!=-1.69F))return false;
        for(unsigned i=0;finish&&i<200&&climb.active;++i){LocomotionMove m;if(!StepClimb(t,climb,at,.08F,&m))return false;at=AddVector(at,m.displacement);}
        return !finish||(!climb.active&&Near(at[1],rise+kPlayerCapsuleHalfHeightMeters,.01F));};
    Check(kMaxMountHeightMeters==96.5F*.02F,"HarryPotter.Harry MaxMountHeight 96.5 uu");
    Check(climbs(1.28F,kPolyMountable,{0,0,-.05F}),"a flagged 64 uu wall is climbed");
    Check(climbs(1.92F,kPolyMountable|0x20U,{0,0,-.05F}),"and a 96 uu one");
    Check(!climbs(2.1F,kPolyMountable,{0,0,-.05F}),"105 uu is too high");
    Check(!climbs(1.28F,0x20U,{0,0,-.05F}),"an unflagged wall is not (its flagged top does not count)");
    Check(!climbs(1.28F,0x20U,{0,0,-.05F},.9F,.04F),"not in a jump either");
    Check(climbs(1.28F,kPolyMountable,{0,0,-.05F},.9F,.04F),"a jump catches the flagged edge");
    Check(!climbs(1.28F,kPolyMountable,{0,0,.05F}),"walking away from it does not climb");
    // Map 11, log ditch: a landing left the capsule 1.4 cm into the 1.92 m wall it then walked into; the mantle was refused
    // from that contact (UE1 APawn::Mount starts there). Contact up to the 2 cm landing graze climbs, deeper does not.
    const float touching=-2.F+kPlayerCapsuleRadiusMeters;
    Check(climbs(1.92F,kPolyMountable,{0,0,-.05F},0,.34F,touching-.014F,true),"a mantle starts and finishes from 1.4 cm wall contact");
    Check(climbs(1.92F,kPolyMountable,{0,0,-.05F},0,.34F,touching-.002F,true),"and from a graze");
    Check(!climbs(1.92F,kPolyMountable,{0,0,-.05F},0,.34F,touching-.04F),"4 cm inside a wall is not a stance to climb from");
    // A mover brush carries its walls with it.
    const auto v=ledge(1.28F,kPolyMountable);DoorDraw door;door.actor_reference=9;door.first_vertex=0;door.vertex_count=static_cast<std::uint32_t>(v.size());door.open_offset={0,-5,0};
    std::vector<DoorDraw> doors{door};auto walls=BindMountWalls(v,0,doors,5);
    Check(walls.world.empty()&&walls.movers.size()==1&&walls.movers[0].walls.size()==2,"only the steep flagged faces of a mover");
    Check(NearMountWalls(walls,doors,{0,.84F,-1.7F}).size()==2,"at rest it is near");
    doors[0].phase=1;Check(NearMountWalls(walls,doors,{0,.84F,-1.7F}).empty(),"and gone when the mover left");
}
// Bench helper: `<exe> <data_root> cachewalls <map> <x> <y> <z>`: the walls of the COOKED scene cache
// (data_root/Cache/Scenes/map-N.hpvc, what the runtime loads) within 0.8 m of a point.
void CacheWalls(const std::filesystem::path& data_root,char** arg){
    const unsigned id=std::stoul(arg[0]);const std::array<float,3> c{std::stof(arg[1]),std::stof(arg[2]),std::stof(arg[3])};
    cache::Reader reader(data_root/"Cache/Scenes"/("map-"+std::to_string(id)+".hpvc"),id,cache::ComputeSourceFingerprint(data_root,id));
    const auto reserve=prepared_codec::kMaxFrontendVertexReserve+((HasGnomes(id)||HasGroundsRuntime(id))?kPreparedGnomeVertexReserve:0);
    auto g=ReadPreparedGeometry(reader,reserve);reader.Finish();
    WallContact d;(void)OverlapsCollisionWall(g.collision,c,&d);
    std::cout<<"CACHEWALLS map="<<id<<" triangles="<<g.collision.size()<<" depth_at_point="<<d.depth<<'\n';
    for(const auto& t:g.collision){const float r=.8F;
        if(std::abs(t.normal[1])<kWalkableNormalY&&t.maximum[0]>c[0]-r&&t.minimum[0]<c[0]+r&&t.maximum[2]>c[2]-r&&t.minimum[2]<c[2]+r&&t.maximum[1]>c[1]-1&&t.minimum[1]<c[1]+1.5F)
            std::cout<<"  wall n="<<t.normal[0]<<','<<t.normal[1]<<','<<t.normal[2]<<" v="<<t.vertices[0][0]<<','<<t.vertices[0][1]<<','<<t.vertices[0][2]
                     <<" / "<<t.vertices[1][0]<<','<<t.vertices[1][1]<<','<<t.vertices[1][2]<<" / "<<t.vertices[2][0]<<','<<t.vertices[2][1]<<','<<t.vertices[2][2]<<'\n';}
}
// Retail KeyNum binding (quest_mover_route.inl): Lev2_Inc_A LoopMover0 (saved at key 1) starts at key 0, and
// the DoubleDoors (2-key TriggerOpenTimed, saved at key 1) keep the saved pose shut and open to retail key 0.
void TestRetailMoverKeyNum(){
    struct Prop {std::string name;std::vector<std::uint8_t> value;};
    struct Actor {std::string qualified_class_name;std::vector<Prop> serialized_properties;};
    const auto keyed=[](float y0,float y1,float yaw0,float yaw1){movers::Motion m;m.count=2;
        m.keys[0].offset_unreal={0,y0,0};m.keys[1].offset_unreal={0,y1,0};m.keys[0].rotation_units={0,yaw0,0};m.keys[1].rotation_units={0,yaw1,0};
        (void)movers::Settle(m,0);return m;};
    {DoorDraw lift;lift.looping=true;lift.motion=keyed(0,256,0,0);
     BindRetailMoverKey(lift,Actor{"Engine.LoopMover",{{"KeyNum",{1}}}});
     Check(lift.motion.current==0&&Near(lift.motion.pose.offset_unreal[1],-256.F,.001F),"LoopMover saved at key 1 starts 256 uu lower, at retail key 0");
     auto again=lift.motion;BindRetailMoverKey(lift,Actor{"Engine.LoopMover",{{"KeyNum",{1}}}});
     Check(lift.motion.pose.offset_unreal[1]==again.pose.offset_unreal[1],"bound once only");
     lift.loop_started=false;lift.motion.current=0;lift.motion.pose.offset_unreal[1]=0;SettleIdleLoopMover(lift);
     Check(Near(lift.motion.pose.offset_unreal[1],-256.F,.001F),"an old save's idle pose settles back at the key");}
    {DoorDraw door;door.initial_state="triggeropentimed";door.open_seconds=1.F;door.motion=keyed(0,0,0,16384);
     BindRetailMoverKey(door,Actor{"Engine.Mover",{{"KeyNum",{1}}}});
     Check(door.keyed_open_timed&&door.motion.current==0&&Near(door.motion.keys[0].rotation_units[1],0.F,.001F)&&
           Near(door.motion.keys[1].rotation_units[1],-16384.F,.001F)&&Near(door.delay,1.F,.001F),
           "DoubleDoors: pose 0 = the saved shut key 1, pose 1 = retail key 0, the no-op DoOpen is a MoveTime wait");}
    {DoorDraw plain;plain.initial_state="triggeropentimed";plain.motion=keyed(0,0,0,16384);
     BindRetailMoverKey(plain,Actor{"Engine.Mover",{{"KeyNum",{0}}}});
     Check(!plain.keyed_open_timed&&Near(plain.motion.keys[1].rotation_units[1],16384.F,.001F),"KeyNum 0 movers are untouched");
     DoorDraw toggle;toggle.initial_state="triggertoggle";toggle.motion=keyed(0,0,0,16384);
     BindRetailMoverKey(toggle,Actor{"Engine.Mover",{{"KeyNum",{1}}}});
     Check(!toggle.keyed_open_timed&&Near(toggle.motion.keys[1].rotation_units[1],16384.F,.001F),"other KeyNum 1 movers keep their keys");}
    std::cout<<"RETAIL_KEYNUM ok\n";
}
// (Lev2_Fire1 rock corridor): a jump that starts deep against one face (a semisolid brush bit) may
// leave by any way "not deeper" than that start, measured over all faces. One air substep then crossed a thin wall it
// had never touched (WaterfallStone3), and Harry fell out of the world. The capsule centre never passes through a wall.
void TestNoWallTunnel(){
    std::vector<CollisionTriangle> t;const auto add=[&](auto q){t.insert(t.end(),q.begin(),q.end());};
    add(Quad({-5,0,5},{5,0,5},{5,0,-5},{-5,0,-5}));                // floor (both sides of the wall)
    add(Quad({-5,0,0},{5,0,0},{5,4,0},{-5,4,0}));                  // wall A: the thin plane z=0
    add(Quad({0,0,.2F},{0,0,3},{0,4,3},{0,4,.2F}));                // post B: the plane x=0, z .2..3
    for(const float dt:{.05F,1/72.F})for(const float speed:{4.F,6.F})for(const float gap:{.002F,.005F,.01F}){
        const std::array<float,3> from{gap,kPlayerCapsuleHalfHeightMeters,.32F};
        WallContact start;Check(OverlapsCollisionWall(t,from,&start)&&start.depth>.28F,"the start is deep against post B only");
        JumpMotion jump{true,6.0F,0,from};auto p=from;
        for(unsigned i=0;i<unsigned(3/dt)&&jump.active;++i){LocomotionMove m;Check(StepJump(t,jump,p,{0,0,-speed*dt},dt,&m),"jump resolves");
            p=AddVector(p,m.displacement);
            Check(p[2]>0,"the jump never crosses wall A: dt "+std::to_string(dt)+" speed "+std::to_string(speed)+" gap "+std::to_string(gap)+
                  " z "+std::to_string(p[2]));}
    }
    // The frame guard: a walk or push that would carry the centre through wall A keeps only its vertical part.
    {LocomotionMove m;m.displacement={0,-.05F,-.3F};const std::array<float,3> c{2,kPlayerCapsuleHalfHeightMeters+.1F,.1F};
     Check(GuardWallCrossing(t,c,c,m,false)&&m.displacement[2]==0&&Near(m.displacement[1],-.05F,1e-6F),"a crossing move keeps its drop only");
     LocomotionMove ok;ok.displacement={0,0,.3F};Check(!GuardWallCrossing(t,c,c,ok,false)&&Near(ok.displacement[2],.3F,1e-6F),"moves away from it are untouched");
     // The tracked head drifted the centre 3 mm behind the face, then the jump slid on through. From the centre last
     // accepted the whole crossing shows, and Harry goes back to the front.
     const std::array<float,3> drifted{2,c[1],-.003F};LocomotionMove on;on.displacement={0,-.02F,-.13F};
     Check(GuardWallCrossing(t,c,drifted,on,true)&&Near(drifted[2]+on.displacement[2],c[2],1e-6F),"a drift behind the face is undone");
     // A new segment (teleport, restore, recenter, a far head move) is not guarded on its first frame: a
     // centre that starts behind the face is not held there, the resolver's push-out brings it back.
     Check(WallGuardStart(true,c,drifted)==&c,"a near centre is guarded from the one last accepted");
     Check(WallGuardStart(false,c,drifted)==nullptr,"after a reset there is no segment start");
     Check(WallGuardStart(true,c,{2,c[1],-.8F})==nullptr,"a far jump starts a new segment");}
    // An air step whose foot goes down through a floor lands on it (a wedge slide has no floor test of its own).
    {float y=-9;const float h=kPlayerCapsuleHalfHeightMeters;
     Check(FootThroughFloor(t,{1,h+.05F,1},{1.1F,h-.2F,1},&y)&&Near(y,0.F,1e-4F),"a foot through the floor finds it");
     Check(!FootThroughFloor(t,{1,h+.3F,1},{1,h+.1F,1},&y),"a drop that stays above it does not");
     Check(!FootThroughFloor(t,{6,h+.05F,1},{6,h-.2F,1},&y),"nor one beside its edge");}
    // A blocker push toward wall A from just in front of it is clipped; one along it or away is kept.
    {const float h=kPlayerCapsuleHalfHeightMeters;const std::array<float,3> b{2,h+.1F,.31F};
     const auto into=ClipPushByWalls(t,b,{.02F,0,-.4F});Check(Near(into[2],0.F,1e-6F)&&Near(into[0],.02F,1e-6F),"a push through the wall slides along it");
     const auto away=ClipPushByWalls(t,b,{0,0,.05F});Check(Near(away[2],.05F,1e-6F),"a push away from it is kept");}
    std::cout<<"NO_WALL_TUNNEL ok\n";
}
// A scene without a Harry track (Lev3_Lumos CutScene3 BridgeCam) seats the cast Harry at
// the player with the player's heading, so neither the scene's last first-person frames nor its release turn him.
void TestUntrackedHarrySeat(){
    IntroCutscene scene;scene.tracks.resize(1);scene.tracks[0].actor_reference=77;scene.tracks[0].camera=true;
    std::vector<CharacterDraw> actors(2);
    actors[0].actor_reference=5;actors[0].player=true;actors[0].base_origin={10,0,10};actors[0].yaw=actors[0].desired_yaw=1.2F;
    actors[1].actor_reference=77;actors[1].yaw=.3F;
    Matrix4 head{};head[0]=head[5]=head[10]=head[15]=1;  // looking down -Z
    const std::array<float,3> eye{125.9F,5.0F+kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters,-75.51F};
    SeatUntrackedHarry(scene,actors,eye,head);
    const auto feet=AddVector(actors[0].base_origin,actors[0].cutscene_offset);
    Check(Near(feet[0],125.9F)&&Near(feet[1],5.0F)&&Near(feet[2],-75.51F),"the cast Harry stands where the player stands");
    Check(Near(std::abs(actors[0].yaw),kTau*.5F,1e-5F)&&actors[0].desired_yaw==actors[0].yaw,"and faces the player's heading (-Z)");
    Check(Near(actors[1].yaw,.3F),"a cast actor with a track keeps its own yaw");
    ViewPose cast{};Check(BuildActorEye(feet,actors[0].yaw,1.6F,&cast),"eye builds");
    Matrix4 m{};Check(BuildRigidTransform(cast,&m)&&Near(-m[8],0.F,1e-4F)&&Near(-m[10],-1.F,1e-4F),"its eye looks where the player looked");
    std::cout<<"UNTRACKED_HARRY_SEAT ok\n";
}
// A jump or fall that starts slightly inside a wall leaves it instead of hanging until FALL_WATCHDOG.
void TestOverlappedJump(){
    std::vector<CollisionTriangle> t;const auto add=[&](auto q){t.insert(t.end(),q.begin(),q.end());};
    add(Quad({-5,0,5},{5,0,5},{5,0,-5},{-5,0,-5}));add(Quad({1,0,-5},{1,0,5},{1,4,5},{1,4,-5}));
    for(const float depth:{.02F,.06F,.12F})for(int h=0;h<8;++h){
        const float a=h*kTau/8;const std::array<float,3> from{1-kPlayerCapsuleRadiusMeters+depth,kPlayerCapsuleHalfHeightMeters,0};
        Check(OverlapsCollisionWall(t,from),"the start is inside the wall");
        JumpMotion jump;auto p=from;Check(StartJump(t,p,jump),"jump starts");float peak=0;
        for(unsigned i=0;i<400&&jump.active;++i){LocomotionMove m;Check(StepJump(t,jump,p,{std::sin(a)*.04F,0,std::cos(a)*.04F},1/72.F,&m),"jump resolves");
            p=AddVector(p,m.displacement);peak=std::max(peak,p[1]-from[1]);
            Check(p[0]<=from[0]+.002F,"never deeper into the wall");}
        Check(!jump.active&&peak>.8F&&Near(p[1],from[1],.02F),"the jump rises and lands");
    }
    // Lev3 (116.93,1.74,-25.53): the edge of a sloped slab whose side wall ends flush with it. Walking
    // stands there by its contact height; a drop onto it has to land by the same rule.
    std::vector<CollisionTriangle> slab;const auto put=[&](auto q){slab.insert(slab.end(),q.begin(),q.end());};
    put(Quad({-5,2.5F,0},{5,-1,0},{5,-1,-5},{-5,2.5F,-5}));put(Quad({-5,2.5F,0},{5,-1,0},{5,-4,0},{-5,-4,0}));
    for(const float z:{-.01F,-.05F,-.15F}){
        std::array<float,3> p{0,2.2F,z};JumpMotion jump{true,0,0,p};LocomotionMove m;
        for(unsigned i=0;i<200&&jump.active;++i){Check(StepJump(slab,jump,p,{0,0,0},1/72.F,&m),"slab drop resolves");p=AddVector(p,m.displacement);}
        Check(!jump.active&&Near(p[1],.75F+kPlayerCapsuleHalfHeightMeters,.03F),"a drop onto the edge of a slope lands");
        std::array<float,3> out{};bool grounded=false;
        Check(TryCollisionPosition(slab,p,{0,0,-.02F},&out,&grounded),"and walks on from there");
    }
    // Lev2_Fire1 (-169.05,5.64,-113.13): the edge of a hidden riser touches the capsule 1 cm before the floor does.
    std::vector<CollisionTriangle> nook;const auto lay=[&](auto q){nook.insert(nook.end(),q.begin(),q.end());};
    lay(Quad({-5,0,5},{5,0,5},{5,0,-5},{-5,0,-5}));lay(Quad({-5,.02F,-.07F},{5,.02F,-.07F},{5,-1,-.07F},{-5,-1,-.07F}));
    std::array<float,3> low{0,1.2F,0};JumpMotion drop{true,0,0,low};
    WallContact touch;Check(OverlapsCollisionWall(nook,{0,kPlayerCapsuleHalfHeightMeters,0},&touch)&&touch.depth<.02F,"the riser grazes the capsule on the floor");
    for(unsigned i=0;i<200&&drop.active;++i){LocomotionMove m;Check(StepJump(nook,drop,low,{0,0,0},1/72.F,&m),"nook drop resolves");low=AddVector(low,m.displacement);}
    Check(!drop.active&&Near(low[1],kPlayerCapsuleHalfHeightMeters,.02F),"a grazing corner does not hold the capsule in the air");
}
// A fall held between two up-facing slopes too steep to stand on is a landing
// (UE1 physFalling ditch rule), not an endless fall that FALL_WATCHDOG ends with a faint.
void TestWedgedFall(){
    std::vector<CollisionTriangle> t;const auto add=[&](auto q){t.insert(t.end(),q.begin(),q.end());};
    const float run=4/std::tan(kTau/6);  // 60 degree faces: normal y .5, below kWalkableNormalY
    add(Quad({-run,4,-5},{-run,4,5},{0,0,5},{0,0,-5}));add(Quad({0,0,-5},{0,0,5},{run,4,5},{run,4,-5}));
    for(const auto& tri:t)Check(std::abs(tri.normal[1])<kWalkableNormalY,"the faces are too steep to stand on");
    std::array<float,3> p{0,3,0};JumpMotion jump{true,0,0,{0,5,0}};float seconds=0,wedged=-1;
    for(unsigned i=0;i<72*8&&jump.active;++i){LocomotionMove m;Check(StepJump(t,jump,p,{0,0,0},1/72.F,&m),"wedge fall resolves");
        p=AddVector(p,m.displacement);seconds+=1/72.F;if(wedged<0&&Wedged(jump))wedged=seconds;}
    Check(jump.active&&Wedged(jump)&&wedged>0&&wedged<3,"the fall stops in the crease and stands there");
    Check(jump.elapsed<.05F&&jump.wedged_for>0,"a wedged pawn collects no time in the air (FALL_WATCHDOG), only wedged time");
    const float rest=p[1];
    for(unsigned i=0;i<72*4;++i){LocomotionMove m;(void)StepJump(t,jump,p,{.01F,0,0},1/72.F,&m);p=AddVector(p,m.displacement);}
    Check(Wedged(jump)&&jump.elapsed<.05F&&p[1]>rest-.03F,"it stays wedged for good without a faint");
    std::cout<<"WEDGE_PUSH wedged_for="<<jump.wedged_for<<" at="<<p[0]<<','<<p[1]<<','<<p[2]<<'\n';
    Check(jump.wedged_for>3.5F,"pushing into a face holds him in place: WEDGE_RETURN time runs");
    // Walking along the crease is standing in a ditch (retail allows it for good): no WEDGE_RETURN time.
    {auto q=p;auto j=jump;float most=0;
     for(unsigned i=0;i<72*4;++i){LocomotionMove m;(void)StepJump(t,j,q,{0,0,.01F},1/72.F,&m);q=AddVector(q,m.displacement);most=std::max(most,j.wedged_for);}
     Check(Wedged(j)&&q[2]>p[2]+1.5F&&most<.1F,"moving along the crease keeps Harry standing there without WEDGE_RETURN time: moved "+
         std::to_string(q[2]-p[2])+" most "+std::to_string(most));}
    const auto safe=jump.safe_origin;
    Check(StartJump(t,p,jump)&&jump.active&&jump.velocity>0&&!Wedged(jump)&&jump.safe_origin==safe&&jump.wedged_for==0,"a wedged pawn may jump");
    float peak=p[1];
    for(unsigned i=0;i<72;++i){LocomotionMove m;(void)StepJump(t,jump,p,{0,0,0},1/72.F,&m);p=AddVector(p,m.displacement);peak=std::max(peak,p[1]);}
    Check(peak>rest+.8F,"and the jump rises out of the crease");
    // A plain fall over nothing still counts its time in the air.
    JumpMotion fall{true,0,0,{0,0,0}};std::array<float,3> q{50,10,0};
    for(unsigned i=0;i<72;++i){LocomotionMove m;(void)StepJump(t,fall,q,{0,0,0},1/72.F,&m);q=AddVector(q,m.displacement);}
    Check(fall.active&&!Wedged(fall)&&fall.elapsed>.9F,"an open fall is not wedged");
}
// StartJump judges the stance the way the walk rests Harry: a UE1 cylinder on a slope or a rim jumps
// on the first press. Only a gap nothing explains takes the port's HOVER_DROP fallback.
void TestSlopeJump(){
    const float run=2.F;  // 45 degree ramp rising along +x, flat ground at y 0 for x < 0
    std::vector<CollisionTriangle> t=Quad({-10,0,-5},{-10,0,5},{0,0,5},{0,0,-5});
    const auto ramp=Quad({0,0,-5},{0,0,5},{run,run,5},{run,run,-5});t.insert(t.end(),ramp.begin(),ramp.end());
    // A round bottom resting on the face stands r/n.y-r above the axis floor; the cylinder rim is on the ramp.
    std::array<float,3> p{1.F,0,0};float floor=0,contact=-1e9F;
    Check(FindCollisionGroundHeight(t,p[0],p[2],1.F,&floor,kStageGroundSearchUpMeters,&contact),"ramp floor");
    p[1]=contact+kPlayerCapsuleHalfHeightMeters;const float gap=contact-floor;
    std::cout<<"SLOPE_JUMP axis_gap="<<gap<<'\n';
    Check(gap>.08F&&gap<.2F,"the round bottom resting on the 45 degree ramp stands above the axis floor (the old refusal case)");
    JumpMotion j{};Check(StartJump(t,p,j)&&j.velocity>4.8F,"a Harry walking on a 45 degree ramp jumps on the first press");  // retail JumpZ 245 uu/s
    std::array<float,3> hover{-5.F,kPlayerCapsuleHalfHeightMeters+.15F,0};JumpMotion h{};
    Check(StartJump(t,hover,h)&&h.active&&h.velocity==0,"an unexplained 0.15 m gap drops Harry (HOVER_DROP fallback)");
    Check(WedgeReturnStandable(t,{-5.F,kPlayerCapsuleHalfHeightMeters,0})&&WedgeReturnStandable(t,p),"flat ground and the ramp stance are standable");
    Check(!WedgeReturnStandable(t,{-5.F,kPlayerCapsuleHalfHeightMeters+1,0})&&!WedgeReturnStandable(t,{40,kPlayerCapsuleHalfHeightMeters,0}),
        "air above the floor and a spot with no floor are not");
    // a lift (a post here) stands where he jumped: he goes back beside it, but not through a wall of the level
    const auto box=[](std::vector<CollisionTriangle>& to,float x0,float x1,float z0,float z1){
        for(const auto& side:{Quad({x0,0,z0},{x1,0,z0},{x1,2,z0},{x0,2,z0}),Quad({x1,0,z1},{x0,0,z1},{x0,2,z1},{x1,2,z1}),
                              Quad({x0,0,z1},{x0,0,z0},{x0,2,z0},{x0,2,z1}),Quad({x1,0,z0},{x1,0,z1},{x1,2,z1},{x1,2,z0})})to.insert(to.end(),side.begin(),side.end());};
    const std::array<float,3> jumped{-5.F,kPlayerCapsuleHalfHeightMeters,0};std::array<float,3> spot{};
    Check(WedgeReturnSpot(t,t.size(),jumped,&spot)&&spot==jumped,"a free spot is kept as it is");
    auto lifted=t;box(lifted,-5.1F,-3.F,-3,3);
    Check(!WedgeReturnStandable(lifted,jumped)&&WedgeReturnSpot(lifted,t.size(),jumped,&spot)&&WedgeReturnStandable(lifted,spot)&&spot[0]<-5.3F,
        "a lift on the spot moves the return beside it");
    auto walled=t;const auto wall=Quad({-5.2F,0,-9},{-5.2F,0,9},{-5.2F,3,9},{-5.2F,3,-9});walled.insert(walled.end(),wall.begin(),wall.end());
    const std::size_t level=walled.size();box(walled,-5.1F,-3.F,-3,3);
    Check(!WedgeReturnSpot(walled,level,jumped,&spot),"never to the far side of a wall");
}
// ME_CrushWhenEncroach movers: a wall coming from the side pushes, a closing gap or a lid crushes.
void TestEncroach(){
    const auto wall=[](float x){return Quad({x,0,-5},{x,0,5},{x,4,5},{x,4,-5});};
    const std::array<float,3> body{0,kPlayerCapsuleHalfHeightMeters,0};std::array<float,3> push{};
    std::vector<CollisionTriangle> own,all;const auto set=[&](auto mover,std::optional<float> behind){
        own.assign(mover.begin(),mover.end());all=own;if(behind){const auto b=wall(*behind);all.insert(all.end(),b.begin(),b.end());}};
    set(wall(-.5F),{});Check(EncroachBody(own,all,body,&push)==Encroach::clear,"a wall beside Harry is clear");
    set(wall(-.27F),{});Check(EncroachBody(own,all,body,&push)==Encroach::clear,"a grazing wall is clear");
    set(wall(-.15F),{});Check(EncroachBody(own,all,body,&push)==Encroach::pushed&&push[0]>.1F&&push[0]<.25F&&push[1]==0,"a wall pushes Harry aside");
    Check(!OverlapsCollisionWall(all,AddVector(body,push)),"the pushed body is free");
    set(wall(-.15F),.35F);Check(EncroachBody(own,all,body,&push)==Encroach::crushed&&push[0]==0,"no room behind: crushed");
    set(Quad({-5,1.5F,5},{-5,1.5F,-5},{5,1.5F,-5},{5,1.5F,5}),{});Check(EncroachBody(own,all,body,&push)==Encroach::crushed,"a falling lid crushes");
    wand::Hp1ActorVisualCensus census;for(int type:{0,1,2,3}){auto a=Actor(10+type,"Engine.Mover",0,0,0);Bytes(a,"MoverEncroachType",{std::uint8_t(type)});census.actors.push_back(a);}
    census.actors.push_back(Actor(20,"Engine.Mover",0,0,0));
    Check(CrushMovers(census)==std::vector<std::int32_t>{12},"only ME_CrushWhenEncroach");
}
// Owned data -------------------------------------------------------------------------------
struct OwnedMap {hpvr_hp1_player_start_report start{};float yaw=0;std::filesystem::path path;wand::Hp1ActorVisualCensus census;};
OwnedMap Open(const std::filesystem::path& root,unsigned id){
    OwnedMap m;m.path=root/FindQuestMap(id)->package_path;
    Check(hpvr_hp1_load_player_start_utf8(m.path.string().c_str(),kUu,0,&m.start)==0,"player start "+std::to_string(id));
    m.yaw=m.start.rotation_units[1]*kTau/65536;m.census=wand::inspect_hp1_actor_visuals(m.path);
    Check(m.census.status==wand::Hp1ProfileStatus::ok,"census "+std::to_string(id));return m;
}
std::array<float,3> Scene(const OwnedMap& m,float x,float y,float z){
    wand::Hp1ActorVisual a;a.location_unreal={x,y,z};return ActorLocalPosition(a,m.start,m.yaw);
}
void OwnedVolumes(const std::filesystem::path& root){
    // Volumes that stop a player per map: census minus bBlockPlayers False (Lev4_Sneak2 BlockAll38-41).
    constexpr std::array<std::array<unsigned,3>,13> expected{{{0,15,0},{1,55,0},{2,26,0},{3,3,0},{4,8,0},{5,51,0},{11,174,0},{14,8,0},{16,1,0},{17,7,0},{22,15,1},{23,47,5},{28,1,0}}};
    for(const auto& [id,count,carried]:expected){
        const auto m=Open(root,id);const auto v=LoadBlockVolumes(m.census,m.start,m.yaw,!UsesPreDungeonBlockAll(id));
        Check(v&&v->size()==count,"volumes of map "+std::to_string(id)+": "+std::to_string(v?v->size():0));
        Check(std::ranges::count_if(*v,[](const auto& b){return b.carrier!=0;})==std::ptrdiff_t(carried),"carried volumes of map "+std::to_string(id));
        const std::array<float,3> spawn{0,0,0};
        Check(block_volumes::Entered(*v,kHarryBlockBody,{0,1000,0},spawn)<0,"the player start is clear on map "+std::to_string(id));
    }
    // Lev_Tut2: the flight area is closed on all sides and above.
    const auto m2=Open(root,2);const auto ring=*LoadBlockVolumes(m2.census,m2.start,m2.yaw);
    for(const auto& a:m2.census.actors)if(AsciiFold(a.qualified_class_name).find("hoop")!=std::string::npos||AsciiFold(a.qualified_class_name).ends_with("bean")){
        const auto p=ActorLocalPosition(a,m2.start,m2.yaw);
        for(const auto& b:ring)Check(block_volumes::Depth(b,kHarryBlockBody,p)==0,"broom route object inside a volume: "+a.object_name);
    }
    for(const auto& d:std::array<std::array<float,3>,5>{{{.04F,0,0},{-.04F,0,0},{0,0,.04F},{0,0,-.04F},{0,.04F,0}}}){
        const auto lid=std::ranges::find_if(ring,[](const auto& b){return b.half[0]>60;});Check(lid!=ring.end(),"BlockAll0 is the lid");
        auto p=lid->center;p[1]-=d[1]>0?4.F:3.F;unsigned n=0;
        while(n<4000&&!block_volumes::Blocks(ring,kHarryBlockBody,p,AddVector(p,d))){p=AddVector(p,d);++n;}
        Check(n<4000,"the broom cannot leave the pitch");
    }
    // Lev2_HogFront: walk Harry at every closed gate.
    const auto m5=Open(root,5);const auto gates=*LoadBlockVolumes(m5.census,m5.start,m5.yaw);
    unsigned walked=0;
    for(const char* name:{"BlockAll143","BlockAll38","BlockAll41","BlockAll42","BlockAll37","BlockAll3","BlockAll4"}){
        const auto a=std::ranges::find(m5.census.actors,std::string(name),&wand::Hp1ActorVisual::object_name);
        const auto g=a==m5.census.actors.end()?gates.end():std::ranges::find(gates,a->actor_reference,&block_volumes::Volume::actor);
        Check(g!=gates.end(),std::string(name)+" is a volume");
        const unsigned thin=g->half[0]<g->half[1]?0:1;auto n=g->axes[thin];n[1]=0;
        for(float side:{1.F,-1.F}){
            auto from=AddVector(g->center,ScaleVector(n,side*(g->half[thin]+kPlayerCapsuleRadiusMeters+.05F)));
            const auto to=Walk({*g},from,ScaleVector(n,-side*.05F),200);
            Check(DotVector(SubtractVector(to,g->center),ScaleVector(n,side))>g->half[thin],std::string(name)+" stops Harry");++walked;
        }
    }
    // The 64 uu garden wall beside the closed east gate (BlockAll143) is not mountable in retail.
    {
        wand::Hp1PackageReadScope read_cache;auto scene=wand::build_hp1_textured_bsp_scene(root,m5.path,kMetersPerUnrealUnit,kMaximumTriangles);
        std::vector<GpuVertex> v;for(const auto& s:scene.vertices){const auto p=RotateYaw({s.position_m.x-m5.start.position_m[0],s.position_m.y-m5.start.position_m[1],s.position_m.z-m5.start.position_m[2]},m5.yaw);
            v.push_back({{p[0],p[1],p[2]},{0,0},{0,0},0,s.polygon_flags,0,0});}
        const auto world=BuildCollisionTriangles(v,static_cast<std::uint32_t>(v.size()));auto walls=BindMountWalls(v,v.size(),{},5);
        Check(!walls.world.empty(),"Lev2_HogFront has mountable walls");unsigned old=0;
        for(int h=0;h<16;++h){const float a=h*kTau/16;const std::array<float,3> request{std::sin(a)*.05F,0,-std::cos(a)*.05F};
            // A spot from which Harry could get round the gate
            std::array<float,3> p{19.43F,-.94F,-8.31F};float floor;if(FindPropGroundBelow(world,p,&floor))p[1]=floor+kPlayerCapsuleHalfHeightMeters;
            for(unsigned i=0;i<40;++i){LocomotionMove m;Check(ResolveCollisionMovement(world,p,request,&m),"gate walk resolves");p=AddVector(p,m.displacement);}
            ClimbMotion climb;old+=BeginClimb(world,p,request,&climb);
            Check(!BeginClimb(world,p,request,&climb,.34F,&NearMountWalls(walls,{},p)),"the wall beside the east gate is not climbed");}
        Check(old>0,"the spot is next to a ledge the old rule climbed");
    }
    std::cout<<"OWNED_BLOCK_VOLUMES=PASS maps="<<expected.size()<<" gates_walked="<<walked<<'\n';
}
// Lock-on trace and spell flight: BlockAll ends both, BlockPlayer neither, a start inside does not count.
void TestSpellRay(){
    using namespace block_volumes;
    Volume box;box.actor=1;box.box=box.block_all=true;box.center={0,1,-5};box.half={2,.5F,1};box.axes={{{1,0,0},{0,0,1},{0,1,0}}};
    std::vector<Volume> v{box};
    Check(std::abs(RayDistance(v,{0,1,0},{0,0,-1},24)-4.5F)<1e-4F,"a spell stops at the face of a BlockAll box");
    Check(RayDistance(v,{0,1,0},{0,0,-1},3)==3,"a nearer wall wins");
    Check(RayDistance(v,{0,2.5F,0},{0,0,-1},24)==24&&RayDistance(v,{2.5F,1,0},{0,0,-1},24)==24,"over and beside the box is free");
    Check(RayDistance(v,{0,1,0},{0,0,1},24)==24&&RayDistance(v,{0,1,-5},{0,0,-1},24)==24,"behind the wand and from inside are free");
    v[0].block_all=false;Check(RayDistance(v,{0,1,0},{0,0,-1},24)==24,"BlockPlayer lets projectiles cross");
    Volume pole;pole.actor=2;pole.block_all=true;pole.center={0,1,-5};pole.half={1,1,1};pole.axes=box.axes;v={pole};
    Check(std::abs(RayDistance(v,{0,1,0},{0,0,-1},24)-4)<1e-4F,"a spell stops at a BlockAll cylinder");
    Check(RayDistance(v,{1.2F,1,0},{0,0,-1},24)==24,"beside the cylinder is free");
    Check(std::abs(RayDistance(v,{0,6,-5},{0,-1,0},24)-4)<1e-4F,"and at its cap");
}
void TestPickupReach(){
    wand::Hp1ActorVisualCensus census;census.actors.resize(2);
    census.actors[0].actor_reference=7;census.actors[0].collision_radius=125;census.actors[0].collision_radius_serialized=true;
    census.actors[1].actor_reference=8;
    std::vector<BeanDraw> pickups(3);pickups[0].actor_reference=7;pickups[0].kind=3;pickups[1].actor_reference=8;pickups[1].kind=3;pickups[2].actor_reference=7;
    BindPickupReach(census,pickups);
    Check(std::abs(pickups[0].reach-2.8F)<1e-4F&&std::abs(pickups[0].reach_height-1.28F)<1e-4F,"Star1's 125 uu cylinder plus Harry's");
    Check(pickups[1].reach==.85F&&pickups[2].reach==.85F,"other pickups keep the common distance");
    Check(CanCollectBean({},{2.7F,0,0},{0,0,0},pickups[0].reach,pickups[0].reach_height)&&!CanCollectBean({},{2.7F,0,0},{0,0,0}),"the star is taken from 2.7 m");
}
void OwnedChests(const std::filesystem::path& root){
    struct Row {unsigned id,chests,beans,frogs,cards,lucky;};
    // Contents by HProps.bronzechest: iNumberOfBeans slots, instance entries over class defaults, bRandomBeans beans.
    constexpr std::array<Row,17> rows{{{3,11,49,0,1,10},{4,5,0,0,0,3},{5,11,0,6,0,5},{6,6,0,0,0,6},{7,7,0,0,1,6},{8,1,6,0,0,1},{11,10,0,0,2,8},{12,13,0,0,0,13},{14,8,0,0,0,4},
        {15,9,0,0,0,9},{16,3,11,0,1,2},{17,3,17,0,0,3},{18,5,0,0,0,5},{22,2,4,0,1,1},{23,1,4,0,0,1},{24,1,0,2,1,0},{28,1,0,2,0,0}}};
    // lucky: chests whose first bean SetupRandomBeans may replace by a frog (bRandomBeans). quest_random_frogs.h rolls
    // them at run time: the cook only has to hold a frog to lend its mesh and one bean in slot 0 for each.
    unsigned total=0;
    for(const auto& row:rows){
        wand::Hp1PackageReadScope read_cache;
        const auto m=Open(root,row.id);const auto name=std::to_string(row.id);
        std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;
        std::vector<CollisionTriangle> collision;std::vector<ChallengeProp> props;std::vector<FlameEmitter> flames;std::vector<GlowEmitter> glows;
        Check(LoadChallengeProps(root,m.path,m.start,m.yaw,{},vertices,pixels,layers,collision,props,flames,glows,UsesGenericCast(row.id)),"props load "+name);
        std::vector<BeanDraw> beans;Check(LoadOwnedBeans(root,m.path,m.start,m.yaw,vertices,pixels,layers,beans),"rewards load "+name);
        const auto model=std::ranges::find(beans,1U,&BeanDraw::kind);const auto frog_model=model==beans.end()?0U:model->first;
        unsigned chests=0,cards=0,frogs=0,jelly=0,lucky=0,sealed=0;std::uint32_t frog_range=0;
        for(const auto& prop:props)if(chest::IsChest(prop.name)){
            ++chests;Check(prop.animation_frames>1&&prop.settled_frames>0,"chest opens on map "+name);
            sealed+=!prop.spell_target;  // RetailSealedProp: in solid BSP, retail cannot target it
            const auto a=std::ranges::find(m.census.actors,prop.reference,&wand::Hp1ActorVisual::actor_reference);
            const float angle=a->rotation_units[1]*kTau/65536;const auto front=SceneDirection({std::cos(angle),std::sin(angle),0},m.yaw);
            const auto origin=ActorLocalPosition(*a,m.start,m.yaw);unsigned rewards=0;
            for(const auto& b:beans)if(b.source_actor==prop.reference){
                ++rewards;cards+=b.kind==4;frogs+=b.kind==1;jelly+=b.kind==0;
                Check(DotVector(SubtractVector(b.position,origin),front)>0,"rewards fall in front of the chest on map "+name);
                if(b.kind==1){Check(!frog_range||frog_range==b.first,"frogs share one range");frog_range=b.first;}
            }
            Check(rewards>0,"chest has contents on map "+name);
        }
        auto rolled=beans;for(const auto ref:RandomBeanContainers(m.census)){
            const auto prop=std::ranges::find(props,ref,&ChallengeProp::reference);if(prop==props.end()||!chest::IsChest(prop->name))continue;
            ++lucky;Check(AddRandomFrog(rolled,ref)&&rolled.back().first==frog_model,"a random chest can give a frog on map "+name);}
        Check(chests==row.chests,"chests on map "+name+": "+std::to_string(chests));
        // Lev2_Inc_B bronzechest1 #1316 and bronzechest0 #2785 lie in solid BSP (PointRegion leaf -1).
        Check(sealed==(row.id==7?2U:0U),"chests sealed in solid space on map "+name+": "+std::to_string(sealed));
        if(row.id==7)for(const auto& prop:props)if(prop.reference==1316||prop.reference==2785)Check(!prop.spell_target,"Inc_B sealed chest");
        Check(frogs==row.frogs,"chest frogs on map "+name+": "+std::to_string(frogs));
        Check(lucky==row.lucky,"random chests on map "+name+": "+std::to_string(lucky));
        if(row.beans)Check(jelly==row.beans,"chest beans on map "+name+": "+std::to_string(jelly));
        if(row.cards)Check(cards==row.cards,"chest cards on map "+name+": "+std::to_string(cards));
        std::cout<<"OWNED_CHESTS map="<<name<<" chests="<<chests<<" beans="<<jelly<<" frogs="<<frogs<<" cards="<<cards<<" layers="<<layers<<'\n';
        total+=chests;
    }
    std::cout<<"OWNED_CHESTS=PASS chests="<<total<<'\n';
}
// Lev3_Troll: every gap the troll jumps has an authored pain zone under it, and the route has none.
void OwnedTrollPits(const std::filesystem::path& root){
    const auto m=Open(root,20);troll::TrollMapLayout layout;std::string error;
    Check(troll::LoadTrollMapLayout(m.census,layout,&error),"troll layout "+error);
    zones::Query query;Check(query.Load(wand::load_hp1_bsp_topology(m.path),m.census)&&query.pain_count()==7,"7 pain zones");
    const auto gaps=troll::JumpGaps(layout.course.chain);unsigned pits=0;
    for(const auto& gap:gaps){
        const float x=(gap.start_x+gap.end_x)*.5F;float top=0;bool found=false;
        for(float z=gap.takeoff_z;z>gap.takeoff_z-1200&&!found;z-=8)if(query.PainAt({x,gap.lateral_y,z}).damage_per_second==200){found=true;top=z;}
        std::cout<<"TROLL_GAP x="<<gap.start_x<<".."<<gap.end_x<<" takeoff_z="<<gap.takeoff_z<<" pain_top="<<(found?top:0)<<" found="<<found<<'\n';pits+=found;
    }
    for(const auto& [id,count]:{std::pair{6U,1U},{12U,7U},{17U,1U},{20U,1U},{22U,8U},{29U,1U}})
        Check(CrushMovers(Open(root,id).census).size()==count,"crush movers of map "+std::to_string(id));
    for(const auto& point:layout.course.chain)Check(!query.PainAt({point.location[0],point.location[1],point.location[2]}).pain,"no pain on the route");
    Check(!gaps.empty()&&pits==gaps.size(),"a pain zone under every gap");
}
// Lev5_Chess start hall: the walkway to CutMark2 climbs by treads, no jump needed.
void OwnedWalkway(const std::filesystem::path& root){
    wand::Hp1PackageReadScope read_cache;const auto m=Open(root,27);
    auto scene=wand::build_hp1_textured_bsp_scene(root,m.path,kMetersPerUnrealUnit,kMaximumTriangles);
    std::vector<GpuVertex> v;
    for(const auto& s:scene.vertices){const auto p=RotateYaw({s.position_m.x-m.start.position_m[0],s.position_m.y-m.start.position_m[1],s.position_m.z-m.start.position_m[2]},m.yaw);
        v.push_back({{p[0],p[1],p[2]},{0,0},{0,0},0,s.polygon_flags,0,0});}
    const auto world=BuildCollisionTriangles(v,static_cast<std::uint32_t>(v.size()));Check(!world.empty(),"Lev5_Chess collision");
    std::array<float,3> p{1.81F,-.40F,-10.5F};
    for(unsigned i=0;i<600;++i){LocomotionMove move;Check(ResolveCollisionMovement(world,p,{.04F,0,0},&move),"walkway resolves");p=AddVector(p,move.displacement);}
    std::cout<<"OWNED_WALKWAY x="<<p[0]<<" y="<<p[1]<<" z="<<p[2]<<'\n';
    Check(p[0]>18&&Near(p[1],2.F,.05F),"the Lev5_Chess walkway is climbed to its corner without a jump: x "+std::to_string(p[0])+" y "+std::to_string(p[1]));
}
// Lev2_Fire2 stump climb: Harry wedged between stump B and the shelf wall at (-16.18,-58.07) stands there, and a jump takes
// him out.
void OwnedStumpWedge(const std::filesystem::path& root){
    wand::Hp1PackageReadScope read_cache;const auto m=Open(root,11);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,11,m.start,m.yaw,world,g),"Lev2_Fire2 geometry");
    // The slot between stump B, the log beside it and the shelf wall is 0.32 m wide: Harry (0.6 m) cannot reach its floor.
    std::array<float,3> p{-16.18F,1.6F,-58.07F};JumpMotion jump{true,0,0,{0,0,0}};
    for(unsigned i=0;i<72*8&&jump.active;++i){LocomotionMove move;(void)StepJump(g.collision,jump,p,{0,0,0},1/72.F,&move);p=AddVector(p,move.displacement);}
    std::cout<<"OWNED_STUMP_WEDGE at "<<p[0]<<','<<p[1]<<','<<p[2]<<" wedged="<<Wedged(jump)<<" elapsed="<<jump.elapsed<<'\n';
    Check(jump.active&&Wedged(jump)&&jump.elapsed<.05F,"the stump wedge holds Harry without time in the air (no FALL_WATCHDOG)");
    Check(jump.wedged_for>kJumpWedgeReturnSeconds,"held this long, the runtime puts him back where the jump started (WEDGE_RETURN)");
    // Every heading: walking out or jumping out. A jump towards the log or the stump lip lands Harry on it.
    unsigned walked=0,jumped=0;
    for(int h=0;h<16;++h){const float a=h*kTau/16;const std::array<float,3> r{std::sin(a)*.03F,0,std::cos(a)*.03F};
        auto q=p;auto j=jump;
        for(unsigned i=0;i<72*3&&j.active;++i){LocomotionMove move;(void)StepJump(g.collision,j,q,r,1/72.F,&move);q=AddVector(q,move.displacement);}
        walked+=std::hypot(q[0]-p[0],q[2]-p[2])>.1F;
        q=p;j=jump;Check(StartJump(g.collision,q,j)&&j.velocity>0,"a wedged Harry may jump");
        for(unsigned i=0;i<72*3&&j.active;++i){LocomotionMove move;(void)StepJump(g.collision,j,q,r,1/72.F,&move);q=AddVector(q,move.displacement);}
        const bool out=!j.active&&q[1]>p[1]+.4F;jumped+=out;
        std::cout<<"OWNED_STUMP_WEDGE_JUMP heading="<<h<<" landed="<<!j.active<<" out="<<out<<" end="<<q[0]<<','<<q[1]<<','<<q[2]<<'\n';
    }
    // After an airborne ledge grab onto stump A a walk left Harry at centre (-14.41,1.24,-52.28), feet 0.11 m above
    // the floor; the jump refused him and he could not leave.
    // There the 45 degree face lies under his footprint up to 0.56 m: a UE1 cylinder stands on that
    // rim and jumps on the first press, and so does he (no HOVER_DROP).
    {std::array<float,3> q{-14.41F,1.24F,-52.28F};JumpMotion j{};
     {float f=0,c=-1e9F;const bool ok=FindCollisionGroundHeight(g.collision,q[0],q[2],q[1]-kPlayerCapsuleHalfHeightMeters,&f,kStageGroundSearchUpMeters,&c);
      std::cout<<"OWNED_STUMP_LIP_STANCE ground="<<ok<<" feet="<<q[1]-kPlayerCapsuleHalfHeightMeters<<" axis_floor="<<f<<" footprint_support="<<CylinderFootprintSupport(g.collision,q)<<" wall="<<OverlapsCollisionWall(g.collision,q)<<'\n';
      Check(ok&&q[1]-kPlayerCapsuleHalfHeightMeters-f>.08F&&CylinderFootprintSupport(g.collision,q),"the lip stance: axis floor too low, rim on the face");}
     Check(StartJump(g.collision,q,j)&&j.active&&j.velocity>4.8F,"a jump from the stump A lip starts on the first press");  // retail JumpZ
     float peak=q[1];unsigned frames=0;
     for(;frames<72*3&&j.active;++frames){LocomotionMove move;(void)StepJump(g.collision,j,q,{0,0,0},1/72.F,&move);q=AddVector(q,move.displacement);peak=std::max(peak,q[1]);}
     Check(!j.active&&peak>1.24F+.8F,"and rises off the lip and lands");
     std::cout<<"OWNED_STUMP_LIP first_press_peak_m="<<peak-1.24F<<" frames="<<frames<<'\n';}
    // Walking (no jump) off stump B into the slot: the fall starts at the stump edge. WEDGE_RETURN takes
    // him back to that edge, where he can stand, not to the map 11 entrance checkpoint 60 m back.
    {std::array<float,3> q{-14.90F,0,-57.94F};float top=0;
     bool found=false;for(float foot=4.F;foot>-2.F&&!found;foot-=.4F)found=FindCollisionGroundHeight(g.collision,q[0],q[2],foot,&top,0.F);
     Check(found,"stump B top");q[1]=top+kPlayerCapsuleHalfHeightMeters;
     const auto start=q;JumpMotion j{};bool fell=false;
     for(unsigned i=0;i<72*4&&!j.active;++i){const std::array<float,3> r{-.03F,0,0};const auto next=AddVector(q,r);float ground=0;
         if(!FindCollisionGroundHeight(g.collision,next[0],next[2],q[1]-kPlayerCapsuleHalfHeightMeters,&ground)&&ClearCapsuleSegment(g.collision,q,next)){
             j=WalkOffFall(q);q=next;fell=true;break;}
         LocomotionMove move;Check(ResolveCollisionMovement(g.collision,q,r,&move),"stump B walk resolves");q=AddVector(q,move.displacement);}
     Check(fell,"walking west off stump B starts a fall");const auto edge=j.safe_origin;
     for(unsigned i=0;i<72*8&&j.active;++i){LocomotionMove move;(void)StepJump(g.collision,j,q,{0,0,0},1/72.F,&move);q=AddVector(q,move.displacement);}
     std::cout<<"OWNED_STUMP_WALKOFF top="<<top<<" edge="<<edge[0]<<','<<edge[1]<<','<<edge[2]<<" at="<<q[0]<<','<<q[1]<<','<<q[2]<<" wedged="<<Wedged(j)<<" wedged_for="<<j.wedged_for<<'\n';
     Check(std::hypot(edge[0]-start[0],edge[2]-start[2])<2.F&&std::abs(edge[1]-start[1])<.3F,"the walk-off fall keeps the stump B edge as its start");
     Check(WedgeReturnStandable(g.collision,edge),"WEDGE_RETURN may put Harry back on that edge");
     if(Wedged(j))Check(j.wedged_for>kJumpWedgeReturnSeconds,"held there, WEDGE_RETURN fires");}
    std::cout<<"OWNED_STUMP_WEDGE headings_walked="<<walked<<" headings_jumped_out="<<jumped<<'\n';
    Check(walked>=3,"input moves a wedged Harry along the slot (it did not move at all before)");
    Check(jumped>=3,"and a jump lands him on the ledge beside the slot");
}
// Bench helper: `<exe> <root> probe <map> <x> <y> <z>` drops a capsule and lists what is around it.
// the retail jump on a flat floor: apex 245^2/(2*512) uu = 1.17 m, air time 2*245/512 = 0.957 s, 3.83 m at walk speed.
void TestRetailJump(){
    const auto t=Quad({-50,0,50},{50,0,50},{50,0,-50},{-50,0,-50});
    std::array<float,3> p{0,kPlayerCapsuleHalfHeightMeters,0};const auto from=p;JumpMotion j{};
    Check(StartJump(t,p,j)&&Near(j.velocity,4.9F,.001F),"retail JumpZ 245 uu/s");
    float peak=0;unsigned frames=0;
    for(;frames<72*3&&j.active;++frames){LocomotionMove m;(void)StepJump(t,j,p,{4.F/72,0,0},1/72.F,&m);p=AddVector(p,m.displacement);peak=std::max(peak,p[1]-from[1]);}
    const float air=frames/72.F,range=p[0]-from[0];
    std::cout<<"RETAIL_JUMP apex_m="<<peak<<" air_s="<<air<<" range_m="<<range<<'\n';
    Check(!j.active&&Near(peak,1.172F,.03F)&&Near(air,.957F,.03F)&&Near(range,3.83F,.1F),"retail jump apex, air time and walking range");
    // UE1 physFalling keeps the take-off velocity: letting go of the stick 0.3 s into the jump keeps the range;
    // pushing back only slows it by AccelRate*AirControl (256 uu/s^2), it does not stop Harry dead.
    for(const float back:{0.F,-4.F}){
        p=from;j={};Check(StartJump(t,p,j),"jump again");frames=0;
        for(;frames<72*3&&j.active;++frames){LocomotionMove m;(void)StepJump(t,j,p,{frames<22?4.F/72:back/72,0,0},1/72.F,&m);p=AddVector(p,m.displacement);}
        std::cout<<"RETAIL_JUMP_MOMENTUM back="<<back<<" range_m="<<p[0]-from[0]<<'\n';
        Check(!j.active&&(back==0?Near(p[0]-from[0],3.83F,.1F):(p[0]-from[0]>2.6F&&p[0]-from[0]<3.6F)),"the air keeps the take-off speed");
    }
    // A weaker push along the flight does not brake, a stronger one does not go past the take-off speed
    for(const float along:{2.F,8.F}){
        p=from;j={};Check(StartJump(t,p,j),"jump along");frames=0;
        for(;frames<72*3&&j.active;++frames){LocomotionMove m;(void)StepJump(t,j,p,{frames<22?4.F/72:along/72,0,0},1/72.F,&m);p=AddVector(p,m.displacement);}
        std::cout<<"RETAIL_JUMP_ALONG push="<<along<<" range_m="<<p[0]-from[0]<<'\n';
        Check(!j.active&&Near(p[0]-from[0],3.83F,.1F),"input along the flight keeps the take-off speed");
    }
}
void Probe(const std::filesystem::path& root,char** arg){
    wand::Hp1PackageReadScope read_cache;const unsigned id=std::stoul(arg[0]);const auto m=Open(root,id);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,id,m.start,m.yaw,world,g),"geometry");
    std::array<float,3> p{std::stof(arg[1]),std::stof(arg[2]),std::stof(arg[3])};JumpMotion jump{true,0,0,p};LocomotionMove move;
    for(unsigned i=0;i<200&&jump.active;++i){(void)StepJump(g.collision,jump,p,{0,0,0},1/72.F,&move);p=AddVector(p,move.displacement);}
    std::cout<<"PROBE landed="<<!jump.active<<" elapsed="<<jump.elapsed<<" at "<<p[0]<<','<<p[1]<<','<<p[2]<<" foot "<<p[1]-kPlayerCapsuleHalfHeightMeters<<'\n';
    const float r=.35F;for(const auto& t:g.collision)if(t.maximum[0]>p[0]-r&&t.minimum[0]<p[0]+r&&t.maximum[2]>p[2]-r&&t.minimum[2]<p[2]+r&&t.maximum[1]>p[1]-1.1F&&t.minimum[1]<p[1]+.9F)
        std::cout<<"  n="<<t.normal[0]<<','<<t.normal[1]<<','<<t.normal[2]<<" x "<<t.minimum[0]<<".."<<t.maximum[0]<<" y "<<t.minimum[1]<<".."<<t.maximum[1]<<" z "<<t.minimum[2]<<".."<<t.maximum[2]<<'\n';
}
// Lev5_Final P2 -> P1: a walking-speed jump from P2's rim clears the 4.25 m gap with the retail jump (ZoneGravity 512,
// JumpZ 245, GroundSpeed 200). Returns the landing foot height.
float FinalGapJump(const std::vector<CollisionTriangle>& world,std::array<float,3> p,const std::array<float,3>& d,float before_rim){
    for(unsigned i=0;i<72*4;++i){LocomotionMove m;Check(ResolveCollisionMovement(world,p,ScaleVector(d,4.F/72),&m),"P2 walk resolves");
        if(std::hypot(m.displacement[0],m.displacement[2])<.001F)break;p=AddVector(p,m.displacement);}
    p=AddVector(p,ScaleVector(d,-before_rim));float floor=0;Check(FindCollisionGroundHeight(world,p[0],p[2],p[1]-kPlayerCapsuleHalfHeightMeters,&floor),"take-off floor");
    p[1]=floor+kPlayerCapsuleHalfHeightMeters;JumpMotion j{};Check(StartJump(world,p,j)&&j.velocity>4.5F,"P2 jump starts");
    for(unsigned i=0;i<72*4&&j.active;++i){LocomotionMove m;(void)StepJump(world,j,p,ScaleVector(d,4.F/72),1/72.F,&m);p=AddVector(p,m.displacement);}
    return j.active?-1e9F:p[1]-kPlayerCapsuleHalfHeightMeters;
}
void OwnedFinalJump(const std::filesystem::path& root){
    wand::Hp1PackageReadScope read_cache;const auto m=Open(root,28);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,28,m.start,m.yaw,world,g),"Lev5_Final geometry");
    std::array<float,3> d{-70.72F+65.71F,0,3.98F-9.9F};const float n=std::hypot(d[0],d[2]);d[0]/=n;d[2]/=n;
    std::array<float,3> p{-65.71F,0,9.9F};float floor=0;bool found=false;
    for(float foot=2.F;foot>-4.F&&!found;foot-=.4F)found=FindCollisionGroundHeight(g.collision,p[0],p[2],foot,&floor,0.F);
    Check(found&&Near(floor,-1.70F,.1F),"P2 floor");
    p[1]=floor+kPlayerCapsuleHalfHeightMeters;unsigned landed=0;
    for(float before:{0.F,.1F,.2F,.3F}){const float foot=FinalGapJump(g.collision,p,d,before);landed+=std::abs(foot-floor)<.2F;
        std::cout<<"OWNED_FINAL_GAP_JUMP before_rim_m="<<before<<" p2_floor="<<floor<<" landing_foot="<<foot<<'\n';}
    Check(landed>=3,"a walking-speed jump from P2's rim lands on P1 (retail jump)");
}
// The runtime adds every mover brush at its pose (RebuildChallengeCollision); `opened` takes its last key.
void AddMoverCollision(PreparedGeometry& g,std::int32_t opened,float x,float z,bool print){
    for(const auto& door:g.doors){
        std::vector<GpuVertex> mesh(g.vertices.begin()+door.first_vertex,g.vertices.begin()+door.first_vertex+door.vertex_count);
        const bool open=opened==door.actor_reference&&door.motion.count>1;
        auto transform=movers::BuildTransform(door.placement,open?door.motion.keys[door.motion.count-1]:door.motion.pose);
        for(auto t:BuildCollisionTriangles(mesh,door.vertex_count)){
            for(auto& q:t.vertices)q=movers::TransformPoint(transform,q);
            if(!NormalizeVector(CrossVector(SubtractVector(t.vertices[1],t.vertices[0]),SubtractVector(t.vertices[2],t.vertices[0])),&t.normal))continue;
            t.minimum=t.maximum=t.vertices[0];
            for(unsigned j=1;j<3;++j)for(unsigned a=0;a<3;++a){t.minimum[a]=std::min(t.minimum[a],t.vertices[j][a]);t.maximum[a]=std::max(t.maximum[a],t.vertices[j][a]);}
            if(print&&t.maximum[0]>x-8&&t.minimum[0]<x+8&&t.maximum[2]>z-8&&t.minimum[2]<z+8)
                std::cout<<"  mover "<<door.actor_reference<<" tag="<<door.tag<<" x "<<t.minimum[0]<<".."<<t.maximum[0]<<" y "<<t.minimum[1]<<".."<<t.maximum[1]<<" z "<<t.minimum[2]<<".."<<t.maximum[2]<<'\n';
            g.collision.push_back(t);
        }
    }
}
// Walks at 4 m/s, 72 Hz, toward (tx,tz) until there or stuck (0.5 s without 4 mm a frame). Returns the end.
std::array<float,3> WalkTo(const std::vector<CollisionTriangle>& world,std::array<float,3> p,float tx,float tz,unsigned* frames_out=nullptr,bool* stuck_out=nullptr){
    unsigned still=0,frames=0;
    for(;frames<72*20&&still<36;++frames){
        const float dx=tx-p[0],dz=tz-p[2],d=std::hypot(dx,dz);if(d<.05F)break;
        const float s=std::min(d,4.F/72);LocomotionMove move;
        Check(ResolveCollisionMovement(world,p,{dx/d*s,0,dz/d*s},&move),"walk resolves");
        const float moved=std::hypot(move.displacement[0],move.displacement[2]);still=moved<.004F?still+1:0;p=AddVector(p,move.displacement);
        if(std::getenv("WALKTRACE")&&move.blocked_substeps){WallContact w;const bool o=OverlapsCollisionWall(world,p,&w);
            std::cout<<"  trace "<<frames<<" p="<<p[0]<<','<<p[1]<<','<<p[2]<<" moved="<<moved<<" overlap="<<o<<" depth="<<w.depth<<'\n';}
    }
    if(frames_out)*frames_out=frames;if(stuck_out)*stuck_out=still>=36;return p;
}
// walkdiag <map> <x> <y> <z> <tx> <tz>: why one walk step from this pose is refused (TryCollisionPosition):
// the floor found under the candidate, the true contact height, and every face the capsule overlaps there.
void PrintOverlaps(const std::vector<CollisionTriangle>& world,const std::array<float,3>& c,const char* label){
    const float seg=kPlayerCapsuleHalfHeightMeters-kPlayerCapsuleRadiusMeters,rr=kPlayerCapsuleRadiusMeters-kGroundContactEpsilonMeters;
    for(const auto& t:world){
        const bool walkable=std::abs(t.normal[1])>=kWalkableNormalY;
        if((walkable&&t.maximum[1]<=c[1])||c[0]+kPlayerCapsuleRadiusMeters<t.minimum[0]||c[0]-kPlayerCapsuleRadiusMeters>t.maximum[0]||
           c[1]+kPlayerCapsuleHalfHeightMeters<t.minimum[1]||c[1]-kPlayerCapsuleHalfHeightMeters>t.maximum[1]||
           c[2]+kPlayerCapsuleRadiusMeters<t.minimum[2]||c[2]-kPlayerCapsuleRadiusMeters>t.maximum[2])continue;
        for(const float o:{-seg,0.F,seg}){const std::array<float,3> s{c[0],c[1]+o,c[2]};const auto q=ClosestPointOnTriangle(s,t);
            if(walkable&&q[1]<=c[1])continue;const auto d=SubtractVector(s,q);
            if(DotVector(d,d)<rr*rr)std::cout<<"   "<<label<<" sample="<<o<<" depth="<<rr-std::sqrt(DotVector(d,d))<<" n="<<t.normal[0]<<','<<t.normal[1]<<','<<t.normal[2]
                <<" closest="<<q[0]<<','<<q[1]<<','<<q[2]<<" v0="<<t.vertices[0][0]<<','<<t.vertices[0][1]<<','<<t.vertices[0][2]
                <<" v1="<<t.vertices[1][0]<<','<<t.vertices[1][1]<<','<<t.vertices[1][2]<<" v2="<<t.vertices[2][0]<<','<<t.vertices[2][1]<<','<<t.vertices[2][2]<<'\n';}
    }
}
void WalkDiag(const std::filesystem::path& root,char** arg){
    wand::Hp1PackageReadScope read_cache;const unsigned id=std::stoul(arg[0]);const auto m=Open(root,id);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,id,m.start,m.yaw,world,g),"geometry");
    const std::array<float,3> p{std::stof(arg[1]),std::stof(arg[2]),std::stof(arg[3])};const float tx=std::stof(arg[4]),tz=std::stof(arg[5]);
    const float dx=tx-p[0],dz=tz-p[2],d=std::hypot(dx,dz);const float s=4.F/72;
    std::cout<<"WALKDIAG from="<<p[0]<<','<<p[1]<<','<<p[2]<<" feet="<<p[1]-kPlayerCapsuleHalfHeightMeters<<'\n';
    PrintOverlaps(g.collision,p,"at_start");
    for(const auto& step:std::array<std::array<float,3>,3>{{{dx/d*s,0,dz/d*s},{dx/d*s,0,0},{0,0,dz/d*s}}}){
        auto c=AddVector(p,step);float floor=0,contact=-std::numeric_limits<float>::infinity();
        const bool ground=FindCollisionGroundHeight(g.collision,c[0],c[2],p[1]-kPlayerCapsuleHalfHeightMeters,&floor,kWalkStepUpMeters,&contact);
        c[1]=floor+kPlayerCapsuleHalfHeightMeters;std::array<float,3> out{};bool grounded=false;
        const bool ok=TryCollisionPosition(g.collision,p,step,&out,&grounded);
        std::cout<<" step="<<step[0]<<','<<step[2]<<" ok="<<ok<<" ground="<<ground<<" floor="<<floor<<" contact="<<contact<<'\n';
        if(ground){PrintOverlaps(g.collision,c,"candidate");auto r=c;r[1]+=contact-floor;if(contact>floor)PrintOverlaps(g.collision,r,"resting");}
    }
}
// walkbatch <map> <file>: one geometry load, then a walkprobe per line "x y z tx tz" of the file.
void WalkBatch(const std::filesystem::path& root,const char* map,const char* file){
    wand::Hp1PackageReadScope read_cache;const unsigned id=std::stoul(map);const auto m=Open(root,id);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,id,m.start,m.yaw,world,g),"geometry");
    std::ifstream in(file);float x,y,z,tx,tz;unsigned stuck_count=0,lines=0;
    while(in>>x>>y>>z>>tx>>tz){unsigned frames=0;bool stuck=false;const auto p=WalkTo(g.collision,{x,y,z},tx,tz,&frames,&stuck);
        ++lines;stuck_count+=stuck;
        std::cout<<"WALKBATCH from="<<x<<','<<y<<','<<z<<" to="<<tx<<','<<tz<<" end="<<p[0]<<','<<p[1]<<','<<p[2]<<" left="<<std::hypot(tx-p[0],tz-p[2])
                 <<" frames="<<frames<<" stuck="<<stuck<<'\n';}
    std::cout<<"WALKBATCH_SUMMARY lines="<<lines<<" stuck="<<stuck_count<<'\n';
}
// walkprobe <map> <x> <y> <z> <tx> <tz> [env WALKPROBE_MOVERS=1, WALKPROBE_OPEN=<mover ref>]
void WalkProbe(const std::filesystem::path& root,char** arg){
    wand::Hp1PackageReadScope read_cache;const unsigned id=std::stoul(arg[0]);const auto m=Open(root,id);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,id,m.start,m.yaw,world,g),"geometry");
    std::array<float,3> p{std::stof(arg[1]),std::stof(arg[2]),std::stof(arg[3])};const float tx=std::stof(arg[4]),tz=std::stof(arg[5]);
    if(std::getenv("WALKPROBE_MOVERS"))AddMoverCollision(g,std::getenv("WALKPROBE_OPEN")?std::atoi(std::getenv("WALKPROBE_OPEN")):0,tx,tz,true);
    unsigned frames=0;bool stuck=false;p=WalkTo(g.collision,p,tx,tz,&frames,&stuck);
    std::cout<<"WALKPROBE map="<<id<<" end="<<p[0]<<','<<p[1]<<','<<p[2]<<" left="<<std::hypot(tx-p[0],tz-p[2])<<" frames="<<frames<<" stuck="<<stuck<<'\n';
}
// climbprobe <map> <x> <y> <z> <tx> <tz>: the runtime walk with the walking mantle (blocked walk -> BeginClimb
// on the retail mountable walls, StepClimb), as SceneState's locomotion does it. Prints why a mantle is refused.
void ClimbProbe(const std::filesystem::path& root,char** arg){
    wand::Hp1PackageReadScope read_cache;const unsigned id=std::stoul(arg[0]);const auto m=Open(root,id);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,id,m.start,m.yaw,world,g),"geometry");
    const auto mount=MountableTriangles(g.vertices,0,g.map_vertices);
    std::array<float,3> p{std::stof(arg[1]),std::stof(arg[2]),std::stof(arg[3])};const float tx=std::stof(arg[4]),tz=std::stof(arg[5]);
    {WallContact w;const bool o=OverlapsCollisionWall(g.collision,p,&w);std::cout<<"CLIMBPROBE start overlap="<<o<<" depth="<<w.depth<<" mount_walls="<<mount.size()<<'\n';}
    ClimbMotion climb;unsigned still=0,frames=0,climbs=0;
    for(;frames<72*20&&still<36;++frames){
        const float dx=tx-p[0],dz=tz-p[2],d=std::hypot(dx,dz);if(d<.05F)break;
        const float s=std::min(d,4.F/72);const std::array<float,3> r{dx/d*s,0,dz/d*s};LocomotionMove move;
        if(climb.active){Check(StepClimb(g.collision,climb,p,.08F,&move),"climb step");p=AddVector(p,move.displacement);still=0;continue;}
        Check(ResolveCollisionMovement(g.collision,p,r,&move),"walk resolves");
        if(move.blocked_substeps&&std::hypot(move.displacement[0],move.displacement[2])<s*.25F){
            if(BeginClimb(g.collision,p,r,&climb,.34F,&mount,true)){++climbs;std::cout<<"  CLIMB_START frame="<<frames<<" at="<<p[0]<<','<<p[1]<<','<<p[2]<<" target="<<climb.target[0]<<','<<climb.target[1]<<','<<climb.target[2]<<'\n';continue;}
            if(still==0)std::cout<<"  CLIMB_REFUSED frame="<<frames<<" at="<<p[0]<<','<<p[1]<<','<<p[2]<<'\n';
        }
        const float moved=std::hypot(move.displacement[0],move.displacement[2]);still=moved<.004F?still+1:0;p=AddVector(p,move.displacement);
    }
    std::cout<<"CLIMBPROBE map="<<id<<" end="<<p[0]<<','<<p[1]<<','<<p[2]<<" left="<<std::hypot(tx-p[0],tz-p[2])<<" frames="<<frames<<" climbs="<<climbs<<" stuck="<<(still>=36)<<'\n';
}
// UE1 MoveActor slides along what it hits. A 1 m square pillar met at 20 degrees off its face normal, near
// its corner: the walk goes round it (it stopped dead with axis-only slides). Head-on into a face still stops.
void TestCornerSlide(){
    std::vector<CollisionTriangle> t;const auto add=[&](auto q){t.insert(t.end(),q.begin(),q.end());};
    add(Quad({-10,0,10},{10,0,10},{10,0,-10},{-10,0,-10}));
    // The pillar turned 30 degrees: its faces run at a slant to both axes, like most retail BSP
    const auto r=[](float x,float z)->std::array<float,3>{const float c=std::cos(.5236F),n=std::sin(.5236F);return {c*x-n*z,0,n*x+c*z};};
    const auto at=[&](float x,float z,float y){auto q=r(x,z);q[1]=y;return q;};
    const std::array<std::array<float,2>,4> c{{{-.5F,-.5F},{-.5F,.5F},{.5F,.5F},{.5F,-.5F}}};
    for(unsigned i=0;i<4;++i){const auto a=c[i],b=c[(i+1)%4];add(Quad(at(a[0],a[1],0),at(b[0],b[1],0),at(b[0],b[1],3),at(a[0],a[1],3)));}
    const auto corner=r(-.5F,.5F);  // the corner nearest the walk line
    bool stuck=true;const std::array<float,3> from{-3,kPlayerCapsuleHalfHeightMeters,corner[2]-.1F};
    auto end=WalkTo(t,from,4,corner[2]-.1F,nullptr,&stuck);
    std::cout<<"CORNER_SLIDE corner="<<corner[0]<<','<<corner[2]<<" end="<<end[0]<<','<<end[2]<<" stuck="<<stuck<<'\n';
    Check(!stuck&&end[0]>3.9F,"a walk that meets the pillar corner at a slant slides round it");
    end=WalkTo(t,{-3,kPlayerCapsuleHalfHeightMeters,0},4,0,nullptr,&stuck);
    std::cout<<"CORNER_SLIDE head_on_end="<<end[0]<<','<<end[2]<<" stuck="<<stuck<<'\n';
    const auto face=r(-.5F,0);  // the face the head-on line meets at 30 degrees: it slides along it, not through
    Check(stuck||std::hypot(end[0],end[2])>.5F+kPlayerCapsuleRadiusMeters-.02F,"a walk into the pillar never ends inside it");
    {LocomotionMove m;const std::array<float,3> n{-std::cos(.5236F),0,-std::sin(.5236F)};  // outward normal of that face
     const auto at=AddVector({0,kPlayerCapsuleHalfHeightMeters,0},ScaleVector(n,.5F+kPlayerCapsuleRadiusMeters+.001F));
     Check(ResolveCollisionMovement(t,at,ScaleVector(n,-4.F/72),&m),"head-on resolves");
     std::cout<<"CORNER_SLIDE straight_in moved="<<std::hypot(m.displacement[0],m.displacement[2])<<" face="<<face[0]<<','<<face[2]<<'\n';
     Check(std::hypot(m.displacement[0],m.displacement[2])<.002F,"a walk straight into a face stops dead (no slide)");}
}
// Lev2_Fire2 log ditch: the walk-off drift lands Harry against the 1.92 m north lip, 1.4 cm into it; walking on from there
// mantles out.
void OwnedDitchClimb(const std::filesystem::path& root){
    wand::Hp1PackageReadScope read_cache;const auto m=Open(root,11);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,11,m.start,m.yaw,world,g),"Lev2_Fire2 geometry");
    const auto mount=MountableTriangles(g.vertices,0,g.map_vertices);
    std::array<float,3> p{6.72F,-2.30F,-42.13F};ClimbMotion climb;bool climbed=false;
    {WallContact w;Check(OverlapsCollisionWall(g.collision,p,&w)&&w.depth<.02F,"the landing touches the lip");}
    for(unsigned i=0;i<72*4;++i){
        const float dx=6.75F-p[0],dz=-45.4F-p[2],d=std::hypot(dx,dz);if(d<.05F)break;
        const float s=std::min(d,4.F/72);const std::array<float,3> r{dx/d*s,0,dz/d*s};LocomotionMove mv;
        if(climb.active){Check(StepClimb(g.collision,climb,p,.08F,&mv),"mantle runs");p=AddVector(p,mv.displacement);continue;}
        Check(ResolveCollisionMovement(g.collision,p,r,&mv),"walk resolves");
        if(mv.blocked_substeps&&std::hypot(mv.displacement[0],mv.displacement[2])<s*.25F&&BeginClimb(g.collision,p,r,&climb,.34F,&mount,true)){climbed=true;continue;}
        p=AddVector(p,mv.displacement);
    }
    std::cout<<"OWNED_DITCH_CLIMB climbed="<<climbed<<" end="<<p[0]<<','<<p[1]<<','<<p[2]<<'\n';
    Check(climbed&&p[1]>-.5F&&p[2]<-44.5F,"Harry mantles out of the log ditch from wall contact");
}
// Lev_Tut3 gnome room exit. The stop at (18.31,28.84) is the inside corner of the pillar and the closed GnomeBookcase
// (Mover38, TriggerToggle): a wall in retail too. With the bookcase open the lines out of the room pass, also the one
// that meets the pillar's north-west corner at a slant.
void OwnedGnomeRoomExit(const std::filesystem::path& root){
    wand::Hp1PackageReadScope read_cache;const auto m=Open(root,3);
    for(const bool open:{false,true}){
        PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,3,m.start,m.yaw,world,g),"Lev_Tut3 geometry");
        AddMoverCollision(g,open?1909:0,0,0,false);
        bool stuck=false;const auto a=WalkTo(g.collision,{16.52F,-1.13F,29.29F},19.82F,28.52F,nullptr,&stuck);
        std::cout<<"OWNED_GNOME_EXIT bookcase="<<(open?"OPEN":"CLOSED")<<" exit_line_end="<<a[0]<<','<<a[2]<<" stuck="<<stuck;
        if(!open){std::cout<<'\n';Check(stuck&&Near(a[0],18.31F,.05F)&&Near(a[2],28.84F,.05F),"the closed bookcase and the pillar make an inside corner");continue;}
        Check(!stuck,"the open bookcase lets the exit line pass");
        const auto b=WalkTo(g.collision,{16.6F,-1.13F,28.9F},23.97F,27.63F,nullptr,&stuck);
        std::cout<<" corner_line_end="<<b[0]<<','<<b[2]<<" stuck="<<stuck<<'\n';
        Check(!stuck&&std::hypot(b[0]-23.97F,b[2]-27.63F)<.1F,"the line onto the pillar's north-west corner slides round it");
    }
}
// Bench helper: `<exe> <root> jumpprobe <map> <x> <y> <z> <speed_mps> [frame_s]`: a standing jump from the capsule
// centre (x,y,z) on 32 headings with the world and prop collision; lists where each one ends.
void JumpProbe(const std::filesystem::path& root,char** arg,float dt=1/72.F){
    wand::Hp1PackageReadScope read_cache;const unsigned id=std::stoul(arg[0]);const auto m=Open(root,id);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,id,m.start,m.yaw,world,g),"geometry");
    std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;std::vector<ChallengeProp> props;
    std::vector<FlameEmitter> flames;std::vector<GlowEmitter> glows;auto collision=g.collision;
    (void)LoadChallengeProps(root,m.path,m.start,m.yaw,{},vertices,pixels,layers,collision,props,flames,glows,UsesGenericCast(id));
    const std::array<float,3> start{std::stof(arg[1]),std::stof(arg[2]),std::stof(arg[3])};const float speed=std::stof(arg[4]);
    WallContact inside;(void)OverlapsCollisionWall(collision,start,&inside);
    std::cout<<"JUMPPROBE start "<<start[0]<<','<<start[1]<<','<<start[2]<<" start_depth="<<inside.depth<<'\n';
    if(std::getenv("HPVR_JUMPPROBE_LIST"))for(std::size_t k=0;k<collision.size();++k){const auto& t=collision[k];const float r=.8F;
        if(t.maximum[0]>start[0]-r&&t.minimum[0]<start[0]+r&&t.maximum[2]>start[2]-r&&t.minimum[2]<start[2]+r&&t.maximum[1]>start[1]-1&&t.minimum[1]<start[1]+1.5F)
            std::cout<<"  tri "<<k<<(k>=g.collision.size()?" prop":" world")<<" n="<<t.normal[0]<<','<<t.normal[1]<<','<<t.normal[2]<<" v="<<t.vertices[0][0]<<','<<t.vertices[0][1]<<','<<t.vertices[0][2]
                     <<" / "<<t.vertices[1][0]<<','<<t.vertices[1][1]<<','<<t.vertices[1][2]<<" / "<<t.vertices[2][0]<<','<<t.vertices[2][1]<<','<<t.vertices[2][2]<<'\n';}
    for(int h=0;h<32;++h){const float a=h*kTau/32;auto p=start;JumpMotion jump{true,kJumpVelocityMps,0,start};float low=p[1];  // retail JumpZ
        const std::array<float,3> r{std::sin(a)*speed*dt,0,std::cos(a)*speed*dt};unsigned i=0;
        // Like the runtime: jump, then keep walking (W held), with the walk-off fall rule.
        unsigned walkoffs=0;
        for(;i<4/dt;++i){LocomotionMove mv;
            if(jump.active)(void)StepJump(collision,jump,p,r,dt,&mv);
            else{const auto next=AddVector(p,r);float ground=0;
                if(!FindCollisionGroundHeight(collision,next[0],next[2],p[1]-kPlayerCapsuleHalfHeightMeters,&ground)&&ClearCapsuleSegment(collision,p,next)){
                    jump=WalkOffFall(p);mv.displacement=r;++walkoffs;}
                else (void)ResolveCollisionMovement(collision,p,r,&mv);}
            p=AddVector(p,mv.displacement);low=std::min(low,p[1]);if(low<start[1]-3)break;}
        WallContact end;(void)OverlapsCollisionWall(collision,p,&end);
        std::cout<<"  h="<<h<<" dir="<<std::sin(a)<<','<<std::cos(a)<<" end "<<p[0]<<','<<p[1]<<','<<p[2]<<" landed="<<!jump.active
                 <<" low="<<low<<" depth="<<end.depth<<" walkoffs="<<walkoffs<<(low<start[1]-2?" FELL":"")<<'\n';}
}
// HProps foliage collides as the retail Actor cylinder (bBlockPlayers, baseProps 30/30), never with its
// crossed-card mesh. Lev2_Fire2: the hut-path lanes 2-4 m from TreeSprite7/8 are open, and both trunks still stop
// Harry.
void OwnedFoliage(const std::filesystem::path& root){
    Check(IsFoliagePropClass("hprops.treesprite01")&&IsFoliagePropClass("hprops.bushsprite13")&&IsFoliagePropClass("hprops.firtree")&&
          !IsFoliagePropClass("hprops.woodchest")&&!IsFoliagePropClass("hprops.dragonbushhalfway"),"foliage classes");
    Check(UsesFoliageCylinders(11)&&UsesFoliageCylinders(5)&&!UsesFoliageCylinders(9)&&!UsesFoliageCylinders(13)&&!UsesFoliageCylinders(2),
          "walking rows take the cylinders, flight rows keep the mesh");
    struct Row {unsigned id,foliage,solid;};
    // solid: the retail bBlockPlayers count among them (.unr instance properties over class defaults).
    constexpr std::array<Row,6> rows{{{5,50,33},{6,16,10},{7,5,5},{8,41,18},{11,35,25},{12,39,30}}};
    for(const auto& row:rows){
        wand::Hp1PackageReadScope read_cache;
        const auto m=Open(root,row.id);const auto name=std::to_string(row.id);
        std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;
        std::vector<CollisionTriangle> collision;std::vector<ChallengeProp> props;std::vector<FlameEmitter> flames;std::vector<GlowEmitter> glows;
        Check(LoadChallengeProps(root,m.path,m.start,m.yaw,{},vertices,pixels,layers,collision,props,flames,glows,UsesGenericCast(row.id)),"props load "+name);
        unsigned foliage=0,solid=0,stray=0,trunks=0;
        const auto walls_near=[&](float x,float z,float r,float y0=-1.5F,float y1=3.F){
            unsigned n=0;
            for(const auto& t:collision){
                if(std::abs(t.normal[1])>=kWalkableNormalY||t.maximum[1]<y0||t.minimum[1]>y1)continue;
                if(t.maximum[0]<x-r||t.minimum[0]>x+r||t.maximum[2]<z-r||t.minimum[2]>z+r)continue;
                ++n;
            }
            return n;};
        std::set<std::array<float,9>> walls;
        for(const auto& t:collision)walls.insert({t.vertices[0][0],t.vertices[0][1],t.vertices[0][2],t.vertices[1][0],t.vertices[1][1],
            t.vertices[1][2],t.vertices[2][0],t.vertices[2][1],t.vertices[2][2]});
        for(const auto& prop:props){
            if(!IsFoliagePropClass(prop.name))continue;
            ++foliage;
            const auto a=std::ranges::find(m.census.actors,prop.reference,&wand::Hp1ActorVisual::actor_reference);
            Check(a!=m.census.actors.end(),"foliage actor on map "+name);
            if(const auto blocker=AuthoredPropBlocker(*a)){
                ++solid;
                // Its retail cylinder is in the collision: walls within radius + 5 cm of the trunk, at the trunk's height.
                const auto c=ActorLocalPosition(*a,m.start,m.yaw);
                trunks+=walls_near(c[0],c[2],blocker->radius*kMetersPerUnrealUnit+.05F,c[1]-1,c[1]+1)>0;
            }
            // Not one triangle of the plant's own drawn mesh is collision.
            const std::vector<GpuVertex> mesh(vertices.begin()+prop.first,vertices.begin()+prop.first+prop.count);
            for(const auto& t:BuildCollisionTriangles(mesh,prop.count))
                stray+=walls.contains({t.vertices[0][0],t.vertices[0][1],t.vertices[0][2],t.vertices[1][0],t.vertices[1][1],
                    t.vertices[1][2],t.vertices[2][0],t.vertices[2][1],t.vertices[2][2]});
        }
        std::cout<<"OWNED_FOLIAGE map="<<name<<" foliage="<<foliage<<" solid="<<solid<<" trunks="<<trunks<<" stray_walls="<<stray<<'\n';
        Check(foliage==row.foliage,"foliage props on map "+name+": "+std::to_string(foliage));
        Check(solid==row.solid,"bBlockPlayers foliage on map "+name+": "+std::to_string(solid));
        Check(trunks==solid,"every bBlockPlayers plant blocks at its trunk on map "+name+": "+std::to_string(trunks));
        Check(stray==0,"foliage mesh walls on map "+name+": "+std::to_string(stray));
        if(row.id!=11)continue;
        // Lanes between volumes where the capsule could get stuck (scene metres).
        for(const auto& p:std::array<std::array<float,2>,6>{{{-46,-22.69F},{-45.5F,-22.98F},{-44.5F,-24.12F},{-47,-31.3F},{-48,-31.3F},{-49,-31.3F}}})
            Check(walls_near(p[0],p[1],kPlayerCapsuleRadiusMeters+.05F)==0,"hut path lane is open at "+std::to_string(p[0])+","+std::to_string(p[1]));
        Check(walls_near(-43.66F,-25.52F,.7F)>0&&walls_near(-50.03F,-31.46F,.7F)>0,"TreeSprite7 and TreeSprite8 trunks still block");
    }
    std::cout<<"OWNED_FOLIAGE=PASS\n";
}
// Bench helper: `<exe> <root> drawn <map> <x> <y> <z> <r>`: drawn map triangles (BSP, fixtures) and collision
// triangles within r metres of a scene point, with PolyFlags and texture layer.
void Drawn(const std::filesystem::path& root,char** arg){
    wand::Hp1PackageReadScope read_cache;const unsigned id=std::stoul(arg[0]);const auto m=Open(root,id);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,id,m.start,m.yaw,world,g),"geometry");
    const std::array<float,3> p{std::stof(arg[1]),std::stof(arg[2]),std::stof(arg[3])};const float r=std::stof(arg[4]);
    unsigned drawn=0,near_drawn=0;
    for(std::size_t i=0;i+2<g.map_vertices;i+=3){
        std::array<float,3> c{};for(unsigned k=0;k<3;++k)for(unsigned a=0;a<3;++a)c[a]+=g.vertices[i+k].position[a]/3;
        CollisionTriangle t;for(unsigned k=0;k<3;++k)for(unsigned a=0;a<3;++a)t.vertices[k][a]=g.vertices[i+k].position[a];
        const auto q=ClosestPointOnTriangle(p,t);const float best=std::hypot(q[0]-p[0],q[1]-p[1],q[2]-p[2]);++drawn;
        if(best>r)continue;++near_drawn;
        std::cout<<"DRAWN tri="<<i/3<<" flags=0x"<<std::hex<<g.vertices[i].polygon_flags<<std::dec<<" layer="<<g.vertices[i].texture_layer<<" centre="<<c[0]<<','<<c[1]<<','<<c[2]<<" dist="<<best<<'\n';
    }
    unsigned near_collision=0;
    for(const auto& t:g.collision){const auto q=ClosestPointOnTriangle(p,t);const float d=std::hypot(q[0]-p[0],q[1]-p[1],q[2]-p[2]);
        if(d<=r){++near_collision;std::cout<<"COLLISION n="<<t.normal[0]<<','<<t.normal[1]<<','<<t.normal[2]<<" dist="<<d<<" closest="<<q[0]<<','<<q[1]<<','<<q[2]<<'\n';}}
    std::cout<<"DRAWN_SUMMARY map_triangles="<<drawn<<" near_drawn="<<near_drawn<<" near_collision="<<near_collision<<" map_vertices="<<g.map_vertices<<" all_vertices="<<g.vertices.size()<<'\n';
}
} // namespace
// ME_IgnoreWhenEncroach doors close through Harry; Touch counts Harry's 15 uu radius in XZ.
void TestDoorsAndTouchRadius(){
    const auto wall=[](float x){return Quad({x,0,-1},{x,0,1},{x,2,1},{x,2,-1});};
    const std::array<float,3> body{0,kPlayerCapsuleHalfHeightMeters,0};
    std::vector<DoorDraw> doors(2);doors[0].actor_reference=15;doors[0].ignore_encroach=true;doors[1].actor_reference=16;
    std::vector<std::vector<CollisionTriangle>> authored{wall(.1F),wall(-.1F)};
    std::vector<CollisionTriangle> collision;
    for(std::size_t i=0;i<doors.size();++i){doors[i].collision_first=collision.size();
        collision.insert(collision.end(),authored[i].begin(),authored[i].end());doors[i].collision_count=collision.size()-doors[i].collision_first;}
    Check(UpdateEncroachGhosts(doors,authored,collision,{0,1},body)&&doors[0].encroach_ghost&&!doors[1].encroach_ghost,
        "a MoverEncroachType 3 door that closed onto Harry stops colliding with him; another type keeps colliding");
    Check(!UpdateEncroachGhosts(doors,authored,collision,{},body)&&doors[0].encroach_ghost,"it stays a ghost while he is inside it");
    Check(UpdateEncroachGhosts(doors,authored,collision,{},{2,kPlayerCapsuleHalfHeightMeters,0})&&!doors[0].encroach_ghost,
        "and is solid again once he has left it");
    Check(!UpdateEncroachGhosts(doors,authored,collision,{0},{2,kPlayerCapsuleHalfHeightMeters,0})&&!doors[0].encroach_ghost,
        "a door that moves without meeting Harry stays solid");
    {   // the mover Harry rides is his Base: retail EncroachingOn skips it, so it is never ghosted
        auto ridden=doors;ridden[0].encroach_ghost=false;
        Check(!UpdateEncroachGhosts(ridden,authored,collision,{0},body,0)&&!ridden[0].encroach_ghost,
            "a type 3 mover that Harry rides (his Base) keeps its collision when a face overlaps him");
    }
    {   // a lift that sinks through a floor leaves Harry on it; one that sinks in its own shaft takes him along
        const auto level=[](float x0,float x1,float y){return Quad({x0,y,-1},{x0,y,1},{x1,y,1},{x1,y,-1});};
        auto fixed=level(-1,1,0);const std::size_t count=fixed.size();const auto lift=level(-1,1,.01F);fixed.insert(fixed.end(),lift.begin(),lift.end());
        Check(fixed[0].normal[1]>.9F,"a level quad faces up");float floor=9;
        Check(FixedFloorInDrop(fixed,count,{0,.02F,0},.03F,&floor)&&Near(floor,0),"the floor under the lift stops him");
        Check(FixedFloorInDrop(fixed,count,{0,-.03F,0},.013F,&floor)&&FixedFloorInDrop(fixed,count,{0,.3F,0},.64F,&floor)&&Near(floor,0),"at any speed of the lift");
        Check(!FixedFloorInDrop(fixed,count,{0,.5F,0},.013F,&floor),"above that floor he rides down");
        Check(!FixedFloorInDrop(fixed,0,{0,.02F,0},.03F,&floor),"the lift itself is no fixed floor");
        const auto landing=level(.1F,1,0);
        Check(!FixedFloorInDrop(landing,landing.size(),{0,0,0},.013F,&floor),"nor does a landing beside the lift stop him");
        // the slab of Lev3_Lumos LoopMover0, .64 m thick: his feet at its underside are inside it, at its top on it
        auto slab=level(-1,1,.64F);const auto under=level(-1,1,0);slab.insert(slab.end(),under.begin(),under.end());
        Check(InsideMover(slab,body)&&!InsideMover(slab,{0,.64F+kPlayerCapsuleHalfHeightMeters,0})&&!InsideMover(under,body),
            "feet at a slab's underside are inside it, feet on its top or on a single face are not");
    }
    const auto posed=PosedMoverTriangles(doors[0],authored[0]);
    Check(posed.size()==authored[0].size()&&Near(posed[0].vertices[0][0],.1F),"its posed triangles follow the mover pose");
    ChallengeSpatial cylinder;cylinder.radius=16*.02F;
    Check(!SpatialContainsXZ(cylinder,{.5F,0,0})&&SpatialContainsXZ(cylinder,{.5F,0,0},kPlayerCapsuleRadiusMeters)&&
        !SpatialContainsXZ(cylinder,{.63F,0,0},kPlayerCapsuleRadiusMeters),"Touch: CutScene29 r16 uu meets Harry's cylinder within 31 uu");
    ChallengeSpatial box;box.box=true;box.radius=.32F;box.width=1.28F;box.yaw=0;
    Check(!SpatialContainsXZ(box,{0,0,.45F})&&SpatialContainsXZ(box,{0,0,.45F},kPlayerCapsuleRadiusMeters)&&
        SpatialContainsXZ(box,{0,0,-.40F},kPlayerCapsuleRadiusMeters)&&!SpatialContainsXZ(box,{0,0,.7F},kPlayerCapsuleRadiusMeters),
        "Touch: Trigger20's 32x128 uu box meets Harry 0.45 m off its short axis");
}
// Retail Harry.DoJump `Velocity += Base.Velocity`. A standing hop (no stick) off a board moving at
// 1 m/s lands ~0.96 m (board speed x air time) on from the take-off; a lift rising at 4.16 m/s adds that to JumpZ.
void TestJumpBaseVelocity(){
    const auto t=Quad({-50,0,50},{50,0,50},{50,0,-50},{-50,0,-50});
    const std::array<float,3> from{0,kPlayerCapsuleHalfHeightMeters,0};
    auto hop=[&](const std::array<float,3>& base,float* peak){auto p=from;JumpMotion j{};Check(StartJump(t,p,j,base),"hop starts");*peak=0;
        for(unsigned f=0;f<72*4&&j.active;++f){LocomotionMove m;(void)StepJump(t,j,p,{0,0,0},1/72.F,&m);p=AddVector(p,m.displacement);*peak=std::max(*peak,p[1]-from[1]);}
        Check(!j.active,"hop lands");return p;};
    float peak=0;auto still=hop({},&peak);
    Check(Near(still[0],0,.001F)&&Near(still[2],0,.001F),"a standing hop from the floor (no base) lands where it started");
    const auto board=hop({1,0,0},&peak);
    std::cout<<"JUMP_BASE_VELOCITY board_shift_m="<<board[0]<<'\n';
    Check(Near(board[0],.957F,.04F)&&Near(board[2],0,.001F),"a standing hop off a 1 m/s board keeps the board's speed (Base.Velocity)");
    float rest=0;(void)hop({},&rest);(void)hop({0,4.16F,0},&peak);
    std::cout<<"JUMP_BASE_VELOCITY apex_still="<<rest<<" apex_lift="<<peak<<'\n';
    Check(peak>rest+1.5F,"a hop off a rising lift adds its upward speed to JumpZ");
    auto p=from;JumpMotion j{};Check(StartJump(t,p,j)&&Near(j.velocity,4.9F,.001F)&&j.base_air[0]==0&&j.base_air[1]==0,"no base: the retail JumpZ alone");
}
// A captured Harry standing on a mover rides it (UE1 MoveActor moves based actors).
void TestCutscenePuppetRide(){
    std::vector<CollisionTriangle> floor=Quad({-1,0,1},{1,0,1},{1,0,-1},{-1,0,-1});
    movers::Placement placement;placement.pivot_scene={0,0,0};
    movers::Key low{},high{};high.offset_unreal={0,0,208};  // KeyPos[1] z +208 uu, as Lev2_Inc_A Mover45
    const auto before=movers::BuildTransform(placement,low),after=movers::BuildTransform(placement,high);
    std::vector<CharacterDraw> cast(2);cast[0].actor_reference=748;cast[0].player=true;cast[0].enabled=true;
    cast[1].actor_reference=900;cast[1].enabled=true;cast[1].base_origin={3,0,0};
    IntroCutscene scene;scene.playing=true;scene.tracks.resize(1);scene.tracks[0].actor_reference=748;scene.tracks[0].position={.2F,0,.1F};
    cast[0].base_origin={.2F,0,.1F};
    QuestSpellTargets targets;
    auto ride=mover_riders::CarryCutscenePuppet(before,after,floor,cast,scene,targets);
    Check(ride&&Near((*ride)[1],4.16F,.001F)&&Near(cast[0].cutscene_offset[1],4.16F,.001F)&&Near(scene.tracks[0].position[1],4.16F,.001F),
        "the captured Harry on the cage floor rides it up 4.16 m");
    scene.tracks[0].moving=true;scene.tracks[0].move_start={.2F,4.16F,.1F};
    ride=mover_riders::CarryCutscenePuppet(after,before,floor,cast,scene,targets);
    Check(ride&&Near(scene.tracks[0].move_start[1],0,.001F),"a Moveto in progress rides with its start, not its destination");
    cast[0].cutscene_offset={0,.5F,0};
    Check(!mover_riders::CarryCutscenePuppet(before,after,floor,cast,scene,targets),"a Harry off the floor (0.5 m above it) is not carried");
    cast[0].cutscene_offset={};scene.tracks[0].actor_reference=900;
    Check(!mover_riders::CarryCutscenePuppet(before,after,floor,cast,scene,targets),"nor one the scene does not hold");
    DoorDraw d;d.motion.pose=high;d.placement=placement;
    const auto v=mover_riders::MoverLocationVelocity(d,low,{0,0,0},1.0F);
    Check(Near(v[1],4.16F,.001F)&&Near(v[0],0,.001F)&&Near(v[2],0,.001F),"Mover Velocity = (Location - OldLocation) / dt");
    d.motion.pose=low;d.motion.pose.rotation_units={0,16384,0};
    const auto turn=mover_riders::MoverLocationVelocity(d,low,{0,0,0},1.0F);
    Check(Near(turn[0],0,.001F)&&Near(turn[1],0,.001F)&&Near(turn[2],0,.001F),"a brush that only turns has no Velocity");
}
// Lev3_Dungeon bark dais. Walks off and back onto its south-east corner stair (three 8 uu treads)
// never stop on it.
void OwnedDaisStair(const std::filesystem::path& root){
    wand::Hp1PackageReadScope read_cache;const auto m=Open(root,17);
    PreparedGeometry g;WorldMetadata world;Check(PrepareGeometryFromOwnedData(root,17,m.start,m.yaw,world,g),"Lev3_Dungeon geometry");
    unsigned walks=0,stuck_on_dais=0;
    const auto walk=[&](std::array<float,3> p,float tx,float tz){bool stuck=false;p=WalkTo(g.collision,p,tx,tz,nullptr,&stuck);++walks;
        const bool hung=stuck&&p[1]>-41.87F;stuck_on_dais+=hung;  // the main floor is feet -42.72 (body -41.88)
        if(hung)std::cout<<"OWNED_DAIS_STAIR hung at "<<p[0]<<','<<p[1]<<','<<p[2]<<" walking to "<<tx<<','<<tz<<'\n';return p;};
    const auto end=walk({-8.35F,-41.40F,-183.17F},-8.81F,-185.6F);  // short of the doorway jamb
    Check(std::hypot(end[0]+8.81F,end[2]+185.6F)<.06F&&Near(end[1],-41.88F,.01F),"the repro walk reaches the floor below the dais");
    for(float x=-9.8F;x<=-7.95F;x+=.1F)for(const float dx:{0.F,-.6F,.6F}){walk({x,-41.40F,-182.40F},x+dx,-185.6F);walk({x,-41.88F,-185.60F},x+dx,-182.4F);}
    for(const auto& t:std::array<std::array<float,2>,4>{{{-8.54F,-185.9F},{-10.F,-185.7F},{-8.54F,-182.25F},{-10.5F,-184.25F}}})walk({-8.54F,-41.81F,-184.25F},t[0],t[1]);
    std::cout<<"OWNED_DAIS_STAIR walks="<<walks<<" hung_on_dais="<<stuck_on_dais<<'\n';
    Check(stuck_on_dais==0,"no walk hangs on the bark dais stair (UE1 MaxStepHeight 25 uu, three 8 uu treads)");
}
int main(int argc,char** argv){try{
    if(argc==7&&std::string(argv[2])=="probe"){Probe(argv[1],argv+3);return 0;}
    if(argc==9&&std::string(argv[2])=="walkprobe"){WalkProbe(argv[1],argv+3);return 0;}
    if(argc==9&&std::string(argv[2])=="walkdiag"){WalkDiag(argv[1],argv+3);return 0;}
    if(argc==5&&std::string(argv[2])=="walkbatch"){WalkBatch(argv[1],argv[3],argv[4]);return 0;}
    if(argc==9&&std::string(argv[2])=="climbprobe"){ClimbProbe(argv[1],argv+3);return 0;}
    if(argc==7&&std::string(argv[2])=="cachewalls"){CacheWalls(argv[1],argv+3);return 0;}
    if(argc>=8&&std::string(argv[2])=="jumpprobe"){JumpProbe(argv[1],argv+3,argc>8?std::stof(argv[8]):1/72.F);return 0;}
    if(argc==3&&std::string(argv[2])=="foliage"){OwnedFoliage(argv[1]);return 0;}
    if(argc==8&&std::string(argv[2])=="drawn"){Drawn(argv[1],argv+3);return 0;}
    TestShapes();TestSolver();TestCarriedAndClimb();TestRows();TestStepHeight();TestSinksAndRiders();TestSpellRay();TestPickupReach();TestMountWalls();TestOverlappedJump();TestNoWallTunnel();TestUntrackedHarrySeat();TestRetailMoverKeyNum();TestWedgedFall();TestSlopeJump();TestRetailJump();TestCornerSlide();TestEncroach();TestDoorsAndTouchRadius();TestJumpBaseVelocity();TestCutscenePuppetRide();
    if(argc>1){OwnedFinalJump(argv[1]);OwnedDitchClimb(argv[1]);OwnedGnomeRoomExit(argv[1]);OwnedTrollPits(argv[1]);OwnedWalkway(argv[1]);OwnedStumpWedge(argv[1]);OwnedVolumes(argv[1]);OwnedChests(argv[1]);OwnedFoliage(argv[1]);OwnedDaisStair(argv[1]);}
    std::cout<<"BLOCK_VOLUMES_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"BLOCK_VOLUMES_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
