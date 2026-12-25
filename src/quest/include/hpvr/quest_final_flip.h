#pragma once

// Hub5.BossQuirrelFlip, the Lev5_Final block corridor. Quirrell stands at the
// far end, shoots look-ahead seeking straight spells at a visible Harry and
// otherwise casts Flipendo at the most advanced pushed block to send it back.
#include "hpvr/quest_final_spells.h"

#include <vector>

namespace hpvr::quest::finale {

enum class FlipState : std::uint8_t {Idle,PauseFirst,PauseSecond,ShootHarry,ShootBlock};

struct FlipConfig {
    Vec3 position{};
    float block_end_y=0;              // ClosestBlockPosNavPointTag Y
    float block_start_y=0;            // first block's authored Y
    float cast_anim_seconds=.5F;      // 'cast' clip length at play rate 2.0
    Vec3 muzzle_offset{0,0,45-50};    // EyeHeight 45 + FireOffset -50
    float aim_axis_gate=175;          // |Harry.Y - Y| must exceed this to shoot
};

struct FlipEvents {
    std::vector<VoldSpell> spells;
    int flip_block=-1;                // index of the block Quirrell flips back
    bool cast_anim=false;
};

struct QuirrellFlip {
    FlipConfig config;
    FlipState state=FlipState::Idle;
    bool active=false,harry_visible=false,last_visible=false;
    float clock=0,sleep_time=0,time_between_shots=3.25F;
    int rapid_shots=0,target_block=-1;
    bool fired=false;
    int facing_yaw=0;
};

inline constexpr float kFlipShootDelay=.4F;

inline void InitializeFlip(QuirrellFlip& q,const FlipConfig& c){q=QuirrellFlip{};q.config=c;}

// Trigger toggles the corridor between idle and active.
inline void TriggerFlip(QuirrellFlip& q){
    q.active=!q.active;q.clock=0;q.fired=false;
    q.state=q.active?FlipState::PauseFirst:FlipState::Idle;
}

// stateShootBlock.BeginState: among the blocks still short of the nav point
// (Y above it) that have left their start row, the one closest to the nav.
inline int PickBlock(const QuirrellFlip& q,const std::vector<Vec3>& blocks){
    float closest=-50000;int pick=-1;
    for(std::size_t i=0;i<blocks.size();++i){
        const float d=q.config.block_end_y-blocks[i][1];
        if(d>closest&&d<0&&std::abs(blocks[i][1]-q.config.block_start_y)>40){pick=static_cast<int>(i);closest=d;}
    }
    return pick;
}

// line_of_sight is the scene's LineOfSightTo(Harry) answer for this frame.
inline void AdvanceFlip(QuirrellFlip& q,float dt,const Vec3& harry,const Vec3& harry_velocity,bool line_of_sight,
    const std::vector<Vec3>& blocks,Rng& rng,FlipEvents& e){
    if(!std::isfinite(dt)||dt<=0||!Finite(harry))return;
    dt=std::min(dt,.25F);
    q.facing_yaw=YawOf(Flat(Sub(harry,q.config.position)));
    if(q.state==FlipState::Idle)return;
    q.clock+=dt;
    switch(q.state){
    case FlipState::PauseFirst:
        if(q.clock<q.sleep_time)return;
        q.last_visible=q.harry_visible;q.harry_visible=line_of_sight;
        if(q.harry_visible&&std::abs(harry[1]-q.config.position[1])>q.config.aim_axis_gate){
            if(++q.rapid_shots>7)q.last_visible=false;
            if(!q.last_visible){q.time_between_shots=3.25F;q.rapid_shots=0;}
            q.state=FlipState::ShootHarry;q.clock=0;q.fired=false;e.cast_anim=true;
            return;
        }
        q.sleep_time=std::max(0.F,4+2*rng.Frand()-q.sleep_time);
        q.state=FlipState::PauseSecond;q.clock=0;
        return;
    case FlipState::PauseSecond:
        if(q.clock<q.sleep_time)return;
        q.target_block=PickBlock(q,blocks);
        if(q.target_block<0){q.state=FlipState::PauseFirst;q.clock=0;return;}
        q.state=FlipState::ShootBlock;q.clock=0;q.fired=false;e.cast_anim=true;
        return;
    case FlipState::ShootHarry:{
        const float wait=q.time_between_shots>=kFlipShootDelay?kFlipShootDelay:q.time_between_shots;
        if(!q.fired&&q.clock>=wait){
            q.fired=true;
            const Vec3 muzzle=Add(q.config.position,RotateByRotator(q.config.muzzle_offset,0,q.facing_yaw,0));
            e.spells.push_back(CastStraight(muzzle,AimLookAhead(harry,harry_velocity,muzzle,kStraightSpeed),true));
        }
        if(q.clock<std::max(wait,q.config.cast_anim_seconds))return;
        q.sleep_time=std::max(0.F,q.time_between_shots-kFlipShootDelay);
        q.time_between_shots=std::max(0.F,q.time_between_shots*.5F);
        q.state=FlipState::PauseFirst;q.clock=0;
        return;
    }
    case FlipState::ShootBlock:
        if(!q.fired&&q.clock>=kFlipShootDelay){q.fired=true;e.flip_block=q.target_block;}
        if(q.clock<std::max(kFlipShootDelay,q.config.cast_anim_seconds))return;
        q.state=FlipState::PauseFirst;q.clock=0;
        return;
    default:return;
    }
}

} // namespace hpvr::quest::finale
