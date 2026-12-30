#include "quest_pickup_landing.inl"  // pickup touch rules
void QuestScene::Swap(QuestScene& other) noexcept {state_.swap(other.state_);}
bool QuestScene::ConsumeMapTransition(unsigned* map,ProgressSave* progress,unsigned* slot){
    auto& s=*state_;if(!s.travel_pending||!map||!progress||!slot)return false;
    s.travel_pending=false;*map=s.travel_progress.map_id;*progress=s.travel_progress;*slot=s.travel_slot;return true;
}
void QuestScene::AbortMapTransition(const char* message){
    auto& s=*state_;s.travel_pending=false;s.travel_blocked=true;
    s.frontend.progress=s.travel_origin;
    s.frontend.ShowError(message?message:"MAP LOAD FAILED");s.front_anchor_valid=false;
    s.cutscene_fade.Clear();  // still on this map: no exit black
    s.audio.StopDialogue();s.audio.SelectMusic(0);
    HPVR_LOGE("[hpvr.quest.travel] status=FAILED old_map=%u reason=%s saves=UNCHANGED",s.map_id,s.frontend.message.c_str());
}
// The single travel primitive (HPConsole.ChangeLevel with bTravelItems=true).
// Callers settle their own map state first; this carries the travel inventory.
void QuestScene::QueueLevelTravel(const QuestMapDescriptor& target){
    auto& s=*state_;const auto* from=FindQuestMap(s.map_id);
    if(!from||s.travel_pending||s.travel_blocked)return;
    s.travel_origin=s.frontend.progress;
    s.travel_progress=campaign::TravelProgress(s.frontend.progress,target,
        campaign::TravelBankedBeans(*from,s.frontend.progress,s.beans),kPlayerEyeHeightMeters);
    s.travel_slot=s.frontend.slot;s.travel_pending=true;
    HPVR_LOGI("[hpvr.quest.travel] status=REQUESTED from_map=%u to_map=%u to=%s carried_stars=%u",
        s.map_id,target.id,QuestLevelStem(target.package_path).c_str(),s.travel_progress.carried_stars);
}
// Every map exit: an authored ChangeLevel/TriggerChangeLevel stem, or the
// table's retail exit when the stem is empty. Shared exits end the release when
// the next map is declared but not shipped in this release.
void QuestScene::RequestLevelTravel(std::string_view stem){
    auto& s=*state_;auto& c=s.challenge;
    if(s.travel_pending||s.travel_blocked)return;
    const auto* from=FindQuestMap(s.map_id);if(!from)return;
    // A developer preview map (debug.hpvr.developer_maps) is entered like a shipped one.
    // Same rule as the host tests: campaign::ReachableTravelTarget.
    const auto* target=campaign::ReachableTravelTarget(*from,stem);
    const auto next_name=QuestLevelStem(stem.empty()?from->next_stem:stem);
    const bool travels=target!=nullptr;
    // RELEASE_END and NO_TARGET keep the player here: drop a cutscene fade. every row
    if(!travels)s.cutscene_fade.Clear();
    if(UsesSharedLevelExit(s.map_id)){
        if(c.exit_shown)return;
        c.exit_shown=true;
        if(!travels){
            // The next retail map is not in this release: finish here.
            s.frontend.progress.completed_maps|=1U<<s.map_id;SaveCheckpoint(true);
            s.frontend.ShowNotice(true);s.front_anchor_valid=false;
            HPVR_LOGI("[hpvr.quest.travel] status=RELEASE_END from_map=%u next=%s shipped=0",s.map_id,next_name.c_str());
            return;
        }
        SaveCheckpoint(true);
    }else if(!travels){
        HPVR_LOGE("[hpvr.quest.travel] status=NO_TARGET from_map=%u next=%s",s.map_id,next_name.c_str());return;
    }
    // The report-card summary first (retail TriggerReportCard
    // shows nothing); FrontAction::ContinueTravel then queues this travel.
    if(s.frontend.screen==FrontScreen::LevelSummary)return;
    if(levels::kShowLevelSummaryBetweenLevels&&s.frontend.screen==FrontScreen::Game){
        s.frontend.ShowLevelSummary(target->id);s.front_anchor_valid=false;
        HPVR_LOGI("[hpvr.quest.travel] status=SUMMARY from_map=%u to_map=%u",s.map_id,target->id);
        return;
    }
    QueueLevelTravel(*target);
}
// Goes to the next level whatever state this one is in, and counts it as finished perfectly.
// Nothing is saved here: the arrival saves.
void QuestScene::SkipLevel(){
    auto& s=*state_;const auto* target=FindQuestMap(levels::NextReachableMap(s.map_id));
    if(!target||target->id==0||s.travel_pending)return;
    auto& p=s.frontend.progress;const auto left=p;
    if(HasFinaleRuntime(s.map_id)&&s.finale.boss_ref&&!ChallengeActivated(p,s.finale.boss_ref))
        finale::AddFinaleHousePoints(p.house_points,60); // Quirrell's defeat
    levels::CompletePerfectly(p,s.beans,s.challenge.graph);
    s.travel_blocked=false;QueueLevelTravel(*target);
    p=left;s.travel_origin=left; // a failed load comes back to the level as it was
    if(!s.travel_pending)return;
    (void)levels::LearnSkippedLessons(s.travel_progress,target->id);
    s.travel_progress.health=100;s.audio.StopDialogue();
    HPVR_LOGI("[hpvr.quest.travel] status=SKIPPED from_map=%u to_map=%u beans=%u..%u spent=%u..%u cards=%u..%u stars=%u gryffindor=%u..%u",s.map_id,target->id,
        left.banked_beans,s.travel_progress.banked_beans,left.spent_beans,s.travel_progress.spent_beans,campaign::CardCount(left.earned_cards),
        campaign::CardCount(s.travel_progress.earned_cards),s.travel_progress.carried_stars,left.house_points[campaign::kGryffindor],s.travel_progress.house_points[campaign::kGryffindor]);
}
void QuestScene::RebuildChallengeCollision(){
    auto& s=*state_;if(s.map_id==0)return;
    const bool posed_once=HPVR_PERF_SWITCH("cpu1",1)!=0;
    if(posed_once)s.collision_triangles.resize(RebuildMoverTail(s.doors,s.challenge.mover_triangles,s.challenge.collision_base,s.mover_collision,s.collision_triangles));
    else {
    s.mover_collision.Forget();
    s.collision_triangles.resize(s.challenge.collision_base);
    for(std::size_t i=0;i<std::min(s.doors.size(),s.challenge.mover_triangles.size());++i){
        auto& door=s.doors[i];
        door.collision_first=s.collision_triangles.size();
        door.collision_count=0;
        if(door.grid&&door.grid_physics.retired)continue;
        if(door.passable||door.encroach_ghost)continue;  // ME_IgnoreWhenEncroach through Harry
        auto transform=movers::BuildTransform(door.placement,door.motion.pose);
        transform.translation=AddVector(transform.translation,door.grid_offset);
        for(auto t:s.challenge.mover_triangles[i]){
            for(auto& p:t.vertices)p=movers::TransformPoint(transform,p);
            // The broad-phase bounds belong to the transformed triangle, not
            // its closed-door location. Rebuild the normal for pitch/roll too.
            if(!NormalizeVector(CrossVector(SubtractVector(t.vertices[1],t.vertices[0]),
                SubtractVector(t.vertices[2],t.vertices[0])),&t.normal))continue;
            t.minimum=t.maximum=t.vertices[0];
            for(unsigned j=1;j<3;++j)for(unsigned axis=0;axis<3;++axis){
                t.minimum[axis]=std::min(t.minimum[axis],t.vertices[j][axis]);
                t.maximum[axis]=std::max(t.maximum[axis],t.vertices[j][axis]);
            }
            s.collision_triangles.push_back(t);
        }
        door.collision_count=s.collision_triangles.size()-door.collision_first;
    }
    }
    if(HasCharmsScene(s.map_id))AppendCharmsCollision(s.charms,s.collision_triangles);
    s.fire1.floor_cache.clear();  // seed floor probes follow the rebuilt collision
    if(HasFluffyBoss(s.map_id))(void)AppendFluffyBlockers(s.fluffy,s.collision_triangles);
    if(HasChessBoard(s.map_id))AppendChessBlockers(s.chess,s.collision_triangles);  // BlockAll walls
    if(HasFinaleRuntime(s.map_id)){AppendFinaleBlockers(s.finale,s.collision_triangles);s.finale.blocker_signature=FinaleBlockerSignature(s.finale);}  // columns, gargoyles
    if(HPVR_PERF_SWITCH("grid",1))IndexSceneCollision(s,posed_once);else s.collision_grid.DropTail();
    s.challenge.collision_dirty=false;
}
template<class SceneState>
std::string InitialChallengeWorldSnapshot(const SceneState& state){
    std::ostringstream physical;physical<<"CHALLENGE_WORLD "<<ChallengeWorldVersion(state.map_id)<<' '<<std::setprecision(9)<<state.doors.size()<<' ';
    for(const auto& d:state.doors){
        physical<<d.actor_reference<<' '<<d.phase<<' '<<d.opening<<' '<<d.completion_sent<<' '<<SavedMoverHold(d)<<' '<<d.loop_started<<' ';
        for(float v:d.grid_offset)physical<<v<<' ';for(float v:d.grid_target)physical<<v<<' ';
        physical<<std::quoted(movers::SaveMotion(d.motion))<<' ';
    }
    physical<<state.character_draws.size()<<' ';
    for(const auto& actor:state.character_draws){
        physical<<actor.actor_reference<<' '<<actor.enabled<<' '<<actor.yaw<<' ';
        for(float v:actor.cutscene_offset)physical<<v<<' ';
    }
    physical<<state.challenge.barrel_stage<<' '<<state.challenge.barrel_time<<' '<<state.challenge.gnome_hits.size()<<' ';
    for(const auto& [ref,hits]:state.challenge.gnome_hits)physical<<ref<<' '<<hits<<' ';
    physical<<state.challenge.active_scene<<' '<<state.challenge.complete<<' '<<state.challenge.pending_scenes.size();
    for(auto ref:state.challenge.pending_scenes)physical<<' '<<ref;
    physical<<' '<<state.challenge.gnome_active.size();for(auto ref:state.challenge.gnome_active)physical<<' '<<ref;
    if(state.map_id==kHogwartsReturnMapId)physical<<' '<<std::quoted(SaveReturnBattle(state.hogwarts_return));
    if(state.map_id==kHogwartsReturnMapId)physical<<' '<<std::quoted(SaveReturnDuel(state.return_duel));
    if(HasGroundsRuntime(state.map_id))physical<<' '<<std::quoted(SaveGrounds(state.grounds));
    if(state.fire2.loaded)physical<<' '<<std::quoted(SaveGrounds(state.grounds))<<' '<<std::quoted(SaveFire2(state.fire2));
    if(HasFire1Runtime(state.map_id))physical<<' '<<std::quoted(state.initial_fire1.level.Save());
    if(IsPreDungeonQuestMap(state.map_id))physical<<' '<<std::quoted(SavePreDungeon(state.predungeon));
    if(HasDungeonRuntime(state.map_id))physical<<' '<<std::quoted(state.dungeon.runtime.Serialize());
    if(state.dungeonb.loaded())physical<<' '<<std::quoted(state.initial_dungeonb.Serialize());
    if(IsSneakQuestMap(state.map_id))physical<<' '<<std::quoted(SaveSneakRuntime(state.sneak));
    if(HasFluffyBoss(state.map_id))physical<<' '<<std::quoted(fluffy_level::Serialize(state.fluffy.level));
    if(HasSnareRoom(state.map_id))physical<<' '<<std::quoted(state.initial_snare.room.Serialize());
    if(state.lumos_peeves_loaded){auto dormant=state.lumos_peeves;dormant.battle={};dormant.apples={};  // arena Peeves before Trigger2
        physical<<' '<<std::quoted(SaveReturnBattle(dormant));}
    if(state.lumos_patrol.loaded){auto walkers=state.lumos_patrol;ResetPreDungeon(walkers);physical<<' '<<std::quoted(SavePreDungeon(walkers));}
    if(HasTrollChase(state.map_id))physical<<' '<<std::quoted(SaveTrollCheckpoint(troll::ChapterPhase::intro,nullptr));  // fresh chapter
    if(HasGroundsSnails(state.map_id))physical<<' '<<std::quoted(SaveGrounds(state.initial_grounds)); // last field
    return physical.str();
}
void QuestScene::RestoreTransferredProgress(const ProgressSave& progress,unsigned slot){
    state_->house_point_hud.Reset(progress.house_points[campaign::kGryffindor]);
    auto& s=*state_;
    const auto near_level=UseCollisionGrid(s);
    if(progress.map_id!=s.map_id||(slot>=3&&!(slot==kPracticeSlot&&s.map_id==kBroomstickTrainingMapId)))return;
    // Death and checkpoint restore: drop the pooled one-shots (a door creak, a
    // creature line) queued or playing before the restore, as SkipOpening and the broom
    // restore already do. Clear() keeps requests submitted after it, so the restore's own
    // cues (arrival autosave chime, restored-map music) still play.
    s.audio.ClearEffects();
    s.frontend.progress=progress;s.frontend.slot=slot;
    s.frontend.paused=FrontScreen::Game;s.frontend.BeginGame();
    s.cutscene_fade.OpenLevel();s.cutscene_view={};s.scene_tail={};  // PreBeginPlay ClientFadeIn(black, 1.0), every (re)load
    if(s.map_id==0){RestoreCurrentProgress();return;}
    if(s.map_id==2){RestoreBroomProgress();return;}
    if(IsRemChaseMap(s.map_id)){RestoreRemChaseProgress();return;}  // Continue replays the Intro
    if(IsFlyKeysMap(s.map_id)){  // Continue replays the Intro; a fresh arrival autosaves (row flag)
        s.arrival_save_pending=AutosavesOnArrival(s.map_id)&&progress.world_state.empty()&&progress.graph_state.empty();
        RestoreFlyKeysProgress();return;}
    if(HasCharmsScene(s.map_id)&&!RestoreCharmsState(s.charms,progress.charms_state)){
        s.frontend.ShowError("INVALID CHARMS CHECKPOINT");return;
    }
    auto& p=s.frontend.progress;
    if(EndingReplayUsesInitialBanks(s.map_id,p,true))PrepareEndingReplay(p);
    if(!s.challenge_initial_checkpoint_valid){
        auto initial=p;initial.health=100;initial.quest_stage=0;initial.challenge_stars=0;
        initial.collected_beans.clear();initial.activated_events.clear();initial.charms_state.clear();
        initial.graph_state=s.challenge.graph.Serialize();initial.world_state=InitialChallengeWorldSnapshot(s);
        float floor=0;(void)FindPropGroundBelow(s.collision_triangles,{0,0,0},&floor);
        initial.player={0,floor+kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters,0};initial.yaw=0;
        s.challenge_initial_checkpoint=initial;s.challenge_initial_checkpoint_valid=true;
    }
    // Rebuild the fallback for this slot from immutable fresh-map state. A
    // legacy Continue in another slot must not inherit the previous slot's book.
    auto initial=p;initial.health=100;initial.quest_stage=0;initial.challenge_stars=0;
    initial.collected_beans.clear();initial.activated_events.clear();initial.charms_state.clear();
    initial.graph_state=s.challenge_initial_checkpoint.graph_state;
    initial.world_state=s.challenge_initial_checkpoint.world_state;
    initial.player=s.challenge_initial_checkpoint.player;initial.yaw=0;
    s.challenge_start_checkpoint=std::move(initial);s.challenge_start_checkpoint_valid=true;
    // numStars carried in from earlier maps feeds this map's StarsTriggers.
    s.challenge.graph.SetCarriedStars(p.carried_stars);
    s.arrival_save_pending=AutosavesOnArrival(s.map_id)&&p.world_state.empty()&&p.graph_state.empty();
    // An ending row's slot only holds the arrival autosave (empty banks): an in-place
    // replay parses the fresh-map snapshot, so consumed cutscenes, once-only movers and the casts reset.
    const bool ending_replay=EndingReplayUsesInitialBanks(s.map_id,p,s.challenge_initial_checkpoint_valid);
    const auto& graph_bank=ending_replay?s.challenge_initial_checkpoint.graph_state:p.graph_state;
    const auto& world_bank=ending_replay?s.challenge_initial_checkpoint.world_state:p.world_state;
    auto graph=s.challenge.graph;
    if(!graph_bank.empty()&&!graph.Restore(graph_bank)){
        s.frontend.ShowError("SAVE EVENT DATA DOES NOT MATCH THIS MAP");return;
    }
    std::int32_t resume_scene=0;std::string loose_objects;resting_rewards::Resting resting;
    if(!world_bank.empty()){
        // Parse into copies so an invalid bank never partially mutates the world.
        auto doors=s.doors;auto actors=s.character_draws;std::map<std::int32_t,unsigned> hits;
        auto return_runtime=s.hogwarts_return;
        auto return_duel=s.return_duel;
        auto grounds=s.initial_grounds;
        auto fire2_creatures=s.initial_fire2;
        auto fire1=s.initial_fire1;
        auto predungeon=s.predungeon;
        auto dungeon_runtime=s.dungeon.initial;
        auto dungeon=s.initial_dungeonb;
        auto sneak_runtime=s.initial_sneak;
        auto fluffy=s.initial_fluffy;
        auto snare_room=s.initial_snare.room;
        auto lumos_peeves=s.lumos_peeves;auto lumos_patrol=s.lumos_patrol;
        TrollCheckpoint troll_bank;  // v3 banks of row 20 carry none
        std::vector<std::int32_t> pending;std::set<std::int32_t> active_gnomes;
        std::istringstream in(world_bank);std::string magic;unsigned version=0,count=0,barrel=0;float barrel_time=0;bool complete=false;
        bool valid=bool(in>>magic>>version>>count)&&magic=="CHALLENGE_WORLD"&&
            AcceptsChallengeWorldVersion(s.map_id,version)&&count==doors.size();  // row 20 also reads its v3 banks
        const auto finite=[](float v){return std::isfinite(v)&&std::abs(v)<2000;};
        for(auto& d:doors){std::int32_t ref=0;in>>ref>>d.phase>>d.opening>>d.completion_sent>>d.hold;
            RestoreMoverHold(d);
            if(version>=2)in>>d.loop_started;
            for(auto& v:d.grid_offset)in>>v;for(auto& v:d.grid_target)in>>v;
            if(version>=2){std::string motion;in>>std::quoted(motion);valid=valid&&movers::RestoreMotion(d.motion,motion);
                SettleIdleLoopMover(d);}
            else{
                if(!std::isfinite(d.phase)||d.phase<0||d.phase>1){valid=false;continue;}
                d.loop_started=d.looping&&(d.opening||d.phase>0||d.hold>0);
                const float position=d.phase*static_cast<float>(d.motion.count-1);
                const auto key=static_cast<unsigned>(std::clamp(position,0.0F,static_cast<float>(d.motion.count-1)));
                (void)movers::Settle(d.motion,key);
                d.motion.seconds=d.opening?d.open_seconds:d.close_seconds;
                if((d.opening&&d.phase<1)||(!d.opening&&d.phase>0)||d.loop_started){
                    (void)movers::Start(d.motion,d.opening,d.looping&&d.loop_started); // A pounding mover is not a LoopMover.
                    d.motion.phase=std::clamp(position-static_cast<float>(key),0.0F,1.0F);
                    if(!d.opening)d.motion.phase=1-d.motion.phase;
                    d.motion.pose=movers::Interpolate(d.motion.source,d.motion.keys[d.motion.target],d.motion.phase);
                }
            }
            valid=valid&&ref==d.actor_reference&&std::isfinite(d.phase)&&d.phase>=0&&d.phase<=1&&finite(d.hold)&&d.hold>=0&&
                std::ranges::all_of(d.grid_offset,finite)&&std::ranges::all_of(d.grid_target,finite);}
        const bool characters_valid=ReadCheckpointCharacters(in,actors,s.map_id==3||SceneTextureLayerBudget(s.map_id)!=0);
        valid=valid&&characters_valid;
        for(auto& a:actors)RestoreSavedYaw(a,a.yaw,s.challenge.source_yaw);  // older checkpoints
        // Lev2_Inc_A places 11 gnomes; the shipped maps keep their limits.
        const unsigned maximum_gnomes=std::max<unsigned>(s.map_id==3?4U:3U,static_cast<unsigned>(std::ranges::count_if(actors,
            [](const auto& a){return AsciiFold(a.class_name)=="tut1.tut1gnome";})));
        in>>barrel>>barrel_time>>count;valid=valid&&barrel<=4&&finite(barrel_time)&&barrel_time>=0&&count<=maximum_gnomes;
        if(count>maximum_gnomes)valid=false;
        else for(unsigned i=0;i<count;++i){std::int32_t ref=0;unsigned n=0;in>>ref>>n;
            valid=valid&&n<=3&&!hits.contains(ref)&&std::ranges::any_of(actors,[&](const auto& a){return a.actor_reference==ref&&AsciiFold(a.class_name)=="tut1.tut1gnome";});hits[ref]=n;}
        in>>resume_scene>>complete;valid=valid&&bool(in)&&(!resume_scene||s.challenge.scenes.contains(resume_scene));
        if(version>=2){
            in>>count;valid=valid&&count<=s.challenge.scenes.size();
            if(count<=s.challenge.scenes.size())for(unsigned i=0;i<count;++i){std::int32_t ref=0;in>>ref;
                valid=valid&&s.challenge.scenes.contains(ref)&&ref!=resume_scene&&
                    std::ranges::find(pending,ref)==pending.end();pending.push_back(ref);}
            in>>count;valid=valid&&count<=maximum_gnomes;
            if(count<=maximum_gnomes)for(unsigned i=0;i<count;++i){std::int32_t ref=0;in>>ref;
                valid=valid&&active_gnomes.insert(ref).second&&std::ranges::any_of(actors,[&](const auto& a){
                    return a.actor_reference==ref&&a.enabled&&AsciiFold(a.class_name)=="tut1.tut1gnome";});}
        }
        if(version==5&&HasReturnBattle(s.map_id)){
            std::string battle;in>>std::quoted(battle);
            valid=valid&&bool(in)&&RestoreReturnBattle(return_runtime,battle);
            const auto* boss=graph.Find(return_runtime.metadata.peeves_actor);
            valid=valid&&boss&&boss->signaled==return_runtime.battle.motion.completion_sent;
            const auto actor=std::ranges::find_if(actors,[&](const auto& a){return a.actor_reference==return_runtime.metadata.peeves_actor;});
            if(actor==actors.end())valid=false;
            else if(return_runtime.battle.motion.phase!=peeves::Phase::Dormant){
                const auto delta=SubtractVector(AddVector(actor->base_origin,actor->cutscene_offset),return_runtime.battle.position);
                valid=valid&&DotVector(delta,delta)<.000001F&&actor->enabled==(return_runtime.battle.motion.phase!=peeves::Phase::Complete);
            }
            std::string duel;in>>std::quoted(duel);valid=valid&&bool(in)&&RestoreReturnDuel(return_duel,duel);
            if(malfoy::Active(return_duel.motion)||return_duel.motion.phase==malfoy::Phase::Knockdown||return_duel.motion.phase==malfoy::Phase::DefeatPause){
                const auto draco=std::ranges::find_if(actors,[&](const auto& a){return a.actor_reference==return_duel.actor;});
                if(draco==actors.end())valid=false;
                else {const auto d=SubtractVector(AddVector(draco->base_origin,draco->cutscene_offset),return_duel.motion.position);
                    valid=valid&&DotVector(d,d)<.000001F;}
            }
        }
        if(HasGroundsRuntime(s.map_id)){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&RestoreGrounds(grounds,saved);}
        if(s.fire2.loaded){std::string saved,creatures;in>>std::quoted(saved)>>std::quoted(creatures);
            valid=valid&&bool(in)&&RestoreGrounds(grounds,saved)&&RestoreFire2(fire2_creatures,creatures);}
        if(HasFire1Runtime(s.map_id)){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&fire1.level.Restore(saved);}
        if(IsPreDungeonQuestMap(s.map_id)){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&RestorePreDungeon(predungeon,saved);}
        if(HasDungeonRuntime(s.map_id)){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&dungeon_runtime.Restore(saved);}
        if(s.dungeonb.loaded()){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&dungeon.Restore(saved);}
        // Guard and cloak bank; a restore never resumes mid-catch.
        if(IsSneakQuestMap(s.map_id)){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&RestoreSneakRuntime(sneak_runtime,saved);}
        if(HasFluffyBoss(s.map_id)&&version==3){std::string saved;in>>std::quoted(saved);
            valid=valid&&bool(in)&&fluffy.configured&&fluffy_level::Restore(fluffy.level,saved);}
        if(HasSnareRoom(s.map_id)){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&snare_room.Restore(saved);}
        // Arena Peeves: the optional last field (saves from the PEEVES_STUB build have none).
        if(s.lumos_peeves_loaded){lumos_peeves.battle={};lumos_peeves.apples={};
            if(HasOptionalCheckpointField(in)){std::string battle;in>>std::quoted(battle);valid=valid&&bool(in)&&RestoreReturnBattle(lumos_peeves,battle);}}
        if(s.lumos_patrol.loaded){ResetPreDungeon(lumos_patrol);
            if(HasOptionalCheckpointField(in)){std::string walkers;in>>std::quoted(walkers);valid=valid&&bool(in)&&RestorePreDungeon(lumos_patrol,walkers);}}
        if(HasTrollChase(s.map_id)&&version==8){std::string saved;in>>std::quoted(saved);valid=valid&&bool(in)&&RestoreTrollCheckpoint(saved,troll_bank);}
        // The snail GROUNDS field is the bank's last field. A developer
        // save written before it ends here and keeps the authored snails (the
        // CHALLENGE_WORLD version is unchanged, so those saves still load).
        if(HasGroundsSnails(s.map_id)&&valid&&in){
            if(HasOptionalCheckpointField(in)){std::string saved;in>>std::quoted(saved);valid=bool(in)&&RestoreGrounds(grounds,saved);}}
        // Loose beans and passing students, written only when there are any.
        // Then the places of the released rewards; either field may be missing.
        while(valid&&HasOptionalCheckpointField(in)){
            std::string field;in>>std::quoted(field);
            if(in&&resting_rewards::IsRestingField(field)){resting=resting_rewards::ReadResting(field);break;}
            valid=bool(in)&&loose_objects.empty();if(!valid)break;
            loose_objects=std::move(field);
            auto beans=s.loose_beans;auto zones=s.passing_zones;auto children=s.children;
            valid=bool(in)&&RestoreLooseObjects(loose_objects,beans,zones,children);}
        valid=valid&&bool(in);
        in>>std::ws;valid=valid&&in.eof();
        if(!valid){s.frontend.ShowError("INVALID MAP CHECKPOINT");return;}
        if(s.map_id==kHogwartsReturnMapId)OrientReturnStudentDoors(doors);
        s.doors=std::move(doors);s.character_draws=std::move(actors);s.challenge.gnome_hits=std::move(hits);
        if(s.map_id==kHogwartsReturnMapId){s.hogwarts_return=std::move(return_runtime);s.return_duel=std::move(return_duel);}
        if(HasGroundsRuntime(s.map_id))s.grounds=std::move(grounds);
        if(HasStandaloneSnails(s.map_id)){s.grounds=s.initial_grounds;ResetStandaloneSnailPoses(s.grounds,s.character_draws);}  // no bank
        if(s.fire2.loaded){s.grounds=std::move(grounds);s.fire2=std::move(fire2_creatures);}
        if(HasFire1Runtime(s.map_id))s.fire1=std::move(fire1);
        if(HasGroundsSnails(s.map_id))s.grounds=std::move(grounds);
        if(IsPreDungeonQuestMap(s.map_id))s.predungeon=std::move(predungeon);
        if(HasDungeonRuntime(s.map_id))s.dungeon.runtime=std::move(dungeon_runtime);
        if(s.dungeonb.loaded())s.dungeonb=std::move(dungeon);
        if(IsSneakQuestMap(s.map_id)){s.sneak=std::move(sneak_runtime);ReconcileRestoredGuards(s.sneak,s.character_draws,p.player);}
        if(HasFluffyBoss(s.map_id))s.fluffy=std::move(fluffy);
        if(HasSnareRoom(s.map_id)){s.snare=s.initial_snare;s.snare.room=std::move(snare_room);}
        if(s.lumos_peeves_loaded)s.lumos_peeves=std::move(lumos_peeves);
        if(s.lumos_patrol.loaded)s.lumos_patrol=std::move(lumos_patrol);
        if(HasTrollChase(s.map_id))AdoptTrollCheckpoint(s.troll,troll_bank);  // before RestoreTrollChapterAfterCheckpoint
        s.challenge.barrel_stage=barrel;s.challenge.barrel_time=barrel_time;s.challenge.complete=complete;s.challenge.exit_shown=false;
        s.challenge.pending_scenes=std::move(pending);s.challenge.gnome_active=std::move(active_gnomes);
    }
    s.challenge.graph=std::move(graph);s.intro_cutscene.playing=false;s.challenge.active_scene=0;
    RepairPadlockEvents(s.challenge.graph,s.challenge.props,p,[](const auto& q,std::int32_t r){return ChallengeActivated(q,r);});
    world_fx::SyncFromGraph(s.world_fx,s.challenge.graph);  // settled lights/emitters
    // revealed gargoyles/lights/shimmer follow the restored graph.
    RestoreLumosScene(s.lumos,s.initial_lumos,s.challenge.graph,s.challenge.spatial,s.character_draws,s.doors);
    ResetLev3IntroClock(s.lev3_intro);
    if(s.lumos_peeves_loaded){  // fresh map: dormant; otherwise reconcile with the graph and pose
        if(p.world_state.empty()){s.lumos_peeves.battle={};s.lumos_peeves.apples={};}
        ReconcileLumosArenaPeeves(s.lumos_peeves,s.lumos,s.challenge.graph,s.character_draws);
        (void)AdvanceReturnPeeves(s.lumos_peeves,s.character_draws,s.challenge.graph,0,p.player);
    }
    if(s.map_id==kHogwartsReturnMapId&&!p.world_state.empty())
        (void)AdvanceReturnPeeves(s.hogwarts_return,s.character_draws,s.challenge.graph,0,p.player);
    if(s.map_id==1)SetBridgeProfessor(s.character_draws,ChallengeActivated(p,4807)&&resume_scene!=4807);
    RestorePathWalks(s.path_walks,s.character_draws,[&](std::int32_t ref){return ChallengeActivated(p,ref);});
    s.story_flow={};  // a Continue from the pause menu drops an open interlude
    s.challenge.checkpoint_pending=false;
    ResetWorldAudio(s.world_audio,p); // no cue replay for restored poses
    RestoreElevatorGoals(s.elevators,s.doors);RestoreHub4Peeves(s.hub4_peeves,s.character_draws);
    if(HasTrollChapter(s.map_id))RestoreTrollChapterAfterCheckpoint(s.troll,s.map_id,s.challenge.scenes,p);
    if(HasChessBoard(s.map_id))ResetChessRuntime(s.chess,s.character_draws);  // board re-authored after a reload
    s.challenge.authored_checkpoint_pending=p.world_state.empty();s.challenge.checkpoint_gate.Reset();
    // Fresh map: initial dungeon layer; always drop frame-local requests.
    if(HasDungeonRuntime(s.map_id)){
        if(p.world_state.empty())s.dungeon.runtime=s.dungeon.initial;
        s.dungeon.queued.clear();s.dungeon.captured_last.clear();s.dungeon_relocation.reset();
        s.dungeon.runtime.SetTravel(dungeon::TravelFlagsFromItems(p.item_flags));
    }
    if(p.world_state.empty()){
        if(HasGroundsRuntime(s.map_id))s.grounds=s.initial_grounds;
        if(HasStandaloneSnails(s.map_id)){s.grounds=s.initial_grounds;ResetStandaloneSnailPoses(s.grounds,s.character_draws);}
        if(s.fire2.loaded){s.grounds=s.initial_grounds;s.fire2=s.initial_fire2;}
        if(HasFire1Runtime(s.map_id))s.fire1=s.initial_fire1;
        if(HasGroundsSnails(s.map_id))s.grounds=s.initial_grounds;
        if(IsPreDungeonQuestMap(s.map_id))ResetPreDungeon(s.predungeon);
        if(s.lumos_patrol.loaded)ResetPreDungeon(s.lumos_patrol);
        if(s.dungeonb.loaded())s.dungeonb=s.initial_dungeonb;
        if(IsSneakQuestMap(s.map_id))s.sneak=s.initial_sneak;
        if(HasFluffyBoss(s.map_id))s.fluffy=s.initial_fluffy;
        if(HasSnareRoom(s.map_id))s.snare=s.initial_snare;
        if(HasEndingScene(s.map_id)&&s.ending.active)ResetEndingReplay(s.ending);  // Continue after the credits replays from no beans, the level-load fade
        if(s.map_id==kHogwartsReturnMapId){s.hogwarts_return.battle={};s.hogwarts_return.apples={};
            s.return_duel.motion={};s.return_duel.crackers={};s.return_duel.hand_valid=s.return_duel.throw_armed=s.return_duel.trigger_held=false;}
        s.challenge.pending_scenes.clear();s.challenge.complete=false;s.challenge.exit_shown=false;s.challenge.gnome_active.clear();s.challenge.gnome_hits.clear();
    }
    s.challenge.gnome_motion.clear();s.challenge.grid_hit_positions.clear();
    for(auto& door:s.doors){
        door.grid_physics={};
        door.grid_physics.finish_pending=door.grid&&grid_motion::RestoredCompletionPending(
            door.completion_sent,door.grid_offset,door.grid_target);
        door.grid_target[1]=door.grid_offset[1];
    }
    for(auto& actor:s.character_draws)if(AsciiFold(actor.class_name)=="tut1.tut1gnome"){
        const auto ref=actor.actor_reference;auto& motion=s.challenge.gnome_motion[ref];
        const auto* node=s.challenge.graph.Find(ref);
        const bool completed=(node&&node->signaled)||ChallengeActivated(p,ref);
        const auto hit=s.challenge.gnome_hits.find(ref);
        if(completed||(hit!=s.challenge.gnome_hits.end()&&hit->second>0)){
            // C48 hid defeated gnomes. Recover their authored seated model;
            // a newer save mid-fall still owes its one counter notification.
            gnome::RestoreHit(motion,completed);s.challenge.gnome_hits[ref]=1;
            s.challenge.gnome_active.erase(ref);actor.enabled=true;
        }else if(s.challenge.gnome_active.contains(ref))(void)gnome::Activate(motion);
        const auto pose=gnome::Presentation(motion);
        actor.active_clip=pose.clip;actor.animation_time=pose.clip_seconds;
        actor.animation_loop=pose.loop;actor.collision_disabled=!pose.targetable;
    }
    ResetGnomePack(s.gnome_pack,s.character_draws,s.challenge.gnome_active,s.challenge.gnome_hits);s.loose_beans.Clear();
    for(auto& zone:s.challenge.spatial){zone.inside=false;zone.arm_time=1;zone.armed=false;}
    // Rebuild the director and replay remembered defeats.
    if(HasCreatureRuntime(s.map_id)){
        if(!RestoreCreatures(s.creatures,p.activated_events))HPVR_LOGE("[hpvr.quest.creatures] restore=REJECTED (fresh creatures)");
        creature_cast::PlaceCreaturesAfterScenes(s.creatures,s.challenge.scenes,p.activated_events,resume_scene);
        PoseCreatures(s.creatures,s.character_draws,{});
    }
    if(HasFire1Runtime(s.map_id))PlaceFire1Draws(s.fire1,s.character_draws,nullptr);
    s.creatures_pending_damage=0;
    if(CooksActorMeshSwaps(s.map_id)){RestoreMeshSwaps(s.mesh_variants.table,p);SyncMeshVariants(s);}  // fire1 restored its own table above; the turban stays off
    if(HasFinaleRuntime(s.map_id))RestoreFinaleMilestones(s.finale,s.initial_finale,s.challenge.graph,ChallengeActivated(p,s.finale.potion_ref),
        ChallengeActivated(p,s.finale.encounter_ref),ChallengeActivated(p,s.finale.boss_ref));
    if(HasFinaleRuntime(s.map_id)&&!p.world_state.empty()){
        const auto used=[&](std::string_view name){return std::ranges::any_of(s.challenge.scenes,[&](const auto& scene){
            return scene.second.object_name==name&&ChallengeActivated(p,scene.first);});};
        const bool shut=std::ranges::any_of(s.doors,[&](const auto& d){const auto* node=s.challenge.graph.Find(d.actor_reference);
            return node&&node->tag=="potionsroomdoor"&&!d.opening&&d.phase<=0;});
        if(const auto tag=PotionRoomRepair(used,resume_scene!=0||!s.challenge.pending_scenes.empty(),ChallengeActivated(p,s.finale.potion_ref),shut);!tag.empty()){
            HPVR_LOGI("[hpvr.quest.finale] status=POTION_ROOM_REPAIRED trigger=%s",tag.c_str());(void)s.challenge.graph.Dispatch(tag);}
    }
    RestoreIncendioTargets(s);
    RebuildChallengeCollision();
    RestoreRandomFrogs(s.beans,p,s.random_containers,s.frontend.assets.non_bean_pickups);
    for(auto& prop:s.challenge.props){
        const bool activated=ChallengeActivated(p,prop.reference);
        prop.activation_time=activated?prop.animation_duration:-1;
        for(auto& bean:s.beans)if(bean.source_actor==prop.reference){
            if(!activated)bean.ToSpawn();  // opened after the checkpoint, closed again
            else if(!resting_rewards::Settle(bean,resting,s.collision_triangles))PrepareChallengeBeanEmission(bean,prop,s.collision_triangles);
            bean.emission_time=activated?1.0F:0.0F;
        }
    }
    if(HasCastleRewards(s.map_id))RestoreSpawnRepeats(s.beans,p);
    if(HasCastleRewards(s.map_id))for(auto& bean:s.beans)if(bean.source_actor&&
        std::ranges::none_of(s.challenge.props,[&](const auto& prop){return prop.reference==bean.source_actor;})){
        const bool activated=ChallengeActivated(p,bean.source_actor);
        if(!activated)bean.ToSpawn();
        else if(!resting_rewards::Settle(bean,resting,s.collision_triangles)&&!ThrowRetailSpawnerPickup(s,bean))
            PrepareChallengeBeanEmission(bean,BeanSpawnerSource(bean,s.challenge.props),s.collision_triangles,&p.player);
        bean.emission_time=activated?1.0F:0.0F;
    }
    if(!resting.empty())HPVR_LOGI("[hpvr.quest.challenge] status=REWARDS_KEPT count=%zu",resting.size());
    s.last_player=p.player;s.last_yaw=p.yaw;
    if(p.world_state.empty()){
        float floor=0;if(FindPropGroundBelow(s.collision_triangles,{0,0,0},&floor))s.last_player={0,floor+kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters,0};
        // HF3: start at the placed harry0, not the stale PlayerStart1.
        // and Lev3_Intro at harry0; Lev3_PreTroll at Harry1; and every
        // other row whose placed Harry is the possessed pawn: placed_spawn is only set by the rows that own the rule.
        if(s.placed_spawn.valid){
            s.last_player=AddVector(s.placed_spawn.feet,{0,kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters,0});s.last_yaw=s.placed_spawn.yaw;}
    }
    for(std::size_t i=0;i<s.character_draws.size();++i)(void)s.spell_targets.SetSceneOffset(i,s.character_draws[i].cutscene_offset);
    s.placement=p;s.placement.player=s.last_player;s.placement.yaw=s.last_yaw;s.restore_pending=true; // yaw (== p.yaw off row 10)
    s.death_time=-1;s.death_duration=0;s.death_checkpoint_valid=false;
    const bool current_bank=IsCurrentChallengeBank(s.map_id,p.world_state);
    if(p.health>0&&(p.world_state.empty()||current_bank)){
        s.challenge_start_checkpoint=p;
        s.challenge_start_checkpoint.player=s.last_player;
        s.challenge_start_checkpoint.yaw=s.last_yaw;
        if(s.challenge_start_checkpoint.graph_state.empty())s.challenge_start_checkpoint.graph_state=s.challenge.graph.Serialize();
        if(s.challenge_start_checkpoint.world_state.empty())s.challenge_start_checkpoint.world_state=InitialChallengeWorldSnapshot(s);
        s.challenge_start_checkpoint_valid=true;
    }else if(!p.world_state.empty()&&!current_bank){
        // Older versions saved arbitrary frame positions. Their exact historical
        // book snapshot cannot be reconstructed. Keep the old bank unchanged;
        // recover at a touched book with its existing world progress, or at the
        // clean level start if no book was touched. Never loop on the old pose.
        const ChallengeSpatial* book=nullptr;float nearest=std::numeric_limits<float>::max();
        for(const auto& zone:s.challenge.spatial)if(zone.checkpoint&&ChallengeActivated(p,zone.reference)){
            const auto d=SubtractVector(zone.position,p.player);const float distance=DotVector(d,d);
            if(distance<nearest){nearest=distance;book=&zone;}
        }
        if(book){
            auto checkpoint=p;float floor=0;
            if(FindPropGroundBelow(s.collision_triangles,AddVector(book->position,{0,.5F,0}),&floor)){
                checkpoint.player={book->position[0],floor+kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters,book->position[2]};
                checkpoint.health=100;
                // Only the marker changes: physical fields are identical in v2/v3.
                if(checkpoint.world_state.starts_with("CHALLENGE_WORLD 2 "))checkpoint.world_state[16]='3';
                s.challenge_start_checkpoint=std::move(checkpoint);
                HPVR_LOGI("[hpvr.quest.challenge.checkpoint] status=LEGACY_BOOK_RECOVERY ref=%d old_save=UNCHANGED",book->reference);
            }
        }
    }
    s.jump={};s.climb={};s.projectile={};s.basic_cast={};s.first_step.Reset();s.exit_return={};s.pickup_flights.clear();
    s.loose_beans.Clear();  // fx field, objects bank
    if(!s.passing_zones.empty())ResetPassingStudents(s.children,s.passing_zones);
    if(!loose_objects.empty())(void)RestoreLooseObjects(loose_objects,s.loose_beans,s.passing_zones,s.children);
    ResumeLevelMusic();s.audio.SetPresentationAudio(true,false);  // the saved song
    if(s.challenge.barrel_time>0)for(auto& a:s.character_draws)
        if(AsciiFold(a.class_name)=="tut1.flipbarrel"&&a.clips.contains("roll"))a.active_clip="roll";
    if(s.map_id==1&&s.challenge.complete&&!resume_scene)RequestBroomTravel();
    else if(resume_scene)StartChallengeScene(resume_scene);
    else if(p.quest_stage==0){s.frontend.screen=FrontScreen::Objective;s.frontend.selection=0;}
    // Commit only after XR has adopted the scene, not from the background loader.
}
void QuestScene::BeginChallengeDeath(const char* reason) const {
    auto& s=*state_;
    if(!IsWalkingSpellMap(s.map_id)||s.death_time>=0)return;
    SceneLoadTrace::Event(s.frontend.saves,s.map_id,std::string("DEATH reason=")+reason+
        " player="+std::to_string(s.last_player[0])+","+std::to_string(s.last_player[1])+","+std::to_string(s.last_player[2]));
    ProgressSave checkpoint;
    auto checked_graph=s.challenge.graph;
    const bool memory=s.challenge_start_checkpoint_valid&&s.challenge_start_checkpoint.health>0&&
        !s.challenge_start_checkpoint.world_state.empty()&&checked_graph.Restore(s.challenge_start_checkpoint.graph_state);
    const bool disk=!memory&&ReadProgress(s.frontend.saves,s.frontend.slot,&checkpoint)&&checkpoint.map_id==s.map_id&&checkpoint.health>0&&
        IsCurrentChallengeBank(s.map_id,checkpoint.world_state)&&
        !checkpoint.graph_state.empty()&&!checkpoint.world_state.empty()&&checked_graph.Restore(checkpoint.graph_state);
    if(!disk){
        if(!memory){
            s.audio.StopDialogue();
            s.frontend.ShowError("NO VALID LEVEL CHECKPOINT");s.front_anchor_valid=false;return;
        }
        checkpoint=s.challenge_start_checkpoint;
    }
    s.death_checkpoint=std::move(checkpoint);s.death_checkpoint_valid=true;
    s.death_time=0;s.death_duration=.5F;s.creatures_pending_damage=0;
    s.frontend.progress.health=0;s.health_flash_time=1;
    s.challenge.checkpoint_pending=false;s.intro_cutscene.playing=false;
    s.challenge.authored_checkpoint_pending=false;
    s.challenge.active_scene=0;s.audio.StopDialogue();
    s.jump={};s.climb={};s.jump_pending=false;s.projectile={};s.basic_cast={};
    for(auto& actor:s.character_draws)if(actor.player){
        auto feet=s.last_player;feet[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
        actor.cutscene_offset=SubtractVector(feet,actor.base_origin);
        actor.enabled=true;actor.animation_time=0;
        if(const auto clip=actor.clips.find("faint");clip!=actor.clips.end()){
            actor.active_clip="faint";s.death_duration=death::Duration(clip->second.duration);
        }else actor.active_clip="breathe";
    }
    HPVR_LOGI("[hpvr.quest.challenge.death] status=FAINT reason=%s duration=%.3f recovery=%s",reason?reason:"UNKNOWN",s.death_duration,disk?"SAVED_SLOT":"SESSION_CHECKPOINT");
}
void QuestScene::AdvanceChallengeDeath(float seconds){
    auto& s=*state_;if(s.death_time<0)return;
    s.death_time=death::Advance(s.death_time,seconds,s.death_duration);
    s.health_flash_time=std::max(0.0F,s.health_flash_time-seconds);
    for(auto& actor:s.character_draws)if(actor.player&&actor.active_clip=="faint")
        actor.animation_time=death::FaintTime(s.death_time,s.death_duration);
    if(s.death_time<s.death_duration)return;
    if(!s.death_checkpoint_valid)return;
    const auto checkpoint=s.death_checkpoint;const auto slot=s.frontend.slot;
    const auto fallback=s.challenge_start_checkpoint;const bool fallback_valid=s.challenge_start_checkpoint_valid;
    RestoreTransferredProgress(checkpoint,slot);
    // ReadProgress verifies bank integrity; the map-local restore also checks
    // every actor/mover reference. An incompatible physical bank must not
    // strand the death sequence or mutate the fallback into the failed save.
    if(s.death_time>=0&&fallback_valid)RestoreTransferredProgress(fallback,slot);
    if(s.death_time<0)HPVR_LOGI("[hpvr.quest.challenge.death] status=CHECKPOINT_RESTORED slot=%u health=%u",slot+1,s.frontend.progress.health);
    else HPVR_LOGE("[hpvr.quest.challenge.death] status=CHECKPOINT_REJECTED slot=%u saves=UNCHANGED",slot+1);
}
void QuestScene::StartChallengeScene(std::int32_t reference){
    auto& s=*state_;const auto found=s.challenge.scenes.find(reference);
    if(found==s.challenge.scenes.end()||s.intro_cutscene.playing)return;
    // PreTroll: a Ron step waits for the previous one instead of being lost.
    if(IsPreTrollMap(s.map_id)&&!ChallengeActivated(s.frontend.progress,reference)){  // a resumed step is never gated
        if(!s.troll.gate.CanStart(found->second.object_name)){
            if(std::ranges::find(s.troll.deferred_scenes,reference)==s.troll.deferred_scenes.end())s.troll.deferred_scenes.push_back(reference);
            return;
        }
        FastForwardPreTrollRon(s.troll,s.challenge.scenes,s.troll.gate.Skipped(found->second.object_name),s.character_draws);
        s.troll.gate.Started(found->second.object_name);
    }
    s.challenge.active_scene=reference;s.intro_cutscene=found->second;s.intro_cutscene.playing=true;
    SceneLoadTrace::Event(s.frontend.saves,s.map_id,"CUTSCENE_START ref="+std::to_string(reference));
    RememberChallengeEvent(s.frontend.progress,reference);s.challenge.checkpoint_pending=true;
    auto& scene=s.intro_cutscene;
    s.cutscene_fade.SceneStarted(CutsceneHasFadeIn(scene));CarryCutsceneCamera(s.cutscene_view,scene);
    (void)FollowMoverNavRiders(s.npcs,s.doors,scene); // a scene started with its nav-point mover away from rest
    // A saved cutscene restarts its own authored marks rather than inheriting a
    // camera or a character's pose from another room.
    for(auto& track:scene.tracks){
        for(auto& a:s.character_draws)if(a.actor_reference==track.actor_reference){
            a.enabled=true;track.position=AddVector(a.base_origin,a.cutscene_offset);
            if(a.player){s.harry_actor=a.actor_reference;track.position=s.last_player;track.position[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;}
            a.cutscene_offset=SubtractVector(track.position,a.base_origin);a.active_clip="breathe";a.animation_time=0;a.animation_loop=true;
        }
        // Apply only initial placement/facing before the first submitted frame.
        for(const auto& line:track.commands){
            const auto split=line.find(' ');const auto op=AsciiFold(line.substr(0,split));
            if(op=="sleep"||op=="say"||op=="talk"||op=="waitfor"||op=="moveto")break;
            if(split==std::string::npos)continue;
            const auto arg=AsciiFold(line.substr(split+1));
            if(track.camera&&(op=="preface"||op=="turnto"||op=="face"))scene.camera_target=arg;
            if(op=="teleport"||op=="goto")for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)==arg){
                track.position=loc.position;
                if(track.camera){scene.camera_position=loc.position;scene.camera_position_valid=true;}
                else for(auto& a:s.character_draws)if(a.actor_reference==track.actor_reference)
                    a.cutscene_offset=SubtractVector(track.position,a.base_origin);
            }
        }
    }
    SeatUntrackedHarry(scene,s.character_draws,s.last_player,s.hud_transform);  // a camera-only scene
    // PreTroll CutScene2/4 capture nobody: the player keeps control while Ron runs.
    if(PreTrollUncapturedScene(s.troll,scene)){scene.harry_released=scene.control_released=true;
        HPVR_LOGI("[hpvr.quest.troll] status=RON_STEP_UNCAPTURED object=%s",scene.object_name.c_str());}
    if(s.map_id==3){
        const float wait=OpenCharmsCutsceneDoors(reference,s.doors);
        for(auto& track:scene.tracks)track.delay_seconds=std::max(track.delay_seconds,wait);
    }
    if(s.map_id==kHogwartsReturnMapId&&scene.object_name=="cutscene8"){
        float wait=0;
        for(const auto& door:s.doors)if(door.tag=="frontdoor"&&!door.opening)
            wait=std::max(wait,door.open_seconds+.25F);
        if(wait>0){
            (void)s.challenge.graph.Dispatch("gooutdis");
            for(auto& track:scene.tracks)track.delay_seconds=std::max(track.delay_seconds,wait);
        }
    }
    if(s.map_id==1&&reference==4807)SetBridgeProfessor(s.character_draws,false);
    GroundCutsceneCast(scene,s.character_draws,s.collision_triangles);
    if(s.map_id==3&&reference==1526){
        for(auto& track:scene.tracks)for(auto& actor:s.character_draws)if(actor.player&&actor.actor_reference==track.actor_reference)
            for(const auto& location:scene.locations)if(AsciiFold(location.alias)=="locname1"){
                const auto direction=SubtractVector(location.position,track.position);
                if(std::hypot(direction[0],direction[2])>.01F)actor.yaw=actor.desired_yaw=std::atan2(direction[0],direction[2]);
            }
    }
    if(s.map_id==1)(void)award::RestoreProfessorFacing(reference,scene.locations,s.character_draws);
    if(s.map_id==3&&s.frontend.vr.first_person_cutscenes)FaceCharmsCinematicTarget(scene,s.character_draws);
    if(s.map_id==kHogwartsReturnMapId&&scene.object_name=="cutscene8"&&s.frontend.vr.first_person_cutscenes)
        FaceReturnCinematicTarget(scene,s.character_draws);
    if(HasGroundsRuntime(s.map_id)&&s.frontend.vr.first_person_cutscenes)FaceGroundsCinematicTarget(scene,s.character_draws,s.grounds,s.harry_actor,s.map_id);
    s.audio.StopDialogue();s.front_anchor_valid=false;
    if(s.dungeon.active)s.dungeon.runtime.OnCutsceneStarted(reference);
    HPVR_LOGI("[hpvr.quest.challenge.scene] status=STARTED ref=%d name=%s",reference,scene.object_name.c_str());
}
// Lev3_PreDungeon gnome cue at a world position: audible within 12 m, softer with distance.
void QuestScene::PlayPreDungeonGnomeSound(const std::string& name,const std::array<float,3>& position){
    auto& s=*state_;if(name.empty())return;
    const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
    if(distance<12)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,.75F/(1+distance*.4F));
}
void QuestScene::AdvanceChallenge(float seconds){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;
    if(!std::isfinite(seconds)||seconds<=0||!c.graph.healthy())return;
    const float step=std::clamp(seconds,0.0F,.05F);
    if(HasCharmsScene(s.map_id))UpdateCharmsPickupAttachments(s.charms,s.doors,s.beans);
    if(s.death_time>=0){  // Loose beans in the air fall on during the faint (see loose_beans::Field::Settle)
        if(!s.loose_beans.beans().empty())s.loose_beans.Settle(step,[&](const auto& at,const auto& d,auto* n){return LooseBeanTrace(s.collision_triangles,at,d,n);});
        AdvanceChallengeDeath(step);return;}
    if(p.health==0){BeginChallengeDeath("HEALTH_DEPLETED");return;}
    for(auto& flight:s.pickup_flights)flight.elapsed+=step;
    std::erase_if(s.pickup_flights,[](const auto& flight){return flight.elapsed>=flight.duration;});
    PlayFrogCroaks(s.bean_time,s.bean_time+step);
    s.bean_time=std::fmod(s.bean_time+step,1000.0F);s.bean_hud_time=std::max(0.0F,s.bean_hud_time-step);
    s.star_hud_time=std::max(0.0F,s.star_hud_time-step);
    s.card_pickup.Advance(step);
    for(auto& prop:c.props)if(prop.activation_time>=0){
        const bool opening=prop.activation_time<prop.animation_duration;
        prop.activation_time=std::min(prop.animation_duration,prop.activation_time+step);
        if(opening&&prop.activation_time>=prop.animation_duration&&chest::IsChest(prop.name))
            if(const auto sound=GameplayDialogueIndex(s.frontend.assets,"chest_landing"))  // chest's SLOT_Misc
                (void)s.audio.PlayWorldEffectFrom(*sound,.85F,effect_mix::LegacyEffectSource(s.map_id,prop.reference,"chest_landing"));
    }
    for(auto& bean:s.beans)if(bean.source_actor&&ChallengeRewardsReady(c.props,bean.source_actor,p)){
        if(bean.kind==4&&bean.emission_time==0&&(s.map_id==kHogwartsReturnMapId||HasGroundsRuntime(s.map_id)))s.audio.PlayCardAppearance();
        bean.emission_time=std::min(1.0F,bean.emission_time+step/std::max(.1F,bean.emission_seconds));  // retail flight time
    }
    c.hurt_time=std::max(0.0F,c.hurt_time-step);s.health_flash_time=std::max(0.0F,s.health_flash_time-step);
    const bool playing=s.intro_cutscene.playing;
    const bool controlled=IsCutscenePlaying();
    AdvanceIntroCutscene(step);
    if(s.map_id==kHogwartsReturnMapId)AdvanceReturnOwls(s.hogwarts_return,s.character_draws,step);
    if(s.map_id==3&&s.frontend.vr.first_person_cutscenes&&IsCutscenePlaying())
        FaceCharmsCinematicTarget(s.intro_cutscene,s.character_draws);
    if(HasGroundsRuntime(s.map_id)&&s.frontend.vr.first_person_cutscenes&&IsCutscenePlaying())FaceGroundsCinematicTarget(s.intro_cutscene,s.character_draws,s.grounds,s.harry_actor,s.map_id);
    if(s.map_id==kHogwartsReturnMapId&&s.frontend.vr.first_person_cutscenes&&IsCutscenePlaying())
        FaceReturnCinematicTarget(s.intro_cutscene,s.character_draws);
    for(auto& a:s.character_draws){a.animation_time+=step;a.yaw+=std::clamp(std::remainder(a.desired_yaw-a.yaw,kTau),-8*step,8*step);}
    for(auto& a:s.character_draws)if(a.classmate&&a.active_clip=="breathe"&&a.clips.contains("write")&&a.clips.contains("look")){
        const auto pose=classmates::PoseAt(*a.classmate,{a.clips.at("breathe").duration,a.clips.at("write").duration,a.clips.at("look").duration},a.animation_time);
        a.authored_idle=pose.clip;a.authored_idle_time=pose.time;}
    if(controlled&&!IsCutscenePlaying()){
        SceneLoadTrace::Event(s.frontend.saves,s.map_id,"CUTSCENE_RELEASE ref="+std::to_string(c.active_scene));
        if(s.dungeon.active&&c.active_scene)s.dungeon.runtime.OnCutsceneFinished(c.active_scene);  // lesson errand, bridge fallback
        // Restore player control once, not again when a background exit track
        // eventually ends after the player has already walked into another room.
        c.active_scene=0;p.quest_stage=std::min(63U,std::max(1U,p.quest_stage+1));
        for(const auto& a:s.character_draws)if(a.actor_reference==s.harry_actor){
            s.last_player=AddVector(a.base_origin,a.cutscene_offset);s.last_player[1]+=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
        }
        if(s.exit_return.valid){s.last_player=AddVector(s.last_player,s.exit_return.offset);s.last_yaw=s.exit_return.yaw;}
        s.exit_return.valid=false;c.checkpoint_pending=true;s.placement=p;
        s.placement.player=s.last_player;s.placement.yaw=s.last_yaw;s.restore_pending=true;
        c.checkpoint_gate.Release(s.last_player,s.last_yaw);  // a skip commits before the headset has moved
    }
    if(playing&&!s.intro_cutscene.playing){
        if(s.dungeon.active&&c.active_scene)s.dungeon.runtime.OnCutsceneFinished(c.active_scene);
        c.active_scene=0;c.checkpoint_pending=true;}
    auto body=s.last_player;body[1]-=kPlayerEyeHeightMeters;
    // Collision and platform support must agree on the same physical feet.
    // The presentation head changes height when the player crouches or stands.
    if(s.player_capsule_valid&&!s.restore_pending)body=s.player_capsule;
    if(IsCutscenePlaying())for(const auto& actor:s.character_draws)if(actor.player)
        body=AddVector(AddVector(actor.base_origin,actor.cutscene_offset),{0,kPlayerCapsuleHalfHeightMeters,0});
    if(s.map_id==kHogwartsReturnMapId)for(auto& owl:s.hogwarts_return.owls){
        if(owl.drop_pending){
            owl.drop_pending=false;RememberChallengeEvent(p,owl.actor);c.checkpoint_pending=true;
            if(const auto sound=GameplayDialogueIndex(s.frontend.assets,"owl_hoot2"))  // owl's SLOT_Misc
                (void)s.audio.PlayWorldEffectFrom(*sound,.8F,effect_mix::LegacyEffectSource(s.map_id,owl.actor,"owl_hoot2"));
        }
        if(!owl.scroll_visible&&ChallengeActivated(p,owl.actor)&&!ChallengeCollected(p,owl.actor)){
            owl.scroll_visible=true;owl.scroll=owl.leg.station_position;
        }
        if(!owl.scroll_visible||ChallengeCollected(p,owl.actor))continue;
        float ground=-std::numeric_limits<float>::infinity();
        for(const auto& triangle:collision::NearPoint(s.collision_triangles,owl.scroll[0],owl.scroll[2])){float height;
            if(triangle.normal[1]>=kWalkableNormalY&&CollisionTriangleHeightAtXZ(triangle,owl.scroll[0],owl.scroll[2],&height)&&
                height<=owl.scroll[1])ground=std::max(ground,height);
        }
        owl.fall_speed+=9.5F*step;owl.scroll[1]=std::max(ground+.15F,owl.scroll[1]-owl.fall_speed*step);
        if(!IsCutscenePlaying()&&CanCollectBean(s.collision_triangles,body,owl.scroll)){
            p.collected_beans.insert(std::lower_bound(p.collected_beans.begin(),p.collected_beans.end(),owl.actor),owl.actor);
            owl.scroll_visible=false;c.checkpoint_pending=true;
            s.audio.PlayScrollPickup();
            s.frontend.screen=FrontScreen::Letter;s.frontend.selection=0;s.front_anchor_valid=false;
        }
    }
    // Scripted actors still touch class-proximity triggers during cinematics.
    // Player triggers remain gated below until control is returned.
    for(auto& zone:c.spatial){
        if(s.map_id==3&&zone.event=="aloroom2"&&ChallengeActivated(p,zone.reference))continue;
        if(zone.proximity_class.empty()||zone.proximity_class=="harry"||zone.proximity_class=="wingardiumblock")continue;
        if(s.dungeon.active&&s.dungeon.runtime.OwnsTrigger(zone.reference))continue;  // Touch and UnTouch are its own
        if(s.dungeonb.loaded()&&DungeonBOwnsProximityClass(zone.proximity_class))continue;  // the Director owns Baron edges
        if(HasTrollChase(s.map_id)&&s.troll.chase&&s.troll.chapter.OwnsTrigger(zone.reference))continue;  // TrollDoor triggers: controller only
        bool inside=false;
        for(const auto& actor:s.character_draws){
            if(CharacterTouchesProximity(actor,zone)){inside=true;break;}
        }
        if(inside&&!zone.inside)(void)c.graph.Touch(zone.reference);
        zone.inside=inside;
    }
    TouchPawnProximityTriggers(c,s.character_draws);  // PreTroll Trigger0 (AnyProximity): Ron opens the stage-right doors
    // player triggers on the captured Harry's scripted walk
    // (HF3 Trigger29 MU1 on harry0 -> HPpath1, Trigger0 chasegate on HPpath1 -> HPLOC)
    // fire from the cutscene body, as the moved retail pawn does. Only zones
    // MarkHogFront3WalkTouches flagged; every other trigger still waits for control.
    if(IsCutscenePlaying())for(auto& zone:c.spatial){
        if(!zone.captured_walk||zone.spell||zone.checkpoint)continue;
        const auto d=SubtractVector(body,zone.position);
        // Map 5: retail walks Harry from harry0 (y -400) over Trigger8 (y -248) to the
        // courtyard; the VR body starts at PlayerStart1 (y -230), just past it. The scene counts as the crossing.
        const bool inside=s.map_id==kHogwartsGroundsMapId||
            (SpatialContainsXZ(zone,d,kPlayerCapsuleRadiusMeters)&&std::abs(d[1])<=zone.height+kPlayerCapsuleHalfHeightMeters);  // cylinder overlap
        if(inside&&!zone.inside){
            (void)c.graph.Touch(zone.reference);
            HPVR_LOGI("[hpvr.quest.hogfront3] status=CAPTURED_WALK_TOUCH ref=%d event=%s",zone.reference,zone.event.c_str());
        }
        zone.inside=inside;
    }
    if(!IsCutscenePlaying()&&!(HasWalkingSpellLesson(s.map_id)&&s.charms.active_lesson>=0)){
        const auto world=AddVector(RotateYaw(body,-c.source_yaw),c.source_origin);
        const std::array<float,3> unreal{-world[2]/kMetersPerUnrealUnit,world[0]/kMetersPerUnrealUnit,world[1]/kMetersPerUnrealUnit};
        if(c.zones.IsLethal(unreal)){
            BeginChallengeDeath("AUTHORED_BSP_KILLZONE");return;
        }
        for(auto& zone:c.spatial){
            if(!zone.proximity_class.empty()&&zone.proximity_class!="harry")continue;
            if(s.map_id==3&&(zone.event=="openclosedoor"||zone.event=="aloroom2")&&ChallengeActivated(p,zone.reference))continue;
            auto position=zone.position;
            if(zone.checkpoint)position[1]+=.10F+.03F*std::sin(8*s.bean_time);
            const auto d=SubtractVector(body,position);
            // Harry's 15 uu CollisionRadius counts in XZ, as Engine Touch's cylinder overlap.
            const bool inside=SpatialContainsXZ(zone,d,kPlayerCapsuleRadiusMeters)&&std::abs(d[1])<=zone.height+kPlayerCapsuleHalfHeightMeters;
            if(zone.checkpoint){
                zone.arm_time=std::max(0.0F,zone.arm_time-step);
                if(zone.arm_time==0&&std::hypot(d[0],d[2])>2)zone.armed=true;
                if(inside&&!zone.inside&&zone.armed&&!ChallengeActivated(p,zone.reference)){
                    RememberChallengeEvent(p,zone.reference);(void)c.graph.Touch(zone.reference);c.authored_checkpoint_pending=true;c.checkpoint_gate.Book(s.last_player,s.last_yaw);
                    if(const auto sound=GameplayDialogueIndex(s.frontend.assets,"save_game"))(void)s.audio.PlayWorldEffect(*sound,.85F);
                    HPVR_LOGI("[hpvr.quest.challenge.savebook] ref=%d status=TOUCHED",zone.reference);
                }
                zone.inside=inside;continue;
            }
            // CutScene3 (bTouchStarts default) waits for the troll's VictoryCutscene broadcast.
            const bool troll_gated=HasTrollChase(s.map_id)&&s.troll.chase&&s.troll.chapter.BlocksTouchStart(zone.reference);
            if(inside&&!zone.inside&&!zone.spell&&!troll_gated)(void)c.graph.Touch(zone.reference);
            zone.inside=inside;
        }
        const auto vault_body=PickupVaultBody(s);  // quest_pickup_landing.inl
        for(const auto& pickup:s.beans){
            if(pickup.source_actor&&(!ChallengeRewardsReady(c.props,pickup.source_actor,p)||pickup.emission_time<.25F))continue;
            if(RandomFrogHides(p,pickup))continue;
            if(ChallengeCollected(p,pickup.actor_reference)||!CanTouchPickup(s.collision_triangles,body,vault_body,pickup))continue;
            if(pickup.kind==4){
                if(TakeBroomCard(p,s.card_pickup,pickup,s.bean_time,s.audio.DialogueDurationSeconds(s.card_sound))){
                    p.earned_cards|=campaign::CardMask(pickup.card_id);
                    s.audio.PlayCardPickup();s.bean_hud_time=4;
                    c.checkpoint_pending=true;
                }
                continue;
            }
            p.collected_beans.insert(std::lower_bound(p.collected_beans.begin(),p.collected_beans.end(),pickup.actor_reference),pickup.actor_reference);
            if(pickup.kind==1){
                p.health=std::min(100U,p.health+20);(void)s.audio.PlayWorldEffect(s.frog_sound,.8F);
                c.checkpoint_pending=true;continue;
            }
            if(pickup.kind==3){(void)c.graph.CollectStar(pickup.actor_reference);p.challenge_stars=c.graph.star_count();s.star_hud_time=4.0F;}
            StartPickupFlight(pickup.actor_reference);
            s.bean_hud_time=4;
            if(pickup.kind==3)(void)s.audio.PlayWorldEffect(s.star_sound,.85F);
            else s.audio.PlayBeanPickup();
            c.checkpoint_pending=true;
        }
    }
    if(HasGroundsRuntime(s.map_id)){
        if(controlled||IsCutscenePlaying())s.bump_states[s.grounds.sale.merchant].purchase_armed=false;
        const auto damage=AdvanceGrounds(s.grounds,s.character_draws,c.graph,s.collision_triangles,body,step,IsCutscenePlaying(),s.bump_actor);
        for(std::size_t i=0;i<s.grounds.sounds.size();++i){const auto& [name,position]=s.grounds.sounds[i];
            const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
            // The walker/plant that made it, on its retail slot (legacy law kept)
            const auto source=effect_mix::LegacyEffectSource(s.map_id,effect_mix::SoundActorAt(s.grounds.sound_actors,s.grounds.sounds.size(),i),name);
            if(distance<8)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffectFrom(*sound,.7F/(1+distance*.5F),source);
        }
        if(damage&&c.hurt_time<=0){p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
            if(!s.grounds.hurt_sound.empty()){++s.grounds.noise;
                if(const auto sound=GameplayDialogueIndex(s.frontend.assets,s.grounds.hurt_sound))(void)s.audio.PlayWorldEffect(*sound,.7F);}
            if(!p.health){BeginChallengeDeath("GROUNDS_ENEMY");return;}}
    }
    // Standalone grounds snails (no merchant, patrols or plants on these rows).
    if(HasStandaloneSnails(s.map_id)){
        const auto damage=AdvanceStandaloneSnails(s.grounds,s.character_draws,c.graph,s.collision_triangles,body,step,IsCutscenePlaying(),s.bump_actor);
        for(const auto& [name,position]:s.grounds.sounds){
            const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
            if(distance<8)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,.7F/(1+distance*.5F));
        }
        if(damage&&c.hurt_time<=0){p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
            if(!p.health){BeginChallengeDeath("GROUNDS_ENEMY");return;}}
    }
    // Lev2_Fire2 snails/tentacula, SpikyBush, Doxie1, FireCrab,
    // rolllog, creature projectiles and authored zone pain.
    if(s.fire2.loaded){
        const auto tick=AdvanceFire2Challenge(s.fire2,s.grounds,s.character_draws,c,s.collision_triangles,body,s.last_player,step,IsCutscenePlaying(),s.bump_actor);
        UpdateFire2LoopEmitters(s.fire2,s.character_draws,s.world_audio);  // Doxie1 wing loop
        // each sound carries its emitter (index-aligned *.sound_actors) and retail slot
        for(const auto& [sounds,actors]:{std::pair{&s.grounds.sounds,&s.grounds.sound_actors},std::pair{&s.fire2.sounds,&s.fire2.sound_actors}})
        for(std::size_t i=0;i<sounds->size();++i){const auto& [name,position]=(*sounds)[i];
            const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
            const auto source=effect_mix::LegacyEffectSource(s.map_id,effect_mix::SoundActorAt(*actors,sounds->size(),i),name);
            if(distance<8)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffectFrom(*sound,.7F/(1+distance*.5F),source);
        }
        if(tick.zone_damage){p.health-=std::min(p.health,campaign_flow::HealthLoss(tick.zone_damage));s.health_flash_time=1;c.checkpoint_pending=true;
            if(!p.health){BeginChallengeDeath("AUTHORED_BSP_PAINZONE");return;}}
        if(tick.damage&&c.hurt_time<=0){p.health-=std::min(p.health,campaign_flow::HealthLoss(tick.damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
            // SnailTrailColObj's snail_hit_01/02, as on the grounds rows.
            if(!s.grounds.hurt_sound.empty()){++s.grounds.noise;
                if(const auto sound=GameplayDialogueIndex(s.frontend.assets,s.grounds.hurt_sound))(void)s.audio.PlayWorldEffect(*sound,.7F);}
            if(!p.health){BeginChallengeDeath("FOREST_EDGE_CREATURE");return;}}
    }
    // Lev2_fire1's snail patrols: slime trail and touch do 5
    // (one 1.2 s hurt window), touch and Flipendo stun (actor_spell below).
    if(HasGroundsSnails(s.map_id)){
        const auto damage=AdvanceGrounds(s.grounds,s.character_draws,c.graph,s.collision_triangles,body,step,IsCutscenePlaying(),s.bump_actor);
        for(const auto& [name,position]:s.grounds.sounds){
            const auto d=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(d,d));
            if(distance<8)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,.7F/(1+distance*.5F));
        }
        if(damage&&c.hurt_time<=0){p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
            if(!s.grounds.hurt_sound.empty()){++s.grounds.noise;
                if(const auto sound=GameplayDialogueIndex(s.frontend.assets,s.grounds.hurt_sound))(void)s.audio.PlayWorldEffect(*sound,.7F);}
            if(!p.health){BeginChallengeDeath("SNAIL");return;}}
    }
    if(HasCreatureRuntime(s.map_id)&&!AdvanceChallengeCreatures(step,body))return;
    if(HasFire1Runtime(s.map_id)&&!AdvanceChallengeFire1(step,body))return;
    // pig / goat / idle H2Hagrid state code (chapter-2/3 rows; empty elsewhere).
    if(!s.npcs.ambient.empty()){
        (void)AdvanceNpcRuntime(s.npcs,s.character_draws,s.intro_cutscene,s.intro_cutscene.playing,step);
        for(const auto& [sound,position]:s.npcs.sounds){
            // PlaySound(,,3.2,true,1000,0.5): the authored volume, radius and pitch.
            (void)PlayNamedSound(sound.name,sound.volume,&position,sound.radius_uu*kMetersPerUnrealUnit,sound.pitch);
        }
    }
    if(s.lev3_intro.active)AdvanceLev3Intro(step);
    // Students on the PatrolPoint loop and the hiding gnomes.
    if(IsPreDungeonQuestMap(s.map_id)){
        if(controlled||IsCutscenePlaying())s.bump_states[s.predungeon_sale.merchant].purchase_armed=false;
        const auto beans=s.frontend.ReportValue(0);
        const auto ambush=AdvancePreDungeon(s.predungeon,s.character_draws,s.collision_triangles,body,
            static_cast<unsigned>(std::min<std::size_t>(beans,100000)),LooseBeanPositions(s.loose_beans),step,controlled||IsCutscenePlaying(),s.bump_actor);
        for(auto taken=ambush.beans_taken;!taken.empty();taken.erase(std::ranges::max_element(taken)))s.loose_beans.Remove(*std::ranges::max_element(taken));
        for(const auto& [name,position]:s.predungeon.sounds)PlayPreDungeonGnomeSound(name,position);  // shared with the defeated cues
        // Tut1Gnome bump: DropBeans(3) (clamped to Harry's beans). They scatter as loose beans.
        if(ambush.beans_dropped){
            for(const auto& g:s.predungeon.gnomes)if(g.state.phase==gnome_ambush::Phase::Taunting&&g.state.clock==0)
                (void)s.loose_beans.Drop(body,AddVector(g.state.position,{0,gnome::kCollisionHalfHeightMeters,0}),ambush.beans_dropped);
            p.spent_beans+=std::min<unsigned>(ambush.beans_dropped,static_cast<unsigned>(std::min<std::size_t>(beans,100000)));
            s.bean_hud_time=4;c.checkpoint_pending=true;}
        if(ambush.damage&&c.hurt_time<=0){p.health-=std::min(p.health,campaign_flow::HealthLoss(ambush.damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
            if(!p.health){BeginChallengeDeath("GNOME_CONTACT");return;}}
    }
    // Tut1Gnome hide -> waitforAttack -> attackHarry -> PickupBeans on the other gnome rows.
    if(s.gnome_pack.run.loaded&&!controlled&&!IsCutscenePlaying()){
        const auto beans=static_cast<unsigned>(std::min<std::size_t>(s.frontend.ReportValue(0),100000));
        std::vector<std::array<float,3>> from;
        auto hit=AdvanceGnomePack(s.gnome_pack,s.character_draws,s.collision_triangles,body,beans,s.loose_beans.beans(),step,&from);
        for(const auto& [name,position]:s.gnome_pack.run.sounds)PlayPreDungeonGnomeSound(name,position);
        std::ranges::sort(hit.beans_taken,std::greater{});for(const auto index:hit.beans_taken)s.loose_beans.Remove(index);
        if(const auto dropped=std::min(hit.beans_dropped,beans)){
            p.spent_beans+=dropped;s.bean_hud_time=4;c.checkpoint_pending=true;
            if(std::ranges::any_of(s.beans,[](const BeanDraw& b){return b.kind==0;}))
                for(auto left=dropped;const auto& origin:from){left-=s.loose_beans.Drop(body,origin,left);if(!left)break;}
        }
        if(hit.damage&&c.hurt_time<=0){p.health-=std::min(p.health,campaign_flow::HealthLoss(hit.damage));c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
            if(!p.health){BeginChallengeDeath("GNOME_CONTACT");return;}}
    }
    if(!s.loose_beans.beans().empty()){  // HProps.JellyBean: fall, bounce, fly back to Harry within 60 uu
        const auto events=s.loose_beans.Advance(step,body,[&](const auto& at,const auto& d,auto* n){return LooseBeanTrace(s.collision_triangles,at,d,n);});
        if(const auto bounce=events.bounces.empty()?std::nullopt:GameplayDialogueIndex(s.frontend.assets,"bean_bounce"))(void)s.audio.PlayWorldEffect(*bounce,.5F);
        for(const auto& origin:events.collected_from)if(const auto* mesh=LooseBeanMesh(s.beans,1)){
            if(s.pickup_flights.size()>=32)s.pickup_flights.erase(s.pickup_flights.begin());
            s.pickup_flights.push_back({mesh->actor_reference,mesh->first,mesh->count,origin,0,0,.25F,s.bean_time*1.8F});
        }
        if(events.collected){p.spent_beans-=std::min(p.spent_beans,events.collected);s.bean_hud_time=4;s.audio.PlayBeanPickup();c.checkpoint_pending=true;}
    }
    // Lev3_Lumos patrol walkers (no gnomes): hold during cutscenes and while one speaks.
    if(s.lumos_patrol.loaded)(void)AdvancePreDungeon(s.lumos_patrol,s.character_draws,s.collision_triangles,body,0,{},step,
        controlled||IsCutscenePlaying(),s.bump_actor);
    if(HasAmbientPatrol(s.map_id))GroundPatrolWalkers(s.patrol_floor,s.lumos_patrol,s.character_draws,s.collision_triangles,s.last_player,step);
    if(!s.passing_zones.empty())AdvancePassingStudents(s.children,s.passing_zones,s.character_draws,s.doors,s.collision_triangles,step);
    if(HasDungeonRuntime(s.map_id)&&!AdvanceChallengeDungeon(step,body))return;
    if(!AdvanceChallengeDungeonB(step,body))return;
    if(HasTrollChapter(s.map_id)&&!AdvanceTrollChapter(step,body))return;
    if(IsSneakQuestMap(s.map_id)&&!AdvanceChallengeSneak(step,body))return;
    // ElevatorMover ChangeFrame steps.
    if(s.elevators.loaded()&&StepElevators(s.elevators,s.doors)){c.collision_dirty=true;c.checkpoint_pending=true;}
    if(IsSneakQuestMap(s.map_id)){
        // InvisibleHarry.takeDamage(5) from hub4Peeves.bump.
        if(const auto bump=AdvanceHub4Peeves(s.hub4_peeves,step,s.character_draws,s.sneak,body,s.intro_cutscene);bump&&!IsCutscenePlaying()){
            p.health-=std::min(p.health,campaign_flow::HealthLoss(bump));s.health_flash_time=1;c.checkpoint_pending=true;
            if(!p.health){BeginChallengeDeath("PEEVES_BUMP");return;}}}
    AdvancePathWalks(s.path_walks,s.character_draws,step);
    if(HasFluffyBoss(s.map_id)&&!AdvanceChallengeFluffy(step,body,controlled&&!IsCutscenePlaying()))return;
    if(HasSnareRoom(s.map_id)&&!AdvanceChallengeSnare(step,body))return;
    if(HasChessBoard(s.map_id)&&!AdvanceChallengeChess(step,body))return;
    if(HasFinaleRuntime(s.map_id)&&!AdvanceChallengeFinale(step,body))return;
    if(HasEndingScene(s.map_id))AdvanceEndingWorld(s,step);  // bean barrage
    if(s.map_id==kHogwartsReturnMapId){
        UpdateReflectedPlayerAnimation(s.charms,s.character_draws,body,step,IsCutscenePlaying());
        if(controlled||IsCutscenePlaying())s.bump_states[s.hogwarts_return.metadata.merchant].purchase_armed=false;
    }
    if(IsCutscenePlaying()){s.bump_loop.clear();s.bump_stop.clear();}  // the scene owns the speaker now
    // baseChar.Bump speaks the map's BumpLines on every walking row, not on a list of them.
    if((s.map_id==kHogwartsReturnMapId||HasGroundsRuntime(s.map_id)||IsPreDungeonQuestMap(s.map_id)||!s.frontend.assets.bump_speech.empty())&&
        !(HasChessBoard(s.map_id)&&s.chess.locked)&&!IsCutscenePlaying()){
        s.bump_cooldown=std::max(0.F,s.bump_cooldown-step);
        // baseChar.stateEmoting: StartAnim once, LoopAnim while the line lasts, StopAnim once.
        bool stopping=false;
        if(s.bump_actor&&(!s.bump_loop.empty()||!s.bump_stop.empty()))
            for(auto& actor:s.character_draws)if(actor.actor_reference==s.bump_actor){
                const bool over=!actor.animation_loop&&actor.animation_time>=actor.clips.at(actor.active_clip).duration;
                if(!s.audio.DialogueBusy()){
                    s.bump_loop.clear();
                    if(!s.bump_stop.empty()&&actor.active_clip!=s.bump_stop){actor.active_clip=s.bump_stop;actor.animation_time=0;actor.animation_loop=false;stopping=true;}
                    else if(actor.active_clip==s.bump_stop&&!over)stopping=true;
                }else if(!s.bump_loop.empty()&&over){actor.active_clip=s.bump_loop;s.bump_loop.clear();actor.animation_time=0;actor.animation_loop=true;}
            }
        if(s.bump_actor&&!s.audio.DialogueBusy()&&!stopping){
            s.bump_loop.clear();s.bump_stop.clear();
            for(auto& actor:s.character_draws)if(actor.actor_reference==s.bump_actor){
                actor.animation_loop=true;
                actor.active_clip="breathe";
                if(HasGroundsRuntime(s.map_id))if(const auto clip=s.grounds.idle_clips.find(actor.actor_reference);clip!=s.grounds.idle_clips.end())actor.active_clip=clip->second;
                actor.desired_yaw=s.bump_restore_yaw;actor.animation_time=0;
            }
            s.bump_actor=0;
        }
        static const ReturnMetadata kNoSale{};  // Lev3_Dungeon has no merchant
        const auto& sale=HasGroundsRuntime(s.map_id)?s.grounds.sale:IsPreDungeonQuestMap(s.map_id)?s.predungeon_sale:
            HasDungeonRuntime(s.map_id)?kNoSale:s.hogwarts_return.metadata;
        // The seller's gate is the portable merchant::DecideBumpSale
        // the map-16 playthrough proof drives; the loop below only orders the
        // contacts, dispatches on `sell` and plays the bump speech.
        auto decision=merchant::BumpSale::out_of_reach;
        for(const auto& actor:s.character_draws)if(actor.actor_reference==sale.merchant&&actor.enabled){
            const auto delta=SubtractVector(AddVector(AddVector(actor.base_origin,actor.cutscene_offset),{0,1.2F,0}),s.last_player);
            const float distance=std::sqrt(DotVector(delta,delta));
            const merchant::BumpFrame frame{controlled,distance,s.frontend.ReportValue(0),ChallengeActivated(p,sale.merchant),
                s.audio.DialogueBusy()||s.bump_cooldown>0};
            decision=merchant::DecideBumpSale(s.bump_states[sale.merchant].purchase_armed,sale.sale_price,sale.sale_scene,frame,[&]{
                return BasicRayDistance(s.collision_triangles,s.last_player,ScaleVector(delta,1/distance))>=distance-.1F;});
        }
        const bool can_purchase=merchant::BumpSaleWanted(decision);
        for(const auto actor_index:ReturnContactOrder(s.character_draws,s.last_player,sale.merchant,can_purchase)){
            auto& actor=s.character_draws[actor_index];
            if(!actor.enabled||actor.player||actor.flying)continue;
            const bool purchase=can_purchase&&actor.actor_reference==sale.merchant;
            const auto profile=std::ranges::find_if(s.frontend.assets.bump_speech,[&](const auto& b){return b.actor_reference==actor.actor_reference;});
            const bool has_speech=profile!=s.frontend.assets.bump_speech.end()&&!profile->lines.empty();
            if(!purchase&&!has_speech)continue;
            auto& contact=s.bump_states[actor.actor_reference];
            auto position=AddVector(actor.base_origin,actor.cutscene_offset);position[1]+=1.2F;
            const auto delta=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(delta,delta));
            if(distance>2.3F)contact.near=false;
            if(purchase){if(decision!=merchant::BumpSale::sell)continue;}
            else{
                if(s.audio.DialogueBusy()||stopping||s.bump_cooldown>0||contact.near||distance>1.9F||distance<.01F)continue;
                if(BasicRayDistance(s.collision_triangles,s.last_player,ScaleVector(delta,1/distance))<distance-.1F)continue;
            }
            if(purchase){
                if(c.graph.Dispatch(sale.sale_scene)){
                    const unsigned beans_before=s.frontend.ReportValue(0);  // fred.Bump AddBeans(-salePrice)
                    p.spent_beans+=sale.sale_price;RememberChallengeEvent(p,sale.merchant);
                    HPVR_LOGI("[hpvr.quest.merchant] status=SALE map=%u merchant=%d price=%u scene_tag=%s beans_before=%u beans_after=%u",
                              s.map_id,sale.merchant,sale.sale_price,sale.sale_scene.c_str(),beans_before,s.frontend.ReportValue(0));
                    c.checkpoint_pending=true;contact.near=true;contact.purchase_armed=false;break;
                }
            }
            if(!has_speech)continue;
            auto& next_line=HasGroundsRuntime(s.map_id)?s.grounds.speech_next[actor.actor_reference]:contact.next;
            if(HasGroundsRuntime(s.map_id))for(std::size_t action=0;action<profile->lines.size();++action){
                const auto& line=profile->lines[next_line%profile->lines.size()];
                if(!line.starts_with("[")||!line.ends_with("]"))break;
                (void)c.graph.Dispatch(line.substr(1,line.size()-2));++next_line;c.checkpoint_pending=true;
            }
            const auto index=GameplayDialogueIndex(s.frontend.assets,profile->lines[next_line%profile->lines.size()]);
            if(!index||!s.audio.PlayDialogue(*index))continue;
            contact.near=true;++next_line;s.bump_cooldown=.25F;
            s.bump_actor=actor.actor_reference;s.bump_restore_yaw=actor.desired_yaw;
            actor.desired_yaw=std::atan2(-delta[0],-delta[2]);
            actor.active_clip=actor.clips.contains("talknopoint")?"talknopoint":actor.clips.contains("talk2")?"talk2":"breathe";
            if(HasGroundsRuntime(s.map_id))if(const auto clips=s.grounds.speech_clips.find(actor.actor_reference);clips!=s.grounds.speech_clips.end()&&!clips->second.empty()){
                const auto& clip=clips->second[(next_line-1)%clips->second.size()];if(actor.clips.contains(clip))actor.active_clip=clip;
            }
            if(HasDungeonRuntime(s.map_id))if(const auto clip=DungeonBumpClip(s.dungeon,actor.actor_reference,profile->lines[(next_line-1)%profile->lines.size()]);
                actor.clips.contains(clip))actor.active_clip=clip;  // Emotes[(Talk)/(TalkNeg)].LoopAnim
            actor.animation_time=0;actor.animation_loop=true;
            if(HasGroundsRuntime(s.map_id))if(const auto moves=s.grounds.speech_moves.find(actor.actor_reference);moves!=s.grounds.speech_moves.end()&&!moves->second.empty()){
                const auto& [start,stop]=moves->second[(next_line-1)%moves->second.size()];s.bump_stop=stop;s.bump_loop.clear();
                if(!start.empty()){s.bump_loop=actor.active_clip;actor.active_clip=start;actor.animation_loop=false;}
            }
            break;
        }
    }
    (void)c.graph.Advance(step);
    AdvanceSceneTail(s.scene_tail,s.intro_cutscene,s.character_draws,s.collision_triangles,step);
    const auto mover_cue=[&](const DoorDraw& d,MoverCue cue){
        // One owner per map: rows with kMapAuthoredMoverSounds (maps 5, 6) play
        // their mover cues here; quest_scene.cpp empties the world-audio mover
        // tracker on those rows, and ObserveWorldMover owns every other map.
        if(!PlaysAuthoredMoverSounds(s.map_id)||s.restoring||d.grid)return;
        // Mover.FinishedOpening: Location==OldPos plays FailSound (the world-audio
        // tracker, fail_and_ambient_only) instead of OpenedSound. Chapter-one rows keep theirs.
        if(cue==MoverCue::opened&&!UsesChapterOneRules(s.map_id)&&!WorldMoverKeysTranslate(d.motion.source,d.motion.pose))return;
        const auto& name=d.sounds[static_cast<unsigned>(cue)];if(name.empty())return;
        const auto& listener=s.ending.listener_valid?s.ending.listener:s.last_player;  // the cutscene camera on Snapes_Office
        const auto delta=SubtractVector(MoverPoint(d,d.pivot),listener);const float distance=std::sqrt(DotVector(delta,delta));
        if(distance<25)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,.8F/(1+distance*.15F));
    };
    SyncSceneWorldFx(s.world_fx,c.graph);
    // DelayTime stays on the DoorDraw::delay_pending path; the world-audio delay queue
    // (AdvanceWorldMoverDelays) would sleep twice.
    const auto reduce_effects=[&](){for(unsigned pass=0;pass<16&&c.graph.healthy();++pass){
        auto effects=c.graph.DrainEffects();
        // No PrependDueWorldMoverTriggers: DeferWorldMoverTrigger is never called, so its queue stays empty.
        if(s.dungeon.active){  // graph receivers in, TriggerControl requests out
            DungeonForwardEffects(s.dungeon,effects);
            auto queued=DungeonDrainQueued(s.dungeon);effects.insert(effects.end(),queued.begin(),queued.end());
        }
        if(effects.empty())break;
        for(const auto& effect:effects){
            const auto ref=effect.actor_reference;
            switch(effect.kind){
            case MapEventKind::mover_trigger:
                // MoveBlockAlls also carries the pen walls (AttachTag); the brush still moves below.
                if(s.snare.active&&s.snare.room.TriggerActor(ref,s.snare.context))c.checkpoint_pending=true;
                for(auto& d:s.doors)if(d.actor_reference==ref){
                    if(d.cutscene_hold)break;
                    // DelayTime is the saved d.delay_pending path below; the DeferWorldMoverTrigger queue would sleep
                    // it twice.
                    if(IsPreTrollMap(s.map_id)&&IsTrollInertDoor(s.troll,d.tag))break;  // BumpOpenTimed MainDoor1
                    if(d.grid){
                        const auto push_origin=grid_push::ConsumeOrigin(c.grid_hit_positions,ref,s.last_player);
                        const auto remaining=SubtractVector(d.grid_target,d.grid_offset);
                        if(d.grid_physics.retired||DotVector(remaining,remaining)>.0001F||
                            (d.grid_physics.initialized&&!d.grid_physics.grounded))break;
                        const auto object=movers::ToUnreal(movers::Yaw(AddVector(d.pivot,d.grid_offset),-d.placement.player_yaw));
                        const auto pusher=movers::ToUnreal(movers::Yaw(push_origin,-d.placement.player_yaw));
                        const auto offset=movers::Yaw(movers::FromUnreal(movers::GridStepUnreal(object,pusher,d.grid_increment)),d.placement.player_yaw);
                        d.grid_target=AddVector(d.grid_offset,offset);d.completion_sent=false;d.grid_physics.finish_pending=true;
                        c.checkpoint_pending=true;break;
                    }
                    // TriggerPound: a retrigger while pounding changes nothing.
                    if(IsPoundingMover(d)){if(d.loop_started||!effect.enabled)break;d.loop_started=true;}
                    // TriggerToggle re-enters Open while still at key 0, so a
                    // retrigger during DelayTime restarts the wait.
                    d.opening=d.initial_state.find("toggle")!=std::string::npos?(d.delay_pending>0||!d.opening):effect.enabled||IsPoundingMover(d);
                    // Keyed TriggerOpenTimed at rest open: DoOpen InterpolateTo(1) shuts it first (it reopens on arrival).
                    if(d.keyed_open_timed&&effect.enabled&&!d.motion.moving&&d.delay_pending<=0&&d.motion.current+1==d.motion.count)d.opening=false;
                    d.motion.seconds=d.opening?d.open_seconds:d.close_seconds;
                    if(d.looping)d.loop_started=effect.enabled;
                    // Mover DelayTime: the Open label sleeps before DoOpen. This native wait (saved in the
                    // checkpoint) is the only one: DeferWorldMoverTrigger is not called (see above), so it runs with
                    // or without world audio.
                    // (SSD earth doors 0.5/1.5/2.5 s). Closing never waits.
                    d.delay_pending=0;
                    // No world_audio.enabled gate here: no MoverDelayQueue sleeps first.
                    if(d.opening&&d.delay>0&&!d.looping&&!d.motion.moving&&d.motion.current+1<d.motion.count){
                        d.delay_pending=d.delay;d.completion_sent=false;d.hold=0;c.checkpoint_pending=true;break;
                    }
                    const bool started=movers::Start(d.motion,d.opening,d.looping&&d.loop_started);
                    if(started){d.completion_sent=false;d.hold=0;c.collision_dirty=true;c.checkpoint_pending=true;
                        mover_cue(d,d.opening?MoverCue::opening:MoverCue::closing);}
                    else if(d.looping&&d.loop_started&&d.motion.moving)d.completion_sent=false;
                    else if(!d.motion.moving&&((d.opening&&d.motion.current+1==d.motion.count)||(!d.opening&&d.motion.current==0))){
                        // A retrigger at the requested endpoint has no travel to
                        // wait for. Complete it now instead of stranding a counter.
                        d.completion_sent=true;(void)c.graph.Signal(d.actor_reference);c.checkpoint_pending=true;
                    }
                }
                break;
            case MapEventKind::cutscene_start:
                if(s.map_id==12)if(const auto props=c.scenes.find(ref);props!=c.scenes.end()&&JoinPropScene(s.intro_cutscene,props->second,s.harry_actor)){
                    HPVR_LOGI("[hpvr.quest.challenge.scene] status=JOINED ref=%d name=%s",ref,props->second.object_name.c_str());break;}
                // StarsTrigger house points are paid by stars_award only; an award on the cutscene tag as well would double
                // them on maps 7 and 15.
                // bPlayOnce=False scenes replay on each new touch (HF2 only, see ReplaysNonOnceScenes).
                if((!ChallengeActivated(p,ref)||ReplayableChallengeScene(s.map_id,c.graph,ref))&&std::ranges::find(c.pending_scenes,ref)==c.pending_scenes.end()&&
                   !(c.active_scene==ref&&s.intro_cutscene.playing))c.pending_scenes.push_back(ref);
                break;
            case MapEventKind::music:
            case MapEventKind::warning:  // WarnTrigger popups
                (void)WorldAudioEffect(effect);break; // boost, play-once, bOnceOnly
            case MapEventKind::sound:{
                // TriggerWorldSpecialEvent runs first; a creature or finale damage event or a world special ends
                // the case.
                {const bool world_special=TriggerWorldSpecialEvent(s.world_audio,ref,s.last_player);
                bool damage_event=false;
                // SpecialEvent DamageInstigator (snare-room DamageEvent 2,
                // fall-pit DeathEvent 500) belongs to the creature director.
                if(HasCreatureRuntime(s.map_id)&&s.creatures.director.special_damage().Owns(ref)){(void)TriggerCreatureActor(ref,body);damage_event=true;}
                if(HasFinaleRuntime(s.map_id))if(const auto damage=s.finale.damage_events.find(ref);damage!=s.finale.damage_events.end()){
                    s.finale.pending_damage=std::max(s.finale.pending_damage,damage->second);damage_event=true;}
                if(world_special||damage_event)break;}
                const auto split=effect.asset_path.find_last_of('.');const auto name=effect.asset_path.substr(split==std::string::npos?0:split+1);
                if(const auto i=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*i,.75F);
                break;}
            case MapEventKind::checkpoint:
                c.authored_checkpoint_pending=true;HPVR_LOGI("[hpvr.quest.challenge.checkpoint] ref=%d",ref);break;
        case MapEventKind::actor_spell:
            // Fire2 creatures react to the spell that was cast (retail
            // TakeSpellEffect); only Flipendo stuns a snail and fires its gcount1 Event.
            if(s.fire2.loaded){bool handled=false;const auto cast=fire2::CastTargetSpell(c.impact_spell);
                for(const auto& a:s.character_draws)if(a.actor_reference==ref){
                    const auto cls=AsciiFold(a.class_name);
                    if(cls=="hog2.snail"&&!fire2::SpellAffects(cls,cast)){handled=true;break;}
                    handled=Fire2Spell(s.fire2,ref,cast,body);
                    if(handled)c.checkpoint_pending=true;
                    break;}
                if(handled)break;}
            // Snails-only rows: a non-Flipendo hit is consumed before the stun and its Event.
            if(HasGroundsSnails(s.map_id)&&GroundsSnailIgnoresSpell(s.grounds,ref,c.impact_spell))break;
            // Snail.HandleFlipSpell: on a standalone-snail row (which also casts
            // Incendio and Lumos) only Flipendo stuns.
            if(HasStandaloneSnails(s.map_id)&&c.impact_spell!=GestureSpell::Flipendo&&
               std::ranges::any_of(s.grounds.walkers,[&](const auto& w){return w.snail&&w.actor==ref;}))break;
            if(StunGroundsSnail(s.grounds,ref)){c.graph.Signal(ref);c.checkpoint_pending=true;
                if(const auto sound=GameplayDialogueIndex(s.frontend.assets,GroundsStunSound(s.grounds)))(void)s.audio.PlayWorldEffect(*sound,.7F);break;}

            if(s.map_id==kHogwartsReturnMapId&&effect.actor_reference==s.hogwarts_return.metadata.peeves_actor){
                (void)peeves::Hit(s.hogwarts_return.battle);break;
            }
            // tut3Peeves.TakeSpellEffect: only spellflip lowers hitCount (Lev3_Lumos arena).
            if(s.lumos_peeves_loaded&&ref==s.lumos_peeves.metadata.peeves_actor){
                if(LumosArenaPeevesSpell(s.lumos_peeves,c.impact_spell))c.checkpoint_pending=true;
                break;
            }
                for(auto& a:s.character_draws)if(a.actor_reference==ref){
                    const auto cls=AsciiFold(a.class_name);
                    if(cls=="tut1.flipbarrel"&&c.barrel_time==0&&c.barrel_stage<4){c.barrel_time=.001F;a.active_clip=a.clips.contains("roll")?"roll":"breathe";c.checkpoint_pending=true;}
                    if(cls=="tut1.tut1gnome"&&a.enabled&&gnome::Hit(c.gnome_motion[ref])){
                        if(IsPreDungeonQuestMap(s.map_id)){(void)DefeatPreDungeonGnome(s.predungeon,ref);
                            if(!s.restoring)PlayPreDungeonGnomeSound(PreDungeonGnomeCue(s.predungeon,ref,gnome_ambush::Sound::Fall),AddVector(a.base_origin,a.cutscene_offset));}  // knockback fall1-5
                        if(DefeatPreDungeonGnome(s.gnome_pack.run,ref)&&!s.restoring)
                            PlayPreDungeonGnomeSound(PreDungeonGnomeCue(s.gnome_pack.run,ref,gnome_ambush::Sound::Fall),AddVector(a.base_origin,a.cutscene_offset));
                        c.gnome_hits[ref]=1;c.gnome_active.erase(ref);a.collision_disabled=true;
                        a.active_clip="knockback";a.animation_time=0;a.animation_loop=false;
                        c.checkpoint_pending=true;
                        HPVR_LOGI("[hpvr.quest.challenge.gnome] ref=%d status=KNOCKBACK visible=1 completion=PENDING",ref);
                    }
                }
                for(auto& prop:c.props)if(prop.reference==ref&&prop.spell_target&&!ChallengeActivated(p,ref)){
                    RememberChallengeEvent(p,ref);
                    if(!SneakVaseBreaksSilently(IsSneakQuestMap(s.map_id),prop.breakable))  // retail vases fire no Event
                        (void)c.graph.Signal(ref);
                    c.checkpoint_pending=true;
                    prop.activation_time=0;
                    constexpr std::array<const char*,4> chest_sounds{
                        "METAL_CHEST_OPEN_2","METAL_CHEST_OPEN_4","WOOD_CHEST_OPEN_1","WOOD_CHEST_OPEN_2"};
                    const auto effect_name=chest::IsChest(prop.name)?chest_sounds[static_cast<unsigned>(ref)%chest_sounds.size()]:
                        (prop.cauldron?"cauldron_flip":"vase_breaking");
                    if(const auto sound=GameplayDialogueIndex(s.frontend.assets,effect_name))
                        (void)s.audio.PlayWorldEffect(*sound,.85F);
                    // SetupRandomBeans; the frame clock is the dice.
                    if(RollRandomFrog(s.beans,p,s.random_containers,ref,BenchFrogDice(FrameRoll(s.bean_time,ref)))){
                        CountAsFrog(s.frontend.assets.non_bean_pickups,ref);
                        HPVR_LOGI("[hpvr.quest.challenge] status=RANDOM_FROG source=%d health=%u",ref,p.health);
                    }
                    for(auto& bean:s.beans)if(bean.source_actor==ref){
                        PrepareChallengeBeanEmission(bean,prop,s.collision_triangles,&body);bean.emission_time=0;
                    }
                }
                break;
        case MapEventKind::actor_trigger:
            // The PadLock destroys itself and fires its Event (before the hidden-lock rule below records the show/open,
            // so a hidden one relays on its second Trigger only).
            if(effect.enabled)(void)RelayPadlockEvent(c.graph,ref,c.props,p,ChallengeActivated(p,ref));
            if(HasEndingScene(s.map_id)&&effect.enabled&&EndingActorTrigger(s.ending,ref))break;  // SpawnThingy: one more bean
            if(HasFluffyBoss(s.map_id)&&FluffySceneActorTrigger(s.fluffy,ref)){c.collision_dirty=true;c.checkpoint_pending=true;break;} // encounter / TCAP
            // A bHidden PadLock: the first Trigger shows it (no flash), the next one opens it.
            if(effect.enabled)if(const auto lock=std::ranges::find_if(c.props,[&](const auto& prop){return prop.reference==ref&&prop.name==kHiddenPadlock;});lock!=c.props.end()){
                const bool shown=ChallengeActivated(p,ref);
                RememberChallengeEvent(p,shown?ref+kPadlockOpened:ref);c.checkpoint_pending=true;
                HPVR_LOGI("[hpvr.quest.challenge] status=%s ref=%d",shown?"PADLOCK_OPENED":"PADLOCK_SHOWN",ref);
                if(!shown)break;
            }
            // DevilsSnareNew toggles, SnareEncounter, TriggerChangeActorProps.
            if(s.snare.active&&s.snare.room.TriggerActor(ref,s.snare.context)){c.checkpoint_pending=true;break;}
            // HPBase.ElevatorTrigger: MoveKeyframe on the ElevatorMovers tagged with its Event.
            if(s.elevators.loaded()&&effect.enabled&&TriggerElevator(s.elevators,s.doors,ref)){c.collision_dirty=true;c.checkpoint_pending=true;break;}
            // Guard toggles, SneakBaseStation lures, TriggerToggleHasCloak, TakeAllBeans.
            if(IsSneakQuestMap(s.map_id)&&effect.enabled&&TriggerSneakActor(s.sneak,ref)){c.checkpoint_pending=true;break;}
            // FlipendoVase waitforspell.Trigger -> break (Lev4_Sneak CutScene16: Peeves smashes
            // FlipendoVaseMing0 via 'Trigger tower_rightvase'). Retail fires no Event, so nothing is signalled.
            {bool broke=false;
            for(auto& prop:c.props)if(prop.reference==ref&&SneakVaseBreaksOnTrigger(IsSneakQuestMap(s.map_id),prop.breakable)&&!ChallengeActivated(p,ref)){
                RememberChallengeEvent(p,ref);c.checkpoint_pending=true;prop.activation_time=0;broke=true;
                HPVR_LOGI("[hpvr.quest.sneak] status=VASE_TRIGGER_BREAK ref=%d",ref);
                if(const auto sound=GameplayDialogueIndex(s.frontend.assets,"vase_breaking"))(void)s.audio.PlayWorldEffect(*sound,.85F);
                for(auto& bean:s.beans)if(bean.source_actor==ref){PrepareChallengeBeanEmission(bean,prop,s.collision_triangles,&body);bean.emission_time=0;}
            }
            if(broke)break;}
            SyncLumosPlatform(s.lumos,ref,effect.enabled);  // shimmer follows the ParticleTrigger toggles
            {const bool dungeon_consumed=s.dungeonb.loaded()&&s.dungeonb.Apply(effect);  // Barons, lights, winds, points
            // ParticleFX toggles, TriggerLight, TriggeredViewFlash, HPParticle SpawnThingy.
            if(effect.enabled)TriggerGameplayBean(s.gameplay_visuals,ref,s.beans,s.collision_triangles,s.world_fx.clock);  // DragonBush bean arc
            if(world_fx::HandleEffect(s.world_fx,c.graph,effect))break;
            if(HasFinaleRuntime(s.map_id)&&effect.enabled&&FinaleActorTrigger(s.finale,c.graph,effect.tag)){c.checkpoint_pending=true;break;}
            if(HandleFire1Effect(s,effect))break;  // TriggerChangeActorMesh
            // Mover10 Event=Gnome1 wakes the hiding Tut1Gnomes (waitforTrigger -> hide).
            if(IsPreDungeonQuestMap(s.map_id)&&effect.enabled&&WakePreDungeonGnome(s.predungeon,ref)){
                for(auto& a:s.character_draws)if(a.actor_reference==ref)a.enabled=true;
                c.checkpoint_pending=true;break;}
            // Gargoyles (TriggerLight, TriggeredViewFlash and ParticleTrigger are world_fx's above).
            if(HandleLumosTrigger(s.lumos,ref,s.character_draws,c.graph)){c.checkpoint_pending=true;break;}
            // PeevesEncounter: tut3peeves2 waitforTriggerLumos -> patrol (the stub below stays for old cooks).
            if(s.lumos_peeves_loaded&&ref==s.lumos_peeves.metadata.peeves_actor){
                if(effect.enabled&&TriggerLumosArenaPeeves(s.lumos_peeves,s.character_draws))c.checkpoint_pending=true;
                break;}
            // PEEVES_STUB: a cook without the Peeves fight reopens the arena by itself.
            if(!HasReturnBattle(s.map_id)&&effect.enabled&&ArmPeevesStub(s.lumos,c.graph,ref)){c.checkpoint_pending=true;break;}
            if(dungeon_consumed)break;}
            if(HasGroundsRuntime(s.map_id)&&TriggerGroundsPatrol(s.grounds,ref))break;
            // VenomousTent2.Trigger: bGotoIdleState (Lev2_Inc_A GreenhouseVT1hit).
            if(HasGroundsRuntime(s.map_id)&&HasIncendioSpellProfile(s.map_id)&&IdleGroundsPlant(s.grounds,ref)){c.checkpoint_pending=true;break;}
            // Doxies, VT2 idle, snare encounter, patrol/reroute triggers, pain zones.
            if(TriggerCreatureActor(ref,body))break;
            if(s.fire2.loaded&&(TriggerFire2(s.fire2,ref)||TriggerGroundsPatrol(s.grounds,ref)))break;
            if(s.map_id==kHogwartsReturnMapId&&ref==s.return_duel.actor){
                if(effect.enabled)for(auto& a:s.character_draws)if(a.actor_reference==ref){
                    (void)malfoy::Activate(s.return_duel.motion,s.return_duel.config,AddVector(a.base_origin,a.cutscene_offset));
                    break;
                }
                break;
            }
            if(s.map_id==kHogwartsReturnMapId&&effect.actor_reference==s.hogwarts_return.metadata.peeves_actor){
                if(effect.enabled)(void)TriggerReturnPeeves(s.hogwarts_return,s.character_draws);
                break;
            }
                if(HasCastleRewards(s.map_id)&&effect.enabled)for(const auto& prop:c.props)
                    if(prop.reference==ref&&prop.name=="hprops.padlock"){
                        RememberChallengeEvent(p,ref);c.checkpoint_pending=true;
                    }
                if(HasWalkingSpellLesson(s.map_id))StartCharmsLesson(ref);
                // The ending's SpawnThingy beans fly the barrage (EndingActorTrigger above),
                // never the challenge emission, whose late t^2 drop is built for props and would leave them hanging.
                if(HasCastleRewards(s.map_id)&&!HasEndingScene(s.map_id)&&effect.enabled&&
                   std::ranges::any_of(s.beans,[&](const auto& bean){return bean.source_actor==ref;})){
                    if(!ChallengeActivated(p,ref)){
                        RememberChallengeEvent(p,ref);c.checkpoint_pending=true;
                        for(auto& bean:s.beans)if(bean.source_actor==ref){
                            if(!ThrowRetailSpawnerPickup(s,bean))  // quest_spawned_pickup_throw.inl
                                PrepareChallengeBeanEmission(bean,BeanSpawnerSource(bean,c.props),s.collision_triangles,&body);
                            bean.emission_time=0;
                        }
                    }else if(const auto repeat=SpawnRepeatPickup(s.beans,p,ref)){
                        // A spawner retriggered later (Dragbean3 by DragonDis2 and DragonDis4).
                        auto& bean=s.beans[*repeat];RememberChallengeEvent(p,bean.actor_reference);c.checkpoint_pending=true;
                        if(!ThrowRetailSpawnerPickup(s,bean))  // quest_spawned_pickup_throw.inl
                            PrepareChallengeBeanEmission(bean,BeanSpawnerSource(bean,c.props),s.collision_triangles,&body);
                        bean.emission_time=0;
                    }
                }
                for(auto& a:s.character_draws)if(a.actor_reference==ref&&!ChallengeActivated(p,ref)){
                    if(AsciiFold(a.class_name)=="tut1.tut1gnome"){
                        auto& motion=c.gnome_motion[ref];
                        if(effect.enabled&&gnome::Targetable(motion)){
                            a.enabled=true;c.gnome_active.insert(ref);(void)gnome::Activate(motion);
                            (void)TriggerPackGnome(s.gnome_pack,ref,s.last_player);  // waitforTrigger -> hide
                        }else c.gnome_active.erase(ref);
                    }else a.enabled=effect.enabled;
                    c.checkpoint_pending=true;
                }
                break;
            case MapEventKind::star_collected:break;
            case MapEventKind::stars_award:
                // Retail StarsTrigger house points, the one award path
                // on every map; a replay of a finished map 1 or 3 (completed_maps) pays nothing.
                if(StarsTriggerAwardsHousePoints(s.map_id)&&!(ExitStarsTrigger(s.map_id)&&(p.completed_maps&(1U<<s.map_id))!=0))
                    if(const auto points=StarsAwardHousePoints(c.graph,effect)){
                        const auto total=c.graph.star_count()+c.graph.carried_stars();
                        campaign::AddHousePoints(p.house_points,points,static_cast<std::uint32_t>(p.generation));
                        if(ref==ExitStarsTrigger(s.map_id))RememberChallengeEvent(p,ref);  // the exit pays no second time
                        c.checkpoint_pending=true;
                        HPVR_LOGI("[hpvr.quest.challenge] status=STARS_TRIGGER ref=%d stars=%u points=%u",ref,total,points);
                    }
                break;
            case MapEventKind::level_travel:
                // TriggerChangeLevel: leave through the shared exit once no
                // cutscene is playing (the completion check below).
                if(UsesSharedLevelExit(s.map_id)&&!c.exit_shown){c.complete=true;c.next_level=effect.asset_path;
                    HPVR_LOGI("[hpvr.quest.travel] status=TRIGGER_CHANGE_LEVEL ref=%d next=%s",ref,effect.asset_path.c_str());}
                break;
            // Emitted only after SetStoryBookInterludes(true) (rows 28 and 29).
            // Snapes_Office holds its book-16 relay: FEBook.EndGame (folio, credits, MAIN).
            case MapEventKind::story_book:
                if(HasEndingScene(s.map_id)&&s.ending.active)EndingStoryBook(s,ref,effect.asset_path);
                else if(!BeginStoryInterlude(s,ref,effect.asset_path))(void)c.graph.CompleteStoryBook(ref);  // no pages: never hold the exit
                break;
            }
        }
    }};
    reduce_effects();
    // Snapes_Office: CutScene2 replaces CutScene1, whose Harry track only waits for CutEnd.
    if(HasEndingScene(s.map_id)&&!c.pending_scenes.empty()&&s.intro_cutscene.playing&&CutsceneOnlyStuckWaits(s.intro_cutscene)){
        HPVR_LOGI("[hpvr.quest.ending] scene=%s replaced (stuck waits) by a pending scene",s.intro_cutscene.object_name.c_str());
        s.intro_cutscene.control_released=true;}
    if(!c.pending_scenes.empty()&&s.intro_cutscene.playing&&s.intro_cutscene.control_released&&
       !IsPreTrollMap(s.map_id)/* a touched Ron step waits for Ron's running step */){
        // Nick's exit keeps a sleeping background track after releasing Harry.
        // Do not make the next room wait for that decorative tail to finish.
        for(const auto& track:s.intro_cutscene.tracks)for(auto& actor:s.character_draws)
            if(actor.actor_reference==track.actor_reference&&AsciiFold(actor.class_name)=="harrypotter.nhnick"){
                if(!track.finished&&!s.scene_tail.actor)s.scene_tail=RemainingWalk(s.intro_cutscene,track);  // he drifts to NickEnd on his own
                if(actor.active_clip!="breathe"&&!track.moving){actor.active_clip="breathe";actor.animation_time=0;actor.animation_loop=true;}
            }
        s.intro_cutscene.playing=false;c.active_scene=0;c.checkpoint_pending=true;
        s.audio.StopDialogue();
    }
    const auto commit_authored=[&]{
        const auto player=s.last_player;const float yaw=s.last_yaw;
        s.last_player=c.checkpoint_gate.player;s.last_yaw=c.checkpoint_gate.yaw;
        SaveCheckpoint(true);c.authored_checkpoint_pending=false;c.checkpoint_gate.Reset();
        s.last_player=player;s.last_yaw=yaw;
    };
    if(!s.intro_cutscene.playing&&!c.pending_scenes.empty()){
        // The bank lists the waiting scene, so a restore plays it (CheckpointGate).
        if(c.authored_checkpoint_pending&&!s.restoring&&c.checkpoint_gate.CommitBeforeScene())commit_authored();
        const auto ref=c.pending_scenes.front();c.pending_scenes.erase(c.pending_scenes.begin());StartChallengeScene(ref);
    }
    if(s.lumos.active){  // reveal timers, delayed platform openings, gargoyle growls.
        const auto lumos_step=AdvanceLumosScene(s.lumos,step,s.character_draws);
        if(AdvancePeevesStub(s.lumos,step,c.graph))c.checkpoint_pending=true;
        for(const auto mover:lumos_step.start_movers)for(auto& d:s.doors)if(d.actor_reference==mover){
            d.motion.seconds=d.open_seconds;
            if(movers::Start(d.motion,true,d.looping&&d.loop_started)){d.completion_sent=false;d.hold=0;c.collision_dirty=true;c.checkpoint_pending=true;}
        }
        for(const auto& at:lumos_step.growls){
            const auto d=SubtractVector(at,s.last_player);const float distance=std::sqrt(DotVector(d,d));
            if(const auto sound=GameplayDialogueIndex(s.frontend.assets,std::string(lumos::kGargoyleGrowl)))
                (void)s.audio.PlayWorldEffect(*sound,std::clamp(1.2F/(1+distance*.25F),.15F,.9F));
        }
    }
    const bool posed_once=HPVR_PERF_SWITCH("cpu1",1)!=0;
    bool moved=false;std::vector<std::size_t> crushing,encroaching;std::size_t encroach_base=SIZE_MAX;
    std::array<float,3> base_velocity{};  // Base.Velocity of the mover Harry stands on
    if(!IsCutscenePlaying())mover_riders::puppet_ride_mover=-1;  // the next cutscene ride logs again
    for(std::size_t i=0;i<std::min(s.doors.size(),c.mover_triangles.size());++i){
        auto& d=s.doors[i];const auto old_pose=d.motion.pose;const auto old_grid=d.grid_offset;
        const bool released_cutscene_hold=d.cutscene_hold&&(!s.intro_cutscene.playing||d.tag!=CharmsCutsceneDoorTag(c.active_scene));
        if(released_cutscene_hold)d.cutscene_hold=false;
        auto old_transform=movers::BuildTransform(d.placement,old_pose);
        old_transform.translation=AddVector(old_transform.translation,old_grid);
        bool supported=false;
        if(posed_once&&i<s.mover_collision.bodies.size()){
            if(!s.jump.active&&!s.climb.active&&!IsCutscenePlaying())
                supported=StandsOnMover(s.mover_collision.bodies[i],d,c.mover_triangles[i],body,[&]{return GridUnderside(old_transform,c.mover_triangles[i])+.06F;});
        }else if(!s.jump.active&&!s.climb.active&&!IsCutscenePlaying()){
            const float foot=body[1]-kPlayerCapsuleHalfHeightMeters;
            // A grid block stands on the floor beside Harry: its underside is level with his feet but never carries him.
            const float underside=d.grid?GridUnderside(old_transform,c.mover_triangles[i])+.06F:-std::numeric_limits<float>::infinity();
            bool from_below=false;  // only a face that looks down is level with his feet
            for(const auto& t:c.mover_triangles[i]){
                auto world=t;
                for(unsigned j=0;j<3;++j)world.vertices[j]=movers::TransformPoint(old_transform,t.vertices[j]);
                if(!NormalizeVector(CrossVector(SubtractVector(world.vertices[1],world.vertices[0]),
                    SubtractVector(world.vertices[2],world.vertices[0])),&world.normal))continue;
                float floor=0;
                if(CollisionTriangleSupportHeightAtXZ(world,body[0],body[2],&floor)&&std::abs(floor-foot)<.06F&&world.vertices[0][1]>underside){
                    if(d.grid||world.normal[1]>0){supported=true;break;}
                    from_below=true;
                }
            }
            if(!supported&&from_below)supported=!InsideMover(PosedMoverTriangles(d,c.mover_triangles[i]),body);  // some tops are authored face down
        }
        movers::StepResult arrival;
        if(d.delay_pending>0){
            d.delay_pending=std::max(0.0F,d.delay_pending-step);
            if(d.delay_pending==0){d.motion.seconds=d.open_seconds;
                if(movers::Start(d.motion,true)){c.collision_dirty=true;c.checkpoint_pending=true;mover_cue(d,MoverCue::opening);}
                else if(!d.completion_sent){d.completion_sent=true;(void)c.graph.Signal(d.actor_reference);c.checkpoint_pending=true;}
            }
        }
        if(d.hold>0){
            d.hold=std::max(0.0F,d.hold-step);
            if(d.hold==0){d.motion.seconds=d.close_seconds;if(movers::Start(d.motion,false))mover_cue(d,MoverCue::closing);}
        }else if(!d.grid&&(!d.looping||d.loop_started))arrival=movers::Advance(d.motion,step);
        ObserveWorldMover(s.world_audio,d,arrival,s.last_player); // Opening/Opened/Closing/Closed
        if(d.motion.count>1){
            const float key=static_cast<float>(d.motion.current)+
                (static_cast<float>(d.motion.target)-static_cast<float>(d.motion.current))*d.motion.phase;
            d.phase=std::clamp(key/static_cast<float>(d.motion.count-1),0.0F,1.0F);
        }
        if(d.grid&&!d.grid_physics.retired&&!c.mover_triangles[i].empty()){
            const std::array<float,3> delta{d.grid_target[0]-d.grid_offset[0],0,d.grid_target[2]-d.grid_offset[2]};
            const float distance=std::hypot(delta[0],delta[2]);
            if(!d.grid_physics.initialized||!d.grid_physics.grounded||d.grid_physics.dynamic_support||distance>.00001F){
                const float frame_yaw=grid_motion::FrameYaw(d.placement.player_yaw);  // maps 17, 18 and 28 also start off-axis
                auto minimum=grid_motion::Yaw(movers::TransformPoint(old_transform,c.mover_triangles[i][0].vertices[0]),-frame_yaw);auto maximum=minimum;
                for(const auto& triangle:c.mover_triangles[i])for(const auto& vertex:triangle.vertices){
                    const auto point=grid_motion::Yaw(movers::TransformPoint(old_transform,vertex),-frame_yaw);
                    for(unsigned axis=0;axis<3;++axis){minimum[axis]=std::min(minimum[axis],point[axis]);maximum[axis]=std::max(maximum[axis],point[axis]);}
                }
                // One millimetre covers BSP/mesh rounding without lifting the
                // lower trim out of its authored recessed track.
                // on axis-aligned maps too (1, 7). Lev2_Inc_B GridMover2 is exactly as wide as
                // its trench, so both faces rest on the bevel toes and every push was BLOCKED; UE1 movers ignore BSP.
                for(const unsigned axis:{0U,2U}){minimum[axis]+=.001F;maximum[axis]-=.001F;}
                const auto horizontal=grid_motion::Yaw(distance>.00001F?ScaleVector(delta,std::min(1.0F,step*2.5F/distance)):std::array<float,3>{},-frame_yaw);
                const float lips=HasDungeonRuntime(s.map_id)?grid_motion::kDungeonLipMeters:0.0F;  // Lev3_Dungeon grooves
                auto physics=grid_motion::Advance(d.grid_physics,{minimum,maximum},horizontal,step,
                    s.collision_triangles,c.collision_base,d.collision_first,d.collision_count,0,frame_yaw,lips);
                // ME_StopWhenEncroach: the block shoves Harry along, or stops when he has no room.
                // It keeps its goal and goes on once he is out of the way (a failed mover step is tried again):
                // given up between two cells, it caught on the raised squares of map 28's corridor for good.
                if(const auto shove=IsCutscenePlaying()?std::nullopt:grid_motion::Shove({minimum,maximum},physics.offset,grid_motion::Yaw(body,-frame_yaw),
                    kPlayerCapsuleRadiusMeters,kPlayerCapsuleHalfHeightMeters)){
                    const auto push=grid_motion::Yaw(*shove,frame_yaw);
                    if(OverlapsCollisionWall(s.collision_triangles,AddVector(body,push))){physics.offset[0]=physics.offset[2]=0;physics.blocked=false;}
                    else {
                        s.last_player=AddVector(s.last_player,push);s.player_capsule=AddVector(s.player_capsule,push);
                        s.platform_transport=AddVector(s.platform_transport,push);body=AddVector(body,push);
                    }
                }
                d.grid_offset=AddVector(d.grid_offset,grid_motion::Yaw(physics.offset,frame_yaw));
                grid_motion::NoteStuck(d.grid_physics,physics.blocked,physics.offset,delta);
#ifdef HPVR_DEVELOPER_MAPS
                if(physics.blocked){  // bench: what stopped the block
                    const auto stop=grid_motion::Sweep(s.collision_triangles,{minimum,maximum},horizontal,d.collision_first,d.collision_count,false,frame_yaw,lips>0);
                    if(stop.found){const auto& t=s.collision_triangles[stop.triangle];
                        HPVR_LOGI("[hpvr.bench.grid] status=BLOCKED ref=%d move=%.3f,%.3f box=%.3f,%.3f,%.3f..%.3f,%.3f,%.3f moving=%d triangle=%.3f,%.3f,%.3f..%.3f,%.3f,%.3f normal=%.2f,%.2f,%.2f",
                            d.actor_reference,horizontal[0],horizontal[2],minimum[0],minimum[1],minimum[2],maximum[0],maximum[1],maximum[2],stop.triangle>=c.collision_base,
                            t.minimum[0],t.minimum[1],t.minimum[2],t.maximum[0],t.maximum[1],t.maximum[2],t.normal[0],t.normal[1],t.normal[2]);}
                }
#endif
                if(physics.blocked){d.grid_target=d.grid_offset;c.checkpoint_pending=true;}
                d.grid_target[1]=d.grid_offset[1];
                if(physics.left_support||physics.landed)c.checkpoint_pending=true;
                if(d.grid_physics.retired){d.grid_target=d.grid_offset;c.collision_dirty=true;c.checkpoint_pending=true;}
            }
        }
        const bool grid_arrived=d.grid&&!d.completion_sent&&d.grid_physics.finish_pending&&d.grid_physics.grounded&&
            std::hypot(d.grid_target[0]-d.grid_offset[0],d.grid_target[2]-d.grid_offset[2])<.001F;
        if(grid_arrived)d.grid_physics.finish_pending=false;
        if(arrival.finished&&!d.looping)mover_cue(d,d.opening?MoverCue::opened:MoverCue::closed);
        if((arrival.finished||grid_arrived||(d.looping&&arrival.arrivals))&&!d.completion_sent){
            d.completion_sent=true;(void)c.graph.Signal(d.actor_reference);c.checkpoint_pending=true;
        }
        if(arrival.finished&&IsPoundingMover(d)&&d.loop_started){
            if(d.opening){
                d.opening=false;d.hold=d.other_time;
                if(d.hold==0){d.motion.seconds=d.close_seconds;if(movers::Start(d.motion,false))mover_cue(d,MoverCue::closing);}
            }else{d.opening=true;d.delay_pending=std::max(d.stay_open,.001F);c.checkpoint_pending=true;}
        }
        // Keyed TriggerOpenTimed (quest_mover_route.inl): it rests open; a retrigger shuts it and it reopens.
        if(arrival.finished&&d.keyed_open_timed&&!d.opening){d.opening=true;d.motion.seconds=d.open_seconds;
            if(movers::Start(d.motion,true)){c.collision_dirty=true;c.checkpoint_pending=true;mover_cue(d,MoverCue::opening);}}
        if((arrival.finished||released_cutscene_hold)&&!d.cutscene_hold&&d.opening&&!d.keyed_open_timed&&d.initial_state.find("opentimed")!=std::string::npos){
            d.opening=false;d.hold=d.stay_open;
            if(d.hold==0){d.motion.seconds=d.close_seconds;if(movers::Start(d.motion,false))mover_cue(d,MoverCue::closing);}
        }
        const bool changed=d.motion.pose.offset_unreal!=old_pose.offset_unreal||
            d.motion.pose.rotation_units!=old_pose.rotation_units||d.grid_offset!=old_grid;moved|=changed;
        ObserveWorldMover(s.world_audio,d,{},s.last_player); // hears an OpenTimed auto-close
        if(changed&&!supported&&std::ranges::find(s.crush_movers,d.actor_reference)!=s.crush_movers.end())crushing.push_back(i);
        if(changed&&d.ignore_encroach)encroaching.push_back(i);
        if(supported)encroach_base=i;  // UE1 carries based actors, never encroaches them
        if(changed&&HasGroundsRuntime(s.map_id))TransportGroundsRiders(d,old_pose,c.mover_triangles[i],s.character_draws,s.intro_cutscene);
        if(changed&&!d.grid&&IsCutscenePlaying()&&!mover_riders::CarriesNavPoint(s.npcs,d.actor_reference)){
            auto after=movers::BuildTransform(d.placement,d.motion.pose);after.translation=AddVector(after.translation,d.grid_offset);
            if(const auto ride=mover_riders::CarryCutscenePuppet(old_transform,after,c.mover_triangles[i],s.character_draws,s.intro_cutscene,s.spell_targets)){
                body=AddVector(body,*ride);encroach_base=i;
                if(mover_riders::puppet_ride_mover!=d.actor_reference){mover_riders::puppet_ride_mover=d.actor_reference;  // one line per ride
                    HPVR_LOGI("[hpvr.quest.cutscene] status=PUPPET_RIDE mover=%d body=%.2f,%.2f,%.2f",d.actor_reference,body[0],body[1],body[2]);}
            }
        }
        if(supported&&changed){
            // Keep the same point on a platform through translation AND rotation.
            // Undo the previous pose, then apply the next pose to the foot point.
            auto foot=body;foot[1]-=kPlayerCapsuleHalfHeightMeters;
            auto old_local=movers::ToUnreal(movers::Yaw(SubtractVector(SubtractVector(foot,old_grid),d.placement.pivot_scene),-d.placement.player_yaw));
            for(unsigned axis=0;axis<3;++axis)old_local[axis]-=old_pose.offset_unreal[axis]*d.placement.meters_per_unit;
            const auto base_local=movers::InverseApply(movers::Rotation(movers::Add(d.placement.base_rotation_units,old_pose.rotation_units)),old_local);
            const auto base_point=AddVector(d.placement.pivot_scene,movers::Yaw(movers::FromUnreal(
                movers::Apply(movers::Rotation(d.placement.base_rotation_units),base_local)),d.placement.player_yaw));
            auto move=SubtractVector(MoverPoint(d,base_point),foot);float floor=0;
            const bool set_down=move[1]<0&&FixedFloorInDrop(s.collision_triangles,c.collision_base,foot,-move[1],&floor);
            if(set_down)move={0,std::min(0.F,floor-foot[1]),0};
            s.last_player=AddVector(s.last_player,move);
            s.player_capsule=AddVector(s.player_capsule,move);
            s.platform_transport=AddVector(s.platform_transport,move);
            body=AddVector(body,move);
            if(!set_down)base_velocity=mover_riders::MoverLocationVelocity(d,old_pose,old_grid,step);
        }
    }
    s.support_velocity=base_velocity;  // read by StartJump
    if(IsPreDungeonQuestMap(s.map_id)&&FollowSlaveMovers(s.doors,s.world_audio.attachments))moved=true;  // PeepHole rides Frame
    if(moved||c.collision_dirty)RebuildChallengeCollision();
    // ME_IgnoreWhenEncroach doors close through Harry instead of pushing him.
    if(!s.restoring&&(!encroaching.empty()||std::ranges::any_of(s.doors,&DoorDraw::encroach_ghost))&&
        UpdateEncroachGhosts(s.doors,c.mover_triangles,s.collision_triangles,encroaching,body,encroach_base))RebuildChallengeCollision();
    // A closing cage or a falling log pushes Harry aside or crushes him.
    if(!s.restoring&&s.death_time<0&&!IsCutscenePlaying())for(const auto i:crushing){
        const auto first=s.collision_triangles.begin()+std::ptrdiff_t(s.doors[i].collision_first);
        const std::vector<CollisionTriangle> own(first,first+std::ptrdiff_t(s.doors[i].collision_count));
        std::array<float,3> push{};const auto result=EncroachBody(own,s.collision_triangles,body,&push);
        if(result==Encroach::clear)continue;
        HPVR_LOGI("[hpvr.quest.mover] status=%s actor=%d",result==Encroach::pushed?"PUSHED_HARRY":"CRUSHED_HARRY",s.doors[i].actor_reference);
        if(result==Encroach::crushed){BeginChallengeDeath("MOVER_CRUSH");return;}
        s.last_player=AddVector(s.last_player,push);s.player_capsule=AddVector(s.player_capsule,push);
        s.platform_transport=AddVector(s.platform_transport,push);body=AddVector(body,push);
    }
    // A cutscene skip / broom restore fast-forwards silently, as
    // the stage-1 mover_cue and cutscene sound paths already do.
    if(s.restoring)s.world_audio.requests.clear();
    FollowWorldRiders(s.world_fx,s.world_audio,s.doors); // AttachTag emitters/loops follow movers
    (void)FollowMoverNavRiders(s.npcs,s.doors,s.intro_cutscene,HasGroundsRuntime(s.map_id)?nullptr:&s.character_draws); // AttachTag cutscene nav points follow movers; and the cast standing on them
    FlushWorldAudio(s.world_audio,s.doors,s.last_player,step,s.audio,c.graph);
    if(s.map_id==3||HasGroundsRuntime(s.map_id))UpdateCharmsPickupAttachments(s.charms,s.doors,s.beans);
    // LumosPlatform shimmers ride their AttachTag movers.
    SyncLumosPlatformEmitters(s.world_fx,s.lumos,s.doors);
    if(HasCharmsScene(s.map_id))UpdateCharmsPickupAttachments(s.charms,s.doors,s.beans);
    for(auto& a:s.character_draws){
        const auto cls=AsciiFold(a.class_name);auto feet=AddVector(a.base_origin,a.cutscene_offset);
        if(cls=="tut1.flipbarrel"&&c.barrel_time>0&&c.barrel_stage<4){
            auto target=c.barrel_route[c.barrel_stage];float floor=feet[1];
            if(FindPropGroundBelow(s.collision_triangles,AddVector(target,{0,1,0}),&floor))target[1]=floor;
            const auto delta=SubtractVector(target,feet);const float distance=std::sqrt(DotVector(delta,delta));
            if(distance<.08F){a.cutscene_offset=SubtractVector(target,a.base_origin);++c.barrel_stage;
                if(c.barrel_stage%2==0){c.barrel_time=0;a.active_clip="breathe";c.checkpoint_pending=true;}}
            else {const auto move=ScaleVector(delta,std::min(1.0F,step*4.0F/distance));a.cutscene_offset=AddVector(a.cutscene_offset,move);a.desired_yaw=std::atan2(delta[0],delta[2]);}
        }
        if(cls=="tut1.tut1gnome"&&a.enabled&&!IsCutscenePlaying()&&!PreDungeonOwnsGnome(s.predungeon,a.actor_reference)&&
           !PreDungeonOwnsGnome(s.gnome_pack.run,a.actor_reference)){
            const auto ref=a.actor_reference;auto& motion=c.gnome_motion[ref];
            auto d=SubtractVector(body,feet);d[1]=0;const float distance=std::hypot(d[0],d[2]);
            const auto duration=[&](const char* name){const auto clip=a.clips.find(name);return clip==a.clips.end()?1.0F:clip->second.duration;};
            const gnome::Timings timings{duration("runattack"),duration("knockback"),duration("downdizzy")};
            auto origin=feet;origin[1]+=gnome::kCollisionHalfHeightMeters;
            const bool active=c.gnome_active.contains(ref)&&gnome::Targetable(motion);
            const bool visible=active&&gnome::CanSee(s.collision_triangles,origin,body);
            const bool waiting=gnome::Presentation(motion).chasing&&!visible;
            const auto before=motion.phase;
            const auto pose=gnome::Advance(motion,waiting?0:step,timings,distance<gnome::kDizzyProximityMeters);
            if(IsPreDungeonQuestMap(s.map_id)&&!s.restoring)PlayPreDungeonGnomeSound(PreDungeonGnomeCue(s.predungeon,ref,PreDungeonDefeatedCue(before,motion.phase)),feet);  // stunned dazed1-3
            else if(!s.restoring)PlayPreDungeonGnomeSound(PreDungeonGnomeCue(s.gnome_pack.run,ref,PreDungeonDefeatedCue(before,motion.phase)),feet);
            a.active_clip=pose.clip;a.animation_time=pose.clip_seconds;a.animation_loop=pose.loop;
            a.collision_disabled=!pose.targetable;
            if(pose.completed){
                (void)c.graph.Signal(ref);RememberChallengeEvent(p,ref);c.checkpoint_pending=true;
                HPVR_LOGI("[hpvr.quest.challenge.gnome] ref=%d status=STUNNED visible=1 completion=SENT",ref);
            }
            if(pose.chasing&&active){
                if(visible){
                    a.desired_yaw=std::atan2(d[0],d[2]);
                    if(distance>gnome::kCollisionRadiusMeters+kPlayerCapsuleRadiusMeters){
                        const auto requested=ScaleVector(d,std::min(1.0F,step*gnome::kRunSpeedMetersPerSecond/distance));
                        const auto next=MoveChallengeGnome(s.collision_triangles,feet,requested);
                        a.cutscene_offset=SubtractVector(next,a.base_origin);
                        if(std::hypot(next[0]-feet[0],next[2]-feet[2])<.0001F){a.active_clip="breathe";a.animation_loop=true;}
                    }else if(c.hurt_time==0){
                        p.health-=std::min(p.health,campaign_flow::HealthLoss(gnome::kContactDamage));
                        c.hurt_time=1.2F;s.health_flash_time=1;c.checkpoint_pending=true;
                        if(p.health==0){BeginChallengeDeath("GNOME_CONTACT");return;}
                    }
                }else {a.active_clip="breathe";a.animation_loop=true;}
            }
        }
    }
    if(s.map_id==kHogwartsReturnMapId){
        auto eye=body;eye[1]+=kPlayerEyeHeightMeters;
        for(const auto& actor:s.character_draws)if(actor.actor_reference==s.hogwarts_return.metadata.peeves_actor)
            eye[1]-=(actor.collision_min_y+actor.collision_max_y)*.5F-actor.base_origin[1];
        float yaw=s.last_yaw;
        if(IsCutscenePlaying())for(const auto& actor:s.character_draws)if(actor.player)yaw=actor.yaw+kTau*.5F;
        ApproachReturnPeevesCamera(s.hogwarts_return,eye,yaw,step);
        const auto battle=AdvanceReturnPeeves(s.hogwarts_return,s.character_draws,c.graph,step,body);
        // hub4Peeves PlaySound(snd, SLOT_Talk): a new line cuts the playing one.
        if(!s.hogwarts_return.voice.empty())if(const auto audio=GameplayDialogueIndex(s.frontend.assets,s.hogwarts_return.voice))
            (void)s.audio.PlayWorldEffectFrom(*audio,1.F,{s.hogwarts_return.metadata.peeves_actor,effect_mix::Slot::talk});
        unsigned damage=battle.contact_damage;
        for(auto& apple:s.hogwarts_return.apples)damage+=peeves::AdvanceApple(apple,step,
            s.collision_triangles,body,kPlayerCapsuleRadiusMeters,kPlayerCapsuleHalfHeightMeters,9.5F);
        if(damage){
            p.health=p.health>damage?p.health-damage:0;
            s.health_flash_time=1;
            if(p.health==0){BeginChallengeDeath("PEEVES_ATTACK");return;}
        }
    }
    // Lev3_Lumos arena Peeves (peeves::Battle; voices, apples and contact as on map 4).
    if(s.lumos_peeves_loaded){
        const auto battle=AdvanceLumosArenaPeeves(s.lumos_peeves,s.character_draws,c.graph,step,body);
        if(battle.presentation.completed)c.checkpoint_pending=true;
        if(!s.lumos_peeves.voice.empty())if(const auto audio=GameplayDialogueIndex(s.frontend.assets,s.lumos_peeves.voice))
            (void)s.audio.PlayWorldEffectFrom(*audio,1.F,{s.lumos_peeves.metadata.peeves_actor,effect_mix::Slot::talk});
        unsigned damage=battle.contact_damage;
        for(auto& apple:s.lumos_peeves.apples)damage+=peeves::AdvanceApple(apple,step,
            s.collision_triangles,body,kPlayerCapsuleRadiusMeters,kPlayerCapsuleHalfHeightMeters,9.5F);
        if(damage&&!IsCutscenePlaying()){
            p.health=p.health>damage?p.health-damage:0;
            s.health_flash_time=1;
            if(p.health==0){BeginChallengeDeath("PEEVES_ATTACK");return;}
        }
    }
    for(std::size_t i=0;i<s.character_draws.size();++i)(void)s.spell_targets.SetSceneOffset(i,s.character_draws[i].cutscene_offset);
    if(s.map_id==kHogwartsReturnMapId&&!IsCutscenePlaying()){
        const auto duel=AdvanceReturnDuel(s.return_duel,s.character_draws,c.graph,step,s.collision_triangles,body);
        const auto sound=[&](const char* name){if(const auto i=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*i,.85F);};
        if(duel.thrown)sound("Malfoy_throws");
        if(duel.picked_up)sound("MAL_candy_pickup");
        if(duel.landed)sound("MAL_candy_hits_floor");
        if(duel.exploded)sound("MAL_candy_explodes");
        if(duel.damage){p.health=p.health>duel.damage?p.health-duel.damage:0;s.health_flash_time=1;
            if(!p.health){(void)malfoy::Lose(s.return_duel.motion);BeginChallengeDeath("MALFOY_CRACKER");return;}}
    }
    if(s.projectile.flying){
        for(const auto& actor:s.character_draws)if(actor.actor_reference==c.impact_actor&&
            (AsciiFold(actor.class_name)=="tut1.tut1gnome"||AsciiFold(actor.class_name)=="hog2.snail"||AsciiFold(actor.class_name)=="hog2.doxie1"||
             (s.map_id==kHogwartsReturnMapId&&actor.actor_reference==s.hogwarts_return.metadata.peeves_actor)||
             (s.lumos_peeves_loaded&&actor.actor_reference==s.lumos_peeves.metadata.peeves_actor)||
             (HasFire1Runtime(s.map_id)&&s.fire1.level.Targetable(actor.actor_reference)))){  // rolling boulders, crabs
            if(!actor.enabled||actor.collision_disabled){c.impact_actor=0;s.projectile.flying=false;break;}
            const auto current=AddVector(s.projectile.origin,ScaleVector(s.projectile.direction,s.projectile.distance_m));
            auto destination=AddVector(actor.collision_center,actor.cutscene_offset);
            destination[1]=(actor.collision_min_y+actor.collision_max_y)*.5F+actor.cutscene_offset[1];
            s.projectile.terminal_distance_m=RetargetProjectile(s.projectile.origin,s.projectile.direction,
                s.projectile.distance_m,destination);
            const float length=s.projectile.terminal_distance_m-s.projectile.distance_m;
            const float obstruction=block_volumes::RayDistance(s.block_volumes,current,s.projectile.direction,BasicRayDistance(s.collision_triangles,current,s.projectile.direction));
            if(obstruction+.025F<length){s.projectile.terminal_distance_m=s.projectile.distance_m+obstruction;c.impact_actor=0;}
            break;
        }
    }
    if(s.projectile.flying){
        const auto current=AddVector(s.projectile.origin,ScaleVector(s.projectile.direction,s.projectile.distance_m));
        const float obstruction=block_volumes::RayDistance(s.block_volumes,current,s.projectile.direction,BasicRayDistance(s.collision_triangles,current,s.projectile.direction));
        if(obstruction+.025F<s.projectile.terminal_distance_m-s.projectile.distance_m){
            s.projectile.terminal_distance_m=s.projectile.distance_m+obstruction;c.impact_actor=0;
        }
        // spelllumas flies 170 uu/s with homing and dies after 3.3 s; other spells keep their speed.
        s.projectile.distance_m=AdvanceLumosProjectile(s.lumos,s.projectile,step,&c.impact_actor);
        if(s.projectile.distance_m>=s.projectile.terminal_distance_m){
            s.projectile.flying=false;s.projectile.impacting=true;s.projectile.impact_seconds=0;
            s.projectile.impact_position=AddVector(s.projectile.origin,ScaleVector(s.projectile.direction,s.projectile.terminal_distance_m));
#ifdef HPVR_DEVELOPER_MAPS
            BenchLogImpact(c.impact_actor,SpellAbsorbedBy(c.spell_absorbers,c.impact_actor)?"ABSORBED":c.impact_actor?"HIT":"MISS");
#endif
            if(SpellAbsorbedBy(c.spell_absorbers,c.impact_actor))c.impact_actor=0;  // Knight.TakeSpellEffect: no effect, no hit sound
            s.projectile.hit_effects=c.impact_actor!=0;  // a miss or an absorbed bolt only Explode()s: no hit burst
            if(c.impact_actor){
                if(std::ranges::any_of(s.doors,[&](const auto& door){return door.actor_reference==c.impact_actor&&door.grid;}))
                    grid_push::RememberImpact(c.grid_hit_positions,c.impact_actor,s.projectile.impact_position);
                // Creature director first; a consumed hit skips the generic path.
                // One owner per hit: the generic branch would play a second PlaySpellHit with impact_actor 0.
                if(ApplyCreatureSpell(c.impact_actor,s.projectile.spell,body)){s.audio.PlaySpellHit();c.impact_actor=0;}
                // FireSeedPlant / boulder / FireCrab Flipendo (not graph nodes).
                else if(s.projectile.spell==GestureSpell::Flipendo&&HitFire1Actor(s,c.impact_actor,body)){s.audio.PlaySpellHit();c.impact_actor=0;}
                else{
                if(s.projectile.spell==GestureSpell::Incendio)(void)HandleIncendioSpell(s,c.impact_actor);
                if(HasTrollChase(s.map_id)&&IsTrollSpellReference(c.impact_actor))s.troll.pending_spells.push_back(c.impact_actor);
                if(HasFinaleRuntime(s.map_id))(void)FinaleSpellHit(s.finale,c.graph,c.impact_actor,s.projectile.spell==GestureSpell::Flipendo);
                (void)c.graph.Spell(c.impact_actor);s.audio.PlaySpellHit();c.impact_actor=0;
                }
            }
        }
    }else if(s.projectile.impacting){s.projectile.impact_seconds+=step;if(s.projectile.impact_seconds>=kFlipendoImpactSeconds)s.projectile.impacting=false;}
    // Arrival/impact can enqueue another authored action in the same frame.
    // Save only after those reducers have materialized their world state; ME2
    // also persists any bounded queue that must continue on the next frame.
    reduce_effects();
    c.grid_hit_positions.clear();
    if(!c.graph.healthy()){
        s.frontend.ShowError("CHALLENGE EVENT ERROR - CHECKPOINT PRESERVED");
        s.front_anchor_valid=false;s.audio.StopDialogue();c.checkpoint_pending=false;
        HPVR_LOGE("[hpvr.quest.challenge] event_graph=FAILED save=UNCHANGED");return;
    }
    // Only the level entrance and original SavePoint events create checkpoints.
    // Collectibles, movers, damage and elapsed time never move the respawn point.
    // ...and never while a released scene still owns part of the cast (CheckpointGate).
    if(c.authored_checkpoint_pending&&!s.restoring&&!IsCutscenePlaying()&&!s.jump.active&&!s.climb.active&&
       c.checkpoint_gate.Ready(s.intro_cutscene.playing,step,s.last_player,s.last_yaw))commit_authored();
    c.checkpoint_pending=false;
    if(s.map_id==kHogwartsReturnMapId&&c.complete&&!s.intro_cutscene.playing){SaveCheckpoint(true);RequestLevelTravel({});}
    if(s.map_id==1&&c.complete&&!s.intro_cutscene.playing)RequestBroomTravel();
    if(UsesSharedLevelExit(s.map_id)&&c.complete&&!s.intro_cutscene.playing&&!s.frontend.story_interlude)RequestLevelTravel(c.next_level);  // an open story book first
}
