#include "hpvr/quest_sneak_ai.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <locale>
#include <numbers>
#include <sstream>

namespace hpvr::quest::sneak {
namespace {
constexpr std::size_t kMaximumActors=1024;
constexpr std::size_t kMaximumRoutes=6;
constexpr std::size_t kMaximumSaveBytes=32768;
constexpr float kTurnRate=50000.F*2*std::numbers::pi_v<float>/65536;  // RotationRate.Yaw
[[maybe_unused]] constexpr float kMaxStep=.1F;  // unused (NDK -Wunused-const-variable)

std::string Fold(std::string_view text){
    std::string out(text);
    for(auto& c:out)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
    if(out=="none")out.clear();
    return out;
}
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& a,std::string_view name,std::int64_t index=-1){
    const auto folded=Fold(name);
    for(const auto& p:a.serialized_properties)if(p.array_index==index&&Fold(p.name)==folded)return &p;
    return nullptr;
}
std::uint32_t Bits(const wand::Hp1ClassDefaultProperty* p){
    if(!p||p->value.size()!=4)return 0;
    return std::uint32_t(p->value[0])|(std::uint32_t(p->value[1])<<8U)|(std::uint32_t(p->value[2])<<16U)|(std::uint32_t(p->value[3])<<24U);
}
float Float(const wand::Hp1ActorVisual& a,std::string_view name,float fallback){
    const auto* p=Property(a,name);
    if(!p||p->value.size()!=4)return fallback;
    const float v=std::bit_cast<float>(Bits(p));
    return std::isfinite(v)?v:fallback;
}
float Int(const wand::Hp1ActorVisual& a,std::string_view name,float fallback){
    const auto* p=Property(a,name);
    if(!p||p->value.size()!=4)return fallback;
    return static_cast<float>(static_cast<std::int32_t>(Bits(p)));
}
bool Bool(const wand::Hp1ActorVisual& a,std::string_view name,bool fallback){
    const auto* p=Property(a,name);
    return p&&p->boolean_value_serialized?p->boolean_value:fallback;
}
std::string Name(const wand::Hp1ActorVisual& a,std::string_view name,std::int64_t index=-1){
    const auto* p=Property(a,name,index);
    return p&&p->text_value_serialized?Fold(p->text_value):std::string{};
}
Vec3 Location(const wand::Hp1ActorVisual& a){return {a.location_unreal.x,a.location_unreal.y,a.location_unreal.z};}
float YawRadians(std::int32_t units){return static_cast<float>(units%65536)*2*std::numbers::pi_v<float>/65536;}
bool Finite(const Vec3& v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
float Distance(const Vec3& a,const Vec3& b){
    const float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];return std::sqrt(x*x+y*y+z*z);
}
float DistanceXY(const Vec3& a,const Vec3& b){const float x=a[0]-b[0],y=a[1]-b[1];return std::sqrt(x*x+y*y);}
float WrapAngle(float a){
    while(a>std::numbers::pi_v<float>)a-=2*std::numbers::pi_v<float>;
    while(a<-std::numbers::pi_v<float>)a+=2*std::numbers::pi_v<float>;
    return a;
}
void TurnToward(Guard& g,float desired,float seconds){
    const float delta=WrapAngle(desired-g.yaw),step=kTurnRate*seconds;
    g.yaw=WrapAngle(std::abs(delta)<=step?desired:g.yaw+(delta>0?step:-step));
}
void Hash(std::uint64_t& h,std::string_view v){
    for(const char c:v){h^=static_cast<unsigned char>(c);h*=1099511628211ULL;}
    h^=0xffU;h*=1099511628211ULL;
}
bool Detecting(Mode m){
    return m==Mode::Patrol||m==Mode::Idle||m==Mode::RunToStation||m==Mode::RunLocation||m==Mode::LookAround;
}
bool Bumping(Mode m){return Detecting(m)||m==Mode::Jump;}
void Push(std::vector<Event>* events,EventKind kind,int guard,std::string_view key){
    if(events)events->push_back({kind,guard,std::string(key)});
}
}  // namespace

bool FilchKeyExists(std::string_view key){
    return std::ranges::any_of(kFilchDialogBank,[&](std::string_view k){return Fold(k)==Fold(key);});
}

std::string_view ModeName(Mode m){
    switch(m){
    case Mode::Dormant:return "Dormant";
    case Mode::Patrol:return "patrol";
    case Mode::PatrolPause:return "statePatrolPointPause";
    case Mode::Idle:return "Idle";
    case Mode::RunToStation:return "RuningToStation";
    case Mode::RunLocation:return "RunLocation";
    case Mode::LookAround:return "LookAround";
    case Mode::Jump:return "stateJump";
    case Mode::Caught:return "Caught";
    }
    return "?";
}

void World::Reset(){*this=World{};}

bool World::Load(const wand::Hp1ActorVisualCensus& census,std::string* error){
    const auto fail=[&](std::string message){if(error)*error=std::move(message);Reset();return false;};
    Reset();
    if(census.status!=wand::Hp1ProfileStatus::ok)return fail("census not ok");
    World w;
    w.fingerprint_=14695981039346656037ULL;
    for(const auto& a:census.actors){
        const auto cls=Fold(a.qualified_class_name);
        const bool filch=cls=="hub4.sneakfilch",norris=cls=="hub4.sneaknorris";
        if(!filch&&!norris&&cls!="engine.patrolpoint"&&cls!="hub4.sneakbasestation"&&cls!="hub4.sneaktostationnavpoint"&&
           cls!="hub4.triggertogglehascloak"&&cls!="hub4.takeallbeanstrigger")continue;
        if(w.guards_.size()+w.points_.size()+w.stations_.size()+w.nav_.size()>=kMaximumActors)return fail("too many sneak actors");
        if(a.actor_reference<=0||!Finite(Location(a)))return fail("invalid actor "+a.object_name);
        Hash(w.fingerprint_,cls);Hash(w.fingerprint_,a.object_name);
        const auto name=Fold(a.object_name),tag=Fold(a.tag);
        if(filch||norris){
            Guard g;g.actor_reference=a.actor_reference;g.name=name;g.tag=tag;
            g.kind=filch?Kind::Filch:Kind::Norris;
            g.location=g.spawn=Location(a);g.yaw=g.spawn_yaw=WrapAngle(YawRadians(a.rotation_units[1]));
            g.walk_speed=Float(a,"GroundSpeed",filch?50.F:60.F);
            g.run_speed=Int(a,"RunningSpeed",150.F);
            // Class defaults:
            // BaseSneakActor stone/wood/carpet 192/192/64; SneakNorris
            // overrides wood 384 and carpet 128.
            g.hear_stone=Float(a,"fOnStoneDistance",192.F);
            g.hear_wood=Float(a,"fOnWoodDistance",filch?192.F:384.F);
            g.hear_rug=Float(a,"fOnCarpetDistance",filch?64.F:128.F);
            g.sight_radius=Float(a,"SightRadius",1000.F);
            g.peripheral=std::clamp(Float(a,"PeripheralVision",.85F),-1.F,1.F);
            g.radius=a.collision_radius_serialized?a.collision_radius:(filch?40.F:30.F);
            g.height=a.collision_height_serialized?a.collision_height:(filch?51.F:30.F);
            g.eye_height=Float(a,"BaseEyeHeight",g.height*.75F);
            // SneakNorris jump defaults; Filch never jumps.
            g.jump_horizontal=Float(a,"fJumpHorizSpeed",400.F);
            g.jump_vertical=Float(a,"fJumpVertSpeed",700.F);
            g.cat_gravity=Float(a,"fCatGravity",750.F);
            g.calc_trajectory=Bool(a,"bCalcTrajectory",true);
            if(!(g.cat_gravity>0)||g.cat_gravity>100000)return fail("invalid guard gravity "+a.object_name);
            g.active=g.spawn_active=Bool(a,"bSneakActive",true);
            g.follow_patrol=Bool(a,"bFollowPatrolPoints",false);
            g.first_patrol_tag=Name(a,"firstPatrolPointTag");
            g.first_patrol_object=Name(a,"firstPatrolPointObjectName");
            if(g.walk_speed<=0||g.walk_speed>2000||g.run_speed<=0||g.run_speed>4000||g.radius<=0||g.height<=0)
                return fail("invalid guard "+a.object_name);
            w.guards_.push_back(std::move(g));
        }else if(cls=="engine.patrolpoint"){
            PatrolPoint p;p.actor_reference=a.actor_reference;p.name=name;p.tag=tag;p.location=Location(a);
            p.yaw=a.rotation_units[1];
            p.link_tag=Name(a,"PatrolPointLinkTag");
            p.next_tag=Name(a,"Nextpatrol");p.next_object=Name(a,"NextPatrol_ObjectName");
            p.patrol_anim=Name(a,"PatrolAnim");p.pause_anim=Name(a,"PauseAnim");p.event_to_send=Name(a,"EventToSend");
            p.pause_seconds=std::clamp(Float(a,"pausetime",0.F),0.F,600.F);
            p.jump_horizontal=Float(a,"fJumpHorizSpeed",0.F);p.jump_vertical=Float(a,"fJumpVertSpeed",0.F);
            w.points_.push_back(std::move(p));
        }else if(cls=="hub4.sneakbasestation"){
            Station s;s.actor_reference=a.actor_reference;s.name=name;s.tag=tag;s.location=Location(a);
            s.yaw=a.rotation_units[1];s.actor_name=Name(a,"SneakActorName");s.next_patrol=Name(a,"NextPatrolPoint");
            w.stations_.push_back(std::move(s));
        }else if(cls=="hub4.sneaktostationnavpoint"){
            NavPoint n;n.actor_reference=a.actor_reference;n.name=name;n.location=Location(a);
            for(std::size_t i=0;i<kMaximumRoutes;++i){
                const auto index=i==0?std::int64_t{-1}:static_cast<std::int64_t>(i);
                auto dest=Name(a,"szSneakBaseStationDest",index),next=Name(a,"szNextPathToBaseStation",index);
                if(!dest.empty())n.routes.push_back({std::move(dest),std::move(next)});
            }
            w.nav_.push_back(std::move(n));
        }else if(cls=="hub4.triggertogglehascloak")w.cloak_toggles_.push_back(a.actor_reference);
        else w.bean_takers_.push_back(a.actor_reference);
    }
    // Resolve links. PatrolPoint.Nextpatrol is a Tag; NextPatrol_ObjectName a Name.
    for(auto& p:w.points_){
        if(!p.next_tag.empty())p.next=w.FindPointByTag(p.next_tag);
        else if(!p.next_object.empty())p.next=w.FindPointByName(p.next_object);
        if((!p.next_tag.empty()||!p.next_object.empty())&&p.next<0)
            w.warnings_.push_back("patrol point "+p.name+" next unresolved");
    }
    for(auto& s:w.stations_){
        for(std::size_t i=0;i<w.guards_.size();++i)if(w.guards_[i].name==s.actor_name){s.guard=static_cast<int>(i);break;}
        // Retail resolves the station's NextPatrolPoint by object Name; one
        // Lev4_Sneak station stores a Tag instead, so fall back to Tag.
        s.next_point=w.FindPointByName(s.next_patrol);
        if(s.next_point<0)s.next_point=w.FindPointByTag(s.next_patrol);
        if(s.guard<0)w.warnings_.push_back("station "+s.name+" guard unresolved");
        if(!s.next_patrol.empty()&&s.next_point<0)w.warnings_.push_back("station "+s.name+" next patrol unresolved");
    }
    for(auto& n:w.nav_)for(const auto& r:n.routes){
        if(w.FindStation(r.station)<0)w.warnings_.push_back("nav "+n.name+" station "+r.station+" unknown");
        if(r.next!=r.station&&w.FindNav(r.next)<0)w.warnings_.push_back("nav "+n.name+" next "+r.next+" unknown");
    }
    for(auto& g:w.guards_){g.mode=Mode::Dormant;g.clip="breathe";}
    for(const auto& g:w.guards_)Hash(w.fingerprint_,g.name);
    *this=std::move(w);
    if(error)error->clear();
    return true;
}

int World::FindGuard(std::int32_t r) const {
    for(std::size_t i=0;i<guards_.size();++i)if(guards_[i].actor_reference==r)return static_cast<int>(i);
    return -1;
}
int World::FindStation(std::string_view n) const {
    const auto f=Fold(n);if(f.empty())return -1;
    for(std::size_t i=0;i<stations_.size();++i)if(stations_[i].name==f)return static_cast<int>(i);
    return -1;
}
int World::FindNav(std::string_view n) const {
    const auto f=Fold(n);if(f.empty())return -1;
    for(std::size_t i=0;i<nav_.size();++i)if(nav_[i].name==f)return static_cast<int>(i);
    return -1;
}
int World::FindPointByName(std::string_view n) const {
    const auto f=Fold(n);if(f.empty())return -1;
    for(std::size_t i=0;i<points_.size();++i)if(points_[i].name==f)return static_cast<int>(i);
    return -1;
}
int World::FindPointByTag(std::string_view t) const {
    const auto f=Fold(t);if(f.empty())return -1;
    for(std::size_t i=0;i<points_.size();++i)if(points_[i].tag==f)return static_cast<int>(i);
    return -1;
}

TriggerResult World::Trigger(std::int32_t r){
    if(const int g=FindGuard(r);g>=0){guards_[g].active=!guards_[g].active;return TriggerResult::GuardToggled;}
    for(std::size_t i=0;i<stations_.size();++i)if(stations_[i].actor_reference==r){
        const int g=stations_[i].guard;
        if(g>=0)guards_[g].pending_station=static_cast<int>(i);
        return TriggerResult::StationLured;
    }
    if(std::ranges::find(cloak_toggles_,r)!=cloak_toggles_.end())return TriggerResult::CloakToggle;
    if(std::ranges::find(bean_takers_,r)!=bean_takers_.end())return TriggerResult::TakeAllBeans;
    return TriggerResult::None;
}

bool World::Lure(std::string_view station_name){
    const int s=FindStation(station_name);
    if(s<0||stations_[s].guard<0)return false;
    guards_[stations_[s].guard].pending_station=s;return true;
}

void World::SetCaptured(std::int32_t r,bool captured){
    const auto it=std::ranges::find(captured_,r);
    if(captured&&it==captured_.end())captured_.push_back(r);
    if(!captured&&it!=captured_.end())captured_.erase(it);
}

bool World::Place(std::int32_t r,const Vec3& location,float yaw){
    const int g=FindGuard(r);
    if(g<0||!Finite(location)||!std::isfinite(yaw))return false;
    guards_[g].location=location;guards_[g].yaw=WrapAngle(yaw);return true;
}

bool World::CanSee(const Guard& g,const PlayerView& p,const SightFn& sight) const {
    const Vec3 eye{g.location[0],g.location[1],g.location[2]+g.eye_height};
    const Vec3 target=p.position;
    const float d=Distance(eye,target);
    if(!std::isfinite(d)||d>g.sight_radius)return false;
    if(d>1e-3F){
        const float fx=std::cos(g.yaw),fy=std::sin(g.yaw);
        const float dot=((target[0]-eye[0])*fx+(target[1]-eye[1])*fy)/d;
        if(dot<g.peripheral)return false;
    }
    return !sight||sight(eye,target);
}

bool World::Hears(const Guard& g,const PlayerView& p) const {
    if(!p.moving)return false;
    const float d=Distance(g.location,p.position);
    // Texture.FootstepSound defaults to FOOTSTEP_Stone (0), and a None
    // HitTexture also reads as 0, so an unclassified floor is stone.
    switch(p.surface){
    case Surface::Wood:return d<g.hear_wood;
    case Surface::Rug:return d<g.hear_rug;
    case Surface::Stone:case Surface::Unknown:return d<g.hear_stone;
    default:return false;
    }
}

bool World::Touches(const Guard& g,const PlayerView& p) const {
    return DistanceXY(g.location,p.position)<g.radius+p.radius&&
        std::abs(g.location[2]-p.position[2])<g.height+p.height;
}

void World::Enter(Guard& g,Mode m){
    g.mode=m;g.timer=0;g.phase_seconds=0;
    switch(m){
    case Mode::Dormant:case Mode::Idle:g.clip="breathe";break;
    case Mode::Patrol:g.clip="walk";break;
    case Mode::RunToStation:case Mode::RunLocation:g.clip="run";break;
    case Mode::LookAround:g.clip=g.kind==Kind::Filch?"holdlanternup":"look";break;
    case Mode::Jump:g.clip="stand2jump";break;
    case Mode::Caught:g.clip=g.kind==Kind::Filch?"look":"hiss";break;
    case Mode::PatrolPause:break;
    }
}

void World::StartPatrol(Guard& g){
    // A lure that left bFollowPatrolPoints off makes retail patrol fall into
    // its idle loop (still watching and listening).
    if(!g.follow_patrol){Enter(g,Mode::Idle);return;}
    if(g.point<0){
        g.point=!g.first_patrol_tag.empty()?FindPointByTag(g.first_patrol_tag):FindPointByName(g.first_patrol_object);
        g.last_point=g.point;
    }
    Enter(g,g.point<0?Mode::Idle:Mode::Patrol);
}

int World::ClosestPoint(const Guard& g,int a,int b) const {
    const std::string link=g.point>=0?points_[g.point].link_tag:std::string{};
    int best=-1;float best_d=100000;
    for(std::size_t i=0;i<points_.size();++i){
        const int idx=static_cast<int>(i);
        if(idx==a||idx==b||(!link.empty()&&points_[i].link_tag!=link))continue;
        const float d=Distance(g.location,points_[i].location);
        if(d<best_d){best_d=d;best=idx;}
    }
    return best;
}

bool World::StartRoute(int gi,int si,const SightFn& sight){
    auto& g=guards_[gi];
    g.station=si;
    const auto& station=stations_[si];
    int best=-1;float best_d=std::numeric_limits<float>::max();
    const Vec3 eye{g.location[0],g.location[1],g.location[2]};
    for(std::size_t i=0;i<nav_.size();++i){
        const float d=Distance(g.location,nav_[i].location);
        if(d>=best_d)continue;
        if(std::ranges::none_of(nav_[i].routes,[&](const NavRoute& r){return r.station==station.name;}))continue;
        if(sight&&!sight(eye,nav_[i].location))continue;
        best_d=d;best=static_cast<int>(i);
    }
    if(best<0){
        if(g.follow_patrol)StartPatrol(g);else Enter(g,Mode::Idle);
        return false;
    }
    g.route=best;g.target=nav_[best].location;g.target_is_station=false;g.follow_patrol=false;
    Enter(g,Mode::RunToStation);
    return true;
}

void World::NextRouteHop(Guard& g){
    const auto& station=stations_[g.station];
    const auto& node=nav_[g.route];
    const auto route=std::ranges::find_if(node.routes,[&](const NavRoute& r){return r.station==station.name;});
    if(route!=node.routes.end()&&route->next==station.name){
        g.target=station.location;g.target_is_station=true;Enter(g,Mode::RunToStation);return;
    }
    const int next=route==node.routes.end()?-1:FindNav(route->next);
    if(next>=0&&std::ranges::any_of(nav_[next].routes,[&](const NavRoute& r){return r.station==station.name;})){
        g.route=next;g.target=nav_[next].location;g.target_is_station=false;Enter(g,Mode::RunToStation);return;
    }
    g.follow_patrol=true;StartPatrol(g);
}

bool World::MoveToward(Guard& g,const Vec3& target,float speed,float seconds,float radius,const MoveFn& move,bool* blocked){
    if(blocked)*blocked=false;
    const float dxy=DistanceXY(g.location,target);
    if(dxy<radius&&std::abs(g.location[2]-target[2])<64)return true;
    const float step=std::min(dxy,speed*seconds);
    if(dxy>1e-3F)TurnToward(g,std::atan2(target[1]-g.location[1],target[0]-g.location[0]),seconds);
    const float u=dxy>1e-3F?step/dxy:1;
    const Vec3 wanted{g.location[0]+(target[0]-g.location[0])*u,g.location[1]+(target[1]-g.location[1])*u,
        g.location[2]+(target[2]-g.location[2])*u};
    Vec3 next=wanted;
    if(move){next=move(g.location,wanted);if(!Finite(next))next=g.location;}
    const float moved=DistanceXY(g.location,next);
    g.location=next;
    if(blocked&&step>1e-3F&&moved<step*.25F)*blocked=true;
    return DistanceXY(g.location,target)<radius&&std::abs(g.location[2]-target[2])<64;
}

void World::Detect(int gi,const PlayerView& p,std::vector<Event>* events){
    auto& g=guards_[gi];
    if(g.mode!=Mode::RunLocation)Push(events,EventKind::Detected,gi,g.name);
    g.target=p.position;g.target_is_station=false;
    Enter(g,Mode::RunLocation);
}

void World::BeginCatch(int gi){
    if(catcher_>=0)return;
    catcher_=gi;catch_timer_=0;
    Enter(guards_[gi],Mode::Caught);
}

void World::ArriveAtPoint(int gi,std::vector<Event>* events,const RandomFn& random){
    auto& g=guards_[gi];
    const int current=g.point;
    const auto& cp=points_[current];
    if(!cp.event_to_send.empty())Push(events,EventKind::PatrolEvent,gi,cp.event_to_send);
    const int next=cp.next>=0?cp.next:ClosestPoint(g,g.last_point,current);
    g.last_point=current;g.point=next;
    Enter(g,Mode::Patrol);
    if(cp.patrol_anim=="breathe"){g.yaw=WrapAngle(YawRadians(cp.yaw));Enter(g,Mode::Idle);}
    if(g.kind==Kind::Norris){
        if(cp.patrol_anim=="jump"&&next>=0){g.jump_point=current;Enter(g,Mode::Jump);}
        else if(random(20)==1)Enter(g,Mode::LookAround);
    }
    if(cp.pause_seconds>0){
        Enter(g,Mode::PatrolPause);g.phase_seconds=cp.pause_seconds;
        g.clip=cp.pause_anim.empty()?"breathe":cp.pause_anim;
        return;
    }
    if(next<0&&g.mode==Mode::Patrol)Enter(g,Mode::Idle);
}

void World::Advance(float seconds,const PlayerView& player,std::vector<Event>* events,
                    const SightFn& sight,const MoveFn& move,const RandomFn& random_in){
    if(!std::isfinite(seconds)||seconds<=0)return;
    seconds=std::min(seconds,.25F);
    const RandomFn random=random_in?random_in:RandomFn([this](unsigned n){
        fallback_random_=fallback_random_*1103515245U+12345U;return n?(fallback_random_>>16U)%n:0U;});
    const auto pick=[&](unsigned n){return std::min(random(n),n?n-1:0U);};

    for(std::size_t i=0;catcher_<0&&i<guards_.size();++i){
        auto& g=guards_[i];const int gi=static_cast<int>(i);
        if(std::ranges::find(captured_,g.actor_reference)!=captured_.end())continue;
        if(g.pending_station>=0){
            const int s=g.pending_station;g.pending_station=-1;
            if(StartRoute(gi,s,sight)&&g.kind==Kind::Filch)Push(events,EventKind::Bark,gi,kFilchRunKeys[pick(4)]);
        }
        // DormantCheckTick, then the Dormant state's own activation check.
        if(!g.active){if(g.mode!=Mode::Dormant)Enter(g,Mode::Dormant);continue;}
        if(g.mode==Mode::Dormant){StartPatrol(g);}
        if(Bumping(g.mode)&&Touches(g,player)){BeginCatch(gi);break;}
        if(Detecting(g.mode)){
            const bool seen=CanSee(g,player,sight);
            if(seen&&player.aiming){BeginCatch(gi);break;}
            if((seen&&cloak::Seeable(player.opacity))||Hears(g,player))Detect(gi,player,events);
        }
        g.timer+=seconds;
        bool blocked=false;
        // Retail HitWall lives only in state RunLocation (BaseSneakActor: patrol and
        // RuningToStation comment it out and PHYS_Walking slides along walls), so only the chase clips.
        static const MoveFn kWalk{};
        switch(g.mode){
        case Mode::Dormant:case Mode::Caught:break;
        case Mode::Idle:break;  // breathe point, lured-while-dormant idle loop, or end of path
        case Mode::Patrol:
            if(g.point<0){Enter(g,Mode::Idle);break;}
            if(MoveToward(g,points_[g.point].location,g.walk_speed,seconds,tuning.arrive_radius,kWalk,nullptr))
                ArriveAtPoint(gi,events,random);
            break;
        case Mode::PatrolPause:
            if(g.timer>=g.phase_seconds){
                if(g.point<0)Enter(g,Mode::Idle);else Enter(g,Mode::Patrol);
            }
            break;
        case Mode::RunToStation:
            if(g.station<0){StartPatrol(g);break;}
            if(MoveToward(g,g.target,g.run_speed,seconds,tuning.route_arrive_radius,kWalk,nullptr)){
                if(g.target_is_station){
                    const auto& st=stations_[g.station];
                    g.follow_patrol=true;g.yaw=WrapAngle(YawRadians(st.yaw));
                    if(st.next_point>=0){g.point=st.next_point;g.last_point=-1;}
                    Enter(g,Mode::LookAround);
                }else NextRouteHop(g);
            }
            break;
        case Mode::RunLocation:
            if(MoveToward(g,g.target,g.run_speed,seconds,tuning.arrive_radius,move,&blocked)||blocked)
                Enter(g,Mode::LookAround);
            break;
        case Mode::LookAround:{
            if(g.phase_seconds==0){
                g.phase_seconds=1;
                if(g.kind==Kind::Filch){
                    Push(events,EventKind::Sound,gi,kLanternCreak);
                    Push(events,EventKind::Bark,gi,kFilchLookKeys[pick(11)]);
                }else{
                    const unsigned r=pick(6);
                    if(r==0)Push(events,EventKind::Sound,gi,kNorrisHiss);
                    if(r==1)Push(events,EventKind::Sound,gi,kNorrisScreech);
                }
            }
            const float look=g.kind==Kind::Filch?tuning.filch_look_seconds:tuning.norris_look_seconds;
            if(g.kind==Kind::Filch&&g.timer>look*.45F)g.clip="talk";
            if(g.timer<look)break;
            g.target_is_station=false;
            if(g.follow_patrol){
                if(g.kind==Kind::Norris&&g.point>=0&&std::abs(points_[g.point].location[2]-g.location[2])>64){
                    g.jump_point=-1;Enter(g,Mode::Jump);
                }else StartPatrol(g);
            }else if(g.station>=0){
                if(StartRoute(gi,g.station,sight)&&g.kind==Kind::Filch)Push(events,EventKind::Bark,gi,kFilchRunKeys[pick(4)]);
            }else StartPatrol(g);
            break;}
        case Mode::Jump:{
            if(g.point<0){StartPatrol(g);break;}
            const auto& dest=points_[g.point];
            if(g.phase_seconds==0){
                TurnToward(g,std::atan2(dest.location[1]-g.location[1],dest.location[0]-g.location[0]),seconds);
                if(g.timer<tuning.jump_windup)break;
                float h=0,v=0;
                // Retail PerformJump: solved arc when bCalcTrajectory or
                // bForceCalc (the LookAround jump), point/actor speeds otherwise.
                if(g.calc_trajectory||g.jump_point<0){
                    h=240;
                    const float t=std::max(.05F,std::abs(dest.location[0]-g.location[0])/h);
                    const float dz=dest.location[2]-g.location[2];
                    v=dz>0?(dz+.5F*g.cat_gravity*t*t)/t:0;
                    v=std::max(0.F,v)+.5F;
                }else{
                    const auto& origin=points_[g.jump_point];
                    h=origin.jump_horizontal>0?origin.jump_horizontal:g.jump_horizontal;
                    v=origin.jump_vertical>0?origin.jump_vertical:g.jump_vertical;
                }
                g.yaw=WrapAngle(std::atan2(dest.location[1]-g.location[1],dest.location[0]-g.location[0]));
                g.jump_velocity={h*std::cos(g.yaw),h*std::sin(g.yaw),v};
                g.phase_seconds=g.timer;g.clip="jump";
                g.jump_shortest=Distance(g.location,dest.location);
                break;
            }
            float remaining=seconds;
            bool landed=false;
            while(remaining>0&&!landed){
                const float dt=std::min(remaining,1.F/120);remaining-=dt;
                const float d=Distance(g.location,dest.location);
                g.jump_shortest=std::min(g.jump_shortest,d);
                if(d<=32||d-g.jump_shortest>64||g.timer-g.phase_seconds>tuning.max_jump_seconds){landed=true;break;}
                Vec3 next{g.location[0]+g.jump_velocity[0]*dt,g.location[1]+g.jump_velocity[1]*dt,g.location[2]+g.jump_velocity[2]*dt};
                g.location=next;g.jump_velocity[2]-=g.cat_gravity*dt;
            }
            if(landed){
                g.location=dest.location;  // the wall clip never cuts an authored jump
                Enter(g,Mode::Patrol);g.clip="jump2stand";
            }
            break;}
        }
    }
    if(catcher_>=0){
        auto& g=guards_[catcher_];
        if(g.timer==0&&g.kind==Kind::Filch&&player.in_cutscene)return;  // waits for the scene to end
        const bool first=g.timer==0;
        g.timer+=seconds;
        if(first){
            Push(events,EventKind::Caught,catcher_,g.name);
            if(g.kind==Kind::Filch){g.clip="talk";Push(events,EventKind::Bark,catcher_,kFilchCaughtKeys[pick(2)]);}
            else Push(events,EventKind::Sound,catcher_,kNorrisHiss);
        }
        if(g.kind==Kind::Filch){  // SneakFilch.Caught: turntoward(playerHarry)
            const float dx=g.location[0]-player.position[0],dy=g.location[1]-player.position[1],flat=std::hypot(dx,dy);
            if(flat>1){
                TurnToward(g,std::atan2(-dy,-dx),seconds);
                if(const float back=std::min(tuning.filch_scold_distance-flat,tuning.filch_step_back_speed*seconds);back>0){
                    const Vec3 wanted{g.location[0]+dx/flat*back,g.location[1]+dy/flat*back,g.location[2]};
                    const Vec3 next=move?move(g.location,wanted):wanted;if(Finite(next))g.location=next;
                }
            }
        }
        const float scold=g.kind==Kind::Filch?tuning.filch_caught_seconds:tuning.norris_caught_seconds;
        if(g.kind==Kind::Filch&&g.timer>1.5F)g.clip=g.timer<scold?"curse":"breathe";
        if(g.kind==Kind::Norris&&g.timer>1)g.clip="sit";
        if(!restart_sent_&&g.timer>=scold+tuning.dead_seconds){
            restart_sent_=true;Push(events,EventKind::Restart,catcher_,g.name);
        }
    }
}

std::string World::Serialize() const {
    std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);
    out<<"SNEAK 1 "<<fingerprint_<<' '<<guards_.size()<<' '<<catcher_<<' '<<catch_timer_<<' '<<restart_sent_<<'\n';
    for(const auto& g:guards_){
        out<<"G "<<g.active<<' '<<g.follow_patrol<<' '<<static_cast<int>(g.mode)<<' '<<g.timer<<' '<<g.phase_seconds<<' '
           <<g.point<<' '<<g.last_point<<' '<<g.station<<' '<<g.route<<' '<<g.pending_station<<' '<<g.target_is_station<<' '
           <<g.location[0]<<' '<<g.location[1]<<' '<<g.location[2]<<' '<<g.yaw<<' '
           <<g.target[0]<<' '<<g.target[1]<<' '<<g.target[2]<<'\n';
    }
    return out.str();
}

bool World::Restore(std::string_view state){
    if(state.size()>kMaximumSaveBytes)return false;
    std::istringstream in{std::string(state)};in.imbue(std::locale::classic());
    std::string magic;int version=0;std::uint64_t fp=0;std::size_t count=0;int catcher=0;float ct=0;bool restart=false;
    if(!(in>>magic>>version>>fp>>count>>catcher>>ct>>restart)||magic!="SNEAK"||version!=1||fp!=fingerprint_||count!=guards_.size())return false;
    auto guards=guards_;
    const auto in_range=[](int v,std::size_t n){return v>=-1&&v<static_cast<int>(n);};
    for(auto& g:guards){
        std::string tag;int mode=0;
        if(!(in>>tag>>g.active>>g.follow_patrol>>mode>>g.timer>>g.phase_seconds>>g.point>>g.last_point>>g.station>>g.route
             >>g.pending_station>>g.target_is_station>>g.location[0]>>g.location[1]>>g.location[2]>>g.yaw
             >>g.target[0]>>g.target[1]>>g.target[2])||tag!="G")return false;
        if(mode<0||mode>static_cast<int>(Mode::Caught)||!in_range(g.point,points_.size())||!in_range(g.last_point,points_.size())||
           !in_range(g.station,stations_.size())||!in_range(g.route,nav_.size())||!in_range(g.pending_station,stations_.size())||
           !Finite(g.location)||!Finite(g.target)||!std::isfinite(g.yaw)||!std::isfinite(g.timer)||!std::isfinite(g.phase_seconds))return false;
        g.mode=static_cast<Mode>(mode);
        // A checkpoint never resumes mid-catch.
        if(g.mode==Mode::Caught)g.mode=Mode::LookAround;
        if((g.mode==Mode::RunToStation)&&(g.station<0||(!g.target_is_station&&g.route<0)))g.mode=Mode::Patrol;
        const auto mode_copy=g.mode;const float timer=g.timer,phase=g.phase_seconds;
        Enter(g,mode_copy);g.timer=timer;g.phase_seconds=phase;
    }
    if(!in_range(catcher,guards.size())||!std::isfinite(ct))return false;
    guards_=std::move(guards);catcher_=-1;catch_timer_=0;restart_sent_=false;captured_.clear();
    return true;
}

}  // namespace hpvr::quest::sneak
