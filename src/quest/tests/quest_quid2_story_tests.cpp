// Lev3_Quid2 story chapter, Quid2 match parameters and the owned
// Lev3_Quid2 match (optional argv[1] = owned install root).

#include "quest_quid_test_support.h"
#include "hpvr/quest_quid2_story.h"
#include "hpvr/quest_quid_bridge.h"

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace hpvr::quest::quidditch;
using namespace hpvr::quest::quidditch::quid2;
using quid_test::Check;

namespace {

void Script(hpvr::wand::Hp1ActorVisual& scene, int cast, std::initializer_list<const char*> lines) {
    int index = 0;
    for (const char* line : lines) {
        auto p = quid_test::Name("Cast" + std::to_string(cast) + "Script", line, index == 0 ? -1 : index);
        p.kind = 13; // StrProperty
        scene.serialized_properties.push_back(p);
        ++index;
    }
}

hpvr::wand::Hp1ActorVisual& Scene(quid_test::CensusBuilder& b, const char* object, const char* tag) {
    auto& scene = b.Add("HPBase.CutScene", object);
    scene.tag = tag; scene.tag_serialized = true;
    scene.serialized_properties.push_back(quid_test::Bool("bTouchStarts", false));
    return scene;
}

// The five Lev3_Quid2 scenes with only the lines the chapter depends on.
quid_test::CensusBuilder ChapterCensus() {
    quid_test::CensusBuilder b;
    auto& match = Scene(b, "CutScene0", "QuidIntro");
    Script(match, 0, {"Sleep 1", "FadeIn 1", "Trigger GameReferee", "Talk harry_503", "Trigger Bludger", "Cue Done"});
    Script(match, 1, {"Capture", "Animate broomup", "Release", "Trigger GameReferee"});
    Script(match, 6, {"Trigger FanFareMusic", "Waitfor Done", "Trigger Snitch", "Trigger GameReferee", "Trigger QuidChaseMusic"});
    auto& outro = Scene(b, "CutScene1", "End");
    Script(outro, 0, {"Capture", "FadeOut 3", "Cue Done"});
    Script(outro, 2, {"Talk Storybook_new_6", "Waitfor Done", "Trigger HagridHutCut", "", "None ChangeLevel Lev4_Sneak"});
    auto& hut = Scene(b, "CutScene2", "HagridHutCut");
    Script(hut, 0, {"FadeIn 2", "FadeOut 2", "Trigger CommonRoomCut"});
    auto& intro = Scene(b, "CutScene3", "Intro");
    intro.serialized_properties.push_back(quid_test::Bool("bLevelLoadStarts", true));
    intro.serialized_properties.push_back(quid_test::Bool("bTriggerStarts", false));
    intro.serialized_properties.push_back(quid_test::Bool("bDelayLevelFadeIn", true));
    Script(intro, 0, {"FadeIn 1", "FadeOut .4", "FadeIn 2", "FadeOut 1"});
    Script(intro, 6, {"Talk storybook_new_23", "Cue Done", "Trigger QuidIntro"});
    auto& room = Scene(b, "CutScene4", "CommonRoomCut");
    Script(room, 6, {"Talk Storybook_new_13a", "Cue Done", "Sleep 2.5", "ChangeLevel Lev4_Sneak"});
    return b;
}

void TestParsing() {
    auto line = ParseCutLine("  trigger   GameReferee ");
    Check(line.op == "trigger" && line.argument == "GameReferee", "parseCutLine splits at the first space");
    Check(ParseCutLine("None ChangeLevel Lev4_Sneak").op.empty(), "NONE is CUT_NONE");
    Check(ParseCutLine("").op.empty() && ParseCutLine("   ").argument.empty(), "blank line is CUT_NONE");
    Check(ParseCutLine("Sleep").argument.empty(), "op without argument");
    Check(MapStem("Lev4_Sneak") == "lev4_sneak" && MapStem("Maps/Lev4_Sneak.unr") == "lev4_sneak" &&
          MapStem("lev4_sneak.unr?Game=x") == "lev4_sneak", "map stems");
    const auto scenes = ParseStoryCutscenes(ChapterCensus().census);
    Check(scenes.size() == 5, "five scenes");
    const auto match = std::ranges::find(scenes, std::string("quidintro"), &StoryCutscene::tag);
    Check(match->referee_triggers == 3 && match->fades == 1, "QuidIntro trigger and fade counts");
    const auto outro = std::ranges::find(scenes, std::string("end"), &StoryCutscene::tag);
    Check(outro->change_levels.empty() && outro->disabled_change_levels == 1, "outro ChangeLevel disabled");
    const auto intro = std::ranges::find(scenes, std::string("intro"), &StoryCutscene::tag);
    Check(intro->level_load_starts && !intro->trigger_starts && intro->delay_level_fade_in && !intro->touch_starts,
          "storybook intro start flags");
}

void TestChapter() {
    auto b = ChapterCensus();
    const auto chapter = BuildChapter(b.census);
    Check(chapter.valid, chapter.error.c_str());
    Check(chapter.exit_stem == kQuidditchTwoNextStem, "exit is Lev4_Sneak");

    // Rejections: the intro must ignore triggers; the outro exit must stay off.
    {
        auto broken = ChapterCensus();
        for (auto& a : broken.census.actors)
            if (a.object_name == "CutScene3")
                std::erase_if(a.serialized_properties, [](const auto& p) { return p.name == "bTriggerStarts"; });
        Check(!BuildChapter(broken.census).valid, "intro with bTriggerStarts=True rejected");
    }
    {
        auto broken = ChapterCensus();
        for (auto& a : broken.census.actors)
            if (a.object_name == "CutScene1")
                for (auto& p : a.serialized_properties)
                    if (p.text_value == "None ChangeLevel Lev4_Sneak") p.text_value = "ChangeLevel Lev4_Sneak";
        Check(!BuildChapter(broken.census).valid, "enabled outro ChangeLevel rejected");
    }
    {
        auto broken = ChapterCensus();
        broken.census.actors.pop_back();
        Check(!BuildChapter(broken.census).valid, "missing CommonRoomCut rejected");
    }

    // Story runtime: authored order, filters and exit.
    Story story(&chapter);
    Check(story.Begin(false) == chapter.storybook_intro && story.phase() == Phase::StorybookIntro, "level load");
    Check(story.SceneForEvent("Intro") == 0, "referee TriggerEvent('Intro') starts nothing (bTriggerStarts=False)");
    Check(!story.RequestScene(chapter.storybook_intro, 1), "storybook cannot be re-triggered");
    Check(!story.RequestScene(chapter.outro, 2), "no outro before the match");
    Check(story.SceneForEvent("QuidIntro") == chapter.match_intro, "QuidIntro resolves");
    Check(story.RequestScene(chapter.match_intro, 26.5), "storybook triggers QuidIntro");
    Check(story.restart_level_time() == 26.5, "match intro level time recorded");
    Check(!story.RequestScene(chapter.match_intro, 30), "QuidIntro plays once per run");
    story.SceneFinished(chapter.match_intro);
    Check(story.phase() == Phase::Match, "match phase after CutScene0");
    Check(!story.ChangeLevel("Lev4_Sneak"), "no exit during the match");
    Check(!story.RequestScene(chapter.hagrid_hut, 40), "hut only after the outro");
    Check(story.RequestScene(story.SceneForEvent("End"), 90), "referee End starts the outro");
    Check(story.RequestScene(story.SceneForEvent("HagridHutCut"), 110), "outro -> hut");
    Check(!story.RequestScene(chapter.outro, 111), "the chapter never rewinds");
    Check(story.RequestScene(story.SceneForEvent("CommonRoomCut"), 140), "hut -> common room");
    Check(!story.ChangeLevel("Lev3_Intro"), "wrong exit ignored");
    const auto travel = story.ChangeLevel("Lev4_Sneak");
    Check(travel && *travel == "lev4_sneak" && story.travel_requested(), "exit requests travel once");
    Check(!story.ChangeLevel("Lev4_Sneak") && !story.RequestScene(chapter.outro, 150), "nothing after travel");

    // Restart: VR resumes at CutScene0 with the first run's level time.
    Story vr(&chapter);
    (void)vr.Begin(false);
    Check(vr.RequestScene(chapter.match_intro, 25), "vr: match intro");
    vr.SceneFinished(chapter.match_intro);
    Check(vr.Begin(true) == chapter.match_intro && vr.phase() == Phase::MatchIntro && vr.restart_level_time() == 25 &&
          vr.restarts() == 1, "vr restart skips the storybook");
    Check(!vr.RequestScene(chapter.match_intro, 60), "restart already plays CutScene0");
    vr.SceneFinished(chapter.match_intro);
    Check(vr.RequestScene(chapter.outro, 90), "outro after a restarted match");

    StoryOptions retail_options;
    retail_options.skip_storybook_on_restart = false;
    Story retail(&chapter, retail_options);
    (void)retail.Begin(false);
    (void)retail.RequestScene(chapter.match_intro, 25);
    Check(retail.Begin(true) == chapter.storybook_intro && retail.restart_level_time() == 0, "retail restart replays the map");

    Story early(&chapter);
    (void)early.Begin(false);
    Check(early.Begin(true) == chapter.storybook_intro, "a restart before the match intro replays the storybook");

    Story invalid(nullptr);
    Check(invalid.Begin(false) == 0 && !invalid.RequestScene(1, 0), "no chapter, no story");
}

void TestComfort() {
    Check(ScriptedFlightFade(HarryMode::FreeFlight, 2500) == 0, "never fade the player's own flight");
    Check(ScriptedFlightFade(HarryMode::IntroPath, 600) == 0, "slow lift-off unfaded");
    const float peak = ScriptedFlightFade(HarryMode::IntroPath, 2500);
    Check(peak > .8F && peak <= .85F, "2500 uu/s lift-off is faded");
    Check(ScriptedFlightFade(HarryMode::IntroPath, 1350) > 0 && ScriptedFlightFade(HarryMode::IntroPath, 1350) < peak,
          "fade ramps with speed");
    ComfortOptions off;
    off.enabled = false;
    Check(ScriptedFlightFade(HarryMode::IntroPath, 2500, off) == 0, "comfort fade can be disabled");
}

void TestBoxBlockers() {
    // Rotator axes: yaw 90 degrees turns local X onto +Y.
    const auto yawed = RotatorAxes({0, 16384, 0});
    Check(Distance(yawed[0], Vec3{0, 1, 0}) < 1e-4F && Distance(yawed[2], Vec3{0, 0, 1}) < 1e-4F, "yaw axes");
    const auto rolled = RotatorAxes({0, 0, 16384});
    Check(Distance(rolled[1], Vec3{0, 0, -1}) < 1e-4F && Distance(rolled[2], Vec3{0, 1, 0}) < 1e-4F, "roll axes");
    Check(Distance(RotatorAxes({16288, 0, 0})[2], OrientedAxis({16288, 0, 0})) < 1e-4F, "pitch matches OrientedAxis");

    // A thin stand wall (CT_Box 1536 x 16 x 1280): close to its face blocks,
    // but a point 400 uu off the wall plane is free (a 1536 cylinder would not be).
    CylinderBlocker wall;
    wall.box = true; wall.center = {0, -2288, 64}; wall.radius = 1536; wall.half_width = 16; wall.half_height = 1280;
    std::vector<CylinderBlocker> walls{wall};
    Vec3 free_point{0, -1888, 0};
    Check(!ResolveBlockers(free_point, 30, walls), "box: 400 uu from the wall is free");
    Vec3 touching{100, -2250, 0};
    Vec3 normal{};
    Check(ResolveBlockers(touching, 30, walls, &normal) && std::abs(touching[1] - (-2288 + 16 + 30)) < 1e-2F &&
          normal[1] > .99F, "box: pushed out along the face normal");
    Vec3 inside{0, -2290, 0};
    Check(ResolveBlockers(inside, 30, walls) && std::abs(std::abs(inside[1] + 2288) - 46) < 1e-2F, "box: centre inside");
    // A banked slab rolled 33.75 degrees: the push follows its tilted normal.
    CylinderBlocker slab;
    const auto axes = RotatorAxes({0, 0, 6144});
    slab.box = true; slab.center = {0, 0, 0}; slab.radius = 768; slab.half_width = 384; slab.half_height = 32;
    slab.box_x = axes[0]; slab.box_y = axes[1]; slab.axis = axes[2];
    std::vector<CylinderBlocker> slabs{slab};
    Vec3 above = Scale(axes[2], 50);
    Check(ResolveBlockers(above, 30, slabs, &normal) && Dot(normal, axes[2]) > .99F &&
          std::abs(Dot(above, axes[2]) - 62) < 1e-2F, "box: rolled slab normal");
}

void TestIdentityStubs() {
    // The campaign table, not stubs, decides.
    Check(IsQuidditchRuntimeMap(13) && IsQuidditchRuntimeMap(kQuidditchTwoMapId) && !IsQuidditchRuntimeMap(20),
          "map 21 runs the quidditch runtime");
    Check(QuidditchCutsceneCount(13) == 2 && QuidditchCutsceneCount(21) == kQuidditchTwoCutscenes,
          "cutscene counts per map");
    const auto* row = hpvr::quest::FindQuestMap(kQuidditchTwoMapId);
    Check(row && row->shipped == hpvr::quest::kShipFullCampaign && hpvr::quest::HasDeveloperPreviewRules(kQuidditchTwoMapId) &&
          hpvr::quest::UsesSharedLevelExit(kQuidditchTwoMapId) && row->next_stem == "lev4_sneak" &&
          hpvr::quest::FindQuestMapByStem("lev3_quid2") == row &&
          hpvr::quest::FindQuestMapByStem("Lev4_Sneak")->id == 22 &&
          hpvr::quest::FindQuestMap(20)->next_stem == "lev3_quid2",
          "Lev3_Quid2 is entered from Lev3_Troll and leaving to Lev4_Sneak");
    hpvr::quest::SetDeveloperQuestMaps(false);
    Check(hpvr::quest::IsReachableQuestMap(kQuidditchTwoMapId) == hpvr::quest::kShipFullCampaign, "release flows reach map 21 with the campaign");
    hpvr::quest::SetDeveloperQuestMaps(true);
    Check(hpvr::quest::IsReachableQuestMap(kQuidditchTwoMapId), "developer switch reaches map 21");
    hpvr::quest::SetDeveloperQuestMaps(false);
}

// Quid2 differences on the synthetic pitch: class-default rates, Ravenclaw,
// PM_Auto, both bludgers switching, players without intro paths.
quid_test::CensusBuilder QuidTwoPitch() {
    quid_test::CensusBuilder b;
    const auto mini = quid_test::MiniPitch();
    for (const auto& a : mini.actors) {
        b.census.actors.push_back(a);
        b.next = std::max(b.next, a.actor_reference + 1);
    }
    for (auto& a : b.census.actors) {
        if (a.qualified_class_name == "Hub2.QuidditchReferee")
            a.serialized_properties = {quid_test::Int("HoopsToHit", 5), quid_test::Byte("Opponent", 1)};
        if (a.qualified_class_name == "Hub2.Bludger") {
            a.initial_state.clear(); a.initial_state_serialized = false;
            a.serialized_properties.push_back(quid_test::Bool("bSwitchPathsOnTrigger", true));
        }
        if (a.qualified_class_name == "Hub2.Snitch")
            a.serialized_properties = {quid_test::Name("Path", "IPSnitch_Start"), quid_test::Name("Path", "IPSnitch_Intro", 1),
                                       quid_test::Name("Path", "IPSnitch0", 2), quid_test::Bool("bSwitchPathsOnTrigger", true),
                                       quid_test::Float("fLaunchSpeed", 300)};
    }
    b.Ip("IPSnitch_Start", 0, 3700, 600, 438, 0);
    b.Ip("IPSnitch_Start", 1, 3800, 700, 438, 0);
    b.Ip("IPSnitch_Start", 2, 3900, 800, 438, 0);
    b.Ip("IPSnitch_Intro", 0, 2564, 638, 434, 0);
    b.Ip("IPSnitch_Intro", 1, 1045, 24, 38, 1600);
    b.Ip("IPSnitch_Intro", 2, 400, -630, -88, 1600);
    b.Ip("IPSnitch_Intro", 3, 0, 0, -400, 400, true);
    return b;
}

void TestQuidTwoParameters() {
    auto b = QuidTwoPitch();
    // Hub2 class defaults (no map override): gain 20, loss 10, PM_Auto.
    QuidClassDefaults defaults;
    defaults.referee = {quid_test::Float("fSnitchMaxGainRate", 20), quid_test::Float("fSnitchMaxLossRate", 10),
                        quid_test::Int("HoopsToHit", 3), quid_test::Byte("PlayMechanic", 2)};
    auto meta = ParseQuidMetadata(b.census, defaults);
    Check(meta.valid, meta.error.c_str());
    Check(meta.referee.gain_rate == 20 && meta.referee.loss_rate == 10 && meta.referee.hoops_to_hit == 5 &&
          meta.referee.opponent == House::Ravenclaw && meta.referee.play_mode == PlayMode::Auto, "Quid2 referee values");
    meta.referee.in_hub_flow = true;
    Check(!LeagueMode(meta.referee), "PM_Auto in the campaign is story mode (GameWon fires End)");
    auto league = meta.referee;
    league.in_hub_flow = false;
    Check(LeagueMode(league), "PM_Auto outside hub flow would be league mode");
    Check(!meta.bludgers.front().initial_cruising && meta.bludgers.front().switch_paths_on_trigger, "bludger flags");

    const auto duration = [](std::string_view) { return 1.0F; };
    Match match(meta, duration);
    (void)match.Begin();
    Check(match.snitch().current_path_tag() == "ipsnitch_start", "snitch hovers on IPSnitch_Start");
    // A single-path bludger restarts its path from point 0 on Trigger.
    MatchInput idle;
    idle.delta_seconds = .25F;
    for (int i = 0; i < 8; ++i) (void)match.Tick(idle);
    const auto start = meta.paths.at("ipbludger1").points.front().location;
    Check(Distance(match.bludgers().front().position(), start) > 1, "bludger moved along its path");
    (void)match.OnEvent("Bludger");
    Check(Distance(match.bludgers().front().position(), start) < 1e-3F, "Trigger Bludger restarts the path");
    (void)match.OnEvent("Snitch");
    Check(match.snitch().current_path_tag() == "ipsnitch_intro", "Trigger Snitch dashes along IPSnitch_Intro");
    for (int i = 0; i < 80 && match.snitch().current_path_tag() == "ipsnitch_intro"; ++i) (void)match.Tick(idle);
    Check(match.snitch().current_path_tag() == "ipsnitch0", "bEndOfPath hands over to the loop");
    for (int i = 0; i < 200; ++i) (void)match.Tick(idle);
    Check(match.snitch().current_path_tag() == "ipsnitch0", "the loop never ends");

    // Level-time resume for a restarted match.
    MatchOptions options;
    options.initial_level_time = 237;
    Match resumed(meta, duration, options);
    (void)resumed.Begin();
    Check(resumed.level_time() == 237, "restart resumes level time");
    for (int i = 0; i < 16; ++i) (void)resumed.Tick(idle);
    Check(resumed.snitch().speed_scale() < 1, "snitch speed change at 240 s of level time");
}

bool Has(const std::vector<MatchEvent>& events, MatchEventKind kind, std::string_view name = {}) {
    return std::ranges::any_of(events, [&](const auto& e) { return e.kind == kind && (name.empty() || e.name == name); });
}

// Owned Lev3_Quid2: chapter, metadata and a match played with the CutScene0
// trigger timeline after a ~25 s storybook intro.
void TestOwned(const std::filesystem::path& root, bool trace) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / kQuidditchTwoPackage);
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, census.error.c_str());
    const auto chapter = BuildChapter(census);
    Check(chapter.valid, chapter.error.c_str());
    Check(chapter.exit_stem == "lev4_sneak", "owned: exit Lev4_Sneak");
    unsigned fades = 0;
    for (const auto& scene : chapter.scenes) fades += scene.fades;
    Check(fades == 16, "owned: 16 FadeIn/FadeOut lines");
    Check(chapter.Find(chapter.storybook_intro)->delay_level_fade_in, "owned: storybook delays the level fade-in");

    const auto meta = LoadQuidMetadata(root, census, true);
    Check(meta.valid, meta.error.c_str());
    Check(meta.referee.gain_rate == 20 && meta.referee.loss_rate == 10, "owned: class-default rates 20/10");
    Check(meta.referee.opponent == House::Ravenclaw && meta.referee.play_mode == PlayMode::Auto &&
          meta.referee.hoops_to_hit == 5 && !LeagueMode(meta.referee), "owned: Ravenclaw, PM_Auto story mode");
    Check(meta.paths.size() == 22, "owned: 22 interpolation paths");
    Check(meta.paths.at("ipsnitch0").points.size() == 30 && meta.paths.at("ipsnitch0").looping, "owned: 30-point snitch loop");
    Check(meta.snitch.paths[0] == "ipsnitch_start" && meta.snitch.paths[1] == "ipsnitch_intro" &&
          meta.snitch.paths[2] == "ipsnitch0", "owned: snitch path sequence");
    Check(meta.bludgers.size() == 2 && std::ranges::all_of(meta.bludgers, [](const auto& p) {
              return p.switch_paths_on_trigger && !p.initial_cruising && p.damage == 4;
          }), "owned: both bludgers switch on trigger, no InitialState");
    Check(meta.players.size() == 8 &&
          std::ranges::count_if(meta.players, [](const auto& p) { return p.intro_path.empty(); }) == 3,
          "owned: three QuidPlayers without Path_Intro");
    Check(meta.crowds.size() == 13 && meta.referee.crowd_counts[2] == 13, "owned: 13 neutral crowds");
    Check(meta.goals.size() == 6 && std::ranges::all_of(meta.goals, [](const auto& g) { return g.on_pitch; }),
          "owned: six goals, all on the pitch (no backdrop)");
    Check(meta.blockers.size() == 33 &&
          std::ranges::count_if(meta.blockers, [](const auto& b) { return b.box; }) == 27,
          "owned: 27 BlockAll boxes (CT_Box) + 6 BlockPlayer discs");
    float peak = 0;
    for (const auto& point : meta.paths.at("ipgharry_intro").points) peak = std::max(peak, point.desired_speed);
    Check(peak == 2500, "owned: 2500 uu/s lift-off");
    Check(meta.harry_mesh_name == "skquidharryMesh", "owned: quidditch Harry mesh");

    const auto duration = [](std::string_view) { return 2.0F; };
    MatchOptions options;
    options.seed = 11;
    Match match(meta, duration, options);
    (void)match.Begin();
    Story story(&chapter);
    (void)story.Begin(false);
    // CutScene0 timeline (Sleep values plus 2 s lines):
    // #1 at +2 s, Bludger at +7 s, #2 at +7 s, Snitch at +12 s, #3 at +15 s.
    const double intro_start = 25;
    struct Cue { double at; const char* tag; };
    const Cue cues[] = {{2, "GameReferee"}, {7, "Bludger"}, {7.1, "GameReferee"}, {15, "Snitch"}, {20, "GameReferee"}};
    std::size_t next_cue = 0;
    bool intro_requested = false, ended = false, caught = false, wins_again = false;
    float max_free_step = 0, intro_peak = 0;
    MatchInput input;
    input.delta_seconds = 1.0F / 72.0F;
    while (match.level_time() < 900 && !ended) {
        const double t = match.level_time();
        if (!intro_requested && t >= intro_start) {
            Check(story.RequestScene(story.SceneForEvent("QuidIntro"), t), "owned: QuidIntro starts");
            intro_requested = true;
        }
        std::vector<MatchEvent> events;
        while (intro_requested && next_cue < std::size(cues) && t >= intro_start + cues[next_cue].at) {
            auto more = match.OnEvent(cues[next_cue].tag);
            events.insert(events.end(), more.begin(), more.end());
            if (++next_cue == std::size(cues)) story.SceneFinished(chapter.match_intro);
        }
        input.head_position = match.harry_position();
        const Vec3 to = Sub(match.snitch().position(), match.harry_position());
        input.head_forward = Normalize(to);
        input.aim_forward = input.head_forward;
        const float distance = Length(to);
        input.boost = distance > 200;
        input.brake = distance < 100;
        input.palm_valid = true;
        input.palm_position = match.snitch_render_position();
        input.grab_pressed = match.referee().state() == RefereeState::Catch && match.catch_bar().target < 40;
        const Vec3 before = match.harry_position();
        const bool free = match.harry_mode() == HarryMode::FreeFlight;
        auto tick = match.Tick(input);
        events.insert(events.end(), tick.begin(), tick.end());
        if (free && match.harry_mode() == HarryMode::FreeFlight)
            max_free_step = std::max(max_free_step, Distance(before, match.harry_position()));
        if (match.harry_mode() == HarryMode::IntroPath) intro_peak = std::max(intro_peak, match.harry_speed());
        if (trace)
            for (const auto& e : events)
                if (e.kind != MatchEventKind::Sound && e.kind != MatchEventKind::HudProgress)
                    std::cout << "t=" << match.level_time() << " ev=" << static_cast<int>(e.kind) << ' ' << e.name << ' ' << e.value
                              << " mode=" << static_cast<int>(match.harry_mode()) << " ref=" << static_cast<int>(match.referee().state())
                              << " life=" << match.health().life << " pos=" << match.harry_position()[0] << ','
                              << match.harry_position()[1] << ',' << match.harry_position()[2] << " d=" << distance << '\n';
        caught = caught || Has(events, MatchEventKind::Caught);
        wins_again = wins_again || Has(events, MatchEventKind::Dialogue, "127Commentary83");
        Check(!Has(events, MatchEventKind::Dialogue, "127Commentary84"), "owned: no WinsSlyth line against Ravenclaw");
        Check(!Has(events, MatchEventKind::FinishLeagueGame), "owned: story mode never finishes a league game");
        Check(!Has(events, MatchEventKind::RestartMatch), "owned: ideal player never crashes");
        for (const auto& e : events)
            if (e.kind == MatchEventKind::TriggerEvent && Fold(e.name) == "intro")
                Check(story.SceneForEvent(e.name) == 0, "owned: referee Intro does not replay the storybook");
        if (Has(events, MatchEventKind::TriggerEvent, "End")) {
            ended = true;
            Check(story.RequestScene(story.SceneForEvent("End"), match.level_time()), "owned: End starts the outro");
        }
    }
    Check(caught && ended, "owned Lev3_Quid2 match is winnable by an ideal player");
    Check(wins_again, "owned: GameWon says QC_WinsAgain (127Commentary83)");
    // The scripted lift-off on its own (trigger #2 only): the 2500 uu/s
    // burst arrives ~13 s into IPGHarry_Intro and must be comfort-faded.
    {
        Match lift(meta, duration, options);
        (void)lift.Begin();
        (void)lift.OnEvent("GameReferee");
        (void)lift.OnEvent("GameReferee");
        MatchInput idle;
        idle.delta_seconds = 1.0F / 72.0F;
        float lift_peak = 0, peak_fade = 0;
        for (int i = 0; i < 72 * 40 && lift.harry_mode() == HarryMode::IntroPath; ++i) {
            (void)lift.Tick(idle);
            lift_peak = std::max(lift_peak, lift.harry_speed());
            peak_fade = std::max(peak_fade, ScriptedFlightFade(lift.harry_mode(), lift.harry_speed()));
        }
        if (trace) std::cout << "intro_peak_in_match=" << intro_peak << " lift_peak=" << lift_peak << std::endl;
        Check(lift_peak > 1800 && peak_fade > .8F, "owned: the 2500 uu/s lift-off triggers the comfort fade");
    }
    Check(max_free_step < 800.0F / 72.0F + 1, "owned: no teleports in free flight");
    Check(story.RequestScene(chapter.hagrid_hut, match.level_time() + 20) &&
          story.RequestScene(chapter.common_room, match.level_time() + 40) && story.ChangeLevel("Lev4_Sneak"),
          "owned: chapter runs to the Lev4_Sneak exit");
    std::cout << "OWNED_QUID2_MATCH=PASS won_at=" << match.level_time() << "s score=" << match.referee().gryffindor_score()
              << '-' << match.referee().opponent_score() << '\n';
}

} // namespace

int main(int argc, char** argv) {
    try {
        TestParsing();
        TestChapter();
        TestComfort();
        TestBoxBlockers();
        TestIdentityStubs();
        TestQuidTwoParameters();
        if (argc >= 2) TestOwned(argv[1], argc >= 3);
        std::cout << "QUID2_STORY_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID2_STORY_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
