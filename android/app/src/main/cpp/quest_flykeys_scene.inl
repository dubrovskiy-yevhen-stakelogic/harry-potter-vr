// Lev5_FlyKeys (Winged Keys) scene data. Included by
// quest_scene.cpp after quest_remchase_scene.inl; the mini-game reuses the
// map-9 broom-map mode (BroomRuntime flight, mounted avatar, cutscene playback
// through StartBroomScene) and adds the key referee, the AngryKey swarms, the
// VR hand catch and the Exitdoors unlock.

struct FlyKeysRuntime {
    flykeys::Metadata metadata;
    flykeys::Game game;
    flykeys::SceneFrame frame;
    bool loaded=false,flight_started=false,win_started=false,fail_started=false,travel_requested=false;
    std::string next_stem;
    unsigned start_health=100;  // travelled health (percent), restored after a death
    std::array<float,3> previous_body{};
    bool previous_valid=false;
    // Written by ResolveFlyKeysMovement / UpdateFrontEnd / UpdateBasicCast,
    // consumed per tick.
    bool wall_hit=false,action_pressed=false;
    float wall_speed=0;
    bool bsp_wall_contact=false;
    std::array<float,3> head_forward_scene{0,0,-1};
    // Scene-space hands: [0] the wand hand (UpdateBasicCast), [1] the free hand
    // (UpdateFlyKeysHands; xr_vulkan_smoke.cpp has no off-hand pose action yet).
    std::array<std::array<float,3>,2> hand_position{};
    std::array<bool,2> hand_valid{},hand_held{},hand_was_held{},hand_pressed{};
    float hands_age=1.0e9F;  // seconds since any hand pose arrived
    unsigned bludger_hits=0;
};

// The campaign row (developer preview until shipped) owns the id.
[[nodiscard]] constexpr bool IsFlyKeysMap(unsigned map_id){return map_id==flykeys::kFlyKeysMapId&&IsSupportedQuestMap(map_id);}

// Parses the mini-game and synthesises the broom lesson fields that the map-2
// flight, avatar and scene code read (speeds, player role, scene tags).
bool LoadFlyKeysRuntime(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,
    float yaw,FlyKeysRuntime& output,BroomRuntime& broom){
    FlyKeysRuntime next;next.metadata=flykeys::ParseMetadata(census);
    if(!next.metadata.valid){HPVR_LOGE("[hpvr.quest.flykeys] metadata=REJECTED reason=%s",next.metadata.error.c_str());return false;}
    next.frame.origin_m={start.position_m[0],start.position_m[1],start.position_m[2]};next.frame.yaw=yaw;
    next.game=flykeys::StartGame(next.metadata);next.loaded=true;
    BroomRuntime flight;auto& lesson=flight.lesson;const auto& m=next.metadata;
    lesson.valid=true;lesson.player_reference=m.player_reference;lesson.referee_reference=m.referee_reference;
    lesson.teacher_reference=m.key_reference;
    lesson.scenes_by_tag={{"intro",m.intro_scene},{"fail",m.fail_scene},{"win",m.win_scene}};
    lesson.normal_speed_unreal=m.tuning.harry_normal_speed;lesson.boost_speed_unreal=m.tuning.harry_boost_speed;
    lesson.pitch_up_degrees=60;lesson.pitch_down_degrees=60;lesson.first_path=1;
    HPVR_LOGI("[hpvr.quest.flykeys] metadata=OK key_path_uu=%.0f points=%zu angry=%zu doors=%zu blockers=%zu",
        m.key_path.length,m.key_path.points.size(),m.angry_keys.size(),m.exit_doors.size(),m.blockers.blockers.size());
    output=std::move(next);broom=std::move(flight);
    return true;
}

// Cutscene `Trigger <tag>` routing; true when the mini-game consumed the tag.
// ExitDoors is observed (door unlock) but still reaches the map-event graph.
bool FlyKeysCutsceneTrigger(FlyKeysRuntime& rt,const std::string& tag){
    return rt.loaded&&flykeys::OnCutsceneTrigger(rt.game,rt.metadata,tag);
}

// The pawns' ParticleTrail emitters (badkeys swarms on the AngryKeys,
// Snitch_FX on the FlyingKey) join the generic world effects, so the shared
// ParticleFX renderer draws them; AdvanceFlyKeys moves each to its pawn.
// Call after LoadSceneWorldFx and before the atlas is appended.
std::size_t AppendFlyKeysTrails(world_fx::World& world,const std::filesystem::path& data_root,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    if(census.status!=wand::Hp1ProfileStatus::ok)return 0;
    std::filesystem::path package=data_root/"system/HPParticle.u";
    if(!std::filesystem::exists(package))package=data_root/"System/HPParticle.u";
    if(!std::filesystem::exists(package))return 0;
    std::vector<std::string> wanted;for(const auto& t:flykeys::kParticleTrails)wanted.emplace_back(t.particle_class);
    const auto defaults=particle_fx::LoadClassDefaults(package,wanted);
    particle_fx::Frame frame;frame.origin_m={start.position_m[0],start.position_m[1],start.position_m[2]};
    frame.yaw=yaw;frame.meters_per_unit=kMetersPerUnrealUnit;
    std::size_t added=0;
    for(const auto& actor:census.actors){
        const auto trail=flykeys::ParticleTrailFor(AsciiFold(actor.qualified_class_name));
        if(trail.empty()||actor.actor_reference<=0||world.emitter_by_reference.contains(actor.actor_reference)||
           world.emitters.size()>=particle_fx::kMaximumFxEmitters)continue;
        const auto found=defaults.classes.find(trail);if(found==defaults.classes.end())continue;
        auto params=particle_fx::ResolveParams(found->second);
        // badkeys authors ParticlesPerSec (Base 0, Rand 5): UE1 rolls Base+Rand*FRand per
        // emission, the stateless renderer reads Base only, so use the expected rate.
        params.particles_per_sec.base+=.5F*params.particles_per_sec.rand;params.particles_per_sec.rand=0;
        auto emitter=particle_fx::MakeEmitter(params,frame,
            {actor.location_unreal.x,actor.location_unreal.y,actor.location_unreal.z},{0,0,0},actor.actor_reference);
        emitter.class_name=std::string(trail);
        world.emitter_by_reference[actor.actor_reference]=world.emitters.size();
        world.emitters.push_back(std::move(emitter));++added;
    }
    HPVR_LOGI("[hpvr.quest.flykeys.trails] emitters=%zu classes=%zu",added,defaults.classes.size());
    return added;
}

// The FlyingKey's AmbientGlow 200 is lit by RelightStyledActors like every other actor's.
