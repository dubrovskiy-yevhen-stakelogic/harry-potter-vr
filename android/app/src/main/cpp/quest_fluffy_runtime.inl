// QuestScene side of the Lev5_fluffy fight (quest_fluffy_scene.inl):
// flute input, Fluffy's body clip, bites, BlockPlayer removal and the win
// dispatch into the map graph. Returns false when a bite killed Harry (the
// death transition has started).
bool QuestScene::AdvanceChallengeFluffy(float step,const std::array<float,3>& body,bool released){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;
    if(!s.fluffy.configured)return true;
    const bool cutscene=IsCutscenePlaying();
    const bool held=s.fluffy_input.tracked&&s.fluffy_input.held;
    const auto mouth=AddVector(s.last_player,{0,-flute::kEyesToMouth,0});
    const bool near_mouth=s.fluffy_input.tracked&&
        flute::NearMouth(s.fluffy.level.flute_config,s.fluffy_input.near_end,s.fluffy_input.far_end,mouth,s.fluffy.level.flute.playing);
    const auto result=AdvanceFluffyScene(s.fluffy,s.character_draws,c.graph,step,body,held,near_mouth,cutscene,released);
    const auto& f=result.frame;
    // Retail plays these on the head/body actor in Fluffy's room: attenuate by
    // distance (as the grounds cues do) so the load cutscene stays quiet.
    // Fluffy.PlayFlute: playerHarry.StopSound(SLOT_Talk) on every start/stop, and the
    // FluffyFlute / flute_song_miss tunes play on Harry's SLOT_Talk (a release cuts the tune).
    PoseFluffyHeads(s.fluffy_poser,f.boss,!cutscene,step);  // head AnimChannels
    if(f.play.lulled)s.fluffy_lulled=true;                  // FluteSleepFX until the flute stops, else FluteNoteFX
    else if(!s.fluffy.level.flute.playing)s.fluffy_lulled=false;
    const effect_mix::EffectSource harry_talk{s.fluffy.level.level.harry_actor,effect_mix::Slot::talk};
    if(f.stop_flute_sound)(void)s.audio.StopWorldEffect(harry_talk);
    for(std::size_t i=0;i<f.sounds.size()&&i<f.sound_sources.size();++i){
        const auto gain=FluffyCueGain(FluffyLocalFromUnreal(f.sound_sources[i],s.fluffy.start,s.fluffy.yaw),s.last_player);
        if(gain<=0)continue;
        const bool tune=f.sounds[i]==flute::kHitSound||f.sounds[i]==flute::kMissSound;
        if(const auto sound=GameplayDialogueIndex(s.frontend.assets,std::string(f.sounds[i])))
            (void)(tune?s.audio.PlayWorldEffectFrom(*sound,gain,harry_talk):s.audio.PlayWorldEffect(*sound,gain));
    }
    // ShakeView(1.5,150,100): felt in the hands, the view itself is never shaken.
    if(f.haptic){haptics::Queue(s.haptic,1,haptics::kShakeViewSeconds);HPVR_LOGI("[hpvr.quest.fluffy.haptic] seconds=1.5 amplitude=1");}
    s.fluffy_control.locomotion_locked=f.locomotion_locked;s.fluffy_control.jump_allowed=f.jump_allowed;
    s.fluffy_control.wand_hidden=f.wand_hidden;s.fluffy_control.hud_visible=f.hud_visible;s.fluffy_control.hud=f.hud;
    if(f.flute!=flute::Change::None)
        HPVR_LOGI("[hpvr.quest.fluffy.flute] change=%u near_mouth=%d held=%d",static_cast<unsigned>(f.flute),near_mouth?1:0,held?1:0);
    if(f.flute==flute::Change::Equipped)(void)ShowPrompt(subtitles::kFluteKey,12);
    if(f.blockers_removed||f.collision_off)c.collision_dirty=true;
    if(!f.dispatch.empty()||f.blockers_removed||f.flute==flute::Change::Equipped)c.checkpoint_pending=true;
    for(const auto& tag:f.dispatch)HPVR_LOGI("[hpvr.quest.fluffy] dispatch=%s",tag.c_str());
    if(f.damage>0&&!cutscene){
        const auto damage=static_cast<unsigned>(std::ceil(f.damage));
        p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));s.health_flash_time=1;c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.fluffy] bite=%u health=%u",damage,p.health);
        if(!p.health){BeginChallengeDeath("FLUFFY_BITE");return false;}
    }
    return true;
}
