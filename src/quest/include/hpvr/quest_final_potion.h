#pragma once

// Lev5_Final potion logic puzzle (Hub4 PotionPuzzleControler, Magic/Dummy
// PotionBottle). Five shuffles of six bottles, each followed by one Flipendo choice.
#include "hpvr/quest_final_common.h"

#include <string>
#include <vector>

namespace hpvr::quest::finale {

// Bottle identities follow the owned object names DummyPotionBottle0..4 and
// MagicPotionBottle0.
enum class Bottle : std::uint8_t {Dummy0,Dummy1,Dummy2,Dummy3,Dummy4,Magic};
inline constexpr unsigned kBottleCount=6;
inline constexpr unsigned BottleIndex(Bottle b){return static_cast<unsigned>(b);}

enum class PotionPhase : std::uint8_t {Idle,Reveal,Shuffling,Won,Lost};
enum class PotionHit : std::uint8_t {Ignored,Correct,Won,Lost};

struct PotionConfig {
    std::array<Vec3,kBottleCount> bottle_start{};   // indexed by Bottle
    float ground_speed=600,fast_ground_speed=900;    // class default / level-4 upgrade
    float reveal_seconds=5;
    // Retail measured the frame time at level 4 and only then used the fast
    // schedule; Quest always runs far below the 0.1 s threshold.
    bool high_performance=true;
};

struct PotionEvents {
    std::vector<std::string> triggers;  // map events to fire (PotionShuffeStart1, PotionWin...)
    std::vector<std::string> sounds;    // HPSounds.<group>.<name> identities
    bool flash_started=false;           // dummy bottles spawn potion_flash
    bool turned_blue=false;             // dummy meshes switch to PotionBottleBlueMesh
    bool sparkle_on=false,sparkle_off=false;
    bool collisions_off=false,collisions_on=false;
};

struct PotionPuzzle {
    PotionConfig config;
    PotionPhase phase=PotionPhase::Idle;
    int level=1;                                    // nComplexityLevel
    std::array<Bottle,kBottleCount> slot_bottle{};  // slot -> bottle
    std::array<Vec3,kBottleCount> slot_location{};
    std::array<Vec3,kBottleCount> position{},target{};
    float speed=600,clock=0,flash_clock=-1,swap_timer=0;
    int switches_left=0,rand_val=0,last_rand=-1,sound_val=0,last_sound=-1;
    bool blue=false,sparkle=false,collisions=true,fast=false;
};

inline bool ValidPotionConfig(const PotionConfig& c){
    return std::all_of(c.bottle_start.begin(),c.bottle_start.end(),[](const Vec3& p){return Finite(p);})&&
        c.ground_speed>0&&c.fast_ground_speed>0&&c.reveal_seconds>=0&&c.reveal_seconds<60;
}

inline bool InitializePotion(PotionPuzzle& p,const PotionConfig& c){
    if(!ValidPotionConfig(c))return false;
    p=PotionPuzzle{};p.config=c;p.speed=c.ground_speed;
    // Fixed authored slot order 1..6: Dummy4, Dummy3, Dummy2, Dummy1, Magic, Dummy0.
    p.slot_bottle={Bottle::Dummy4,Bottle::Dummy3,Bottle::Dummy2,Bottle::Dummy1,Bottle::Magic,Bottle::Dummy0};
    for(unsigned s=0;s<kBottleCount;++s)p.slot_location[s]=c.bottle_start[BottleIndex(p.slot_bottle[s])];
    p.position=p.target=c.bottle_start;
    return true;
}

inline int SwitchCount(int level,bool fast){
    int n=level*8;if(level>=4)n-=level;
    if(level>=4&&!fast)n=level==4?18:15;
    return n;
}
inline float SwapPeriod(int level,bool fast){
    switch(level){
    case 1:return .75F;case 2:return .60F;case 3:return .45F;
    case 4:return fast?.40F:.45F;default:return fast?.37F:.45F;
    }
}
inline const char* ShuffleSoundStem(int level){
    return level==1?"potion_shuffle":level==2?"potion_shuffle_fast":"potion_shuffle_faster";
}
inline Bottle BottleAtSlot(const PotionPuzzle& p,unsigned slot){return p.slot_bottle[slot];}
inline unsigned SlotOf(const PotionPuzzle& p,Bottle b){
    for(unsigned s=0;s<kBottleCount;++s)if(p.slot_bottle[s]==b)return s;
    return kBottleCount;
}

// Rotate three neighbouring slots. Clockwise sends slot a->b, b->c, c->a.
inline void RotateSlots(PotionPuzzle& p,unsigned a,unsigned b,unsigned c,bool clockwise){
    const auto ba=p.slot_bottle[a],bb=p.slot_bottle[b],bc=p.slot_bottle[c];
    if(clockwise){p.slot_bottle[b]=ba;p.slot_bottle[c]=bb;p.slot_bottle[a]=bc;}
    else{p.slot_bottle[c]=ba;p.slot_bottle[a]=bb;p.slot_bottle[b]=bc;}
    for(unsigned s:{a,b,c})p.target[BottleIndex(p.slot_bottle[s])]=p.slot_location[s];
}

inline void TriggerPotion(PotionPuzzle& p,PotionEvents& e){
    if(p.phase==PotionPhase::Won||p.phase==PotionPhase::Lost)return;
    if(p.level>=6){p.phase=PotionPhase::Idle;return;}
    p.phase=PotionPhase::Reveal;p.clock=0;
    e.triggers.push_back("PotionShuffeStart"+std::to_string(p.level));
    p.sparkle=true;e.sparkle_on=true;
    if(!p.blue){e.flash_started=true;e.sounds.emplace_back("magic_sfx.spawn_flash");p.flash_clock=0;}
    if(p.level==1)e.sounds.emplace_back("Hub5_sfx.potion_start1");
}

inline void StartSwap(PotionPuzzle& p,Rng& rng,PotionEvents& e){
    // Faithful quirk: the "never repeat" draw only rerolls while equal to the
    // previous pick, so a round's first pattern reuses the last round's value.
    while(p.rand_val==p.last_rand)p.rand_val=rng.Rand(3);
    p.last_rand=p.rand_val;
    switch(p.rand_val){
    case 0:RotateSlots(p,0,1,2,rng.Rand(2)==0);RotateSlots(p,3,4,5,rng.Rand(2)==0);break;
    case 1:RotateSlots(p,1,2,3,rng.Rand(2)==0);break;
    default:RotateSlots(p,2,3,4,rng.Rand(2)==0);break;
    }
    while(p.last_sound==p.sound_val)p.sound_val=rng.Rand(4);
    p.last_sound=p.sound_val;
    e.sounds.push_back(std::string("Hub5_sfx.")+ShuffleSoundStem(p.level)+std::to_string(p.sound_val+1));
    --p.switches_left;p.swap_timer=SwapPeriod(p.level,p.fast);
}

inline void MoveBottles(PotionPuzzle& p,float dt){
    for(unsigned i=0;i<kBottleCount;++i){
        const auto d=Sub(p.target[i],p.position[i]);const float l=Length(d),step=p.speed*dt;
        p.position[i]=l<=step?p.target[i]:Add(p.position[i],Scale(d,step/l));
    }
}

inline void AdvancePotion(PotionPuzzle& p,float dt,Rng& rng,PotionEvents& e){
    if(!std::isfinite(dt)||dt<=0)return;
    dt=std::min(dt,.25F);
    if(p.flash_clock>=0){
        const float before=p.flash_clock;p.flash_clock+=dt;
        if(before<1&&p.flash_clock>=1)e.turned_blue=true;
        if(p.flash_clock>=1.5F){p.blue=true;p.flash_clock=-1;}
    }
    MoveBottles(p,dt);
    if(p.phase==PotionPhase::Reveal){
        p.clock+=dt;
        if(p.clock<p.config.reveal_seconds)return;
        p.sparkle=false;e.sparkle_off=true;
        p.collisions=false;e.collisions_off=true;
        if(p.level==4&&p.config.high_performance&&!p.fast){p.fast=true;p.speed=p.config.fast_ground_speed;}
        p.switches_left=SwitchCount(p.level,p.fast);p.last_rand=-1;p.last_sound=-1;
        p.phase=PotionPhase::Shuffling;
        StartSwap(p,rng,e);return;
    }
    if(p.phase!=PotionPhase::Shuffling)return;
    p.swap_timer-=dt;
    if(p.swap_timer>0)return;
    if(p.switches_left>0){StartSwap(p,rng,e);return;}
    e.triggers.push_back("PotionShuffeEnd"+std::to_string(p.level));
    ++p.level;p.collisions=true;e.collisions_on=true;p.phase=PotionPhase::Idle;
}

// Harry's spell reaches a bottle. Only Flipendo matters and only while the
// controller rests between shuffles (bottle collisions are off mid-shuffle).
// Deviation: retail also accepted hits during the 5 s reveal, which restarted
// the round; the VR port only accepts a choice once the bottles stand still.
inline PotionHit HitBottle(PotionPuzzle& p,Bottle b,bool flipendo,PotionEvents& e){
    if(p.phase!=PotionPhase::Idle||!p.collisions||p.level<=1||p.level>=7||!flipendo)return PotionHit::Ignored;
    if(b!=Bottle::Magic){e.triggers.emplace_back("PotionLose");p.phase=PotionPhase::Lost;return PotionHit::Lost;}
    e.sounds.emplace_back("magic_sfx.spell_trace_correct");
    if(p.level==6){e.triggers.emplace_back("PotionWin");p.level=7;p.phase=PotionPhase::Won;return PotionHit::Won;}
    TriggerPotion(p,e);return PotionHit::Correct;
}

} // namespace hpvr::quest::finale
