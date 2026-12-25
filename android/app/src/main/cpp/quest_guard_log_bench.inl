// Desk bench sneak probes for the cloak maps 22/23 (Lev4_Sneak, Lev4_Sneak2). Observation only: nothing here
// changes a guard, Harry or the event graph. Developer PCVR bench builds only: quest_scene.cpp includes this under
// HPVR_DEVELOPER_MAPS && HPVR_PCVR, after quest_chase_bench.inl.
//   `guards`          one [hpvr.bench.guard] line per guard (and `guards points`: every PatrolPoint and station too).
//   `guardlog <s>`    every <s> seconds one line per active guard; every mode change of any guard is logged at once.
//   `waitguard ...`   (xr_vulkan_smoke.cpp) the script clock holds until a guard is far from / near a point or in a mode,
//                     as a player who watches Filch's lantern waits for him to walk away.
namespace {
const char* BenchGuardModeName(hpvr::quest::sneak::Mode m){
    using M=hpvr::quest::sneak::Mode;
    switch(m){case M::Dormant:return "Dormant";case M::Patrol:return "Patrol";case M::PatrolPause:return "PatrolPause";case M::Idle:return "Idle";
        case M::RunToStation:return "RunToStation";case M::RunLocation:return "RunLocation";case M::LookAround:return "LookAround";
        case M::Jump:return "Jump";case M::Caught:return "Caught";}
    return "?";
}
struct BenchGuardStore{std::map<std::int32_t,int> mode;float clock=0,next=0;const void* owner=nullptr;} bench_guard_store;
}  // namespace

bool QuestScene::BenchGuardQuery(const std::string& name,std::array<float,3>* position,std::string* mode,bool* sees,
                                const std::array<float,3>& body) const{
    const auto& s=*state_;
    if(!s.sneak.loaded){  // grounds snails / tentacula (BenchGuards): position and mode; they never "see"
        for(const auto& g:BenchGuards())if(g.name==name){if(position)*position=g.scene;if(mode)*mode=g.mode;if(sees)*sees=false;return true;}
        return false;
    }
    const auto& world=s.sneak.session.world();
    for(const auto& g:world.guards()){
        if(g.name!=name&&std::to_string(g.actor_reference)!=name)continue;
        if(position)*position=s.sneak.ToScene(g.location);
        if(mode)*mode=BenchGuardModeName(g.mode);
        if(sees){
            const auto& triangles=s.collision_triangles;const auto& runtime=s.sneak;
            const hpvr::quest::sneak::SightFn sight=[&triangles,&runtime](const hpvr::quest::sneak::Vec3& from,const hpvr::quest::sneak::Vec3& to){
                const auto a=runtime.ToScene(from),b=runtime.ToScene(to);
                const auto d=SubtractVector(b,a);const float length=std::sqrt(DotVector(d,d));
                return length<=.001F||BasicRayDistance(triangles,a,ScaleVector(d,1.0F/length))>=length-.05F;
            };
            hpvr::quest::sneak::PlayerView view{};view.position=runtime.FromScene(body);
            *sees=g.mode!=hpvr::quest::sneak::Mode::Dormant&&world.CanSee(g,view,sight);
        }
        return true;
    }
    return false;
}

void QuestScene::BenchGuards(const std::array<float,3>& body,bool active_only,bool points,const char* why){
    const auto& s=*state_;
    if(!s.sneak.loaded){if(!active_only)HPVR_LOGI("[hpvr.bench.guard] status=NO_SNEAK_MAP");return;}
    const auto& world=s.sneak.session.world();
    if(points){
        for(const auto& p:world.points()){const auto at=s.sneak.ToScene(p.location);
            HPVR_LOGI("[hpvr.bench.guard] point=%s tag=%s at=%.2f,%.2f,%.2f next=%s pause=%.1f anim=%s",p.name.c_str(),p.tag.c_str(),at[0],at[1],at[2],
                p.next>=0?world.points()[static_cast<std::size_t>(p.next)].name.c_str():"-",p.pause_seconds,p.pause_anim.c_str());}
        for(const auto& st:world.stations()){const auto at=s.sneak.ToScene(st.location);
            HPVR_LOGI("[hpvr.bench.guard] station=%s tag=%s at=%.2f,%.2f,%.2f guard=%s next=%s",st.name.c_str(),st.tag.c_str(),at[0],at[1],at[2],
                st.actor_name.c_str(),st.next_patrol.c_str());}
    }
    for(const auto& g:world.guards()){
        if(active_only&&g.mode==hpvr::quest::sneak::Mode::Dormant)continue;
        const auto at=s.sneak.ToScene(g.location),to=s.sneak.ToScene(g.target);
        bool sees=false;(void)BenchGuardQuery(g.name,nullptr,nullptr,&sees,body);
        const float harry=std::hypot(at[0]-body[0],at[2]-body[2]);
        const char* point=g.point>=0&&static_cast<std::size_t>(g.point)<world.points().size()?world.points()[static_cast<std::size_t>(g.point)].name.c_str():"-";
        HPVR_LOGI("[hpvr.bench.guard] %s t=%.1f g=%s mode=%s pos=%.2f,%.2f,%.2f yaw=%.0f pt=%s to=%.2f,%.2f harry=%.2f sees=%d body=%.2f,%.2f,%.2f",
            why,bench_guard_store.clock,g.name.c_str(),BenchGuardModeName(g.mode),at[0],at[1],at[2],g.yaw*57.2957795F,point,to[0],to[2],harry,sees?1:0,
            body[0],body[1],body[2]);
    }
}

void QuestScene::BenchGuardTick(float seconds,const std::array<float,3>& body,float period){
    auto& b=bench_guard_store;
    if(b.owner!=state_.get()){b={};b.owner=state_.get();}
    b.clock+=seconds;
    const auto& s=*state_;
    if(!s.sneak.loaded)return;
    bool changed=false;
    for(const auto& g:s.sneak.session.world().guards()){
        const int m=static_cast<int>(g.mode);const auto it=b.mode.find(g.actor_reference);
        if(it==b.mode.end()||it->second!=m){changed=changed||it!=b.mode.end();b.mode[g.actor_reference]=m;}
    }
    if(changed)BenchGuards(body,true,false,"MODE");
    if(period>0&&b.clock>=b.next){b.next=b.clock+period;BenchGuards(body,true,false,"TICK");}
}
