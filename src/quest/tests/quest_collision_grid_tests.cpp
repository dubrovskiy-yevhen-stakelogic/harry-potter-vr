// The collision grid and the cached mover poses against the walks over every triangle they replace: every answer must be
// the same to the last bit. Without arguments on a made-up level; with prepared levels:
//   hpvr_quest_collision_grid_tests <game root> <folder with map-N.hpvc> <queries per map> [map...]
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <atomic>
#include <bit>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace hpvr::quest;
namespace {
using V=std::array<float,3>;
void Check(bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);}
struct Random {
    std::uint64_t state;
    std::uint32_t Next(){state^=state<<13;state^=state>>7;state^=state<<17;return static_cast<std::uint32_t>(state>>32);}
    std::size_t Below(std::size_t n){return Next()%n;}
    float Unit(){return static_cast<float>(Next())*0x1p-32F;}
    float Side(){return Unit()*2-1;}
};
struct Scene {  // the members of QuestScene::State that the index reads
    std::vector<CollisionTriangle> collision_triangles;
    collision::CollisionGrid<CollisionTriangle> collision_grid;
    MoverCollision mover_collision;
    std::vector<DoorDraw> doors;
    struct {std::size_t collision_base=0;std::vector<std::vector<CollisionTriangle>> mover_triangles;} challenge;
};
bool Same(const std::vector<CollisionTriangle>& a,const std::vector<CollisionTriangle>& b){
    return a.size()==b.size()&&(a.empty()||std::memcmp(a.data(),b.data(),a.size()*sizeof(CollisionTriangle))==0);}
// RebuildChallengeCollision as it was.
void OldRebuild(Scene& s){
    s.collision_triangles.resize(s.challenge.collision_base);
    for(std::size_t i=0;i<std::min(s.doors.size(),s.challenge.mover_triangles.size());++i){
        auto& door=s.doors[i];
        door.collision_first=s.collision_triangles.size();door.collision_count=0;
        if(door.grid&&door.grid_physics.retired)continue;
        if(door.passable||door.encroach_ghost)continue;
        auto transform=movers::BuildTransform(door.placement,door.motion.pose);
        transform.translation=AddVector(transform.translation,door.grid_offset);
        for(auto t:s.challenge.mover_triangles[i]){
            for(auto& p:t.vertices)p=movers::TransformPoint(transform,p);
            if(!NormalizeVector(CrossVector(SubtractVector(t.vertices[1],t.vertices[0]),
                SubtractVector(t.vertices[2],t.vertices[0])),&t.normal))continue;
            t.minimum=t.maximum=t.vertices[0];
            for(unsigned j=1;j<3;++j)for(unsigned axis=0;axis<3;++axis){
                t.minimum[axis]=std::min(t.minimum[axis],t.vertices[j][axis]);
                t.maximum[axis]=std::max(t.maximum[axis],t.vertices[j][axis]);
            }
            s.collision_triangles.push_back(t);
        }
        door.collision_count=s.collision_triangles.size()-door.collision_first;
    }
}
float Underside(const DoorDraw& d,const std::vector<CollisionTriangle>& authored){  // GridUnderside
    auto transform=movers::BuildTransform(d.placement,d.motion.pose);transform.translation=AddVector(transform.translation,d.grid_offset);
    float low=std::numeric_limits<float>::infinity();
    for(const auto& t:authored)for(const auto& v:t.vertices)low=std::min(low,movers::TransformPoint(transform,v)[1]);
    return low;
}
// The support test of AdvanceChallenge as it was.
bool OldStands(const DoorDraw& d,const std::vector<CollisionTriangle>& authored,const V& body){
    auto old_transform=movers::BuildTransform(d.placement,d.motion.pose);
    old_transform.translation=AddVector(old_transform.translation,d.grid_offset);
    const float foot=body[1]-kPlayerCapsuleHalfHeightMeters;
    const float underside=d.grid?Underside(d,authored)+.06F:-std::numeric_limits<float>::infinity();
    bool supported=false,from_below=false;
    for(const auto& t:authored){
        auto world=t;
        for(unsigned j=0;j<3;++j)world.vertices[j]=movers::TransformPoint(old_transform,t.vertices[j]);
        if(!NormalizeVector(CrossVector(SubtractVector(world.vertices[1],world.vertices[0]),
            SubtractVector(world.vertices[2],world.vertices[0])),&world.normal))continue;
        float floor=0;
        if(CollisionTriangleSupportHeightAtXZ(world,body[0],body[2],&floor)&&std::abs(floor-foot)<.06F&&world.vertices[0][1]>underside){
            if(d.grid||world.normal[1]>0){supported=true;break;}
            from_below=true;
        }
    }
    if(!supported&&from_below)supported=!InsideMover(PosedMoverTriangles(d,authored),body);
    return supported;
}
constexpr std::array<const char*,20> kNames{"ground","prop floor","wall","wall contact","footprint","wall crossed","foot through floor",
    "step edge","ray","ray, one mover left out","ray in the plane of a face","sees","bean sweep","reward floor","gnome","loose bean","block sweep","walk","jump","throw/climb/drop"};
struct Result {std::uint64_t asked=0,wrong=0,phantom=0;std::string first;};
using Results=std::array<Result,kNames.size()>;
struct Answer {  // every number a query gives, as bits
    std::array<std::uint32_t,12> bits{};unsigned count=0;
    void Add(float v){bits[count++]=std::bit_cast<std::uint32_t>(v);}
    void Add(const V& v){for(float x:v)Add(x);}
    void Add(std::size_t v){bits[count++]=static_cast<std::uint32_t>(v);}
    bool operator==(const Answer&)const=default;
};
struct Query {unsigned kind=0;V at{},to{};std::size_t skip_first=0,skip_count=0;ChallengeProp source;unsigned pick=0;};

Answer Ask(const Query& q,const std::vector<CollisionTriangle>& all,std::size_t fixed){
    Answer a;float value=-1,other=-std::numeric_limits<float>::infinity();
    const auto toward=SubtractVector(q.to,q.at);const float length=std::sqrt(DotVector(toward,toward));
    const auto direction=length>1e-6F?ScaleVector(toward,1/length):V{0,-1,0};
    const V step=length>1e-6F?ScaleVector(direction,std::min(length,.12F)):V{};
    switch(q.kind){
    case 0:a.Add(std::size_t{FindCollisionGroundHeight(all,q.at[0],q.at[2],q.at[1],&value,q.pick%2?kWalkStepUpMeters:kStageGroundSearchUpMeters,&other)});a.Add(value);a.Add(other);break;
    case 1:a.Add(std::size_t{FindPropGroundBelowWithin(all,q.at,q.pick%2?3.F:200.F,&value)});a.Add(value);break;
    case 2:a.Add(std::size_t{OverlapsCollisionWall(all,q.at)});break;
    case 3:{WallContact c;a.Add(std::size_t{OverlapsCollisionWall(all,q.at,&c)});a.Add(c.depth);a.Add(c.out);break;}
    case 4:a.Add(std::size_t{CylinderFootprintSupport(all,q.at)});break;
    case 5:{const auto* t=WallCrossed(all,q.at,AddVector(q.at,ScaleVector(toward,.2F)));a.Add(t?std::size_t(t-all.data()):~std::size_t{0});break;}
    case 6:a.Add(std::size_t{FootThroughFloor(all,q.at,AddVector(q.at,ScaleVector(toward,.2F)),&value)});a.Add(value);break;
    case 7:{step_edge::StepContact c;a.Add(std::size_t{step_edge::DeepestContact(all,q.at,c)});a.Add(c.depth);a.Add(c.out);a.Add(std::size_t{c.face});break;}
    case 8:case 10:a.Add(BasicRayDistance(all,q.at,direction));break;
    case 9:a.Add(BasicRayDistance(all,q.at,direction,q.skip_first,q.skip_count));break;
    case 11:a.Add(std::size_t{gnome::CanSee(all,q.at,q.to)});break;
    case 12:a.Add(ChallengeBeanSweepFraction(all,q.source,q.at,q.pick%2?q.to:AddVector(q.at,ScaleVector(toward,.1F))));break;
    case 13:{const auto f=RewardFloorBelow(all,q.source,q.at);a.Add(std::size_t{f.has_value()});a.Add(f.value_or(0));break;}
    case 14:a.Add(MoveChallengeGnome(all,q.at,step));break;
    case 15:{V n{};a.Add(LooseBeanTrace(all,q.at,direction,&n));a.Add(n);break;}
    case 16:{const grid_motion::Bounds box{AddVector(q.at,{-.6F,-.6F,-.6F}),AddVector(q.at,{.6F,.6F,.6F})};
        const auto h=grid_motion::Sweep(all,box,ScaleVector(direction,.1F+(q.pick%7)*.1F),q.skip_first,q.skip_count,q.pick%3==0,q.pick%2?.7F:0.F,q.pick%5==0);
        a.Add(std::size_t{h.found});a.Add(h.fraction);a.Add(h.triangle);break;}
    case 17:{LocomotionMove m;a.Add(std::size_t{ResolveCollisionMovement(all,q.at,step,&m)});a.Add(m.displacement);a.Add(std::size_t{m.blocked_substeps});a.Add(std::size_t{m.grounded_substeps});break;}
    case 18:{JumpMotion j{true,q.pick%2?kJumpVelocityMps:-2.F,0,q.at};LocomotionMove m;auto p=q.at;
        for(unsigned i=0;i<6&&j.active;++i){if(!StepJump(all,j,p,ScaleVector(step,.4F),1/72.F,&m))break;p=AddVector(p,m.displacement);}
        a.Add(p);a.Add(j.velocity);a.Add(std::size_t{j.active});a.Add(j.stalled);break;}
    default:if(q.pick%3==0){ClimbMotion c;a.Add(std::size_t{BeginClimb(all,q.at,step,&c,.04F)});a.Add(c.corner);a.Add(c.target);}
        else if(q.pick%3==1){RetailThrowFlight f;a.Add(std::size_t{SimulateRetailThrow(all,fixed,fixed,q.at,ScaleVector(direction,2.F),.18F,f)});
            a.Add(f.samples.size());if(!f.samples.empty())a.Add(std::bit_cast<V>(f.samples.back()));}
        else {a.Add(std::size_t{FixedFloorInDrop(all,fixed,q.at,.5F,&value)});a.Add(value);}
    }
    return a;
}
V Around(Random& r,const std::vector<CollisionTriangle>& all){  // a place Harry, a ray or a bean could be: near some face
    const auto& t=all[r.Below(all.size())];
    float a=r.Unit(),b=r.Unit();if(a+b>1){a=1-a;b=1-b;}
    auto p=AddVector(t.vertices[0],AddVector(ScaleVector(SubtractVector(t.vertices[1],t.vertices[0]),a),ScaleVector(SubtractVector(t.vertices[2],t.vertices[0]),b)));
    switch(r.Below(8)){
    case 0:return t.vertices[r.Below(3)];
    case 1:return p;
    case 2:p[1]+=kPlayerCapsuleHalfHeightMeters;return p;
    case 3:for(auto& v:p)v+=r.Side()*.002F;return p;
    case 4:for(auto& v:p)v+=r.Side()*4;return p;
    default:p=AddVector(p,ScaleVector(t.normal,r.Unit()*.6F));p[1]+=r.Unit()*kPlayerCapsuleHalfHeightMeters*1.2F;return p;
    }
}
// A ray in the plane of a face divides one rounding error by another, and the old walk could then report a hit on a face
// far to the side. True when every face that gives this distance is more than 2 cm away from the point it is hit at: the
// only answers allowed to differ.
bool Phantom(const std::vector<CollisionTriangle>& all,const Query& q,float distance){
    if(distance>=24)return false;
    const auto toward=SubtractVector(q.to,q.at);const auto direction=ScaleVector(toward,1/std::sqrt(DotVector(toward,toward)));
    const auto hit=AddVector(q.at,ScaleVector(direction,distance));
    return std::ranges::none_of(all,[&](const auto& t){
        const auto d=SubtractVector(ClosestPointOnTriangle(hit,t),hit);
        return DotVector(d,d)<4e-4F&&BasicRayDistance({t},q.at,direction)==distance;});
}
void Ask(Random& r,const Scene& s,std::size_t count,Results& out,const std::vector<CollisionTriangle>* places=nullptr){
    const auto& all=s.collision_triangles;if(!places)places=&all;
    for(std::size_t n=0;n<count;++n){
        Query q;q.kind=static_cast<unsigned>(r.Below(kNames.size()));q.pick=r.Next();
        q.at=Around(r,*places);q.to=Around(r,*places);
        auto toward=SubtractVector(q.to,q.at);const float length=std::sqrt(DotVector(toward,toward));
        const float want=r.Below(3)?r.Unit()*6:r.Unit()*23.9F;
        if(length>want)q.to=AddVector(q.at,ScaleVector(toward,want/length));
        if(r.Below(6)==0){const unsigned axis=r.Below(3);q.to=q.at;q.to[axis]+=r.Side()*10;}
        if(r.Below(12)==0)q.to[1]=q.at[1];
        if(q.kind==10){const auto& t=(*places)[r.Below(places->size())];  // the ray lies in a face's plane
            q.at=t.vertices[r.Below(3)];q.to=AddVector(q.at,AddVector(ScaleVector(SubtractVector(t.vertices[1],t.vertices[0]),r.Side()),ScaleVector(SubtractVector(t.vertices[2],t.vertices[0]),r.Side())));}
        if(!s.doors.empty()){const auto& d=s.doors[r.Below(s.doors.size())];q.skip_first=d.collision_first;q.skip_count=d.collision_count;}
        q.source.minimum=AddVector(q.at,{-.4F,-.4F,-.4F});q.source.maximum=AddVector(q.at,{.4F,.4F,.4F});
        const auto old=Ask(q,all,s.challenge.collision_base);
        const collision::CollisionGridScope<CollisionTriangle> near_level(s.collision_grid,true);
        const auto now=Ask(q,all,s.challenge.collision_base);
        auto& result=out[q.kind];++result.asked;
        if(!(old==now)&&q.kind>=8&&q.kind<=10&&std::bit_cast<float>(old.bits[0])<std::bit_cast<float>(now.bits[0])&&
           Phantom(all,q,std::bit_cast<float>(old.bits[0]))){++result.phantom;continue;}
        if(!(old==now)&&!result.wrong++){char b[256];std::snprintf(b,sizeof b,"at %.9g,%.9g,%.9g to %.9g,%.9g,%.9g pick %u",q.at[0],q.at[1],q.at[2],q.to[0],q.to[1],q.to[2],q.pick);result.first=b;}
    }
}
void MoveDoors(Random& r,Scene& s){
    for(auto& d:s.doors)if(r.Below(4)==0){
        const auto& m=d.motion;const auto n=std::max(1U,std::min<unsigned>(m.count,16));
        d.motion.pose=movers::Interpolate(m.keys[r.Below(n)],m.keys[r.Below(n)],r.Below(3)?r.Unit():0.F);
        if(d.grid&&r.Below(3)==0)d.grid_offset={r.Side()*2,0,r.Side()*2};
        if(r.Below(9)==0)d.encroach_ghost=!d.encroach_ghost;
        if(d.grid&&r.Below(20)==0)d.grid_physics.retired=!d.grid_physics.retired;
    }
}
std::uint64_t MoverRounds(Random& r,Scene& s,unsigned rounds){
    std::uint64_t stood=0;
    Scene old;old.doors=s.doors;old.challenge=s.challenge;
    old.collision_triangles.assign(s.collision_triangles.begin(),s.collision_triangles.begin()+static_cast<std::ptrdiff_t>(s.challenge.collision_base));
    for(unsigned round=0;round<rounds;++round){
        if(round)MoveDoors(r,s);
        old.doors=s.doors;OldRebuild(old);
        s.collision_triangles.resize(RebuildMoverTail(s.doors,s.challenge.mover_triangles,s.challenge.collision_base,s.mover_collision,s.collision_triangles));
        IndexSceneCollision(s,true);
        Check(Same(old.collision_triangles,s.collision_triangles),"mover tail differs in round "+std::to_string(round));
        Check(s.collision_grid.TailKnown(s.collision_triangles.size()),"tail not indexed");
        for(std::size_t i=0;i<s.doors.size();++i){
            Check(s.doors[i].collision_first==old.doors[i].collision_first&&s.doors[i].collision_count==old.doors[i].collision_count,"mover range differs");
            const auto& d=s.doors[i];const auto& authored=s.challenge.mover_triangles[i];if(authored.empty())continue;
            const auto posed=PosedMoverTriangles(d,authored);
            for(unsigned n=0;n<4&&!posed.empty();++n){  // on, just over, beside and under its faces
                auto at=Around(r,posed);if(n){at[0]+=r.Side()*.4F;at[2]+=r.Side()*.4F;at[1]+=kPlayerCapsuleHalfHeightMeters+r.Side()*.08F;}
                const bool was=OldStands(d,authored,at),is=StandsOnMover(s.mover_collision.bodies[i],d,authored,at,[&]{return Underside(d,authored)+.06F;});
                Check(was==is,"support differs on mover "+std::to_string(d.actor_reference));stood+=was;
            }
        }
    }
    return stood;
}
bool Report(const Results& results,bool quiet){
    std::uint64_t asked=0,wrong=0;
    for(std::size_t i=0;i<kNames.size();++i){const auto& r=results[i];asked+=r.asked;wrong+=r.wrong;
        if(r.phantom)std::cout<<"  hits on nothing by the old walk, "<<kNames[i]<<": "<<r.phantom<<" of "<<r.asked<<'\n';
        if(r.wrong)std::cout<<"  DIFFERENT "<<kNames[i]<<' '<<r.wrong<<" of "<<r.asked<<": "<<r.first<<'\n';}
    if(!quiet||wrong)std::cout<<"  queries="<<asked<<" different="<<wrong<<'\n';
    return !wrong;
}
CollisionTriangle Face(const V& a,const V& b,const V& c){
    CollisionTriangle t;t.vertices={a,b,c};t.minimum=t.maximum=a;
    for(const auto& p:{b,c})for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],p[i]);t.maximum[i]=std::max(t.maximum[i],p[i]);}
    if(!NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&t.normal))t.normal={};
    return t;
}
Scene MadeUpLevel(Random& r){
    Scene s;auto& all=s.collision_triangles;
    for(int x=-6;x<6;++x)for(int z=-6;z<6;++z){  // a floor with steps, 5 m tiles
        const float X=x*5.F,Z=z*5.F,Y=static_cast<float>((x*7+z*3)%4)*.2F;
        all.push_back(Face({X,Y,Z},{X,Y,Z+5},{X+5,Y,Z}));all.push_back(Face({X+5,Y,Z},{X,Y,Z+5},{X+5,Y,Z+5}));
        if((x+z)%3==0){all.push_back(Face({X,Y,Z},{X+5,Y,Z},{X,Y+3,Z}));all.push_back(Face({X+5,Y,Z},{X+5,Y+3,Z},{X,Y+3,Z}));}
    }
    all.push_back(Face({-40,-3,-40},{-40,-3,40},{40,-3,-40}));  // one face over every cell
    for(int i=0;i<1500;++i){const V p{r.Side()*30,r.Unit()*5,r.Side()*30};V a{},b{};for(unsigned k=0;k<3;++k){a[k]=r.Side()*(i%5?.6F:6.F);b[k]=r.Side()*(i%7?.6F:.0005F);}
        const auto t=Face(p,AddVector(p,a),AddVector(p,b));if(DotVector(t.normal,t.normal)>0)all.push_back(t);}
    s.challenge.collision_base=all.size();
    for(int i=0;i<12;++i){  // lifts, turning slabs, grid blocks
        DoorDraw d;d.actor_reference=100+i;d.grid=i%4==3;d.motion.count=3;d.passable=i==5;
        const V c{r.Side()*20,.5F+r.Unit(),r.Side()*20};d.placement.pivot_scene=c;d.placement.player_yaw=.3F;
        for(unsigned k=1;k<3;++k){d.motion.keys[k].offset_unreal={0,r.Side()*90,r.Side()*120};d.motion.keys[k].rotation_units={0,i%3?0.F:r.Side()*20000,i%6?0.F:9000.F*k};}
        std::vector<CollisionTriangle> box;const float w=1.2F,h=.3F;
        for(const float y:{-h,h}){box.push_back(Face({c[0]-w,c[1]+y,c[2]-w},{c[0]-w,c[1]+y,c[2]+w},{c[0]+w,c[1]+y,c[2]-w}));box.push_back(Face({c[0]+w,c[1]+y,c[2]-w},{c[0]-w,c[1]+y,c[2]+w},{c[0]+w,c[1]+y,c[2]+w}));}
        for(const float x:{-w,w}){box.push_back(Face({c[0]+x,c[1]-h,c[2]-w},{c[0]+x,c[1]+h,c[2]-w},{c[0]+x,c[1]-h,c[2]+w}));box.push_back(Face({c[0]+x,c[1]+h,c[2]-w},{c[0]+x,c[1]+h,c[2]+w},{c[0]+x,c[1]-h,c[2]+w}));}
        s.doors.push_back(d);s.challenge.mover_triangles.push_back(box);
    }
    return s;
}
double Seconds(const auto& work){const auto t=std::chrono::steady_clock::now();work();return std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count();}
// The landing search of every reward bean of the level, as on a chest opening and on a restore after death.
void TimeLandings(const std::vector<BeanDraw>& beans,const std::vector<ChallengeProp>& props,const Scene& s){
    std::vector<std::pair<BeanDraw,ChallengeProp>> rewards;
    for(const auto& bean:beans)if(bean.source_actor)rewards.emplace_back(bean,BeanSpawnerSource(bean,props));
    for(auto& [bean,source]:rewards)if(const auto prop=std::ranges::find(props,bean.source_actor,&ChallengeProp::reference);prop!=props.end())source=*prop;
    if(rewards.empty())return;
    const auto run=[&](bool grid,std::vector<BeanDraw>& out){
        const collision::CollisionGridScope<CollisionTriangle> near_level(s.collision_grid,grid);
        for(const auto& [bean,source]:rewards){out.push_back(bean);PrepareChallengeBeanEmission(out.back(),source,s.collision_triangles);}};
    std::vector<BeanDraw> before,after;double old=1e9,now=1e9;
    for(int i=0;i<3;++i){before.clear();old=std::min(old,Seconds([&]{run(false,before);}));}
    for(int i=0;i<9;++i){after.clear();now=std::min(now,Seconds([&]{run(true,after);}));}
    for(std::size_t i=0;i<before.size();++i)Check(std::memcmp(&before[i].position,&after[i].position,12)==0&&std::memcmp(&before[i].emission,&after[i].emission,12)==0&&
        std::memcmp(&before[i].card_floor,&after[i].card_floor,sizeof before[i].card_floor)==0&&before[i].emission_path==after[i].emission_path,"bean landing differs");
    std::printf("  LANDINGS beans=%zu old_ms=%.3f grid_ms=%.3f factor=%.1f\n",rewards.size(),old*1e3,now*1e3,old/now);
}
void Prepared(const std::filesystem::path& root,const std::filesystem::path& folder,std::size_t queries,unsigned map,bool& good){
    cache::Reader reader(folder/("map-"+std::to_string(map)+".hpvc"),map,cache::ComputeSourceFingerprint(root,map));
    auto g=ReadPreparedGeometry(reader,prepared_codec::kMaxFrontendVertexReserve+kPreparedGnomeVertexReserve);reader.Finish();
    Scene s;s.collision_triangles=std::move(g.collision);s.challenge.collision_base=s.collision_triangles.size();
    for(const auto& door:g.doors){
        const std::vector<GpuVertex> mesh(g.vertices.begin()+door.first_vertex,g.vertices.begin()+door.first_vertex+door.vertex_count);
        s.challenge.mover_triangles.push_back(door.tag=="cammover"?std::vector<CollisionTriangle>{}:BuildCollisionTriangles(mesh,door.vertex_count));
    }
    s.doors=std::move(g.doors);
    Random r{0x9E3779B97F4A7C15ULL+map*7919ULL};
    const double build=Seconds([&]{collision::CollisionGrid<CollisionTriangle> probe;(void)probe.Build(s.collision_triangles,s.collision_triangles.size());});
    const auto stood=MoverRounds(r,s,40);
    std::printf("map %u level=%zu movers=%zu tail=%zu runs=%zu cells=%zu references=%zu everywhere=%zu+%zu build_ms=%.2f stood=%llu\n",map,s.challenge.collision_base,s.doors.size(),
        s.collision_triangles.size()-s.challenge.collision_base,s.collision_grid.runs().size(),s.collision_grid.cells(),s.collision_grid.references(),s.collision_grid.everywhere().size(),s.collision_grid.everywhere_floors().size(),build*1e3,static_cast<unsigned long long>(stood));
    TimeLandings(g.beans,g.challenge_props,s);
    constexpr unsigned lanes=4;std::array<Results,lanes> part;std::vector<std::thread> threads;
    for(unsigned lane=0;lane<lanes;++lane)threads.emplace_back([&,lane]{Random own{0xD1B54A32D192ED03ULL*(lane+1)+map};Ask(own,s,queries/lanes,part[lane]);});
    for(auto& t:threads)t.join();
    Results sum;for(const auto& p:part)for(std::size_t i=0;i<sum.size();++i){sum[i].asked+=p[i].asked;sum[i].phantom+=p[i].phantom;if(p[i].wrong&&!sum[i].wrong)sum[i].first=p[i].first;sum[i].wrong+=p[i].wrong;}
    good=Report(sum,false)&&good;std::cout.flush();
}
}
int main(int argc,char** argv){
    try{
        if(argc>=4){
            bool good=true;std::vector<unsigned> maps;
            for(int i=4;i<argc;++i)maps.push_back(static_cast<unsigned>(std::stoul(argv[i])));
            if(maps.empty())for(unsigned m=0;m<30;++m)maps.push_back(m);
            for(const auto m:maps)Prepared(argv[1],argv[2],std::stoull(argv[3]),m,good);
            return good?0:1;
        }
        Random r{12345};auto s=MadeUpLevel(r);
        Check(MoverRounds(r,s,300)>50,"nobody ever stood on a mover");
        Results results;Ask(r,s,60000,results);
        Check(Report(results,true),"the grid gives another answer");
        // A block moved in place inside the frame: the tail is walked until the next rebuild.
        s.collision_grid.DropTail();
        for(auto i=s.challenge.collision_base;i<s.collision_triangles.size();++i){auto& t=s.collision_triangles[i];
            for(auto& p:t.vertices)p=AddVector(p,{3,0,2});t.minimum=AddVector(t.minimum,{3,0,2});t.maximum=AddVector(t.maximum,{3,0,2});}
        results={};Ask(r,s,10000,results);Check(Report(results,true),"moved tail");
        // A level triangle taken away in place and put back (SyncPropCollision).
        const auto places=s.collision_triangles;CollisionTriangle parked{};for(auto& v:parked.vertices)v={0,-1.0e6F,0};parked.minimum=parked.maximum=parked.vertices[0];
        s.collision_triangles[3]=parked;results={};Ask(r,s,10000,results,&places);Check(Report(results,true),"parked triangle");s.collision_triangles[3]=places[3];
        std::cout<<"PASS collision grid\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
