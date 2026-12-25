// Map 9 Lev2_RemChase: playthrough plug-in and headless chase-controller proof. Source: the
// controller in hpvr/quest_remchase.h. The cutscene Trigger routing mirrors the Quest runtime
// (quest_scene.cpp `trigger` op on map 9: RemChaseCutsceneTrigger first, the map-event graph
// otherwise).
#include "hpvr/quest_playthrough_remchase.h"

#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_playthrough_proofs.h"
#include "hpvr/quest_remchase.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>

namespace hpvr::quest::playthrough {
namespace {
using remchase::Point;
using interp::path_detail::Add;
using interp::path_detail::Length;
using interp::path_detail::Normalize;
using interp::path_detail::Scale;
using interp::path_detail::Sub;

// Harry's collision radius in UU (HarryPotter.Harry CollisionRadius 15; the
// Quest capsule is 0.815 m * 15 / 40.75 = 0.3 m).
constexpr float kHarryRadius = 15.0F;
constexpr float kTick = 1.0F / 72.0F;

std::string Format(const char* format, double a = 0, double b = 0, double c = 0) {
    char buffer[256];
    std::snprintf(buffer, sizeof buffer, format, a, b, c);
    return buffer;
}

const CutsceneScript* SceneFor(const std::vector<CutsceneScript>& scenes, std::int32_t reference) {
    for (const auto& scene : scenes)
        if (scene.actor_reference == reference) return &scene;
    return nullptr;
}

// What a graph tag did (music / SpecialEvent sound), for the report.
std::string DrainSummary(MapEventGraph& graph) {
    std::string text;
    for (const auto& effect : graph.DrainEffects()) {
        const char* kind = effect.kind == MapEventKind::music ? "music" :
            effect.kind == MapEventKind::sound ? "sound" :
            effect.kind == MapEventKind::cutscene_start ? "cutscene" : "effect";
        text += std::string(text.empty() ? "" : ", ") + kind + (effect.asset_path.empty() ? "" : " " + effect.asset_path);
    }
    return text.empty() ? "no effect" : text;
}

// Autopilot: follows Draco's trail (his past positions lie on the authored
// IPDraco route, which is clear of every BlockAll), aims straight at him when
// close, backs off after each passive touch until the contact separates,
// sidesteps lying bludger mines and presses Action once the bump prompt shows.
struct Pilot {
    Point position{}, velocity{};
    std::deque<Point> trail;
    bool backing{};
};

remchase::Input Fly(Pilot& pilot, const remchase::Chase& c, const remchase::Metadata& m, bool press_action,
                    unsigned& wall_hits) {
    const auto& t = m.tuning;
    if (pilot.trail.empty() || Length(Sub(pilot.trail.back(), c.draco.location)) > 40) pilot.trail.push_back(c.draco.location);
    while (pilot.trail.size() > 1 && Length(Sub(pilot.trail.front(), pilot.position)) < 60) pilot.trail.pop_front();
    const float to_draco = Length(Sub(c.draco.location, pilot.position));
    if (c.touching) pilot.backing = true;
    if (pilot.backing && to_draco > t.touch_distance * 1.4F) pilot.backing = false;
    const auto aim = to_draco < 400 ? c.draco.location : pilot.trail.front();
    auto direction = Normalize(Sub(aim, pilot.position));
    for (const auto& mine : c.mines) {  // keep out of a mine's touch radius
        const auto away = Sub(pilot.position, mine.location);
        const float d = Length(away);
        if (d < t.mine_touch_distance * 3 && d > 1) direction = Add(direction, Scale(Normalize(away), 1.5F));
    }
    direction = Normalize(direction);
    const float speed = remchase::HarrySpeed(c, m, !pilot.backing) * (pilot.backing ? .5F : 1.0F);
    auto next = Add(pilot.position, Scale(direction, speed * kTick));
    bool wall = false;
    Point normal{};
    (void)blockers::ResolveSphere(m.blockers.blockers, next, kHarryRadius, &normal, &wall);
    remchase::Input in;
    in.harry_velocity = Scale(Sub(next, pilot.position), 1.0F / kTick);
    in.harry_location = pilot.position = next;
    pilot.velocity = in.harry_velocity;
    in.wall_hit = wall;
    in.wall_hit_speed = Length(in.harry_velocity);
    if (wall) ++wall_hits;
    in.action_pressed = press_action && remchase::BumpPromptVisible(c) && c.phase_time >= 1.0F;
    return in;
}

void Count(RemChaseProof& r, remchase::Chase& c, float time = -1) {
    for (const auto& e : remchase::TakeEvents(c)) {
        if (time >= 0 && e.kind != remchase::EventKind::WrongWayHidden)
            r.timeline.push_back(Format("t=%.1f event=%.0f d=%.0f", time, double(e.kind), remchase::DistanceToDraco(c, r.pilot_location)));
        switch (e.kind) {
        case remchase::EventKind::DracoBumped: ++r.passive_bumps; break;
        case remchase::EventKind::BumpPhaseStarted: ++r.bump_windows; break;
        case remchase::EventKind::BumpPhaseTimedOut: ++r.bump_timeouts; break;
        case remchase::EventKind::FinalBump: ++r.final_bumps; break;
        case remchase::EventKind::BludgerDropped: ++r.mines_dropped; break;
        case remchase::EventKind::BludgerExploded: ++r.mines_hit; break;
        case remchase::EventKind::WrongWayShown: ++r.wrong_way; break;
        case remchase::EventKind::RemembrallArrived: r.remembrall_arrived = true; break;
        default: break;
        }
    }
}
}  // namespace

RemChaseProof ProveRemChase(const wand::Hp1ActorVisualCensus& census, const RemChaseProofOptions& options) {
    RemChaseProof r;
    auto& log = r.proof.log;
    const auto fail = [&](std::string why) -> RemChaseProof& { r.proof.passed = false; r.proof.error = std::move(why); return r; };
    const auto m = remchase::ParseMetadata(census);
    if (!m.valid) return fail("chase metadata rejected: " + m.error);
    log.push_back("ParseMetadata: BroomHarry, BroomDraco, RemembrallReferee, ThrownRemembrall, CutScene Intro/Win, " +
        std::to_string(m.draco_route.points.size()) + " route points, " + std::to_string(m.blockers.blockers.size()) + " blockers");
    MapEventGraph graph;
    if (!graph.Load(census, UsesRetailDispatcherDelays(remchase::kRemChaseMapId))) return fail("MapEventGraph rejected the census");
    const auto scenes = LoadCutsceneScripts(census);
    const auto* intro = SceneFor(scenes, m.intro_scene);
    const auto* win = SceneFor(scenes, m.win_scene);
    if (!intro || !win) return fail("Intro or Win cutscene has no script");
    if (intro->play_on_load) return fail("Intro is bLevelLoadStarts; retail starts it from RemembrallReferee.GameIntro");

    auto chase = remchase::StartChase(m, options.seed);
    const bool referee_in_intro = chase.phase == remchase::Phase::Intro;
    // quest_scene.cpp cutscene `trigger` op on map 9.
    const auto route = [&](std::vector<std::string>& graph_tags) {
        return [&](std::string_view tag) {
            if (remchase::detail::Fold(tag) == "gamereferee" && chase.phase == remchase::Phase::Intro2)
                for (float t = 0; t < options.intro_gap_seconds; t += kTick) {  // Draco leaves on his intro path
                    remchase::Advance(chase, m, {m.player_location}, kTick);
                    Count(r, chase);
                }
            if (remchase::OnCutsceneTrigger(chase, m, tag)) {
                if (remchase::detail::Fold(tag) == "gamereferee") ++r.referee_cues;
                return;
            }
            const bool ok = graph.Dispatch(tag);
            graph_tags.push_back(std::string(tag) + " -> " + (ok ? DrainSummary(graph) : std::string("graph unhealthy")));
        };
    };

    // GameIntro: TriggerEvent('Intro') plays CutScene0.
    if (options.skip_intro) {
        // AdvanceRemChase: a skipped intro still delivers both GameReferee cues.
        for (unsigned cue = 0; cue < 2 && (chase.phase == remchase::Phase::Intro || chase.phase == remchase::Phase::Intro2); ++cue)
            if (remchase::OnCutsceneTrigger(chase, m, "gamereferee")) ++r.referee_cues;
        log.push_back("Intro skipped: the runtime forces both GameReferee cues");
    } else {
        const auto run = RunCutscene(*intro, route(r.intro_graph_tags));
        if (!run.completed) return fail(intro->object_name + " stops at WAITFOR");
        log.push_back(intro->object_name + " (Intro) ran to its end: " + std::to_string(r.referee_cues) +
            " GameReferee cues to the chase");
        r.intro_from_referee = referee_in_intro && intro->tag == "intro";
    }
    if (chase.phase != remchase::Phase::Play) return fail("the Intro did not release Harry (GameIntro2 -> GamePlay)");
    Count(r, chase);

    Pilot pilot;
    pilot.position = m.player_location;
    bool press = !options.miss_first_bump_window, taunting = false;
    for (float time = 0; chase.phase != remchase::Phase::Won; time += kTick) {
        if (time > options.max_chase_seconds) return fail(Format("chase not won after %.0f s", options.max_chase_seconds));
        if (chase.phase == remchase::Phase::Dying || chase.phase == remchase::Phase::Lost)
            return fail(Format("Harry died after %.1f s (health 0, %.0f mines hit)", time, r.mines_hit));
        remchase::Input in{pilot.position};
        if (time >= options.hesitate_seconds) in = Fly(pilot, chase, m, press, r.wall_hits);
        else if (pilot.trail.empty() || Length(Sub(pilot.trail.back(), chase.draco.location)) > 40)
            pilot.trail.push_back(chase.draco.location);
        if (chase.draco.phase == remchase::DracoPhase::Taunt && !taunting) ++r.taunts;
        taunting = chase.draco.phase == remchase::DracoPhase::Taunt;
        remchase::Advance(chase, m, in, kTick);
        const auto timeouts = r.bump_timeouts;
        r.pilot_location = pilot.position;
        Count(r, chase, time);
        if (r.bump_timeouts > timeouts) press = true;  // the next window is taken
        r.chase_seconds = time;
    }
    r.health = chase.health;
    log.push_back(Format("GamePlay: %.0f passive bumps, %.0f GameBump window(s), %.0f timed out", r.passive_bumps,
        r.bump_windows, r.bump_timeouts));
    log.push_back(Format("GameBump: Action -> FinalBump -> Spin_Out -> GameWon after %.1f s of chase, health %.0f", r.chase_seconds,
        r.health));
    log.push_back(Format("hazards: %.0f bludger mines dropped, %.0f hit; %.0f blocker wall contacts", r.mines_dropped, r.mines_hit,
        r.wall_hits) + Format("; %.0f Draco taunt(s), %.0f wrong-way popup(s)", r.taunts, r.wrong_way));
    if (r.final_bumps != 1 || r.passive_bumps < m.tuning.bumps_to_win - 1) return fail("the win did not come from 4 bumps and Action");

    // GameWon: TriggerEvent('Win') plays CutScene1.
    const auto run = RunCutscene(*win, route(r.win_graph_tags));
    if (!chase.remembrall_visible && !r.remembrall_arrived) return fail("the Win cutscene did not throw the Remembrall");
    for (int i = 0; i < 72 * 30 && chase.remembrall_visible; ++i) {
        remchase::Advance(chase, m, {pilot.position}, kTick);
        Count(r, chase);
    }
    if (!r.remembrall_arrived) return fail("the Remembrall never reached Harry's mark");
    log.push_back(win->object_name + " (Win): Remembrall thrown along " + m.remembrall_path_tag + " and caught");
    r.change_level = run.change_level;
    const auto* row = FindCampaignRow(remchase::kRemChaseMapId);
    if (!run.completed || run.change_level.empty()) return fail(win->object_name + " never reaches its ChangeLevel line");
    if (!row || run.change_level != row->next_stem)
        return fail("Win ChangeLevel leads to " + run.change_level + ", the campaign row expects " +
            (row ? std::string(row->next_stem) : std::string("no row")));
    log.push_back(win->object_name + " ChangeLevel " + run.change_level + " (campaign next_stem)");
    for (const auto& tag : r.intro_graph_tags) log.push_back("intro Trigger " + tag);
    for (const auto& tag : r.win_graph_tags) log.push_back("win Trigger " + tag);
    r.proof.passed = true;
    r.proof.keys = {"runtime:remchase_won"};
    return r;
}

namespace {
// Cached per census: the plug-in's runtime_proof and its intro proof replay one chase.
const RemChaseProof& CachedRemChase(const wand::Hp1ActorVisualCensus& census) {
    static std::uint64_t cached_census = 0;
    static RemChaseProof cached;
    if (const auto fingerprint = CensusFingerprint(census); cached_census != fingerprint) {
        cached = ProveRemChase(census);
        cached_census = fingerprint;
    }
    return cached;
}
}  // namespace

MapPlugin RemChasePlugin() {
    MapPlugin p;
    p.map_id = remchase::kRemChaseMapId;
    p.name = "Lev2_RemChase Remembrall chase";
    p.route = {
        {StepKind::dispatch, "intro", {}, 0,
         "RemembrallReferee.PostBeginPlay -> GameIntro.BeginState: TriggerEvent('Intro') plays CutScene0 "
         "(GameReferee cues launch Draco and release Harry)"},
        {StepKind::dispatch, "win", {}, 0,
         "chase won by the controller (4 passive bumps, Action in GameBump, Spin_Out): GameWon TriggerEvent('Win') "
         "plays CutScene1"},
    };
    // 'win' only after the Intro played and the controller proof won the chase.
    p.gates = {{"win", {"scene:cutscene0", "tag:gamereferee", "runtime:remchase_won"}}};
    p.runtime_events = {"intro", "win"};
    p.runtime_proof = [](const wand::Hp1ActorVisualCensus& census) { return CachedRemChase(census).proof; };
    // GameIntro.BeginState's TriggerEvent('Intro') is the referee's
    // own broadcast; the same chase run proves it.
    p.runtime_proofs["intro"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view tag, std::string& detail) {
        const auto& run = CachedRemChase(census);
        detail = run.proof.passed ? "RemembrallReferee GameIntro -> " + std::string(tag) + " (CutScene0 ran; chase then won)"
                                  : "chase proof failed: " + run.proof.error;
        return tag == "intro" && run.proof.passed && run.intro_from_referee;
    };
    p.notes = {
        "Lev2_RemChase has no Trigger, Mover, pickup, spell target or TriggerChangeLevel; the only exit is CutScene1's "
        "ChangeLevel Lev2_HogFront_3.unr.",
        "The chase controller (quest_remchase.h) runs headlessly: the autopilot follows Draco's trail through the "
        "BlockAll blockers; BSP walls are not simulated.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
