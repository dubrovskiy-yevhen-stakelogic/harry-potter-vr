#include "hpvr/quest_level_scan.h"

#include "hpvr/quest_census_props.h"
#include "hpvr/quest_chest.h"
#include "hpvr/quest_merchant.h"
#include "hpvr/quest_patrol_loop.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace hpvr::quest {
namespace {
using namespace census_props;

std::string Trim(std::string_view text){
    const auto first=text.find_first_not_of(" \t\r\n");
    if(first==std::string_view::npos)return {};
    const auto last=text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first,last-first+1));
}
bool IsMoverClass(std::string_view name){
    return name=="engine.mover"||name=="engine.loopmover"||name=="engine.gradualmover"||name=="engine.gridmover"||
        name=="engine.assertmover"||name=="engine.mixmover"||name=="engine.attachmover";
}
std::vector<const wand::Hp1ActorVisual*> Tagged(const wand::Hp1ActorVisualCensus& census,std::string_view tag){
    std::vector<const wand::Hp1ActorVisual*> result;
    if(tag.empty())return result;
    for(const auto& actor:census.actors)if(Tag(actor)==tag)result.push_back(&actor);
    return result;
}
// Dispatcher/RoundRobin OutEvents[0..15], folded, with "None"/empty dropped.
std::vector<std::string> OutEvents(const wand::Hp1ActorVisual& actor){
    std::vector<std::string> result;
    for(std::int64_t i=0;i<16;++i){auto value=Name(actor,"OutEvents",i);if(!value.empty())result.push_back(std::move(value));}
    return result;
}
} // namespace

// ---------------------------------------------------------------- level_scan

namespace level_scan {

std::vector<ScriptLine> ScriptLines(const wand::Hp1ActorVisual& scene){
    std::vector<ScriptLine> lines;
    for(const auto& p:scene.serialized_properties){
        const auto key=Fold(p.name);
        if(key.size()!=11||!key.starts_with("cast")||!key.ends_with("script")||!p.text_value_serialized)continue;
        if(key[4]<'0'||key[4]>'9')continue;
        const auto text=Trim(p.text_value);
        if(text.empty())continue;
        const auto split=text.find_first_of(" \t");
        ScriptLine line;
        line.track=static_cast<unsigned>(key[4]-'0');
        line.index=static_cast<unsigned>(p.array_index<0?0:p.array_index);
        line.op=Fold(text.substr(0,split));
        line.argument=split==std::string::npos?std::string{}:Fold(Trim(std::string_view(text).substr(split)));
        if(line.op=="none")continue;
        lines.push_back(std::move(line));
    }
    std::ranges::sort(lines,[](const ScriptLine& a,const ScriptLine& b){return a.track<b.track||(a.track==b.track&&a.index<b.index);});
    return lines;
}

std::string NormalizeStem(std::string_view map_name){
    auto value=Fold(Trim(map_name));
    if(const auto slash=value.find_last_of("/\\");slash!=std::string::npos)value.erase(0,slash+1);
    if(value.ends_with(".unr"))value.resize(value.size()-4);
    if(const auto hash=value.find('#');hash!=std::string::npos)value.resize(hash);
    return value;
}

std::vector<LevelExit> ChangeLevelScenes(const wand::Hp1ActorVisualCensus& census){
    std::vector<LevelExit> result;
    for(const auto& actor:census.actors){
        if(ClassName(actor)!="hpbase.cutscene")continue;
        for(const auto& line:ScriptLines(actor))
            if(line.op=="changelevel"&&!line.argument.empty())
                result.push_back({actor.actor_reference,Fold(actor.object_name),NormalizeStem(line.argument)});
    }
    return result;
}

std::vector<std::int32_t> LevelLoadScenes(const wand::Hp1ActorVisualCensus& census){
    std::vector<std::int32_t> result;
    for(const auto& actor:census.actors)
        if(ClassName(actor)=="hpbase.cutscene"&&Bool(actor,"bLevelLoadStarts",false))result.push_back(actor.actor_reference);
    return result;
}

unsigned RewardRobin::Beans() const {
    unsigned total=0;
    for(const auto& stage:stages)total+=static_cast<unsigned>(stage.bean_spawners.size());
    return total;
}
std::size_t RewardRobin::Hits() const {
    // The stage that switches the spellTrigger off is the last reachable one.
    for(std::size_t i=0;i<stages.size();++i)if(stages[i].disables_trigger)return i+1;
    return loop?static_cast<std::size_t>(-1):stages.size();
}

std::vector<RewardRobin> RewardRobins(const wand::Hp1ActorVisualCensus& census){
    std::vector<RewardRobin> result;
    for(const auto& trigger:census.actors){
        if(ClassName(trigger)!="hpbase.spelltrigger")continue;
        const auto event=Event(trigger);
        for(const auto* robin:Tagged(census,event)){
            if(ClassName(*robin)!="engine.roundrobin")continue;
            RewardRobin chain;
            chain.spell_trigger=trigger.actor_reference;chain.round_robin=robin->actor_reference;
            chain.trigger_tag=Tag(trigger);chain.robin_tag=event;chain.loop=Bool(*robin,"bLoop",false);
            for(const auto& out:OutEvents(*robin)){
                RewardStage stage;stage.tag=out;
                for(const auto* dispatcher:Tagged(census,out)){
                    if(ClassName(*dispatcher)!="engine.dispatcher")continue;
                    for(const auto& fire:OutEvents(*dispatcher)){
                        if(fire==chain.trigger_tag)stage.disables_trigger=true;
                        for(const auto* receiver:Tagged(census,fire)){
                            const auto cls=ClassName(*receiver);
                            if(cls=="hpbase.spawnthingy"){
                                (ObjectLeaf(*receiver,"SpawnClass").ends_with("bean")?stage.bean_spawners:stage.other_spawners)
                                    .push_back(receiver->actor_reference);
                            }else if(cls=="engine.specialevent")stage.sounds.push_back(receiver->actor_reference);
                        }
                    }
                }
                chain.stages.push_back(std::move(stage));
            }
            result.push_back(std::move(chain));
        }
    }
    return result;
}

std::vector<SpellReveal> SpellReveals(const wand::Hp1ActorVisualCensus& census){
    std::vector<SpellReveal> result;
    for(const auto& trigger:census.actors){
        if(ClassName(trigger)!="hpbase.spelltrigger")continue;
        SpellReveal reveal;reveal.spell_trigger=trigger.actor_reference;reveal.tag=Event(trigger);
        for(const auto* receiver:Tagged(census,reveal.tag)){
            const auto cls=ClassName(*receiver);
            if(cls=="engine.roundrobin"){reveal=SpellReveal{};break;}  // a RewardRobin, not a reveal
            if(IsMoverClass(cls))reveal.movers.push_back(receiver->actor_reference);
            else if(cls=="hprops.padlock")reveal.padlocks.push_back(receiver->actor_reference);
            else if(cls=="engine.musicevent")reveal.music.push_back(receiver->actor_reference);
            else if(cls=="hpbase.spawnthingy")reveal.spawners.push_back(receiver->actor_reference);
            else reveal.others.push_back(receiver->actor_reference);
        }
        if(!reveal.movers.empty()||!reveal.padlocks.empty())result.push_back(std::move(reveal));
    }
    return result;
}

std::vector<ExclusiveSceneGroup> ExclusiveSceneGroups(const wand::Hp1ActorVisualCensus& census){
    std::map<std::string,ExclusiveSceneGroup> groups;
    for(const auto& trigger:census.actors){
        if(ClassName(trigger)!="engine.trigger"||Fold(trigger.initial_state)!="othertriggerturnsoff")continue;
        const auto tag=Tag(trigger);
        if(tag.empty())continue;
        for(const auto* scene:Tagged(census,Event(trigger))){
            if(ClassName(*scene)!="hpbase.cutscene")continue;
            const auto lines=ScriptLines(*scene);
            const bool closes=std::ranges::any_of(lines,[&](const ScriptLine& l){return l.op=="trigger"&&l.argument==tag;});
            if(!closes)continue;
            auto& group=groups[tag];group.tag=tag;
            group.members.push_back({trigger.actor_reference,scene->actor_reference,Fold(scene->object_name)});
        }
    }
    std::vector<ExclusiveSceneGroup> result;
    for(auto& [tag,group]:groups)if(group.members.size()>=2)result.push_back(std::move(group));
    return result;
}

std::optional<std::vector<GnomeHome>> GnomeHomes(const wand::Hp1ActorVisualCensus& census){
    std::map<std::string,const wand::Hp1ActorVisual*> named;
    for(const auto& actor:census.actors)named.emplace(Fold(actor.object_name),&actor);
    std::vector<GnomeHome> result;
    for(const auto& gnome:census.actors){
        if(ClassName(gnome)!="tut1.tut1gnome")continue;
        GnomeHome home;home.gnome=gnome.actor_reference;home.tag=Tag(gnome);home.spawn=gnome.location_unreal;
        home.safespot_name=Name(gnome,"safespot");
        home.hidespot=gnome.location_unreal;   // Tut1Gnome keeps its spawn when safespot is unset.
        if(!home.safespot_name.empty()){
            const auto found=named.find(home.safespot_name);
            if(found==named.end()||!found->second->location_serialized)return std::nullopt;
            home.safespot=found->second->actor_reference;home.hidespot=found->second->location_unreal;
        }
        result.push_back(std::move(home));
    }
    return result;
}

std::vector<std::int32_t> MoversWithEvent(const wand::Hp1ActorVisualCensus& census,std::string_view tag){
    std::vector<std::int32_t> result;
    for(const auto& actor:census.actors)if(IsMoverClass(ClassName(actor))&&!tag.empty()&&Event(actor)==tag)result.push_back(actor.actor_reference);
    return result;
}

bool IsCharacterClass(std::string_view cls){
    static constexpr std::string_view prefixes[]{
        "harrypotter.gen_","harrypotter.nhnick","harrypotter.hagrid","hub1.","hub2.","hub3.","hub4.","hub5.",
        "hog1.","hog2.","tut1.tut1fred","tut1.tut1george","tut1.tut1hermione","tut1.tut1ron","tut1.tut1mcgonagall",
        "tut1.tut1dumbledore","tut1.tut1gnome","tut3.tut3hermione"};
    return std::ranges::any_of(prefixes,[&](std::string_view p){return cls.starts_with(p);});
}

std::vector<std::int32_t> ParkedCharacters(const wand::Hp1ActorVisualCensus& census,float threshold){
    static constexpr std::string_view anchors[]{
        "engine.patrolpoint","engine.pathnode","engine.playerstart","hpbase.cutmark","hpbase.cutcamerapos",
        "harrypotter.hpoint","harrypotter.harry","engine.trigger","hpbase.spelltrigger","harrypotter.savepoint"};
    std::vector<wand::Hp1BspVector> points;
    for(const auto& actor:census.actors){
        const auto cls=ClassName(actor);
        if(actor.location_serialized&&std::ranges::any_of(anchors,[&](std::string_view a){return cls==a;}))points.push_back(actor.location_unreal);
    }
    std::vector<std::int32_t> result;
    if(points.empty())return result;
    for(const auto& actor:census.actors){
        if(!IsCharacterClass(ClassName(actor))||!actor.location_serialized)continue;
        const bool near=std::ranges::any_of(points,[&](const auto& p){return DistanceUnreal(p,actor.location_unreal)<threshold;});
        if(!near)result.push_back(actor.actor_reference);
    }
    return result;
}

std::vector<std::string> AuthoredSounds(const wand::Hp1ActorVisualCensus& census){
    std::set<std::string> names;
    const auto add=[&](const wand::Hp1ActorVisual& actor,std::string_view property){
        const auto* p=Find(actor,property);
        if(!p||p->object_path.empty())return;
        std::string path;
        for(const auto& part:p->object_path){if(!path.empty())path+='.';path+=part;}
        names.insert(std::move(path));
    };
    for(const auto& actor:census.actors){
        const auto cls=ClassName(actor);
        if(cls=="engine.specialevent")add(actor,"Sound");
        else if(IsMoverClass(cls))for(const auto* key:{"OpeningSound","OpenedSound","ClosingSound","ClosedSound","MoveAmbientSound"})add(actor,key);
    }
    return {names.begin(),names.end()};
}

std::optional<SecretCounts> ParseSecretCounts(std::string_view value){
    const auto text=Trim(value);
    if(text.size()<3||text[1]!='/'||text[0]<'0'||text[0]>'9'||text[2]<'0'||text[2]>'9')return std::nullopt;
    return SecretCounts{static_cast<unsigned>(text[0]-'0'),static_cast<unsigned>(text[2]-'0')};
}

} // namespace level_scan

// ------------------------------------------------------------------ merchant

namespace merchant {

std::optional<std::vector<Sale>> LoadSales(const wand::Hp1ActorVisualCensus& census){
    if(census.status!=wand::Hp1ProfileStatus::ok)return std::nullopt;
    std::vector<Sale> result;
    for(const auto& actor:census.actors){
        if(!Bool(actor,"merchant",false))continue;
        Sale sale;sale.merchant=actor.actor_reference;sale.object_name=Fold(actor.object_name);
        const auto price=Int(actor,"salePrice");
        sale.scene_tag=Name(actor,"saleScene");
        if(!price||*price<=0||*price>1000||sale.scene_tag.empty()||actor.actor_reference<=0)return std::nullopt;
        sale.price=static_cast<unsigned>(*price);
        result.push_back(std::move(sale));
    }
    return result;
}

std::optional<SaleReward> FindSaleReward(const wand::Hp1ActorVisualCensus& census,const Sale& sale){
    std::optional<SaleReward> found;
    for(const auto* scene:Tagged(census,sale.scene_tag)){
        if(ClassName(*scene)!="hpbase.cutscene")continue;
        for(const auto& line:level_scan::ScriptLines(*scene)){
            if(line.op!="trigger")continue;
            for(const auto* spawner:Tagged(census,line.argument)){
                if(ClassName(*spawner)!="hpbase.spawnthingy")continue;
                const auto card=chest::RewardCardId("hprops."+ObjectLeaf(*spawner,"SpawnClass"));
                if(!card)continue;
                if(found&&found->spawner!=spawner->actor_reference)return std::nullopt; // ambiguous
                found=SaleReward{scene->actor_reference,spawner->actor_reference,card,line.argument};
            }
        }
    }
    return found;
}

} // namespace merchant

// --------------------------------------------------------------- patrol_loop

namespace patrol_loop {

std::optional<Route> LoadRoute(const wand::Hp1ActorVisualCensus& census){
    if(census.status!=wand::Hp1ProfileStatus::ok)return std::nullopt;
    Route route;
    std::map<std::string,std::size_t> index;
    std::vector<std::string> next_names;
    for(const auto& actor:census.actors){
        if(ClassName(actor)!="engine.patrolpoint")continue;
        Point point;point.actor=actor.actor_reference;point.object_name=Fold(actor.object_name);
        point.position={actor.location_unreal.x,actor.location_unreal.z,actor.location_unreal.y};
        point.pause_seconds=std::clamp(Float(actor,"pausetime",0.F),0.F,600.F);
        point.pause_anim=Name(actor,"PauseAnim");
        if(point.pause_seconds>0&&Bool(actor,"bUseLookDir",false)){
            // vector(Rotation) = (cos yaw, sin yaw) in Unreal X/Y; route frame is {X,Z,Y}.
            const double radians=static_cast<double>(actor.rotation_units[1])*6.283185307179586/65536.0;
            point.use_look_dir=true;
            point.look_yaw=static_cast<float>(std::atan2(std::cos(radians),std::sin(radians)));
        }
        if(!index.emplace(point.object_name,route.points.size()).second)return std::nullopt;
        next_names.push_back(Name(actor,"NextPatrol_ObjectName"));
        route.points.push_back(std::move(point));
    }
    for(std::size_t i=0;i<route.points.size();++i){
        if(next_names[i].empty()){route.points[i].next=i;continue;}
        const auto found=index.find(next_names[i]);
        // Lev3_Intro PatrolPoint10 names ' ': that chain ends there, the other walkers keep their loops.
        route.points[i].next=found==index.end()?i:found->second;
    }
    for(const auto& actor:census.actors){
        if(!Bool(actor,"bFollowPatrolPoints",false))continue;
        const auto first=Name(actor,"firstPatrolPointObjectName");
        const auto found=index.find(first);
        if(found==index.end())continue;  // this one stands
        Walker walker;walker.actor=actor.actor_reference;walker.object_name=Fold(actor.object_name);walker.first=found->second;
        walker.speed=std::clamp(Float(actor,"GroundSpeed",75.F),0.F,2000.F);
        walker.walk_anim=Name(actor,"walkAnimName");
        if(walker.walk_anim.empty())walker.walk_anim="walk";
        route.walkers.push_back(std::move(walker));
    }
    return route;
}

std::size_t LoopLength(const Route& route,std::size_t first){
    if(first>=route.points.size())return 0;
    std::set<std::size_t> seen;
    for(std::size_t at=first;;at=route.points[at].next){
        if(!seen.insert(at).second)return at==first?seen.size():0;
        if(route.points[at].next==at)return 0;
    }
}

} // namespace patrol_loop
} // namespace hpvr::quest
