#include "hpvr/quest_dungeon.h"
#include "hpvr/quest_house_points.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
using namespace hpvr::wand;
namespace dg = hpvr::quest::dungeon;

namespace {
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
Hp1ClassDefaultProperty Text(std::string name, std::string value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.text_value = std::move(value); p.text_value_serialized = true; p.array_index = index;
    return p;
}
Hp1ClassDefaultProperty Bool(std::string name, bool value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.boolean_value = value; p.boolean_value_serialized = true;
    return p;
}
Hp1ClassDefaultProperty Float(std::string name, float value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.value.resize(4); std::memcpy(p.value.data(), &value, 4);
    return p;
}
Hp1ClassDefaultProperty Int(std::string name, std::int32_t value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.value.resize(4); std::memcpy(p.value.data(), &value, 4);
    return p;
}
Hp1ClassDefaultProperty Byte(std::string name, std::uint8_t value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.value = {value};
    return p;
}
Hp1ClassDefaultProperty Object(std::string name, std::vector<std::string> path) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.object_path = std::move(path);
    return p;
}
Hp1ClassDefaultProperty Ref(std::string name, std::int64_t index, std::int32_t actor, std::string alias) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.array_index = index; p.object_reference = actor;
    p.object_reference_serialized = true; p.text_value = std::move(alias); p.text_value_serialized = true;
    return p;
}
Hp1ActorVisual Actor(std::int32_t ref, std::string cls, std::string name, std::array<float, 3> at, std::string tag = {},
                     std::string event = {}) {
    Hp1ActorVisual a; a.actor_reference = ref; a.qualified_class_name = std::move(cls); a.object_name = std::move(name);
    a.location_unreal = {at[0], at[1], at[2]}; a.location_serialized = true; a.tag = std::move(tag); a.event = std::move(event);
    return a;
}
bool Has(const std::vector<MapEventEffect>& effects, MapEventKind kind, std::int32_t ref, bool enabled = true) {
    return std::ranges::any_of(effects, [&](const auto& e) { return e.kind == kind && e.actor_reference == ref && e.enabled == enabled; });
}
bool Near(const dg::Vec3& a, const dg::Vec3& b, float tolerance) {
    return std::abs(a[0] - b[0]) <= tolerance && std::abs(a[1] - b[1]) <= tolerance && std::abs(a[2] - b[2]) <= tolerance;
}
// Applies an event-graph effect batch the way the scene does for this layer.
void Feed(dg::Runtime& runtime, const std::vector<MapEventEffect>& effects) {
    for (const auto& e : effects) (void)runtime.OnEffect(e);
}

Hp1ActorVisualCensus SyntheticCensus() {
    Hp1ActorVisualCensus c;
    c.status = Hp1ProfileStatus::ok;
    c.actors.push_back(Actor(1, "HarryPotter.Harry", "Harry1", {0, 0, 0}, "Harry"));
    auto p1 = Actor(10, "Engine.PatrolPoint", "PatrolPoint1", {100, 0, 0});
    p1.serialized_properties = {Text("NextPatrol_ObjectName", "PatrolPoint2"), Float("pausetime", 1), Text("PauseAnim", "talk_loop"),
        Bool("bUseLookDir", true)};
    p1.rotation_units = {0, 16384, 0};
    auto p2 = Actor(11, "Engine.PatrolPoint", "PatrolPoint2", {100, 100, 0});
    p2.serialized_properties = {Text("NextPatrol_ObjectName", "PatrolPoint1")};
    c.actors.push_back(p1); c.actors.push_back(p2);
    auto snape = Actor(2, "Tut1.CutSnape", "CutSnape0", {0, 50, 0}, "CutSnape");
    snape.serialized_properties = {Text("BumpLines", "(Talk) <snape_new_2>"), Text("CutWalkAnim", "Walk")};
    c.actors.push_back(snape);
    auto assign = Actor(3, "HPBase.TriggerSetBaseCharOnPatrolPath", "TriggerSetBaseCharOnPatrolPath0", {}, "SetPath", "CutSnape");
    assign.serialized_properties = {Text("DestPatrolPoint_ObjectName", "PatrolPoint1")};
    c.actors.push_back(assign);
    auto grant = Actor(4, "HPBase.GiveHousePoints", "GiveHousePoints3", {}, "RemoveHousePoints");
    grant.serialized_properties = {Int("HousePoints", -5)};
    c.actors.push_back(grant);
    auto lesson = Actor(5, "HPBase.CutScene", "CutScene2", {500, 0, 0}, "CutScene");
    lesson.serialized_properties = {Ref("cast", -1, 1, "Harry"), Ref("cast", 2, 2, "Snape"),
        Text("Cast2Script", "talk SNAPE_001"), Text("Cast2Script", "trigger RemoveHousePoints", 1),
        Text("Cast2Script", "trigger SetPath", 2)};
    c.actors.push_back(lesson);
    // Bridge collapse: Harry track triggers a mover tag, then teleports.
    c.actors.push_back(Actor(20, "Engine.Mover", "Mover0", {0, 0, 0}, "Bridge"));
    c.actors.push_back(Actor(21, "HPBase.CutMark", "CutMark9", {1500, -5000, -2000}, "CutMark"));
    auto bridge = Actor(22, "HPBase.CutScene", "CutScene1", {700, 0, 0}, "Bridge");
    bridge.serialized_properties = {Ref("cast", -1, 1, "Harry"), Ref("cast", 1, 0, "Cam"), Ref("Locs", 7, 21, "HPAFLOC"),
        Text("Cast0Script", "Capture", 1), Text("Cast0Script", "Trigger Bridge", 10), Text("Cast0Script", "Teleport HPAFLOC", 17),
        Text("Cast1Script", "Fadeout 1.5", 14), Text("Cast1Script", "Fadein 3.5", 23)};
    c.actors.push_back(bridge);
    auto exit = Actor(23, "HPBase.CutScene", "CutScene5", {900, 0, 0});
    exit.serialized_properties = {Ref("cast", -1, 1, "Harry"), Text("Cast0Script", "ChangeLevel Lev3_DungeonB", 10)};
    c.actors.push_back(exit);
    // Plate with a TriggerControl cage and a levitation block.
    auto plate = Actor(30, "Engine.Trigger", "Trigger16", {-500, 0, -10}, "Trigger", "wingcage2");
    plate.collision_height = 5; plate.collision_height_serialized = true;
    plate.serialized_properties = {Byte("TriggerType", 2), Object("ClassProximityType", {"HPBase", "baseProps"})};
    c.actors.push_back(plate);
    auto cage = Actor(31, "Engine.Mover", "Mover14", {-500, 0, 100}, "wingcage2");
    cage.initial_state = "TriggerControl";
    c.actors.push_back(cage);
    auto block = Actor(32, "HProps.WingardiumBlock", "WingardiumBlock0", {-800, 0, 20});
    block.collision_radius = block.collision_height = 32; block.collision_radius_serialized = block.collision_height_serialized = true;
    c.actors.push_back(block);
    // Grid block and matching / non-matching pit triggers.
    auto grid = Actor(40, "Engine.GridMover2", "GridMover14", {0, -1000, 0}, "Grid1", "Bob");
    grid.collision_radius = 48; grid.collision_height = 96; grid.collision_radius_serialized = grid.collision_height_serialized = true;
    c.actors.push_back(grid);
    auto bob = Actor(41, "Engine.Trigger", "Trigger9", {300, -1000, -232}, "Bob", "Doubletall");
    bob.collision_radius = 96; bob.collision_radius_serialized = true;
    bob.serialized_properties = {Byte("TriggerType", 2), Object("ClassProximityType", {"Engine", "GridMover2"}),
        Bool("bTT_CP_EventMustMatchTag", true), Bool("bTriggerOnceOnly", true)};
    c.actors.push_back(bob);
    auto judy = Actor(42, "Engine.Trigger", "Trigger11", {300, -1000, -232}, "Judy", "Doubletall");
    judy.serialized_properties = {Byte("TriggerType", 2), Object("ClassProximityType", {"Engine", "GridMover"}),
        Bool("bTT_CP_EventMustMatchTag", true), Bool("bTriggerOnceOnly", true)};
    c.actors.push_back(judy);
    c.actors.push_back(Actor(43, "Engine.Counter", "Counter8", {}, "Doubletall", "Releaseblock"));
    auto reset = Actor(44, "Engine.GridResetTrigger", "GridResetTrigger2", {300, -1200, -400}, "GridResetTrigger");
    reset.collision_radius = 160; reset.collision_radius_serialized = true;
    reset.serialized_properties = {Byte("TriggerType", 3), Float("ReTriggerDelay", .5F)};
    c.actors.push_back(reset);
    auto pain = Actor(50, "Engine.ZoneInfo", "ZoneInfo1", {});
    pain.serialized_properties = {Int("DamagePerSec", 200), Bool("bPainZone", true)};
    c.actors.push_back(pain);
    auto burn = Actor(52, "Engine.ZoneInfo", "ZoneInfo9", {});  // typed: PainTimer damage, not a pit
    burn.serialized_properties = {Int("DamagePerSec", 200), Bool("bPainZone", true), Text("DamageType", "Burned")};
    c.actors.push_back(burn);
    auto wind = Actor(51, "Engine.TriggerWind", "TriggerWind0", {2000, 0, 0}, "Wind");
    wind.initial_state = "TriggerToggles"; wind.rotation_units = {0, -16384, 0};
    wind.serialized_properties = {Float("WindSpeed", 250), Int("WindRadius", 128)};
    c.actors.push_back(wind);
    auto baron = Actor(60, "Hub3.BloodyBaron", "BloodyBaron0", {3000, 0, 0}, "WindDispatcher");
    baron.collision_radius = 48.6F; baron.collision_height = 100.8F;
    baron.collision_radius_serialized = baron.collision_height_serialized = true;
    baron.serialized_properties = {Float("nGhostDamage", 10), Bool("bWaitForTrigger", true), Bool("bFollowPatrolPoints", true),
        Text("firstPatrolPointObjectName", "PatrolPoint1"), Float("AirSpeed", 90)};
    c.actors.push_back(baron);
    auto moly = Actor(70, "HProps.Molly", "Molly0", {-200, 200, 0}, "Molly", "GotMolly");
    moly.collision_radius = 16; moly.collision_height = 32; moly.collision_radius_serialized = moly.collision_height_serialized = true;
    c.actors.push_back(moly);
    auto dittany = Actor(71, "HProps.Dittany", "Dittany1", {-300, 200, 0}, "Dittany");
    dittany.collide_actors = false; dittany.collide_actors_serialized = true;
    c.actors.push_back(dittany);
    c.actors.push_back(Actor(72, "Engine.Mover", "Mover2", {-250, 300, 0}, "GotMolly"));
    return c;
}

dg::Vec3 PoseAt(const dg::Runtime& runtime, std::int32_t actor) {
    const auto poses = runtime.Poses();
    const auto found = std::ranges::find(poses, actor, &dg::ActorPose::actor);
    Check(found != poses.end(), "walker pose present");
    return found->position;
}

void Synthetic() {
    Check(dg::QuestLevelStem(" Lev3_DungeonB.unr ") == "lev3_dungeonb" && dg::QuestLevelStem("Maps\\Lev5_Chess.unr") == "lev5_chess",
          "ChangeLevel names normalise to a lowercase stem");
    std::array<unsigned, 4> houses{10, 20, 30, 3};
    Check(campaign::ApplyHousePointDelta(houses, -5, 1) == -3 && houses[campaign::kGryffindor] == 0 && houses[0] == 10,
          "deduction saturates Gryffindor at zero and leaves rivals");
    houses[campaign::kGryffindor] = 40;
    Check(campaign::ApplyHousePointDelta(houses, -5, 1) == -5 && houses[campaign::kGryffindor] == 35, "Snape docks five points");
    Check(campaign::ApplyHousePointDelta(houses, 5, 1) == 5 && houses[campaign::kGryffindor] == 40, "positive grants still raise");

    const auto census = SyntheticCensus();
    dg::Layout layout;
    Check(dg::LoadLayout(census, layout), "synthetic dungeon layout loads");
    Check(layout.harry == 1 && layout.snape == 2 && layout.baron == 60, "cast roles recognised");
    Check(layout.lesson.cutscene == 5 && layout.lesson.house_tag == "removehousepoints" && layout.lesson.patrol_tag == "setpath",
          "lesson scene recognised from its script");
    Check(layout.bridge.cutscene == 22 && layout.bridge.bridge_movers == std::vector<std::int32_t>{20} &&
          Near(layout.bridge.landing, {1500, -5000, -2000}, .01F) && layout.bridge.fade_out == 1.5F && layout.bridge.fade_in == 3.5F,
          "bridge collapse resolves the landing through Locs");
    Check(layout.exit.cutscene == 23 && layout.exit.next_stem == "lev3_dungeonb", "exit ChangeLevel recognised");
    Check(layout.proximity.size() == 3 && layout.grid_resets.size() == 1 && layout.pain_zones.size() == 2 && layout.winds.size() == 1,
          "owned systems collected");
    const auto plate = std::ranges::find(layout.proximity, 30, &dg::ProximityTrigger::actor);
    const auto pit = std::ranges::find(layout.proximity, 41, &dg::ProximityTrigger::actor);
    Check(!plate->dispatch_event && pit->dispatch_event && plate->shape.radius == 40 && plate->shape.height == 5,
          "plate drives control movers only; pit trigger reaches a counter");
    Check(std::ranges::find(layout.ingredients, 71, &dg::IngredientPickup::actor)->collectable == false, "teaser Dittany is not collectable");
    Check(layout.patrols.Loops(10) && layout.patrols.Chain(10).size() == 2, "patrol chain loops");

    dg::Runtime runtime;
    Check(runtime.Load(layout), "runtime loads");
    Check(runtime.OwnsTrigger(30) && runtime.OwnsTrigger(41) && !runtime.OwnsTrigger(5), "runtime owns class-proximity triggers only");
    // Lesson: deduction and Snape patrol.
    Check(runtime.OnEffect({MapEventKind::actor_trigger, 4, "removehousepoints", {}, true}) && runtime.DrainHousePointDelta() == -5 &&
          runtime.DrainHousePointDelta() == 0 && runtime.errand_assigned() && runtime.ErrandRemaining().size() == 4,
          "GiveHousePoints -5 assigns the errand");
    Check(runtime.OnEffect({MapEventKind::actor_trigger, 3, "setpath", {}, true}), "patrol assignment consumed");
    dg::Inputs in;
    in.harry = {{-3000, -3000, 0}, 22, 45};
    for (int i = 0; i < 4; ++i) (void)runtime.Advance(.1F, in);
    auto poses = runtime.Poses();
    const auto snape = std::ranges::find(poses, 2, &dg::ActorPose::actor);
    Check(snape->moving && snape->position[0] > 0 && snape->anim == "walk", "Snape walks to PatrolPoint19 after the lecture");
    for (int i = 0; i < 6; ++i) (void)runtime.Advance(.1F, in);
    poses = runtime.Poses();
    Check(std::ranges::find(poses, 2, &dg::ActorPose::actor)->anim == "talk_loop", "Snape holds the PauseAnim at the point");
    in.cinematic = true;
    in.captured = {2};
    const auto frozen = runtime.Poses();
    (void)runtime.Advance(.5F, in);
    Check(PoseAt(runtime, 2) ==
          std::ranges::find(frozen, 2, &dg::ActorPose::actor)->position, "a captured cast member stops patrolling");
    // A cutscene MOVETO moved Snape: his patrol continues from there, never from the stale spot.
    runtime.SyncPosition(2, {111, 222, -9999});
    in.cinematic = false;
    in.captured.clear();
    (void)runtime.Advance(.01F, in);
    {
        const auto moved = PoseAt(runtime, 2);
        Check(std::hypot(moved[0] - 111, moved[1] - 222) < 5 && moved[2] != -9999, "SyncPosition takes X/Y and keeps the walker height");
    }

    // Plate: open on touch, close on UnTouch.
    in.levitation_positions[32] = {-500, 0, 27};
    auto out = runtime.Advance(.016F, in);
    Check(Has(out.mover_effects, MapEventKind::mover_trigger, 31, true) && out.dispatch.empty(), "block on plate opens TriggerControl cage");
    out = runtime.Advance(.016F, in);
    Check(out.mover_effects.empty(), "occupied plate emits no repeats");
    in.levitation_positions[32] = {-500, 0, 200};
    out = runtime.Advance(.016F, in);
    Check(Has(out.mover_effects, MapEventKind::mover_trigger, 31, false), "lifting the block closes the cage");

    // Grid pit: column contact, tag match and once-only.
    in.grid_positions[40] = {300, -1000, 0};
    out = runtime.Advance(.016F, in);
    Check(out.dispatch == std::vector<std::string>{"doubletall"}, "GridMover2 Bob reaches only its matching trigger");
    in.grid_positions[40] = {0, -1000, 0};
    (void)runtime.Advance(.5F, in);
    in.grid_positions[40] = {300, -1000, 0};
    Check(runtime.Advance(.016F, in).dispatch.empty(), "once-only pit trigger does not refire");
    in.harry = {{300, -1200, -400}, 22, 45};
    Check(runtime.Advance(.016F, in).grid_reset, "falling into the side pit resets the grid");
    Check(!runtime.Advance(.016F, in).grid_reset, "reset fires on entry only");

    // Pain zones (Pawn.FootZoneChange/PainTimer, Harry.TakeDamage).
    Check(layout.pain_zones[0].lethal && layout.pain_zones[0].damage_type.empty() && !layout.pain_zones[1].lethal &&
          layout.pain_zones[1].damage_type == "burned", "untyped pain zone is ZonePain (lethal), typed one is not");
    in.harry = {{-3000, -3000, 0}, 22, 45};
    in.harry_zone = 50;
    out = runtime.Advance(1.F / 90, in);
    Check(out.pit_death && out.zone_damage == 0, "feet in the untyped pain zone: instant pit death");
    in.harry_foot_zone = 50; in.harry_zone = 0; in.harry_head_zone = 0;
    Check(runtime.Advance(1.F / 90, in).pit_death, "the foot sample decides (FootRegion)");
    in.harry_foot_zone = in.harry_head_zone = 0;
    in.harry_zone = 52;
    unsigned pain = 0, ticks = 0;
    for (int i = 0; i < 90; ++i) {
        const auto o = runtime.Advance(1.F / 90, in);
        Check(!o.pit_death, "typed pain zone is not a pit");
        pain += o.zone_damage; ticks += o.zone_damage ? 1 : 0;
    }
    Check(pain == 200 && ticks == 1, "PainTimer: first tick after 0.01 s, DamagePerSec * depth 1.0, then once a second");
    for (int i = 0; i < 90; ++i) pain += runtime.Advance(1.F / 90, in).zone_damage;
    Check(pain == 400, "second PainTimer tick one second later");
    in.harry_foot_zone = 52; in.harry_zone = in.harry_head_zone = 1;
    Check(runtime.Advance(.5F, in).zone_damage == 80, "feet only: depth 0.4");
    in.harry_foot_zone = 0; in.harry_zone = 0;
    (void)runtime.Advance(.5F, in);
    Check(runtime.Advance(.02F, in).zone_damage == 0, "leaving resets PainTime");
    in.harry_foot_zone = 52;
    Check(runtime.Advance(.02F, in).zone_damage == 80, "re-entry ticks again after 0.01 s");
    in.harry_foot_zone = 0; in.harry_zone = 0;
    (void)runtime.Advance(.02F, in);

    // Wind.
    Check(layout.winds[0].radius == 128.0F * 128.0F && layout.winds[0].change_time == 0, "WindRadius squared, unserialized ChangeTime is 0");
    Check(runtime.OnEffect({MapEventKind::actor_trigger, 51, "wind", {}, true}) && runtime.WindOn(51) && runtime.WindStrength(51) == 1,
          "TriggerWind toggles on instantly (retail DeltaTime/0)");
    (void)runtime.OnEffect({MapEventKind::actor_trigger, 51, "wind", {}, true});
    (void)runtime.Advance(.016F, in);
    Check(!runtime.WindOn(51) && runtime.WindStrength(51) == 0, "second toggle calms the wind");

    // Baron: waits for trigger, then hurts and stuns on contact.
    in.harry = {{3000, 0, 0}, 22, 45};
    Check(runtime.Advance(.1F, in).damage == 0 && !runtime.baron_active(), "dormant Baron is harmless");
    Check(runtime.OnEffect({MapEventKind::actor_trigger, 60, "winddispatcher", {}, true}) && runtime.baron_active(), "Baron patrol starts");
    {   // CutScene0 holds the camera on the Baron without casting him: he keeps moving, and does no harm.
        const auto before = PoseAt(runtime, 60);
        auto cut = in;
        cut.cinematic = true;
        cut.captured = {1};
        Check(runtime.Advance(.016F, cut).damage == 0, "no Baron damage while Harry is captured");
        Check(PoseAt(runtime, 60) != before, "uncast Baron patrols during a cutscene");
    }
    out = runtime.Advance(.016F, in);
    Check(out.damage == 10, "Baron contact deals 10");
    Check(runtime.Advance(.5F, in).damage == 0, "stunned Baron does not hit again");

    // Ingredients.
    dg::Cylinder harry{{-200, 200, 0}, 22, 45};
    const auto touched = runtime.TouchedIngredients(harry);
    Check(touched == std::vector<std::int32_t>{70}, "Moly touched");
    const auto got = runtime.Collect(70);
    Check(got && got->kind == dg::Ingredient::moly && got->event == "gotmolly" && runtime.travel().Has(dg::Ingredient::moly),
          "Moly sets bHasMoly and reports GotMolly");
    Check(!runtime.Collect(70) && !runtime.Collect(71) && runtime.TouchedIngredients(harry).empty(), "pickup once; teaser excluded");
    Check(dg::TravelFlagName(dg::Ingredient::moly) == "bHasMoly", "travel flag name");

    // Bridge and exit.
    runtime.OnCutsceneCommand(22, false, "fadeout", "1.5");
    for (int i = 0; i < 3; ++i) (void)runtime.Advance(.25F, in);
    Check(std::abs(runtime.fade_alpha() - .5F) < .01F, "fade out ramps");
    runtime.OnCutsceneCommand(22, true, "teleport", "HPAFLOC");
    const auto landing = runtime.DrainRelocation();
    Check(landing && Near(*landing, {1500, -5000, -2000}, .01F) && runtime.bridge_collapsed() && !runtime.DrainRelocation(),
          "bridge teleport relocates the player once");
    runtime.OnCutsceneCommand(23, true, "changelevel", "Lev3_DungeonB");
    Check(runtime.DrainTravel() == std::optional<std::string>{"lev3_dungeonb"}, "exit requests DungeonB travel");

    // Checkpoint.
    const auto bank = runtime.Serialize();
    dg::Runtime restored;
    Check(restored.Load(layout) && restored.Restore(bank) && restored.Serialize() == bank, "runtime round trip");
    auto broken = bank; broken.replace(0, 3, "DG9");
    Check(!restored.Restore(broken) && restored.Serialize() == bank, "corrupt bank rejected transactionally");
    dg::Layout other = layout; other.fingerprint ^= 1;
    dg::Runtime foreign; Check(foreign.Load(other) && !foreign.Restore(bank), "another map's bank rejected");
    // Interrupted bridge never strands the player.
    dg::Runtime skip; (void)skip.Load(layout);
    skip.OnCutsceneCommand(22, false, "fadeout", "1.5");
    skip.OnCutsceneFinished(22);
    Check(skip.DrainRelocation().has_value() && skip.bridge_collapsed(), "skipped collapse still relocates");
    for (int i = 0; i < 40; ++i) (void)skip.Advance(.25F, in);
    Check(skip.fade_alpha() == 0, "skipped collapse clears the fade");

    // Event graph additions.
    MapEventGraph graph;
    Check(graph.Load(census), "graph loads synthetic dungeon");
    Check(graph.Find(40) && graph.Find(40)->kind == MapEventNodeKind::mover, "GridMover2 is a mover node");
    Check(graph.Find(4) && graph.Find(60) && graph.Find(51), "GiveHousePoints, BloodyBaron and TriggerWind are receivers");
    Check(graph.Dispatch("RemoveHousePoints") && Has(graph.DrainEffects(), MapEventKind::actor_trigger, 4), "deduction reachable by tag");
    Check(graph.Spell(40) && Has(graph.DrainEffects(), MapEventKind::mover_trigger, 40), "Flipendo pushes a GridMover2");
}

std::int32_t Named(const Hp1ActorVisualCensus& census, std::string_view name) {
    for (const auto& a : census.actors) if (patrol::Fold(a.object_name) == patrol::Fold(name)) return a.actor_reference;
    throw std::runtime_error("owned actor missing: " + std::string(name));
}

// The Lev3_Dungeon event-graph additions must not change any shipped map's graph (save
// fingerprints and node sets stay as they were).
void ShippedMapsUnchanged(const std::filesystem::path& root) {
    for (const auto& map : kQuestMaps) {
        if (map.id >= 14) continue;  // later Lev3 rows may place them
        const auto census = inspect_hp1_actor_visuals(root / map.package_path);
        Check(census.status == Hp1ProfileStatus::ok, "owned shipped map census");
        for (const auto& a : census.actors) {
            const auto cls = patrol::Fold(a.qualified_class_name);
            Check(cls != "engine.gridmover2" && cls != "hpbase.givehousepoints" && cls != "hub3.bloodybaron" &&
                  cls != "engine.triggerwind", "shipped maps carry none of the new dungeon receivers");
        }
    }
}

void Owned(const std::filesystem::path& root) {
    ShippedMapsUnchanged(root);
    const auto census = inspect_hp1_actor_visuals(root / dg::kPackagePath);
    Check(census.status == Hp1ProfileStatus::ok, "owned Lev3_Dungeon census");
    const auto ref = [&](std::string_view name) { return Named(census, name); };
    dg::Layout layout;
    Check(dg::LoadLayout(census, layout), "owned dungeon layout");
    {   // Row 17 pins the retail counts: 10 CutScenes, 2 WingardiumBlocks, Star2/Star3.
        const auto* row = FindQuestMap(17);
        const auto count = [&](std::string_view cls) {
            return static_cast<unsigned>(std::ranges::count_if(census.actors, [&](const auto& a) { return patrol::Fold(a.qualified_class_name) == cls; }));
        };
        Check(row && HasPlacedStars(17) && PlacedStarCount(17) == 2 && count("hprops.star") == 2 && row->counts.challenge_scenes == 10 &&
              count("hpbase.cutscene") == 10 && row->counts.charms_blocks == 2 && count("hprops.wingardiumblock") == 2,
              "row 17 counts match the owned Lev3_Dungeon census");
    }
    Check(layout.harry == ref("Harry1") && layout.snape == ref("CutSnape0") && layout.baron == ref("BloodyBaron0"), "owned cast roles");
    Check(layout.lesson.cutscene == ref("CutScene2") && layout.lesson.house_tag == "removehousepoints" &&
          layout.lesson.patrol_tag == "triggersetbasecharonpatrolpath", "owned lesson CutScene2");
    Check(layout.grants.size() == 1 && layout.grants[0].points == -5, "owned GiveHousePoints -5");
    Check(layout.assigns.size() == 1 && layout.assigns[0].destination == ref("PatrolPoint19") && layout.assigns[0].character_tag == "cutsnape",
          "owned Snape patrol assignment");
    Check(layout.bridge.cutscene == ref("CutScene1") && layout.bridge.bridge_tag == "dungbridge1" &&
          layout.bridge.bridge_movers.size() == 2 && Near(layout.bridge.landing, {1506.7F, -5191.1F, -2262}, .5F) &&
          layout.bridge.fade_out == 1.5F && layout.bridge.fade_in == 3.5F, "owned bridge collapse to CutMark9");
    Check(layout.exit.cutscene == ref("CutScene5") && layout.exit.next_stem == dg::kNextStem, "owned exit to Lev3_DungeonB");
    Check(layout.proximity.size() == 6 && layout.control_movers.size() == 7, "owned six class-proximity triggers, seven TriggerControl movers");
    Check(layout.grid_resets.size() == 2 && layout.winds.size() == 1 && layout.lights.size() == 3, "owned resets, wind, lights");
    Check(layout.pain_zones.size() == 5 && std::ranges::count_if(layout.pain_zones, [](const auto& z) { return !z.kill; }) == 1,
          "owned one non-kill pain zone");
    {   // ZoneInfo1 (1800,-5156,-2641): DamagePerSec 200, no DamageType -> 'ZonePain' -> hit_InstantPitDeath.
        const auto zone1 = std::ranges::find(layout.pain_zones, ref("ZoneInfo1"), &dg::PainZone::zone_actor);
        Check(zone1 != layout.pain_zones.end() && !zone1->kill && zone1->damage_per_second == 200 && zone1->damage_type.empty() &&
              zone1->lethal, "owned ZoneInfo1 is an untyped (ZonePain) pit: lethal on entry");
        Check(std::ranges::all_of(layout.pain_zones, [](const auto& z) { return z.lethal; }), "every owned pain zone is ZonePain");
    }
    const auto collectable = std::ranges::count_if(layout.ingredients, [](const auto& i) { return i.collectable; });
    Check(layout.ingredients.size() == 3 && collectable == 2, "owned Moly and bark collectable, Dittany teaser");
    const auto* baron = layout.FindCharacter(layout.baron);
    Check(baron && baron->wait_for_trigger && baron->ghost_damage == 10 && layout.patrols.Loops(baron->first_point) &&
          layout.patrols.Chain(baron->first_point).size() == 17, "owned Baron 17-point loop");
    Check(layout.patrols.Loops(ref("PatrolPoint19")) && layout.patrols.Chain(ref("PatrolPoint19")).size() == 4, "owned Snape 4-point loop");
    Check(layout.characters.size() == 7, "owned Snape, Ron, four students and the Baron");
    Check(layout.cards.size() == 1 && layout.cards[0].actor == ref("WCKetteridge0") && layout.cards[0].card_id == 49 &&
          campaign::CardMask(49) != 0, "owned Elladora Ketteridge card 49 is a campaign card");

    MapEventGraph graph;
    Check(graph.Load(census), "owned event graph");
    dg::Runtime runtime;
    Check(runtime.Load(layout), "owned runtime");
    std::array<unsigned, 4> houses{40, 30, 50, 45};

    // Potions classroom lesson.
    Check(graph.Touch(ref("CutScene2")) && Has(graph.DrainEffects(), MapEventKind::cutscene_start, ref("CutScene2")), "lesson cutscene starts");
    Check(graph.Dispatch("RemoveHousePoints"), "lesson deduction tag");
    Feed(runtime, graph.DrainEffects());
    Check(campaign::ApplyHousePointDelta(houses, runtime.DrainHousePointDelta(), 1) == -5 && houses[campaign::kGryffindor] == 40,
          "Gryffindor loses five points");
    Check(graph.Dispatch("TriggerSetBaseCharOnPatrolPath"), "Snape patrol tag");
    Feed(runtime, graph.DrainEffects());
    runtime.OnCutsceneFinished(ref("CutScene2"));
    Check(runtime.errand_assigned() && runtime.ErrandRemaining().size() == 4, "errand lists four ingredients");
    dg::Inputs in;
    in.harry = {{3896, 695, 1304}, 22, 45};
    for (int i = 0; i < 300; ++i) (void)runtime.Advance(.1F, in);
    const auto poses = runtime.Poses();
    const auto snape = std::ranges::find(poses, layout.snape, &dg::ActorPose::actor);
    Check(Near(snape->position, layout.patrols.At(ref("PatrolPoint19"))->position, 600), "Snape patrols the classroom loop");

    // Dittany teaser, bridge collapse and teleport.
    Check(graph.Touch(ref("CutScene1")) && Has(graph.DrainEffects(), MapEventKind::cutscene_start, ref("CutScene1")), "bridge cutscene");
    Check(graph.Dispatch("Dungbridge1"), "bridge tag");
    auto effects = graph.DrainEffects();
    for (const auto mover : layout.bridge.bridge_movers) Check(Has(effects, MapEventKind::mover_trigger, mover), "bridge movers fall");
    runtime.OnCutsceneCommand(ref("CutScene1"), false, "Fadeout", "1.5");
    runtime.OnCutsceneCommand(ref("CutScene1"), true, "Teleport", "HPAFLOC");
    const auto landing = runtime.DrainRelocation();
    Check(landing && Near(*landing, {1506.7F, -5191.1F, -2262}, .5F), "player lands in the lower dungeon");

    // 3blockroom: both blocks over the pit release the gates.
    in.harry = {*landing, 22, 45};
    in.grid_positions[ref("GridMover14")] = {656, -5200, -2224};
    auto out = runtime.Advance(.016F, in);
    Check(out.dispatch == std::vector<std::string>{"doubletall"}, "GridMover14 (Bob) counted");
    for (const auto& tag : out.dispatch) (void)graph.Dispatch(tag);
    Check(graph.DrainEffects().empty(), "one block is not enough");
    in.grid_positions[ref("GridMover14")] = {368, -5008, -2224};
    in.grid_positions[ref("GridMover15")] = {656, -5200, -2224};
    out = runtime.Advance(.5F, in);
    Check(out.dispatch == std::vector<std::string>{"doubletall"}, "GridMover15 (Judy) counted");
    for (const auto& tag : out.dispatch) (void)graph.Dispatch(tag);
    effects = graph.DrainEffects();
    Check(Has(effects, MapEventKind::mover_trigger, ref("Mover47")) && Has(effects, MapEventKind::mover_trigger, ref("Mover48")),
          "Releaseblock raises both gates");
    Check(graph.Spell(ref("GridMover14")) && Has(graph.DrainEffects(), MapEventKind::mover_trigger, ref("GridMover14")),
          "Flipendo pushes the GridMover2 block");
    in.harry = {{616, -5428, -2600}, 22, 45};
    Check(runtime.Advance(.016F, in).grid_reset, "pit fall resets the blocks");

    // Moly room.
    const auto molly = ref("Molly0");
    in.harry = {{-162.6F, -5199.5F, -1973}, 22, 45};
    Check(runtime.TouchedIngredients(in.harry) == std::vector<std::int32_t>{molly}, "Moly reachable");
    Check(runtime.Collect(molly) && graph.Signal(molly) && Has(graph.DrainEffects(), MapEventKind::mover_trigger, ref("Mover2")),
          "GotMolly opens Mover2");

    // Bloody Baron hall.
    Check(graph.Touch(ref("Trigger0")), "Baron hall trigger");
    effects = graph.DrainEffects();
    Check(Has(effects, MapEventKind::cutscene_start, ref("CutScene0")) && Has(effects, MapEventKind::actor_trigger, layout.baron),
          "WindDispatcher reaches CutScene0 and the Baron");
    Feed(runtime, effects);
    Check(runtime.baron_active(), "Baron starts patrolling");
    Check(graph.Advance(2.6F), "flicker delays");
    effects = graph.DrainEffects();
    Feed(runtime, effects);
    Check(runtime.WindOn(ref("TriggerWind0")) && runtime.WindStrength(ref("TriggerWind0")) == 1,
          "wind gust at 2.5 s, full at once (ChangeTime not serialized)");
    const auto lit = std::ranges::count_if(layout.lights, [&](const auto& l) { return Has(effects, MapEventKind::actor_trigger, l.actor); });
    Check(lit >= 1, "TriggerLights flicker");
    Check(graph.Advance(4.0F), "rest of the hall sequence");
    Feed(runtime, graph.DrainEffects());
    Check(!runtime.WindOn(ref("TriggerWind0")), "wind calms at 4.5 s");
    in.harry = {{-6000, 3000, 0}, 22, 45};
    bool opened = false, closed = false;
    for (int i = 0; i < 2400 && !(opened && closed); ++i) {
        out = runtime.Advance(.05F, in);
        if (Has(out.mover_effects, MapEventKind::mover_trigger, ref("Mover21"), true)) opened = true;
        if (opened && Has(out.mover_effects, MapEventKind::mover_trigger, ref("Mover21"), false)) closed = true;
    }
    Check(opened && closed, "the Baron opens Mover21 while passing and it closes behind him");
    const auto hall_poses = runtime.Poses();
    const auto baron_pose = std::ranges::find(hall_poses, layout.baron, &dg::ActorPose::actor);
    in.harry = {baron_pose->position, 22, 45};
    Check(runtime.Advance(.016F, in).damage == 10, "Baron contact damage");

    // Gnome room and dragon statue.
    for (int i = 0; i < 6; ++i) Check(graph.Dispatch("hole"), "gnome defeated");
    effects = graph.DrainEffects();
    for (const auto* door : {"Mover29", "Mover30", "Mover52"}) Check(Has(effects, MapEventKind::mover_trigger, ref(door)), "KN2 doors open");
    Check(Has(effects, MapEventKind::cutscene_start, ref("CutScene8")), "KN2 camera");
    const auto dragon = ref("spellTrigger22");
    Check(graph.Spell(dragon) && Has(graph.DrainEffects(), MapEventKind::mover_trigger, ref("Mover32")), "first spin");
    Check(graph.Advance(5) && graph.Spell(dragon), "second spin");
    effects = graph.DrainEffects();
    Check(Has(effects, MapEventKind::mover_trigger, ref("Mover32")), "second spin moves the statue back");
    Check(graph.Advance(5), "bean spawns");
    effects = graph.DrainEffects();
    Check(std::ranges::count_if(effects, [](const auto& e) { return e.kind == MapEventKind::actor_trigger; }) >= 8, "eight bean spawns");
    Check(graph.Advance(5) && !graph.Spell(dragon), "dragon switch fires only twice");

    // Wiggentree bark.
    const auto bark = ref("WiggentreeBark0");
    Check(runtime.Collect(bark) && graph.Signal(bark), "bark collected");
    effects = graph.DrainEffects();
    Check(Has(effects, MapEventKind::mover_trigger, ref("Mover13")) && Has(effects, MapEventKind::music, ref("MusicEvent10")),
          "GotWiggentreeBark opens Mover13 and changes music");
    Check(runtime.travel().Has(dg::Ingredient::moly) && runtime.travel().Has(dg::Ingredient::wiggentree_bark) &&
          runtime.ErrandRemaining().size() == 2, "Dittany and mucus remain for Lev3_DungeonB");

    // Wingardium plate puzzle.
    const auto block0 = ref("WingardiumBlock0"), block1 = ref("WingardiumBlock1");
    const auto at = [&](std::string_view name) { return layout.proximity[static_cast<std::size_t>(
        std::ranges::find(layout.proximity, ref(name), &dg::ProximityTrigger::actor) - layout.proximity.begin())].shape.center; };
    in.levitation_positions[block0] = at("Trigger16"); in.levitation_positions[block0][2] += 30;
    out = runtime.Advance(.016F, in);
    Check(Has(out.mover_effects, MapEventKind::mover_trigger, ref("Mover11")) && Has(out.mover_effects, MapEventKind::mover_trigger, ref("Mover14")),
          "wingcage2 lifts the cage over block1");
    in.levitation_positions[block1] = at("Trigger14"); in.levitation_positions[block1][2] += 30;
    out = runtime.Advance(.016F, in);
    Check(Has(out.mover_effects, MapEventKind::mover_trigger, ref("Mover28")), "wingcage1 lifts the exit-plate cage");
    in.levitation_positions[block0] = at("Trigger17"); in.levitation_positions[block0][2] += 30;
    out = runtime.Advance(.016F, in);
    Check(Has(out.mover_effects, MapEventKind::mover_trigger, ref("Mover14"), false) &&
          Has(out.mover_effects, MapEventKind::mover_trigger, ref("Mover53")), "moving block0 drops cage 2 and opens the exit");

    // Exit.
    Check(graph.Touch(ref("CutScene5")) && Has(graph.DrainEffects(), MapEventKind::cutscene_start, ref("CutScene5")), "exit cutscene");
    runtime.OnCutsceneCommand(ref("CutScene5"), true, "ChangeLevel", "Lev3_DungeonB");
    Check(runtime.DrainTravel() == std::optional<std::string>{std::string(dg::kNextStem)}, "travel to Lev3_DungeonB");

    const auto bank = runtime.Serialize();
    dg::Runtime resumed;
    Check(resumed.Load(layout) && resumed.Restore(bank) && resumed.Serialize() == bank, "owned runtime checkpoint");
    MapEventGraph graph_resumed;
    Check(graph_resumed.Load(census) && graph_resumed.Restore(graph.Serialize()), "owned graph checkpoint");
    std::cout << "OWNED_LEV3_DUNGEON=PASS nodes=" << graph.nodes().size() << " runtime_bytes=" << bank.size() << '\n';
}
}  // namespace

int main(int argc, char** argv) {
    try {
        Synthetic();
        if (argc == 2) Owned(std::filesystem::path(argv[1]));
        std::cout << "DUNGEON=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "DUNGEON=FAIL " << e.what() << '\n';
        return 1;
    }
}
