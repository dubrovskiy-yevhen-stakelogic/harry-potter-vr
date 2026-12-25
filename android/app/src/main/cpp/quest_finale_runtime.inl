// QuestScene side of the Lev5_Final finale runtime
// (quest_final_scene.inl + hpvr/quest_final_runtime.h): steps the potion
// puzzle, BossQuirrelFlip corridor, mirror, columns and the Voldemort boss once
// per challenge tick and applies the FinaleFrame to the scene. Returns false
// when the frame killed Harry (the death transition has started).
bool QuestScene::AdvanceChallengeFinale(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;auto& f=s.finale;
    if(!f.active)return true;
    const bool cutscene=IsCutscenePlaying();
    FinaleScenePose pose;
    pose.harry_local=body;
    pose.harry_velocity_local=f.has_body&&step>0?ScaleVector(SubtractVector(body,f.last_body),1/step):std::array<float,3>{};
    f.last_body=body;f.has_body=true;
    pose.harry_radius_m=kPlayerCapsuleRadiusMeters;pose.harry_half_height_m=kPlayerCapsuleHalfHeightMeters;
    pose.harry_dead=s.death_time>=0;
    // BossQuirrelFlip.LineOfSightTo(Harry): BSP plus every mover, the corridor
    // GridMovers included (the shared collision holds their current pose).
    {
        const auto eye=FinaleToLocal(finale::Add(f.runtime.flip.config.position,f.runtime.flip.config.muzzle_offset),f.start,f.yaw);
        const auto delta=SubtractVector(body,eye);const float length=std::sqrt(DotVector(delta,delta));
        pose.flip_line_of_sight=length>.01F&&BasicRayDistance(s.collision_triangles,eye,ScaleVector(delta,1/length))>=length-.05F;
    }
    for(std::size_t i=0;i<f.block_doors.size();++i){
        auto local=FinaleToLocal(f.runtime.level.flip_blocks[i],f.start,f.yaw);
        if(const int d=f.block_doors[i];d>=0&&static_cast<std::size_t>(d)<s.doors.size())local=AddVector(local,s.doors[static_cast<std::size_t>(d)].grid_offset);
        pose.blocks_local.push_back(local);
    }
    auto frame=std::exchange(f.pending,finale::FinaleFrame{});
    f.prop_clock=std::fmod(f.prop_clock+step,kTau);  // spawned scenery bobs through cutscenes
    AdvanceFinaleScene(f,c.graph,cutscene?0.0F:step,pose,frame);
    // Actor triggers dispatched by the graph while the frame ran land next tick.
    // PlayNamedSound also reaches the PCM clips (rock_breaking, troll_smasher).
    for(const auto& id:frame.sounds)(void)PlayNamedSound(id,.8F);
    // spellVoldemortStraight.CastSound, or baseSpell's own for the tracking bolt.
    for(const auto& cast:frame.casts){
        const auto at=FinaleToLocal(cast.position,f.start,f.yaw);
        (void)PlayNamedSound(cast.straight?"s_spell_throw5":"spell_cast",1,&at,2000*kMetersPerUnrealUnit);
    }
    // MagicPotionBottle / DummyPotionBottle.DrinkingPotion: 10 s after the pick Harry wipes his
    // mouth; 4 s later the wrong bottle's taste.
    if(frame.potion_lost||frame.potion_won){f.drink_clock=0;f.drink_lost=frame.potion_lost;}
    if(f.drink_clock>=0){
        const float before=f.drink_clock;f.drink_clock+=step;f.drink_seed=f.drink_seed*1664525U+1013904223U;
        const auto passed=[&](float at){return before<at&&f.drink_clock>=at;};
        if(passed(10))(void)PlayNamedSound("wipe_mouth"+std::to_string(1+(f.drink_seed>>16)%4),1);
        if(passed(14)){if(f.drink_lost)(void)PlayNamedSound("potion_bad"+std::to_string(1+(f.drink_seed>>16)%2),1);f.drink_clock=-1;}
    }
    for(const auto& id:frame.speech)if(const auto i=GameplayDialogueIndex(s.frontend.assets,id))(void)s.audio.PlayDialogue(*i);
    for(const auto& id:frame.emotes)if(const auto i=GameplayDialogueIndex(s.frontend.assets,id))(void)s.audio.PlayWorldEffect(*i,.9F);
    if(frame.narrator_wobble)if(const auto i=GameplayDialogueIndex(s.frontend.assets,"harry_159"))(void)s.audio.PlayDialogue(*i);
    // ColumnShard/gargoyle bursts carry their own break sound
    // (voldemorts_pillars_explode, rock_breaking...); a gargoyle hit already
    // listed it in frame.sounds. The mirror mover turns with the runtime, and
    // a column that falls or a gargoyle that breaks leaves the collision.
    for(const auto& b:frame.bursts)if(!b.sound.empty()&&std::ranges::none_of(frame.sounds,[&](const std::string& n){return n==b.sound;}))
        (void)PlayNamedSound(b.sound,.85F);
    // ColumnShard per point, SpawnVoldFireBalls, VoldEffectCircling/Lob; TickFxProps moves them.
    for(const auto& b:frame.bursts)for(const auto& at:b.points){
        s.fx_props.debris.ColumnShard(at);
        (void)world_fx::SpawnClassBurst(s.world_fx,"hpparticle.smokeexplo_01",FinaleToLocal(at,f.start,f.yaw));
    }
    for(const auto& direction:frame.fireballs)s.fx_props.debris.Fireball(f.runtime.boss.position,direction);
    for(unsigned i=0;i<std::min(frame.circling_fx,8U);++i)s.fx_props.debris.Circling(f.runtime.boss.position);
    for(unsigned i=0;i<std::min(frame.lob_fx,8U);++i)s.fx_props.debris.Lob(f.runtime.boss.position);
    (void)SyncFinaleMirror(f,s.doors);  // draw pose only: the mirror adds no collision
    if(FinaleBlockerSignature(f)!=f.blocker_signature)c.collision_dirty=true;
    const auto actor_by_tag=[&](const std::string& tag)->CharacterDraw*{
        const auto ref=f.tag_refs.find(AsciiFold(tag));if(ref==f.tag_refs.end())return nullptr;
        for(auto& a:s.character_draws)if(a.actor_reference==ref->second)return &a;
        return nullptr;
    };
    for(const auto& anim:frame.anims)if(auto* a=actor_by_tag(anim.actor_tag)){
        const auto clip=AsciiFold(anim.anim);
        if(a->clips.contains(clip)){a->active_clip=clip;a->animation_time=0;a->animation_loop=false;}
    }
    // The boss walks the 206 uu ring around the mirror; his draw follows.
    for(auto& a:s.character_draws)if(a.actor_reference==f.boss_ref&&f.runtime.encounter){
        const auto at=FinaleBossPosition(f);
        a.cutscene_offset[0]=at[0]-a.base_origin[0];a.cutscene_offset[2]=at[2]-a.base_origin[2];
        a.desired_yaw=authored_pose::MeshYaw(f.yaw,static_cast<float>(f.runtime.boss.facing_yaw));
        // BossQuirrel LoopAnim(walk/walk_b/strafe_r/strafe_l, WalkAnimRate) while
        // circling, Breathe in Pause/Attack: once no one-shot (cast, hit, mad)
        // is still playing, loop the controller's walk_anim.
        const auto& b=f.runtime.boss;
        if(cutscene||b.state==finale::BossState::Dead)continue;
        const auto playing=a.clips.find(a.active_clip);
        if(!a.animation_loop&&playing!=a.clips.end()&&a.animation_time<playing->second.duration)continue;
        const auto walk=AsciiFold(b.walk_anim);if(!a.clips.contains(walk))continue;
        if(a.active_clip!=walk||!a.animation_loop){a.active_clip=walk;a.animation_time=0;a.animation_loop=true;}
        if(walk!="breathe")a.animation_time+=step*(b.config.walk_anim_rate-1); // the scene clock adds 1x
    }
    for(auto& a:s.character_draws)if(a.actor_reference==f.flip_ref&&f.runtime.flip.active)
        a.desired_yaw=authored_pose::MeshYaw(f.yaw,static_cast<float>(f.runtime.flip.facing_yaw));
    // BossQuirrelFlip pushes the most advanced block one GridMover step back.
    const auto quirrell=FinaleToLocal(f.runtime.flip.config.position,f.start,f.yaw);
    for(const int block:frame.flip_blocks){
        if(block<0||static_cast<std::size_t>(block)>=f.block_doors.size())continue;
        const int index=f.block_doors[static_cast<std::size_t>(block)];if(index<0)continue;
        auto& d=s.doors[static_cast<std::size_t>(index)];
        const auto remaining=SubtractVector(d.grid_target,d.grid_offset);
        if(!d.grid||d.grid_physics.retired||DotVector(remaining,remaining)>.0001F||(d.grid_physics.initialized&&!d.grid_physics.grounded))continue;
        const auto object=movers::ToUnreal(movers::Yaw(AddVector(d.pivot,d.grid_offset),-d.placement.player_yaw));
        const auto pusher=movers::ToUnreal(movers::Yaw(quirrell,-d.placement.player_yaw));
        const auto offset=movers::Yaw(movers::FromUnreal(movers::GridStepUnreal(object,pusher,d.grid_increment)),d.placement.player_yaw);
        d.grid_target=AddVector(d.grid_offset,offset);d.completion_sent=false;d.grid_physics.finish_pending=true;c.checkpoint_pending=true;
    }
    // TriggerChangeActorMesh: Quirrell's turban comes off (CutScene16 -> skvoldemort_alMesh);
    // SyncMeshVariants draws it. activated_events remembers the trigger for the checkpoint.
    for(const auto& swap:frame.mesh_swaps)for(const auto& t:s.mesh_variants.table.swaps())
        if(t.tag==swap.tag&&s.mesh_variants.table.Trigger(t.actor)){
            if(!ChallengeActivated(p,t.actor))RememberChallengeEvent(p,t.actor);
            c.checkpoint_pending=true;HPVR_LOGI("[hpvr.quest.finale] mesh_swap=%s",swap.tag.c_str());}
    for(const auto& tag:frame.destroy_tags)if(auto* a=actor_by_tag(tag)){a->enabled=false;c.checkpoint_pending=true;}
    if(frame.encounter_started&&f.encounter_ref){RememberChallengeEvent(p,f.encounter_ref);c.checkpoint_pending=true;}
    if(frame.potion_won&&f.potion_ref){RememberChallengeEvent(p,f.potion_ref);c.checkpoint_pending=true;}
    if(frame.boss_defeated&&f.boss_ref){RememberChallengeEvent(p,f.boss_ref);c.checkpoint_pending=true;}
    if(frame.house_points){finale::AddFinaleHousePoints(p.house_points,frame.house_points);c.checkpoint_pending=true;}
    // StoryBook 6 is the graph's relay: BeginStoryInterlude shows it and its
    // TriggerToSendWhenDone reaches TriggerChangeLevel1 (level_travel) when it closes.
    if(frame.interlude)HPVR_LOGI("[hpvr.quest.finale] interlude book=%d pages=%zu",frame.interlude->book,frame.interlude->pages.size());
    if(frame.exit&&!frame.interlude&&!frame.exit->end_game&&!frame.exit->next_stem.empty()&&!c.complete){
        c.complete=true;c.next_level=frame.exit->next_stem;
        HPVR_LOGI("[hpvr.quest.finale] exit next=%s",c.next_level.c_str());
    }
    if(frame.encounter_started||frame.phase_two||frame.boss_defeated)
        HPVR_LOGI("[hpvr.quest.finale] encounter=%d phase_two=%d defeated=%d boss_health=%.2f",
            frame.encounter_started,frame.phase_two,frame.boss_defeated,finale::BossHealthBar(f.runtime));
    // SpecialEvent DamageInstigator (fire walls, KillHarry) fires once, so a
    // cutscene defers it (CutScene10 kills Harry when the drink ends).
    const unsigned event_damage=cutscene?0U:std::exchange(f.pending_damage,0U);
    // Voldemort's bolts and bursts call Harry.TakeDamage directly: no hurt window.
    if((frame.harry_damage||event_damage)&&!cutscene&&s.death_time<0){
        const unsigned damage=frame.harry_damage+event_damage;
        p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.finale] damage=%u event=%u health=%u",damage,event_damage,p.health);
        if(!p.health){BeginChallengeDeath(event_damage?"POTION_FIRE":"VOLDEMORT");return false;}
    }
    // PotionLose -> CutScene10 -> KillHarry. Also die when the drink cutscene
    // ends (or never starts within 3 s), so the puzzle always reloads from
    // savepoint1 instead of resting in PotionPhase::Lost.
    if(frame.potion_lost&&!f.potion_lost_stage){f.potion_lost_stage=1;f.potion_lost_wait=0;}
    if(f.potion_lost_stage==1&&cutscene)f.potion_lost_stage=2;
    if((f.potion_lost_stage==1||f.potion_lost_stage==2)&&!cutscene&&s.death_time<0&&(f.potion_lost_stage==2||(f.potion_lost_wait+=step)>3)){
        f.potion_lost_stage=3;HPVR_LOGI("[hpvr.quest.finale] potion lost: Harry dies");
        BeginChallengeDeath("POTION");return false;
    }
    return true;
}
