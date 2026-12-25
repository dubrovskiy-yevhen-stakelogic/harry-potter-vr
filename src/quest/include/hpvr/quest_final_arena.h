#pragma once

// Lev5_Final arena props: Hub5Column (wobble, topple, shatter), Hub5Gargoyle
// (cover that erodes in three hits) and the rotating Mirror of Erised that
// reflects Voldemort's straight spells.
#include "hpvr/quest_final_spells.h"

#include <string>
#include <vector>

namespace hpvr::quest::finale {

struct ShardBurst {
    std::vector<Vec3> points;     // one ColumnShard + SmokeExplo_01 per point
    std::string sound;
    bool notify_boss=false;       // Hub5Column.DestroyColumn -> TriggerSpecial(0)
};

enum class ColumnState : std::uint8_t {Stationary,Wobbling,Falling,Destroyed};

struct ColumnTiming {
    // AActor::PlayAnim (Engine.dll): AnimRate = Rate*SeqRate/N and AnimLast = 1-1/N, so an
    // N-frame clip ends after (N-1)/(Rate*SeqRate): 'teeter' has 60 frames, 'fall' 15, both at 30 fps.
    float teeter_seconds=59/15.0F;
    float fall_seconds=14/15.0F;
    // PlayAnim('fall',fFallAnimRate,1): the clip runs at once while TweenAlpha blends it in over 1 s.
    float fall_tween_seconds=1;
    float fall_rate=.5F;          // Column.fFallAnimRate default
    float hit_range=250,hit_cos=.966F;
};

struct Column {
    Vec3 position{};
    int yaw=0;
    float radius=46,half_height=128;
    int shards=13;                // likely _NumShards default (heuristic scan)
    bool hub5=true;               // Hub5Column notifies the boss
    ColumnState state=ColumnState::Stationary;
    float clock=0;
    float teeter_clock=0;         // pose the fall blends out of
    bool boss_checked=false;
};

struct ColumnEvents {
    std::vector<std::string> sounds;
    std::vector<ShardBurst> bursts;
    bool wobbled=false;           // harry.VoldColumnGotWobbled (narrator harry_159 once)
    bool boss_hit=false;          // BossQuirrel.HandleHitByColumn
    bool started_fall=false;
};

// Direction the authored pillar mesh falls: yaw + 90 degrees.
inline Vec3 ColumnFallDirection(const Column& c){return YawVector(WrapYaw(c.yaw+16384));}

inline ShardBurst DisintegrateAlong(const Vec3& start,int pitch,int yaw,float half_height,int count){
    ShardBurst b;
    if(count<=0)return b;
    const Vec3 gap=RotateByRotator({0,0,half_height*2/static_cast<float>(count)},pitch,yaw,0);
    Vec3 p=Add(start,Scale(gap,.5F));
    for(int i=0;i<count;++i){b.points.push_back(p);p=Add(p,gap);}
    return b;
}

// Trigger / phase-two disintegration: shards stacked upward from the base.
inline ShardBurst DisintegrateColumnUpright(Column& c,ColumnEvents& e){
    Vec3 base=c.position;base[2]+=-c.half_height+c.radius;
    auto b=DisintegrateAlong(base,0,0,c.half_height,c.shards);
    b.sound="Hub5_sfx.voldemorts_pillars_explode";b.notify_boss=c.hub5;
    c.state=ColumnState::Destroyed;e.bursts.push_back(b);return b;
}
// Phase two calls Disintegrate(Location, up): the stack starts at the centre.
inline void DisintegrateColumnInPlace(Column& c,ColumnEvents& e){
    if(c.state==ColumnState::Destroyed)return;
    auto b=DisintegrateAlong(c.position,0,0,c.half_height,c.shards);
    b.sound="Hub5_sfx.voldemorts_pillars_explode";b.notify_boss=c.hub5;
    c.state=ColumnState::Destroyed;e.bursts.push_back(std::move(b));
}
inline void ShatterFallen(Column& c,ColumnEvents& e){
    // fall_dirn = rotation + (pitch 90, yaw -90): the shards lie along the floor.
    const int pitch=16384,yaw=WrapYaw(c.yaw-16384);
    Vec3 start=c.position;start[2]+=-c.half_height+c.radius;
    start=Add(start,RotateByRotator({0,0,c.radius},pitch,yaw,0));
    auto b=DisintegrateAlong(start,pitch,yaw,c.half_height,c.shards);
    b.sound="Hub5_sfx.voldemorts_pillars_explode";b.notify_boss=c.hub5;
    c.state=ColumnState::Destroyed;e.bursts.push_back(std::move(b));
}

// A spell reaches the column. voldemort_straight / voldemort_tracking flag the
// caster family; any other spell is Harry's (Flipendo by vulnerability).
inline void HitColumn(Column& c,bool voldemort_straight,bool voldemort_tracking,Rng& rng,ColumnEvents& e,const ColumnTiming& t){
    if(c.state==ColumnState::Stationary){
        if(!voldemort_straight)return;
        c.state=ColumnState::Wobbling;c.clock=0;e.wobbled=true;
        e.sounds.push_back("Hub5_sfx.Vold_Pillar_Thump_0"+std::to_string(rng.Rand(6)+1));
        return;
    }
    if(c.state==ColumnState::Wobbling&&!voldemort_straight&&!voldemort_tracking){
        c.teeter_clock=c.clock;c.state=ColumnState::Falling;c.clock=0;c.boss_checked=false;e.started_fall=true;
        e.sounds.emplace_back("critters_sfx.norbert_puff");(void)t;
    }
}

inline void AdvanceColumn(Column& c,float dt,const Vec3* boss,ColumnEvents& e,const ColumnTiming& t){
    if(!std::isfinite(dt)||dt<=0)return;
    if(c.state==ColumnState::Wobbling){
        c.clock+=dt;if(c.clock>=t.teeter_seconds){c.state=ColumnState::Stationary;c.clock=0;}
        return;
    }
    if(c.state!=ColumnState::Falling)return;
    c.clock+=dt;
    const float check=.4F/t.fall_rate;
    if(!c.boss_checked&&c.clock>=check){
        c.boss_checked=true;
        if(boss){
            const Vec3 to=Flat(Sub(*boss,c.position));
            if(Length(to)<t.hit_range&&Dot(Normal(to),ColumnFallDirection(c))>t.hit_cos){
                ShatterFallen(c,e);e.boss_hit=true;return;
            }
        }
    }
    if(c.clock>=t.fall_seconds)ShatterFallen(c,e);
}

struct Gargoyle {
    Vec3 position{};
    float radius=50,half_height=134;
    int shards=5,life=0;
    bool alive=true;
};
struct GargoyleHit {
    ShardBurst burst;
    int mesh_stage=0;             // 1 -> broke2, 2 -> broke3, 3 -> destroyed
    bool destroyed=false;
};
inline GargoyleHit HitGargoyle(Gargoyle& g,bool voldemort_spell,Rng& rng){
    GargoyleHit h;
    if(!g.alive||!voldemort_spell)return h;
    h.burst=DisintegrateAlong(g.position,0,0,g.half_height,g.shards);
    if(rng.Frand()<.5F)h.burst.sound="hub5_sfx.norbert_egg_hatching";
    else h.burst.sound=rng.Frand()>.5F?"hub5_sfx.rock_breaking":"hub5_sfx.troll_smasher";
    h.mesh_stage=++g.life;
    if(g.life>=3){g.alive=false;h.destroyed=true;}
    return h;
}
inline const char* GargoyleMesh(int stage){
    return stage<=0?"voldChallengeWholeGargoyleMesh":stage==1?"voldChallengeBrokeGargoyle2Mesh":"voldChallengeBrokeGargoyle3Mesh";
}

// Hub5.Mirror. rotateAccelaration default is read as 10000 by the heuristic
// class-default scan (unconfirmed); the scene may override it.
struct Mirror {
    Vec3 position{};
    int yaw=16384;
    int accel=10000;
    bool rotating=false;
    int start=0,target=0;
    float t=0,switch_time=0;
};

struct MirrorReflection {
    bool reflected=false;
    bool instigator_cleared=false;
};

// spellVoldemortStraight reaching the mirror: the front face reflects it and
// every such bolt (front or back) loses its instigator so it can hurt the boss.
inline MirrorReflection MirrorTakeVoldSpell(const Mirror& m,VoldSpell& s){
    MirrorReflection r;
    if(s.kind!=VoldSpellKind::Straight)return r;
    const Vec3 n=YawVector(m.yaw);
    if(Dot(s.velocity,n)<0){s.velocity=MirrorByNormal(s.velocity,n);s.acceleration={};s.seeks_harry=false;r.reflected=true;}
    s.from_boss=false;r.instigator_cleared=true;
    return r;
}

// Harry's Flipendo: turn to face the boss, accelerating then decelerating.
inline bool MirrorTakeHarrySpell(Mirror& m,const Vec3& boss){
    if(m.rotating)return false;
    m.start=WrapYaw(m.yaw);m.target=YawOf(Sub(boss,m.position));
    int distance=m.target-m.start;if(distance<0)distance+=kFullTurn;
    m.t=0;m.switch_time=std::sqrt(static_cast<float>(distance)/static_cast<float>(std::max(1,m.accel))/2);
    m.rotating=true;
    return true;
}

inline void AdvanceMirror(Mirror& m,float dt){
    if(!m.rotating||!std::isfinite(dt)||dt<=0)return;
    m.t+=dt;
    if(m.t>=m.switch_time*2){m.yaw=m.target;m.rotating=false;return;}
    const float tt=m.t<m.switch_time?m.t:m.switch_time*2-m.t;
    const float yy=tt*tt*static_cast<float>(m.accel);
    m.yaw=m.t<m.switch_time?WrapYaw(m.start+static_cast<std::int64_t>(yy)):WrapYaw(m.target-static_cast<std::int64_t>(yy));
}

} // namespace hpvr::quest::finale
