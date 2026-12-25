#include "hpvr/quest_patrol_loop.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

namespace {
patrol_loop::Route Square(){
    patrol_loop::Route r;
    r.points={{1,"a",{0,0,0},1,0,""},{2,"b",{10,0,0},2,2,"look"},{3,"c",{10,0,10},3,0,""},{4,"d",{0,0,10},0,0,""}};
    r.walkers={{50,"w",0,5,"walk"}};
    return r;
}
} // namespace

int main(){try{
    unsigned checks=0;
    const auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    auto route=Square();
    check(patrol_loop::LoopLength(route,0)==4&&patrol_loop::LoopLength(route,2)==4,"closed loop length from any start");
    auto open=route;open.points[3].next=3;
    check(patrol_loop::LoopLength(open,0)==0,"dead-end route is not a loop");
    for(float hz:{72.F,90.F,120.F}){
        auto s=patrol_loop::Start(route,route.walkers[0],{0,0,0});
        const float dt=1/hz;
        patrol_loop::Step step;
        for(unsigned f=0;f<unsigned(hz*2.2F);++f)step=patrol_loop::Advance(route,route.walkers[0],s,dt,false);
        check(std::abs(s.position[0]-10)<.01F&&s.paused&&!step.walking&&step.clip=="look","walker reaches the pause point at GroundSpeed and plays PauseAnim");
        check(std::abs(step.yaw-std::atan2(1.F,0.F))<.001F,"paused walker without bUseLookDir keeps facing its travel direction");
        for(unsigned f=0;f<unsigned(hz*1.5F);++f)step=patrol_loop::Advance(route,route.walkers[0],s,dt,false);
        check(s.paused&&std::abs(s.position[2])<.001F,"pausetime holds the walker");
        for(unsigned f=0;f<unsigned(hz*1.F);++f)step=patrol_loop::Advance(route,route.walkers[0],s,dt,false);
        check(!s.paused&&step.walking&&step.clip=="walk"&&s.position[2]>1.F,"walker resumes after the pause");
        const auto held=s.position;
        step=patrol_loop::Advance(route,route.walkers[0],s,dt,true);
        check(s.position==held&&!step.walking,"cutscene or conversation holds the walker");
    }
    {
        // PatrolPoint115-style: bUseLookDir, pausetime 4, PauseAnim look.
        auto looking=route;looking.points[1].use_look_dir=true;looking.points[1].look_yaw=-1.25F;looking.points[1].pause_seconds=4;
        auto s=patrol_loop::Start(looking,looking.walkers[0],{0,0,0});
        patrol_loop::Step step;
        for(unsigned f=0;f<300;++f)step=patrol_loop::Advance(looking,looking.walkers[0],s,1/90.F,false);
        check(s.paused&&step.clip=="look"&&std::abs(step.yaw+1.25F)<1e-6F,"bUseLookDir turns the walker to the point's Rotation while paused");
        for(unsigned f=0;f<360;++f)step=patrol_loop::Advance(looking,looking.walkers[0],s,1/90.F,false);
        check(!s.paused&&step.walking&&std::abs(step.yaw)<.001F,"walker turns back to its travel direction after the pause");
    }
    {
        // An open chain (blank or unknown NextPatrol_ObjectName) ends in the idle clip at its last point.
        auto open=route;open.points[2].next=2;
        auto s=patrol_loop::Start(open,open.walkers[0],{0,0,0});patrol_loop::Step step;
        for(unsigned f=0;f<200;++f)step=patrol_loop::Advance(open,open.walkers[0],s,.05F,false);
        check(!step.walking&&step.clip.empty()&&s.position==open.points[2].position,"the end of an open chain stands idle");
    }
    auto s=patrol_loop::Start(route,route.walkers[0],{0,0,0});
    for(unsigned f=0;f<400;++f)(void)patrol_loop::Advance(route,route.walkers[0],s,.1F,false);
    check(s.target<4,"looping walker stays on the route");
    (void)patrol_loop::Advance(route,route.walkers[0],s,1e9F,false);
    check(std::isfinite(s.position[0])&&std::isfinite(s.position[2]),"long frame is clamped");
    std::cout<<"PATROL_LOOP_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"PATROL_LOOP_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
