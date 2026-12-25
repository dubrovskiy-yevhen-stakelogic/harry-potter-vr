// owned-data verification of the Lev2_HogFront_3 cook (campaign id 10). Included by
// quest_prepare_assets.cpp inside its anonymous namespace; runs only with --verify on a map-10
// file. It rebuilds the runtime metadata the Quest loader builds (same calls, same order as
// QuestScene::LoadFromOwnedData) and checks it against the profile.
void VerifyHogFront3(const fs::path& root,const QuestMapDescriptor& map,PreparedGeometry& candidate){
    const auto package=root/map.package_path;
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(package);
    hogfront3::Profile profile;
    if(!InspectHogFront3(census,profile))throw std::runtime_error("hogfront3 profile: "+profile.error);
    if(profile.harry!=map.harry_actor)throw std::runtime_error("hogfront3 Harry differs from the campaign row");
    hpvr_hp1_player_start_report start{};
    if(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
        throw std::runtime_error("hogfront3 player start is invalid");
    const float yaw=start.rotation_units[1]*kTau/65536;
    GridVisualRestoreStats grids;
    if(!RestorePreparedGridVisuals(candidate,root,package,census,&grids))throw std::runtime_error("hogfront3 grid visuals rejected");
    const auto gnomes=RestorePreparedGnomeClips(candidate,root);
    if(!gnomes.valid||gnomes.actors!=0)throw std::runtime_error("hogfront3 gnome clips rejected");
    const auto dark=hpvr::wand::repair_hp1_bsp_dark_lightmaps(package,kMaximumTriangles,candidate.decoded_lightmaps,
        candidate.lightmap_width,candidate.lightmap_height,candidate.lightmaps);
    const auto orientation=RestorePreparedPropOrientations(candidate);
    if(dark.status!=hpvr::wand::Hp1ProfileStatus::ok||!orientation.valid)throw std::runtime_error("hogfront3 lighting or prop orientation rejected");
    std::cout<<"PREPARED_HOGFRONT3_RUNTIME=PASS dark_lights="<<dark.dark_light_actor_count<<" oriented_props="<<orientation.props<<'\n';

    // Same loader sequence as the scene: challenge, grounds-lite, fences, scripts, dead-scene drop, emotes.
    ChallengeRuntime challenge;GroundsRuntime grounds;
    if(!LoadChallengeMetadata(census,start,yaw,challenge,map.counts.challenge_scenes,true,UsesSharedLevelExit(map.id),UsesRetailDispatcherDelays(map.id)))
        throw std::runtime_error("hogfront3 scenes or event graph incomplete");
    BindMoverAuthoring(candidate.doors,census);
    if(!LoadGroundsMetadata(census,start,yaw,candidate.characters,candidate.collision,grounds,map.counts,map.harry_actor))
        throw std::runtime_error("hogfront3 patrols rejected by the grounds loader");
    grounds.slide_blocked=true; // as QuestScene::LoadFromOwnedData sets it for row 10
    if(const auto error=CheckGroundsPauseClips(grounds,candidate.characters);!error.empty())throw std::runtime_error("hogfront3 "+error);
    auto collision=candidate.collision;unsigned fences=0,boxes=0;
    if(!AppendBlockAllFences(census,start,yaw,collision,&fences,&boxes)||fences!=kHogFront3BlockAll)
        throw std::runtime_error("hogfront3 fences rejected: "+std::to_string(fences));
    BindGroundsScripts(challenge,census);
    if(!DropHogFront3DeadScene(challenge,profile))throw std::runtime_error("hogfront3 dead CutScene2 not dropped");
    const auto emotes=BindHogFront3Emotes(challenge,census,candidate.characters);
    // baseChar CutMoveTo GroundSpeed and CutDoTalk start/end clips for Neville and McGonagall.
    const auto paced=BindHogFront3CutsceneCast(challenge,census,candidate.characters,map.harry_actor);
    {
        const auto& opening=challenge.scenes.at(profile.opening.actor);
        const auto track=[&](std::int32_t ref){return std::ranges::find(opening.tracks,ref,&CutsceneTrack::actor_reference);};
        const auto neville=track(profile.neville),mcgonagall=track(profile.mcgonagall);
        if(paced!=2||neville==opening.tracks.end()||mcgonagall==opening.tracks.end()||
           std::abs(neville->walk_speed-80*kMetersPerUnrealUnit)>1e-4F||std::abs(mcgonagall->walk_speed-80*kMetersPerUnrealUnit)>1e-4F||
           neville->cut_talk_start_clip!="trans2talk"||neville->cut_talk_end_clip!="transfromtalk"||neville->talk_clip!="talknegative"||neville->idle_clip!="look")
            throw std::runtime_error("hogfront3 CutScene1 cast pace or CutDoTalk clips not bound (paced="+std::to_string(paced)+")");
        std::cout<<"HOGFRONT3_CUTSCENE_CAST paced="<<paced<<" neville_talk="<<neville->cut_talk_start_clip<<">"<<neville->talk_clip<<">"<<neville->cut_talk_end_clip
            <<" mcgonagall_talk="<<(mcgonagall->cut_talk_start_clip.empty()?"-":mcgonagall->cut_talk_start_clip)<<">"<<mcgonagall->talk_clip<<'\n';
    }
    if(!ValidateHogFront3Layout(challenge,grounds,candidate.doors.size(),map.harry_actor))throw std::runtime_error("hogfront3 layout differs");
    std::cout<<"PREPARED_HOGFRONT3_LAYOUT=PASS scenes="<<challenge.scenes.size()<<" movers="<<candidate.doors.size()
        <<" walkers="<<grounds.walkers.size()<<" points="<<grounds.points.size()<<" fences="<<fences<<" box_fences="<<boxes
        <<" fence_triangles="<<collision.size()-candidate.collision.size()<<" emotes="<<emotes<<'\n';

    // Cast: every live cutscene actor is drawn; report authored clips the mesh lacks.
    std::set<std::int32_t> drawn;for(const auto& c:candidate.characters)drawn.insert(c.actor_reference);
    for(const auto ref:{profile.neville,profile.mcgonagall,profile.prefect,profile.guard})
        if(!drawn.contains(ref))throw std::runtime_error("hogfront3 cast actor not drawn: "+std::to_string(ref));
    unsigned missing_clips=0;
    for(const auto& [ref,scene]:challenge.scenes){
        std::set<std::string> cues,waits;
        for(const auto& track:scene.tracks){
            const auto actor=std::ranges::find(candidate.characters,track.actor_reference,&CharacterDraw::actor_reference);
            if(!track.camera&&track.actor_reference&&track.actor_reference!=map.harry_actor&&actor==candidate.characters.end())
                throw std::runtime_error("hogfront3 scene cast missing: "+scene.object_name+" actor="+std::to_string(track.actor_reference));
            for(const auto& line:track.commands){
                const auto split=line.find(' ');const auto op=AsciiFold(line.substr(0,split));
                const auto arg=split==std::string::npos?std::string{}:dialogue::CueKey(line.substr(split+1));
                if(op=="cue")cues.insert(arg);if(op=="waitfor")waits.insert(arg);
                if(op=="animate"&&actor!=candidate.characters.end()&&!actor->clips.contains(arg)){
                    ++missing_clips;std::cout<<"HOGFRONT3_MISSING_CLIP scene="<<scene.object_name<<" actor="<<track.actor_reference<<" clip="<<arg<<'\n';}
            }
        }
        // CutEnd is raised by the interpreter itself when the scene releases Harry.
        for(const auto& wait:waits)if(wait!="cutend"&&!cues.contains(wait))throw std::runtime_error("hogfront3 wait has no cue: "+scene.object_name+" "+wait);
    }
    const auto mcgonagall=std::ranges::find(candidate.characters,profile.mcgonagall,&CharacterDraw::actor_reference);
    if(emotes==0||!mcgonagall->clips.contains("talk_neg"))throw std::runtime_error("hogfront3 McGonagall Emotes[TALKNEG] clip not bound");
    // Every placed HProps decoration is drawn: 15 BushSprite01, 12 Flower2,
    // 11 TreeSprite01, 5 FirTree and the DragonBush topiary (DrawScale 2) = 44.
    {
        std::map<std::string,unsigned> placed,drawn_props;
        for(const auto& a:census.actors){const auto cls=AsciiFold(a.qualified_class_name);if(cls.starts_with("hprops."))++placed[cls];}
        for(const auto& p:candidate.challenge_props)if(p.name.starts_with("hprops."))++drawn_props[p.name];
        std::string missing;unsigned total=0;
        for(const auto& [cls,n]:placed){total+=n;if(drawn_props[cls]!=n)missing+=" "+cls+"="+std::to_string(drawn_props[cls])+"/"+std::to_string(n);}
        // Retail collision: 11 TreeSprite01, 7 BushSprite01 and DragonBush0 serialize bBlockPlayers;
        // the 12 Flower2, 5 FirTree and 8 other bushes are walk-through (cook: one 12-sided cylinder each).
        unsigned blockers=0;
        for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name).starts_with("hprops.")&&AuthoredPropBlocker(a))++blockers;
        std::cout<<"HOGFRONT3_PROPS placed="<<total<<" classes="<<placed.size()<<" blockers="<<blockers<<(missing.empty()?" missing=none":" missing="+missing)<<'\n';
        if(!missing.empty()||total!=kHogFront3Props)throw std::runtime_error("hogfront3 decorations not all drawn:"+missing);
        if(!UsesAuthoredPropBlocking(map.id)||blockers!=kHogFront3PropBlockers)throw std::runtime_error("hogfront3 authored prop blockers differ: "+std::to_string(blockers));
    }
    // Rewards: HF3 places none.
    const auto chests=std::ranges::count_if(candidate.challenge_props,[](const auto& p){return chest::IsChest(p.name);});
    if(chests!=0||!candidate.beans.empty())throw std::runtime_error("hogfront3 places no chest or bean");

    // Prefect CutSlytherin2: bFollowPatrolPoints from load, PP4 (3 s) -> PP6 (7 s) -> PP7 (7 s) with PauseAnim lookaround.
    auto graph=challenge.graph;auto patrol=grounds;auto cast=candidate.characters;
    const auto prefect=std::ranges::find(patrol.walkers,profile.prefect,&GroundsWalker::actor);
    if(prefect==patrol.walkers.end()||!prefect->active)throw std::runtime_error("hogfront3 prefect does not patrol from load");
    std::set<std::int32_t> visited;unsigned look_frames=0;
    const auto drawn_prefect=std::ranges::find(cast,profile.prefect,&CharacterDraw::actor_reference);
    for(unsigned frame=0;frame<90*90;++frame){
        const auto target=prefect->target;
        (void)AdvanceGrounds(patrol,cast,graph,collision,{1000,1000,1000},1.F/90,false,0);
        if(prefect->target!=target)visited.insert(target);
        if(drawn_prefect->active_clip=="lookaround")++look_frames;
        (void)graph.Advance(1.F/90);(void)graph.DrainEffects();
    }
    std::cout<<"HOGFRONT3_PREFECT points_visited="<<visited.size()<<" lookaround_seconds="<<look_frames/90<<'\n';
    if(visited.size()<kHogFront3PatrolPoints||look_frames<90*10)throw std::runtime_error("hogfront3 prefect patrol loop or pause incomplete");
    auto restored=patrol;
    if(!RestoreGrounds(restored,SaveGrounds(patrol))||SaveGrounds(restored)!=SaveGrounds(patrol))throw std::runtime_error("hogfront3 checkpoint round trip failed");

    // Exit: CutScene3 Changelevel lev2_fire2 -> row 11 via RequestLevelTravel.
    const auto* next=FindQuestMapByStem(profile.exit_stem);
    if(profile.exit_stem!=map.next_stem||!next||next->id!=11)throw std::runtime_error("hogfront3 exit does not lead to campaign row 11");
    // Spawn: a new game starts at harry0 (#244), not the stale PlayerStart1, and the CutScene1
    // Harry track starts there (StartChallengeScene puts the player track at last_player).
    const auto spawn=PlacedHarrySpawn(profile,candidate.characters,yaw);
    const auto harry_census=std::ranges::find(census.actors,map.harry_actor,&hpvr::wand::Hp1ActorVisual::actor_reference);
    if(!spawn.valid||harry_census==census.actors.end())throw std::runtime_error("hogfront3 placed Harry spawn unresolved");
    const auto placed=ActorLocalPosition(*harry_census,start,yaw);
    if(std::hypot(spawn.feet[0]-placed[0],spawn.feet[2]-placed[2])>1)throw std::runtime_error("hogfront3 spawn is not at harry0");
    const auto& opening=challenge.scenes.at(profile.opening.actor);
    const auto harry_track=std::ranges::find(opening.tracks,map.harry_actor,&CutsceneTrack::actor_reference);
    if(harry_track==opening.tracks.end())throw std::runtime_error("hogfront3 CutScene1 has no Harry track");
    std::vector<std::array<float,3>> walk{spawn.feet};std::string route;
    for(const auto& line:harry_track->commands){
        const auto split=line.find(' ');
        if(split==std::string::npos||AsciiFold(line.substr(0,split))!="moveto")continue;
        const auto arg=AsciiFold(line.substr(split+1));
        const auto loc=std::ranges::find_if(opening.locations,[&](const auto& l){return AsciiFold(l.alias)==arg;});
        if(loc==opening.locations.end())throw std::runtime_error("hogfront3 CutScene1 Moveto target missing: "+arg);
        walk.push_back(loc->position);route+=(route.empty()?"":">")+arg;
    }
    if(walk.size()<3)throw std::runtime_error("hogfront3 CutScene1 Harry walk is not HPpath1 -> HPLOC");
    const auto first_leg=[&](const std::array<float,3>& from){return std::hypot(walk[1][0]-from[0],walk[1][2]-from[2]);};
    if(first_leg(spawn.feet)>=first_leg({0,0,0}))throw std::runtime_error("hogfront3 spawn is not closer to HPpath1 than PlayerStart1");
    // Walk the captured Harry along the Moveto legs (2 cm steps, 1.46 m/s) with the runtime's trigger rule.
    auto walk_challenge=challenge;std::vector<std::int32_t> touched;std::vector<MapEventEffect> walk_effects;float walk_metres=0;
    for(auto& zone:walk_challenge.spatial)zone.inside=false;
    for(std::size_t leg=1;leg<walk.size();++leg){
        auto delta=SubtractVector(walk[leg],walk[leg-1]);delta[1]=0;const float length=std::hypot(delta[0],delta[2]);
        for(float t=0;t<=length;t+=.02F){
            auto feet=AddVector(walk[leg-1],ScaleVector(delta,length>0?t/length:0));float floor=feet[1];
            if(FindPropGroundBelow(collision,AddVector(feet,{0,1,0}),&floor))feet[1]=floor;
            (void)TouchCapturedHarryTriggers(walk_challenge,AddVector(feet,{0,kPlayerCapsuleHalfHeightMeters,0}),&touched);
            (void)walk_challenge.graph.Advance(.02F/1.46F);
            for(auto& e:walk_challenge.graph.DrainEffects())walk_effects.push_back(std::move(e));
        }
        walk_metres+=length;
    }
    (void)walk_challenge.graph.Advance(5);for(auto& e:walk_challenge.graph.DrainEffects())walk_effects.push_back(std::move(e));
    std::string touched_names;bool music=false;
    for(const auto ref:touched)for(const auto& z:walk_challenge.spatial)if(z.reference==ref){
        touched_names+=(touched_names.empty()?"":",")+z.name+"("+z.event+")";music|=AsciiFold(z.event)==profile.music_event_tag;}
    unsigned gates_open=0;auto doors=candidate.doors;
    for(const auto& gate:profile.chasegate){
        if(std::ranges::none_of(walk_effects,[&](const auto& e){return e.kind==MapEventKind::mover_trigger&&e.actor_reference==gate.actor;}))continue;
        auto door=std::ranges::find(doors,gate.actor,&DoorDraw::actor_reference);
        if(door==doors.end())continue;
        door->opening=true;door->motion.seconds=door->open_seconds;
        if(!movers::Start(door->motion,true))continue;
        (void)movers::Advance(door->motion,door->open_seconds+.1F);if(door->motion.current==1)++gates_open;
    }
    std::cout<<"HOGFRONT3_INTRO_WALK spawn_from=harry0 route="<<route<<" metres="<<walk_metres<<" touched="<<touched_names
        <<" music="<<(music?profile.music_event_tag:"none")<<" chasegate_key1="<<gates_open<<'\n';
    if(!music||gates_open!=profile.chasegate.size())throw std::runtime_error("hogfront3 CutScene1 walk does not fire MU1 and open the chasegate");
    if(std::ranges::any_of(walk_effects,[](const auto& e){return e.kind==MapEventKind::level_travel;}))
        throw std::runtime_error("hogfront3 CutScene1 walk reaches the level exit");

    std::cout<<"PREPARED_HOGFRONT3=PASS exit="<<profile.exit_stem<<" next_map="<<next->id<<" dead_scene="<<profile.dead_guard.name
        <<" missing_clips="<<missing_clips<<'\n';
}
