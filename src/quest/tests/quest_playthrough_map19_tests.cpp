// Map 19 Lev3_PreTroll playthrough: the authored route reaches Lev3_Troll, and
// the VR controller's soft gate (troll::PreTrollGate) admits every Ron step the
// simulator plays, including a retail walk that skips Ron's steps.
// Portable checks need no data; with an install argument (or
// HPVR_TEST_HP1_DATA_ROOT) the owned map is driven. The install is only read.
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_map19.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_troll_chapter.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace {
using namespace hpvr::quest::playthrough;
namespace troll = hpvr::quest::troll;

int failures = 0, checks = 0;
void Check(bool ok, const std::string& what) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << '\n'; }
}
bool Contains(const std::vector<std::string>& v, const std::string& s) { return std::ranges::find(v, s) != v.end(); }

void Portable() {
    const auto plugins = DefaultPlugins();
    const auto* p = plugins.Find(19);
    Check(p && p->name == PreTrollPlugin().name, "DefaultPlugins registers the map 19 plug-in");
    Check(p && !p->route.empty() && p->route.back().kind == StepKind::touch && p->route.back().target == "cutscene5",
          "the map 19 route ends on the exit CutScene5");
    Check(p && p->gates.contains("cutscene2") && Contains(p->gates.at("cutscene2"), "scene:cutscene0") &&
              Contains(p->gates.at("cutscene5"), "scene:cutscene0"),
          "Ron's steps wait for the CutScene0 intro capture");
    const auto* row = FindCampaignRow(19);
    Check(row && row->next_stem == "lev3_troll" && hpvr::quest::IsPreTrollMap(troll::kPreTrollMapId) && troll::kPreTrollMapId == 19,
          "campaign row 19 and the troll chapter table agree on lev3_troll");
}

// Feeds the trace's cutscene touches to the controller gate in order.
bool GateAdmits(const SimResult& result, troll::PreTrollGate& gate, std::vector<std::string>* skipped) {
    for (const auto& entry : result.trace) {
        if (entry.step.kind != StepKind::touch || !entry.accepted) continue;
        if (!gate.CanStart(entry.step.target)) {
            std::cerr << "  gate refuses " << entry.step.target << '\n';
            return false;
        }
        for (auto& s : gate.Skipped(entry.step.target)) skipped->push_back(std::move(s));
        gate.Started(entry.step.target);
    }
    return true;
}

void Owned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(FindCampaignRow(19)->package_path));
    troll::PreTrollLayout layout;
    std::string error;
    Check(troll::LoadPreTrollLayout(census, layout, &error), "LoadPreTrollLayout: " + error);

    const auto plugin = PreTrollPlugin();
    const auto result = RunRoute(19, census, plugin);
    Check(result.loaded && result.passed, "map 19 route reaches the retail exit");
    Check(result.exit.stem == "lev3_troll" && result.exit.source == "cutscene5 ChangeLevel",
          "the exit is CutScene5 changelevel Lev3_Troll.unr");
    Check(result.exit.stem == layout.exit_stem && result.exit.source.starts_with(layout.exit_scene),
          "the sim exit matches the controller's PreTrollLayout exit");
    Check(result.trace.size() == plugin.route.size() &&
              std::ranges::all_of(result.trace, [](const TraceEntry& t) { return t.accepted; }),
          "every route step is accepted");
    Check(result.cutscenes_run == 4, "all four cutscenes play (intro, Ron steps 2/4, exit)");
    Check(result.required_steps.size() == 1 && result.required_steps[0].ends_with("touch cutscene5"),
          "only the exit touch is graph-required (the rest is spatial, optional or presentation)");
    for (const auto& w : result.warnings) Check(w.find("rejected") == std::string::npos, "no rejected step: " + w);

    troll::PreTrollGate gate(layout.ron_steps);
    std::vector<std::string> skipped;
    Check(GateAdmits(result, gate, &skipped) && skipped.empty() && gate.completed() == layout.ron_steps.size(),
          "the controller gate admits the authored order with nothing skipped");

    // Retail has no ordering gate: walking around CutScene2 still exits.
    auto skip = plugin;
    skip.route = PreTrollSkipRoute();
    RunOptions quick;
    quick.necessity = false;
    const auto walked = RunRoute(19, census, skip, quick);
    Check(walked.passed && walked.exit.stem == "lev3_troll", "retail: the exit plays with Ron's step 2 walked around");
    troll::PreTrollGate skip_gate(layout.ron_steps);
    skipped.clear();
    Check(GateAdmits(walked, skip_gate, &skipped), "the controller gate does not soft-lock the skip walk");
    Check(skipped.size() == 1 && skipped[0] == "cutscene2", "the gate names CutScene2 for Ron's fast-forward");

    // Nothing is reachable before the intro releases Harry.
    Session early;
    Check(early.Load(19, census, &error), "session loads");
    early.SetGates(plugin.gates);
    Check(early.GateMissing("cutscene5") == "scene:cutscene0", "CutScene5 waits for the intro");
    early.StartLevel();
    Check(early.Seen("scene:cutscene0") && early.GateMissing("cutscene5").empty(), "the intro plays on load");

    // Trigger22 -> MainDoor1: the graph opens Mover18/19, retail ignores it
    // (BumpOpenTimed). The controller lists the tag for the runtime to drop.
    Check(early.Apply({StepKind::touch, "trigger22", {}, 0, {}}) && early.Seen("mover:mover18") &&
              Contains(layout.inert_door_tags, "maindoor1") && !early.exit().reached,
          "Trigger22 MainDoor1 is listed inert and is off the exit path");
    // Trigger11/12 wait for gen_fem_1 in the sealed holding room.
    Check(!early.HarryCanTouch(early.Resolve("trigger11")) && !early.HarryCanTouch(early.Resolve("trigger12")),
          "Trigger11/12 (gen_fem_1) are not Harry's to touch");
    std::cout << "OWNED_PLAYTHROUGH map=19 status=" << (result.passed && walked.passed ? "PASS" : "FAIL") << '\n';
}
}  // namespace

int main(int argc, char** argv) {
    Portable();
    std::filesystem::path root;
    if (argc > 1) root = argv[1];
    else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
    if (!root.empty()) Owned(root);
    std::cout << "PLAYTHROUGH_MAP19_TESTS=" << (failures ? "FAIL" : "PASS") << " checks=" << checks << '\n';
    return failures ? 1 : 0;
}
