// QuestScene side of the creature director
// (quest_creature_scene.inl): context, tick, poses, effects (damage, pit
// death, events, sounds), BlockPlayer push-out and checkpoint bookkeeping.

template<class SceneState>
creature_sys::Context SceneCreatureContext(const SceneState& s,const std::array<float,3>& body,bool cutscene){
    const auto& k=s.creatures;
    auto context=MakeCreatureContext(k.frame,body,s.last_player,cutscene,static_cast<std::uint32_t>(s.frontend.ReportValue(0)));
    context.harry_radius=kPlayerCapsuleRadiusMeters/kMetersPerUnrealUnit;
    context.harry_height=kPlayerCapsuleHalfHeightMeters/kMetersPerUnrealUnit;
    context.harry_hit_state=s.challenge.hurt_time>0;
    return context;
}

// Spell projectile hit on a director-owned creature. Returns true when the
// director consumed it (the generic actor_spell path is skipped then).
bool QuestScene::ApplyCreatureSpell(std::int32_t reference,GestureSpell spell,const std::array<float,3>& body){
    auto& s=*state_;auto& k=s.creatures;
    if(!HasCreatureRuntime(s.map_id)||!CreatureOwned(k,reference))return false;
    const auto context=SceneCreatureContext(s,body,IsCutscenePlaying());
    if(!k.director.ApplySpell(reference,CreatureSpellOf(spell),context))return false;
    s.challenge.checkpoint_pending=true;
    HPVR_LOGI("[hpvr.quest.creatures.spell] target=%d spell=%u",reference,static_cast<unsigned>(spell));
    return true;
}

// MapEventGraph actor_trigger / sound for a creature, a patrol trigger, a
// reroute, a damaging SpecialEvent or a pain ZoneInfo.
bool QuestScene::TriggerCreatureActor(std::int32_t reference,const std::array<float,3>& body){
    auto& s=*state_;auto& k=s.creatures;
    if(!HasCreatureRuntime(s.map_id)||!k.director.Owns(reference))return false;
    const bool cutscene=CreatureTriggerCutscene(k,reference,IsCutscenePlaying());
    if(!k.director.TriggerActor(reference,SceneCreatureContext(s,body,cutscene)))return false;
    s.challenge.checkpoint_pending=true;return true;
}

// Returns false when the creatures killed Harry (the death transition has started).
bool QuestScene::AdvanceChallengeCreatures(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;auto& k=s.creatures;
    const bool cutscene=IsCutscenePlaying();
    AdvanceCreatureRepeatTriggers(k,c.graph,step,cutscene,[&](std::int32_t reference){
        return std::ranges::any_of(c.spatial,[&](const auto& zone){return zone.reference==reference&&zone.inside;});
    });
    UpdateCreatureBlockerRiders(k,s.doors);
    auto context=SceneCreatureContext(s,body,cutscene);
    // Doxie sight and spike flight test the level geometry in scene metres.
    const std::function<bool(const creature_sys::Vec3&,const creature_sys::Vec3&)> blocked=[&](const creature_sys::Vec3& from,const creature_sys::Vec3& to){
        const auto a=k.frame.ToScene(from),b=k.frame.ToScene(to);const auto d=SubtractVector(b,a);const float length=std::sqrt(DotVector(d,d));
        return length>1e-4F&&BasicRayDistance(s.collision_triangles,a,ScaleVector(d,1/length))<length;
    };
    const std::function<bool(const creature_sys::Vec3&,std::int32_t)> sight=[&](const creature_sys::Vec3& eye,std::int32_t){
        return !blocked(eye,creature_sys::Plus(context.harry,{0,0,context.harry_height*.6F}));
    };
    context.world_blocked=&blocked;context.line_of_sight=&sight;
    creature_sys::ZoneSample zones;
    {
        auto foot=context.harry,head=context.harry;foot[2]-=context.harry_height;head[2]+=context.harry_height;
        zones.foot=c.zones.ZoneAt(foot);zones.body=c.zones.ZoneAt(context.harry);zones.head=c.zones.ZoneAt(head);
    }
    k.director.Advance(step,context,zones);
    std::set<std::int32_t> scripted;
    if(cutscene)for(const auto& track:s.intro_cutscene.tracks)if(!track.camera&&!creature_cast::CastRunsItself(k,track))scripted.insert(track.actor_reference);
    PoseCreatures(k,s.character_draws,scripted);
    UpdateCreatureLoopEmitters(k,s.world_audio);  // Doxie1 wing loop
    const auto effects=k.director.DrainEffects();
    // SpecialEvent.DamageInstigator calls Harry.TakeDamage directly: no hurt
    // window, and a cutscene defers it instead of dropping it (it fires once).
    float event_damage=0,contact_damage=0;
    for(const auto& e:effects)if(e.kind==creature_sys::EffectKind::DamageHarry)
        (k.director.special_damage().Owns(e.actor)?event_damage:contact_damage)+=e.amount;
    const auto actions=TranslateCreatureEffects(k.frame,effects);
    for(const auto& event:actions.events){(void)c.graph.Dispatch(event);c.checkpoint_pending=true;}
    for(std::size_t i=0;i<actions.sounds.size();++i){const auto& [name,position]=actions.sounds[i];
        const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
        // The creature's own channel on its retail slot (doxy SLOT_Talk cuts its last line)
        const auto from=i<actions.sound_sources.size()?actions.sound_sources[i]:effect_mix::EffectSource{};
        const auto source=effect_mix::LegacyEffectSource(s.map_id,from.actor,from.slot);
        if(distance<12)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffectFrom(*sound,.8F/(1+distance*.35F),source);
    }
    // Defeats persist through activated_events (snare win, bushes, doxies, crabs).
    if(auto saved=k.director.Serialize();saved!=k.saved){
        for(const auto ref:CreatureSavedActors(k,saved))if(!ChallengeActivated(p,ref))RememberChallengeEvent(p,ref);
        k.saved=std::move(saved);c.checkpoint_pending=true;
    }
    // A death that fires during a cutscene (the fall-pit DeathEvent 500)
    // waits for the cutscene to end; it is never dropped.
    if(cutscene){k.pending_pit_death|=actions.pit_death;k.pending_kill|=actions.kill&&!actions.pit_death;}
    else if(actions.pit_death||actions.kill||k.pending_pit_death||k.pending_kill){
        const bool pit=actions.pit_death||k.pending_pit_death;k.pending_pit_death=k.pending_kill=false;
        // hit_InstantPitDeath / KillHarry: Harry drops whatever he carries and dies.
        HPVR_LOGI("[hpvr.quest.creatures] status=%s",pit?"PIT_DEATH":"KILLED");
        BeginChallengeDeath(pit?"PIT":"CREATURE");return false;
    }
    const auto pending=std::exchange(s.creatures_pending_damage,0U);
    unsigned damage=pending+static_cast<unsigned>(std::lround(std::max(0.F,event_damage)));
    if(cutscene){s.creatures_pending_damage=damage;damage=0;}
    // Creature contact damage keeps the 1.2 s hurt window.
    if(!cutscene&&c.hurt_time<=0)damage+=static_cast<unsigned>(std::lround(std::max(0.F,contact_damage)));
    if(damage){
        p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.creatures] damage=%u health=%u",damage,p.health);
        if(!p.health){BeginChallengeDeath("CREATURE");return false;}
    }
    // BlockPlayer/BlockAll: push the capsule out like a platform carries it.
    if(!cutscene&&!s.restore_pending){
        if(const auto push=ClipPushByWalls(s.collision_triangles,body,ResolveCreatureBlockers(k,body));DotVector(push,push)>0){
            s.last_player=AddVector(s.last_player,push);s.player_capsule=AddVector(s.player_capsule,push);
            s.platform_transport=AddVector(s.platform_transport,push);
        }
    }
    return true;
}
