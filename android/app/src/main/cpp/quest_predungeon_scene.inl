// Lev3_PreDungeon runtime adapter. The rules live in the
// portable headers (quest_predungeon.h, quest_patrol_loop.h,
// quest_gnome_ambush.h, quest_merchant.h); this file only converts the owned
// census into the scene's local metric frame and moves CharacterDraws.
// Included from quest_scene.cpp after quest_grounds_scene.inl.

struct PreDungeonWalker {
    std::int32_t actor=0;
    std::size_t walker=0;              // index into PreDungeonRuntime::route.walkers
    std::array<float,3> spawn{};       // local actor Location
    patrol_loop::State state;
    patrol_loop::State initial;
};
struct PreDungeonGnome {
    std::int32_t actor=0;
    std::array<float,3> spawn{};
    gnome_ambush::State state;
    gnome_ambush::State initial;
};
struct PreDungeonRuntime {
    predungeon::Metadata metadata;
    patrol_loop::Route route;          // metadata.patrol in the local frame (meters)
    std::vector<PreDungeonWalker> walkers;
    std::vector<PreDungeonGnome> gnomes;
    std::set<std::int32_t> parked;
    std::vector<std::pair<std::string,std::array<float,3>>> sounds;
    bool loaded=false;
};

[[maybe_unused]] bool LoadPreDungeonRuntime(const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,PreDungeonRuntime& output){
    std::string why;
    auto metadata=predungeon::LoadMetadata(census,&why);
    if(!metadata){HPVR_LOGE("[hpvr.quest.predungeon] status=REJECTED reason=%s",why.c_str());return false;}
    std::map<std::int32_t,const wand::Hp1ActorVisual*> by_ref;
    for(const auto& actor:census.actors)by_ref.emplace(actor.actor_reference,&actor);
    const auto local=[&](std::int32_t ref,std::array<float,3>& out){
        const auto found=by_ref.find(ref);
        if(found==by_ref.end()||!found->second->location_serialized)return false;
        out=ActorLocalPosition(*found->second,start,yaw);
        return std::ranges::all_of(out,[](float v){return std::isfinite(v)&&std::abs(v)<2000;});
    };
    PreDungeonRuntime result;
    result.route=metadata->patrol;
    for(auto& point:result.route.points){
        if(!local(point.actor,point.position))return false;
        if(point.use_look_dir){
            // Route frame {X,Z,Y}: (sin a, cos a) in Unreal (X,Y) -> package (Y,Z,-X) -> ActorLocalPosition's yaw.
            const auto d=RotateYaw({std::cos(point.look_yaw),0.F,-std::sin(point.look_yaw)},yaw);
            point.look_yaw=std::atan2(d[0],d[2]);
        }
    }
    for(auto& walker:result.route.walkers)walker.speed*=kMetersPerUnrealUnit;
    for(std::size_t i=0;i<result.route.walkers.size();++i){
        PreDungeonWalker w;w.actor=result.route.walkers[i].actor;w.walker=i;
        if(!local(w.actor,w.spawn))return false;
        w.state=w.initial=patrol_loop::Start(result.route,result.route.walkers[i],w.spawn);
        result.walkers.push_back(std::move(w));
    }
    for(const auto& home:metadata->gnomes){
        PreDungeonGnome g;g.actor=home.gnome;
        std::array<float,3> hidespot{};
        if(!local(home.gnome,g.spawn)||!local(home.safespot,hidespot))return false;
        g.state=g.initial=gnome_ambush::Make(g.spawn,hidespot,0x9E3779B9U^static_cast<std::uint32_t>(home.gnome)); // per-gnome Rand() seed
        result.gnomes.push_back(std::move(g));
    }
    result.parked.insert(metadata->parked.begin(),metadata->parked.end());
    result.metadata=std::move(*metadata);
    result.loaded=true;
    output=std::move(result);
    HPVR_LOGI("[hpvr.quest.predungeon] status=LOADED walkers=%zu gnomes=%zu parked=%zu",
        output.walkers.size(),output.gnomes.size(),output.parked.size());
    return true;
}

// baseChar bFollowPatrolPoints walkers on another walking map (Lev3_Lumos
// gen_male_0: PatrolPoint23 -> 24 -> 25 -> 23, GroundSpeed 100) on the same patrol_loop
// rules and PREDUNGEON bank; no gnomes. False (and nothing loaded) without walkers.
bool LoadPatrolWalkers(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<CharacterDraw>& draws,PreDungeonRuntime& output){
    output={};
    auto route=patrol_loop::LoadRoute(census);
    if(!route)return false;
    std::map<std::int32_t,const wand::Hp1ActorVisual*> by_ref;
    for(const auto& actor:census.actors)by_ref.emplace(actor.actor_reference,&actor);
    const auto local=[&](std::int32_t ref,std::array<float,3>& out){
        const auto found=by_ref.find(ref);
        if(found==by_ref.end()||!found->second->location_serialized)return false;
        out=ActorLocalPosition(*found->second,start,yaw);
        return std::ranges::all_of(out,[](float v){return std::isfinite(v)&&std::abs(v)<2000;});
    };
    PreDungeonRuntime result;result.route=std::move(*route);
    for(auto& point:result.route.points){
        if(!local(point.actor,point.position))return false;
        if(point.use_look_dir){
            const auto d=RotateYaw({std::cos(point.look_yaw),0.F,-std::sin(point.look_yaw)},yaw);
            point.look_yaw=std::atan2(d[0],d[2]);
        }
    }
    for(std::size_t i=0;i<result.route.walkers.size();++i){
        auto& walker=result.route.walkers[i];walker.speed*=kMetersPerUnrealUnit;
        if(std::ranges::none_of(draws,[&](const auto& d){return d.actor_reference==walker.actor;}))continue;  // not cast
        PreDungeonWalker w;w.actor=walker.actor;w.walker=i;
        if(!local(w.actor,w.spawn))return false;
        w.state=w.initial=patrol_loop::Start(result.route,walker,w.spawn);
        result.walkers.push_back(std::move(w));
    }
    if(result.walkers.empty())return false;
    result.loaded=true;output=std::move(result);
    HPVR_LOGI("[hpvr.quest.patrol] status=LOADED walkers=%zu points=%zu",output.walkers.size(),output.route.points.size());
    return true;
}

// Cast filter used by LoadOwnedCharacters for this map: the listed classes,
// minus designer-parked pawns (Crabbe, Goyle and 4 students off-map).
[[maybe_unused]] bool PreDungeonDrawsActor(const PreDungeonRuntime& runtime,std::string_view cls,std::int32_t reference){
    return predungeon::CastClassAllowed(cls)&&!runtime.parked.contains(reference);
}
[[maybe_unused]] bool PreDungeonDrawsActor(const wand::Hp1ActorVisualCensus& census,std::string_view cls,std::int32_t reference){
    if(!predungeon::CastClassAllowed(cls))return false;
    const auto parked=level_scan::ParkedCharacters(census);
    return std::ranges::find(parked,reference)==parked.end();
}

// MapEventKind::actor_trigger on a Tut1Gnome (Mover10 Event=Gnome1).
[[maybe_unused]] bool WakePreDungeonGnome(PreDungeonRuntime& runtime,std::int32_t reference){
    for(auto& g:runtime.gnomes)if(g.actor==reference)return gnome_ambush::Wake(g.state);
    return false;
}
// The ambush owns an undefeated gnome's pose; the generic
// gnome::Motion path takes over only after DefeatPreDungeonGnome.
bool PreDungeonOwnsGnome(const PreDungeonRuntime& runtime,std::int32_t reference){
    if(!runtime.loaded)return false;
    for(const auto& g:runtime.gnomes)if(g.actor==reference)return gnome_ambush::Undefeated(g.state);
    return false;
}
// Flipendo hit: from here gnome::Motion owns knockback/dizzy/seated.
[[maybe_unused]] bool DefeatPreDungeonGnome(PreDungeonRuntime& runtime,std::int32_t reference){
    for(auto& g:runtime.gnomes)if(g.actor==reference)return gnome_ambush::Defeat(g.state);
    return false;
}

// Tut1Gnome knockback/stunned voice once gnome::Motion owns a defeated
// gnome: knockback begin plays fall1-5; stunned plays PlayDazedSound on entry and
// each time the 2 s downbreath loop finds Harry within 200 uu (gnome::Phase::Dizzy
// re-entry, kDizzyProximityMeters). Returns the cue for a phase change, else None.
[[maybe_unused]] gnome_ambush::Sound PreDungeonDefeatedCue(gnome::Phase before,gnome::Phase after){
    if(before==after)return gnome_ambush::Sound::None;
    if(after==gnome::Phase::Knockback)return gnome_ambush::Sound::Fall;
    if(after==gnome::Phase::Dizzy)return gnome_ambush::Sound::Dazed;
    return gnome_ambush::Sound::None;
}
// The Rand() variant on that gnome's own stream ("" for a silent case or an unknown gnome).
[[maybe_unused]] std::string PreDungeonGnomeCue(PreDungeonRuntime& runtime,std::int32_t reference,gnome_ambush::Sound sound){
    if(sound==gnome_ambush::Sound::None)return {};
    for(auto& g:runtime.gnomes)if(g.actor==reference)return std::string(gnome_ambush::RollSound(g.state,sound));
    return {};
}

// Row gate for Lev3_PreDungeon's BlockAll walls (AppendBlockAllFences).
bool UsesPreDungeonBlockAll(unsigned map_id){return IsPreDungeonQuestMap(map_id);}

// Mover.PostBeginPlay: every bSlave mover whose Tag is a mover's
// AttachTag is SetBase'd to it (world_audio::ResolveMoverAttachments), so it
// rides the master while its own TriggerToggle keeps working (SetInitialState
// runs after PostBeginPlay). Lev3_PreDungeon: the PeepHole flap Mover7 rides
// Fred's sliding portrait Mover5 (Frame, KeyPos z +112). Translation only: the
// rider's grid_offset (zero on every non-grid mover) carries the master pivot's
// displacement, which MoverPoint, the collision rebuild and the draw already add.
// Returns true when a rider moved.
[[maybe_unused]] bool FollowSlaveMovers(std::vector<DoorDraw>& doors,const std::map<std::int32_t,std::int32_t>& attachments){
    bool moved=false;
    for(const auto& [child,parent]:attachments){
        const auto rider=std::ranges::find(doors,child,&DoorDraw::actor_reference);
        const auto master=std::ranges::find(doors,parent,&DoorDraw::actor_reference);
        if(rider==doors.end()||master==doors.end()||rider==master||rider->grid)continue;
        const auto offset=SubtractVector(MoverPoint(*master,master->pivot),master->pivot);
        if(!std::ranges::all_of(offset,[](float v){return std::isfinite(v);})||offset==rider->grid_offset)continue;
        rider->grid_offset=offset;rider->grid_target=offset;moved=true;
    }
    return moved;
}

// The beans DropBeans threw, for the gnomes' PickupBeans scan.
[[maybe_unused]] std::vector<std::array<float,3>> LooseBeanPositions(const loose_beans::Field& field){
    std::vector<std::array<float,3>> out;for(const auto& bean:field.beans())out.push_back(bean.position);return out;}

struct PreDungeonStep {
    unsigned damage=0;
    unsigned beans_dropped=0;          // remove from Harry, spawn loose beans at his feet
    std::vector<std::size_t> beans_taken; // indices into the caller's loose-bean list
};

[[maybe_unused]] PreDungeonStep AdvancePreDungeon(PreDungeonRuntime& s,std::vector<CharacterDraw>& actors,
    const std::vector<CollisionTriangle>& collision,const std::array<float,3>& body,unsigned harry_beans,
    const std::vector<std::array<float,3>>& loose_beans,float seconds,bool controlled,std::int32_t speaker){
    PreDungeonStep result;s.sounds.clear();
    if(!s.loaded||!std::isfinite(seconds)||seconds<=0)return result;
    const auto actor_for=[&](std::int32_t ref)->CharacterDraw*{
        const auto a=std::ranges::find(actors,ref,&CharacterDraw::actor_reference);return a==actors.end()?nullptr:&*a;};
    const auto visible=[&](const std::array<float,3>& from,const std::array<float,3>& to){
        const auto d=SubtractVector(to,from);const float len=std::sqrt(DotVector(d,d));
        return len<.001F||BasicRayDistance(collision,from,ScaleVector(d,1/len))>=len-.03F;};
    for(auto& w:s.walkers){
        auto* a=actor_for(w.actor);if(!a||!a->enabled)continue;
        const auto step=patrol_loop::Advance(s.route,s.route.walkers[w.walker],w.state,seconds,controlled||speaker==w.actor);
        if(controlled||speaker==w.actor)continue;
        a->cutscene_offset=SubtractVector(step.position,w.spawn);
        a->desired_yaw=step.yaw;
        std::string clip=step.clip.empty()?std::string("breathe"):step.clip;
        if(clip=="talk")clip=a->clips.contains("talk2")?"talk2":"talk1";  // cooked name of PauseAnim 'Talk'
        if(!a->clips.contains(clip))clip="breathe";
        if(a->clips.contains(clip)&&a->active_clip!=clip){a->active_clip=clip;a->animation_time=0;a->animation_loop=true;}
    }
    if(controlled)return result;
    std::vector<std::array<float,3>> beans=loose_beans;
    std::vector<std::size_t> original(beans.size());
    for(std::size_t i=0;i<original.size();++i)original[i]=i;
    for(auto& g:s.gnomes){
        auto* a=actor_for(g.actor);if(!a||!a->enabled||!gnome_ambush::Undefeated(g.state))continue;
        gnome_ambush::Input in;in.harry=body;in.harry_beans=harry_beans>=result.beans_dropped?harry_beans-result.beans_dropped:0;
        in.sees_harry=visible(AddVector(g.state.position,{0,.4F,0}),body);
        in.loose_beans=&beans;
        in.can_jump=a->clips.contains("tauntjump");  // waitforAttack 1-in-3 tauntjump
        if(const auto clip=a->clips.find(a->active_clip);!a->animation_loop&&clip!=a->clips.end())
            in.clip_finished=a->animation_time>=clip->second.duration;
        const auto out=gnome_ambush::Advance(g.state,in,seconds);
        result.damage=std::max(result.damage,out.damage);result.beans_dropped+=out.beans_dropped;
        if(out.bean_taken>=0){
            const auto index=static_cast<std::size_t>(out.bean_taken);
            result.beans_taken.push_back(original[index]);
            beans.erase(beans.begin()+out.bean_taken);original.erase(original.begin()+out.bean_taken);
        }
        a->cutscene_offset=SubtractVector(g.state.position,g.spawn);a->desired_yaw=g.state.yaw;
        if(a->clips.contains(out.clip)&&a->active_clip!=out.clip){a->active_clip=out.clip;a->animation_time=0;a->animation_loop=out.loop;}
        // The retail Rand() variant of each cue (gnome_ambush::SoundName); a silent case emits nothing.
        for(const auto& [sound,variant]:{std::pair{out.sound,out.variant},std::pair{out.extra_sound,out.extra_variant}})
            if(const auto name=gnome_ambush::SoundName(sound,variant);!name.empty())s.sounds.emplace_back(std::string(name),g.state.position);
    }
    return result;
}

// Clip ownership: a patrol walker owns its clip (walk / PauseAnim), so the
// charms student idle pass (quest_charms_runtime.inl) skips it instead of forcing breathe.
[[maybe_unused]] bool PatrolOwnsActor(const PreDungeonRuntime& s,std::int32_t ref){
    return s.loaded&&std::ranges::any_of(s.walkers,[&](const auto& w){return w.actor==ref;});}
[[maybe_unused]] void CharmsStudentIdle(CharacterDraw& actor,std::int32_t speaker,const PreDungeonRuntime& patrol){
    if(speaker==actor.actor_reference||PatrolOwnsActor(patrol,actor.actor_reference))return;
    actor.active_clip="breathe";actor.animation_loop=true;}

[[maybe_unused]] std::string SavePreDungeon(const PreDungeonRuntime& s){
    std::ostringstream out;out<<"PREDUNGEON 1 "<<std::setprecision(9)<<s.walkers.size();
    for(const auto& w:s.walkers){out<<' '<<w.actor<<' '<<w.state.target<<' '<<w.state.paused<<' '<<w.state.pause_left<<' '<<w.state.yaw;
        for(float v:w.state.position)out<<' '<<v;}
    out<<' '<<s.gnomes.size();
    for(const auto& g:s.gnomes){out<<' '<<g.actor<<' '<<static_cast<unsigned>(g.state.phase)<<' '<<g.state.clock<<' '<<g.state.yaw;
        for(float v:g.state.position)out<<' '<<v;}
    return out.str();
}
// Transactional. A gnome restored mid-chase drops its path trace and retreats
// straight home; the original behaviour only needs the trace while chasing.
[[maybe_unused]] bool RestorePreDungeon(PreDungeonRuntime& s,const std::string& text){
    if(text.size()>16384)return false;
    auto next=s;std::istringstream in(text);std::string magic;unsigned version=0;std::size_t count=0;
    if(!(in>>magic>>version>>count)||magic!="PREDUNGEON"||version!=1||count!=next.walkers.size())return false;
    const auto finite=[](float v){return std::isfinite(v)&&std::abs(v)<2000;};
    for(auto& w:next.walkers){std::int32_t ref=0;
        if(!(in>>ref>>w.state.target>>w.state.paused>>w.state.pause_left>>w.state.yaw)||ref!=w.actor||
           w.state.target>=next.route.points.size()||!finite(w.state.pause_left)||w.state.pause_left<0||!finite(w.state.yaw))return false;
        for(auto& v:w.state.position)if(!(in>>v)||!finite(v))return false;
    }
    if(!(in>>count)||count!=next.gnomes.size())return false;
    for(auto& g:next.gnomes){std::int32_t ref=0;unsigned phase=0;
        if(!(in>>ref>>phase>>g.state.clock>>g.state.yaw)||ref!=g.actor||phase>static_cast<unsigned>(gnome_ambush::Phase::Defeated)||
           !finite(g.state.clock)||g.state.clock<0||!finite(g.state.yaw))return false;
        for(auto& v:g.state.position)if(!(in>>v)||!finite(v))return false;
        g.state.phase=static_cast<gnome_ambush::Phase>(phase);g.state.trail.clear();
        if(g.state.phase==gnome_ambush::Phase::Chasing||g.state.phase==gnome_ambush::Phase::Retreating)g.state.phase=gnome_ambush::Phase::Hiding;
    }
    in>>std::ws;if(!in.eof())return false;
    s=std::move(next);return true;
}
[[maybe_unused]] void ResetPreDungeon(PreDungeonRuntime& s){
    for(auto& w:s.walkers)w.state=w.initial;
    for(auto& g:s.gnomes)g.state=g.initial;
}
