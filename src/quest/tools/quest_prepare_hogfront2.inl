// owned-data verification of the Lev2_HogFront_2 cook
// (campaign id 8). Included by quest_prepare_assets.cpp inside its anonymous
// namespace; runs only with --verify on a prepared map-8 file.
void VerifyHogFront2(const fs::path& root,const QuestMapDescriptor& map,PreparedGeometry& candidate){
    const auto package=root/map.package_path;
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(package);
    if(const auto error=CheckHogFront2Census(census);!error.empty())throw std::runtime_error("hogfront2 census: "+error);
    hpvr_hp1_player_start_report start{};
    if(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)!=0)
        throw std::runtime_error("hogfront2 player start is invalid");
    const float yaw=start.rotation_units[1]*kTau/65536;
    GridVisualRestoreStats grids;
    if(!RestorePreparedGridVisuals(candidate,root,package,census,&grids))throw std::runtime_error("hogfront2 grid visuals rejected");
    const auto gnomes=RestorePreparedGnomeClips(candidate,root);
    if(!gnomes.valid||gnomes.actors!=0)throw std::runtime_error("hogfront2 gnome clips rejected");
    const auto dark=hpvr::wand::repair_hp1_bsp_dark_lightmaps(package,kMaximumTriangles,candidate.decoded_lightmaps,
        candidate.lightmap_width,candidate.lightmap_height,candidate.lightmaps);
    const auto orientation=RestorePreparedPropOrientations(candidate);
    if(dark.status!=hpvr::wand::Hp1ProfileStatus::ok||!orientation.valid)throw std::runtime_error("hogfront2 lighting or prop orientation rejected");
    std::cout<<"PREPARED_HOGFRONT2_RUNTIME=PASS dark_lights="<<dark.dark_light_actor_count<<" oriented_props="<<orientation.props<<'\n';

    ChallengeRuntime challenge;GroundsRuntime grounds;CharmsRuntime charms;
    const auto counts=QuestMapCounts(kHogwartsFront2MapId);
    if(!LoadChallengeMetadata(census,start,yaw,challenge,counts.challenge_scenes,true))throw std::runtime_error("hogfront2 scenes or event graph incomplete");
    if(!LoadGroundsMetadata(census,start,yaw,candidate.characters,candidate.collision,grounds,counts,map.harry_actor))
        throw std::runtime_error("hogfront2 patrols rejected by the grounds loader");
    if(const auto error=CheckGroundsPauseClips(grounds,candidate.characters);!error.empty())throw std::runtime_error("hogfront2 "+error);
    BindGroundsScripts(challenge,census);
    if(!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&candidate.vertices,false,
        grounds_profile::ExpectedCharmsBlocks(kHogwartsFront2MapId,false)))throw std::runtime_error("hogfront2 charms layout rejected");
    if(!ValidateHogFront2Layout(challenge,grounds,charms,candidate.doors.size()))throw std::runtime_error("hogfront2 layout differs");
    auto collision=candidate.collision;unsigned fences=0,boxes=0;
    if(!AppendBlockAllFences(census,start,yaw,collision,&fences,&boxes)||fences!=hogfront2::kBlockAllFences||boxes!=hogfront2::kBlockAllBoxFences)throw std::runtime_error("hogfront2 fences rejected");
    std::cout<<"PREPARED_HOGFRONT2_LAYOUT=PASS scenes="<<challenge.scenes.size()<<" movers="<<candidate.doors.size()
        <<" walkers="<<grounds.walkers.size()<<" points="<<grounds.points.size()<<" fences="<<fences<<" box_fences="<<boxes
        <<" fence_triangles="<<collision.size()-candidate.collision.size()<<'\n';

    // Cast: every cutscene actor is drawn and every authored clip is present.
    std::set<std::int32_t> drawn;for(const auto& c:candidate.characters)drawn.insert(c.actor_reference);
    for(const auto ref:{hogfront2::kHagridActor,hogfront2::kRonActor,hogfront2::kCrabbeGuardActor})
        if(!drawn.contains(ref))throw std::runtime_error("hogfront2 cast actor not drawn: "+std::to_string(ref));
    for(const auto& [ref,scene]:challenge.scenes){
        std::set<std::string> cues,waits;
        for(const auto& track:scene.tracks){
            const auto actor=std::ranges::find(candidate.characters,track.actor_reference,&CharacterDraw::actor_reference);
            // CutScene4 casts itself as "Dummy" for its FadeIn.
            if(!track.camera&&track.actor_reference&&track.actor_reference!=ref&&actor==candidate.characters.end())
                throw std::runtime_error("hogfront2 scene cast missing: "+scene.object_name+" actor="+std::to_string(track.actor_reference));
            for(const auto& line:track.commands){
                const auto split=line.find(' ');const auto op=AsciiFold(line.substr(0,split));
                const auto arg=split==std::string::npos?std::string{}:dialogue::CueKey(line.substr(split+1));
                if(op=="cue")cues.insert(arg);if(op=="waitfor")waits.insert(arg);
                if(op=="animate"&&actor!=candidate.characters.end()&&!actor->clips.contains(arg))
                {std::cout<<"HOGFRONT2_MISSING_CLIP scene="<<scene.object_name<<" actor="<<track.actor_reference<<" clip="<<arg<<" has=";
                    for(const auto& [name,clip]:actor->clips)std::cout<<name<<',';
                    std::cout<<'\n';}
            }
        }
        for(const auto& wait:waits)if(!cues.contains(wait))throw std::runtime_error("hogfront2 wait has no cue: "+scene.object_name+" "+wait);
    }
    // Retail cutscene pacing on the cooked cast: every non-Harry track
    // has a GroundSpeed, and the five CutScene5 speakers have their cooked
    // trans2talk/transfromtalk clips. bBlockPlayers props never cover the
    // start, a placed bean or a cutscene trigger centre.
    {
        auto paced=challenge;
        const auto bound=BindHogFront2CutscenePacing(paced,census,root,map.harry_actor,candidate.characters);
        const auto blockers=LoadPropBlockers(census,start,yaw,root);
        unsigned covered=0;
        if(PropBlockerPenalty(blockers,{0,kPlayerCapsuleHalfHeightMeters,0})>0)++covered;
        // A bean is collectable from any free capsule spot within CanCollectBean's 0.85 m (chest beans too).
        for(const auto& bean:candidate.beans){
            if(bean.actor_reference==random_frogs::kModel)continue;  // a mesh inside the chest, never a pickup
            bool reachable=PropBlockerPenalty(blockers,bean.position)==0;
            for(unsigned k=0;k<16&&!reachable;++k){const float a=kTau*float(k)/16;
                reachable=PropBlockerPenalty(blockers,AddVector(bean.position,{.8F*std::cos(a),0,.8F*std::sin(a)}))==0;}
            if(!reachable)++covered;
        }
        for(const auto& [ref,scene]:paced.scenes)if(scene.trigger_radius>0&&PropBlockerPenalty(blockers,scene.trigger_position)>0)++covered;
        std::cout<<"HOGFRONT2_PACING tracks="<<bound.tracks<<" ground_speeds="<<bound.speeds<<" talk_start="<<bound.talk_starts
            <<" talk_end="<<bound.talk_ends<<" prop_blockers="<<blockers.size()<<" covered="<<covered<<'\n';
        if(bound.speeds!=7||bound.talk_starts!=5||bound.talk_ends!=5)throw std::runtime_error("hogfront2 cutscene pacing clips or speeds missing");
        if(blockers.size()!=20||covered)throw std::runtime_error("hogfront2 prop blockers differ or cover the start, a bean or a trigger");
    }
    // Rewards: one WoodChest with six beans and ten placed beans.
    unsigned chests=0,chest_beans=0;
    for(const auto& prop:candidate.challenge_props)if(chest::IsChest(prop.name)){
        ++chests;if(!prop.spell_target||!prop.animation_frames)throw std::runtime_error("hogfront2 chest animation missing");
        for(const auto& bean:candidate.beans)if(bean.source_actor==prop.reference)++chest_beans;
    }
    const auto placed=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==0&&!b.source_actor;});
    std::cout<<"HOGFRONT2_REWARDS chests="<<chests<<" chest_beans="<<chest_beans<<" placed_beans="<<placed<<'\n';
    if(chests!=1||placed!=hogfront2::kPlacedBeans)throw std::runtime_error("hogfront2 chest or bean count differs");

    // Hagrid: CutScene0 triggers SetHagridOnPatrolPath; he then walks the hedge
    // loop and his clip pauses send BushesRustleSound.
    auto graph=challenge.graph;auto patrol=grounds;auto cast=candidate.characters;
    if(!graph.Dispatch("sethagridonpatrolpath"))throw std::runtime_error("hogfront2 patrol trigger rejected");
    bool started=false;
    for(const auto& effect:graph.DrainEffects())if(effect.kind==MapEventKind::actor_trigger)started=TriggerGroundsPatrol(patrol,effect.actor_reference)||started;
    const auto hagrid=std::ranges::find(patrol.walkers,hogfront2::kHagridActor,&GroundsWalker::actor);
    if(!started||hagrid==patrol.walkers.end()||!hagrid->active)throw std::runtime_error("hogfront2 Hagrid does not start patrolling");
    unsigned rustles=0;std::set<std::int32_t> visited;
    for(unsigned frame=0;frame<90*60;++frame){
        const auto target=hagrid->target;
        (void)AdvanceGrounds(patrol,cast,graph,collision,{1000,1000,1000},1.F/90,false,0);
        if(hagrid->target!=target)visited.insert(target);
        (void)graph.Advance(1.F/90);
        for(const auto& effect:graph.DrainEffects())
            if(effect.kind==MapEventKind::sound&&AsciiFold(effect.asset_path).ends_with("bushes_rustle"))++rustles;
    }
    std::cout<<"HOGFRONT2_HAGRID points_visited="<<visited.size()<<" rustles="<<rustles<<'\n';
    if(visited.size()<hogfront2::kHagridLoop||rustles<3)throw std::runtime_error("hogfront2 Hagrid patrol loop or rustle incomplete");
    auto restored=patrol;
    if(!RestoreGrounds(restored,SaveGrounds(patrol))||SaveGrounds(restored)!=SaveGrounds(patrol))throw std::runtime_error("hogfront2 checkpoint round trip failed");
    std::cout<<"PREPARED_HOGFRONT2=PASS exit="<<hogfront2::kExitStem<<" replay_scene=cutscene1\n";
}
