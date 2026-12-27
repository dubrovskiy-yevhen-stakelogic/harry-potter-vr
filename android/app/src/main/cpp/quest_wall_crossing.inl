// Included by quest_scene.cpp just before StepJump.
// StepJump lets a capsule that starts inside a face leave by any way "not deeper" than that start, measured as the deepest
// contact over all faces. Started deep against one face (Lev2_Fire1: a 0x20 semisolid HHut_Inside_Floor bit at
// (-122.0,-55.0)), one air substep could cross a thin wall it had never touched (WaterfallStone3) and Harry fell out of
// the world. UE1 physFalling moves the cylinder with a swept MoveActor, which never passes a blocking face. Here: the
// capsule centre never crosses a wall (a face too steep to stand on) within a substep.

// The wall face the segment a->b passes through (from one side to the other, inside the triangle), or null.
inline const CollisionTriangle* WallCrossed(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& a,const std::array<float,3>& b){
    const std::array<float,3> lo{std::min(a[0],b[0]),std::min(a[1],b[1]),std::min(a[2],b[2])};
    const std::array<float,3> hi{std::max(a[0],b[0]),std::max(a[1],b[1]),std::max(a[2],b[2])};
    if(lo==hi)return nullptr;
    for(const auto& t:collision::Near(triangles,lo[0],hi[0],lo[2],hi[2])){
        if(std::abs(t.normal[1])>=kWalkableNormalY)continue;
        if(hi[0]<t.minimum[0]||lo[0]>t.maximum[0]||hi[1]<t.minimum[1]||lo[1]>t.maximum[1]||hi[2]<t.minimum[2]||lo[2]>t.maximum[2])continue;
        const float da=DotVector(SubtractVector(a,t.vertices[0]),t.normal),db=DotVector(SubtractVector(b,t.vertices[0]),t.normal);
        if(!((da>1e-5F&&db<-1e-5F)||(da<-1e-5F&&db>1e-5F)))continue;
        const auto x=AddVector(a,ScaleVector(SubtractVector(b,a),da/(da-db)));
        // Inside the triangle: same side of all three edges (normal-aligned cross products).
        bool inside=true;
        for(int e=0;e<3&&inside;++e){
            const auto& p0=t.vertices[e];const auto& p1=t.vertices[(e+1)%3];
            const auto edge=SubtractVector(p1,p0),to=SubtractVector(x,p0);
            const std::array<float,3> c{edge[1]*to[2]-edge[2]*to[1],edge[2]*to[0]-edge[0]*to[2],edge[0]*to[1]-edge[1]*to[0]};
            inside=DotVector(c,t.normal)>=-1e-7F;
        }
        if(inside)return &t;
    }
    return nullptr;
}
inline bool SegmentCrossesWall(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& a,const std::array<float,3>& b){
    return WallCrossed(triangles,a,b)!=nullptr;
}
// Undo the part of an air substep from `from` to `p` that put the centre through a wall: keep the vertical part when
// that alone is clear, else stay at `from`. Returns true when it changed `p`.
inline bool KeepCentreOutOfWalls(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& from,std::array<float,3>& p){
    if(!SegmentCrossesWall(triangles,from,p))return false;
    const std::array<float,3> drop{from[0],p[1],from[2]};
    p=SegmentCrossesWall(triangles,from,drop)?from:drop;
    return true;
}
// Air substep whose foot passes down through a floor (a face Harry can stand on, facing up) without the landing
// check seeing it: a slide out of a deep wedge (slide_off, the deepest-contact slide) moves the capsule down with no
// floor test. Lev2_Fire1 (-121.2,-55.2): wedged between the semisolid hut bits and the WaterfallStone3 wall, Harry
// dropped through the 1.49 floor at the wall's foot and fell out of the world. Returns the highest floor crossed.
inline bool FootThroughFloor(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& from,const std::array<float,3>& to,float* floor_y){
    const std::array<float,3> a{from[0],from[1]-kPlayerCapsuleHalfHeightMeters,from[2]},b{to[0],to[1]-kPlayerCapsuleHalfHeightMeters,to[2]};
    if(b[1]>=a[1])return false;
    bool found=false;float best=-std::numeric_limits<float>::infinity();
    for(const auto& t:collision::Near(triangles,std::min(a[0],b[0]),std::max(a[0],b[0]),std::min(a[2],b[2]),std::max(a[2],b[2]))){
        if(t.normal[1]<kWalkableNormalY)continue;
        if(std::max(a[0],b[0])<t.minimum[0]||std::min(a[0],b[0])>t.maximum[0]||std::max(a[2],b[2])<t.minimum[2]||std::min(a[2],b[2])>t.maximum[2]||
           b[1]>t.maximum[1]||a[1]<t.minimum[1])continue;
        const float da=DotVector(SubtractVector(a,t.vertices[0]),t.normal),db=DotVector(SubtractVector(b,t.vertices[0]),t.normal);
        if(!(da>=-1e-4F&&db<-1e-4F))continue;
        const auto x=AddVector(a,ScaleVector(SubtractVector(b,a),std::max(0.F,da)/(da-db)));
        bool inside=true;
        for(int e=0;e<3&&inside;++e){
            const auto& p0=t.vertices[e];const auto& p1=t.vertices[(e+1)%3];
            const auto edge=SubtractVector(p1,p0),q=SubtractVector(x,p0);
            const std::array<float,3> c{edge[1]*q[2]-edge[2]*q[1],edge[2]*q[0]-edge[0]*q[2],edge[0]*q[1]-edge[1]*q[0]};
            inside=DotVector(c,t.normal)>=-1e-7F;
        }
        if(inside&&x[1]>best){best=x[1];found=true;}
    }
    if(found&&floor_y)*floor_y=best;
    return found;
}
// The frame's final move (any path) must not take the centre through a wall either: checked from `from` (the centre
// last accepted) to where this move ends. On a crossing Harry keeps only the vertical part, measured from `from`
// (so a centre that drifted just behind a face goes back to the front), else stays at `from`. Logged (first 32).
inline bool GuardWallCrossing(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& from,const std::array<float,3>& center,LocomotionMove& move,bool airborne){
    auto p=AddVector(center,move.displacement);
    if(!KeepCentreOutOfWalls(triangles,from,p))return false;
    static int logged=0;
    if(logged<32){++logged;
        HPVR_LOGI("[hpvr.quest.collision] status=WALL_CROSSING_STOPPED path=%s from=%.2f,%.2f,%.2f center=%.2f,%.2f,%.2f move=%.3f,%.3f,%.3f",airborne?"air":"ground",
            from[0],from[1],from[2],center[0],center[1],center[2],move.displacement[0],move.displacement[1],move.displacement[2]);}
    move.displacement=SubtractVector(p,center);++move.blocked_substeps;
    return true;
}
// Where the frame guard's segment starts: the centre it last accepted, while Harry is still near it (one segment).
// A new segment (first frame, bench teleport, restore, cutscene seat, recenter, or the head moved far while physics was
// paused) is not guarded on its first frame: that centre may already be behind a face, and guarding from it would hold
// it there (the resolver's push-out would cross the face back). The resolver alone moves it out.
inline const std::array<float,3>* WallGuardStart(bool valid,const std::array<float,3>& accepted,const std::array<float,3>& center){
    if(!valid)return nullptr;
    const auto d=SubtractVector(center,accepted);
    return DotVector(d,d)<.25F?&accepted:nullptr;
}
// A blocker push (BlockPlayer/BlockAll cylinders, tentacula) never shoves Harry's centre through a wall or deeper into
// one: UE1 moves the pawn against actors and the world in one swept move, so a blocking actor standing against a
// wall stops Harry, it does not press him into the BSP. Lev2_Fire1 (-121.3,-55.3): a blocker by the WaterfallStone3
// wall pushed him 1.6 cm behind its face every frame, under the floor's edge, and he fell out of the world. Tries the
// push, then the push slid along the wall it would cross (Harry is held in the corner the blocker and the wall make),
// then each horizontal part; else no push (logged, first 16).
inline std::array<float,3> ClipPushByWalls(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& body,const std::array<float,3>& push){
    WallContact now;(void)OverlapsCollisionWall(triangles,body,&now);
    std::array<float,3> slid=push;
    if(const auto* wall=WallCrossed(triangles,body,AddVector(body,push))){
        const float n=std::hypot(wall->normal[0],wall->normal[2]);
        if(n>1e-4F){const std::array<float,3> w{wall->normal[0]/n,0,wall->normal[2]/n};
            const float into=DotVector(push,w);if(into<0)slid=SubtractVector(push,ScaleVector(w,into));}
    }
    const std::array<std::array<float,3>,4> tries{{push,slid,{push[0],push[1],0},{0,push[1],push[2]}}};
    for(const auto& t:tries){
        const auto p=AddVector(body,t);
        if(SegmentCrossesWall(triangles,body,p))continue;
        WallContact after;(void)OverlapsCollisionWall(triangles,p,&after);
        if(after.depth<=std::max(now.depth,.01F)+1e-4F)return t;
    }
    static int logged=0;
    if(logged<16){++logged;HPVR_LOGI("[hpvr.quest.collision] status=BLOCKER_PUSH_CLIPPED body=%.2f,%.2f,%.2f push=%.3f,%.3f,%.3f",
        body[0],body[1],body[2],push[0],push[1],push[2]);}
    return {0,push[1],0};
}
