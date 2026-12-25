// Map 7 (Lev2_Inc_B) tests. Portable checks always run; pass the owned
// install root (e.g. "C:\Program Files\HP") as argv[1] for the level checks.

#include "hpvr/quest_chest.h"
#include "hpvr/quest_census_props.h"
#include "hpvr/quest_inc_b.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_inc_b_spiky_bush.h"
#include "hpvr/quest_inc_b_tentacula.h"
#include "hpvr/quest_trigger_repeat.h"

#include "quest_census_fixture.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace hpvr::quest;
namespace fx = hpvr::quest::fixture;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}
hpvr::wand::Hp1ActorVisual Sound(std::int32_t ref, std::string tag) {
    auto a = fx::Actor(ref, "Engine.SpecialEvent");
    a.tag = std::move(tag);
    return a;
}
// Simulates `seconds` in steps and returns the time each sound effect first fired.
std::map<std::int32_t, float> SoundTimes(MapEventGraph& g, float seconds, float step) {
    std::map<std::int32_t, float> times;
    for (const auto& e : g.DrainEffects()) if (e.kind == MapEventKind::sound) times.emplace(e.actor_reference, 0.0F);
    for (float t = step; t <= seconds + 1e-4F; t += step) {
        Check(g.Advance(step), "graph advance");
        for (const auto& e : g.DrainEffects()) if (e.kind == MapEventKind::sound) times.emplace(e.actor_reference, t);
    }
    return times;
}

void Portable() {
    {
        // Sparse Dispatcher: events at 0/2/4, delays at 0/1/2 (Lev2_Inc_B Dispatcher4).
        auto d = fx::Actor(10, "Engine.Dispatcher");
        d.tag = "middis2";
        fx::Name(d, "OutEvents", "midflip2", -1); fx::Name(d, "OutEvents", "spikescene", 2); fx::Name(d, "OutEvents", "Midrobin", 4);
        fx::Float(d, "OutDelays", 0.25F, -1); fx::Float(d, "OutDelays", 1.0F, 1); fx::Float(d, "OutDelays", 0.75F, 2);
        MapEventGraph g;
        Check(g.Load(fx::Census({d, Sound(1, "midflip2"), Sound(2, "spikescene"), Sound(3, "midrobin")}), true), "sparse dispatcher loads");
        Check(g.Dispatch("middis2"), "dispatch");
        const auto t = SoundTimes(g, 3, 0.05F);
        Check(std::abs(t.at(1) - 0.25F) < 0.06F && std::abs(t.at(2) - 1.0F) < 0.06F && std::abs(t.at(3) - 1.0F) < 0.06F,
              "only non-empty slots sleep their own OutDelays");
        // Shipped maps keep the legacy sum (Lev_Tut1/Tut1b/Tut3 author empty-slot delays).
        MapEventGraph legacy;
        Check(legacy.Load(fx::Census({d, Sound(1, "midflip2"), Sound(2, "spikescene"), Sound(3, "midrobin")})) && legacy.Dispatch("middis2"),
              "legacy dispatcher loads");
        const auto l = SoundTimes(legacy, 3, 0.05F);
        Check(std::abs(l.at(1) - 0.25F) < 0.06F && std::abs(l.at(2) - 2.0F) < 0.06F && std::abs(l.at(3) - 2.0F) < 0.06F,
              "legacy delays sum every slot");
    }
    for (const bool loop : {false, true}) {
        auto rr = fx::Actor(20, "Engine.RoundRobin");
        rr.tag = "robin";
        fx::Name(rr, "OutEvents", "first", -1); fx::Name(rr, "OutEvents", "second", 1); fx::Name(rr, "OutEvents", "orphan", 3);
        if (loop) fx::Bool(rr, "bLoop", true);
        MapEventGraph g;
        Check(g.Load(fx::Census({rr, Sound(1, "first"), Sound(2, "second"), Sound(3, "orphan")})), "round robin loads");
        std::vector<std::int32_t> order;
        for (unsigned i = 0; i < 4; ++i) {
            Check(g.Dispatch("robin"), "robin dispatch");
            for (const auto& e : g.DrainEffects()) order.push_back(e.actor_reference);
        }
        Check(loop ? order == std::vector<std::int32_t>{1, 2, 1, 2} : order == std::vector<std::int32_t>{1, 2},
              loop ? "bLoop wraps at the first empty slot" : "RoundRobin without bLoop stops at the end");
        const auto bank = g.Serialize();
        MapEventGraph h;
        Check(h.Load(fx::Census({rr, Sound(1, "first"), Sound(2, "second"), Sound(3, "orphan")})) && h.Restore(bank) &&
              h.Serialize() == bank, "parked round robin survives a save");
    }
    {
        // ParticleTrigger is the shared particle_trigger node; old saves still restore through
        // pre_particle_fingerprint_.
        auto pt = fx::Actor(30, "Engine.ParticleTrigger");
        pt.tag = "KillSpout1";
        fx::Name(pt, "OutEvents", "Spout1Off", -1);
        auto fx1 = fx::Actor(31, "Engine.ParticleFX");
        fx1.tag = "Spout1Off";
        auto on = fx::Actor(32, "Engine.ParticleFX");
        on.tag = "SpoutOn";
        fx::Bool(on, "bEmit", false);
        auto delayed = fx::Actor(33, "Engine.ParticleTrigger");
        delayed.tag = "FountainSpout";
        fx::Name(delayed, "OutEvents", "SpoutOn", -1);
        fx::Float(delayed, "OutDelays", 4.0F, -1);
        const auto with = fx::Census({pt, fx1, on, delayed, Sound(1, "first")});
        // An old save: neither ParticleFX nor ParticleTrigger were nodes.
        const auto without = fx::Census({Sound(1, "first")});
        MapEventGraph old_graph, new_graph;
        Check(old_graph.Load(without) && new_graph.Load(with), "graphs load");
        Check(old_graph.Dispatch("first"), "old dispatch");
        (void)old_graph.DrainEffects();
        Check(new_graph.Restore(old_graph.Serialize()), "save from before ParticleTrigger nodes still restores");
        Check(new_graph.Dispatch("killspout1"), "particle trigger dispatch");
        const auto effects = new_graph.DrainEffects();
        Check(effects.size() == 1 && effects[0].kind == MapEventKind::actor_trigger && effects[0].actor_reference == 31 &&
              !effects[0].enabled, "ParticleTrigger toggles its ParticleFX at once");
        MapEventGraph board;
        Check(board.Load(with), "graph loads emitters");
        const auto visible = [](const MapEventGraph& g, std::int32_t actor) {
            const auto* n = g.Find(actor);
            return n && n->active && n->initial_hidden == n->parity;
        };
        Check(visible(board, 31) && !visible(board, 32), "bEmit default true; serialized false honoured");
        Check(board.Dispatch("fountainspout"), "delayed switch accepted");
        Check(board.Advance(3.9F) && board.DrainEffects().empty() && !visible(board, 32), "OutDelays 4 s holds the toggle");
        Check(board.Dispatch("fountainspout") && board.Advance(0) && board.DrainEffects().empty(), "dispatching ParticleTrigger ignores retrigger");
        const auto bank = board.Serialize();
        MapEventGraph copy;
        Check(copy.Load(with) && copy.Restore(bank) && copy.Serialize() == bank, "pending switch survives a save");
        Check(copy.Advance(0.2F) && visible(copy, 32), "SpoutOn starts after its delay");
        Check(!copy.Restore(bank + " 9") && visible(copy, 32), "corrupt save rejected");
    }
    {
        auto frog = fx::Actor(40, "Engine.Trigger");
        frog.initial_state = "OtherTriggerTurnsOff";
        fx::Float(frog, "RepeatTriggerTime", 1.0F);
        auto sneak = fx::Actor(41, "Engine.Trigger");
        sneak.initial_state = "OtherTriggerTurnsOn";
        fx::Bool(sneak, "bInitiallyActive", false);
        auto once = fx::Actor(42, "Engine.Trigger");
        fx::Float(once, "RepeatTriggerTime", 1.0F);
        fx::Bool(once, "bTriggerOnceOnly", true);
        triggers::Repeater r;
        Check(r.Load(fx::Census({frog, sneak, once})) && r.entries().size() == 2, "repeat and recheck triggers found; once-only skipped");
        unsigned fires = 0;
        for (unsigned i = 0; i < 360; ++i) fires += r.Update(40, true, true, 1 / 90.F) ? 1 : 0;
        Check(fires == 3, "RepeatTriggerTime 1 s re-touches while inside");
        for (unsigned i = 0; i < 180; ++i) fires += r.Update(40, true, false, 1 / 90.F) ? 1 : 0;
        Check(fires == 3, "turned-off trigger stops repeating");
        Check(!r.Update(41, true, false, 0.01F) && r.Update(41, true, true, 0.01F) && !r.Update(41, true, true, 0.01F),
              "OtherTriggerTurnsOn touches an actor already inside when activated");
    }
    {
        const auto v = inc_b::SpawnThingyBeanVelocity({0, 16384, 0}, 0, 1);
        Check(std::abs(v[0]) < 1e-3F && std::abs(v[1] - 64) < 1e-3F && std::abs(v[2] - 40) < 1e-3F, "bean velocity rotated by yaw");
        const auto w = inc_b::SpawnThingyBeanVelocity({0, 0, 0}, 63, 2);
        Check(std::abs(w[0] - 254) < 1e-3F && std::abs(w[2] - 80) < 1e-3F, "Rand(64) and fVelocityModifier applied");
        const auto p = inc_b::RotateByRotator({1, 0, 0}, {16384, 0, 0});
        Check(std::abs(p[2] - 1) < 1e-4F, "positive pitch tilts X up");
    }
    Check(chest::RewardCardId("hprops.wcstroulger") == inc_b::kStroulgerCardId, "Edgar Stroulger card id 47");
}

const hpvr::wand::Hp1ActorVisual* ByName(const hpvr::wand::Hp1ActorVisualCensus& c, std::string_view name) {
    for (const auto& a : c.actors) if (census::Fold(a.object_name) == name) return &a;
    return nullptr;
}

void Owned(const std::filesystem::path& root) {
    const auto map = root / inc_b::kPackagePath;
    const auto c = hpvr::wand::inspect_hp1_actor_visuals(map);
    Check(c.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev2_Inc_B census: " + c.error);
    const auto audit = inc_b::AuditCensus(c);
    for (const auto& problem : audit.problems) std::cerr << "audit: " << problem << '\n';
    Check(audit.ok(), "Lev2_Inc_B layout matches the retail map");
    std::cout << "INC_B_AUDIT report_card_touchable=" << (audit.report_card_touchable ? "YES" : "NO") << '\n';

    tentacula::Field plants;
    Check(plants.Load(c) && plants.plants().size() == 39, "39 Venomous Tentacula load");
    unsigned unlinked = 0, large_heads = 0;
    for (const auto& p : plants.plants()) {
        if (p.body == tentacula::Body::head && p.size == tentacula::Size::large) ++large_heads;
        if (p.body != tentacula::Body::root || !p.link.empty()) continue;
        ++unlinked;
        Check(plants.LinkedHeads(p.actor).size() == 1, "each small-room VT1 reaches exactly one VT2 within 60 uu: " + p.object_name);
    }
    Check(unlinked == 10 && large_heads == 15, "10 unlinked small VT1; 15 large heads (Sam 6 + giant room 9)");
    const auto* sam = ByName(c, "venomoustent1");
    Check(sam && plants.LinkedHeads(sam->actor_reference).size() == 6 && plants.Find(sam->actor_reference)->size == tentacula::Size::small,
          "Sam is a small VT1 with six large heads");
    const auto* vt28 = ByName(c, "venomoustent28");
    Check(vt28 && std::abs(plants.Find(vt28->actor_reference)->timing[0][0] - 0.5F) < 1e-4F &&
          std::abs(plants.Find(vt28->actor_reference)->timing[0][1] - 2.0F) < 1e-4F, "VenomousTent28 timingData[0] = (0.5, 2.0)");
    {
        tentacula::Report r;
        auto copy = plants;
        Check(copy.Incendio(sam->actor_reference, r), "Incendio on Sam");
        unsigned stunned = 0;
        for (const auto head : copy.LinkedHeads(sam->actor_reference)) stunned += copy.Find(head)->phase == tentacula::Phase::stun_down;
        Check(stunned == 6, "one Incendio on Sam stuns all six heads");
    }
    spiky::Field bushes;
    Check(bushes.Load(c) && bushes.bushes().size() == 6, "6 SpikyBush load");
    for (const auto& b : bushes.bushes()) Check(std::abs(b.draw_scale - 2.5F) < 1e-4F, "bush DrawScale 2.5");
    triggers::Repeater repeater;
    Check(repeater.Load(c), "repeat triggers load");
    unsigned frogs = 0, sneaks = 0;
    for (const auto& e : repeater.entries()) { frogs += e.period == 1.0F; sneaks += e.rechecks; }
    Check(frogs == 6 && sneaks >= 2, "6 frog ribbit repeaters and the Gnomesneak rechecks");
    const auto blocks = inc_b::BlockAllCylinders(c);
    Check(blocks.size() == 8, "8 BlockAll cylinders");

    MapEventGraph graph;
    Check(graph.Load(c, hpvr::quest::UsesRetailDispatcherDelays(hpvr::quest::inc_b::kMapId)), "event graph loads the owned map");
    {
        unsigned emitters = 0, switches = 0;
        for (const auto& n : graph.nodes()) {
            emitters += n.kind == MapEventNodeKind::particle && n.class_name == "engine.particlefx";
            switches += n.kind == MapEventNodeKind::particle_trigger;
        }
        Check(emitters == 6 && switches == 5, "6 ParticleFX and 5 ParticleTrigger");
    }
    // Emitter state is the shared graph state.
    const auto visible = [&](std::int32_t actor) {
        const auto* n = graph.Find(actor);
        return n && n->active && n->initial_hidden == n->parity;
    };
    const auto side_spouts = [&](bool want_off) {
        unsigned count = 0;
        for (const auto& n : graph.nodes())
            if (n.kind == MapEventNodeKind::particle && n.tag.ends_with("off")) count += want_off ? !n.active : 1U;
        return count;
    };
    const auto ref = [&](std::string_view name) {
        const auto* a = ByName(c, name);
        Check(a != nullptr, std::string("actor ") + std::string(name));
        return a->actor_reference;
    };
    std::vector<MapEventEffect> log;
    const auto pump = [&](float seconds) {
        for (float t = 0; t < seconds; t += 0.05F) {
            Check(graph.Advance(0.05F), "advance");
            for (auto& e : graph.DrainEffects()) log.push_back(std::move(e));
        }
    };
    const auto moved = [&](std::int32_t actor) {
        return std::ranges::any_of(log, [&](const auto& e) { return e.kind == MapEventKind::mover_trigger && e.actor_reference == actor; });
    };
    // Fountain: four Flipendo paddles -> Counter1(4) -> FountainPuzzleComplete; spouts off one by one, SpoutOn after 4 s.
    for (const auto* paddle : {"spelltrigger5", "spelltrigger6", "spelltrigger7"}) {
        Check(graph.Spell(ref(paddle)), std::string("paddle ") + paddle);
        pump(0.5F);
    }
    Check(!moved(ref("mover34")), "fountain exit closed after three paddles");
    Check(side_spouts(true) == 3, "three side spouts stopped");
    Check(graph.Spell(ref("spelltrigger8")), "fourth paddle");
    pump(1);
    Check(moved(ref("mover34")) && moved(ref("mover35")), "FountainPuzzleComplete opens Mover34/35");
    Check(!visible(ref("particlefx0")), "SpoutOn waits for its 4 s OutDelay");
    pump(3.5F);
    Check(visible(ref("particlefx0")) && visible(ref("particlefx1")), "fountain spout starts");
    Check(side_spouts(true) == side_spouts(false) && side_spouts(false) == 4, "all four side spouts stopped");
    Check(graph.Spell(ref("spelltrigger6")), "retail paddles 6-8 stay re-triggerable");
    pump(5);
    Check(side_spouts(true) == 4, "parked KillSpout robin cannot relight a spout");
    Check(visible(ref("particlefx0")), "parked FillFountain robin keeps the spout on");
    Check(!graph.Spell(ref("spelltrigger5")), "spellTrigger5 is once-only");

    // DragonBush: Counter0 (4) turns DTrig1 off after the fourth bean.
    unsigned beans = 0;
    for (unsigned i = 0; i < 6; ++i) { if (graph.Spell(ref("spelltrigger11"))) ++beans; pump(0.3F); }
    Check(beans == 4, "DragonBush gives four bean shots per visit");

    // Middle room: middis2 fires spikescene 1.0 s after the switch (sparse delays 0.25 + 0.75).
    log.clear();
    Check(graph.Spell(ref("spelltrigger0")), "middle switch");
    float scene_time = -1, t = 0;
    for (; t < 3; t += 0.05F) {
        Check(graph.Advance(0.05F), "advance");
        for (const auto& e : graph.DrainEffects())
            if (e.kind == MapEventKind::cutscene_start && e.actor_reference == ref("cutscene2") && scene_time < 0) scene_time = t + 0.05F;
    }
    Check(std::abs(scene_time - 1.0F) < 0.11F, "spikescene camera at 1.0 s");

    // Ending: StarsTrigger with no stars carried in plays the MINSTARS scene.
    log.clear();
    Check(graph.Touch(ref("starstrigger0")), "stars trigger touch");
    pump(0.1F);
    Check(std::ranges::any_of(log, [&](const auto& e) { return e.kind == MapEventKind::cutscene_start && e.actor_reference == ref("cutscene9"); }),
          "MINSTARS Sprout scene");
    // StarsTrigger.Touch also awards house points once: 20/10/5
    // at 8/6/other carried + collected stars (Inc_A's 5 + Inc_B's 3).
    {
        const auto stars = ref("starstrigger0");
        const auto* node = graph.Find(stars);
        Check(node && node->all_stars == 8 && node->average_stars == 6, "Inc_B StarsTrigger thresholds 6/8");
        Check(std::ranges::count_if(log, [&](const auto& e) { return e.kind == MapEventKind::stars_award && e.actor_reference == stars; }) == 1,
              "StarsTrigger touch emits one house-point award");
        Check(StarsTriggerPoints(*node, 8) == 20 && StarsTriggerPoints(*node, 6) == 10 && StarsTriggerPoints(*node, 3) == 5 &&
              StarsTriggerPoints(*node, 0) == 5, "8, 6 and 3 total stars give +20, +10 and +5");
        log.clear();
        Check(graph.Touch(stars), "second touch");
        pump(0.1F);
        Check(std::ranges::none_of(log, [](const auto& e) { return e.kind == MapEventKind::stars_award; }), "alreadytriggered: no second award");
        for (const auto& [carried, outcome] : {std::pair{8U, "ALLSTARS"}, std::pair{6U, "SOMESTARS"}}) {
            MapEventGraph fresh;
            Check(fresh.Load(c, true), "fresh graph");
            fresh.SetCarriedStars(carried);
            Check(fresh.Touch(stars), "carried stars touch");
            // A checkpoint taken with the award still pending restores it once.
            MapEventGraph saved;
            Check(saved.Load(c, true) && saved.Restore(fresh.Serialize()), "graph with a pending award restores");
            for (auto* g : {&fresh, &saved}) {
                unsigned awards = 0;
                for (const auto& e : g->DrainEffects()) awards += e.kind == MapEventKind::stars_award;
                Check(awards == 1, std::string("one award ") + outcome);
            }
            Check(StarsTriggerPoints(*fresh.Find(stars), fresh.star_count() + fresh.carried_stars()) == (carried == 8 ? 20U : 10U),
                  std::string("carried-star points ") + outcome);
        }
    }
    std::cout << "INC_B_OWNED=PASS vt=" << plants.plants().size() << " bushes=" << bushes.bushes().size()
              << " emitters=" << side_spouts(false) << " blockall=" << blocks.size() << '\n';

    // Survey for the RoundRobin bLoop change on already shipped maps.
    for (const auto* name : {"Maps/Lev_Tut1.unr", "Maps/Lev_Tut1b.unr", "Maps/Lev_Tut2.unr", "Maps/Lev_Tut3.unr", "Maps/Lev_Tut3b.unr",
                             "Maps/Lev2_HogFront.unr"}) {
        const auto shipped = hpvr::wand::inspect_hp1_actor_visuals(root / name);
        if (shipped.status != hpvr::wand::Hp1ProfileStatus::ok) continue;
        MapEventGraph g;
        Check(g.Load(shipped), std::string("shipped map graph loads: ") + name);
        for (const auto& node : g.nodes()) {
            if (node.kind != MapEventNodeKind::round_robin) continue;
            unsigned named = 0;
            for (const auto& a : shipped.actors)
                if (a.actor_reference == node.actor_reference)
                    for (std::int64_t i = 0; i < 16; ++i) named += !census::Name(census::Element(a, "OutEvents", i)).empty();
            Check(named == node.outputs.size(), std::string("shipped RoundRobin has no gap before a later slot: ") + node.object_name);
            std::cout << "ROUNDROBIN map=" << name << " actor=" << node.object_name << " outputs=" << node.outputs.size()
                      << " loop=" << (node.loop ? "YES" : "NO") << '\n';
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        Portable();
        if (argc == 2) Owned(argv[1]);
        std::cout << "INC_B_TESTS=PASS checks=" << checks << " owned=" << (argc == 2 ? "YES" : "NO") << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "INC_B_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
