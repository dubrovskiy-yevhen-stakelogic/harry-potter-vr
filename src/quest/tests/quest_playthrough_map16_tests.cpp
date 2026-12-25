// Map 16 Lev3_PreDungeon playthrough proof. Portable part: the plug-in is
// registered and well formed. Owned part (argument or HPVR_TEST_HP1_DATA_ROOT):
// the authored route reaches CutScene4 `ChangeLevel Lev3_Dungeon`, and every
// chain the map controller (quest_predungeon.h LoadMetadata, quest_merchant.h,
// quest_gnome_ambush.h) relies on reacts in the shipped MapEventGraph the way
// the controller expects. The install is only read.
#include "hpvr/quest_gnome_ambush.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_predungeon.h"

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
    const auto* p = plugins.Find(kLev3PreDungeonMapId);
    Check(p && p->map_id == 16 && !p->route.empty(), "map 16 ships an authored route");
    Check(p->route.back().kind == StepKind::touch && p->route.back().target == "cutscene4", "the route ends at the exit scene");
    Check(std::ranges::none_of(p->route, [](const auto& s) { return s.kind == StepKind::learn; }), "no learn steps");
    Check(p->gates.contains("cutscene4") && p->gates.at("cutscene4").front() == "scene:cutscene6|scene:cutscene0",
          "the exit is gated on either staircase scene");
    const auto* row = FindCampaignRow(16);
    Check(row && row->next_stem == predungeon::kNextStem && row->package_path == predungeon::kPackagePath,
          "campaign row 16 agrees with the map controller's descriptor");
    const auto spells = MapSpells(16);
    Check(spells.contains("spellflip") && spells.contains("spellaloho"), "Flipendo and Alohomora are known on arrival");
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(predungeon::kPackagePath));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_PreDungeon census loads");
    std::string why;
    const auto meta = predungeon::LoadMetadata(census, &why);
    Check(meta.has_value(), "controller metadata loads: " + why);

    const auto plugins = DefaultPlugins();
    const auto result = RunMap(16, census, plugins);
    std::cout << FormatReport({result});
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev3_dungeon" &&
          result.exit.source == "cutscene4 ChangeLevel", "route reaches CutScene4 ChangeLevel Lev3_Dungeon");
    Check(result.warnings.empty(), "no warnings (every step accepted, no stuck cutscene)");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every route step is accepted");
    Check(result.required_steps.size() == 2 && Contains(result.required_steps, "touch trigger4") &&
          Contains(result.required_steps, "touch cutscene4"), "required: a staircase scene and the exit scene");
    Check(result.cutscenes_run == 5 && result.cutscenes == 6, "five of six scenes play (only one staircase scene)");

    // Controller cross-checks on a fresh session, step by step.
    Session s;
    Check(s.Load(16, census), "session loads");
    s.SetGates(plugins.Find(16)->gates);
    s.StartLevel();
    Check(s.Seen("scene:cutscene5") && s.Resolve("cutscene5") == meta->opening_scene,
          "the controller's opening scene is the bLevelLoadStarts walk-in the graph plays");
    Check(s.Seen("mover:mover61") && s.Seen("mover:mover61@2") &&
          std::ranges::find(meta->opening_triggers, "stageleft") != meta->opening_triggers.end(),
          "the walk-in opens and closes the stageleft doors");
    std::string problem;
    Check(!s.Apply(S(StepKind::touch, "cutscene4"), nullptr, &problem) && problem.find("gate") != std::string::npos,
          "the exit is not reachable from the upper floor");

    // Gregory (3 hits) and the Witch (4 hits) pay every RoundRobin stage once, then switch off.
    for (const auto& statue : meta->statues) {
        const auto name = s.NameOf(statue.spell_trigger);
        for (std::size_t i = 0; i < statue.Hits(); ++i)
            Check(s.Apply(S(StepKind::spell, name, "spellflip"), nullptr, &problem), name + " hit " + std::to_string(i + 1) + ": " + problem);
        Check(!s.Apply(S(StepKind::spell, name, "spellflip"), nullptr, &problem), name + " is off after its last stage");
    }
    Check(!s.Apply(S(StepKind::spell, "spelltrigger2", "spellflip"), nullptr, &problem) &&
          problem.find("accepts spellaloho") != std::string::npos, "the mirror needs Alohomora");

    // Merchant: the controller's sale tag is gated on the greeting (portrait open) and plays its reward scene.
    Check(!s.Apply(S(StepKind::dispatch, meta->sale.scene_tag), nullptr, &problem), "no sale before Fred's greeting");
    Check(s.Apply(S(StepKind::touch, "cutscene1")) && s.Seen("mover:mover5") && s.Seen("mover:mover7"),
          "the greeting opens Frame and PeepHole");
    Check(s.Apply(S(StepKind::dispatch, meta->sale.scene_tag)) && s.Seen("scene:" + s.NameOf(meta->sale_reward.scene)) &&
          s.Seen("actor:" + s.NameOf(meta->sale_reward.spawner)) && s.Seen("mover:mover5@2"),
          "saleScene plays CutScene3, which spawns the card spawner and closes the portrait");

    // Secret passage and padlocked gnome room.
    Check(meta->secret_mirror.spell_trigger == s.Resolve("spelltrigger2") && s.Apply(S(StepKind::spell, "spelltrigger2", "spellaloho")) &&
          s.Seen("mover:mover4"), "the mirror reveal is the controller's secret mirror");
    Check(meta->padlock_door.spell_trigger == s.Resolve("spelltrigger1") && s.Apply(S(StepKind::spell, "spelltrigger1", "spellaloho")),
          "the controller's padlock door spell trigger opens");
    for (const auto door : meta->padlock_door.movers) Check(s.Seen("mover:" + s.NameOf(door)), "padlock door mover opens");
    for (const auto lock : meta->padlock_door.padlocks) Check(s.Seen("actor:" + s.NameOf(lock)), "padlock is triggered");
    for (const auto& home : meta->gnomes) {
        const auto name = s.NameOf(home.gnome);
        Check(s.Seen("actor:" + name), name + " is woken by the gnome door's Event");
        auto state = gnome_ambush::Make({}, {1.F, 0.F, 0.F});
        Check(gnome_ambush::Wake(state) && gnome_ambush::Defeat(state) && !gnome_ambush::Undefeated(state),
              name + ": the controller wakes and defeats it on those events");
        Check(s.Apply(S(StepKind::signal, name)), name + " defeat is accepted");
    }

    // Staircases: whichever is touched first switches the other off (TurnOffCutscene).
    Check(meta->staircase.tag == "turnoffcutscene" && meta->staircase.members.size() == 2, "controller staircase group");
    Check(s.Apply(S(StepKind::touch, "trigger5")) && s.Seen("scene:cutscene0"), "right staircase plays Ron's scene");
    Check(!s.Apply(S(StepKind::touch, "trigger4"), nullptr, &problem) && !s.Seen("scene:cutscene6"),
          "the left staircase is switched off afterwards");
    // Crabbe and Goyle are parked off-map: nothing casts them, so stageright never opens.
    Check(std::ranges::find(meta->parked, s.Resolve("h2crabbe0")) != meta->parked.end(), "Crabbe is parked");
    Check(s.Apply(S(StepKind::place, "trigger3")) && s.Seen("mover:mover18"), "Ron walks through Trigger3 and opens MainDoor1");
    std::string effects;
    Check(s.Apply(S(StepKind::touch, "cutscene4"), &effects) && s.exit().reached && s.exit().stem == meta->exit.stem &&
          s.Resolve("cutscene4") == meta->exit.scene, "the right-staircase path also exits through the controller's exit scene");
    std::cout << "OWNED_PLAYTHROUGH map=16 exit=" << s.exit().stem << " status=PASS\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPlugin();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP16_TESTS=PASS checks=" << checks << (root.empty() ? " (portable only)" : "") << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP16_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
