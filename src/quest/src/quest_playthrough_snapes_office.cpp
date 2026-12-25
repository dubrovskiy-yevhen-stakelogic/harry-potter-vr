// Map 29 Snapes_Office: the end scene for the headless playthrough sim.
//
// Source: the owned map (CutScene1/CutScene2 scripts, 13 Dispatchers).
//
//   level load  CutScene1 (StartScene): Snape walks to his office, the twins sneak in,
//               `Trigger SnapeDoor` x2, `Trigger SnapesOfficeScene`
//   graph       CutScene2 (SnapesOfficeScene): DeskHit, FirstBean, ENGAGE (Dispatcher10 ->
//               BeanMaker), ENGAGE2 (cabinet doors 2/3, Christopher11/12), CabinetDoors1 +
//               ChrisGray (Christopher1..5), BeanEverest, OneMoreTime, then
//               `Trigger GotoCreditsStoryBook`
//   controller  TriggerGotoStoryBook0 StoryBookIdx 16 -> FEBook.EndGame (relay held, no ChangeLevel)
//   drive       folio -> FECreditsPage -> MAIN (the front end: startup.unr)
#include "hpvr/quest_playthrough_snapes_office.h"

#include "hpvr/quest_census_props.h"

#include <algorithm>
#include <cstdio>

namespace hpvr::quest::playthrough {

bool SnapesOfficeRuntime::Load(const wand::Hp1ActorVisualCensus& census, std::vector<flow::CreditLine> credits,
                               std::string* error) {
    if (!ending::LoadEndingLevel(census, level_, error)) return false;
    std::uint32_t seed = 2166136261U;
    for (const auto& a : census.actors) seed = (seed ^ static_cast<std::uint32_t>(a.actor_reference)) * 16777619U;
    barrage_.Load(level_, seed);
    credits_ = std::move(credits);
    for (const auto& a : census.actors)
        if (a.actor_reference == level_.plan.front_end_exit)
            if (const auto* p = census::Property(a, "NewMapName"); p && p->text_value_serialized) front_end_stem_ = QuestLevelStem(p->text_value);
    if (front_end_stem_.empty()) {
        if (error) *error = "the credits relay's TriggerChangeLevel names no front end";
        return false;
    }
    return true;
}

std::vector<std::string> SnapesOfficeRuntime::OnEffect(const MapEventEffect& effect) {
    // The scene's actor_trigger hook (EndingActorTrigger): a SpawnThingy spawns one more bean.
    if (effect.kind == MapEventKind::actor_trigger && effect.enabled) (void)barrage_.Trigger(effect.actor_reference, {});
    if (effect.kind == MapEventKind::story_book) {
        ++story_books_;
        unsigned book = 0;
        for (const char c : effect.asset_path) book = c >= '0' && c <= '9' ? book * 10 + static_cast<unsigned>(c - '0') : 0;
        book_ = static_cast<int>(book);
        for (const auto& command : flow_.OnStoryBook(effect.actor_reference, book, {}, {}, ProgressSave{})) {
            if (command.action == flow::FlowAction::complete_relay) ++complete_relays_;
            if (command.action == flow::FlowAction::begin_end_game) { folio_ = true; secret_ = flow_.end_game().secret_card_selected(); }
        }
    }
    return {};
}

void SnapesOfficeRuntime::Advance(float seconds, std::vector<std::string>& dispatch) {
    (void)dispatch;
    barrage_.Advance(seconds);
}

bool SnapesOfficeRuntime::Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary,
                                std::string& problem) {
    (void)dispatch;
    if (action != "endgame") { problem = "unknown Snapes_Office action " + std::string(action); return false; }
    if (!folio_ || flow_.mode() != flow::FrontendFlow::Mode::end_game) {
        problem = "StoryBook 16 never opened the end-game folio";
        return false;
    }
    // Folio: trigger -> credits (show_credits), then the roll runs one full pass to MAIN.
    for (const auto& c : flow_.Input(true, false, {})) credits_shown_ |= c.action == flow::FlowAction::show_credits;
    const float pass = credits_.empty() ? 10.0F : flow::CreditsPassSeconds(credits_);
    constexpr float kStep = 1.0F / 30.0F;
    for (float t = 0; t < pass + 2 && !main_menu_; t += kStep) {
        for (const auto& c : flow_.Tick(kStep, {}, pass)) main_menu_ |= c.action == flow::FlowAction::return_to_main_menu;
        credits_seconds_ = t + kStep;
    }
    if (!credits_shown_ || !main_menu_) { problem = "the credits did not return to the main menu"; return false; }
    exit_ = front_end_stem_;
    const auto stats = Stats();
    char text[200];
    std::snprintf(text, sizeof text, "beans %u from %u/%u spawners, book %d, credits %.0f s -> MAIN", stats.beans_spawned,
                  stats.spawners_fired, static_cast<unsigned>(level_.beans.size()), book_, static_cast<double>(credits_seconds_));
    summary = text;
    return true;
}

SnapesOfficeStats SnapesOfficeRuntime::Stats() const {
    SnapesOfficeStats s;
    s.beans_spawned = barrage_.spawned();
    for (const auto& b : level_.beans) {
        if (barrage_.spawned_by(b.actor)) ++s.spawners_fired;
        else s.silent_spawners.push_back(b.actor);
    }
    s.story_books = story_books_;
    s.complete_relays = complete_relays_;
    s.book = book_;
    s.folio = folio_;
    s.credits = credits_shown_;
    s.main_menu = main_menu_;
    s.secret_card = secret_;
    s.credits_seconds = credits_seconds_;
    return s;
}

MapPlugin SnapesOfficePlugin(const std::filesystem::path& game_root) {
    std::vector<flow::CreditLine> credits;
    if (!game_root.empty() && !flow::LoadCredits(game_root, &credits)) credits.clear();
    MapPlugin p;
    p.map_id = kSnapesOfficePluginMapId;
    p.name = "Snapes_Office";
    p.story_book_interludes = true;
    p.runtime = [credits](const wand::Hp1ActorVisualCensus& census, std::string* error) -> std::unique_ptr<MapRuntime> {
        auto runtime = std::make_unique<SnapesOfficeRuntime>();
        if (!runtime->Load(census, credits, error)) return nullptr;
        return runtime;
    };
    p.route = {
        {StepKind::wait, "", {}, 12, "watch: CutScene1 (level load) and CutScene2 play; the Dispatchers' OutDelays finish the bean waves"},
        {StepKind::drive, "endgame", {}, 0, "StoryBook 16 = FEBook.EndGame: trigger on the folio, the credits roll back to MAIN"},
    };
    p.gates = {{"endgame", {"scene:cutscene2", "tag:gotocreditsstorybook"}}};
    p.notes = {
        "Spectator map: Harry0 is parked off stage and the player only watches; there are no pickups, stars, spells or saves.",
        "The graph holds TriggerGotoStoryBook0 (story-book interludes on, as the scene sets for this row); book 16 drops its "
        "ChangeLevel, so TriggerChangeLevel1 (startup.unr) is never reached through the graph, as in retail.",
        "Beans run through ending::BeanBarrage without a floor (the simulator has no BSP); the scene probes its collision.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
