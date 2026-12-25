#include "hpvr/quest_final_potion.h"

#include <iostream>
#include <set>
#include <stdexcept>

using namespace hpvr::quest::finale;

namespace {
unsigned checks=0;
void Check(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
bool Has(const std::vector<std::string>& v,const std::string& s){return std::ranges::find(v,s)!=v.end();}

PotionConfig Table(){
    // Owned Lev5_Final bottle locations (DummyPotionBottle0..4, MagicPotionBottle0)
    // are loaded by the owned-data test; here a synthetic row of six.
    PotionConfig c;
    for(unsigned i=0;i<kBottleCount;++i)c.bottle_start[i]={-1100.F+48.F*static_cast<float>(i),1817,0};
    return c;
}
PotionEvents Run(PotionPuzzle& p,Rng& rng,float seconds,float hz){
    PotionEvents all;
    for(float t=0;t<seconds;t+=1/hz){
        PotionEvents e;AdvancePotion(p,1/hz,rng,e);
        all.triggers.insert(all.triggers.end(),e.triggers.begin(),e.triggers.end());
        all.sounds.insert(all.sounds.end(),e.sounds.begin(),e.sounds.end());
        all.turned_blue|=e.turned_blue;all.collisions_off|=e.collisions_off;all.collisions_on|=e.collisions_on;
        if(p.phase==PotionPhase::Idle&&t>1)break;
    }
    return all;
}
bool Permutation(const PotionPuzzle& p){
    std::set<unsigned> seen;for(auto b:p.slot_bottle)seen.insert(BottleIndex(b));return seen.size()==kBottleCount;
}
}

int main(){try{
    Check(SwitchCount(1,true)==8&&SwitchCount(2,true)==16&&SwitchCount(3,true)==24&&SwitchCount(4,true)==28&&SwitchCount(5,true)==35,
        "fast schedule switch counts follow level*8 minus level from level 4");
    Check(SwitchCount(4,false)==18&&SwitchCount(5,false)==15,"slow machines use the reduced retail counts");
    Check(SwapPeriod(1,true)==.75F&&SwapPeriod(4,true)==.40F&&SwapPeriod(5,true)==.37F&&SwapPeriod(5,false)==.45F,"swap periods");

    PotionPuzzle p;Check(!InitializePotion(p,PotionConfig{{{{NAN,0,0}}}}),"non-finite bottle rejected");
    Check(InitializePotion(p,Table()),"table initializes");
    Check(SlotOf(p,Bottle::Magic)==4&&BottleAtSlot(p,0)==Bottle::Dummy4&&BottleAtSlot(p,5)==Bottle::Dummy0,"authored slot order");
    PotionEvents e;
    Check(HitBottle(p,Bottle::Magic,true,e)==PotionHit::Ignored,"no choice before the first shuffle");

    // Rotation bookkeeping: clockwise sends a->b->c->a, counter-clockwise inverts.
    {
        PotionPuzzle r;InitializePotion(r,Table());const auto before=r.slot_bottle;
        RotateSlots(r,0,1,2,true);Check(r.slot_bottle[1]==before[0]&&r.slot_bottle[2]==before[1]&&r.slot_bottle[0]==before[2],"clockwise rotation");
        Check(r.target[BottleIndex(before[0])]==r.slot_location[1],"moved bottle heads for its new slot");
        RotateSlots(r,0,1,2,false);Check(r.slot_bottle==before,"counter-clockwise undoes clockwise");
    }

    // Full winning play-through at three refresh rates.
    for(float hz:{72.F,90.F,120.F}){
        PotionPuzzle q;InitializePotion(q,Table());Rng rng{1234};
        PotionEvents start;TriggerPotion(q,start);
        Check(Has(start.triggers,"PotionShuffeStart1")&&Has(start.sounds,"Hub5_sfx.potion_start1")&&start.flash_started,"round one starts with hint, sound and flash");
        for(int round=1;round<=5;++round){
            const auto ev=Run(q,rng,60,hz);
            Check(q.phase==PotionPhase::Idle&&q.level==round+1,"shuffle completes and advances the level");
            Check(Has(ev.triggers,"PotionShuffeEnd"+std::to_string(round)),"shuffle end event");
            Check(ev.collisions_off&&ev.collisions_on&&Permutation(q),"collisions toggle; slots stay a permutation");
            if(round==1)Check(ev.turned_blue&&q.blue,"dummies turn blue once");
            const unsigned expected=static_cast<unsigned>(SwitchCount(round,true));
            unsigned swaps=0;for(const auto& s:ev.sounds)if(s.find("potion_shuffle")!=std::string::npos)++swaps;
            Check(swaps==expected,"one shuffle sound per switch, independent of refresh rate");
            for(unsigned b=0;b<kBottleCount;++b)Check(Length(Sub(q.position[b],q.slot_location[SlotOf(q,static_cast<Bottle>(b))]))<1,"bottles rest on their slots");
            PotionEvents hit;
            if(round<5){
                Check(HitBottle(q,Bottle::Magic,false,hit)==PotionHit::Ignored,"other spells do not choose");
                Check(HitBottle(q,Bottle::Magic,true,hit)==PotionHit::Correct&&Has(hit.triggers,"PotionShuffeStart"+std::to_string(round+1)),
                    "correct choice starts the next round");
                Check(!hit.flash_started,"flash only once");
            }else{
                Check(HitBottle(q,Bottle::Magic,true,hit)==PotionHit::Won&&Has(hit.triggers,"PotionWin")&&q.level==7,"fifth correct choice wins");
                PotionEvents again;TriggerPotion(q,again);Check(again.triggers.empty(),"won puzzle stays finished");
            }
        }
    }
    // Hits during the reveal or the shuffle are ignored.
    {
        PotionPuzzle q;InitializePotion(q,Table());Rng rng{5};PotionEvents s;TriggerPotion(q,s);Run(q,rng,60,90);
        PotionEvents h;HitBottle(q,Bottle::Magic,true,h);
        Check(HitBottle(q,Bottle::Dummy2,true,h)==PotionHit::Ignored,"reveal hits ignored");
        for(int i=0;i<540;++i){PotionEvents m;AdvancePotion(q,1/90.F,rng,m);}
        Check(q.phase==PotionPhase::Shuffling&&HitBottle(q,Bottle::Dummy2,true,h)==PotionHit::Ignored,"mid-shuffle hits ignored");
    }
    // Losing.
    {
        PotionPuzzle q;InitializePotion(q,Table());Rng rng{7};PotionEvents s;TriggerPotion(q,s);Run(q,rng,60,90);
        const auto wrong=BottleAtSlot(q,SlotOf(q,Bottle::Magic)==0?1:0);
        PotionEvents hit;Check(HitBottle(q,wrong,true,hit)==PotionHit::Lost&&Has(hit.triggers,"PotionLose"),"dummy choice fires PotionLose");
        Check(HitBottle(q,Bottle::Magic,true,hit)==PotionHit::Ignored,"no recovery after losing");
    }
    // Retail quirk: the first pattern of a round reuses the previous round's last pattern value.
    {
        PotionPuzzle q;InitializePotion(q,Table());Rng rng{99};PotionEvents s;TriggerPotion(q,s);Run(q,rng,60,90);
        const int carried=q.rand_val;PotionEvents h;HitBottle(q,Bottle::Magic,true,h);
        for(int i=0;i<451;++i){PotionEvents r;AdvancePotion(q,1/90.F,rng,r);}
        Check(q.phase==PotionPhase::Shuffling&&q.last_rand==carried,"first switch of round two repeats round one's last pattern");
    }
    std::cout<<"FINAL_POTION_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& error){std::cerr<<"FINAL_POTION_TESTS=FAIL "<<error.what()<<'\n';return 1;}}
