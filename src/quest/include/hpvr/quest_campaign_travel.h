#pragma once
// Generic campaign travel: one progress transform for every map exit. Travel inventory (house
// points, banked beans, cards, item flags, health) is carried; map-local actor, event and world
// state is dropped.
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include "hpvr/quest_random_frogs.h"
#include <string>
#include <string_view>

namespace hpvr::quest::campaign {

// Beans banked when Harry leaves `from`. Pickups expose kind (0 bean, 4 card)
// and actor_reference; collected references are the sorted progress list.
template<class Pickups>
unsigned TravelBankedBeans(const QuestMapDescriptor& from,const ProgressSave& p,const Pickups& pickups){
    const auto collected=[&](std::int32_t ref){return std::binary_search(p.collected_beans.begin(),p.collected_beans.end(),ref);};
    const auto count=static_cast<unsigned>(p.collected_beans.size());
    unsigned banked=0;
    switch(from.bean_rule){
    case TravelBeanRule::all_collected:return count;
    case TravelBeanRule::collected_except_stars:{
        // A random cauldron may give a chocolate frog instead of its first bean.
        const auto frogs=static_cast<unsigned>(std::ranges::count_if(pickups,[&](const auto& pickup){
            return pickup.kind==1&&random_frogs::IsPickup(pickup.actor_reference)&&collected(pickup.actor_reference);}));
        return count-std::min(p.challenge_stars+frogs,count);
    }
    case TravelBeanRule::pickups_except_cards:
        for(const auto& pickup:pickups)if(pickup.kind!=4&&collected(pickup.actor_reference))++banked;
        return banked;
    case TravelBeanRule::bean_pickups:
        for(const auto& pickup:pickups)if(pickup.kind==0&&collected(pickup.actor_reference))++banked;
        return banked;
    }
    return banked;
}

// The progress Harry arrives with on `to`. `current` is the progress on the
// map being left; banked_beans comes from TravelBankedBeans.
inline ProgressSave TravelProgress(const ProgressSave& current,const QuestMapDescriptor& to,unsigned banked_beans,
                                   float eye_height_meters){
    auto next=current;
    const auto* from=FindQuestMap(current.map_id);
    const std::uint32_t from_bit=from?1U<<from->id:0U;
    if(from&&(from->flags&kMapExitAwardsStars)&&!(next.completed_maps&from_bit)&&
       !std::ranges::binary_search(current.activated_events,ExitStarsTrigger(from->id)))  // paid at StarsTrigger0
        AddHousePoints(next.house_points,ChallengePoints(next.challenge_stars),static_cast<std::uint32_t>(next.generation));
    if(from&&(from->flags&kMapExitCompletesLesson))next.lesson_passes=4;
    next.completed_maps|=from_bit;
    next.banked_beans+=banked_beans;
    // numStars is a baseHarry travel var. Only maps whose challenge counts the
    // previous map's stars receive them; the shipped maps all start at zero.
    next.carried_stars=CarriesStarsIn(to.id)?std::min(1024U,current.carried_stars+current.challenge_stars):0U;
    next.map_id=to.id;next.phase=2;next.page=14;next.quest_stage=0;
    next.collected_beans.clear();next.activated_events.clear();next.challenge_stars=0;
    next.graph_state.clear();next.world_state.clear();next.charms_state.clear();
    next.player={0,eye_height_meters,0};next.yaw=0;
    return next;
}

// The next map of `from` for an authored exit stem (empty: the table's exit).
inline const QuestMapDescriptor* TravelTarget(const QuestMapDescriptor& from,std::string_view stem){
    return FindQuestMapByStem(stem.empty()?from.next_stem:stem);
}
// The map an exit actually enters: the travel target when this
// build can enter it (shipped, or a developer preview with the switch on), else
// nullptr, and a shared exit shows the end notice (QuestScene::RequestLevelTravel).
inline const QuestMapDescriptor* ReachableTravelTarget(const QuestMapDescriptor& from,std::string_view stem){
    const auto* target=TravelTarget(from,stem);
    return target&&IsReachableQuestMap(target->id)&&target->id!=from.id?target:nullptr;
}

// The placed Harry of a map, for campaign rows that do not name the export:
// the single harrypotter.harry, else the single harrypotter.broomharry
// (broom maps). 0 when the map has none or several.
inline std::int32_t CensusHarryActor(const wand::Hp1ActorVisualCensus& census){
    const auto find=[&](std::string_view cls){
        std::int32_t found=0;
        for(const auto& a:census.actors){
            std::string name=a.qualified_class_name;
            for(auto& c:name)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
            if(name==cls){if(found)return -1;found=a.actor_reference;}
        }
        return found;
    };
    const auto walking=find("harrypotter.harry");
    if(walking)return walking>0?walking:0;
    // Lev4_Sneak/Lev4_Sneak2 place Hub4.InvisibleHarry (extends Harry).
    const auto cloaked=find("hub4.invisibleharry");
    if(cloaked)return cloaked>0?cloaked:0;
    const auto broom=find("harrypotter.broomharry");
    return broom>0?broom:0;
}

} // namespace hpvr::quest::campaign
