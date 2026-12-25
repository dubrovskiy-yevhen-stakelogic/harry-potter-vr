#pragma once

// Campaign map 29, Snapes_Office: the post-Final end scene.
//
// Retail: a cutscene-only map. Harry0 is parked off stage; CutScene1 (Tag StartScene,
// bLevelLoadStarts, bDelayLevelFadeIn) walks Snape (Tut1.CutSnape) to his office while Fred
// (Tut1.Tut1Fred) and George (HarryPotter.george) sneak in, and ends with `Trigger
// SnapesOfficeScene`. CutScene2 is the jelly-bean prank: 40 directional HPBase.SpawnThingy bean
// spawners fired by cutscene lines and 13 Dispatchers (OutDelays), 6 cabinet-door Movers
// (troll_landing), the BeanEverest pile Mover, 3 MusicEvents, FadeOut/Fadein, then `Trigger
// GotoCreditsStoryBook`: TriggerGotoStoryBook0 (StoryBookIdx 16) -> FEBook.EndGame (folio,
// credits, MAIN). Its TriggerToSendWhenDone (ChangeLevel -> startup.unr) is never sent.
//
// This module is the portable part of the HPVR runtime for the map: the level
// check, the bean barrage (every SpawnThingy.Trigger spawns one more bean on
// the retail launch arc) and the cutscene screen fade. Unreal units, no GPU,
// audio or save access. Scene glue: android/app/src/main/cpp/quest_ending_scene.inl.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_frontend_flow.h"
#include "hpvr/quest_spawn_visuals.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::ending {

inline constexpr std::string_view kSnapesOfficeStem = "snapes_office";
inline constexpr unsigned kBeanSpawnerCount = 40;       // HPBase.SpawnThingy with a jelly-bean SpawnClass
inline constexpr std::size_t kMaximumBeans = 256;       // live beans kept; the oldest resting one is recycled
inline constexpr float kBeanFlightSeconds = 3.0F;       // BuildSpawnArc time step window

// Ending-map census, checked against the retail layout.
struct EndingLevel {
    flow::EndingMapPlan plan;                     // level-load scene, book-16 relay, front-end exit
    std::vector<spawn_visuals::Spawner> beans;    // directional jelly-bean spawners (census order)
    std::map<std::int32_t, std::size_t> bean_of;  // spawner actor -> beans index
    std::int32_t snape = 0, fred = 0, george = 0; // cast actors (Tut1.CutSnape, Tut1.Tut1Fred, HarryPotter.george)
    std::int32_t bean_pile = 0;                   // Mover Tag BeanEverest
    unsigned cabinet_doors = 0, dispatchers = 0, music_events = 0, cutscenes = 0;
    bool delay_level_fade_in = false;             // the level-load scene's bDelayLevelFadeIn
};
// Fails (with a reason) unless the census is a cutscene-only ending map
// (flow::InspectEndingMap) with the three-character cast and 40 bean spawners.
bool LoadEndingLevel(const wand::Hp1ActorVisualCensus& census, EndingLevel& out, std::string* error = nullptr);

// Highest floor at or below a point, memoised on an 8 uu (XY) / 16 uu (Z) grid:
// beans from one spawner fly nearly the same arc, so the scene's collision
// scan runs once per cell instead of 120 times per second of flight.
spawn_visuals::FloorProbe CachedFloorProbe(spawn_visuals::FloorProbe probe);

struct BeanFlight {
    std::uint32_t serial = 0;
    std::int32_t spawner = 0;           // SpawnThingy actor (the scene draws its cooked bean mesh)
    spawn_visuals::SpawnArc arc;
    float age = 0;
    std::int32_t start_yaw = 0;         // rotation units
    unsigned bounces_played = 0;        // arc.bounces already reported
    [[nodiscard]] spawn_visuals::Vec3 Position() const { return arc.At(age); }
    [[nodiscard]] std::int32_t Yaw() const { return spawn_visuals::SpawnArc::SpinYaw(start_yaw, age, arc.spin_units_per_second); }
};
struct BeanBounce { std::int32_t spawner = 0; spawn_visuals::Vec3 position{}; };

// HPBase.SpawnThingy.Trigger for the office's bean spawners: one new bean on
// EVERY trigger, launched (96 - 32 + Rand(64), 0, 40) >> Rotation times
// fVelocityModifier, PHYS_Falling with bBounce (spawn_visuals::BuildSpawnArc).
// Rand(64) is a deterministic xorshift seeded from the census.
class BeanBarrage {
public:
    void Load(const EndingLevel& level, std::uint32_t seed);
    [[nodiscard]] bool Owns(std::int32_t spawner) const { return bean_of_.contains(spawner); }
    // One SpawnThingy.Trigger. False when the actor is not a bean spawner.
    // `wall` (optional): the scene's walls, so no bean leaves the office.
    bool Trigger(std::int32_t spawner, const spawn_visuals::FloorProbe& floor, const spawn_visuals::WallProbe* wall = nullptr);
    // Ages every bean; bean_bounce events (sound flag) since the last call go to `bounces`.
    void Advance(float seconds, std::vector<BeanBounce>* bounces = nullptr);
    [[nodiscard]] const std::vector<BeanFlight>& flights() const { return flights_; }
    [[nodiscard]] unsigned spawned() const { return spawned_; }
    [[nodiscard]] unsigned spawned_by(std::int32_t spawner) const;
    void Clear() { flights_.clear(); spawned_ = 0; per_spawner_.clear(); }

private:
    std::vector<spawn_visuals::Spawner> spawners_;
    std::map<std::int32_t, std::size_t> bean_of_;
    std::map<std::int32_t, unsigned> per_spawner_;
    std::vector<BeanFlight> flights_;
    std::uint32_t state_ = 0x9e3779b9U, serial_ = 0;
    unsigned spawned_ = 0;
};

} // namespace hpvr::quest::ending
