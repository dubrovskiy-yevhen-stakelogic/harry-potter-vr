#pragma once

// One owner per creature actor class per campaign row.
//
// Maps 6-28 run creatures through several controllers:
//   director   - creature_sys::CreatureDirector (quest_creature_director.h,
//                kMapCreatures rows 6, 7, 12 and 15)
//   grounds    - the grounds GroundsRuntime walkers and GroundsPlant
//                tentacula (kMapGrounds rows, row 11's snails/tentacula and,
//                the kMapGroundsSnails row 12's snails)
//   fire2      - Fire2Runtime (row 11 Lev2_Fire2: SpikyBush, Doxie1,
//                FireCrab, rolllog and its ZoneInfo pain)
//   fire1      - fire1::Level (kMapFire1Runtime row 12: FireCrabs and the
//                ZoneInfo pain pits)
//   snare_room - creature_sys::SnareRoom (kMapSnareRoom row 25:
//                DevilsSnareNew)
// This table is the single answer to "who simulates, damages Harry with,
// takes spells on and saves this actor". Every loader filters its census by
// it, so no actor has two controllers. A class on a row with no owner is drawn as authored and
// does nothing (Lev2_fire1's patrol snails).
//
// Lev3_Troll (row 20, kMapDirectorCreaturesOnly): the director
// owns only the Endgame alcove's Doxie1, FireCrab and VenomousTent1; its
// ZoneInfo pain zones stay with TrollChapter (no owner here), and the alcove
// Snail is a standalone grounds snail (kMapStandaloneSnails).
//
// Retail: each of these is one UnrealScript class (Hog2.Doxie1,
// Hub2.SpikyBush, Hog2.VenomousTent1/2, Hog2.FireCrab, Hog2.DevilsSnare /
// DevilsSnareEncounter / DevilsSnareNew, Hog2.Snail, HarryPotter.rolllog)
// whose state code runs once per actor; ZoneInfo PainTimer runs once per pawn.
// Two controllers for one actor would double its attacks, its damage and its
// Event, which retail never does.

#include "hpvr/quest_creature_director.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <string_view>

namespace hpvr::quest::creature_sys {

enum class CreatureOwner : std::uint8_t { none, director, grounds, fire2, fire1, snare_room };
// A campaign row for loaders that filter by owner. A struct, so a stray
// `true` (the old map-12 `fire1_owns_crabs` flag) does not compile as row 1.
struct CreatureOwnerRow { unsigned map_id = 0; };

constexpr std::string_view CreatureOwnerName(CreatureOwner owner) {
    switch (owner) {
    case CreatureOwner::director: return "director";
    case CreatureOwner::grounds: return "grounds";
    case CreatureOwner::fire2: return "fire2";
    case CreatureOwner::fire1: return "fire1";
    case CreatureOwner::snare_room: return "snare_room";
    default: return "none";
    }
}

// ZoneInfo and its subclasses carry PainTimer zones; they share one pseudo
// class so a row hands all its pain zones to one controller.
inline constexpr std::string_view kPainZoneClass = "engine.zoneinfo";
constexpr std::string_view CreatureOwnerClass(std::string_view folded_class) {
    if (folded_class == "engine.waterzone" || folded_class == "engine.lavazone" || folded_class == "engine.slimezone")
        return kPainZoneClass;
    return folded_class;
}

// Folded creature AI classes (plus the pain-zone pseudo class) the table
// assigns. Other classes (gnomes, NPCs, props, SpecialEvent, BlockAll) are
// not creature-owned here: gnomes keep the castle gnome AI, SpecialEvent
// damage and BlockPlayer/BlockAll stay with the director on its rows.
inline constexpr std::array<std::string_view, 11> kCreatureOwnerClasses{
    "hog2.devilssnare", "hog2.devilssnareencounter", "hog2.devilssnarenew", "hub2.spikybush", "hog2.doxie1",
    "hog2.venomoustent1", "hog2.venomoustent2", "hog2.firecrab", "hog2.snail", "harrypotter.rolllog", kPainZoneClass};

constexpr bool IsOwnedCreatureClass(std::string_view folded_class) {
    const auto cls = CreatureOwnerClass(folded_class);
    return std::ranges::find(kCreatureOwnerClasses, cls) != kCreatureOwnerClasses.end();
}

// Classes CreatureDirector implements (LoadCreatureCensus). Tut1Gnome is read
// by the census but always handed back to the castle gnome AI.
constexpr bool IsDirectorClass(std::string_view folded_class) {
    const auto cls = CreatureOwnerClass(folded_class);
    return cls == "hog2.devilssnare" || cls == "hog2.devilssnareencounter" || cls == "hub2.spikybush" ||
           cls == "hog2.doxie1" || cls == "hog2.venomoustent1" || cls == "hog2.venomoustent2" ||
           cls == "hog2.firecrab" || cls == kPainZoneClass;
}

// The owner of `folded_class` on campaign row `map_id`. Map-specific
// controllers win over the generic director on their rows.
constexpr CreatureOwner CreatureOwnerOf(unsigned map_id, std::string_view folded_class) {
    const auto cls = CreatureOwnerClass(folded_class);
    if (!IsOwnedCreatureClass(cls)) return CreatureOwner::none;
    if (HasSnareRoom(map_id)) return cls == "hog2.devilssnarenew" ? CreatureOwner::snare_room : CreatureOwner::none;
    if (map_id == kLev2Fire2MapId) {
        if (cls == "hub2.spikybush" || cls == "hog2.doxie1" || cls == "hog2.firecrab" || cls == "harrypotter.rolllog" ||
            cls == kPainZoneClass)
            return CreatureOwner::fire2;
        if (cls == "hog2.venomoustent1" || cls == "hog2.venomoustent2" || cls == "hog2.snail") return CreatureOwner::grounds;
        return CreatureOwner::none;
    }
    // Snails-only grounds rows (Lev2_fire1): the walkers own Hog2.Snail.
    if (HasGroundsSnails(map_id) && cls == "hog2.snail") return CreatureOwner::grounds;
    if (HasFire1Runtime(map_id) && (cls == "hog2.firecrab" || cls == kPainZoneClass)) return CreatureOwner::fire1;
    // A creatures-only director leaves the row's pain zones to its own controller.
    if (HasDirectorCreaturesOnly(map_id) && cls == kPainZoneClass) return CreatureOwner::none;
    if (HasCreatureRuntime(map_id) && IsDirectorClass(cls)) return CreatureOwner::director;
    if (HasGroundsRuntime(map_id) && (cls == "hog2.venomoustent1" || cls == "hog2.venomoustent2" || cls == "hog2.snail"))
        return CreatureOwner::grounds;
    if (HasStandaloneSnails(map_id) && cls == "hog2.snail") return CreatureOwner::grounds;
    return CreatureOwner::none;
}

// True when no controller owns `folded_class` on the row (fallback paths such
// as the generic Incendio bush withering may then act on it).
constexpr bool IsUnownedCreatureClass(unsigned map_id, std::string_view folded_class) {
    return CreatureOwnerOf(map_id, folded_class) == CreatureOwner::none;
}

// Removes every actor whose class another controller owns on `map_id` from a
// director census (the creature vectors and class_of). Patrol points,
// triggers, reroutes, SpecialEvent damage and blockers are not creature
// classes and stay, except on a kMapDirectorCreaturesOnly row, where they
// leave too (they belong to the row's own controller). Returns the removed
// actors. On rows where the director owns all its classes (6, 7, 15) nothing
// is removed, so the census, the director fingerprint and old saves are
// unchanged.
inline std::set<std::int32_t> FilterCreatureCensusForMap(CreatureCensus& census, unsigned map_id) {
    std::set<std::int32_t> foreign;
    for (const auto& [actor, cls] : census.class_of)
        if (IsOwnedCreatureClass(cls) && CreatureOwnerOf(map_id, cls) != CreatureOwner::director) foreign.insert(actor);
    if (HasDirectorCreaturesOnly(map_id)) {
        for (const auto& [actor, cls] : census.class_of) if (!IsOwnedCreatureClass(cls)) foreign.insert(actor);
        census.special_damage.clear(); census.blockers.clear(); census.patrol_triggers.clear(); census.reroutes.clear();
    }
    if (foreign.empty()) return foreign;
    const auto drop = [&](auto& configs) {
        std::erase_if(configs, [&](const auto& c) { return foreign.contains(c.actor); });
    };
    drop(census.heads); drop(census.roots); drop(census.snares); drop(census.encounters);
    drop(census.bushes); drop(census.doxies); drop(census.crabs); drop(census.pain_zones);
    for (const auto actor : foreign) census.class_of.erase(actor);
    return foreign;
}

}  // namespace hpvr::quest::creature_sys
