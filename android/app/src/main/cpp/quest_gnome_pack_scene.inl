// Tut1Gnome hide / ambush / bean theft on every row that runs the gnome
// AI (kMapGnomes and the shared generic path: maps 1, 3, 5, 6, 7, 14, 17, 23).
// The rules are gnome_ambush (quest_gnome_ambush.h, first used by Lev3_PreDungeon,
// which keeps its own runtime); this file binds the census homes, sweeps the
// moves with MoveChallengeGnome (these rooms are not flat) and owns the beans
// DropBeans throws (hpvr/quest_loose_beans.h). Include after
// quest_predungeon_scene.inl.
// Deviations: a gnome sees at most 24 m (gnome::CanSee); a cook without
// runnormal/sidestep/look/tauntass/tauntjump shows the bite run and the idle.

std::array<float,3> MoveChallengeGnome(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& feet,
    const std::array<float,3>& requested);  // quest_gnome_movement.inl

struct GnomePackMember {
    gnome_ambush::Tuning tuning;
    float blocked=0;                   // seconds of asked but refused motion
};
struct GnomePack {
    PreDungeonRuntime run;             // gnomes only: shares the owner / cue helpers
    std::vector<GnomePackMember> members;
};

bool LoadGnomePack(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<CharacterDraw>& draws,GnomePack& output){
    output={};
    const auto homes=level_scan::GnomeHomes(census);
    if(!homes)return false;
    for(const auto& home:*homes){
        const auto draw=std::ranges::find(draws,home.gnome,&CharacterDraw::actor_reference);
        const auto actor=std::ranges::find(census.actors,home.gnome,&wand::Hp1ActorVisual::actor_reference);
        if(draw==draws.end()||actor==census.actors.end())continue;
        auto spot=draw->base_origin;
        if(home.safespot)if(const auto point=std::ranges::find(census.actors,home.safespot,&wand::Hp1ActorVisual::actor_reference);point!=census.actors.end())
            spot=ActorLocalPosition(*point,start,yaw);
        if(!std::ranges::all_of(spot,[](float v){return std::isfinite(v)&&std::abs(v)<4000;}))return false;
        PreDungeonGnome g;g.actor=home.gnome;g.spawn=draw->base_origin;
        g.state=g.initial=gnome_ambush::Make(g.spawn,spot,0x9E3779B9U^static_cast<std::uint32_t>(home.gnome));
        GnomePackMember member;
        for(const auto& p:actor->serialized_properties){
            const auto key=AsciiFold(p.name);float number=0;std::int32_t whole=0;
            if(p.value.size()!=4)continue;
            std::memcpy(&number,p.value.data(),4);std::memcpy(&whole,p.value.data(),4);
            if(key=="fattackdelaytime"&&std::isfinite(number))member.tuning.attack_delay=std::clamp(number,0.F,600.F);
            if(key=="groundspeed"&&std::isfinite(number)&&number>0)member.tuning.speed=std::min(number,2000.F)*kMetersPerUnrealUnit;
            if(key=="idamagecaused")member.tuning.damage=static_cast<unsigned>(std::clamp(whole,0,100));
        }
        member.tuning.touch_radius=gnome::kCollisionRadiusMeters+kPlayerCapsuleRadiusMeters;
        if(!draw->clips.contains("tauntass"))member.tuning.taunt_anim_max=0;
        output.run.gnomes.push_back(std::move(g));output.members.push_back(member);
    }
    output.run.loaded=!output.run.gnomes.empty();
    if(output.run.loaded)HPVR_LOGI("[hpvr.quest.gnomes.pack] status=READY gnomes=%zu",output.run.gnomes.size());
    return output.run.loaded;
}

// Trigger: waitforTrigger -> hide; waitforAttack -> attackHarry.
bool TriggerPackGnome(GnomePack& pack,std::int32_t reference,const std::array<float,3>& harry){
    for(auto& g:pack.run.gnomes)if(g.actor==reference){
        if(gnome_ambush::Wake(g.state))return true;
        if(g.state.phase!=gnome_ambush::Phase::Lurking)return false;
        gnome_ambush::Input in;in.harry=harry;gnome_ambush::detail::StartChase(g.state,in);return true;
    }
    return false;
}

// After a checkpoint, restart or map entry: a woken gnome hides again from where
// the save left it, a beaten one belongs to gnome::Motion.
void ResetGnomePack(GnomePack& pack,const std::vector<CharacterDraw>& draws,const std::set<std::int32_t>& active,
    const std::map<std::int32_t,unsigned>& hits){
    for(std::size_t i=0;i<pack.run.gnomes.size();++i){
        auto& g=pack.run.gnomes[i];g.state=g.initial;pack.members[i].blocked=0;
        if(const auto draw=std::ranges::find(draws,g.actor,&CharacterDraw::actor_reference);draw!=draws.end())
            g.state.position=AddVector(draw->base_origin,draw->cutscene_offset);
        if(const auto hit=hits.find(g.actor);hit!=hits.end()&&hit->second)(void)gnome_ambush::Defeat(g.state);
        else if(active.contains(g.actor))(void)gnome_ambush::Wake(g.state);
    }
}

inline const char* GnomePackClip(const CharacterDraw& a,std::string_view clip){
    for(const auto* name:{"runnormal","sidestep","look","tauntass","tauntjump","runattackbite","breath"})
        if(clip==name&&a.clips.contains(name))return name;
    return (clip=="runnormal"||clip=="runattackbite")&&a.clips.contains("runattackbite")?"runattackbite":"breathe";
}

PreDungeonStep AdvanceGnomePack(GnomePack& pack,std::vector<CharacterDraw>& actors,const std::vector<CollisionTriangle>& collision,
    const std::array<float,3>& body,unsigned harry_beans,const std::vector<loose_beans::Bean>& loose,float seconds,
    std::vector<std::array<float,3>>* dropped_from){
    using gnome_ambush::Phase;
    PreDungeonStep result;pack.run.sounds.clear();
    if(!pack.run.loaded||!std::isfinite(seconds)||seconds<=0)return result;
    std::vector<std::array<float,3>> beans;std::vector<std::size_t> original;
    for(std::size_t i=0;i<loose.size();++i){beans.push_back(loose[i].position);original.push_back(i);}
    for(std::size_t i=0;i<pack.run.gnomes.size();++i){
        auto& g=pack.run.gnomes[i];auto& member=pack.members[i];
        const auto a=std::ranges::find(actors,g.actor,&CharacterDraw::actor_reference);
        if(a==actors.end()||!a->enabled||!gnome_ambush::Undefeated(g.state))continue;
        const auto feet=g.state.position;
        auto eye=feet;eye[1]+=gnome::kCollisionHalfHeightMeters;
        gnome_ambush::Input in;in.harry=body;in.harry_beans=harry_beans-std::min(harry_beans,result.beans_dropped);
        // The trace is only read while the gnome lurks or chases.
        in.sees_harry=(g.state.phase==Phase::Lurking||g.state.phase==Phase::Chasing)&&gnome::CanSee(collision,eye,body);
        in.loose_beans=&beans;in.can_jump=a->clips.contains("tauntjump");
        if(const auto clip=a->clips.find(a->active_clip);!a->animation_loop&&clip!=a->clips.end())
            in.clip_finished=a->animation_time>=clip->second.duration;
        auto tuning=member.tuning;
        // The cylinders must overlap in height too: a gnome cannot bite through a floor.
        if(std::abs(body[1]-eye[1])>kPlayerCapsuleHalfHeightMeters+gnome::kCollisionHalfHeightMeters)tuning.touch_radius=-1;
        const auto out=gnome_ambush::Advance(g.state,in,seconds,tuning);
        result.damage=std::max(result.damage,out.damage);result.beans_dropped+=out.beans_dropped;
        if(out.beans_dropped&&dropped_from)dropped_from->push_back(eye);
        if(out.bean_taken>=0){
            const auto index=static_cast<std::size_t>(out.bean_taken);
            result.beans_taken.push_back(original[index]);
            beans.erase(beans.begin()+out.bean_taken);original.erase(original.begin()+out.bean_taken);
        }
        auto asked=SubtractVector(g.state.position,feet);asked[1]=0;
        const float length=std::hypot(asked[0],asked[2]);
        if(length>1e-5F){
            g.state.position=MoveChallengeGnome(collision,feet,asked);
            const float moved=std::hypot(g.state.position[0]-feet[0],g.state.position[2]-feet[2]);
            member.blocked=moved<length*.25F?member.blocked+seconds:0;
        }
        // FindHide gives a trail point one second (TimeoutAttack); moveto(hidespot) times out in place.
        if(g.state.phase==Phase::Retreating&&member.blocked>1){member.blocked=0;gnome_ambush::detail::StartChase(g.state,in);}
        else if(g.state.phase==Phase::Hiding&&member.blocked>2){member.blocked=0;gnome_ambush::detail::Enter(g.state,Phase::Lurking);}
        else if(g.state.phase==Phase::Chasing&&member.blocked>2&&!in.sees_harry){member.blocked=0;gnome_ambush::detail::Enter(g.state,Phase::Retreating);}
        a->cutscene_offset=SubtractVector(g.state.position,a->base_origin);a->desired_yaw=g.state.yaw;a->collision_disabled=false;
        if(const auto* clip=GnomePackClip(*a,out.clip);a->clips.contains(clip)&&(a->active_clip!=clip||a->animation_loop!=out.loop)){
            a->active_clip=clip;a->animation_time=0;a->animation_loop=out.loop;}
        for(const auto& [sound,variant]:{std::pair{out.sound,out.variant},std::pair{out.extra_sound,out.extra_variant}})
            if(const auto name=gnome_ambush::SoundName(sound,variant);!name.empty())pack.run.sounds.emplace_back(std::string(name),eye);
    }
    return result;
}

// The dropped bean's mesh: Rand(5) over the colours, here over the beans the row cooks.
inline const BeanDraw* LooseBeanMesh(const std::vector<BeanDraw>& beans,std::uint32_t id){
    const auto count=static_cast<std::uint32_t>(std::ranges::count(beans,0U,&BeanDraw::kind));
    if(!count)return nullptr;
    auto pick=(id*2654435761U>>16U)%count;
    for(const auto& bean:beans)if(bean.kind==0&&pick--==0)return &bean;
    return nullptr;
}

// JellyBean falling / HitWall trace against the level (movers included).
float LooseBeanTrace(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& origin,
    const std::array<float,3>& direction,std::array<float,3>* normal){
    constexpr float reach=1.5F;float nearest=std::numeric_limits<float>::infinity();
    for(const auto& t:collision::Near(triangles,std::min(origin[0],origin[0]+direction[0]*reach),std::max(origin[0],origin[0]+direction[0]*reach),
            std::min(origin[2],origin[2]+direction[2]*reach),std::max(origin[2],origin[2]+direction[2]*reach))){
        bool near=true;
        for(unsigned a=0;a<3&&near;++a){
            const float end=origin[a]+direction[a]*reach;
            near=std::max(origin[a],end)>=t.minimum[a]&&std::min(origin[a],end)<=t.maximum[a];
        }
        if(!near)continue;
        const float facing=DotVector(t.normal,direction);
        if(std::abs(facing)<1e-6F)continue;
        const float distance=DotVector(t.normal,SubtractVector(t.vertices[0],origin))/facing;
        if(distance<0||distance>=nearest)continue;
        const auto at=AddVector(origin,ScaleVector(direction,distance));
        const auto on=ClosestPointOnTriangle(at,t);const auto off=SubtractVector(at,on);
        if(DotVector(off,off)>1e-6F)continue;
        nearest=distance;if(normal)*normal=ScaleVector(t.normal,facing>0?-1.F:1.F);
    }
    return nearest;
}
