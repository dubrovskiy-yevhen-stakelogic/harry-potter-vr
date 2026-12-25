#include "hpvr/quest_gnome_ambush.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest;

int main(){try{
    unsigned checks=0;
    const auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    for(float hz:{72.F,90.F,120.F}){
        const float dt=1/hz;
        auto g=gnome_ambush::Make({0,0,0},{6,0,0});
        gnome_ambush::Input in;in.harry={-10,0,0};in.harry_beans=10;
        auto out=gnome_ambush::Advance(g,in,1.F);
        check(g.phase==gnome_ambush::Phase::Waiting&&g.position[0]==0,"dormant gnome waits for its trigger");
        check(gnome_ambush::Wake(g)&&!gnome_ambush::Wake(g),"Mover10 Event wakes the gnome once");
        for(unsigned f=0;f<unsigned(hz*2.F);++f)out=gnome_ambush::Advance(g,in,dt);
        check(g.phase==gnome_ambush::Phase::Hiding&&g.position[0]>4.F,"gnome runs to its safespot at GroundSpeed");
        for(unsigned f=0;f<unsigned(hz*2.F);++f)out=gnome_ambush::Advance(g,in,dt);
        check(g.phase==gnome_ambush::Phase::Lurking,"gnome lurks after arriving and looking around");
        for(unsigned f=0;f<unsigned(hz);++f)out=gnome_ambush::Advance(g,in,dt);
        check(g.phase==gnome_ambush::Phase::Lurking,"gnome without line of sight stays hidden");
        in.sees_harry=true;in.harry={0,0,0};
        float seen=0;
        for(;seen<.9F&&g.phase==gnome_ambush::Phase::Lurking;seen+=dt)out=gnome_ambush::Advance(g,in,dt);  // sleep(0.8) loop
        check(g.phase==gnome_ambush::Phase::Chasing&&out.sound==gnome_ambush::Sound::Spot,"line of sight starts the attack");
        unsigned damage=0,dropped=0;
        for(unsigned f=0;f<unsigned(hz*3.F)&&!damage;++f){out=gnome_ambush::Advance(g,in,dt);damage+=out.damage;dropped+=out.beans_dropped;}
        check(damage==2&&dropped==3&&g.phase==gnome_ambush::Phase::Taunting,"bump deals iDamageCaused and knocks out three beans");
        check(!g.trail.empty(),"chase records a path trace to retreat along");
        std::vector<std::array<float,3>> beans{{1,0,0},{.5F,0,.5F},{40,0,0}};
        in.loose_beans=&beans;
        out=gnome_ambush::Advance(g,in,dt);
        check(out.sound==gnome_ambush::Sound::Laugh&&std::string(out.clip)=="runnormal","PickupBeans begins with a laugh and loops runnormal");
        bool early_taunt=false;
        for(unsigned f=0;f<unsigned(hz*.9F);++f){out=gnome_ambush::Advance(g,in,dt);early_taunt|=std::string(out.clip)=="tauntass"||out.sound!=gnome_ambush::Sound::None;}
        check(!early_taunt&&g.phase==gnome_ambush::Phase::Taunting&&std::abs(g.yaw-std::atan2(g.position[0],g.position[2]))<.01F,
              "for TimeToTaunt the gnome only faces away from Harry");
        int taken=0;unsigned taunts=0,tauntass=0;
        for(unsigned f=0;f<unsigned(hz*5.F);++f){
            out=gnome_ambush::Advance(g,in,dt);
            if(out.bean_taken>=0){beans.erase(beans.begin()+out.bean_taken);++taken;}
            taunts+=out.sound==gnome_ambush::Sound::Taunt;tauntass+=std::string(out.clip)=="tauntass";
        }
        check(taken==2&&beans.size()==1,"gnome steals the loose beans within 150 uu only");
        check(taunts==1&&tauntass>0,"after collecting beans the gnome taunts once when none is left in range");
        in.sees_harry=false;
        for(unsigned f=0;f<unsigned(hz*6.F);++f)out=gnome_ambush::Advance(g,in,dt);
        check(g.phase!=gnome_ambush::Phase::Looting&&g.phase!=gnome_ambush::Phase::Taunting,"gnome leaves the bean pile");
        auto poor=gnome_ambush::Make({0,0,0},{0,0,0});poor.phase=gnome_ambush::Phase::Chasing;
        gnome_ambush::Input broke;broke.sees_harry=true;broke.harry={.1F,0,0};broke.harry_beans=1;
        out=gnome_ambush::Advance(poor,broke,dt);
        check(out.beans_dropped==1,"DropBeans is clamped to Harry's beans");
        {
            // No bean in range on the first scan: bCanTaunt is still false, so no taunt.
            auto bare=gnome_ambush::Make({0,0,0},{0,0,0});bare.phase=gnome_ambush::Phase::Looting;
            std::vector<std::array<float,3>> none{{40,0,0}};gnome_ambush::Input empty;empty.harry={-1,0,0};empty.loose_beans=&none;
            out=gnome_ambush::Advance(bare,empty,dt);
            check(bare.phase==gnome_ambush::Phase::Hiding&&out.sound==gnome_ambush::Sound::None&&std::string(out.clip)!="tauntass",
                  "no bean on the first scan: silently hide");
            // tauntass ends on AnimEnd and freezes TimeInPickupBeans meanwhile.
            auto taunter=gnome_ambush::Make({0,0,0},{0,0,0});taunter.phase=gnome_ambush::Phase::Looting;taunter.can_taunt=true;
            out=gnome_ambush::Advance(taunter,empty,dt);
            check(taunter.taunt_anim&&out.sound==gnome_ambush::Sound::Taunt&&std::string(out.clip)=="tauntass"&&!out.loop,"bCanTaunt: taunt1-4 and tauntass");
            for(unsigned f=0;f<unsigned(hz*2.F);++f){out=gnome_ambush::Advance(taunter,empty,dt);check(out.sound==gnome_ambush::Sound::None,"taunt plays once");}
            check(taunter.phase==gnome_ambush::Phase::Looting&&std::string(out.clip)=="tauntass","tauntass holds the gnome until AnimEnd");
            empty.clip_finished=true;out=gnome_ambush::Advance(taunter,empty,dt);
            check(taunter.phase==gnome_ambush::Phase::Hiding&&out.sound==gnome_ambush::Sound::None,"after tauntass the gnome hides without a second taunt");
        }
        check(gnome_ambush::Defeat(g)&&!gnome_ambush::Undefeated(g)&&!gnome_ambush::Defeat(g),"Flipendo hands the gnome to the knockback layer");
        const auto before=g.position;out=gnome_ambush::Advance(g,in,dt);
        check(g.position==before&&!out.damage,"defeated gnome is inert");
    }
    auto g=gnome_ambush::Make({0,0,0},{0,0,0});g.phase=gnome_ambush::Phase::Chasing;
    gnome_ambush::Input far;far.harry={1000,0,0};far.sees_harry=true;
    for(unsigned f=0;f<600&&g.phase==gnome_ambush::Phase::Chasing;++f)(void)gnome_ambush::Advance(g,far,.05F);
    check(g.phase==gnome_ambush::Phase::Retreating,"gnome gives up after 160 trace points");
    for(unsigned f=0;f<4000&&g.phase!=gnome_ambush::Phase::Lurking;++f)(void)gnome_ambush::Advance(g,far,.05F);
    check(std::abs(g.position[0])<.01F,"gnome retraces its path home");
    {
        // Line of sight drops mid-chase: run on to HarryAt, then FindHide.
        auto c=gnome_ambush::Make({0,0,0},{0,0,0});c.phase=gnome_ambush::Phase::Lurking;c.next_look=1e-6F;
        gnome_ambush::Input seen;seen.harry={4,0,0};seen.sees_harry=true;seen.harry_beans=5;
        (void)gnome_ambush::Advance(c,seen,.05F);
        check(c.phase==gnome_ambush::Phase::Chasing,"spotted Harry");
        for(unsigned f=0;f<5;++f)(void)gnome_ambush::Advance(c,seen,.05F);
        gnome_ambush::Input hidden=seen;hidden.sees_harry=false;hidden.harry={4,0,6}; // Harry ducked out of sight
        (void)gnome_ambush::Advance(c,hidden,.05F);
        check(c.phase==gnome_ambush::Phase::Chasing,"losing sight does not end the chase at once");
        bool tracked_live=false;
        for(unsigned f=0;f<200&&c.phase==gnome_ambush::Phase::Chasing;++f){
            (void)gnome_ambush::Advance(c,hidden,.05F);tracked_live|=std::abs(c.position[2])>1e-4F;
        }
        check(!tracked_live,"without sight the gnome heads to the last-seen point, not Harry's live position");
        check(c.phase==gnome_ambush::Phase::Retreating&&std::abs(c.position[0]-4.F)<.03F,"gnome reaches HarryAt before it retreats");
        auto d=gnome_ambush::Make({0,0,0},{0,0,0});d.phase=gnome_ambush::Phase::Lurking;d.next_look=1e-6F;
        (void)gnome_ambush::Advance(d,seen,.05F);
        for(unsigned f=0;f<5;++f)(void)gnome_ambush::Advance(d,hidden,.05F);
        gnome_ambush::Input back=hidden;back.sees_harry=true;
        unsigned hit=0;
        for(unsigned f=0;f<200&&!hit;++f)hit+=gnome_ambush::Advance(d,back,.05F).damage;
        check(hit==2,"regaining sight on the way to HarryAt resumes the chase");
    }
    {   // waitforAttack looks once per 0.8 s; FindHide attacks again when a trace point takes over 1 s.
        gnome_ambush::Input in;in.harry={4,0,0};in.sees_harry=true;
        auto w=gnome_ambush::Make({0,0,0},{0,0,0});w.phase=gnome_ambush::Phase::Lurking;
        for(unsigned f=0;f<4;++f)(void)gnome_ambush::Advance(w,in,.1F);
        check(w.phase==gnome_ambush::Phase::Lurking,"no look during the first sleep(0.5)");
        for(unsigned f=0;f<2;++f)(void)gnome_ambush::Advance(w,in,.1F);
        check(w.phase==gnome_ambush::Phase::Chasing||w.jump_anim,"then Harry is spotted");
        auto r=gnome_ambush::Make({0,0,0},{0,0,0});r.phase=gnome_ambush::Phase::Retreating;r.trail={{0,0,0},{50,0,0}};
        for(unsigned f=0;f<12&&r.phase==gnome_ambush::Phase::Retreating;++f)(void)gnome_ambush::Advance(r,in,.1F);
        check(r.phase==gnome_ambush::Phase::Chasing&&r.trail.size()==2,"TimeoutAttack keeps the trace");
    }
    check(gnome_ambush::Advance(g,far,NAN).damage==0,"invalid frame time is ignored");
    {   // Tut1Gnome.uc Rand() variants, pant on attack, 1-in-3 tauntjump.
        using gnome_ambush::Sound;using gnome_ambush::SoundName;
        check(SoundName(Sound::Spot,3)=="spoth4"&&SoundName(Sound::Hit,2).empty()&&SoundName(Sound::Hit,5)=="hit6"&&
              SoundName(Sound::Laugh,3)=="laugh5"&&SoundName(Sound::Pant,0)=="pant2"&&SoundName(Sound::Jump,2)=="jump3"&&
              SoundName(Sound::Taunt,4).empty()&&gnome_ambush::VariantCount(Sound::Hit)==6,"retail variant tables");
        check(SoundName(Sound::Fall,0)=="fall1"&&SoundName(Sound::Fall,4)=="fall5"&&SoundName(Sound::Fall,5).empty()&&
              SoundName(Sound::Dazed,2)=="dazed3"&&SoundName(Sound::Dazed,3).empty()&&SoundName(Sound::Dazed,5).empty()&&
              gnome_ambush::VariantCount(Sound::Fall)==5&&gnome_ambush::VariantCount(Sound::Dazed)==6,"knockback fall and stunned dazed tables");
        std::array<unsigned,4> spot{};std::array<unsigned,6> hit{};unsigned jumps=0,pants=0,starts=0,silent_hits=0;
        for(std::uint32_t seed=1;seed<=600;++seed){
            auto j=gnome_ambush::Make({0,0,0},{0,0,0},seed*2654435761U);j.phase=gnome_ambush::Phase::Lurking;j.next_look=1e-6F;
            gnome_ambush::Input in;in.sees_harry=true;in.harry={2,0,0};in.harry_beans=5;in.can_jump=true;
            auto out=gnome_ambush::Advance(j,in,.02F);++starts;
            check(out.sound==Sound::Spot&&out.variant<4,"sight plays one of spoth1-4");++spot[out.variant];
            if(out.extra_sound==Sound::Jump){
                ++jumps;check(j.phase==gnome_ambush::Phase::Lurking&&j.jump_anim&&std::string(out.clip)=="tauntjump"&&!out.loop,"jump holds the attack for tauntjump");
                out=gnome_ambush::Advance(j,in,.02F);check(std::string(out.clip)=="tauntjump"&&out.sound==Sound::None,"tauntjump plays until AnimEnd");
                in.clip_finished=true;out=gnome_ambush::Advance(j,in,.02F);in.clip_finished=false;
                check(j.phase==gnome_ambush::Phase::Chasing&&out.sound==Sound::Pant,"FinishAnim, then pant and attackHarry");++pants;
            }else{check(out.extra_sound==Sound::Pant&&j.phase==gnome_ambush::Phase::Chasing,"no jump: pant and attack at once");++pants;}
            for(unsigned f=0;f<400&&!out.damage;++f)out=gnome_ambush::Advance(j,in,.02F);
            check(out.damage==2&&out.sound==Sound::Hit&&out.variant<6,"bump picks one of Rand(6)");++hit[out.variant];
            silent_hits+=SoundName(Sound::Hit,out.variant).empty();
        }
        check(pants==starts,"every attack pants once");
        check(jumps>120&&jumps<280,"about one attack in three jumps");
        check(std::ranges::all_of(spot,[](unsigned n){return n>80;})&&std::ranges::all_of(hit,[](unsigned n){return n>40;})&&silent_hits==hit[2],
              "every spoth and hit variant is reachable, hit case 2 is silent");
        gnome_ambush::Input no_clip;no_clip.sees_harry=true;no_clip.harry={2,0,0};
        for(std::uint32_t seed=1;seed<=60;++seed){auto k=gnome_ambush::Make({0,0,0},{0,0,0},seed);k.phase=gnome_ambush::Phase::Lurking;k.next_look=1e-6F;
            check(gnome_ambush::Advance(k,no_clip,.02F).extra_sound==Sound::Pant&&k.phase==gnome_ambush::Phase::Chasing,"without a tauntjump clip the jump is skipped");}
        auto k=gnome_ambush::Make({0,0,0},{0,0,0},3);k.phase=gnome_ambush::Phase::Lurking;k.next_look=1e-6F;k.jump_anim=true;
        unsigned held=0;for(unsigned f=0;f<400&&k.phase==gnome_ambush::Phase::Lurking;++f){(void)gnome_ambush::Advance(k,no_clip,.02F);++held;}
        check(k.phase==gnome_ambush::Phase::Chasing&&held>=140&&held<=152,"tauntjump without AnimEnd ends at the 3 s cap");
    }
    std::cout<<"GNOME_AMBUSH_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"GNOME_AMBUSH_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
