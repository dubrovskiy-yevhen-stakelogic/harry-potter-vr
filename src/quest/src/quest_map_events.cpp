#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_creature_classes.h"
// Dungeon receiver classes (Baron maps only)
#include "hpvr/quest_dungeonb_classes.h"
#include "hpvr/quest_particle_fx.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>

namespace hpvr::quest {
namespace {
constexpr std::size_t kMaximumNodes = 2048;
constexpr std::size_t kMaximumPending = 256;
constexpr std::size_t kMaximumEffects = 512;
constexpr std::size_t kMaximumWork = 4096;
constexpr std::size_t kMaximumSaveBytes = 16384;
constexpr std::size_t kMaximumTag = 128;
// Queued ParticleTrigger outputs. UE names never contain '#'.
constexpr std::string_view kParticleEmitPrefix = "#pfx:";
constexpr std::string_view kParticleHidePrefix = "#pfh:";

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
bool ValidTag(std::string_view text) {
    return text.size() <= kMaximumTag && std::ranges::none_of(text, [](char c) {
        return static_cast<unsigned char>(c) < 32;
    });
}
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor,
                                           std::string_view name, std::int64_t index = -1) {
    for (const auto& p : actor.serialized_properties)
        if (Fold(p.name) == Fold(name) && p.array_index == index) return &p;
    return nullptr;
}
std::uint32_t Bits(const wand::Hp1ClassDefaultProperty* p, std::uint32_t fallback) {
    if (!p || p->value.empty()) return fallback;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() != 4) return fallback;
    return std::uint32_t(p->value[0]) | (std::uint32_t(p->value[1]) << 8U) |
        (std::uint32_t(p->value[2]) << 16U) | (std::uint32_t(p->value[3]) << 24U);
}
float Number(const wand::Hp1ClassDefaultProperty* p, float fallback) {
    if (!p || p->value.size() != 4) return fallback;
    const float result = std::bit_cast<float>(Bits(p, 0));
    return std::isfinite(result) ? result : fallback;
}
bool Boolean(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Property(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
std::string Text(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    return p && p->text_value_serialized ? p->text_value : std::string{};
}
std::string Asset(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    std::string result;
    if (p) for (const auto& component : p->object_path) {
        if (!result.empty()) result += '.';
        result += component;
    }
    return result;
}
bool IsMover(std::string_view name) {
    return name == "engine.mover" || name == "engine.loopmover" ||
        name == "engine.gradualmover" || name == "engine.gridmover" ||
        name == "engine.assertmover" || name == "engine.mixmover" || name == "engine.attachmover" ||
        // Lev3_Dungeon GridMover14 is the empty GridMover2 subclass.
        name == "engine.gridmover2";
}
// Lev3_Dungeon receivers without an Event of their own. Their
// Trigger is consumed by quest::dungeon::Runtime::OnEffect.
// Lev3_DungeonB shares this list. Its other receivers are admitted by the Lumos (gargoyle) and
// particle rules (TriggeredViewFlash actor, ParticleTrigger particle_trigger, LumosPlatform
// particle node, whose toggles reach dungeonb::Director as actor_trigger).
bool IsDungeonReceiver(std::string_view name) {
    return name == "hpbase.givehousepoints" || name == "hub3.bloodybaron" || name == "engine.triggerwind";
}
void Hash(std::uint64_t& hash, std::string_view value) {
    for (const auto c : value) { hash ^= static_cast<unsigned char>(c); hash *= 1099511628211ULL; }
    hash ^= 0xffU;
    hash *= 1099511628211ULL;
}
}  // namespace

// Lev5_Final actors whose Trigger() the finale runtime
// implements (quest_final_runtime.h FinaleEvent). As Event-less receivers they
// stay out of every fingerprint, like the creature receivers.
namespace {
bool IsFinaleReceiverClass(std::string_view c) {
    return c == "hub4.potionpuzzlecontroler" || c == "hub5.bossquirrel" || c == "hub5.bossquirrelflip" ||
           c == "hpbase.triggerchangeactormesh" || c == "hpbase.destroytrigger";
}
}  // namespace
// The actors that version 0.1.4 kept in the event graph. Its saves of the first five levels carry
// a fingerprint of exactly these, so classes added since then must not change that one.
namespace {
bool IsRelease014Node(std::string_view name, MapEventNodeKind kind, bool has_event) {
    if (has_event) return true;
    switch (kind) {
        case MapEventNodeKind::trigger: case MapEventNodeKind::spell_trigger: case MapEventNodeKind::counter:
        case MapEventNodeKind::round_robin: case MapEventNodeKind::mover: case MapEventNodeKind::cutscene:
        case MapEventNodeKind::sound: case MapEventNodeKind::music: case MapEventNodeKind::checkpoint:
        case MapEventNodeKind::star: case MapEventNodeKind::stars_trigger: return true;
        default: break;
    }
    return name == "engine.dispatcher" || name == "hpbase.bossencountertrigger" || name == "tut1.flipbarrel" ||
        name == "tut1.tut1gnome" || name.starts_with("hprops.flipendovase") || name == "hprops.bronzecauldron" ||
        name == "hprops.bronzechest" || name == "hprops.ironchest" || name == "hprops.woodchest" ||
        name == "engine.triggerlight" || name == "hpbase.spawnthingy" || name == "hprops.padlock";
}
}  // namespace

bool MapEventGraph::Load(const wand::Hp1ActorVisualCensus& census, bool retail_dispatcher_delays) {
    if (census.status != wand::Hp1ProfileStatus::ok) return false;
    MapEventGraph graph;
    graph.fingerprint_ = 14695981039346656037ULL;
    graph.legacy_fingerprint_=graph.fingerprint_;
    // Baron maps admit the dungeon receivers below.
    const bool dungeon = std::ranges::any_of(census.actors, [](const wand::Hp1ActorVisual& a) {
        return Fold(a.qualified_class_name) == dungeonb::kDungeonMarkerClass;
    });
    graph.pre_particle_fingerprint_=graph.fingerprint_;
    graph.release_014_fingerprint_=graph.fingerprint_;
    for (const auto& actor : census.actors) {
        const auto name = Fold(actor.qualified_class_name);
        MapEventNode node;
        if (name == "engine.trigger" || name == "hpbase.warntrigger") node.kind = MapEventNodeKind::trigger;
        else if (name == "hpbase.spelltrigger") node.kind = MapEventNodeKind::spell_trigger;
        else if (name == "engine.dispatcher") node.kind = MapEventNodeKind::dispatcher;
        // Triggered by name only (bCollideActors=0); relays its Event, which
        // starts the Malfoy duel on the return map.
        // an Event-less one (Lev5_Snare SnareEncounter) is the
        // encounter-mode trigger itself: an actor receiver for SnareRoom.
        else if (name == "hpbase.bossencountertrigger" && !actor.event.empty()) node.kind = MapEventNodeKind::dispatcher;
        else if (name == "hpbase.bossencountertrigger") node.kind = MapEventNodeKind::actor;
        else if (name == "engine.particletrigger") node.kind = MapEventNodeKind::particle_trigger;
        else if (particle_fx::IsParticleFxClass(name)) node.kind = MapEventNodeKind::particle;
        else if (name == "hpbase.triggeredviewflash") node.kind = MapEventNodeKind::actor;
        else if (name == "engine.counter") node.kind = MapEventNodeKind::counter;
        else if (name == "engine.roundrobin") node.kind = MapEventNodeKind::round_robin;
        else if (IsMover(name)) node.kind = MapEventNodeKind::mover;
        else if (name == "hpbase.cutscene") node.kind = MapEventNodeKind::cutscene;
        else if (name == "engine.specialevent") node.kind = MapEventNodeKind::sound;
        else if (name == "engine.musicevent") node.kind = MapEventNodeKind::music;
        else if (name == "harrypotter.savepoint") node.kind = MapEventNodeKind::checkpoint;
        else if (name == "hprops.star") node.kind = MapEventNodeKind::star;
        else if (name == "hpbase.starstrigger") node.kind = MapEventNodeKind::stars_trigger;
        else if (name == "hpbase.triggerchangelevel") node.kind = MapEventNodeKind::change_level;
        // The report card popup is disabled in retail and the storybook
        // interlude is presentation only: both relay TriggerToSendWhenDone.
        else if (name == "hpmenu.triggerreportcard" || name == "harrypotter.triggergotostorybook")
            node.kind = MapEventNodeKind::dispatcher;
        else if (name == "tut1.flipbarrel" || name == "tut1.tut1gnome" ||
                 name.starts_with("hprops.flipendovase") || name == "hprops.bronzecauldron" ||
                 name == "hprops.bronzechest" || name == "hprops.ironchest" || name == "hprops.woodchest" || name == "hprops.goldchest" ||
                 name == "hog2.snail" || name == "hog2.doxie1" || name == "hpbase.reroutepatrolpointtrigger" ||
                 name == "engine.triggerlight" || name == "hpbase.spawnthingy" || name == "hprops.padlock" ||
                 // Gargoyle reveal receiver (quest_lumos_challenge.h).
                 // ParticleTrigger, LumosPlatform and TriggeredViewFlash keep the particle node kinds above.
                 name == "harrypotter.gargoyle" ||
                 // namespace creature_sys: Event-less Doxie1/VT2/FireCrab/encounter/ZoneInfo receive Tags.
                 creature_sys::IsTriggerReceiverClass(name) ||
                 // Tag receivers handled by sneak::Session (guard toggle, lure, cloak, beans).
                 name == "hub4.sneakfilch" || name == "hub4.sneaknorris" || name == "hub4.sneakbasestation" ||
                 name == "hub4.triggertogglehascloak" || name == "hub4.takeallbeanstrigger" ||
                 IsDungeonReceiver(name) ||
                 (dungeon && dungeonb::IsDungeonActorReceiverClass(name)) ||
                 // Only gargoyles become actor nodes; ParticleTrigger/TriggeredViewFlash stay world_fx's.
                 IsFinaleReceiverClass(name) ||
                 !actor.event.empty()) node.kind = MapEventNodeKind::actor;
        else continue;
        if (actor.actor_reference <= 0 || graph.nodes_.size() >= kMaximumNodes ||
            graph.by_reference_.contains(actor.actor_reference)) return false;
        node.actor_reference = actor.actor_reference;
        node.class_name = name;
        node.object_name = actor.object_name;
        const auto suffix = name.substr(name.find_last_of('.') + 1);
        node.tag = Fold(actor.tag.empty() ? suffix : actor.tag);
        // GradualTriggerToggle binds Tags[0] in BeginPlay, even when the
        // serialized Actor.Tag is empty or still the class default.
        if(name=="engine.gradualmover"&&Fold(actor.initial_state)=="gradualtriggertoggle"){
            const auto first=Fold(Text(actor,"Tags"));if(!first.empty()&&first!="none")node.tag=first;
        }
        node.event = Fold(actor.event);
        node.state = Fold(actor.initial_state);
        if (!ValidTag(node.tag) || !ValidTag(node.event)) return false;
        if (node.tag == "none") node.tag.clear();
        if (node.event == "none") node.event.clear();
        node.initial_active = Boolean(actor, "bInitiallyActive", true);
        if(node.kind==MapEventNodeKind::spell_trigger)
            node.initial_active=node.initial_active&&Boolean(actor,"bProjTarget",true);
        if (node.kind == MapEventNodeKind::cutscene) node.initial_active = Boolean(actor, "bCanPlay", true);
        node.active = node.initial_active;
        node.once = Boolean(actor, "bTriggerOnceOnly", false);
        node.retrigger_delay = std::clamp(Number(Property(actor, "ReTriggerDelay"), 0.0F), 0.0F, 3600.0F);
        node.touch_enabled = node.kind == MapEventNodeKind::trigger || node.kind == MapEventNodeKind::stars_trigger ||
            node.kind == MapEventNodeKind::checkpoint;
        // Travel classes extend Trigger and touch only through the authored
        // collision: every retail TriggerChangeLevel/GotoStoryBook serializes
        // bCollideActors=False (trigger-only), TriggerReportCard keeps the
        // Trigger default and its touch() fires ProcessTrigger (Inc_B, Lumos).
        if (node.kind == MapEventNodeKind::change_level || name == "hpmenu.triggerreportcard" ||
            name == "harrypotter.triggergotostorybook") node.touch_enabled = Boolean(actor, "bCollideActors", true);
        if (node.kind == MapEventNodeKind::cutscene) {
            node.once = Boolean(actor, "bPlayOnce", true);
            node.touch_enabled = Boolean(actor, "bTouchStarts", true);
            node.trigger_enabled = Boolean(actor, "bTriggerStarts", true);
        }
        // Engine only calls Touch on actors that collide. A Trigger or
        // CutScene serialized with bCollideActors=False fires from events only
        // (Lev3_Intro Trigger17/18 DADA1, Trigger5 enterFlip, Trigger2 SSFireD).
        if (actor.collide_actors_serialized && !actor.collide_actors) node.touch_enabled = false;
        if (node.kind == MapEventNodeKind::stars_trigger || node.kind == MapEventNodeKind::star ||
            node.kind == MapEventNodeKind::checkpoint) node.once = true;
        node.counter_initial = std::clamp(Bits(Property(actor, "NumToCount"), 2), 1U, 255U);
        node.remaining = node.counter_initial;
        node.average_stars = static_cast<std::int32_t>(std::min(Bits(Property(actor, "avgStarCount"), 6), 1024U));
        node.all_stars = static_cast<std::int32_t>(std::max(static_cast<std::uint32_t>(node.average_stars),
            std::min(Bits(Property(actor, "winnerStarCount"), 8), 1024U)));
        node.low_stars_event = Fold(Text(actor, "loserTrigger"));
        node.average_stars_event = Fold(Text(actor, "avgTrigger"));
        node.all_stars_event = Fold(Text(actor, "winnerTrigger"));
        node.asset_path = Asset(actor, node.kind == MapEventNodeKind::music ? "Song" : "Sound");
        // StoryBookIdx (int, default 0) for the story_book effect.
        if (name == "harrypotter.triggergotostorybook")
            node.asset_path = std::to_string(std::min(Bits(Property(actor, "StoryBookIdx"), 0), 255U));
        if (node.kind == MapEventNodeKind::change_level) {
            node.asset_path = QuestLevelStem(Text(actor, "NewMapName"));
            if (node.asset_path.empty() || node.asset_path == "none" || !ValidTag(node.asset_path)) return false;
        }
        node.silence = Boolean(actor, "bSilence", false);
        // Engine.RoundRobin: bLoop is absent from the class defaults (false).
        node.loop = node.kind == MapEventNodeKind::round_robin && Boolean(actor, "bLoop", false);
        if (node.kind == MapEventNodeKind::particle) {
            node.initial_active = node.active = Boolean(actor, "bEmit", true);
            node.initial_hidden = actor.hidden;
        }
        node.particle_instant = node.kind == MapEventNodeKind::particle_trigger && Boolean(actor, "bParticleInstant", false);
        const bool relay = name == "hpmenu.triggerreportcard" || name == "harrypotter.triggergotostorybook";
        if (relay) {
            if (const auto done = Fold(Text(actor, "TriggerToSendWhenDone")); !done.empty() && done != "none") {
                if (!ValidTag(done)) return false;
                node.outputs.emplace_back(done, 0.0F);
            }
        } else if (node.kind == MapEventNodeKind::dispatcher || node.kind == MapEventNodeKind::round_robin ||
                   node.kind == MapEventNodeKind::particle_trigger) {
            // Array indexes stay sparse (Inc_B Dispatcher4 uses 0, 2 and 4).
            double delay = 0;
            for (std::int64_t i = 0; i < 16; ++i) {
                const auto* p = Property(actor, "OutEvents", i == 0 ? -1 : i);
                const auto* d = Property(actor, "OutDelays", i == 0 ? -1 : i);
                const bool filled = p && p->text_value_serialized && !p->text_value.empty() && Fold(p->text_value) != "none";
                if (filled || !retail_dispatcher_delays) delay += std::clamp(Number(d, 0.0F), 0.0F, 3600.0F);
                if (filled) {
                    if (!ValidTag(p->text_value)) return false;
                    node.outputs.emplace_back(Fold(p->text_value), static_cast<float>(delay));
                } else if (node.kind == MapEventNodeKind::round_robin) break;  // A RoundRobin ends at its first empty slot.
            }
        }
        // Scoped to the class: plain Engine.Dispatchers with an Event but no
        // OutEvents stay inert on the released maps.
        if (name == "hpbase.bossencountertrigger" && node.outputs.empty() && !node.event.empty())
            node.outputs.emplace_back(node.event, 0.0F);
        const auto hash_actor=[&](std::uint64_t& hash,const std::string& tag){
            Hash(hash,std::to_string(actor.actor_reference));Hash(hash,actor.object_name);
            Hash(hash,actor.qualified_class_name);Hash(hash,tag);Hash(hash,node.event);
            for(const auto& property:actor.serialized_properties){
                Hash(hash,property.name);Hash(hash,std::to_string(property.array_index));
                // Emote structs are decoded into text_value; older builds left it empty, so hash it empty to keep
                // saves restoring.
                Hash(hash,property.emote?std::string{}:property.text_value);Hash(hash,property.boolean_value?"1":"0");
                for(const auto byte:property.value){hash^=byte;hash*=1099511628211ULL;}
            }
        };
        if (IsRelease014Node(name, node.kind, !node.event.empty())) {
            // That version did not know GradualTriggerToggle's Tags[0].
            auto tag = Fold(actor.tag.empty() ? suffix : actor.tag);
            hash_actor(graph.release_014_fingerprint_, tag == "none" ? std::string{} : tag);
        }
        // Travel relays were omitted before the campaign table. Unless the old
        // Event catch-all already kept them, every fingerprint skips them, so
        // existing saves (Lev_Tut2 places TriggerChangeLevel0) keep restoring.
        const bool travel_node = node.kind == MapEventNodeKind::change_level || relay;
        // Receivers added by the particle/flash system.
        const bool particle_receiver=(name=="engine.particletrigger"||name=="hpbase.triggeredviewflash"||
            particle_fx::IsParticleFxClass(name))&&actor.event.empty();
        // Gargoyles are receivers added after the release saves too.
        const bool lumos_receiver=name=="harrypotter.gargoyle"&&actor.event.empty();
        // Event-less receiver classes stay out of every fingerprint so saves written before the creatures
        // existed still restore. name!="hog2.doxie1": it was already a node on map 6 (Lev2_Inc_A) and
        // keeps its hash, so old map-6 saves restore (TestOwnedEarlyMap6Save test).
        const bool creature_receiver=(creature_sys::IsTriggerReceiverClass(name)||
            IsFinaleReceiverClass(name))&&actor.event.empty()&&name!="hog2.doxie1";  // finale receivers likewise
        if ((!travel_node || !actor.event.empty()) && !creature_receiver) {
            hash_actor(graph.fingerprint_,node.tag);
            if(!particle_receiver&&!lumos_receiver)hash_actor(graph.pre_particle_fingerprint_,node.tag);
            // These formerly omitted receivers add no serialized state to an old save.
            if(!((name=="hpbase.spawnthingy"||name=="hprops.padlock"||IsDungeonReceiver(name))&&actor.event.empty())&&!particle_receiver&&!lumos_receiver)
                hash_actor(graph.legacy_fingerprint_,node.tag);
        }
        // HProps.FlipendoVaseBronze (and Green/Ming, which extend it)
        // breaks on Trigger or Flipendo and destroys itself without calling
        // TriggerEvent, so its Event never fires in retail. Lev4_Sneak's tower
        // vases author tower_leftvase_base / tower_rightvase_base; forwarding
        // them on a break would lure Filch7. Cleared after hashing, so save fingerprints are unchanged.
        if (name.starts_with("hprops.flipendovase")) node.event.clear();
        // GradualMover.BeginPlay runs `Tag = Tags[0]` whatever the state is: the potion
        // room door of Lev5_Final (TriggerToggle, Tag door) answers to potionsroomdoor only.
        // After hashing too: saves of that map keep restoring.
        if (name == "engine.gradualmover")
            if (const auto first = Fold(Text(actor, "Tags")); !first.empty() && first != "none" && ValidTag(first)) node.tag = first;
        const auto index = graph.nodes_.size();
        graph.by_reference_[node.actor_reference] = index;
        if (!node.tag.empty()) graph.by_tag_[node.tag].push_back(index);
        graph.nodes_.push_back(std::move(node));
    }
    graph.story_book_interludes_ = story_book_interludes_;  // a setting, not map state.
    *this = std::move(graph);
    return true;
}

const MapEventNode* MapEventGraph::Find(std::int32_t reference) const {
    const auto found = by_reference_.find(reference);
    return found == by_reference_.end() ? nullptr : &nodes_[found->second];
}

bool MapEventGraph::Queue(std::string_view tag, double due) {
    if (tag.empty() || Fold(tag) == "none") return true;
    if (!healthy_ || !ValidTag(tag) || !std::isfinite(due) || pending_.size() >= kMaximumPending) {
        healthy_ = false;
        return false;
    }
    pending_.push_back({due, order_++, Fold(tag)});
    return true;
}

// Developer trace helpers (see MapEventTraceStep).
namespace {
const char* EffectName(MapEventKind kind) {
    switch (kind) {
    case MapEventKind::mover_trigger: return "mover_trigger";
    case MapEventKind::cutscene_start: return "cutscene_start";
    case MapEventKind::sound: return "sound";
    case MapEventKind::music: return "music";
    case MapEventKind::actor_trigger: return "actor_trigger";
    case MapEventKind::actor_spell: return "actor_spell";
    case MapEventKind::checkpoint: return "checkpoint";
    case MapEventKind::star_collected: return "star_collected";
    case MapEventKind::level_travel: return "level_travel";
    case MapEventKind::story_book: return "story_book";
    case MapEventKind::stars_award: return "stars_award";
    case MapEventKind::warning: return "warning";
    }
    return "unknown";
}
void Trace(const char* op, const char* result, const MapEventNode* node, std::string_view tag = {}) {
    if (map_event_trace_sink) map_event_trace_sink({op, result, node, std::string(tag)});
}
// BossEncounterTrigger.Trigger wakes the bosses named by its Event itself
// and never asks bInitiallyActive (only a touch does): Lev5_Final ships the
// Voldemort trigger inactive and starts the fight from CutScene1.
bool Armed(const MapEventNode& node, bool touch, bool spell) {
    return node.active || (!touch && !spell && node.class_name == "hpbase.bossencountertrigger");
}
const char* ActivateResult(const MapEventNode& node, bool touch, bool spell, double clock) {
    if (touch && !node.touch_enabled) return "IGNORED_TOUCH_DISABLED";
    if (!touch && !spell && !node.trigger_enabled) return "IGNORED_TRIGGER_DISABLED";
    if (!touch && !spell && (node.kind == MapEventNodeKind::trigger || node.kind == MapEventNodeKind::spell_trigger))
        return node.state.starts_with("othertrigger") ? "SWITCHED_BY_OTHER_TRIGGER" : "IGNORED_TOUCH_ONLY";
    if (!Armed(node, touch, spell)) return "IGNORED_INACTIVE";
    if (node.consumed) return "IGNORED_ALREADY_USED";
    if (clock < node.ready_at) return "IGNORED_RETRIGGER_DELAY";
    if (node.kind == MapEventNodeKind::counter && node.remaining > 1) return "COUNTED_NOT_YET_DONE";
    return "FIRED";
}
}  // namespace

bool MapEventGraph::Emit(MapEventKind kind, const MapEventNode& node, bool enabled) {
    Trace("EFFECT", EffectName(kind), &node);
    if (effects_.size() >= kMaximumEffects) { healthy_ = false; return false; }
    effects_.push_back({kind, node.actor_reference, node.tag, node.asset_path, enabled});
    return true;
}

bool MapEventGraph::Activate(std::size_t index, bool touch, bool spell) {
    auto& node = nodes_[index];
    if (map_event_trace_sink) Trace(touch ? "TOUCH" : spell ? "SPELL" : "TRIGGER", ActivateResult(node, touch, spell, clock_), &node);
    if (touch && !node.touch_enabled) return true;
    if (!touch && !spell && !node.trigger_enabled) return true;
    // WarnTrigger.Trigger calls Touch(Other), and Touch only shows the popup (no
    // Event, and disable('Touch') never stops this call). Harry's own contact is world audio's.
    if (!touch && !spell && node.class_name == "hpbase.warntrigger") return Emit(MapEventKind::warning, node);
    if (!touch && !spell && (node.kind == MapEventNodeKind::trigger || node.kind == MapEventNodeKind::spell_trigger)) {
        if (node.state == "othertriggertoggles") node.active = !node.active;
        else if (node.state == "othertriggerturnson") node.active = true;
        else if (node.state == "othertriggerturnsoff") node.active = false;
        // Events change contact eligibility; they never simulate a player touch.
        return true;
    }
    if (!Armed(node, touch, spell) || node.consumed || clock_ < node.ready_at) return true;
    if (node.kind == MapEventNodeKind::counter) {
        if (node.remaining > 0) --node.remaining;
        if (node.remaining != 0) return true;
        node.consumed = true;
        return Queue(node.event, clock_);
    }
    if (node.once) node.consumed = true;
    node.ready_at = clock_ + node.retrigger_delay;
    switch (node.kind) {
    case MapEventNodeKind::trigger:
    case MapEventNodeKind::spell_trigger:
        return Queue(node.event, clock_);
    case MapEventNodeKind::dispatcher:
        // An event-less BossEncounterTrigger (Lev5_fluffy)
        // starts the encounter on the first baseBoss itself; report it so the
        // level runtime can run StartBossEncounter. Relaying ones are unchanged.
        if (node.class_name == "hpbase.bossencountertrigger" && node.event.empty())
            return Emit(MapEventKind::actor_trigger, node);
        // hold the relay while the story book is shown.
        if (story_book_interludes_ && node.class_name == "harrypotter.triggergotostorybook")
            return Emit(MapEventKind::story_book, node);
        for (const auto& [tag, delay] : node.outputs) if (!Queue(tag, clock_ + delay)) return false;
        return true;
    case MapEventNodeKind::round_robin:
        // A spent non-looping robin keeps its index past the last event and
        // ignores further triggers, as Engine.RoundRobin does.
        if (node.round_index >= node.outputs.size()) return true;
        {
            const auto& output = node.outputs[node.round_index];
            if (++node.round_index >= node.outputs.size() && node.loop) node.round_index = 0;
            return Queue(output.first, clock_);
        }
    case MapEventNodeKind::mover:
        node.awaiting_signal = true;
        return Emit(MapEventKind::mover_trigger, node);
    case MapEventNodeKind::cutscene:
        return Emit(MapEventKind::cutscene_start, node);
    case MapEventNodeKind::sound:
        return Emit(MapEventKind::sound, node);
    case MapEventNodeKind::music:
        return Emit(MapEventKind::music, node, !node.silence);
    case MapEventNodeKind::actor:
        // TriggerLight ramps are rebuilt from these after a restore.
        if (node.class_name == "engine.triggerlight") { node.triggered = true; node.parity = !node.parity; }
        return Emit(MapEventKind::actor_trigger, node);
    case MapEventNodeKind::particle_trigger: {
        // Dispatch state disables Trigger until the last OutDelay has elapsed.
        float last = 0;
        const auto prefix = node.particle_instant ? kParticleHidePrefix : kParticleEmitPrefix;
        for (const auto& [tag, delay] : node.outputs) {
            if (!Queue(std::string(prefix) + tag, clock_ + delay)) return false;
            last = std::max(last, delay);
        }
        node.ready_at = std::max(node.ready_at, clock_ + last);
        return true;
    }
    case MapEventNodeKind::particle:
        return true;  // Engine.ParticleFX has no Trigger(); only ParticleTrigger toggles it.
    case MapEventNodeKind::checkpoint:
        return Emit(MapEventKind::checkpoint, node);
    case MapEventNodeKind::change_level:
        return Emit(MapEventKind::level_travel, node);
    case MapEventNodeKind::stars_trigger: {
        const auto total = stars_ + carried_stars_;
        if (!Emit(MapEventKind::stars_award, node)) return false;
        return Queue(total >= static_cast<std::uint32_t>(node.all_stars) ? node.all_stars_event :
            total >= static_cast<std::uint32_t>(node.average_stars) ? node.average_stars_event : node.low_stars_event, clock_);
    }
    case MapEventNodeKind::star:
    case MapEventNodeKind::counter:
        return true;
    }
    return true;
}

bool MapEventGraph::Pump() {
    std::size_t work = 0;
    while (healthy_) {
        const auto first = std::ranges::min_element(pending_, [](const Pending& a, const Pending& b) {
            return a.due < b.due || (a.due == b.due && a.order < b.order);
        });
        if (first == pending_.end() || first->due > clock_ + 0.000001) break;
        const auto tag = first->tag;
        pending_.erase(first);
        if (++work > kMaximumWork) { healthy_ = false; break; }
        if (tag.starts_with(kParticleEmitPrefix) || tag.starts_with(kParticleHidePrefix)) {
            const bool hide = tag.starts_with(kParticleHidePrefix);
            const auto target = by_tag_.find(std::string_view(tag).substr(kParticleEmitPrefix.size()));
            if (target == by_tag_.end()) continue;
            for (const auto index : target->second) {
                auto& node = nodes_[index];
                if (node.kind != MapEventNodeKind::particle) continue;
                if (hide) node.parity = !node.parity;
                else node.active = !node.active;
                if (++work > kMaximumWork ||
                    !Emit(MapEventKind::actor_trigger, node, node.active && node.initial_hidden == node.parity)) {
                    healthy_ = false;
                    break;
                }
            }
            continue;
        }
        const auto found = by_tag_.find(tag);
        if (found == by_tag_.end()) { Trace("QUEUE", "NO_RECEIVER", nullptr, tag); continue; }
        for (const auto index : found->second) {
            if (++work > kMaximumWork || !Activate(index, false)) { healthy_ = false; break; }
        }
    }
    if (!healthy_) pending_.clear();
    return healthy_;
}

bool MapEventGraph::Dispatch(std::string_view tag) {
    Trace("DISPATCH", "QUEUED", nullptr, tag);
    return Queue(tag, clock_) && Pump();
}

// story-book interlude completion.
bool MapEventGraph::CompleteStoryBook(std::int32_t reference) {
    const auto found = by_reference_.find(reference);
    if (!healthy_ || found == by_reference_.end()) return false;
    const auto& node = nodes_[found->second];
    if (node.class_name != "harrypotter.triggergotostorybook") return false;
    if (node.asset_path == "16") return true;  // FEBook.DoStoryBookInterlude(16) -> EndGame drops EventWhenDone.
    for (const auto& [tag, delay] : node.outputs) if (!Queue(tag, clock_ + delay)) return false;
    return Pump();
}

bool MapEventGraph::Touch(std::int32_t reference) {
    const auto found = by_reference_.find(reference);
    if (!healthy_ || found == by_reference_.end()) return false;
    return Activate(found->second, true) && Pump();
}

bool MapEventGraph::Spell(std::int32_t reference) {
    const auto found = by_reference_.find(reference);
    if (!healthy_ || found == by_reference_.end()) return false;
    auto& node = nodes_[found->second];
    if (!node.active || node.consumed) {
        Trace("SPELL", node.active ? "IGNORED_ALREADY_USED" : "IGNORED_INACTIVE", &node);
        return false;
    }
    if (node.kind == MapEventNodeKind::spell_trigger) return Activate(found->second, false, true) && Pump();
    if (node.kind == MapEventNodeKind::mover && (node.class_name == "engine.gridmover" || node.class_name == "engine.gridmover2"))
        return Activate(found->second, false) && Pump();
    if (node.kind != MapEventNodeKind::actor) return false;
    return Emit(MapEventKind::actor_spell, node);
}

bool MapEventGraph::Signal(std::int32_t reference) {
    const auto found = by_reference_.find(reference);
    if (!healthy_ || found == by_reference_.end()) return false;
    auto& node = nodes_[found->second];
    if (node.kind == MapEventNodeKind::mover) {
        if (!node.awaiting_signal) return false;
        node.awaiting_signal = false;
    } else {
        if (node.signaled) return false;
        node.signaled = true;
    }
    Trace("SIGNAL", "FIRED", &node);
    return Queue(node.event, clock_) && Pump();
}

bool MapEventGraph::CollectStar(std::int32_t reference) {
    const auto found = by_reference_.find(reference);
    if (!healthy_ || found == by_reference_.end()) return false;
    auto& node = nodes_[found->second];
    if (node.kind != MapEventNodeKind::star || node.consumed || !node.active) return false;
    node.consumed = true;
    ++stars_;
    return Emit(MapEventKind::star_collected, node) && Queue(node.event, clock_) && Pump();
}

bool MapEventGraph::Advance(float seconds) {
    if (!healthy_ || !std::isfinite(seconds) || seconds < 0 || seconds > 3600) return false;
    clock_ += seconds;
    return Pump();
}

std::vector<MapEventEffect> MapEventGraph::DrainEffects() {
    auto result = std::move(effects_);
    effects_.clear();
    return result;
}

std::string MapEventGraph::Serialize() const {
    if (!healthy_) return {};
    std::ostringstream body;
    body.imbue(std::locale::classic());
    body << std::setprecision(17);
    std::size_t changes = 0;
    for (const auto& node : nodes_) {
        if (node.active == node.initial_active && !node.consumed && !node.signaled && !node.awaiting_signal &&
            node.remaining == node.counter_initial && node.round_index == 0 && node.ready_at <= clock_ &&
            !node.triggered && !node.parity) continue;
        const unsigned flags = (node.active ? 1U : 0U) | (node.consumed ? 2U : 0U) |
            (node.signaled ? 4U : 0U) | (node.awaiting_signal ? 8U : 0U) |
            (node.triggered ? 16U : 0U) | (node.parity ? 32U : 0U);  // bits 16/32
        body << ' ' << node.actor_reference << ' ' << flags << ' ' << node.remaining << ' ' << node.round_index << ' '
             << std::max(0.0, node.ready_at - clock_);
        ++changes;
    }
    auto pending = pending_;
    std::ranges::sort(pending, [](const Pending& a, const Pending& b) {
        return a.due < b.due || (a.due == b.due && a.order < b.order);
    });
    body << ' ' << pending.size();
    for (const auto& item : pending) body << ' ' << std::max(0.0, item.due - clock_) << ' ' << std::quoted(item.tag);
    body << ' ' << effects_.size();
    for (const auto& effect : effects_) body << ' ' << static_cast<unsigned>(effect.kind) << ' '
        << effect.actor_reference << ' ' << effect.enabled;
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << "ME2 " << fingerprint_ << ' ' << stars_ << ' ' << changes << body.str();
    auto result = output.str();
    return result.size() <= kMaximumSaveBytes ? result : std::string{};
}

bool MapEventGraph::Restore(std::string_view state) {
    if (state.empty() || state.size() > kMaximumSaveBytes) return false;
    std::istringstream input{std::string(state)};
    input.imbue(std::locale::classic());
    std::string magic;
    std::uint64_t fingerprint = 0;
    std::uint32_t stars = 0;
    std::size_t changes = 0, pending_count = 0;
    if (!(input >> magic >> fingerprint >> stars >> changes) || (magic != "ME1" && magic != "ME2") ||
        (fingerprint != fingerprint_ && fingerprint != legacy_fingerprint_ &&
         fingerprint != pre_particle_fingerprint_ && fingerprint != release_014_fingerprint_) ||
        changes > nodes_.size() || stars > nodes_.size()) return false;
    auto nodes = nodes_;
    for (auto& node : nodes) {
        node.active = node.initial_active;
        node.consumed = node.signaled = node.awaiting_signal = false;
        node.triggered = node.parity = false;
        node.remaining = node.counter_initial;
        node.round_index = 0;
        node.ready_at = 0;
    }
    std::set<std::int32_t> unique;
    for (std::size_t i = 0; i < changes; ++i) {
        std::int32_t reference = 0;
        unsigned flags = 0;
        std::uint32_t remaining = 0, round = 0;
        double delay = 0;
        if (!(input >> reference >> flags >> remaining >> round >> delay) || flags > 63 ||
            !std::isfinite(delay) || delay < 0 || delay > 3600 || !unique.insert(reference).second) return false;
        const auto found = by_reference_.find(reference);
        if (found == by_reference_.end()) return false;
        auto& node = nodes[found->second];
        if (remaining > node.counter_initial || round > node.outputs.size()) return false;
        node.active = (flags & 1U) != 0;
        node.consumed = (flags & 2U) != 0;
        node.signaled = (flags & 4U) != 0;
        node.awaiting_signal = (flags & 8U) != 0;
        node.triggered = (flags & 16U) != 0;
        node.parity = (flags & 32U) != 0;
        node.remaining = remaining;
        node.round_index = round;
        node.ready_at = delay;
    }
    const auto collected = std::ranges::count_if(nodes, [](const MapEventNode& node) {
        return node.kind == MapEventNodeKind::star && node.consumed;
    });
    if (stars != static_cast<std::uint32_t>(collected)) return false;
    if (!(input >> pending_count) || pending_count > kMaximumPending) return false;
    std::vector<Pending> pending;
    for (std::size_t i = 0; i < pending_count; ++i) {
        Pending item;
        if (!(input >> item.due >> std::quoted(item.tag)) || !std::isfinite(item.due) ||
            item.due < 0 || item.due > 57600 || item.tag.empty() || !ValidTag(item.tag)) return false;
        item.tag = Fold(item.tag);
        item.order = static_cast<std::uint64_t>(i);
        pending.push_back(std::move(item));
    }
    std::vector<MapEventEffect> effects;
    if (magic == "ME2") {
        std::size_t count = 0;
        if (!(input >> count) || count > kMaximumEffects) return false;
        for (std::size_t i = 0; i < count; ++i) {
            unsigned kind = 0, enabled = 0;
            std::int32_t reference = 0;
            if (!(input >> kind >> reference >> enabled) || kind > static_cast<unsigned>(MapEventKind::warning) ||  enabled > 1) return false;
            const auto found = by_reference_.find(reference);
            if (found == by_reference_.end()) return false;
            const auto& node = nodes[found->second];
            const auto type = static_cast<MapEventKind>(kind);
            bool compatible = false;
            switch (type) {
            case MapEventKind::mover_trigger: compatible = node.kind == MapEventNodeKind::mover; break;
            case MapEventKind::cutscene_start: compatible = node.kind == MapEventNodeKind::cutscene; break;
            case MapEventKind::sound: compatible = node.kind == MapEventNodeKind::sound; break;
            case MapEventKind::music: compatible = node.kind == MapEventNodeKind::music; break;
            case MapEventKind::actor_trigger:
            case MapEventKind::actor_spell: compatible = node.kind == MapEventNodeKind::actor ||
                (type == MapEventKind::actor_trigger && node.kind == MapEventNodeKind::particle); break;
            case MapEventKind::checkpoint: compatible = node.kind == MapEventNodeKind::checkpoint; break;
            case MapEventKind::star_collected: compatible = node.kind == MapEventNodeKind::star && node.consumed; break;
            case MapEventKind::level_travel: compatible = node.kind == MapEventNodeKind::change_level; break;
            case MapEventKind::story_book: compatible = node.class_name == "harrypotter.triggergotostorybook"; break;
            case MapEventKind::stars_award: compatible = node.kind == MapEventNodeKind::stars_trigger && node.consumed; break;
            case MapEventKind::warning: compatible = node.class_name == "hpbase.warntrigger"; break;
            }
            if (!compatible || (enabled == 0 && type != MapEventKind::music && node.kind != MapEventNodeKind::particle)) return false;
            effects.push_back({type, reference, node.tag, node.asset_path, enabled != 0});
        }
    }
    input >> std::ws;
    if (!input.eof()) return false;
    nodes_ = std::move(nodes);
    pending_ = std::move(pending);
    effects_ = std::move(effects);
    order_ = static_cast<std::uint64_t>(pending_count);
    clock_ = 0;
    stars_ = stars;
    healthy_ = true;
    return true;
}

}  // namespace hpvr::quest
