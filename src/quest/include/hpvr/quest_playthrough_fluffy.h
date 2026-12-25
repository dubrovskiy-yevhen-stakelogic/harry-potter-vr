#pragma once
// Playthrough plug-in for campaign map 24, Lev5_fluffy.
//
// The Fluffy fight is not event-graph content: it runs in the map controller
// hpvr::quest::fluffy_level::Runtime (quest_fluffy_level.h). Run() drives the
// authored critical path through the MapEventGraph and, at the boss, runs that
// controller with a bot Harry the way the scene does: every graph actor_trigger goes to
// HandleActorTrigger, the CutScene2 release equips the flute (CutRelease), the bot holds the
// flute to one head at a time, and FrameOutput::dispatch is fired into the graph. So the
// FluffySleep -> CutScene3 -> ChangeLevel Lev5_snare exit is proven by the real controller, not
// by a hand-written broadcast.
#include "hpvr/quest_playthrough_sim.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace hpvr::quest::playthrough::fluffy_run {

// Route + gates. The route's `dispatch fluffysleep` stands for the boss fight;
// Run() replaces it with the controller. RunRoute() on this plug-in keeps the
// authored broadcast (used for the necessity analysis and the CLI).
MapPlugin Plugin();

struct FightOptions {
    std::uint32_t seed{1};        // fluffy::Initialize load shuffle of the (Listen, Sleep) pairs.
    float max_seconds{300.F};     // Gives up after this much fight time.
    float step_seconds{.05F};     // Frame length of the bot loop.
    float harry_speed{215.F};     // HarryL0 GroundSpeed (uu/s).
    float harry_half_height{41.F};// BlockPlayer overlap test (CutHarry H41 stand-in).
};

struct FightReport {
    bool encounter{};             // BossEncounterTrigger0 reached HandleActorTrigger.
    bool flute_equipped{};        // CutRelease at HPLOC2 swapped the wand for the flute.
    bool won{};                   // FrameOutput::dispatch carried fluffysleep.
    bool props_applied{};         // CutScene3 WalkthisWay reached HandleActorTrigger.
    float seconds{}, damage{};
    unsigned attacks{}, bites{}, lulls{}, misses{}, blockers_removed{};
    std::array<float, 3> listen{}, sleep{};   // After the shuffle, L/M/R.
    std::vector<unsigned> order;              // Heads lulled, in order.
    std::vector<std::string> dispatch;        // Tags the controller fired.
    std::vector<std::string> log;
    std::string problem;
};

struct ProofResult {
    SimResult sim;      // Controller-driven run (mode "route+controller").
    FightReport fight;
    // Progress keys of the session at the end, from a fixed probe list (doors,
    // trapdoor leaves, cutscenes, the WalkthisWay / FluffyDefeated tags).
    std::vector<std::string> keys_seen;
};

// Whole map: level-load cutscenes, the authored route and the controller fight.
// Passes only when the CutScene3 ChangeLevel to lev5_snare fires.
ProofResult Run(const wand::Hp1ActorVisualCensus& census, const FightOptions& fight = {},
                const RunOptions& options = {});

}  // namespace hpvr::quest::playthrough::fluffy_run
