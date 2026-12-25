// Lev2_RemChase (Remembrall chase) scene data. Included by
// quest_scene.cpp after quest_broom_scene.inl; the chase reuses BroomRuntime
// for flight, the mounted avatar and cutscene playback.

// A script-assigned HProps mesh drawn at a runtime position: vertices
// in mesh space (scene axes, metres), appended after the HUD bake.
struct RemChaseVisual { std::uint32_t first=0,count=0; };
// ThrownRemembrall.PostBeginPlay Mesh=HProps.RememberallMesh; Bludger.PostBeginPlay
// Mesh=HProps.QuidditchBludgerMesh (neither is serialized on the map actor).
inline constexpr std::string_view kRemembrallMeshName="RememberAllMesh",kBludgerMeshName="QuidditchBludgerMesh";
// QuidditchPawn ParticleTrail/ExplosionFX of ThrownRemembrall (Quaffle_FX) and
// Bludger (Bludger_Explo); ids no map actor uses.
inline constexpr std::int32_t kRemChaseTrailFx=-909001,kRemChaseExplosionFx=-909002;
inline constexpr std::string_view kRemChaseTrailClass="hpparticle.quaffle_fx",kRemChaseExplosionClass="hpparticle.bludger_explo";
bool LoadRemChaseVisual(const std::filesystem::path& root,std::string_view mesh_name,std::vector<GpuVertex>& vertices,
    std::vector<std::uint8_t>& pixels,std::uint32_t& layers,RemChaseVisual& output){
    const auto package=root/"system/HProps.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    if(table.status!=wand::Hp1ProfileStatus::ok)return false;
    const auto mesh_export=std::ranges::find_if(table.exports,[&](const auto& e){
        return !e.object_path.empty()&&AsciiFold(e.object_path.back())==AsciiFold(std::string(mesh_name))&&
            AsciiFold(e.qualified_class_name).ends_with("mesh");});
    if(mesh_export==table.exports.end())return false;
    LoadedStaticMesh mesh;
    if(!LoadStaticMesh(package.string(),mesh_export->reference,layers,&mesh)||mesh.vertices.empty()||
       layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
    output={static_cast<std::uint32_t>(vertices.size()),static_cast<std::uint32_t>(mesh.vertices.size())};
    for(const auto& v:mesh.vertices)vertices.push_back({{v.position_m[0],v.position_m[1],v.position_m[2]},
        {v.texture_uv[0],v.texture_uv[1]},{0,0},layers+v.texture_layer,v.polygon_flags,0,0x00a0a0a0U});
    pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());layers+=mesh.report.texture_layer_count;
    return true;
}

struct RemChaseRuntime {
    remchase::Metadata metadata;
    remchase::Chase chase;
    remchase::SceneFrame frame;
    bool loaded=false,flight_started=false,win_started=false,travel_requested=false;
    std::string next_stem;
    std::array<float,3> previous_body{};
    bool previous_valid=false;
    // Written by ResolveRemChaseMovement / UpdateFrontEnd, consumed per tick.
    bool wall_hit=false,action_pressed=false;
    float wall_speed=0;
    // Set by ResolveBroomMovement for a BSP contact that is not a flat ceiling.
    bool bsp_wall_contact=false;
    // retail-fidelity presentation: the QuidHud popup key on screen
    // (folded, empty = none), the cutscene FadeIn/FadeOut layer and the runtime meshes of
    // the ThrownRemembrall and the Bludger mines (appended after the HUD bake).
    std::string popup;
    double clock=0;
    RemChaseVisual remembrall_mesh,bludger_mesh;
    bool explosion_fx=false,trail_fx=false;
};

// Campaign-table predicate (row flag kMapRemembrallChase).
[[nodiscard]] constexpr bool IsRemChaseMap(unsigned map_id){return IsRemembrallChase(map_id);}

// Parses the chase and synthesises the broom lesson fields that the map-2
// flight, avatar and scene code read (speeds, player role, scene tags).
// A won chase: "REMCHASE_WORLD 1 WON <stem>". Retail: the Win cutscene's ChangeLevel travels, and
// HPConsole saves the slot on the first tick of the next level (SaveSelectedSlot), so after the win the slot
// never holds the chase again. The port records the win and a LOAD resumes at this exit (summary, then the
// next map, whose arrival autosave is the retail one).
constexpr std::string_view kRemChaseWonPrefix="REMCHASE_WORLD 1 WON ";
std::string RemChaseWonStem(std::string_view world){
    if(!world.starts_with(kRemChaseWonPrefix))return {};
    std::string stem(world.substr(kRemChaseWonPrefix.size()));
    const bool clean=!stem.empty()&&stem.size()<64&&std::ranges::all_of(stem,[](char c){
        return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';});
    return clean?stem:std::string{};
}

bool LoadRemChaseRuntime(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,
    float yaw,RemChaseRuntime& output,BroomRuntime& broom){
    RemChaseRuntime next;next.metadata=remchase::ParseMetadata(census);
    if(!next.metadata.valid){HPVR_LOGE("[hpvr.quest.remchase] metadata=REJECTED reason=%s",next.metadata.error.c_str());return false;}
    next.frame.origin_m={start.position_m[0],start.position_m[1],start.position_m[2]};next.frame.yaw=yaw;
    next.chase=remchase::StartChase(next.metadata);next.loaded=true;
    // Presentation resources loaded earlier in LoadScene (FX, meshes).
    next.remembrall_mesh=output.remembrall_mesh;next.bludger_mesh=output.bludger_mesh;
    next.explosion_fx=output.explosion_fx;next.trail_fx=output.trail_fx;
    BroomRuntime flight;auto& lesson=flight.lesson;const auto& m=next.metadata;
    lesson.valid=true;lesson.player_reference=m.player_reference;lesson.referee_reference=m.referee_reference;
    lesson.teacher_reference=m.draco_reference;
    lesson.scenes_by_tag={{"intro",m.intro_scene},{"win",m.win_scene}};
    lesson.normal_speed_unreal=m.tuning.harry_normal_speed;lesson.boost_speed_unreal=m.tuning.harry_boost_speed;
    lesson.pitch_up_degrees=60;lesson.pitch_down_degrees=60;lesson.first_path=1;
    HPVR_LOGI("[hpvr.quest.remchase] metadata=OK path_uu=%.0f points=%zu blockers=%zu arrows=%zu",
        m.draco_main.length,m.draco_main.points.size(),m.blockers.blockers.size(),m.arrows.size());
    output=std::move(next);broom=std::move(flight);
    return true;
}

// Registers the script-spawned particle classes before the atlas is built.
void RegisterRemChaseFx(world_fx::World& fx,const std::filesystem::path& data_root,RemChaseRuntime& rc){
    std::filesystem::path package=data_root/"system/HPParticle.u";
    if(!std::filesystem::exists(package))package=data_root/"System/HPParticle.u";
    rc.explosion_fx=world_fx::AddClassSpawner(fx,package,kRemChaseExplosionClass,kRemChaseExplosionFx);
    rc.trail_fx=world_fx::AddClassEmitter(fx,package,kRemChaseTrailClass,kRemChaseTrailFx);
    HPVR_LOGI("[hpvr.quest.remchase.fx] explosion=%s trail=%s",rc.explosion_fx?"READY":"MISSING",rc.trail_fx?"READY":"MISSING");
}

// Cutscene `Trigger <tag>` routing; true when the chase consumed the tag.
bool RemChaseCutsceneTrigger(RemChaseRuntime& rc,const std::string& tag){
    return rc.loaded&&remchase::OnCutsceneTrigger(rc.chase,rc.metadata,tag);
}
