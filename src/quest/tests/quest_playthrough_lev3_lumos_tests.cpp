// Map 15 Lev3_Lumos playthrough proof. Portable part: the plug-in is
// registered and well formed. Owned part (argument or HPVR_TEST_HP1_DATA_ROOT):
// the authored route, driven through lumos_challenge::Director, reaches StarsTrigger1 ->
// CutScene7 `Trigger TriggerReportCard` -> TriggerChangeLevel0 Lev3_PreDungeon;
// every StarsTrigger branch (ALLSTARS / SOMESTARS / MINSTARS) also exits; the
// Peeves arena seals until Flipendo defeats Peeves; and the Director consumes the actor_spell on
// tut3Peeves on retail data. The install is only read.
#include "hpvr/quest_lumos_challenge.h"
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
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Contains(const std::vector<std::string>& list, std::string_view text) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(text) != std::string::npos; });
}
Step S(StepKind kind, std::string target, std::string spell = {}) { return {kind, std::move(target), std::move(spell), 0, {}}; }

MapPlugin Plugin() {
    const auto plugins = DefaultPlugins();
    const auto* p = plugins.Find(kLev3LumosMapId);
    if (!p) throw std::runtime_error("map 15 plug-in missing");
    return *p;
}

void TestPlugin() {
    const auto p = Plugin();
    Check(p.map_id == 15 && !p.route.empty() && p.director, "map 15 ships an authored route and a controller");
    Check(p.route.back().kind == StepKind::touch && p.route.back().target == "starstrigger1", "the route ends at StarsTrigger1");
    Check(std::ranges::none_of(p.route, [](const auto& s) { return s.kind == StepKind::learn; }), "no learn steps");
    Check(std::ranges::count_if(p.route, [](const auto& s) { return s.kind == StepKind::collect_star; }) == 7, "all 7 stars");
    Check(std::ranges::count_if(p.route, [](const auto& s) { return s.target == "tut3peeves2" && s.spell == "spellflip"; }) == 4,
          "four Flipendo hits on Peeves");
    const auto spells = MapSpells(15);
    Check(spells.contains("spelllumas") && spells.contains("spellflip") && spells.contains("spellaloho") &&
          spells.contains("spelllev"), "Lumos, Flipendo, Alohomora and Wingardium are known on arrival");
    const auto* row = FindSimMap(15);
    Check(row && row->next_stem == lumos_challenge::kLev3LumosNextStem && row->package_path == lumos_challenge::kLev3LumosPackage,
          "campaign row 15 agrees with the map controller's constants");
}

MapPlugin WithoutSteps(MapPlugin p, const std::vector<std::string>& targets) {
    std::erase_if(p.route, [&](const Step& s) { return std::ranges::find(targets, s.target) != targets.end(); });
    return p;
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(lumos_challenge::kLev3LumosPackage));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_Lumos census loads");
    const auto plugin = Plugin();

    // Full route: 7 stars -> ALLSTARS (+20) -> report card -> Lev3_PreDungeon.
    const auto plugins = DefaultPlugins();
    const auto result = RunMap(15, census, plugins);
    std::cout << FormatReport({result});
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev3_predungeon" &&
          // MapEventGraph has the TriggerChangeLevel node, so the graph reaches the exit itself; the
          // director's travel request is the fallback.
          (result.exit.source == "triggerchangelevel0" || result.exit.source == "lumos_challenge::Director travel"),
          "route reaches TriggerChangeLevel0 Lev3_PreDungeon");
    Check(result.warnings.empty(), "no warnings (every step accepted, no stuck cutscene)");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every route step is accepted");
    Check(result.stars == 7, "seven stars collected");
    Check(Contains(result.assumptions, "awards 20 house points"), "ALLSTARS awards 20");
    Check(Contains(result.assumptions, "completes tut3peeves2") && Contains(result.assumptions, "(0 left), defeated"),
          "the director, not the generic spell path, defeats Peeves on the fourth hit");
    Check(Contains(result.required_steps, "touch trigger2") && Contains(result.required_steps, "touch starstrigger1") &&
          Contains(result.required_steps, "spell spelltrigger16 spelllumas"),
          "graph-required: the arena, G100's LoopMover2 and the exit");

    // Every StarsTrigger branch exits (each outro cutscene runs Trigger TriggerReportCard).
    RunOptions quick;
    quick.necessity = false;
    const auto some = RunRoute(15, census, WithoutSteps(plugin, {"star0", "star9"}), quick);
    Check(some.passed && some.stars == 5 && some.exit.stem == "lev3_predungeon" &&
          Contains(some.assumptions, "awards 10 house points"), "5 stars: SOMESTARS (CutScene0, +10) exits");
    const auto low = RunRoute(15, census, WithoutSteps(plugin, {"star0", "star9", "star8", "star4", "star6", "star7", "star10"}), quick);
    Check(low.passed && low.stars == 0 && low.exit.stem == "lev3_predungeon" && Contains(low.assumptions, "awards 5 house points"),
          "0 stars: MINSTARS (CutScene5, +5) exits");

    // Without the Peeves fight the arena stays sealed (Pdoor1 reopens only on Peevesdies).
    const auto sealed = RunRoute(15, census, WithoutSteps(plugin, {"tut3peeves2"}), quick);
    Check(!sealed.passed && !sealed.exit.reached, "no exit while Peeves is undefeated");

    // Step-by-step session with the controller on retail data.
    Session s;
    std::string error;
    Check(s.Load(15, census, &error), "session loads: " + error);
    Check(s.AttachDirector(plugin.director(), census, &error), "lumos_challenge::Director loads: " + error);
    s.SetGates(plugin.gates);
    s.StartLevel();
    std::size_t i = 0;
    for (; i < plugin.route.size() && plugin.route[i].target != "trigger2"; ++i) {
        std::string problem;
        Check(s.Apply(plugin.route[i], nullptr, &problem), "route step " + std::to_string(i + 1) + ": " + problem);
    }
    std::string problem;
    Check(!s.Apply(S(StepKind::spell, "tut3peeves2", "spelllumas"), nullptr, &problem) &&
          problem.find("accepts spellflip") != std::string::npos, "Peeves answers only to Flipendo");
    // Flipendo before PeevesEncounter: the director consumes it, nothing fires.
    (void)s.Apply(S(StepKind::spell, "tut3peeves2", "spellflip"));
    Check(!s.Seen("signal:tut3peeves2") && !s.Seen("mover:mover41"), "an early Flipendo neither defeats Peeves nor moves Pdoor1");
    Check(Contains(s.assumptions(), "before PeevesEncounter released him: ignored"), "the early hit is consumed and ignored");
    Check(s.Apply(plugin.route[i], nullptr, &problem), "Trigger2 starts the encounter: " + problem);
    Check(s.Seen("mover:mover41") && !s.Seen("mover:mover41@2"), "Pdoor1 seals the arena");
    std::string gate;
    Check(!s.Apply(S(StepKind::touch, "trigger4"), nullptr, &gate) && gate.find("mover41@2") != std::string::npos,
          "RegDoor2 is unreachable while the arena is sealed");
    for (unsigned hit = 0; hit < 3; ++hit) {
        Check(s.Apply(S(StepKind::spell, "tut3peeves2", "spellflip"), nullptr, &problem), "Flipendo hit: " + problem);
        Check(!s.Seen("signal:tut3peeves2") && !s.Seen("mover:mover41@2"), "one hit does not defeat Peeves");
    }
    Check(s.Apply(S(StepKind::spell, "tut3peeves2", "spellflip"), nullptr, &problem), "fourth hit: " + problem);
    Check(s.Seen("signal:tut3peeves2") && s.Seen("mover:mover41@2"), "Peevesdies reopens Pdoor1 (Dispatcher5)");
}

}  // namespace

int main(int argc, char** argv) {
    try {
        TestPlugin();
        std::filesystem::path root;
        if (argc > 1) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty() && std::filesystem::exists(root / std::string(lumos_challenge::kLev3LumosPackage))) TestOwned(root);
        else std::cout << "owned Lev3_Lumos playthrough skipped (no install)\n";
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
    std::cout << "hpvr_quest_playthrough_lev3_lumos_tests: " << checks << " checks passed\n";
    return 0;
}
