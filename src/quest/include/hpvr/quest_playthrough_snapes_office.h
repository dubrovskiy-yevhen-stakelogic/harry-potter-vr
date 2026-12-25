#pragma once

// Playthrough plug-in for campaign map 29, Snapes_Office (the end).
//
// The map is cutscene-only: CutScene1 (level load) chains to CutScene2, whose
// lines and 13 Dispatchers fire the 40 bean SpawnThingies, and whose last line
// `Trigger GotoCreditsStoryBook` reaches TriggerGotoStoryBook0 (StoryBook 16).
// The plug-in enables the graph's story-book interludes (as the scene does on
// this row), so the relay is held and its ChangeLevel (startup.unr) is never
// sent, exactly as FEBook.DoStoryBookInterlude(16) drops it. Its MapRuntime
// runs the scene's own controllers: ending::BeanBarrage for every SpawnThingy
// trigger and flow::FrontendFlow for book 16 -> folio -> credits -> MAIN. The
// run's exit is the front end the credits return to.

#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_snapes_office.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace hpvr::quest::playthrough {

inline constexpr unsigned kSnapesOfficePluginMapId = 29;

struct SnapesOfficeStats {
    unsigned beans_spawned = 0, spawners_fired = 0, story_books = 0, complete_relays = 0;
    int book = -1;
    bool folio = false, credits = false, main_menu = false, secret_card = false;
    float credits_seconds = 0;
    std::vector<std::int32_t> silent_spawners;   // bean spawners nothing triggers
};

class SnapesOfficeRuntime final : public MapRuntime {
public:
    // `credits` (hpcredits.int) sets the roll length; empty uses the scene's 10 s "THE END" panel.
    bool Load(const wand::Hp1ActorVisualCensus& census, std::vector<flow::CreditLine> credits, std::string* error);
    std::vector<std::string> OnEffect(const MapEventEffect& effect) override;
    void Advance(float seconds, std::vector<std::string>& dispatch) override;
    bool Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary, std::string& problem) override;
    [[nodiscard]] std::unique_ptr<MapRuntime> Clone() const override { return std::make_unique<SnapesOfficeRuntime>(*this); }
    [[nodiscard]] std::optional<std::string> FrontEndExit() const override { return exit_; }
    [[nodiscard]] SnapesOfficeStats Stats() const;
    [[nodiscard]] const ending::EndingLevel& level() const { return level_; }

private:
    ending::EndingLevel level_;
    ending::BeanBarrage barrage_;
    flow::FrontendFlow flow_;
    std::vector<flow::CreditLine> credits_;
    std::string front_end_stem_;
    std::optional<std::string> exit_;
    unsigned story_books_ = 0, complete_relays_ = 0;
    int book_ = -1;
    bool folio_ = false, credits_shown_ = false, main_menu_ = false, secret_ = false;
    float credits_seconds_ = 0;
};

// `game_root` (optional) loads system/hpcredits.int for the credits pass.
MapPlugin SnapesOfficePlugin(const std::filesystem::path& game_root = {});

}  // namespace hpvr::quest::playthrough
