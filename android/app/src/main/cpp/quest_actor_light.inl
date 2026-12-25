// Load-time actor lighting (hpvr/quest_actor_light.h). The cook lights props and cast with
// every light of the map; UE1 pairs bSpecialLit lights with bSpecialLit actors and adds AmbientGlow and
// ScaleGlow. Only the actors where that changes something are lit again; no cache is written.
struct ActorRelight {std::size_t props=0,characters=0,vertices=0;};

std::map<std::int32_t,actor_light::ActorStyle> CollectActorStyles(const wand::Hp1ActorVisualCensus& census){
    std::map<std::int32_t,actor_light::ActorStyle> styles;
    for(const auto& actor:census.actors)
        if(const auto style=actor_light::StyleOf(actor);style!=actor_light::ActorStyle{})styles.emplace(actor.actor_reference,style);
    return styles;
}

// The cook shifts every packed light of map 2 to its single zone ambient (quest_prepared_geometry.inl).
std::optional<std::array<float,3>> CourtyardAmbient(unsigned map_id,const wand::Hp1ActorVisualCensus& census){
    std::optional<std::array<float,3>> courtyard;
    if(map_id==2)for(const auto& actor:census.actors)
        if(AsciiFold(actor.qualified_class_name)=="engine.zoneinfo")if(const auto ambient=wand::Hp1SerializedZoneAmbient(actor))courtyard=ambient;
    return courtyard;
}
bool SpecialLightReaches(const std::vector<SceneLight>& lights,const std::array<float,3>& lo,const std::array<float,3>& hi){
    return std::ranges::any_of(lights,[&](const auto& light){
        if(!light.special)return false;
        float squared=0;
        for(unsigned a=0;a<3;++a){const float d=light.position[a]-std::clamp(light.position[a],lo[a],hi[a]);squared+=d*d;}
        return squared<light.radius*light.radius;});
}

// Movers keep their cooked light unless the map has dark lights (the shader subtracts those from a
// base without them), a special light reaches the brush or one of its faces is PF_SpecialLit.
std::size_t RelightMover(const DoorDraw& door,const std::vector<SceneLight>& lights,const std::vector<SceneLight>& positive,
    bool dark,const std::optional<std::array<float,3>>& courtyard,std::vector<GpuVertex>& vertices){
    const std::size_t end=std::size_t(door.first_vertex)+door.vertex_count;
    if(!dark){
        std::array<float,3> lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
        bool special=false;
        for(std::size_t i=door.first_vertex;i<end;++i){
            for(unsigned a=0;a<3;++a){lo[a]=std::min(lo[a],vertices[i].position[a]);hi[a]=std::max(hi[a],vertices[i].position[a]);}
            special=special||(vertices[i].polygon_flags&actor_light::kSpecialLitFace)!=0U;
        }
        if(!special&&(!door.vertex_count||!SpecialLightReaches(lights,lo,hi)))return 0;
    }
    for(std::size_t i=door.first_vertex;i<end;++i){
        auto& vertex=vertices[i];
        const auto packed=PackActorLighting({vertex.position[0],vertex.position[1],vertex.position[2]},positive,
            {(vertex.polygon_flags&actor_light::kSpecialLitFace)!=0U,0.0F,1.0F});
        vertex.packed_light=courtyard?BroomAmbientLighting(packed,*courtyard):packed;
    }
    return door.vertex_count;
}

ActorRelight RelightStyledActors(unsigned map_id,const wand::Hp1ActorVisualCensus& census,const std::vector<SceneLight>& lights,
    const std::vector<ChallengeProp>& props,std::vector<CharacterDraw>& characters,std::vector<GpuVertex>& vertices){
    ActorRelight report;
    const auto styles=CollectActorStyles(census);
    const auto courtyard=CourtyardAmbient(map_id,census);
    const auto light_at=[&](const std::array<float,3>& p,const ActorGlow& glow){
        const auto packed=PackActorLighting(p,lights,glow);return courtyard?BroomAmbientLighting(packed,*courtyard):packed;};
    const auto style_of=[&](std::int32_t reference){const auto found=styles.find(reference);
        return found==styles.end()?actor_light::ActorStyle{}:found->second;};
    for(const auto& prop:props){
        const auto glow=style_of(prop.reference).glow;
        if(glow==ActorGlow{}&&!SpecialLightReaches(lights,prop.minimum,prop.maximum))continue;
        ++report.props;
        for(const auto& [first,count]:{std::pair{prop.first,prop.count},std::pair{prop.animation_first,prop.animation_frames*prop.count},
            std::pair{prop.settled_first,prop.settled_frames*prop.count},std::pair{prop.broken_first,prop.broken_count}})
            for(std::size_t i=first;i<std::min(vertices.size(),std::size_t(first)+count);++i){
                vertices[i].packed_light=light_at({vertices[i].position[0],vertices[i].position[1],vertices[i].position[2]},glow);++report.vertices;}
    }
    for(auto& draw:characters){
        const auto style=style_of(draw.actor_reference);
        if(style.opacity<draw.opacity)draw.opacity=style.opacity;  // Hub3.BloodyBaron 0.3
        const auto p=AddVector(draw.base_origin,{0.0F,0.8F,0.0F});
        if(style.glow==ActorGlow{}&&!SpecialLightReaches(lights,p,p))continue;
        ++report.characters;
        const auto packed=light_at(p,style.glow);
        for(const auto& [name,clip]:draw.clips)
            for(std::size_t i=clip.first_vertex,end=std::min(vertices.size(),i+std::size_t(clip.frame_count)*draw.vertex_count);i<end;++i){
                vertices[i].packed_light=packed;++report.vertices;}
    }
    return report;
}
