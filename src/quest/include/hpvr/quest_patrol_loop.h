#pragma once

// Straight-line PatrolPoint walkers for baseChar students
// (bFollowPatrolPoints + firstPatrolPointObjectName + NextPatrol_ObjectName,
// pausetime, PauseAnim). Maps such as Lev3_PreDungeon have no PathNodes, so
// the original pawns walk point to point. Advance works in any Y-up space
// (x and z horizontal). LoadRoute fills positions with Unreal units reordered
// Y-up as {X, Z, Y}; a runtime adapter replaces them with its local frame.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace hpvr::quest::patrol_loop {

struct Point {
    std::int32_t actor=0;
    std::string object_name;   // folded
    std::array<float,3> position{};
    std::size_t next=0;        // index into Route::points
    float pause_seconds=0;
    std::string pause_anim;    // folded, empty = keep idle clip
    // bUseLookDir with pausetime > 0: statePatrolPointPause TurnTo(Location +
    // lookdir), lookdir = 200*vector(Rotation) (PatrolPoint.PreBeginPlay).
    // look_yaw uses the same atan2(dx,dz) convention and frame as position.
    bool use_look_dir=false;
    float look_yaw=0;
};
struct Walker {
    std::int32_t actor=0;
    std::string object_name;   // folded
    std::size_t first=0;
    float speed=0;             // units per second (GroundSpeed)
    std::string walk_anim;     // folded walkAnimName
};
struct Route {
    std::vector<Point> points;
    std::vector<Walker> walkers;
};

// Every PatrolPoint and every bFollowPatrolPoints walker. A broken chain
// (unknown NextPatrol_ObjectName, self-only link) rejects the whole load.
std::optional<Route> LoadRoute(const wand::Hp1ActorVisualCensus& census);
// Length of the closed loop that starts at point `first`, or 0 when it ends.
std::size_t LoopLength(const Route& route,std::size_t first);

struct State {
    std::size_t target=0;
    std::array<float,3> position{};
    float yaw=0;               // atan2(dx,dz) of the last travel direction, or the pause point's look_yaw
    float pause_left=0;
    bool paused=false;
};
struct Step {
    std::array<float,3> position{};
    float yaw=0;
    bool walking=false;
    std::string clip;          // walk anim; while paused PauseAnim, or empty for idle
};

inline State Start(const Route& route,const Walker& walker,std::array<float,3> spawn){
    State s;s.position=spawn;s.target=walker.first<route.points.size()?walker.first:0;return s;
}
// Holds still when `hold` (cutscene, conversation) or the route is empty.
// Long frames are clamped to 0.25 s so a hitch never skips a pause point.
inline Step Advance(const Route& route,const Walker& walker,State& s,float seconds,bool hold){
    Step step;step.clip=walker.walk_anim;
    float budget=std::isfinite(seconds)&&seconds>0&&!hold?std::min(seconds,.25F):0.F;
    if(route.points.empty()||walker.speed<=0)budget=0;
    for(unsigned guard=0;guard<8&&budget>0;++guard){
        if(s.target>=route.points.size())s.target=0;
        const auto& point=route.points[s.target];
        if(s.paused){
            const float used=std::min(budget,s.pause_left);s.pause_left-=used;budget-=used;
            if(s.pause_left>0)break;
            s.paused=false;s.target=point.next;continue;
        }
        const std::array<float,3> d{point.position[0]-s.position[0],point.position[1]-s.position[1],point.position[2]-s.position[2]};
        const float horizontal=std::sqrt(d[0]*d[0]+d[2]*d[2]);
        const float reach=walker.speed*budget;
        step.walking=true;
        if(horizontal>1e-4F)s.yaw=std::atan2(d[0],d[2]);
        if(horizontal<=reach){
            s.position=point.position;budget-=horizontal/walker.speed;
            if(point.pause_seconds>0){
                s.paused=true;s.pause_left=point.pause_seconds;
                if(point.use_look_dir)s.yaw=point.look_yaw;
            }
            else if(point.next==s.target){step.walking=false;step.clip.clear();budget=0;}  // end of an open chain: idle
            else s.target=point.next;
            continue;
        }
        const float k=reach/horizontal;
        for(unsigned i=0;i<3;++i)s.position[i]+=d[i]*k;
        budget=0;
    }
    if(s.paused&&s.target<route.points.size()){
        step.walking=false;
        step.clip=route.points[s.target].pause_anim;   // empty: caller's idle clip
    }
    step.position=s.position;step.yaw=s.yaw;
    return step;
}

} // namespace hpvr::quest::patrol_loop
