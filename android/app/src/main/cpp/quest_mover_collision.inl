// Collision of the moving brushes, kept between frames. Included by quest_scene.cpp after quest_mover_encroach.inl.
//
// A brush keeps its triangles in world space until its pose or its grid offset changes. The tail of the scene collision
// (RebuildChallengeCollision) copies only brushes that changed or whose place in the tail did, and Harry's "do I stand
// on this one" test looks at the triangles only when he is in the brush's box.
struct MoverCollision {
    struct Body {
        std::array<float,17> pose{};  // placement, pose and grid offset the triangles were built for
        std::size_t authored=0,first=std::numeric_limits<std::size_t>::max();  // first: where the tail already holds them
        bool built=false;
        std::vector<CollisionTriangle> posed;
        collision::CollisionGrid<CollisionTriangle>::Run bounds{},floors{};  // all of them; those one can stand on
    };
    std::vector<Body> bodies;
    void Forget(){for(auto& b:bodies)b.first=std::numeric_limits<std::size_t>::max();}  // somebody else wrote the tail
};
inline const MoverCollision::Body& PoseMover(MoverCollision::Body& body,const DoorDraw& door,const std::vector<CollisionTriangle>& authored){
    const auto& p=door.placement;const auto& k=door.motion.pose;const auto& g=door.grid_offset;
    const std::array<float,17> pose{p.pivot_scene[0],p.pivot_scene[1],p.pivot_scene[2],p.base_rotation_units[0],p.base_rotation_units[1],
        p.base_rotation_units[2],p.player_yaw,k.offset_unreal[0],k.offset_unreal[1],k.offset_unreal[2],
        k.rotation_units[0],k.rotation_units[1],k.rotation_units[2],g[0],g[1],g[2],p.meters_per_unit};
    // Bytes, not values: -0 and 0 may give another sign in a sum.
    if(body.built&&body.authored==authored.size()&&std::memcmp(pose.data(),body.pose.data(),sizeof pose)==0)return body;
    body.pose=pose;body.authored=authored.size();body.first=std::numeric_limits<std::size_t>::max();body.built=true;
    body.posed=PosedMoverTriangles(door,authored);
    constexpr float none=std::numeric_limits<float>::infinity();
    body.bounds={0,body.posed.size(),{none,none,none},{-none,-none,-none}};body.floors=body.bounds;
    for(const auto& t:body.posed){
        collision::CollisionGrid<CollisionTriangle>::Widen(body.bounds,t);
        if(std::abs(t.normal[1])>=kWalkableNormalY)collision::CollisionGrid<CollisionTriangle>::Widen(body.floors,t);
    }
    return body;
}
// The mover part of RebuildChallengeCollision: the same triangles in the same order from `base` on. Returns their end.
inline std::size_t RebuildMoverTail(std::vector<DoorDraw>& doors,const std::vector<std::vector<CollisionTriangle>>& authored,
    std::size_t base,MoverCollision& movers,std::vector<CollisionTriangle>& all){
    const auto count=std::min(doors.size(),authored.size());movers.bodies.resize(count);
    std::size_t end=base;
    for(std::size_t i=0;i<count;++i){
        auto& door=doors[i];auto& body=movers.bodies[i];
        door.collision_first=end;door.collision_count=0;
        if((door.grid&&door.grid_physics.retired)||door.passable||door.encroach_ghost){  // ghost: ME_IgnoreWhenEncroach through Harry
            body.first=std::numeric_limits<std::size_t>::max();continue;}
        PoseMover(body,door,authored[i]);
        door.collision_count=body.posed.size();
        if(body.first!=end||end+door.collision_count>all.size()){
            if(all.size()<end+door.collision_count)all.resize(end+door.collision_count);
            std::ranges::copy(body.posed,all.begin()+static_cast<std::ptrdiff_t>(end));body.first=end;
        }
        end+=door.collision_count;
    }
    return end;
}
// Whether Harry stands on the brush at the pose it has now (AdvanceChallenge, before the brush moves). `underside`: the
// height a grid block must be met above, asked for only when he is in the block's box.
template<class Underside>
bool StandsOnMover(MoverCollision::Body& body,const DoorDraw& d,const std::vector<CollisionTriangle>& authored,const std::array<float,3>& at,
    const Underside& underside){
    const float foot=at[1]-kPlayerCapsuleHalfHeightMeters;
    PoseMover(body,d,authored);
    constexpr float side=kPlayerCapsuleRadiusMeters+.01F;  // the reach of CollisionTriangleSupportHeightAtXZ
    if(at[0]<body.floors.low[0]-side||at[0]>body.floors.high[0]+side||at[2]<body.floors.low[2]-side||at[2]>body.floors.high[2]+side||
       foot<body.floors.low[1]-side-.07F||foot>body.floors.high[1]+.08F)return false;
    const float under=d.grid?underside():-std::numeric_limits<float>::infinity();
    bool from_below=false;  // only a face that looks down is level with his feet
    for(const auto& t:body.posed){
        float floor=0;
        if(CollisionTriangleSupportHeightAtXZ(t,at[0],at[2],&floor)&&std::abs(floor-foot)<.06F&&t.vertices[0][1]>under){
            if(d.grid||t.normal[1]>0)return true;
            from_below=true;
        }
    }
    return from_below&&!InsideMover(body.posed,at);  // some tops are authored face down
}
static_assert(kWalkableNormalY>=collision::kLineNormalY);
// Indexes the level's own triangles once, then the tail that was just rebuilt.
template<class SceneState>
void IndexSceneCollision(SceneState& s,bool movers_known){
    auto& grid=s.collision_grid;const auto& all=s.collision_triangles;
    const auto level=s.challenge.collision_base>0?std::min(s.challenge.collision_base,all.size()):all.size();
    if(!grid.Built(all,level)&&!grid.Build(all,level))return;
    grid.BeginTail();
    if(movers_known)for(std::size_t i=0;i<s.mover_collision.bodies.size();++i){
        auto run=s.mover_collision.bodies[i].bounds;run.first=s.doors[i].collision_first;run.count=s.doors[i].collision_count;grid.AddRun(run);}
    grid.AddRest();
}
// The scene collision is searched through the grid while this lives. Everything outside such a scope walks the level.
template<class SceneState>
[[nodiscard]] collision::CollisionGridScope<CollisionTriangle> UseCollisionGrid(const SceneState& s){
    return {s.collision_grid,HPVR_PERF_SWITCH("grid",1)!=0};
}
