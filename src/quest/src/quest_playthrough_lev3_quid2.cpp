// Map 21 Lev3_Quid2: retail critical path for the headless playthrough sim.
//
// Sources: owned-data dump (`hpvr_quest_playthrough_sim <HP> --dump 21`),
// and the map's controller (quest_quid2_story.h, quest_quid_match.h).
//
// The map has no Trigger, SpellTrigger, pickup, star or SavePoint: the whole
// chapter is five chained CutScenes around the QuidditchReferee match.
//   level load    CutScene3 (Tag Intro, bLevelLoadStarts, bTriggerStarts=False)
//                 ... Trigger QuidIntro
//   graph         CutScene0 (Tag QuidIntro): 3x Trigger GameReferee, Bludger, Snitch
//   referee       GameIntro.BeginState TriggerEvent('Intro')  -> must start nothing
//   referee       GameWon TriggerEvent('End')                -> CutScene1
//   graph         CutScene1 ... Trigger HagridHutCut ('None ChangeLevel' is CUT_NONE)
//   graph         CutScene2 ... Trigger CommonRoomCut
//   graph         CutScene4 Cast6 ... ChangeLevel Lev4_Sneak    (the retail exit)
// The sim plays the graph-started scenes itself; the route holds only the two
// referee broadcasts. The match win that makes the referee send End is
// proven separately by the owned test, which drives the real map-13/21
// Match with an ideal player and feeds its TriggerEvents into the session.
#include "hpvr/quest_playthrough_lev3_quid2.h"

#include "hpvr/quest_quid_match.h"
#include "hpvr/quest_quid_metadata.h"

#include <algorithm>
#include <cstdio>
#include <exception>

namespace hpvr::quest::playthrough {
namespace {
namespace quid = ::hpvr::quest::quidditch;

// The `dispatch end` step is accepted only when the real
// quidditch::Match (the map-13/21 controller) is won by the ideal VR player of
// the owned test and its referee sends TriggerEvent('End'). CutScene0's match
// triggers reach the Match in the order the sim's cutscene interpreter runs
// them, at the estimated cue times. Cached per census: necessity re-runs replay the route.
struct MatchWin {
    bool won{}, intro{};
    std::string detail;
};
MatchWin PlayMatch(const wand::Hp1ActorVisualCensus& census) {
    MatchWin out;
    const auto scripts = LoadCutsceneScripts(census);
    const auto match_intro = std::ranges::find(scripts, std::string("quidintro"), &CutsceneScript::tag);
    if (match_intro == scripts.end()) { out.detail = "no CutScene0 (Tag QuidIntro)"; return out; }
    std::vector<std::string> triggers;
    for (const auto& tag : RunCutscene(*match_intro).triggers)
        if (tag == "gamereferee" || tag == "snitch" || tag == "bludger") triggers.push_back(tag);
    quid::QuidMetadata meta;
    try {
        meta = quid::ParseQuidMetadata(census);
    } catch (const std::exception& e) {
        out.detail = std::string("ParseQuidMetadata: ") + e.what();
        return out;
    }
    if (!meta.valid) { out.detail = "quidditch metadata: " + meta.error; return out; }
    quid::MatchOptions options;
    options.seed = 11;  // Same seed as the map-21 owned test.
    quid::Match match(meta, [](std::string_view) { return 2.0F; }, options);
    std::vector<quid::MatchEvent> events = match.Begin();
    const double at[] = {2, 7, 7.1, 15, 20};
    const double intro_start = 25;
    std::size_t next = 0;
    std::vector<std::string> sent;
    bool ended = false, lost = false;
    quid::MatchInput input;
    input.delta_seconds = 1.0F / 72.0F;
    while (match.level_time() < 900 && !ended && !lost) {
        while (next < triggers.size() && next < std::size(at) && match.level_time() >= intro_start + at[next]) {
            auto more = match.OnEvent(triggers[next++]);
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
        for (const auto& e : events) {
            lost = lost || e.kind == quid::MatchEventKind::RestartMatch;
            if (e.kind == quid::MatchEventKind::TriggerEvent) {
                sent.push_back(quid::Fold(e.name));
                ended = ended || sent.back() == "end";
            }
        }
        events.clear();
    }
    std::string list;
    for (const auto& tag : sent) list += (list.empty() ? "" : ",") + tag;
    char text[240];
    std::snprintf(text, sizeof text, "quidditch::Match (ideal player, seed 11): %s at %.1f s, score %d-%d, referee sent [%s]",
                  ended ? "won" : (lost ? "lost" : "no catch"), static_cast<double>(match.level_time()),
                  match.referee().gryffindor_score(), match.referee().opponent_score(), list.c_str());
    out.detail = text;
    out.won = ended && !lost;
    out.intro = std::ranges::find(sent, std::string("intro")) != sent.end();
    return out;
}

const MatchWin& CachedMatchWin(const wand::Hp1ActorVisualCensus& census) {
    static const wand::Hp1ActorVisualCensus* cached_census = nullptr;
    static std::size_t cached_actors = 0;
    static MatchWin cached;
    if (cached_census != &census || cached_actors != census.actors.size()) {
        cached = PlayMatch(census);
        cached_census = &census;
        cached_actors = census.actors.size();
    }
    return cached;
}
}  // namespace

MapPlugin Lev3Quid2Plugin() {
    MapPlugin p;
    p.map_id = kLev3Quid2PluginMapId;
    p.name = "Lev3_Quid2";
    p.route = {
        // GameIntro.BeginState runs on the first `Trigger GameReferee`
        // (CutScene0 Cast0). CutScene3 shares the Tag Intro but has
        // bTriggerStarts=False, so the broadcast must not replay the storybook.
        {StepKind::dispatch, "intro", {}, 0,
         "QuidditchReferee GameIntro TriggerEvent('Intro'); CutScene3 (Tag Intro, bTriggerStarts=False) must not replay"},
        // GamePlay -> GameCatch -> GameWon: the snitch is caught and the
        // referee sends End once Harry is back on IPHarry_Win.
        {StepKind::dispatch, "end", {}, 0,
         "Harry catches the snitch: QuidditchReferee GameWon TriggerEvent('End') starts CutScene1"},
    };
    // The referee only exists once CutScene0 has triggered it, and it can only
    // win after the third `Trigger GameReferee` (GameIntro3 -> GamePlay), which
    // CutScene0 Cast6 sends after `Trigger Snitch` and before QuidChaseMusic.
    p.gates["intro"] = {"tag:gamereferee"};
    p.gates["end"] = {"tag:gamereferee", "tag:snitch", "tag:quidchasemusic"};
    p.runtime_events = {"end"};
    p.runtime_proofs["end"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view tag, std::string& detail) {
        const auto& run = CachedMatchWin(census);
        detail = run.detail;
        return tag == "end" && run.won;
    };
    // The same match proves GameIntro's TriggerEvent('Intro').
    p.runtime_proofs["intro"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view tag, std::string& detail) {
        const auto& run = CachedMatchWin(census);
        detail = run.detail;
        return tag == "intro" && run.intro;
    };
    p.notes = {
        "No Trigger, SpellTrigger, pickup, star or SavePoint is placed: the chapter is five "
        "chained CutScenes; no spell is required.",
        "The match is the Quidditch runtime (quest_quid_match.h). Its win is not graph data: the `dispatch end` step "
        "carries a runtime proof that plays the real Match with an ideal player and needs its TriggerEvent('End').",
        "CutScene1's 'None ChangeLevel Lev4_Sneak' is CUT_NONE; the only exit is CutScene4 Cast6 ChangeLevel Lev4_Sneak.",
        "Gates stand for referee state (GameIntro after the first Trigger GameReferee, GamePlay after the third).",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
