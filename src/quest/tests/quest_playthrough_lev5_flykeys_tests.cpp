// Map 26 Lev5_FlyKeys in the headless playthrough simulator.
//
// Portable: a synthetic three-scene chapter with the Lev5_FlyKeys tags and
// chain lines runs the plug-in route to the Lev5_chess exit; the referee
// gates refuse Win before the intro released the referee; the Fail loop
// (CutScene1, bPlayOnce False) never reaches an exit.
// Owned (argv[1] or HPVR_TEST_HP1_DATA_ROOT): the retail map reaches
// lev5_chess on the authored route and in the explorer; then the real controller (flykeys::Game
// on ParseMetadata of the owned map) is played by an ideal broom player, with every cutscene
// `Trigger` routed the way the Android runtime routes it (FlyKeysCutsceneTrigger first, the
// map-event graph otherwise). The run must go Intro -> GamePlay -> Catch -> Won -> Win cutscene
// -> Exitdoors open -> ChangeLevel lev5_chess, both with the hand catch and with the button-only
// bar, and after a death the Fail loop must restart the map so that the second attempt still
// exits.

#include "hpvr/quest_flykeys.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_lev5_flykeys.h"
#include "hpvr/quest_playthrough_sim.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

using namespace hpvr::quest::playthrough;
namespace flykeys = hpvr::quest::flykeys;
using hpvr::wand::Hp1ActorVisual;
using hpvr::wand::Hp1ActorVisualCensus;
using hpvr::wand::Hp1ClassDefaultProperty;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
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
Hp1ActorVisual Scene(std::int32_t ref, std::string object, std::string tag, std::vector<std::vector<std::string>> tracks) {
    Hp1ActorVisual a;
    a.actor_reference = ref;
    a.qualified_class_name = "HPBase.CutScene";
    a.object_name = std::move(object);
    a.tag = std::move(tag);
    a.tag_serialized = true;
    a.serialized_properties.push_back(Flag("bTouchStarts", false));
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        a.serialized_properties.push_back(CastSlot(static_cast<std::int64_t>(t), 900 + static_cast<std::int32_t>(t)));
        for (std::size_t i = 0; i < tracks[t].size(); ++i)
            a.serialized_properties.push_back(Text("Cast" + std::to_string(t) + "Script", tracks[t][i],
                i == 0 ? -1 : static_cast<std::int64_t>(i)));
    }
    return a;
}

// The three Lev5_FlyKeys scenes with the lines the chain depends on
// (owned dump `--dump 26`). Mixed-case cues are
// authored that way (talk/Talk, up/Up/UP, cuttobroom/CutToBroom).
Hp1ActorVisualCensus ChapterCensus(bool intro_releases_referee = true) {
    auto fail = Scene(790, "CutScene1", "Fail",
        {{"Capture", "Sleep 6", "Trigger GameReferee", "Release"}, {"Capture", "Sleep 6", "Release"}});
    fail.serialized_properties.push_back(Flag("bPlayOnce", false));
    Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    census.actors = {
        fail,
        Scene(347, "CutScene0", "Intro",
              {{"capture", "trigger CamMover", "Trigger StartMusic", "waitfor CutToBroom", "waitfor up", "waitfor CutDone",
                "release", intro_releases_referee ? "Trigger GameReferee" : "Sleep 1"},
               {"waitfor Talk", "Talk ron_new_3", "cue CutToBroom", "Talk 145Herm_RonKeys1", "cue up", "waitfor CutDone"},
               {"capture", "cue talk", "waitfor cuttobroom", "waitfor up", "Cue Up", "cue cammove", "sleep 3", "cue CutDone",
                "release"},
               {"Waitfor UP", "Sleep 0.2", "Say harry_503"}}),
        Scene(828, "CutScene4", "Win",
              {{"Capture", "Waitfor OpenDoors", "Sleep 2.0", "Trigger ExitDoors", "Waitfor HarryEntrance", "Cue CutEnd",
                "ChangeLevel Lev5_chess", "Release"},
               {"Sleep 2.0", "Capture", "Cue OpenDoors", "Waitfor HarryEntrance", "Waitfor CutEnd", "Release"},
               {"Talk 145Herm_Ron6", "Cue Leave"},
               {"Waitfor Leave", "Cue HarryEntrance"}}),
    };
    return census;
}

bool Contains(const std::vector<std::string>& list, std::string_view needle) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(needle) != std::string::npos; });
}

void TestPortable() {
    auto plugin = Lev5FlyKeysPlugin();
    // The referee broadcasts carry runtime proofs that play
    // the real flykeys::Game from the census; the synthetic chapter has no referee,
    // so the proofs refuse it. The graph checks below run without them.
    Check(plugin.runtime_proofs.contains("win") && plugin.runtime_proofs.contains("intro"), "map 26 proves both referee broadcasts");
    {
        RunOptions quick;
        quick.necessity = false;
        const auto refused = RunRoute(26, ChapterCensus(), plugin, quick);
        Check(!refused.passed && Contains(refused.warnings, "runtime proof for intro failed"),
              "a chapter without the referee's controller data cannot broadcast its win");
    }
    plugin.runtime_proofs.clear();
    Check(plugin.map_id == 26 && plugin.route.size() == 2, "map 26 route: two referee broadcasts");
    Check(FindCampaignRow(26) && FindCampaignRow(26)->next_stem == "lev5_chess", "campaign row 26 exits to lev5_chess");
    Check(FindCampaignRow(26)->next_stem == flykeys::kFlyKeysNextStem, "the controller's next stem matches the campaign row");
    Check(MapSpells(26).empty(), "map 26 offers no spell");
    const auto plugins = DefaultPlugins();
    Check(plugins.Find(26) && plugins.Find(26)->name == "Lev5_FlyKeys", "map 26 plug-in is registered");

    const auto census = ChapterCensus();
    const auto result = RunRoute(26, census, plugin);
    Check(result.passed && result.exit.stem == "lev5_chess" && result.exit.source == "cutscene4 ChangeLevel",
          "synthetic FlyKeys chapter reaches lev5_chess through CutScene4");
    Check(result.cutscenes_run == 2, "Intro and Win run, Fail does not");
    Check(Contains(result.required_steps, "dispatch intro") && Contains(result.required_steps, "dispatch win"),
          "both referee broadcasts are required (Win is gated on the intro's Trigger GameReferee)");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "both broadcasts are accepted");

    // An intro that never sends Trigger GameReferee leaves the referee in
    // GameIntro3: the gate refuses Win and the blocker names CutScene4.
    const auto broken = RunRoute(26, ChapterCensus(false), plugin);
    Check(!broken.passed && Contains(broken.warnings, "needs tag:gamereferee"), "no GameReferee, no Win broadcast");
    Check(!broken.blockers.empty() && broken.blockers.front().exit == "cutscene4 (ChangeLevel)", "blocker is the Win exit");

    // The Fail loop: CutScene1 replays (bPlayOnce False), sends GameReferee
    // and never changes level.
    Session session;
    Check(session.Load(26, census), "session loads");
    session.SetGates(plugin.gates);
    session.StartLevel();
    Check(session.cutscenes_run() == 0, "no FlyKeys scene plays on level load (the referee starts the intro)");
    Check(!session.Apply({StepKind::dispatch, "fail", {}, 0, {}}), "Fail is refused before GamePlay");
    Check(session.Apply({StepKind::dispatch, "intro", {}, 0, {}}) && session.Seen("tag:gamereferee"), "intro releases the referee");
    Check(session.Apply({StepKind::dispatch, "fail", {}, 0, {}}) && session.cutscenes_run() == 2, "the Fail scene plays");
    // A replay changes nothing new (so Apply reports no progress), but it plays.
    (void)session.Apply({StepKind::dispatch, "fail", {}, 0, {}});
    Check(session.cutscenes_run() == 3 && !session.exit().reached, "two Fail loops reach no exit");
    // Without a level reload the once-only intro cannot replay: RestartGame
    // must restore the graph (RestartFlyKeys restores the initial checkpoint).
    (void)session.Apply({StepKind::dispatch, "intro", {}, 0, {}});
    Check(session.cutscenes_run() == 3, "CutScene0 (bPlayOnce) does not replay without a graph restore");
}

// ----------------------------------------------------------------- owned ---

struct Driven {
    bool exited{}, restarted{}, died{};
    std::string stem;
    std::vector<std::string> broadcasts;  // TriggerEvent tags the referee sent, in order
    std::vector<std::string> intro_triggers, win_triggers, fail_triggers;
    float play_started{-1}, catch_started{-1}, caught{-1}, win_scene{-1};
    unsigned chimes{}, catch_misses{}, catch_failures{}, hits{}, brushes{}, launches{};
    int health{};
};

const CutsceneScript& SceneByTag(const std::vector<CutsceneScript>& scripts, std::string_view tag) {
    const auto found = std::ranges::find(scripts, std::string(tag), &CutsceneScript::tag);
    if (found == scripts.end()) throw std::runtime_error("no cutscene tagged " + std::string(tag));
    return *found;
}

enum class Player { ideal_hand, ideal_button, crash };

// Plays one map attempt. `session` stands for the scene's map-event graph
// (movers, music); cutscenes are started by the referee events the way
// AdvanceFlyKeys starts them (StartBroomScene), and their Trigger lines go
// to flykeys::OnCutsceneTrigger first, then to the graph (quest_scene.cpp
// cutscene `trigger` op on map 26).
Driven Play(const flykeys::Metadata& m, const std::vector<CutsceneScript>& scripts, Session& session,
            const flykeys::Point& start, Player player, std::uint32_t seed, float intro_seconds = 25) {
    using namespace flykeys::runtime_detail;
    Driven out;
    auto meta = m;
    meta.tuning.hand_grab = player != Player::ideal_button;
    auto game = flykeys::StartGame(meta, seed);
    auto harry = start;
    flykeys::Point velocity{};
    flykeys::Point catch_forward{1, 0, 0};
    std::optional<float> intro_at;
    auto play_scene = [&](std::string_view tag, std::vector<std::string>& log) {
        const auto run = RunCutscene(SceneByTag(scripts, tag), [&](std::string_view trigger) {
            log.emplace_back(trigger);
            if (!flykeys::OnCutsceneTrigger(game, meta, trigger))
                (void)session.Apply({StepKind::dispatch, std::string(trigger), {}, 0, "cutscene Trigger -> map events"});
        });
        Check(run.completed && run.stuck_waits.empty(), "owned: cutscene " + std::string(tag) + " runs to its end");
        if (!run.change_level.empty()) { out.exited = true; out.stem = run.change_level; }
    };
    const float dt = 1.0F / 72.0F;
    for (unsigned frame = 0; frame < 72U * 900U && !out.exited && !out.restarted; ++frame) {
        flykeys::Input in;
        const bool play = game.phase == flykeys::Phase::Play;
        if (play && player != Player::crash) {
            // Ideal broom pilot: boost toward the referee's test point
            // (tracking offset behind the key along Harry's heading).
            const auto to = Sub(game.key_path_location, harry);
            const float d = Length(to);
            const auto dir = d > 1 ? Scale(to, 1.0F / d) : game.key_forward;
            const float offset = meta.tuning.tracking_offset * (1.0F - flykeys::Progress01(game));
            auto move = Sub(Sub(game.key_path_location, Scale(dir, offset)), harry);
            const float limit = flykeys::HarrySpeed(game, meta, true) * dt;
            if (Length(move) > limit) move = Scale(Normalize(move), limit);
            harry = Add(harry, move);
            velocity = Scale(move, 1.0F / dt);
        } else {
            velocity = {};
        }
        in.harry_location = harry;
        in.harry_velocity = velocity;
        in.head_location = Add(harry, flykeys::Point{0, 0, 40});
        if (game.phase == flykeys::Phase::Catch) {
            in.head_forward = catch_forward;
        } else {
            const auto look = Sub(game.key_location, in.head_location);
            in.head_forward = Length(look) > 1 ? Normalize(look) : flykeys::Point{1, 0, 0};
            catch_forward = in.head_forward;
        }
        if (player == Player::crash && play) { in.wall_hit = true; in.wall_hit_speed = 4000; }
        // The catch: grab only while the icon is inside the zone and moving
        // within it (so the icon cannot leave the zone during this tick), with
        // the hand where the key is presented.
        const bool zone = game.phase == flykeys::Phase::Catch && game.present_weight >= 1 &&
                          game.catch_bar < meta.tuning.catch_zone && game.catch_aim < meta.tuning.catch_zone;
        if (player == Player::ideal_hand) {
            in.hands[0].valid = true;
            in.hands[0].location = Add(in.head_location, Scale(Normalize(in.head_forward), meta.tuning.present_near));
            in.hands[0].grab_pressed = zone;
        } else if (player == Player::ideal_button) {
            in.action_pressed = zone;
        }
        flykeys::Advance(game, meta, in, dt);
        if (intro_at && game.level_time >= *intro_at) {
            intro_at.reset();
            play_scene("intro", out.intro_triggers);
        }
        for (const auto& e : flykeys::TakeEvents(game)) {
            switch (e.kind) {
            case flykeys::EventKind::PlayIntroScene:
                out.broadcasts.emplace_back("intro");
                // The intro takes about intro_seconds before its camera track
                // reaches `Trigger GameReferee`.
                intro_at = game.level_time + intro_seconds;
                break;
            case flykeys::EventKind::PlayStarted: out.play_started = game.level_time; break;
            case flykeys::EventKind::ProgressChime: ++out.chimes; break;
            case flykeys::EventKind::CatchStarted: out.catch_started = game.level_time; break;
            case flykeys::EventKind::CatchMissed: ++out.catch_misses; break;
            case flykeys::EventKind::CatchFailed: ++out.catch_failures; break;
            case flykeys::EventKind::KeyCaught: out.caught = game.level_time; break;
            case flykeys::EventKind::AngryKeyHit: ++out.hits; break;
            case flykeys::EventKind::AngryKeyBrushed: ++out.brushes; break;
            case flykeys::EventKind::AngryKeyLaunched: ++out.launches; break;
            case flykeys::EventKind::HarryDied: out.died = true; break;
            case flykeys::EventKind::PlayWinScene:
                out.broadcasts.emplace_back("win");
                out.win_scene = game.level_time;
                play_scene("win", out.win_triggers);
                break;
            case flykeys::EventKind::PlayFailScene:
                // AdvanceFlyKeys: TriggerEvent('Fail') reaches MusicEvent1 through
                // the graph, and CutScene1 is started by the runtime.
                out.broadcasts.emplace_back("fail");
                (void)session.Apply({StepKind::dispatch, "fail", {}, 0, "GameLost TriggerEvent('Fail')"});
                play_scene("fail", out.fail_triggers);
                break;
            case flykeys::EventKind::RestartMap: out.restarted = true; break;
            default: break;
            }
        }
    }
    out.health = game.health;
    return out;
}

void CheckWin(const Driven& run, const Session& session, const std::string& label) {
    Check(run.broadcasts == std::vector<std::string>{"intro", "win"}, label + ": the referee sends Intro then Win");
    Check(run.intro_triggers == std::vector<std::string>{"cammover", "startmusic", "gamereferee"},
          label + ": CutScene0 sends CamMover, StartMusic, GameReferee");
    Check(run.play_started > 0 && run.catch_started > run.play_started && run.caught >= run.catch_started,
          label + ": GamePlay -> GameCatch -> caught");
    Check(run.chimes == 15, label + ": all 15 progress chimes");
    Check(run.catch_failures == 0 && run.catch_misses == 0, label + ": the ideal player never misses");
    Check(std::abs(run.win_scene - run.caught - 3.0F) < .05F, label + ": GameWon waits 3 s before Win");
    Check(!run.died && run.health > 0, label + ": the ideal player survives");
    Check(run.win_triggers == std::vector<std::string>{"exitdoors"}, label + ": CutScene4 sends ExitDoors");
    Check(session.Seen("mover:mover0") && session.Seen("mover:mover1"), label + ": ExitDoors opens Mover0 and Mover1");
    Check(session.Seen("mover:mover28"), label + ": CamMover runs the intro crane");
    Check(run.exited && run.stem == "lev5_chess" && run.stem == FindCampaignRow(26)->next_stem,
          label + ": CutScene4 ChangeLevel reaches lev5_chess");
}

void TestOwned(const std::filesystem::path& root) {
    const auto& row = *FindCampaignRow(26);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row.package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev5_FlyKeys loads: " + census.error);
    const auto plugins = DefaultPlugins();
    const auto result = RunMap(26, census, plugins);
    std::cout << "OWNED_SIM map=26 exit=" << result.exit.stem << " via=" << result.exit.source << " steps=" << result.trace.size()
              << " cutscenes=" << result.cutscenes_run << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == row.next_stem, "owned map 26 reaches lev5_chess");
    Check(result.exit.source == "cutscene4 ChangeLevel", "owned exit is CutScene4 (Win) ChangeLevel");
    Check(result.cutscenes_run == 2 && result.warnings.empty(), "owned: Intro and Win play with no stuck WAITFOR");
    Check(Contains(result.required_steps, "dispatch intro") && Contains(result.required_steps, "dispatch win"),
          "owned: both referee broadcasts are required");
    const auto explored = Explore(26, census, {}, plugins.Find(26));
    Check(explored.passed && explored.exit.stem == "lev5_chess", "owned: the explorer also reaches lev5_chess");

    const auto scripts = LoadCutsceneScripts(census);
    Check(scripts.size() == 3 && std::ranges::none_of(scripts, &CutsceneScript::play_on_load),
          "owned: three scenes, none starts on level load");
    const auto meta = flykeys::ParseMetadata(census);
    Check(meta.valid, "owned: flykeys metadata: " + meta.error);
    Check(meta.intro_scene == SceneByTag(scripts, "intro").actor_reference &&
          meta.win_scene == SceneByTag(scripts, "win").actor_reference &&
          meta.fail_scene == SceneByTag(scripts, "fail").actor_reference, "owned: the controller's scene roles match the sim");
    flykeys::Point start{};
    bool have_start = false;
    for (const auto& a : census.actors)
        if (flykeys::detail::Fold(a.qualified_class_name) == "engine.playerstart") {
            start = flykeys::detail::Location(a);
            have_start = true;
        }
    Check(have_start, "owned: PlayerStart");

    // Hand catch (the default VR catch).
    {
        Session session;
        Check(session.Load(26, census), "owned: session loads");
        session.StartLevel();
        const auto run = Play(meta, scripts, session, start, Player::ideal_hand, 7);
        CheckWin(run, session, "owned hand catch");
        std::cout << "OWNED_SIM_GAME map=26 catch=hand play_at=" << run.play_started << "s catch_at=" << run.catch_started
                  << "s caught_at=" << run.caught << "s health=" << run.health << " angry_hits=" << run.hits
                  << " launches=" << run.launches << " brushes=" << run.brushes << " exit=" << run.stem << '\n';
    }
    // Button-only bar (no tracked hands: the confirm button is the catch).
    {
        Session session;
        Check(session.Load(26, census), "owned: session loads (button)");
        session.StartLevel();
        const auto run = Play(meta, scripts, session, start, Player::ideal_button, 11);
        CheckWin(run, session, "owned button catch");
        std::cout << "OWNED_SIM_GAME map=26 catch=button caught_at=" << run.caught << "s exit=" << run.stem << '\n';
    }
    // Death -> Fail -> RestartGame -> a second attempt still exits.
    {
        Session session;
        Check(session.Load(26, census), "owned: session loads (fail)");
        session.StartLevel();
        const auto lost = Play(meta, scripts, session, start, Player::crash, 3);
        Check(lost.died && lost.broadcasts == std::vector<std::string>{"intro", "fail"}, "owned fail: Harry dies, the referee sends Fail");
        Check(lost.fail_triggers == std::vector<std::string>{"gamereferee"} && lost.restarted,
              "owned fail: CutScene1's Trigger GameReferee restarts the map");
        Check(!lost.exited && !session.exit().reached, "owned fail: no exit on the Fail loop");
        // RestartFlyKeys restores the initial graph checkpoint: a fresh session.
        Session restored;
        Check(restored.Load(26, census), "owned restart: restored graph loads");
        restored.StartLevel();
        const auto again = Play(meta, scripts, restored, start, Player::ideal_hand, 5);
        CheckWin(again, restored, "owned restart");
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPortable();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_LEV5_FLYKEYS_TESTS=PASS checks=" << checks << (root.empty() ? " (portable)" : " (owned)") << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_LEV5_FLYKEYS_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
