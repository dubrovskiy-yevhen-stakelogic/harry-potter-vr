// Map 7 (Lev2_Inc_B) scene adapter: binds the portable map-7 controllers
// (hpvr/quest_inc_b_tentacula.h, quest_inc_b_spiky_bush.h,
// quest_trigger_repeat.h, quest_inc_b.h) to the scene's local metre frame,
// character cast and collision. ParticleTrigger -> ParticleFX switching is the shared graph path (particle_trigger nodes,
// world_fx::World draws the emitters). Include inside quest_scene.cpp's anonymous namespace after quest_grounds_scene.inl;
// the headers above must already be included at file scope.

// Unreal (x, y, z up) <-> scene local metres (ActorLocalPosition inverse).
std::array<float,3> IncBUnrealToLocal(const std::array<float,3>& u,const hpvr_hp1_player_start_report& start,float yaw){
    return RotateYaw({u[1]*kMetersPerUnrealUnit-start.position_m[0],u[2]*kMetersPerUnrealUnit-start.position_m[1],
        -u[0]*kMetersPerUnrealUnit-start.position_m[2]},yaw);
}
std::array<float,3> IncBLocalToUnreal(const std::array<float,3>& local,const hpvr_hp1_player_start_report& start,float yaw){
    const auto p=RotateYaw(local,-yaw);
    const std::array<float,3> package{p[0]+start.position_m[0],p[1]+start.position_m[1],p[2]+start.position_m[2]};
    return {-package[2]/kMetersPerUnrealUnit,package[0]/kMetersPerUnrealUnit,package[1]/kMetersPerUnrealUnit};
}

struct IncBRuntime {
    tentacula::Field plants;
    spiky::Field bushes;
    triggers::Repeater repeats;
    std::vector<inc_b::BlockCylinder> blocks;
    hpvr_hp1_player_start_report start{};
    float yaw=0;
    std::map<std::int32_t,float> authored_yaw;   // CharacterDraw::base_yaw per plant
};
struct IncBStep {
    unsigned damage=0;
    std::vector<std::pair<std::string,std::array<float,3>>> sounds;   // clip name, local position
};

namespace inc_b_scene {
inline float Clip(const CharacterDraw* draw,const char* name,float fallback){
    if(!draw)return fallback;
    const auto found=draw->clips.find(name);
    return found==draw->clips.end()||!(found->second.duration>0)?fallback:found->second.duration;
}
}  // namespace inc_b_scene

bool LoadIncBMetadata(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<CharacterDraw>& cast,IncBRuntime& output){
    IncBRuntime result;
    result.start=start;result.yaw=yaw;
    if(!result.plants.Load(census)||!result.bushes.Load(census)||!result.repeats.Load(census))return false;
    result.blocks=inc_b::BlockAllCylinders(census);
    const auto draw_for=[&](std::int32_t actor)->const CharacterDraw*{
        const auto found=std::ranges::find(cast,actor,&CharacterDraw::actor_reference);return found==cast.end()?nullptr:&*found;};
    for(const auto& p:result.plants.plants()){
        const auto* draw=draw_for(p.actor);
        if(draw)result.authored_yaw[p.actor]=draw->base_yaw;
        // VT1 has no stun/wakeup sequences; its wilt and stun states replay 'idle'.
        const float idle=inc_b_scene::Clip(draw,p.idle_clip.c_str(),1);
        if(p.body==tentacula::Body::root)result.plants.SetClips(p.actor,{idle,idle,idle});
        else result.plants.SetClips(p.actor,{inc_b_scene::Clip(draw,"stun",1),inc_b_scene::Clip(draw,"wakeup",1),inc_b_scene::Clip(draw,"attack",1)});
    }
    for(const auto& b:result.bushes.bushes()){
        const auto* draw=draw_for(b.actor);
        result.bushes.SetClipDurations(b.actor,inc_b_scene::Clip(draw,"idle",1),inc_b_scene::Clip(draw,"wither",1));
    }
    output=std::move(result);return true;
}

// Routes a landed spell to a map-7 creature. Incendio reaches Tentacula;
// any spell destroys a live SpikyBush. Returns false when the actor is not
// a map-7 creature (the caller keeps its own target handling).
bool IncBSpellHit(IncBRuntime& s,std::int32_t actor,bool incendio,const std::array<float,3>& body,MapEventGraph& graph,IncBStep& step){
    const auto harry_u=IncBLocalToUnreal(body,s.start,s.yaw);
    if(s.plants.Find(actor)){
        if(!incendio)return false;
        tentacula::Report report;
        if(!s.plants.Incendio(actor,report))return false;
        for(const auto& sound:report.sounds)if(const auto* p=s.plants.Find(sound.actor))
            step.sounds.emplace_back(sound.name,IncBUnrealToLocal(p->location,s.start,s.yaw));
        for(const auto& event:report.events)(void)graph.Dispatch(event);
        return true;
    }
    if(s.bushes.Find(actor)){
        spiky::Harry harry;harry.location=harry_u;
        spiky::Report report;
        if(!s.bushes.Spell(actor,harry,report))return false;
        for(const auto& sound:report.sounds)step.sounds.emplace_back(sound.name,IncBUnrealToLocal(sound.location,s.start,s.yaw));
        return true;
    }
    return false;
}

// Forwards an actor_trigger graph effect. True when map 7 consumed it.
bool IncBGraphEffect(IncBRuntime& s,const MapEventEffect& effect){
    if(effect.kind!=MapEventKind::actor_trigger)return false;
    if(const auto* p=s.plants.Find(effect.actor_reference);p&&p->body==tentacula::Body::head)return s.plants.Trigger(effect.actor_reference);
    return false;
}

IncBStep AdvanceIncB(IncBRuntime& s,std::vector<CharacterDraw>& actors,MapEventGraph& graph,
    const std::vector<CollisionTriangle>& collision,const std::array<float,3>& body,float seconds,bool cutscene,bool hittable){
    IncBStep step;
    if(!std::isfinite(seconds)||seconds<=0)return step;
    const auto to_local=[&](const std::array<float,3>& u){return IncBUnrealToLocal(u,s.start,s.yaw);};
    const auto segment_clear=[&](const std::array<float,3>& a,const std::array<float,3>& b){
        const auto d=SubtractVector(b,a);const float len=std::sqrt(DotVector(d,d));
        return len<.001F||BasicRayDistance(collision,a,ScaleVector(d,1/len))>=len-.03F;};
    const auto harry_u=IncBLocalToUnreal(body,s.start,s.yaw);
    constexpr float kUnrealPerMeter=1/kMetersPerUnrealUnit;
    if(!cutscene){
        tentacula::Harry harry;harry.location=harry_u;harry.hittable=hittable;
        harry.radius=kPlayerCapsuleRadiusMeters*kUnrealPerMeter;harry.height=kPlayerCapsuleHalfHeightMeters*kUnrealPerMeter;
        // VR comfort rule shared with map 5: bites never reach through closed scenery.
        const auto report=s.plants.Advance(seconds,harry,[&](const auto& a,const auto& b){return segment_clear(to_local(a),to_local(b));});
        step.damage=std::max(step.damage,report.damage);
        for(const auto& sound:report.sounds)if(const auto* p=s.plants.Find(sound.actor))step.sounds.emplace_back(sound.name,to_local(p->location));
        for(const auto& event:report.events)(void)graph.Dispatch(event);
    }
    {
        spiky::Harry harry;harry.location=harry_u;harry.cutscene=cutscene;
        harry.radius=kPlayerCapsuleRadiusMeters*kUnrealPerMeter;harry.height=kPlayerCapsuleHalfHeightMeters*kUnrealPerMeter;
        const auto report=s.bushes.Advance(seconds,harry,[&](const auto& a,const auto& b){return !segment_clear(to_local(a),to_local(b));});
        if(hittable&&report.spike_hits)step.damage=std::max(step.damage,1U);
        for(const auto& sound:report.sounds)step.sounds.emplace_back(sound.name,to_local(sound.location));
    }
    for(auto& draw:actors){
        if(const auto* p=s.plants.Find(draw.actor_reference)){
            const auto pose=s.plants.PoseOf(p->actor);
            if(draw.clips.contains(pose.clip)){draw.active_clip=pose.clip;draw.animation_time=pose.time;draw.animation_loop=pose.loop;}
            const auto authored=s.authored_yaw.find(p->actor);
            if(authored!=s.authored_yaw.end()){
                std::int32_t delta=(p->yaw-p->original_yaw)&0xFFFF;if(delta>=32768)delta-=65536;
                draw.yaw=draw.desired_yaw=authored->second-static_cast<float>(delta)*kTau/65536.0F;
            }
            draw.collision_disabled=!p->collision;
        }else if(s.bushes.Find(draw.actor_reference)){
            const auto pose=s.bushes.PoseOf(draw.actor_reference);
            if(draw.clips.contains(pose.clip)){draw.active_clip=pose.clip;draw.animation_time=pose.time;draw.animation_loop=pose.loop;}
            draw.collision_disabled=!s.bushes.Alive(draw.actor_reference);
        }
    }
    return step;
}

// Player-blocking cylinders in local metres: BlockAll actors and live bushes.
struct IncBCylinder {std::array<float,3> center{};float radius=0,half_height=0;};
std::vector<IncBCylinder> IncBBlockers(const IncBRuntime& s){
    std::vector<IncBCylinder> result;
    for(const auto& b:s.blocks)if(b.blocks_players)
        result.push_back({IncBUnrealToLocal(b.location,s.start,s.yaw),b.radius*kMetersPerUnrealUnit,b.height*kMetersPerUnrealUnit});
    for(const auto& b:s.bushes.bushes())if(s.bushes.Alive(b.actor))
        result.push_back({IncBUnrealToLocal(b.location,s.start,s.yaw),b.radius*kMetersPerUnrealUnit,b.height*kMetersPerUnrealUnit});
    return result;
}
// Live SpikyBush whose cylinder Harry's capsule touches (retail Bump -> KillMaimDestroy).
std::int32_t IncBBumpedBush(const IncBRuntime& s,const std::array<float,3>& body){
    for(const auto& b:s.bushes.bushes()){
        if(!s.bushes.Alive(b.actor))continue;
        const auto c=IncBUnrealToLocal(b.location,s.start,s.yaw);
        if(std::hypot(body[0]-c[0],body[2]-c[2])<b.radius*kMetersPerUnrealUnit+kPlayerCapsuleRadiusMeters+.02F&&
           std::abs(body[1]-c[1])<b.height*kMetersPerUnrealUnit+kPlayerCapsuleHalfHeightMeters)return b.actor;
    }
    return 0;
}

std::string SaveIncB(const IncBRuntime& s){
    std::ostringstream out;out<<"INCB 2 "<<std::quoted(s.plants.Save())<<' '<<std::quoted(s.bushes.Save());
    return out.str();
}
bool RestoreIncB(IncBRuntime& s,const std::string& text){
    if(text.size()>196608)return false;
    std::istringstream in(text);std::string magic,plants,bushes;unsigned version=0;
    // Version 2 drops the map-7 switchboard; emitter state lives in the graph save.
    if(!(in>>magic>>version>>std::quoted(plants)>>std::quoted(bushes))||magic!="INCB"||version!=2)return false;
    in>>std::ws;if(!in.eof())return false;
    auto next=s;
    if(!next.plants.Restore(plants)||!next.bushes.Restore(bushes))return false;
    s=std::move(next);return true;
}
