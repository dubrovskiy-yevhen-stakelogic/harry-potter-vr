#pragma once

// Campaign facts the playthrough simulator and its per-map plug-ins read. The helpers below read
// kQuestMaps (rows 0-29, QuestMapDescriptor::next_stem and the kMap* row flags).

#include "hpvr/quest_maps.h"

#include <cstdint>
#include <string_view>

namespace hpvr::quest::playthrough {

namespace campaign {
//  (namespace playthrough::campaign).
inline constexpr const auto& kRows = kQuestMaps;
inline const QuestMapDescriptor* Find(unsigned id) { return FindQuestMap(id); }
inline bool IsWalkingSpellMap(unsigned id) { return ::hpvr::quest::IsWalkingSpellMap(id); }
inline bool HasCharmsSpellProfiles(unsigned id) { return ::hpvr::quest::HasCharmsSpellProfiles(id); }
inline bool HasIncendioSpellProfile(unsigned id) { return ::hpvr::quest::HasIncendioSpellProfile(id); }
inline bool CarriesStarsIn(unsigned id) { return ::hpvr::quest::CarriesStarsIn(id); }
inline bool UsesRetailDispatcherDelays(unsigned id) { return ::hpvr::quest::UsesRetailDispatcherDelays(id); }
}  // namespace campaign

// Short names inside namespace playthrough.
inline constexpr const auto& kCampaignRows = kQuestMaps;
inline const QuestMapDescriptor* FindCampaignRow(unsigned id) { return FindQuestMap(id); }
inline constexpr const auto& kSimCampaign = kQuestMaps;
inline const QuestMapDescriptor* SimMap(unsigned id) { return FindQuestMap(id); }
inline bool SimCarriesStarsIn(unsigned id) { return CarriesStarsIn(id); }
inline bool SimRetailDispatcherDelays(unsigned id) { return UsesRetailDispatcherDelays(id); }
inline const QuestMapDescriptor* FindSimMap(unsigned id) { return FindQuestMap(id); }

// Castle walking maps after the tutorials (Lev2_Inc_A on) know Flipendo,
// Alohomora and Wingardium on entry. The campaign rows 14-29 carry only
// kCampaign flags until each map's port sets its own spell flags, so the
// simulator reads the spells a player has learned by then from the row id.
inline bool HasCampaignCharms(unsigned id) { return id >= kLev2IncAMapId && FindQuestMap(id) != nullptr; }
// Incendio is taught on Lev2_Inc_A (6) and known on every later row.
inline bool KnowsIncendioOnEntry(unsigned id) { return id > kLev2IncAMapId && FindQuestMap(id) != nullptr; }
// Lumos is taught on Lev3_Intro / Lev3_Lumos (14, 15): the simulator treats it as known on entry
// from Lev3_PreDungeon (16) on.
inline bool KnowsLumosOnEntry(unsigned id) { return id >= kLev3PreDungeonMapId && FindQuestMap(id) != nullptr; }

}  // namespace hpvr::quest::playthrough
