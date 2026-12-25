// PREPARED_INC_B: read-back checks for the Lev2_Inc_B
// developer-preview cook (campaign row 7). Included by quest_prepare_assets.cpp
// at file scope, after the scene sources. It checks the
// runtime metadata the Quest loader builds from this cook and the owned level,
// the way PREPARED_INC_A does for row 6.
#include "hpvr/quest_inc_b.h"
#include "hpvr/quest_bush_wither.h"
#include <iostream>

namespace hpvr::quest {
namespace {
namespace fs=std::filesystem;


void VerifyPreparedIncB(const fs::path& root,const QuestMapDescriptor& map,PreparedGeometry& candidate,std::uint32_t card_mask){
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map.package_path);
    const auto audit=inc_b::AuditCensus(census);
    if(!audit.ok())throw std::runtime_error("Lev2_Inc_B census audit: "+audit.problems.front());
    hpvr_hp1_player_start_report start{};
    if(hpvr_hp1_load_player_start_utf8((root/map.package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
        throw std::runtime_error("Lev2_Inc_B player start is invalid");
    const float yaw=start.rotation_units[1]*kTau/65536;
    const auto gnomes=RestorePreparedGnomeClips(candidate,root);
    if(!gnomes.valid)throw std::runtime_error(std::string("Lev2_Inc_B gnome clips rejected: ")+gnomes.error);
    // Tut1Gnome0/tut1gnome1: the generic-cast cook bakes their attack clips (nothing left to restore).
    const auto gnome_cast=std::ranges::count_if(candidate.characters,[](const auto& a){
        return AsciiFold(a.class_name)=="tut1.tut1gnome"&&a.clips.contains("runattack")&&a.clips.contains("knockback");});
    if(gnome_cast!=2)throw std::runtime_error("Lev2_Inc_B gnomes with attack clips: "+std::to_string(gnome_cast));
    ChallengeRuntime challenge;CreatureRuntime creatures;
    if(!LoadChallengeMetadata(census,start,yaw,challenge,map.counts.challenge_scenes,false,UsesSharedLevelExit(map.id),UsesRetailDispatcherDelays(map.id)))
        throw std::runtime_error("Lev2_Inc_B scenes or event graph are incomplete");
    BindMoverAuthoring(candidate.doors,census);
    if(!LoadCreatureMetadata(census,start,yaw,candidate.characters,LoadMoverAttachments(census),creatures))
        throw std::runtime_error("Lev2_Inc_B plants or creatures are incomplete");
    const auto stars=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==3;});
    const auto cards=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==4&&b.card_id==inc_b::kStroulgerCardId;});
    // 14 VT1 + 25 VT2, 6 bushes, 8 BlockAll, no snares or doxies.
    if(stars!=PlacedStarCount(map.id)||creatures.tentacula()!=map.counts.grounds_plants||creatures.census.bushes.size()!=6||
       !creatures.census.snares.empty()||!creatures.census.doxies.empty()||creatures.census.blockers.size()!=8)
        throw std::runtime_error("Lev2_Inc_B creature census differs: stars="+std::to_string(stars)+" tentacula="+
            std::to_string(creatures.tentacula())+" bushes="+std::to_string(creatures.census.bushes.size())+
            " blockers="+std::to_string(creatures.census.blockers.size()));
    if(!cards||!(card_mask&campaign::CardMask(inc_b::kStroulgerCardId)))throw std::runtime_error("WoodChest0 Stroulger card (47) is not cooked");
    for(const auto& b:creatures.census.bushes){
        const auto a=std::ranges::find(candidate.characters,b.actor,&CharacterDraw::actor_reference);
        if(a==candidate.characters.end()||!a->clips.contains("idle"))throw std::runtime_error("spiky bush idle clip missing");
    }
    // kMapBushWitherMesh: one hidden, non-targetable SpikyBushNoThorns draw per
    // bush with its 'wither'; burning a bush shows it in place of the thorned draw.
    unsigned wither_draws=0;
    if(CooksBushWitherMesh(map.id)){
        for(const auto& b:creatures.census.bushes){
            const auto v=std::ranges::find(candidate.characters,bush_wither::VariantReference(b.actor),&CharacterDraw::actor_reference);
            if(v==candidate.characters.end()||v->enabled||v->child_template||!v->clips.contains(std::string(bush_wither::kWitherClip)))
                throw std::runtime_error("SpikyBushNoThorns draw missing for bush "+std::to_string(b.actor));
            ++wither_draws;
        }
        auto cast=candidate.characters;const auto bush=creatures.census.bushes.front().actor;
        creature_sys::Context ctx;ctx.harry={1e6F,1e6F,1e6F};
        if(!creatures.director.ApplySpell(bush,creature_sys::Spell::Incendio,ctx))throw std::runtime_error("spiky bush ignores Incendio");
        PoseCreatures(creatures,cast,{});
        const auto o=std::ranges::find(cast,bush,&CharacterDraw::actor_reference);
        const auto v=std::ranges::find(cast,bush_wither::VariantReference(bush),&CharacterDraw::actor_reference);
        if(o->enabled||!v->enabled||!v->collision_disabled||v->active_clip!=bush_wither::kWitherClip||v->animation_loop||v->animation_time!=0)
            throw std::runtime_error("burnt spiky bush does not show SpikyBushNoThorns");
    }
    // Exit: TriggerChangeLevel -> lev2_hogfront_2 resolves to campaign row 8 through RequestLevelTravel.
    const auto exit=std::ranges::find_if(challenge.graph.nodes(),[](const auto& n){return n.kind==MapEventNodeKind::change_level;});
    const auto* next=exit==challenge.graph.nodes().end()?nullptr:campaign::TravelTarget(map,exit->asset_path);
    if(!next||next->id!=8||exit->asset_path!=map.next_stem)throw std::runtime_error("Lev2_Inc_B exit does not travel to row 8");
    // StarsTrigger: the outcome scene depends on Inc_A's carried stars (5) plus this map's 3.
    const auto outcome=[&](std::uint32_t carried,bool collect){
        auto graph=challenge.graph;graph.SetCarriedStars(carried);
        if(collect)for(const auto& n:challenge.graph.nodes())if(n.kind==MapEventNodeKind::star)(void)graph.CollectStar(n.actor_reference);
        (void)graph.DrainEffects();
        if(!graph.Touch(audit.stars_trigger))throw std::runtime_error("StarsTrigger touch rejected");
        std::int32_t scene=0;
        for(unsigned i=0;i<8&&!scene;++i){(void)graph.Advance(.25F);for(const auto& e:graph.DrainEffects())if(e.kind==MapEventKind::cutscene_start&&!scene)scene=e.actor_reference;}
        return scene;
    };
    const auto low=outcome(0,true),some=outcome(3,true),all=outcome(5,true);  // 3, 6 and 8 stars
    if(!low||!some||!all||low==some||some==all||low==all)throw std::runtime_error("StarsTrigger outcomes are not three distinct scenes");
    unsigned particles=0,particle_triggers=0;
    for(const auto& n:challenge.graph.nodes()){particles+=n.kind==MapEventNodeKind::particle;particle_triggers+=n.kind==MapEventNodeKind::particle_trigger;}
    std::cout<<"PREPARED_INC_B=PASS scenes="<<challenge.scenes.size()<<" stars="<<stars<<" gnomes="<<gnome_cast<<" restored_gnome_clips="<<gnomes.actors
        <<" tentacula="<<creatures.tentacula()<<" bushes="<<creatures.census.bushes.size()<<" blockers="<<creatures.census.blockers.size()
        <<" repeat_triggers="<<creatures.repeat_triggers.size()<<" stroulger_card="<<cards<<" particle_fx="<<particles
        <<" particle_triggers="<<particle_triggers<<" stars_scenes="<<low<<'/'<<some<<'/'<<all<<" exit="<<exit->asset_path
        <<" report_card_touchable="<<(audit.report_card_touchable?"YES":"NO")<<" movers="<<candidate.doors.size()
        <<" bush_wither_draws="<<wither_draws<<'\n';
}

}  // namespace
}  // namespace hpvr::quest
