// Quidditch match glue, part 2 of 2 (QuestScene members). See quest_quidditch_scene.inl for the guard.
// Included from quest_scene.cpp next to quest_broom_runtime.inl.
#if HPVR_ENABLE_QUIDDITCH_RUNTIME

void QuestScene::UpdateQuidditchHands(const std::array<float,3>& aim,const std::array<float,3>& palm,
    bool palm_valid,bool grip,bool boost,bool brake){
    auto& q=state_->quidditch;
    q.aim=aim;q.palm=palm;q.palm_valid=palm_valid;q.grip=grip;q.boost=boost;q.brake=brake;
}

void QuestScene::DispatchQuidditchEvent(const std::string& event){
    auto& s=*state_;auto& q=s.quidditch;
    if(!HasQuidditchMatch(s.map_id)||!q.match)return;
    QuidditchSceneServices services(s.audio,s.frontend,s.challenge.graph,s.character_draws,s.haptic);
    quidditch::ApplyMatchEvents(q.match->OnEvent(event),*q.match,q.frame,services,q.bridge);
    (void)s.challenge.graph.Dispatch(AsciiFold(event));
}

void QuestScene::AdvanceQuidditch(float seconds){
    auto& s=*state_;auto& q=s.quidditch;
    if(!q.match||!std::isfinite(seconds)||seconds<=0)return;
    const float step=std::min(seconds,.05F);
    if(!s.tracking_active||s.frontend.PausesWorld())return;
    // A Continue/level-select load that skipped BeginLevel still
    // gets CutScene0 (bLevelLoadStarts) and so the referee's three triggers.
    if(!q.intro_started)StartQuidditchIntro(false);
    if(!q.active){
        q.active=true;
        QuidditchSceneServices services(s.audio,s.frontend,s.challenge.graph,s.character_draws,s.haptic);
        quidditch::ApplyMatchEvents(q.match->Begin(),*q.match,q.frame,services,q.bridge);
    }
    // scene-finished edge for the Lev3_Quid2 story.
    const bool was_playing=s.intro_cutscene.playing;const auto playing_ref=s.challenge.active_scene;
    AdvanceIntroCutscene(step);
    // QuestScene::Advance returns before its generic actor
    // loop on this path: run the role/cutscene clips and ease the headings.
    for(auto& actor:s.character_draws){
        actor.animation_time+=step;
        actor.yaw+=std::clamp(std::remainder(actor.desired_yaw-actor.yaw,kTau),-8*step,8*step);
    }
    if(q.story&&was_playing&&!s.intro_cutscene.playing)q.story->SceneFinished(playing_ref);
    (void)s.challenge.graph.Advance(step);
    // The map-13 effect pump below drains the graph once per tick (it also
    // runs mover triggers); it applies the Lev3_Quid2 story gate itself.
    quidditch::MatchInput input;
    input.delta_seconds=step;
    input.head_position=q.frame.FromScene({s.last_player[0],s.last_player[1],s.last_player[2]});
    input.head_forward=q.frame.DirectionFromScene({q.head_forward[0],q.head_forward[1],q.head_forward[2]});
    input.aim_forward=q.frame.DirectionFromScene({q.aim[0],q.aim[1],q.aim[2]});
    input.steer_by_look=s.frontend.vr.broom_by_look;input.climb_stick=q.climb_stick;
    input.boost=q.boost;input.brake=q.brake;
    input.grab_pressed=q.grip&&!q.grip_previous;q.grip_previous=q.grip;
    input.palm_valid=q.palm_valid;
    if(q.palm_valid)input.palm_position=q.frame.FromScene({q.palm[0],q.palm[1],q.palm[2]});
    input.wall_contact=q.bsp_contact;input.wall_normal=q.bsp_normal;q.bsp_contact=false;
    input.wall_hold=std::exchange(q.card_hold,false);
    const bool free_flight=q.match->harry_mode()==quidditch::HarryMode::FreeFlight;const auto before=q.match->harry_position();
    QuidditchSceneServices services(s.audio,s.frontend,s.challenge.graph,s.character_draws,s.haptic);
    quidditch::ApplyMatchEvents(q.match->Tick(input),*q.match,q.frame,services,q.bridge);
    // BroomHarry collides with the world BSP in free flight
    // (pitch floor, stands, towers); the match only knew the BlockAll/BlockPlayer
    // cylinders. Slide the step along the blocking axes and report the wall.
    if(free_flight&&q.match->harry_mode()==quidditch::HarryMode::FreeFlight&&!s.collision_triangles.empty()){
        const auto hit=quidditch::SweepBroomCapsule(q.frame.ToScene(before),q.frame.ToScene(q.match->harry_position()),
            [&s](const quidditch::Vec3& p){return BroomCapsuleBlocked(s.collision_triangles,{p[0],p[1],p[2]});});
        if(hit.contact){
            q.match->SetHarryPosition(q.frame.FromScene(hit.position_m));
            q.bsp_contact=!hit.ceiling_only;q.bsp_normal=q.frame.DirectionFromScene(hit.normal_m);
        }
    }
    // The VR eye keeps the retail camera distance from the hedge cards (quest_quidditch_head_clearance.inl).
    if(free_flight&&q.match->harry_mode()==quidditch::HarryMode::FreeFlight&&!q.foliage.empty()){
        bool held=false;std::array<float,3> n{};
        const auto from=q.frame.ToScene(before),to=q.frame.ToScene(q.match->harry_position());
        const auto kept=KeepHeadClearOfCards(q.foliage,{from[0],from[1],from[2]},{to[0],to[1],to[2]},kQuidditchHeadCardClearanceMeters,&held,&n);
        // A comfort clamp, not a wall: retail flies through the cards, so no bump, sound or damage (no bsp_contact).
        if(held){q.match->SetHarryPosition(q.frame.FromScene({kept[0],kept[1],kept[2]}));q.card_hold=true;}
        if(held!=q.foliage_held)HPVR_LOGI("[hpvr.quest.quidditch] head_card=%s eye=%.2f,%.2f,%.2f",held?"HELD":"CLEAR",kept[0],kept[1],kept[2]);
        q.foliage_held=held;
    }
    q.poses=quidditch::CollectActorPoses(*q.match,q.frame);
    for(const auto& pose:q.poses)for(auto& actor:s.character_draws)if(actor.actor_reference==pose.actor_reference){
        actor.enabled=pose.visible;
        actor.cutscene_offset={pose.position_m[0]-actor.base_origin[0],pose.position_m[1]-actor.base_origin[1],
            pose.position_m[2]-actor.base_origin[2]};
        actor.yaw=actor.desired_yaw=pose.yaw; // match pawns carry an exact heading
    }
    // Effect pump (as AdvanceBroom). The referee's
    // TriggerEvent End -> CutScene1 (cutscene_start), MusicEvents, cutscene
    // `Trigger spinMover/dollyMover/BehindTowerMover` (mover_trigger) and
    // SpecialEvent sounds. Not gated on ChallengeActivated: a replayed match
    // (RestartGame) must still be able to start CutScene1.
    {
        auto& c=s.challenge;
        for(unsigned pass=0;pass<16&&c.graph.healthy();++pass){
            const auto effects=c.graph.DrainEffects();if(effects.empty())break;
            for(const auto& effect:effects){
                if(effect.kind==MapEventKind::mover_trigger){
                    for(auto& door:s.doors)if(door.actor_reference==effect.actor_reference){
                        door.opening=door.initial_state.find("toggle")!=std::string::npos?!door.opening:effect.enabled;
                        door.motion.seconds=door.opening?door.open_seconds:door.close_seconds;
                        if(movers::Start(door.motion,door.opening,door.looping&&effect.enabled)){door.completion_sent=false;door.hold=0;}
                    }
                }else if(WorldAudioEffect(effect)){  // music, sound, popup
                }else if(effect.kind==MapEventKind::cutscene_start&&effect.actor_reference!=c.active_scene){
                    // Lev3_Quid2: only the authored chapter order may start a scene.
                    if(q.story&&!q.story->RequestScene(effect.actor_reference,q.match?q.match->level_time():0.0))continue;
                    if(std::ranges::find(c.pending_scenes,effect.actor_reference)==c.pending_scenes.end())c.pending_scenes.push_back(effect.actor_reference);
                }
                // actor_trigger (GameReferee/Snitch/Bludger) is consumed by the
                // match through DispatchQuidditchEvent; the rest have no receiver here.
            }
        }
        // Movers only animate (the match owns Harry, no BSP collision rebuild);
        // arrival still signals the graph (Mover8/9 nav events).
        for(auto& door:s.doors){
            if(door.hold>0){
                door.hold=std::max(0.0F,door.hold-step);
                if(door.hold==0){door.motion.seconds=door.close_seconds;(void)movers::Start(door.motion,false);}
            }else{
                const auto arrival=movers::Advance(door.motion,step);
                if(arrival.finished&&!door.completion_sent){door.completion_sent=true;(void)c.graph.Signal(door.actor_reference);}
            }
            if(door.motion.count>1){
                const float key=static_cast<float>(door.motion.current)+
                    (static_cast<float>(door.motion.target)-static_cast<float>(door.motion.current))*door.motion.phase;
                door.phase=std::clamp(key/static_cast<float>(door.motion.count-1),0.0F,1.0F);
            }
        }
        (void)FollowMoverNavRiders(s.npcs,s.doors,s.intro_cutscene); // spinMoverNav / dollyMoverNav / BehindTowerMoverNav ride their movers
        // AttachTag riders: the hut sweep, the common-room dolly and the
        // storybook lift/orbit carry their CutCameraPos/CutMark (Mover.PostBeginPlay SetBase).
        if(s.intro_cutscene.playing&&c.scenes.contains(c.active_scene))for(const auto& rider:q.riders){
            const auto door=std::ranges::find(s.doors,rider.mover_reference,&DoorDraw::actor_reference);
            if(door==s.doors.end())continue;
            for(const auto& authored:c.scenes.at(c.active_scene).locations){
                if(authored.actor_reference!=rider.rider_reference)continue;
                const auto position=MoverPoint(*door,authored.position);
                for(auto& location:s.intro_cutscene.locations)if(location.actor_reference==authored.actor_reference)location.position=position;
                for(auto& track:s.intro_cutscene.tracks)if(track.camera){
                    std::string target;
                    for(std::size_t i=0;i<std::min(track.next_command,track.commands.size());++i){
                        const auto split=track.commands[i].find(' ');const auto op=AsciiFold(track.commands[i].substr(0,split));
                        if(split!=std::string::npos&&(op=="moveto"||op=="teleport"||op=="goto"))target=AsciiFold(track.commands[i].substr(split+1));
                    }
                    if(target!=AsciiFold(authored.alias))continue;
                    if(track.moving)track.move_target=position;
                    else{s.intro_cutscene.camera_position=position;s.intro_cutscene.camera_position_valid=true;track.position=position;}
                }
            }
        }
        if(!s.intro_cutscene.playing&&!c.pending_scenes.empty()){
            const auto ref=c.pending_scenes.front();c.pending_scenes.erase(c.pending_scenes.begin());
            HPVR_LOGI("[hpvr.quest.quidditch] status=SCENE_START ref=%d",int(ref));
            StartChallengeScene(ref);
        }
    }
    q.vignette=quidditch::ComfortVignette(q.match->harry_speed(),0);
    // The 2500 uu/s lift-off and the victory lap fade toward black.
    q.fade_alpha=quidditch::quid2::ScriptedFlightFade(q.match->harry_mode(),q.match->harry_speed());
    // CutScene1 (Tag End) `ChangeLevel lev3_intro` marks the challenge complete; leave through the
    // shared exit once it has finished (end notice until Lev3_Intro is reachable).
    if(s.challenge.complete&&!s.intro_cutscene.playing){RequestLevelTravel(s.challenge.next_level);return;}
    if(services.restart_requested){
        // Story GameLost -> RestartGame: restart the match, not the storybook.
        HPVR_LOGI("[hpvr.quest.quidditch] status=RESTART");
        q.active=false;q.bridge={};q.bsp_contact=false;
        // A VR restart skips the Lev3_Quid2 storybook, so the new
        // match resumes the first run's level time (snitch speed schedule).
        quidditch::MatchOptions options;
        if(q.story&&q.story->restart_level_time()>0)options.initial_level_time=q.story->restart_level_time();
        q.match=std::make_unique<quidditch::Match>(*q.metadata,q.duration,options);  // cooked durations
        // RestartGame reloads the level, which replays CutScene0 and its
        // three `Trigger GameReferee` lines for the new referee.
        StartQuidditchIntro(true);
    }
}

void QuestScene::StartQuidditchIntro(bool restart){
    auto& s=*state_;
    if(!HasQuidditchMatch(s.map_id))return;
    if(!restart&&s.quidditch.intro_started)return; // BeginLevel and the first tick may both ask
    s.quidditch.intro_started=true;
    if(!s.challenge_initial_checkpoint_valid){
        s.challenge_initial_checkpoint=s.frontend.progress;
        s.challenge_initial_checkpoint.graph_state=s.challenge.graph.Serialize();
        s.challenge_initial_checkpoint_valid=true;
    }
    if(restart){
        if(!s.challenge.graph.Restore(s.challenge_initial_checkpoint.graph_state)){
            s.frontend.ShowError("QUIDDITCH EVENT RESET FAILED");return;
        }
        s.intro_cutscene=s.initial_intro;s.intro_cutscene.playing=false;s.intro_cutscene.camera_active=false;
        s.challenge.active_scene=0;s.challenge.pending_scenes.clear();s.challenge.complete=false;
        for(auto& door:s.doors){
            (void)movers::Settle(door.motion,0);door.phase=0;door.opening=false;door.completion_sent=false;
            door.loop_started=false;door.hold=0;door.grid_offset={};door.grid_target={};
        }
        for(auto& actor:s.character_draws){
            actor.cutscene_offset={};actor.yaw=actor.desired_yaw=actor.base_yaw;actor.enabled=true;
            actor.animation_time=0;actor.animation_loop=true;
            actor.active_clip=actor.clips.contains("hover")?"hover":"breathe";
        }
        s.audio.StopDialogue();RestartLevelMusic();s.cutscene_fade.OpenLevel();  // RestartGame reloads the level
    }
    // Lev3_Quid2 starts the storybook (CutScene3) on load and
    // CutScene0 on a VR restart; the story decides, the graph never replays
    // CutScene3 (bTriggerStarts=False).
    if(auto& q=s.quidditch;q.story){
        const auto ref=q.story->Begin(restart);
        if(ref&&s.challenge.scenes.contains(ref)){
            StartChallengeScene(ref);
            HPVR_LOGI("[hpvr.quest.quidditch] status=CHAPTER_START ref=%d restart=%d",int(ref),restart?1:0);
            return;
        }
        s.frontend.ShowError("QUIDDITCH CHAPTER CUTSCENE IS MISSING");
        return;
    }
    // bPlayOnce=False: replay on every load/restart, no ChallengeActivated gate.
    for(const auto& [ref,scene]:s.challenge.scenes)if(scene.play_on_load){
        StartChallengeScene(ref);
        HPVR_LOGI("[hpvr.quest.quidditch] status=INTRO_START ref=%d restart=%d",int(ref),restart?1:0);
        return;
    }
    s.frontend.ShowError("QUIDDITCH INTRO CUTSCENE IS MISSING");
}

// event-graph effects for the quidditch maps. The map-13
// glue dispatched tags into the graph but never drained it, so a graph-started
// CutScene (End, HagridHutCut, CommonRoomCut, QuidIntro) and MusicEvents
// never ran. Same reduction as the broom runtime (quest_broom_runtime.inl).
void QuestScene::DrainQuidditchEffects(){
    auto& s=*state_;auto& q=s.quidditch;auto& c=s.challenge;
    for(unsigned pass=0;pass<16&&c.graph.healthy();++pass){
        const auto effects=c.graph.DrainEffects();if(effects.empty())break;
        for(const auto& effect:effects){
            if(effect.kind==MapEventKind::cutscene_start&&effect.actor_reference!=c.active_scene){
                // Lev3_Quid2: only the authored chapter order may start a scene.
                if(q.story&&!q.story->RequestScene(effect.actor_reference,q.match?q.match->level_time():0.0))continue;
                if(std::ranges::find(c.pending_scenes,effect.actor_reference)==c.pending_scenes.end())
                    c.pending_scenes.push_back(effect.actor_reference);
            }else (void)WorldAudioEffect(effect);  // music, sound, popup: the same owner as every other row
            // mover_trigger for the mover-attached cutscene cameras.
        }
    }
    if(!s.intro_cutscene.playing&&!c.pending_scenes.empty()){
        const auto ref=c.pending_scenes.front();c.pending_scenes.erase(c.pending_scenes.begin());StartChallengeScene(ref);
    }
}

void QuestScene::OnQuidditchChangeLevel(const std::string& map){
    auto& q=state_->quidditch;
    if(!q.story){
        // Map 13 has no chapter story; CutScene1 'End' ChangeLevel lev3_intro is its retail exit.
        if(const auto stem=quidditch::QuidditchOneChangeLevel(state_->map_id,map)){
            HPVR_LOGI("[hpvr.quest.quidditch] status=MATCH_EXIT next_map=%s",stem->c_str());
            RequestLevelTravel(*stem); // lev3_intro (id 14): end notice until it ships
        }
        return;
    }
    if(const auto stem=q.story->ChangeLevel(map)){
        HPVR_LOGI("[hpvr.quest.quidditch] status=CHAPTER_EXIT next_map=%s",stem->c_str());
        // Generic campaign travel: lev4_sneak is row 22. Until it
        // is reachable the shared exit records map 21 complete, saves and shows
        // the end notice.
        RequestLevelTravel(*stem);
    }
}

float QuestScene::QuidditchFadeAlpha() const {
    return state_&&quidditch::IsQuidditchRuntimeMap(state_->map_id)?state_->quidditch.fade_alpha:0.0F;
}

bool QuestScene::ResolveQuidditchMovement(const std::array<float,3>& center,LocomotionMove* output) const {
    if(!output)return false;
    *output={};const auto& s=*state_;const auto& q=s.quidditch;
    if(!q.match||IsCutscenePlaying())return true;
    // The match owns Harry's pose; the scene follows it (no collision here:
    // stands/ceiling/hoop discs are resolved in the match, BSP contact is reported back through
    // MatchInput.wall_contact).
    const auto target=q.frame.ToScene(q.match->harry_position());
    std::array<float,3> eye{target[0],target[1],target[2]};
    output->displacement=SubtractVector(eye,center);
    return true;
}

#endif // HPVR_ENABLE_QUIDDITCH_RUNTIME
