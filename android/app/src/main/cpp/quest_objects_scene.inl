// Objects and cast members the retail renderer draws and the port left out.
// Included by quest_scene.cpp before the prop, mover, cast and pickup loaders.

// Placement of every mesh is quest_authored_pose.h: Mesh.Origin on Location, whole rotation.
// A clip that moves a one-bone mesh as a whole (the finale columns' `teeter` and `fall`).
// Frames are 3x4 matrices (columns, then translation) in LoadStaticMesh's raw {y,z,x} metre
// frame, already carried through the mesh's own serialized Scale.
std::array<float,3> CrossVector(const std::array<float,3>& left,const std::array<float,3>& right);  // quest_scene.cpp, further down
struct RigidClip {float seconds=0;std::vector<std::array<float,12>> frames;std::array<float,3> pivot{};};  // pivot: Mesh.Origin times Mesh.Scale
inline std::array<float,3> RigidClipPoint(const wand::Hp1BspVector& p){return {p.y*kMetersPerUnrealUnit,p.z*kMetersPerUnrealUnit,p.x*kMetersPerUnrealUnit};}
inline bool LoadRigidClip(const std::filesystem::path& package,std::string_view mesh_name,std::string_view clip,RigidClip& out){
    const auto table=wand::inspect_hp1_package_link_table(package);
    const auto entry=std::ranges::find_if(table.exports,[&](const auto& e){return !e.object_path.empty()&&
        AsciiFold(e.object_path.back())==mesh_name&&AsciiFold(e.qualified_class_name).ends_with("skeletalmesh");});
    if(table.status!=wand::Hp1ProfileStatus::ok||entry==table.exports.end())return false;
    const auto skin=wand::load_hp1_skeletal_skin(package,entry->reference);
    if(skin.status!=wand::Hp1ProfileStatus::ok||skin.bones.size()!=1||skin.points.size()<4)return false;
    const auto animation=wand::load_hp1_animation(package,skin.census.animation_reference);
    if(animation.status!=wand::Hp1ProfileStatus::ok)return false;
    const auto sequence=std::ranges::find_if(animation.sequences,[&](const auto& s){return AsciiFold(s.name)==clip;});
    if(sequence==animation.sequences.end()||sequence->frame_count<2||sequence->frame_count>256)return false;
    const auto index=static_cast<std::size_t>(sequence-animation.sequences.begin());
    // Three points far apart span the mesh; their images give the rigid motion.
    std::size_t b=0,c=0;float best=0;
    for(std::size_t i=1;i<skin.points.size();++i){const auto d=SubtractVector(RigidClipPoint(skin.points[i]),RigidClipPoint(skin.points[0]));
        if(const float l=DotVector(d,d);l>best){best=l;b=i;}}
    best=0;
    for(std::size_t i=1;i<skin.points.size();++i){const auto n=CrossVector(SubtractVector(RigidClipPoint(skin.points[b]),RigidClipPoint(skin.points[0])),
            SubtractVector(RigidClipPoint(skin.points[i]),RigidClipPoint(skin.points[0])));
        if(const float l=DotVector(n,n);l>best){best=l;c=i;}}
    if(!b||!c)return false;
    const auto basis=[&](const std::vector<wand::Hp1BspVector>& p,std::array<std::array<float,3>,3>& e){
        const auto a=RigidClipPoint(p[0]),u=SubtractVector(RigidClipPoint(p[b]),a);
        if(!NormalizeVector(u,&e[0])||!NormalizeVector(CrossVector(u,SubtractVector(RigidClipPoint(p[c]),a)),&e[2]))return false;
        e[1]=CrossVector(e[2],e[0]);return true;};
    std::array<std::array<float,3>,3> rest{};if(!basis(skin.points,rest))return false;
    const std::array<float,3> scale{skin.census.mesh_scale.y,skin.census.mesh_scale.z,skin.census.mesh_scale.x};
    if(!std::ranges::all_of(scale,[](float v){return std::isfinite(v)&&v>0;}))return false;
    RigidClip result;result.seconds=animation.moves.at(index).track_time;
    result.pivot=RigidClipPoint(skin.census.mesh_origin);
    for(unsigned axis=0;axis<3;++axis)result.pivot[axis]*=scale[axis];
    for(std::int32_t frame=0;frame<sequence->frame_count;++frame){
        const auto pose=wand::sample_hp1_skeletal_animation(skin,animation,index,result.seconds*float(frame)/float(sequence->frame_count),false);
        std::array<std::array<float,3>,3> moved{};
        if(pose.status!=wand::Hp1ProfileStatus::ok||pose.points.size()!=skin.points.size()||!basis(pose.points,moved))return false;
        std::array<float,12> m{};
        for(unsigned column=0;column<3;++column)for(unsigned row=0;row<3;++row)
            for(unsigned k=0;k<3;++k)m[column*3+row]+=moved[k][row]*rest[k][column];
        const auto p=RigidClipPoint(skin.points[0]),q=RigidClipPoint(pose.points[0]);
        for(unsigned row=0;row<3;++row)m[9+row]=(q[row]-(m[row]*p[0]+m[3+row]*p[1]+m[6+row]*p[2]))*scale[row];
        for(unsigned column=0;column<3;++column)for(unsigned row=0;row<3;++row)m[column*3+row]*=scale[row]/scale[column];
        result.frames.push_back(m);
    }
    out=std::move(result);return true;
}
inline std::array<float,12> RigidClipFrame(const RigidClip& clip,float u){
    const float at=std::clamp(u,0.F,1.F)*float(clip.frames.size()-1);
    const auto first=std::min(static_cast<std::size_t>(at),clip.frames.size()-1),second=std::min(first+1,clip.frames.size()-1);
    const float mix=at-float(first);std::array<float,12> f{};
    for(unsigned i=0;i<12;++i)f[i]=clip.frames[first][i]+(clip.frames[second][i]-clip.frames[first][i])*mix;
    return f;
}
// Model matrix for a prop baked at RotateYaw(point,angle)+base in clip pose `f`, then `offset`.
inline Matrix4 RigidClipModel(const std::array<float,12>& f,const std::array<float,3>& base,float angle,const std::array<float,3>& offset){
    const auto apply=[&](const std::array<float,3>& p){const auto raw=RotateYaw(p,-angle);std::array<float,3> r{};
        for(unsigned row=0;row<3;++row)r[row]=f[row]*raw[0]+f[3+row]*raw[1]+f[6+row]*raw[2];return RotateYaw(r,angle);};
    const auto x=apply({1,0,0}),y=apply({0,1,0}),z=apply({0,0,1}),shift=RotateYaw({f[9],f[10],f[11]},angle);
    Matrix4 m{x[0],x[1],x[2],0,y[0],y[1],y[2],0,z[0],z[1],z[2],0,0,0,0,1};
    for(unsigned i=0;i<3;++i)m[12+i]=base[i]+shift[i]+offset[i]-(x[i]*base[0]+y[i]*base[1]+z[i]*base[2]);
    return m;
}
// HProps.PadLock.Trigger: a bHidden lock only appears on the first Trigger (the door shuts
// behind Harry) and unlocks on the next one. Both steps are plain progress events.
inline constexpr std::string_view kHiddenPadlock="hprops.padlock.hidden";
inline constexpr std::int32_t kPadlockOpened=50000;  // added to the actor reference
// The hidden locks of a map as copies of its first visible one (same class mesh).
inline std::vector<wand::Hp1CharacterActor> HiddenPadlocks(const std::vector<wand::Hp1CharacterActor>& drawn,const wand::Hp1ActorVisualCensus& census){
    std::vector<wand::Hp1CharacterActor> out;
    const auto model=std::ranges::find_if(drawn,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hprops.padlock";});
    if(model==drawn.end())return out;
    for(const auto& a:census.actors)if(a.hidden_serialized&&a.hidden&&a.location_serialized&&AsciiFold(a.qualified_class_name)=="hprops.padlock"&&
        std::ranges::none_of(drawn,[&](const auto& d){return d.actor_reference==a.actor_reference;})){
        auto lock=*model;lock.actor_reference=a.actor_reference;lock.object_name=a.object_name;lock.location_unreal=a.location_unreal;
        lock.rotation_units=a.rotation_units;lock.draw_scale=a.draw_scale_serialized?a.draw_scale:1.F;out.push_back(std::move(lock));
    }
    return out;
}
// The folded HProps class a SpawnThingy spawns as plain scenery, empty for pickups and effects.
inline std::string FinalePropSpawnClass(const wand::Hp1ActorVisual& a){
    if(AsciiFold(a.qualified_class_name)!="hpbase.spawnthingy")return {};
    for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)=="spawnclass"&&!p.object_path.empty()){
        const auto name=AsciiFold(p.object_path.back());if(name=="sorcerersstone")return name;}
    return {};
}

// Brush scale of a Mover (MainScale before, PostScale after the actor rotation).
struct MoverScale {std::array<float,3> main{1,1,1},post{1,1,1};
    bool identity()const{return main==std::array<float,3>{1,1,1}&&post==main;}
    bool mirrored()const{return main[0]*main[1]*main[2]*post[0]*post[1]*post[2]<0;}};
inline MoverScale AuthoredMoverScale(const wand::Hp1ActorVisual& actor){
    MoverScale s;
    for(const auto& p:actor.serialized_properties){
        const auto key=AsciiFold(p.name);
        if((key!="mainscale"&&key!="postscale")||p.value.size()<12)continue;
        std::array<float,3> v{};std::memcpy(v.data(),p.value.data(),12);
        if(std::ranges::all_of(v,[](float x){return std::isfinite(x)&&std::abs(x)>.01F&&std::abs(x)<100;}))(key=="mainscale"?s.main:s.post)=v;
    }
    return s;
}

// Ambient patrol extras walk the straight line between PatrolPoint heights; the
// floor under them (stairs, ramps) comes from a round-robin probe, two per step.
struct PatrolFloor {std::map<std::int32_t,float> target,eased;std::size_t next=0;};
template<class Patrol>
void GroundPatrolWalkers(PatrolFloor& floors,const Patrol& patrol,std::vector<CharacterDraw>& actors,
    const std::vector<CollisionTriangle>& collision,const std::array<float,3>& viewer,float step){
    if(!patrol.loaded||patrol.walkers.empty())return;
    const auto find=[&](std::int32_t ref){return std::ranges::find(actors,ref,&CharacterDraw::actor_reference);};
    for(unsigned probes=0,seen=0;probes<2&&seen<patrol.walkers.size();++seen){
        const auto& w=patrol.walkers[floors.next++%patrol.walkers.size()];
        const auto actor=find(w.actor);if(actor==actors.end())continue;
        const auto& location=w.state.position; // the pawn's Location line, about 0.9 m above the floor
        const auto away=SubtractVector(location,viewer);
        if(DotVector(away,away)>900)continue;
        ++probes;float floor=0;
        if(FindPropGroundBelow(collision,location,&floor))floors.target[w.actor]=floor;
    }
    for(const auto& w:patrol.walkers)if(const auto floor=floors.target.find(w.actor);floor!=floors.target.end()){
        const auto actor=find(w.actor);if(actor==actors.end())continue;
        auto& height=actor->cutscene_offset[1];const float wanted=floor->second-actor->base_origin[1];
        // AdvancePreDungeon rewrote the offset this tick, so keep our own eased height.
        auto& eased=floors.eased[w.actor];
        if(!std::isfinite(eased)||std::abs(wanted-eased)>1.0F)eased=wanted;
        eased+=std::clamp(wanted-eased,-1.6F*step,1.6F*step);height=eased;
    }
}

// Lev_Tut1 story doors: closed-leaf contacts and their state rules (quest_tutorial_doors.h).
struct TutorialDoorRuntime {
    struct Leaf {std::size_t door=0;tutorial_doors::Door kind{};std::vector<CollisionTriangle> walls;};
    struct Zone {tutorial_doors::Door kind{};std::array<float,3> center{};float radius=0,half_height=0;};
    std::vector<Leaf> leaves;
    std::vector<Zone> zones;
};
std::array<float,3> MoverPoint(const DoorDraw& d,const std::array<float,3>& p); // quest_challenge_scene.inl
inline bool TutorialDoorPassed(const DoorDraw& door,tutorial_doors::Door kind,const std::array<float,3>& position){
    const auto local=movers::ToUnreal(movers::Yaw(SubtractVector(position,door.pivot),-door.placement.player_yaw));
    return tutorial_doors::RouteSide(kind,local)>0;
}
inline void LoadTutorialDoors(const std::vector<DoorDraw>& doors,const std::vector<GpuVertex>& vertices,
    const std::vector<ScriptTrigger>& triggers,std::vector<CollisionTriangle>& collision,TutorialDoorRuntime& out){
    out={};
    for(std::size_t i=0;i<doors.size();++i){
        const auto& door=doors[i];
        std::vector<GpuVertex> mesh(vertices.begin()+door.first_vertex,vertices.begin()+door.first_vertex+door.vertex_count);
        if(door.tag=="mover"){ // Mover40/41: untagged static wood
            const auto solid=BuildCollisionTriangles(mesh,static_cast<std::uint32_t>(mesh.size()));
            collision.insert(collision.end(),solid.begin(),solid.end());continue;
        }
        const auto kind=tutorial_doors::DoorForTag(door.tag);if(!kind)continue;
        auto closed=door;closed.phase=tutorial_doors::ClosedPhase(*kind);
        for(auto& v:mesh){const auto p=MoverPoint(closed,{v.position[0],v.position[1],v.position[2]});for(unsigned a=0;a<3;++a)v.position[a]=p[a];}
        out.leaves.push_back({i,*kind,BuildCollisionTriangles(mesh,static_cast<std::uint32_t>(mesh.size()))});
    }
    for(const auto& t:triggers)if(const auto kind=tutorial_doors::DoorForTrigger(AsciiFold(t.object_name)))
        out.zones.push_back({*kind,t.position,t.radius,t.half_height});
}
inline bool TutorialDoorMayShut(const TutorialDoorRuntime& r,const std::vector<DoorDraw>& doors,const std::vector<BeanDraw>& beans,
    const ProgressSave& progress,tutorial_doors::Door kind){
    unsigned ahead=0;
    for(const auto& bean:beans){
        if(bean.kind!=0||std::ranges::binary_search(progress.collected_beans,bean.actor_reference))continue;
        const bool reachable=std::ranges::all_of(r.leaves,[&](const auto& leaf){
            const bool behind_shut=leaf.kind==kind||(leaf.kind==tutorial_doors::Door::climb_exit&&kind==tutorial_doors::Door::jump_exit);
            return !behind_shut||TutorialDoorPassed(doors[leaf.door],leaf.kind,bean.position);});
        ahead+=reachable?1U:0U;
    }
    return tutorial_doors::MayShut(progress.card_awarded,static_cast<unsigned>(progress.collected_beans.size()),ahead);
}
// Trigger14/19/20: bTriggerOnceOnly touch zones; every one drives its door to key 1.
// Trigger14 is TT_PawnProximity, so the cast and the running first-years fire it too.
inline void AdvanceTutorialDoors(const TutorialDoorRuntime& r,std::vector<DoorDraw>& doors,const std::vector<BeanDraw>& beans,
    const ProgressSave& progress,const std::array<float,3>& head,const std::vector<CharacterDraw>& cast,const ChildSystem& children){
    // `foot` is the floor point under a pawn; the zone tests its collision cylinder.
    const auto touches=[](const TutorialDoorRuntime::Zone& zone,const std::array<float,3>& foot,float radius){
        const auto d=SubtractVector(foot,zone.center);
        return std::hypot(d[0],d[2])<=zone.radius+radius&&std::abs(d[1]+kPlayerCapsuleHalfHeightMeters)<=zone.half_height+kPlayerCapsuleHalfHeightMeters;
    };
    const auto pawn_touches=[&](const TutorialDoorRuntime::Zone& zone){
        return std::ranges::any_of(cast,[&](const auto& a){return a.enabled&&!a.player&&!a.child_template&&!a.collision_disabled&&
                touches(zone,AddVector(a.base_origin,a.cutscene_offset),a.collision_radius);})||
            std::ranges::any_of(children.actors,[&](const auto& a){return a.active&&touches(zone,a.position,kPlayerCapsuleRadiusMeters);});
    };
    auto harry=head;harry[1]-=kPlayerEyeHeightMeters+kPlayerCapsuleHalfHeightMeters;
    for(const auto& zone:r.zones){
        if(std::ranges::none_of(r.leaves,[&](const auto& leaf){return leaf.kind==zone.kind&&!doors[leaf.door].opening;}))continue;
        if(!touches(zone,harry,kPlayerCapsuleRadiusMeters)&&!(tutorial_doors::PawnsTouch(zone.kind)&&pawn_touches(zone)))continue;
        for(const auto& leaf:r.leaves)if(leaf.kind==zone.kind&&!doors[leaf.door].opening){
            if(tutorial_doors::ClosedPhase(leaf.kind)>.5F&&!TutorialDoorMayShut(r,doors,beans,progress,leaf.kind))continue;
            doors[leaf.door].opening=true;
            HPVR_LOGI("[hpvr.quest.doors] status=STORY_TRIGGER tag=%s actor=%d",doors[leaf.door].tag.c_str(),doors[leaf.door].actor_reference);
        }
    }
}
// A scripted `Trigger <tag>`: EmitChildEvent toggled the leaf, this pins the retail result.
inline void SettleTutorialDoorEvent(std::vector<DoorDraw>& doors,const std::string& tag,const std::string& scene){
    if(const auto kind=tutorial_doors::DoorForTag(tag))for(auto& door:doors)if(door.tag==tag)
        door.opening=tutorial_doors::OpensToKeyOne(*kind,scene);
}
inline void RestoreTutorialDoors(const TutorialDoorRuntime& r,std::vector<DoorDraw>& doors,const std::vector<BeanDraw>& beans,const ProgressSave& progress){
    const auto stage=std::max(progress.quest_stage,progress.filch_resume_stage);
    for(const auto& leaf:r.leaves){
        auto& door=doors[leaf.door];
        door.phase=tutorial_doors::RestoredPhase(leaf.kind,stage,TutorialDoorPassed(door,leaf.kind,progress.player),
            TutorialDoorMayShut(r,doors,beans,progress,leaf.kind));
        door.opening=door.phase>.5F;
    }
}
inline void ResolveTutorialDoors(const TutorialDoorRuntime& r,const std::vector<DoorDraw>& doors,const std::array<float,3>& center,LocomotionMove& move){
    for(const auto& leaf:r.leaves)
        // A leaf swinging over Harry must never pin him: overlap at the start is let go.
        if(tutorial_doors::Blocks(leaf.kind,doors[leaf.door].phase)&&!OverlapsCollisionWall(leaf.walls,center))
            ResolveMoverContacts(leaf.walls,center,move);
}

// TriggerSpwnBsChrOnPPnt.BaseCharToSpawn holds this class (quest_passing_students.inl).
inline bool PassingStudentClass(const wand::Hp1ActorVisual& spawner,const std::string& qualified_class){
    for(const auto& p:spawner.serialized_properties)if(AsciiFold(p.name)=="basechartospawn"&&p.object_reference_serialized){
        std::string cls;for(const auto& part:p.object_path){if(!cls.empty())cls+='.';cls+=part;}
        if(!cls.empty()&&AsciiFold(cls)==AsciiFold(qualified_class))return true;
    }
    return false;
}

// ---- Ghost0 (HarryPotter.ghost, auto state patrol) outside the lesson ----
// Floats in place for idleSleep, drifts at 100 uu/s to within 300 uu of Harry, leaves in a
// random level direction until 5000 uu away and comes back. bCollideWorld False: walls do not stop it.
struct AmbientGhost {
    float idle=120;
    bool approaching=true;
    std::array<float,3> offset{},away{0,0,1};
    std::uint32_t random=0x9E3779B9U;
};
inline bool AdvanceAmbientGhost(AmbientGhost& g,CharacterDraw& a,const std::array<float,3>& harry,float step){
    if(!std::isfinite(step)||step<0)return false;
    a.enabled=true;a.collision_disabled=true;
    if(g.idle>0){g.idle-=step;a.cutscene_offset=g.offset;return true;}
    const auto to_harry=SubtractVector(harry,AddVector(a.base_origin,g.offset));
    const float distance=std::sqrt(DotVector(to_harry,to_harry));
    if(g.approaching&&distance<300*kMetersPerUnrealUnit){
        g.random=g.random*1664525U+1013904223U;
        const float angle=static_cast<float>(g.random>>8)*(kTau/16777216.0F);
        g.away={std::sin(angle),0,std::cos(angle)};g.approaching=false;
    }else if(!g.approaching&&distance>5000*kMetersPerUnrealUnit)g.approaching=true;
    const auto direction=g.approaching&&distance>.001F?ScaleVector(to_harry,1/distance):g.away;
    g.offset=AddVector(g.offset,ScaleVector(direction,100*kMetersPerUnrealUnit*step));
    a.cutscene_offset=g.offset;
    if(std::hypot(direction[0],direction[2])>.01F)a.desired_yaw=std::atan2(direction[0],direction[2]);
    return true;
}
