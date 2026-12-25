// Map 21 Lev3_Quid2 in the headless playthrough simulator.
//
// Portable: a synthetic five-scene chapter with the Lev3_Quid2 flags and
// chain lines runs the plug-in route to the Lev4_Sneak exit; the referee gates; the Story
// controller accepts the order the event graph starts the scenes in. Owned (argv[1] or
// HPVR_TEST_HP1_DATA_ROOT): the retail map reaches lev4_sneak on the authored route; the Story
// controller follows the sim's scene order to the same exit; the real Quidditch Match, fed
// CutScene0's triggers in the order the sim's interpreter executes them, is won by an ideal
// player, and every TriggerEvent it sends, applied to the sim session, starts only the outro and
// leads to the exit.

#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_lev3_quid2.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_quid2_story.h"
#include "hpvr/quest_quid_match.h"
#include "hpvr/quest_quid_metadata.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest::playthrough;
namespace quid = hpvr::quest::quidditch;
namespace quid2 = hpvr::quest::quidditch::quid2;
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

// The five Lev3_Quid2 scenes with the lines the chain depends on
// (owned dump `--dump 21`).
Hp1ActorVisualCensus ChapterCensus(bool intro_triggers_match = true) {
    auto intro = Scene(477, "CutScene3", "Intro",
        {{"Capture", "Waitfor GotoCam2", "Cue GoneToCam2", "FadeOut 1"},
         {"Talk storybook_new_23", "Cue GotoCam2", "Cue Done", intro_triggers_match ? "Trigger QuidIntro" : "Sleep 1"}});
    intro.serialized_properties.push_back(Flag("bLevelLoadStarts", true));
    intro.serialized_properties.push_back(Flag("bTriggerStarts", false));
    intro.serialized_properties.push_back(Flag("bDelayLevelFadeIn", true));
    Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    census.actors = {
        Scene(442, "CutScene0", "QuidIntro",
              {{"Sleep 1.0", "Trigger GameReferee", "Trigger Bludger", "Release", "Cue Done"},
               {"Capture", "Animate broomup", "Release", "Trigger GameReferee"},
               {"Trigger FanFareMusic", "Waitfor Done", "Trigger Snitch", "Trigger QuidSilence", "Trigger GameReferee",
                "Trigger QuidChaseMusic"}}),
        Scene(447, "CutScene1", "End",
              {{"Capture", "Sleep 4.0", "FadeOut 3.0", "Cue Done"},
               {"Talk Storybook_new_6", "Waitfor Done", "Trigger HagridHutCut", "None ChangeLevel Lev4_Sneak"}}),
        Scene(444, "CutScene2", "HagridHutCut",
              {{"Capture", "FadeIn 2.0", "Waitfor OkHagrid", "Waitfor Done", "FadeOut 2.0", "Trigger CommonRoomCut"},
               {"Sleep 1.0", "Talk Storybook17", "Cue OkHagrid", "Talk Storybook18", "Cue Done"}}),
        intro,
        Scene(888, "CutScene4", "CommonRoomCut",
              {{"Capture", "Waitfor Invis", "FadeOut 0.5", "Waitfor Done", "FadeOut 2.0"},
               {"Talk Storybook_new_12", "Cue Invis", "Talk Storybook_new_13", "Cue Done", "Sleep 2.5",
                "ChangeLevel Lev4_Sneak"}}),
    };
    return census;
}

bool Contains(const std::vector<std::string>& list, std::string_view needle) {
    return std::ranges::any_of(list, [&](const auto& s) { return s.find(needle) != std::string::npos; });
}

// The Story controller must accept every scene in the order the event graph started it, and the
// exit the sim reached.
void CheckStoryFollows(const Hp1ActorVisualCensus& census, const SimResult& result, const char* label) {
    const auto chapter = quid2::BuildChapter(census);
    Check(chapter.valid, std::string(label) + ": chapter valid: " + chapter.error);
    const std::vector<std::int32_t> expected{chapter.storybook_intro, chapter.match_intro, chapter.outro,
                                             chapter.hagrid_hut, chapter.common_room};
    Check(result.scene_order == expected, std::string(label) + ": the graph plays Intro, QuidIntro, End, HagridHutCut, CommonRoomCut once each");
    quid2::Story story(&chapter);
    Check(story.Begin(false) == result.scene_order.front(), std::string(label) + ": the story starts the level-load scene the sim played");
    double t = 25;
    for (std::size_t i = 1; i < result.scene_order.size(); ++i) {
        const auto ref = result.scene_order[i];
        Check(story.RequestScene(ref, t), std::string(label) + ": the story accepts graph scene #" + std::to_string(ref));
        if (ref == chapter.match_intro) story.SceneFinished(ref);  // CutScene0 ends with the referee in GamePlay.
        t += 30;
    }
    Check(story.phase() == quid2::Phase::CommonRoom, std::string(label) + ": story ends in the common room");
    Check(story.SceneForEvent("Intro") == 0, std::string(label) + ": the referee's Intro starts no scene in the story either");
    const auto stem = story.ChangeLevel(result.exit.stem);
    Check(stem && *stem == result.exit.stem && *stem == "lev4_sneak", std::string(label) + ": story travels to the sim's exit");
}

void TestPortable() {
    auto plugin = Lev3Quid2Plugin();
    // The referee broadcasts carry runtime proofs that play
    // the real quidditch::Match from the census; the synthetic chapter has no referee,
    // so the proofs refuse it. The graph checks below run without them.
    Check(plugin.runtime_proofs.contains("end") && plugin.runtime_proofs.contains("intro"), "map 21 proves both referee broadcasts");
    {
        RunOptions quick;
        quick.necessity = false;
        const auto refused = RunRoute(21, ChapterCensus(), plugin, quick);
        Check(!refused.passed && Contains(refused.warnings, "runtime proof for intro failed"),
              "a chapter without the referee's controller data cannot broadcast its win");
    }
    plugin.runtime_proofs.clear();
    Check(plugin.map_id == 21 && plugin.route.size() == 2, "map 21 route: two referee broadcasts");
    Check(FindCampaignRow(21) && FindCampaignRow(21)->next_stem == "lev4_sneak", "campaign row 21 exits to lev4_sneak");
    const auto plugins = DefaultPlugins();
    Check(plugins.Find(21) && plugins.Find(21)->name == "Lev3_Quid2", "map 21 plug-in is registered");

    const auto census = ChapterCensus();
    const auto result = RunRoute(21, census, plugin);
    Check(result.passed && result.exit.stem == "lev4_sneak" && result.exit.source == "cutscene4 ChangeLevel",
          "synthetic Quid2 chapter reaches lev4_sneak through CutScene4");
    Check(result.cutscenes_run == 5, "five scenes run, the storybook only once");
    Check(Contains(result.required_steps, "dispatch end") && Contains(result.optional_steps, "dispatch intro"),
          "End is required; the referee's Intro changes nothing on the path");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "both broadcasts are accepted");
    CheckStoryFollows(census, result, "synthetic");

    // Without the storybook's Trigger QuidIntro the referee never exists and
    // cannot broadcast: the gates refuse both steps, and the blocker names CutScene4.
    const auto broken = RunRoute(21, ChapterCensus(false), plugin);
    Check(!broken.passed && Contains(broken.warnings, "behind a gate: needs tag:gamereferee"),
          "no QuidIntro, no referee broadcasts");
    Check(!broken.blockers.empty() && broken.blockers.front().exit == "cutscene4 (ChangeLevel)", "blocker is the CommonRoomCut exit");

    // A session that only replays the referee's Intro never restarts the storybook.
    Session session;
    Check(session.Load(21, census), "session loads");
    session.SetGates(plugin.gates);
    session.StartLevel();
    const auto played = session.cutscenes_run();
    Check(played == 2, "level load plays the storybook and the match intro");
    (void)session.Apply({StepKind::dispatch, "intro", {}, 0, {}});
    Check(session.cutscenes_run() == played && !session.exit().reached, "Intro (bTriggerStarts=False) replays nothing");
}

bool Has(const std::vector<quid::MatchEvent>& events, quid::MatchEventKind kind, std::string_view name = {}) {
    return std::ranges::any_of(events, [&](const auto& e) { return e.kind == kind && (name.empty() || e.name == name); });
}

void TestOwned(const std::filesystem::path& root) {
    const auto& row = *FindCampaignRow(21);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row.package_path));
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_Quid2 loads: " + census.error);
    const auto plugins = DefaultPlugins();
    const auto result = RunMap(21, census, plugins);
    std::cout << "OWNED_SIM map=21 exit=" << result.exit.stem << " via=" << result.exit.source << " steps=" << result.trace.size()
              << " cutscenes=" << result.cutscenes_run << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
    for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
    for (const auto& w : result.warnings) std::cout << "  WARNING " << w << '\n';
    Check(result.mode == "route" && result.passed && result.exit.stem == row.next_stem, "owned map 21 reaches lev4_sneak");
    Check(result.exit.source == "cutscene4 ChangeLevel", "owned exit is CutScene4 (CommonRoomCut) ChangeLevel");
    Check(result.cutscenes_run == 5, "owned: five scenes, the storybook only once");
    Check(Contains(result.required_steps, "dispatch end") && Contains(result.optional_steps, "dispatch intro"),
          "owned: End is graph-required, Intro is not");
    Check(std::ranges::all_of(result.trace, [](const auto& t) { return t.accepted; }), "owned: both broadcasts accepted");
    CheckStoryFollows(census, result, "owned");

    // CutScene0 sends the match triggers in this order in the sim's cue/WAITFOR
    // interpreter: referee #3 comes after #2.
    const auto scripts = LoadCutsceneScripts(census);
    const auto match_intro = std::ranges::find(scripts, std::string("quidintro"), &CutsceneScript::tag);
    Check(match_intro != scripts.end(), "owned: CutScene0 script");
    std::vector<std::string> match_triggers;
    for (const auto& tag : RunCutscene(*match_intro).triggers)
        if (tag == "gamereferee" || tag == "snitch" || tag == "bludger") match_triggers.push_back(tag);
    Check(match_triggers == std::vector<std::string>{"gamereferee", "bludger", "gamereferee", "snitch", "gamereferee"},
          "owned: CutScene0 trigger order #1, Bludger, #2, Snitch, #3");

    // The real match. Triggers are delivered at the CutScene0 cue estimates of the owned Quidditch
    // test, in the sim's order.
    const auto meta = quid::LoadQuidMetadata(root, census, true);
    Check(meta.valid, "owned: quidditch metadata: " + meta.error);
    quid::MatchOptions options;
    options.seed = 11;
    quid::Match match(meta, [](std::string_view) { return 2.0F; }, options);
    std::vector<quid::MatchEvent> events = match.Begin();
    const double at[] = {2, 7, 7.1, 15, 20};
    const double intro_start = 25;
    std::size_t next = 0;
    std::vector<std::string> trigger_events;
    bool ended = false, league = false, lost = false;
    quid::MatchInput input;
    input.delta_seconds = 1.0F / 72.0F;
    while (match.level_time() < 900 && !ended) {
        while (next < match_triggers.size() && match.level_time() >= intro_start + at[next]) {
            auto more = match.OnEvent(match_triggers[next++]);
            events.insert(events.end(), more.begin(), more.end());
        }
        const auto to = quid::Sub(match.snitch().position(), match.harry_position());
        input.head_position = match.harry_position();
        input.head_forward = quid::Normalize(to);
        input.aim_forward = input.head_forward;
        input.boost = quid::Length(to) > 200;
        input.brake = quid::Length(to) < 100;
        input.palm_valid = true;
        input.palm_position = match.snitch_render_position();
        input.grab_pressed = match.referee().state() == quid::RefereeState::Catch && match.catch_bar().target < 40;
        auto tick = match.Tick(input);
        events.insert(events.end(), tick.begin(), tick.end());
        league = league || Has(events, quid::MatchEventKind::FinishLeagueGame);
        lost = lost || Has(events, quid::MatchEventKind::RestartMatch);
        for (const auto& e : events)
            if (e.kind == quid::MatchEventKind::TriggerEvent) {
                trigger_events.push_back(quid::Fold(e.name));
                ended = ended || quid::Fold(e.name) == "end";
            }
        events.clear();
    }
    Check(!league, "owned: PM_Auto resolves to story mode (no league finish)");
    Check(!lost, "owned: the ideal player does not lose");
    Check(ended, "owned: the real match is won and the referee sends End");
    Check(std::ranges::find(trigger_events, "intro") != trigger_events.end(), "owned: the referee sends Intro in GameIntro");

    // Replay the run with the match's own TriggerEvents in place of the
    // plug-in's assumed broadcasts.
    MapPlugin runtime = Lev3Quid2Plugin();
    runtime.route.clear();
    for (const auto& tag : trigger_events)
        runtime.route.push_back({StepKind::dispatch, tag, {}, 0, "QuidditchReferee TriggerEvent"});
    RunOptions no_necessity;
    no_necessity.necessity = false;
    const auto driven = RunRoute(21, census, runtime, no_necessity);
    Check(driven.passed && driven.exit.stem == "lev4_sneak", "owned: the match's TriggerEvents drive the chapter to lev4_sneak");
    Check(driven.cutscenes_run == 5, "owned: no referee event replays a scene");
    // VR restart after GameLost (quest_quidditch_runtime.inl StartQuidditchIntro(true)):
    // the graph is restored to its level-load state and the Story restarts at
    // CutScene0, skipping the storybook. A fresh session stands for the restored
    // graph; QuidIntro starts CutScene0 as the story's restart does.
    {
        const auto chapter = quid2::BuildChapter(census);
        quid2::Story story(&chapter);
        (void)story.Begin(false);
        Check(story.RequestScene(chapter.match_intro, 25), "owned restart: first match intro");
        story.SceneFinished(chapter.match_intro);
        Check(story.Begin(true) == chapter.match_intro && story.restart_level_time() == 25,
              "owned restart: the story restarts at CutScene0 and resumes the level time");
        Session restored;
        Check(restored.Load(21, census), "owned restart: restored graph loads");
        restored.SetGates(Lev3Quid2Plugin().gates);
        Check(restored.Apply({StepKind::dispatch, "quidintro", {}, 0, "restart plays CutScene0"}) &&
              restored.scene_order() == std::vector<std::int32_t>{chapter.match_intro},
              "owned restart: CutScene0 replays without the storybook");
        story.SceneFinished(chapter.match_intro);
        Check(restored.Apply({StepKind::dispatch, "end", {}, 0, "restarted match won"}) && restored.exit().reached &&
              restored.exit().stem == "lev4_sneak", "owned restart: the restarted match still reaches lev4_sneak");
        const auto& order = restored.scene_order();
        for (std::size_t i = 1; i < order.size(); ++i)
            Check(story.RequestScene(order[i], 300 + 30.0 * static_cast<double>(i)), "owned restart: story accepts the post-match scenes");
        Check(story.ChangeLevel(restored.exit().stem).has_value(), "owned restart: story travels after a restart");
    }
    std::string sent;
    for (const auto& tag : trigger_events) sent += (sent.empty() ? "" : ",") + tag;
    std::cout << "OWNED_SIM_MATCH map=21 won_at=" << match.level_time() << "s referee_events=" << sent
              << " exit=" << driven.exit.stem << '\n';
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestPortable();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) TestOwned(root);
        std::cout << "PLAYTHROUGH_LEV3_QUID2_TESTS=PASS checks=" << checks << (root.empty() ? " (portable)" : " (owned)") << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PLAYTHROUGH_LEV3_QUID2_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
