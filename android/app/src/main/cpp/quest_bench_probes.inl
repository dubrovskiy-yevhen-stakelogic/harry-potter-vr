// Desk bench probes. PCVR developer builds only: quest_scene.cpp includes this under
// HPVR_DEVELOPER_MAPS && HPVR_PCVR, after quest_bench_runtime.inl. Nothing here runs in Quest or release builds;
// the per-frame tracker is called from the bench block of xr_vulkan_smoke.cpp.
//   [hpvr.bench.pickup] one line per pickup life event (hpvr/quest_bench_probes.h): RESTED|FLOATING at level start,
//                       SPAWNED, RESTED|FLOATING when it stops, STUCK_AIRBORNE, COLLECTED, DESPAWNED.
//   [hpvr.bench.dump]   input-script command `dump`: every interactive actor once, with its state.
namespace {
struct BenchActorInfo {
    std::string cls, name;
    std::array<float,3> position{};  // scene metres (ActorLocalPosition)
    std::string spawns;              // folded SpawnClass of a SpawnThingy (e.g. hprops.redblackstripebean)
};
struct BenchLevelData {
    std::map<std::int32_t,BenchActorInfo> actors;  // the level's census, by reference
    std::map<std::uint32_t,float> mesh_bottom;     // pickup vertex range first -> lowest frame-0 vertex Y, metres
    std::map<std::int32_t,std::string> content_class;  // chest/cauldron/vase content pickup id -> retail class
    unsigned load=0;
};
// Levels load on a worker thread into a new QuestScene while the old one still runs: the loader leaves its data
// in `pending`, and the scene that ticks next under a new State takes it over.
struct BenchProbeStore {
    std::mutex mutex;
    std::unique_ptr<BenchLevelData> pending;
    BenchLevelData level;
    const void* owner=nullptr;
    bench_probes::PickupTracker tracker;
    unsigned loads=0;
} bench_probe;
bool BenchAdopt(const void* owner){
    auto& b=bench_probe;
    if(b.owner==owner)return true;
    std::lock_guard lock(b.mutex);
    if(!b.pending)return false;
    b.level=std::move(*b.pending);b.pending.reset();b.owner=owner;b.tracker.Reset();
    return true;
}

const char* BenchPickupKind(unsigned kind){
    switch(kind){case 0:return "bean";case 1:return "frog";case 2:return "card";case 3:return "star";case 4:return "card";}
    return "pickup";
}
// The placed actor behind a pickup or source reference: chest reward 0x2000000+chest*16+slot and spawned pickup
// 0x30000000+spawner(+repeat stride) resolve to the chest / SpawnThingy.
std::int32_t BenchPlacedActor(std::int32_t ref){
    if(ref>=0x20000000&&ref<chest::kSpawnedPickupBase)return (ref-0x20000000)/16;
    if(chest::SpawnRepeat(ref)>=0)return (ref-chest::kSpawnedPickupBase)%chest::kSpawnRepeatStride;
    return ref;
}
std::string BenchLabel(std::int32_t ref){
    if(!ref)return "STATIC";
    const auto placed=BenchPlacedActor(ref);
    const auto found=bench_probe.level.actors.find(placed);
    std::string label=found==bench_probe.level.actors.end()?"unknown":found->second.cls+"/"+found->second.name;
    label+="#"+std::to_string(placed);
    if(placed!=ref){
        if(ref<chest::kSpawnedPickupBase)label+=".slot"+std::to_string((ref-0x20000000)%16);
        else if(const int repeat=chest::SpawnRepeat(ref);repeat>0)label+=".repeat"+std::to_string(repeat);
    }
    return label;
}
std::string BenchPos(const std::array<float,3>& p){
    char text[64];std::snprintf(text,sizeof(text),"%.2f,%.2f,%.2f",p[0],p[1],p[2]);return text;
}
// Walkable floor straight below `p` (vertical ray against the level's current collision, movers included).
bool BenchFloorBelow(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& p,float* floor){
    return bench_probes::FloorBelow(triangles,p,[](const CollisionTriangle& t,float x,float z,float* h){
        if(std::abs(t.normal[1])<kWalkableNormalY||x<t.minimum[0]-.001F||x>t.maximum[0]+.001F||z<t.minimum[2]-.001F||z>t.maximum[2]+.001F)return false;
        return CollisionTriangleHeightAtXZ(t,x,z,h);},floor);
}
struct BenchGap {bool found=false;float bottom=0,origin=0;};  // lowest drawn point and origin above the floor
BenchGap BenchPickupGap(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& origin,float mesh_bottom){
    BenchGap gap;float floor=0;
    const std::array<float,3> bottom{origin[0],origin[1]+std::min(0.0F,mesh_bottom),origin[2]};
    if(!BenchFloorBelow(triangles,bottom,&floor))return gap;
    gap.found=true;gap.bottom=bottom[1]-floor;gap.origin=origin[1]-floor;return gap;
}
// Floor gaps, plus for a placed pickup how far its origin sits from the retail Location (authored_dy_m: 0 = the
// port draws it at the authored height, so a gap there is the level's own).
std::string BenchGapText(const BenchGap& g,std::int32_t ref,const std::array<float,3>& origin){
    std::string text=g.found?"":"floor_gap_m=NO_FLOOR origin_gap_m=NO_FLOOR";
    char number[96];
    if(g.found){std::snprintf(number,sizeof(number),"floor_gap_m=%.3f origin_gap_m=%.3f",g.bottom,g.origin);text=number;}
    if(const auto a=bench_probe.level.actors.find(ref);a!=bench_probe.level.actors.end()){
        std::snprintf(number,sizeof(number)," authored_dy_m=%.3f",origin[1]-a->second.position[1]);text+=number;}
    return text;
}
// One observed pickup: what the tracker needs plus what the log line prints.
struct BenchPickupView {
    std::uint64_t key=0;
    const char* kind="bean";
    std::int32_t ref=0,source=0;
    std::int32_t class_ref=0;  // census actor whose class labels it: the placed pickup, or the mesh donor of a loose bean
    bool mesh_donor=false;     // random_frogs::kModel: lends its mesh, never drawn or taken; not a pickup of the level
    std::string class_name;    // retail class when no census actor carries it (spawned beans)
    unsigned card_id=0;
    std::array<float,3> position{};
    float mesh_bottom=0;
    bool shown=false,taken=false;
    std::string origin_kind;  // "", "gnome_drop", "barrage"
};
constexpr std::uint64_t BenchKey(unsigned family,std::uint32_t id){return (std::uint64_t(family)<<32)|id;}

// Declared beside PickupDrawable in quest_scene.cpp (same anonymous namespace); called by the level loader.
void BenchRememberLevel(const std::vector<GpuVertex>& vertices,const std::vector<BeanDraw>& pickups,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    auto data=std::make_unique<BenchLevelData>();auto& b=*data;
    for(const auto& a:census.actors){
        auto& info=b.actors[a.actor_reference];info={AsciiFold(a.qualified_class_name),a.object_name,ActorLocalPosition(a,start,yaw),{}};
        for(const auto& prop:a.serialized_properties)if(AsciiFold(prop.name)=="spawnclass"&&!prop.object_path.empty())
            info.spawns=AsciiFold(prop.object_path.size()>1?prop.object_path[prop.object_path.size()-2]+"."+prop.object_path.back():prop.object_path.back());
    }
    // Labels for container contents (ids chest::RewardActor(source,slot)), by the rule LoadOwnedBeans spawns
    // them with: bRandomBeans/bRandomBean (True by class default) rolls one of the five HProps bean classes per slot with
    // the source's seed; otherwise the instance EjectedObjects[slot] (TransformInto for a vase). A slot the instance does
    // not name takes the class default, which the census does not carry: it is labelled with the parent HProps.JellyBean.
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        const bool cauldron=cls=="hprops.bronzecauldron",chest_actor=chest::IsChest(cls),vase=cls.starts_with("hprops.flipendovase");
        if(!cauldron&&!chest_actor&&!vase)continue;
        bool random=!vase;
        std::map<unsigned,std::string> named;
        for(const auto& prop:a.serialized_properties){
            const auto key=AsciiFold(prop.name);const auto slot=unsigned(std::max<std::int64_t>(0,prop.array_index));
            if(key==(cauldron?"brandombean":"brandombeans")&&prop.boolean_value_serialized)random=prop.boolean_value&&!vase;
            if((key=="ejectedobjects"||(vase&&key=="transforminto"))&&!prop.object_path.empty()){
                const auto name=AsciiFold(prop.object_path.back());
                named[vase?0:slot]=name=="chocolatefrog"?"harrypotter.chocolatefrog":"hprops."+name;
            }
        }
        constexpr std::array<const char*,5> types{"hprops.bluejellybean","hprops.greenjellybean","hprops.spottedjellybean",
            "hprops.greenpurplecheckerbean","hprops.redblackstripebean"};
        std::uint32_t seed=static_cast<std::uint32_t>(a.actor_reference);
        for(unsigned slot=0;slot<8;++slot){
            const auto id=chest::RewardActor(a.actor_reference,slot);if(!id)break;
            if(random){seed=seed*1664525U+1013904223U;b.content_class[id]=types[seed%types.size()];}
            else if(const auto f=named.find(slot);f!=named.end())b.content_class[id]=f->second;
            else b.content_class[id]="hprops.jellybean";
        }
        if(random)b.content_class[random_frogs::Pickup(a.actor_reference)]="harrypotter.chocolatefrog";
    }
    for(const auto& p:pickups){
        if(!p.count||p.first>vertices.size()||p.count>vertices.size()-p.first)continue;
        float lowest=std::numeric_limits<float>::infinity();
        for(std::size_t i=p.first;i<p.first+p.count;++i)lowest=std::min(lowest,vertices[i].position[1]);
        if(std::isfinite(lowest))b.mesh_bottom[p.first]=lowest;
    }
    std::lock_guard lock(bench_probe.mutex);
    b.load=++bench_probe.loads;
    HPVR_LOGI("[hpvr.bench.pickup] status=LEVEL_LOADED load=%u pickups=%zu actors=%zu",b.load,pickups.size(),census.actors.size());
    bench_probe.pending=std::move(data);
}

std::vector<BenchPickupView> BenchPickupViews(const std::vector<BeanDraw>& beans,const loose_beans::Field& loose,
    const EndingScene& ending,bool ending_active,const std::vector<ChallengeProp>& props,const ProgressSave& p,unsigned map_id,
    const CardPickupEffect& card_pickup,const std::array<float,3>& body){
    std::vector<BenchPickupView> out;out.reserve(beans.size()+loose.beans().size());
    const auto bottom=[](const BeanDraw& bean){const auto f=bench_probe.level.mesh_bottom.find(bean.first);return f==bench_probe.level.mesh_bottom.end()?0.0F:f->second;};
    for(const auto& bean:beans){
        BenchPickupView v;v.key=BenchKey(bean.kind,static_cast<std::uint32_t>(bean.actor_reference));v.kind=BenchPickupKind(bean.kind);
        v.ref=v.class_ref=bean.actor_reference;v.source=bean.source_actor;v.card_id=bean.card_id;v.mesh_bottom=bottom(bean);
        v.mesh_donor=bean.actor_reference==random_frogs::kModel;
        // Spawned contents carry no census actor: label them with their container's or spawner's class
        if(!bench_probe.level.actors.contains(bean.actor_reference)&&bean.kind!=2&&bean.kind!=4){  // a card is named by card_id
            if(bean.kind==1)v.class_name="harrypotter.chocolatefrog";
            else if(const auto f=bench_probe.level.content_class.find(bean.actor_reference);f!=bench_probe.level.content_class.end())v.class_name=f->second;
            else if(const auto s=bench_probe.level.actors.find(BenchPlacedActor(bean.source_actor));bean.actor_reference>=chest::kSpawnedPickupBase&&  // a repeat spawn names its SpawnThingy
                    s!=bench_probe.level.actors.end()&&!s->second.spawns.empty())v.class_name=s->second.spawns;
        }
        bool collecting=false;
        v.shown=PickupDrawable(bean,ending_active,props,p,map_id,card_pickup,&collecting);
        v.taken=collecting||std::ranges::binary_search(p.collected_beans,bean.actor_reference)||
            (map_id==0&&bean.kind==1&&p.frog_taken)||(bean.kind==2&&p.card_taken);
        v.position=BeanWorldPosition(bean);  // without the cosmetic spin bob
        if(bean.kind==2||bean.kind==4){v.position[1]=CardRenderHeight(bean,v.position[1],1);v.mesh_bottom=bean.card_min_y;}
        out.push_back(v);
    }
    // Tut1Gnome.DropBeans: a bean within 60 uu of Harry is taken (loose_beans::kAttract).
    for(const auto& bean:loose.beans()){
        BenchPickupView v;v.key=BenchKey(5,bean.id);v.ref=static_cast<std::int32_t>(bean.id);v.origin_kind="gnome_drop";
        v.shown=true;v.position=bean.position;
        // Tut1Gnome.DropBeans spawns one of five HProps JellyBean classes at random; the port draws a placed
        // bean's mesh, so that bean's class names it, else the JellyBean parent class.
        if(const auto* mesh=LooseBeanMesh(beans,bean.id)){v.mesh_bottom=bottom(*mesh);v.class_ref=mesh->actor_reference;}
        if(const auto f=bench_probe.level.actors.find(v.class_ref);v.class_ref==v.ref||f==bench_probe.level.actors.end()||
           !f->second.cls.starts_with("hprops."))v.class_name="hprops.jellybean";
        const auto d=SubtractVector(bean.position,body);v.taken=std::sqrt(DotVector(d,d))<loose_beans::kAttract*1.5F;
        out.push_back(v);
    }
    // Snapes_Office: the SpawnThingy bean barrage (beans fly and bounce; nothing to take).
    if(ending_active)for(const auto& flight:ending.barrage.flights()){
        BenchPickupView v;v.key=BenchKey(6,flight.serial);v.ref=static_cast<std::int32_t>(flight.serial);v.source=flight.spawner;
        v.origin_kind="barrage";v.shown=true;v.position=EndingToScene(ending,flight.Position());
        if(const auto mesh=ending.bean_mesh.find(flight.spawner);mesh!=ending.bean_mesh.end()&&mesh->second<beans.size()){
            v.mesh_bottom=bottom(beans[mesh->second]);v.class_ref=beans[mesh->second].actor_reference;}
        if(const auto f=bench_probe.level.actors.find(flight.spawner);f!=bench_probe.level.actors.end())v.class_name=f->second.spawns;
        out.push_back(v);
    }
    return out;
}
}  // namespace

// Called once per frame by the desk bench (xr_vulkan_smoke.cpp). `seconds` = this frame's world time; the
// tracker counts no airborne time while the world is paused or a menu is open.
void QuestScene::BenchProbeTick(float seconds){
    auto& s=*state_;auto& b=bench_probe;
    if(!BenchAdopt(state_.get()))return;
    auto body=s.last_player;body[1]-=kPlayerEyeHeightMeters;
    const auto views=BenchPickupViews(s.beans,s.loose_beans,s.ending,s.ending.active,s.challenge.props,s.frontend.progress,s.map_id,s.card_pickup,body);
    std::vector<bench_probes::PickupSample> samples;samples.reserve(views.size());
    std::map<std::uint64_t,const BenchPickupView*> by_key;
    for(const auto& v:views)if(!v.mesh_donor){samples.push_back({v.key,v.shown,v.taken,v.position});by_key[v.key]=&v;}
    const bool running=!IsWorldPaused()&&!IsFrontEndVisible();
    static std::map<std::uint64_t,BenchPickupView> last;  // a vanished loose bean is no longer in `views`
    for(const auto& change:b.tracker.Observe(samples,running?seconds:0)){
        const auto found=by_key.find(change.key);
        const BenchPickupView v=found!=by_key.end()?*found->second:last[change.key];
        const auto gap=BenchPickupGap(s.collision_triangles,change.position,v.mesh_bottom);
        const char* status="?";const char* phase="";
        switch(change.event){
        case bench_probes::PickupEvent::present_at_start:status=bench_probes::RestStatusName(gap.found?gap.bottom:0);phase=" phase=START";break;
        case bench_probes::PickupEvent::spawned:status="SPAWNED";break;
        case bench_probes::PickupEvent::rested:status=bench_probes::RestStatusName(gap.found?gap.bottom:0);break;
        case bench_probes::PickupEvent::stuck_airborne:status="STUCK_AIRBORNE";break;
        case bench_probes::PickupEvent::collected:status="COLLECTED";break;
        case bench_probes::PickupEvent::despawned:status="DESPAWNED";break;
        }
        const auto cls=b.level.actors.find(v.class_ref);  // a loose bean's serial is not a census reference
        HPVR_LOGI("[hpvr.bench.pickup] status=%s%s kind=%s actor_ref=%d class=%s card_id=%u source=%s%s%s pos=%s %s airborne_s=%.2f",
            status,phase,v.kind,v.ref,!v.class_name.empty()?v.class_name.c_str():cls!=b.level.actors.end()?cls->second.cls.c_str():"-",v.card_id,BenchLabel(v.source).c_str(),
            v.origin_kind.empty()?"":" origin=",v.origin_kind.c_str(),BenchPos(change.position).c_str(),BenchGapText(gap,v.origin_kind.empty()?v.ref:0,change.position).c_str(),change.airborne_seconds);
    }
    last.clear();for(const auto& v:views)last[v.key]=v;
}

// `dump`: every interactive actor once. Spell = what the shipped ActiveGestureSpell asks for when the wand is on it.
void QuestScene::BenchDump(){
    auto& s=*state_;const auto& c=s.challenge;const auto& p=s.frontend.progress;
    if(!BenchAdopt(state_.get())){HPVR_LOGE("[hpvr.bench.dump] status=NO_LEVEL");return;}
    const auto spell_for=[&](std::int32_t ref){
        const auto aim=s.aim_actor;const bool lock=s.wand_lock_valid;
        s.aim_actor=ref;s.wand_lock_valid=false;
        const auto spell=ActiveGestureSpell();
        s.aim_actor=aim;s.wand_lock_valid=lock;
        return BenchSpellName(spell);
    };
    const auto info=[&](std::int32_t ref){const auto f=bench_probe.level.actors.find(ref);return f==bench_probe.level.actors.end()?BenchActorInfo{"-","-",{}}:f->second;};
    const auto node_state=[&](std::int32_t ref){
        std::string text=ChallengeActivated(p,ref)?"fired":"unfired";
        if(const auto* n=c.graph.Find(ref))text+=std::string(n->active?",active":",inactive")+(n->consumed?",consumed":"");
        return text;
    };
    auto body=s.last_player;body[1]-=kPlayerEyeHeightMeters;
    const auto views=BenchPickupViews(s.beans,s.loose_beans,s.ending,s.ending.active,c.props,p,s.map_id,s.card_pickup,body);
    unsigned lines=0;
    const auto listed=static_cast<std::size_t>(std::ranges::count(views,false,&BenchPickupView::mesh_donor));
    HPVR_LOGI("[hpvr.bench.dump] status=BEGIN map=%u body=%s pickups=%zu props=%zu zones=%zu movers=%zu scenes=%zu",
        s.map_id,BenchPos(body).c_str(),listed,c.props.size(),c.spatial.size(),s.doors.size(),c.scenes.size());
    // Contents of a chest / statue / spawner: pickups whose source it is (or, for a statue, whose emission starts in it).
    const auto contents=[&](const ChallengeProp* prop,std::int32_t source){
        unsigned total=0,left=0,shown=0;
        for(std::size_t i=0;i<s.beans.size();++i){
            const auto& bean=s.beans[i];
            const bool mine=bean.source_actor&&(BenchPlacedActor(bean.source_actor)==source||
                (prop&&RewardStatue(prop->name)&&BeanSpawnerSource(bean,c.props).reference==prop->reference));
            if(!mine)continue;
            ++total;left+=!views[i].taken;shown+=views[i].shown;
        }
        char text[64];std::snprintf(text,sizeof(text),"total:%u,left:%u,shown:%u",total,left,shown);return std::string(text);
    };
    for(const auto& prop:c.props){
        const auto i=info(prop.reference);
        const auto center=ScaleVector(AddVector(prop.minimum,prop.maximum),.5F);
        const char* kind=chest::IsChest(prop.name)?"chest":RewardStatue(prop.name)||prop.name.find("statue")!=std::string::npos||
            prop.name.find("gargoyle")!=std::string::npos?"statue":dungeon::IngredientForClass(prop.name)?"pickup":prop.savebook?"savepoint":
            prop.spell_target?"spell_target":nullptr;
        if(!kind)continue;
        std::string state;
        if(chest::IsChest(prop.name)||prop.cauldron)state=ChallengeActivated(p,prop.reference)?(prop.activation_time>=0&&prop.activation_time<prop.animation_duration?"opening":"open"):"closed";
        else if(prop.breakable)state=ChallengeActivated(p,prop.reference)?"broken":"whole";
        else state=ChallengeActivated(p,prop.reference)?"used":"unused";
        // The spell trigger a statue answers through: the nearest spell zone inside its box (+1 m).
        std::string trigger;
        if(!std::strcmp(kind,"statue"))for(const auto& z:c.spatial)if(z.spell){
            bool inside=true;for(unsigned a=0;a<3;++a)if(z.position[a]<prop.minimum[a]-1||z.position[a]>prop.maximum[a]+1)inside=false;
            if(inside){trigger=" trigger="+BenchLabel(z.reference)+":"+node_state(z.reference)+":"+z.spell_name+" spell="+spell_for(z.reference);break;}
        }
        HPVR_LOGI("[hpvr.bench.dump] kind=%s ref=%d name=%s class=%s pos=%s box=%s..%s state=%s spell=%s contents=%s%s",kind,prop.reference,
            i.name.c_str(),prop.name.c_str(),BenchPos(center).c_str(),BenchPos(prop.minimum).c_str(),BenchPos(prop.maximum).c_str(),state.c_str(),
            spell_for(prop.reference),contents(&prop,prop.reference).c_str(),trigger.c_str());++lines;
    }
    // Statues the challenge layer does not own (Lev_Tut1 knights, decoration gargoyles): census place and how they are drawn.
    for(const auto& [ref,a]:bench_probe.level.actors){
        const bool statue=RewardStatue(a.cls)||a.cls=="hprops.knight"||a.cls.find("statue")!=std::string::npos||a.cls.find("gargoyle")!=std::string::npos;
        if(!statue||std::ranges::any_of(c.props,[&](const auto& prop){return prop.reference==ref;}))continue;
        const char* drawn=std::ranges::any_of(s.knights,[&](const auto& k){return k.actor==ref||std::hypot(k.origin[0]-a.position[0],k.origin[2]-a.position[2])<.5F;})?"knight":
            std::ranges::any_of(s.character_draws,[&](const auto& d){return d.actor_reference==ref;})?"character":"other_or_none";
        std::string trigger;
        for(const auto& z:c.spatial)if(z.spell&&std::hypot(z.position[0]-a.position[0],z.position[2]-a.position[2])<1.5F){
            trigger=" trigger="+BenchLabel(z.reference)+":"+node_state(z.reference)+":"+z.spell_name+" spell="+spell_for(z.reference);break;}
        HPVR_LOGI("[hpvr.bench.dump] kind=statue ref=%d name=%s class=%s pos=%s state=%s drawn=%s spell=%s contents=%s challenge_prop=0%s",ref,a.name.c_str(),
            a.cls.c_str(),BenchPos(a.position).c_str(),ChallengeActivated(p,ref)?"used":"unused",drawn,spell_for(ref),contents(nullptr,ref).c_str(),trigger.c_str());++lines;
    }
    for(const auto& z:c.spatial){
        const auto i=info(z.reference);
        const char* kind=z.checkpoint?"savepoint":z.spell?"spell_target":nullptr;
        if(!kind)continue;
        HPVR_LOGI("[hpvr.bench.dump] kind=%s ref=%d name=%s class=%s pos=%s state=%s spell=%s spell_name=%s tag=%s event=%s radius=%.2f contents=%s",
            kind,z.reference,i.name.c_str(),i.cls.c_str(),BenchPos(z.position).c_str(),node_state(z.reference).c_str(),
            z.spell?spell_for(z.reference):"-",z.spell?z.spell_name.c_str():"-",z.tag.c_str(),z.event.c_str(),z.radius,contents(nullptr,z.reference).c_str());++lines;
    }
    for(std::size_t index=0;index<views.size();++index){
        const auto& v=views[index];
        if(v.mesh_donor)continue;  // the random-frog mesh donor is no pickup of the level
        const auto gap=BenchPickupGap(s.collision_triangles,v.position,v.mesh_bottom);
        const auto i=info(v.class_ref);
        HPVR_LOGI("[hpvr.bench.dump] kind=%s ref=%d name=%s class=%s pickup=%s card_id=%u pos=%s state=%s source=%s%s%s %s",
            v.card_id||!std::strcmp(v.kind,"card")?"card":"pickup",v.ref,v.class_ref==v.ref?i.name.c_str():"-",v.class_name.empty()?i.cls.c_str():v.class_name.c_str(),v.kind,v.card_id,BenchPos(v.position).c_str(),
            v.taken?"taken":v.shown?"shown":"hidden",BenchLabel(v.source).c_str(),v.origin_kind.empty()?"":" origin=",v.origin_kind.c_str(),BenchGapText(gap,v.origin_kind.empty()?v.ref:0,v.position).c_str());++lines;
    }
    for(const auto& d:s.doors){
        const auto i=info(d.actor_reference);
        const bool door=i.cls.find("door")!=std::string::npos||i.name.find("door")!=std::string::npos||AsciiFold(d.tag).find("door")!=std::string::npos;
        const char* state=d.phase>=.999F?"open":d.phase<=.001F?"closed":d.opening?"opening":"closing";
        HPVR_LOGI("[hpvr.bench.dump] kind=%s ref=%d name=%s class=%s pos=%s state=%s phase=%.2f tag=%s initial=%s passable=%u",door?"door":"mover",
            d.actor_reference,i.name.c_str(),i.cls.c_str(),BenchPos(i.position).c_str(),state,d.phase,d.tag.c_str(),d.initial_state.c_str(),d.passable);++lines;
    }
    for(const auto& [ref,scene]:c.scenes){
        const bool queued=std::ranges::find(c.pending_scenes,ref)!=c.pending_scenes.end();
        HPVR_LOGI("[hpvr.bench.dump] kind=cutscene ref=%d name=%s pos=%s state=%s,%s",ref,scene.object_name.c_str(),BenchPos(info(ref).position).c_str(),
            c.active_scene==ref&&IsCutscenePlaying()?"playing":queued?"queued":"idle",node_state(ref).c_str());++lines;
        // A scene with a ChangeLevel / LoadLevel line is a level exit (the retail exits of most rows are such scenes).
        const std::string* exit_command=nullptr;
        for(const auto& track:scene.tracks)for(const auto& command:track.commands)if(!exit_command){
            const auto folded=AsciiFold(command);
            if(folded.starts_with("changelevel")||folded.starts_with("loadlevel"))exit_command=&command;
        }
        if(exit_command){
            HPVR_LOGI("[hpvr.bench.dump] kind=exit ref=%d name=%s class=cutscene pos=%s trigger=%s state=%s,%s command=%s",ref,scene.object_name.c_str(),
                BenchPos(info(ref).position).c_str(),BenchPos(scene.trigger_position).c_str(),c.active_scene==ref&&IsCutscenePlaying()?"playing":"idle",
                node_state(ref).c_str(),exit_command->c_str());++lines;
        }
    }
    for(const auto& n:c.graph.nodes()){
        const char* kind=n.kind==MapEventNodeKind::change_level?"exit":n.kind==MapEventNodeKind::checkpoint?"savepoint":
            n.kind==MapEventNodeKind::spell_trigger?"spell_target":nullptr;
        if(!kind)continue;
        if(n.kind!=MapEventNodeKind::change_level&&std::ranges::any_of(c.spatial,[&](const auto& z){return z.reference==n.actor_reference;}))continue;  // listed above
        HPVR_LOGI("[hpvr.bench.dump] kind=%s ref=%d name=%s class=%s pos=%s state=%s tag=%s event=%s target=%s graph_only=1",kind,n.actor_reference,
            n.object_name.c_str(),n.class_name.c_str(),BenchPos(info(n.actor_reference).position).c_str(),node_state(n.actor_reference).c_str(),
            n.tag.c_str(),n.event.c_str(),n.asset_path.c_str());++lines;
    }
    HPVR_LOGI("[hpvr.bench.dump] status=END lines=%u complete=%u next_level=%s",lines,c.complete,c.next_level.c_str());
}
