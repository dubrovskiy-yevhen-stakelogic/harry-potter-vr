#include "hpvr/quest_lumos_challenge.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <deque>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>

namespace hpvr::quest::lumos_challenge {
namespace {
constexpr std::size_t kMaximumActors = 16384;
constexpr std::size_t kMaximumSteps = 256;
constexpr std::size_t kMaximumWork = 4096;
constexpr std::size_t kMaximumKeys = 16;
constexpr std::size_t kMaximumSaveBytes = 8192;

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    while (!result.empty() && (result.back() == ' ' || result.back() == '\t' || result.back() == '\r')) result.pop_back();
    if (result == "none") result.clear();
    return result;
}
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor,
                                           std::string_view name, std::int64_t index = -1) {
    const auto folded = Fold(name);
    for (const auto& p : actor.serialized_properties)
        if (p.array_index == index && Fold(p.name) == folded) return &p;
    return nullptr;
}
std::uint32_t Bits(const wand::Hp1ClassDefaultProperty* p, std::uint32_t fallback) {
    if (!p || p->value.empty()) return fallback;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() < 4) return fallback;
    return std::uint32_t(p->value[0]) | (std::uint32_t(p->value[1]) << 8U) |
        (std::uint32_t(p->value[2]) << 16U) | (std::uint32_t(p->value[3]) << 24U);
}
float Finite(float value, float fallback) { return std::isfinite(value) ? value : fallback; }
// Float, or the base of an 8-byte FloatParams (Base, Rand) struct.
float Number(const wand::Hp1ClassDefaultProperty* p, float fallback) {
    if (!p || (p->value.size() != 4 && p->value.size() != 8)) return fallback;
    return Finite(std::bit_cast<float>(Bits(p, 0)), fallback);
}
// UE1 property type 2 is an int, 4 a float. HP serializes ZoneInfo.DamagePerSec
// as an int; accept either so a float-typed build reads the same value.
float IntegerOrNumber(const wand::Hp1ClassDefaultProperty* p, float fallback) {
    if (!p || p->value.size() != 4) return fallback;
    if (p->kind == 2) return static_cast<float>(static_cast<std::int32_t>(Bits(p, 0)));
    return Number(p, fallback);
}
bool Boolean(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Property(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
std::string Text(const wand::Hp1ClassDefaultProperty* p) {
    if (!p) return {};
    if (p->text_value_serialized) return p->text_value;
    if (!p->object_path.empty()) return p->object_path.back();
    return {};
}
std::string Text(const wand::Hp1ActorVisual& actor, std::string_view name, std::int64_t index = -1) {
    return Text(Property(actor, name, index));
}
Vec3 Location(const wand::Hp1ActorVisual& actor) {
    return {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
}
Vec3 Vector(const wand::Hp1ClassDefaultProperty* p) {
    if (!p || p->value.size() != 12) return {};
    Vec3 result{};
    for (unsigned i = 0; i < 3; ++i) {
        std::uint32_t bits = 0;
        for (unsigned b = 0; b < 4; ++b) bits |= std::uint32_t(p->value[i * 4 + b]) << (8U * b);
        result[i] = Finite(std::bit_cast<float>(bits), 0.0F);
    }
    return result;
}
std::vector<std::pair<std::string, float>> Outputs(const wand::Hp1ActorVisual& actor) {
    std::vector<std::pair<std::string, float>> outputs;
    double delay = 0;
    for (std::int64_t i = 0; i < 16; ++i) {
        delay += std::clamp(Number(Property(actor, "OutDelays", i == 0 ? -1 : i), 0.0F), 0.0F, 3600.0F);
        const auto tag = Fold(Text(actor, "OutEvents", i == 0 ? -1 : i));
        if (!tag.empty()) outputs.emplace_back(tag, static_cast<float>(delay));
    }
    return outputs;
}
// "trigger GargoyleLooperCut" lines from every CastNScript array.
std::vector<std::string> ScriptTriggers(const wand::Hp1ActorVisual& actor) {
    std::vector<std::string> result;
    for (const auto& p : actor.serialized_properties) {
        const auto name = Fold(p.name);
        if (!p.text_value_serialized || !name.starts_with("cast") || !name.ends_with("script")) continue;
        std::istringstream line(p.text_value);
        std::string verb, target;
        if (!(line >> verb >> target) || Fold(verb) != "trigger") continue;
        const auto tag = Fold(target);
        if (!tag.empty() && std::ranges::find(result, tag) == result.end()) result.push_back(tag);
    }
    return result;
}
std::string Stem(std::string_view name) {
    auto stem = Fold(name);
    if (const auto slash = stem.find_last_of("/\\"); slash != std::string::npos) stem.erase(0, slash + 1);
    if (stem.size() > 4 && stem.ends_with(".unr")) stem.resize(stem.size() - 4);
    return stem;
}
bool IsMover(std::string_view name) {
    return name == "engine.mover" || name == "engine.loopmover" || name == "engine.attachmover" ||
        name == "engine.gradualmover" || name == "engine.gridmover" || name == "engine.assertmover" ||
        name == "engine.mixmover";
}
bool IsEmitter(std::string_view name) { return name.starts_with("hpparticle."); }
}  // namespace

SpellType DecodeSpellType(std::uint8_t value) {
    switch (value) {
    case 0: return SpellType::none;
    case 1: return SpellType::alohomora;
    case 2: return SpellType::incendio;
    case 3: return SpellType::locomotor_wibbly;
    case 4: return SpellType::lumos;
    case 5: return SpellType::nox;
    case 7: return SpellType::wingardium;
    case 13: return SpellType::flipendo;
    default: return SpellType::unknown;
    }
}

std::string_view SpellClassName(SpellType spell) {
    switch (spell) {
    case SpellType::alohomora: return "spellaloho";
    case SpellType::incendio: return "spellincendio";
    case SpellType::lumos: return "spelllumas";
    case SpellType::wingardium: return "spelllev";
    case SpellType::flipendo: return "spellflip";
    default: return {};
    }
}

const MoverInfo* Layout::FindMover(std::int32_t reference) const {
    const auto found = std::ranges::find(movers, reference, &MoverInfo::reference);
    return found == movers.end() ? nullptr : &*found;
}
const EmitterInfo* Layout::FindEmitter(std::int32_t reference) const {
    const auto found = std::ranges::find(emitters, reference, &EmitterInfo::reference);
    return found == emitters.end() ? nullptr : &*found;
}
const SpellTriggerInfo* Layout::FindSpellTrigger(std::int32_t reference) const {
    const auto found = std::ranges::find(spell_triggers, reference, &SpellTriggerInfo::reference);
    return found == spell_triggers.end() ? nullptr : &*found;
}
std::vector<std::int32_t> Layout::PlatformMovers() const {
    std::vector<std::int32_t> result;
    for (const auto& mover : movers)
        if (std::ranges::any_of(mover.riders, [&](std::int32_t rider) {
                const auto* emitter = FindEmitter(rider);
                return emitter && emitter->class_name == "hpparticle.lumosplatform";
            })) result.push_back(mover.reference);
    return result;
}

Layout BuildLayout(const wand::Hp1ActorVisualCensus& census) {
    Layout layout;
    if (census.status != wand::Hp1ProfileStatus::ok) { layout.error = "census not ok"; return layout; }
    if (census.actors.size() > kMaximumActors) { layout.error = "too many actors"; return layout; }

    struct Entry { std::int32_t reference; RevealReceiver receiver; };
    std::map<std::string, std::vector<Entry>, std::less<>> by_tag;
    std::map<std::int32_t, std::vector<std::pair<std::string, float>>> relay_outputs;
    std::map<std::int32_t, std::vector<std::string>> cutscene_triggers;
    std::map<std::int32_t, Vec3> locations;
    std::map<std::string, std::vector<std::int32_t>, std::less<>> actors_by_tag;
    std::set<std::int32_t> references;

    for (const auto& actor : census.actors) {
        if (actor.actor_reference <= 0 || !references.insert(actor.actor_reference).second) {
            layout.error = "invalid or duplicate actor reference";
            return layout;
        }
        const auto name = Fold(actor.qualified_class_name);
        const auto tag = Fold(actor.tag);
        const auto event = Fold(actor.event);
        const auto ref = actor.actor_reference;
        locations[ref] = Location(actor);
        if (!tag.empty()) actors_by_tag[tag].push_back(ref);
        RevealReceiver receiver = RevealReceiver::other;
        bool graph_receiver = false;

        if (name == "hpbase.spelltrigger") {
            SpellTriggerInfo info;
            info.reference = ref; info.name = actor.object_name; info.event = event;
            const auto* spell = Property(actor, "eVulnerableToSpell");
            info.spell = spell && spell->value.size() == 1 ? DecodeSpellType(spell->value[0]) : SpellType::none;
            info.spell_class = std::string(SpellClassName(info.spell));
            info.serialized_spell_name = Fold(Text(actor, "spellName"));
            info.location = Location(actor);
            info.directional = Boolean(actor, "bDirectional", false);
            info.once = Boolean(actor, "bTriggerOnceOnly", false);
            layout.spell_triggers.push_back(std::move(info));
        } else if (name == "engine.triggerlight") {
            TriggerLightInfo info;
            info.reference = ref; info.name = actor.object_name; info.tag = tag;
            info.state = Fold(actor.initial_state);
            info.change_time = std::clamp(Number(Property(actor, "ChangeTime"), 0.0F), 0.0F, 60.0F);
            info.brightness = actor.light_brightness; info.hue = actor.light_hue;
            info.saturation = actor.light_saturation; info.radius = actor.light_radius;
            info.initially_on = Boolean(actor, "bInitiallyOn", false);
            info.location = Location(actor);
            layout.lights.push_back(std::move(info));
            receiver = RevealReceiver::light; graph_receiver = true;
        } else if (name == "harrypotter.gargoyle") {
            layout.gargoyles.push_back({ref, actor.object_name, tag, Location(actor)});
            receiver = RevealReceiver::gargoyle; graph_receiver = true;
        } else if (name == "hpbase.triggeredviewflash") {
            layout.flashes.push_back({ref, actor.object_name, tag, Location(actor)});
            receiver = RevealReceiver::flash; graph_receiver = true;
        } else if (IsEmitter(name)) {
            EmitterInfo info;
            info.reference = ref; info.name = actor.object_name; info.class_name = name; info.tag = tag;
            info.location = Location(actor);
            info.initially_emitting = Boolean(actor, "bEmit", true);
            info.particles_per_second = std::max(0.0F, Number(Property(actor, "ParticlesPerSec"), 0.0F));
            layout.emitters.push_back(std::move(info));
            receiver = RevealReceiver::emitter; graph_receiver = true;
        } else if (IsMover(name)) {
            MoverInfo info;
            info.reference = ref; info.name = actor.object_name; info.class_name = name; info.tag = tag;
            info.attach_tag = Fold(Text(actor, "AttachTag"));
            info.state = Fold(actor.initial_state);
            info.location = Location(actor);
            info.move_time = std::clamp(Number(Property(actor, "MoveTime"), 1.0F), 0.0F, 600.0F);
            info.delay_time = std::clamp(Number(Property(actor, "DelayTime"), 0.0F), 0.0F, 600.0F);
            info.stay_open_time = std::clamp(Number(Property(actor, "StayOpenTime"), 4.0F), 0.0F, 3600.0F);
            info.num_keys = std::clamp<unsigned>(Bits(Property(actor, "NumKeys"), 2), 1U, kMaximumKeys);
            for (unsigned k = 0; k < info.num_keys; ++k)
                info.key_offsets.push_back(Vector(Property(actor, "KeyPos", k == 0 ? -1 : k)));
            info.once = Boolean(actor, "bTriggerOnceOnly", false);
            info.looping = name == "engine.loopmover";
            if (const auto* brush = Property(actor, "Brush"); brush && brush->object_reference_serialized)
                info.brush_model = brush->object_reference;
            layout.movers.push_back(std::move(info));
            receiver = RevealReceiver::mover; graph_receiver = true;
        } else if (name == "engine.particletrigger" || name == "engine.dispatcher") {
            auto outputs = Outputs(actor);
            if (name == "engine.particletrigger") layout.particle_triggers.push_back({ref, actor.object_name, tag, outputs});
            relay_outputs[ref] = std::move(outputs);
            receiver = RevealReceiver::dispatcher; graph_receiver = true;
        } else if (name == "engine.zoneinfo") {
            if (Boolean(actor, "bPainZone", false))
                layout.pain_zones.push_back({ref, actor.object_name, Location(actor),
                    std::clamp(IntegerOrNumber(Property(actor, "DamagePerSec"), 0.0F), 0.0F, 100000.0F)});
        } else if (name == "harrypotter.savepoint") {
            layout.savepoints.push_back({ref, actor.object_name, Location(actor)});
        } else if (name == "hpbase.starstrigger") {
            auto& stars = layout.stars;
            stars.reference = ref;
            stars.low_event = Fold(Text(actor, "loserTrigger"));
            stars.average_event = Fold(Text(actor, "avgTrigger"));
            stars.all_event = Fold(Text(actor, "winnerTrigger"));
            stars.average_stars = std::min(Bits(Property(actor, "avgStarCount"), 6), 1024U);
            stars.all_stars = std::max(stars.average_stars, std::min(Bits(Property(actor, "winnerStarCount"), 8), 1024U));
            stars.location = Location(actor);
        } else if (name == "hpmenu.triggerreportcard") {
            layout.exit.report_card = ref;
            layout.exit.report_card_tag = tag;
            layout.exit.report_card_done_event = Fold(Text(actor, "TriggerToSendWhenDone"));
        } else if (name == "hpbase.triggerchangelevel") {
            layout.exit.change_level = ref;
            layout.exit.change_level_tag = tag;
            layout.exit.next_stem = Stem(Text(actor, "NewMapName"));
        } else if (name == "tut3.tut3peeves") {
            auto& p = layout.peeves;
            p.reference = ref; p.name = actor.object_name; p.tag = tag; p.event = event;
            p.state = Fold(actor.initial_state);
            p.orbit_point = Fold(Text(actor, "orbitPoint"));
            p.first_path = Fold(Text(actor, "firstPath"));
            p.exit_first_path = Fold(Text(actor, "exitfirstPath"));
            const auto* spell = Property(actor, "eVulnerableToSpell");
            p.vulnerable_to = spell && spell->value.size() == 1 ? spell->value[0] : 0;
            p.location = Location(actor);
        } else if (name == "hpbase.cutscene") {
            cutscene_triggers[ref] = ScriptTriggers(actor);
            receiver = RevealReceiver::cutscene; graph_receiver = true;
        }
        if (!graph_receiver && (name == "hpbase.starstrigger" || name == "hpmenu.triggerreportcard" ||
            name == "hpbase.triggerchangelevel" || name.starts_with("tut3.") || name == "engine.musicevent" ||
            name == "engine.specialevent" || name == "engine.trigger" || name == "engine.counter"))
            graph_receiver = true;
        if (graph_receiver && !tag.empty()) by_tag[tag].push_back({ref, receiver});
    }

    // Mover.AttachTag riders (base Mover.BeginPlay bases every Tag match).
    for (auto& mover : layout.movers) {
        if (mover.attach_tag.empty()) continue;
        const auto found = actors_by_tag.find(mover.attach_tag);
        if (found == actors_by_tag.end()) continue;
        for (const auto rider : found->second) {
            if (rider == mover.reference) continue;
            mover.riders.push_back(rider);
            for (auto& emitter : layout.emitters) if (emitter.reference == rider && !emitter.carrier) {
                emitter.carrier = mover.reference;
                for (unsigned i = 0; i < 3; ++i) emitter.offset_from_carrier[i] = emitter.location[i] - mover.location[i];
            }
        }
    }

    // Peeves arena doors: movers named by a dispatcher that also releases Peeves.
    if (layout.peeves.reference && !layout.peeves.tag.empty()) {
        for (const auto& [reference, outputs] : relay_outputs) {
            if (std::ranges::none_of(outputs, [&](const auto& o) { return o.first == layout.peeves.tag; })) continue;
            for (const auto& output : outputs) {
                const auto found = by_tag.find(output.first);
                if (found == by_tag.end()) continue;
                for (const auto& entry : found->second)
                    if (entry.receiver == RevealReceiver::mover && std::ranges::find(layout.peeves.arena_doors, entry.reference) ==
                        layout.peeves.arena_doors.end()) layout.peeves.arena_doors.push_back(entry.reference);
            }
        }
    }

    // Lumos reveal groups: walk each Lumos spellTrigger's Event through
    // dispatchers, ParticleTriggers and cutscene Trigger lines.
    for (const auto& trigger : layout.spell_triggers) {
        if (trigger.spell != SpellType::lumos || trigger.event.empty()) continue;
        GargoyleGroup group;
        group.spell_trigger = trigger.reference;
        group.event = trigger.event;
        struct Work { std::string tag; float at; bool via_cutscene; };
        std::deque<Work> work{{trigger.event, 0.0F, false}};
        std::set<std::int32_t> visited;
        std::size_t budget = 0;
        while (!work.empty()) {
            if (++budget > kMaximumWork || group.steps.size() > kMaximumSteps) {
                layout.error = "reveal graph too large";
                return layout;
            }
            const auto item = work.front();
            work.pop_front();
            const auto found = by_tag.find(item.tag);
            if (found == by_tag.end()) continue;
            for (const auto& entry : found->second) {
                if (!visited.insert(entry.reference).second) continue;
                group.steps.push_back({item.at, entry.receiver, entry.reference, item.tag, item.via_cutscene});
                switch (entry.receiver) {
                case RevealReceiver::dispatcher:
                    for (const auto& [tag, delay] : relay_outputs[entry.reference])
                        work.push_back({tag, item.at + delay, item.via_cutscene});
                    break;
                case RevealReceiver::cutscene:
                    group.cutscenes.push_back(entry.reference);
                    for (const auto& tag : cutscene_triggers[entry.reference]) work.push_back({tag, item.at, true});
                    break;
                case RevealReceiver::light: group.lights.push_back(entry.reference); break;
                case RevealReceiver::gargoyle: group.gargoyles.push_back(entry.reference); break;
                case RevealReceiver::flash: group.flashes.push_back(entry.reference); break;
                case RevealReceiver::emitter: group.emitters.push_back(entry.reference); break;
                case RevealReceiver::mover: {
                    const auto* mover = layout.FindMover(entry.reference);
                    if (mover && std::ranges::any_of(mover->riders, [&](std::int32_t r) {
                            const auto* e = layout.FindEmitter(r);
                            return e && e->class_name == "hpparticle.lumosplatform";
                        })) group.platforms.push_back(entry.reference);
                    break;
                }
                case RevealReceiver::other: break;
                }
            }
        }
        std::ranges::stable_sort(group.steps, {}, &RevealStep::at_seconds);
        layout.groups.push_back(std::move(group));
    }
    layout.ok = true;
    return layout;
}

// --- Gargoyle ---------------------------------------------------------------

bool Trigger(Gargoyle& gargoyle) {
    if (gargoyle.phase != GargoylePhase::red) return false;
    gargoyle.phase = GargoylePhase::changing;
    gargoyle.elapsed = 0;
    return true;
}

GargoyleStep Presentation(const Gargoyle& gargoyle) {
    GargoyleStep step;
    step.clip_seconds = gargoyle.elapsed;
    switch (gargoyle.phase) {
    case GargoylePhase::red: step.clip = "red"; break;
    case GargoylePhase::changing: step.clip = "change2green"; step.loop = false; break;
    case GargoylePhase::waiting: case GargoylePhase::green: step.clip = "green"; break;
    }
    return step;
}

GargoyleStep Advance(Gargoyle& gargoyle, float seconds, float change_clip_seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) return Presentation(gargoyle);
    const float change = std::isfinite(change_clip_seconds) && change_clip_seconds > 0 ?
        std::min(change_clip_seconds, 30.0F) : kGargoyleChangeSeconds;
    bool growl = false;
    float remaining = std::min(seconds, 1.0F);
    while (remaining > 0) {
        if (gargoyle.phase == GargoylePhase::red || gargoyle.phase == GargoylePhase::green) {
            gargoyle.elapsed += remaining;
            break;
        }
        const float limit = gargoyle.phase == GargoylePhase::changing ? change : kGargoyleGrowlDelaySeconds;
        const float step = std::clamp(limit - gargoyle.elapsed, 0.0F, remaining);
        gargoyle.elapsed += step;
        remaining -= step;
        if (gargoyle.elapsed + 1e-6F < limit) break;
        if (gargoyle.phase == GargoylePhase::changing) gargoyle.phase = GargoylePhase::waiting;
        else { gargoyle.phase = GargoylePhase::green; growl = true; }
        // Green loops from the end of change2green; elapsed keeps its clip time.
        if (gargoyle.phase == GargoylePhase::waiting) gargoyle.elapsed = 0;
    }
    auto step = Presentation(gargoyle);
    step.play_growl = growl;
    return step;
}

// --- TriggerLight -----------------------------------------------------------

LightRamp MakeLightRamp(const TriggerLightInfo& light) {
    LightRamp ramp;
    ramp.level = ramp.target = light.initially_on ? 1.0F : 0.0F;
    ramp.change_time = std::clamp(light.change_time, 0.0F, 60.0F);
    return ramp;
}

bool Trigger(LightRamp& ramp, std::string_view state) {
    const auto folded = Fold(state);
    if (folded == "triggerturnsoff") ramp.target = 0;
    else if (folded == "triggertoggle") ramp.target = ramp.target > .5F ? 0.0F : 1.0F;
    else if (folded == "triggerturnson" || folded == "triggercontrol" || folded.empty()) ramp.target = 1;
    else return false;
    return true;
}

float Advance(LightRamp& ramp, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) return ramp.level;
    if (ramp.change_time <= 0) ramp.level = ramp.target;
    else {
        const float step = seconds / ramp.change_time;
        ramp.level = ramp.level < ramp.target ? std::min(ramp.target, ramp.level + step) :
            std::max(ramp.target, ramp.level - step);
    }
    return ramp.level;
}

// --- TriggeredViewFlash ---------------------------------------------------------

void Trigger(ViewFlash& flash) { flash.elapsed = 0; }

float Advance(ViewFlash& flash, float seconds) {
    if (flash.elapsed < 0) return 0;
    if (std::isfinite(seconds) && seconds > 0) flash.elapsed += std::min(seconds, 1.0F);
    const float t = flash.elapsed;
    if (t >= kFlashAttackSeconds + kFlashDecaySeconds) { flash.elapsed = -1; return 0; }
    if (t < kFlashAttackSeconds) return kFlashPeakAlpha * t / kFlashAttackSeconds;
    return kFlashPeakAlpha * (1.0F - (t - kFlashAttackSeconds) / kFlashDecaySeconds);
}

// --- Pain zones -----------------------------------------------------------------

bool ApplyPainZone(PainState& state, float damage_per_second, float seconds) {
    if (state.fainted || !std::isfinite(damage_per_second) || damage_per_second <= 0 ||
        !std::isfinite(seconds) || seconds <= 0) return false;
    state.health = std::max(0.0F, state.health - damage_per_second * std::min(seconds, 1.0F));
    if (state.health > 0) return false;
    state.fainted = true;
    return true;
}
void ReachSavepoint(PainState& state, std::int32_t savepoint) {
    if (savepoint > 0) state.last_savepoint = savepoint;
}
void Respawn(PainState& state) {
    state.health = 100.0F;
    state.fainted = false;
}

// --- Peeves -----------------------------------------------------------------------

bool Release(LumosPeeves& p) {
    if (p.released) return false;
    p.released = true;
    p.motion = peeves::Motion{};
    // waitforTriggerLumos.Trigger: GotoState('patrol'); no grab or boss camera.
    p.motion.phase = peeves::Phase::Patrol;
    return true;
}

bool Hit(LumosPeeves& p) {
    if (!p.released || p.defeat_signaled || !peeves::Hit(p.motion)) return false;
    if (p.motion.hits_left != 0) return false;
    p.defeat_signaled = true;
    return true;
}

// --- Director ---------------------------------------------------------------------

bool Director::Load(const Layout& layout) {
    if (!layout.ok) return false;
    Director next;
    next.layout_ = layout;
    for (const auto& g : layout.gargoyles) next.gargoyles_[g.reference] = Gargoyle{};
    for (const auto& l : layout.lights) next.lights_[l.reference] = {MakeLightRamp(l), l.state};
    for (const auto& e : layout.emitters) next.emitting_[e.reference] = e.initially_emitting;
    for (const auto& m : layout.movers) if (m.delay_time > 0) next.mover_delay_[m.reference] = m.delay_time;
    for (const auto& f : layout.flashes) next.flash_refs_.push_back(f.reference);
    next.loaded_ = true;
    *this = std::move(next);
    return true;
}

bool Director::Apply(const MapEventEffect& effect) {
    if (!loaded_) return false;
    const auto ref = effect.actor_reference;
    switch (effect.kind) {
    case MapEventKind::actor_trigger: {
        if (const auto g = gargoyles_.find(ref); g != gargoyles_.end()) { Trigger(g->second); return true; }
        if (const auto l = lights_.find(ref); l != lights_.end()) { Trigger(l->second.first, l->second.second); return true; }
        if (std::ranges::find(flash_refs_, ref) != flash_refs_.end()) { Trigger(flash_); return true; }
        // ParticleTrigger.Activate: EnableEmission(!bEmit).
        if (const auto e = emitting_.find(ref); e != emitting_.end()) { e->second = !e->second; return true; }
        if (layout_.peeves.reference == ref) { Release(peeves_); return true; }
        return false;
    }
    case MapEventKind::actor_spell: {
        // A Flipendo hit on tut3Peeves reaches the director through the
        // same effect loop as everything else (MapEventGraph::Spell emits
        // actor_spell for the actor). It is always consumed: the generic
        // "spell hit completes the actor" path must never broadcast Peevesdies
        // on one hit, or before PeevesEncounter released him (Dispatcher5
        // would then toggle Pdoor1 shut with nobody left to reopen it).
        if (layout_.peeves.reference == 0 || layout_.peeves.reference != ref) return false;
        (void)HitPeeves();
        return true;
    }
    case MapEventKind::mover_trigger: {
        const auto d = mover_delay_.find(ref);
        if (d == mover_delay_.end()) return false;
        // Mover state Open: Sleep(DelayTime) before DoOpen.
        delayed_.push_back({clock_ + d->second, ref});
        return true;
    }
    case MapEventKind::cutscene_start: {
        const auto& stars = layout_.stars;
        if (awarded_ || stars.reference == 0 || effect.tag.empty()) return false;
        const auto tag = Fold(effect.tag);
        unsigned points = 0;
        if (tag == stars.all_event) points = 20;
        else if (tag == stars.average_event) points = 10;
        else if (tag == stars.low_event) points = 5;
        if (points) { awarded_ = true; requests_.house_points += points; }
        return false;  // the cutscene itself still plays
    }
    default:
        return false;
    }
}

bool Director::ApplyCutsceneTrigger(std::string_view tag) {
    if (!loaded_ || travel_requested_ || layout_.exit.next_stem.empty()) return false;
    const auto folded = Fold(tag);
    const auto& exit = layout_.exit;
    const bool report = !exit.report_card_tag.empty() && folded == exit.report_card_tag &&
        exit.report_card_done_event == exit.change_level_tag;
    const bool change = !exit.change_level_tag.empty() && folded == exit.change_level_tag;
    if (!report && !change) return false;
    travel_requested_ = true;
    requests_.travel_stem = exit.next_stem;
    return true;
}

void Director::Advance(float seconds) {
    if (!loaded_ || !std::isfinite(seconds) || seconds <= 0) return;
    seconds = std::min(seconds, 1.0F);
    clock_ += seconds;
    std::ranges::stable_sort(delayed_, {}, &Delayed::due);
    while (!delayed_.empty() && delayed_.front().due <= clock_ + 1e-6) {
        requests_.start_movers.push_back(delayed_.front().mover);
        delayed_.erase(delayed_.begin());
    }
    for (auto& [ref, g] : gargoyles_)
        if (lumos_challenge::Advance(g, seconds, kGargoyleChangeSeconds).play_growl) requests_.growl_sounds.push_back(ref);
    for (auto& [ref, l] : lights_) lumos_challenge::Advance(l.first, seconds);
    flash_alpha_ = lumos_challenge::Advance(flash_, seconds);
}

bool Director::HitPeeves() {
    if (!loaded_ || !Hit(peeves_)) return false;
    requests_.signal_actors.push_back(layout_.peeves.reference);
    return true;
}

DirectorRequests Director::Drain() {
    auto result = std::move(requests_);
    requests_ = {};
    return result;
}

GargoyleStep Director::GargoyleAt(std::int32_t reference) const {
    const auto found = gargoyles_.find(reference);
    return found == gargoyles_.end() ? GargoyleStep{} : Presentation(found->second);
}
float Director::LightLevel(std::int32_t reference) const {
    const auto found = lights_.find(reference);
    return found == lights_.end() ? 0.0F : found->second.first.level;
}
bool Director::Emitting(std::int32_t reference) const {
    const auto found = emitting_.find(reference);
    return found != emitting_.end() && found->second;
}

std::string Director::Serialize() const {
    if (!loaded_) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "LU1 " << (awarded_ ? 1 : 0) << ' ' << (travel_requested_ ? 1 : 0);
    std::vector<std::int32_t> green, lit, toggled, started;
    for (const auto& [ref, g] : gargoyles_) if (g.phase != GargoylePhase::red) green.push_back(ref);
    for (const auto& [ref, l] : lights_) if (l.first.target > .5F) lit.push_back(ref);
    for (const auto& [ref, on] : emitting_) {
        const auto* e = layout_.FindEmitter(ref);
        if (e && e->initially_emitting != on) toggled.push_back(ref);
    }
    for (const auto& d : delayed_) started.push_back(d.mover);
    for (const auto* list : {&green, &lit, &toggled, &started}) {
        out << ' ' << list->size();
        for (const auto ref : *list) out << ' ' << ref;
    }
    out << ' ' << (peeves_.released ? 1 : 0) << ' ' << (peeves_.defeat_signaled ? 1 : 0) << ' '
        << peeves_.motion.hits_left;
    auto text = out.str();
    return text.size() <= kMaximumSaveBytes ? text : std::string{};
}

bool Director::Restore(std::string_view state) {
    if (!loaded_ || state.empty() || state.size() > kMaximumSaveBytes) return false;
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    std::string magic;
    unsigned awarded = 0, travel = 0;
    if (!(in >> magic >> awarded >> travel) || magic != "LU1" || awarded > 1 || travel > 1) return false;
    Director next;
    if (!next.Load(layout_)) return false;
    next.awarded_ = awarded != 0;
    next.travel_requested_ = travel != 0;
    for (unsigned list = 0; list < 4; ++list) {
        std::size_t count = 0;
        if (!(in >> count) || count > 4096) return false;
        for (std::size_t i = 0; i < count; ++i) {
            std::int32_t ref = 0;
            if (!(in >> ref)) return false;
            if (list == 0) {
                const auto g = next.gargoyles_.find(ref);
                if (g == next.gargoyles_.end()) return false;
                g->second.phase = GargoylePhase::green;  // the growl already played
            } else if (list == 1) {
                const auto l = next.lights_.find(ref);
                if (l == next.lights_.end()) return false;
                l->second.first.level = l->second.first.target = 1;
            } else if (list == 2) {
                const auto e = next.emitting_.find(ref);
                if (e == next.emitting_.end()) return false;
                e->second = !e->second;
            } else {
                // A platform mover in its DelayTime sleep is resumed as started.
                if (!next.mover_delay_.contains(ref)) return false;
                next.requests_.start_movers.push_back(ref);
            }
        }
    }
    unsigned released = 0, defeated = 0, hits = 0;
    if (!(in >> released >> defeated >> hits) || released > 1 || defeated > 1 || hits > peeves::kMaximumHits) return false;
    in >> std::ws;
    if (!in.eof()) return false;
    if (released) {
        Release(next.peeves_);
        next.peeves_.motion.hits_left = hits;
        next.peeves_.defeat_signaled = defeated != 0;
        if (defeated) next.peeves_.motion.phase = peeves::Phase::Complete;
    }
    *this = std::move(next);
    return true;
}

}  // namespace hpvr::quest::lumos_challenge
