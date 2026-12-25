// Snapes_Office (campaign map 29) scene glue. The portable parts live
// in src/quest (hpvr/quest_snapes_office.h: level check, bean barrage, screen
// fade; hpvr/quest_frontend_flow.h: the FEBook.EndGame flow). Include inside
// hpvr::quest's anonymous namespace after the core scene helpers
// (ActorLocalPosition, RotateYaw, CollisionTriangleHeightAtXZ, BeanDraw).

struct EndingScene {
    bool active=false;
    ending::EndingLevel level;
    ending::BeanBarrage barrage;
    flow::FrontendFlow flow;                     // book 16 -> folio -> credits -> MAIN
    hpvr_hp1_player_start_report start{};
    float yaw=0;
    std::map<std::int32_t,std::size_t> bean_mesh; // spawner -> cooked BeanDraw (the castle-rewards SpawnThingy bean)
    spawn_visuals::FloorProbe floor;             // memoised probe over the scene collision
    spawn_visuals::WallProbe wall;               // the office walls and cabinets (non-walkable triangles)
    std::optional<unsigned> bounce_sound;        // HPSounds.Magic_sfx.bean_bounce in the gameplay cache
    bool campaign_marked=false;
    std::array<float,3> listener{};              // cutscene camera (scene metres): mover cues and bean bounces
    bool listener_valid=false;
    std::uint32_t seed=0;                        // barrage Rand(64) seed (census hash): a replay re-rolls the same beans
};

// Fresh-map state of the ending: no beans, the level-load fade, flow idle,
// campaign not yet marked. LoadEndingScene and the in-place Continue
// (RestoreTransferredProgress with an empty world bank) both start here.
inline void ResetEndingReplay(EndingScene& e){
    e.barrage.Load(e.level,e.seed);
    e.flow={};e.campaign_marked=false;e.listener_valid=false;
}

// The slot of an ending row only ever holds the arrival autosave (SaveCheckpoint is a no-op
// there and TravelProgress clears the banks), so a restore with empty banks is a replay. It
// parses the fresh-map snapshot (challenge_initial_checkpoint, taken when the map was adopted):
// CutScene2 (bPlayOnce), the bTriggerOnceOnly cabinet doors, SnapeDoor/BeanEverest and the
// casts' cutscene offsets all return to their first-viewing start.
inline bool EndingReplayUsesInitialBanks(unsigned map_id,const ProgressSave& progress,bool initial_valid){
    return HasEndingScene(map_id)&&initial_valid&&progress.graph_state.empty()&&progress.world_state.empty();
}
// The row has no objective panel, so BeginLevel sets quest_stage 1 and remembers CutScene1 one tick
// before the arrival autosave is written. A replay starts with neither, or no scene starts and Harry stands in a dead office
// (older saves have the same state).
inline void PrepareEndingReplay(ProgressSave& progress){progress.quest_stage=0;progress.activated_events.clear();}
// FrontAction::Continue: an ending row reloads the level even when it is the loaded map (as
// retail Continue loads the saved level), so a replay never inherits the first viewing's
// cutscene, animation or mover state. Other rows restore the loaded map in place.
inline bool ContinueReloadsLevel(unsigned loaded_map,const ProgressSave& progress){
    return progress.map_id!=loaded_map||HasEndingScene(loaded_map);
}

// Unreal units -> the scene's local metres (the ActorLocalPosition convention).
inline std::array<float,3> EndingToScene(const EndingScene& e,const spawn_visuals::Vec3& u){
    return RotateYaw({u[1]*kMetersPerUnrealUnit-e.start.position_m[0],u[2]*kMetersPerUnrealUnit-e.start.position_m[1],
        -u[0]*kMetersPerUnrealUnit-e.start.position_m[2]},e.yaw);
}
inline spawn_visuals::Vec3 EndingToUnreal(const EndingScene& e,const std::array<float,3>& local){
    const auto p=RotateYaw(local,-e.yaw);
    return {-(p[2]+e.start.position_m[2])/kMetersPerUnrealUnit,(p[0]+e.start.position_m[0])/kMetersPerUnrealUnit,
        (p[1]+e.start.position_m[1])/kMetersPerUnrealUnit};
}
// The ending frame as one rotation: the probes convert points without building an EndingScene
// (std::map, std::function members) per call.
struct EndingFrame {
    std::array<float,3> origin{};float yaw=0;
    EndingFrame(const hpvr_hp1_player_start_report& start,float y):origin{start.position_m[0],start.position_m[1],start.position_m[2]},yaw(y){}
    // EndingToScene / the direction part of EndingToUnreal, without building an EndingScene.
    [[nodiscard]] std::array<float,3> ToScene(const spawn_visuals::Vec3& u) const {
        return RotateYaw({u[1]*kMetersPerUnrealUnit-origin[0],u[2]*kMetersPerUnrealUnit-origin[1],-u[0]*kMetersPerUnrealUnit-origin[2]},yaw);
    }
    [[nodiscard]] spawn_visuals::Vec3 DirectionToUnreal(const std::array<float,3>& d) const {
        const auto p=RotateYaw(d,-yaw);return {-p[2],p[0],p[1]};
    }
};
// The probes run at every 120 Hz step of each bean flight, inside the trigger frame.
// At load the triangles are binned into a 1 m XZ grid, so a probe tests only those of its few cells; every
// triangle is still tested exactly, so the answer is the full scan's (host test).
struct EndingTriangleGrid {
    std::vector<CollisionTriangle> triangles;
    float x0=0,z0=0,cell=1;int nx=0,nz=0;
    std::vector<std::uint32_t> first,index;  // cell c holds index[first[c]..first[c+1])
    [[nodiscard]] int CellX(float x) const {return std::clamp(static_cast<int>(std::floor((x-x0)/cell)),0,nx-1);}
    [[nodiscard]] int CellZ(float z) const {return std::clamp(static_cast<int>(std::floor((z-z0)/cell)),0,nz-1);}
    [[nodiscard]] std::size_t Cell(int x,int z) const {return static_cast<std::size_t>(z)*static_cast<std::size_t>(nx)+static_cast<std::size_t>(x);}
};
// `walkable`: the floors (|normal.y| >= kWalkableNormalY, as the floor scan took them); else the walls (normal.y below it).
inline std::shared_ptr<const EndingTriangleGrid> BuildEndingTriangleGrid(const std::vector<CollisionTriangle>& triangles,bool walkable){
    auto grid=std::make_shared<EndingTriangleGrid>();
    constexpr float kInf=std::numeric_limits<float>::infinity();
    std::array<float,2> lo{kInf,kInf},hi{-kInf,-kInf};
    for(const auto& t:triangles)if(walkable?std::abs(t.normal[1])>=kWalkableNormalY:t.normal[1]<kWalkableNormalY){
        grid->triangles.push_back(t);
        lo[0]=std::min(lo[0],t.minimum[0]);lo[1]=std::min(lo[1],t.minimum[2]);hi[0]=std::max(hi[0],t.maximum[0]);hi[1]=std::max(hi[1],t.maximum[2]);
    }
    if(grid->triangles.empty()||!std::isfinite(lo[0])||!std::isfinite(lo[1])||!std::isfinite(hi[0])||!std::isfinite(hi[1]))return grid;
    // 1 m cells, coarser if the map is very wide (at most 256 x 256 cells).
    grid->cell=std::max(1.0F,std::max(hi[0]-lo[0],hi[1]-lo[1])/256.0F);
    grid->x0=lo[0];grid->z0=lo[1];
    grid->nx=std::max(1,static_cast<int>(std::floor((hi[0]-lo[0])/grid->cell))+1);
    grid->nz=std::max(1,static_cast<int>(std::floor((hi[1]-lo[1])/grid->cell))+1);
    const auto cells=static_cast<std::size_t>(grid->nx)*static_cast<std::size_t>(grid->nz);
    grid->first.assign(cells+1,0);
    const auto each=[&](const CollisionTriangle& t,const auto& visit){
        for(int z=grid->CellZ(t.minimum[2]);z<=grid->CellZ(t.maximum[2]);++z)
            for(int x=grid->CellX(t.minimum[0]);x<=grid->CellX(t.maximum[0]);++x)visit(grid->Cell(x,z));
    };
    for(const auto& t:grid->triangles)each(t,[&](std::size_t c){++grid->first[c+1];});
    for(std::size_t c=0;c<cells;++c)grid->first[c+1]+=grid->first[c];
    grid->index.resize(grid->first[cells]);
    auto fill=grid->first;
    for(std::uint32_t i=0;i<grid->triangles.size();++i)each(grid->triangles[i],[&](std::size_t c){grid->index[fill[c]++]=i;});
    return grid;
}
// Highest walkable collision triangle at or below an Unreal point (Unreal Z).
inline spawn_visuals::FloorProbe EndingFloorProbe(const EndingScene& e,const std::vector<CollisionTriangle>* triangles){
    if(!triangles)return {};
    return ending::CachedFloorProbe([frame=EndingFrame(e.start,e.yaw),grid=BuildEndingTriangleGrid(*triangles,true)](const spawn_visuals::Vec3& u)->std::optional<float>{
        if(grid->triangles.empty())return std::nullopt;
        const auto scene=frame.ToScene(u);
        float best=-std::numeric_limits<float>::infinity();
        const auto c=grid->Cell(grid->CellX(scene[0]),grid->CellZ(scene[2]));
        for(auto i=grid->first[c];i<grid->first[c+1];++i){
            const auto& t=grid->triangles[grid->index[i]];
            float height=0;
            if(CollisionTriangleHeightAtXZ(t,scene[0],scene[2],&height)&&height<=scene[1]+1e-3F)best=std::max(best,height);
        }
        if(!std::isfinite(best))return std::nullopt;
        return (best+frame.origin[1])/kMetersPerUnrealUnit;  // EndingToUnreal(..)[2]: the yaw turns about the up axis
    });
}

// The first wall the scene-metre segment a->b crosses: fraction along it and the two-sided normal facing a.
inline bool EndingWallCross(const CollisionTriangle& t,const std::array<float,3>& a,const std::array<float,3>& d,float& best,std::array<float,3>& normal){
    const auto e1=SubtractVector(t.vertices[1],t.vertices[0]),e2=SubtractVector(t.vertices[2],t.vertices[0]);
    const auto cross=CrossVector(d,e2);const float det=DotVector(e1,cross);
    if(std::abs(det)<1e-10F)return false;
    const auto rel=SubtractVector(a,t.vertices[0]);
    const float u=DotVector(rel,cross)/det;if(u<0||u>1)return false;
    const auto q=CrossVector(rel,e1);const float v=DotVector(d,q)/det;if(v<0||u+v>1)return false;
    const float f=DotVector(e2,q)/det;if(f<0||f>1||f>=best)return false;
    best=f;normal=DotVector(t.normal,d)<0?t.normal:ScaleVector(t.normal,-1);  // two-sided: the normal faces the bean
    return true;
}
// Every non-walkable collision triangle as a wall for the barrage beans
// (Unreal units in and out). The walls (6945 of map 29's 8504 triangles) are binned once at load and a
// bean step tests only the walls of its one to four cells.
inline spawn_visuals::WallProbe EndingWallProbe(const EndingScene& e,const std::vector<CollisionTriangle>& triangles){
    const auto grid=BuildEndingTriangleGrid(triangles,false);
    const EndingFrame frame(e.start,e.yaw);
    return [grid,frame](const spawn_visuals::Vec3& from_u,const spawn_visuals::Vec3& to_u)->std::optional<spawn_visuals::WallHit>{
        if(grid->triangles.empty())return std::nullopt;
        const auto a=frame.ToScene(from_u),b=frame.ToScene(to_u);
        const auto d=SubtractVector(b,a);
        std::array<float,3> lo{},hi{};for(unsigned k=0;k<3;++k){lo[k]=std::min(a[k],b[k]);hi[k]=std::max(a[k],b[k]);}
        if(!(hi[0]>=grid->x0&&hi[2]>=grid->z0&&lo[0]<=grid->x0+grid->cell*grid->nx&&lo[2]<=grid->z0+grid->cell*grid->nz))return std::nullopt;
        float best=2;std::array<float,3> normal{};
        for(int z=grid->CellZ(lo[2]);z<=grid->CellZ(hi[2]);++z)for(int x=grid->CellX(lo[0]);x<=grid->CellX(hi[0]);++x){
            const auto c=grid->Cell(x,z);
            for(auto i=grid->first[c];i<grid->first[c+1];++i){  // a wall in two cells is tested twice: same answer
                const auto& t=grid->triangles[grid->index[i]];
                if(t.maximum[0]<lo[0]||t.minimum[0]>hi[0]||t.maximum[1]<lo[1]||t.minimum[1]>hi[1]||t.maximum[2]<lo[2]||t.minimum[2]>hi[2])continue;
                (void)EndingWallCross(t,a,d,best,normal);
            }
        }
        if(best>1)return std::nullopt;
        spawn_visuals::WallHit hit;hit.fraction=best;hit.normal=frame.DirectionToUnreal(normal);
        const float length=std::sqrt(hit.normal[0]*hit.normal[0]+hit.normal[1]*hit.normal[1]+hit.normal[2]*hit.normal[2]);
        if(!(length>1e-6F))return std::nullopt;
        for(auto& c:hit.normal)c/=length;
        return hit;
    };
}

// Validates the census and binds every bean spawner to its cooked bean mesh.
bool LoadEndingScene(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<BeanDraw>& beans,const std::vector<CollisionTriangle>* collision,EndingScene& out,std::string* error){
    EndingScene e;e.start=start;e.yaw=yaw;
    if(!ending::LoadEndingLevel(census,e.level,error))return false;
    for(const auto& s:e.level.beans){
        // quest_scene.cpp cooks one kMapCastleRewards bean per SpawnThingy as 0x30000000+spawner.
        const auto mesh=std::ranges::find(beans,0x30000000+s.actor,&BeanDraw::actor_reference);
        if(mesh==beans.end()){if(error)*error="bean spawner "+std::to_string(s.actor)+" has no cooked bean mesh";return false;}
        e.bean_mesh[s.actor]=static_cast<std::size_t>(mesh-beans.begin());
    }
    e.seed=2166136261U;for(const auto& a:census.actors)e.seed=(e.seed^static_cast<std::uint32_t>(a.actor_reference))*16777619U;
    ResetEndingReplay(e);
    if(collision){e.floor=EndingFloorProbe(e,collision);e.wall=EndingWallProbe(e,*collision);}  // wall
    e.active=true;out=std::move(e);return true;
}
// MapEventGraph actor_trigger of a SpawnThingy: one more bean (every trigger).
bool EndingActorTrigger(EndingScene& e,std::int32_t reference){
    return e.active&&e.barrage.Trigger(reference,e.floor,e.wall?&e.wall:nullptr);
}
// Model matrix of a flying bean: its cooked mesh is centred on the origin.
inline Matrix4 EndingBeanModel(const EndingScene& e,const ending::BeanFlight& bean){
    const auto p=EndingToScene(e,bean.Position());
    const float angle=e.yaw+kTau*.5F-static_cast<float>(bean.Yaw())*kTau/65536.0F,c=std::cos(angle),s=std::sin(angle);
    return {c,0,-s,0,0,1,0,0,s,0,c,0,p[0],p[1],p[2],1};
}
// CutScene1's Harry track ends `Capture`, `Waitfor CutEnd` and nothing in the
// scene cues CutEnd: in retail the triggered CutScene2 takes the casts over.
// True when every unfinished track waits for a cue that no unfinished track
// of the scene can still send (the scene can only end by being replaced).
bool CutsceneOnlyStuckWaits(const IntroCutscene& scene){
    std::vector<std::string> waits;
    for(const auto& t:scene.tracks){
        if(t.finished)continue;
        if(t.waiting_for.empty())return false;
        waits.push_back(dialogue::CueKey(t.waiting_for));
    }
    if(waits.empty())return false;
    for(const auto& t:scene.tracks){
        if(t.finished)continue;
        for(auto i=t.next_command;i<t.commands.size();++i){
            const auto line=AsciiFold(t.commands[i]);
            if(line.starts_with("cue ")&&std::ranges::find(waits,dialogue::CueKey(line.substr(4)))!=waits.end())return false;
        }
    }
    return true;
}
