// Doors that ignore a pawn in their way. Included by quest_scene.cpp right after
// quest_block_volumes.inl.
//
// Engine.Mover MoverEncroachType ME_IgnoreWhenEncroach (3): Mover.EncroachingOn
// returns false at once, so the brush keeps moving through a pawn in its way and
// never pushes him. The port's capsule depenetration did push: on Lev1_Classroom
// the Charms doors Mover15/16 (Trigger15 'Charmsenter' toggles them shut while
// Harry is still in the doorway) shoved a slowly walking Harry back to the
// corridor, Trigger15 was spent and CutScene61 (the Wingardium lesson) could
// never be reached. A mover of this kind that closes onto
// Harry stops colliding with him until his capsule is clear of it again.

// Its triangles at the current pose (RebuildChallengeCollision's transform).
inline std::vector<CollisionTriangle> PosedMoverTriangles(const DoorDraw& door,const std::vector<CollisionTriangle>& authored){
    std::vector<CollisionTriangle> result;result.reserve(authored.size());
    auto transform=movers::BuildTransform(door.placement,door.motion.pose);
    transform.translation=AddVector(transform.translation,door.grid_offset);
    for(auto t:authored){
        for(auto& p:t.vertices)p=movers::TransformPoint(transform,p);
        if(!NormalizeVector(CrossVector(SubtractVector(t.vertices[1],t.vertices[0]),SubtractVector(t.vertices[2],t.vertices[0])),&t.normal))continue;
        t.minimum=t.maximum=t.vertices[0];
        for(unsigned j=1;j<3;++j)for(unsigned axis=0;axis<3;++axis){
            t.minimum[axis]=std::min(t.minimum[axis],t.vertices[j][axis]);t.maximum[axis]=std::max(t.maximum[axis],t.vertices[j][axis]);}
        result.push_back(t);
    }
    return result;
}
// `moved`: doors whose pose changed this tick (their triangles are already in
// `collision`). Returns true when a door started or stopped ignoring Harry, so
// the caller rebuilds the collision. `based`: the door Harry stands on. In
// UE1 a mover carries the actors based on it (native MoveActor moves its
// attached actors with it) instead of encroaching them, so a ridden mover
// is never ghosted (that would drop its floor from under him).
inline bool UpdateEncroachGhosts(std::vector<DoorDraw>& doors,const std::vector<std::vector<CollisionTriangle>>& authored,
    const std::vector<CollisionTriangle>& collision,const std::vector<std::size_t>& moved,const std::array<float,3>& body,
    std::size_t based=SIZE_MAX){
    bool changed=false;
    for(const auto i:moved){
        if(i==based)continue;
        auto& d=doors[i];
        if(!d.ignore_encroach||d.encroach_ghost||d.passable||d.collision_count==0)continue;
        const auto first=collision.begin()+std::ptrdiff_t(d.collision_first);
        const std::vector<CollisionTriangle> own(first,first+std::ptrdiff_t(d.collision_count));
        if(!OverlapsCollisionWall(own,body))continue;
        d.encroach_ghost=true;changed=true;
        HPVR_LOGI("[hpvr.quest.mover] status=IGNORE_ENCROACH actor=%d ghost=1",d.actor_reference);
    }
    for(std::size_t i=0;i<std::min(doors.size(),authored.size());++i){
        auto& d=doors[i];
        if(!d.encroach_ghost)continue;
        if(OverlapsCollisionWall(PosedMoverTriangles(d,authored[i]),body))continue;
        d.encroach_ghost=false;changed=true;
        HPVR_LOGI("[hpvr.quest.mover] status=IGNORE_ENCROACH actor=%d ghost=0",d.actor_reference);
    }
    return changed;
}
