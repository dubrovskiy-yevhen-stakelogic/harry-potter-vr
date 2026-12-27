// Lev2_fire1 (map 12) scene glue. Converts between the scene's
// PlayerStart-relative metres and the map's Unreal units, and drives
// fire1::Level (fire seeds, boulders, fire crabs, pain zones, mesh swaps)
// against the shared character draws, collision and MapEventGraph.
//
// Included by quest_scene.cpp inside hpvr::quest's anonymous namespace after
// quest_grounds_scene.inl (needs CharacterDraw, CollisionTriangle, RotateYaw,
// CollisionTriangleHeightAtXZ, BasicRayDistance, zones::Query). Functions are
// inline so they stay warning-free until the map 12 runtime calls them.
// Configuration is read from the owned level; nothing here is game data.

struct Fire1SceneRuntime {
    fire1::Level level;
    std::array<float,3> origin{};  // PlayerStart position_m (package metres)
    float yaw=0;                    // PlayerStart yaw
    bool loaded=false;
    // Unreal spawn location of every boulder and crab draw, so the draw is
    // moved by the authored displacement and keeps its cooked feet offset.
    std::map<std::int32_t,fire1::census::Vec3> spawn;
    // Cleared by the caller whenever mover collision changes (collision_dirty).
    mutable std::map<std::array<std::int32_t,3>,std::optional<float>> floor_cache;
};

inline fire1::census::Vec3 Fire1ToUnreal(const Fire1SceneRuntime& s,const std::array<float,3>& scene){
    const auto w=RotateYaw(scene,-s.yaw);
    const std::array<float,3> world{w[0]+s.origin[0],w[1]+s.origin[1],w[2]+s.origin[2]};
    return {-world[2]/kMetersPerUnrealUnit,world[0]/kMetersPerUnrealUnit,world[1]/kMetersPerUnrealUnit};
}
inline std::array<float,3> Fire1ToScene(const Fire1SceneRuntime& s,const fire1::census::Vec3& u){
    const std::array<float,3> package{u[1]*kMetersPerUnrealUnit,u[2]*kMetersPerUnrealUnit,-u[0]*kMetersPerUnrealUnit};
    return RotateYaw({package[0]-s.origin[0],package[1]-s.origin[1],package[2]-s.origin[2]},s.yaw);
}

inline bool LoadFire1Scene(Fire1SceneRuntime& s,const wand::Hp1ActorVisualCensus& census,
    const std::vector<std::int32_t>& zone_actor_references,const std::array<float,3>& start_m,float start_yaw){
    Fire1SceneRuntime next;
    if(!next.level.Load(census,zone_actor_references))return false;
    next.origin=start_m;next.yaw=start_yaw;
    for(const auto& b:next.level.boulders.boulders())next.spawn[b.actor]=b.origin;
    for(const auto& c:next.level.crabs.crabs())next.spawn[c.actor]=c.home;
    next.loaded=true;
    HPVR_LOGI("[hpvr.quest.fire1] plants=%zu seed_triggers=%zu boulders=%zu crabs=%zu pain_zones=%zu mesh_swaps=%zu",
        next.level.seeds.plants().size(),next.level.seeds.triggers().size(),next.level.boulders.boulders().size(),
        next.level.crabs.crabs().size(),next.level.pain_zones.pain_count(),next.level.meshes.swaps().size());
    s=std::move(next);
    return true;
}

inline fire1::Probes Fire1Probes(const Fire1SceneRuntime& s,const std::vector<CollisionTriangle>& triangles,const zones::Query& zones){
    fire1::Probes probes;
    // Walkable floor at or just above the point; cached on a 16 uu grid so a
    // seed bounce does not scan the whole map every sub-step.
    probes.ground=[&s,&triangles](const fire1::census::Vec3& u)->std::optional<float>{
        const std::array<std::int32_t,3> key{static_cast<std::int32_t>(std::floor(u[0]/16)),
            static_cast<std::int32_t>(std::floor(u[1]/16)),static_cast<std::int32_t>(std::floor(u[2]/64))};
        if(const auto hit=s.floor_cache.find(key);hit!=s.floor_cache.end())return hit->second;
        const auto p=Fire1ToScene(s,u);
        float best=-std::numeric_limits<float>::infinity();
        for(const auto& t:collision::NearPoint(triangles,p[0],p[2])){float h;
            if(t.normal[1]>=kWalkableNormalY&&CollisionTriangleHeightAtXZ(t,p[0],p[2],&h)&&h<=p[1]+.5F)best=std::max(best,h);}
        std::optional<float> result;
        if(std::isfinite(best))result=(best+s.origin[1])/kMetersPerUnrealUnit;
        if(s.floor_cache.size()<16384)s.floor_cache.emplace(key,result);
        return result;
    };
    probes.line_of_sight=[&s,&triangles](const fire1::census::Vec3& a,const fire1::census::Vec3& b){
        const auto from=Fire1ToScene(s,a),to=Fire1ToScene(s,b);
        const auto d=SubtractVector(to,from);const float length=std::sqrt(DotVector(d,d));
        if(length<.01F)return true;
        return BasicRayDistance(triangles,from,ScaleVector(d,1/length))>=length-.05F;
    };
    probes.zone_at=[&zones](const fire1::census::Vec3& u){return zones.ZoneAt(u);};
    return probes;
}

inline void PlaceFire1Draws(const Fire1SceneRuntime& s,std::vector<CharacterDraw>& actors,const fire1::Frame* frame){
    for(auto& actor:actors){
        const auto spawn=s.spawn.find(actor.actor_reference);
        if(spawn==s.spawn.end())continue;
        fire1::census::Vec3 now=spawn->second;bool alive=true;const firecrab::Crab* crab=nullptr;
        if(const auto* b=s.level.boulders.Find(actor.actor_reference)){now=b->position;alive=b->state!=boulder::State::destroyed;}
        if((crab=s.level.crabs.Find(actor.actor_reference))){now=crab->position;alive=crab->alive();}
        actor.cutscene_offset=SubtractVector(Fire1ToScene(s,now),Fire1ToScene(s,spawn->second));
        if(!alive){actor.enabled=false;actor.collision_disabled=true;continue;}
        if(crab){
            const fire1::census::Vec3 ahead{crab->position[0]+std::cos(crab->yaw),crab->position[1]+std::sin(crab->yaw),crab->position[2]};
            const auto f=SubtractVector(Fire1ToScene(s,ahead),Fire1ToScene(s,crab->position));
            actor.desired_yaw=std::atan2(f[0],f[2]);
            const std::string clip=firecrab::Pack::Clip(*crab);
            if(!clip.empty()&&actor.clips.contains(clip)&&actor.active_clip!=clip){actor.active_clip=clip;actor.animation_time=0;}
        }
    }
    (void)frame;
}

// One gameplay tick. body_m is Harry's capsule centre in scene metres.
// Returns the frame so the caller can play sounds, apply damage and rebind
// swapped meshes; graph dispatch/touch outputs are already applied.
inline fire1::Frame AdvanceFire1Scene(Fire1SceneRuntime& s,std::vector<CharacterDraw>& actors,MapEventGraph& graph,
    const std::vector<CollisionTriangle>& triangles,const zones::Query& zones,const std::array<float,3>& body_m,
    float seconds,bool cinematic){
    fire1::Frame frame;
    if(!s.loaded)return frame;
    frame=s.level.Step(seconds,Fire1ToUnreal(s,body_m),Fire1Probes(s,triangles,zones),cinematic);
    if(!fire1::Level::Apply(graph,frame))HPVR_LOGE("[hpvr.quest.fire1] graph rejected frame dispatch=%zu touch=%zu",
        frame.dispatch.size(),frame.touch.size());
    PlaceFire1Draws(s,actors,&frame);
    if(frame.seeds_collected)HPVR_LOGI("[hpvr.quest.fire1.seeds] count=%u",s.level.seeds.seed_count());
    return frame;
}

// Spell routing for a Flipendo impact on a map 12 actor. True when consumed.
inline bool Fire1Flipendo(Fire1SceneRuntime& s,std::int32_t actor,const std::array<float,3>& body_m,fire1::Frame* frame){
    if(!s.loaded)return false;
    return s.level.Flipendo(actor,Fire1ToUnreal(s,body_m),frame)!=fire1::SpellTarget::none;
}
