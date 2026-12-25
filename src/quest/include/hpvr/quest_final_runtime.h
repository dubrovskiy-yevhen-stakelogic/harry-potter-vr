#pragma once

// One owner for every Lev5_Final controller. The scene feeds it map events,
// Harry's pose and Harry's spell hits; it returns presentation and gameplay
// requests in scene-neutral form (Unreal units, tags, sound identities).
// Snapes_Office uses the same runtime for its storybook exit only.
#include "hpvr/quest_final_level.h"

#include <functional>

namespace hpvr::quest::finale {

// Default VoldGridMovers brush extents (a 96 u cube around the pivot).
inline constexpr Vec3 kGridBlockMin{-48,-48,-48},kGridBlockMax{48,48,48};
struct BlockBox {Vec3 min{kGridBlockMin},max{kGridBlockMax};};

// Segment a->b swept by a sphere of radius r against an axis-aligned box.
inline bool SegmentHitsBox(const Vec3& a,const Vec3& b,float r,const Vec3& lo,const Vec3& hi){
    float t0=0,t1=1;
    for(int i=0;i<3;++i){
        const float mn=lo[i]-r,mx=hi[i]+r,d=b[i]-a[i];
        if(std::abs(d)<1e-6F){if(a[i]<mn||a[i]>mx)return false;continue;}
        float u=(mn-a[i])/d,v=(mx-a[i])/d;if(u>v)std::swap(u,v);
        t0=std::max(t0,u);t1=std::min(t1,v);if(t0>t1)return false;
    }
    return true;
}

enum class HarryTarget : std::uint8_t {None,Bottle,Mirror,Column,Gargoyle,Boss,Block};

struct FinaleInput {
    Vec3 harry{},harry_velocity{};
    float harry_radius=17,harry_half_height=42;   // baseHarry collision (scene supplies the real values)
    bool harry_dead=false;
    bool flip_line_of_sight=false;                // LineOfSightTo(Harry) from BossQuirrelFlip; must include the GridMovers
    std::vector<Vec3> blocks;                     // current VoldGridMovers locations
    // Per-block brush bounds relative to each mover Location (Unreal units),
    // in `blocks` order. The authored corridor mixes 96x96x192 and 96^3
    // brushes (all resting at Z -272); the scene loads them from the map package.
    // A block without an entry uses the 96^3 default. Bolts touching a block die.
    std::vector<BlockBox> block_boxes;
    std::function<bool(const Vec3&,const Vec3&)> world_blocks;  // optional BSP segment test (movers are tested here)
};

struct ActorAnim {std::string actor_tag,anim;};

struct FinaleFrame {
    std::vector<std::string> triggers,sounds,speech,emotes;
    std::vector<ActorAnim> anims;
    std::vector<ShardBurst> bursts;
    std::vector<MeshSwap> mesh_swaps;
    std::vector<std::string> destroy_tags;
    std::vector<int> flip_blocks;                 // GridMover index Quirrell pushes back (+Y)
    unsigned harry_damage=0,house_points=0,view_flashes=0,circling_fx=0,lob_fx=0;
    std::vector<Vec3> fireballs;
    std::optional<Interlude> interlude;
    std::optional<FinaleExit> exit;               // after the interlude closes
    bool encounter_started=false,phase_two=false,boss_defeated=false,narrator_wobble=false;
    bool potion_lost=false,potion_won=false;
    struct Cast { Vec3 position{}; bool straight=true; };
    std::vector<Cast> casts;                      // baseSpell.PlaySpellCastSound at the caster (radius 2000)
};

struct FinaleRuntime {
    FinaleLevel level;
    StoryBooks books;
    PotionPuzzle potion;
    Boss boss;
    Mirror mirror;
    std::vector<Column> columns;                  // arena first, then chamber/staging copies
    std::vector<Gargoyle> gargoyles;
    QuirrellFlip flip;
    std::vector<VoldSpell> spells;
    std::uint32_t spell_serial=0;                 // last VoldSpell::serial
    ColumnTiming column_timing;
    Rng rng;
    bool encounter=false,wobble_narrated=false,ready=false;
};

inline bool InitializeFinale(FinaleRuntime& r,FinaleLevel level,StoryBooks books,std::uint32_t seed){
    r=FinaleRuntime{};r.rng.state=seed?seed:1;r.books=std::move(books);
    if(level.stem==kLev5FinalStem){
        if(!InitializePotion(r.potion,level.potion)||!InitializeBoss(r.boss,level.boss))return false;
        r.mirror=level.mirror;
        r.columns=level.arena_columns;r.columns.insert(r.columns.end(),level.other_columns.begin(),level.other_columns.end());
        r.gargoyles=level.arena_gargoyles;r.gargoyles.insert(r.gargoyles.end(),level.other_gargoyles.begin(),level.other_gargoyles.end());
        InitializeFlip(r.flip,level.flip);
    }
    r.level=std::move(level);r.ready=true;return true;
}

inline float BossHealthBar(const FinaleRuntime& r){return r.encounter?std::clamp(BossHealthFraction(r.boss),0.F,1.F):0.F;}

// A map event reached a tag (cutscene `Trigger X`, dispatcher, touch...).
// Returns true when a finale actor consumed it.
inline bool FinaleEvent(FinaleRuntime& r,std::string_view tag_view,FinaleFrame& f){
    if(!r.ready)return false;
    std::string tag(tag_view);for(auto& c:tag)c=static_cast<char>(c>='A'&&c<='Z'?c-'A'+'a':c);
    bool used=false;
    for(const auto& s:r.level.storybooks)if(s.tag==tag){
        f.interlude=StoryBookInterlude(r.books,s.book,s.event_when_done);f.exit=ResolveStoryBookExit(r.level,tag);used=true;
    }
    for(const auto& m:r.level.mesh_swaps)if(m.tag==tag){f.mesh_swaps.push_back(m);used=true;}
    for(const auto& v:r.level.view_flash_tags)if(v==tag){++f.view_flashes;used=true;}
    if(const auto d=r.level.destroy_triggers.find(tag);d!=r.level.destroy_triggers.end()){
        f.destroy_tags.insert(f.destroy_tags.end(),d->second.begin(),d->second.end());used=true;
    }
    if(r.level.stem!=kLev5FinalStem)return used;
    if(tag==r.level.potion_controller_tag){PotionEvents e;TriggerPotion(r.potion,e);f.triggers.insert(f.triggers.end(),e.triggers.begin(),e.triggers.end());
        f.sounds.insert(f.sounds.end(),e.sounds.begin(),e.sounds.end());used=true;}
    if(tag==r.level.flip_tag){TriggerFlip(r.flip);used=true;}
    for(const auto& enc:r.level.encounters)if(enc.tag==tag&&!r.encounter){
        // BossEncounterTrigger: StartBossEncounter (casting allowed) + trigger the boss.
        r.encounter=true;f.encounter_started=true;used=true;
        if(enc.event==r.level.boss_tag)TriggerBoss(r.boss);
    }
    if(tag==r.level.boss_tag&&!used){TriggerBoss(r.boss);used=true;}
    return used;
}

inline void Merge(FinaleFrame& f,const PotionEvents& e){
    f.triggers.insert(f.triggers.end(),e.triggers.begin(),e.triggers.end());
    f.sounds.insert(f.sounds.end(),e.sounds.begin(),e.sounds.end());
}
inline void Merge(FinaleRuntime& r,FinaleFrame& f,ColumnEvents& e){
    f.sounds.insert(f.sounds.end(),e.sounds.begin(),e.sounds.end());
    if(e.wobbled&&!r.wobble_narrated){r.wobble_narrated=true;f.narrator_wobble=true;}
    for(auto& b:e.bursts){
        if(b.notify_boss){BossEvents be;BossColumnDestroyed(r.boss,be);if(be.phase_two_started)f.phase_two=true;}
        f.bursts.push_back(std::move(b));
    }
    if(e.boss_hit){BossEvents be;BossHitByColumn(r.boss,be);f.speech.insert(f.speech.end(),be.speech.begin(),be.speech.end());
        f.emotes.insert(f.emotes.end(),be.emotes.begin(),be.emotes.end());for(auto& a:be.anims)f.anims.push_back({r.level.boss_tag,a});}
    e=ColumnEvents{};
}

// Harry's spell (Flipendo unless flipendo=false) landed on a finale target.
inline void FinaleHarryHit(FinaleRuntime& r,HarryTarget target,unsigned index,bool flipendo,FinaleFrame& f){
    if(!r.ready||r.level.stem!=kLev5FinalStem)return;
    switch(target){
    case HarryTarget::Bottle:{
        if(index>=kBottleCount)return;
        PotionEvents e;const auto hit=HitBottle(r.potion,static_cast<Bottle>(index),flipendo,e);Merge(f,e);
        f.potion_lost|=hit==PotionHit::Lost;f.potion_won|=hit==PotionHit::Won;return;
    }
    case HarryTarget::Mirror:
        if(flipendo&&MirrorTakeHarrySpell(r.mirror,r.boss.position))f.sounds.emplace_back("Hub5_sfx.mirror_rotate");
        return;
    case HarryTarget::Column:{
        // Column/Hub5Column eVulnerableToSpell = SPELL_Flipendo.
        if(!flipendo||index>=r.columns.size())return;
        ColumnEvents e;HitColumn(r.columns[index],false,false,r.rng,e,r.column_timing);Merge(r,f,e);return;
    }
    default:return;
    }
}

inline bool InsideMirrorBox(const Mirror& m,const Vec3& p,float r){
    const Vec3 d=Sub(p,m.position),n=YawVector(m.yaw),side{-n[1],n[0],0};
    return std::abs(Dot(d,n))<=12+r&&std::abs(Dot(d,side))<=80+r&&std::abs(d[2])<=104+r;
}

inline void MergeBoss(FinaleRuntime& r,FinaleFrame& f,BossEvents& be){
    for(auto& s:be.spells){s.serial=++r.spell_serial;r.spells.push_back(s);f.casts.push_back({s.position,s.kind==VoldSpellKind::Straight});}
    f.speech.insert(f.speech.end(),be.speech.begin(),be.speech.end());
    f.emotes.insert(f.emotes.end(),be.emotes.begin(),be.emotes.end());
    f.sounds.insert(f.sounds.end(),be.sounds.begin(),be.sounds.end());
    for(auto& a:be.anims)f.anims.push_back({r.level.boss_tag,a});
    f.triggers.insert(f.triggers.end(),be.triggers.begin(),be.triggers.end());
    f.house_points+=be.house_points;f.circling_fx+=be.circling_fx;f.lob_fx+=be.lob_fx;
    for(const auto& d:be.fireball_directions)f.fireballs.push_back(d);
    if(be.phase_two_started){
        f.phase_two=true;
        // StartBattlePhaseTwo disintegrates every Hub5Column in the level.
        ColumnEvents e;for(auto& c:r.columns)DisintegrateColumnInPlace(c,e);Merge(r,f,e);
    }
    f.boss_defeated|=be.defeated;
    be=BossEvents{};
}

inline void AdvanceFinale(FinaleRuntime& r,float dt,const FinaleInput& in,FinaleFrame& f){
    if(!r.ready||r.level.stem!=kLev5FinalStem||!std::isfinite(dt)||dt<=0)return;
    dt=std::min(dt,.1F);
    PotionEvents pe;AdvancePotion(r.potion,dt,r.rng,pe);Merge(f,pe);
    BossEvents be;AdvanceBoss(r.boss,dt,in.harry,in.harry_dead,r.rng,be);MergeBoss(r,f,be);
    FlipEvents fe;AdvanceFlip(r.flip,dt,in.harry,in.harry_velocity,in.flip_line_of_sight,in.blocks,r.rng,fe);
    for(auto& s:fe.spells){s.serial=++r.spell_serial;r.spells.push_back(s);f.casts.push_back({s.position,s.kind==VoldSpellKind::Straight});}
    if(fe.cast_anim)f.anims.push_back({r.level.flip_tag,"cast"});
    if(fe.flip_block>=0)f.flip_blocks.push_back(fe.flip_block);
    AdvanceMirror(r.mirror,dt);
    ColumnEvents ce;
    for(auto& c:r.columns)AdvanceColumn(c,dt,r.boss.state==BossState::Idle?nullptr:&r.boss.position,ce,r.column_timing);
    Merge(r,f,ce);
    const Vec3 harry_centre=in.harry;
    for(auto& s:r.spells){
        if(!s.alive)continue;
        const Vec3 from=s.position;
        const auto step=AdvanceSpell(s,dt,harry_centre);
        if(step.exploded){
            const auto dmg=BurstDamage(s,harry_centre,in.harry_radius);
            // baseHarry.TakeDamage notifies BossTarget only after StartBossEncounter.
            if(dmg&&!in.harry_dead){f.harry_damage+=dmg;if(r.encounter)BossHarryHurt(r.boss,false,r.rng,be);}
            for(auto& g:r.gargoyles)if(g.alive&&InsideCylinder(s.position,g.position,g.radius+kTrackingBurstRadius,g.half_height)){
                auto h=HitGargoyle(g,true,r.rng);f.bursts.push_back(std::move(h.burst));}
            continue;
        }
        if(!s.alive)continue;
        const Vec3 to=s.position;
        if(in.world_blocks&&in.world_blocks(from,to)){s.alive=false;continue;}
        // The GridMovers are projectile-blocking movers: the corridor's cover.
        bool blocked=false;
        for(std::size_t i=0;i<in.blocks.size()&&!blocked;++i){
            const BlockBox box=i<in.block_boxes.size()?in.block_boxes[i]:BlockBox{};
            blocked=SegmentHitsBox(from,to,kSpellRadius,Add(in.blocks[i],box.min),Add(in.blocks[i],box.max));
        }
        if(blocked){s.alive=false;continue;}
        if(!in.harry_dead&&SegmentHitsCylinder(from,to,kSpellRadius,in.harry,in.harry_radius,in.harry_half_height)){
            f.harry_damage+=s.damage;s.alive=false;if(r.encounter)BossHarryHurt(r.boss,false,r.rng,be);continue;
        }
        if(s.kind==VoldSpellKind::Straight&&InsideMirrorBox(r.mirror,to,kSpellRadius)&&!InsideMirrorBox(r.mirror,from,kSpellRadius)){
            MirrorTakeVoldSpell(r.mirror,s);
            if(!s.from_boss)s.position=Add(from,Scale(Normal(s.velocity),1));   // leave the box after reflecting
        }
        if(!s.from_boss&&r.boss.state!=BossState::Idle&&SegmentHitsCylinder(from,to,kSpellRadius,r.boss.position,25,60)){
            BossEvents hit;if(BossTakeSpell(r.boss,s,hit)){s.alive=false;MergeBoss(r,f,hit);continue;}
        }
        bool consumed=false;
        for(auto& c:r.columns)if(c.state!=ColumnState::Destroyed&&SegmentHitsCylinder(from,to,kSpellRadius,c.position,c.radius,c.half_height)){
            HitColumn(c,s.kind==VoldSpellKind::Straight,s.kind==VoldSpellKind::Tracking,r.rng,ce,r.column_timing);consumed=true;break;
        }
        if(!consumed)for(auto& g:r.gargoyles)if(g.alive&&SegmentHitsCylinder(from,to,kSpellRadius,g.position,g.radius,g.half_height)){
            auto h=HitGargoyle(g,true,r.rng);if(!h.burst.sound.empty())f.sounds.push_back(h.burst.sound);f.bursts.push_back(std::move(h.burst));
            consumed=true;break;
        }
        if(consumed)s.alive=false;
    }
    Merge(r,f,ce);MergeBoss(r,f,be);
    if(in.harry_dead&&r.boss.state!=BossState::HarryDead&&r.boss.state!=BossState::Dead&&r.encounter){
        BossHarryHurt(r.boss,true,r.rng,be);MergeBoss(r,f,be);
    }
    std::erase_if(r.spells,[](const VoldSpell& s){return !s.alive;});
}

} // namespace hpvr::quest::finale
