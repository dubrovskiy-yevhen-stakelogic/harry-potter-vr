#pragma once

// Playthrough plug-in for campaign map 28, Lev5_Final (potion puzzle, block
// corridor, Mirror of Erised, Voldemort). The route is in
// src/quest_playthrough_lev5_final.cpp. Its runtime steps are played by the
// finale controllers (hpvr::quest::finale::FinaleRuntime): an ideal player is simulated in Unreal
// units against the real potion, corridor and boss state machines, and every TriggerEvent the
// controllers send goes back into the event graph.

#include "hpvr/quest_final_runtime.h"
#include "hpvr/quest_playthrough_sim.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace hpvr::quest::playthrough {

inline constexpr unsigned kLev5FinalPluginMapId = 28;

// Player model. Values the game data does not give are stated as assumptions.
struct Lev5FinalTuning {
    float dt = 1.0F / 90.0F;          // Fixed simulation step.
    float harry_health = 50;          // baseHarry MaxLifePotions; Harry.TakeDamage numbers are raw. The frogs lie before the arena.
    float harry_speed = 250;          // Walk speed in Unreal units/s (assumed VR locomotion).
    float harry_radius = 17, harry_half_height = 42;
    float choice_delay = 1.0F;        // Potion: seconds the player looks before casting.
    float push_cooldown = 1.2F;       // Corridor: seconds between Harry's Flipendo pushes.
    float grid_move_seconds = .5F;    // GridMover glide time for one 96 u step.
    float mirror_cooldown = .8F;      // Arena: seconds between Flipendos at the mirror.
    float arena_radius = 140;         // Arena: Harry's distance from the mirror centre.
    float max_seconds = 900;          // Per runtime step.
    int wrong_bottle_round = 0;       // Negative tests: 2..6 picks a dummy in that round.
    bool never_turn_mirror = false;   // Negative tests: Harry never Flipendos the mirror.
    bool corridor_no_cover = false;   // Negative tests: Harry walks the open centre aisle.
    std::uint32_t seed = 0;           // 0: census fingerprint (as LoadFinaleScene).
};

// What the controllers did during a run (for tests and the report).
struct Lev5FinalStats {
    unsigned potion_choices = 0, potion_rounds = 0;
    bool potion_won = false, potion_lost = false;
    unsigned corridor_pushes = 0, corridor_flips_back = 0, corridor_casts = 0;
    float corridor_lane_x = 0;
    float corridor_damage = 0, corridor_seconds = 0;
    bool corridor_active_seen = false;
    unsigned mirror_turns = 0, boss_hits = 0;
    float boss_damage = 0, boss_seconds = 0;
    bool encounter_started = false, phase_two = false, boss_defeated = false;
    unsigned house_points = 0, mesh_swaps = 0, view_flashes = 0, destroy_tags = 0;
    int interlude_book = 0;
    std::size_t interlude_pages = 0;
    std::string interlude_event, controller_exit;  // controller_exit: FinaleExit::next_stem
    std::vector<std::string> triggers;             // Every controller TriggerEvent, in order (folded).
    std::vector<std::string> consumed_tags;        // Tags FinaleEvent consumed (folded).
};

// Corridor anchors the controllers do not own.
struct Lev5FinalAnchors {
    finale::Vec3 corridor_start{};    // MeetQuirrell CutScene (Harry walks in here).
    finale::Vec3 corridor_goal{};     // The touch CutScene that ends the corridor.
    float corridor_goal_radius = 0;
    std::vector<finale::BlockBox> block_boxes;  // Authored GridMover brush bounds (flip_blocks order).
};

class Lev5FinalRuntime final : public TagRuntime {
public:
    Lev5FinalRuntime(finale::FinaleLevel level, finale::StoryBooks books, Lev5FinalAnchors anchors,
                     Lev5FinalTuning tuning, std::uint32_t seed);
    [[nodiscard]] bool ready() const { return rt_.ready; }
    std::vector<std::string> OnTag(std::string_view tag) override;
    bool Run(std::string_view action, std::vector<std::string>& broadcasts, std::string& summary,
             std::string& problem) override;
    [[nodiscard]] const Lev5FinalStats& stats() const { return stats_; }
    [[nodiscard]] const finale::FinaleRuntime& controllers() const { return rt_; }
    // The scene keeps the potion win, the encounter start and the
    // boss defeat (activated_events) and replays them into fresh controllers.
    [[nodiscard]] std::optional<std::string> SaveState() const override;
    bool RestoreState(std::string_view state) override;

private:
    void Collect(finale::FinaleFrame& frame, std::vector<std::string>& broadcasts);
    void Step(const finale::FinaleInput& in, std::vector<std::string>& broadcasts, float& damage);
    bool RunPotion(std::vector<std::string>& out, std::string& summary, std::string& problem);
    bool RunCorridor(std::vector<std::string>& out, std::string& summary, std::string& problem);
    bool RunBoss(std::vector<std::string>& out, std::string& summary, std::string& problem);
    finale::FinaleRuntime rt_;
    Lev5FinalAnchors anchors_;
    Lev5FinalTuning tuning_;
    Lev5FinalStats stats_;
};

// Builds the runtime from the owned census: LoadFinaleLevel, the StoryBook
// table from System/HPMenu.u and the GridMover brushes from the map package
// (both need game_root; without it no StoryBook is known, so the interlude
// and its done-event are not played, and blocks use the 96 u default).
std::shared_ptr<Lev5FinalRuntime> MakeLev5FinalRuntime(const wand::Hp1ActorVisualCensus& census,
                                                       const std::filesystem::path& game_root,
                                                       const Lev5FinalTuning& tuning, std::string* error);
TagRuntimeFactory Lev5FinalRuntimeFactory(Lev5FinalTuning tuning = {});

MapPlugin Lev5FinalPlugin(Lev5FinalTuning tuning = {});

}  // namespace hpvr::quest::playthrough
