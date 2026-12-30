#pragma once
// SKIP THIS LEVEL counts the level as finished perfectly: every bean, star and wizard card (that is all
// its secrets hold), the best lesson marks and the house points for them. What the player already has on
// the level is not paid a second time.
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_level_select.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_random_frogs.h"
#include "hpvr/quest_wizard_cards.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace hpvr::quest::levels {

inline constexpr unsigned kMerchantCardPrice=25; // salePrice of every seller of a card.

// A card that costs beans: the lesson reward, the merchants' and Uric, whom Fred sells on Return to Hogwarts.
constexpr bool CardIsBought(const cards::WizardCard& card){
    return card.award.source==cards::CardSource::lesson_reward||card.award.source==cards::CardSource::merchant||card.id==18;
}
// The best result of the lessons a map teaches: its share of a perfect story.
inline void PerfectLessons(ProgressSave& p,std::uint32_t seed){
    const auto before=LevelSelectStart(p.map_id),after=LevelSelectStart(p.map_id+1);
    if(!before||!after)return;
    for(unsigned i=0;i<after->lesson_best.size();++i)if(after->lesson_best[i]>before->lesson_best[i]){
        p.lesson_best[i]=std::max(p.lesson_best[i],after->lesson_best[i]);
        (void)campaign::RaiseLessonPoints(p.lesson_points,p.house_points,i,after->lesson_points[i],seed+i);
    }
}
// Pickups are the level's own list (kind 0 bean, 3 star). The caller travels on with the result.
template<class Pickups>
void CompletePerfectly(ProgressSave& p,const Pickups& pickups,const MapEventGraph& graph){
    const auto seed=static_cast<std::uint32_t>(p.generation*2654435761U);
    const auto add=[](std::vector<std::int32_t>& list,std::int32_t ref){
        const auto at=std::ranges::lower_bound(list,ref);
        if(at!=list.end()&&*at==ref)return false;
        list.insert(at,ref);return true;
    };
    unsigned stars=0;
    for(const auto& pickup:pickups){
        // A container that gave a frog has no bean in its first slot.
        if(pickup.source_actor&&pickup.actor_reference==random_frogs::FirstSlot(pickup.source_actor)&&
           std::ranges::binary_search(p.activated_events,random_frogs::ChosenEvent(pickup.source_actor)))continue;
        if(pickup.kind!=0&&pickup.kind!=3)continue;
        (void)add(p.collected_beans,pickup.actor_reference);stars+=pickup.kind==3;
    }
    p.challenge_stars=std::max(p.challenge_stars,stars);
    // Maps 1 and 3 pay for their stars once in a story, the others at every StarsTrigger.
    const auto exit=ExitStarsTrigger(p.map_id);
    if(!exit||!(p.completed_maps&(1U<<p.map_id)))for(const auto& node:graph.nodes()){
        if(node.kind!=MapEventNodeKind::stars_trigger||node.consumed)continue;
        if(!add(p.activated_events,node.actor_reference))continue; // the exit does not pay again
        campaign::AddHousePoints(p.house_points,StarsTriggerPoints(node,TotalStars(p)),seed^static_cast<std::uint32_t>(node.actor_reference));
    }
    PerfectLessons(p,seed);

    // Beans in hand, as the report card counts them.
    unsigned beans=p.banked_beans;
    for(const auto& pickup:pickups)beans+=pickup.kind==0&&std::ranges::binary_search(p.collected_beans,pickup.actor_reference);
    beans-=std::min(beans,p.spent_beans);
    for(const auto& card:cards::kWizardCards){
        if(card.award.campaign_map!=p.map_id||card.award.source==cards::CardSource::story_book)continue;
        const auto mask=cards::SlotMask(card.id);
        const bool owned=(p.earned_cards&mask)||(card.award.source==cards::CardSource::lesson_reward&&p.card_awarded);
        p.earned_cards|=mask;
        if(owned||!CardIsBought(card))continue;
        const auto price=std::min(beans,kMerchantCardPrice);
        beans-=price;p.spent_beans+=price;
    }
    if(p.map_id==kIntroductionMapId)p.card_awarded=p.card_taken=true;
    if(p.map_id==28&&cards::StoryBookGrantsSecretCard(p.earned_cards,beans))p.earned_cards|=cards::SlotMask(cards::kWizardCards[cards::kHarryCardSlot].id);
    if(p.map_id==17)p.item_flags|=campaign::kHasMoly|campaign::kHasBark;     // Snape's errand
    if(p.map_id==18)p.item_flags|=campaign::kHasDittany|campaign::kHasMucus;
}

} // namespace hpvr::quest::levels
