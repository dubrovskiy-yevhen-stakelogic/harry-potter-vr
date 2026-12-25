// Map 26 Lev5_FlyKeys: retail critical path for the headless playthrough sim.
// Sources: owned-data dump (`hpvr_quest_playthrough_sim <HP> --dump 26`),
// and the map's controller (quest_flykeys.h).
//
// The map has no Trigger, Dispatcher, Counter, SpellTrigger, pickup, star or
// SavePoint, and no actor has an Event: every broadcast comes from the
// FlyingKeyReferee state machine or from a CutScene `Trigger` line.
//   referee  GameIntro3.BeginState TriggerEvent('Intro')    -> CutScene0 (once)
//   graph    CutScene0 ... trigger CamMover, Trigger StartMusic, Trigger GameReferee
//                                       (GameIntro3.OnCutSceneEvent -> GamePlay)
//   referee  progress 100 % -> GameCatch -> grab -> GameWon Sleep(3) TriggerEvent('Win')
//   graph    CutScene4 (once) ... Trigger ExitDoors (Mover0/1) ... ChangeLevel Lev5_chess
// Loss loop (not on the path): GameLost TriggerEvent('Fail') -> CutScene1 +
// MusicEvent1 silence -> Trigger GameReferee -> RestartGame.
// The route holds the two referee broadcasts. The win that makes the referee
// send Win is proven separately by the owned test, which drives the real
// flykeys::Game with an ideal player and feeds its events into the session.
#include "hpvr/quest_playthrough_lev5_flykeys.h"

#include "hpvr/quest_flykeys.h"

#include <algorithm>
#include <cstdio>
#include <optional>

namespace hpvr::quest::playthrough {
namespace {

// The `dispatch win` step is accepted only when the real
// flykeys::Game, driven by the ideal hand-catch pilot of the map-26 owned test
// (seed 7), raises PlayIntroScene then PlayWinScene. CutScene0's Trigger lines
// reach the Game through flykeys::OnCutsceneTrigger about 25 s after Intro, as
// AdvanceFlyKeys does. Cached per census: necessity re-runs replay the route.
struct FlyKeysWin {
    bool won{}, intro{};
    std::string detail;
};
FlyKeysWin PlayFlyKeys(const wand::Hp1ActorVisualCensus& census) {
    using namespace flykeys::runtime_detail;
    FlyKeysWin out;
    const auto meta = flykeys::ParseMetadata(census);
    if (!meta.valid) { out.detail = "flykeys metadata: " + meta.error; return out; }
    const auto scripts = LoadCutsceneScripts(census);
    const auto intro = std::ranges::find(scripts, std::string("intro"), &CutsceneScript::tag);
    if (intro == scripts.end()) { out.detail = "no cutscene tagged intro"; return out; }
    flykeys::Point harry{};
    bool have_start = false;
    for (const auto& a : census.actors)
        if (flykeys::detail::Fold(a.qualified_class_name) == "engine.playerstart") { harry = flykeys::detail::Location(a); have_start = true; }
    if (!have_start) { out.detail = "no PlayerStart"; return out; }
    auto game = flykeys::StartGame(meta, 7);
    flykeys::Point catch_forward{1, 0, 0};
    std::optional<float> intro_at;
    std::vector<std::string> broadcasts;
    bool died = false, restarted = false, won = false;
    float caught = -1;
    const float dt = 1.0F / 72.0F;
    for (unsigned frame = 0; frame < 72U * 900U && !won && !restarted; ++frame) {
        flykeys::Input in;
        flykeys::Point velocity{};
        if (game.phase == flykeys::Phase::Play) {
            const auto to = Sub(game.key_path_location, harry);
            const float d = Length(to);
            const auto dir = d > 1 ? Scale(to, 1.0F / d) : game.key_forward;
            const float offset = meta.tuning.tracking_offset * (1.0F - flykeys::Progress01(game));
            auto move = Sub(Sub(game.key_path_location, Scale(dir, offset)), harry);
            const float limit = flykeys::HarrySpeed(game, meta, true) * dt;
            if (Length(move) > limit) move = Scale(Normalize(move), limit);
            harry = Add(harry, move);
            velocity = Scale(move, 1.0F / dt);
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
        const bool zone = game.phase == flykeys::Phase::Catch && game.present_weight >= 1 &&
                          game.catch_bar < meta.tuning.catch_zone && game.catch_aim < meta.tuning.catch_zone;
        in.hands[0].valid = true;
        in.hands[0].location = Add(in.head_location, Scale(Normalize(in.head_forward), meta.tuning.present_near));
        in.hands[0].grab_pressed = zone;
        flykeys::Advance(game, meta, in, dt);
        if (intro_at && game.level_time >= *intro_at) {
            intro_at.reset();
            (void)RunCutscene(*intro, [&](std::string_view trigger) { (void)flykeys::OnCutsceneTrigger(game, meta, trigger); });
        }
        for (const auto& e : flykeys::TakeEvents(game)) {
            switch (e.kind) {
            case flykeys::EventKind::PlayIntroScene: broadcasts.emplace_back("intro"); intro_at = game.level_time + 25; break;
            case flykeys::EventKind::KeyCaught: caught = game.level_time; break;
            case flykeys::EventKind::HarryDied: died = true; break;
            case flykeys::EventKind::PlayWinScene: broadcasts.emplace_back("win"); won = true; break;
            case flykeys::EventKind::PlayFailScene: broadcasts.emplace_back("fail"); break;
            case flykeys::EventKind::RestartMap: restarted = true; break;
            default: break;
            }
        }
    }
    std::string sent;
    for (const auto& tag : broadcasts) sent += (sent.empty() ? "" : ",") + tag;
    char text[200];
    std::snprintf(text, sizeof text, "flykeys::Game (ideal hand catch, seed 7): referee sent [%s], key caught at %.1f s, health %d%s",
                  sent.c_str(), static_cast<double>(caught), game.health, died ? ", Harry died" : "");
    out.detail = text;
    out.won = won && !died && broadcasts == std::vector<std::string>{"intro", "win"};
    out.intro = !broadcasts.empty() && broadcasts.front() == "intro";
    return out;
}

const FlyKeysWin& CachedFlyKeysWin(const wand::Hp1ActorVisualCensus& census) {
    static const wand::Hp1ActorVisualCensus* cached_census = nullptr;
    static std::size_t cached_actors = 0;
    static FlyKeysWin cached;
    if (cached_census != &census || cached_actors != census.actors.size()) {
        cached = PlayFlyKeys(census);
        cached_census = &census;
        cached_actors = census.actors.size();
    }
    return cached;
}
}  // namespace

MapPlugin Lev5FlyKeysPlugin() {
    MapPlugin p;
    p.map_id = kLev5FlyKeysPluginMapId;
    p.name = "Lev5_FlyKeys";
    p.route = {
        // FlyingKeyReferee.PostBeginPlay sets InitialState GameIntro3, whose
        // BeginState raises Intro: the referee, not level load, starts CutScene0.
        {StepKind::dispatch, "intro", {}, 0,
         "FlyingKeyReferee GameIntro3.BeginState TriggerEvent('Intro') starts CutScene0; its camera track ends with "
         "Trigger GameReferee (GameIntro3 -> GamePlay)"},
        // GamePlay proximity tracking to 100 %, GameCatch grab, GameWon Sleep(3).
        {StepKind::dispatch, "win", {}, 0,
         "Harry tracks the key to 100 % and grabs it: FlyingKeyReferee GameWon Sleep(3) TriggerEvent('Win') starts CutScene4"},
    };
    // The referee can only win once CutScene0 has sent Trigger GameReferee
    // (GameIntro3.OnCutSceneEvent -> GamePlay); that line is the camera track's
    // last, after `waitfor CutDone` and `release`. It can only lose in GamePlay.
    p.gates["win"] = {"scene:cutscene0", "tag:gamereferee"};
    p.gates["fail"] = {"tag:gamereferee"};
    p.runtime_events = {"intro", "win"};
    p.runtime_proofs["win"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view tag, std::string& detail) {
        const auto& run = CachedFlyKeysWin(census);
        detail = run.detail;
        return tag == "win" && run.won;
    };
    // The same game proves GameIntro3's TriggerEvent('Intro').
    p.runtime_proofs["intro"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view tag, std::string& detail) {
        const auto& run = CachedFlyKeysWin(census);
        detail = run.detail;
        return tag == "intro" && run.intro;
    };
    p.notes = {
        "No Trigger, Dispatcher, Counter, SpellTrigger, pickup, star or SavePoint is placed and no actor has an Event: "
        "the chapter is the referee plus three CutScenes; no spell is required.",
        "The mini-game is the flykeys runtime (quest_flykeys.h). Its win is not graph data: the `dispatch win` step "
        "carries a runtime proof that plays the real Game with the ideal hand-catch pilot and needs PlayIntroScene then PlayWinScene.",
        "CutScene4 `ChangeLevel Lev5_chess` folds to lev5_chess (the file is Maps/Lev5_Chess.unr).",
        "Gates stand for referee state (GamePlay only after CutScene0's Trigger GameReferee).",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
