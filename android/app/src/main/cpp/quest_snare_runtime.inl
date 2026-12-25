// QuestScene side of the Lev5_Snare room director (campaign
// row 25, HasSnareRoom). quest_snare_scene.inl loads it; this tick routes its
// effects into the challenge runtime the way AdvanceChallengeCreatures does
// for map 6:
//   TriggerEvent (EndCutScene)  -> MapEventGraph::Dispatch (Dispatcher0 -> CutScene2)
//   DamageHarry                 -> health, death -> generic checkpoint restart
//   Sound (volume, pitch)       -> PlayWorldEffectPitched (volume as gain, pitch as rate)
//   BossEncounter               -> aim default / 1024 uu trace in FindChallengeSpellTarget
// The CT_Box pen pushes the body back through the platform transport (the
// walls block only players, so they are not collision triangles that would
// also stop Incendio), and a head outside the pen fades the view.
// Returns false when the damage killed Harry (the death transition started).
bool QuestScene::AdvanceChallengeSnare(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;auto& k=s.snare;
    if(!k.active)return true;
    const bool cutscene=IsCutscenePlaying();
    k.context=MakeCreatureContext(k.frame,body,s.last_player,cutscene,0);
    k.room.Advance(step,k.context);
    (void)ApplySnareRoomPoses(k.frame,k.room,s.character_draws);
    const auto actions=TranslateCreatureEffects(k.frame,k.room.DrainEffects());
    for(const auto& event:actions.events){(void)c.graph.Dispatch(event);c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.snare] event=%s",event.c_str());}
    for(std::size_t i=0;i<actions.sounds.size();++i){
        const auto& [name,position]=actions.sounds[i];
        const float volume=i<actions.sound_levels.size()?actions.sound_levels[i][0]:1.0F;
        const float pitch=i<actions.sound_levels.size()?actions.sound_levels[i][1]:1.0F; // retail Pitch
        const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
        if(distance<20)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))
            (void)s.audio.PlayWorldEffectPitched(*sound,std::clamp(volume,0.0F,1.0F)*.9F/(1+distance*.15F),pitch,  // retail Pitch; snare's channel
                i<actions.sound_sources.size()?effect_mix::LegacyEffectSource(s.map_id,actions.sound_sources[i].actor,actions.sound_sources[i].slot):effect_mix::EffectSource{});
    }
    if(actions.boss_encounter>=0)HPVR_LOGI("[hpvr.quest.snare] encounter=%s range_uu=%.0f",
        actions.boss_encounter?"START":"STOP",k.room.encounter().target_range);
    const auto push=SnarePenPush(k,body);
    if(DotVector(push,push)>0)s.platform_transport=AddVector(s.platform_transport,push);
    k.pen_fade=cutscene?0.0F:SnareRoomPenFade(k.frame,k.room,s.last_player);
    // Each snare keeps its own 1.75 s cooldown (fDamageHarryAmount 5); retail
    // Harry.TakeDamage has no hurt window, so the hit is not gated again here.
    const auto damage=static_cast<unsigned>(std::lround(std::max(0.0F,actions.damage)));
    if(damage&&!cutscene){
        p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));c.hurt_time=std::max(c.hurt_time,.6F);s.health_flash_time=1;c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.snare] damage=%u health=%u",damage,p.health);
        if(!p.health){BeginChallengeDeath("DEVILS_SNARE");return false;}
    }
    return true;
}

// Incendio impact on a snare head or a kid's DevilKidHead.
template<class SceneState>
bool HandleSnareIncendio(SceneState& s,std::int32_t reference){
    auto& k=s.snare;
    if(!k.active||!k.room.Owns(reference))return false;
    if(!k.room.ApplySpell(reference,creature_sys::Spell::Incendio,k.context))return false;
    s.challenge.checkpoint_pending=true;
    HPVR_LOGI("[hpvr.quest.incendio] target=%d class=snare_room complete=%d",reference,k.room.complete());
    return true;
}
