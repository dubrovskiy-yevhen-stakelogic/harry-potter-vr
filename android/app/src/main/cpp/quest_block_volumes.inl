// Engine.BlockAll / BlockPlayer as analytic player blockers for
// the maps whose own controller does not load them. Included by quest_scene.cpp
// after quest_charms_scene.inl (LoadMoverAttachments) and quest_challenge_scene.inl
// (MoverPoint). The shapes and the solver are in hpvr/quest_block_volumes.h.
//
// Who owns the volumes on the other rows: 6, 7, 12 and 15 the creature director;
// 8, 10, 16 (BlockAll) and 18 the triangle fences (AppendBlockAllFences), which
// their patrols collide with too; 9 and 26 blockers::; 13 and 21 the Quidditch
// match; 19 and 20 the troll chapter; 24, 25 and 27 Fluffy, the snare room and
// the chess board. 29 has none.
inline constexpr block_volumes::Body kHarryBlockBody{kPlayerCapsuleRadiusMeters,kPlayerCapsuleHalfHeightMeters};

// Scene direction of an Unreal vector (ActorLocalPosition without the origin).
std::array<float,3> SceneDirection(const std::array<float,3>& v,float yaw){return RotateYaw({v[1],v[2],-v[0]},yaw);}

std::optional<std::vector<block_volumes::Volume>> LoadBlockVolumes(const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,bool block_alls=true){
    if(census.status!=wand::Hp1ProfileStatus::ok)return std::nullopt;
    std::vector<block_volumes::Volume> volumes;
    const auto attachments=LoadMoverAttachments(census);
    for(const auto& a:census.actors){
        const bool all=block_volumes::IsBlockAll(a.qualified_class_name);
        if((!all||!block_alls)&&!block_volumes::IsBlockPlayer(a.qualified_class_name))continue;
        const auto shape=block_volumes::ReadShape(a);
        if(!shape.blocks_players)continue;
        if(!a.location_serialized||!block_volumes::ValidShape(shape)){
            HPVR_LOGE("[hpvr.quest.blockvolumes] status=REJECTED actor=%d object=%s",a.actor_reference,a.object_name.c_str());return std::nullopt;}
        block_volumes::Volume v;v.actor=a.actor_reference;v.box=shape.box();v.block_all=all;
        v.center=v.authored_center=ActorLocalPosition(a,start,yaw);
        v.half={shape.radius*kMetersPerUnrealUnit,shape.width*kMetersPerUnrealUnit,shape.height*kMetersPerUnrealUnit};
        const auto axes=block_volumes::RotatorAxes(shape.type?a.rotation_units:std::array<std::int32_t,3>{});
        for(unsigned k=0;k<3;++k)v.axes[k]=v.authored_axes[k]=SceneDirection(axes[k],yaw);
        // Actor.SetBase refuses nothing, but only a bStatic=False child moves with its mover.
        if(const auto mover=attachments.find(a.actor_reference);shape.movable&&mover!=attachments.end())v.carrier=mover->second;
        volumes.push_back(v);
    }
    return volumes;
}
// Carried volumes follow their mover rigidly (Mover.AttachTag -> SetBase).
void PoseBlockVolumes(std::vector<block_volumes::Volume>& volumes,const std::vector<DoorDraw>& doors){
    for(auto& v:volumes){
        if(!v.carrier)continue;
        const auto door=std::ranges::find(doors,v.carrier,&DoorDraw::actor_reference);if(door==doors.end())continue;
        v.center=MoverPoint(*door,v.authored_center);
        for(unsigned k=0;k<3;++k)
            v.axes[k]=SubtractVector(MoverPoint(*door,AddVector(v.authored_center,v.authored_axes[k])),v.center);
    }
}
void ReportBlockVolumes(const std::vector<block_volumes::Volume>& volumes,const std::vector<DoorDraw>& doors,unsigned map_id){
    unsigned boxes=0,carried=0,lost=0,players=0;
    for(const auto& v:volumes){
        boxes+=v.box;players+=!v.block_all;if(!v.carrier)continue;
        ++carried;lost+=std::ranges::find(doors,v.carrier,&DoorDraw::actor_reference)==doors.end();
    }
    HPVR_LOGI("[hpvr.quest.blockvolumes] status=LOADED map=%u volumes=%zu boxes=%u block_player=%u carried=%u carrier_missing=%u",
        map_id,volumes.size(),boxes,players,carried,lost);
}
// The triangles LoadChallengeProps appended for one breakable prop. The map's
// static collision is indexed (collision_base, spell floors), so a destroyed
// prop's run is parked out of reach in place instead of being erased.
struct PropCollisionRun {
    std::int32_t reference=0;
    std::size_t first=0;
    std::vector<CollisionTriangle> triangles;
    bool removed=false;
};
std::vector<PropCollisionRun> BindPropCollision(std::string_view class_name,const std::vector<ChallengeProp>& props,
    const std::vector<GpuVertex>& vertices,const std::vector<CollisionTriangle>& collision){
    std::vector<PropCollisionRun> runs;
    const auto same=[](const CollisionTriangle& a,const CollisionTriangle& b){return a.vertices==b.vertices;};
    for(const auto& prop:props){
        if(prop.name!=class_name||prop.first>vertices.size()||prop.count>vertices.size()-prop.first)continue;
        const std::vector<GpuVertex> mesh(vertices.begin()+prop.first,vertices.begin()+prop.first+prop.count);
        PropCollisionRun run;run.reference=prop.reference;run.triangles=BuildCollisionTriangles(mesh,prop.count);
        if(run.triangles.empty())continue;
        const auto at=std::search(collision.begin(),collision.end(),run.triangles.begin(),run.triangles.end(),same);
        if(at==collision.end())continue;
        run.first=static_cast<std::size_t>(at-collision.begin());runs.push_back(std::move(run));
    }
    return runs;
}
template<class Destroyed>
unsigned SyncPropCollision(std::vector<PropCollisionRun>& runs,std::vector<CollisionTriangle>& collision,Destroyed destroyed){
    unsigned changed=0;
    for(auto& run:runs){
        const bool gone=destroyed(run.reference);
        if(gone==run.removed||run.first+run.triangles.size()>collision.size())continue;
        run.removed=gone;++changed;
        CollisionTriangle parked{};
        for(auto& v:parked.vertices)v={0,-1.0e6F,0};
        parked.minimum=parked.maximum=parked.vertices[0];
        for(std::size_t i=0;i<run.triangles.size();++i)collision[run.first+i]=gone?parked:run.triangles[i];
    }
    return changed;
}
// BeginClimb finds ledges in the world geometry. A mantle must not lead through
// or into an invisible wall; a rejected one leaves the player on his feet.
bool ClimbClearOfVolumes(const std::vector<block_volumes::Volume>& volumes,ClimbMotion& climb){
    const auto middle=ScaleVector(AddVector(climb.corner,climb.target),.5F);
    if(volumes.empty()||(block_volumes::Entered(volumes,kHarryBlockBody,climb.start,climb.corner)<0&&
        block_volumes::Entered(volumes,kHarryBlockBody,climb.corner,middle)<0&&
        block_volumes::Entered(volumes,kHarryBlockBody,climb.corner,climb.target)<0))return true;
    climb={};return false;
}
// Movers with MoverEncroachType ME_CrushWhenEncroach (19 on 6 maps):
// Engine.Mover.EncroachingOn kills the pawn (KilledBy) that cannot be pushed out of the way.
std::vector<std::int32_t> CrushMovers(const wand::Hp1ActorVisualCensus& census){
    std::vector<std::int32_t> result;
    for(const auto& a:census.actors){
        if(AsciiFold(a.qualified_class_name).find("mover")==std::string::npos)continue;
        for(const auto& p:a.serialized_properties)
            if(AsciiFold(p.name)=="moverencroachtype"&&p.value.size()==1&&p.value[0]==2){result.push_back(a.actor_reference);break;}
    }
    return result;
}
enum class Encroach{clear,pushed,crushed};
// `mover`: its triangles in the new pose, `all`: the collision of the level with it. A body the
// mover meets from the side steps out by at most 35 cm; one with no room, or under it, is crushed.
Encroach EncroachBody(const std::vector<CollisionTriangle>& mover,const std::vector<CollisionTriangle>& all,
                      const std::array<float,3>& body,std::array<float,3>* push){
    WallContact hit;
    if(!OverlapsCollisionWall(mover,body,&hit)||hit.depth<=.05F)return Encroach::clear;
    std::array<float,3> out{};
    if(std::abs(hit.out[1])<.7F&&NormalizeVector({hit.out[0],0,hit.out[2]},&out))
        for(float d=.05F;d<=.351F;d+=.05F){
            *push=ScaleVector(out,d);if(!OverlapsCollisionWall(all,AddVector(body,*push)))return Encroach::pushed;}
    *push={};return Encroach::crushed;
}
// Surfaces Harry may climb (APawn::Mount, see BeginClimb): static world walls and those of the
// mover brushes, authored pose. `nearby` is the reused result of the last query.
struct MountWalls {
    struct Mover {std::size_t door=0;std::vector<CollisionTriangle> walls;};
    std::vector<CollisionTriangle> world,nearby;
    std::vector<Mover> movers;
};
std::vector<CollisionTriangle> MountableTriangles(const std::vector<GpuVertex>& vertices,std::size_t first,std::size_t count){
    std::vector<GpuVertex> flagged;
    for(std::size_t i=first;i+2<first+count&&i+2<vertices.size();i+=3)
        if(vertices[i].polygon_flags&kPolyMountable)flagged.insert(flagged.end(),vertices.begin()+i,vertices.begin()+i+3);
    auto walls=BuildCollisionTriangles(flagged,static_cast<std::uint32_t>(flagged.size()));
    std::erase_if(walls,[](const auto& t){return std::abs(t.normal[1])>=kWalkableNormalY;});
    return walls;
}
MountWalls BindMountWalls(const std::vector<GpuVertex>& vertices,std::size_t map_vertices,const std::vector<DoorDraw>& doors,unsigned map_id){
    MountWalls walls;walls.world=MountableTriangles(vertices,0,map_vertices);std::size_t moving=0;
    for(std::size_t i=0;i<doors.size();++i){
        auto own=MountableTriangles(vertices,doors[i].first_vertex,doors[i].vertex_count);
        if(own.empty())continue;
        moving+=own.size();walls.movers.push_back({i,std::move(own)});
    }
    HPVR_LOGI("[hpvr.quest.climb] status=MOUNT_SURFACES map=%u world=%zu movers=%zu mover_triangles=%zu",
        map_id,walls.world.size(),walls.movers.size(),moving);
    return walls;
}
const std::vector<CollisionTriangle>& NearMountWalls(MountWalls& walls,const std::vector<DoorDraw>& doors,const std::array<float,3>& at){
    constexpr float kReach=1.2F,kHigh=3.2F;  // the 0.76 m landing search and the 96.5 uu rise
    const auto close=[&](const CollisionTriangle& t){return t.minimum[0]<=at[0]+kReach&&t.maximum[0]>=at[0]-kReach&&
        t.minimum[2]<=at[2]+kReach&&t.maximum[2]>=at[2]-kReach&&t.minimum[1]<=at[1]+kHigh&&t.maximum[1]>=at[1]-kHigh;};
    walls.nearby.clear();
    for(const auto& t:walls.world)if(close(t))walls.nearby.push_back(t);
    for(const auto& mover:walls.movers){
        if(mover.door>=doors.size()||doors[mover.door].passable||(doors[mover.door].grid&&doors[mover.door].grid_physics.retired))continue;
        for(auto t:mover.walls){
            for(auto& v:t.vertices)v=MoverPoint(doors[mover.door],v);
            t.minimum=t.maximum=t.vertices[0];
            for(unsigned j=1;j<3;++j)for(unsigned axis=0;axis<3;++axis){
                t.minimum[axis]=std::min(t.minimum[axis],t.vertices[j][axis]);t.maximum[axis]=std::max(t.maximum[axis],t.vertices[j][axis]);}
            if(close(t))walls.nearby.push_back(t);
        }
    }
    return walls.nearby;
}
