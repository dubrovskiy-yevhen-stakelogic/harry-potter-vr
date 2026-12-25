// Map 7 (Lev2_Inc_B) playthrough plug-in checks.
// Portable: the plug-in's shape (route, gates, shipped runtime controller).
// With an install argument (or HPVR_TEST_HP1_DATA_ROOT) it drives the owned
// map from the gnome yard to TriggerChangeLevel1 -> Lev2_HogFront_2 and checks
// what the shipped controllers (tentacula::Field, spiky::Field, the event
// graph's Counter/RoundRobin/StarsTrigger) decide on the way:
//   hpvr_quest_playthrough_map7_tests "C:\Program Files\HP"
#include "hpvr/quest_inc_b.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest;
using namespace hpvr::quest::playthrough;

namespace {
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Contains(const std::vector<std::string>& list, std::string_view text) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(text) != std::string::npos; });
}
std::size_t IndexOf(const MapPlugin& plugin, std::string_view target, StepKind kind) {
    for (std::size_t i = 0; i < plugin.route.size(); ++i)
        if (plugin.route[i].target == target && plugin.route[i].kind == kind) return i;
    throw std::runtime_error("route step missing: " + std::string(target));
}
MapPlugin Without(MapPlugin plugin, std::string_view target, StepKind kind) {
    plugin.route.erase(plugin.route.begin() + static_cast<std::ptrdiff_t>(IndexOf(plugin, target, kind)));
    return plugin;
}
RunOptions Quick(std::uint32_t carried) {
    RunOptions options;
    options.necessity = false;
    options.carried_stars = carried;
    return options;
}
std::string Effects(const SimResult& result, std::string_view target) {
    for (const auto& t : result.trace) if (t.step.target == target) return t.effects;
    return {};
}

void TestShape() {
    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(kLev2IncBMapId);
    Check(plugin && plugin->map_id == inc_b::kMapId && !plugin->route.empty() && plugin->runtime_controller,
          "map 7 ships a route and its runtime controller");
    Check(campaign::Find(kLev2IncBMapId)->next_stem == inc_b::kNextStem && campaign::CarriesStarsIn(kLev2IncBMapId) &&
          campaign::UsesRetailDispatcherDelays(kLev2IncBMapId) && campaign::HasIncendioSpellProfile(kLev2IncBMapId),
          "simulator row 7 agrees with the map controller (next stem, star carry, retail delays, Incendio)");
    Check(plugin->route.back().target == "starstrigger0", "the route ends on Sprout's StarsTrigger");
    // Hazard rooms open only on the controller's proof, never on the graph alone.
    Check(Contains(plugin->gates.at("spelltrigger2"), "runtime:path:bigvt1") &&
          Contains(plugin->gates.at("spelltrigger9"), "runtime:path:giantvt2") &&
          Contains(plugin->gates.at("spelltrigger10"), "runtime:path:smallvt") &&
          Contains(plugin->gates.at("spelltrigger0"), "runtime:bush:spikybush4") &&
          Contains(plugin->gates.at("spelltrigger1"), "runtime:bush:spikybush1"),
          "VT rooms and bush lanes are gated on runtime-controller keys");
    // GreenhouseR9Door closes behind Harry (Trigger14 is inside the doorway), so it gates nothing.
    for (const auto& [target, keys] : plugin->gates)
        Check(!Contains(keys, "mover:mover36"), "the greenhouse doors (Mover36/37) are not a gate");
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(inc_b::kPackagePath));
    const auto audit = inc_b::AuditCensus(census);
    Check(audit.ok(), "owned Lev2_Inc_B passes the map controller's census audit");
    const auto plugins = DefaultPlugins();
    const auto& plugin = *plugins.Find(kLev2IncBMapId);
    const auto controller = plugin.runtime_controller();
    std::string load_error;
    Check(controller->Load(census, &load_error), "the shipped tentacula/spiky controllers load the owned census");
    Check(controller->Handles({StepKind::spell, "venomoustent1", "spellincendio", 0, {}}) &&
          controller->Handles({StepKind::spell, "spikybush3", "spellflip", 0, {}}) &&
          controller->Handles({StepKind::touch, "path:smallvt", {}, 0, {}}) &&
          !controller->Handles({StepKind::spell, "spelltrigger2", "spellflip", 0, {}}) &&
          !controller->Handles({StepKind::touch, "starstrigger0", {}, 0, {}}),
          "the controller claims creatures and hazard walks, the graph keeps switches and triggers");

    // Full route, Inc_A's five stars carried in: ALLSTARS (CutScene53) -> report card -> exit.
    RunOptions full;
    full.carried_stars = 5;
    const auto result = RunRoute(kLev2IncBMapId, census, plugin, full);
    std::cout << "OWNED_PLAYTHROUGH map=7 exit=" << result.exit.stem << " via=" << result.exit.source
              << " steps=" << result.trace.size() << " required=" << result.required_steps.size()
              << " stars=" << result.stars << "+" << result.carried_stars
              << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    for (const auto& line : result.runtime_log) std::cout << "  RUNTIME " << line << '\n';
    Check(result.loaded && result.mode == "route" && result.passed, "map 7 route reaches its exit");
    Check(result.exit.stem == inc_b::kNextStem && result.exit.source == "triggerchangelevel1",
          "the exit is TriggerChangeLevel1 -> Lev2_HogFront_2 (the controller's next stem)");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }) && result.warnings.empty(),
          "every authored step is accepted");
    Check(result.stars == audit.stars && result.stars == 3, "all three Inc_B stars are collected");
    Check(result.stars + result.carried_stars >= audit.all_stars && // MapEventGraph grades carried + collected stars itself
          // The step's effects show the ALLSTARS scene it plays.
          Effects(result, "starstrigger0").find("cutscene53") != std::string::npos,
          "3 + 5 carried stars reach winnerStarCount: Sprout plays the ALLSTARS scene");
    for (const auto* step : {"1. spell spelltrigger3", "2. spell spelltrigger4", "5. spell spelltrigger2", "9. spell spelltrigger0",
                             "11. spell spelltrigger1", "17. spell spelltrigger9", "19. spell spelltrigger10",
                             "spell spelltrigger5", "spell spelltrigger8", "touch starstrigger0",
                             "spell venomoustent1 spellincendio", "touch path:bigvt1", "spell spikybush4", "spell spikybush1",
                             "touch path:giantvt2", "touch path:smallvt"})
        Check(Contains(result.required_steps, step), "switches, paddles, StarsTrigger and the controller proofs are required");
    Check(Contains(result.optional_steps, "touch trigger14") && Contains(result.optional_steps, "touch trigger1"),
          "the close-behind door triggers are not required");
    Check(Contains(result.runtime_log, "Big VT room 1") && Contains(result.runtime_log, "spikybush4: spellincendio -> withered"),
          "the controller proof lines are reported");

    // No carry-over: StarsTrigger still grades (MINSTARS, CutScene9) and the exit stays reachable.
    const auto alone = RunRoute(kLev2IncBMapId, census, plugin, Quick(0));
    Check(alone.passed && alone.exit.stem == inc_b::kNextStem, "without Inc_A's stars the MINSTARS ending still exits");

    // Controller-driven blockers: each hazard must be beaten through its shipped controller.
    const auto no_sam = RunRoute(kLev2IncBMapId, census, Without(plugin, "venomoustent1", StepKind::spell), Quick(5));
    Check(!no_sam.passed && Contains(no_sam.warnings, "tentacula hits remain"),
          "Big VT room 1 without burning Sam: tentacula::Field bites Harry and the switch stays gated");
    const auto no_bush = RunRoute(kLev2IncBMapId, census, Without(plugin, "spikybush4", StepKind::spell), Quick(5));
    Check(!no_bush.passed && Contains(no_bush.warnings, "needs runtime:bush:spikybush4"),
          "the south middle switch stays behind its live SpikyBush");
    auto wrong = plugin;
    wrong.route[IndexOf(plugin, "venomoustent1", StepKind::spell)].spell = "spellflip";
    const auto flip = RunRoute(kLev2IncBMapId, census, wrong, Quick(5));
    Check(!flip.passed && Contains(flip.warnings, "reacts only to spellincendio"), "Flipendo does not burn a VT1");
    auto flip_bush = plugin;
    flip_bush.route[IndexOf(plugin, "spikybush4", StepKind::spell)].spell = "spellflip";
    Check(RunRoute(kLev2IncBMapId, census, flip_bush, Quick(5)).passed,
          "SpikyBush.TakeSpellEffect withers on any spell class (retail), Flipendo included");

    // Retail fountain quirk: Counter1 counts triggers, and only spellTrigger5 is once-only.
    auto repeat = plugin;
    const auto p6 = IndexOf(repeat, "spelltrigger6", StepKind::spell);
    repeat.route[p6 + 1].target = "spelltrigger6";
    repeat.route[p6 + 2].target = "spelltrigger6";
    const auto quirk = RunRoute(kLev2IncBMapId, census, repeat, Quick(5));
    Check(quirk.passed, "re-flipping paddle 2 three times completes FountainCounter (retail Counter counts triggers)");
    auto twice5 = plugin;
    twice5.route[IndexOf(twice5, "spelltrigger6", StepKind::spell)].target = "spelltrigger5";
    const auto once = RunRoute(kLev2IncBMapId, census, twice5, Quick(5));
    Check(!once.passed && Contains(once.warnings, "spelltrigger5"), "paddle 1 is once-only (bTriggerOnceOnly)");

    // Retail report-card quirk: TriggerReportCard0 keeps Trigger collision, so retail lets Harry walk
    // onto it and skip the grading. Row 7 is kMapReportCardTriggerOnly, so the skip route does not
    // reach the exit.
    auto skip = plugin;
    skip.route.erase(skip.route.end() - 2, skip.route.end());
    skip.route.push_back({StepKind::touch, "triggerreportcard0", {}, 0, "walk past Sprout onto the report card"});
    const auto skipped = RunRoute(kLev2IncBMapId, census, skip, Quick(5));
    Check(audit.report_card_touchable && ReportCardIsTriggerOnly(kLev2IncBMapId) && !skipped.passed &&
              skipped.exit.stem.empty(),
          "touching TriggerReportCard0 no longer skips Sprout's grading (map 7 trigger-only report card)");
    std::cout << "OWNED_PLAYTHROUGH_MAP7=PASS\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestShape();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP7_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP7_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
