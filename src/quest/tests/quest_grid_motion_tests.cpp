#include "hpvr/quest_grid_motion.h"
#include <iostream>
#include <stdexcept>
#include <vector>

namespace gm=hpvr::quest::grid_motion;
struct Triangle { std::array<gm::Vec,3> vertices;gm::Vec minimum{},maximum{},normal{}; };
Triangle Tri(gm::Vec a,gm::Vec b,gm::Vec c){
    Triangle t{{a,b,c},a,a,{}};
    for(auto p:t.vertices)for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],p[i]);t.maximum[i]=std::max(t.maximum[i],p[i]);}
    t.normal=gm::Cross(gm::Sub(b,a),gm::Sub(c,a));t.normal=gm::Scale(t.normal,1/std::sqrt(gm::Dot(t.normal,t.normal)));return t;
}
void Floor(std::vector<Triangle>& t,float y,float left=-10,float right=10){
    t.push_back(Tri({left,y,-10},{right,y,-10},{right,y,10}));t.push_back(Tri({left,y,-10},{right,y,10},{left,y,10}));
}
void Wall(std::vector<Triangle>& t,float x){
    t.push_back(Tri({x,0,-5},{x,10,-5},{x,10,5}));t.push_back(Tri({x,0,-5},{x,10,5},{x,0,5}));
}
int main(){try{
    unsigned checks=0;const auto check=[&](bool v,const char* message){++checks;if(!v)throw std::runtime_error(message);};
    constexpr auto none=std::numeric_limits<std::size_t>::max();
    {   // Start yaws of the maps with grid blocks: only an off-axis start turns the sweep.
        const auto units=[](int yaw){return static_cast<float>(yaw)*6.28318530718F/65536.0F;};
        for(const int yaw:{0,-32768,16384,49152})check(gm::FrameYaw(units(yaw))==0,"an axis-aligned start (maps 1, 7) sweeps in the scene frame");
        for(const int yaw:{131240,-29952,-31840,-80})check(gm::FrameYaw(units(yaw))==units(yaw),"maps 3, 17, 18 and 28 sweep in the Unreal frame");
        // Lev5_Final GridMover4: a 96 uu block, 192 uu high, in a track of its own width, start yaw -80.
        const float yaw=gm::FrameYaw(units(-80));const gm::Bounds block{{-.959F,0,-.959F},{.959F,3.84F,.959F}};
        const auto wide=gm::WorldBounds(block,yaw);check(wide.maximum[0]-wide.minimum[0]>1.92F,"the world box of the turned block is wider than its track");
    }
    {   // The block Quirrell flips back meets Harry (radius .3, half height .84) behind it.
        const gm::Bounds block{{-.96F,0,-.96F},{.96F,3.84F,.96F}};
        const auto push=gm::Shove(block,{.1F,0,0},{1.2F,.84F,.2F},.3F,.84F);
        check(push&&std::abs((*push)[0]-.163F)<1e-4F&&(*push)[2]==0,"he is shoved clear, along the slide only");
        check(!gm::Shove(block,{-.1F,0,0},{1.2F,.84F,0},.3F,.84F),"a block that leaves does not pull him");
        check(!gm::Shove(block,{.1F,0,0},{1.5F,.84F,0},.3F,.84F),"out of reach");
        check(!gm::Shove(block,{.1F,0,0},{1.0F,.84F,1.3F},.3F,.84F),"beside the track");
        check(!gm::Shove(block,{.1F,0,0},{.5F,4.68F,0},.3F,.84F),"on top he rides, he is not shoved");
    }
    {   // A block that cannot move on is climbed; from another side it is still pushed.
        gm::State state;
        check(!state.StuckAgainst(1,0),"a fresh block is pushed");
        gm::NoteStuck(state,true,{.02F,0,0},{1,0,0});check(!state.StuckAgainst(1,0),"it still moved up to the wall");
        gm::NoteStuck(state,true,{0,-.0001F,0},{1,0,0});
        check(state.StuckAgainst(.1F,0)&&!state.StuckAgainst(0,.1F)&&!state.StuckAgainst(-.1F,0)&&!state.StuckAgainst(0,0),"stuck along the failed push only");
        gm::NoteStuck(state,false,{0,0,0},{});check(state.StuckAgainst(1,0),"resting changes nothing");
        gm::NoteStuck(state,false,{0,0,.1F},{0,0,1});check(!state.StuckAgainst(1,0),"moving frees it");
    }
    check(!gm::RestoredCompletionPending(false,{},{}),"unmoved spawn does not manufacture a completion");
    check(gm::RestoredCompletionPending(false,{0,-1,3.84F},{0,-1,3.84F}),"mid-fall save owes completion after horizontal target is reached");
    check(gm::RestoredCompletionPending(false,{},{0,0,1.92F}),"unfinished horizontal push resumes completion");
    check(!gm::RestoredCompletionPending(true,{0,-1,3.84F},{0,-1,3.84F}),"already completed saved grid never repeats completion");
    std::vector<Triangle> world;Floor(world,0);Wall(world,-1);Wall(world,4);
    gm::Bounds box{{-1,0,-1},{1,4,1}};
    auto hit=gm::Sweep(world,box,{1,0,0},none,0);check(!hit.found,"flush rear wall and floor must not prevent leaving a niche");
    hit=gm::Sweep(world,box,{-1,0,0},none,0);check(hit.found&&hit.fraction==0,"cannot move into rear wall");
    hit=gm::Sweep(world,box,{6,0,0},none,0);check(hit.found&&std::abs(hit.fraction-.5F)<1e-5F,"full solid bounds stop at opposite wall");
    gm::State motion;
    auto embedded=box;embedded.minimum[1]-=.32F;embedded.maximum[1]-=.32F;
    auto recovered=gm::Advance(motion,embedded,{},.02F,world,world.size(),none,0,.36F);
    check(recovered.landed&&motion.grounded&&std::abs(recovered.offset[1]-.32F)<1e-5F,"bounded initial overlap recovery reaches floor");
    embedded=gm::Translate(embedded,recovered.offset);
    recovered=gm::Advance(motion,embedded,{.1F,0,0},.02F,world,world.size(),none,0,.36F);
    check(recovered.offset[0]>.099F&&std::abs(recovered.offset[1])<1e-5F,"recovered block moves and remains supported");
    motion={};
    auto step=gm::Advance(motion,box,{.02F,0,0},1.0F/72,world,world.size(),none,0);
    check(motion.grounded&&std::abs(step.offset[1])<1e-5F&&step.offset[0]>.019F,"floor supports a horizontal grid move");
    std::vector<Triangle> empty;
    step=gm::Advance(motion,box,{},1.0F/72,empty,0,none,0);check(step.offset==gm::Vec{},"idle static-supported block does not scan the world again");
    std::vector<Triangle> pit;Floor(pit,0,-10,0);Floor(pit,-5);box={{-1,0,-1},{0,4,1}};motion={};
    step=gm::Advance(motion,box,{},1.0F/72,pit,pit.size(),none,0);check(motion.grounded,"initial floor support");
    bool left=false,landed=false;
    for(unsigned i=0;i<240;++i){const gm::Vec horizontal=left?gm::Vec{}:gm::Vec{.05F,0,0};
        step=gm::Advance(motion,box,horizontal,1.0F/72,pit,pit.size(),none,0);left|=step.left_support;landed|=left&&step.landed;box=gm::Translate(box,step.offset);}
    check(left&&landed&&motion.grounded,"unsupported pillar falls and lands instead of hovering over abyss");
    check(std::abs(box.minimum[1]+5)<1e-4F,"fall reaches lower floor height");
    motion={};box={{1,8,-1},{3,12,1}};
    for(unsigned i=0;i<100;++i){step=gm::Advance(motion,box,{},.05F,pit,pit.size(),none,0);box=gm::Translate(box,step.offset);}
    check(motion.grounded&&std::abs(box.minimum[1]+5)<1e-4F,"old floating save re-evaluates support and falls safely");
    std::vector<Triangle> dynamic;Floor(dynamic,-20);const auto static_count=dynamic.size();Floor(dynamic,0);
    box={{-1,3,-1},{1,7,1}};motion={};
    for(unsigned i=0;i<90;++i){step=gm::Advance(motion,box,{},1.0F/72,dynamic,static_count,none,0);box=gm::Translate(box,step.offset);}
    check(motion.grounded&&motion.dynamic_support&&std::abs(box.minimum[1])<1e-4F,"other mover top supports falling block");
    step=gm::Advance(motion,box,{},1.0F/72,dynamic,static_count,static_count,2);check(!motion.grounded&&step.offset[1]<0,"excluded own brush cannot falsely support itself");
    std::vector<Triangle> needle{Tri({1.1F,.5F,.2F},{1.1F,.7F,.2F},{1.1F,.6F,.4F})};
    hit=gm::Sweep(needle,{{-1,0,-1},{1,4,1}},{1,0,0},none,0);check(hit.found&&std::abs(hit.fraction-.1F)<1e-5F,"thin geometry between old ray samples blocks the full box");
    std::vector<Triangle> seams;Floor(seams,0);
    seams.push_back(Tri({-2,0,1},{2,0,1},{2,.32F,1.32F}));
    seams.push_back(Tri({-2,0,1},{2,.32F,1.32F},{-2,.32F,1.32F}));
    hit=gm::Sweep(seams,{{-1,0,-1},{1,2,1.00008F}},{.04F,0,0},none,0);
    check(!hit.found,"submillimeter cooked-brush contact cannot lock tangent movement");
    for(const float yaw:{.016F,.7F,1.57F,3.0F}){
        std::vector<Triangle> rotated;
        for(const auto& t:seams)rotated.push_back(Tri(gm::Yaw(t.vertices[0],yaw),gm::Yaw(t.vertices[1],yaw),gm::Yaw(t.vertices[2],yaw)));
        const gm::Bounds track_box{{-1,0,-.999F},{1,2,.999F}};
        gm::State track_motion;
        const auto slide=gm::Advance(track_motion,track_box,{.04F,0,0},.02F,rotated,rotated.size(),none,0,0,yaw);
        check(!slide.blocked&&track_motion.grounded&&std::abs(slide.offset[0]-.04F)<1e-5F&&std::abs(slide.offset[1])<1e-5F,
              "oriented box slides tangent to rotated track without rising");
        hit=gm::Sweep(rotated,track_box,{0,0,.1F},none,0,false,yaw);
        check(hit.found&&hit.fraction<.02F,"oriented sweep still blocks crossing the track edge");
    }
    std::vector<Triangle> only_wall;Wall(only_wall,1);box={{-1,3,-1},{1.00008F,7,1}};motion={};
    step=gm::Advance(motion,box,{},1.F/72,only_wall,only_wall.size(),none,0);
    check(!motion.grounded&&step.offset[1]<0,"overlapping vertical wall is not floor support");
    for(unsigned i=0;i<1000;++i){step=gm::Advance(motion,box,{},1.F/72,only_wall,only_wall.size(),none,0);box=gm::Translate(box,step.offset);}
    check(motion.retired&&!motion.grounded&&std::abs(box.minimum[1]+6)<1e-4F,"below-map block retires below authored bounds instead of falling forever");
    const auto retired_box=box;
    for(unsigned i=0;i<1000;++i){step=gm::Advance(motion,box,{1,0,0},1.F/72,only_wall,only_wall.size(),none,0);box=gm::Translate(box,step.offset);}
    check(box.minimum==retired_box.minimum&&box.maximum==retired_box.maximum,"retired block remains finite and does no later simulation");
    motion={};step=gm::Advance(motion,box,{},1.F/72,only_wall,only_wall.size(),none,0);
    check(motion.retired&&step.offset==gm::Vec{},"restored below-map block retires without teleporting back into play");
    {   // Lev3_Dungeon GridMover16: 16 uu deep in its groove, 2 uu into the lip behind it, pushed out over the lip ahead.
        const auto face=[](std::vector<Triangle>& t,float x,float low,float high){
            t.push_back(Tri({x,low,-5},{x,high,-5},{x,high,5}));t.push_back(Tri({x,low,-5},{x,high,5},{x,low,5}));};
        std::vector<Triangle> groove;Floor(groove,-.32F,-.96F,2);Floor(groove,0,-10,-.96F);Floor(groove,0,2,4);Floor(groove,.5F,4,10);
        face(groove,-.96F,-.32F,0);face(groove,2,-.32F,0);face(groove,4,0,.5F);
        gm::Bounds block{{-1,-.32F,-.96F},{.92F,1.6F,.96F}};
        auto still=gm::Sweep(groove,block,{.05F,0,0},none,0);
        check(still.found&&still.fraction==0,"without lips the embedded lip behind the block holds it (the old lock)");
        still=gm::Sweep(groove,block,{.05F,0,0},none,0,false,0,true);
        check(!still.found,"a lip wholly behind the block does not stop it leaving");
        still=gm::Sweep(groove,block,{-.05F,0,0},none,0,false,0,true);
        check(still.found&&still.fraction==0,"the same lip still stops a push into it");
        gm::State groove_motion;float highest=-1;
        for(unsigned i=0;i<200;++i){
            const auto moved=gm::Advance(groove_motion,block,{.05F,0,0},1.F/72,groove,groove.size(),none,0,0,0,gm::kDungeonLipMeters);
            block=gm::Translate(block,moved.offset);highest=std::max(highest,block.minimum[1]);
        }
        check(std::abs(block.maximum[0]-4)<1e-3F,"the block crosses the 0.32 m lip and stops at the 0.5 m step");
        check(groove_motion.grounded&&std::abs(block.minimum[1])<.013F&&highest<.34F,"it rests on the upper floor, lifted no more than the lip");
        gm::State plain;auto stuck=gm::Bounds{{-1,-.32F,-.96F},{.92F,1.6F,.96F}};
        const auto old=gm::Advance(plain,stuck,{.05F,0,0},1.F/72,groove,groove.size(),none,0);
        check(old.blocked&&std::abs(old.offset[0])<1e-6F,"other maps keep full-box lips");
    }
    std::cout<<"GRID_MOTION_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
