// Map 28 Lev5_Final in the headless playthrough simulator.
//
// Portable: a synthetic chapter (the CutScene chain lines, TriggerChangeLevel1)
// and a synthetic finale level run the route with the real finale controllers to snapes_office;
// the session reduces TriggerChangeLevel; a wrong potion and a never-turned mirror keep the exit
// closed; the pushed block shields Harry from Quirrell's bolts. Owned (argv[1] or
// HPVR_TEST_HP1_DATA_ROOT): the retail map reaches snapes_office through TriggerGotoStoryBook1
// (StoryBook 6) -> ChangeLevel -> TriggerChangeLevel1, driven by the controllers loaded from the
// owned map, HPMenu.u and the GridMover brushes; the cutscene order matches retail; the negative
// runs block; the win is robust across seeds and refresh rates.

#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_lev5_final.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest::playthrough;
namespace fin = hpvr::quest::finale;
using hpvr::wand::Hp1ActorVisual;
using hpvr::wand::Hp1ActorVisualCensus;
using hpvr::wand::Hp1ClassDefaultProperty;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Contains(const std::vector<std::string>& list, std::string_view needle) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(needle) != std::string::npos; });
}
bool Has(const std::vector<std::string>& list, std::string_view value) {
    return std::ranges::find(list, value) != list.end();
}
RunOptions Quick(const std::filesystem::path& root) {
    RunOptions o;
    o.game_root = root;
    o.necessity = false;
    return o;
}

// ---------------------------------------------------------------- synthetic
Hp1ClassDefaultProperty Text(std::string name, std::string value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 6; p.text_value = std::move(value);
    p.text_value_serialized = true; p.array_index = index; return p;
}
Hp1ClassDefaultProperty Flag(std::string name, bool value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 3; p.boolean_value = value;
    p.boolean_value_serialized = true; return p;
}
Hp1ClassDefaultProperty CastSlot(std::int64_t slot, std::int32_t actor) {
    Hp1ClassDefaultProperty p; p.name = "Cast"; p.kind = 5; p.array_index = slot == 0 ? -1 : slot;
    p.object_reference = actor; p.object_reference_serialized = true; p.text_value = "cast" + std::to_string(slot);
    p.text_value_serialized = true; return p;
}
Hp1ActorVisual Scene(std::int32_t ref, std::string object, std::string tag, bool touch, std::vector<std::string> lines) {
    Hp1ActorVisual a;
    a.actor_reference = ref;
    a.qualified_class_name = "HPBase.CutScene";
    a.object_name = std::move(object);
    a.tag = std::move(tag);
    a.tag_serialized = true;
    a.serialized_properties.push_back(Flag("bTouchStarts", touch));
    a.serialized_properties.push_back(CastSlot(0, 900));
    for (std::size_t i = 0; i < lines.size(); ++i)
        a.serialized_properties.push_back(Text("Cast0Script", lines[i], i == 0 ? -1 : static_cast<std::int64_t>(i)));
    return a;
}

// The chain lines the route depends on (owned dump `--dump 28`).
Hp1ActorVisualCensus ChapterCensus() {
    Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    census.actors = {
        Scene(1787, "CutScene3", "CutScene", true, {"capture", "release", "trigger PotionPuzzleControler"}),
        Scene(1230, "CutScene4", "PotionShuffeStart1", false, {"capture", "sleep 11.0", "release"}),
        Scene(1846, "CutScene8", "PotionShuffeStart2", false, {"capture", "sleep 16.0", "release"}),
        Scene(989, "CutScene7", "PotionShuffeStart3", false, {"capture", "sleep 17.0", "release"}),
        Scene(955, "CutScene9", "PotionShuffeStart4", false, {"capture", "sleep 18.0", "release"}),
        Scene(1953, "CutScene5", "PotionShuffeStart5", false, {"capture", "sleep 18.0", "release"}),
        Scene(1979, "CutScene6", "PotionWin", false, {"capture", "release", "trigger PotionsFireDamageTrig"}),
        Scene(959, "CutScene10", "PotionLose", false, {"capture", "release", "trigger KillHarry"}),
        Scene(956, "CutScene12", "MeetQuirrell", true,
              {"trigger TriggerChangeActorMesh", "trigger ChangeQuirrellAnimsToVoldes", "Trigger BossQuirrelFlip"}),
        Scene(1123, "CutScene13", "CutScene", true, {"Trigger BossQuirrelFlip", "trigger ChangeAnimsBackToQuirrells"}),
        Scene(1049, "CutScene16", "CutScene", true, {"trigger viewflashRed", "trigger destroystone", "trigger RevealVoldeCutscene"}),
        Scene(1648, "CutScene15", "RevealVoldeCutscene", false, {"trigger ChangeActorMeshToVoldemort", "trigger blocksVoldemortCut3"}),
        Scene(1395, "CutScene1", "blocksVoldemortCut3", false, {"Release", "Trigger FinalQuirrelTrig"}),
        Scene(970, "CutScene17", "GotoStoryBook", false, {"trigger viewflashRed", "fadeout 2.0", "trigger ReallyGotoStoryBook"}),
    };
    Hp1ActorVisual travel;
    travel.actor_reference = 1669;
    travel.qualified_class_name = "HPBase.TriggerChangeLevel";
    travel.object_name = "TriggerChangeLevel1";
    travel.tag = "ChangeLevel";
    travel.tag_serialized = true;
    travel.serialized_properties.push_back(Text("NewMapName", "snapes_office.unr"));
    census.actors.push_back(travel);
    return census;
}

// A finale level in owned-map units (the runtime tests' layout plus the corridor).
fin::FinaleLevel SyntheticLevel() {
    fin::FinaleLevel l;
    l.stem = std::string(fin::kLev5FinalStem);
    for (unsigned i = 0; i < fin::kBottleCount; ++i) l.potion.bottle_start[i] = {-1100.F + 48.F * static_cast<float>(i), 1817, 0};
    l.potion_controller_tag = "potionpuzzlecontroler";
    l.boss.mirror = {768, -3264, 80}; l.boss.radius_nav = {562.3F, -3262.2F, 17}; l.boss.start = {769.8F, -3054.8F, 15.3F};
    l.boss.defeated_event = "GotoStoryBook"; l.boss_tag = "finalquirrel";
    l.mirror.position = l.boss.mirror; l.mirror.yaw = 16384;
    for (int i = 0; i < 6; ++i) {
        fin::Column c;
        const int yaw = fin::WrapYaw(32768 + i * 10923);
        c.position = fin::Add({768, -3264, 128}, fin::Scale(fin::YawVector(yaw), 432));
        c.yaw = fin::WrapYaw(yaw + 16384);
        l.arena_columns.push_back(c);
    }
    l.flip.position = {-1535.6F, -1836, 73.9F}; l.flip.block_end_y = -1407.7F; l.flip.block_start_y = -560; l.flip_tag = "bossquirrelflip";
    l.flip_blocks = {{-1872, -560, -176}, {-1680, -560, -176}, {-1392, -560, -176}, {-1200, -560, -176}};
    l.encounters.push_back({"finalquirreltrig", "finalquirrel", true, false, true});
    l.storybooks.push_back({"reallygotostorybook", 6, "changelevel"});
    l.change_levels.push_back({"changelevel", "snapes_office"});
    l.mesh_swaps.push_back({"changequirrellanimstovoldes", "bossquirrelflip", "", "skvoldemortAnims"});
    l.mesh_swaps.push_back({"changeactormeshtovoldemort", "bossquirrelflip", "skvoldemort_alMesh", "skvoldemort_alAnims"});
    l.view_flash_tags.push_back("viewflashred");
    l.destroy_triggers["destroystone"] = {"sorcerersstone"};
    return l;
}

MapPlugin SyntheticPlugin(Lev5FinalTuning tuning, std::shared_ptr<Lev5FinalRuntime>* keep = nullptr) {
    MapPlugin p;
    p.map_id = 28;
    p.name = "Lev5_Final (synthetic)";
    p.tag_runtime = [tuning, keep](const Hp1ActorVisualCensus&, const std::filesystem::path&, std::string*) -> std::shared_ptr<TagRuntime> {
        fin::StoryBooks books;
        books[6].assign(13, fin::StoryBookPage{"6_1_", "StoryBook29"});
        Lev5FinalAnchors anchors;
        anchors.corridor_start = {-1538.35F, -360.65F, -206};
        anchors.corridor_goal = {-1536.1F, -1641.8F, 85};
        anchors.corridor_goal_radius = 384;
        auto r = std::make_shared<Lev5FinalRuntime>(SyntheticLevel(), books, anchors, tuning, 17);
        if (keep) *keep = r;
        return r;
    };
    p.route = {
        {StepKind::touch, "cutscene3", {}, 0, "potion room"},
        {StepKind::runtime, "potion", {}, 0, "five Flipendo choices"},
        {StepKind::touch, "cutscene12", {}, 0, "MeetQuirrell"},
        {StepKind::runtime, "corridor", {}, 0, "push a block as cover"},
        {StepKind::touch, "cutscene13", {}, 0, "corridor end"},
        {StepKind::touch, "cutscene16", {}, 0, "Mirror of Erised"},
        {StepKind::runtime, "boss", {}, 0, "Voldemort"},
    };
    p.gates["potion"] = {"scene:cutscene3"};
    p.gates["cutscene12"] = {"scene:cutscene6"};
    p.gates["corridor"] = {"scene:cutscene12"};
    p.gates["cutscene13"] = {"runtime:corridor"};
    p.gates["cutscene16"] = {"scene:cutscene13"};
    p.gates["boss"] = {"scene:cutscene1"};
    return p;
}

std::vector<std::int32_t> Refs(const Session& s, std::initializer_list<const char*> names) {
    std::vector<std::int32_t> out;
    for (const auto* n : names) out.push_back(s.Resolve(n));
    return out;
}

// Runs a plug-in's route in a session the test can inspect afterwards.
void Drive(Session& session, const Hp1ActorVisualCensus& census, const MapPlugin& plugin,
           std::shared_ptr<TagRuntime> runtime, std::vector<std::string>& rejected) {
    Check(session.Load(28, census), "session loads map 28");
    session.SetGates(plugin.gates);
    session.SetTagRuntime(std::move(runtime));
    session.StartLevel();
    for (const auto& step : plugin.route) {
        std::string problem;
        if (!session.Apply(step, nullptr, &problem)) rejected.push_back(step.target + ": " + problem);
        if (session.exit().reached) break;
    }
}

void TestPortable() {
    Check(FindCampaignRow(28) && FindCampaignRow(28)->next_stem == "snapes_office", "campaign row 28 exits to snapes_office");
    const auto plugins = DefaultPlugins();
    const auto* registered = plugins.Find(28);
    Check(registered && registered->name == "Lev5_Final" && registered->tag_runtime && !registered->route.empty(),
          "map 28 plug-in is registered with the finale runtime");
    Check(std::ranges::count_if(registered->route, [](const Step& s) { return s.kind == StepKind::runtime; }) == 3,
          "three runtime steps: potion, corridor, boss");

    const auto census = ChapterCensus();
    const auto result = RunRoute(28, census, SyntheticPlugin({}));
    for (const auto& w : result.warnings) std::cout << "  synthetic WARNING " << w << '\n';
    Check(result.passed && result.exit.stem == "snapes_office" && (result.exit.source == "triggerchangelevel1" || result.exit.source == "triggerchangelevel1 TriggerChangeLevel"),
          "synthetic chapter reaches snapes_office through TriggerChangeLevel1");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "every synthetic step is accepted");
    Check(Contains(result.required_steps, "runtime potion") && Contains(result.required_steps, "runtime corridor") &&
          Contains(result.required_steps, "runtime boss"), "the three controller steps are required");

    // Inspectable re-run.
    std::shared_ptr<Lev5FinalRuntime> kept;
    const auto with = SyntheticPlugin({}, &kept);
    Session s;
    std::vector<std::string> rejected;
    Drive(s, census, with, with.tag_runtime(census, {}, nullptr), rejected);
    Check(rejected.empty() && s.exit().reached && s.exit().stem == "snapes_office", "inspectable synthetic run reaches the exit");
    const auto& st = kept->stats();
    Check(st.potion_won && st.potion_rounds == 5 && st.potion_choices == 5, "synthetic potion: 5 shuffles, 5 correct choices");
    Check(st.corridor_active_seen && !kept->controllers().flip.active, "MeetQuirrell turns the corridor on, CutScene13 turns it off");
    Check(st.corridor_pushes > 0 && st.corridor_damage < 100, "synthetic corridor crossed behind a pushed block");
    Check(st.encounter_started && st.boss_defeated && st.phase_two && st.house_points == 60, "synthetic boss defeated in phase two, +60 points");
    Check(st.interlude_book == 6 && st.interlude_pages == 13 && st.interlude_event == "changelevel" && st.controller_exit == "snapes_office",
          "StoryBook 6 closes with ChangeLevel and the controller's own exit agrees");
    Check(Has(st.triggers, "gotostorybook") && Has(st.triggers, "potionwin"), "controller TriggerEvents reach the graph");
    Check(s.scene_order() == Refs(s, {"cutscene3", "cutscene4", "cutscene8", "cutscene7", "cutscene9", "cutscene5", "cutscene6",
                                      "cutscene12", "cutscene13", "cutscene16", "cutscene15", "cutscene1", "cutscene17"}),
          "synthetic scenes play in the retail order");

    // A dummy bottle: PotionLose -> CutScene10 (KillHarry); the route then
    // stops at the fire walls and the exit stays closed.
    Lev5FinalTuning wrong;
    wrong.wrong_bottle_round = 3;
    const auto lost = RunRoute(28, census, SyntheticPlugin(wrong));
    Check(!lost.passed && Contains(lost.warnings, "behind a gate: needs scene:cutscene6"), "a wrong potion blocks the route");
    Check(!lost.blockers.empty() && lost.blockers.front().exit == "triggerchangelevel1 (TriggerChangeLevel snapes_office)",
          "the blocker names TriggerChangeLevel1");
    Check(std::ranges::any_of(lost.trace, [](const auto& t) { return t.effects.find("potionlose") != std::string::npos; }),
          "PotionLose reaches the graph");

    Lev5FinalTuning still;
    still.never_turn_mirror = true;
    still.max_seconds = 300;
    const auto stuck = RunRoute(28, census, SyntheticPlugin(still), Quick({}));
    Check(!stuck.passed && (Contains(stuck.warnings, "Voldemort was not defeated") || Contains(stuck.warnings, "Harry dies in the boss fight")),
          "without turning the mirror Voldemort is never beaten");

    Lev5FinalTuning open;
    open.corridor_no_cover = true;
    std::shared_ptr<Lev5FinalRuntime> open_rt;
    const auto exposed = RunRoute(28, census, SyntheticPlugin(open, &open_rt), Quick({}));
    // Quirrell's bolts reach a Harry in the aisle; behind the block none do.
    // (Whether BSP lets Harry sprint the centre aisle is not modelled.)
    Check(open_rt && open_rt->stats().corridor_damage > st.corridor_damage, "the pushed block shields Harry from Quirrell's bolts");
    (void)exposed;

    // Session-level TriggerChangeLevel reducer: any broadcast of the tag travels.
    Session plain;
    Check(plain.Load(28, census), "plain session");
    std::string effects;
    Check(plain.Apply({StepKind::dispatch, "ChangeLevel", {}, 0, "test"}, &effects) && plain.exit().reached &&
          plain.exit().stem == "snapes_office" && (plain.exit().source == "triggerchangelevel1" || plain.exit().source == "triggerchangelevel1 TriggerChangeLevel"),
          "a dispatched ChangeLevel reaches TriggerChangeLevel1");
}

// ---------------------------------------------------------------- owned
void TestOwned(const std::filesystem::path& root) {
    const auto& row = *FindCampaignRow(28);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row.package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev5_Final loads: " + census.error);
    RunOptions options;
    options.game_root = root;
    const auto result = RunMap(28, census, DefaultPlugins(), options);
    std::cout << "OWNED_SIM map=28 exit=" << result.exit.stem << " via=" << result.exit.source << " steps=" << result.trace.size()
              << " cutscenes=" << result.cutscenes_run << "/" << result.cutscenes << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& t : result.trace) if (t.step.kind == StepKind::runtime) std::cout << "  " << t.step.target << ":" << t.effects << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == "snapes_office", "owned map 28 reaches snapes_office");
    Check((result.exit.source == "triggerchangelevel1" || result.exit.source == "triggerchangelevel1 TriggerChangeLevel"), "owned exit is TriggerChangeLevel1 (NewMapName snapes_office.unr)");
    Check(result.warnings.empty(), "owned route: no rejected step, stuck WAITFOR or unhealthy graph");
    for (const char* step : {"touch cutscene3", "runtime potion", "touch cutscene11", "touch trigger4", "touch cutscene12",
                             "runtime corridor", "touch cutscene13", "touch cutscene16", "runtime boss"})
        Check(Contains(result.required_steps, step), std::string("owned: graph-required step ") + step);
    for (const char* step : {"touch savepoint1", "touch savepoint2", "touch savepoint3", "touch trigger2"})
        Check(Contains(result.optional_steps, step), std::string("owned: optional step ") + step);

    // Inspectable run with the plug-in's own runtime.
    std::string error;
    auto runtime = MakeLev5FinalRuntime(census, root, {}, &error);
    Check(runtime != nullptr, "owned finale runtime: " + error);
    Session s;
    std::vector<std::string> rejected;
    Drive(s, census, Lev5FinalPlugin(), runtime, rejected);
    Check(rejected.empty() && s.exit().reached && s.exit().stem == "snapes_office", "owned inspectable run reaches the exit");
    const auto& st = runtime->stats();
    const auto& rt = runtime->controllers();
    Check(st.potion_won && st.potion_rounds == 5 && st.potion_choices == 5, "owned potion: 5 shuffles, 5 Flipendo choices, PotionWin");
    Check(st.corridor_active_seen && !rt.flip.active, "owned: MeetQuirrell activates BossQuirrelFlip, CutScene13 switches it off");
    Check(st.corridor_pushes >= 9 && st.corridor_casts > 0 && st.corridor_damage < 100, "owned corridor crossed under fire behind a block");
    Check(st.encounter_started && st.boss_defeated && st.phase_two && rt.boss.health <= 0 && st.boss_damage < 100,
          "owned boss: encounter, phase two, defeated, Harry alive");
    Check(st.house_points == 60, "owned: +60 Gryffindor house points");
    Check(st.mesh_swaps == 4, "owned: Quirrell->Voldemort anims twice, back once, Voldemort mesh once");
    Check(st.view_flashes == 7 && st.destroy_tags == 1, "owned: 7 red flashes (CutScene16 x2, CutScene17 x5), stone destroyed once");
    Check(st.interlude_book == 6 && st.interlude_pages == 13 && st.interlude_event == "changelevel",
          "owned: StoryBook 6 (13 pages) sends ChangeLevel when it closes");
    Check(st.controller_exit == s.exit().stem, "owned: the controller's FinaleExit agrees with TriggerChangeLevel1");
    for (const char* tag : {"potionpuzzlecontroler", "bossquirrelflip", "finalquirreltrig", "reallygotostorybook",
                            "changequirrellanimstovoldes", "changeactormeshtovoldemort", "viewflashred", "destroystone"})
        Check(Has(st.consumed_tags, tag), std::string("owned: FinaleEvent consumes ") + tag);
    Check(s.scene_order() == Refs(s, {"cutscene2", "cutscene3", "cutscene4", "cutscene8", "cutscene7", "cutscene9", "cutscene5",
                                      "cutscene6", "cutscene11", "cutscene12", "cutscene13", "cutscene16", "cutscene15", "cutscene1",
                                      "cutscene17"}),
          "owned scenes play in the retail order, each once");
    for (const char* never : {"cutscene0", "cutscene10", "cutscene14"})
        Check(!s.Seen(std::string("scene:") + never), std::string("owned: off-path scene not played: ") + never);
    // BossEncounterTrigger0 is bInitiallyActive=False; its Trigger event wakes the boss all the same (the game hears only the graph).
    const auto* encounter = s.graph().Find(s.Resolve("bossencountertrigger0"));
    Check(encounter && !encounter->active && encounter->consumed && s.Seen("actor:bossquirrel0"), "owned: the inactive BossEncounterTrigger0 still wakes BossQuirrel0");

    // Negative runs on owned data.
    Lev5FinalTuning wrong;
    wrong.wrong_bottle_round = 4;
    const auto lost = RunRoute(28, census, Lev5FinalPlugin(wrong), Quick(root));
    Check(!lost.passed && Contains(lost.warnings, "needs scene:cutscene6"), "owned: a wrong potion keeps the fire walls up");
    Lev5FinalTuning open;
    open.corridor_no_cover = true;
    std::string open_error;
    auto open_rt = MakeLev5FinalRuntime(census, root, open, &open_error);
    Session open_session;
    std::vector<std::string> open_rejected;
    Drive(open_session, census, Lev5FinalPlugin(open), open_rt, open_rejected);
    std::cout << "OWNED_SIM_OPEN_AISLE corridor_damage=" << open_rt->stats().corridor_damage << " covered=" << st.corridor_damage << "\n";
    Check(open_rt->stats().corridor_damage > st.corridor_damage, "owned: the pushed block shields Harry from Quirrell's bolts");
    Lev5FinalTuning still;
    still.never_turn_mirror = true;
    still.max_seconds = 300;
    const auto stuck = RunRoute(28, census, Lev5FinalPlugin(still), Quick(root));
    Check(!stuck.passed, "owned: an unturned mirror never beats Voldemort");

    // Robustness: other seeds and refresh rates.
    // The finale can always be won: a sturdy Harry (twice the retail health) shows the
    // controllers never hang. The scripted player on retail's 50 has no refill in the arena
    // (the four frogs lie before it) and may fall; then savepoint3 brings the fight back.
    unsigned passes = 0, survived = 0;
    for (unsigned seed = 1; seed <= 12; ++seed) {
        Lev5FinalTuning t;
        t.seed = seed;
        t.dt = seed % 3 == 0 ? 1.0F / 72.0F : seed % 3 == 1 ? 1.0F / 90.0F : 1.0F / 120.0F;
        survived += RunRoute(28, census, Lev5FinalPlugin(t), Quick(root)).passed ? 1U : 0U;
        t.harry_health = 100;
        passes += RunRoute(28, census, Lev5FinalPlugin(t), Quick(root)).passed ? 1U : 0U;
    }
    Check(passes == 12, "owned: 12/12 seeds at 72/90/120 Hz reach snapes_office (" + std::to_string(passes) + ")");
    std::cout << "OWNED_SIM_RETAIL_HEALTH survived=" << survived << "/12\n";
    Check(survived >= 6, "owned: the fight is winnable on retail health for most seeds (" + std::to_string(survived) + ")");
    std::cout << "OWNED_SIM_FINALE potion_rounds=" << st.potion_rounds << " corridor_pushes=" << st.corridor_pushes
              << " corridor_flips_back=" << st.corridor_flips_back << " corridor_casts=" << st.corridor_casts
              << " corridor_damage=" << st.corridor_damage << " mirror_turns=" << st.mirror_turns << " boss_hits=" << st.boss_hits
              << " boss_damage=" << st.boss_damage << " boss_seconds=" << st.boss_seconds << " storybook=" << st.interlude_book
              << "/" << st.interlude_pages << " exit=" << st.controller_exit << '\n';
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPortable();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_LEV5_FINAL_TESTS=PASS checks=" << checks << (root.empty() ? " (portable)" : " (owned)") << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_LEV5_FINAL_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
