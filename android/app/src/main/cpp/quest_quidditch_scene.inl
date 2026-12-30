// Quidditch match glue for QuestScene (Lev2_Quid1, map 13), behind HPVR_ENABLE_QUIDDITCH_RUNTIME
// (see android/app/src/main/cpp/CMakeLists.txt). The portable logic this file drives is
// host-tested (src/quest/tests/quest_quid_*_tests.cpp).
//
// Part 1 of 2: types and loading, included inside the anonymous namespace of
// quest_scene.cpp next to quest_broom_scene.inl (before QuestScene::State,
// which has a `QuidditchRuntime quidditch;` member under the same guard).
// Part 2 (QuestScene members) is quest_quidditch_runtime.inl.
#if HPVR_ENABLE_QUIDDITCH_RUNTIME

struct QuidditchRuntime {
    // Heap-held: Match keeps pointers into the metadata (paths, blockers).
    std::unique_ptr<quidditch::QuidMetadata> metadata;
    std::unique_ptr<quidditch::Match> match;
    quidditch::SceneFrame frame;
    quidditch::BridgeState bridge;
    bool active=false;
    bool intro_started=false; // CutScene0 started for this load/restart
    float climb_stick=0;bool hint_shown=false; // right stick up and down; the steering prompt of this level
    std::array<float,3> head_forward{0,0,-1}; // where the head looks, level (UpdateFrontEnd); not the stick turn
    // Latest controller state (scene meters), written by UpdateQuidditchHands.
    std::array<float,3> aim{0,0,-1},palm{};
    bool palm_valid=false,grip=false,grip_previous=false;
    bool boost=false,brake=false;
    float vignette=0;
    std::vector<quidditch::ActorPose> poses;
    // Scene BSP contact from the last free-flight step (Unreal axes),
    // fed to the next MatchInput (BroomHarry.HitWall damage and bump).
    bool bsp_contact=false;
    bool card_hold=false;  // the head clearance held the broom at a card (MatchInput::wall_hold)
    quidditch::Vec3 bsp_normal{};
    // Cooked line duration (<=0: missing line, not said).
    quidditch::Commentator::DurationLookup duration;
    // Lev3_Quid2 story chapter (map 21 only; null on map 13).
    std::unique_ptr<quidditch::quid2::Chapter> chapter;
    std::unique_ptr<quidditch::quid2::Story> story;
    float fade_alpha=0; // scripted-flight comfort fade
    std::vector<quidditch::quid2::MoverRider> riders; // AttachTag cutscene marks (camera movers)
    std::vector<CollisionTriangle> foliage;  // NotSolid hedge cards (quest_quidditch_head_clearance.inl)
    bool foliage_held=false;                 // the last free-flight step was cut at a card
};

#ifndef HPVR_QUEST_CPU_ONLY // QuestAudio is Android-only; the host cook/verify uses LoadQuidditchMatch
// Holds references instead of QuestScene::State (private to QuestScene).
class QuidditchSceneServices final:public quidditch::QuidSceneServices{
public:
    QuidditchSceneServices(QuestAudio& audio,QuestFrontEnd& front,MapEventGraph& graph,std::vector<CharacterDraw>& actors,haptics::Pulse& haptic)
        :audio_(audio),front_(front),graph_(graph),actors_(actors),haptic_(haptic){}
    void PlaySound(std::string_view name,const std::optional<quidditch::Vec3>& at)override{
        if(name=="bludger_loop")return;  // loops on the bludger while it pursues (FlushFlightAudio)
        const auto sound=GameplayDialogueIndex(front_.assets,std::string(name));if(!sound)return;
        // Snitch/Bludger PlaySound (hoop chimes, bludger hits/pursuit) at the pawn,
        // with the retail Radius of that sound; referee/Harry sounds stay head-relative.
        if(at)(void)audio_.PlayWorldEffectAt(*sound,.8F,{(*at)[0],(*at)[1],(*at)[2]},
            quidditch::QuidPlaySoundRadiusUu(name)*kMetersPerUnrealUnit,effect_mix::Priority::gameplay);
        else (void)audio_.PlayWorldEffect(*sound,.8F);
    }
    void PlayCommentary(std::string_view dialogue)override{
        if(const auto line=GameplayDialogueIndex(front_.assets,std::string(dialogue)))(void)audio_.PlayDialogue(*line);
    }
    void DispatchMapEvent(std::string_view tag)override{(void)graph_.Dispatch(AsciiFold(tag));}
    void SetProgress(int percent,bool visible)override{
        HPVR_LOGI("[hpvr.quest.quidditch.hud] progress=%d visible=%d",percent,visible?1:0);
    }
    void SetHealth(int life)override{front_.progress.health=static_cast<unsigned>(std::max(0,life*2));}
    void ShowCatchPrompt(bool visible,int tries)override{
        HPVR_LOGI("[hpvr.quest.quidditch.catch] prompt=%d tries=%d",visible?1:0,tries);
    }
    void Haptic(int level)override{const auto p=haptics::MatchPulse(level);haptics::Queue(haptic_,p.amplitude,p.seconds);}
    void SetActorAnimation(std::int32_t reference,std::string_view animation)override{
        for(auto& actor:actors_)if(actor.actor_reference==reference){
            const auto clip=AsciiFold(animation);
            if(actor.clips.contains(clip)){actor.active_clip=clip;actor.animation_time=0;actor.animation_loop=true;}
        }
    }
    void SnitchCaught()override{HPVR_LOGI("[hpvr.quest.quidditch] status=SNITCH_CAUGHT");}
    void UnlockQuidditchLeague()override{
        // Retail stores FEQuidMatchPage.unlocked=2. The port has no Quidditch league menu, so only the
        // log records it.
        HPVR_LOGI("[hpvr.quest.quidditch] status=LEAGUE_UNLOCKED");
    }
    void RestartMap()override{restart_requested=true;}
    void FinishLeagueGame(int,int)override{}
    bool restart_requested=false;
private:
    QuestAudio& audio_;
    QuestFrontEnd& front_;
    MapEventGraph& graph_;
    std::vector<CharacterDraw>& actors_;
    haptics::Pulse& haptic_;
};
#endif // HPVR_QUEST_CPU_ONLY

bool LoadQuidditchMatch(const std::filesystem::path& root,const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,QuidditchRuntime& output,unsigned map_id,
    quidditch::Commentator::DurationLookup duration={}){  // map_id and duration
    QuidditchRuntime next;
    // The scene passes the cooked dialogue duration; the host
    // cook/verify has no audio and uses a 2 s placeholder.
    next.duration=duration?std::move(duration):quidditch::Commentator::DurationLookup([](std::string_view){return 2.0F;});
    // The Lev3_Quid2 chapter must match the authored chain.
    if(map_id==quidditch::quid2::kQuidditchTwoMapId){
        next.chapter=std::make_unique<quidditch::quid2::Chapter>(quidditch::quid2::BuildChapter(census));
        if(!next.chapter->valid){HPVR_LOGE("[hpvr.quest.quidditch] chapter=REJECTED reason=%s",next.chapter->error.c_str());return false;}
        next.story=std::make_unique<quidditch::quid2::Story>(next.chapter.get());
    }
    if(quidditch::quid2::HasRetailPresentation(map_id))next.riders=quidditch::quid2::CollectMoverRiders(census);
    next.metadata=std::make_unique<quidditch::QuidMetadata>(quidditch::LoadQuidMetadata(root,census,true));
    if(!next.metadata->valid){HPVR_LOGE("[hpvr.quest.quidditch] metadata=REJECTED reason=%s",next.metadata->error.c_str());return false;}
    next.frame.start_m={start.position_m[0],start.position_m[1],start.position_m[2]};
    next.frame.start_yaw=yaw;
    next.frame.meters_per_uu=kMetersPerUnrealUnit;
    next.match=std::make_unique<quidditch::Match>(*next.metadata,next.duration);
    output=std::move(next);
    HPVR_LOGI("[hpvr.quest.quidditch] metadata=OK paths=%zu players=%zu bludgers=%zu comments=%s",
        output.metadata->paths.size(),output.metadata->players.size(),output.metadata->bludgers.size(),
        output.metadata->comments.decoded_from_class?"decoded":"fallback");
    return true;
}

#endif // HPVR_ENABLE_QUIDDITCH_RUNTIME
