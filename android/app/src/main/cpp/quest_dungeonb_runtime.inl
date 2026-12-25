// QuestScene side of hpvr::quest::dungeonb (Lev3_DungeonB and
// any other map whose census has a Hub3.BloodyBaron). The pure adapter is
// quest_dungeonb_scene.inl; this file owns the calls into audio, the graph,
// health and death. Included after quest_creature_runtime.inl.
//
// Order per tick (AdvanceChallenge): Director::Advance -> graph Touch/Signal
// requests -> Baron poses -> scene actions. The graph effects those requests
// produce are drained by AdvanceChallenge's reduce_effects later in the same
// frame, where Director::Apply sees every actor_trigger first.
// Returns false when the frame must stop (Harry died).
bool QuestScene::AdvanceChallengeDungeonB(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;auto& d=s.dungeonb;
    if(!d.loaded())return true;
    const bool cutscene=IsCutscenePlaying();
    const auto world=AddVector(RotateYaw(body,-c.source_yaw),c.source_origin);
    const std::array<float,3> unreal{-world[2]/kMetersPerUnrealUnit,world[0]/kMetersPerUnrealUnit,world[1]/kMetersPerUnrealUnit};
    const bool alive=p.health>0&&s.death_time<0;
    d.Advance(step,MakeDungeonBHarry(s.dungeonb_frame,body,c.zones.ZoneActorAt(unreal),cutscene,alive));
    auto requests=d.Drain();
    if(!dungeonb::ApplyGraphRequests(c.graph,requests))HPVR_LOGE("[hpvr.quest.dungeonb] status=GRAPH_REJECTED");
    (void)ApplyBaronPoses(s.dungeonb_frame,d.Poses(),s.character_draws);
    // Destroyed pickups and Barons stay hidden, also after a checkpoint restore.
    for(auto& a:s.character_draws)if(d.Destroyed(a.actor_reference))a.enabled=false;
    const auto actions=TranslateDungeonBRequests(s.dungeonb_frame,requests);
    // Mover.UnTrigger on a TriggerControl ghost door: close now, drop a
    // DelayTime open that is still sleeping, and never Signal on close.
    for(const auto ref:actions.close_movers)for(auto& door:s.doors)if(door.actor_reference==ref&&!door.grid){
        MapEventEffect untrigger;untrigger.kind=MapEventKind::mover_trigger;untrigger.actor_reference=ref;untrigger.enabled=false;
        (void)DeferWorldMoverTrigger(s.world_audio,door,untrigger);
        door.delay_pending=0;door.opening=false;door.hold=0;door.motion.seconds=door.close_seconds;
        if(movers::Start(door.motion,false)){door.completion_sent=true;c.collision_dirty=true;c.checkpoint_pending=true;}
    }
    (void)UnTriggerDungeonBLights(s.world_fx,actions.untrigger_lights);  // TriggerControl torches relight once the Baron leaves
    for(const auto& sound:requests.sounds){
        if(!DungeonBPlaysSound(sound.asset,s.lumos.active))continue;  // the Lumos scene owns the growl
        const auto split=sound.asset.find_last_of('.');const auto name=sound.asset.substr(split==std::string::npos?0:split+1);
        if(const auto index=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*index,.75F);
    }
    if(!requests.pickups.empty())c.checkpoint_pending=true;
    // baseHarry travel flags carry into the next maps with the travel inventory.
    if(d.travel().has_dittany)p.item_flags|=campaign::kHasDittany;
    if(d.travel().has_mucus)p.item_flags|=campaign::kHasMucus;
    if(actions.house_points){
        dungeonb::ApplySignedHousePoints(p.house_points,actions.house_points,static_cast<std::uint32_t>(p.generation*2654435761U));
        c.checkpoint_pending=true;
    }
    // TriggeredViewFlash is world_fx's tint (actor_trigger -> world_fx::HandleEffect, drawn on rows 6+);
    // the old health_flash_time stand-in blinked the HUD health as if Harry were hurt.
    if(actions.pit_death){BeginChallengeDeath("PIT");return false;}
    if(actions.damage>0&&!cutscene){
        // Retail MaxLifePotions=50: nGhostDamage 10 is 20 percent, five touches kill.
        const auto damage=dungeonb::HealthPercentDamage(actions.damage);
        const bool dead=dungeonb::ApplyRetailDamage(p.health,actions.damage);c.hurt_time=std::max(c.hurt_time,1.2F);s.health_flash_time=1;c.checkpoint_pending=true;
        // Comfort push-back away from the Baron (0.6 m), resolved by the next collision step.
        s.last_player=AddVector(s.last_player,actions.push);
        HPVR_LOGI("[hpvr.quest.dungeonb] baron_contact damage=%u health=%u",damage,p.health);
        if(dead){BeginChallengeDeath("BLOODY_BARON");return false;}
    }
    return true;
}
