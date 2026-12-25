#pragma once

#include "hpvr/quest_campaign_progress.h"

#include <array>
#include <cstdint>

// Signed HPBase.GiveHousePoints. Retail calls baseHarry.AddHousePoints(HousePoints) with a
// negative value for Snape's deductions (Lev3_Dungeon -5, Lev3_DungeonB -3).
// campaign::AddHousePoints takes an unsigned award, so deductions are applied here.
namespace hpvr::quest::campaign {

// Gryffindor never drops below zero; the rival houses are not lowered, which
// matches the retail HUD (only Harry's house changes on a deduction).
inline unsigned DeductHousePoints(std::array<unsigned, 4>& houses, unsigned penalty) {
    const auto applied = std::min(houses[kGryffindor], penalty);
    houses[kGryffindor] -= applied;
    return applied;
}

// Returns the signed change actually applied to Gryffindor.
inline int ApplyHousePointDelta(std::array<unsigned, 4>& houses, int delta, std::uint32_t seed) {
    if (delta > 0) {
        const auto before = houses[kGryffindor];
        AddHousePoints(houses, static_cast<unsigned>(delta), seed);
        return static_cast<int>(houses[kGryffindor] - before);
    }
    if (delta < 0) {
        const auto penalty = delta == INT32_MIN ? 0x80000000U : static_cast<unsigned>(-delta);
        return -static_cast<int>(DeductHousePoints(houses, penalty));
    }
    return 0;
}

}  // namespace hpvr::quest::campaign
