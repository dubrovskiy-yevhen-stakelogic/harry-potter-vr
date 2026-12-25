// Lev4_Sneak2 retail-fidelity glue (included by quest_scene.cpp after
// quest_sneak_runtime.inl). Portable rules live in hpvr/quest_sneak2.h.
//
// ElevatorTrigger -> ElevatorMover.MoveKeyframe: the room-4 counterweights
// (ElevatorMover0/1, keys z +80 / +176) rise when the weight cutscenes trigger
// room4_weightN_trigK. The movers are ordinary cooked DoorDraws; the generic door
// loop in AdvanceChallenge advances them, this glue only starts each single-key
// step (chain off) until the goal key is reached. Data-driven: any non chapter-1
// row whose census places ElevatorTriggers gets them (maps 0-5 place none).

struct ElevatorRuntime {
    std::vector<hpvr::quest::sneak2::ElevatorTrigger> triggers;
    std::map<std::int32_t,std::uint32_t> goals;  // door actor -> goal key (absent: settled)
    std::set<std::int32_t> movers;               // ElevatorMover actors that have a cooked door
    std::size_t started_steps=0;
    [[nodiscard]] bool loaded() const {return !triggers.empty()&&!movers.empty();}
};

inline bool LoadElevatorRuntime(const wand::Hp1ActorVisualCensus& census,std::vector<DoorDraw>& doors,ElevatorRuntime& out){
    out=ElevatorRuntime{};
    const auto found=hpvr::quest::sneak2::LoadElevators(census);
    if(found.empty())return true;
    for(const auto& m:found.movers){
        const auto door=std::ranges::find(doors,m.actor_reference,&DoorDraw::actor_reference);
        if(door==doors.end())return false;  // a placed ElevatorMover must be cooked
        door->motion.chain=false;            // ChangeFrame steps one key per InterpolateTo
        // InterpolateTo(KeyNum+1) reads KeyPos[] directly, not bounded by NumKeys: Sneak2's
        // ElevatorMovers keep the default NumKeys 2 but author KeyPos[2] (+176) for trig2.
        door->motion.count=std::max(door->motion.count,std::min<std::uint32_t>(m.key_count,static_cast<std::uint32_t>(door->motion.keys.size())));
        out.movers.insert(m.actor_reference);
    }
    out.triggers=found.triggers;
    HPVR_LOGI("[hpvr.quest.elevator] status=LOADED triggers=%zu movers=%zu",out.triggers.size(),out.movers.size());
    return true;
}

// Starts the next single-key step of every elevator that is settled short of
// its goal. Returns the number of steps started.
inline std::size_t StepElevators(ElevatorRuntime& e,std::vector<DoorDraw>& doors){
    std::size_t started=0;
    for(auto it=e.goals.begin();it!=e.goals.end();){
        const auto door=std::ranges::find(doors,it->first,&DoorDraw::actor_reference);
        if(door==doors.end()){it=e.goals.erase(it);continue;}
        auto& d=*door;
        if(d.motion.moving){++it;continue;}
        const int step=hpvr::quest::sneak2::ElevatorStep(d.motion.current,it->second);
        if(step==0){it=e.goals.erase(it);continue;}
        d.motion.chain=false;d.motion.seconds=d.duration;  // the mover's MoveTime, per key
        d.opening=step>0;d.completion_sent=false;d.hold=0;
        if(movers::Start(d.motion,step>0)){++started;++e.started_steps;++it;}
        else it=e.goals.erase(it);
    }
    return started;
}

// HPBase.ElevatorTrigger.Trigger. True when `ref` is an ElevatorTrigger (the
// effect is consumed even when retail ignores the MoveKeyframe call).
inline bool TriggerElevator(ElevatorRuntime& e,std::vector<DoorDraw>& doors,std::int32_t ref){
    const auto t=std::ranges::find(e.triggers,ref,&hpvr::quest::sneak2::ElevatorTrigger::actor_reference);
    if(t==e.triggers.end())return false;
    for(auto& d:doors){
        if(!e.movers.contains(d.actor_reference)||d.tag!=t->event)continue;
        const bool busy=d.motion.moving||e.goals.contains(d.actor_reference);
        if(const auto goal=hpvr::quest::sneak2::AcceptMoveKeyframe(d.motion.current,busy,t->key,d.motion.count)){
            e.goals[d.actor_reference]=*goal;
            HPVR_LOGI("[hpvr.quest.elevator] status=MOVE trigger=%d mover=%d from=%u goal=%u",ref,d.actor_reference,d.motion.current,*goal);
        }
    }
    (void)StepElevators(e,doors);
    return true;
}

// After a checkpoint restore the door motions come back from the save; a mover
// restored mid-step keeps that step as its goal (every retail call on Sneak2 is
// a single-key step: trig1 0->1, trig2 1->2).
inline void RestoreElevatorGoals(ElevatorRuntime& e,const std::vector<DoorDraw>& doors){
    e.goals.clear();
    for(const auto& d:doors)if(e.movers.contains(d.actor_reference)&&d.motion.moving)e.goals[d.actor_reference]=d.motion.target;
}

// Hub4.hub4Peeves: waits looking at Harry until CutScene5 `Trigger peeves`, then
// flies firstPath -> stationDestination (Sneak2: HPath_A1 -> baseStation1) at
// AirSpeed and keeps flying in place there. Moved through the draw's cutscene_offset (checkpointed
// with the other character offsets), in the sneak runtime's scene frame.
struct Hub4PeevesRuntime {
    enum class Phase : std::uint8_t {Waiting,Flying,Arrived};
    struct Entry {hpvr::quest::sneak2::PeevesRoute route;std::size_t draw=0;float flown=0;Phase phase=Phase::Waiting;bool staged=false;float bump_cooldown=0;};
    std::vector<Entry> entries;
};
// firstPath -> stationDestination runs over the cooked path network (retail
// findPath), so the flight turns at the authored nodes instead of cutting through walls.
inline void RouteHub4Peeves(const wand::Hp1ActorVisualCensus& census,const wand::Hp1Navigation& navigation,
    const hpvr_hp1_player_start_report& start,float yaw,const SneakRuntime& frame,Hub4PeevesRuntime& out){
    if(navigation.status!=wand::Hp1ProfileStatus::ok)return;
    std::map<std::int32_t,const wand::Hp1ActorVisual*> actors;std::map<std::string,const wand::Hp1ActorVisual*> named;
    for(const auto& a:census.actors){actors.emplace(a.actor_reference,&a);named.emplace(AsciiFold(a.object_name),&a);}
    for(auto& e:out.entries){
        const auto self=actors.find(e.route.actor_reference);if(self==actors.end())continue;
        const auto path=named.find(AsciiFold(SerializedName(*self->second,"firstpath")));
        const auto station=named.find(AsciiFold(SerializedName(*self->second,"stationdestination")));
        if(path==named.end()||station==named.end())continue;
        ReturnFlightLeg leg{path->second->actor_reference,station->second->actor_reference,
            ActorLocalPosition(*path->second,start,yaw),ActorLocalPosition(*station->second,start,yaw),{}};
        if(!ResolveReturnLeg(actors,navigation,start,yaw,leg,true)||leg.waypoints.size()<2)continue;
        e.route.points.clear();for(const auto& p:leg.waypoints)e.route.points.push_back(frame.FromScene(p));
        HPVR_LOGI("[hpvr.quest.peeves.hub4] status=ROUTED actor=%d nodes=%zu",e.route.actor_reference,e.route.points.size());
    }
}
inline void LoadHub4Peeves(const wand::Hp1ActorVisualCensus& census,const std::vector<CharacterDraw>& draws,Hub4PeevesRuntime& out){
    out=Hub4PeevesRuntime{};
    for(auto& r:hpvr::quest::sneak2::LoadPeevesRoutes(census)){
        const auto d=std::ranges::find(draws,r.actor_reference,&CharacterDraw::actor_reference);
        if(d==draws.end()||r.points.empty())continue;
        out.entries.push_back({std::move(r),static_cast<std::size_t>(d-draws.begin())});
    }
    if(!out.entries.empty())HPVR_LOGI("[hpvr.quest.peeves.hub4] status=LOADED peeves=%zu",out.entries.size());
}
// hub4Peeves.waitforTrigger.Trigger -> patrol. Only the waiting state answers.
// A captured Peeves (cut state) has no Trigger: Lev4_Sneak CutScene16 casts him.
inline bool Hub4PeevesStaged(const Hub4PeevesRuntime::Entry& e,const IntroCutscene& scene){
    return scene.playing&&std::ranges::any_of(scene.tracks,[&](const auto& t){return !t.camera&&t.actor_reference==e.route.actor_reference;});
}
inline bool TriggerHub4Peeves(Hub4PeevesRuntime& p,std::string_view folded_tag,const IntroCutscene* scene=nullptr){
    bool any=false;
    for(auto& e:p.entries)if(e.route.tag==folded_tag&&e.phase==Hub4PeevesRuntime::Phase::Waiting&&!(scene&&Hub4PeevesStaged(e,*scene))){
        e.phase=Hub4PeevesRuntime::Phase::Flying;e.flown=0;any=true;
        HPVR_LOGI("[hpvr.quest.peeves.hub4] status=FLY actor=%d",e.route.actor_reference);
    }
    return any;
}
// Returns the damage of a Bump this frame: 5, then deaf to bumps for a second (hub4Peeves.bump/Timer).
inline unsigned AdvanceHub4Peeves(Hub4PeevesRuntime& p,float step,std::vector<CharacterDraw>& draws,const SneakRuntime& frame,
    const std::array<float,3>& player,const IntroCutscene& scene){
    unsigned damage=0;
    for(auto& e:p.entries){
        if(e.draw>=draws.size())continue;
        e.bump_cooldown=std::max(0.0F,e.bump_cooldown-step);
        // A cutscene that casts this Peeves (Lev4_Sneak's tower scene) owns his pose.
        if(Hub4PeevesStaged(e,scene)){e.staged=true;continue;}
        auto& d=draws[e.draw];
        if(std::exchange(e.staged,false)&&e.phase==Hub4PeevesRuntime::Phase::Flying)e.phase=Hub4PeevesRuntime::Phase::Arrived;  // released where the scene left him
        if(e.bump_cooldown<=0&&d.enabled&&!d.collision_disabled){
            const auto gap=SubtractVector(player,AddVector(d.base_origin,d.cutscene_offset));  // player: capsule centre
            if(std::hypot(gap[0],gap[2])<d.collision_radius+kPlayerCapsuleRadiusMeters&&
               gap[1]>d.collision_min_y-d.base_origin[1]-kPlayerCapsuleHalfHeightMeters&&gap[1]<d.collision_max_y-d.base_origin[1]+kPlayerCapsuleHalfHeightMeters){
                damage+=5;e.bump_cooldown=1;HPVR_LOGI("[hpvr.quest.peeves.hub4] status=BUMP actor=%d damage=5",e.route.actor_reference);}
        }
        const auto origin=frame.ToScene(e.route.start);
        if(e.phase==Hub4PeevesRuntime::Phase::Flying){
            const float length=hpvr::quest::sneak2::PeevesRouteLength(e.route);
            e.flown=std::min(length,e.flown+hpvr::quest::sneak2::kHub4PeevesAirSpeed*step);
            const auto at=frame.ToScene(hpvr::quest::sneak2::PeevesRoutePoint(e.route,e.flown));
            const auto ahead=frame.ToScene(hpvr::quest::sneak2::PeevesRoutePoint(e.route,std::min(length,e.flown+10)));
            for(unsigned k=0;k<3;++k)d.cutscene_offset[k]=at[k]-origin[k];
            if(const auto v=SubtractVector(ahead,at);std::hypot(v[0],v[2])>.001F)d.desired_yaw=std::atan2(v[0],v[2]);
            const char* clip=d.clips.contains("fly")?"fly":d.clips.contains("hover")?"hover":nullptr;
            if(clip&&d.active_clip!=clip){d.active_clip=clip;d.animation_time=0;d.animation_loop=true;}
            if(e.flown>=length){e.phase=Hub4PeevesRuntime::Phase::Arrived;HPVR_LOGI("[hpvr.quest.peeves.hub4] status=AT_STATION actor=%d",e.route.actor_reference);}
            continue;
        }
        // At the station: retail atStation -> patrol with firstPath spent -> idleLoop with
        // idleAnimName None, so he keeps his flight loop and no longer turns toward Harry.
        if(e.phase==Hub4PeevesRuntime::Phase::Arrived){
            const char* clip=d.clips.contains("fly")?"fly":d.clips.contains("hover")?"hover":nullptr;
            if(clip&&d.active_clip!=clip){d.active_clip=clip;d.animation_time=0;d.animation_loop=true;}
            continue;
        }
        // waitforTrigger: loop 'look' (when cooked) and turn toward Harry.
        if(d.clips.contains("look")&&d.active_clip!="look"){d.active_clip="look";d.animation_time=0;d.animation_loop=true;}
        const auto here=AddVector(d.base_origin,d.cutscene_offset);const auto v=SubtractVector(player,here);
        if(std::hypot(v[0],v[2])>.01F)d.desired_yaw=std::atan2(v[0],v[2]);
    }
    return damage;
}
// After a checkpoint restore: an offset Peeves already left (a flight cut short by
// the save resumes as arrived at its restored spot).
inline void RestoreHub4Peeves(Hub4PeevesRuntime& p,const std::vector<CharacterDraw>& draws){
    for(auto& e:p.entries){
        const bool moved=e.draw<draws.size()&&std::ranges::any_of(draws[e.draw].cutscene_offset,[](float v){return std::abs(v)>1e-4F;});
        e.phase=moved?Hub4PeevesRuntime::Phase::Arrived:Hub4PeevesRuntime::Phase::Waiting;e.flown=0;e.staged=false;e.bump_cooldown=0;
    }
}

// baseChar CutWalkAnim / CutTalkAnim / CutIdleAnim of the Sneak2 story cast (Fred
// trot/Talk/breath, George trot/Talk/Breathe, Dumbledore Walk/talk2/Breathe). The cast
// cook renames clips (trot->run, talk->talk2|talk1, breath and the idle sequence ->
// breathe), so each authored name resolves to its cooked name and is bound only when
// the cast member's cooked draw has it; otherwise the interpreter's default stays.
// Only these classes are bound, so the sneak guards and Nick keep their clips.
inline std::string CookedStoryCastClip(std::string name,const CharacterDraw& draw,bool idle){
    if(name=="none")name.clear();
    if(name.empty())return {};
    if(draw.clips.contains(name))return name;
    if(name=="breath")name="breathe";
    else if(name=="trot")name="run";
    else if(name=="talk")name=draw.clips.contains("talk1")?"talk1":"talk2";
    if(draw.clips.contains(name))return name;
    return idle&&draw.clips.contains("breathe")?"breathe":std::string{};  // the cooked idle sequence
}
inline std::size_t BindSneakStoryCastClips(ChallengeRuntime& challenge,const wand::Hp1ActorVisualCensus& census,
                                           const std::vector<CharacterDraw>& draws){
    std::size_t bound=0;
    const auto clip=[](const wand::Hp1ActorVisual& a,std::string_view name){return AsciiFold(SerializedName(a,std::string(name)));};
    for(auto& [ref,scene]:challenge.scenes)for(auto& track:scene.tracks){
        (void)ref;if(track.camera)continue;
        const auto a=std::ranges::find(census.actors,track.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        if(a==census.actors.end())continue;
        const auto cls=AsciiFold(a->qualified_class_name);
        if(cls!="harrypotter.fred"&&cls!="harrypotter.george"&&cls!="tut1.tut1dumbledore")continue;
        const auto d=std::ranges::find(draws,track.actor_reference,&CharacterDraw::actor_reference);
        if(d==draws.end())continue;
        if(const auto w=CookedStoryCastClip(clip(*a,"cutwalkanim"),*d,false);!w.empty())track.walk_clip=w;
        if(const auto t=CookedStoryCastClip(clip(*a,"cuttalkanim"),*d,false);!t.empty())track.talk_clip=t;
        if(const auto i=CookedStoryCastClip(clip(*a,"cutidleanim"),*d,true);!i.empty())track.idle_clip=i;
        ++bound;
    }
    return bound;
}
