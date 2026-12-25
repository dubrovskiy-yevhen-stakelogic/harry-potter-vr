// Lev2_RemChase runtime. Included by quest_scene.cpp after
// quest_broom_runtime.inl. Gameplay rules live in hpvr/quest_remchase.h; this
// file maps them onto the shared broom flight, cutscene player, audio and
// character draws.

void QuestScene::AdvanceRemChase(float seconds) {
    auto& s=*state_;auto& rc=s.remchase;auto& b=s.broom;auto& c=s.challenge;
    if(!IsRemChaseMap(s.map_id)||!rc.loaded||!std::isfinite(seconds)||seconds<=0)return;
    const float step=std::min(seconds,.05F);
    if(!s.tracking_active||s.frontend.PausesWorld()){rc.previous_valid=false;b.previous_valid=false;return;}
    const auto& m=rc.metadata;
    const bool was_playing=s.intro_cutscene.playing;
    AdvanceIntroCutscene(step);
    for(auto& actor:s.character_draws){
        actor.animation_time+=step;
        actor.yaw+=std::clamp(std::remainder(actor.desired_yaw-actor.yaw,kTau),-8*step,8*step);
    }
    if(c.graph.healthy()){
        (void)c.graph.Advance(step);
        for(unsigned pass=0;pass<16&&c.graph.healthy();++pass){
            const auto effects=c.graph.DrainEffects();if(effects.empty())break;
            for(const auto& effect:effects)(void)WorldAudioEffect(effect);  // music, sound, popup
        }
    }
    if(rc.travel_requested){RequestRemChaseTravel();return;}
    if(was_playing&&!s.intro_cutscene.playing){
        c.active_scene=0;
        // A skipped or truncated intro still delivers both GameReferee cues.
        for(unsigned cue=0;cue<2&&(rc.chase.phase==remchase::Phase::Intro||rc.chase.phase==remchase::Phase::Intro2);++cue)
            (void)remchase::OnCutsceneTrigger(rc.chase,m,"gamereferee");
        if(!rc.win_started&&!rc.flight_started&&remchase::HarryControllable(rc.chase)){
            for(const auto& actor:s.character_draws)if(actor.actor_reference==m.player_reference){
                s.last_player=AddVector(actor.base_origin,actor.cutscene_offset);
                s.last_player[1]+=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;break;
            }
            rc.flight_started=true;rc.previous_valid=false;b.active=true;b.phase=1;broom::ResetFlight(b.motion);
            s.intro_cutscene.camera_active=false;
            s.placement=s.frontend.progress;s.placement.player=s.last_player;s.placement.yaw=s.last_yaw;
            s.restore_pending=true;s.player_capsule_valid=false;s.frontend.BeginGame();s.front_anchor_valid=false;
            HPVR_LOGI("[hpvr.quest.remchase] status=FLIGHT_STARTED");
        }
    }
    auto body=s.last_player;body[1]-=kPlayerEyeHeightMeters;
    if(s.player_capsule_valid&&!s.restore_pending)body=s.player_capsule;
    remchase::Input input;
    input.harry_location=rc.frame.ToUnreal(body);
    if(rc.previous_valid&&b.active){
        const auto delta=SubtractVector(body,rc.previous_body);
        input.harry_velocity=rc.frame.DirectionToUnreal(ScaleVector(delta,1.0F/(step*kMetersPerUnrealUnit)));
    }
    rc.previous_body=body;rc.previous_valid=b.active&&!s.restore_pending;
    input.action_pressed=rc.action_pressed&&b.active;
    input.wall_hit=rc.wall_hit&&b.active;input.wall_hit_speed=rc.wall_speed;
    rc.action_pressed=false;rc.wall_hit=false;
    remchase::Advance(rc.chase,m,input,step,s.restore_pending);
    // GameIntro2 speed ramp and Bump pursuit feed the shared flight model.
    b.lesson.normal_speed_unreal=std::max(10.0F,remchase::HarrySpeed(rc.chase,m,false));
    b.lesson.boost_speed_unreal=std::max(b.lesson.normal_speed_unreal,remchase::HarrySpeed(rc.chase,m,true));
    // Presentation clock (Level.TimeSeconds for the mine bob).
    rc.clock+=step;
    for(const auto& event:remchase::TakeEvents(rc.chase)){
        const auto cue=remchase::CueFor(event);
        if(!cue.sound.empty()&&cue.gain>.001F)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,std::string(cue.sound)))
            (void)s.audio.PlayWorldEffect(*sound,cue.gain);
        if(!cue.dialogue.empty())if(const auto line=GameplayDialogueIndex(s.frontend.assets,std::string(cue.dialogue))){
            (void)s.audio.PlayWorldEffect(*line,1.0F);
            // Draco's lines play on the effect mixer, so caption them here (ALL).
            (void)ShowSubtitle(subtitles::Channel::Dialogue,subtitles::DialogueText(s.subtitle_strings,cue.dialogue),
                subtitles::LineSeconds(subtitles::Source::Voiced,s.audio.DialogueDurationSeconds(*line)),subtitles::Source::Voiced);
        }
        // QuidHud.ShowPopup / DestroyPopup: one basewarning at a time.
        if(cue.hide_popup)rc.popup.clear();
        if(!cue.popup.empty())rc.popup=AsciiFold(std::string(cue.popup));
        if(!cue.popup.empty()||cue.hide_popup)
            HPVR_LOGI("[hpvr.quest.remchase.popup] key=%s",cue.hide_popup?"HIDE":std::string(cue.popup).c_str());
        // hide first: FinalBump hides; WrongWay/BumpPhaseStarted show (bump: its 10 s window).
        // one popup owner on row 9: the baked QuidHud popup (popup_<key>) when the front end baked that key;
        // the subtitle prompt is only the fallback for a key without a baked popup.
        if(cue.hide_popup)HidePrompt();
        if(!cue.popup.empty()&&std::ranges::none_of(s.frontend.assets.gameplay_popups,[&](const auto& p){return p.first==rc.popup;}))
            (void)ShowPrompt(cue.popup,event.kind==remchase::EventKind::BumpPhaseStarted&&event.value>0?float(event.value):subtitles::kPromptSeconds);
        if(event.kind==remchase::EventKind::BludgerExploded&&rc.explosion_fx)  // Spawn(ExplosionFX)
            (void)world_fx::SpawnBurstAt(s.world_fx,kRemChaseExplosionFx,rc.frame.ToScene(event.location));
        if(rc.trail_fx&&(event.kind==remchase::EventKind::RemembrallThrown||event.kind==remchase::EventKind::RemembrallArrived)){
            world_fx::SetEmitterPosition(s.world_fx,kRemChaseTrailFx,rc.frame.ToScene(event.location));
            world_fx::SetEmitterEmission(s.world_fx,kRemChaseTrailFx,event.kind==remchase::EventKind::RemembrallThrown);
        }
        // Bludger_Explo where the mine lay. Row 9 has one explosion owner: the ExplosionFX spawner when it
        // registered, so the presenter then only releases the mine's halo/trail (fade).
        if(event.kind==remchase::EventKind::BludgerExploded)
            s.gameplay_visuals.endings.push_back({gameplay_visuals::Kind::bludger_mine,gameplay_visuals::LocationKey(event.location),
                rc.frame.ToScene(event.location),rc.explosion_fx?gameplay_visuals::End::fade:gameplay_visuals::End::burst});
        switch(event.kind){
        case remchase::EventKind::HarryHurt:
            s.frontend.progress.health=static_cast<unsigned>(std::lround(remchase::HarryHealth(rc.chase,m)*100));
            s.health_flash_time=1;break;
        case remchase::EventKind::HarryDied:
            b.active=false;broom::ResetFlight(b.motion);s.health_flash_time=1;break;
        case remchase::EventKind::PlayWinScene:
            b.active=false;broom::ResetFlight(b.motion);rc.win_started=true;
            StartBroomScene("win",4);break;
        case remchase::EventKind::RestartMap:
            RestartRemChase();return;
        default:break;
        }
        HPVR_LOGI("[hpvr.quest.remchase.event] kind=%d value=%d bumps=%u health=%d",
            static_cast<int>(event.kind),event.value,rc.chase.draco.bumps,rc.chase.health);
    }
    // Quaffle_FX trails the Remembrall (PHYS_Trailer).
    if(rc.trail_fx&&rc.chase.remembrall_visible)world_fx::SetEmitterPosition(s.world_fx,kRemChaseTrailFx,rc.frame.ToScene(rc.chase.remembrall_location));
    // Draco follows his path whenever he is airborne; cutscenes own him otherwise.
    if(rc.chase.draco.phase!=remchase::DracoPhase::Idle)for(auto& actor:s.character_draws){
        if(actor.actor_reference!=m.draco_reference)continue;
        actor.enabled=true;
        actor.cutscene_offset=SubtractVector(rc.frame.ToScene(rc.chase.draco.location),rc.frame.ToScene(m.draco_location));
        actor.desired_yaw=rc.frame.ActorYaw(rc.chase.draco.forward);
        // The cook stores BroomDraco's idle sequence (Fly_forward) as "breathe".
        std::string clip(rc.chase.draco.clip);if(!actor.clips.contains(clip)&&clip=="fly_forward")clip="breathe";
        if(actor.active_clip!=clip&&actor.clips.contains(clip)){actor.active_clip=clip;actor.animation_time=0;actor.animation_loop=true;}
        break;
    }
}

bool QuestScene::ResolveRemChaseMovement(const std::array<float,3>& center,LocomotionMove* output) const {
    auto& s=*state_;auto& rc=s.remchase;
    const float speed=std::sqrt(DotVector(s.broom.motion.velocity,s.broom.motion.velocity))/kMetersPerUnrealUnit;
    // BroomHarry.HitWall skips flat ceilings (HitNormal.Z < -0.9999): only
    // non-ceiling BSP or blocker contacts count as wall hits.
    rc.bsp_wall_contact=false;
    if(!ResolveBroomMovement(center,output))return false;
    if(!rc.loaded||!s.broom.active)return true;
    bool wall=rc.bsp_wall_contact;
    auto unreal=rc.frame.ToUnreal(AddVector(center,output->displacement));
    remchase::Point normal{};
    if(blockers::ResolveSphere(rc.metadata.blockers.blockers,unreal,kPlayerCapsuleRadiusMeters/kMetersPerUnrealUnit,&normal,&wall)){
        output->displacement=SubtractVector(rc.frame.ToScene(unreal),center);++output->blocked_substeps;
        const auto n=rc.frame.DirectionToScene(normal);auto& v=s.broom.motion.velocity;
        const float into=std::min(0.0F,DotVector(v,n));
        for(unsigned axis=0;axis<3;++axis)v[axis]-=into*n[axis];
    }
    if(wall){rc.wall_hit=true;rc.wall_speed=speed;}
    return true;
}

void QuestScene::RestartRemChase(bool start_intro) {
    auto& s=*state_;auto& rc=s.remchase;auto& b=s.broom;
    if(!rc.loaded)return;
    // Retail RestartGame reloads the level: the once-only music events re-arm.
    if(s.challenge_initial_checkpoint_valid&&!s.challenge.graph.Restore(s.challenge_initial_checkpoint.graph_state))
        HPVR_LOGE("[hpvr.quest.remchase] status=EVENT_RESET_FAILED");
    rc.chase=remchase::StartChase(rc.metadata,rc.chase.random);
    rc.flight_started=rc.win_started=rc.travel_requested=rc.previous_valid=false;
    rc.action_pressed=rc.wall_hit=false;
    rc.popup.clear();s.cutscene_fade.OpenLevel();RestartLevelMusic();  // RestartGame reloads: no popup, CutScene0 bDelayLevelFadeIn
    if(rc.trail_fx)world_fx::SetEmitterEmission(s.world_fx,kRemChaseTrailFx,false);
    b.active=false;b.phase=0;broom::ResetFlight(b.motion);
    b.lesson.normal_speed_unreal=rc.metadata.tuning.harry_normal_speed;
    b.lesson.boost_speed_unreal=rc.metadata.tuning.harry_boost_speed;
    for(auto& actor:s.character_draws){
        actor.cutscene_offset={};actor.yaw=actor.desired_yaw=actor.base_yaw;actor.enabled=true;
        actor.animation_time=0;actor.animation_loop=true;
        actor.active_clip=actor.clips.contains("hover")?"hover":"breathe";
    }
    s.intro_cutscene.playing=false;s.intro_cutscene.camera_active=false;s.challenge.active_scene=0;
    s.challenge.pending_scenes.clear();s.frontend.progress.health=100;
    // A replay after a win (Continue on the same scene) must reach the exit again.
    s.challenge.exit_shown=false;s.challenge.complete=false;s.challenge.next_level.clear();
    s.last_player=b.start_head;s.last_yaw=b.start_yaw;
    s.placement=s.frontend.progress;s.placement.player=b.start_head;s.placement.yaw=b.start_yaw;
    s.restore_pending=true;s.player_capsule_valid=false;s.audio.StopDialogue();
    HPVR_LOGI("[hpvr.quest.remchase] status=RESTART");
    if(start_intro)StartBroomScene("intro",0);
}

// The map-start snapshot a chase save records (inventory, stars and house
// points carried in from earlier maps are kept).
void FillRemChaseMapStart(ProgressSave& progress,const BroomRuntime& b){
    progress.map_id=remchase::kRemChaseMapId;progress.phase=2;progress.page=0;progress.quest_stage=0;
    progress.player=b.start_head;progress.yaw=b.start_yaw;progress.health=100;
    progress.graph_state.clear();progress.activated_events.clear();progress.world_state="REMCHASE_WORLD 1";
}

// Retail has no SavePoint on this map and GameLost reloads it, so a save
// records the map start (Continue restarts the chase from the Intro) until
// the chase is won.
void QuestScene::SaveRemChaseProgress() {
    auto& s=*state_;auto& rc=s.remchase;auto& b=s.broom;
    if(!IsRemChaseMap(s.map_id)||!rc.loaded||s.restoring)return;
    FillRemChaseMapStart(s.frontend.progress,b);
    const bool won=rc.win_started&&!RemChaseWonStem(std::string(kRemChaseWonPrefix)+rc.next_stem).empty();
    if(won)s.frontend.progress.world_state=std::string(kRemChaseWonPrefix)+rc.next_stem;
    const bool saved=s.frontend.Save();
    HPVR_LOGI("[hpvr.quest.remchase.save] status=%s snapshot=%s",saved?"COMMITTED":"FAILED",won?"WON_EXIT":"MAP_START");
}

void QuestScene::RestoreRemChaseProgress() {
    auto& s=*state_;auto& progress=s.frontend.progress;
    const auto won_stem=RemChaseWonStem(progress.world_state);
    if(!progress.world_state.empty()&&progress.world_state!="REMCHASE_WORLD 1"&&won_stem.empty()){
        s.frontend.ShowError("INVALID REMEMBRALL CHASE CHECKPOINT");return;
    }
    progress.health=100;
    const bool arrival=progress.world_state.empty();
    RestartRemChase(won_stem.empty());
    if(!won_stem.empty()){
        // The chase was won before this save: go on to the exit (see kRemChaseWonPrefix).
        auto& rc=s.remchase;rc.win_started=true;rc.next_stem=won_stem;rc.travel_requested=true;
        HPVR_LOGI("[hpvr.quest.remchase] status=RESUME_WON_EXIT next=%s",won_stem.c_str());
        return;
    }
    // HPConsole.ChangeLevel autosave: a travelled-to (or
    // LEVEL SELECT) chase records its map start on the first tick, like other rows.
    if(arrival&&AutosavesOnArrival(s.map_id)&&s.remchase.loaded){
        FillRemChaseMapStart(progress,s.broom);s.arrival_save_pending=true;
    }
}

void QuestScene::RequestRemChaseTravel() {
    auto& s=*state_;auto& rc=s.remchase;auto& b=s.broom;
    rc.travel_requested=false;b.active=false;broom::ResetFlight(b.motion);
    HPVR_LOGI("[hpvr.quest.remchase.travel] status=REQUESTED to=%s",rc.next_stem.c_str());
    // Shared campaign exit: travels into Lev2_HogFront_3 when that row is
    // reachable, otherwise marks map 9 completed and shows the end notice.
    RequestLevelTravel(rc.next_stem);
}
