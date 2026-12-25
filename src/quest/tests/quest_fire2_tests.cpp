// Map 11 (Lev2_Fire2) descriptor and census checks. With an install root argument they also run
// on the owned Maps/Lev2_Fire2.unr (read-only).
#include "hpvr/quest_fire2.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_campaign_travel.h"
#include "hpvr/quest_world_fx.h"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>

using namespace hpvr;
using namespace hpvr::quest;
namespace {
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) { std::cerr << "FAILED: " << message << '\n'; std::exit(1); }
}
struct Builder {
    wand::Hp1ActorVisualCensus census;
    std::int32_t next = 100;
    wand::Hp1ActorVisual& Add(std::string cls, std::string name, std::string tag = {}, std::string event = {}) {
        wand::Hp1ActorVisual a;
        a.actor_reference = next++;
        a.qualified_class_name = std::move(cls);
        a.object_name = std::move(name);
        a.tag = std::move(tag);
        a.event = std::move(event);
        census.actors.push_back(std::move(a));
        return census.actors.back();
    }
};
void Text(wand::Hp1ActorVisual& a, std::string name, std::string value, std::int64_t index = -1) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.text_value = std::move(value); p.text_value_serialized = true; p.array_index = index;
    a.serialized_properties.push_back(std::move(p));
}
void Object(wand::Hp1ActorVisual& a, std::string name, std::vector<std::string> path) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.object_path = std::move(path);
    a.serialized_properties.push_back(std::move(p));
}
void Int(wand::Hp1ActorVisual& a, std::string name, std::int32_t value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.value.resize(4); std::memcpy(p.value.data(), &value, 4);
    a.serialized_properties.push_back(std::move(p));
}
void Bool(wand::Hp1ActorVisual& a, std::string name) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.boolean_value = p.boolean_value_serialized = true;
    a.serialized_properties.push_back(std::move(p));
}
Builder Synthetic() {
    Builder b;
    b.census.status = wand::Hp1ProfileStatus::ok;
    Text(b.Add("Engine.LevelInfo", "LevelInfo0"), "Title", "Forest Edge");
    b.Add("HarryPotter.Harry", "Harry0");
    b.Add("Engine.PlayerStart", "PlayerStart0");
    for (int i = 0; i < 12; ++i) b.Add("Hog2.Snail", "Snail" + std::to_string(i), "Snail", i >= 4 && i <= 6 ? "gcount1" : "");
    for (int i = 0; i < 5; ++i) b.Add("Hog2.VenomousTent1", "VT1_" + std::to_string(i));
    for (int i = 0; i < 5; ++i) b.Add("Hog2.VenomousTent2", "VT2_" + std::to_string(i));
    for (int i = 0; i < 16; ++i) b.Add("Hub2.SpikyBush", "SpikyBush" + std::to_string(i), "SpikyBush");
    for (const char* tag : {"DoxF", "DoxF", "DoxS2", "DoxF", "DoxS3"}) b.Add("Hog2.Doxie1", "Doxie", tag);
    b.Add("Hog2.FireCrab", "FireCrab0");
    b.Add("HarryPotter.HPath_A", "HPath_A1");
    b.Add("HPBase.baseStation", "baseStation5");
    for (int i = 0; i < 2; ++i) {
        auto& log = b.Add("HarryPotter.rolllog", "rolllog" + std::to_string(i), "rolllog");
        Text(log, "firstPath", "HPath_A1");
        Text(log, "stationDestination", "baseStation5");
    }
    Int(b.Add("Engine.Counter", "Counter0", "gcount1", "griseDis"), "NumToCount", 3);
    auto& dispatcher = b.Add("Engine.Dispatcher", "Dispatcher1", "griseDis");
    Text(dispatcher, "OutEvents", "blacklightcut");
    Text(dispatcher, "OutEvents", "groundrise", 1);
    {
        wand::Hp1ClassDefaultProperty delay;
        delay.name = "OutDelays"; delay.array_index = 1; delay.value.resize(4);
        const float one = 1.0F; std::memcpy(delay.value.data(), &one, 4);
        dispatcher.serialized_properties.push_back(delay);
    }
    auto& gnomes = b.Add("Engine.Dispatcher", "Dispatcher0", "Gnomehill");
    Text(gnomes, "OutEvents", "Gnome1");
    b.Add("Engine.Trigger", "Trigger8", "Trigger", "Gnomehill");
    b.Add("Engine.Mover", "Mover10", "groundrise");
    b.Add("Engine.Mover", "Mover7", "logbridge", "DoxF");
    b.Add("Engine.Mover", "Mover0", "Gate1");
    b.Add("HPBase.spellTrigger", "spellTrigger0", "spellTrigger", "logbridge");
    b.Add("HPBase.CutScene", "CutScene4", "blacklightcut");
    Text(b.Add("HPBase.CutScene", "CutScene5", "CutScene"), "Cast0Script", "Fadein 1.0", 1);
    Text(b.Add("HPBase.CutScene", "CutScene0", "CutScene"), "Cast1Script", "changelevel Lev2_fire1.unr", 18);
    auto& interior = b.Add("HPBase.CutScene", "CutScene1", "CutScene");
    interior.location_unreal = {-5300, -8900, 40};
    Text(interior, "Cast1Script", "ChangeLevel Lev2_Fire1.unr", 30);
    Object(b.Add("HProps.WoodChest", "WoodChest3"), "EjectedObjects", {"HProps", "WCWright"});
    Object(b.Add("HProps.bronzechest", "bronzechest0"), "EjectedObjects", {"HProps", "WCHerpo"});
    b.Add("HProps.GoldChest", "GoldChest0");
    Int(b.Add("Engine.ZoneInfo", "ZoneInfo0"), "DamagePerSec", 500);
    auto& kill = b.Add("Engine.ZoneInfo", "ZoneInfo1");
    Bool(kill, "bKillZone");
    Int(kill, "DamagePerSec", 200);
    b.Add("Engine.ZoneInfo", "ZoneInfo7");
    return b;
}
void Descriptor() {
    Check(fire2::kMapId == 11 && fire2::kStem == "lev2_fire2" && fire2::kNextStem == "lev2_fire1", "campaign id and links");
    Check(fire2::kCardBowmanWright == 35 && fire2::kCardHerpo == 11, "owned card ids");
    Check(fire2::QuestLevelStem(" Lev2_fire1.unr ") == "lev2_fire1" && fire2::QuestLevelStem("Maps/Lev2_Fire2.unr") == "lev2_fire2",
          "ChangeLevel names fold and drop .unr");
    using fire2::TargetSpell;
    Check(fire2::TargetSpellFor("hub2.spikybush") == TargetSpell::incendio && fire2::TargetSpellFor("hog2.venomoustent2") == TargetSpell::incendio,
          "SpikyBush and tentacula are Incendio targets");
    Check(fire2::TargetSpellFor("hog2.doxie1") == TargetSpell::flipendo && fire2::TargetSpellFor("harrypotter.rolllog") == TargetSpell::flipendo &&
          fire2::TargetSpellFor("hog2.firecrab") == TargetSpell::flipendo && fire2::TargetSpellFor("harrypotter.pig") == TargetSpell::none,
          "Flipendo targets");
    // The cast spell, not the target's vulnerability, decides the reaction
    // (playthrough sim map 11: only Flipendo counts a gcount1 snail).
    Check(fire2::CastTargetSpell(GestureSpell::Flipendo) == TargetSpell::flipendo &&
          fire2::CastTargetSpell(GestureSpell::Incendio) == TargetSpell::incendio &&
          fire2::CastTargetSpell(GestureSpell::Alohomora) == TargetSpell::other, "cast gesture -> target spell");
    Check(fire2::SpellAffects("hog2.snail", TargetSpell::flipendo) && !fire2::SpellAffects("hog2.snail", TargetSpell::incendio) &&
          !fire2::SpellAffects("hog2.snail", TargetSpell::other), "only Flipendo stuns a snail (HandleFlipSpell)");
    Check(!fire2::SpellAffects("harrypotter.rolllog", TargetSpell::incendio) && !fire2::SpellAffects("hog2.doxie1", TargetSpell::incendio) &&
          !fire2::SpellAffects("hog2.firecrab", TargetSpell::other) && fire2::SpellAffects("hog2.firecrab", TargetSpell::flipendo),
          "logs, doxies and the crab ignore other spells");
    Check(fire2::SpellAffects("hog2.venomoustent2", TargetSpell::incendio) && !fire2::SpellAffects("hog2.venomoustent2", TargetSpell::flipendo),
          "tentacula react to Incendio only");
    Check(fire2::SpellAffects("hub2.spikybush", TargetSpell::flipendo) && fire2::SpellAffects("hub2.spikybush", TargetSpell::other) &&
          !fire2::SpellAffects("hub2.spikybush", TargetSpell::none), "SpikyBush.TakeSpellEffect wilts under any spell");
    Check(!fire2::SpellAffects("harrypotter.pig", TargetSpell::flipendo), "pigs ignore spells");
    wand::Hp1ActorVisual mover;
    Check(fire2::ReachableMoverKeys(mover) == 2, "Engine.Mover default NumKeys=2");
    Int(mover, "NumKeys", 4);
    Check(fire2::ReachableMoverKeys(mover) == 4, "authored NumKeys is honoured");
}
void SyntheticAudit() {
    auto b = Synthetic();
    const auto audit = fire2::AuditCensus(b.census);
    for (const auto& p : audit.problems) std::cerr << "  problem: " << p << '\n';
    Check(audit.ok, "synthetic Fire2 census passes");
    Check(audit.exit_stem == "lev2_fire1" && audit.exit_scene && audit.opening_scene && audit.reveal_scene, "exit, opening and reveal scenes");
    Check(audit.unreachable_scenes.size() == 1, "interior ChangeLevel scene is classified unreachable, not the exit");
    Check(audit.counted_snails == 3 && audit.doxie_wake_tags.at("doxf") == 3, "snail counter and DoxF wake group");
    Check(audit.card_chests.size() == 2 && audit.pain_zones == 2 && audit.kill_zones == 1, "cards and zones");
    Check(std::ranges::find(audit.dead_events, "gnome1") != audit.dead_events.end(), "Gnome1 has no receiver");
    Check(audit.inert_movers.size() == 1, "Gate1 mover is never instigated");
    auto broken = Synthetic();
    std::erase_if(broken.census.actors, [](const auto& a) { return a.qualified_class_name == "Hog2.Doxie1"; });
    Check(!fire2::AuditCensus(broken.census).ok, "missing creatures fail the audit");
    // The event graph wires the authored chains end to end.
    MapEventGraph graph;
    Check(graph.Load(b.census), "graph loads");
    std::int32_t reveal = 0, ground = 0, bridge = 0;
    for (const auto& n : graph.nodes()) {
        if (n.object_name == "CutScene4") reveal = n.actor_reference;
        if (n.object_name == "Mover10") ground = n.actor_reference;
        if (n.object_name == "Mover7") bridge = n.actor_reference;
    }
    std::vector<std::int32_t> snails;
    for (const auto& a : b.census.actors) if (a.event == "gcount1") snails.push_back(a.actor_reference);
    for (std::size_t i = 0; i < 2; ++i) Check(graph.Signal(snails[i]), "snail stun signals once");
    Check(graph.DrainEffects().empty(), "two snails do not raise the ground");
    Check(!graph.Signal(snails[0]), "bOnlySendTriggerOnce");
    Check(graph.Signal(snails[2]), "third snail");
    bool cut = false, rise = false;
    for (const auto& e : graph.DrainEffects()) cut |= e.kind == MapEventKind::cutscene_start && e.actor_reference == reveal;
    Check(cut, "griseDis plays blacklightcut immediately");
    Check(graph.Advance(1.01F), "advance");
    for (const auto& e : graph.DrainEffects()) rise |= e.kind == MapEventKind::mover_trigger && e.actor_reference == ground;
    Check(rise, "groundrise follows after 1 s");
    std::int32_t trigger = 0;
    for (const auto& n : graph.nodes()) if (n.object_name == "spellTrigger0") trigger = n.actor_reference;
    Check(graph.Spell(trigger), "Flipendo on spellTrigger0");
    bool bridge_moves = false;
    for (const auto& e : graph.DrainEffects()) bridge_moves |= e.kind == MapEventKind::mover_trigger && e.actor_reference == bridge;
    Check(bridge_moves && graph.Signal(bridge), "logbridge mover; arrival sends DoxF");
    unsigned woken = 0;
    for (const auto& e : graph.DrainEffects())
        for (const auto& a : b.census.actors)
            if (a.actor_reference == e.actor_reference && a.qualified_class_name == "Hog2.Doxie1" && e.kind == MapEventKind::actor_trigger) ++woken;
    Check(woken == 3, "DoxF wakes Doxie0/1/4 through the event graph");
}
void Owned(const std::filesystem::path& root) {
    const auto census = wand::inspect_hp1_actor_visuals(root / fire2::kPackagePath);
    Check(census.status == wand::Hp1ProfileStatus::ok, "owned Lev2_Fire2.unr census");
    const auto audit = fire2::AuditCensus(census);
    for (const auto& p : audit.problems) std::cerr << "  owned problem: " << p << '\n';
    Check(audit.ok, "owned Fire2 audit passes");
    Check(audit.unreachable_scenes.size() == 3, "CutScene1/2/3 live in the unreachable interior box");
    Check(audit.pain_zones == 5 && audit.kill_zones == 2, "ZoneInfo0/5/9 pain + ZoneInfo1/2 pain&kill");
    Check(audit.doxie_wake_tags.at("doxf") == 3 && audit.doxie_wake_tags.at("doxs2") == 1 && audit.doxie_wake_tags.at("doxs3") == 1,
          "doxie wake tags");
    Check(audit.savepoints == 2 && audit.chests == 10, "two savepoints, ten chests");
    for (const auto* dead : {"gnome1", "gnome2", "gnome3", "gnome4", "doxie13"})
        Check(std::ranges::find(audit.dead_events, dead) != audit.dead_events.end(), "authored dead event has no receiver");
    for (const auto& a : census.actors)
        if (a.object_name == "Mover7" || a.object_name == "Mover3" || a.object_name == "Mover6")
            Check(fire2::ReachableMoverKeys(a) == 2, "Mover7/3/6 stop at key 1 (NumKeys default)");
    const auto sounds = wand::inspect_hp1_package_link_table(root / "system/HPSounds.u");
    Check(sounds.status == wand::Hp1ProfileStatus::ok, "owned HPSounds.u link table");
    for (const auto name : fire2::kGameplaySounds) {
        bool found = false;
        for (const auto& e : sounds.exports)
            if (e.qualified_class_name == "Engine.Sound" && !e.object_path.empty() &&
                fire2::QuestLevelStem(e.object_path.back()) == fire2::QuestLevelStem(name)) found = true;
        if (!found) std::cerr << "  missing sound: " << name << '\n';
        Check(found, "every map-11 gameplay sound exists in HPSounds.u");
    }
    // The frontend loads the plan as MPEG: the first 28 must decode, the
    // appended retail cues may be RIFF/WAVE (they stay silent until PCM cues exist).
    std::string wave;
    for (std::size_t i = 0; i < fire2::kGameplaySounds.size(); ++i) {
        std::int32_t ref = 0;
        for (const auto& e : sounds.exports)
            if (!ref && e.qualified_class_name == "Engine.Sound" && !e.object_path.empty() &&  // first match, as the frontend
                fire2::QuestLevelStem(e.object_path.back()) == fire2::QuestLevelStem(fire2::kGameplaySounds[i])) ref = e.reference;
        bool mpeg = wand::load_hp1_mpeg_sound(root / "system/HPSounds.u", ref).status == wand::Hp1ProfileStatus::ok;
        // The frontend falls back to a later same-named export for the optional cues (pig_squeal1).
        if (i >= fire2::kRequiredGameplaySounds)
            for (const auto& e : sounds.exports)
                if (!mpeg && e.qualified_class_name == "Engine.Sound" && !e.object_path.empty() &&
                    fire2::QuestLevelStem(e.object_path.back()) == fire2::QuestLevelStem(fire2::kGameplaySounds[i]))
                    mpeg = wand::load_hp1_mpeg_sound(root / "system/HPSounds.u", e.reference).status == wand::Hp1ProfileStatus::ok;
        if (i < fire2::kRequiredGameplaySounds) Check(mpeg, "the 28 required map-11 cues are MPEG");
        else if (!mpeg) wave += std::string(wave.empty() ? "" : ",") + std::string(fire2::kGameplaySounds[i]);
    }
    if (!wave.empty()) std::cerr << "  non-MPEG map-11 cues: " << wave << '\n';
    Check(wave.empty(), "every appended map-11 cue has an MPEG export (pig_squeal1 through its second export)");
    MapEventGraph graph;
    Check(graph.Load(census), "owned graph loads");
    unsigned doxie_nodes = 0, bush_nodes = 0;
    for (const auto& n : graph.nodes()) {
        doxie_nodes += n.class_name == "hog2.doxie1";
        bush_nodes += n.class_name == "hub2.spikybush";
    }
    Check(doxie_nodes == 5 && bush_nodes == 16, "doxies and bushes are graph actors (trigger/spell routing)");
    std::cout << "owned Fire2: harry_actor=" << audit.harry_actor << " exit_scene=" << audit.exit_scene
              << " reveal_scene=" << audit.reveal_scene << " counter=" << audit.snail_counter
              << " ground_mover=" << audit.ground_mover << " bridge_mover=" << audit.bridge_mover
              << " inert_movers=" << audit.inert_movers.size() << " dead_events=" << audit.dead_events.size() << '\n';
}
}  // namespace

// Campaign row 11 is a developer preview wired like map 6.
void CampaignRow() {
    const auto* row = FindQuestMap(fire2::kMapId);
    Check(row && row->package_path == fire2::kPackagePath && row->menu_title == fire2::kMenuTitle &&
          row->objective_key == fire2::kObjectiveKey && row->dobby_index == fire2::kDobbyIndex &&
          row->next_stem == fire2::kNextStem && row->harry_actor == 397, "row 11 matches the Fire2 descriptor");
    Check(row->shipped == kShipFullCampaign && IsDeveloperPreviewMap(fire2::kMapId) == !kShipFullCampaign && HasDeveloperPreviewRules(fire2::kMapId), "row 11 is a developer preview until the campaign ships");
    Check(IsWalkingSpellMap(11) && UsesSharedLevelExit(11) && HasCastleRewards(11) && HasIncendioSpellProfile(11) &&
          UsesGenericCast(11) && AutosavesOnArrival(11) && UsesRetailDispatcherDelays(11), "row 11 walks with spells, castle rewards and the shared exit");
    Check(!HasGroundsRuntime(11) && !HasCreatureRuntime(11) && !HasCharmsScene(11) && !IsWalkingChallenge(11) && !HasPlacedStars(11),
          "row 11 runs grounds/Fire2Runtime from the scene loader, not the kMapGrounds/kMapCreatures paths");
    Check(row->counts.grounds_snails == 12 && row->counts.grounds_plants == 10 && row->counts.merchant_price == 0,
          "row 11 grounds counts are 12 snails, 10 tentacula, no merchant");
    Check(ChallengeWorldVersion(11) == 3, "row 11 CHALLENGE_WORLD bank is version 3 plus GROUNDS and FIRE2 strings");
    Check(world_fx::DrawEnabledForMap(11) && world_fx::DrawEnabledForMap(5), "world fx draw on map 11 (shipped or not) and on map 5");
    SetDeveloperQuestMaps(false);
    Check(IsReachableQuestMap(11) == kShipFullCampaign, "switch off: Forest Edge is reachable only with the campaign");
    if (!kShipFullCampaign) for (unsigned i = 0; i < ReachableQuestMapCount(); ++i) Check(ReachableQuestMapAt(i)->id != 11, "switch off: level select omits Forest Edge");
    SetDeveloperQuestMaps(true);
    Check(IsReachableQuestMap(11), "switch on: Forest Edge is reachable");
    bool listed = false;
    for (unsigned i = 0; i < ReachableQuestMapCount(); ++i) listed |= ReachableQuestMapAt(i)->id == 11;
    Check(listed, "switch on: level select lists Forest Edge");
    // Entry from Lev2_HogFront_3 (CutScene3 Changelevel lev2_fire2.unr) and the exit.
    const auto* entry = campaign::TravelTarget(*FindQuestMap(10), "lev2_fire2.unr ");
    Check(entry && entry->id == 11, "HogFront_3's ChangeLevel resolves to row 11");
    const auto* exit = campaign::TravelTarget(*row, "Lev2_fire1.unr");
    // Row 12 (Lev2_fire1) is a developer preview: the exit travels there exactly when the developer
    // switch makes it reachable.
    Check(exit && exit->id == 12 && IsReachableQuestMap(12) == (IsDeveloperPreviewMap(12) || kShipFullCampaign) && IsShippedQuestMap(12) == kShipFullCampaign,
          "CutScene0 exit resolves to Lev2_fire1, reachable only as a developer preview");
    const auto* table_exit = campaign::TravelTarget(*row, "");
    Check(table_exit && table_exit->id == 12, "empty stem uses the table exit lev2_fire1");
    Check(fire2::NormalizeLevelStem("  Lev2_fire1.unr ") == QuestLevelStem("Lev2_fire1.unr"), "stem normaliser is the campaign one");
    SetDeveloperQuestMaps(false);
}
int main(int argc, char** argv) {
    Descriptor();
    CampaignRow();
    SyntheticAudit();
    if (argc == 2) Owned(argv[1]);
    std::cout << "quest_fire2_tests passed " << checks << " checks" << (argc == 2 ? " (owned data)" : "") << '\n';
    return 0;
}
