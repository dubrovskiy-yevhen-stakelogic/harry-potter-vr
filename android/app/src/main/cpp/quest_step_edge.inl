// Included by quest_scene.cpp just before TryCollisionPosition.
// Lev3_Dungeon bark dais (Brush10 core + Brush11-14 quarter brushes): its south-east corner is a stair of three 8 uu
// treads whose risers and 26 degree skirts cross. Walking off it, the floor under the capsule axis drops to the next
// tread while the edge of the riser beside the axis is still under the round bottom: the candidate overlaps that edge
// from above and every step was refused, so Harry hung half-way down (body 0.1-0.4 m above the floor) and only a jump
// or walking back up freed him. Retail Harry is a flat-bottomed UE1 cylinder: physWalking steps up and down anything
// within MaxStepHeight (Engine.Pawn 25 uu, Harry does not override it) and never stops on such a stair.
// The port's support envelope (CollisionTriangleSupportHeightAtXZ) takes a tread edge's height at the point nearest the
// axis in plan; on those sloped edges the sphere really touches higher up the edge, so the candidate sank ~1-2.5 cm into
// the riser below it and was refused.
// RestOnStepEdge: when the deepest overlap of the walk candidate is an edge or corner below its round bottom (not a
// face, below the sphere's centre; within 60 degrees of straight down when the walk moves into it), the capsule rests on that edge instead: it is raised just clear of it,
// at most MaxStepHeight above the feet it walks from, and only if nothing else then overlaps it.
// A wall beside the capsule (contact pushing sideways) still blocks, and so does a raise that would leave another overlap. The next
// steps lower it again as the edge falls behind (the support envelope of the edge).
namespace step_edge {
// The deepest overlap of the capsule (OverlapsCollisionWall's rule: three sample spheres, walkable faces below the
// centre ignored), and whether it is with a face's inside (the way out is the face normal) or with an edge or a corner.
struct StepContact{float depth=0;std::array<float,3> out{};bool face=false;};
inline bool DeepestContact(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& center,StepContact& c){
    const float segment_half=kPlayerCapsuleHalfHeightMeters-kPlayerCapsuleRadiusMeters;
    const float contact_radius=kPlayerCapsuleRadiusMeters-kGroundContactEpsilonMeters;
    float nearest=std::numeric_limits<float>::infinity();
    for(const auto& t:collision::NearCapsule(triangles,center,kPlayerCapsuleRadiusMeters)){
        const bool walkable=std::abs(t.normal[1])>=kWalkableNormalY;
        if((walkable&&t.maximum[1]<=center[1])||center[0]+kPlayerCapsuleRadiusMeters<t.minimum[0]||center[0]-kPlayerCapsuleRadiusMeters>t.maximum[0]||
           center[1]+kPlayerCapsuleHalfHeightMeters<t.minimum[1]||center[1]-kPlayerCapsuleHalfHeightMeters>t.maximum[1]||
           center[2]+kPlayerCapsuleRadiusMeters<t.minimum[2]||center[2]-kPlayerCapsuleRadiusMeters>t.maximum[2])continue;
        for(const float o:{-segment_half,0.0F,segment_half}){
            const std::array<float,3> sample{center[0],center[1]+o,center[2]};
            const auto q=ClosestPointOnTriangle(sample,t);
            if(walkable&&q[1]<=center[1])continue;
            const auto d=SubtractVector(sample,q);const float squared=DotVector(d,d);
            if(squared<contact_radius*contact_radius&&squared<nearest){
                nearest=squared;
                if(!NormalizeVector(d,&c.out))c.out=t.normal;
                c.face=std::abs(DotVector(c.out,t.normal))>.999F;
            }
        }
    }
    c.depth=std::isfinite(nearest)?contact_radius-std::sqrt(nearest):0.0F;
    return std::isfinite(nearest);
}
// An edge the walk moves into (horizontally) is stepped onto only when it lies within 60 degrees of straight below
// the touching sphere; one the walk moves along or away from is rested on whenever it is below the sphere's centre.
// Resting on an edge beside the sphere only corrects that graze (a few centimetres), never a climb onto a wall top.
constexpr float kEdgeBelowOutY=.5F,kEdgeBesideOutY=.05F,kEdgeBesideLiftMeters=.04F;
inline bool RestOnStepEdge(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& current,std::array<float,3>& at){
    const float current_foot=current[1]-kPlayerCapsuleHalfHeightMeters;
    const std::array<float,2> step{at[0]-current[0],at[2]-current[2]};
    auto p=at;bool beside=false;
    const float contact_radius=kPlayerCapsuleRadiusMeters-kGroundContactEpsilonMeters;
    for(unsigned pass=0;pass<4;++pass){
        StepContact hit;
        if(!DeepestContact(triangles,p,hit)){
            if(pass==0)return false;  // nothing to rest on: the caller's own test decides
            at=p;return true;
        }
        // A face's inside (a wall, a slope too steep to walk) or anything beside or above the sphere still blocks.
        const bool into=step[0]*hit.out[0]+step[1]*hit.out[2]<0;
        if(hit.face||!(hit.out[1]>=(into?kEdgeBelowOutY:kEdgeBesideOutY)))return false;
        beside|=hit.out[1]<kEdgeBelowOutY;
        // The touching sphere meets its closest point at d = contact_radius - depth along `out`. Raise it until that
        // point is contact_radius away: dh^2 + (dv + lift)^2 = contact_radius^2.
        const float d=std::max(0.0F,contact_radius-hit.depth);
        const float dv=d*hit.out[1],dh=d*std::sqrt(std::max(0.0F,1.0F-hit.out[1]*hit.out[1]));
        p[1]+=std::sqrt(std::max(0.0F,contact_radius*contact_radius-dh*dh))-dv+.0005F;
        if(p[1]-kPlayerCapsuleHalfHeightMeters>current_foot+kWalkStepUpMeters)return false;  // MaxStepHeight
        if(beside&&p[1]-at[1]>kEdgeBesideLiftMeters)return false;
    }
    if(OverlapsCollisionWall(triangles,p))return false;
    at=p;return true;
}
}  // namespace step_edge
