#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>

#include "hpvr/quest_maps.h"
#include "hpvr/quest_wizard_cards.h"

namespace hpvr::quest::campaign {

// Folio card ids in baseHarry.WizardCards order, from the card database.
constexpr std::array<unsigned,cards::kCardCount> FolioCardIds(){
    std::array<unsigned,cards::kCardCount> ids{};
    for(unsigned i=0;i<cards::kCardCount;++i)ids[i]=cards::kWizardCards[i].id;
    return ids;
}
inline constexpr std::array<unsigned,cards::kCardCount> kCardIds=FolioCardIds();
inline constexpr std::uint32_t kCardBits=cards::kCardBits;
inline constexpr std::array<unsigned,25> kRetailFolioIds{101,1,28,10,24,18,8,2,19,47,35,41,17,69,48,37,62,57,49,96,72,82,83,11,100};
static_assert(kCardIds==kRetailFolioIds,"save bit order is the retail folio order");
inline constexpr unsigned kGryffindor=3;
inline constexpr unsigned kFlipendoLesson=0;
inline constexpr unsigned kAlohomoraLesson=1;
inline constexpr unsigned kWingardiumLesson=2;
inline constexpr unsigned kIncendioLesson=3; // Lev2_Inc_A.
inline constexpr unsigned kLumosLesson=4;    // Lev3_Intro.
inline constexpr unsigned kBroomLesson=5;
inline constexpr unsigned kPointLimit=1000000;
// baseHarry travel flags (var travel): bHasCloak, bHasDittany, bHasMucus,
// bHasFlute, bHasMoly, bHasBark. They persist across maps like house points.
inline constexpr std::uint32_t kHasCloak=1U<<0,kHasDittany=1U<<1,kHasMucus=1U<<2,
    kHasFlute=1U<<3,kHasMoly=1U<<4,kHasBark=1U<<5;
inline constexpr std::uint32_t kItemFlagBits=(1U<<6)-1U;

constexpr std::uint32_t CardMask(unsigned owned_id){return cards::SlotMask(owned_id);}
constexpr unsigned CardCount(std::uint32_t mask){return cards::CollectedCount(mask);}
constexpr unsigned LessonPoints(unsigned passes){
    return passes<=4?5U*passes*(passes+1U)/2U:0U;
}
constexpr unsigned ChallengePoints(unsigned stars){
    return stars>8?0U:stars==8?20U:stars>=6?10U:5U;
}

// The original houses rise alongside Harry with bounded random variation.
// A caller-supplied seed makes a selected-level preset reproducible.
inline void AddHousePoints(std::array<unsigned,4>& houses,unsigned award,std::uint32_t seed){
    if(!award)return;
    auto random=[&](){seed=seed*1664525U+1013904223U;return seed;};
    const auto gryffindor=std::min(kPointLimit,houses[kGryffindor]+std::min(award,kPointLimit));
    houses[kGryffindor]=gryffindor;
    const auto lead=std::min(gryffindor,58U);
    houses[2]=std::min(kPointLimit,std::max(houses[2],gryffindor+1U+random()%std::max(lead,1U)));
    const auto hufflepuff=static_cast<unsigned>((std::uint64_t(gryffindor)*(5000U+random()%2000U))/10000U);
    const auto ravenclaw=static_cast<unsigned>((std::uint64_t(gryffindor)*(7000U+random()%2000U))/10000U);
    houses[1]=std::max(houses[1],hufflepuff);
    houses[0]=std::max(houses[0],ravenclaw);
}

inline unsigned RaiseLessonPoints(std::array<unsigned,8>& awarded,std::array<unsigned,4>& houses,
                                 unsigned lesson,unsigned points,std::uint32_t seed){
    if(lesson>=awarded.size())return 0;
    const unsigned maximum=lesson<5?50U:lesson<7?20U:0U;
    if(points>maximum||points<=awarded[lesson])return 0;
    const auto delta=points-awarded[lesson];awarded[lesson]=points;
    AddHousePoints(houses,delta,seed);
    return delta;
}

struct LevelStart {
    std::uint32_t earned_cards=0,completed_maps=0;
    std::array<unsigned,4> house_points{};
    std::array<unsigned,8> lesson_best{},lesson_points{};
    unsigned banked_beans=0,lesson_passes=0;
    bool card_awarded=false,card_taken=false;
    unsigned carried_stars=0;  // baseHarry.numStars from a perfect previous map (Inc_A -> Inc_B).
};

// A single perfect story clear of earlier maps, without repeatable menu farming.
// Map-local actor IDs, stars and event state belong to the fresh selected map.
// Declared campaign maps after map 5 get the map-5 preset plus their spell
// lessons (Incendio after Lev2_Inc_A). Cards of maps 5+ are
// seeded below; their beans are not tallied yet (open item when chapter 2 ships).
// Cards: every card each earlier map awards (cards::MapCardMask); maps 5+ too.
inline std::optional<LevelStart> PerfectPriorProgress(unsigned selected_map){
    if(!IsSupportedQuestMap(selected_map))return std::nullopt;
    if(selected_map>5){
        auto result=PerfectPriorProgress(5);
        result->completed_maps=(1U<<selected_map)-1U;
        // Cards of every earlier map, maps 5+ included (cards database);
        // their beans are still not tallied.
        for(unsigned map=kHogwartsGroundsMapId;map<selected_map;++map)result->earned_cards|=cards::MapCardMask(map);
        if(selected_map>6){
            result->lesson_best[kIncendioLesson]=100;result->lesson_points[kIncendioLesson]=LessonPoints(4);
            AddHousePoints(result->house_points,LessonPoints(4),0x48505660U+kIncendioLesson);
        }
        // A map whose StarsTrigger counts the previous map's
        // stars starts with all of them (Inc_B: Inc_A's 5).
        if(CarriesStarsIn(selected_map))result->carried_stars=PlacedStarCount(selected_map-1);
        // Lumos is learned on the first kMapLumosSpell row (Lev3_Intro);
        // a later Lumos map starts with it.
        if(HasQuestMapFlag(selected_map,kMapLumosSpell)&&HasQuestMapFlag(selected_map-1,kMapLumosSpell)){
            result->lesson_best[kLumosLesson]=100;result->lesson_points[kLumosLesson]=LessonPoints(4);
            AddHousePoints(result->house_points,LessonPoints(4),0x48505660U+kLumosLesson);
        }
        return result;
    }
    LevelStart result;
    result.completed_maps=(1U<<selected_map)-1U;
    if(selected_map>0){
        result.earned_cards|=cards::MapCardMask(0U);
        result.card_awarded=result.card_taken=true;result.lesson_passes=4;
        result.lesson_best[kFlipendoLesson]=100;
        result.lesson_points[kFlipendoLesson]=LessonPoints(4);
        result.banked_beans=4;  // 29 beans less the 25 of the Dumbledore card (Tut1Fred3 salePrice)
        for(unsigned round=1;round<=4;++round)AddHousePoints(result.house_points,round*5U,0x48505652U+round);
    }
    if(selected_map>1){
        result.banked_beans+=37;
        AddHousePoints(result.house_points,ChallengePoints(8),0x48505657U);
    }
    if(selected_map>2){
        result.earned_cards|=cards::MapCardMask(2U);
        result.banked_beans+=4;
        result.lesson_best[kBroomLesson]=100;result.lesson_points[kBroomLesson]=20;
        AddHousePoints(result.house_points,20,0x48505658U);
    }
    if(selected_map>3){
        result.earned_cards|=cards::MapCardMask(3U);result.banked_beans+=83;
        for(const auto lesson:{kAlohomoraLesson,kWingardiumLesson}){
            result.lesson_best[lesson]=100;result.lesson_points[lesson]=LessonPoints(4);
            AddHousePoints(result.house_points,LessonPoints(4),0x48505660U+lesson);
        }
        AddHousePoints(result.house_points,20,0x48505664U);
    }
    if(selected_map>4){result.earned_cards|=cards::MapCardMask(4U);result.banked_beans+=35-25;}
    return result;
}

} // namespace hpvr::quest::campaign
