// Playthrough plug-in for map 24, Lev5_fluffy. See quest_playthrough_fluffy.h.
//
// Retail critical path:
//   level load: CutScene4 (bLevelLoadStarts) -> Trigger Library2 -> CutScene7
//   -> Trigger CommonRoomCut -> CutScene5 -> trigger ChadCutscene -> CutScene1
//   (Harry is teleported into the forbidden-corridor hall and released);
//   free roam: savepoint0, CutScene0 (Ron/Hermione backtrack), Trigger1 ->
//   Slience; CutScene2 touch at the Fluffy door -> ... Release, Trigger
//   BossEncounterTrigger (event-less: the encounter starts on Fluffy);
//   boss fight: all three heads asleep -> Fluffy falls -> TriggerEvent
//   FluffySleep -> CutScene3 -> Trigger WalkthisWay, Trigger FluffyDefeated
//   (trapdoor), ChangeLevel Lev5_snare.unr.
#include "hpvr/quest_playthrough_fluffy.h"

#include "hpvr/quest_fluffy_level.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>

namespace hpvr::quest::playthrough::fluffy_run {
namespace {
namespace fl = ::hpvr::quest::fluffy_level;
namespace fb = ::hpvr::quest::fluffy;
using Vec = fb::Vec;

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
std::string Fmt(const char* format, double a, double b = 0, double c = 0, double d = 0) {
    char text[200];
    std::snprintf(text, sizeof text, format, a, b, c, d);
    return text;
}
Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Broadcast(std::string tag, std::string why) { return {StepKind::dispatch, std::move(tag), {}, 0, std::move(why)}; }

const char* HeadName(unsigned head) { return head == fb::kLeft ? "L" : head == fb::kMiddle ? "M" : "R"; }
float Distance2(const Vec& a, const Vec& b) { return std::hypot(a[0] - b[0], a[1] - b[1]); }

// A cutscene's Locs[] alias (CutLoc{HPLOC2 -> CutMark62} is where CutScene2
// moves Harry before it releases him).
const wand::Hp1ActorVisual* CutLoc(const wand::Hp1ActorVisualCensus& census, std::int32_t scene, std::string_view alias) {
    for (const auto& a : census.actors) {
        if (a.actor_reference != scene) continue;
        for (const auto& p : a.serialized_properties) {
            if (Fold(p.name) != "locs" || !p.object_reference_serialized || Fold(p.text_value) != alias) continue;
            for (const auto& target : census.actors) if (target.actor_reference == p.object_reference) return &target;
        }
    }
    return nullptr;
}
Vec Location(const wand::Hp1ActorVisual& a) { return {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z}; }

// The arena the bot may stand in: between Fluffy and the FluffyDoors (which
// CutScene2 closes behind the party), and between the outermost BlockPlayer
// posts sideways. BSP is not simulated; this box stands in for the room walls.
struct Arena { float x0, x1, y0, y1; };
Arena ArenaOf(const fl::Level& level, const wand::Hp1ActorVisualCensus& census) {
    Arena a{level.boss.location[0], level.boss.location[0] + 1000.F, 1.e9F, -1.e9F};
    for (const auto& b : level.blockers) { a.y0 = std::min(a.y0, b.center[1]); a.y1 = std::max(a.y1, b.center[1]); }
    for (const auto ref : level.doors)
        for (const auto& actor : census.actors)
            if (actor.actor_reference == ref) a.x1 = std::min(a.x1, actor.location_unreal.x - 20.F);
    return a;
}

// A standing spot from which the flute reaches `head` (closest head, inside
// its cone and range) and that no BlockPlayer pushes Harry out of.
bool FindSpot(const fl::Level& level, const Arena& arena, unsigned head, float z, float half_height, Vec& spot) {
    const auto& c = level.boss;
    const auto f = fb::Forward(c);
    const auto p = fb::ProjectedHead(c, head);
    const Vec ideal{p[0] + f[0] * 150.F, p[1] + f[1] * 150.F, z};
    float best = std::numeric_limits<float>::max();
    bool found = false;
    for (float x = arena.x0; x <= arena.x1; x += 4.F)
        for (float y = arena.y0; y <= arena.y1; y += 4.F) {
            const Vec q{x, y, z};
            if (fb::ClosestHead(c, q) != head || !fb::AttackableByHead(c, head, q)) continue;
            const auto pushed = fl::ResolvePlayer(level.blockers, q, c.harry_radius, half_height);
            if (Distance2(pushed, q) > .01F) continue;
            const float d = Distance2(q, ideal);
            if (d < best) { best = d; spot = q; found = true; }
        }
    return found;
}

std::string StepLabel(const Step& step) {
    static constexpr const char* kinds[] = {"touch", "spell", "star", "signal", "dispatch", "learn", "wait", "place"};
    return std::string(kinds[static_cast<unsigned>(step.kind)]) + " " + step.target;
}

class Fight {
public:
    Fight(const wand::Hp1ActorVisualCensus& census, const FightOptions& options) : census_(census), options_(options) {}

    bool Load(std::string& problem) {
        std::string error;
        if (!fl::Load(census_, level_, &error)) { problem = "fluffy_level::Load: " + error; return false; }
        if (!fl::Start(runtime_, level_, options_.seed)) { problem = "fluffy_level::Start rejected the config"; return false; }
        // fluffy_level::Load reads CutScene3's ChangeLevel; the sim checks it against the campaign row.
        log_.push_back("controller exit stem " + level_.exit_stem + ", " + std::to_string(level_.blockers.size()) +
                       " BlockPlayers, encounter #" + std::to_string(level_.encounter.actor));
        return true;
    }

    // Hook 2: every graph actor_trigger goes to the controller first.
    void ForwardActorTriggers(const Session& session, FightReport& report) {
        for (const auto& node : session.graph().nodes()) {
            const auto name = session.NameOf(node.actor_reference);
            if (forwarded_.contains(node.actor_reference) || !session.Seen("actor:" + name)) continue;
            forwarded_.insert(node.actor_reference);
            fl::FrameOutput out;
            const bool handled = fl::HandleActorTrigger(runtime_, node.actor_reference, out);
            if (!handled) continue;
            log_.push_back("actor_trigger " + name + " -> controller");
            if (node.actor_reference == level_.encounter.actor) report.encounter = runtime_.encounter;
            for (const auto& change : level_.prop_changers)
                if (change.actor == node.actor_reference) report.props_applied = true;
        }
    }

    // The boss fight with a bot Harry, from the CutScene2 release to the win.
    bool Run(FightReport& report) {
        if (!runtime_.encounter) { report.problem = "BossEncounterTrigger0 never reached the controller"; return false; }
        for (unsigned i = 0; i < fb::kHeads; ++i) { report.listen[i] = runtime_.boss.heads[i].listen; report.sleep[i] = runtime_.boss.heads[i].sleep; }
        const auto* release = CutLoc(census_, level_.intro_cutscene, "hploc2");
        if (!release) { report.problem = "the intro cutscene has no Locs entry HPLOC2 (its release mark)"; return false; }
        harry_ = Location(*release);
        const auto arena = ArenaOf(level_, census_);
        std::array<Vec, fb::kHeads> spots{};
        for (unsigned h = 0; h < fb::kHeads; ++h) {
            if (!FindSpot(level_, arena, h, harry_[2], options_.harry_half_height, spots[h])) {
                report.problem = std::string("no standing spot inside the BlockPlayer fence reaches head ") + HeadName(h);
                return false;
            }
            log_.push_back(std::string("spot ") + HeadName(h) + Fmt(" (%.0f, %.0f)", spots[h][0], spots[h][1]));
        }
        // CutScene2's Release: HarryL502.CutRelease swaps in the flute.
        fl::FrameInput in;
        in.harry = harry_;
        in.released = true;
        auto out = fl::Advance(runtime_, in);
        Consume(out, report);
        report.flute_equipped = runtime_.flute.equipped;
        if (!report.flute_equipped) {
            report.problem = Fmt("CutRelease at HPLOC2 (%.0f, %.0f) did not equip the flute (%.0f uu from Fluffy)", harry_[0], harry_[1],
                                 ::hpvr::quest::flute::Distance3(harry_, level_.boss.location));
            return false;
        }
        std::set<unsigned> logged_asleep;
        float stuck = 0;
        for (float t = 0; t < options_.max_seconds && !runtime_.won; t += options_.step_seconds) {
            // Target: the head with the longest sleep window that is not asleep
            // (the HUD shows the shuffled timers; longest first keeps all three down together).
            int target = -1;
            for (unsigned h = 0; h < fb::kHeads; ++h) {
                const auto& head = runtime_.boss.heads[h];
                if (fb::Sleeping(head) || head.phase == fb::HeadPhase::AllAsleep) continue;
                if (target < 0 || head.sleep > runtime_.boss.heads[static_cast<unsigned>(target)].sleep) target = static_cast<int>(h);
            }
            bool play = false;
            if (target >= 0) {
                const auto& spot = spots[static_cast<unsigned>(target)];
                const float d = Distance2(harry_, spot);
                if (d <= 1.F) play = true;
                else if (!runtime_.flute.playing) {
                    // Locomotion is locked while playing, so the bot stops first.
                    const float stride = std::min(d, options_.harry_speed * options_.step_seconds);
                    Vec next{harry_[0] + (spot[0] - harry_[0]) / d * stride, harry_[1] + (spot[1] - harry_[1]) / d * stride, harry_[2]};
                    next = fl::ResolvePlayer(runtime_.level.blockers, next, level_.boss.harry_radius, options_.harry_half_height);
                    stuck = Distance2(next, harry_) < .05F ? stuck + options_.step_seconds : 0;
                    if (stuck > 2.F) { report.problem = Fmt("Harry is stuck at (%.0f, %.0f) on the way to a head spot", harry_[0], harry_[1]); return false; }
                    harry_ = next;
                }
            }
            in = {};
            in.harry = harry_;
            in.seconds = options_.step_seconds;
            in.trigger_held = play;
            in.near_mouth = true;  // The bot holds the flute at the mouth.
            out = fl::Advance(runtime_, in);
            report.seconds = t + options_.step_seconds;
            Consume(out, report);
            for (unsigned h = 0; h < fb::kHeads; ++h)
                if (out.boss.fell_asleep[h]) {
                    report.order.push_back(h);
                    log_.push_back(Fmt("t=%.1f head ", report.seconds) + HeadName(h) + " falls asleep");
                }
        }
        if (!runtime_.won) { report.problem = Fmt("Fluffy still awake after %.0f s", options_.max_seconds); return false; }
        report.won = true;
        return true;
    }

    std::vector<std::string>& log() { return log_; }
    const fl::Runtime& runtime() const { return runtime_; }

private:
    void Consume(const fl::FrameOutput& out, FightReport& report) {
        if (out.play.lulled) ++report.lulls;
        else if (out.flute == ::hpvr::quest::flute::Change::Started) ++report.misses;
        if (out.boss.attack_head >= 0) ++report.attacks;
        if (out.damage > 0) { ++report.bites; report.damage += out.damage; }
        report.blockers_removed += out.blockers_removed;
        for (const auto& tag : out.dispatch) { report.dispatch.push_back(tag); pending_.push_back(tag); }
    }

public:
    std::vector<std::string> pending_;  // Controller dispatch tags not yet fired into the graph.

private:
    const wand::Hp1ActorVisualCensus& census_;
    FightOptions options_;
    fl::Level level_;
    fl::Runtime runtime_;
    Vec harry_{};
    std::set<std::int32_t> forwarded_;
    std::vector<std::string> log_;
};
// The unified run (DefaultPlugins -> RunMap) accepts
// `dispatch fluffysleep` only when fluffy_run::Run wins the real
// fluffy_level::Runtime fight with the bot Harry (default FightOptions, seed 1)
// and the controller itself dispatches FluffySleep. Cached per census.
struct SleepProof {
    bool won{};
    std::string detail;
};
const SleepProof& CachedSleepProof(const wand::Hp1ActorVisualCensus& census) {
    static const wand::Hp1ActorVisualCensus* cached_census = nullptr;
    static std::size_t cached_actors = 0;
    static SleepProof cached;
    if (cached_census != &census || cached_actors != census.actors.size()) {
        cached_census = &census;
        cached_actors = census.actors.size();
        RunOptions quick;
        quick.necessity = false;
        const auto proof = Run(census, FightOptions{}, quick);
        const auto& f = proof.fight;
        const bool sent = std::ranges::find(f.dispatch, std::string(fl::kSleepEvent)) != f.dispatch.end();
        cached.won = f.won && sent && proof.sim.passed;
        cached.detail = f.won ? Fmt("fluffy_level::Runtime (seed 1): won in %.1f s, %.0f bites, %.0f lunges", f.seconds, f.bites, f.attacks) +
                                    (sent ? ", controller dispatched FluffySleep" : ", controller never dispatched FluffySleep") +
                                    (proof.sim.passed ? "" : "; controller route did not reach " + proof.sim.expected_next)
                              : "fluffy_level::Runtime fight not won: " + f.problem;
    }
    return cached;
}
}  // namespace

MapPlugin Plugin() {
    MapPlugin p;
    p.map_id = kLev5FluffyMapId;
    p.name = "Lev5_fluffy Fluffy and the flute";
    p.route = {
        Touch("savepoint0", "checkpoint in the 3rd-floor hall (optional)"),
        Touch("cutscene0", "Ron and Hermione backtrack at the corner (presentation)"),
        Touch("trigger1", "Slience: the corridor music stops before Fluffy's door (presentation)"),
        Touch("cutscene2", "Fluffy intro at the door: FluffyDoors open and close, Trigger BossEncounterTrigger"),
        Broadcast("fluffysleep", "fluffy_level::Runtime: all three heads asleep, Fluffy falls, TriggerEvent FluffySleep"),
    };
    // CutScene1 teleports Harry from the common room into the forbidden-corridor
    // hall; nothing in the hall is reachable before it. The FluffySleep event
    // needs the encounter (the controller ignores the flute before it).
    const std::vector<std::string> hall{"scene:cutscene1"};
    p.gates = {
        {"savepoint0", hall}, {"cutscene0", hall}, {"trigger0", hall}, {"trigger1", hall}, {"cutscene2", hall},
        // Trigger2 (fatlady portrait hole) is in the common room, which CutScene5
        // leaves by cutscene only (no free roam before CutScene1 teleports Harry).
        {"trigger2", {"scene:never"}},
        {"fluffysleep", {"actor:bossencountertrigger0"}},
    };
    // Explorer previews: the controller's win broadcast (still gated on the encounter).
    p.runtime_events = {std::string(fl::kSleepEvent)};
    p.runtime_proofs[std::string(fl::kSleepEvent)] = [](const wand::Hp1ActorVisualCensus& census, std::string_view tag,
                                                        std::string& detail) {
        const auto& proof = CachedSleepProof(census);
        detail = proof.detail;
        return tag == fl::kSleepEvent && proof.won;
    };
    p.notes = {
        "The fight is fluffy_level::Runtime; fluffy_run::Run fires the controller's own dispatch; in the unified run the "
        "authored `dispatch fluffysleep` carries a runtime proof that wins that fight first.",
        "Spatial gates stand in for the common room / hall split (CutScene1 teleport); BSP is not simulated.",
    };
    return p;
}

ProofResult Run(const wand::Hp1ActorVisualCensus& census, const FightOptions& fight_options, const RunOptions& options) {
    ProofResult proof;
    auto& result = proof.sim;
    auto& report = proof.fight;
    const auto plugin = Plugin();
    result.map_id = plugin.map_id;
    result.plugin = plugin.name;
    result.mode = "route+controller";
    if (const auto* row = FindSimMap(plugin.map_id)) {
        result.map_stem = QuestLevelStem(row->package_path);
        result.expected_next = std::string(row->next_stem);
    }
    Session session;
    std::string error;
    result.loaded = session.Load(plugin.map_id, census, &error);
    result.error = error;
    if (!result.loaded) return proof;
    Fight fight(census, fight_options);
    if (!fight.Load(report.problem)) { result.loaded = false; result.error = report.problem; return proof; }
    session.SetAutoSignalActors(plugin.auto_signal_actors);
    session.SetGates(plugin.gates);
    session.StartLevel();
    fight.ForwardActorTriggers(session, report);
    for (const auto& note : plugin.notes) result.assumptions.push_back(note);

    const auto apply = [&](const Step& step) {
        TraceEntry entry{step, false, {}};
        std::string problem;
        entry.accepted = session.Apply(step, &entry.effects, &problem);
        if (!entry.accepted) result.warnings.push_back("step " + std::to_string(result.trace.size() + 1) + " (" + StepLabel(step) + ") rejected: " + problem);
        result.trace.push_back(std::move(entry));
        fight.ForwardActorTriggers(session, report);
        return result.trace.back().accepted;
    };
    for (const auto& step : plugin.route) {
        if (session.exit().reached) break;
        if (step.kind == StepKind::dispatch && step.target == fl::kSleepEvent) {
            // The controller, not the route, produces FluffySleep.
            if (!fight.Run(report)) { result.warnings.push_back("boss fight: " + report.problem); break; }
            for (const auto& tag : fight.pending_)
                (void)apply(Broadcast(tag, "fluffy_level::Runtime FrameOutput::dispatch (seed " + std::to_string(fight_options.seed) + ")"));
            fight.pending_.clear();
            continue;
        }
        (void)apply(step);
    }
    for (auto& line : fight.log()) result.assumptions.push_back("fight: " + line);
    if (report.won)
        result.assumptions.push_back(Fmt("fight: seed %.0f won in %.1f s, %.0f bites (%.0f damage)", fight_options.seed, report.seconds,
                                         report.bites, report.damage) +
                                     Fmt(", %.0f lunges, %.0f lulls, %.0f misses", report.attacks, report.lulls, report.misses) +
                                     ", BlockPlayers removed " + std::to_string(report.blockers_removed));
    for (const char* key : {"scene:cutscene1", "scene:cutscene2", "scene:cutscene3", "mover:mover3", "mover:mover3@2",
                            "mover:mover5", "mover:mover5@2", "mover:mover7", "mover:mover9", "tag:bossencountertrigger",
                            "tag:walkthisway", "tag:fluffydefeated", "tag:fluffysleep"})
        if (session.Seen(key)) proof.keys_seen.emplace_back(key);
    result.exit = session.exit();
    for (const auto& a : session.assumptions()) result.assumptions.push_back(a);
    for (const auto& w : session.warnings()) result.warnings.push_back(w);
    result.stars = session.graph().star_count();
    result.cutscenes_run = session.cutscenes_run();
    result.nodes = static_cast<std::uint32_t>(session.graph().nodes().size());
    result.cutscenes = static_cast<std::uint32_t>(session.cutscenes().size());
    if (!result.exit.reached) result.blockers = session.Diagnose();
    else if (result.exit.stem != result.expected_next)
        result.warnings.push_back("exit leads to " + result.exit.stem + ", campaign table expects " + result.expected_next);
    result.passed = result.loaded && result.exit.reached && result.exit.stem == result.expected_next && report.won;
    // Necessity of the authored route (graph + gates), with the broadcast standing in for the fight.
    if (options.necessity) {
        auto authored = RunRoute(plugin.map_id, census, plugin, options);
        result.required_steps = authored.required_steps;
        result.optional_steps = authored.optional_steps;
    }
    return proof;
}

}  // namespace hpvr::quest::playthrough::fluffy_run
