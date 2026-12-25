#include "hpvr/quest_final_arena.h"
#include "hpvr/quest_final_boss.h"
#include "hpvr/quest_final_flip.h"

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest::finale;

namespace {
unsigned checks=0;
void Check(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
bool Near(float a,float b,float e){return std::abs(a-b)<=e;}
bool Has(const std::vector<std::string>& v,const std::string& s){return std::ranges::find(v,s)!=v.end();}

// Owned-map geometry (Lev5_Final): Mirror0, NavigationPoint1 middleofbattle, BossQuirrel0.
BossConfig ArenaBoss(){
    BossConfig c;c.mirror={768,-3264,80};c.radius_nav={562.3F,-3262.2F,17};c.start={769.8F,-3054.8F,15.3F};
    return c;
}
std::vector<Column> ArenaColumns(){
    std::vector<Column> out;
    for(int i=0;i<6;++i){
        Column c;const int yaw=WrapYaw(32768+i*10923);
        c.position=Add({768,-3264,128},Scale(YawVector(yaw),432));
        c.yaw=WrapYaw(yaw+32768-16384);   // falls inward toward the mirror
        out.push_back(c);
    }
    return out;
}
}

int main(){try{
    // ---- spells ----
    {
        const auto d=AimLookAhead({1000,0,0},{0,0,0},{0,0,0},575);
        Check(Near(d[0],1,1e-5F),"stationary target aims straight");
        const Vec3 target{1000,0,0},vel{0,200,0};
        const auto aim=AimLookAhead(target,vel,{0,0,0},575);
        Check(Near(Length(aim),1,1e-3F),"intercept direction is unit length");
        // Projectile and target meet at the predicted time.
        float best=1e9F;
        for(float t=0;t<4;t+=.001F)best=std::min(best,Length(Sub(Scale(aim,575*t),Add(target,Scale(vel,t)))));
        Check(best<2,"look-ahead shot intercepts a moving target");
    }
    {
        auto s=CastStraight({0,0,0},{1,0,0},true);
        for(int i=0;i<30;++i)AdvanceSpell(s,1/90.F,{300,300,0});
        Check(s.velocity[1]>0&&Length(s.velocity)>575&&Near(Length(s.acceleration),25,.01F),"seeking bolt bends toward Harry and switches to 25 u/s^2 seek acceleration");
        auto straight=CastStraight({0,0,0},{1,0,0},false);
        AdvanceSpell(straight,.5F,{0,0,0});
        Check(Near(Length(straight.velocity),1075,.5F)&&Near(Length(straight.acceleration),1000,.01F),"Flying accelerates a straight bolt at 1000 u/s^2");
        for(int i=0;i<40;++i)AdvanceSpell(straight,.05F,{0,0,0});
        Check(Near(Length(straight.velocity),2000,.5F),"straight bolt capped at Projectile.MaxSpeed");
        {
            // Across the ~430 u arena ring the bolt arrives about 30% sooner than at 575 u/s.
            auto b=CastStraight({0,0,0},{1,0,0},false);float t=0;
            while(b.position[0]<430&&t<2){AdvanceSpell(b,1/90.F,{0,0,0});t+=1/90.F;}
            Check(t<430.F/575*.8F,"accelerating bolt crosses the arena faster");
        }
        auto behind=CastStraight({0,0,0},{1,0,0},true);
        for(int i=0;i<30;++i)AdvanceSpell(behind,1/90.F,{-500,1,0});
        Check(Near(behind.velocity[1],0,1e-3F),"seeking stops when the target is behind the launch direction");
        auto a=CastStraight({0,0,0},{1,0,0},true),b=CastStraight({0,0,0},{1,0,0},true);
        for(int i=0;i<90;++i)AdvanceSpell(a,1/72.F,{300,300,0});
        for(int i=0;i<150;++i)AdvanceSpell(b,1/120.F,{300,300,0});
        Check(Dot(Normal(a.velocity),Normal(b.velocity))>.999F,"seeking is refresh-rate independent (0.1 s timer)");
        auto t=CastTracking({0,0,0},0,0);bool exploded=false;
        for(int i=0;i<300&&!exploded;++i)exploded=AdvanceSpell(t,1/90.F,{0,400,0}).exploded;
        Check(exploded&&Near(t.age,3,.02F),"tracking spell bursts after three seconds");
        Check(t.velocity[1]>0&&Near(Length(t.velocity),250,1),"tracking spell turns toward Harry at 250 u/s");
        t.position={0,0,0};Check(BurstDamage(t,{0,0,0},17)==15&&BurstDamage(t,{0,500,0},17)==0,"burst damage falls off");
    }
    // ---- mirror ----
    {
        Mirror m;m.position={768,-3264,80};m.yaw=16384;
        auto front=CastStraight({768,-3000,80},{0,-1,0},false);
        AdvanceSpell(front,.2F,{0,0,0});front.position={768,-3000,80};
        const float fast=Length(front.velocity);
        Check(MirrorTakeVoldSpell(m,front).reflected&&front.velocity[1]>0&&!front.from_boss,"front face reflects and frees the bolt");
        Check(Length(front.acceleration)==0&&Near(Length(front.velocity),fast,.01F),"reflection zeroes acceleration and keeps the reached speed");
        AdvanceSpell(front,.2F,{0,0,0});Check(Near(Length(front.velocity),fast,.01F),"reflected bolt flies on at constant speed");
        auto back=CastStraight({768,-3500,80},{0,1,0},false);
        const auto r=MirrorTakeVoldSpell(m,back);
        Check(!r.reflected&&r.instigator_cleared&&back.velocity[1]>0&&!back.from_boss,"back hits pass through but still lose the instigator");
        auto tr=CastTracking({0,0,0},0,0);Check(!MirrorTakeVoldSpell(m,tr).instigator_cleared&&tr.from_boss,"tracking spells ignored");
        Check(MirrorTakeHarrySpell(m,{768,-3600,80})&&!MirrorTakeHarrySpell(m,{0,0,0}),"Flipendo starts one rotation at a time");
        const float total=2*std::sqrt(32768.F/10000/2);
        Check(Near(m.switch_time*2,total,1e-3F),"half-turn time follows sqrt(distance/accel/2)");
        int last=m.yaw;bool monotonic=true;
        for(float t=0;t<total+.1F;t+=1/90.F){AdvanceMirror(m,1/90.F);if(m.rotating&&WrapYaw(m.yaw-last)>16000)monotonic=false;last=m.yaw;}
        Check(!m.rotating&&m.yaw==49152&&monotonic,"mirror eases onto the boss bearing");
    }
    // ---- columns and gargoyles ----
    {
        ColumnTiming timing;Rng rng{3};
        auto cols=ArenaColumns();Column& c=cols[0];
        ColumnEvents e;HitColumn(c,false,false,rng,e,timing);Check(c.state==ColumnState::Stationary,"standing column ignores Harry");
        HitColumn(c,false,true,rng,e,timing);Check(c.state==ColumnState::Stationary,"tracking spells do not wobble");
        HitColumn(c,true,false,rng,e,timing);Check(c.state==ColumnState::Wobbling&&e.wobbled&&e.sounds.back().starts_with("Hub5_sfx.Vold_Pillar_Thump_0"),"Voldemort bolt wobbles");
        for(int i=0;i<340;++i)AdvanceColumn(c,1/90.F,nullptr,e,timing);
        Check(c.state==ColumnState::Wobbling,"teeter plays at half rate: four seconds to topple it");
        for(int i=0;i<30;++i)AdvanceColumn(c,1/90.F,nullptr,e,timing);
        Check(c.state==ColumnState::Stationary,"teeter ends");
        HitColumn(c,true,false,rng,e,timing);HitColumn(c,false,false,rng,e,timing);
        Check(c.state==ColumnState::Falling&&e.started_fall,"Flipendo on a wobbling column topples it");
        // Boss on the fall line, 226 units away -> hit at 0.4/0.5 = 0.8 s.
        const Vec3 boss=Add(c.position,Scale(ColumnFallDirection(c),226));
        ColumnEvents fe;float t=0;
        while(c.state==ColumnState::Falling&&t<5){AdvanceColumn(c,1/90.F,&boss,fe,timing);t+=1/90.F;}
        Check(fe.boss_hit&&Near(t,.8F,.02F)&&fe.bursts.size()==1&&fe.bursts[0].points.size()==13&&fe.bursts[0].notify_boss,"falling column crushes a boss in its path");
        Column& d=cols[1];ColumnEvents de;HitColumn(d,true,false,rng,de,timing);HitColumn(d,false,false,rng,de,timing);
        const Vec3 aside=Add(d.position,Scale(YawVector(d.yaw),150));
        t=0;while(d.state==ColumnState::Falling&&t<5){AdvanceColumn(d,1/90.F,&aside,de,timing);t+=1/90.F;}
        Check(!de.boss_hit&&Near(t,timing.fall_seconds,.02F)&&d.state==ColumnState::Destroyed,"a miss shatters at the end of the fall");
        const auto& pts=de.bursts.back().points;
        Check(std::abs(pts.front()[2]-pts.back()[2])<1&&Length(Sub(pts.back(),pts.front()))>200,"fallen shards lie along the floor");
        Gargoyle g;int stages=0;for(int i=0;i<4;++i){const auto h=HitGargoyle(g,true,rng);if(h.mesh_stage)++stages;}
        Check(stages==3&&!g.alive&&HitGargoyle(g,true,rng).mesh_stage==0,"gargoyle breaks over three hits");
        Gargoyle g2;Check(HitGargoyle(g2,false,rng).mesh_stage==0&&g2.alive,"Harry's spells do not break cover");
    }
    // ---- boss ----
    {
        Boss b;Check(!InitializeBoss(b,BossConfig{{0,0,0},{0,0,0}}),"degenerate radius rejected");
        Check(InitializeBoss(b,ArenaBoss()),"arena boss initializes");
        Check(Near(b.run_radius,205.7F,.5F)&&b.slots==12&&Near(Length2d(Sub(b.position,b.config.mirror)),b.run_radius,.01F),"boss snaps to the 206-unit ring");
        Check(Near(b.yaw_rate,150*65536/(2*kPi*b.run_radius),.1F),"angular speed from GroundSpeed");
        // Slot choice: Harry and Voldemort both on column slots -> step beside Harry.
        b.current_yaw=YawOf(Sub(b.position,b.config.mirror));
        const int first=b.yaw_to_first_column;
        Boss probe=b;probe.position=Add(b.config.mirror,Scale(YawVector(first),206));
        const Vec3 harry_at_col=Add(b.config.mirror,Scale(YawVector(WrapYaw(first+2*5461)),600));
        const int pick=FindYawToHarry(probe,harry_at_col);
        Check(std::abs(NormalizeDelta(pick-WrapYaw(first+5461)))<4||std::abs(NormalizeDelta(pick-WrapYaw(first+3*5461)))<4,"sidesteps to an open slot beside Harry");
        const Vec3 harry_open=Add(b.config.mirror,Scale(YawVector(WrapYaw(first+3*5461)),600));
        Check(std::abs(NormalizeDelta(FindYawToHarry(probe,harry_open)-WrapYaw(first+3*5461)))<4,"from a column slot he moves straight to Harry's open slot");

        Rng rng{42};const Vec3 harry{1400,-3264,40};
        BossEvents e;AdvanceBoss(b,.1F,harry,false,rng,e);Check(b.state==BossState::Idle&&e.spells.empty(),"idle until the encounter trigger");
        TriggerBoss(b);Check(b.state==BossState::Pause,"trigger activates");
        unsigned straight=0,tracking=0;std::vector<std::string> speech;bool ran=false,attacked=false;
        for(int i=0;i<90*12;++i){
            BossEvents f;AdvanceBoss(b,1/90.F,harry,false,rng,f);
            ran|=b.state==BossState::Run;attacked|=b.state==BossState::Attack;
            for(const auto& s:f.spells)(s.kind==VoldSpellKind::Straight?straight:tracking)++;
            speech.insert(speech.end(),f.speech.begin(),f.speech.end());
            Check(Near(Length2d(Sub(b.position,b.config.mirror)),b.run_radius,.5F),"stays on the ring");
        }
        Check(ran&&attacked&&straight>=3&&tracking==0,"phase one: runs, then fires straight volleys only");
        Check(!speech.empty()&&speech.front()==kFirstTalk,"first line is the opening taunt");
        // Own bolts never hurt him; a freed bolt does, once per reeling window.
        BossEvents h;auto own=CastStraight({0,0,0},{1,0,0},false);
        Check(!BossTakeSpell(b,own,h)&&b.health==80,"own spell ignored");
        auto freed=own;freed.from_boss=false;
        Check(BossTakeSpell(b,freed,h)&&b.health==70&&b.state==BossState::HitByColumn&&Has(h.anims,"hit"),"reflected bolt hurts");
        Check(BossTakeSpell(b,freed,h)&&b.health==70,"invulnerable while reeling");
        BossHitByColumn(b,h);Check(b.health==60,"a column still lands while reeling (retail)");
        for(int i=0;i<90*4;++i){BossEvents f;AdvanceBoss(b,1/90.F,harry,false,rng,f);}
        Check(b.state!=BossState::HitByColumn,"recovers after the hit window");
        // Drive to 40 -> phase two.
        for(int hits=0;hits<2;++hits){BossEvents f;BossHitByColumn(b,f);for(int i=0;i<90*4;++i){BossEvents g;AdvanceBoss(b,1/90.F,harry,false,rng,g);if(g.phase_two_started)f.phase_two_started=true;}
            if(hits==1)Check(f.phase_two_started&&!b.phase_one&&b.health==40,"phase two begins at 40 health");}
        straight=tracking=0;
        for(int i=0;i<90*30;++i){BossEvents f;AdvanceBoss(b,1/90.F,harry,false,rng,f);for(const auto& s:f.spells)(s.kind==VoldSpellKind::Straight?straight:tracking)++;}
        Check(tracking>=1&&straight>=8,"phase two alternates tracking shots with double volleys");
        // Kill: four more hits.
        bool defeated=false;unsigned points=0,fireballs=0;float defeat_time=-1,clock=0;
        for(int hits=0;hits<4;++hits){
            BossEvents f;BossHitByColumn(b,f);if(!f.speech.empty()&&f.speech.back()==kDieSpeech)Check(b.state==BossState::Dead,"last hit kills");
            for(int i=0;i<90*4;++i){BossEvents g;AdvanceBoss(b,1/90.F,harry,false,rng,g);clock+=1/90.F;points+=g.house_points;fireballs+=g.fireballs;
                if(g.defeated&&!defeated){defeated=true;defeat_time=clock;Check(Has(g.triggers,"GotoStoryBook"),"defeat fires GotoStoryBook");}}
        }
        for(int i=0;i<90*10;++i){BossEvents g;AdvanceBoss(b,1/90.F,harry,false,rng,g);fireballs+=g.fireballs;}
        Check(b.state==BossState::Dead&&b.health==0&&defeated&&points==60,"eight hits defeat him and award 60 points");
        Check(fireballs==31,"scripted death burst launches 31 fireballs");
        (void)defeat_time;
        BossEvents after;freed.from_boss=false;BossTakeSpell(b,freed,after);BossHitByColumn(b,after);TriggerBoss(b);
        Check(b.state==BossState::Dead&&after.triggers.empty(),"dead boss stays dead");
    }
    {
        Boss b;InitializeBoss(b,ArenaBoss());TriggerBoss(b);Rng rng{1};
        for(int i=0;i<6;++i){BossEvents e;BossColumnDestroyed(b,e);if(i==5)Check(e.phase_two_started,"losing every arena column forces phase two");}
        BossEvents e;BossHarryHurt(b,true,rng,e);Check(b.state==BossState::HarryDead,"Harry's death switches to taunts");
        std::vector<std::string> emotes;
        for(int i=0;i<90*12;++i){BossEvents f;AdvanceBoss(b,1/90.F,{1400,-3264,40},true,rng,f);emotes.insert(emotes.end(),f.emotes.begin(),f.emotes.end());Check(f.spells.empty(),"no shots at a dead Harry");}
        Check(std::ranges::count(emotes,std::string("EmotiveVoldermort37"))>=2,"taunt loop repeats");
    }
    // ---- block corridor ----
    {
        FlipConfig c;c.position={-1535.6F,-1836,73.9F};c.block_end_y=-1407.7F;c.block_start_y=-560;
        QuirrellFlip q;InitializeFlip(q,c);Rng rng{9};
        std::vector<Vec3> blocks{{-1872,-560,-176},{-1680,-656,-176},{-1392,-1328,-176},{-1200,-1500,-176}};
        Check(PickBlock(q,blocks)==2,"flips the most advanced block still short of the nav point");
        std::vector<Vec3> home{{-1872,-560,-176},{-1680,-580,-176}};Check(PickBlock(q,home)==-1,"blocks at their start row are left alone");
        FlipEvents e;AdvanceFlip(q,.1F,{-1536,-400,-150},{},true,blocks,rng,e);Check(e.spells.empty(),"inactive until triggered");
        TriggerFlip(q);
        std::vector<float> shot_times;float t=0;
        for(int i=0;i<90*8;++i){FlipEvents f;AdvanceFlip(q,1/90.F,{-1536,-400,-150},{0,-100,0},true,blocks,rng,f);t+=1/90.F;
            for(const auto& s:f.spells){Check(s.seeks_harry&&s.kind==VoldSpellKind::Straight,"corridor bolts seek Harry");shot_times.push_back(t);}}
        Check(shot_times.size()>=4,"visible Harry draws rapid fire");
        Check(shot_times[1]-shot_times[0]>shot_times[3]-shot_times[2],"intervals halve within a burst");
        InitializeFlip(q,c);TriggerFlip(q);int flipped=-1;
        for(int i=0;i<90*10&&flipped<0;++i){FlipEvents f;AdvanceFlip(q,1/90.F,{-1536,-400,-150},{},false,blocks,rng,f);if(f.flip_block>=0)flipped=f.flip_block;}
        Check(flipped==2,"hidden Harry: Quirrell flips a block back");
        TriggerFlip(q);Check(q.state==FlipState::Idle,"trigger toggles the corridor off");
        FlipEvents near;InitializeFlip(q,c);TriggerFlip(q);
        for(int i=0;i<90*3;++i)AdvanceFlip(q,1/90.F,{-1536,-1700,-150},{},true,home,rng,near);
        Check(near.spells.empty(),"no shots when Harry is within the 175-unit gate");
    }
    std::cout<<"FINAL_COMBAT_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& error){std::cerr<<"FINAL_COMBAT_TESTS=FAIL "<<error.what()<<'\n';return 1;}}
