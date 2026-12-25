// Map 18 Lev3_DungeonB playthrough proof. Portable part: the plug-in is
// registered, well formed and agrees with the map controller's descriptor.
// Owned part (argument or HPVR_TEST_HP1_DATA_ROOT): the authored route, driven
// with dungeonb::Director as the map controller, reaches CutScene1
// `ChangeLevel Lev3_PreTroll.unr`; the ingredient pickups, the Bloody Baron
// ghost doors and the signed house points come from the controller, and the
// same route without the controller cannot leave the map. The install is only
// read.
#include "hpvr/quest_dungeonb.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_dungeonb.h"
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
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Contains(const std::vector<std::string>& list, std::string_view text) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(text) != std::string::npos; });
}
Step S(StepKind kind, std::string target, std::string spell = {}) { return {kind, std::move(target), std::move(spell), 0, {}}; }

void TestPlugin() {
    const auto plugins = DefaultPlugins();
    const auto* p = plugins.Find(kLev3DungeonBMapId);
    Check(p && p->map_id == 18 && !p->route.empty() && p->tick, "map 18 ships an authored route with a controller");
    Check(p->route.back().kind == StepKind::touch && p->route.back().target == "cutscene1", "the route ends at Snape's scene");
    Check(std::ranges::none_of(p->route, [](const auto& s) { return s.kind == StepKind::learn; }), "no learn steps");
    Check(std::ranges::count_if(p->route, [](const auto& s) { return s.kind == StepKind::walk; }) == 3,
          "both ingredient pickups and the DestroyTrigger are controller walks");
    Check(p->gates.contains("cutscene1") && p->gates.at("cutscene1").front() == "mover:mover18",
          "the exit is behind the Dittany door");
    const auto* row = FindCampaignRow(18);
    Check(row && row->next_stem == dungeonb::kLev3DungeonBNextStem && row->package_path == dungeonb::kLev3DungeonBPackage,
          "campaign row 18 agrees with the map controller's descriptor");
    const auto spells = MapSpells(18);
    Check(spells.contains("spelllumas") && spells.contains("spellflip") && spells.contains("spellaloho"),
          "Lumos, Flipendo and Alohomora are known on arrival");
    Check(MakeDungeonBController() != nullptr, "controller factory");
}

// The Director on its own: Baron 1 re-opens the Hogbutter door (TriggerControl
// Mover0 via Trigger11) on every patrol loop and closes it when it leaves.
void TestBaronDoorLoop(const hpvr::wand::Hp1ActorVisualCensus& census, const Session& names) {
    const auto layout = dungeonb::BuildLayout(census);
    Check(layout.ok, "dungeonb layout: " + layout.error);
    Check(layout.exit.cutscene == names.Resolve("cutscene1") && layout.exit.next_stem == "lev3_pretroll" &&
          layout.exit.house_points == -3, "controller exit: CutScene1, Lev3_PreTroll, -3 house points");
    dungeonb::Director director;
    Check(director.Load(layout), "director loads");
    const auto baron = names.Resolve("bloodybaron1"), trigger = names.Resolve("trigger11"), door = names.Resolve("mover0");
    Check(baron && trigger && door, "Baron 1, Trigger11 and Mover0 are placed");
    const auto* info = layout.FindBaron(baron);
    Check(info && info->damage == 10.0F && info->radius > 48.6F && info->radius < 48.7F && info->air_speed == 90.0F &&
              info->wait_for_trigger && info->route.size() == 10 && info->route_closed,
          "Baron 1 uses the placed nGhostDamage 10, CollisionRadius 48.647 and its closed 10-point loop");
    Check(director.Apply({MapEventKind::actor_trigger, baron, "someghostdude", {}, true}), "SomeGhostDude reaches Baron 1");
    dungeonb::HarryState harry;
    harry.location = {-5480.F, -715.F, -700.F};  // PlayerStart, far from the patrol.
    unsigned enters = 0, closes = 0;
    for (int i = 0; i < 2400; ++i) {  // 120 s.
        director.Advance(0.05F, harry);
        auto requests = director.Drain();
        enters += static_cast<unsigned>(std::ranges::count(requests.touch_triggers, trigger));
        closes += static_cast<unsigned>(std::ranges::count(requests.close_movers, door));
        Check(requests.damage == 0, "no contact damage away from the patrol");
    }
    Check(enters >= 2 && closes >= 2 && closes <= enters, "Baron 1 opens and closes the Hogbutter door on each loop (" +
          std::to_string(enters) + " enters, " + std::to_string(closes) + " closes)");
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(dungeonb::kLev3DungeonBPackage));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_DungeonB census loads");

    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(18);
    const auto result = RunMap(18, census, plugins);
    std::cout << FormatReport({result});
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev3_pretroll" &&
          result.exit.source == "cutscene1 ChangeLevel", "route reaches CutScene1 ChangeLevel Lev3_PreTroll");
    Check(result.warnings.empty(), "no warnings (every step accepted, no stuck cutscene)");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every route step is accepted");
    for (const auto* required : {"spell spelltrigger10", "spell spelltrigger0", "spell spelltrigger19", "spell spelltrigger1",
                                 "walk flobberwormmucus1", "touch trigger17", "spell spelltrigger5", "walk dittany1",
                                 "touch cutscene1"})
        Check(Contains(result.required_steps, required), std::string("required step: ") + required);
    Check(result.required_steps.size() == 9, "nine graph-required steps");
    Check(result.cutscenes_run == 7 && result.cutscenes == 7, "all seven scenes play");
    Check(Contains(result.assumptions, "GiveHousePoints -3"), "Snape takes three points through the controller");

    // Same route without the controller: the pickups mean nothing, the exit is never reached.
    auto bare = *plugin;
    bare.tick = {};
    RunOptions quick;
    quick.necessity = false;
    const auto without = RunRoute(18, census, bare, quick);
    Check(!without.passed && !without.exit.reached, "without dungeonb::Director the map cannot be left");

    // Step by step on a controlled session.
    Session s;
    Check(s.Load(18, census), "session loads");
    s.SetGates(plugin->gates);
    std::string error;
    Check(s.SetTickController(MakeDungeonBController(), census, &error), "controller installs: " + error);
    s.StartLevel();
    Check(s.Seen("scene:cutscene6"), "the opening scene plays on load");
    std::string problem;
    for (const auto& step : plugin->route) {
        if (step.target == "flobberwormmucus1") {
            Check(!s.Apply(S(StepKind::touch, "trigger7"), nullptr, &problem) && problem.find("mover:mover17") != std::string::npos,
                  "the lower dungeon is shut until the mucus is taken");
        }
        if (step.target == "spelltrigger5")
            Check(s.Seen("baron:trigger11") && s.Seen("mover:mover0") && s.Seen("closed:mover0"),
                  "Baron 1 opened the Hogbutter door through Trigger11 and closed it behind him");
        if (step.target == "cutscene1") {
            Check(s.Seen("pickup:dittany1") && s.Seen("mover:mover18"), "the Dittany pickup opened its door");
            Check(s.Seen("destroyed:bloodybaron1") && s.Seen("destroyed:specialevent7"), "KillBaronOne removed Baron 1");
            Check(s.Seen("mover:mover10"), "Baron 0 opened the Alamo door through Trigger5");
        }
        Check(s.Apply(step, nullptr, &problem), "step " + step.target + ": " + problem);
        if (step.target == "flobberwormmucus1")
            Check(s.Seen("pickup:flobberwormmucus1") && s.Seen("destroyed:flobberwormmucus1") && s.Seen("mover:mover17"),
                  "the mucus pickup is destroyed and GotFlobberwormMucus opens Mover17");
    }
    Check(s.exit().reached && s.exit().stem == "lev3_pretroll" && s.Seen("points:-3"), "exit with -3 house points");
    TestBaronDoorLoop(census, s);
    std::cout << "OWNED_PLAYTHROUGH map=18 exit=" << s.exit().stem << " status=PASS\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPlugin();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP18_TESTS=PASS checks=" << checks << (root.empty() ? " (portable only)" : "") << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP18_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
