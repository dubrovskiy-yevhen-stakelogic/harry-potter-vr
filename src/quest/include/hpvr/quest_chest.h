#pragma once

#include <cstdint>
#include <string_view>

#include "hpvr/quest_wizard_cards.h"

namespace hpvr::quest::chest {

constexpr bool IsChest(std::string_view name){
    return name=="hprops.bronzechest"||name=="hprops.ironchest"||name=="hprops.woodchest"||name=="hprops.goldchest";
}
constexpr std::int32_t RewardActor(std::int32_t source,unsigned index){
    return source>0&&source<1000000&&index<8?0x20000000+source*16+static_cast<std::int32_t>(index):0;
}
// HPBase.SpawnThingy spawns a new actor on every Trigger. Spawn 0 of spawner S
// keeps the original 0x30000000+S pickup id; repeat n>0 gets its own stride so
// collected and activated state stays per instance.
inline constexpr std::int32_t kSpawnedPickupBase=0x30000000;
inline constexpr std::int32_t kSpawnRepeatStride=0x100000;
inline constexpr unsigned kMaximumSpawnRepeats=7;
constexpr std::int32_t SpawnedPickup(std::int32_t spawner,unsigned repeat=0){
    return spawner>0&&spawner<=100000&&repeat<=kMaximumSpawnRepeats?
        kSpawnedPickupBase+spawner+static_cast<std::int32_t>(repeat)*kSpawnRepeatStride:0;
}
// Repeat index of a spawned pickup id, or -1 when the id is not one.
constexpr int SpawnRepeat(std::int32_t reference){
    if(reference<=kSpawnedPickupBase)return -1;
    const auto offset=reference-kSpawnedPickupBase,repeat=offset/kSpawnRepeatStride,spawner=offset%kSpawnRepeatStride;
    return spawner>0&&spawner<=100000&&repeat<=static_cast<std::int32_t>(kMaximumSpawnRepeats)?static_cast<int>(repeat):-1;
}
// Owned card id of any HProps.WC* class (placed, chest, spawned or sold), from
// the card database in quest_wizard_cards.h; 0 for every other class.
constexpr unsigned RewardCardId(std::string_view name){return cards::CardIdForClass(name);}
// Card id of a Charms Training (Lev_Tut3) pickup reference: the placed WCToke0
// (2918) and bronzechest8's (2846) first ejected object, WCMuldoon.
constexpr unsigned CardId(std::int32_t actor){
    return actor==2918?cards::CardIdForClass("wctoke"):actor==RewardActor(2846,0)?cards::CardIdForClass("wcmuldoon"):0U;
}

} // namespace hpvr::quest::chest
