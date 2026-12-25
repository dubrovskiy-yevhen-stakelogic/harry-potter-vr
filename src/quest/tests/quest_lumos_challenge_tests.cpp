#include "hpvr/quest_lumos_challenge.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr::quest;
using namespace hpvr::wand;
namespace l = hpvr::quest::lumos_challenge;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Near(float a, float b, float tolerance = .001F) { return std::abs(a - b) <= tolerance; }

Hp1ClassDefaultProperty Name(std::string name, std::string value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.kind = 6; p.text_value = std::move(value);
    p.text_value_serialized = true; p.array_index = index;
    return p;
}
Hp1ClassDefaultProperty Bool(std::string name, bool value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 3;
    p.boolean_value = value; p.boolean_value_serialized = true; return p;
}
Hp1ClassDefaultProperty Float(std::string name, float value, std::int64_t index = -1) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 4; p.array_index = index;
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8U)));
    return p;
}
Hp1ClassDefaultProperty Byte(std::string name, std::uint8_t value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 1; p.value = {value}; return p;
}
Hp1ClassDefaultProperty Int(std::string name, std::int32_t value) {
    Hp1ClassDefaultProperty p; p.name = std::move(name); p.kind = 2;
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(std::uint32_t(value) >> (i * 8U)));
    return p;
}
Hp1ClassDefaultProperty Key(std::int64_t index, float x, float y, float z) {
    Hp1ClassDefaultProperty p; p.name = "KeyPos"; p.kind = 10; p.array_index = index;
    for (const float v : {x, y, z}) {
        const auto bits = std::bit_cast<std::uint32_t>(v);
        for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8U)));
    }
    return p;
}
Hp1ActorVisual Actor(std::int32_t reference, std::string type, std::string tag, std::string event = {},
                     Hp1BspVector location = {}) {
    Hp1ActorVisual a; a.actor_reference = reference; a.qualified_class_name = std::move(type);
    a.object_name = "Object" + std::to_string(reference); a.tag = std::move(tag); a.event = std::move(event);
    a.location_unreal = location;
    return a;
}
bool Has(const std::vector<std::int32_t>& list, std::int32_t value) {
    return std::ranges::find(list, value) != list.end();
}

// A miniature Lumos group: spellTrigger -> {TriggerLight, gargoyle, flash,
// Dispatcher -> (cutscene @1.5, platform mover @3.1), ParticleTrigger -> emitter @8}.
Hp1ActorVisualCensus Miniature() {
    Hp1ActorVisualCensus census;
    census.status = Hp1ProfileStatus::ok;
    auto& a = census.actors;
    auto spell = Actor(1, "HPBase.spellTrigger", "spellTrigger", "GargoylePlatforms1");
    spell.serialized_properties = {Byte("eVulnerableToSpell", 4), Bool("bTriggerOnceOnly", true), Bool("bDirectional", true)};
    a.push_back(spell);
    auto light = Actor(2, "Engine.TriggerLight", "GargoylePlatforms1");
    light.initial_state = "TriggerTurnsOn"; light.light_brightness = 240;
    light.serialized_properties = {Float("ChangeTime", 2.0F)};
    a.push_back(light);
    a.push_back(Actor(3, "HarryPotter.gargoyle", "GargoylePlatforms1"));
    a.push_back(Actor(4, "HPBase.TriggeredViewFlash", "GargoylePlatforms1"));
    auto dispatcher = Actor(5, "Engine.Dispatcher", "GargoylePlatforms1");
    dispatcher.serialized_properties = {Name("OutEvents", "AfterGarCut", 1), Name("OutEvents", "LumosPlatforms1", 2),
        Float("OutDelays", 1.5F, 1), Float("OutDelays", 1.6F, 2)};
    a.push_back(dispatcher);
    auto cut = Actor(6, "HPBase.CutScene", "AfterGarCut");
    cut.serialized_properties = {Bool("bTouchStarts", false), Name("Cast1Script", "Trigger GargoyleLooperCut", 3)};
    a.push_back(cut);
    auto platform = Actor(7, "Engine.Mover", "LumosPlatforms1", {}, {0, 1488, -848});
    platform.initial_state = "TriggerToggle";
    platform.serialized_properties = {Float("MoveTime", .01F), Name("AttachTag", "LumosPlatform1"),
        Key(1, 0, 0, 704), Bool("bTriggerOnceOnly", true)};
    a.push_back(platform);
    a.push_back(Actor(8, "HPParticle.LumosPlatform", "LumosPlatform1", {}, {0, 1488, -838}));
    auto looper = Actor(9, "Engine.LoopMover", "GargoyleLooperCut", {}, {10, 10, 10});
    looper.initial_state = "LoopMove";
    looper.serialized_properties = {Float("DelayTime", 4.2F), Name("AttachTag", "LumosPlatform71")};
    a.push_back(looper);
    auto off = Actor(10, "HPParticle.LumosPlatform", "LumosPlatform71", {}, {12, 10, 10});
    off.serialized_properties = {Bool("bEmit", false)};
    a.push_back(off);
    auto pt = Actor(11, "Engine.ParticleTrigger", "GargoylePlatforms1");
    pt.serialized_properties = {Name("OutEvents", "LumosPlatform71"), Float("OutDelays", 8.0F)};
    a.push_back(pt);
    auto flip = Actor(12, "HPBase.spellTrigger", "spellTrigger", "BridgesSwitch");
    flip.serialized_properties = {Byte("eVulnerableToSpell", 13)};
    a.push_back(flip);
    auto zone = Actor(13, "Engine.ZoneInfo", "ZoneInfo", {}, {6177, 142, -592});
    zone.serialized_properties = {Int("DamagePerSec", 200), Bool("bPainZone", true)};
    a.push_back(zone);
    a.push_back(Actor(14, "HarryPotter.savepoint", "savepoint", {}, {-730, 736, 158}));
    auto stars = Actor(15, "HPBase.StarsTrigger", "StarsTrigger");
    stars.serialized_properties = {Name("loserTrigger", "MINSTARS"), Name("avgTrigger", "SOMESTARS"),
        Name("winnerTrigger", "ALLSTARS"), Byte("avgStarCount", 5), Byte("winnerStarCount", 6)};
    a.push_back(stars);
    for (std::int32_t i = 0; i < 3; ++i) {
        auto outro = Actor(16 + i, "HPBase.CutScene", i == 0 ? "MINSTARS" : i == 1 ? "SOMESTARS" : "ALLSTARS");
        outro.serialized_properties = {Name("Cast0Script", "trigger TriggerReportCard", 13)};
        a.push_back(outro);
    }
    auto report = Actor(19, "HPMenu.TriggerReportCard", "TriggerReportCard");
    report.serialized_properties = {Name("TriggerToSendWhenDone", "ChangeLevel")};
    a.push_back(report);
    auto change = Actor(20, "HPBase.TriggerChangeLevel", "ChangeLevel");
    Hp1ClassDefaultProperty map; map.name = "NewMapName"; map.kind = 7; map.text_value = "Lev3_PreDungeon.unr";
    map.text_value_serialized = true;
    change.serialized_properties = {map};
    a.push_back(change);
    auto peeves = Actor(21, "Tut3.tut3Peeves", "PeevesEncounter", "Peevesdies");
    peeves.initial_state = "waitforTriggerLumos";
    peeves.serialized_properties = {Byte("eVulnerableToSpell", 13)};
    a.push_back(peeves);
    auto arena = Actor(22, "Engine.Dispatcher", "PeevesDispatcher");
    arena.serialized_properties = {Name("OutEvents", "PeevesEncounter"), Name("OutEvents", "Pdoor1", 1),
        Float("OutDelays", 2.0F, 1)};
    a.push_back(arena);
    auto door = Actor(23, "Engine.Mover", "Pdoor1");
    door.initial_state = "TriggerToggle";
    a.push_back(door);
    auto entry = Actor(24, "Engine.Trigger", "PeevesEncTrigger", "PeevesDispatcher");
    entry.serialized_properties = {Bool("bTriggerOnceOnly", true)};
    a.push_back(entry);
    return census;
}

void SpellDecode() {
    Check(l::DecodeSpellType(4) == l::SpellType::lumos, "enum 4 is Lumos");
    Check(l::SpellClassName(l::SpellType::lumos) == "spelllumas", "retail Lumos class spelling");
    Check(l::SpellClassName(l::DecodeSpellType(1)) == "spellaloho", "enum 1 is Alohomora");
    Check(l::SpellClassName(l::DecodeSpellType(13)) == "spellflip", "enum 13 is Flipendo");
    Check(l::SpellClassName(l::DecodeSpellType(2)) == "spellincendio", "enum 2 is Incendio");
    Check(l::SpellClassName(l::DecodeSpellType(7)) == "spelllev", "enum 7 is Wingardium");
    Check(l::SpellClassName(l::DecodeSpellType(0)).empty(), "SPELL_None has no class");
    Check(l::DecodeSpellType(200) == l::SpellType::unknown, "unknown enum stays unknown");
}

void GargoyleTiming() {
    l::Gargoyle g;
    Check(std::string(l::Presentation(g).clip) == "red", "gargoyle idles red");
    Check(l::Trigger(g), "first trigger turns the gargoyle");
    Check(!l::Trigger(g), "gargoyle turns once");
    auto step = l::Advance(g, .5F, 1.0F);
    Check(std::string(step.clip) == "change2green" && !step.loop && !step.play_growl, "change2green plays once");
    step = l::Advance(g, .6F, 1.0F);
    Check(std::string(step.clip) == "green" && !step.play_growl, "green waits before the growl");
    step = l::Advance(g, .8F, 1.0F);
    Check(!step.play_growl, "growl waits the full Sleep(1)");
    step = l::Advance(g, .2F, 1.0F);
    Check(step.play_growl && step.loop, "growl after change2green + 1 s");
    step = l::Advance(g, 1.0F, 1.0F);
    Check(!step.play_growl && std::string(step.clip) == "green", "growl plays once");
    // A long frame crosses both phases and still reports the growl once.
    l::Gargoyle fast; l::Trigger(fast);
    Check(l::Advance(fast, 1.0F, .25F).play_growl == false, "1 s frame: .25 change + .75 wait");
    Check(l::Advance(fast, .3F, .25F).play_growl, "crossing growl in a later frame");
}

void LightsAndFlash() {
    l::TriggerLightInfo info; info.change_time = 2.0F;
    auto ramp = l::MakeLightRamp(info);
    Check(ramp.level == 0, "TriggerLight starts off (bInitiallyOn unset)");
    Check(l::Trigger(ramp, "TriggerTurnsOn"), "turns on");
    Check(Near(l::Advance(ramp, .5F), .25F), "ramp quarter at 0.5 s of 2 s");
    Check(Near(l::Advance(ramp, 5.0F), 1.0F), "ramp clamps at full");
    Check(l::Trigger(ramp, "TriggerToggle") && Near(l::Advance(ramp, 1.0F), .5F), "toggle ramps down");
    Check(!l::Trigger(ramp, "SomethingElse"), "unknown state rejected");
    info.change_time = 0; auto instant = l::MakeLightRamp(info); l::Trigger(instant, "TriggerTurnsOn");
    Check(l::Advance(instant, .01F) == 1.0F, "ChangeTime 0 is instant");

    l::ViewFlash flash;
    Check(l::Advance(flash, .016F) == 0, "idle flash is clear");
    l::Trigger(flash);
    Check(Near(l::Advance(flash, .04F), l::kFlashPeakAlpha), "flash peaks after attack");
    Check(l::Advance(flash, .1F) < l::kFlashPeakAlpha, "flash decays");
    Check(l::Advance(flash, .2F) == 0 && flash.elapsed < 0, "flash ends");
    Check(l::kFlashPeakAlpha <= .5F, "comfort cap: never a white-out");
}

void PainAndPoints() {
    l::PainState pain;
    l::ReachSavepoint(pain, 14);
    Check(!l::ApplyPainZone(pain, 200, .25F) && Near(pain.health, 50), "200/s drains half in .25 s");
    Check(l::ApplyPainZone(pain, 200, .3F) && pain.fainted && pain.health == 0, "faints at 0");
    Check(!l::ApplyPainZone(pain, 200, 1), "fainted Harry takes no more damage");
    l::Respawn(pain);
    Check(pain.health == 100 && !pain.fainted && pain.last_savepoint == 14, "respawn at last savepoint");
    Check(l::StarsTriggerPoints(7, 5, 6) == 20 && l::StarsTriggerPoints(6, 5, 6) == 20, "6+ stars: 20");
    Check(l::StarsTriggerPoints(5, 5, 6) == 10, "5 stars: 10");
    Check(l::StarsTriggerPoints(4, 5, 6) == 5 && l::StarsTriggerPoints(0, 5, 6) == 5, "<5 stars: 5");
    // Retail pays at the StarsTrigger on every star map; the exits of 1 and 3 only cover old saves.
    for (unsigned id : {1U, 3U, 7U, 15U}) Check(StarsTriggerAwardsHousePoints(id), "star maps pay at StarsTrigger");

    l::LumosPeeves p;
    Check(!l::Hit(p), "dormant Peeves ignores Flipendo");
    Check(l::Release(p) && p.motion.phase == peeves::Phase::Patrol, "waitforTriggerLumos -> patrol, no grab");
    Check(!l::Release(p), "released once");
}

void MiniatureLayout() {
    const auto census = Miniature();
    const auto layout = l::BuildLayout(census);
    Check(layout.ok, "miniature layout: " + layout.error);
    Check(layout.spell_triggers.size() == 2, "two spell triggers");
    Check(layout.FindSpellTrigger(12)->spell_class == "spellflip", "enum-only Flipendo trigger decoded");
    Check(layout.groups.size() == 1, "only Lumos triggers form groups");
    const auto& g = layout.groups[0];
    Check(Has(g.lights, 2) && Has(g.gargoyles, 3) && Has(g.flashes, 4), "group receivers");
    Check(Has(g.cutscenes, 6) && Has(g.platforms, 7) && Has(g.platforms, 9), "group cutscene and platforms");
    const auto at = [&](std::int32_t ref) {
        const auto found = std::ranges::find(g.steps, ref, &l::RevealStep::reference);
        Check(found != g.steps.end(), "step for " + std::to_string(ref));
        return *found;
    };
    Check(Near(at(6).at_seconds, 1.5F) && Near(at(7).at_seconds, 3.1F), "cumulative dispatcher delays");
    Check(at(9).via_cutscene, "LoopMover started only by a cutscene Trigger line");
    Check(Near(at(10).at_seconds, 8.0F), "ParticleTrigger delay");
    const auto* emitter = layout.FindEmitter(8);
    Check(emitter && emitter->carrier == 7 && Near(emitter->offset_from_carrier[2], 10), "AttachTag rider offset");
    Check(!layout.FindEmitter(10)->initially_emitting, "bEmit=False");
    Check(layout.PlatformMovers().size() == 2, "platform movers");
    const auto* mover = layout.FindMover(7);
    Check(mover->key_offsets.size() == 2 && Near(mover->key_offsets[1][2], 704), "KeyPos[1]");
    Check(Near(layout.FindMover(9)->delay_time, 4.2F) && layout.FindMover(9)->looping, "LoopMover DelayTime");
    Check(layout.pain_zones.size() == 1 && Near(layout.pain_zones[0].damage_per_second, 200), "int DamagePerSec");
    Check(layout.stars.average_stars == 5 && layout.stars.all_stars == 6 && layout.stars.all_event == "allstars", "stars");
    Check(layout.exit.next_stem == "lev3_predungeon" && layout.exit.report_card_done_event == "changelevel", "exit");
    Check(layout.peeves.state == "waitfortriggerlumos" && layout.peeves.arena_doors == std::vector<std::int32_t>{23}, "peeves");

    // Graph + director end to end.
    MapEventGraph graph;
    Check(graph.Load(census), "graph loads the miniature");
    l::Director director;
    Check(director.Load(layout), "director loads");
    const auto pump = [&](float seconds) {
        graph.Advance(seconds);
        for (const auto& effect : graph.DrainEffects()) director.Apply(effect);
        director.Advance(seconds);
    };
    Check(graph.Spell(1), "Lumos hits the spellTrigger");
    pump(.016F);
    Check(director.LightLevel(2) > 0 && director.FlashAlpha() > 0, "light ramps and screen flashes");
    Check(std::string(director.GargoyleAt(3).clip) == "change2green", "gargoyle changes");
    std::vector<std::int32_t> growls;
    bool mover7 = false;
    for (int i = 0; i < 300; ++i) {
        graph.Advance(.016F);
        for (const auto& effect : graph.DrainEffects()) {
            if (effect.kind == MapEventKind::mover_trigger && effect.actor_reference == 7) mover7 = true;
            if (effect.kind == MapEventKind::cutscene_start && effect.actor_reference == 6) {
                Check(director.ApplyCutsceneTrigger("GargoyleLooperCut") == false, "non-exit cutscene trigger");
                Check(graph.Dispatch("GargoyleLooperCut"), "cutscene Trigger line routed to the graph");
            }
            director.Apply(effect);
        }
        director.Advance(.016F);
        auto requests = director.Drain();
        growls.insert(growls.end(), requests.growl_sounds.begin(), requests.growl_sounds.end());
        if (!requests.start_movers.empty()) Check(requests.start_movers == std::vector<std::int32_t>{9}, "delayed LoopMover");
    }
    Check(mover7, "platform mover triggered");
    Check(growls == std::vector<std::int32_t>{3}, "one growl");
    Check(director.LightLevel(2) == 1, "light fully on");
    Check(!director.Emitting(10), "particle trigger has not fired at 4.8 s");
    const auto saved = director.Serialize();
    for (int i = 0; i < 250; ++i) pump(.016F);
    Check(director.Emitting(10), "ParticleTrigger turns the bEmit=False platform on at 8 s");
    l::Director restored;
    Check(restored.Load(layout) && restored.Restore(saved), "director restore: " + saved);
    Check(std::string(restored.GargoyleAt(3).clip) == "green" && restored.LightLevel(2) == 1, "restored reveal");
    Check(!restored.Restore("LU1 0 0 1 999 0 0 0 0 0 0"), "unknown gargoyle rejected");
    Check(!restored.Restore("XX"), "bad magic rejected");

    // Peeves arena.
    // a Flipendo hit is an actor_spell effect; the director consumes it
    // (before release it is ignored, so the generic spell path never signals
    // Peevesdies and Dispatcher5 never toggles Pdoor1 early).
    Check(graph.Spell(21), "Flipendo on dormant Peeves reaches the graph");
    {
        bool consumed = false, seen = false;
        for (const auto& effect : graph.DrainEffects())
            if (effect.kind == MapEventKind::actor_spell && effect.actor_reference == 21) { seen = true; consumed = director.Apply(effect); }
        Check(seen && consumed, "actor_spell on dormant Peeves is consumed by the director");
        Check(director.Drain().signal_actors.empty() && director.peeves().motion.hits_left == peeves::kMaximumHits,
              "a hit before release does nothing");
    }
    Check(graph.Touch(24), "arena trigger");
    pump(.016F);
    Check(director.peeves().released, "Peeves released by PeevesEncounter");
    for (int i = 0; i < 3; ++i) {
        director.peeves().motion.phase = peeves::Phase::Taunt;
        const auto left = director.peeves().motion.hits_left;
        Check(!director.HitPeeves() && director.Drain().signal_actors.empty(), "hit without defeat");
        Check(director.peeves().motion.hits_left + 1 == left, "the hit counts");
    }
    director.peeves().motion.phase = peeves::Phase::Taunt;
    Check(director.Apply({MapEventKind::actor_spell, 21, {}, {}, true}), "the fourth Flipendo arrives as an actor_spell effect");
    const auto requests = director.Drain();
    Check(requests.signal_actors == std::vector<std::int32_t>{21}, "Peeves defeat signal");
    Check(graph.Signal(21), "Peevesdies broadcast");
    Check(director.Apply({MapEventKind::actor_spell, 21, {}, {}, true}) && director.Drain().signal_actors.empty(),
          "hits after the defeat are consumed and signal nothing");
    Check(!director.Apply({MapEventKind::actor_spell, 12, {}, {}, true}), "other actors' spell hits stay generic");

    // Exit: 6 stars -> ALLSTARS -> 20 points -> report card -> lev3_predungeon.
    Check(director.ApplyCutsceneTrigger("TriggerReportCard"), "report card forwards ChangeLevel");
    Check(director.Drain().travel_stem == "lev3_predungeon", "travel to PreDungeon");
    Check(!director.ApplyCutsceneTrigger("ChangeLevel"), "travel requested once");
    MapEventEffect outro{MapEventKind::cutscene_start, 18, "allstars", {}, true};
    director.Apply(outro);
    director.Apply(outro);
    Check(director.Drain().house_points == 20, "ALLSTARS awards 20 once");
}

void Owned(const std::filesystem::path& root) {
    const auto map = root / "Maps/Lev3_Lumos.unr";
    if (!std::filesystem::exists(map)) { std::cout << "owned Lev3_Lumos skipped\n"; return; }
    const auto census = inspect_hp1_actor_visuals(map);
    Check(census.status == Hp1ProfileStatus::ok, "owned census: " + census.error);
    const auto layout = l::BuildLayout(census);
    Check(layout.ok, "owned layout: " + layout.error);
    const auto by_name = [&](std::string_view name) {
        for (const auto& a : census.actors) if (a.object_name == name) return a.actor_reference;
        throw std::runtime_error("missing actor " + std::string(name));
    };
    Check(layout.spell_triggers.size() == 19, "19 spellTriggers");
    const auto count = [&](l::SpellType s) {
        return std::ranges::count(layout.spell_triggers, s, &l::SpellTriggerInfo::spell);
    };
    Check(count(l::SpellType::lumos) == 10 && count(l::SpellType::flipendo) == 4 && count(l::SpellType::alohomora) == 5,
        "10 Lumos / 4 Flipendo / 5 Alohomora");
    Check(layout.FindSpellTrigger(by_name("spellTrigger14"))->spell_class == "spellaloho", "enum-only padlock trigger");
    Check(layout.FindSpellTrigger(by_name("spellTrigger0"))->spell_class == "spellflip", "enum-only bridges switch");
    Check(layout.groups.size() == 10, "10 gargoyle groups");
    for (const auto& g : layout.groups)
        Check(g.lights.size() == 1 && g.gargoyles.size() == 1 && g.flashes.size() == 1,
            "group " + g.event + " reaches one light, gargoyle and flash");
    Check(layout.lights.size() == 10 && layout.gargoyles.size() == 10 && layout.flashes.size() == 11, "receiver census");
    const auto group = [&](std::string_view event) -> const l::GargoyleGroup& {
        for (const auto& g : layout.groups) if (g.event == event) return g;
        throw std::runtime_error("missing group " + std::string(event));
    };
    const auto step = [&](const l::GargoyleGroup& g, std::string_view name) {
        const auto ref = by_name(name);
        for (const auto& s : g.steps) if (s.reference == ref) return s;
        throw std::runtime_error("group " + g.event + " lacks " + std::string(name));
    };
    Check(Near(step(group("gargoyleplatforms1"), "Mover29").at_seconds, 3.1F, .01F), "G1 platform at 3.1 s");
    Check(Near(step(group("gargoyleplatforms1"), "CutScene2").at_seconds, 1.5F, .01F), "G1 cutscene at 1.5 s");
    Check(step(group("gargoyleplatforms5"), "LoopMover3").via_cutscene, "G5 LoopMover3 only via CutScene13");
    Check(Near(step(group("gargoyledis100"), "LoopMover2").at_seconds, 11.0F, .01F), "G100 loop at 11 s");
    Check(Near(step(group("gargoyledis10"), "LumosPlatform11").at_seconds, 8.0F, .01F), "G10 particle at 8 s");
    std::size_t platforms = 0, off = 0;
    for (const auto& e : layout.emitters) if (e.class_name == "hpparticle.lumosplatform") {
        ++platforms;
        off += e.initially_emitting ? 0U : 1U;
        Check(e.carrier != 0, e.name + " rides a platform mover");
    }
    Check(platforms == 15 && off == 4, "15 LumosPlatform emitters, 4 initially off");
    const auto movers = layout.PlatformMovers();
    Check(movers.size() == 15, "15 platform movers, got " + std::to_string(movers.size()));
    Check(layout.FindMover(by_name("LoopMover2"))->num_keys == 8, "LoopMover2 8-key circle");
    Check(Near(layout.FindMover(by_name("Mover38"))->delay_time, 3.5F), "Mover38 DelayTime");
    Check(layout.particle_triggers.size() == 4, "4 ParticleTriggers");
    Check(layout.pain_zones.size() == 3, "3 pain zones");
    for (const auto& z : layout.pain_zones) Check(Near(z.damage_per_second, 200), z.name + " DamagePerSec 200");
    Check(layout.savepoints.size() == 4, "4 savepoints");
    Check(layout.stars.average_stars == 5 && layout.stars.all_stars == 6, "StarsTrigger 5/6");
    Check(layout.stars.all_event == "allstars" && layout.stars.average_event == "somestars" && layout.stars.low_event == "minstars",
        "StarsTrigger events");
    Check(layout.exit.next_stem == "lev3_predungeon" && layout.exit.report_card_done_event == layout.exit.change_level_tag,
        "report card -> TriggerChangeLevel -> lev3_predungeon");
    Check(layout.peeves.state == "waitfortriggerlumos" && layout.peeves.event == "peevesdies" &&
        layout.peeves.vulnerable_to == 13, "tut3peeves2");
    Check(layout.peeves.arena_doors.size() == 4, "4 Pdoor1 arena doors");

    // PF_Invisible collision-only platform brushes (RF_HasStack-aware loader).
    for (const auto ref : movers) {
        const auto* mover = layout.FindMover(ref);
        Check(mover->brush_model != 0, mover->name + " has a brush");
        const auto topology = load_hp1_brush_polygon_topology(map, mover->brush_model);
        Check(topology.status == Hp1ProfileStatus::ok, mover->name + " brush polygons: " + topology.error);
        Check(!topology.surfaces.empty() && std::ranges::all_of(topology.surfaces, [](const Hp1BspSurface& s) {
            return (s.polygon_flags & 1U) != 0;
        }), mover->name + " every poly PF_Invisible");
    }

    // Graph and director on the owned map.
    MapEventGraph graph;
    Check(graph.Load(census), "owned graph");
    l::Director director;
    Check(director.Load(layout), "owned director");
    const auto pump = [&](float seconds, std::vector<std::int32_t>* movers_started) {
        graph.Advance(seconds);
        for (const auto& effect : graph.DrainEffects()) {
            if (!director.Apply(effect) && effect.kind == MapEventKind::mover_trigger && movers_started)
                movers_started->push_back(effect.actor_reference);
        }
        director.Advance(seconds);
        auto r = director.Drain();
        if (movers_started) movers_started->insert(movers_started->end(), r.start_movers.begin(), r.start_movers.end());
    };
    std::vector<std::int32_t> started;
    Check(graph.Spell(by_name("spellTrigger1")), "G2 Lumos");
    for (int i = 0; i < 400; ++i) pump(.016F, &started);
    for (const auto* name : {"AttachMover0", "AttachMover1", "AttachMover2", "AttachMover3"})
        Check(Has(started, by_name(name)), std::string(name) + " starts after DelayTime 4.2");
    Check(director.LightLevel(by_name("TriggerLight0")) == 1, "G2 TriggerLight on");
    Check(std::string(director.GargoyleAt(by_name("gargoyle7")).clip) == "green", "gargoyle7 green");
    Check(!director.Emitting(by_name("LumosPlatform11")), "G10 platform still off");
    Check(graph.Spell(by_name("spellTrigger13")), "G10 Lumos");
    for (int i = 0; i < 600; ++i) pump(.016F, nullptr);
    Check(director.Emitting(by_name("LumosPlatform11")), "G10 ParticleTrigger0 turns LumosPlatform11 on");

    for (const auto& a : census.actors)
        if (a.qualified_class_name == "HProps.Star" || a.qualified_class_name == "hprops.star") graph.CollectStar(a.actor_reference);
    Check(graph.star_count() == 7, "7 stars collected");
    Check(graph.Touch(by_name("StarsTrigger1")), "StarsTrigger touch");
    bool outro = false;
    unsigned runtime_points = 0, runtime_awards = 0;  // the challenge runtime's one path
    for (const auto& effect : graph.DrainEffects()) {
        outro |= effect.kind == MapEventKind::cutscene_start && effect.actor_reference == by_name("CutScene7");
        if (const auto points = StarsAwardHousePoints(graph, effect)) { runtime_points += points; ++runtime_awards; }
        director.Apply(effect);
    }
    Check(outro, "ALLSTARS CutScene7");
    Check(runtime_awards == 1 && runtime_points == 20, "owned StarsTrigger1 pays +20 exactly once");
    Check(director.Drain().house_points == 20, "20 house points");
    Check(director.ApplyCutsceneTrigger("TriggerReportCard") && director.Drain().travel_stem == "lev3_predungeon", "owned exit");
    std::cout << "owned Lev3_Lumos: " << census.actors.size() << " actors, " << layout.groups.size() << " groups\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        SpellDecode();
        GargoyleTiming();
        LightsAndFlash();
        PainAndPoints();
        MiniatureLayout();
        if (argc == 2) Owned(std::filesystem::path(argv[1]));
    } catch (const std::exception& error) {
        std::cerr << "FAILED after " << checks << " checks: " << error.what() << '\n';
        return 1;
    }
    std::cout << "quest_lumos_challenge_tests: " << checks << " checks passed\n";
    return 0;
}
