#pragma once

// MapEventGraph receivers for the Lev3 dungeon family (Lev3_Dungeon,
// Lev3_DungeonB). Header-only so quest_map_events.cpp can use it without a
// new link dependency.

#include <string_view>

namespace hpvr::quest::dungeonb {

// The graph admits these only on maps that contain a Hub3.BloodyBaron, so the
// six shipped maps keep byte-identical graphs and save fingerprints.
inline constexpr std::string_view kDungeonMarkerClass = "hub3.bloodybaron";

// Event-less receivers that must become `actor` nodes so their Tag reaches
// the dungeonb::Director as an actor_trigger effect.
constexpr bool IsDungeonActorReceiverClass(std::string_view name) {
    return name == "hub3.bloodybaron" || name == "hpbase.givehousepoints" ||
        name == "engine.triggerwind" || name == "harrypotter.gargoyle" ||
        name == "hpbase.triggeredviewflash" || name == "hpparticle.lumosplatform";
}
// Engine.ParticleTrigger extends Dispatcher. The graph has a particle_trigger node kind for it;
// this predicate is for the census.
constexpr bool IsDungeonDispatcherClass(std::string_view name) {
    return name == "engine.particletrigger";
}

}  // namespace hpvr::quest::dungeonb
