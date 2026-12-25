// Controller runs behind the dispatch steps of maps 2, 4, 6, 9,
// 14 and 16 (quest_playthrough_proofs.h, quest_playthrough_remchase.cpp).
//
// Portable: a synthetic Malfoy arena (BossRailMove, two rail NavigationPoints,
// the Harry boundary) is won by the duel pilot and sends exactly
// TriggerToSendOnFirstThrow then TrigEventWhenDefeated; broken arenas, empty
// maps and a missing install fail with a reason instead of passing; the
// registered plug-ins carry a proof for every dispatch step.
// Owned (argv[1] or HPVR_TEST_HP1_DATA_ROOT): each controller is won from the
// retail map and sends exactly the route's tags; the broom every-hoop pilot
// earns `perfect`; a proof refuses a tag its controller never sends; a map
// whose controller cannot win (no snare plants, no merchant, no install)
// blocks the route at that dispatch step.

#include "hpvr/quest_merchant.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_proofs.h"
#include "hpvr/quest_playthrough_remchase.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace hpvr::quest;
using namespace hpvr::quest::playthrough;
using hpvr::wand::Hp1ActorVisual;
using hpvr::wand::Hp1ActorVisualCensus;
using hpvr::wand::Hp1ClassDefaultProperty;

namespace {
unsigned checks = 0;
std::string Lower(std::string text) {
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
Hp1ClassDefaultProperty Text(std::string name, std::string value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 6; p.text_value = std::move(value);
    p.text_value_serialized = true; return p;
}
Hp1ClassDefaultProperty Int(std::string name, std::int32_t value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 2; p.value.resize(4);
    std::memcpy(p.value.data(), &value, 4); return p;
}
Hp1ActorVisual Actor(std::int32_t ref, std::string object, std::string cls, float x, float y, float z) {
    Hp1ActorVisual a;
    a.actor_reference = ref; a.object_name = std::move(object); a.qualified_class_name = std::move(cls);
    a.location_serialized = true; a.location_unreal = {x, y, z};
    return a;
}
// A corridor duel: Malfoy at x=1000 patrols a 300 uu rail, Harry's boundary is 500 uu away.
Hp1ActorVisualCensus Arena(std::int32_t hits = 3) {
    Hp1ActorVisualCensus c;
    c.status = hpvr::wand::Hp1ProfileStatus::ok;
    auto boss = Actor(4, "BossRailMove0", "HarryPotter.BossRailMove", 1000, 0, 42);
    boss.serialized_properties = {Text("NavPoint_MoveTagName", "Rails"), Text("NavPoint_HarryDistanceTagName", "HarryLine"),
                                  Text("TriggerToSendOnFirstThrow", "MalfoyMus"), Text("TrigEventWhenDefeated", "CSDracoLose"),
                                  Text("TrigEventWhenVictor", "CSDracoWin"), Int("iNumHitsToBeat", hits)};
    c.actors.push_back(boss);
    for (const auto& [ref, y] : {std::pair{20, -150.0F}, std::pair{21, 150.0F}}) {
        auto rail = Actor(ref, "NavigationPoint" + std::to_string(ref), "Engine.NavigationPoint", 1000, y, 42);
        rail.tag = "Rails"; rail.tag_serialized = true;
        c.actors.push_back(rail);
    }
    auto line = Actor(22, "NavigationPoint22", "Engine.NavigationPoint", 500, 0, 42);
    line.tag = "HarryLine"; line.tag_serialized = true;
    c.actors.push_back(line);
    return c;
}

void TestPortable() {
    // The duel controller, won by the pilot on a synthetic arena.
    const auto arena = Arena();
    const auto duel = PlayMalfoyDuel(arena);
    std::cout << "PROOF duel(synthetic): " << duel.detail << '\n';
    Check(duel.won && duel.broadcasts == std::vector<std::string>{"malfoymus", "csdracolose"},
          "Malfoy duel sends the first-throw tag, then the defeat tag");
    std::string detail;
    Check(ControllerSent(duel, "CSDracoLose", detail) && !ControllerSent(duel, "csdracowin", detail),
          "the proof accepts the defeat tag (case-folded) and refuses the victor tag");
    auto broken = arena;
    broken.actors.pop_back();
    Check(!PlayMalfoyDuel(broken).won, "an arena without the Harry boundary is refused");
    broken = arena;
    broken.actors.front().serialized_properties.erase(broken.actors.front().serialized_properties.begin() + 3);
    Check(!PlayMalfoyDuel(broken).won, "a BossRailMove without TrigEventWhenDefeated is refused");
    const auto five = PlayMalfoyDuel(Arena(5));
    Check(five.won && five.broadcasts.size() == 2, "a five-hit Malfoy is also beaten once");

    // The shipped bump-sale gate (merchant::DecideBumpSale, run by
    // AdvanceLev3Intro and the Return-style bump loop).
    {
        using merchant::BumpSale;
        bool armed = false;
        const auto clear = [] { return true; };
        const auto at = [&](float d, unsigned beans, bool controlled = false, bool sold = false, bool busy = false) {
            return merchant::DecideBumpSale(armed, 25, "wizardcardcut", merchant::BumpFrame{controlled, d, beans, sold, busy}, clear);
        };
        Check(at(1.5F, 25) == BumpSale::out_of_reach, "no sale before an approach from past 2.3 m");
        Check(at(2.4F, 25) == BumpSale::out_of_reach && armed, "walking out past 2.3 m arms the sale");
        Check(at(2.0F, 25) == BumpSale::out_of_reach && at(1.9F, 24) == BumpSale::closed, "the bump is within 1.9 m and needs salePrice");
        Check(at(1.5F, 25, false, true) == BumpSale::closed && at(1.5F, 25, false, false, true) == BumpSale::busy, "sold or busy holds the sale");
        Check(merchant::DecideBumpSale(armed, 25, "wizardcardcut", merchant::BumpFrame{false, 1.5F, 25, false, false}, [] { return false; }) ==
                  BumpSale::blocked, "a wall blocks the sale");
        Check(at(1.5F, 25) == BumpSale::sell, "an armed bump with salePrice beans sells");
        Check(at(1.5F, 25, true) == BumpSale::out_of_reach && !armed && at(1.5F, 25) == BumpSale::out_of_reach,
              "a cutscene disarms until Harry walks out again");
        Check(at(std::numeric_limits<float>::quiet_NaN(), 25) == BumpSale::out_of_reach && !armed, "a non-finite distance disarms");
        armed = true;
        Check(merchant::DecideBumpSale(armed, 0, "wizardcardcut", merchant::BumpFrame{false, 1.5F, 99, false, false}, clear) ==
                  BumpSale::closed && merchant::DecideBumpSale(armed, 25, "", merchant::BumpFrame{false, 1.5F, 99, false, false}, clear) ==
                  BumpSale::closed, "no price or no scene, no sale");
        Check(merchant::BumpSaleWanted(BumpSale::blocked) && !merchant::BumpSaleWanted(BumpSale::closed), "the seller ranks first only with a sale open");
    }

    // Empty maps and a missing install fail with a reason.
    Hp1ActorVisualCensus empty;
    empty.status = hpvr::wand::Hp1ProfileStatus::ok;
    for (const auto& run : {PlayDevilsSnare(empty), PlayWizardCardSale(empty, 14), PlayWizardCardSale(empty, 16),
                            PlayMalfoyDuel(empty), PlayBroomLesson(empty, {})})
        Check(!run.won && !run.detail.empty() && run.broadcasts.empty(), "an empty map wins no controller: " + run.detail);
    Check(CensusFingerprint(arena) != CensusFingerprint(broken) && CensusFingerprint(arena) == CensusFingerprint(Arena()),
          "the proof cache key follows the census content");

    // Every dispatch step on maps 0-28 has a controller proof.
    const auto plugins = DefaultPlugins();
    for (const auto id : plugins.Maps()) {
        const auto* plugin = plugins.Find(id);
        if (plugin->tag_runtime) continue;
        for (const auto& step : plugin->route)
            if (step.kind == StepKind::dispatch)
                Check(plugin->ProvesDispatch(step.target), "map " + std::to_string(id) + " proves dispatch " + step.target);
    }
    Check(plugins.Find(2)->rooted_runtime_proofs.size() == 3 && plugins.Find(4)->runtime_proofs.size() == 2 &&
          plugins.Find(6)->runtime_proofs.contains("vinesdown") && plugins.Find(9)->runtime_proofs.contains("intro") &&
          plugins.Find(14)->runtime_proofs.contains("wizardcardcut") && plugins.Find(16)->runtime_proofs.contains("wizardcardcut"),
          "maps 2, 4, 6, 9, 14 and 16 register their controller proofs");
    std::cout << "PROOFS_PORTABLE=PASS\n";
}

Hp1ActorVisualCensus Load(const std::filesystem::path& root, unsigned id) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(FindQuestMap(id)->package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned census loads");
    return census;
}

void TestOwned(const std::filesystem::path& root) {
    std::string detail;
    {   // Map 2: intro, the MinHoopsToPass grade, exit; the every-hoop pilot is perfect.
        const auto census = Load(root, 2);
        const auto pass = PlayBroomLesson(census, root);
        std::cout << "PROOF map=2 " << pass.detail << '\n';
        Check(pass.won && pass.broadcasts == std::vector<std::string>{"intro", "pass", "exit"}, "broom referee: intro, pass, exit");
        const auto perfect = PlayBroomLesson(census, root, BroomPilot::every_hoop);
        std::cout << "PROOF map=2 " << perfect.detail << '\n';
        Check(perfect.won && perfect.broadcasts == std::vector<std::string>{"intro", "perfect", "exit"},
              "every hoop in time earns perfect");
        Check(!ControllerSent(pass, "redo", detail), "a passed lesson never sends redo");
        Check(!PlayBroomLesson(census, {}).won, "without the install the referee defaults are missing");
    }
    {   // Map 4: the duel on the owned rails.
        const auto census = Load(root, 4);
        const auto duel = PlayMalfoyDuel(census);
        std::cout << "PROOF map=4 " << duel.detail << '\n';
        Check(duel.won && duel.broadcasts == std::vector<std::string>{"malfoymus", "csdracolose"}, "owned duel tags");
    }
    {   // Map 6: the five owned snares; without them nothing relays VinesDown.
        const auto census = Load(root, 6);
        const auto snare = PlayDevilsSnare(census);
        std::cout << "PROOF map=6 " << snare.detail << '\n';
        Check(snare.won && snare.broadcasts == std::vector<std::string>{"vinesdown"}, "owned snare room relays VinesDown once");
        auto bare = census;
        std::erase_if(bare.actors, [](const auto& a) { return Lower(a.qualified_class_name) == "hog2.devilssnare"; });
        Check(bare.actors.size() < census.actors.size() && !PlayDevilsSnare(bare).won, "no plants, no VinesDown");
        // VinesDown only swings the tree branches: without a won fight the dispatch is refused and Star0
        // on TreeBranchTwo stays out of reach, while the exit (not behind the snare room) is still
        // reached.
        RunOptions options;
        options.necessity = false;
        options.game_root = root;
        const auto plugins = DefaultPlugins();
        const auto bare_run = RunMap(6, bare, plugins, options);
        const auto refused = [&](const SimResult& r, std::string_view target) {
            return std::ranges::any_of(r.trace, [&](const auto& t) { return t.step.target == target && !t.accepted; });
        };
        Check(refused(bare_run, "vinesdown") && refused(bare_run, "star0") && bare_run.stars == 4,
              "map 6 refuses VinesDown without a won snare fight, so Star0 is never reached");
    }
    {   // Map 4: a duel that cannot start blocks the route at the Malfoy broadcast.
        auto census = Load(root, 4);
        unsigned removed = 0;
        for (auto& a : census.actors)
            if (Lower(a.qualified_class_name) == "harrypotter.bossrailmove")
                removed += static_cast<unsigned>(std::erase_if(a.serialized_properties, [](const auto& p) {
                    return Lower(p.name) == "trigeventwhendefeated";
                }));
        Check(removed == 1 && !PlayMalfoyDuel(census).won, "a BossRailMove without its defeat event wins no duel");
        RunOptions options;
        options.necessity = false;
        const auto run = RunMap(4, census, DefaultPlugins(), options);
        Check(!run.passed && std::ranges::any_of(run.trace, [](const auto& t) {
                  return t.step.kind == StepKind::dispatch && t.step.target == "malfoymus" && !t.accepted;
              }), "map 4 does not reach its exit without a won duel");
    }
    {   // Map 9: the referee's intro.
        const auto census = Load(root, 9);
        const auto chase = ProveRemChase(census);
        Check(chase.proof.passed && chase.intro_from_referee, "RemembrallReferee GameIntro runs CutScene0 (tag intro)");
        RemChaseProofOptions skip;
        skip.skip_intro = true;
        Check(!ProveRemChase(census, skip).intro_from_referee, "the forced skip-intro cues do not prove the intro broadcast");
        const auto plugins = DefaultPlugins();
        const auto& proof = plugins.Find(9)->runtime_proofs.at("intro");
        Check(proof(census, "intro", detail) && !proof(census, "win", detail), "map 9 intro proof is tag-exact");
    }
    for (const unsigned id : {14U, 16U}) {  // Fred's card sale.
        const auto census = Load(root, id);
        const auto sale = PlayWizardCardSale(census, id);
        std::cout << "PROOF map=" << id << ' ' << sale.detail << '\n';
        Check(sale.won && sale.broadcasts == std::vector<std::string>{"wizardcardcut"}, "Fred's bump starts WizardCardCut");
        auto no_fred = census;
        for (auto& a : no_fred.actors)
            std::erase_if(a.serialized_properties, [](const auto& p) { return Lower(p.name) == "merchant"; });
        Check(!PlayWizardCardSale(no_fred, id).won, "no merchant, no sale");
    }
    std::cout << "PROOFS_OWNED=PASS maps=2,4,6,9,14,16\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPortable();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_PROOFS_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_PROOFS_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
