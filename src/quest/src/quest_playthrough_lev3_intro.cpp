// Playthrough plug-in for campaign map 14, Lev3_Intro ("Hogwarts Main
// Entrance", the Lumos lesson map). Source: the owned dump (hpvr_quest_playthrough_sim --dump
// 14).
//
// Retail critical path: CutScene0 (level load, Hermione) -> touch CutScene50
// in the DADA classroom (TRIGGER DADA1 closes Mover58, last camera line
// TRIGGER SpellLearnTrigger) -> Quirrell's Lumos drawing lesson
// (SpellLearnTrigger0, Spell=HPBase.spelllumas) -> SpellLearnTrigger.Destroyed
// fires Event CUTFLIPBEGIN -> CutScene4 (Trigger enterFlip,
// ChangeLevel Lev3_Lumos.unr). The twins (CutScene1), the fireplace and the
// Bertie Bott card sale (CutScene7, Fred0 merchant -> CutScene3), the
// savepoint and Snape on the third floor (CutScene5) are story steps the
// event graph does not require.
//
// The route is also replayed through the map controller, lev3_intro::Flow,
// which is what the runtime uses to start scenes and request travel.
#include "hpvr/quest_lev3_intro.h"
#include "hpvr/quest_playthrough_lev3_intro.h"
#include "hpvr/quest_playthrough_proofs.h"

#include <algorithm>
#include <map>
#include <sstream>

namespace hpvr::quest::playthrough {
namespace {
using lev3_intro::Action;
using lev3_intro::Command;

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
std::string ObjectName(const wand::Hp1ActorVisualCensus& census, std::int32_t reference) {
    for (const auto& actor : census.actors) if (actor.actor_reference == reference) return Fold(actor.object_name);
    return {};
}

Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Done(std::string target, std::string why) { return {StepKind::signal, std::move(target), {}, 0, std::move(why)}; }
Step Broadcast(std::string tag, std::string why) { return {StepKind::dispatch, std::move(tag), {}, 0, std::move(why)}; }

const char* ActionName(Action action) {
    switch (action) {
    case Action::play_scene: return "play_scene";
    case Action::toggle_door: return "toggle_door";
    case Action::music: return "music";
    case Action::start_lesson: return "start_lesson";
    case Action::grant_lumos: return "grant_lumos";
    case Action::toggle_flip_panel: return "toggle_flip_panel";
    case Action::spawn_card: return "spawn_card";
    case Action::take_beans: return "take_beans";
    case Action::dispatch: return "dispatch";
    case Action::request_travel: return "request_travel";
    }
    return "?";
}
std::string Describe(const Command& c) {
    std::string text = ActionName(c.action);
    if (!c.argument.empty()) text += " " + c.argument;
    if (c.actor) text += " #" + std::to_string(c.actor);
    if (c.action == Action::toggle_door || c.action == Action::toggle_flip_panel) text += c.amount ? " open" : " close";
    else if (c.amount) text += " " + std::to_string(c.amount);
    return text;
}
}  // namespace

ControllerCheck DriveLev3IntroFlow(const wand::Hp1ActorVisualCensus& census, const SimResult& result,
                                   const Lev3IntroReplayOptions& options) {
    ControllerCheck check;
    const auto roles = lev3_intro::LoadCensus(census);
    if (!roles.valid) {
        check.problems.push_back("lev3_intro::LoadCensus rejected the map: " + roles.error);
        return check;
    }
    lev3_intro::Flow flow;
    if (!flow.Bind(roles)) {
        check.problems.push_back("lev3_intro::Flow::Bind failed");
        return check;
    }
    const auto lesson_name = ObjectName(census, roles.lesson);
    const auto savepoint_name = roles.savepoint ? ObjectName(census, roles.savepoint) : std::string{};
    std::map<std::string, CutsceneScript> scripts;
    for (auto& scene : LoadCutsceneScripts(census)) scripts[scene.object_name] = scene;

    double clock = 0;
    std::string travel;
    std::vector<std::string> played, queued;
    unsigned fireplace_dispatches = 0;
    bool lesson_started = false, lumos = false;
    const auto note = [&](const std::string& text) { check.log.push_back(text); };
    const auto problem = [&](const std::string& text) { check.problems.push_back(text); };
    const auto handle = [&](const std::vector<Command>& commands, const std::string& source) {
        for (const auto& c : commands) {
            note(source + ": " + Describe(c));
            switch (c.action) {
            case Action::play_scene: queued.push_back(c.argument); break;
            case Action::request_travel: travel = c.argument; break;
            case Action::start_lesson: lesson_started = c.actor == roles.lesson; break;
            case Action::grant_lumos: lumos = true; break;
            case Action::dispatch: fireplace_dispatches += c.argument == "fireplacefire"; break;
            default: break;
            }
        }
    };
    // One cutscene through the controller: SceneStarted, every Trigger line
    // through ScriptTrigger, ChangeLevel through ScriptChangeLevel, SceneFinished.
    const auto play = [&](const std::string& name) {
        const auto found = scripts.find(name);
        if (found == scripts.end()) { problem("controller asked for " + name + ", which has no script"); return; }
        played.push_back(name);
        handle(flow.SceneStarted(name), name + " start");
        const auto run = RunCutscene(found->second, [&](std::string_view tag) {
            clock += options.seconds_per_trigger_line;
            handle(flow.ScriptTrigger(name, tag, clock), name + " Trigger " + std::string(tag));
        });
        if (!run.change_level.empty()) {
            // The runtime hands the controller the authored argument ("Lev3_Lumos.unr"), not the folded stem.
            std::string argument = run.change_level;
            for (const auto& track : found->second.tracks)
                for (const auto& line : track) {
                    const auto at = Fold(line).find("changelevel");
                    if (at == std::string::npos) continue;
                    auto raw = line.substr(at + 11);
                    raw.erase(0, raw.find_first_not_of(" \t"));
                    if (!raw.empty()) argument = raw;
                }
            handle(flow.ScriptChangeLevel(name, argument), name + " ChangeLevel " + argument);
        }
        handle(flow.SceneFinished(name), name + " finish");
    };
    const auto drain = [&] {
        for (unsigned guard = 0; guard < 16 && !queued.empty(); ++guard) {
            const auto next = queued.front();
            queued.erase(queued.begin());
            play(next);
        }
    };

    handle(flow.Start(), "level load");
    drain();
    if (!flow.Played(roles.greeting)) problem("the level-load scene " + roles.greeting + " did not play");
    if (flow.AllowTouch(roles.exit)) problem("the exit scene " + roles.exit + " accepts a touch before the lesson");

    for (const auto& entry : result.trace) {
        if (!entry.accepted) continue;
        const auto& step = entry.step;
        const auto target = step.target.substr(0, step.target.find('#'));
        clock += 10.0;  // Walking between rooms; keeps the fireplace lockout per scene.
        if (step.kind == StepKind::touch && roles.Scene(target)) {
            if (!flow.AllowTouch(target)) { problem("Flow::AllowTouch refuses " + target + " (stage " +
                std::to_string(static_cast<unsigned>(flow.stage())) + ")"); continue; }
            handle({{Action::play_scene, target}}, "touch " + target);
            drain();
        } else if (step.kind == StepKind::touch && !savepoint_name.empty() && target == savepoint_name) {
            auto copy = flow;
            const auto saved = flow.Serialize();
            if (!copy.Restore(saved)) problem("checkpoint " + saved + " does not restore at " + savepoint_name);
            else note(savepoint_name + ": checkpoint '" + saved + "' restores");
        } else if (step.kind == StepKind::dispatch && roles.Scene(roles.card_sale) &&
                   roles.Scene(roles.card_sale)->tag == step.target) {
            const auto seller = roles.merchants.front().actor_reference;
            const auto commands = flow.Sale(seller, options.beans_at_sale);
            if (commands.empty()) problem("Flow::Sale refuses Fred0 with " + std::to_string(options.beans_at_sale) + " beans");
            handle(commands, "Fred0 sale");
            drain();
        } else if (step.kind == StepKind::signal && target == lesson_name) {
            if (!lesson_started) problem("the lesson finished but the controller never started it");
            handle(flow.LessonFinished(options.lesson_points), "lesson finished");
            drain();
        }
    }

    if (!lumos) problem("the controller never granted Lumos");
    if (!flow.card_awarded() && options.expect_card) problem("the Bertie Bott card was not awarded");
    if (fireplace_dispatches != options.expected_fireplace_dispatches)
        problem("FireplaceFire reached the graph " + std::to_string(fireplace_dispatches) + " times, expected " +
                std::to_string(options.expected_fireplace_dispatches));
    if (flow.door().open()) problem("the DADA door (Mover58) is still open after the lesson scene");
    const auto& graph = result.scenes_played;
    std::string graph_text, flow_text;
    for (const auto& s : graph) graph_text += (graph_text.empty() ? "" : ",") + s;
    for (const auto& s : played) flow_text += (flow_text.empty() ? "" : ",") + s;
    if (played != graph) problem("scene order differs: graph " + graph_text + "; controller " + flow_text);
    note("scenes played by the controller: " + flow_text);
    if (travel.empty()) problem("the controller never requested travel");
    else if (travel != result.exit.stem) problem("controller travels to " + travel + ", graph exit is " + result.exit.stem);
    check.ok = check.problems.empty() && travel == lev3_intro::kNextStem && flow.stage() == lev3_intro::Stage::travel;
    return check;
}

MapPlugin Lev3IntroPlugin() {
    MapPlugin p;
    p.map_id = kLev3IntroMapId;
    p.name = "Lev3_Intro Lumos lesson";
    p.route = {
        Touch("cutscene1", "second-floor landing: Fred1 and George1 run through the JustADoor double door"),
        Touch("savepoint3", "second-floor savepoint"),
        Cast("bronzechest0", "spellaloho", "beans for the twins' card (chests open on Alohomora)"),
        Cast("bronzechest1", "spellaloho", "beans"),
        Cast("bronzechest2", "spellaloho", "beans"),
        Cast("bronzechest4", "spellaloho", "beans"),
        Cast("ironchest0", "spellaloho", "beans"),
        Touch("cutscene7", "fireplace room: the fireplace opens (FireplaceFire x2) and Fred0/George0 step out"),
        Broadcast("wizardcardcut", "Fred0 merchant sale for 25 beans starts WizardCardCut (CutScene3): Bertie Bott card"),
        Touch("cutscene5", "third floor: Snape limps out of the forbidden corridor; Ron and Hermione lead Harry to DADA"),
        Touch("cutscene50", "DADA classroom: TRIGGER DADA1 closes Mover58, Quirrell_024, TRIGGER SpellLearnTrigger"),
        Cast("spelllearntrigger0", "spelllumas", "Quirrell's Lumos drawing lesson (Spell=HPBase.spelllumas, LumosPattern)"),
        Done("spelllearntrigger0", "lesson destroyed: TriggerNext fires CUTFLIPBEGIN (CutScene4, enterFlip, ChangeLevel Lev3_Lumos)"),
    };
    p.gates = {
        // Fred0 sells only after CutScene7 brings him out of the fireplace.
        {"wizardcardcut", {"scene:cutscene7"}},
        // The lesson exists only once CutScene50 fired its tag.
        {"spelllearntrigger0", {"scene:cutscene50"}},
        // CutScene4's r40 touch volume sits past the enterFlip panel inside the
        // closed classroom; it starts from the lesson Event.
        {"cutscene4", {"learn:spelllumas"}},
    };
    p.notes = {
        "Lev3_Intro: rooms and stairs are not simulated. The landing, fireplace room and third floor are open to walk; "
        "nothing in the event graph orders CutScene5 (Snape) before CutScene50.",
        "Beans for the card sale come from chests and vases (and earlier maps); the sim does not count beans, "
        "the controller replay sells with 25.",
        "Gate: CutScene4 is never walked into (its touch volume is behind the closed DADA door and the flip panel).",
    };
    p.controller_check = [](const wand::Hp1ActorVisualCensus& census, const SimResult& result) {
        return DriveLev3IntroFlow(census, result, {});
    };
    // The sale broadcast needs Fred0's bump through the shipped gate
    // (merchant::DecideBumpSale, as AdvanceLev3Intro runs it) to start the card scene.
    p.runtime_proofs["wizardcardcut"] = [](const wand::Hp1ActorVisualCensus& census, std::string_view sent, std::string& detail) {
        return ControllerSent(PlayWizardCardSale(census, kLev3IntroMapId), sent, detail);
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
