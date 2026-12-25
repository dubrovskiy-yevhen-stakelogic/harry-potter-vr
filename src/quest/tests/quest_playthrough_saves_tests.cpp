// Checkpoint coverage of the campaign routes (quest_playthrough_saves.h).
// Portable checks on synthetic maps, then with an owned install:
//   hpvr_quest_playthrough_saves_tests "C:\Program Files\HP" [--map N | --chain]
// (or HPVR_TEST_HP1_DATA_ROOT). --map N saves at every checkpoint of map N's
// simulator route, restores each save and finishes the route to the exit.
// --chain plays maps 6-28 in order and carries the travel inventory (stars,
// cards, beans, house points, items) through WriteProgress/ReadProgress at
// every exit. No argument after the root runs both. The install is only read.
#include "hpvr/quest_campaign_travel.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_saves.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_wizard_cards.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

using namespace hpvr::quest;
using namespace hpvr::quest::playthrough;
using namespace hpvr::quest::playthrough::saves;
using hpvr::wand::Hp1ActorVisual;
using hpvr::wand::Hp1ActorVisualCensus;
using hpvr::wand::Hp1ClassDefaultProperty;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
struct DeveloperMaps {  // checkpoints of rows 6-28 are valid saves only with the developer switch
    DeveloperMaps() { SetDeveloperQuestMaps(true); }
    ~DeveloperMaps() { SetDeveloperQuestMaps(false); }
};
std::filesystem::path TempDir(const std::string& name) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir = std::filesystem::temp_directory_path() / ("hpvr-saves-" + name + "-" + std::to_string(stamp));
    std::filesystem::remove_all(dir);
    return dir;
}
Hp1ClassDefaultProperty Text(std::string name, std::string value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 6; p.text_value = std::move(value);
    p.text_value_serialized = true; p.array_index = index; return p;
}
Hp1ClassDefaultProperty Integer(std::string name, std::uint32_t bits) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 2;
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8U)));
    return p;
}
Hp1ClassDefaultProperty Flag(std::string name, bool value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 3; p.boolean_value = value;
    p.boolean_value_serialized = true; return p;
}
Hp1ClassDefaultProperty CastSlot(std::int64_t slot, std::int32_t actor) {
    Hp1ClassDefaultProperty p; p.name = "Cast"; p.kind = 5; p.array_index = slot == 0 ? -1 : slot;
    p.object_reference = actor; p.object_reference_serialized = true; p.text_value = "cast" + std::to_string(slot);
    p.text_value_serialized = true; return p;
}
Hp1ActorVisual Actor(std::int32_t ref, std::string cls, std::string tag, std::string event = {}) {
    Hp1ActorVisual a; a.actor_reference = ref; a.qualified_class_name = std::move(cls);
    a.object_name = "Object" + std::to_string(ref); a.tag = std::move(tag); a.event = std::move(event); return a;
}
Hp1ActorVisual Scene(std::int32_t ref, std::string tag, std::vector<std::string> track) {
    auto a = Actor(ref, "HPBase.CutScene", std::move(tag));
    a.serialized_properties.push_back(Flag("bTouchStarts", false));
    a.serialized_properties.push_back(CastSlot(0, 900));
    for (std::size_t i = 0; i < track.size(); ++i)
        a.serialized_properties.push_back(Text("Cast0Script", track[i], i == 0 ? -1 : static_cast<std::int64_t>(i)));
    return a;
}
Hp1ActorVisualCensus Census(std::vector<Hp1ActorVisual> actors) {
    Hp1ActorVisualCensus c; c.status = hpvr::wand::Hp1ProfileStatus::ok; c.actors = std::move(actors); return c;
}
Step Touch(std::string target) { return {StepKind::touch, std::move(target), {}, 0, "touch"}; }

// Door, two save books (one the route skips, behind the door), two stars and a
// StarsTrigger that needs the two stars carried in from the previous map.
Hp1ActorVisualCensus BookMap() {
    auto grade = Actor(50, "HPBase.StarsTrigger", "StarsTrigger");
    grade.serialized_properties = {Integer("avgStarCount", 3), Integer("winnerStarCount", 4), Text("loserTrigger", "Lose"),
                                   Text("avgTrigger", "Avg"), Text("winnerTrigger", "Win")};
    return Census({Actor(10, "Engine.Trigger", "Trigger", "OpenDoor"), Actor(11, "Engine.Mover", "OpenDoor"),
                   Actor(20, "HarryPotter.SavePoint", "SavePoint"), Actor(21, "HarryPotter.SavePoint", "SavePoint"),
                   Actor(51, "HProps.Star", "Star"), Actor(52, "HProps.Star", "Star"), grade,
                   Scene(53, "Win", {"Capture", "ChangeLevel Lev2_HogFront_2.unr"}), Scene(54, "Lose", {"Capture"})});
}

// A map runtime that needs two hits to win. `bank`: 0 no SaveState, 1 the hit
// count, 2 a bank that forgets the hits (the gap the coverage must catch).
class TwoHits final : public MapRuntime {
public:
    explicit TwoHits(int bank) : bank_(bank) {}
    bool Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary, std::string& problem) override {
        if (action != "hit") { problem = "unknown action"; return false; }
        if (++hits_ == 2) dispatch.emplace_back("Win");
        summary = "hit " + std::to_string(hits_);
        return true;
    }
    [[nodiscard]] std::unique_ptr<MapRuntime> Clone() const override { return std::make_unique<TwoHits>(*this); }
    [[nodiscard]] std::optional<std::string> SaveState() const override {
        if (bank_ == 0) return std::nullopt;
        return bank_ == 1 ? std::to_string(hits_) : std::string{};
    }
    bool RestoreState(std::string_view state) override {
        if (bank_ == 2) return state.empty();
        try { hits_ = static_cast<unsigned>(std::stoul(std::string(state))); } catch (...) { return false; }
        return true;
    }
private:
    int bank_{};
    unsigned hits_{};
};

void TestBookMap() {
    DeveloperMaps developer;
    MapPlugin plugin;
    plugin.map_id = 7;  // a row that carries stars in (Inc_A -> Inc_B)
    plugin.name = "book map";
    plugin.route = {Touch("object10"), Touch("object20"), {StepKind::collect_star, {}, {}, 0, "stars"}, Touch("object50")};
    plugin.gates["object21"] = {"mover:object11"};
    SaveRunOptions options;
    options.run.necessity = false;
    options.run.carried_stars = 2;
    options.save_dir = TempDir("book");
    options.arrival.earned_cards = cards::SlotMask(1);
    options.arrival.banked_beans = 33;
    const auto result = RunRouteWithCheckpoints(7, BookMap(), plugin, options);
    std::cout << FormatSaveReport(result);
    Check(result.reference.passed && result.reference.exit.stem == "lev2_hogfront_2" && result.reference.stars == 2,
          "the reference grades two map stars plus two carried ones as a win");
    Check(result.books_added == std::vector<std::string>{"object21"} && result.route.size() == 5 && result.route[1].target == "object21",
          "the gated save book the route skips is touched once its door opens");
    Check(result.checkpoints.size() == 3 && result.checkpoints[0].source == "arrival" && result.checkpoints[1].source == "object21" &&
          result.checkpoints[2].source == "object20" && result.checkpoints[2].after_step == 3,
          "checkpoints: the arrival and each SavePoint");
    Check(result.passed && std::ranges::all_of(result.checkpoints, [](const auto& c) {
              return c.written && c.read_back && c.restored && c.finished && c.mismatches.empty() && c.graph_bytes > 0;
          }), "every checkpoint is written, read back, restored and finishes the route");
    ProgressSave read;
    Check(ReadProgress(options.save_dir, 0, &read) && read.map_id == 7 && read.carried_stars == 2 && read.earned_cards == cards::SlotMask(1) &&
          read.banked_beans == 33 && read.graph_state.starts_with("ME2 ") && read.world_state == "SIM_WORLD 1",
          "the save keeps the carried stars and inventory next to the graph bank");
    // A book touched after the stars are graded would never be a checkpoint:
    // the exit is reached first.
    auto late = plugin;
    late.gates.clear();
    late.route.push_back(Touch("object21"));
    const auto exit_first = RunRouteWithCheckpoints(7, BookMap(), late, options);
    Check(exit_first.passed && exit_first.checkpoints.size() == 2, "no checkpoint after the exit");
    std::filesystem::remove_all(options.save_dir);
}

void TestRuntimeBanks() {
    DeveloperMaps developer;
    const auto census = Census({Actor(20, "HarryPotter.SavePoint", "SavePoint"), Scene(53, "Win", {"Capture", "ChangeLevel Lev2_HogFront_2.unr"})});
    const auto plugin_with = [](int bank) {
        MapPlugin plugin;
        plugin.map_id = 7;
        plugin.name = "two hits";
        plugin.route = {{StepKind::drive, "hit", {}, 0, "first"}, Touch("object20"), {StepKind::drive, "hit", {}, 0, "second"}};
        plugin.runtime = [bank](const Hp1ActorVisualCensus&, std::string*) { return std::make_unique<TwoHits>(bank); };
        return plugin;
    };
    SaveRunOptions options;
    options.run.necessity = false;
    options.save_dir = TempDir("runtime");
    const auto banked = RunRouteWithCheckpoints(7, census, plugin_with(1), options);
    Check(banked.passed && banked.checkpoints.size() == 2 && banked.checkpoints[1].world_bytes > std::string("SIM_WORLD 1 R").size(),
          "a map runtime with a bank resumes after its first hit");
    const auto none = RunRouteWithCheckpoints(7, census, plugin_with(0), options);
    Check(!none.passed && none.checkpoints.size() == 2 && !none.checkpoints[0].banked &&
          none.checkpoints[0].problem.find("no checkpoint bank") != std::string::npos,
          "a hook without SaveState fails the coverage");
    const auto forgetful = RunRouteWithCheckpoints(7, census, plugin_with(2), options);
    Check(!forgetful.passed && forgetful.checkpoints[0].finished && !forgetful.checkpoints[1].finished,
          "a bank that drops controller state is caught when the resumed route cannot win");
    std::filesystem::remove_all(options.save_dir);
}

void TestPolicies() {
    for (unsigned id = 6; id <= 28; ++id) {
        const bool start = PolicyFor(id) == CheckpointPolicy::map_start;
        Check(start == (id == 9 || id == 13 || id == 21 || id == 26), "map-start snapshots: RemChase, both Quidditch, FlyKeys");
    }
}

// Carried stars of the maps before `id` (the campaign's numStars chain).
std::uint32_t CarriedInto(unsigned id, const std::filesystem::path& root, const PluginRegistry& plugins) {
    if (!CarriesStarsIn(id) || id == 0) return 0;
    const auto* row = FindQuestMap(id - 1);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
    RunOptions options;
    options.necessity = false;
    options.game_root = root;
    options.carried_stars = CarriedInto(id - 1, root, plugins);
    const auto result = RunMap(id - 1, census, plugins, options);
    Check(result.passed, "the previous map reaches its exit");
    return options.carried_stars + result.stars;
}

SaveRunResult RunOwnedMap(unsigned id, const std::filesystem::path& root, const PluginRegistry& plugins, const ProgressSave& arrival,
                          std::uint32_t carried) {
    const auto* row = FindQuestMap(id);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned map census loads");
    const auto* plugin = plugins.Find(id);
    Check(plugin && !plugin->route.empty(), "map " + std::to_string(id) + " has an authored route");
    SaveRunOptions options;
    options.run.necessity = false;
    options.run.game_root = root;
    options.run.carried_stars = carried;
    options.save_dir = TempDir("map" + std::to_string(id));
    options.arrival = arrival;
    auto result = RunRouteWithCheckpoints(id, census, *plugin, options);
    std::filesystem::remove_all(options.save_dir);
    std::cout << FormatSaveReport(result);
    return result;
}

void TestOwnedMap(unsigned id, const std::filesystem::path& root) {
    DeveloperMaps developer;
    const auto plugins = DefaultPlugins();
    ProgressSave arrival;
    arrival.map_id = id;
    const auto result = RunOwnedMap(id, root, plugins, arrival, CarriedInto(id, root, plugins));
    Check(result.reference.passed && result.reference.exit.stem == FindQuestMap(id)->next_stem, "the route with its save books reaches the exit");
    Check(!result.checkpoints.empty() && result.checkpoints.front().source == "arrival", "the arrival is a checkpoint");
    for (const auto& c : result.checkpoints)
        Check(c.written && c.read_back && c.restored && c.finished && c.mismatches.empty(),
              "map " + std::to_string(id) + " checkpoint " + c.source + " resumes to the exit: " + c.problem);
    Check(result.passed, "map " + std::to_string(id) + " resumes from every checkpoint");
    std::cout << "OWNED_SAVE_COVERAGE=PASS map=" << id << " checkpoints=" << result.checkpoints.size() << '\n';
}

// Maps 6-28 in order. The arrival inventory of map 6 is a chapter-1 player's
// (cards, beans, house points); each exit goes through TravelProgress and the
// save file, and the next map starts from what ReadProgress returns.
void TestOwnedChain(const std::filesystem::path& root) {
    DeveloperMaps developer;
    const auto plugins = DefaultPlugins();
    ProgressSave progress;
    progress.map_id = 6;
    progress.phase = 2;
    progress.page = 14;
    progress.earned_cards = cards::SlotMask(1) | cards::SlotMask(101);
    progress.banked_beans = 120;
    progress.house_points = {10, 20, 30, 140};
    progress.completed_maps = 0x3fU;
    const auto dir = TempDir("chain");
    std::uint32_t carried = 0, checkpoints = 0;
    for (unsigned id = 6; id <= 28; ++id) {
        const auto result = RunOwnedMap(id, root, plugins, progress, CarriesStarsIn(id) ? progress.carried_stars : 0U);
        Check(result.passed, "chain map " + std::to_string(id) + " resumes from every checkpoint");
        checkpoints += static_cast<std::uint32_t>(result.checkpoints.size());
        carried = (CarriesStarsIn(id) ? carried : 0) + result.reference.stars;
        // The scene's exit: TravelProgress with the map's stars, then the save file.
        auto current = result.exit_progress;
        const auto* next = FindQuestMapByStem(result.reference.exit.stem);
        Check(next && next->id == id + 1, "the exit names the next campaign row");
        if (!hpvr::quest::campaign::ReachableTravelTarget(*FindQuestMap(id), result.reference.exit.stem)) {
            // Snapes_Office (row 29) is no preview row: the scene shows the release end.
            Check(id == 28 && next->id == kSnapesOfficeMapId, "only the finale exit ends the reachable campaign");
            progress = hpvr::quest::campaign::TravelProgress(current, *next, 0, 1.6F);
            break;
        }
        auto travel = hpvr::quest::campaign::TravelProgress(current, *next, 0, 1.6F);
        if (id == 17) travel.item_flags |= hpvr::quest::campaign::kHasDittany | hpvr::quest::campaign::kHasMucus;  // dungeon errand items carried on
        Check(WriteProgress(dir, 1, &travel), "travel progress into map " + std::to_string(next->id) + " is a valid save");
        ProgressSave read;
        Check(ReadProgress(dir, 1, &read) && read.map_id == next->id && read.carried_stars == (CarriesStarsIn(next->id) ? carried : 0U),
              "carried stars cross the save file into map " + std::to_string(next->id));
        Check(read.earned_cards == progress.earned_cards && read.banked_beans == progress.banked_beans &&
              read.completed_maps == (progress.completed_maps | (1U << id)) && read.house_points[3] >= progress.house_points[3] &&
              read.graph_state.empty() && read.world_state.empty() && read.challenge_stars == 0,
              "cards, beans, points and completed maps travel; map-local banks do not");
        Check(id < 17 || (read.item_flags & (hpvr::quest::campaign::kHasDittany | hpvr::quest::campaign::kHasMucus)) == (hpvr::quest::campaign::kHasDittany | hpvr::quest::campaign::kHasMucus),
              "travel items survive every later exit");
        progress = read;
    }
    std::filesystem::remove_all(dir);
    Check(progress.map_id == kSnapesOfficeMapId, "the chain ends in Snapes_Office");
    std::cout << "OWNED_SAVE_CHAIN=PASS maps=6-28 checkpoints=" << checkpoints << '\n';
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPolicies();
        TestBookMap();
        TestRuntimeBanks();
        std::filesystem::path root;
        int at = 1;
        if (argc >= 2 && std::string(argv[1]).rfind("--", 0) != 0) { root = argv[1]; at = 2; }
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        std::optional<unsigned> map;
        bool chain = false, portable = false;
        for (int i = at; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--map" && i + 1 < argc) map = static_cast<unsigned>(std::stoul(argv[++i]));
            else if (arg == "--chain") chain = true;
            else if (arg == "--portable") portable = true;
            else throw std::runtime_error("usage: hpvr_quest_playthrough_saves_tests [root] [--map N | --chain | --portable]");
        }
        if (!root.empty() && !portable) {
            if (map) TestOwnedMap(*map, root);
            if (chain || !map) TestOwnedChain(root);
        }
        std::cout << "PLAYTHROUGH_SAVES_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_SAVES_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
