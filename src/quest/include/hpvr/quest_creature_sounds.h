#pragma once

// HPSounds cues the creature director plays on creature maps
// (Hub2_sfx, critters_sfx, critters2_sfx object names; the director emits
// "HPSounds.<group>.<name>" and the scene keeps the last segment). Appended to
// the gameplay audio plan of HasCreatureRuntime maps; a cue that is missing or
// not MPEG stays silent.
//
// Every HasCreatureRuntime row (6, 7, 12, 15) plans all 36 kCreatureSounds. The per-field lists
// below are what each Director field can emit (copied from the PushSound calls of
// quest_tentacula.h, quest_devils_snare.h, quest_spiky_bush.h, quest_doxie.h and
// quest_creature_fire_crab.h; the quest_creature_sounds test scans those headers and fails when a
// literal is missing here). DirectorCuesFor() gives the cues a loaded census can play.

#include <array>
#include <string_view>
#include <vector>

namespace hpvr::quest::creature_sys {

inline constexpr std::array<const char*, 36> kCreatureSounds{
    "spiky_bush_shootlots1", "spiky_bush_shootlots2", "spiky_bush_shootlots3", "spiky_bush_shootlots4", "spiky_bush_wilt",
    "DS_Hit_01", "DS_Hit_02", "DS_Hit_03", "DS_Hit_04", "DS_Hit_05_Long", "DS_Hit_06", "DS_Hit_07",
    "doxy_attack3", "doxy_defeated", "doxy_ouch1", "doxy_ouch2", "doxy_ouch3", "doxy_run_away",
    "doxy_stunned1", "doxy_stunned2", "doxy_stunned3",
    "vt_small_attack1", "vt_small_attack2", "vt_small_attack3", "vt_small_attack4", "vt_small_attack5",
    "vt_small_ouch1", "vt_small_ouch2", "vt_small_wilt",
    "vt_big_attack1", "vt_big_attack2", "vt_big_attack3", "vt_big_ouch1", "vt_big_ouch2", "vt_big_ouch3",
    "wizardcard_rotate"};

// The old 20-cue creature list. No row plans it; it records what the first cooks of rows 7, 12 and 15 held.
inline constexpr std::array<const char*, 20> kBaseCreatureSounds{
    "spiky_bush_shootlots1", "spiky_bush_shootlots2", "spiky_bush_shootlots3", "spiky_bush_shootlots4",
    "DS_Hit_04", "DS_Hit_05_Long", "DS_Hit_06", "DS_Hit_07",
    "doxy_attack3", "doxy_defeated", "doxy_ouch1", "doxy_ouch2", "doxy_ouch3", "doxy_run_away",
    "vt_small_attack1", "vt_small_attack2", "vt_small_attack3", "vt_small_attack4", "vt_small_attack5", "wizardcard_rotate"};

// Cues per Director field (object names, the last segment of the
// emitted "HPSounds.<group>.<name>").
inline constexpr std::array<std::string_view, 14> kDirectorTentaculaSounds{   // VenomousTent1/2 heads, small and large type
    "vt_small_attack1", "vt_small_attack2", "vt_small_attack3", "vt_small_attack4", "vt_small_attack5",
    "vt_small_ouch1", "vt_small_ouch2", "vt_small_wilt",
    "vt_big_attack1", "vt_big_attack2", "vt_big_attack3", "vt_big_ouch1", "vt_big_ouch2", "vt_big_ouch3"};
inline constexpr std::array<std::string_view, 7> kDirectorSnareSounds{   // DevilsSnare / DevilsSnareEncounter
    "DS_Hit_01", "DS_Hit_02", "DS_Hit_03", "DS_Hit_04", "DS_Hit_05_Long", "DS_Hit_06", "DS_Hit_07"};
inline constexpr std::array<std::string_view, 5> kDirectorSpikyBushSounds{
    "spiky_bush_shootlots1", "spiky_bush_shootlots2", "spiky_bush_shootlots3", "spiky_bush_shootlots4", "spiky_bush_wilt"};
inline constexpr std::array<std::string_view, 9> kDirectorDoxieSounds{
    "doxy_attack3", "doxy_defeated", "doxy_ouch1", "doxy_ouch2", "doxy_ouch3", "doxy_run_away",
    "doxy_stunned1", "doxy_stunned2", "doxy_stunned3"};
inline constexpr std::array<std::string_view, 14> kDirectorFireCrabSounds{   // no Director row places a crab today
    "Fire_Crab_Hit_01", "Fire_Crab_Hit_02", "Fire_Crab_SeeHarry", "Fire_Crab_Blast_07", "Fire_Crab_Blast_08", "Fire_Crab_Blast_09",
    "firecrab_attack", "Fire_Crab_Idle_02", "Fire_Crab_Idle_03", "Fire_Crab_Idle_04", "Fire_Crab_Idle_05", "Fire_Crab_Idle_06",
    "Fire_Crab_Dazed_01", "Fire_Crab_Dazed_02"};

// fire1::Level (row 12): fire-seed plants, boulders and its own
// FireCrabs (quest_fire_seeds.cpp, quest_boulders.cpp, quest_fire1_fire_crab.cpp).
inline constexpr std::array<std::string_view, 15> kFire1Sounds{
    "fireseed_seeds_fly", "fireseed_seeds_bounce", "fireseed_pickup2", "fireseed_hot",
    "big_boulder_roll", "big_boulder_thump",
    "Fire_Crab_Hit_01", "Fire_Crab_Hit_02", "Fire_Crab_Blast_07", "Fire_Crab_Blast_08", "Fire_Crab_Blast_09",
    "Fire_Crab_SeeHarry", "Fire_Crab_Dazed_01", "Fire_Crab_Dazed_02", "firecrab_attack"};

// Counts of a filtered Director census (CreatureCensus fields), so this header
// stays free of the director's includes.
struct DirectorCueCensus {
    std::size_t heads = 0, snares = 0, bushes = 0, doxies = 0, crabs = 0;
};
inline std::vector<std::string_view> DirectorCuesFor(const DirectorCueCensus& c) {
    std::vector<std::string_view> out;
    const auto add = [&](const auto& list) { out.insert(out.end(), list.begin(), list.end()); };
    if (c.heads) add(kDirectorTentaculaSounds);
    if (c.snares) add(kDirectorSnareSounds);
    if (c.bushes) add(kDirectorSpikyBushSounds);
    if (c.doxies) add(kDirectorDoxieSounds);
    if (c.crabs) add(kDirectorFireCrabSounds);
    return out;
}

// Cues of the director's FireCrab (quest_creature_fire_crab.h:
// firecrab_sfx and Critters_sfx), which no earlier creature row ran. Appended
// to the gameplay audio plan of kMapDirectorCreaturesOnly rows (Lev3_Troll).
inline constexpr std::array<const char*, 15> kFireCrabSounds{
    "Fire_Crab_Hit_01", "Fire_Crab_Hit_02", "Fire_Crab_SeeHarry", "Fire_Crab_Blast_07", "Fire_Crab_Blast_08",
    "Fire_Crab_Blast_09", "firecrab_attack", "Fire_Crab_Idle_02", "Fire_Crab_Idle_03", "Fire_Crab_Idle_04",
    "Fire_Crab_Idle_05", "Fire_Crab_Idle_06", "Fire_Crab_Dazed_01", "Fire_Crab_Dazed_02", "wizardcard_rotate"};
// Hog2.Snail cues the grounds snail controller plays
// (Snail.Timer slither, stateStunned ouch, SnailTrailColObj hit), for
// kMapStandaloneSnails rows.
inline constexpr std::array<const char*, 6> kSnailSounds{
    "snail_slither1", "snail_slither2", "snail_ouch1", "snail_ouch2", "snail_hit_01", "snail_hit_02"};

}  // namespace hpvr::quest::creature_sys
