#pragma once

// Checkpoint coverage for the campaign routes. A map's simulator
// route runs once as the reference. At every checkpoint of that run (the map
// arrival and each SavePoint the route touches, plus the save books whose
// spatial gate opens on the way) the session is banked into a real
// ProgressSave (graph_state = MapEventGraph::Serialize, world_state = the
// controller banks), written with WriteProgress and read back with
// ReadProgress. A fresh session restores the bank the way
// QuestScene::RestoreTransferredProgress does (no level-load cutscene replay)
// and finishes the rest of the route. Each resume must reach the reference's
// exit with the same stars and accept exactly the steps the reference
// accepted. Save books the route skips are touched where Harry passes them:
// a gated book once its gate opens, an ungated one right after the route step
// whose target stands within 1500 uu of it. Rows whose scene saves only a
// map-start snapshot (RemChase, FlyKeys, Quidditch: "Continue replays the
// Intro") resume from the start.

#include "hpvr/quest_frontend.h"
#include "hpvr/quest_playthrough_sim.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace hpvr::quest::playthrough::saves {

enum class CheckpointPolicy : std::uint8_t {
    authored,   // the level entrance and SavePoint events (CHALLENGE_WORLD banks)
    map_start,  // the scene saves the map-start snapshot only
};
// The scene's rule by table row (QuestScene::SaveCheckpoint).
CheckpointPolicy PolicyFor(unsigned map_id);

struct CheckpointResume {
    std::size_t after_step{};    // route steps applied before the save (0 = arrival)
    std::string source;          // "arrival" or the SavePoint object
    bool banked{}, written{}, read_back{}, restored{}, finished{};
    std::size_t graph_bytes{}, world_bytes{};
    std::uint32_t stars{};       // stars at the save
    std::string exit, problem;
    std::vector<std::string> mismatches;  // resumed steps accepted differently from the reference
};

struct SaveRunResult {
    unsigned map_id{};
    CheckpointPolicy policy{};
    SimResult reference;                    // the run the checkpoints were taken from
    std::vector<Step> route;                // the plug-in route plus the save books it touched
    std::vector<std::string> books_added;   // gated SavePoints the route does not name, touched once their gate opened
    std::vector<std::string> books_nearby;  // ungated SavePoints touched after the route step nearest to them
    std::vector<std::string> books_off_route;  // ungated SavePoints farther than 1500 uu from every route target
    std::vector<CheckpointResume> checkpoints;
    bool passed{};
    std::string error;
    ProgressSave exit_progress;             // the map's progress at the exit (carried + this map's stars)
};

struct SaveRunOptions {
    RunOptions run;                         // carried stars and game root of the reference
    std::filesystem::path save_dir;         // WriteProgress / ReadProgress directory (created)
    unsigned slot{};                        // 0..2
    bool add_gated_books{true};             // touch gated SavePoints the route skips
    bool add_nearby_books{true};            // and ungated ones next to a route target
    ProgressSave arrival;                   // travel inventory the map was entered with
};

SaveRunResult RunRouteWithCheckpoints(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const MapPlugin& plugin,
                                      const SaveRunOptions& options);

std::string FormatSaveReport(const SaveRunResult& result);

}  // namespace hpvr::quest::playthrough::saves
