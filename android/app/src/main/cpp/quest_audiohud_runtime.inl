// QuestScene members shared by every map: MusicEvent / SpecialEvent / WarnTrigger
// effects, the flight rows' world audio and broom loops, Lev_Tut1's authored audio events and the
// song a restored save resumes. Included by quest_scene.cpp after quest_flykeys_runtime.inl.

// Applies a music, sound or warning effect of any map's event graph. False: not one of those.
bool QuestScene::WorldAudioEffect(const MapEventEffect& effect){
    auto& s=*state_;
    if(effect.kind==MapEventKind::warning){(void)ShowWarnTrigger(effect.actor_reference);return true;}
    if(effect.kind==MapEventKind::music){
        if(TriggerWorldMusic(s.world_audio,effect.actor_reference,s.frontend.assets,s.frontend.progress,s.audio))return true;
        for(const auto& music:s.frontend.assets.music_cues)if(music.actor_reference==effect.actor_reference)
            s.audio.SelectMusic(effect.enabled&&music.music_index>=0?static_cast<unsigned>(music.music_index):~0U);
        return true;
    }
    if(effect.kind!=MapEventKind::sound)return false;
    if(s.restoring||TriggerWorldSpecialEvent(s.world_audio,effect.actor_reference,s.audio_listener))return true;
    const auto split=effect.asset_path.find_last_of('.');
    if(const auto sound=GameplayDialogueIndex(s.frontend.assets,effect.asset_path.substr(split==std::string::npos?0:split+1)))
        (void)s.audio.PlayWorldEffect(*sound,.75F);
    return true;
}

bool QuestScene::PlayNamedSound(std::string_view name,float volume,const std::array<float,3>* at,float radius_m,float pitch){
    auto& s=*state_;if(name.empty()||s.restoring)return false;
    const std::string object(name.substr(name.find_last_of('.')==std::string_view::npos?0:name.find_last_of('.')+1));
    if(s.world_audio.named_logged.insert(object).second)HPVR_LOGI("[hpvr.quest.named_sound] name=%s volume=%.2f radius=%.1f pitch=%.2f",
        object.c_str(),volume,radius_m,pitch);  // first use per level
    if(const auto clip=GameplayDialogueIndex(s.frontend.assets,object)){
        if(at&&radius_m>0)return s.audio.PlayWorldEffectAt(*clip,volume,*at,radius_m,effect_mix::Priority::gameplay,{},pitch);
        return s.audio.PlayWorldEffectPitched(*clip,volume,pitch);
    }
    const auto found=s.world_audio.named_clips.find(AsciiFold(object));if(found==s.world_audio.named_clips.end())return false;
    if(at&&radius_m>0)return s.audio.PlayWorldEventAt(found->second,volume,*at,radius_m,pitch,effect_mix::Priority::gameplay);
    return s.audio.PlayWorldEvent(found->second,volume,effect_mix::Priority::gameplay);
}

// ChocolateFrog.holdstill: CROAK, ribbit, hop, BREATH, ribbit, hop. The cooked loop plays exactly
// that (20 + 29 frames at 30 Hz, 1.67 s, 29 frames), so the cues follow the shared pickup clock.
void QuestScene::PlayFrogCroaks(float before,float after){
    auto& s=*state_;if(IsCutscenePlaying())return;
    const auto& progress=s.frontend.progress;
    for(const auto& bean:s.beans){
        if(bean.kind!=1||!(bean.duration>1.7F))continue;
        const float frame=(bean.duration-1.67F)/78.0F;bool cue=false;
        for(const float at:{20*frame,bean.duration-29*frame})
            cue|=std::floor((after-at)/bean.duration)>std::floor((before-at)/bean.duration);
        if(!cue||(s.map_id==0&&progress.frog_taken)||std::ranges::binary_search(progress.collected_beans,bean.actor_reference)||
           (bean.source_actor&&!ChallengeRewardsReady(s.challenge.props,bean.source_actor,progress)))continue;
        const auto at=BeanWorldPosition(bean);
        (void)PlayNamedSound("frog_ribbit",1,&at,world_audio::kDefaultTransientSoundRadiusUnreal*kMetersPerUnrealUnit);
    }
}
// Retail WingardiumBlock.Landed.
void QuestScene::PlayBlockLanding(std::int32_t reference,const std::array<float,3>& at){
    const auto pick=ambient::ParticleHash(static_cast<std::uint32_t>(reference)^static_cast<std::uint32_t>(state_->bean_time*1000));
    (void)PlayNamedSound("Block_stop"+std::to_string(1+pick%3),1,&at,world_audio::kDefaultTransientSoundRadiusUnreal*kMetersPerUnrealUnit);
}
// Counters that hide themselves (baseHudItem.Show: 5 s) and the Quidditch catch popup.
void QuestScene::AdvanceLevelHud(float seconds){
    auto& s=*state_;if(!std::isfinite(seconds)||seconds<=0)return;
    if(s.fire1.loaded){
        const auto seeds=s.fire1.level.seeds.seed_count();
        if(seeds>s.seed_hud_count)s.seed_hud_time=5;
        s.seed_hud_count=seeds;
    }
    s.seed_hud_time=std::max(0.0F,s.seed_hud_time-seconds);
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    // baseQHudGame.SetQuidditchMatch shows catch_snitch_text_02 until DestroyPopup.
    if(const bool shown=HasQuidditchMatch(s.map_id)&&s.quidditch.bridge.catch_prompt;shown!=s.catch_prompt_shown){
        s.catch_prompt_shown=shown;
        if(shown)(void)ShowPrompt("catch_snitch_text_02",subtitles::kHeldPromptSeconds);else HidePrompt();
    }
    if(HasQuidditchMatch(s.map_id)&&s.quidditch.match&&!s.quidditch.hint_shown&&!IsCutscenePlaying()&&!s.frontend.Visible()&&
        s.quidditch.match->harry_mode()==quidditch::HarryMode::FreeFlight){
        s.quidditch.hint_shown=true;
        (void)ShowPrompt(s.frontend.vr.broom_by_look?subtitles::kSteerByLookKey:subtitles::kSteerByHandKey,8);
    }
#endif
}

// Lev_Tut2 GameTrial: Hooch's comments, the boost/brake popups, the countdown ticks and BroomHarry's
// wall thump (HitSounds, SLOT_Interact, volume speed / AirSpeedNormal).
void QuestScene::AdvanceBroomTrialVoice(float seconds,bool hit){
    auto& s=*state_;auto& b=s.broom;if(b.path>=b.routes.size())return;
    broom::TrialInput input;
    input.remaining=static_cast<float>(broom::SessionTimeRemaining(b.session));input.stage=b.session.stage;
    const auto& stage=b.routes[b.path][std::min<std::size_t>(b.session.stage,4)];
    input.stage_hoops=stage.size();input.next_hoop=b.session.route.next_index+1;input.hoop_hit=hit;
    const float speed=std::sqrt(DotVector(b.motion.velocity,b.motion.velocity)),normal=std::max(.1F,b.lesson.normal_speed_unreal*kMetersPerUnrealUnit);
    input.speed_ratio=speed/normal;
    if(hit&&b.session.route.next_index>0&&b.session.route.next_index<=stage.size()&&speed>.01F){
        const auto& n=stage[b.session.route.next_index-1].normal;const float length=std::sqrt(DotVector(n,n));
        if(length>0)input.in_line=DotVector(b.motion.velocity,n)/(speed*length);
    }
    const float steer=std::abs(b.input.strafe)>.3F?b.input.strafe:std::abs(b.input.vertical)>.3F?b.input.vertical:0;
    input.steering=steer>0?1:steer<0?-1:0;
    input.wall_hit=b.wall_contact&&!b.wall_previous;b.wall_previous=std::exchange(b.wall_contact,false);
    const float stick=std::hypot(b.input.forward,b.input.strafe);
    input.boosting=b.boost;input.braking=b.stick_used&&stick<.1F;b.stick_used|=stick>.5F;
    input.random=static_cast<float>((b.random=b.random*1664525U+1013904223U)>>8)/16777216.0F;
    if(input.wall_hit)(void)PlayNamedSound("Q_Collision"+std::to_string(1+(b.random>>16)%3),std::clamp(b.wall_speed/normal,0.F,1.F));
    const auto cues=b.trial.Advance(input,seconds);
    if(cues.timer_tick)(void)PlayNamedSound("timer_"+std::to_string(cues.timer_tick),.5F);
    if(!cues.hint.empty())(void)ShowPrompt(cues.hint,broom::kHintShownSeconds);
    if(!cues.comment.empty())if(const auto line=GameplayDialogueIndex(s.frontend.assets,std::string(cues.comment))){
        (void)s.audio.PlayDialogue(*line);
        HPVR_LOGI("[hpvr.quest.broom.comment] line=%s stage=%zu",std::string(cues.comment).c_str(),b.session.stage+1);
    }
}

// Keys of QuestFrontEnd::LevelHudBakes for this frame.
void QuestScene::CollectLevelHud(std::vector<std::string>& keys)const{
    const auto& s=*state_;
    const auto add=[&](const char* name,unsigned value){keys.push_back(name+std::to_string(value));};
    const auto catch_game=[&](float target,float zone,float miss,bool caught){  // baseQHudGame.Paint
        keys.emplace_back("catch_bar");
        add("catch_hand_",caught?3U:miss>0?2U:target<zone?0U:1U);
        if(!caught)add("catch_target_",static_cast<unsigned>(std::clamp(target,0.F,255.F)));
    };
    if(s.seed_hud_time>0)add("seed_count_",std::min(99U,s.seed_hud_count));
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    if(HasQuidditchMatch(s.map_id)&&s.quidditch.match){
        const auto& q=s.quidditch;
        if(q.bridge.catch_prompt){const auto& bar=q.match->catch_bar();catch_game(bar.target,bar.catch_zone,bar.miss_feedback_seconds,false);}
        else if(q.bridge.bar_visible)add("hoop_bar_",static_cast<unsigned>(std::clamp(q.bridge.progress,0,100)));
        return;
    }
#endif
    if(IsFlyKeysMap(s.map_id)&&s.flykeys.loaded){
        const auto& game=s.flykeys.game;
        if(flykeys::KeyBarVisible(game))add("hoop_bar_",flykeys::KeyBarPercent(game));
        else if(game.phase==flykeys::Phase::Catch)catch_game(game.catch_bar,s.flykeys.metadata.tuning.catch_zone,game.catch_miss_time,false);
        return;
    }
    if(s.map_id==kBroomstickTrainingMapId){
        if(!s.broom.active)return;
        const unsigned hits=std::min(s.broom.hits,kBroomHudHoops);
        add("hoop_bar_",hits*100/kBroomHudHoops);add("hoop_count_",hits);
        const float most=s.broom.lesson.max_banked_seconds[std::min(s.broom.path,1U)];
        add("timer_bar_",HudBarPixels(most>0?static_cast<float>(broom::SessionTimeRemaining(s.broom.session))/most:0));
        return;
    }
    // HPHud.DrawEnemyHealth while BossTarget is BossQuirrel (EncounterTrigger until the defeat).
    if(s.finale.active&&s.finale.runtime.encounter&&finale::BossHealthBar(s.finale.runtime)>0)
        add("boss_bar_",HudBarPixels(finale::BossHealthBar(s.finale.runtime)));
}

// HPBase.WarnTrigger: the pickup.int popup for `durration` seconds. Trigger() calls Touch(), and
// bTriggerOnceOnly then disables the touch, so an event also uses up Harry's later contact; a
// further event still shows it. A skipped scene's popups wait until the skip is over.
bool QuestScene::ShowWarnTrigger(std::int32_t reference){
    auto& s=*state_;
    for(auto& warning:s.world_audio.warnings)if(warning.spec.actor_reference==reference){
        if(warning.spec.once){warning.spent=true;world_audio::RememberSpentWarning(s.frontend.progress.activated_events,reference);}
        if(warning.spec.message=="ingame_help_04")return true;  // AUTOJUMP: the VR options have none
        if(s.restoring){
            if(std::ranges::find(s.world_audio.held_warnings,reference)==s.world_audio.held_warnings.end())s.world_audio.held_warnings.push_back(reference);
            return true;
        }
        HPVR_LOGI("[hpvr.quest.warn] ref=%d key=%s seconds=%.1f",reference,warning.spec.message.c_str(),warning.spec.seconds);
        return ShowPrompt(warning.spec.message,warning.spec.seconds);
    }
    return false;
}
// WarnTrigger.Touch ignores TriggerType, so Harry's contact shows it too (Lev5_Chess WarnTrigger0,
// Lev_Tut1's jump help).
void QuestScene::AdvanceWarnTriggers(){
    auto& s=*state_;
    if(auto& held=s.world_audio.held_warnings;!held.empty()&&!s.restoring&&!s.restore_pending&&!s.subtitle_panel.Showing(subtitles::Channel::Prompt)){
        const auto reference=held.front();held.erase(held.begin());(void)ShowWarnTrigger(reference);
    }
    if(s.world_audio.warnings.empty()||s.restoring||s.restore_pending||!s.player_capsule_valid||IsCutscenePlaying())return;
    for(auto& warning:s.world_audio.warnings){
        const auto d=SubtractVector(s.player_capsule,warning.position);
        const bool inside=warning.spec.touchable&&std::abs(d[1])<=warning.half_height+kPlayerCapsuleHalfHeightMeters&&
            std::hypot(d[0],d[2])<=warning.radius+kPlayerCapsuleRadiusMeters;
        if(inside&&!warning.inside&&!warning.spent)(void)ShowWarnTrigger(warning.spec.actor_reference);
        warning.inside=inside;
    }
}

// A loaded save keeps the player's Song, and Galaxy SetViewport starts it again with MTRAN_Instant;
// a fresh level plays LevelInfo.Song, or nothing when the map authors none.
void QuestScene::ResumeLevelMusic(){
    auto& s=*state_;const auto& front=s.frontend;
    const auto ref=world_audio::RememberedLevelMusic(front.progress.activated_events);
    if(const auto* spec=ref?s.world_audio.music.Find(ref):nullptr){
        const auto choice=ResolveWorldMusic(s.world_audio,*spec,{ref,spec->silence,!spec->play_once_only,world_audio::MusicTransition::instant},front.assets);
        if(choice.select){s.audio.SelectMusic(choice.index,!spec->play_once_only);return;}
    }
    // Lev_Tut1 saves of earlier versions carry no song: the hall theme (entry_stairs) they played.
    s.audio.SelectMusic(s.map_id==0&&front.progress.phase==2?3U:front.assets.level_music_index);
}
// Retail RestartGame reloads the level: its song, its popups and every bOnceOnly event start over.
void QuestScene::RestartLevelMusic(){
    auto& s=*state_;auto& events=s.frontend.progress.activated_events;
    std::erase_if(events,[&](std::int32_t ref){return ref>=world_audio::kMusicMemoryBase?ref<=world_audio::kWarnMemoryEnd:s.world_audio.music.Find(ref)!=nullptr;});
    ResetWorldAudio(s.world_audio,s.frontend.progress);
    for(auto& warning:s.world_audio.warnings)warning.inside=false;
    ResumeLevelMusic();
}

// Maps 2, 9, 13, 21 and 26, after their runtime: Harry's broom, the other riders, the pursuing
// bludgers or keys, then the MusicEvent envelope, one-shots and authored loops.
void QuestScene::FlushFlightAudio(float seconds){
    auto& s=*state_;auto& w=s.world_audio;
    if(!w.enabled||!std::isfinite(seconds)||seconds<=0||!s.tracking_active)return;
    auto listener=s.last_player;
    [[maybe_unused]] const auto pursuit=[&](std::int32_t owner,const std::array<float,3>& at){
        AddLiveLoop(w,"bludger_loop",owner,at,10000*kMetersPerUnrealUnit,1);};
    w.actor_emitters.clear();
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    if(HasQuidditchMatch(s.map_id)){
        const auto& q=s.quidditch;listener=s.audio_listener;
        for(const auto& pose:q.poses)if(pose.visible)
            if(const auto loop=w.actor_loops.find(pose.actor_reference);loop!=w.actor_loops.end())
                w.actor_emitters.push_back({pose.actor_reference,loop->second.sound,{pose.position_m[0],pose.position_m[1],pose.position_m[2]},
                    loop->second.radius_m,loop->second.volume,true,loop->second.pitch});
        if(q.match&&!IsCutscenePlaying()){
            const auto forward=q.match->harry_forward();const float speed=q.match->harry_speed()*kMetersPerUnrealUnit;
            const auto& tuning=q.metadata->broom;
            AddBroomLoops(w,listener,{forward[0]*speed,forward[2]*speed,forward[1]*speed},tuning.air_speed_normal,tuning.air_speed_boost);
            for(const auto& pawn:q.match->bludgers())if(pawn.state()==quidditch::PawnState::Pursue&&!pawn.hidden())
                pursuit(pawn.config().actor_reference,q.frame.ToScene(pawn.position()));
        }
    }else
#endif
    {
        const auto& b=s.broom;
        if(b.active&&!IsCutscenePlaying())AddBroomLoops(w,listener,b.motion.velocity,b.lesson.normal_speed_unreal,b.lesson.boost_speed_unreal);
        if(IsFlyKeysMap(s.map_id)&&s.flykeys.loaded){
            const auto& rt=s.flykeys;const auto n=std::min(rt.game.angry.size(),rt.metadata.angry_keys.size());
            for(std::size_t i=0;i<n;++i)if(rt.game.angry[i].state==flykeys::AngryState::Pursue)
                pursuit(rt.metadata.angry_keys[i].reference,rt.frame.ToScene(rt.game.angry[i].location));
        }
    }
    if(s.restoring)w.requests.clear();
    FlushWorldAudio(w,s.doors,listener,std::min(seconds,.05F),s.audio,s.challenge.graph);
}

// Lev_Tut1 (map 0) runs its story from the C30-era script, not from a MapEventGraph. This graph is
// audio only: MusicEvents MU2..MU16 and FlybyMusic, the ghostly/CrowdSound/Giggling SpecialEvents
// and the HelpWith... WarnTriggers. Mover, cutscene and actor effects stay with the story code.
// It also runs through a skipped scene (`restoring`), so the song and the popups the scene leaves
// behind are the retail ones; WorldAudioEffect and FlushWorldAudio drop that time's one-shots.
void QuestScene::ResetMapZeroAudio(){
    auto& s=*state_;if(s.map_id!=0)return;
    s.audio_graph=s.initial_audio_graph;
    for(auto& zone:s.audio_zones)zone.inside=true;  // arm on leaving: a restored pose is not an entry
    ResetWorldAudio(s.world_audio,s.frontend.progress);
}
void QuestScene::DispatchMapZeroAudio(const std::string& tag){
    auto& s=*state_;if(s.map_id==0&&s.world_audio.enabled)(void)s.audio_graph.Dispatch(tag);
}
void QuestScene::AdvanceMapZeroAudio(float step){
    auto& s=*state_;auto& w=s.world_audio;if(s.map_id!=0||!w.enabled)return;
    if(!s.restore_pending){
        // The retail pawn walks through its cutscenes, so its scripted walk touches the triggers.
        auto body=s.player_capsule;bool valid=s.player_capsule_valid;
        if(IsCutscenePlaying()){valid=false;for(const auto& actor:s.character_draws)if(actor.actor_reference==kHarryActorReference&&actor.enabled){
            body=AddVector(AddVector(actor.base_origin,actor.cutscene_offset),{0,kPlayerCapsuleHalfHeightMeters,0});valid=true;}}
        if(valid)for(auto& zone:s.audio_zones){
            const auto d=SubtractVector(body,zone.position);
            const bool inside=std::abs(d[1])<=zone.half_height+kPlayerCapsuleHalfHeightMeters&&std::hypot(d[0],d[2])<=zone.radius+kPlayerCapsuleRadiusMeters;
            if(inside&&!zone.inside){
                HPVR_LOGI("[hpvr.quest.map0.audio] touch=%s event=%s",zone.object_name.c_str(),zone.event.c_str());
                (void)s.audio_graph.Touch(zone.actor_reference);
            }
            zone.inside=inside;
        }
        // GrandHallDoors (Mover1): FinishedOpening sends CrowdSound.
        for(const auto& door:s.doors)if(door.tag=="grandhalldoors"){
            const bool open=door.opening&&door.phase>=1;
            if(open&&!s.hall_doors_open)(void)s.audio_graph.Dispatch("crowdsound");
            s.hall_doors_open=open;
        }
    }
    (void)s.audio_graph.Advance(step);
    for(const auto& effect:s.audio_graph.DrainEffects())(void)WorldAudioEffect(effect);
    if(s.restoring)w.requests.clear();
    FlushWorldAudio(w,s.doors,s.last_player,step,s.audio,s.audio_graph);
}

// baseWand.CastSpell -> <spell>.PlayIncantateSound(bInSneak): one random line, whispered in the sneak
// levels. All five go through the incantation channel, which counts as speech: voice casting stays
// closed until Harry's own word has ended. Without the owned clip Flipendo keeps the old voice and the rest only whoosh.
void QuestScene::SpeakSpellCast(GestureSpell spell,std::uint64_t serial){
    auto& s=*state_;
    const std::uint64_t random=ambient::ParticleHash(static_cast<std::uint32_t>(serial)*2654435761U^0x5bd1e995U);
    const auto name=s.sneak.loaded?sneak_tower::WhisperedIncantation(spell,random):
        spell==GestureSpell::Lumos?lumos::Incantation(false,static_cast<std::uint32_t>(random)):SpellIncantation(spell,random);
    const auto spoken=name.empty()?std::nullopt:GameplayDialogueIndex(s.frontend.assets,std::string(name));
    const bool played=spoken&&s.audio.PlaySpellCastWithIncantation(*spoken);
    if(!played)s.audio.PlaySpellCast(spell==GestureSpell::Flipendo&&!name.empty());
    HPVR_LOGI("[hpvr.quest.spell.voice] spell=%d line=%s status=%s",static_cast<int>(spell),std::string(name).c_str(),played?"SPOKEN":"WHOOSH");
}

// Hog2.BossTrollChase: PlayAnim / LoopAnim rates (GetRunningAnimRate) on the drawn clip, and the
// PlayFootStep notifies of HPModels skmountaintroll run / walk (0.3 and 0.789 of the cycle).
void QuestScene::AdvanceTrollChaseAnimation(float step){
    auto& s=*state_;const auto& t=s.troll;if(!t.chase||s.restoring)return;
    const auto& chase=t.chapter.chase_troll();
    if(chase.state==troll::ChaseState::idle||chase.state==troll::ChaseState::destroyed||!std::isfinite(chase.anim_rate))return;
    const auto a=std::ranges::find(s.character_draws,t.chase_actor,&CharacterDraw::actor_reference);
    if(a==s.character_draws.end())return;
    const float rate=std::clamp(chase.anim_rate,0.05F,4.0F);
    a->animation_time=std::max(0.0F,a->animation_time+step*(rate-1)); // the scene clock adds 1x
    const auto clip=a->clips.find(a->active_clip);
    if(clip==a->clips.end()||!(clip->second.duration>0)||(a->active_clip!="run"&&a->active_clip!="walk"))return;
    const float now=a->animation_time/clip->second.duration,before=now-step*rate/clip->second.duration;
    for(const float notify:{0.3F,0.789F})if(std::floor(now-notify)>std::floor(before-notify)){
        const auto random=ambient::ParticleHash(static_cast<std::uint32_t>(a->animation_time*4096));
        const auto at=AddVector(a->base_origin,a->cutscene_offset);
        (void)PlayNamedSound((random&1U)!=0?"TRO_foot2":"TRO_foot1",.7F+.3F*float(random>>8&255U)/255.F,&at,
            100000*kMetersPerUnrealUnit,.7F+.5F*float(random>>16&255U)/255.F);
    }
}
