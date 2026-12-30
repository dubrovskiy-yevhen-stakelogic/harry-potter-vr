// Lev5_fluffy scene adapter. Converts between the Quest
// player-start meters frame and the map's Unreal frame, drives the Fluffy draw
// from hpvr::quest::fluffy and forwards win/encounter events to the map graph.
// Portable logic lives in Q/include/hpvr/quest_fluffy*.h; keep this file thin.

[[maybe_unused]] std::array<float,3> FluffyUnrealFromLocal(const std::array<float,3>& local,
    const hpvr_hp1_player_start_report& start,float yaw){
    const auto package=RotateYaw(local,-yaw);
    const std::array<float,3> p{package[0]+start.position_m[0],package[1]+start.position_m[1],package[2]+start.position_m[2]};
    return {-p[2]/kMetersPerUnrealUnit,p[0]/kMetersPerUnrealUnit,p[1]/kMetersPerUnrealUnit};
}
[[maybe_unused]] std::array<float,3> FluffyLocalFromUnreal(const std::array<float,3>& unreal,
    const hpvr_hp1_player_start_report& start,float yaw){
    const std::array<float,3> p{unreal[1]*kMetersPerUnrealUnit,unreal[2]*kMetersPerUnrealUnit,-unreal[0]*kMetersPerUnrealUnit};
    return RotateYaw({p[0]-start.position_m[0],p[1]-start.position_m[1],p[2]-start.position_m[2]},yaw);
}

// Fluffy cue gain for a source and listener in local meters: silent beyond
// 25 m, otherwise .85/(1+0.15 d).
constexpr float kFluffyCueRangeMeters=25.F;
[[maybe_unused]] float FluffyCueGain(const std::array<float,3>& source,const std::array<float,3>& listener){
    const float d=std::hypot(source[0]-listener[0],source[1]-listener[1],source[2]-listener[2]);
    return std::isfinite(d)&&d<=kFluffyCueRangeMeters?.85F/(1+.15F*d):0.F;
}
struct FluffySceneRuntime {
    fluffy_level::Runtime level;
    hpvr_hp1_player_start_report start{};
    float yaw=0;
    bool configured=false,heads_from_bones=false;
};
struct FluffySceneStep {
    fluffy_level::FrameOutput frame;
    std::array<float,3> player{};     // after BlockPlayer push-out, local meters
    std::array<float,3> wind_target{};// FluteWind target for the sleep notes, local meters
};

[[maybe_unused]] bool ConfigureFluffyScene(const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,const std::vector<CharacterDraw>& actors,
    std::uint32_t seed,FluffySceneRuntime& output){
    fluffy_level::Level level;
    if(!fluffy_level::Load(census,level))return false;
    FluffySceneRuntime result;result.start=start;result.yaw=yaw;
    const auto draw=std::ranges::find_if(actors,[&](const auto& a){return a.actor_reference==level.fluffy_actor;});
    // Head channels sit at BonePos('Dummy18'/'Dummy09'/'Dummy22') (L/M/R),
    // taken in PostBeginPlay before its PrePivot.Z-=10 hack: cooked body-local
    // sockets plus the actor's authored PrePivot (world axes, class default 0).
    if(draw==actors.end()||draw->bone_sockets.size()!=fluffy::kHeads)return false;
    {
        std::array<float,3> pre{};
        if(const auto source=std::ranges::find_if(census.actors,[&](const auto& a){return a.actor_reference==level.fluffy_actor;});source!=census.actors.end())
            for(const auto& property:source->serialized_properties)
                if(AsciiFold(property.name)=="prepivot"){if(property.value.size()!=12)return false;std::memcpy(pre.data(),property.value.data(),12);}
        const auto f=fluffy::Forward(level.boss),r=fluffy::Right(level.boss);
        const std::array<float,3> pivot{fluffy::Dot2(pre,f),fluffy::Dot2(pre,r),pre[2]};
        constexpr std::array<const char*,fluffy::kHeads> names{"dummy18","dummy09","dummy22"};
        for(unsigned head=0;head<fluffy::kHeads;++head){
            const auto& [name,socket]=draw->bone_sockets[head];
            if(name!=names[head])return false;
            for(unsigned a=0;a<3;++a)level.boss.head_offsets[head][a]=socket[a]+pivot[a];
        }
        if(!fluffy::Valid(level.boss))return false;
        result.heads_from_bones=true;
    }
    if(!fluffy_level::Start(result.level,level,seed))return false;
    if(draw!=actors.end()){
        // Attack clips play their rear half at rate 0.5 and the lunge at 1.0;
        // the AttackRearFinish notify is assumed at the clip midpoint.
        const auto clip=[&](const char* name){const auto c=draw->clips.find(name);
            return c==draw->clips.end()||!std::isfinite(c->second.duration)||c->second.duration<=0?0.F:c->second.duration;};
        // Cooked MeshAnimNotify times (skfluffyAnims: AttackRearFinish .5, AttackDamage .6).
        const auto notify=[&](std::string_view key,float fallback){
            const auto n=std::ranges::find_if(draw->anim_notifies,[&](const auto& e){return e.first==key;});
            return n==draw->anim_notifies.end()?fallback:n->second;};
        auto& t=result.level.timings;
        if(const float attack=clip("fullatttackmid");attack>0){
            const float rear=notify("fullatttackmid:attackrearfinish",.5F),bite=std::max(rear,notify("fullatttackmid:attackdamage",.75F));
            t.attack_rear=attack*rear/level.rear_rate;t.attack_lunge=attack*(1-rear)/level.lunge_rate;
            t.bite_into_lunge=attack*(bite-rear)/level.lunge_rate;
        }
        if(const float fall=clip("fullfall");fall>0)t.fall=fall;
        if(const float blink=clip("fullblink");blink>0)t.idle_clip=blink;
        if(const float bark=clip("fullbark");bark>0)t.bark_clip=bark;
        if(const float growl=clip("fullgrowl");growl>0)t.growl_clip=growl;
        unsigned barks=0;t.bark_notify={-1,-1};
        for(const auto& [key,time]:draw->anim_notifies)if(key=="fullbark:soundbark"&&barks<t.bark_notify.size())t.bark_notify[barks++]=time;
        t.growl_notify=notify("fullgrowl:soundgrowl",-1);
    }
    result.configured=true;output=std::move(result);return true;
}

// Feed actor_trigger effects; true when the reference was consumed here.
[[maybe_unused]] bool FluffySceneActorTrigger(FluffySceneRuntime& state,std::int32_t reference){
    if(!state.configured)return false;
    fluffy_level::FrameOutput ignored;
    return fluffy_level::HandleActorTrigger(state.level,reference,ignored);
}

[[maybe_unused]] FluffySceneStep AdvanceFluffyScene(FluffySceneRuntime& state,std::vector<CharacterDraw>& actors,
    MapEventGraph& graph,float seconds,const std::array<float,3>& player,bool trigger_held,bool near_mouth,
    bool cutscene,bool released){
    FluffySceneStep result;result.player=player;
    if(!state.configured)return result;
    auto harry=FluffyUnrealFromLocal(player,state.start,state.yaw);
    // BlockPlayers fence the dog's body and the door jambs until it sleeps.
    if(!cutscene){
        const float radius=kPlayerCapsuleRadiusMeters/kMetersPerUnrealUnit,half=kPlayerCapsuleHalfHeightMeters/kMetersPerUnrealUnit;
        const auto pushed=fluffy_level::ResolvePlayer(state.level.level.blockers,harry,radius,half);
        if(pushed!=harry){harry=pushed;result.player=FluffyLocalFromUnreal(harry,state.start,state.yaw);}
    }
    fluffy_level::FrameInput input;input.harry=harry;input.seconds=seconds;input.trigger_held=trigger_held;
    input.near_mouth=near_mouth;input.cutscene=cutscene;input.released=released;
    result.frame=fluffy_level::Advance(state.level,input);
    const auto& step=result.frame.boss;
    if(result.frame.play.lulled)result.wind_target=FluffyLocalFromUnreal(result.frame.play.wind_target,state.start,state.yaw);
    // The body clip carries attacks and the fall. The three head AnimChannels (fall asleep,
    // sleep, wake, idles) are drawn by FluffyPoser (quest_pawn_fx_scene.inl, PoseFluffyHeads) on top of it.
    if(!cutscene)for(auto& a:actors)if(a.actor_reference==state.level.level.fluffy_actor){
        const std::string clip=step.body_clip;
        if(a.clips.contains(clip)){
            a.active_clip=clip;a.animation_loop=step.body_loop;a.animation_time=step.body_seconds;
        }
        if(result.frame.collision_off)a.collision_disabled=true;
        break;
    }
    for(const auto& tag:result.frame.dispatch)(void)graph.Dispatch(tag);
    return result;
}

// Runtime wiring. BlockPlayer volumes join the walking
// collision (like the map-6 creature blockers) until Fluffy's win destroys
// them; the box is oriented in Unreal and bounded in the scene frame.
[[maybe_unused]] std::size_t AppendFluffyBlockers(const FluffySceneRuntime& state,std::vector<CollisionTriangle>& triangles){
    if(!state.configured)return 0;
    std::size_t added=0;
    for(const auto& b:state.level.level.blockers){
        if(b.destroyed||!b.block_players)continue;
        const float yaw=b.yaw_units*kTau/65536.0F,c=std::cos(yaw),s=std::sin(yaw);
        charms_block::Bounds box{{1e9F,1e9F,1e9F},{-1e9F,-1e9F,-1e9F}};
        for(unsigned corner=0;corner<8;++corner){
            const float x=(corner&1U?1:-1)*b.half[0],y=(corner&2U?1:-1)*b.half[1],z=(corner&4U?1:-1)*b.half[2];
            const auto local=FluffyLocalFromUnreal({b.center[0]+x*c-y*s,b.center[1]+x*s+y*c,b.center[2]+z},state.start,state.yaw);
            for(unsigned axis=0;axis<3;++axis){box.minimum[axis]=std::min(box.minimum[axis],local[axis]);box.maximum[axis]=std::max(box.maximum[axis],local[axis]);}
        }
        if(!charms_block::Valid(box))continue;
        charms_block::AppendBox(triangles,box);++added;
    }
    return added;
}
// Controller input sampled by UpdateBasicCast for the flute (trigger and both ends of the flute).
struct FluffyFluteInput {
    std::array<float,3> near_end{},far_end{};
    bool tracked=false,held=false;
};
// Retail stops the jump within 1500 uu and the walk while playing; both are
// read by the locomotion and jump hooks.
struct FluffyControlState {
    bool locomotion_locked=false,jump_allowed=true,wand_hidden=false,hud_visible=false;
    std::array<fluffy::HudBar,fluffy::kHeads> hud{};
};
