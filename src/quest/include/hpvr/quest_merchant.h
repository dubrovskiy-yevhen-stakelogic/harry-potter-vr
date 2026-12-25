#pragma once

// Generic Fred-style merchant (HarryPotter.fred.bump), read from any map.
//
//   if(other==playerharry && merchant && numBeans>=salePrice){
//       TriggerEvent(saleScene); AddBeans(-salePrice); merchant=false; }
//
// The sale is one-shot per actor: once sold, the merchant falls back to its
// normal bump lines. Callers persist "sold" with their per-map event memory
// (ChallengeActivated / RememberChallengeEvent on the merchant reference),
// never with the global tutorial card_awarded flag.

#include "hpvr/hp1_gesture.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::merchant {

struct Sale {
    std::int32_t merchant=0;
    std::string object_name;   // folded
    unsigned price=0;
    std::string scene_tag;     // folded saleScene, the Tag of the sale CutScene
};

// Every actor serializing merchant=True with a positive salePrice and a
// saleScene. Fails (nullopt) on a malformed merchant rather than skipping it.
std::optional<std::vector<Sale>> LoadSales(const wand::Hp1ActorVisualCensus& census);

// Follows the sale scene: CutScene(s) tagged scene_tag -> "Trigger X" script
// lines -> HPBase.SpawnThingy tagged X with a wizard-card SpawnClass.
struct SaleReward {
    std::int32_t scene=0;      // the sale CutScene
    std::int32_t spawner=0;    // the SpawnThingy that spawns the card
    unsigned card_id=0;        // campaign card id (chest::RewardCardId)
    std::string spawn_tag;     // folded
};
std::optional<SaleReward> FindSaleReward(const wand::Hp1ActorVisualCensus& census,const Sale& sale);

constexpr bool PurchaseReady(const Sale& sale,unsigned beans,bool sold,bool cutscene_playing){
    return sale.merchant&&sale.price&&!sale.scene_tag.empty()&&!sold&&!cutscene_playing&&beans>=sale.price;
}
constexpr unsigned BeansAfterPurchase(const Sale& sale,unsigned beans){
    return beans>=sale.price?beans-sale.price:beans;
}

// ---- The shipped VR bump sale (maps 5, 14, 16 and the grounds maps) ----
// Retail sells on Bump. VR has no capsule bump, so the Quest runtime arms the
// sale on approach: a cutscene or menu (controlled) disarms it, walking out
// past kRearmDistance re-arms it, and the bump fires inside kBumpReach.
// CutScene7 on Lev3_Intro leaves Harry ~2.25 m from Fred, so a sale needs a
// fresh approach after any scene. Distances are metres from Harry's eyes to
// the merchant's origin raised 1.2 m.
inline constexpr float kRearmDistance=2.3F;
inline constexpr float kBumpReach=1.9F;
inline constexpr float kBumpMinimum=.01F;

// Updates `armed` for this frame; true when an armed bump is in reach.
inline bool UpdateApproach(bool& armed,bool controlled,float distance){
    if(controlled||!std::isfinite(distance)){armed=false;return false;}
    if(distance>kRearmDistance)armed=true;
    return armed&&distance>=kBumpMinimum&&distance<=kBumpReach;
}

// The merchant has something to sell this player: one-shot, salePrice beans.
constexpr bool SaleOpen(unsigned price,std::string_view scene_tag,bool sold,unsigned beans){
    return price&&!scene_tag.empty()&&!sold&&beans>=price;
}

enum class BumpSale {
    out_of_reach,  // disarmed, not re-armed, or not within kBumpReach (UpdateApproach)
    closed,        // already sold, nothing to sell, or fewer than salePrice beans
    busy,          // dialogue, a lesson or the bump cooldown holds the bump
    blocked,       // world geometry between Harry and the merchant
    sell,          // TriggerEvent(saleScene) now
};
struct BumpFrame {
    bool controlled=false;  // a cutscene or menu controls the world
    float distance=0;
    unsigned beans=0;
    bool sold=false;        // ChallengeActivated on the merchant reference
    bool busy=false;
};
// One frame of the shipped bump sale (AdvanceLev3Intro on map 14, the
// Return-style bump loop of quest_challenge_runtime.inl on maps 5, 16 and the
// grounds maps). The runtime dispatches scene_tag on `sell`, then spends the
// beans, remembers the merchant and disarms. `line_of_sight` is only asked
// once every cheaper gate passed.
template<class LineOfSight>
BumpSale DecideBumpSale(bool& armed,unsigned price,std::string_view scene_tag,const BumpFrame& frame,LineOfSight&& line_of_sight){
    if(!UpdateApproach(armed,frame.controlled,frame.distance))return BumpSale::out_of_reach;
    if(!SaleOpen(price,scene_tag,frame.sold,frame.beans))return BumpSale::closed;
    if(frame.busy)return BumpSale::busy;
    if(!line_of_sight())return BumpSale::blocked;
    return BumpSale::sell;
}
// The merchant is in reach with a sale open: the Return-style contact order
// ranks it ahead of other speakers and it takes the bump slot this frame.
constexpr bool BumpSaleWanted(BumpSale decision){
    return decision==BumpSale::busy||decision==BumpSale::blocked||decision==BumpSale::sell;
}
constexpr const char* BumpSaleName(BumpSale decision){
    switch(decision){
    case BumpSale::out_of_reach:return "out_of_reach";
    case BumpSale::closed:return "closed";
    case BumpSale::busy:return "busy";
    case BumpSale::blocked:return "blocked";
    case BumpSale::sell:return "sell";
    }
    return "?";
}

} // namespace hpvr::quest::merchant
