#include "hpvr/quest_predungeon.h"

#include "hpvr/quest_census_props.h"
#include "hpvr/quest_chest.h"

#include <algorithm>

namespace hpvr::quest::predungeon {
namespace {
using namespace census_props;
bool Fail(std::string* error,const char* why){if(error)*error=why;return false;}
} // namespace

bool CastClassAllowed(std::string_view cls){
    return cls=="harrypotter.harry"||cls=="tut1.tut1fred"||cls=="tut1.tut1george"||cls=="hog1.h202ron"||
        cls=="tut1.tut1gnome"||cls.starts_with("harrypotter.gen_fem_")||cls.starts_with("harrypotter.gen_male_");
}

std::optional<Metadata> LoadMetadata(const wand::Hp1ActorVisualCensus& census,std::string* error){
    if(census.status!=wand::Hp1ProfileStatus::ok){Fail(error,"census");return std::nullopt;}
    Metadata m;
    const auto reject=[&](const char* why){Fail(error,why);return std::optional<Metadata>{};};

    const auto opening=level_scan::LevelLoadScenes(census);
    if(opening.size()!=1)return reject("opening scene");
    m.opening_scene=opening.front();
    for(const auto& actor:census.actors)if(actor.actor_reference==m.opening_scene)
        for(const auto& line:level_scan::ScriptLines(actor))
            if(line.op=="trigger"&&std::ranges::find(m.opening_triggers,line.argument)==m.opening_triggers.end())
                m.opening_triggers.push_back(line.argument);
    if(m.opening_triggers.empty())return reject("opening doors");

    const auto sales=merchant::LoadSales(census);
    if(!sales||sales->size()!=1)return reject("merchant");
    m.sale=sales->front();
    const auto reward=merchant::FindSaleReward(census,m.sale);
    if(m.sale.price!=25||!reward||reward->card_id!=kWildsmithCard)return reject("merchant card");
    m.sale_reward=*reward;

    for(const auto& actor:census.actors){
        if(!chest::IsChest(ClassName(actor)))continue;
        for(std::int64_t i=0;i<8;++i)
            if(const auto card=chest::RewardCardId("hprops."+ObjectLeaf(actor,"EjectedObjects",i)))
                m.chest_cards.push_back({actor.actor_reference,card});
    }
    if(m.chest_cards.size()!=1||m.chest_cards.front().card_id!=kOllertonCard)return reject("chest card");

    m.statues=level_scan::RewardRobins(census);
    std::ranges::sort(m.statues,[](const auto& a,const auto& b){return a.Beans()<b.Beans();});
    if(m.statues.size()!=2||m.statues[0].Beans()!=3||m.statues[1].Beans()!=6||
       std::ranges::any_of(m.statues,[](const auto& s){return s.loop||s.Hits()!=s.stages.size();}))
        return reject("reward statues");

    for(auto& reveal:level_scan::SpellReveals(census)){
        if(reveal.tag=="secretmirrorthree")m.secret_mirror=reveal;
        if(!reveal.padlocks.empty()){
            if(m.padlock_door.spell_trigger)return reject("padlock door");
            m.padlock_door=reveal;
        }
    }
    if(m.secret_mirror.movers.size()!=1)return reject("secret mirror");
    if(m.padlock_door.padlocks.size()!=1||m.padlock_door.movers.size()!=2||m.padlock_door.music.size()!=1)
        return reject("padlock door");

    const auto gnomes=level_scan::GnomeHomes(census);
    if(!gnomes||gnomes->size()!=2||std::ranges::any_of(*gnomes,[](const auto& g){return !g.safespot||g.tag.empty();}))
        return reject("gnome room");
    m.gnomes=*gnomes;
    for(const auto door:level_scan::MoversWithEvent(census,m.gnomes.front().tag))
        if(std::ranges::find(m.padlock_door.movers,door)!=m.padlock_door.movers.end())m.gnome_wake_doors.push_back(door);
    if(m.gnome_wake_doors.size()!=1)return reject("gnome wake door");

    const auto groups=level_scan::ExclusiveSceneGroups(census);
    if(groups.size()!=1||groups.front().members.size()!=2)return reject("staircase scenes");
    m.staircase=groups.front();

    const auto exits=level_scan::ChangeLevelScenes(census);
    if(exits.size()!=1||exits.front().stem!=kNextStem)return reject("exit");
    m.exit=exits.front();

    m.parked=level_scan::ParkedCharacters(census);
    if(m.parked.size()!=6)return reject("parked cast");

    auto route=patrol_loop::LoadRoute(census);
    if(!route||route->walkers.size()!=3||
       std::ranges::any_of(route->walkers,[&](const auto& w){return patrol_loop::LoopLength(*route,w.first)!=14;}))
        return reject("patrol");
    m.patrol=std::move(*route);
    m.sounds=level_scan::AuthoredSounds(census);
    if(error)error->clear();
    return m;
}

} // namespace hpvr::quest::predungeon
