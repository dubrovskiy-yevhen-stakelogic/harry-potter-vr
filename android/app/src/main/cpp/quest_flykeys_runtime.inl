// Lev5_FlyKeys runtime. Included by quest_scene.cpp after
// quest_remchase_runtime.inl. Gameplay rules live in hpvr/quest_flykeys.h; this
// file maps them onto the shared broom flight, cutscene player, movers, audio
// and character draws.

void QuestScene::AdvanceFlyKeys(float seconds) {
    auto& s=*state_;auto& rt=s.flykeys;auto& b=s.broom;auto& c=s.challenge;
    if(!IsFlyKeysMap(s.map_id)||!rt.loaded||!std::isfinite(seconds)||seconds<=0)return;
    const float step=std::min(seconds,.05F);
    if(!s.tracking_active||s.frontend.PausesWorld()){rt.previous_valid=false;b.previous_valid=false;return;}
    auto& m=rt.metadata;
    const bool was_playing=s.intro_cutscene.playing;
    AdvanceIntroCutscene(step);
    for(auto& actor:s.character_draws){
        actor.animation_time+=step;
        actor.yaw+=std::clamp(std::remainder(actor.desired_yaw-actor.yaw,kTau),-8*step,8*step);
    }
    // Map events: Exitdoors and CamMover movers, StartMusic / Fail music.
    // CutScene starts are owned by the referee events below, not the graph.
    if(c.graph.healthy()){
        (void)c.graph.Advance(step);
        for(unsigned pass=0;pass<16&&c.graph.healthy();++pass){
            const auto effects=c.graph.DrainEffects();if(effects.empty())break;
            for(const auto& effect:effects){
                if(effect.kind==MapEventKind::mover_trigger){
                    for(auto& door:s.doors)if(door.actor_reference==effect.actor_reference){
                        door.opening=door.initial_state.find("toggle")!=std::string::npos?!door.opening:effect.enabled;
                        door.motion.seconds=door.opening?door.open_seconds:door.close_seconds;
                        if(movers::Start(door.motion,door.opening)){door.completion_sent=false;door.hold=0;c.collision_dirty=true;}
                        if(std::ranges::find(m.exit_doors,door.actor_reference)!=m.exit_doors.end())
                            HPVR_LOGI("[hpvr.quest.flykeys.doors] status=%s ref=%d",door.opening?"OPENING":"CLOSING",door.actor_reference);
                    }
                }else (void)WorldAudioEffect(effect);  // music, sound, popup
            }
        }
    }
    bool moved=false;
    for(auto& door:s.doors){
        const auto previous=door.motion.pose;
        const auto arrival=movers::Advance(door.motion,step);
        ObserveWorldMover(s.world_audio,door,arrival,s.last_player);  // Exitdoors stone_bridge_pivot / door_locked_metal
        if(arrival.finished&&!door.completion_sent){door.completion_sent=true;(void)c.graph.Signal(door.actor_reference);}
        if(door.motion.count>1){
            const float key=static_cast<float>(door.motion.current)+
                (static_cast<float>(door.motion.target)-static_cast<float>(door.motion.current))*door.motion.phase;
            door.phase=std::clamp(key/static_cast<float>(door.motion.count-1),0.0F,1.0F);
        }
        moved|=previous.offset_unreal!=door.motion.pose.offset_unreal||previous.rotation_units!=door.motion.pose.rotation_units;
        // CamMover crane: the rotateIt CutCameraPos ride Mover28 (AttachTag).
        // Census-driven replacement for map 2's hard-coded actor 62.
        if(door.actor_reference==m.camera_crane&&s.intro_cutscene.playing){
            for(const auto& authored:b.camera_locations){
                if(std::ranges::find(m.crane_cameras,authored.actor_reference)==m.crane_cameras.end())continue;
                const auto position=MoverPoint(door,authored.position);
                for(auto& location:s.intro_cutscene.locations)if(location.actor_reference==authored.actor_reference)location.position=position;
                for(auto& track:s.intro_cutscene.tracks)if(track.camera){
                    std::string target;
                    for(std::size_t i=0;i<std::min(track.next_command,track.commands.size());++i){
                        const auto split=track.commands[i].find(' ');const auto op=AsciiFold(track.commands[i].substr(0,split));
                        if(split!=std::string::npos&&(op=="moveto"||op=="teleport"||op=="goto"))target=AsciiFold(track.commands[i].substr(split+1));
                    }
                    if(target==AsciiFold(authored.alias)){
                        if(track.moving)track.move_target=position;
                        else{s.intro_cutscene.camera_position=position;s.intro_cutscene.camera_position_valid=true;track.position=position;}
                    }
                }
            }
        }
    }
    if(moved||c.collision_dirty){c.collision_dirty=false;RebuildChallengeCollision();}
    if(rt.travel_requested){RequestFlyKeysTravel();return;}
    if(was_playing&&!s.intro_cutscene.playing){
        c.active_scene=0;
        if(rt.win_started){
            // The Win cutscene ends with ChangeLevel; a truncated one still
            // leaves the doors open and travels on.
            if(flykeys::EnsureDoorsUnlocked(rt.game,m))(void)c.graph.Dispatch("exitdoors");
            if(rt.next_stem.empty())rt.next_stem=std::string(flykeys::kFlyKeysNextStem);
            RequestFlyKeysTravel();return;
        }
        if(rt.fail_started){
            // CutScene1's Harry track ends with Trigger GameReferee -> RestartGame.
            (void)flykeys::OnCutsceneTrigger(rt.game,m,"gamereferee");
        }else{
            // A skipped or truncated intro still delivers its GameReferee cue.
            if(rt.game.phase==flykeys::Phase::Intro)(void)flykeys::OnCutsceneTrigger(rt.game,m,"gamereferee");
            if(!rt.flight_started&&flykeys::HarryControllable(rt.game)){
                for(const auto& actor:s.character_draws)if(actor.actor_reference==m.player_reference){
                    s.last_player=AddVector(actor.base_origin,actor.cutscene_offset);
                    s.last_player[1]+=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;break;
                }
                rt.flight_started=true;rt.previous_valid=false;b.active=true;b.phase=1;broom::ResetFlight(b.motion);
                s.intro_cutscene.camera_active=false;
                s.placement=s.frontend.progress;s.placement.player=s.last_player;s.placement.yaw=s.last_yaw;
                s.restore_pending=true;s.player_capsule_valid=false;s.frontend.BeginGame();s.front_anchor_valid=false;
                HPVR_LOGI("[hpvr.quest.flykeys] status=FLIGHT_STARTED");
            }
        }
    }
    auto body=s.last_player;body[1]-=kPlayerEyeHeightMeters;
    if(s.player_capsule_valid&&!s.restore_pending)body=s.player_capsule;
    flykeys::Input input;
    input.harry_location=rt.frame.ToUnreal(body);
    if(rt.previous_valid&&b.active){
        const auto delta=SubtractVector(body,rt.previous_body);
        input.harry_velocity=rt.frame.DirectionToUnreal(ScaleVector(delta,1.0F/(step*kMetersPerUnrealUnit)));
    }
    rt.previous_body=body;rt.previous_valid=b.active&&!s.restore_pending;
    input.head_location=rt.frame.ToUnreal(s.last_player);
    input.head_forward=interp::path_detail::Normalize(rt.frame.DirectionToUnreal(rt.head_forward_scene));
    // Hand catch when hand poses are flowing, otherwise the retail button bar.
    rt.hands_age+=step;
    m.tuning.hand_grab=rt.hands_age<.5F;
    for(std::size_t i=0;i<2;++i){
        input.hands[i].valid=rt.hand_valid[i]&&m.tuning.hand_grab;
        input.hands[i].location=rt.frame.ToUnreal(rt.hand_position[i]);
        input.hands[i].grab_pressed=rt.hand_pressed[i]&&b.active;
        rt.hand_pressed[i]=false;
    }
    input.action_pressed=rt.action_pressed&&b.active;
    input.wall_hit=rt.wall_hit&&b.active;input.wall_hit_speed=rt.wall_speed;
    rt.action_pressed=false;rt.wall_hit=false;
    flykeys::Advance(rt.game,m,input,step,s.restore_pending);
    // GameIntro3 AirSpeed ramp feeds the shared flight model.
    b.lesson.normal_speed_unreal=std::max(10.0F,flykeys::HarrySpeed(rt.game,m,false));
    b.lesson.boost_speed_unreal=std::max(b.lesson.normal_speed_unreal,flykeys::HarrySpeed(rt.game,m,true));
    for(const auto& event:flykeys::TakeEvents(rt.game)){
        const auto cue=flykeys::CueFor(event,rt.bludger_hits);
        if(event.kind==flykeys::EventKind::AngryKeyHit)++rt.bludger_hits;
        if(!cue.sound.empty())if(const auto sound=GameplayDialogueIndex(s.frontend.assets,cue.sound))
            {   // chimes PlaySound on the key (default radius 1600), hits on the angry key (2000)
                const bool hit=event.kind==flykeys::EventKind::AngryKeyHit;
                if(hit||event.kind==flykeys::EventKind::ProgressChime)(void)s.audio.PlayWorldEffectAt(*sound,.8F,rt.frame.ToScene(event.location),
                    (hit?2000.0F:1600.0F)*kMetersPerUnrealUnit,effect_mix::Priority::gameplay);
                else (void)s.audio.PlayWorldEffect(*sound,.8F);
            }
        if(!cue.popup.empty()||cue.hide_popup)
            HPVR_LOGI("[hpvr.quest.flykeys.popup] key=%s",cue.hide_popup?"HIDE":std::string(cue.popup).c_str());
        if(cue.hide_popup)HidePrompt(); // GameCatch prompt until caught or failed
        if(!cue.popup.empty())(void)ShowPrompt(cue.popup,subtitles::kHeldPromptSeconds);
        haptics::Queue(s.haptic,cue.haptic,.08F+.25F*cue.haptic);
        switch(event.kind){
        case flykeys::EventKind::PlayIntroScene:
            // GameIntro3.BeginState raises Intro: the referee, not level load,
            // starts CutScene0.
            if(!s.intro_cutscene.playing){
                StartBroomScene("intro",0);
            }
            break;
        case flykeys::EventKind::HarryHurt:
            s.frontend.progress.health=static_cast<unsigned>(std::lround(flykeys::HarryHealth(rt.game,m)*100));
            s.health_flash_time=1;break;
        case flykeys::EventKind::HarryDied:
            b.active=false;broom::ResetFlight(b.motion);s.health_flash_time=1;break;
        case flykeys::EventKind::PlayWinScene:
            b.active=false;broom::ResetFlight(b.motion);rt.win_started=true;
            StartBroomScene("win",4);break;
        case flykeys::EventKind::PlayFailScene:
            // TriggerEvent('Fail'): CutScene1 plus MusicEvent1 (bSilence).
            rt.fail_started=true;(void)c.graph.Dispatch("fail");
            StartBroomScene("fail",5);break;
        case flykeys::EventKind::RestartMap:
            RestartFlyKeys();return;
        default:break;
        }
        HPVR_LOGI("[hpvr.quest.flykeys.event] kind=%d value=%d progress=%.1f health=%d",
            static_cast<int>(event.kind),event.value,rt.game.progress,rt.game.health);
    }
    // The FlyingKey flies its loop (or sits in Harry's hand) outside cutscenes
    // that cast it; it is hidden while the Win cutscene plays (BroomHarry,
    // who holds it, has no lines there and is not drawn).
    for(auto& actor:s.character_draws){
        if(actor.actor_reference!=m.key_reference)continue;
        const auto pose=flykeys::KeyPose(rt.game,m,rt.frame);
        actor.enabled=!(rt.win_started&&s.intro_cutscene.playing);
        actor.cutscene_offset=pose.position_m;actor.desired_yaw=pose.yaw;
        if(actor.active_clip!="fly"&&actor.clips.contains("fly")){actor.active_clip="fly";actor.animation_time=0;actor.animation_loop=true;}
        break;
    }
    // ParticleTrail riders (PHYS_Trailer): each pawn's emitter sits on
    // the pawn; the key's trail hides with the key during the Win cutscene.
    for(const auto& pose:flykeys::TrailPoses(rt.game,m)){
        pawn_fx::Move(s.world_fx,pose.reference,rt.frame.ToScene(pose.location),  // the key's Snitch_Halo
            pose.reference!=m.key_reference||!(rt.win_started&&s.intro_cutscene.playing));
    }
}

bool QuestScene::ResolveFlyKeysMovement(const std::array<float,3>& center,LocomotionMove* output) const {
    auto& s=*state_;auto& rt=s.flykeys;
    const float speed=std::sqrt(DotVector(s.broom.motion.velocity,s.broom.motion.velocity))/kMetersPerUnrealUnit;
    rt.bsp_wall_contact=false;
    // GameCatch.BeginState: Harry.GotoState('Pursue'). Retail flies Harry after
    // the real (path) key at 1.0x/1.25x/1.9x its speed for the whole catch, so a
    // failed catch hands back to GamePlay at 75 % right behind the key. The
    // pursuit replaces the stick for this step only; the shared flight model's
    // acceleration keeps the hand-over smooth.
    auto& b=s.broom;
    const auto saved_input=b.input;const bool saved_boost=b.boost;
    const float saved_normal=b.lesson.normal_speed_unreal,saved_fast=b.lesson.boost_speed_unreal;
    const bool pursue=rt.loaded&&b.active&&rt.game.phase==flykeys::Phase::Catch;
    if(pursue){
        const auto chase=flykeys::PursueVelocity(rt.game,rt.metadata,rt.frame.ToUnreal(center));
        const float chase_speed=std::sqrt(chase[0]*chase[0]+chase[1]*chase[1]+chase[2]*chase[2]);
        b.input={};b.boost=false;
        if(chase_speed>1){
            const auto d=rt.frame.DirectionToScene(chase);  // rotation only: UU/s in scene axes
            const float planar=std::sqrt(d[0]*d[0]+d[2]*d[2]);
            if(planar>1e-3F)b.input.planar_forward={d[0]/planar,0,d[2]/planar};
            b.input.forward=planar/chase_speed;b.input.vertical=d[1]/chase_speed;
            b.lesson.normal_speed_unreal=b.lesson.boost_speed_unreal=chase_speed;
        }
    }
    const bool resolved=ResolveBroomMovement(center,output);
    if(pursue){b.input=saved_input;b.boost=saved_boost;b.lesson.normal_speed_unreal=saved_normal;b.lesson.boost_speed_unreal=saved_fast;}
    if(!resolved)return false;
    if(!rt.loaded||!s.broom.active)return true;
    bool wall=rt.bsp_wall_contact;
    // The 12 BlockAll torch cylinders (r90 h150 at z 1174).
    auto unreal=rt.frame.ToUnreal(AddVector(center,output->displacement));
    flykeys::Point normal{};
    if(blockers::ResolveSphere(rt.metadata.blockers.blockers,unreal,kPlayerCapsuleRadiusMeters/kMetersPerUnrealUnit,&normal,&wall)){
        output->displacement=SubtractVector(rt.frame.ToScene(unreal),center);++output->blocked_substeps;
        const auto n=rt.frame.DirectionToScene(normal);auto& v=s.broom.motion.velocity;
        const float into=std::min(0.0F,DotVector(v,n));
        for(unsigned axis=0;axis<3;++axis)v[axis]-=into*n[axis];
    }
    if(wall){rt.wall_hit=true;rt.wall_speed=speed;}
    return true;
}

void QuestScene::UpdateFlyKeysHands(const std::array<float,3>& free_hand,bool tracked,bool grip) {
    auto& rt=state_->flykeys;
    if(!IsFlyKeysMap(state_->map_id)||!rt.loaded)return;
    rt.hand_valid[1]=tracked;rt.hand_position[1]=free_hand;
    if(tracked&&grip&&!rt.hand_was_held[1])rt.hand_pressed[1]=true;
    rt.hand_was_held[1]=tracked&&grip;
    if(tracked)rt.hands_age=0;
}

void QuestScene::RestartFlyKeys() {
    auto& s=*state_;auto& rt=s.flykeys;auto& b=s.broom;
    if(!rt.loaded)return;
    // Retail RestartGame reloads the level: once-only events re-arm, doors close.
    if(s.challenge_initial_checkpoint_valid&&!s.challenge.graph.Restore(s.challenge_initial_checkpoint.graph_state))
        HPVR_LOGE("[hpvr.quest.flykeys] status=EVENT_RESET_FAILED");
    rt.game=flykeys::StartGame(rt.metadata,rt.game.random);
    rt.game.health=std::max(1,static_cast<int>(rt.metadata.tuning.harry_health*rt.start_health/campaign_flow::kFullHealth));  // baseHarry travel lifePotions
    rt.flight_started=rt.win_started=rt.fail_started=rt.travel_requested=rt.previous_valid=false;
    rt.action_pressed=rt.wall_hit=false;rt.bludger_hits=0;rt.next_stem.clear();
    b.active=false;b.phase=0;broom::ResetFlight(b.motion);b.camera_locations.clear();
    b.lesson.normal_speed_unreal=rt.metadata.tuning.harry_normal_speed;
    b.lesson.boost_speed_unreal=rt.metadata.tuning.harry_boost_speed;
    for(auto& door:s.doors){
        (void)movers::Settle(door.motion,0);door.phase=0;door.opening=false;door.completion_sent=false;
        door.loop_started=false;door.hold=0;
    }
    for(auto& actor:s.character_draws){
        actor.cutscene_offset={};actor.yaw=actor.desired_yaw=actor.base_yaw;actor.enabled=true;
        actor.animation_time=0;actor.animation_loop=true;
        actor.active_clip=actor.clips.contains("hover")?"hover":"breathe";
    }
    RebuildChallengeCollision();
    s.intro_cutscene.playing=false;s.intro_cutscene.camera_active=false;s.challenge.active_scene=0;
    s.challenge.pending_scenes.clear();s.frontend.progress.health=rt.start_health;
    // A same-map Continue after a win must be able to win (and travel) again.
    s.challenge.exit_shown=false;s.challenge.complete=false;s.challenge.next_level.clear();
    s.last_player=b.start_head;s.last_yaw=b.start_yaw;
    s.placement=s.frontend.progress;s.placement.player=b.start_head;s.placement.yaw=b.start_yaw;
    s.restore_pending=true;s.player_capsule_valid=false;s.audio.StopDialogue();
    RestartLevelMusic();s.cutscene_fade.OpenLevel();  // no door cues for the settle; RestartGame reloads
    HPVR_LOGI("[hpvr.quest.flykeys] status=RESTART");
    // The fresh game raises Intro on its first tick (GameIntro3).
}

// Retail has no SavePoint on this map and GameLost reloads it, so a save only
// ever records the map start: Continue restarts from the referee's Intro.
void QuestScene::SaveFlyKeysProgress() {
    auto& s=*state_;auto& rt=s.flykeys;auto& b=s.broom;
    if(!IsFlyKeysMap(s.map_id)||!rt.loaded||s.restoring)return;
    auto& progress=s.frontend.progress;
    progress.map_id=flykeys::kFlyKeysMapId;progress.phase=2;progress.page=0;progress.quest_stage=0;
    progress.player=b.start_head;progress.yaw=b.start_yaw;const auto live=std::exchange(progress.health,rt.start_health);
    progress.graph_state.clear();progress.activated_events.clear();progress.world_state="FLYKEYS_WORLD 1";
    const bool saved=s.frontend.Save();progress.health=live;
    HPVR_LOGI("[hpvr.quest.flykeys.save] status=%s snapshot=MAP_START",saved?"COMMITTED":"FAILED");
}

void QuestScene::RestoreFlyKeysProgress() {
    auto& s=*state_;auto& progress=s.frontend.progress;
    if(!progress.world_state.empty()&&progress.world_state!="FLYKEYS_WORLD 1"){
        s.frontend.ShowError("INVALID WINGED KEYS CHECKPOINT");return;
    }
    s.flykeys.start_health=campaign_flow::SavedHealth(progress.health);
    RestartFlyKeys();
}

void QuestScene::RequestFlyKeysTravel() {
    auto& s=*state_;auto& rt=s.flykeys;auto& b=s.broom;
    rt.travel_requested=false;b.active=false;broom::ResetFlight(b.motion);
    s.frontend.progress.completed_maps|=1U<<flykeys::kFlyKeysMapId;
    // The shared exit (row 26 has kMapSharedExit): travels into
    // Lev5_Chess when that row is reachable, otherwise saves and ends the release.
    HPVR_LOGI("[hpvr.quest.flykeys.travel] status=REQUESTED to=%s",rt.next_stem.c_str());
    RequestLevelTravel(rt.next_stem);
}
