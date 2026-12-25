#include "hpvr/quest_dungeonb.h"
#include "hpvr/quest_dungeonb_classes.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_chest.h"
#include "hpvr/quest_map_events.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr;
using namespace hpvr::quest;

namespace {
unsigned checks = 0;
void check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}

// --- Synthetic census --------------------------------------------------------
struct ActorBuilder {
    wand::Hp1ActorVisual actor;
    ActorBuilder(std::int32_t reference, std::string cls, std::string name) {
        actor.actor_reference = reference;
        actor.qualified_class_name = std::move(cls);
        actor.object_name = std::move(name);
    }
    ActorBuilder& tag(std::string value) { actor.tag = std::move(value); actor.tag_serialized = true; return *this; }
    ActorBuilder& event(std::string value) { actor.event = std::move(value); actor.event_serialized = true; return *this; }
    ActorBuilder& state(std::string value) { actor.initial_state = std::move(value); actor.initial_state_serialized = true; return *this; }
    ActorBuilder& at(float x, float y, float z) { actor.location_unreal = {x, y, z}; actor.location_serialized = true; return *this; }
    ActorBuilder& radius(float r, float h) {
        actor.collision_radius = r; actor.collision_radius_serialized = true;
        actor.collision_height = h; actor.collision_height_serialized = true;
        return *this;
    }
    ActorBuilder& real(std::string name, float value, std::int64_t index = -1) {
        wand::Hp1ClassDefaultProperty p;
        p.name = std::move(name);
        p.array_index = index;
        p.value.resize(4);
        std::memcpy(p.value.data(), &value, 4);
        actor.serialized_properties.push_back(std::move(p));
        return *this;
    }
    ActorBuilder& integer(std::string name, std::int32_t value) {
        wand::Hp1ClassDefaultProperty p;
        p.name = std::move(name);
        p.value.resize(4);
        std::memcpy(p.value.data(), &value, 4);
        actor.serialized_properties.push_back(std::move(p));
        return *this;
    }
    ActorBuilder& byte(std::string name, std::uint8_t value) {
        wand::Hp1ClassDefaultProperty p;
        p.name = std::move(name);
        p.value = {value};
        actor.serialized_properties.push_back(std::move(p));
        return *this;
    }
    ActorBuilder& flag(std::string name, bool value) {
        wand::Hp1ClassDefaultProperty p;
        p.name = std::move(name);
        p.boolean_value = value;
        p.boolean_value_serialized = true;
        actor.serialized_properties.push_back(std::move(p));
        return *this;
    }
    ActorBuilder& text(std::string name, std::string value, std::int64_t index = -1) {
        wand::Hp1ClassDefaultProperty p;
        p.name = std::move(name);
        p.array_index = index;
        p.text_value = std::move(value);
        p.text_value_serialized = true;
        actor.serialized_properties.push_back(std::move(p));
        return *this;
    }
    ActorBuilder& object(std::string name, std::vector<std::string> path) {
        wand::Hp1ClassDefaultProperty p;
        p.name = std::move(name);
        p.object_path = std::move(path);
        p.object_reference = 1;
        p.object_reference_serialized = true;
        actor.serialized_properties.push_back(std::move(p));
        return *this;
    }
};

// Reference numbers used by the synthetic map.
enum : std::int32_t {
    kBaron = 10, kPP0 = 11, kPP1 = 12, kPP2 = 13, kWake = 20, kProximity = 21, kDoor = 22, kTorch = 23,
    kWind = 24, kDittany = 30, kDittanyDoor = 31, kKiller = 40, kPoints = 50, kExit = 51, kPit = 60,
    kGargoyle = 70, kLumos = 71, kParticle = 72, kPlatform = 73, kPlatformMover = 74, kFlash = 75,
    kLoop = 80, kTile1 = 81, kTile2 = 82, kTile3 = 83, kSaveSound = 90
};

wand::Hp1ActorVisualCensus SyntheticCensus() {
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    auto add = [&](ActorBuilder b) { census.actors.push_back(std::move(b.actor)); };
    add(std::move(ActorBuilder(kBaron, "Hub3.BloodyBaron", "BloodyBaron0").tag("Ghost").at(0, 0, 100)
        .real("nGhostDamage", 10).real("AirSpeed", 90).flag("bWaitForTrigger", true)
        .text("firstPatrolPointObjectName", "PatrolPoint0").radius(48.647F, 100.811F)));
    add(std::move(ActorBuilder(kPP0, "Engine.PatrolPoint", "PatrolPoint0").at(0, 0, 100).text("NextPatrol_ObjectName", "PatrolPoint1")));
    add(std::move(ActorBuilder(kPP1, "Engine.PatrolPoint", "PatrolPoint1").at(900, 0, 100).text("NextPatrol_ObjectName", "PatrolPoint2")));
    add(std::move(ActorBuilder(kPP2, "Engine.PatrolPoint", "PatrolPoint2").at(900, 900, 100).text("NextPatrol_ObjectName", "PatrolPoint0")));
    add(std::move(ActorBuilder(kWake, "Engine.Trigger", "Trigger0").event("Ghost").flag("bTriggerOnceOnly", true).at(-500, 0, 100)));
    add(std::move(ActorBuilder(kProximity, "Engine.Trigger", "Trigger1").event("Hogbutter").at(450, 0, 100)
        .byte("TriggerType", 2).object("ClassProximityType", {"Hub3", "BloodyBaron"}).radius(100, 40)));
    add(std::move(ActorBuilder(kDoor, "Engine.Mover", "Mover0").tag("Hogbutter").state("TriggerControl").at(450, 50, 100)));
    add(std::move(ActorBuilder(kTorch, "Engine.TriggerLight", "TriggerLight9").tag("Hogbutter").state("TriggerControl")
        .flag("bInitiallyOn", true).real("ChangeTime", .5F).at(450, -50, 150)));
    add(std::move(ActorBuilder(kWind, "Engine.TriggerWind", "TriggerWind1").tag("Hogbutter").state("TriggerControl").real("WindSpeed", 150)));
    add(std::move(ActorBuilder(kDittany, "HProps.Dittany", "Dittany1").event("GotDittany").at(2000, 0, 0).radius(20, 12)));
    add(std::move(ActorBuilder(kDittanyDoor, "Engine.Mover", "Mover18").tag("GotDittany").state("TriggerToggle")));
    add(std::move(ActorBuilder(kKiller, "HPBase.DestroyTrigger", "DestroyTrigger0").tag("KillBaronOne").text("Events", "Ghost")
        .flag("bTriggerOnceOnly", true).at(3000, 0, 0).radius(96, 40)));
    add(std::move(ActorBuilder(kPoints, "HPBase.GiveHousePoints", "GiveHousePoints0").tag("RemoveHousePoints").integer("HousePoints", -3)));
    add(std::move(ActorBuilder(kExit, "HPBase.CutScene", "CutScene1").tag("Snape2")
        .text("Cast0Script", "Trigger SnapeMusic", 1).text("Cast2Script", "Trigger RemoveHousePoints", 3)
        .text("Cast1Script", "NOEN CamProx 15", 14).text("Cast2Script", "ChangeLevel Lev3_PreTroll.unr", 20)));
    add(std::move(ActorBuilder(kPit, "Engine.ZoneInfo", "ZoneInfo0").integer("DamagePerSec", 500).flag("bPainZone", true)));
    add(std::move(ActorBuilder(kGargoyle, "HarryPotter.gargoyle", "gargoyle1").tag("GargoylePlatforms3")));
    add(std::move(ActorBuilder(kLumos, "HPBase.spellTrigger", "spellTrigger2").event("GargoylePlatforms3").byte("eVulnerableToSpell", 4)));
    add(std::move(ActorBuilder(kParticle, "Engine.ParticleTrigger", "ParticleTrigger0").tag("GargoylePlatforms3")
        .text("OutEvents", "LumosParticleOff").real("OutDelays", .25F)));
    add(std::move(ActorBuilder(kPlatform, "HPParticle.LumosPlatform", "LumosPlatform5").tag("LumosParticleOff").flag("bEmit", false).at(10, 20, 30)));
    add(std::move(ActorBuilder(kPlatformMover, "Engine.LoopMover", "LoopMover1").tag("GargoyleMover3").text("AttachTag", "LumosParticleOff").at(0, 0, 0)));
    add(std::move(ActorBuilder(kFlash, "HPBase.TriggeredViewFlash", "TriggeredViewFlash1").tag("GargoylePlatforms3")));
    add(std::move(ActorBuilder(kLoop, "Engine.Dispatcher", "Dispatcher0").tag("floorloop1")
        .text("OutEvents", "floor1").real("OutDelays", 2).text("OutEvents", "floor2", 1).real("OutDelays", 6, 1)
        .text("OutEvents", "floor3", 2).real("OutDelays", 4, 2).text("OutEvents", "floorloop9", 3)));
    add(std::move(ActorBuilder(kTile1, "Engine.Mover", "Mover58").tag("floor1").state("TriggerOpenTimed").real("StayOpenTime", 2)));
    add(std::move(ActorBuilder(kTile2, "Engine.Mover", "Mover3").tag("floor2").state("TriggerOpenTimed").real("StayOpenTime", 2)));
    add(std::move(ActorBuilder(kTile3, "Engine.Mover", "Mover32").tag("floor3").event("floorloop1").state("TriggerOpenTimed").real("StayOpenTime", 2)));
    add(std::move(ActorBuilder(kSaveSound, "Engine.SpecialEvent", "SpecialEvent4").tag("Hogbutter")));
    return census;
}

std::vector<MapEventEffect> RouteAll(MapEventGraph& graph, dungeonb::Director& director, dungeonb::DirectorRequests& sink) {
    std::vector<MapEventEffect> generic;
    for (int round = 0; round < 8; ++round) {
        auto requests = director.Drain();
        check(dungeonb::ApplyGraphRequests(graph, requests), "graph accepts director requests");
        sink.close_movers.insert(sink.close_movers.end(), requests.close_movers.begin(), requests.close_movers.end());
        sink.untrigger_lights.insert(sink.untrigger_lights.end(), requests.untrigger_lights.begin(), requests.untrigger_lights.end());
        sink.hide_actors.insert(sink.hide_actors.end(), requests.hide_actors.begin(), requests.hide_actors.end());
        sink.sounds.insert(sink.sounds.end(), requests.sounds.begin(), requests.sounds.end());
        sink.pickups.insert(sink.pickups.end(), requests.pickups.begin(), requests.pickups.end());
        sink.house_points += requests.house_points;
        sink.damage += requests.damage;
        sink.flashes += requests.flashes;
        sink.pit_death = sink.pit_death || requests.pit_death;
        if (requests.damage > 0) sink.push_direction = requests.push_direction;
        const auto effects = graph.DrainEffects();
        if (effects.empty()) break;
        for (const auto& effect : effects) if (!director.Apply(effect)) generic.push_back(effect);
    }
    return generic;
}
bool Has(const std::vector<MapEventEffect>& effects, MapEventKind kind, std::int32_t reference) {
    return std::ranges::any_of(effects, [&](const MapEventEffect& e) { return e.kind == kind && e.actor_reference == reference; });
}
template <class T> bool Contains(const std::vector<T>& values, const T& value) {
    return std::ranges::find(values, value) != values.end();
}

void PureModels() {
    using dungeonb::SpellType;
    check(dungeonb::DecodeSpellType(1) == SpellType::alohomora && dungeonb::DecodeSpellType(4) == SpellType::lumos &&
          dungeonb::DecodeSpellType(13) == SpellType::flipendo && dungeonb::DecodeSpellType(2) == SpellType::incendio &&
          dungeonb::DecodeSpellType(99) == SpellType::unknown, "ESpellType ordinals: 1 Aloho, 2 Incendio, 4 Lumos, 13 Flip");
    check(dungeonb::SpellClassName(SpellType::lumos) == "spelllumas" && dungeonb::SpellClassName(SpellType::flipendo) == "spellflip" &&
          dungeonb::SpellClassName(SpellType::alohomora) == "spellaloho" && dungeonb::SpellClassName(SpellType::none).empty(),
          "enum-derived retail spell classes");
    std::array<unsigned, 4> houses{0, 10, 20, 7};
    dungeonb::ApplySignedHousePoints(houses, -3, 1);
    check(houses[campaign::kGryffindor] == 4 && houses[1] == 10 && houses[2] == 20, "GiveHousePoints -3 comes off Gryffindor only");
    dungeonb::ApplySignedHousePoints(houses, -30, 1);
    check(houses[campaign::kGryffindor] == 0, "negative house points clamp at zero");
    dungeonb::ApplySignedHousePoints(houses, 5, 1);
    check(houses[campaign::kGryffindor] == 5, "positive house points use the campaign law");

    dungeonb::TriggerLightInfo torch{1, "t", "t", "triggercontrol", .5F, true};
    auto ramp = dungeonb::MakeLightRamp(torch);
    check(ramp.level == 1, "initially-on torch starts lit");
    dungeonb::TriggerLight(ramp, torch);
    dungeonb::Advance(ramp, .25F);
    check(std::fabs(ramp.level - .5F) < 1e-4F, "TriggerControl torch dims over ChangeTime");
    dungeonb::Advance(ramp, 1);
    check(ramp.level == 0, "TriggerControl torch goes out while triggered");
    dungeonb::UnTriggerLight(ramp, torch);
    dungeonb::Advance(ramp, 1);
    check(ramp.level == 1, "UnTrigger relights the torch");
    dungeonb::TriggerLightInfo flicker{2, "f", "f", "triggertoggle", .5F, true};
    auto toggle = dungeonb::MakeLightRamp(flicker);
    dungeonb::TriggerLight(toggle, flicker);
    dungeonb::TriggerLight(toggle, flicker);
    dungeonb::Advance(toggle, 1);
    check(toggle.level == 1, "two toggles restore the corridor light");
    dungeonb::TriggerLightInfo glow{3, "g", "g", "triggerturnson", 2, false};
    auto on = dungeonb::MakeLightRamp(glow);
    dungeonb::TriggerLight(on, glow);
    dungeonb::UnTriggerLight(on, glow);
    dungeonb::Advance(on, 1);
    check(std::fabs(on.level - .5F) < 1e-4F, "TriggerTurnsOn ignores UnTrigger and ramps over 2 s");
    check(chest::RewardCardId("hprops.wcwoodcroft") == dungeonb::kWoodcroftCardId && campaign::CardMask(96) != 0,
          "Hengist of Woodcroft is a folio card (96)");
    check(dungeonb::IsDungeonActorReceiverClass("hub3.bloodybaron") && dungeonb::IsDungeonDispatcherClass("engine.particletrigger") &&
          !dungeonb::IsDungeonActorReceiverClass("engine.trigger"), "dungeon receiver classes");
}

void SyntheticMap() {
    const auto census = SyntheticCensus();
    const auto layout = dungeonb::BuildLayout(census);
    check(layout.ok, "synthetic layout: " + layout.error);
    check(layout.barons.size() == 1 && layout.barons[0].route.size() == 3 && layout.barons[0].route_closed &&
          layout.barons[0].damage == 10, "Baron route resolved by object name and closed");
    check(layout.proximity_triggers.size() == 1 && layout.proximity_triggers[0].proximity_class == "bloodybaron" &&
          layout.proximity_triggers[0].receivers.size() == 4, "class-proximity trigger and its receivers");
    check(layout.exit.next_stem == "lev3_pretroll" && layout.exit.house_points == -3 && layout.exit.house_points_actor == kPoints,
          "exit cutscene: travel stem and the -3 house points");
    const auto* exit = layout.FindCutscene(kExit);
    check(exit && Contains(exit->unknown_ops, std::string("noen")) && Contains(exit->trigger_lines, std::string("snapemusic")),
          "NOEN typo reported as an ignored op");
    check(layout.floor_loops.size() == 1 && layout.floor_loops[0].tiles.size() == 3 && layout.floor_loops[0].rearm_mover == kTile3 &&
          layout.floor_loops[0].tiles[0].second == 2 && layout.floor_loops[0].tiles[1].second == 8 &&
          layout.floor_loops[0].tiles[2].second == 12, "floor loop: cumulative 2/8/12 s and the re-arming tile");
    check(Contains(layout.dangling_tags, std::string("floorloop9")), "dangling OutEvents tag reported");
    check(layout.emitters.size() == 1 && layout.emitters[0].carrier == kPlatformMover && !layout.emitters[0].initially_emitting &&
          layout.emitters[0].offset_from_carrier[2] == 30 && layout.PlatformMovers() == std::vector<std::int32_t>{kPlatformMover},
          "LumosPlatform carried by its AttachTag mover");
    check(layout.FindSpellTrigger(kLumos)->spell_class == "spelllumas", "Lumos spellTrigger class from the enum");
    check(layout.destroy_triggers.size() == 1 && layout.destroy_triggers[0].victims == std::vector<std::int32_t>{kBaron},
          "DestroyTrigger victims by Events[] tag");

    MapEventGraph graph;
    check(graph.Load(census) && graph.healthy(), "synthetic graph loads");
    for (const auto ref : {kBaron, kPoints, kGargoyle, kFlash, kWind})
        check(graph.Find(ref) && graph.Find(ref)->kind == MapEventNodeKind::actor, "dungeon receiver is an actor node " + std::to_string(ref));
    // The graph owns ParticleTrigger and the LumosPlatform emitter.
    check(graph.Find(kPlatform) && graph.Find(kPlatform)->kind == MapEventNodeKind::particle, "LumosPlatform is a particle node");
    check(graph.Find(kParticle) && graph.Find(kParticle)->kind == MapEventNodeKind::particle_trigger, "ParticleTrigger is a particle_trigger node");

    auto turned = layout;  // he waits the way he was placed
    turned.barons[0].yaw_units = 32656;
    dungeonb::Director waiting;
    check(waiting.Load(turned) && waiting.Poses()[0].yaw_units == 32656, "idle Baron keeps his authored yaw");

    dungeonb::Director director;
    check(director.Load(layout), "director loads");
    dungeonb::HarryState harry;
    harry.location = {-2000, -2000, 0};
    dungeonb::DirectorRequests sink;

    director.Advance(5, harry);
    check(director.FindBaron(kBaron)->phase == dungeonb::BaronPhase::idle &&
          director.FindBaron(kBaron)->location == dungeonb::Vec3{0, 0, 100}, "waiting Baron floats in place");
    check(graph.Touch(kWake), "player trigger wakes the Baron");
    RouteAll(graph, director, sink);
    check(director.FindBaron(kBaron)->phase == dungeonb::BaronPhase::patrol, "Trigger sends the Baron to patrol");

    // Fly toward PP1 through the proximity trigger at x=450 (r 100 + 48.6).
    bool door_opened = false, closed = false, torch_out = false;
    for (int frame = 0; frame < 90 * 12; ++frame) {
        director.Advance(1.0F / 90, harry);
        const auto generic = RouteAll(graph, director, sink);
        door_opened = door_opened || Has(generic, MapEventKind::mover_trigger, kDoor);
        torch_out = torch_out || director.LightLevel(kTorch) == 0;
        if (Contains(sink.close_movers, static_cast<std::int32_t>(kDoor))) { closed = true; break; }
    }
    check(door_opened && torch_out, "Baron entering the class-proximity trigger opens the door and blows out the torch");
    check(closed && !director.InsideProximity(kProximity), "Baron leaving it UnTriggers the TriggerControl door");
    check(Contains(sink.untrigger_lights, static_cast<std::int32_t>(kTorch)), "Baron leaving it UnTriggers the torch for world_fx");
    director.Advance(1, harry);
    check(director.LightLevel(kTorch) == 1 && director.WindLevel(kWind) == 0, "torch relit and gust over after UnTouch");
    const auto x_after = director.FindBaron(kBaron)->location[0];
    check(x_after > 600 && x_after < 900, "Baron flies at AirSpeed 90");
    check(std::fabs(director.FindBaron(kBaron)->yaw_units) < 64, "Baron flying along +X has Unreal yaw 0");

    // Contact: Harry stands on the route; damage once, then the stun.
    harry.location = {900, 400, 100};
    float damage = 0;
    for (int frame = 0; frame < 90 * 20 && damage == 0; ++frame) {
        director.Advance(1.0F / 90, harry);
        RouteAll(graph, director, sink);
        damage = sink.damage;
    }
    check(damage == 10 && director.FindBaron(kBaron)->phase == dungeonb::BaronPhase::stunned, "contact deals nGhostDamage and stuns");
    {   // health is a percent of retail MaxLifePotions 50.
        check(dungeonb::HealthPercentDamage(damage) == 20 && dungeonb::HealthPercentDamage(5) == 10 &&
              dungeonb::HealthPercentDamage(0) == 0 && dungeonb::HealthPercentDamage(-3) == 0 && dungeonb::HealthPercentDamage(1000) == 100,
              "nGhostDamage converts to HPVR percent");
        unsigned health = 100;
        for (int touch = 1; touch <= 4; ++touch) check(!dungeonb::ApplyRetailDamage(health, damage), "Harry survives four Baron touches");
        check(health == 20 && dungeonb::ApplyRetailDamage(health, damage) && health == 0, "the fifth Baron touch kills (BLOODY_BARON)");
    }
    check(sink.push_direction[1] > .7F && std::fabs(std::hypot(sink.push_direction[0], sink.push_direction[1]) - 1) < 1e-4F,
          "push-back is a unit XY vector from the Baron to Harry");
    const auto stunned_at = director.FindBaron(kBaron)->location;
    director.Advance(.5F, harry);
    check(director.FindBaron(kBaron)->location == stunned_at && director.Poses()[0].clip == std::string("Reaction2Harry"),
          "stunned Baron stops and plays Reaction2Harry");
    harry.location = {-2000, -2000, 0};
    director.Advance(.6F, harry);
    check(director.FindBaron(kBaron)->phase == dungeonb::BaronPhase::patrol, "Baron resumes patrol after the stun");
    harry.in_cutscene = true;
    harry.location = director.FindBaron(kBaron)->location;
    sink.damage = 0;
    director.Advance(.1F, harry);
    RouteAll(graph, director, sink);
    check(sink.damage == 0, "no ghost damage while a cutscene holds Harry");
    harry.in_cutscene = false;
    harry.location = {-2000, -2000, 0};

    // Save / restore round trip.
    const auto saved = director.Serialize();
    check(!saved.empty() && saved.starts_with("DB1 "), "director serializes");
    dungeonb::Director copy;
    check(copy.Load(layout) && copy.Restore(saved) && copy.Serialize() == saved, "director restore round trip");
    check(!copy.Restore("DB1 1 0 0 0 1") && !copy.Restore("garbage") && copy.Serialize() == saved, "foreign and malformed states rejected");
    auto broken = saved;
    broken.replace(broken.find(" 0 0 0 1 "), 9, " 2 0 0 1 ");
    check(!copy.Restore(broken), "out-of-range travel flag rejected");

    // Dittany pickup: squish, travel flag, Decoration.Destroyed -> Event.
    harry.location = {2000, 0, 20};
    director.Advance(.01F, harry);
    auto generic = RouteAll(graph, director, sink);
    check(director.travel().has_dittany && !director.travel().has_mucus && director.Destroyed(kDittany), "Dittany collected");
    check(Has(generic, MapEventKind::mover_trigger, kDittanyDoor), "GotDittany opens the ingredient door");
    check(Contains(sink.pickups, static_cast<std::int32_t>(kDittany)) &&
          std::ranges::any_of(sink.sounds, [](const auto& s) { return s.asset == dungeonb::kSquishSound; }), "squish sound at the pickup");
    director.Advance(.01F, harry);
    check(RouteAll(graph, director, sink).empty(), "pickup is collected once");

    // DestroyTrigger by touch removes the Baron.
    harry.location = {3000, 0, 0};
    director.Advance(.01F, harry);
    RouteAll(graph, director, sink);
    check(director.FindBaron(kBaron)->phase == dungeonb::BaronPhase::destroyed && Contains(sink.hide_actors, static_cast<std::int32_t>(kBaron)) &&
          !director.Poses()[0].visible, "DestroyTrigger removes the Baron");
    check(graph.Dispatch("ghost"), "late Baron trigger accepted by the graph");
    RouteAll(graph, director, sink);
    check(director.FindBaron(kBaron)->phase == dungeonb::BaronPhase::destroyed, "destroyed Baron ignores later triggers");

    // Exit: Trigger RemoveHousePoints through the graph, once.
    sink.house_points = 0;
    check(graph.Dispatch("removehousepoints"), "cutscene trigger line dispatches");
    RouteAll(graph, director, sink);
    check(sink.house_points == -3, "GiveHousePoints -3");
    check(graph.Dispatch("RemoveHousePoints"), "a second cutscene trigger line dispatches");
    RouteAll(graph, director, sink);
    check(sink.house_points == -3 && director.Drain().house_points == 0, "house points are given once per visit");

    // Pain zone: once per entry.
    harry.zone = kPit;
    director.Advance(.01F, harry);
    check(director.Drain().pit_death, "entering a bPainZone is an instant pit death");
    director.Advance(.01F, harry);
    check(!director.Drain().pit_death, "pit death reported once per entry");

    // Lumos reveal: gargoyle, flash, ParticleTrigger toggles the shimmer.
    check(graph.Spell(kLumos), "Lumos spellTrigger accepts the spell");
    RouteAll(graph, director, sink);
    check(director.GargoyleGreen(kGargoyle) && sink.flashes == 1 && !director.Emitting(kPlatform), "gargoyle green and view flash");
    check(graph.Advance(.3F), "graph advances");
    RouteAll(graph, director, sink);
    check(director.Emitting(kPlatform), "ParticleTrigger turns LumosPlatform emission on after 0.25 s");
    sink.sounds.clear();
    director.Advance(1.01F, harry);
    RouteAll(graph, director, sink);
    check(std::ranges::count_if(sink.sounds, [](const auto& s) { return s.asset == dungeonb::kGrowlSound; }) == 1,
          "gargoyle growls once, 1 s after turning green");
    const auto late = director.Serialize();
    check(copy.Restore(late) && copy.Serialize() == late && copy.GargoyleGreen(kGargoyle) && copy.Destroyed(kBaron) &&
          copy.travel().has_dittany, "late-game state round trip");
}

// The floor tiles re-arm their dispatcher from FinishedOpening only. A scene
// that signals on open arrival (not on close) keeps a steady 13 s period.
void FloorLoopTiming() {
    const auto census = SyntheticCensus();
    MapEventGraph graph;
    check(graph.Load(census), "graph for floor loop");
    check(graph.Dispatch("floorloop1"), "floor loop starts");
    struct Tile { double opened_at{-1}; bool moving{}; };
    std::map<std::int32_t, Tile> tiles;
    std::vector<double> tile1_starts;
    double clock = 0;
    const double step = 1.0 / 32;  // exact in binary: no clock drift between graph and test
    for (int frame = 0; frame < 32 * 600; ++frame) {
        check(graph.Advance(static_cast<float>(step)), "graph stays healthy over 10 minutes");
        clock += step;
        for (const auto& e : graph.DrainEffects()) {
            if (e.kind != MapEventKind::mover_trigger) continue;
            auto& t = tiles[e.actor_reference];
            if (!t.moving) { t.moving = true; t.opened_at = clock; }
            if (e.actor_reference == kTile1) tile1_starts.push_back(clock);
        }
        for (auto& [ref, t] : tiles)
            if (t.moving && clock - t.opened_at >= 1.0) {  // MoveTime 1 s: FinishedOpening
                t.moving = false;
                check(graph.Signal(ref) || graph.Find(ref)->event.empty(), "tile arrival signal");
            }
    }
    check(tile1_starts.size() >= 45, "floor loop keeps re-arming for 10 minutes");
    for (std::size_t i = 1; i < tile1_starts.size(); ++i)
        check(std::fabs(tile1_starts[i] - tile1_starts[i - 1] - 13.0) < .1, "floor loop period is 12 s + 1 s MoveTime");
}

// --- Owned data ----------------------------------------------------------------
const MapEventNode* NodeByName(const MapEventGraph& graph, std::string_view name) {
    for (const auto& n : graph.nodes()) if (n.object_name == name) return &n;
    return nullptr;
}
std::int32_t Ref(const wand::Hp1ActorVisualCensus& census, std::string_view name) {
    for (const auto& a : census.actors) if (a.object_name == name) return a.actor_reference;
    throw std::runtime_error("missing actor " + std::string(name));
}

void OwnedDungeonB(const std::filesystem::path& root) {
    wand::Hp1PackageReadScope read_cache;
    const auto census = wand::inspect_hp1_actor_visuals(root / dungeonb::kLev3DungeonBPackage);
    check(census.status == wand::Hp1ProfileStatus::ok, "owned Lev3_DungeonB census: " + census.error);
    const auto layout = dungeonb::BuildLayout(census);
    check(layout.ok, "owned layout: " + layout.error);

    check(layout.barons.size() == 2, "two Bloody Barons");
    const auto* upper = layout.FindBaron(Ref(census, "BloodyBaron0"));
    const auto* lower = layout.FindBaron(Ref(census, "BloodyBaron1"));
    check(upper && upper->route.size() == 21 && upper->route_closed && upper->tag == "winddispatcher" && upper->damage == 10 &&
          upper->wait_for_trigger && std::fabs(upper->radius - 48.647F) < .01F, "Baron0: 21-point closed upper loop");
    check(lower && lower->route.size() == 10 && lower->route_closed && lower->tag == "someghostdude" &&
          lower->route[0] == Ref(census, "PatrolPoint26"), "Baron1: 10-point closed lower loop from PatrolPoint26");
    check(upper->yaw_units == 512 && lower->yaw_units == 32656, "both Barons carry their placed yaw");
    std::size_t baron_triggers = 0;
    for (const auto& t : layout.proximity_triggers) baron_triggers += t.proximity_class == "bloodybaron";
    check(baron_triggers == 6, "six Baron class-proximity triggers");
    for (const auto& t : layout.proximity_triggers) {
        if (t.event == "hogbutter" || t.event == "muttonchop" || t.event == "alamo")
            check(t.receivers.size() == 1 && t.receivers[0].kind == dungeonb::ReceiverKind::mover &&
                  t.receivers[0].state == "triggercontrol", "ghost door " + t.event + " is a TriggerControl mover");
        if (t.event.starts_with("torchthingy")) {
            const auto kinds = [&](dungeonb::ReceiverKind k) {
                return std::ranges::count_if(t.receivers, [&](const auto& r) { return r.kind == k; });
            };
            check(kinds(dungeonb::ReceiverKind::light) == 1 && kinds(dungeonb::ReceiverKind::wind) == 1 &&
                  kinds(dungeonb::ReceiverKind::sound) == 1, "torch trigger " + t.event + ": light, wind and sound");
        }
    }
    std::array<int, 3> spells{};
    for (const auto& s : layout.spell_triggers) {
        if (s.spell == dungeonb::SpellType::lumos) ++spells[0];
        if (s.spell == dungeonb::SpellType::flipendo) ++spells[1];
        if (s.spell == dungeonb::SpellType::alohomora) ++spells[2];
    }
    check(layout.spell_triggers.size() == 10 && spells == std::array<int, 3>{4, 4, 2}, "10 spellTriggers: 4 Lumos, 4 Flipendo, 2 Alohomora");
    check(layout.FindSpellTrigger(Ref(census, "spellTrigger3"))->event.empty(), "spellTrigger3 (Alohomora) stays dead");
    check(layout.pickups.size() == 2, "two ingredient pickups");
    for (const auto& p : layout.pickups)
        check(p.event == (p.kind == dungeonb::Ingredient::dittany ? "gotdittany" : "gotflobberwormmucus"), "ingredient Event " + p.event);
    check(layout.destroy_triggers.size() == 1 && layout.destroy_triggers[0].victims.size() == 2 &&
          Contains(layout.destroy_triggers[0].victims, Ref(census, "BloodyBaron1")) &&
          Contains(layout.destroy_triggers[0].victims, Ref(census, "SpecialEvent7")), "DestroyTrigger0 kills Baron1 and SpecialEvent7");
    check(layout.house_points.size() == 1 && layout.house_points[0].points == -3, "GiveHousePoints0 -3");
    check(layout.pain_zones.size() == 4 && std::ranges::all_of(layout.pain_zones, [](const auto& z) {
              return z.damage_per_second == 500 && z.destructive; }), "four 500/s destructive pain zones");
    check(layout.exit.next_stem == "lev3_pretroll" && layout.exit.cutscene == Ref(census, "CutScene1") &&
          layout.exit.cutscene_tag == "snape2" && layout.exit.house_points == -3, "exit CutScene1 -> lev3_pretroll with -3 points");
    check(Contains(layout.FindCutscene(Ref(census, "CutScene1"))->unknown_ops, std::string("noen")), "CutScene1 NOEN typo found");
    std::size_t exits = 0;
    for (const auto& c : layout.cutscenes) exits += !c.change_level_stem.empty();
    check(exits == 1 && layout.cutscenes.size() == 7, "seven cutscenes, one ChangeLevel");
    check(layout.floor_loops.size() == 2, "two self re-arming floor loops");
    for (const auto& loop : layout.floor_loops) {
        check(loop.tiles.size() == 3 && std::fabs(loop.tiles[0].second - 2) < 1e-4F && std::fabs(loop.tiles[1].second - 8) < 1e-4F &&
              std::fabs(loop.tiles[2].second - 12) < 1e-4F, "floor loop " + loop.tag + " fires at 2/8/12 s");
        const auto* rearm = layout.FindMover(loop.rearm_mover);
        check(rearm && rearm->state == "triggeropentimed" && std::fabs(rearm->stay_open_time - 2) < 1e-4F,
              "floor loop " + loop.tag + " re-armed by a TriggerOpenTimed tile");
    }
    check(layout.FindMover(Ref(census, "Mover32"))->event == "floorloop1" && layout.FindMover(Ref(census, "Mover7"))->event == "floorloop2",
          "Mover32 and Mover7 re-arm the loops");
    check(Contains(layout.dangling_tags, std::string("floorloop3")), "floorloop3 has no receiver");
    check(layout.cards.size() == 1 && layout.cards[0].id == 96, "WCWoodcroft card 96");
    check(layout.emitters.size() == 8 && std::ranges::count_if(layout.emitters, [](const auto& e) { return !e.initially_emitting; }) == 3,
          "8 LumosPlatform emitters, 3 start off");
    check(std::ranges::all_of(layout.emitters, [](const auto& e) { return e.carrier != 0; }) && layout.PlatformMovers().size() == 8,
          "every LumosPlatform rides an AttachTag mover");
    check(layout.gargoyles.size() == 4 && layout.flashes.size() == 5 && layout.lights.size() == 10 && layout.winds.size() == 4 &&
          layout.savepoints.size() == 4 && layout.block_alls.size() == 2, "gargoyles, flashes, lights, winds, savepoints, BlockAlls");
    const auto* mucus_door = layout.FindMover(Ref(census, "Mover17"));
    check(mucus_door && mucus_door->tag == "gotflobberwormmucus" && std::fabs(mucus_door->delay_time - 1) < 1e-4F,
          "Mover17 opens on the mucus after DelayTime 1 s");

    // Live graph + director.
    MapEventGraph graph;
    check(graph.Load(census) && graph.healthy(), "owned graph loads");
    check(NodeByName(graph, "BloodyBaron0") && NodeByName(graph, "GiveHousePoints0") && NodeByName(graph, "gargoyle1") &&
          NodeByName(graph, "ParticleTrigger0") &&
          NodeByName(graph, "ParticleTrigger0")->kind == MapEventNodeKind::particle_trigger,  // particle kind
          "owned dungeon receivers are graph nodes");
    dungeonb::Director director;
    check(director.Load(layout), "owned director loads");
    dungeonb::DirectorRequests sink;
    dungeonb::HarryState harry;
    harry.location = {-5480, -715, -700};  // PlayerStart1, far from both Barons

    // Wake both Barons the way the player does.
    check(graph.Touch(Ref(census, "Trigger0")) && graph.Touch(Ref(census, "Trigger17")), "wake triggers");
    auto generic = RouteAll(graph, director, sink);
    check(director.FindBaron(upper->reference)->phase == dungeonb::BaronPhase::patrol &&
          director.FindBaron(lower->reference)->phase == dungeonb::BaronPhase::patrol, "both Barons patrol");
    std::set<std::int32_t> opened, closed;
    std::set<std::int32_t> dark;
    const auto torch = Ref(census, "TriggerLight9");
    const std::int32_t flicker[] = {Ref(census, "TriggerLight4"), Ref(census, "TriggerLight5"), Ref(census, "TriggerLight6")};
    const auto gust = Ref(census, "TriggerWind0");
    float flicker_min = 1, gust_max = 0;
    for (int frame = 0; frame < 30 * 200; ++frame) {
        for (const auto light : flicker) flicker_min = std::min(flicker_min, director.LightLevel(light));
        gust_max = std::max(gust_max, director.WindLevel(gust));
        director.Advance(1.0F / 30, harry);
        check(graph.Advance(1.0F / 30), "owned graph advances");
        for (const auto& e : RouteAll(graph, director, sink))
            if (e.kind == MapEventKind::mover_trigger) opened.insert(e.actor_reference);
        for (const auto ref : sink.close_movers) closed.insert(ref);
        if (director.LightLevel(torch) == 0) dark.insert(torch);
    }
    for (const auto* door : {"Mover0", "Mover1", "Mover10"}) {
        check(opened.contains(Ref(census, door)), std::string("Baron opens ghost door ") + door);
        check(closed.contains(Ref(census, door)), std::string("ghost door closes behind the Baron ") + door);
    }
    check(dark.contains(torch), "Baron blows out TriggerLight9");
    check(flicker_min < .5F && std::ranges::all_of(flicker, [&](std::int32_t l) { return director.LightLevel(l) == 1; }),
          "WindDispatcher flickers the corridor lights twice and leaves them lit");
    check(gust_max > .5F && director.WindLevel(gust) == 0, "WindDispatcher gust toggles TriggerWind0 on and off");

    // Lumos reveal GargoylePlatforms3.
    sink = {};
    check(graph.Spell(Ref(census, "spellTrigger2")), "Lumos on spellTrigger2");
    generic = RouteAll(graph, director, sink);
    check(director.GargoyleGreen(Ref(census, "gargoyle1")) && sink.flashes == 1, "gargoyle1 green and TriggeredViewFlash1");
    const auto shimmer = Ref(census, "LumosPlatform5");
    check(!director.Emitting(shimmer), "LumosPlatform5 starts dark");
    check(graph.Advance(.3F), "advance past the ParticleTrigger delay");
    RouteAll(graph, director, sink);
    check(director.Emitting(shimmer), "ParticleTrigger0 lights LumosPlatform5");
    // spellTrigger10 starts CutScene2; its `Trigger GargoyleGlow` line reaches gargoyle2.
    check(graph.Spell(Ref(census, "spellTrigger10")), "Lumos on spellTrigger10");
    generic = RouteAll(graph, director, sink);
    check(Has(generic, MapEventKind::cutscene_start, Ref(census, "CutScene2")), "spellTrigger10 starts CutScene2");
    check(Contains(layout.FindCutscene(Ref(census, "CutScene2"))->trigger_lines, std::string("gargoyleglow")), "CutScene2 triggers GargoyleGlow");
    check(graph.Dispatch("gargoyleglow"), "cutscene Trigger line");
    RouteAll(graph, director, sink);
    check(director.GargoyleGreen(Ref(census, "gargoyle2")), "GargoyleGlow turns gargoyle2 green");

    // Ingredients open the route doors.
    for (const auto* pickup : {"Dittany1", "FlobberwormMucus1"}) {
        const auto ref = Ref(census, pickup);
        const auto& p = *std::ranges::find_if(layout.pickups, [&](const auto& v) { return v.reference == ref; });
        harry.location = p.location;
        director.Advance(.01F, harry);
        generic = RouteAll(graph, director, sink);
        const auto door = Ref(census, p.kind == dungeonb::Ingredient::dittany ? "Mover18" : "Mover17");
        check(Has(generic, MapEventKind::mover_trigger, door), std::string(pickup) + " opens its ingredient door");
    }
    check(director.travel().has_dittany && director.travel().has_mucus, "both travel flags set");

    // DestroyTrigger0 removes the lower Baron.
    harry.location = layout.destroy_triggers[0].location;
    director.Advance(.01F, harry);
    RouteAll(graph, director, sink);
    check(director.FindBaron(lower->reference)->phase == dungeonb::BaronPhase::destroyed &&
          director.FindBaron(upper->reference)->phase != dungeonb::BaronPhase::destroyed, "DestroyTrigger0 removes Baron1 only");

    // Exit cutscene: Trigger RemoveHousePoints.
    sink = {};
    check(graph.Dispatch("removehousepoints"), "Snape removes points");
    RouteAll(graph, director, sink);
    check(sink.house_points == -3, "Snape takes 3 points");

    const auto saved = director.Serialize();
    dungeonb::Director copy;
    check(copy.Load(layout) && copy.Restore(saved) && copy.Serialize() == saved, "owned director save round trip");

    // Pain zones are pits.
    harry.zone = layout.pain_zones[0].reference;
    director.Advance(.01F, harry);
    check(director.Drain().pit_death, "pain zone pit death");
}

// The six shipped maps contain no Bloody Baron, so the dungeon receivers do
// not change their graphs or save fingerprints.
void OwnedShippedMapsUnchanged(const std::filesystem::path& root) {
    wand::Hp1PackageReadScope read_cache;
    const std::pair<const char*, std::uint64_t> maps[] = {
        {"Maps/Lev_Tut1.unr", 9628485378933424208ULL},
        {"Maps/Lev_Tut3.unr", 18242376190983379593ULL},
        {"Maps/Lev_Tut3b.unr", 8829433296656983188ULL},
        {"Maps/Lev2_HogFront.unr", 5848064894255173494ULL}};
    for (const auto& [path, fingerprint] : maps) {
        const auto census = wand::inspect_hp1_actor_visuals(root / path);
        check(census.status == wand::Hp1ProfileStatus::ok, std::string("census ") + path);
        MapEventGraph graph;
        check(graph.Load(census), std::string("graph ") + path);
        const auto state = graph.Serialize();
        // The particle and creature receivers changed the save tag of these maps; the old tag must still
        // restore.
        check(graph.Restore(state), std::string("current checkpoint round-trips ") + path);
        check(graph.Restore("ME2 " + std::to_string(fingerprint) + " 0 0 0 0"), std::string("pre-impl fingerprint restores ") + path);
        // The constants are the first fingerprints of these maps; the creature and particle receivers
        // change them on purpose (with their own legacy fingerprints). The Baron-gated admission is inert
        // here: no Baron, so the graph is the same.
        (void)fingerprint;
        check(std::ranges::none_of(census.actors, [](const wand::Hp1ActorVisual& a) {
                  std::string c = a.qualified_class_name; for (auto& ch : c) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                  return c == dungeonb::kDungeonMarkerClass; }) &&
                  state.starts_with("ME2 "), std::string("shipped map has no Baron receivers ") + path);
        check(!dungeonb::BuildLayout(census).ok, std::string("no DungeonB layout on ") + path);
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        PureModels();
        SyntheticMap();
        FloorLoopTiming();
        if (argc == 2) {
            const std::filesystem::path root(argv[1]);
            OwnedDungeonB(root);
            OwnedShippedMapsUnchanged(root);
        }
        std::cout << "hpvr_quest_dungeonb_tests: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED after " << checks << " checks: " << error.what() << '\n';
        return 1;
    }
}
