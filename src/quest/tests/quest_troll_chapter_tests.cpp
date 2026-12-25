// Troll chapter driver tests. Portable checks always run; pass the owned US PC
// install root (e.g. "C:\Program Files\HP") as argv[1] to also validate the
// Lev3_PreTroll / Lev3_Troll census and simulate the whole Lev3_Troll chapter.
#include "hpvr/quest_troll_chapter.h"
#include "hpvr/quest_troll_presentation.h"  // ConstrainToFences

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace t = hpvr::quest::troll;

namespace {
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Dispatched(const t::ChapterOutput& out, std::string_view tag) {
    for (const auto& d : out.dispatch) if (d == tag) return true;
    return false;
}

t::TrollMapLayout SyntheticLayout() {
    t::TrollMapLayout layout;
    for (int i = 0; i < 12; ++i) {
        t::PatrolPointData p;
        p.object_name = "pp" + std::to_string(i);
        p.link_tag = "trollchasepoints";
        p.location = {static_cast<float>(i) * 500, 0, 48};
        layout.course.chain.push_back(p);
    }
    layout.course.chain[3].jump = true;
    layout.course.chain[10].stop_encounter = true;
    layout.course.chain[10].event_to_send = "starttrollbosscutscene";
    layout.course.chain[11].destroy_pawn = true;
    layout.encounter_stop_point = 10;
    layout.destroy_point = 11;
    layout.course.triggers.push_back({{1000, 0, 40}, 50, 40, "trolldoor1"});
    layout.chase.min_ground_speed = 175;
    layout.chase_start = {-300, 0, 48};
    layout.fences.push_back({{0, 0, 0}, 300, 10, 200, 0, "blockplayerbroomtroll", false});
    return layout;
}

struct ChaseRun {
    std::vector<std::string> sent;
    bool killed = false, reached_washroom = false;
    float seconds = 0;
};
// Bot Harry: starts `lead` uu ahead of the route head and runs at 300 uu/s
// along the route height until `stop_x`.
ChaseRun RunChase(t::TrollChapter& chapter, float lead, float stop_x, float speed = 300) {
    ChaseRun run;
    const auto& chain = chapter.layout().course.chain;
    t::Vec harry{chain.front().location[0] + lead, chain.front().location[1], 0};
    chapter.OnEvent("EricSezRUN");
    for (int i = 0; i < 20000 && chapter.chase_troll().state != t::ChaseState::destroyed; ++i) {
        if (chapter.chase_input()) harry[0] = std::min(stop_x, harry[0] + speed * .02F);
        harry[2] = t::RouteHeightAt(chain, harry[0]);
        const auto out = chapter.Advance(.02F, harry, run.killed);
        run.seconds += .02F;
        for (const auto& d : out.dispatch) run.sent.push_back(d);
        run.killed = run.killed || out.harry_killed;
        if (out.harry_killed) break;
        run.reached_washroom = run.reached_washroom || chapter.phase() == t::ChapterPhase::washroom_cutscene;
    }
    return run;
}

void Portable() {
    Check(t::QuestLevelStem("Lev3_Troll.unr") == "lev3_troll" && t::QuestLevelStem("Lev3_Quid2") == "lev3_quid2" &&
              t::QuestLevelStem("Maps/Lev5_Chess.unr ") == "lev5_chess",
          "level stems are lowercased without .unr");
    {
        const auto* pre = hpvr::quest::FindQuestMap(t::kPreTrollMapId);
        const auto* troll = hpvr::quest::FindQuestMap(t::kTrollMapId);
        Check(pre && troll && pre->next_stem == hpvr::quest::QuestLevelStem(troll->package_path) && troll->next_stem == "lev3_quid2" &&
                  hpvr::quest::FindQuestMapByStem("Lev3_Troll.unr") == troll && pre->shipped == hpvr::quest::kShipFullCampaign && troll->shipped == hpvr::quest::kShipFullCampaign &&
                  hpvr::quest::HasDeveloperPreviewRules(pre->id) && hpvr::quest::HasDeveloperPreviewRules(troll->id) &&
                  pre->objective_key == "objective_24=" && troll->objective_key == "objective_25=",
              "campaign rows: PreTroll leads to Troll, Troll to Quid2");
        for (unsigned id = 0; id < hpvr::quest::kQuestMaps.size(); ++id)
            Check(hpvr::quest::IsPreTrollMap(id) == (id == t::kPreTrollMapId) && hpvr::quest::HasTrollChase(id) == (id == t::kTrollMapId),
                  "only rows 19/20 run the troll chapter runtimes");
        Check(hpvr::quest::IsWalkingSpellMap(19) && hpvr::quest::IsWalkingSpellMap(20) && hpvr::quest::UsesSharedLevelExit(20) &&
                  hpvr::quest::QuestHarryActor(19) == 0 && hpvr::quest::QuestHarryActor(20) == 0 &&
                  !hpvr::quest::HasCreatureRuntime(19) && !hpvr::quest::PlaysAuthoredMoverSounds(20),
              "troll rows are census-Harry walking maps on the shared exit and the generic world audio");
        // Row 20's Endgame alcove creatures run on a creatures-only director and the
        // standalone snail controller; TrollChapter keeps the fences and pain zones (no grounds runtime).
        Check(hpvr::quest::HasCreatureRuntime(20) && hpvr::quest::HasDirectorCreaturesOnly(20) &&
                  hpvr::quest::HasStandaloneSnails(20) && !hpvr::quest::HasGroundsRuntime(20) &&
                  !hpvr::quest::HasDirectorCreaturesOnly(19) && !hpvr::quest::HasStandaloneSnails(19),
              "row 20: alcove creatures on the director and the standalone snail controller");
    }

    t::PreTrollGate gate({"cutscene2", "cutscene4", "cutscene5"});
    Check(gate.CanStart("CutScene2") && gate.Skipped("cutscene2").empty() && gate.CanStart("cutscene0"),
          "the next Ron step starts with nothing skipped; ungated scenes pass");
    gate.Started("cutscene2");
    Check(gate.CanStart("cutscene4") && !gate.CanStart("cutscene2") && gate.completed() == 1,
          "the gate advances and a played step cannot restart");
    // Playthrough sim (map 19): a walked-around step must not soft-lock the exit.
    t::PreTrollGate skip({"cutscene2", "cutscene4", "cutscene5"});
    Check(skip.CanStart("cutscene5"), "the exit scene starts even when Ron steps 2 and 4 were walked around");
    const auto skipped = skip.Skipped("CutScene5");
    Check(skipped.size() == 2 && skipped[0] == "cutscene2" && skipped[1] == "cutscene4",
          "Skipped names the Ron steps to fast-forward");
    skip.Started("cutscene4");
    Check(skip.completed() == 2 && !skip.CanStart("cutscene2") && skip.Skipped("cutscene5").empty(),
          "a later start closes the skipped steps behind it");
    skip.Started("cutscene2");
    Check(skip.completed() == 2, "an earlier step cannot rewind the gate");

    t::TrollChapter chapter;
    Check(chapter.Load(SyntheticLayout()), "synthetic chapter loads");
    Check(chapter.Advance(.5F, {200, 0, 48}, false).dispatch.empty() && chapter.phase() == t::ChapterPhase::intro,
          "the troll waits for EricSezRUN");
    auto run = RunChase(chapter, 400, 5300);
    Check(!run.killed && run.reached_washroom, "a fleeing Harry survives to the washroom cutscene");
    Check(run.sent.size() == 2 && run.sent[0] == "trolldoor1" && run.sent[1] == "starttrollbosscutscene", "door then cutscene tag");
    Check(!chapter.chase_input(), "bStopBossEncounter ends the reversed chase input");

    t::TrollChapter slow;
    slow.Load(SyntheticLayout());
    const auto save = slow.Snapshot();
    run = RunChase(slow, 400, 5300, 100);
    Check(run.killed && slow.phase() == t::ChapterPhase::failed, "a slow Harry is caught");
    Check(slow.Restore(save) && slow.phase() == t::ChapterPhase::intro && !slow.layout().course.triggers[0].fired,
          "restoring the snapshot rewinds the chase");

    t::TrollChapter posed;
    posed.Load(SyntheticLayout());
    const t::FightPose live{{16078, -2002, -372}, {15672, -2189, -459}, 35210};
    posed.OnEvent("bathroomron", &live);
    Check(posed.fight().started && posed.fight().layout.troll.center == live.troll && posed.fight().layout.ron.center == live.ron &&
              posed.fight().layout.troll_yaw_units == live.troll_yaw_units &&
              t::Length2d(t::Sub(posed.fight().club_target, live.troll)) < .01F,
          "a live bathroomron pose places the troll, Ron and the club target");

    auto out = chapter.OnEvent("bathroomron");
    Check(chapter.phase() == t::ChapterPhase::fight && chapter.fight().started && !out.boss.empty(), "bathroomron starts the fight");
    out = chapter.OnEvent("BTrollEncounterTrigger");
    Check(chapter.force_fast_flipendo() && chapter.fence_blocking() && Dispatched(out, "blockplayerbroomtroll") &&
              chapter.layout().fences[0].blocking,
          "BTrollEncounterTrigger forces fast Flipendo and raises the fence");
    bool won = false;
    for (int i = 0; i < 3000 && !won; ++i) won = Dispatched(chapter.Advance(.05F, {15663, -2101, -459}, false), "victorycutscene");
    Check(won && chapter.phase() == t::ChapterPhase::victory && !chapter.force_fast_flipendo(), "the fight ends with VictoryCutscene");
}

void Owned(const std::filesystem::path& root) {
    const auto pre_census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_PreTroll.unr");
    t::PreTrollLayout pre;
    std::string error;
    Check(t::LoadPreTrollLayout(pre_census, pre, &error), error.c_str());
    Check(pre.intro_scene == "cutscene0" && pre.ron_steps.size() == 3 && pre.ron_steps[0] == "cutscene2" &&
              pre.ron_steps[1] == "cutscene4" && pre.ron_steps[2] == "cutscene5",
          "PreTroll: CutScene0 intro, then Ron steps 2/4/5");
    Check(pre.exit_scene == "cutscene5" && pre.exit_stem == "lev3_troll", "PreTroll exits to Lev3_Troll from CutScene5");
    Check(std::find(pre.inert_door_tags.begin(), pre.inert_door_tags.end(), "maindoor1") != pre.inert_door_tags.end(),
          "Trigger22 -> MainDoor1 is a BumpOpenTimed no-op");

    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Troll.unr");
    t::TrollMapLayout layout;
    Check(t::LoadTrollMapLayout(census, layout, &error), error.c_str());
    const auto& chain = layout.course.chain;
    Check(chain.size() == 60 && chain.front().object_name == "patrolpoint65" && chain.back().object_name == "patrolpoint61",
          "60-point chase chain from PatrolPoint65 to PatrolPoint61");
    Check(chain[layout.encounter_stop_point].object_name == "patrolpoint49" && layout.destroy_point == 59 &&
              chain[layout.encounter_stop_point].event_to_send == "starttrollbosscutscene",
          "PP49 sends StartTrollBossCutScene and stops the encounter; PP61 destroys the pawn");
    for (std::size_t i = 1; i < chain.size(); ++i) Check(chain[i].location[0] > chain[i - 1].location[0], "chain rises in X");
    Check(layout.jump_points == 9, "9 PatrolAnim Jump points");
    float pp53_speed = 0;
    for (const auto& p : chain) if (p.object_name == "patrolpoint53") pp53_speed = p.jump_horizontal;
    Check(pp53_speed == 350, "PP53 overrides fJumpHorizSpeed 350");
    Check(layout.course.triggers.size() == 11, "11 BossTrollChase class-proximity door triggers");
    Check(std::abs(layout.chase.min_ground_speed - 175) < .01F, "map MinGroundSpeed 175");
    Check(layout.pain_zones.size() == 7 && layout.pain_zones[0].damage_per_second == 200, "7 pain zones at 200/s");
    Check(layout.washroom.sinks.size() == 10 && layout.washroom.victory_event == "victorycutscene" &&
              std::abs(layout.washroom.levitating_speed - 10) < .01F && std::abs(layout.washroom.troll.height - 138) < .01F,
          "washroom: 10 sinks, BathroomTroll0 Event VictoryCutscene, club LevitatingSpeed 10, troll height 138");
    Check(layout.exit_stem == "lev3_quid2", "Lev3_Troll exits to Lev3_Quid2");
    // Fight start pose from CutScene1 (the scene that triggers bathroomron):
    // troll at CutMark16 facing Harry's CutMark19, Ron at CutMark18.
    const auto& w = layout.washroom;
    Check(layout.fight_cutscene == "cutscene1" && layout.troll_pose_from_cutscene && layout.troll_yaw_from_cutscene &&
              layout.ron_pose_from_cutscene,
          "CutScene1 supplies the troll and Ron fight poses");
    Check(std::abs(w.troll.center[0] - 16078) < 1 && std::abs(w.troll.center[1] + 2002) < 1, "troll fights from CutMark16");
    Check(std::abs(w.troll_yaw_units - 35210) < 40, "troll faces Harry at CutMark19 (yaw ~35210)");
    Check(std::abs(w.ron.center[0] - 15672) < 1 && std::abs(w.ron.center[1] + 2189) < 1, "Ron casts from CutMark18");
    {
        // Retail geometry, no soft-lock guard: the levitated club must land on the troll.
        t::BossConfig strict;
        strict.club_miss_fallback = false;
        t::BossFight fight;
        Check(t::LoadFight(fight, w, strict), "strict fight loads");
        t::StartFight(fight);
        bool hit = false, fallback = false, won = false;
        for (int i = 0; i < 4000 && !won; ++i) {
            for (const auto& e : t::AdvanceFight(fight, .05F, {15663, -2101, -459})) {
                hit = hit || e.kind == t::BossEventKind::club_hit_troll;
                fallback = fallback || e.kind == t::BossEventKind::club_miss_fallback;
                won = won || e.kind == t::BossEventKind::victory;
            }
            for (const auto& object : fight.objects)
                if (object.flying) { const auto at = object.position; t::FlipendoAt(fight, at, 5); break; }
        }
        Check(hit && !fallback && won, "the club hits the CutMark16 troll without the miss fallback");
    }
    std::size_t fence = 0;
    for (const auto& f : layout.fences) fence += f.tag == "blockplayerbroomtroll" && !f.blocking;
    Check(fence == 3, "BlockPlayer1-3 start open");
    // Invisible collision, Harry's speed and the chase start.
    std::size_t always_on = 0;
    for (const auto& f : layout.fences) always_on += !f.block_all && f.blocking && f.tag == "blockplayer";
    Check(layout.blockall_fences == 89 && always_on == 2, "89 BlockAll route guides and the always-on BlockPlayer0/4");
    for (const auto& f : layout.fences)
        if (f.block_all) Check(!f.cylinder && (f.height == 88 || f.height == 400), "route guides are rolled CT_Box walls (88 uu half height)");
    Check(std::abs(layout.harry_ground_speed - 300) < .01F, "Harry1 GroundSpeed 300");
    Check(layout.chase_cutscene == "cutscene0" && layout.chase_start_from_cutscene &&
              std::abs(layout.chase_start[0] + 3069.03F) < 1 && std::abs(layout.chase_start[1] + 2170.91F) < 1,
          "the chase starts from CutScene0's TrollRoar mark (CutMark11)");
    {
        // A fence-blocked step toward a route guide never ends inside it.
        const t::Fence* guide = nullptr;
        for (const auto& f : layout.fences) if (f.block_all) { guide = &f; break; }
        const auto out = t::ConstrainToFences(layout.fences, guide->center, 15, 42);
        Check(t::Length2d(t::Sub(out, guide->center)) > guide->radius, "a route guide pushes Harry out");
    }
    {
        // Harry's line (the troll route, standing height) is clear of every guide.
        std::size_t blocked = 0, samples = 0;
        std::vector<t::Fence> guides;
        for (const auto& f : layout.fences) if (f.block_all) guides.push_back(f);
        for (std::size_t i = 1; i < chain.size(); ++i)
            for (float s = 0; s < 1; s += .02F) {
                const auto& a = chain[i - 1].location;
                const auto& b = chain[i].location;
                const t::Vec at{a[0] + (b[0] - a[0]) * s, a[1] + (b[1] - a[1]) * s, t::RouteHeightAt(chain, a[0] + (b[0] - a[0]) * s) + 42};
                ++samples;
                if (t::Length2d(t::Sub(t::ConstrainToFences(guides, at, 15, 42), at)) > .01F) ++blocked;
            }
        std::cout << "route_samples=" << samples << " blocked_by_guides=" << blocked << '\n';
        Check(blocked * 50 < samples, "the BlockAll guides flank the chase line instead of crossing it");
    }
    {
        std::size_t pre_blockall = 0;
        for (const auto& f : pre.fences) pre_blockall += f.block_all;
        Check(pre_blockall == 31, "PreTroll: 31 BlockAll blockers");
    }

    // Full chapter: chase to the washroom, then the fight with Harry defending Ron.
    t::TrollChapter chapter;
    Check(chapter.Load(layout), "owned chapter loads");
    // The controller is the only owner of the 11 door triggers; the
    // victory CutScene3 (bTouchStarts default) is touch-gated; sinks map to actors.
    std::size_t owned_triggers = 0;
    for (const auto& a : census.actors) {
        if (!chapter.OwnsTrigger(a.actor_reference)) continue;
        ++owned_triggers;
        Check(a.qualified_class_name == "Engine.Trigger" || a.qualified_class_name == "engine.trigger", "owned triggers are Engine.Trigger");
    }
    Check(owned_triggers == 11 && !chapter.OwnsTrigger(0), "the controller owns exactly the 11 BossTrollChase triggers");
    std::string victory_scene;
    for (const auto& a : census.actors)
        if (a.actor_reference == layout.victory_scene_reference) victory_scene = a.object_name;
    Check(victory_scene == "CutScene3" && chapter.BlocksTouchStart(layout.victory_scene_reference),
          "CutScene3 cannot be touch-started before the knockout");
    Check(layout.sink_references.size() == 10 && !chapter.SinkDestroyed(layout.sink_references[0]), "10 intact sinks with census references");
    const auto gaps = chapter.gaps();
    Check(gaps.size() == 9, "nine vault gaps");
    auto run = RunChase(chapter, 420, 15400);
    Check(!run.killed && run.reached_washroom, "owned chase: a 300 uu/s Harry reaches the washroom");
    std::size_t doors = 0;
    for (std::size_t i = 0; i < run.sent.size(); ++i)
        if (run.sent[i].starts_with("trolldoor")) ++doors;
    Check(doors == 11, "all 11 TrollDoor movers drop as the troll passes");
    Check(chapter.chase_troll().state == t::ChaseState::destroyed, "the chase troll is destroyed at PP61");

    chapter.OnEvent("bathroomron");
    chapter.OnEvent("btrollencountertrigger");
    {
        // A Flipendo on a placed sink destroys that actor's draw.
        auto sinks = chapter;
        (void)sinks.Flipendo(layout.washroom.sinks[3], 0);
        Check(sinks.SinkDestroyed(layout.sink_references[3]) && !sinks.SinkDestroyed(layout.sink_references[2]),
              "a broken TrollThrowSink is destroyed (only that one)");
        Check(sinks.BlocksTouchStart(layout.victory_scene_reference), "the fight keeps CutScene3 touch-gated");
    }
    const t::Vec harry{15663, -2101, -459};
    bool won = false;
    float fight_seconds = 0;
    std::size_t flipped = 0;
    for (int i = 0; i < 4000 && !won; ++i) {
        won = Dispatched(chapter.Advance(.05F, harry, false), "victorycutscene");
        fight_seconds += .05F;
        // Harry's fast Flipendo meets the first object in flight.
        for (const auto& object : chapter.fight().objects)
            if (object.flying) {
                const auto position = object.position;
                flipped += chapter.Flipendo(position, 5).boss.size();
                break;
            }
    }
    Check(won, "owned fight ends in VictoryCutscene");
    Check(!chapter.BlocksTouchStart(layout.victory_scene_reference), "after the knockout CutScene3 may start");
    std::cout << "OWNED_TROLL_CHAPTER=PASS chase_s=" << run.seconds << " fight_s=" << fight_seconds << " flipped=" << flipped
              << " doors=" << doors << " gaps=";
    for (const auto& g : gaps) std::cout << g.start_x << ".." << g.end_x << "(" << g.takeoff_z << "->" << g.landing_z << ") ";
    std::cout << '\n';

    // The Quest build fights on the cooked clip lengths (LoadTrollChapterRuntime ->
    // ApplyClipLengths; PREPARED_TROLL pins them to CookedClipConfig): the same chase and
    // fight must still end in VictoryCutscene with that rhythm.
    {
        t::TrollChapter quest;
        Check(quest.Load(layout, t::CookedClipConfig()), "owned chapter loads with the cooked clip lengths");
        Check(std::abs(quest.fight().config.throw_seconds - 4.4F) < 1e-3F && std::abs(quest.fight().config.knockout_seconds - 130.F / 30) < 1e-3F,
              "cooked config reaches the fight (throw 4.4 s, knockout 4.33 s)");
        auto quest_run = RunChase(quest, 420, 15400);
        Check(!quest_run.killed && quest_run.reached_washroom && quest.chase_troll().state == t::ChaseState::destroyed,
              "cooked config: the chase reaches the washroom");
        quest.OnEvent("bathroomron");
        quest.OnEvent("btrollencountertrigger");
        bool quest_won = false;
        float quest_seconds = 0;
        std::size_t quest_flipped = 0, quest_throws = 0, ron_hurt = 0;
        for (int i = 0; i < 4000 && !quest_won; ++i) {
            const auto out = quest.Advance(.05F, harry, false);
            quest_won = Dispatched(out, "victorycutscene");
            quest_seconds += .05F;
            for (const auto& e : out.boss) {
                quest_throws += e.kind == t::BossEventKind::throw_started;
                ron_hurt += e.kind == t::BossEventKind::ron_hurt;
            }
            for (const auto& object : quest.fight().objects)
                if (object.flying) {
                    const auto position = object.position;
                    quest_flipped += quest.Flipendo(position, 5).boss.size();
                    break;
                }
        }
        Check(quest_won && quest.phase() == t::ChapterPhase::victory && !quest.force_fast_flipendo(),
              "cooked config: the owned fight ends in VictoryCutscene");
        Check(quest_seconds < 150, "cooked config: the fight ends within 150 s");
        Check(!quest.BlocksTouchStart(layout.victory_scene_reference), "cooked config: CutScene3 may start after the knockout");
        std::cout << "OWNED_TROLL_CHAPTER_COOKED=PASS chase_s=" << quest_run.seconds << " fight_s=" << quest_seconds
                  << " throws=" << quest_throws << " ron_hurt=" << ron_hurt << " flipped=" << quest_flipped << '\n';
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        Portable();
        if (argc > 1) Owned(argv[1]);
        std::cout << "TROLL_CHAPTER_TESTS=PASS checks=" << checks << (argc > 1 ? " owned" : " portable") << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "TROLL_CHAPTER_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
