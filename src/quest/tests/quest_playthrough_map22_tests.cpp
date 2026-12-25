// Map 22 Lev4_Sneak playthrough proof. Portable part: the plug-in is registered
// and well formed. Owned part (argument or HPVR_TEST_HP1_DATA_ROOT): the
// authored route reaches CutScene17 `ChangeLevel Lev4_Sneak2`, and the map
// controller (sneak::Session, driven from the MapEventGraph actor_trigger
// effects exactly as in the scene) sees the guard toggles, lures and the cloak toggle retail
// stages along that route. The install is only read.
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_sneak_session.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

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
    const auto* p = plugins.Find(kLev4SneakMapId);
    Check(p && p->map_id == 22 && !p->route.empty(), "map 22 ships an authored route");
    Check(p->route.back().kind == StepKind::touch && p->route.back().target == "cutscene0", "the route ends at the lift scene");
    Check(std::ranges::none_of(p->route, [](const auto& s) { return s.kind == StepKind::learn; }), "no learn steps");
    Check(p->gates.contains("cutscene0") && p->gates.at("cutscene0").front() == "mover:mover7",
          "the lift is gated on the turned bridge");
    const auto* row = FindCampaignRow(22);
    Check(row && row->next_stem == "lev4_sneak2" && row->package_path == "Maps/Lev4_Sneak.unr", "campaign row 22");
    Check(sneak::IsSneakMap(22) && sneak::kSneakUpMapId == 22, "the sneak controller claims map 22");
    const auto spells = MapSpells(22);
    Check(spells.contains("spellflip") && spells.contains("spellaloho") && spells.contains("spelllumas"),
          "Flipendo, Alohomora and Lumos are known on arrival");
}

// Controller probe: the sneak session fed by the sim's graph effects.
struct Probe {
    sneak::Session sneak;
    std::vector<std::string> lured;  // station object names, in order
    bool Active(std::string_view name) const {
        for (const auto& g : sneak.world().guards()) if (g.name == name) return g.active;
        throw std::runtime_error("no guard " + std::string(name));
    }
};

void Attach(Session& s, Probe& probe) {
    s.SetEffectObserver([&probe](const MapEventEffect& effect) {
        if (effect.kind != MapEventKind::actor_trigger || !effect.enabled) return;
        const auto& stations = probe.sneak.world().stations();
        const auto station = std::ranges::find_if(stations, [&](const auto& st) {
            return st.actor_reference == effect.actor_reference;
        });
        if (probe.sneak.OnActorTrigger(effect.actor_reference) && station != stations.end())
            probe.lured.push_back(station->name);
    });
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev4_Sneak.unr");
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev4_Sneak census loads");

    const auto plugins = DefaultPlugins();
    const auto result = RunMap(22, census, plugins);
    std::cout << FormatReport({result});
    Check(result.mode == "route" && result.passed && result.exit.stem == "lev4_sneak2" &&
          result.exit.source == "cutscene17 ChangeLevel", "route reaches CutScene17 ChangeLevel Lev4_Sneak2");
    Check(result.warnings.empty(), "no warnings (every step accepted, no stuck cutscene)");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every route step is accepted");
    Check(result.cutscenes_run == 18 && result.cutscenes == 18, "all 18 cutscenes play");
    for (const auto* step : {"spell spelltrigger6", "spell spelltrigger11", "spell spelltrigger0", "spell spelltrigger1",
                             "spell spelltrigger10", "spell spelltrigger3", "spell spelltrigger14", "spell spelltrigger7",
                             "spell spelltrigger19", "spell spelltrigger18", "spell spelltrigger16", "spell spelltrigger20",
                             "spell spelltrigger21", "touch cutscene0"})
        Check(Contains(result.required_steps, step), std::string("required: ") + step);

    // Controller cross-checks on a fresh session, step by step.
    Session s;
    Check(s.Load(22, census), "session loads");
    s.SetGates(plugins.Find(22)->gates);
    Probe probe;
    std::string why;
    Check(probe.sneak.Load(census, &why), "sneak session loads: " + why);
    Check(probe.sneak.has_player() && probe.sneak.cloak().has_cloak, "Harry starts cloaked (InvisibleHarry0.bHasCloak)");
    Attach(s, probe);
    for (const auto* g : {"sneakfilch0", "sneakfilch1", "sneakfilch2", "sneakfilch3", "sneakfilch7"})
        Check(!probe.Active(g), std::string(g) + " starts dormant (bSneakActive=False)");
    s.StartLevel();
    Check(s.Seen("scene:cutscene2") && probe.Active("sneakfilch0"), "the intro CutScene2 wakes Filch0 (room1_filch)");

    std::string problem;
    Check(!s.Apply(S(StepKind::touch, "cutscene0"), nullptr, &problem) && problem.find("gate") != std::string::npos,
          "the lift is not reachable from the start room");
    Check(!s.Apply(S(StepKind::spell, "spelltrigger6", "spellflip"), nullptr, &problem) &&
          problem.find("accepts spellaloho") != std::string::npos, "the room 1 padlock needs Alohomora");
    Check(s.Apply(S(StepKind::spell, "spelltrigger6", "spellaloho")) && s.Seen("mover:mover8") &&
          s.Seen("actor:padlock0"), "the padlock breaks PadLock0 and opens room1_door");
    Check(probe.lured == std::vector<std::string>{"sneakbasestation0"}, "room1_door lures Filch0 to SneakBaseStation0");
    Check(s.Apply(S(StepKind::touch, "trigger2")) && s.Seen("scene:cutscene3") && s.Seen("mover:mover8@2") &&
          !probe.Active("sneakfilch0"), "CutScene3 shuts room1_door and switches Filch0 off");

    Check(s.Apply(S(StepKind::spell, "spelltrigger11", "spellaloho")) && s.Seen("mover:mover10"), "room2door1 opens");
    Check(s.Apply(S(StepKind::touch, "trigger1")) && probe.Active("sneakfilch1"), "Trigger1 wakes Filch1");
    Check(s.Apply(S(StepKind::spell, "spelltrigger0", "spellflip")) && s.Seen("scene:cutscene4") && s.Seen("mover:mover5") &&
          !s.Seen("scene:cutscene5"), "the first plate plays only CutScene4 (room2bar)");
    Check(!s.Apply(S(StepKind::touch, "trigger4"), nullptr, &problem), "room2door2 is still shut");
    Check(s.Apply(S(StepKind::spell, "spelltrigger1", "spellflip")) && s.Seen("scene:cutscene5") && s.Seen("mover:mover11"),
          "the second plate plays CutScene5 (room2door2)");
    Check(std::ranges::count(probe.lured, "sneakbasestation3") == 1 && std::ranges::count(probe.lured, "sneakbasestation1") == 1,
          "both room 2 plates lure Filch1 (stations 3 and 1)");
    Check(s.Apply(S(StepKind::touch, "trigger4")) && s.Seen("scene:cutscene6") && !probe.Active("sneakfilch1"),
          "CutScene6 switches Filch1 off");

    for (const auto& step : std::vector<Step>{S(StepKind::spell, "spelltrigger10", "spellaloho"), S(StepKind::touch, "trigger0")})
        Check(s.Apply(step, nullptr, &problem), "room 3 entry: " + problem);
    Check(probe.Active("sneakfilch2"), "Trigger0 wakes Filch2");
    Check(s.Apply(S(StepKind::touch, "trigger11")) && s.Seen("mover:mover12@2"), "Trigger11 shuts room3door1");
    Check(!s.Apply(S(StepKind::touch, "trigger7"), nullptr, &problem), "OtherTriggerTurnsOff switched Trigger7 off");
    for (const auto& step : std::vector<Step>{S(StepKind::spell, "spelltrigger8", "spellaloho"), S(StepKind::spell, "spelltrigger13", "spellflip"),
                                              S(StepKind::spell, "spelltrigger12", "spellflip"), S(StepKind::spell, "spelltrigger3", "spellflip")})
        Check(s.Apply(step, nullptr, &problem), "room 3: " + step.target + " " + problem);
    for (const auto* station : {"sneakbasestation2", "sneakbasestation6", "sneakbasestation7"})
        Check(std::ranges::count(probe.lured, station) == 1, std::string("room 3 lure reaches ") + station);
    Check(s.Seen("mover:mover42"), "CutScene10 raises room3bars into room 4");

    // Lumos gargoyles and the platform climb.
    Check(!s.Apply(S(StepKind::spell, "spelltrigger7", "spellflip"), nullptr, &problem), "gargoyle1 rejects Flipendo");
    Check(s.Apply(S(StepKind::spell, "spelltrigger14", "spellflip")) && s.Seen("mover:mover19"), "CutScene11 opens room3door8");
    Check(s.Apply(S(StepKind::spell, "spelltrigger7", "spelllumas")) && s.Seen("scene:cutscene12") && s.Seen("actor:gargoyle1") &&
          s.Seen("mover:attachmover0") && s.Seen("mover:attachmover1") && s.Seen("mover:attachmover2"),
          "Lumos on room3garg raises LumosPlatform1-3 and plays CutScene12");
    Check(s.Apply(S(StepKind::spell, "spelltrigger19", "spellflip")) && s.Seen("mover:mover32"), "room4door3 opens");
    Check(s.Apply(S(StepKind::spell, "spelltrigger15", "spellflip")) && s.Seen("scene:cutscene13") && s.Seen("mover:mover33") &&
          s.Seen("mover:mover42@2") && !probe.Active("sneakfilch2"), "CutScene13 shuts room3bars and switches Filch2 off");
    Check(!s.Apply(S(StepKind::spell, "spelltrigger16", "spelllumas"), nullptr, &problem), "the room4garg2 ledge needs the room4garg1 platforms");
    Check(s.Apply(S(StepKind::spell, "spelltrigger18", "spelllumas")) && s.Seen("scene:cutscene14") && s.Seen("mover:attachmover5"),
          "Lumos on room4garg1 raises its platforms");
    Check(s.Apply(S(StepKind::spell, "spelltrigger16", "spelllumas")) && s.Seen("scene:cutscene15") && s.Seen("mover:attachmover9") &&
          !s.Seen("mover:attachmover3") && !s.Seen("mover:attachmover7"),
          "room4garg2 raises only AttachMover9 (through CutScene15; room4garg2-plats is never fired)");
    Check(s.Apply(S(StepKind::spell, "spelltrigger20", "spellaloho")) && s.Seen("mover:mover39"), "room4door4 opens");

    // Tower: Filch3 wakes on arrival, the bridge scene retires him and wakes Filch7.
    Check(s.Apply(S(StepKind::touch, "trigger9")) && probe.Active("sneakfilch3"), "Trigger9 wakes Filch3");
    Check(s.Apply(S(StepKind::touch, "trigger8")) && s.Seen("mover:mover35") && s.Seen("mover:attachmover10"),
          "Trigger8 raises the tower platforms and moves nomoreLumosBA");
    Check(!s.Apply(S(StepKind::touch, "trigger10"), nullptr, &problem), "the bridge is not turned yet");
    Check(s.Apply(S(StepKind::spell, "spelltrigger21", "spellflip")) && s.Seen("scene:cutscene1") && s.Seen("mover:mover7") &&
          s.Seen("tag:peeves") && !probe.Active("sneakfilch3") && probe.Active("sneakfilch7"),
          "CutScene1 turns the bridge, broadcasts Peeves, retires Filch3 and wakes Filch7");
    // hub4Peeves is cutscene-only here and has no graph receiver.
    Check(s.graph().Find(s.Resolve("hub4peeves0")) == nullptr, "hub4Peeves0 is not an event-graph receiver (staged only)");

    // Vases: retail FlipendoVaseMing never fires its Event.
    const auto lures_before = probe.lured.size();
    Check(s.Apply(S(StepKind::touch, "trigger10")) && s.Seen("scene:cutscene16") && s.Seen("actor:flipendovaseming0"),
          "CutScene16: Peeves smashes FlipendoVaseMing0");
    Check(probe.Active("sneakfilch7"), "CutScene16 toggles Filch7 twice (net on)");
    (void)s.Apply(S(StepKind::spell, "flipendovaseming1", "spellflip"));
    (void)s.Apply(S(StepKind::spell, "flipendovaseming3", "spellflip"));
    Check(s.Seen("spellhit:flipendovaseming1") && s.Seen("spellhit:flipendovaseming3"), "the left vases take Flipendo");
    Check(probe.lured.size() == lures_before, "breaking a tower vase lures nobody (stations 9 and 10 stay quiet)");

    std::string effects;
    Check(s.Apply(S(StepKind::touch, "cutscene0"), &effects) && s.Seen("mover:mover22") && s.Seen("scene:cutscene17"),
          "CutScene0 lifts Mover22 and triggers freeNorbert");
    Check(!probe.Active("sneakfilch7"), "CutScene0 switches Filch7 off before the lift");
    Check(!probe.sneak.cloak().has_cloak, "CutScene17 TriggerToggleHasCloak takes the cloak off");
    Check(s.exit().reached && s.exit().stem == "lev4_sneak2" && s.exit().source == "cutscene17 ChangeLevel",
          "CutScene17 ChangeLevel Lev4_Sneak2");
    for (const auto* orphan : {"triggergotostorybook1", "triggerchangelevel1"})
        Check(s.Resolve(orphan) != 0, std::string(orphan) + " is placed (an orphan, not the exit)");
    for (const auto& g : probe.sneak.world().guards())
        Check(!g.active, g.name + " is dormant when the level ends");
    std::cout << "OWNED_PLAYTHROUGH map=22 exit=" << s.exit().stem << " status=PASS\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPlugin();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_MAP22_TESTS=PASS checks=" << checks << (root.empty() ? " (portable only)" : "") << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_MAP22_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
