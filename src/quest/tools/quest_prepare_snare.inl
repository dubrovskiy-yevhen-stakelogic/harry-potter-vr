// PREPARED_SNARE: read-back checks for the Lev5_Snare
// developer-preview cook (campaign row 25). Included by quest_prepare_assets.cpp
// at file scope, after the scene sources. It builds the runtime the Quest
// loader builds from this cook and the owned level (LoadChallengeMetadata +
// LoadSnareScene, the same calls as QuestScene::LoadMap) and plays the room
// through in scene metres: CutScene0's triggers, Incendio on the kid heads
// through the scene targets, EndCutScene -> Dispatcher0 -> CutScene2 and its
// ChangeLevel to campaign row 26.
#include <iostream>

namespace hpvr::quest {
namespace {
namespace fs=std::filesystem;

void VerifyPreparedSnare(const fs::path& root,const QuestMapDescriptor& map,PreparedGeometry& candidate){
    const auto fail=[](const std::string& why){throw std::runtime_error("Lev5_Snare: "+why);};
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map.package_path);
    if(census.status!=hpvr::wand::Hp1ProfileStatus::ok)fail("census");
    hpvr_hp1_player_start_report start{};
    if(hpvr_hp1_load_player_start_utf8((root/map.package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
        fail("player start is invalid");
    const float yaw=start.rotation_units[1]*kTau/65536;
    ChallengeRuntime challenge;
    if(!LoadChallengeMetadata(census,start,yaw,challenge,map.counts.challenge_scenes,false,UsesSharedLevelExit(map.id),UsesRetailDispatcherDelays(map.id)))
        fail("scenes or event graph are incomplete");
    SnareSceneRuntime snare;std::string error;
    if(!LoadSnareScene(root,census,start,yaw,snare,&error))fail("room director: "+error);
    BindSnareSceneClips(snare,candidate.characters);
    const auto initial_room=snare.room;  // what the runtime's initial_snare restores into
    const auto& report=snare.report;
    if(report.snares!=5||report.kids!=2||report.blockers!=4||report.movers!=2||!report.owned_rig||report.kid_heads!=2)
        fail("room census differs: snares="+std::to_string(report.snares)+" kids="+std::to_string(report.kids)+
            " walls="+std::to_string(report.blockers)+" movers="+std::to_string(report.movers));
    // Cooked cast: every room actor is a draw with the clips the adapter pins.
    unsigned snare_draws=0,kid_draws=0;
    for(const auto& a:candidate.characters){
        const auto cls=AsciiFold(a.class_name);
        if(cls=="hog2.devilssnarenew"){++snare_draws;
            for(const auto* clip:{"grow","retract"})if(!a.clips.contains(clip))fail("snare clip missing: "+std::string(clip));}
        if(cls=="hog2.sausagerollkidonastick"){++kid_draws;
            for(const auto* clip:{"idle1","idle2","idle3","idle4","idle5","idle6"})if(!a.clips.contains(clip))fail("kid clip missing: "+std::string(clip));}
        if(cls=="hog2.devilssnarenew"||cls=="hog2.sausagerollkidonastick")if(!snare.room.Owns(a.actor_reference))fail("draw not owned by the room");
    }
    const auto has_cast=[&](std::string_view object){return std::ranges::any_of(candidate.characters,[&](const auto& a){return AsciiFold(a.object_name)==object;});};
    if(snare_draws!=5||kid_draws!=2||!has_cast("ron0")||!has_cast("hermione0")||!has_cast("cutharry0")||!has_cast("cutharry1")||!has_cast("harry0"))
        fail("cooked cast differs");
    // The cutscene clips the cast plays: CutHarry1 falls in 'fall' (CutWalkAnim/CutIdleAnim),
    // the walkers 'run' (CutWalkAnim), Ron's `Animate sighofrelief` in CutScene2.
    const auto has_clip=[&](std::string_view object,const char* clip){return std::ranges::any_of(candidate.characters,[&](const auto& a){
        return AsciiFold(a.object_name)==object&&a.clips.contains(clip);});};
    if(!has_clip("cutharry1","fall")||!has_clip("cutharry0","run")||!has_clip("ron0","run")||!has_clip("hermione0","run")||!has_clip("ron0","sighofrelief"))
        fail("cutscene cast clips missing");
    const auto cast_binding=BindSnareCutsceneCast(challenge,census,candidate.characters,campaign::CensusHarryActor(census));
    // Retail baseChar CutMovingTo: horizontal Moveto at GroundSpeed for every double (no AirSpeed/PHYS_Falling path).
    if(cast_binding.tracks<4)fail("cutscene cast binding (Cut*Anim, baseChar GroundSpeed Moveto) differs");
    // MoveBlockAlls movers are cooked doors (their brushes sink with the walls).
    unsigned mover_doors=0;
    for(const auto& m:snare.room.movers())mover_doors+=std::ranges::any_of(candidate.doors,[&](const auto& d){return d.actor_reference==m.config.actor;})?1U:0U;
    if(mover_doors!=2)fail("MoveBlockAlls movers are not cooked doors");
    // Exit: CutScene2 ChangeLevel -> row 26 through the shared RequestLevelTravel.
    std::string exit_line;std::int32_t exit_scene=0;
    for(const auto& [ref,scene]:challenge.scenes)for(const auto& track:scene.tracks)for(const auto& line:track.commands)
        if(AsciiFold(line).starts_with("changelevel ")){exit_line=line.substr(12);exit_scene=ref;}
    const auto* next=campaign::TravelTarget(map,QuestLevelStem(exit_line));
    if(!next||next->id!=26||QuestLevelStem(exit_line)!=map.next_stem||snare.room.exit_stem()!=map.next_stem)fail("exit does not travel to row 26");
    const auto intro=std::ranges::find_if(challenge.scenes,[](const auto& s){return s.second.object_name=="cutscene0"&&s.second.play_on_load;});
    if(intro==challenge.scenes.end())fail("CutScene0 is not the level-load scene");
    // Playthrough in scene metres: Harry in the pen, the graph routing the
    // CutScene0 lines, Incendio through SnareRoomSceneTargets once a second.
    auto graph=challenge.graph;auto& room=snare.room;
    const auto pen=snare.frame.ToScene({192,560,-434});
    snare.context=MakeCreatureContext(snare.frame,pen,AddVector(pen,{0,.9F,0}),false,0);
    unsigned routed=0;
    const auto route=[&](std::vector<std::int32_t>* scenes){
        for(const auto& e:graph.DrainEffects()){
            if(e.kind==MapEventKind::actor_trigger||e.kind==MapEventKind::mover_trigger)routed+=room.TriggerActor(e.actor_reference,snare.context)?1U:0U;
            if(e.kind==MapEventKind::cutscene_start&&scenes)scenes->push_back(e.actor_reference);
        }
    };
    for(const auto* tag:{"DevilsSnareNew","SnareEncounter","TriggerChangeActorProps"}){if(!graph.Dispatch(tag))fail(std::string("dispatch ")+tag);route(nullptr);}
    if(routed!=7||!room.encounter().active||!room.PenClosed())fail("CutScene0 triggers do not reach the room");
    {   // Level-start checkpoint (after CutScene0) restored into the freshly loaded room.
        auto fresh=initial_room;const auto start=room.Serialize();
        if(!fresh.Restore(start)||fresh.Serialize()!=start||
           !std::ranges::all_of(fresh.snares().snares(),[](const auto& s){return s.active&&s.state==creature_sys::SnareNewState::Growing;}))
            fail("level-start checkpoint does not restore the active snares");
    }
    const auto pushed=SnarePenPush(snare,snare.frame.ToScene({192,535,-434}));
    if(DotVector(pushed,pushed)<1e-6F)fail("the closed pen does not push Harry back");
    const auto view=SnareRoomEncounterView(snare.frame,room);
    if(std::abs(view.target_range_m-1024*kMetersPerUnrealUnit)>1e-3F)fail("encounter trace is not 1024 uu");
    std::vector<std::int32_t> scenes;float damage=0;unsigned casts=0,kid_hits=0;std::string checkpoint;
    for(int tick=0;tick<90*240&&std::ranges::find(scenes,exit_scene)==scenes.end();++tick){
        room.Advance(1.F/90,snare.context);(void)graph.Advance(1.F/90);
        if(tick%90==0&&tick>90*20)for(const auto& t:SnareRoomSceneTargets(snare.frame,room)){
            const auto d=SubtractVector(t.position,pen);
            if(!t.targetable||std::sqrt(DotVector(d,d))>view.target_range_m)continue;
            if(room.ApplySpell(t.actor,creature_sys::Spell::Incendio,snare.context)){++casts;
                kid_hits+=std::ranges::any_of(room.kids().kids(),[&](const auto& k){return k.config.actor==t.actor;})?1U:0U;}
            break;
        }
        const auto actions=TranslateCreatureEffects(snare.frame,room.DrainEffects());
        damage+=actions.damage;
        for(const auto& event:actions.events)(void)graph.Dispatch(event);
        route(&scenes);
        if(checkpoint.empty()&&kid_hits>=5){
            checkpoint=room.Serialize();auto copy=initial_room;
            if(!copy.Restore(checkpoint)||copy.Serialize()!=checkpoint)fail("checkpoint round trip");
        }
    }
    if(!room.complete()||std::ranges::find(scenes,exit_scene)==scenes.end())fail("freeing both kids does not start the exit cutscene");
    if(damage<=0)fail("the snares never reach Harry in the pen");
    std::cout<<"PREPARED_SNARE=PASS scenes="<<challenge.scenes.size()<<" snares="<<report.snares<<" kids="<<report.kids
        <<" walls="<<report.blockers<<" wall_movers="<<mover_doors<<" owned_rig="<<report.owned_rig<<" kid_heads="<<report.kid_heads
        <<" routed="<<routed<<" casts="<<casts<<" kid_hits="<<kid_hits<<" damage="<<damage
        <<" exit_scene="<<exit_scene<<" exit="<<QuestLevelStem(exit_line)<<" next_row="<<next->id
        <<" checkpoint_bytes="<<checkpoint.size()<<" movers="<<candidate.doors.size()
        <<" cast_tracks="<<cast_binding.tracks<<" class_speed="<<cast_binding.class_speed<<'\n';
}

}  // namespace
}  // namespace hpvr::quest
