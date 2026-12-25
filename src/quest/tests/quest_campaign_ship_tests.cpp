// Campaign release switch (maps 6-29), both states. CMake builds this file twice:
// hpvr_quest_campaign_ship_configured_tests links the library as configured
// (HPVR_SHIP_CAMPAIGN, on by default) and hpvr_quest_campaign_ship_flipped_tests links
// hpvr_quest_lifecycle_flipped, the same sources with the switch flipped. Every check
// holds in both builds; the expected values follow kShipFullCampaign. Portable: no
// owned data is read.
#include "hpvr/quest_campaign_travel.h"
#include "hpvr/quest_level_select.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_world_fx.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace hpvr::quest;
namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
constexpr bool kOn = kShipFullCampaign;
struct DeveloperMaps {
    explicit DeveloperMaps(bool enabled) { SetDeveloperQuestMaps(enabled); }
    ~DeveloperMaps() { SetDeveloperQuestMaps(false); }
};
struct Pickup { int kind = 0; std::int32_t actor_reference = 0; };

void TableTests() {
    std::cout << "CAMPAIGN_SWITCH=" << (kOn ? "ON" : "OFF") << '\n';
    SetDeveloperQuestMaps(false);
    for (const auto& map : kQuestMaps) {
        const bool chapter_one = map.id <= kLastChapterOneMapId;
        Check(IsShippedQuestMap(map.id) == (chapter_one || kOn), "row " + std::to_string(map.id) + " shipped state follows the switch");
        Check(IsReachableQuestMap(map.id) == IsShippedQuestMap(map.id), "release flows reach exactly the shipped rows");
        // A shipped row stops being a developer preview, but keeps the preview loader rules.
        if (!chapter_one) {
            Check(HasDeveloperPreviewRules(map.id) && IsDeveloperPreviewMap(map.id) == !kOn, "rows 6-29 keep kMapDeveloperPreview");
            Check(UsesSharedLevelExit(map.id) && AutosavesOnArrival(map.id) && UsesRetailDispatcherDelays(map.id), "rows 6-29 keep their campaign flags");
        }
    }
    Check(kShippedQuestMapCount == (kOn ? 30U : 6U) && kPlayableQuestMapCount == kShippedQuestMapCount, "menus list maps 0-29, or 0-5 without the campaign");
    for (unsigned i = 0; i < kShippedQuestMapCount; ++i) Check(ShippedQuestMapAt(i) && ShippedQuestMapAt(i)->id == i, "shipped maps list in id order");
    Check(!ShippedQuestMapAt(kShippedQuestMapCount), "nothing lists after the last shipped map");
    {
        DeveloperMaps developer(true);
        for (unsigned id = 0; id <= 29; ++id) Check(IsReachableQuestMap(id), "developer switch reaches rows 0-29");
    }
    Check(!IsReachableQuestMap(6) == !kOn, "developer switch off again");
}

void ParticleTests() {
    // Placed ParticleFX draw on every map; the TriggerLight glow stand-ins stay on rows 6+.
    for (unsigned id = 0; id < kQuestMaps.size(); ++id)
        Check(world_fx::DrawEnabledForMap(id) && world_fx::LightGlowsForMap(id) == (id > kLastChapterOneMapId), "world fx draw gate of map " + std::to_string(id) + " ignores the shipped flag");
    Check(world_fx::DrawEnabledForMap(99), "ids past the table draw");
    // The other gates key on the chapter-1 rule as well.
    for (unsigned id = 0; id < kQuestMaps.size(); ++id) Check(UsesChapterOneRules(id) == (id <= 5), "chapter-1 rules stay on maps 0-5");
    Check(!UsesChapterOneRules(kLastChapterOneMapId + 1) && UsesChapterOneRules(kHogwartsGroundsMapId), "map 6 uses the new rules");
}

// One campaign save walked from map 5 to the ending with the developer maps off: every exit
// must lead to the next map, so no exit of a full release can end in the end notice.
void TravelTests() {
    SetDeveloperQuestMaps(false);
    ProgressSave p;
    p.map_id = kHogwartsGroundsMapId; p.phase = 2; p.page = 14; p.banked_beans = 163; p.completed_maps = 31;
    p.house_points = {10, 20, 30, 40};
    p.lesson_best[campaign::kFlipendoLesson] = 100;
    const std::vector<Pickup> pickups{{0, 3}, {0, 7}, {4, 9}};
    const auto* five = FindQuestMap(5);
    const auto* next = campaign::ReachableTravelTarget(*five, {});
    Check((next != nullptr) == kOn, "map 5's exit enters Lev2_Inc_A only with the campaign");
    Check(campaign::TravelTarget(*five, {})->id == 6, "map 5's retail exit is map 6 either way");
    if (!kOn) {
        // The shared exit marks map 5 completed and stays there.
        p.completed_maps |= 1U << 5;
        Check(p.completed_maps == 63U && p.map_id == 5, "a build without the campaign ends on map 5");
        DeveloperMaps developer(true);
        Check(campaign::ReachableTravelTarget(*five, {}) == FindQuestMap(6), "the developer switch still enters map 6");
        return;
    }
    for (unsigned id = 0; id < 29; ++id) {
        const auto* to = campaign::ReachableTravelTarget(*FindQuestMap(id), {});
        Check(to && to->id == id + 1, "map " + std::to_string(id) + " leads to the next map");
    }
    Check(!campaign::ReachableTravelTarget(*FindQuestMap(29), {}) && HasEndingScene(29), "map 29 is the ending");
    unsigned arrivals = 0;
    while (true) {
        const auto* from = FindQuestMap(p.map_id);
        Check(from != nullptr, "the chain stays in the table");
        const auto* to = campaign::ReachableTravelTarget(*from, {});
        if (!to) break;
        Check(to->id == from->id + 1 && QuestLevelStem(to->package_path) == from->next_stem, "each exit is the retail next map");
        p.collected_beans = {3, 7, 9};
        p.challenge_stars = from->id == 6 ? PlacedStarCount(6) : from->id == 7 ? PlacedStarCount(7) : 0;
        p = campaign::TravelProgress(p, *to, campaign::TravelBankedBeans(*from, p, pickups), .815F);
        ++arrivals;
        Check(p.map_id == to->id && p.challenge_stars == 0 && p.collected_beans.empty(), "arrival starts the map fresh");
        if (to->id <= 13) Check(p.carried_stars == (to->id == 7 ? 5U : 0U), "stars carry only from Inc_A into Inc_B (map " + std::to_string(to->id) + ")");
        Check(TotalStars(p) == p.carried_stars, "carried stars count toward the arrival total");
    }
    Check(arrivals == 24 && p.map_id == 29, "a map-5 save travels 6, 7, ... 29");
    Check(p.completed_maps == (1U << 29) - 1U, "maps 0-28 are completed on arrival at the ending");
}

std::string BankText(const std::filesystem::path& dir, unsigned slot) {
    ProgressSave latest;
    if (!ReadProgress(dir, slot, &latest)) return {};
    std::ifstream in(dir / ("slot" + std::to_string(slot + 1) + "." + std::to_string(latest.generation % 2) + ".hpvr"));
    return {std::istreambuf_iterator<char>(in), {}};
}

// Save v10/v11 for a player who reached map 5 in a shipped build.
void SaveTests() {
    SetDeveloperQuestMaps(false);
    const auto dir = std::filesystem::temp_directory_path() /
                     ("hpvr-campaign-test-" + std::string(kOn ? "on-" : "off-") + std::to_string(std::random_device{}()));
    std::filesystem::create_directories(dir);
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code ec; std::filesystem::remove_all(p, ec); } } cleanup{dir};
    // The shipped map-5 save: no travel inventory, so it is a version-10 bank.
    ProgressSave five;
    five.map_id = 5; five.phase = 2; five.page = 14; five.quest_stage = 3; five.banked_beans = 163; five.completed_maps = 31;
    Check(WriteProgress(dir, 0, &five) && BankText(dir, 0).starts_with("HPVR_PROGRESS 10 "), "the map-5 save is a version-10 bank");
    ProgressSave read;
    Check(ReadProgress(dir, 0, &read) && read.map_id == 5 && read.carried_stars == 0 && read.item_flags == 0, "the map-5 save loads in both states");
    // Leaving map 5.
    auto six = campaign::TravelProgress(read, *FindQuestMap(6), 2, .815F);
    Check(six.map_id == 6 && six.completed_maps == 63U && six.carried_stars == 0, "travel 5 -> 6 keeps the travel inventory");
    Check(WriteProgress(dir, 1, &six) == kOn, "a map-6 save is written only when the campaign ships");
    if (kOn) {
        Check(BankText(dir, 1).starts_with("HPVR_PROGRESS 10 "), "arriving on map 6 with no carried stars or items stays version 10");
        Check(ReadProgress(dir, 1, &read) && read.map_id == 6 && read.completed_maps == 63U, "the map-6 save reads back");
        auto leaving = read; leaving.challenge_stars = 5; leaving.item_flags = 0;
        auto seven = campaign::TravelProgress(leaving, *FindQuestMap(7), 0, .815F);
        Check(WriteProgress(dir, 1, &seven) && BankText(dir, 1).starts_with("HPVR_PROGRESS 11 "), "carried stars write version 11");
        Check(ReadProgress(dir, 1, &read) && read.map_id == 7 && read.carried_stars == 5 && TotalStars(read) == 5, "version 11 restores Inc_A's 5 stars on map 7");
        for (unsigned id = 13; id <= 29; ++id) {
            auto late = read; late.map_id = id; late.carried_stars = 0; late.completed_maps = (1U << id) - 1U;
            ProgressSave back;
            Check(WriteProgress(dir, 2, &late) && ReadProgress(dir, 2, &back) && back.map_id == id && back.completed_maps == late.completed_maps,
                  "map " + std::to_string(id) + " saves and loads in a release build");
        }
    } else {
        Check(ReadProgress(dir, 0, &read) && read.map_id == 5, "the rejected map-6 write leaves the map-5 save in place");
    }
    auto unknown = five; unknown.map_id = 30; unknown.quest_stage = 0;
    Check(!WriteProgress(dir, 2, &unknown), "a map past the table never saves");
    // A developer-build save on map 7 (debug.hpvr.developer_maps) loads only when map 7 ships.
    {
        const auto dev_dir = dir / "developer";
        std::filesystem::create_directories(dev_dir);
        ProgressSave dev = five; dev.map_id = 7; dev.quest_stage = 0; dev.carried_stars = 5; dev.completed_maps = 127;
        {
            DeveloperMaps developer(true);
            Check(WriteProgress(dev_dir, 0, &dev), "a developer build writes a map-7 save");
        }
        ProgressSave loaded;
        Check(ReadProgress(dev_dir, 0, &loaded) == kOn, "a developer map-7 save loads in a release build only with the campaign");
        if (kOn) Check(loaded.map_id == 7 && loaded.carried_stars == 5, "the developer map-7 save keeps its carried stars");
    }
}

void LevelSelectTests() {
    SetDeveloperQuestMaps(false);
    // A player whose save finished map 5 (an earlier build ended there and set bit 5).
    const auto u = levels::ComputeLevelUnlocks(1U << 5, 63U, false);
    Check(((u.unlocked >> 6) & 1U) == (kOn ? 1U : 0U), "completing map 5 unlocks map 6 once it ships");
    Check(levels::RowStatus(5, u) == levels::LevelRowStatus::completed, "map 5 shows DONE");
    Check(levels::RowStatus(6, u) == (kOn ? levels::LevelRowStatus::open : levels::LevelRowStatus::not_ported), "map 6 opens with the campaign");
    for (unsigned id = 7; id <= 29; ++id)
        Check(levels::RowStatus(id, u) == (kOn ? levels::LevelRowStatus::locked : levels::LevelRowStatus::not_ported),
              "later maps stay locked until reached (map " + std::to_string(id) + ")");
    Check(levels::NextReachableMap(5) == (kOn ? 6U : 0U) && levels::NextReachableMap(29) == 0U, "the next reachable map after 5 and after the ending");
    // A public 0.1.4 save that stopped at the end notice on map 4 opens map 5.
    Check(levels::RowStatus(5, levels::ComputeLevelUnlocks(1U << 4, 31U, false)) == levels::LevelRowStatus::open, "a finished map 4 opens map 5");
    if (kOn) for (unsigned id = 6; id <= 28; ++id) {
        const auto step = levels::ComputeLevelUnlocks(0, (1U << (id + 1)) - 1U, false);
        Check(levels::RowStatus(id + 1, step) == levels::LevelRowStatus::open, "completing map " + std::to_string(id) + " opens the next");
    }
    const auto pages = levels::LevelSelectPages();
    Check(pages.size() == (kOn ? 5U : 2U) && pages[0].chapter == 1 && pages[1].chapter == 2, "five chapters, or 1 and 2 without the campaign");
    std::vector<unsigned> expected, listed;
    for (unsigned id = 0; id <= (kOn ? 29U : 5U); ++id) expected.push_back(id);
    for (const auto& page : pages) listed.insert(listed.end(), page.maps.begin(), page.maps.end());
    Check(listed == expected, "level select lists every shipped map once, in order");
    for (const auto& page : pages) Check(page.maps.size() + 1 <= levels::kLevelSelectMaxRows, "every page fits the panel");
    // Starting Lev2_Inc_B from level select seeds Inc_A's stars and every earlier card.
    const auto start = levels::LevelSelectStart(7);
    Check(start && start->carried_stars == PlacedStarCount(6) && start->completed_maps == 127U, "level select seeds map 7 like a perfect Inc_A clear");
    const auto five = levels::LevelSelectStart(5);
    Check(five && five->carried_stars == 0 && (five->earned_cards & (cards::MapCardMask(5U) | cards::MapCardMask(6U))) == 0,
          "map 5's level-select seed holds no map-5 or map-6 card");
    Check(start->earned_cards == (five->earned_cards | cards::MapCardMask(5U) | cards::MapCardMask(6U)),
          "level select seeds map 7 with the cards of maps 5 and 6 too");
}

void ReportCardTests() {
    // Map 7 TriggerReportCard0: trigger-only (the Sprout outro fires it).
    for (unsigned id = 0; id < kQuestMaps.size(); ++id) Check(ReportCardIsTriggerOnly(id) == (id == 7), "only Lev2_Inc_B has a trigger-only report card");
    hpvr::wand::Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    hpvr::wand::Hp1ActorVisual report;
    report.actor_reference = 1; report.qualified_class_name = "HPMenu.TriggerReportCard"; report.object_name = "TriggerReportCard0"; report.tag = "TriggerReportCard";
    hpvr::wand::Hp1ClassDefaultProperty done;
    done.name = "TriggerToSendWhenDone"; done.kind = 6; done.text_value = "ChangeLevel"; done.text_value_serialized = true;
    report.serialized_properties = {done};
    hpvr::wand::Hp1ActorVisual change;
    change.actor_reference = 2; change.qualified_class_name = "HPBase.TriggerChangeLevel"; change.object_name = "TriggerChangeLevel1"; change.tag = "ChangeLevel";
    hpvr::wand::Hp1ClassDefaultProperty name;
    name.name = "NewMapName"; name.kind = 6; name.text_value = "Lev2_HogFront_2.unr"; name.text_value_serialized = true;
    change.serialized_properties = {name};
    census.actors = {report, change};
    const auto travels = [](const std::vector<MapEventEffect>& effects) {
        for (const auto& e : effects) if (e.kind == MapEventKind::level_travel && e.asset_path == "lev2_hogfront_2") return true;
        return false;
    };
    MapEventGraph retail;
    Check(retail.Load(census, true) && retail.Touch(1) && travels(retail.DrainEffects()), "retail graph: touching the report card travels");
    MapEventGraph row7;
    Check(row7.Load(census, true) && ApplyMapTouchPolicy(row7, ReportCardIsTriggerOnly(7)) == 1, "row 7 disables the report card touch");
    Check(row7.Touch(1) && row7.DrainEffects().empty(), "row 7: touching the report card does nothing");
    Check(row7.Dispatch("triggerreportcard") && travels(row7.DrainEffects()), "row 7: the outro's Trigger TriggerReportCard still travels");
    MapEventGraph row15;
    Check(row15.Load(census, true) && ApplyMapTouchPolicy(row15, ReportCardIsTriggerOnly(15)) == 0 && row15.Touch(1) && travels(row15.DrainEffects()),
          "other rows keep the retail report card");
}
}  // namespace

int main() {
    try {
        TableTests();
        ParticleTests();
        TravelTests();
        SaveTests();
        LevelSelectTests();
        ReportCardTests();
        std::cout << "CAMPAIGN_SHIP_TESTS=PASS switch=" << (kOn ? "ON" : "OFF") << " checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        SetDeveloperQuestMaps(false);
        std::cerr << "CAMPAIGN_SHIP_TESTS=FAIL switch=" << (kOn ? "ON" : "OFF") << ' ' << e.what() << '\n';
        return 1;
    }
}
