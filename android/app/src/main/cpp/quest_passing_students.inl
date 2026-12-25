// HPBase.TriggerSpwnBsChrOnPPnt outside Lev_Tut1 (Lev3_Intro TriggerSpwnBsChrOnPPnt3/4):
// when Tut1Hermione passes, a student appears on StartPatrolPoint, walks the PatrolPoint chain and
// leaves at bDestroyPawn. Lev_Tut1's ChildSystem moves and draws them, with an ambient patrol student of
// the same class as the model (gen_fem_0 / gen_male_0 defaults: walkAnimName run, GroundSpeed 200 / 150).
struct PassingZone {
    std::string tag,proximity;
    std::array<float,3> position{};
    float radius=0,height=0;
    bool fired=false;  // bTriggerOnceOnly
};
inline bool LoadPassingStudents(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<CharacterDraw>& draws,ChildSystem& children,std::vector<PassingZone>& zones){
    children={};zones.clear();
    std::map<std::string,const wand::Hp1ActorVisual*> points;
    for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="engine.patrolpoint")points.emplace(AsciiFold(a.object_name),&a);
    for(const auto& a:census.actors){
        if(AsciiFold(a.qualified_class_name)!="hpbase.triggerspwnbschronppnt"||!a.location_serialized)continue;
        ChildSpawner spawner;spawner.tag=AsciiFold(a.object_name);  // both placed triggers share the class tag
        PassingZone zone;zone.tag=spawner.tag;zone.position=ActorLocalPosition(a,start,yaw);
        zone.radius=SerializedFloat(a,"collisionradius",0,40)*kMetersPerUnrealUnit;
        zone.height=SerializedFloat(a,"collisionheight",0,40)*kMetersPerUnrealUnit;
        for(const auto& p:a.serialized_properties){
            const auto key=AsciiFold(p.name);
            if((key!="basechartospawn"&&key!="classproximitytype")||!p.object_reference_serialized||p.object_path.empty())continue;
            std::string cls;for(const auto& part:p.object_path){if(!cls.empty())cls+='.';cls+=AsciiFold(part);}
            if(key=="classproximitytype"){zone.proximity=cls;continue;}
            const auto model=std::ranges::find_if(draws,[&](const auto& d){return AsciiFold(d.class_name)==cls&&d.clips.contains("run")&&d.clips.contains("breathe");});
            if(model!=draws.end())spawner.choices.push_back({model->actor_reference,
                std::clamp(SerializedFloat(a,"basechargroundspeed",std::max<std::int64_t>(0,p.array_index),cls.find("gen_male")!=std::string::npos?150:200)*kMetersPerUnrealUnit,.2F,8.F)});
        }
        std::set<std::string> visited;
        for(auto next=SerializedName(a,"startpatrolpoint_objectname");points.contains(next)&&visited.insert(next).second;){
            const auto& point=*points.at(next);bool destroy=false;
            for(const auto& p:point.serialized_properties)
                if(AsciiFold(p.name)=="bdestroypawn"&&p.boolean_value_serialized)destroy=p.boolean_value;
            spawner.path.push_back({ActorLocalPosition(point,start,yaw),std::max(0.F,SerializedFloat(point,"pausetime",0,0)),destroy});
            if(destroy)break;
            next=SerializedName(point,"nextpatrol_objectname");
        }
        if(zone.proximity.empty()||spawner.choices.empty()||spawner.path.size()<2){
            HPVR_LOGE("[hpvr.quest.passing] status=SKIPPED trigger=%s choices=%zu points=%zu",a.object_name.c_str(),spawner.choices.size(),spawner.path.size());
            continue;
        }
        children.spawners.push_back(std::move(spawner));zones.push_back(std::move(zone));
    }
    HPVR_LOGI("[hpvr.quest.passing] status=LOADED triggers=%zu",zones.size());
    return !zones.empty();
}
inline void AdvancePassingStudents(ChildSystem& children,std::vector<PassingZone>& zones,const std::vector<CharacterDraw>& draws,
    std::vector<DoorDraw>& doors,const std::vector<CollisionTriangle>& collision,float step){
    for(auto& zone:zones)if(!zone.fired)for(const auto& a:draws){
        if(!a.enabled||AsciiFold(a.class_name)!=zone.proximity)continue;
        auto d=SubtractVector(AddVector(a.base_origin,a.cutscene_offset),zone.position);
        if(std::hypot(d[0],d[2])>zone.radius||std::abs(d[1])>zone.height+2)continue;
        zone.fired=true;EmitChildEvent(children,doors,collision,zone.tag);break;
    }
    AdvanceChildren(children,doors,collision,step);
}
inline void ResetPassingStudents(ChildSystem& children,std::vector<PassingZone>& zones){
    children.pending.clear();children.actors.clear();children.time=0;
    for(auto& spawner:children.spawners)spawner.next_choice=0;
    for(auto& zone:zones)zone.fired=false;
}

// ---- Checkpoint field ----
// Beans that lie on the floor, spent triggers and students under way: one last, optional field of
// the CHALLENGE_WORLD bank. It is written only when there is something to keep, so other banks stay
// byte for byte what they were, and a bank without it means "nothing dropped, triggers armed".
inline constexpr std::string_view kLooseObjectsMagic="OBJECTS1";
inline std::string LooseObjectsField(const loose_beans::Field& beans,const std::vector<PassingZone>& zones,const ChildSystem& children){
    const bool passing=std::ranges::any_of(zones,&PassingZone::fired);
    if(beans.beans().empty()&&!passing)return {};
    std::ostringstream out;out<<std::setprecision(9)<<kLooseObjectsMagic<<' '<<beans.beans().size();
    for(const auto& bean:beans.beans()){for(const float v:bean.position)out<<' '<<v;out<<' '<<bean.id;}
    out<<' '<<(passing?zones.size():0);
    if(passing){
        for(const auto& zone:zones)out<<' '<<zone.fired;
        out<<' '<<std::ranges::count_if(children.actors,&ChildInstance::active);
        for(const auto& a:children.actors)if(a.active){
            out<<' '<<a.model_reference<<' '<<a.spawner<<' '<<a.waypoint;for(const float v:a.position)out<<' '<<v;
            out<<' '<<a.speed<<' '<<a.yaw<<' '<<a.pause;}
    }
    std::ostringstream quoted;quoted<<' '<<std::quoted(out.str());return quoted.str();
}
// Leaves its arguments alone unless the whole field is valid.
inline bool RestoreLooseObjects(const std::string& field,loose_beans::Field& beans,std::vector<PassingZone>& zones,ChildSystem& children){
    std::istringstream in(field);std::string magic;std::size_t count=0;
    const auto finite=[](float v){return std::isfinite(v)&&std::abs(v)<2000;};
    if(!(in>>magic>>count)||magic!=kLooseObjectsMagic||count>loose_beans::kMaximum)return false;
    std::vector<loose_beans::Bean> lying;
    for(std::size_t i=0;i<count;++i){
        loose_beans::Bean bean;for(auto& v:bean.position)in>>v;
        if(!(in>>bean.id)||!std::ranges::all_of(bean.position,finite))return false;
        lying.push_back(bean);
    }
    if(!(in>>count)||(count&&count!=zones.size()))return false;
    std::vector<bool> fired(count);std::vector<ChildInstance> walkers;
    if(count){
        for(std::size_t i=0;i<count;++i){bool value=false;if(!(in>>value))return false;fired[i]=value;}
        std::size_t under_way=0;if(!(in>>under_way)||under_way>zones.size())return false;
        for(std::size_t i=0;i<under_way;++i){
            ChildInstance a;in>>a.model_reference>>a.spawner>>a.waypoint;for(auto& v:a.position)in>>v;
            if(!(in>>a.speed>>a.yaw>>a.pause)||a.spawner>=children.spawners.size()||a.waypoint>=children.spawners[a.spawner].path.size()||
                !std::ranges::all_of(a.position,finite)||!finite(a.yaw)||!finite(a.pause)||a.pause<0||!(a.speed>=.2F&&a.speed<=8)||
                std::ranges::none_of(children.spawners[a.spawner].choices,[&](const auto& c){return c.model_reference==a.model_reference;}))return false;
            walkers.push_back(a);
        }
    }
    if(HasOptionalCheckpointField(in))return false;
    beans.Clear();for(const auto& bean:lying)beans.Lay(bean.position,bean.id);
    for(std::size_t i=0;i<count;++i)zones[i].fired=fired[i];
    if(count)children.actors=std::move(walkers);
    return true;
}
