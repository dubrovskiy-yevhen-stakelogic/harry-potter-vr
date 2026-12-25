#include "hpvr/quest_hogfront3.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

namespace hpvr::quest::hogfront3 {
namespace {
using emotes::Fold;

std::string Name(const wand::Hp1ActorVisual& actor,std::string_view name){
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==name&&p.text_value_serialized)return Fold(p.text_value);
    return {};
}
std::optional<bool> Bool(const wand::Hp1ActorVisual& actor,std::string_view name){
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==name&&p.boolean_value_serialized)return p.boolean_value;
    return std::nullopt;
}
float Float(const wand::Hp1ActorVisual& actor,std::string_view name,float fallback){
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==name&&p.value.size()==4){
            float value=0;std::memcpy(&value,p.value.data(),4);
            if(std::isfinite(value))return value;
        }
    return fallback;
}
bool HasObject(const wand::Hp1ActorVisual& actor,std::string_view name){
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==name&&p.object_reference_serialized&&p.object_reference!=0)return true;
    return false;
}
std::array<float,3> Location(const wand::Hp1ActorVisual& actor){
    return {actor.location_unreal.x,actor.location_unreal.y,actor.location_unreal.z};
}
SceneRef Scene(const wand::Hp1ActorVisual& actor){
    SceneRef scene;
    scene.actor=actor.actor_reference;scene.name=Fold(actor.object_name);
    scene.play_on_load=Bool(actor,"blevelloadstarts").value_or(false);
    // HPBase.CutScene defaults bTouchStarts to True; HF3 CutScene1 sets False.
    scene.touch=Bool(actor,"btouchstarts").value_or(true)&&!scene.play_on_load;
    scene.radius=actor.collision_radius;
    scene.tracks=cutscene::TracksFromActor(actor);
    scene.reachability=cutscene::Analyze(scene.tracks);
    return scene;
}
std::string ChangeLevelArgument(const SceneRef& scene){
    for(std::size_t t=0;t<scene.tracks.size();++t)
        for(std::size_t i=0;i<scene.tracks[t].commands.size();++i){
            const auto& line=scene.tracks[t].commands[i];
            const auto folded=Fold(line);
            if(folded.starts_with("changelevel ")&&scene.reachability.Live(t,i))return line.substr(12);
        }
    return {};
}
bool ScriptMentions(const SceneRef& scene,std::string_view needle){
    for(const auto& track:scene.tracks)for(const auto& line:track.commands)
        if(Fold(line).find(needle)!=std::string::npos)return true;
    return false;
}
} // namespace

std::string NormalizeTravelStem(std::string_view argument){
    auto text=Fold(argument);
    const auto first=text.find_first_not_of(" \t");
    if(first==std::string::npos)return {};
    text.erase(0,first);
    if(const auto cut=text.find_first_of("?# \t\r\n");cut!=std::string::npos)text.erase(cut);
    if(const auto slash=text.find_last_of("/\\");slash!=std::string::npos)text.erase(0,slash+1);
    if(text.ends_with(".unr"))text.resize(text.size()-4);
    return text;
}

bool UsePlacedHarrySpawn(const std::array<float,3>& harry,const std::array<float,3>& player_start){
    return std::hypot(harry[0]-player_start[0],harry[1]-player_start[1])>kStalePlayerStartUnits;
}

PatrolStop ReadPatrolStop(const wand::Hp1ActorVisual& point){
    PatrolStop stop;
    stop.point=point.actor_reference;stop.name=Fold(point.object_name);
    stop.next=Name(point,"nextpatrol_objectname");
    stop.pause_seconds=std::max(0.0F,Float(point,"pausetime",0));
    stop.pause_anim=Name(point,"pauseanim");
    if(stop.pause_anim.empty())stop.pause_anim=Name(point,"patrolanim");
    stop.use_look_dir=Bool(point,"buselookdir").value_or(false);
    stop.look_yaw_units=point.rotation_units[1];
    return stop;
}

std::vector<PatrolStop> FollowPatrol(const std::vector<PatrolStop>& points,std::string_view first){
    std::vector<PatrolStop> loop;std::set<std::string> seen;
    auto name=Fold(first);
    while(!name.empty()&&seen.insert(name).second){
        const auto point=std::ranges::find(points,name,&PatrolStop::name);
        if(point==points.end())break;
        loop.push_back(*point);name=point->next;
    }
    return loop;
}

Profile Inspect(const wand::Hp1ActorVisualCensus& census){
    Profile p;
    const auto reject=[&](std::string reason){p.valid=false;p.error=std::move(reason);return p;};
    if(census.status!=wand::Hp1ProfileStatus::ok)return reject("census unavailable: "+census.error);
    std::vector<PatrolStop> points;
    std::string prefect_first;
    for(const auto& a:census.actors){
        const auto cls=Fold(a.qualified_class_name);
        if(cls=="harrypotter.harry"){
            if(p.harry)return reject("more than one placed Harry");
            p.harry=a.actor_reference;p.harry_location=Location(a);p.harry_yaw_units=a.rotation_units[1];
        }else if(cls=="engine.playerstart"){
            if(!p.player_start){p.player_start=a.actor_reference;p.player_start_location=Location(a);}
        }else if(cls=="hub2.h2neville")p.neville=a.actor_reference;
        else if(cls=="tut1.tut1mcgonagall"){p.mcgonagall=a.actor_reference;p.mcgonagall_emotes=emotes::CollectEmotes(a);}
        else if(cls=="hub2.h2crabbe")p.guard=a.actor_reference;
        else if(cls=="hub2.cutslytherin"){
            p.prefect=a.actor_reference;p.prefect_emotes=emotes::CollectEmotes(a);
            if(Bool(a,"bfollowpatrolpoints").value_or(false))prefect_first=Name(a,"firstpatrolpointobjectname");
        }else if(cls=="engine.patrolpoint")points.push_back(ReadPatrolStop(a));
        else if(cls=="engine.mover"&&Fold(a.tag)=="chasegate"){
            GateMover gate;gate.actor=a.actor_reference;gate.tag=Fold(a.tag);
            gate.move_seconds=Float(a,"movetime",1);
            gate.opening_sound=HasObject(a,"openingsound");gate.opened_sound=HasObject(a,"openedsound");
            gate.closing_sound=HasObject(a,"closingsound");gate.closed_sound=HasObject(a,"closedsound");
            for(const auto& prop:a.serialized_properties)
                if(Fold(prop.name)=="keyrot"&&prop.array_index==1&&prop.value.size()==12)
                    std::memcpy(&gate.open_yaw_units,prop.value.data()+4,4);
            p.chasegate.push_back(std::move(gate));
        }else if(cls=="engine.trigger"&&Fold(a.event).starts_with("mu"))p.music_event_tag=Fold(a.event);
        else if(cls=="hpbase.cutscene"){
            auto scene=Scene(a);
            const bool exits=!ChangeLevelArgument(scene).empty();
            if(scene.play_on_load){if(p.opening.actor)return reject("two level-load cutscenes");p.opening=std::move(scene);}
            else if(exits){if(p.exit.actor)return reject("two exit cutscenes");p.exit=std::move(scene);}
            else if(!scene.reachability.AllLive(scene.tracks))p.dead_guard=std::move(scene);
        }
    }
    if(!p.harry)return reject("no placed HarryPotter.Harry");
    p.spawn_from_placed_harry=!p.player_start||UsePlacedHarrySpawn(p.harry_location,p.player_start_location);
    if(!p.neville||!p.mcgonagall)return reject("Remembrall scene cast missing");
    if(!p.opening.actor)return reject("no bLevelLoadStarts cutscene");
    if(!p.opening.reachability.AllLive(p.opening.tracks))return reject("opening cutscene has unreachable lines");
    if(!ScriptMentions(p.opening,"talkneg"))return reject("opening cutscene lost McGonagall's TALKNEG emote");
    if(!emotes::FindEmote(p.mcgonagall_emotes,"talkneg"))return reject("McGonagall Emotes[] lacks TALKNEG");
    if(!p.exit.actor)return reject("no exit cutscene");
    p.exit_stem=NormalizeTravelStem(ChangeLevelArgument(p.exit));
    if(p.exit_stem!=kNextStem)return reject("exit travels to "+p.exit_stem);
    if(!p.prefect||prefect_first.empty())return reject("prefect does not follow patrol points");
    p.prefect_loop=FollowPatrol(points,prefect_first);
    if(p.prefect_loop.size()<2||p.prefect_loop.back().next!=p.prefect_loop.front().name)
        return reject("prefect patrol is not a closed loop");
    p.valid=true;
    return p;
}

namespace {
std::optional<unsigned> Byte(const wand::Hp1ActorVisual& actor,std::string_view name){
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==name&&p.value.size()==1)return p.value[0];
    return std::nullopt;
}
// Engine.Trigger.TriggerType: TT_PlayerProximity 0, TT_PawnProximity 1,
// TT_ClassProximity 2, TT_AnyProximity 3, TT_Shoot 4. Harry fires 0, 1 and 3.
bool HarryTouches(const wand::Hp1ActorVisual& trigger){
    const auto type=Byte(trigger,"triggertype").value_or(0);
    return (type==0||type==1||type==3)&&Bool(trigger,"binitiallyactive").value_or(true);
}
constexpr float kTriggerDefaultCollision=40.0F;
bool Contains(const wand::Hp1ActorVisual& trigger,const std::array<float,3>& at){
    // baseHarry stands ~45 uu above his feet; allow that much over the trigger's half height.
    constexpr float kHarryHalfHeight=45.0F;
    const float dx=at[0]-trigger.location_unreal.x,dy=at[1]-trigger.location_unreal.y,dz=at[2]-trigger.location_unreal.z;
    // Engine.Trigger defaults CollisionRadius and CollisionHeight to 40; HF3's
    // Trigger0/Trigger29 serialize only the radius, so the census height is 0.
    const float radius=trigger.collision_radius_serialized?trigger.collision_radius:kTriggerDefaultCollision;
    const float height=trigger.collision_height_serialized?trigger.collision_height:kTriggerDefaultCollision;
    if(std::abs(dz)>height+kHarryHalfHeight)return false;
    if(Byte(trigger,"collidetype").value_or(0)!=2)return std::hypot(dx,dy)<=radius;
    const float yaw=static_cast<float>(trigger.rotation_units[1])*6.28318530718F/65536.0F;
    const float c=std::cos(yaw),s=std::sin(yaw);
    const float local_x=dx*c+dy*s,local_y=-dx*s+dy*c;
    return std::abs(local_x)<=radius&&std::abs(local_y)<=Float(trigger,"collisionwidth",0);
}
} // namespace

std::vector<WalkTouch> OpeningWalkTouches(const wand::Hp1ActorVisualCensus& census,const Profile& profile){
    std::vector<WalkTouch> touches;
    if(!profile.valid||!profile.opening.actor||!profile.harry)return touches;
    const auto by_ref=[&](std::int32_t ref)->const wand::Hp1ActorVisual*{
        const auto found=std::ranges::find(census.actors,ref,&wand::Hp1ActorVisual::actor_reference);
        return found==census.actors.end()?nullptr:&*found;
    };
    const auto* scene=by_ref(profile.opening.actor);
    if(!scene)return touches;
    std::map<std::string,std::array<float,3>> marks;
    std::optional<std::size_t> harry_slot;
    for(const auto& prop:scene->serialized_properties){
        const auto name=Fold(prop.name);
        if(name=="locs"&&prop.object_reference_serialized&&prop.text_value_serialized&&prop.object_reference!=0)
            if(const auto* mark=by_ref(prop.object_reference))marks[Fold(prop.text_value)]=Location(*mark);
        if(name=="cast"&&prop.object_reference_serialized&&prop.object_reference==profile.harry)
            harry_slot=static_cast<std::size_t>(std::max<std::int64_t>(0,prop.array_index));
    }
    if(!harry_slot||*harry_slot>=profile.opening.tracks.size())return touches;
    std::vector<const wand::Hp1ActorVisual*> triggers;
    for(const auto& a:census.actors)if(Fold(a.qualified_class_name)=="engine.trigger"&&HarryTouches(a))triggers.push_back(&a);
    std::set<std::int32_t> seen;
    const auto record=[&](const wand::Hp1ActorVisual& t,std::size_t command,bool spawn){
        if(!seen.insert(t.actor_reference).second)return;
        touches.push_back({t.actor_reference,Fold(t.object_name),Fold(t.event),command,spawn});
    };
    auto at=profile.harry_location;
    for(const auto* t:triggers)if(Contains(*t,at))record(*t,0,true);
    const auto& commands=profile.opening.tracks[*harry_slot].commands;
    for(std::size_t i=0;i<commands.size();++i){
        if(!profile.opening.reachability.Live(*harry_slot,i))break;
        const auto line=Fold(commands[i]);
        const auto space=line.find(' ');
        if(space==std::string::npos)continue;
        const auto op=line.substr(0,space);
        auto alias=line.substr(space+1);
        while(!alias.empty()&&(alias.back()==' '||alias.back()=='\r'))alias.pop_back();
        const auto mark=marks.find(alias);
        if(mark==marks.end())continue;
        if(op=="teleport"||op=="goto"){at=mark->second;continue;}
        if(op!="moveto")continue;
        const auto from=at,to=mark->second;
        const float length=std::hypot(to[0]-from[0],to[1]-from[1],to[2]-from[2]);
        const auto steps=static_cast<unsigned>(std::clamp(length/4.0F,1.0F,4096.0F));
        for(unsigned k=1;k<=steps;++k){
            const float f=static_cast<float>(k)/static_cast<float>(steps);
            const std::array<float,3> point{from[0]+(to[0]-from[0])*f,from[1]+(to[1]-from[1])*f,from[2]+(to[2]-from[2])*f};
            for(const auto* t:triggers)if(Contains(*t,point))record(*t,i,false);
        }
        at=to;
    }
    return touches;
}

} // namespace hpvr::quest::hogfront3
