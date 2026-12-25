// Immutable outdoor-scene fixes. Sky triangles retain the owned room's UVs and
// become eye-relative directions; no extra draw pass or dynamic light is needed.
constexpr std::uint32_t kBroomSkyFlag=0x08000000U;

// Rows whose SkyZoneInfo room is drawn around the eye while their PF_FakeBackdrop
// windows become invisible (UE1 renders the sky zone through those windows).
// 6, 7, 9, 11, 12 and 22 drew their backdrop windows as ordinary
// textured walls: each window's own UVs showed as rectangular sky seams.
constexpr bool UsesEyeRelativeSky(unsigned map_id){
    return map_id==2||map_id==3||HasGroundsRuntime(map_id)||HasQuidditchMatch(map_id)||
           map_id==6||map_id==7||map_id==9||map_id==11||map_id==12||map_id==22||
           map_id==28;  // Lev5_Final: a lit riverrock room behind the cave windows
}

bool RestoreBroomSky(const std::filesystem::path& map,
                     const wand::Hp1BspTopology& topology,
                     const wand::Hp1ActorVisualCensus& actors,
                     wand::Hp1TexturedBspScene& scene) {
    static_cast<void>(map);
    const auto sky=std::ranges::find_if(actors.actors,[](const auto& actor){
        return AsciiFold(actor.qualified_class_name)=="engine.skyzoneinfo" && actor.location_serialized;});
    if(sky==actors.actors.end())return false;
    const auto zone=std::ranges::find(topology.zone_actor_references,sky->actor_reference);
    if(zone==topology.zone_actor_references.end())return false;
    const auto sky_zone=static_cast<unsigned>(zone-topology.zone_actor_references.begin());
    const std::array<float,3> origin{sky->location_unreal.y*kMetersPerUnrealUnit,
        sky->location_unreal.z*kMetersPerUnrealUnit,-sky->location_unreal.x*kMetersPerUnrealUnit};
    std::size_t sky_vertices=0,backdrop_vertices=0;
    std::set<std::uint32_t> sky_layers;
    for(auto& vertex:scene.vertices) {
        if(vertex.node_index>=topology.nodes.size())return false;
        const auto& node=topology.nodes[vertex.node_index];
        if(node.zone_indices[1]==sky_zone) {
            if(vertex.texture_layer==0 || (vertex.polygon_flags&kBroomSkyFlag))return false;
            vertex.position_m.x-=origin[0];vertex.position_m.y-=origin[1];vertex.position_m.z-=origin[2];
            vertex.polygon_flags=(vertex.polygon_flags&~(1U|128U))|kBroomSkyFlag|kPolyNotSolid;
            if(vertex.polygon_flags&0x00400000U)vertex.has_lightmap=0;  // a lit sky room keeps its light map
            sky_layers.insert(vertex.texture_layer);++sky_vertices;
        } else {
            // This renderer-reserved bit can also occur in retail surface flags.
            // Only vertices in the actual sky zone may become eye-relative.
            vertex.polygon_flags&=~kBroomSkyFlag;
            if((vertex.polygon_flags&128U)!=0){
                // Invisible, not non-solid: keep the original flight boundary.
                vertex.polygon_flags|=1U;++backdrop_vertices;
            }
        }
    }
    HPVR_LOGI("[hpvr.quest.broom.environment] sky_vertices=%zu sky_faces=%zu backdrop_vertices=%zu",
        sky_vertices,sky_layers.size(),backdrop_vertices);
    // A sky box is 36 vertices over 6 faces; other rows' sky rooms add a moon
    // (Lev4_Sneak), drop the floor (Lev2_fire1) or repeat faces (Lev2_Inc_A).
    return sky_vertices>=36 && sky_vertices%3==0 && !sky_layers.empty() && backdrop_vertices>0;
}

std::uint32_t BroomAmbientLighting(std::uint32_t packed,const std::array<float,3>& ambient) {
    constexpr std::array<float,3> old_ambient{.16F,.17F,.20F};
    std::uint32_t result=packed&0xFF000000U;
    for(unsigned c=0;c<3;++c) {
        const float previous=float((packed>>(c*8U))&255U)*(1.25F/255.0F);
        const auto channel=static_cast<std::uint32_t>(std::lround(
            std::clamp(previous-old_ambient[c]+ambient[c],0.0F,1.25F)*(255.0F/1.25F)));
        result|=channel<<(c*8U);
    }
    return result;
}

// Copies for the sky/backdrop prepass: every eye-relative sky triangle, then every
// hidden PF_FakeBackdrop window (PF_Invisible cleared, so the depth-only pass rasterizes it).
// Empty unless the map has both: other rows keep their backdrop surfaces as textured walls.
struct SkyBackdropPrepass {
    std::vector<GpuVertex> vertices;
    std::uint32_t sky_vertices=0,backdrop_vertices=0;
};
SkyBackdropPrepass BuildSkyBackdropPrepass(const std::vector<GpuVertex>& vertices,std::uint32_t map_vertex_count) {
    constexpr std::uint32_t kHiddenBackdrop=128U|1U;
    SkyBackdropPrepass result;
    const auto count=std::min<std::size_t>(map_vertex_count,vertices.size())/3*3;
    std::vector<GpuVertex> backdrop;
    for(std::size_t i=0;i<count;i+=3) {
        const auto flags=vertices[i].polygon_flags;
        if(flags&kBroomSkyFlag)result.vertices.insert(result.vertices.end(),vertices.begin()+std::ptrdiff_t(i),vertices.begin()+std::ptrdiff_t(i+3));
        else if((flags&kHiddenBackdrop)==kHiddenBackdrop)
            for(std::size_t k=i;k<i+3;++k){auto copy=vertices[k];copy.polygon_flags&=~1U;backdrop.push_back(copy);}
    }
    if(result.vertices.empty()||backdrop.empty())return {};
    result.sky_vertices=static_cast<std::uint32_t>(result.vertices.size());
    result.backdrop_vertices=static_cast<std::uint32_t>(backdrop.size());
    result.vertices.insert(result.vertices.end(),backdrop.begin(),backdrop.end());
    return result;
}
