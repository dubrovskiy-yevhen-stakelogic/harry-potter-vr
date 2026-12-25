// Playthrough plug-in for map 20, Lev3_Troll. The chase and the washroom
// fight are not event-graph content: they run in the map controller
// hpvr::quest::troll::TrollChapter (quest_troll_chapter.h). This plug-in runs
// that controller inside the simulator, wired as in the runtime:
//   - every cutscene `trigger` tag goes to TrollChapter::OnEvent first and the
//     tags it returns are dispatched into the MapEventGraph;
//   - `drive chase` / `drive fight` advance TrollChapter::Advance with a bot
//     Harry and dispatch ChapterOutput::dispatch into the graph.
// So the exit is proven by the real controller, not by hand-written broadcasts.
//
// Retail critical path: CutScene0 (level load) -> trigger EricSezRUN -> BossEncounterTrigger0
// starts the chase -> BossTrollChase0 runs the 60-point chain, ClassProximity triggers drop
// TrollDoor1..11 -> PP49 EventToSend StartTrollBossCutScene -> CutScene1 -> trigger bathroomron
// (fight) and BTrollEncounterTrigger (forced fast Flipendo, arena fence) -> Ron's levitated club
// concusses BathroomTroll0 -> Event VictoryCutscene -> CutScene3 -> ChangeLevel Lev3_Quid2.
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_playthrough_bank.h"
#include "hpvr/quest_troll_chapter.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace hpvr::quest::playthrough {
namespace {
namespace t = ::hpvr::quest::troll;

// Bot Harry for the chase: starts this far ahead of the route head (PP65) and
// runs flat out (Harry GroundSpeed 300 uu/s) along the route height.
constexpr float kChaseLead = 420.F, kHarrySpeed = 300.F, kChaseStopX = 15400.F, kChaseStep = .02F;
// Harry's fight spot in the washroom (CutScene1 leaves him at CutMark19).
constexpr float kFightStep = .05F;

std::string Format(const char* format, double a, double b = 0, double c = 0) {
    char text[160];
    std::snprintf(text, sizeof text, format, a, b, c);
    return text;
}

class TrollRuntime final : public MapRuntime {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) {
        if (!t::LoadTrollMapLayout(census, layout_, error)) return false;
        // The Quest build fights on the cooked clip lengths (PREPARED_TROLL pins them)
        if (!chapter_.Load(layout_, t::CookedClipConfig())) {
            if (error) *error = "TrollChapter::Load rejected the layout";
            return false;
        }
        const auto& chain = chapter_.layout().course.chain;
        harry_ = {chain.front().location[0] + kChaseLead, chain.front().location[1], 0};
        fight_spot_ = HarryFightSpot(census, chapter_.layout());
        return true;
    }

    std::vector<std::string> OnTag(std::string_view tag) override {
        auto out = chapter_.OnEvent(tag);
        tags_seen_.push_back(std::string(tag));
        return out.dispatch;
    }

    bool Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary,
               std::string& problem) override {
        if (action == "fight") return Fight(dispatch, summary, problem);
        if (action == "save") return Save(summary, problem);
        if (action == "caught") return Caught(dispatch, summary, problem);
        if (action == "chase") return Chase(kChaseStopX, true, dispatch, summary, problem);
        if (action.starts_with("chase@")) {
            float stop = 0;
            try { stop = std::stof(std::string(action.substr(6))); } catch (...) { problem = "bad chase target"; return false; }
            return Chase(std::min(stop, kChaseStopX), false, dispatch, summary, problem);
        }
        problem = "unknown troll action " + std::string(action);
        return false;
    }

    [[nodiscard]] std::unique_ptr<MapRuntime> Clone() const override { return std::make_unique<TrollRuntime>(*this); }
    // The scene banks the chapter snapshot (TROLL_WORLD) and, like
    // RestoreTrollChapterRuntime, restores a chase from it into a fresh chapter.
    // A checkpoint in the washroom restarts the fight there, which the route
    // never needs.
    [[nodiscard]] std::optional<std::string> SaveState() const override {
        const auto chapter = t::SaveChapterSnapshot(chapter_.Snapshot());
        if (chapter.empty()) return std::nullopt;
        return (bank::Writer("TROLLSIM1") << chapter << harry_ << chase_seconds_ << has_snapshot_
                                          << (has_snapshot_ ? t::SaveChapterSnapshot(snapshot_) : std::string{}) << saved_harry_).str();
    }
    bool RestoreState(std::string_view state) override {
        std::string chapter, retry;
        t::Vec harry{}, saved_harry{};
        float seconds = 0;
        bool has_retry = false;
        bank::Reader in(state, "TROLLSIM1");
        in >> chapter >> harry >> seconds >> has_retry >> retry >> saved_harry;
        t::ChapterSnapshot snapshot, retry_snapshot;
        if (!in.done() || !t::RestoreChapterSnapshot(chapter, snapshot) || (has_retry && !t::RestoreChapterSnapshot(retry, retry_snapshot)))
            return false;
        if (snapshot.phase == t::ChapterPhase::chase) {
            if (!chapter_.Restore(snapshot)) return false;
        } else if (snapshot.phase != t::ChapterPhase::intro || chapter_.phase() != t::ChapterPhase::intro) {
            return false;
        }
        harry_ = harry;
        chase_seconds_ = seconds;
        has_snapshot_ = has_retry;
        snapshot_ = retry_snapshot;
        saved_harry_ = saved_harry;
        return true;
    }

private:
    // Runs the chase until Harry reaches `stop_x` (segment) or, with `to_end`,
    // until the chase troll is destroyed at PP61.
    bool Chase(float stop_x, bool to_end, std::vector<std::string>& dispatch, std::string& summary, std::string& problem) {
        if (chapter_.phase() == t::ChapterPhase::intro || !chapter_.chase_input()) {
            if (chapter_.phase() != t::ChapterPhase::chase) {
                problem = "the chase never started (BossEncounterTrigger0 / EricSezRUN not seen by the controller)";
                return false;
            }
        }
        const auto& chain = chapter_.layout().course.chain;
        unsigned doors = 0;
        float seconds = 0;
        for (int i = 0; i < 200000; ++i) {
            if (!to_end && harry_[0] >= stop_x) break;
            if (to_end && chapter_.chase_troll().state == t::ChaseState::destroyed) break;
            if (chapter_.chase_input()) harry_[0] = std::min(kChaseStopX, harry_[0] + kHarrySpeed * kChaseStep);
            harry_[2] = t::RouteHeightAt(chain, harry_[0]);
            const auto out = chapter_.Advance(kChaseStep, harry_, false);
            seconds += kChaseStep;
            chase_seconds_ += kChaseStep;
            for (const auto& tag : out.dispatch) {
                dispatch.push_back(tag);
                doors += tag.starts_with("trolldoor") ? 1U : 0U;
            }
            if (out.harry_killed) {
                problem = "BossTrollChase0 killed Harry at x " + Format("%.0f", harry_[0]);
                return false;
            }
            if (out.pit_damage_per_second > 0) {
                problem = "Harry fell into a pit at x " + Format("%.0f", harry_[0]);
                return false;
            }
            if (!to_end && !chapter_.chase_input() && chapter_.phase() != t::ChapterPhase::chase) break;
        }
        if (to_end && chapter_.chase_troll().state != t::ChaseState::destroyed) {
            problem = "the chase troll never reached PP61";
            return false;
        }
        summary = Format("harry x %.0f after %.1f s, %.0f door drops", harry_[0], seconds, doors);
        return true;
    }

    // savepoint1 checkpoint effect: the runtime snapshots the chase.
    bool Save(std::string& summary, std::string& problem) {
        if (chapter_.phase() != t::ChapterPhase::chase) { problem = "no chase to checkpoint"; return false; }
        snapshot_ = chapter_.Snapshot();
        saved_harry_ = harry_;
        has_snapshot_ = true;
        summary = Format("chase snapshot at harry x %.0f", harry_[0]);
        return true;
    }
    // Harry stops running: the troll must catch and club him (retail
    // KillHarryWithClub), then the retry restores the savepoint snapshot.
    bool Caught(std::vector<std::string>& dispatch, std::string& summary, std::string& problem) {
        if (!has_snapshot_) { problem = "no savepoint snapshot to retry from"; return false; }
        const auto& chain = chapter_.layout().course.chain;
        bool killed = false;
        float seconds = 0;
        for (int i = 0; i < 100000 && !killed; ++i) {
            harry_[2] = t::RouteHeightAt(chain, harry_[0]);
            const auto out = chapter_.Advance(kChaseStep, harry_, false);
            seconds += kChaseStep;
            for (const auto& tag : out.dispatch) dispatch.push_back(tag);
            killed = out.harry_killed;
            if (chapter_.phase() == t::ChapterPhase::washroom_cutscene) break;
        }
        if (!killed) { problem = "the troll never caught a standing Harry"; return false; }
        if (!chapter_.Restore(snapshot_)) { problem = "TrollChapter::Restore rejected the savepoint snapshot"; return false; }
        harry_ = saved_harry_;
        if (!chapter_.chase_input() || chapter_.phase() != t::ChapterPhase::chase) {
            problem = "the restored chase does not resume (encounter/phase lost)";
            return false;
        }
        summary = Format("clubbed after %.1f s, retry from harry x %.0f", seconds, harry_[0]);
        return true;
    }

    // Harry defends himself and Ron with (forced fast) Flipendo until Ron's
    // levitated club concusses the troll and it broadcasts its victory Event.
    bool Fight(std::vector<std::string>& dispatch, std::string& summary, std::string& problem) {
        if (!chapter_.fight().started || chapter_.phase() != t::ChapterPhase::fight) {
            problem = "the washroom fight has not started (CutScene1 'trigger bathroomron' not seen by the controller)";
            return false;
        }
        if (!chapter_.force_fast_flipendo()) {
            problem = "Harry cannot cast: BossEncounterTrigger1 (BTrollEncounterTrigger, ForceSpellType 13) never fired";
            return false;
        }
        const t::Vec harry = fight_spot_;
        float seconds = 0;
        unsigned flips = 0;
        bool won = false;
        for (int i = 0; i < 8000 && !won; ++i) {
            const auto out = chapter_.Advance(kFightStep, harry, false);
            seconds += kFightStep;
            for (const auto& tag : out.dispatch) {
                dispatch.push_back(tag);
                won = won || tag == chapter_.layout().washroom.victory_event;
            }
            for (const auto& object : chapter_.fight().objects)
                if (object.flying) {
                    const auto at = object.position;
                    if (!chapter_.Flipendo(at, 5).boss.empty()) ++flips;
                    break;
                }
        }
        if (!won) {
            problem = "BathroomTroll0 never broadcast its victory Event in " + Format("%.0f", seconds) + " s";
            return false;
        }
        summary = Format("victory after %.1f s, %.0f Flipendo hits", seconds, flips);
        return true;
    }

    // Where the fight cutscene (CutScene1) leaves Harry: the last `moveto` of
    // the cast slot that holds HarryPotter.Harry (CutMark19 on owned data).
    // Falls back to Ron's spot when the scene does not move Harry.
    static t::Vec HarryFightSpot(const wand::Hp1ActorVisualCensus& census, const t::TrollMapLayout& layout) {
        const auto fold = [](std::string text) {
            for (auto& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
            return text;
        };
        const auto& ron = layout.washroom.ron.center;
        t::Vec spot{ron[0], ron[1], ron[2]};
        std::int32_t harry = 0;
        for (const auto& a : census.actors) if (fold(a.qualified_class_name) == "harrypotter.harry") harry = a.actor_reference;
        for (const auto& scene : census.actors) {
            if (fold(scene.qualified_class_name) != "hpbase.cutscene" || fold(scene.object_name) != layout.fight_cutscene) continue;
            int slot = -1;
            for (const auto& p : scene.serialized_properties)
                if (fold(p.name) == "cast" && p.object_reference_serialized && p.object_reference == harry) slot = p.array_index < 0 ? 0 : static_cast<int>(p.array_index);
            if (slot < 0 || slot > 9) break;
            const auto script = "cast" + std::to_string(slot) + "script";
            std::string mark;
            int best = -1;
            for (const auto& p : scene.serialized_properties) {
                if (fold(p.name) != script || !p.text_value_serialized || p.array_index < best) continue;
                const auto line = fold(p.text_value);
                if (line.starts_with("moveto ")) { mark = line.substr(7); best = static_cast<int>(p.array_index); }
            }
            while (!mark.empty() && (mark.back() == ' ' || mark.back() == '\t' || mark.back() == '\r')) mark.pop_back();
            for (const auto& a : census.actors)
                if (!mark.empty() && fold(a.object_name) == mark)
                    spot = {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z};
        }
        return spot;
    }

    t::TrollMapLayout layout_;
    t::TrollChapter chapter_;
    t::Vec harry_{}, fight_spot_{}, saved_harry_{};
    t::ChapterSnapshot snapshot_;
    bool has_snapshot_ = false;
    float chase_seconds_ = 0;
    std::vector<std::string> tags_seen_;
};

Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Drive(std::string action, std::string why) { return {StepKind::drive, std::move(action), {}, 0, std::move(why)}; }
}  // namespace

MapPlugin TrollChasePlugin() {
    MapPlugin p;
    p.map_id = 20;
    p.name = "Lev3_Troll troll chase and washroom fight";
    p.runtime = [](const wand::Hp1ActorVisualCensus& census, std::string* error) -> std::unique_ptr<MapRuntime> {
        auto runtime = std::make_unique<TrollRuntime>();
        if (!runtime->Load(census, error)) return nullptr;
        return runtime;
    };
    p.route = {
        Touch("trigger14", "Harry runs out of the entrance: MU3 (JS_troll_run_loop)"),
        Touch("trigger10", "CueChaseMusic"),
        Drive("chase@13565", "run ahead of BossTrollChase0 to the mid-chase checkpoint; the troll drops the TrollDoors it passes"),
        Touch("savepoint1", "mid-chase savepoint"),
        Drive("chase", "the troll reaches PP49 (StartTrollBossCutScene, bStopBossEncounter) and is destroyed at PP61"),
        Drive("fight", "Flipendo the thrown pipes, toilets, sinks, stones and wood until Ron's club concusses BathroomTroll0"),
    };
    // The chase starts from CutScene0's last camera line (EricSezRUN). The
    // fight needs CutScene1 played (it triggers bathroomron and
    // BTrollEncounterTrigger). CutScene3 keeps the class default
    // bTouchStarts=True: it may only start from the troll's VictoryCutscene
    // broadcast, never by walking in.
    p.gates = {{"trigger14", {"tag:ericsezrun"}},
               {"trigger10", {"tag:ericsezrun"}},
               {"chase@13565", {"tag:ericsezrun"}},
               {"chase", {"tag:ericsezrun"}},
               {"savepoint1", {"drive:chase@13565"}},
               {"fight", {"scene:cutscene1", "tag:btrollencountertrigger"}},
               {"cutscene3", {"tag:victorycutscene"}}};
    p.notes = {
        "The chase and the fight run in the real map controller (troll::TrollChapter) with a bot Harry at 300 uu/s that "
        "starts 420 uu ahead of PP65, and Flipendos the first flying throwable each 0.05 s tick in the fight.",
        "Geometry is not simulated: the bot follows the route height (RouteHeightAt); pits, BlockAll guides and the "
        "VR auto-vault are the chase module's own tests.",
        "BossTrollChase0 is not an event-graph node; the TrollDoor ClassProximity triggers are fired by the controller "
        "as trolldoor1..11 broadcasts, as the runtime hook dispatches them."};
    return p;
}

}  // namespace hpvr::quest::playthrough
