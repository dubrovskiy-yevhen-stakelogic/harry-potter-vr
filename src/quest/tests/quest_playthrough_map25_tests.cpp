// Map 25 Lev5_Snare playthrough proof. Portable part: the plug-in is
// registered and well formed, and the MapRuntime hooks behave on a census-free
// session. Owned part (argument or HPVR_TEST_HP1_DATA_ROOT): the route reaches
// CutScene2 `ChangeLevel Lev5_FlyKeys` through the real room director
// (snare::SnareRoom), and the retail win condition holds: 5 Incendio hits on each kid, both kids,
// nothing else. The install is only read.
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_snare_room.h"

#include <algorithm>
#include <cmath>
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
Step S(StepKind kind, std::string target, std::string spell = {}, float seconds = 0) {
    return {kind, std::move(target), std::move(spell), seconds, {}};
}

void TestPlugin() {
    const auto plugins = DefaultPlugins();
    const auto* p = plugins.Find(25);
    Check(p && p->map_id == snare::kSnareMapId && p->runtime, "map 25 ships a plug-in with the SnareRoom runtime");
    Check(p->route.size() == 1 && p->route.front().kind == StepKind::drive && p->route.front().target == "fight",
          "the route is the pen fight");
    Check(p->gates.contains("fight") && p->gates.contains("cutscene2"), "fight and CutScene2 are gated");
    const auto* row = FindCampaignRow(25);
    Check(row && row->next_stem == snare::kSnareExitStem && QuestLevelStem(row->package_path) == snare::kSnareMapStem,
          "campaign row 25 agrees with the room's stems");
    Check(MapSpells(25).contains("spellincendio"), "Incendio is known on arrival (taught on Lev2_Inc_A)");
}

void TestOwned(const std::filesystem::path& root) {
    const auto* row = FindCampaignRow(25);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev5_Snare census loads");
    snare::SnareRoomCensus sc;
    std::string why;
    Check(snare::LoadSnareRoomCensus(census, sc, &why), "controller census loads: " + why);
    Check(sc.kids.size() == 2 && sc.snares.size() == 5 && sc.exit_stem == "lev5_flykeys", "2 kids, 5 snares, exit lev5_flykeys");

    const auto plugins = DefaultPlugins();
    const auto* plugin = plugins.Find(25);
    const auto result = RunMap(25, census, plugins);
    std::cout << FormatReport({result});
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev5_flykeys" &&
          result.exit.source == "cutscene2 ChangeLevel", "route reaches CutScene2 ChangeLevel Lev5_FlyKeys");
    Check(result.warnings.empty(), "no warnings (every step accepted, no stuck cutscene)");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every route step is accepted");
    Check(result.required_steps.size() == 1 && Contains(result.required_steps, "drive fight"), "the fight is required");
    Check(result.cutscenes_run == 2 && result.cutscenes == 2, "both scenes play (CutScene0 intro, CutScene2 exit)");
    Check(result.stars == 0, "no stars on this map");

    // Step by step on a fresh session with the same runtime.
    const auto fresh = [&] {
        Session s;
        Check(s.Load(25, census), "session loads");
        s.SetGates(plugin->gates);
        std::string error;
        auto runtime = plugin->runtime(census, &error);
        Check(runtime != nullptr, "runtime loads: " + error);
        s.SetRuntime(std::move(runtime));
        s.StartLevel();
        return s;
    };
    {
        auto s = fresh();
        Check(s.Seen("scene:cutscene0") && s.Seen("tag:fallingmover") && s.Seen("tag:startmusic") &&
              s.Seen("tag:devilssnarenew") && s.Seen("tag:snareencounter") && s.Seen("tag:triggerchangeactorprops"),
              "CutScene0 issues fallingMover, StartMusic, DevilsSnareNew, SnareEncounter, TriggerChangeActorProps");
        const auto st = SnareStatus(s);
        Check(st.has_value(), "the session carries the snare runtime");
        Check(st->encounter_active && st->target_range == 1024 && std::abs(st->face_yaw + 1.5707963F) < 1e-3F,
              "SnareEncounter reached SnareRoom: encounter on, 1024 uu extended trace, face yaw -16384 (-pi/2)");
        Check(st->pen_closed, "TriggerChangeActorProps closed BlockPlayer0: the pen is closed");
        Check(std::ranges::all_of(st->snare_triggers, [](unsigned n) { return n == 1; }), "each snare was triggered exactly once");
        Check(!s.exit().reached && !s.Seen("scene:cutscene2"), "nothing reaches the exit before the fight");
        std::string problem;
        Check(!s.Apply(S(StepKind::touch, "cutscene2"), nullptr, &problem), "CutScene2 cannot be walked into");
    }
    // The retail win condition, cast by cast: 5 hits per kid, both kids.
    {
        auto s = fresh();
        const auto st = *SnareStatus(s);
        const auto kid = [&](std::size_t i) { return "#" + std::to_string(st.kid_actors[i]); };
        std::string problem, fx;
        Check(!s.Apply(S(StepKind::spell, kid(0), "spellflip"), &fx, &problem), "Flipendo does nothing to a kid");
        Check(s.Apply(S(StepKind::spell, kid(0), "spellincendio"), &fx, &problem), "first Incendio on Ron: " + problem);
        Check(!s.Seen("tag:endcutscene"), "one hit does not reach the graph (the room consumes the projectile)");
        for (int i = 0; i < 4; ++i) Check(s.Apply(S(StepKind::spell, kid(0), "spellincendio"), &fx, &problem), "Ron hit: " + problem);
        Check(SnareStatus(s)->kid_stages[0] == 6 && !s.Seen("tag:endcutscene"), "Ron freed alone does not win");
        Check(!s.Apply(S(StepKind::spell, kid(0), "spellincendio"), &fx, &problem) && problem.find("no spell target") != std::string::npos,
              "Ron's head is gone after the 5th hit");
        for (int i = 0; i < 4; ++i) Check(s.Apply(S(StepKind::spell, kid(1), "spellincendio"), &fx, &problem), "Hermione hit: " + problem);
        Check(SnareStatus(s)->kid_stages[1] == 5 && !s.exit().reached, "4 hits on Hermione are not enough");
        Check(s.Apply(S(StepKind::spell, kid(1), "spellincendio"), &fx, &problem), "5th hit on Hermione: " + problem);
        Check(s.Seen("tag:endcutscene") && s.Seen("scene:cutscene2"),
              "both kids at Idle6: EndCutScene -> Dispatcher0 -> EndCutScene2 -> CutScene2");
        Check(s.exit().reached && s.exit().stem == "lev5_flykeys", "CutScene2 ChangeLevel Lev5_FlyKeys");
        Check(s.Seen("tag:moveblockalls") && s.Seen("tag:endmusic"), "CutScene2 sinks the pen and ends the music");
        // The movers sink the walls and the snares freeze once they finish receding.
        Check(s.Apply(S(StepKind::wait, {}, {}, 20)), "time passes after the exit cue");
        const auto end = *SnareStatus(s);
        Check(end.complete && !end.pen_closed && end.snares_idle, "after CutScene2: kids freed, pen open, every snare frozen");
        Check(std::ranges::all_of(end.snare_triggers, [](unsigned n) { return n == 2; }), "each snare toggled twice (grow, freeze)");
        Check(end.encounter_active, "Dispatcher0's second SnareEncounter is ignored (bDisabled): the encounter stays on");
    }
    // Without the projectile hook the generic graph completes a kid on its first hit:
    // the hook order (SnareRoom::ApplySpell before MapEventGraph::Spell) is what keeps the retail rule.
    {
        Session s;
        Check(s.Load(25, census), "session loads");
        s.SetGates(plugin->gates);
        s.StartLevel();
        const auto st = SnareStatus(s);
        Check(!st.has_value(), "no runtime, no snare status");
        std::string problem;
        const auto kid0 = "#" + std::to_string(sc.kids.front().actor);
        (void)s.Apply(S(StepKind::spell, kid0, "spellincendio"), nullptr, &problem);
        Check(s.Seen("tag:endcutscene") || s.Seen("scene:cutscene2") || !problem.empty(),
              "without the room the kid's Event fires (or the hit is refused) on the first hit");
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPlugin();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        const bool owned = !root.empty() && std::filesystem::exists(root / "Maps/Lev5_Snare.unr");
        if (owned) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP25_TESTS=PASS checks=" << checks << (owned ? " owned=YES" : " owned=SKIPPED") << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
