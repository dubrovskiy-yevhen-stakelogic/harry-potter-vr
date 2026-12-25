#include "hpvr/quest_fire2.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace hpvr::quest::fire2 {
namespace {
std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
std::string Trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) text.remove_suffix(1);
    return std::string(text);
}
const wand::Hp1ClassDefaultProperty* Find(const wand::Hp1ActorVisual& a, std::string_view name, std::int64_t index = -1) {
    for (const auto& p : a.serialized_properties)
        if (Fold(p.name) == Fold(name) && p.array_index == index) return &p;
    return nullptr;
}
bool Flag(const wand::Hp1ActorVisual& a, std::string_view name) {
    const auto* p = Find(a, name);
    return p && p->boolean_value_serialized && p->boolean_value;
}
std::int32_t Int(const wand::Hp1ActorVisual& a, std::string_view name, std::int32_t fallback) {
    const auto* p = Find(a, name);
    if (!p) return fallback;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() != 4) return fallback;
    std::int32_t n = 0;
    std::memcpy(&n, p->value.data(), 4);
    return n;
}
std::string Name(const wand::Hp1ActorVisual& a, std::string_view name) {
    const auto* p = Find(a, name);
    if (!p) return {};
    if (p->text_value_serialized) return Fold(p->text_value);
    if (!p->object_path.empty()) return Fold(p->object_path.back());
    return {};
}
// The Hagrid hut interior box, reached by no teleport in this map.
bool InInterior(const wand::Hp1ActorVisual& a) {
    const auto& l = a.location_unreal;
    return l.x > -5800 && l.x < -5000 && l.y > -9400 && l.y < -8600;
}
std::vector<std::string> Scripts(const wand::Hp1ActorVisual& a) {
    std::vector<std::string> out;
    for (const auto& p : a.serialized_properties) {
        const auto key = Fold(p.name);
        if (p.text_value_serialized && key.starts_with("cast") && key.ends_with("script")) out.push_back(Trim(p.text_value));
    }
    return out;
}
}  // namespace

TargetSpell TargetSpellFor(std::string_view folded_class) {
    if (folded_class == "hub2.spikybush" || folded_class == "hog2.venomoustent1" || folded_class == "hog2.venomoustent2")
        return TargetSpell::incendio;
    if (folded_class == "hog2.snail" || folded_class == "hog2.doxie1" || folded_class == "hog2.firecrab" ||
        folded_class == "harrypotter.rolllog" || folded_class == "hpbase.spelltrigger")
        return TargetSpell::flipendo;
    return TargetSpell::none;
}

TargetSpell CastTargetSpell(GestureSpell spell) {
    switch (spell) {
    case GestureSpell::Flipendo: return TargetSpell::flipendo;
    case GestureSpell::Incendio: return TargetSpell::incendio;
    default: return TargetSpell::other;
    }
}

bool SpellAffects(std::string_view folded_class, TargetSpell cast) {
    if (cast == TargetSpell::none) return false;
    if (folded_class == "hub2.spikybush") return true;
    const auto wanted = TargetSpellFor(folded_class);
    return wanted != TargetSpell::none && wanted == cast;
}

std::string NormalizeLevelStem(std::string_view map_name) {
    // The campaign table's ChangeLevel normaliser (RequestLevelTravel).
    return QuestLevelStem(Trim(map_name));
}

unsigned ReachableMoverKeys(const wand::Hp1ActorVisual& mover) {
    return static_cast<unsigned>(std::clamp(Int(mover, "NumKeys", 2), 2, 8));
}

Audit AuditCensus(const wand::Hp1ActorVisualCensus& census) {
    Audit out;
    const auto problem = [&](std::string text) { out.problems.push_back(std::move(text)); };
    if (census.status != wand::Hp1ProfileStatus::ok) { problem("census not ok"); return out; }
    std::set<std::string> tags, events;
    std::map<std::string, std::int32_t> by_name;
    for (const auto& a : census.actors) {
        by_name.emplace(Fold(a.object_name), a.actor_reference);
        if (!a.tag.empty()) tags.insert(Fold(a.tag));
        if (!a.event.empty() && Fold(a.event) != "none") events.insert(Fold(a.event));
        for (const auto& p : a.serialized_properties)
            if (Fold(p.name) == "outevents" && p.text_value_serialized && !p.text_value.empty() && Fold(p.text_value) != "none")
                events.insert(Fold(p.text_value));
    }
    std::string counter_tag;
    for (const auto& a : census.actors) {
        const auto cls = Fold(a.qualified_class_name);
        const auto tag = Fold(a.tag), event = Fold(a.event);
        if (cls == "engine.levelinfo") out.title = Name(a, "Title");
        else if (cls == "harrypotter.harry") out.harry_actor = a.actor_reference;
        else if (cls == "engine.playerstart") out.player_start = a.actor_reference;
        else if (cls == "hog2.snail") ++out.snails;
        else if (cls == "hog2.venomoustent1") ++out.venomous_roots;
        else if (cls == "hog2.venomoustent2") ++out.venomous_heads;
        else if (cls == "hub2.spikybush") ++out.spiky_bushes;
        else if (cls == "hog2.doxie1") { ++out.doxies; ++out.doxie_wake_tags[tag]; }
        else if (cls == "hog2.firecrab") ++out.fire_crabs;
        else if (cls == "harrypotter.rolllog") {
            ++out.roll_logs;
            if (!by_name.contains(Name(a, "firstPath")) || !by_name.contains(Name(a, "stationDestination")))
                problem("rolllog " + a.object_name + " has an unresolved path or station");
        }
        else if (cls == "harrypotter.savepoint") ++out.savepoints;
        else if (cls == "engine.zoneinfo") {
            const bool pain = Flag(a, "bPainZone") || Int(a, "DamagePerSec", 0) != 0;
            out.pain_zones += pain;
            out.kill_zones += Flag(a, "bKillZone");
        }
        else if (cls == "hprops.woodchest" || cls == "hprops.bronzechest" || cls == "hprops.ironchest" || cls == "hprops.goldchest") {
            ++out.chests;
            const auto eject = "hprops." + Name(a, "EjectedObjects");
            if (eject == "hprops.wcwright") out.card_chests[a.actor_reference] = kCardBowmanWright;
            if (eject == "hprops.wcherpo") out.card_chests[a.actor_reference] = kCardHerpo;
        }
        else if (cls == "engine.counter" && event == "grisedis") {
            out.snail_counter = a.actor_reference;
            counter_tag = tag;
            if (Int(a, "NumToCount", 2) != 3) problem("snail counter is not NumToCount 3");
        }
        else if (cls == "engine.mover") {
            if (tag == "groundrise") out.ground_mover = a.actor_reference;
            if (tag == "logbridge") { out.bridge_mover = a.actor_reference; if (event != "doxf") problem("log bridge does not send DoxF"); }
            if (!events.contains(tag)) out.inert_movers.push_back(a.actor_reference);
        }
        else if (cls == "hpbase.spelltrigger" && event == "logbridge") out.bridge_trigger = a.actor_reference;
        else if (cls == "hpbase.cutscene") {
            const auto scripts = Scripts(a);
            if (tag == "blacklightcut") out.reveal_scene = a.actor_reference;
            if (InInterior(a)) { out.unreachable_scenes.push_back(a.actor_reference); continue; }
            for (const auto& line : scripts) {
                const auto folded = Fold(line);
                if (folded.starts_with("changelevel ")) { out.exit_scene = a.actor_reference; out.exit_stem = QuestLevelStem(line.substr(12)); }
                if (folded.starts_with("fadein")) out.opening_scene = a.actor_reference;
            }
        }
    }
    for (const auto& a : census.actors)
        if (Fold(a.qualified_class_name) == "hog2.snail" && !counter_tag.empty() && Fold(a.event) == counter_tag) ++out.counted_snails;
    for (const auto& e : events) if (!tags.contains(e)) out.dead_events.push_back(e);

    if (Fold(out.title) != "forest edge") problem("LevelInfo title is not Forest Edge");
    if (!out.harry_actor) problem("no HarryPotter.Harry actor");
    if (!out.exit_scene || out.exit_stem != kNextStem) problem("exit cutscene does not change level to lev2_fire1");
    if (!out.reveal_scene) problem("no blacklightcut reveal cutscene");
    if (!out.snail_counter || out.counted_snails != 3) problem("gcount1 counter does not count three snails");
    if (!out.ground_mover) problem("no groundrise mover");
    if (!out.bridge_trigger || !out.bridge_mover) problem("logbridge spellTrigger/Mover missing");
    if (out.snails != 12 || out.venomous_roots != 5 || out.venomous_heads != 5 || out.spiky_bushes != 16 ||
        out.doxies != 5 || out.fire_crabs != 1 || out.roll_logs != 2)
        problem("creature census differs from the US PC release");
    if (out.card_chests.size() != 2) problem("WCWright/WCHerpo chests missing");
    out.ok = out.problems.empty();
    return out;
}

}  // namespace hpvr::quest::fire2
