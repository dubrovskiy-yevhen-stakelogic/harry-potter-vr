// Lev2_fire1 (campaign row 12, kMapFire1Runtime) runtime hooks.
// Included by quest_scene.cpp after quest_creature_runtime.inl, so State and
// the quest_fire1_scene.inl glue are complete. Every function returns early
// on maps without the row flag, so shipped maps 0-5 never reach this code.

// HPSounds names come as "<group>.<sound>"; the gameplay bank is keyed by the
// bare sound name, like the authored SpecialEvent path.
template<class SceneState>
void PlayFire1Sounds(SceneState& s,const fire1::Frame& frame){
    for(const auto& sound:frame.sounds){
        const auto position=Fire1ToScene(s.fire1,sound.position);
        const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
        const auto dot=sound.name.find_last_of('.');
        const auto name=dot==std::string::npos?sound.name:sound.name.substr(dot+1);
        if(distance<12)if(const auto clip=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*clip,.75F/(1+distance*.4F));
    }
}

// Frame outputs that change saved state (seed count, wilted plants, removed
// boulders/crabs, graph dispatch/touch, mesh swaps) request a checkpoint.
inline bool Fire1FrameChangesWorld(const fire1::Frame& frame){
    return frame.seeds_collected||!frame.removed.empty()||!frame.dispatch.empty()||!frame.touch.empty()||!frame.mesh_changed.empty();
}

bool QuestScene::AdvanceChallengeFire1(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;
    if(!HasFire1Runtime(s.map_id)||!s.fire1.loaded)return true;
    const bool cutscene=IsCutscenePlaying();
    const auto frame=AdvanceFire1Scene(s.fire1,s.character_draws,c.graph,s.collision_triangles,c.zones,body,step,cutscene);
    PlayFire1Sounds(s,frame);
    for(const auto& touch:frame.bolt_touches)  // spellFire.ProcessTouch
        s.gameplay_visuals.endings.push_back({gameplay_visuals::Kind::crab_blast,0,Fire1ToScene(s.fire1,touch),gameplay_visuals::End::burst});
    if(Fire1FrameChangesWorld(frame))c.checkpoint_pending=true;
    // SyncMeshVariants follows level.meshes and draws the swap.
    // Harry.uc hit_InstantPitDeath: every Lev2_fire1 pain zone is a ZonePain pit.
    if(frame.pit_death&&!cutscene){BeginChallengeDeath("FIRE1_PIT");return false;}
    if(frame.damage&&c.hurt_time<=0&&!cutscene){
        p.health-=std::min(p.health,campaign_flow::HealthLoss(frame.damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.fire1] damage=%u health=%u",frame.damage,p.health);
        if(!p.health){BeginChallengeDeath("FIRE1_HAZARD");return false;}
    }
    return true;
}

// Flipendo impact on a FireSeedPlant, boulder or FireCrab. True when consumed:
// these actors are not MapEventGraph nodes, so the graph Spell path is skipped.
template<class SceneState>
bool HitFire1Actor(SceneState& s,std::int32_t actor,const std::array<float,3>& body){
    if(!HasFire1Runtime(s.map_id)||!s.fire1.loaded||!s.fire1.level.Targetable(actor))return false;
    fire1::Frame frame;
    if(!Fire1Flipendo(s.fire1,actor,body,&frame))return false;
    if(!fire1::Level::Apply(s.challenge.graph,frame))HPVR_LOGE("[hpvr.quest.fire1] graph rejected spell frame");
    PlaceFire1Draws(s.fire1,s.character_draws,&frame);
    PlayFire1Sounds(s,frame);
    s.challenge.checkpoint_pending=true;
    HPVR_LOGI("[hpvr.quest.fire1.spell] actor=%d seeds=%u",actor,s.fire1.level.seeds.seed_count());
    return true;
}

// TriggerChangeActorMesh (the Norbert egg) is owned by fire1::Level.
template<class SceneState>
bool HandleFire1Effect(SceneState& s,const MapEventEffect& effect){
    if(!HasFire1Runtime(s.map_id)||!s.fire1.loaded)return false;
    fire1::Frame frame;
    if(!s.fire1.level.HandleEffect(effect,&frame))return false;
    PlayFire1Sounds(s,frame);
    s.challenge.checkpoint_pending=true;
    return true;
}
