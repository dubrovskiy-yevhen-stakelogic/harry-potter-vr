// Map 24 Lev5_fluffy playthrough proof.
//   hpvr_quest_playthrough_fluffy_tests [HP install]
// Portable checks always run; with an install (argument or
// HPVR_TEST_HP1_DATA_ROOT) the owned map is driven start to exit through the
// MapEventGraph and the real fluffy_level::Runtime for many load shuffles.
#include "hpvr/quest_fluffy_level.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_fluffy.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>

using namespace hpvr::quest;
using namespace hpvr::quest::playthrough;

namespace {
int failures = 0, checks = 0;
void Check(bool ok, const std::string& what) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL " << what << '\n'; }
}
bool Has(const std::vector<std::string>& list, const std::string& text) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(text) != std::string::npos; });
}

void TestPlugin() {
    const auto p = fluffy_run::Plugin();
    Check(p.map_id == kLev5FluffyMapId && p.map_id == 24, "plug-in is campaign id 24");
    Check(!p.route.empty() && p.route.back().kind == StepKind::dispatch && p.route.back().target == "fluffysleep",
          "route ends with the FluffySleep win the controller produces");
    Check(p.gates.contains("cutscene2") && p.gates.at("cutscene2") == std::vector<std::string>{"scene:cutscene1"},
          "Fluffy's door is reachable only after CutScene1 brings Harry into the hall");
    Check(p.gates.contains("fluffysleep") && p.gates.at("fluffysleep") == std::vector<std::string>{"actor:bossencountertrigger0"},
          "FluffySleep needs the boss encounter");
    const auto registry = DefaultPlugins();
    Check(registry.Find(24) && registry.Find(24)->name == p.name, "DefaultPlugins registers map 24");
    const auto* row = FindSimMap(24);
    Check(row && row->next_stem == "lev5_snare" && QuestLevelStem(row->package_path) == "lev5_fluffy", "sim campaign row 24");
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps" / "Lev5_fluffy.unr");
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev5_fluffy census");
    if (census.status != hpvr::wand::Hp1ProfileStatus::ok) return;

    // Without the fight the exit is unreachable: FluffySleep comes only from the controller.
    {
        Session session;
        Check(session.Load(24, census), "session loads map 24");
        session.SetGates(fluffy_run::Plugin().gates);
        session.StartLevel();
        Check(session.Seen("scene:cutscene4") && session.Seen("scene:cutscene7") && session.Seen("scene:cutscene5") &&
                  session.Seen("scene:cutscene1"),
              "level load plays CutScene4 -> Library2 -> CommonRoomCut -> ChadCutscene");
        Check(!session.Seen("scene:cutscene2") && !session.exit().reached, "nothing reaches Fluffy on load");
        Check(!session.Apply({StepKind::dispatch, "fluffysleep", {}, 0, {}}), "FluffySleep before the encounter is gated");
        Check(session.Apply({StepKind::touch, "cutscene2", {}, 0, {}}), "Fluffy door cutscene");
        Check(session.Seen("actor:bossencountertrigger0"), "CutScene2 Trigger BossEncounterTrigger reaches the event-less encounter");
        Check(!session.exit().reached, "the intro alone does not leave the map");
    }

    // Too little fight time: no win, no exit, CutScene3 is the named blocker.
    {
        fluffy_run::FightOptions quick;
        quick.max_seconds = 5;
        RunOptions options;
        options.necessity = false;
        const auto proof = fluffy_run::Run(census, quick, options);
        Check(!proof.fight.won && !proof.sim.passed && !proof.sim.exit.reached, "a 5 s fight cannot put three heads to sleep");
        Check(std::ranges::any_of(proof.sim.blockers, [](const auto& b) { return b.exit.find("cutscene3") != std::string::npos; }),
              "blocker names CutScene3 FluffySleep");
    }

    // Full proof over many load shuffles of the (Listen, Sleep) pairs.
    std::set<std::string> shuffles;
    float worst_damage = 0, worst_seconds = 0;
    for (std::uint32_t seed = 1; seed <= 48; ++seed) {
        fluffy_run::FightOptions fight;
        fight.seed = seed;
        RunOptions options;
        options.necessity = seed == 1;
        const auto proof = fluffy_run::Run(census, fight, options);
        const auto& r = proof.sim;
        const auto& f = proof.fight;
        const auto tag = "seed " + std::to_string(seed) + ": ";
        std::cout << "FLUFFY_PROOF seed=" << seed << " status=" << (r.passed ? "PASS" : "BLOCKED") << " exit=" << r.exit.stem
                  << " seconds=" << f.seconds << " damage=" << f.damage << (f.problem.empty() ? "" : " problem=" + f.problem) << '\n';
        Check(r.passed && r.exit.reached && r.exit.stem == "lev5_snare" && r.exit.source == "cutscene3 ChangeLevel",
              tag + "CutScene3 ChangeLevel Lev5_snare");
        Check(r.warnings.empty(), tag + "no rejected step or stuck cutscene");
        Check(f.encounter && f.flute_equipped && f.won && f.props_applied, tag + "encounter, flute, win, WalkthisWay");
        Check(f.blockers_removed == 5, tag + "the win destroys the 5 BlockPlayerFluffyTag fences");
        Check(f.dispatch == std::vector<std::string>{"fluffysleep"}, tag + "the controller fires FluffySleep exactly once");
        Check(f.order.size() == 3 && std::set<unsigned>(f.order.begin(), f.order.end()).size() == 3, tag + "each head falls asleep once");
        Check(f.misses == 0 && f.lulls >= 3, tag + "every flute start from a head spot lulls that head");
        Check(f.damage < 50, tag + "Harry survives the bites");
        const auto seen = [&](const char* key) { return std::ranges::find(proof.keys_seen, key) != proof.keys_seen.end(); };
        Check(seen("mover:mover7") && seen("mover:mover9") && seen("tag:fluffydefeated"),
              tag + "CutScene3 FluffyDefeated opens both trapdoor leaves");
        Check(seen("mover:mover3@2") && seen("mover:mover5@2"), tag + "CutScene2 opens and closes the FluffyDoors");
        Check(seen("tag:walkthisway") && seen("scene:cutscene3"), tag + "CutScene3 plays WalkthisWay");
        Check(r.cutscenes_run == 7, tag + "all 7 cutscenes play");
        shuffles.insert(std::to_string(f.listen[0]) + "/" + std::to_string(f.listen[1]) + "/" + std::to_string(f.listen[2]));
        worst_damage = std::max(worst_damage, f.damage);
        worst_seconds = std::max(worst_seconds, f.seconds);
        if (seed == 1) {
            Check(Has(r.required_steps, "touch cutscene2") && Has(r.required_steps, "dispatch fluffysleep"),
                  "graph requires the door cutscene and the FluffySleep win");
            Check(Has(r.optional_steps, "touch savepoint0") && Has(r.optional_steps, "touch trigger1"),
                  "savepoint and the music trigger are not graph-required");
        }
    }
    Check(shuffles.size() == 6, "the seeds cover all 6 (Listen, Sleep) assignments");
    std::cout << "FLUFFY_OWNED shuffles=" << shuffles.size() << " worst_seconds=" << worst_seconds << " worst_damage=" << worst_damage << '\n';
}
}  // namespace

int main(int argc, char** argv) {
    TestPlugin();
    std::filesystem::path root;
    if (argc > 1) root = argv[1];
    else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
    if (!root.empty() && std::filesystem::exists(root / "Maps" / "Lev5_fluffy.unr")) TestOwned(root);
    else std::cout << "SKIP owned Lev5_fluffy proof (no HP install)\n";
    std::cout << "PLAYTHROUGH_FLUFFY_TESTS=" << (failures ? "FAIL" : "PASS") << " checks=" << checks << '\n';
    return failures ? 1 : 0;
}
