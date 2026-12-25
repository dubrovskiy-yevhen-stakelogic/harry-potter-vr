// Map 12 Lev2_fire1 playthrough proof. Portable part: the plug-in is
// registered and well formed. Owned part (argument or HPVR_TEST_HP1_DATA_ROOT):
// both retail branches (wizard card with 18+ seeds, NoWizardCard with only the
// drawbridge seeds) reach CutScene2 `changelevel Lev2_Quid1`, and the map
// controller (fire1::Level: seeds, FireSeedTriggers, boulders, crabs, mesh
// swaps) drives the graph the way retail does. The install is only read.
#include "hpvr/quest_fire1_level.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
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
bool Has(const MapPlugin& p, std::string_view target) {
    return std::ranges::any_of(p.route, [&](const Step& s) { return s.target == target; });
}

void TestPlugin() {
    const auto plugins = DefaultPlugins();
    const auto* p = plugins.Find(kLev2Fire1MapId);
    Check(p && p->map_id == 12 && !p->route.empty() && p->session_runtime, "map 12 ships an authored route with a map runtime");
    Check(p->route.back().kind == StepKind::touch && p->route.back().target == "trigger16", "the route ends at the hut door");
    Check(std::ranges::none_of(p->route, [](const auto& s) { return s.kind == StepKind::learn; }), "no learn steps");
    Check(p->gates.contains("trigger16") && p->gates.at("trigger16").front() == "scene:cutscene5",
          "the hut is reached again only through the cave-exit scene");
    const auto* row = FindSimMap(12);
    Check(row && row->next_stem == fire1::kNextStem && row->package_path == "Maps/Lev2_fire1.unr",
          "campaign row 12 agrees with the map controller's descriptor");
    const auto spells = MapSpells(12);
    Check(spells.contains("spellflip") && spells.contains("spellaloho") && spells.contains("spellincendio"),
          "Flipendo, Alohomora and Incendio are known on arrival");
    const auto no_card = Lev2Fire1Plugin(false);
    Check(no_card.route.back().target == "trigger16" && Has(no_card, "trigger9") && !Has(no_card, "trigger8") &&
          Has(no_card, "fireseedplant8") && !Has(no_card, "fireseedplant4") && !Has(no_card, "trigger12"),
          "the no-card route keeps only the drawbridge plant and ends through NoWizardCard");
}

Session Fresh(const hpvr::wand::Hp1ActorVisualCensus& census, const MapPlugin& p) {
    Session s;
    Check(s.Load(12, census), "session loads");
    std::string error;
    Check(s.SetSessionRuntime(p.session_runtime(), census, &error), "fire1 runtime loads: " + error);
    s.SetGates(p.gates);
    s.StartLevel();
    return s;
}
bool Run(Session& s, const std::vector<Step>& steps, std::string* problem) {
    for (const auto& step : steps)
        if (!s.Apply(step, nullptr, problem)) { *problem = step.target + ": " + *problem; return false; }
    return true;
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_fire1.unr");
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev2_fire1 census loads");
    const auto exits = fire1::FindLevelExits(census);
    Check(exits.size() == 1 && exits[0].stem == "lev2_quid1" && exits[0].tag == "norberthatchcutscene",
          "the controller finds the single retail exit (NorbertHatchCutscene -> Lev2_Quid1)");

    const auto plugins = DefaultPlugins();
    const auto card = RunMap(12, census, plugins);
    std::cout << FormatReport({card});
    Check(card.mode == "route" && card.passed && card.exit.stem == "lev2_quid1" && card.exit.source == "cutscene2 ChangeLevel",
          "card route reaches CutScene2 ChangeLevel Lev2_Quid1");
    Check(card.warnings.empty(), "no warnings (every step accepted, no stuck cutscene)");
    Check(std::ranges::all_of(card.trace, [](const auto& t) { return t.accepted; }), "every card-route step is accepted");

    RunOptions quick;
    quick.necessity = false;
    const auto no_card = RunRoute(12, census, Lev2Fire1Plugin(false), quick);
    Check(no_card.passed && no_card.exit.stem == "lev2_quid1" && no_card.warnings.empty(),
          "the level is finishable with only the three drawbridge seeds (NoWizardCard)");

    // Step-by-step cross-checks on fresh sessions.
    const auto& p = *plugins.Find(12);
    auto s = Fresh(census, p);
    Check(s.Seen("scene:cutscene0") && s.Seen("scene:cutscene1"), "level load plays CutScene0 then InsideHutCutscene");
    std::string problem;
    // The prefix up to the first plant.
    std::vector<Step> prefix;
    for (const auto& step : p.route) {
        if (step.target == "fireseedplant8") break;
        prefix.push_back(step);
    }
    Check(Run(s, prefix, &problem), "prefix to the first plant: " + problem);
    Check(s.Seen("runtimetouch:trigger0") == false, "boulder2/4 never roll into a rock-door plate");
    // Drawbridge: FireSeedTrigger1 needs three seeds; the area behind it is gated.
    Check(!s.Apply({StepKind::touch, "trigger3", {}, 0, {}}, nullptr, &problem) && problem.find("mover:mover17") != std::string::npos,
          "the area past the drawbridge is closed before the seeds");
    Check(!s.Apply({StepKind::touch, "fireseedtrigger1", {}, 0, {}}, nullptr, &problem), "FireSeedTrigger1 arms only once");
    Check(!s.Apply({StepKind::spell, "fireseedplant8", "spellaloho", 0, {}}, nullptr, &problem) &&
          problem.find("only to spellflip") != std::string::npos, "plants react only to Flipendo");
    Check(s.Apply({StepKind::spell, "fireseedplant8", "spellflip", 0, {}}, nullptr, &problem), "plant 8 throws: " + problem);
    Check(!s.Apply({StepKind::spell, "fireseedplant8", "spellflip", 0, {}}, nullptr, &problem) &&
          problem.find("wilted") != std::string::npos, "iNumberHitsToWilt=1: a plant throws once");
    Check(!s.Seen("tag:fireseedplant1"), "the drawbridge stays shut while the seeds lie on the floor");
    Check(s.Apply({StepKind::pickup, "fireseedplant8", {}, 0, {}}, nullptr, &problem), "pickup: " + problem);
    Check(s.Seen("tag:fireseedplant1") && s.Seen("mover:mover17"), "the third seed sends FireSeedPlant1 and opens Mover17");
    Check(!s.Seen("tag:turnonwizardcard"), "three seeds do not earn the card");

    // Full card route: boulders open both rock doors, the egg swaps through its stages, card scene plays.
    auto full = Fresh(census, p);
    Check(Run(full, p.route, &problem), "card route: " + problem);
    Check(full.Seen("runtimetouch:trigger0") && full.Seen("mover:mover3"), "boulder0 enters Trigger0: CrunchyRockDoor1 (Mover3)");
    Check(full.Seen("runtimetouch:trigger1") && full.Seen("mover:mover10"), "boulder1 enters Trigger1: CrunchyRockDoor2 (Mover10)");
    Check(full.Seen("tag:turnonwizardcard") && full.Seen("scene:cutscene8") && !full.Seen("scene:cutscene6"),
          "18 seeds since FireSeedTrigger0: GiveWizardCardCutscene, not NoWizardCard");
    Check(full.Seen("scene:cutscene7") && full.Seen("scene:cutscene2") && full.exit().stem == "lev2_quid1",
          "GoInsideCutscene -> NorbertHatchCutscene -> Lev2_Quid1");
    Check(full.Seen("mesh:cutnorberteggshake0:hpmodels.sknorberteggshakemesh") &&
          full.Seen("mesh:cutnorberteggshake0:hpmodels.sknorberteggshakecrackedmesh") &&
          full.Seen("mesh:cutnorberteggshake0:hpmodels.sknorbertegghatchedmesh"),
          "AddFireseeds / CrackTheEgg / HatchTheEgg swap the egg through its three meshes");

    auto bare = Fresh(census, Lev2Fire1Plugin(false));
    Check(Run(bare, Lev2Fire1Plugin(false).route, &problem), "no-card route: " + problem);
    Check(!bare.Seen("tag:turnonwizardcard") && bare.Seen("scene:cutscene6") && !bare.Seen("scene:cutscene8"),
          "without 18 seeds Trigger9 plays NoWizardCard");
    Check(!bare.Seen("actor:spawnthingy2"), "no Slytherin card spawn on the no-card branch");

    // Pain zones: every place the route stands Harry on (touch triggers,
    // savepoints, plants) is outside the controller's 200 dps zones, or the
    // critical path would kill him. BSP zone lookup as in --zones.
    const auto topology = hpvr::wand::load_hp1_bsp_topology(root / "Maps/Lev2_fire1.unr");
    Check(topology.status == hpvr::wand::Hp1ProfileStatus::ok, "owned BSP topology loads");
    fire1::Level level;
    Check(level.Load(census, topology.zone_actor_references), "controller loads with the BSP zone actors");
    Check(level.pain_zones.pain_count() > 0, "the controller knows the lava pain zones");
    const auto zone_at = [&](float x, float y, float z) -> std::optional<std::uint8_t> {
        std::int32_t index = 0;
        for (std::size_t step = 0; step < 4096; ++step) {
            if (index < 0 || static_cast<std::size_t>(index) >= topology.nodes.size()) return std::nullopt;
            const auto& node = topology.nodes[static_cast<std::size_t>(index)];
            const bool front = double(x) * node.plane[0] + double(y) * node.plane[1] + double(z) * node.plane[2] - node.plane[3] >= 0;
            index = front ? node.front_node_index : node.back_node_index;
            if (index == -1) return static_cast<std::uint8_t>(node.zone_indices[front ? 1U : 0U]);
        }
        return std::nullopt;
    };
    unsigned probed = 0;
    for (const auto& step : p.route) {
        if (step.kind != StepKind::touch && step.kind != StepKind::pickup) continue;
        if (step.target.starts_with("cutscene")) continue;  // scene actors sit in storage, not where Harry stands
        const auto ref = full.Resolve(step.target);
        const auto actor = std::ranges::find(census.actors, ref, &hpvr::wand::Hp1ActorVisual::actor_reference);
        Check(actor != census.actors.end(), step.target + " is in the census");
        const auto& l = actor->location_unreal;
        Check(!level.pain_zones.IsPain(zone_at(l.x, l.y, l.z)), step.target + " is not inside a pain zone");
        ++probed;
    }
    Check(probed > 30, "pain-zone probe covered the route");
    std::cout << "OWNED_PLAYTHROUGH map=12 exit=" << full.exit().stem << " status=PASS\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPlugin();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP12_TESTS=PASS checks=" << checks << (root.empty() ? " (portable only)" : "") << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP12_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
