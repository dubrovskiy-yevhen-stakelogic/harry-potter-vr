#include "hpvr/quest_dungeonb.h"

#include "hpvr/quest_campaign_progress.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <locale>
#include <numbers>
#include <sstream>

namespace hpvr::quest::dungeonb {
namespace {
constexpr std::size_t kMaximumActors = 8192;
constexpr std::size_t kMaximumRoute = 256;
constexpr std::size_t kMaximumSaveBytes = 16384;
constexpr float kMaximumStep = 0.25F;  // seconds per Baron sub-step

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
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor, std::string_view name,
                                             std::int64_t index = -1) {
    const auto folded = Fold(name);
    for (const auto& p : actor.serialized_properties)
        if (Fold(p.name) == folded && (p.array_index == index || (index == 0 && p.array_index == -1))) return &p;
    return nullptr;
}
std::uint32_t Raw(const wand::Hp1ClassDefaultProperty* p) {
    std::uint32_t bits = 0;
    if (p && p->value.size() == 4) std::memcpy(&bits, p->value.data(), 4);
    return bits;
}
float Float(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback) {
    const auto* p = Property(actor, name);
    if (!p || p->value.size() != 4) return fallback;
    const auto value = std::bit_cast<float>(Raw(p));
    return std::isfinite(value) ? value : fallback;
}
int Int(const wand::Hp1ActorVisual& actor, std::string_view name, int fallback) {
    const auto* p = Property(actor, name);
    if (!p) return fallback;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() != 4) return fallback;
    return std::bit_cast<std::int32_t>(Raw(p));
}
int Byte(const wand::Hp1ActorVisual& actor, std::string_view name, int fallback) {
    const auto* p = Property(actor, name);
    return p && p->value.size() == 1 ? p->value[0] : fallback;
}
bool Bool(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Property(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
std::string Text(const wand::Hp1ActorVisual& actor, std::string_view name, std::int64_t index = -1) {
    const auto* p = Property(actor, name, index);
    if (!p || !p->text_value_serialized) return {};
    auto folded = Fold(p->text_value);
    return folded == "none" ? std::string{} : folded;
}
std::string ObjectLeaf(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    if (p && !p->object_path.empty()) return Fold(p->object_path.back());
    if (p && p->text_value_serialized) {
        auto text = Fold(p->text_value);
        const auto dot = text.find_last_of('.');
        return dot == std::string::npos ? text : text.substr(dot + 1);
    }
    return {};
}
Vec3 Location(const wand::Hp1ActorVisual& actor) {
    return {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
}
std::string TagOf(const wand::Hp1ActorVisual& actor, std::string_view class_name) {
    if (!actor.tag.empty()) {
        auto tag = Fold(actor.tag);
        return tag == "none" ? std::string{} : tag;
    }
    const auto dot = class_name.find_last_of('.');
    return std::string(dot == std::string_view::npos ? class_name : class_name.substr(dot + 1));
}
std::string EventOf(const wand::Hp1ActorVisual& actor) {
    auto event = Fold(actor.event);
    return event == "none" ? std::string{} : event;
}
void Hash(std::uint64_t& hash, std::string_view value) {
    for (const auto c : value) { hash ^= static_cast<unsigned char>(c); hash *= 1099511628211ULL; }
    hash ^= 0xffU;
    hash *= 1099511628211ULL;
}
float Distance(const Vec3& a, const Vec3& b) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// UE1 actor touch: two aligned cylinders overlap.
bool Overlap(const Vec3& a, float ra, float ha, const Vec3& b, float rb, float hb) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return dx * dx + dy * dy < (ra + rb) * (ra + rb) && std::fabs(a[2] - b[2]) < ha + hb;
}
bool IsMoverClass(std::string_view name) {
    return name.starts_with("engine.") && name.ends_with("mover");
}
// Ops the HPBase.CutScene parser knows (CUT_COMMAND), plus the `None`
// comment-out lines the designers used. Anything else is a CUT_ERROR line
// that retail ignores.
bool KnownCutsceneOp(std::string_view op) {
    static constexpr std::string_view kOps[] = {
        "none", "goto", "moveto", "turnto", "capture", "release", "waitfor", "cue", "sleep",
        "preface", "teleport", "camspeed", "camrestore", "camprox", "trigger", "talk", "say",
        "changelevel", "fadein", "fadeout", "face", "animate", "playanim", "loopanim", "look",
        "lookat", "emote", "camtarget", "moveat", "attach", "detach", "spawn", "destroy",
        "hide", "show", "restore", "music", "sound", "playsound", "camfov", "fov"};
    return std::ranges::find(kOps, op) != std::end(kOps);
}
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
    for (const auto& m : movers) if (m.reference == reference) return &m;
    return nullptr;
}
const SpellTriggerInfo* Layout::FindSpellTrigger(std::int32_t reference) const {
    for (const auto& s : spell_triggers) if (s.reference == reference) return &s;
    return nullptr;
}
const BaronInfo* Layout::FindBaron(std::int32_t reference) const {
    for (const auto& b : barons) if (b.reference == reference) return &b;
    return nullptr;
}
const PainZoneInfo* Layout::FindPainZone(std::int32_t reference) const {
    for (const auto& z : pain_zones) if (z.reference == reference) return &z;
    return nullptr;
}
const CutsceneInfo* Layout::FindCutscene(std::int32_t reference) const {
    for (const auto& c : cutscenes) if (c.reference == reference) return &c;
    return nullptr;
}
std::vector<std::int32_t> Layout::PlatformMovers() const {
    std::vector<std::int32_t> result;
    for (const auto& e : emitters)
        if (e.carrier && std::ranges::find(result, e.carrier) == result.end()) result.push_back(e.carrier);
    std::ranges::sort(result);
    return result;
}

Layout BuildLayout(const wand::Hp1ActorVisualCensus& census) {
    Layout layout;
    if (census.status != wand::Hp1ProfileStatus::ok) { layout.error = "census not ok"; return layout; }
    if (census.actors.size() > kMaximumActors) { layout.error = "too many actors"; return layout; }
    layout.fingerprint = 14695981039346656037ULL;

    // Tag index over every actor (Actor.Tag defaults to the class name).
    std::map<std::string, std::vector<std::size_t>> by_tag;
    std::map<std::string, std::size_t> by_name;
    std::set<std::string> tags;
    for (std::size_t i = 0; i < census.actors.size(); ++i) {
        const auto& a = census.actors[i];
        const auto cls = Fold(a.qualified_class_name);
        const auto tag = TagOf(a, cls);
        if (!tag.empty()) { by_tag[tag].push_back(i); tags.insert(tag); }
        by_name[Fold(a.object_name)] = i;
    }
    std::set<std::string> referenced;
    const auto refer = [&](const std::string& tag) { if (!tag.empty()) referenced.insert(tag); };

    for (const auto& a : census.actors) {
        const auto cls = Fold(a.qualified_class_name);
        const auto tag = TagOf(a, cls);
        const auto event = EventOf(a);
        refer(event);
        const auto name = Fold(a.object_name);
        Hash(layout.fingerprint, std::to_string(a.actor_reference));
        Hash(layout.fingerprint, name);
        Hash(layout.fingerprint, cls);
        if (cls == "hpbase.spelltrigger") {
            SpellTriggerInfo s{a.actor_reference, name, tag, event, SpellType::unknown, {}, Location(a)};
            const int value = Byte(a, "eVulnerableToSpell", 0);
            s.spell = DecodeSpellType(static_cast<std::uint8_t>(value));
            s.spell_class = std::string(SpellClassName(s.spell));
            layout.spell_triggers.push_back(std::move(s));
        } else if (cls == "engine.patrolpoint") {
            layout.patrol_points.push_back({a.actor_reference, name, Text(a, "NextPatrol_ObjectName"), Location(a)});
        } else if (cls == "hub3.bloodybaron") {
            BaronInfo b;
            b.reference = a.actor_reference;
            b.name = name;
            b.tag = tag;
            b.location = Location(a);
            b.yaw_units = static_cast<float>(a.rotation_units[1]);
            b.damage = std::clamp(Float(a, "nGhostDamage", 5.0F), 0.0F, 1000.0F);
            b.air_speed = std::clamp(Float(a, "AirSpeed", 90.0F), 1.0F, 5000.0F);
            b.radius = a.collision_radius_serialized ? a.collision_radius : 32.0F;
            b.height = a.collision_height_serialized ? a.collision_height : 100.0F;
            b.wait_for_trigger = Bool(a, "bWaitForTrigger", false);
            b.first_point = Text(a, "firstPatrolPointObjectName");
            layout.barons.push_back(std::move(b));
        } else if (cls == "engine.trigger" && Byte(a, "TriggerType", 0) == 2) {
            ProximityTriggerInfo t;
            t.reference = a.actor_reference;
            t.name = name;
            t.event = event;
            t.proximity_class = ObjectLeaf(a, "ClassProximityType");
            t.location = Location(a);
            t.radius = a.collision_radius_serialized ? a.collision_radius : 40.0F;
            t.height = a.collision_height_serialized ? a.collision_height : 40.0F;
            layout.proximity_triggers.push_back(std::move(t));
        } else if (cls == "engine.triggerlight") {
            TriggerLightInfo l;
            l.reference = a.actor_reference;
            l.name = name;
            l.tag = tag;
            l.state = Fold(a.initial_state);
            l.change_time = std::clamp(Float(a, "ChangeTime", 0.0F), 0.0F, 60.0F);
            l.initially_on = Bool(a, "bInitiallyOn", false);
            l.brightness = a.light_brightness;
            l.hue = a.light_hue;
            l.saturation = a.light_saturation;
            l.radius = a.light_radius;
            l.location = Location(a);
            layout.lights.push_back(std::move(l));
        } else if (cls == "engine.triggerwind") {
            WindInfo w;
            w.reference = a.actor_reference;
            w.name = name;
            w.tag = tag;
            w.state = Fold(a.initial_state);
            w.speed = std::clamp(Float(a, "WindSpeed", 0.0F), 0.0F, 10000.0F);
            w.change_time = std::clamp(Float(a, "ChangeTime", 0.0F), 0.0F, 60.0F);
            w.radius = static_cast<unsigned>(std::clamp(Int(a, "WindRadius", 0), 0, 65535));
            w.location = Location(a);
            layout.winds.push_back(std::move(w));
        } else if (cls == "hprops.dittany" || cls == "hprops.flobberwormmucus") {
            PickupInfo p;
            p.reference = a.actor_reference;
            p.name = name;
            p.event = event;
            p.kind = cls == "hprops.dittany" ? Ingredient::dittany : Ingredient::flobberworm_mucus;
            p.location = Location(a);
            p.radius = a.collision_radius_serialized ? a.collision_radius : 22.0F;
            p.height = a.collision_height_serialized ? a.collision_height : 22.0F;
            layout.pickups.push_back(std::move(p));
        } else if (cls == "hpbase.destroytrigger") {
            DestroyTriggerInfo d;
            d.reference = a.actor_reference;
            d.name = name;
            d.tag = tag;
            for (std::int64_t i = 0; i < 8; ++i) {
                auto e = Text(a, "Events", i);
                if (!e.empty()) { refer(e); d.events.push_back(std::move(e)); }
            }
            d.location = Location(a);
            d.radius = a.collision_radius_serialized ? a.collision_radius : 40.0F;
            d.height = a.collision_height_serialized ? a.collision_height : 40.0F;
            layout.destroy_triggers.push_back(std::move(d));
        } else if (cls == "hpbase.givehousepoints") {
            layout.house_points.push_back({a.actor_reference, name, tag, Int(a, "HousePoints", 0)});
        } else if (cls == "engine.zoneinfo" || cls.ends_with("zoneinfo")) {
            if (Bool(a, "bPainZone", false))
                layout.pain_zones.push_back({a.actor_reference, name,
                    static_cast<float>(std::clamp(Int(a, "DamagePerSec", 0), 0, 100000)), Bool(a, "bDestructive", false)});
        } else if (IsMoverClass(cls)) {
            MoverInfo m;
            m.reference = a.actor_reference;
            m.name = name;
            m.class_name = cls;
            m.tag = tag;
            m.event = event;
            // Engine.Mover default InitialState is BumpOpenTimed.
            m.state = a.initial_state.empty() ? std::string("bumpopentimed") : Fold(a.initial_state);
            m.attach_tag = Text(a, "AttachTag");
            m.location = Location(a);
            m.move_time = std::clamp(Float(a, "MoveTime", 1.0F), 0.0F, 600.0F);
            m.stay_open_time = std::clamp(Float(a, "StayOpenTime", 4.0F), 0.0F, 600.0F);
            m.delay_time = std::clamp(Float(a, "DelayTime", 0.0F), 0.0F, 600.0F);
            m.once = Bool(a, "bTriggerOnceOnly", false);
            layout.movers.push_back(std::move(m));
        } else if (cls == "hpparticle.lumosplatform") {
            EmitterInfo e;
            e.reference = a.actor_reference;
            e.name = name;
            e.tag = tag;
            e.initially_emitting = Bool(a, "bEmit", true);
            e.location = Location(a);
            layout.emitters.push_back(std::move(e));
        } else if (cls == "harrypotter.gargoyle") {
            layout.gargoyles.push_back({a.actor_reference, name, tag, Location(a)});
        } else if (cls == "hpbase.triggeredviewflash") {
            layout.flashes.push_back({a.actor_reference, name, tag});
        } else if (cls == "hpbase.cutscene") {
            CutsceneInfo c;
            c.reference = a.actor_reference;
            c.name = name;
            c.tag = tag;
            c.touch_starts = Bool(a, "bTouchStarts", true);
            c.level_load_starts = Bool(a, "bLevelLoadStarts", false);
            for (const auto& p : a.serialized_properties) {
                const auto pname = Fold(p.name);
                if (!(pname.starts_with("cast") && pname.ends_with("script")) || !p.text_value_serialized) continue;
                const auto line = Trim(p.text_value);
                if (line.empty()) continue;
                const auto space = line.find_first_of(" \t");
                const auto op = Fold(line.substr(0, space));
                const auto arg = space == std::string::npos ? std::string{} : Fold(Trim(line.substr(space + 1)));
                if (op == "trigger" && !arg.empty()) {
                    const auto first = arg.substr(0, arg.find_first_of(" \t"));
                    refer(first);
                    if (std::ranges::find(c.trigger_lines, first) == c.trigger_lines.end()) c.trigger_lines.push_back(first);
                } else if (op == "changelevel" && !arg.empty()) {
                    auto stem = arg.substr(0, arg.find_first_of(" \t"));
                    if (stem.ends_with(".unr")) stem.resize(stem.size() - 4);
                    c.change_level_stem = stem;
                } else if (!KnownCutsceneOp(op)) {
                    if (std::ranges::find(c.unknown_ops, op) == c.unknown_ops.end()) c.unknown_ops.push_back(op);
                }
            }
            layout.cutscenes.push_back(std::move(c));
        } else if (cls == "hprops.wcwoodcroft") {
            layout.cards.push_back({a.actor_reference, name, kWoodcroftCardId, Location(a)});
        } else if (cls == "harrypotter.savepoint") {
            layout.savepoints.push_back(a.actor_reference);
        } else if (cls == "engine.blockall") {
            layout.block_alls.push_back(a.actor_reference);
        }
        if (cls == "engine.dispatcher" || cls == "engine.particletrigger")
            for (std::int64_t i = 0; i < 16; ++i) refer(Text(a, "OutEvents", i));
    }
    if (layout.barons.empty()) { layout.error = "no Bloody Baron"; return layout; }
    if (layout.pickups.empty()) { layout.error = "no ingredient pickup"; return layout; }

    // Patrol routes by object name (Baron.firstPatrolPointObjectName and
    // PatrolPoint.NextPatrol_ObjectName; no tags are involved).
    std::map<std::string, const PatrolPointInfo*> points;
    for (const auto& p : layout.patrol_points) points[p.name] = &p;
    for (auto& b : layout.barons) {
        auto found = points.find(b.first_point);
        std::set<std::string> seen;
        while (found != points.end() && b.route.size() < kMaximumRoute) {
            if (!seen.insert(found->first).second) { b.route_closed = found->first == b.first_point; break; }
            b.route.push_back(found->second->reference);
            b.route_points.push_back(found->second->location);
            found = points.find(found->second->next_name);
        }
    }
    // Receivers of each class-proximity trigger's Event.
    for (auto& t : layout.proximity_triggers) {
        const auto found = by_tag.find(t.event);
        if (found == by_tag.end()) continue;
        for (const auto index : found->second) {
            const auto& a = census.actors[index];
            const auto cls = Fold(a.qualified_class_name);
            ControlReceiver r{a.actor_reference, ReceiverKind::other, Fold(a.initial_state)};
            if (IsMoverClass(cls)) {
                r.kind = ReceiverKind::mover;
                if (r.state.empty()) r.state = "bumpopentimed";
            } else if (cls == "engine.triggerlight") r.kind = ReceiverKind::light;
            else if (cls == "engine.triggerwind") r.kind = ReceiverKind::wind;
            else if (cls == "engine.specialevent") r.kind = ReceiverKind::sound;
            else if (cls == "hub3.bloodybaron") r.kind = ReceiverKind::baron;
            t.receivers.push_back(std::move(r));
        }
    }
    // DestroyTrigger victims.
    for (auto& d : layout.destroy_triggers)
        for (const auto& e : d.events) {
            const auto found = by_tag.find(e);
            if (found == by_tag.end()) continue;
            for (const auto index : found->second) d.victims.push_back(census.actors[index].actor_reference);
        }
    // AttachTag carriers of LumosPlatform emitters.
    for (auto& e : layout.emitters)
        for (const auto& m : layout.movers)
            if (!m.attach_tag.empty() && m.attach_tag == e.tag) {
                e.carrier = m.reference;  // the last claimant wins (Mover.BeginPlay order)
                e.offset_from_carrier = {e.location[0] - m.location[0], e.location[1] - m.location[1],
                                         e.location[2] - m.location[2]};
            }
    // Self re-arming dispatcher loops (floor tiles).
    for (const auto& a : census.actors) {
        if (Fold(a.qualified_class_name) != "engine.dispatcher") continue;
        FloorLoop loop;
        loop.dispatcher = a.actor_reference;
        loop.tag = TagOf(a, "engine.dispatcher");
        float delay = 0;
        for (std::int64_t i = 0; i < 16; ++i) {
            const auto* d = Property(a, "OutDelays", i);
            float value = 0;
            if (d && d->value.size() == 4) value = std::bit_cast<float>(Raw(d));
            if (std::isfinite(value)) delay += std::clamp(value, 0.0F, 3600.0F);
            const auto out = Text(a, "OutEvents", i);
            if (out.empty()) continue;
            for (const auto& m : layout.movers)
                if (m.tag == out) {
                    loop.tiles.emplace_back(m.reference, delay);
                    if (!loop.tag.empty() && m.event == loop.tag) loop.rearm_mover = m.reference;
                }
        }
        if (loop.rearm_mover) layout.floor_loops.push_back(std::move(loop));
    }
    for (const auto& tag : referenced) if (!tags.contains(tag)) layout.dangling_tags.push_back(tag);
    // Exit: the cutscene that changes level, and the GiveHousePoints it triggers.
    for (const auto& c : layout.cutscenes) {
        if (c.change_level_stem.empty()) continue;
        layout.exit.cutscene = c.reference;
        layout.exit.cutscene_tag = c.tag;
        layout.exit.next_stem = c.change_level_stem;
        for (const auto& line : c.trigger_lines)
            for (const auto& h : layout.house_points)
                if (h.tag == line) { layout.exit.house_points_actor = h.reference; layout.exit.house_points = h.points; }
    }
    layout.ok = true;
    return layout;
}

void ApplySignedHousePoints(std::array<unsigned, 4>& houses, int delta, std::uint32_t seed) {
    if (delta > 0) { campaign::AddHousePoints(houses, static_cast<unsigned>(delta), seed); return; }
    if (delta == 0) return;
    const auto loss = static_cast<unsigned>(-static_cast<long long>(delta));
    houses[campaign::kGryffindor] = houses[campaign::kGryffindor] > loss ? houses[campaign::kGryffindor] - loss : 0U;
}

LightRamp MakeLightRamp(const TriggerLightInfo& light) {
    LightRamp ramp;
    ramp.level = ramp.target = light.initially_on ? 1.0F : 0.0F;
    ramp.change_time = light.change_time;
    return ramp;
}
void TriggerLight(LightRamp& ramp, const TriggerLightInfo& light) {
    if (light.state == "triggerturnson") ramp.target = 1.0F;
    else if (light.state == "triggerturnsoff") ramp.target = 0.0F;
    // TriggerWind spells its toggle state "TriggerToggles".
    else if (light.state == "triggertoggle" || light.state == "triggertoggles") ramp.target = ramp.target > 0.5F ? 0.0F : 1.0F;
    else if (light.state == "triggercontrol") ramp.target = light.initially_on ? 0.0F : 1.0F;
}
void UnTriggerLight(LightRamp& ramp, const TriggerLightInfo& light) {
    if (light.state == "triggercontrol") ramp.target = light.initially_on ? 1.0F : 0.0F;
}
float Advance(LightRamp& ramp, float seconds) {
    if (!std::isfinite(seconds) || seconds < 0) seconds = 0;
    if (ramp.change_time <= 0) ramp.level = ramp.target;
    else {
        const float step = seconds / ramp.change_time;
        ramp.level = ramp.level < ramp.target ? std::min(ramp.target, ramp.level + step)
                                               : std::max(ramp.target, ramp.level - step);
    }
    return ramp.level;
}

unsigned HealthPercentDamage(float retail_damage) {
    if (!std::isfinite(retail_damage) || retail_damage <= 0) return 0;
    const auto percent = std::lround(std::min(retail_damage, kRetailMaxLifePotions) * 100.0F / kRetailMaxLifePotions);
    return static_cast<unsigned>(std::clamp<long>(percent, 0, 100));
}
bool ApplyRetailDamage(unsigned& health, float retail_damage) {
    health -= std::min(health, HealthPercentDamage(retail_damage));
    return health == 0;
}

bool DirectorRequests::empty() const {
    return touch_triggers.empty() && signal_actors.empty() && close_movers.empty() && untrigger_lights.empty() && hide_actors.empty() &&
        sounds.empty() && pickups.empty() && house_points == 0 && damage == 0 && flashes == 0 && !pit_death;
}

bool ApplyGraphRequests(MapEventGraph& graph, DirectorRequests& requests) {
    bool ok = true;
    for (const auto reference : requests.touch_triggers) ok = graph.Touch(reference) && ok;
    for (const auto reference : requests.signal_actors) ok = graph.Signal(reference) && ok;
    requests.touch_triggers.clear();
    requests.signal_actors.clear();
    return ok;
}

namespace {
// Engine.TriggerWind reuses TriggerLight's state names; treat its level as a
// 0..1 fraction of WindSpeed.
TriggerLightInfo WindAsLight(const WindInfo& wind) {
    TriggerLightInfo light;
    light.state = wind.state;
    light.change_time = wind.change_time;
    light.initially_on = false;
    return light;
}
}  // namespace

bool Director::Load(const Layout& layout) {
    if (!layout.ok) return false;
    Director next;
    next.layout_ = layout;
    for (const auto& b : layout.barons) {
        Baron baron;
        baron.location = b.location;
        baron.yaw_units = b.yaw_units;  // he waits facing the way he was placed
        baron.phase = b.wait_for_trigger || b.route.empty() ? BaronPhase::idle : BaronPhase::patrol;
        next.barons_[b.reference] = baron;
    }
    for (const auto& l : layout.lights) next.lights_[l.reference] = MakeLightRamp(l);
    for (const auto& w : layout.winds) next.winds_[w.reference] = MakeLightRamp(WindAsLight(w));
    for (const auto& e : layout.emitters) next.emitting_[e.reference] = e.initially_emitting;
    next.stun_seconds_ = stun_seconds_;
    next.loaded_ = true;
    *this = std::move(next);
    return true;
}

void Director::SetStunSeconds(float seconds) {
    if (std::isfinite(seconds) && seconds > 0 && seconds < 30) stun_seconds_ = seconds;
}

void Director::Destroy(std::int32_t reference) {
    if (!destroyed_.insert(reference).second) return;
    if (auto found = barons_.find(reference); found != barons_.end()) {
        found->second.phase = BaronPhase::destroyed;
        // A destroyed Baron leaves every trigger without an UnTouch in retail
        // (Actor.Destroyed does not call UnTouch on triggers), so doors he held
        // open stay open. Keep that: just forget the overlap.
        std::erase_if(inside_, [&](const auto& pair) { return pair.second == reference; });
    }
    requests_.hide_actors.push_back(reference);
}

bool Director::Apply(const MapEventEffect& effect) {
    if (!loaded_ || effect.kind != MapEventKind::actor_trigger) return false;
    const auto reference = effect.actor_reference;
    if (destroyed_.contains(reference)) return true;
    if (auto found = barons_.find(reference); found != barons_.end()) {
        const auto* info = layout_.FindBaron(reference);
        // BloodyBaron.Trigger: only a waiting Baron reacts, and it goes to
        // patrol (from idle, or restarting patrol from its current target).
        if (info && info->wait_for_trigger && !info->route.empty() && found->second.phase != BaronPhase::destroyed)
            found->second.phase = BaronPhase::patrol;
        return true;
    }
    for (const auto& l : layout_.lights)
        if (l.reference == reference) { TriggerLight(lights_[reference], l); return true; }
    for (const auto& w : layout_.winds)
        if (w.reference == reference) { TriggerLight(winds_[reference], WindAsLight(w)); return true; }
    for (const auto& h : layout_.house_points)
        if (h.reference == reference) {
            if (given_points_.insert(reference).second) requests_.house_points += h.points;
            return true;
        }
    for (const auto& e : layout_.emitters)
        // ParticleTrigger: the graph emits the emitter's bEmit state.
        if (e.reference == reference) { emitting_[reference] = effect.enabled; return false; }
    for (const auto& g : layout_.gargoyles)
        if (g.reference == reference) {
            // gargoyle.Trigger -> state green: change2green, Sleep(1), growl.
            // Class default ignoreCutCam=True, so there is no setCutCamera.
            if (green_.insert(reference).second) growl_due_[reference] = 1.0F;
            return true;
        }
    for (const auto& f : layout_.flashes)
        if (f.reference == reference) { ++requests_.flashes; return true; }
    return false;
}

bool Director::ApplyCutsceneTrigger(std::string_view tag) {
    if (!loaded_) return false;
    const auto folded = Fold(tag);
    bool handled = false;
    for (const auto& h : layout_.house_points)
        if (h.tag == folded) handled = Apply({MapEventKind::actor_trigger, h.reference, h.tag, {}, true}) || handled;
    return handled;
}

void Director::UnTouch(const ProximityTriggerInfo& trigger) {
    // Engine.Trigger.UnTouch -> UnTrigger every actor tagged Event.
    for (const auto& r : trigger.receivers) {
        if (destroyed_.contains(r.reference)) continue;
        if (r.kind == ReceiverKind::mover && r.state == "triggercontrol") requests_.close_movers.push_back(r.reference);
        else if (r.kind == ReceiverKind::light) {
            for (const auto& l : layout_.lights)
                if (l.reference == r.reference) {
                    // lights_ only backs LightLevel and the save bank; the drawn
                    // glow is world_fx's, which the scene UnTriggers from this list.
                    UnTriggerLight(lights_[r.reference], l);
                    requests_.untrigger_lights.push_back(r.reference);
                }
        } else if (r.kind == ReceiverKind::wind) {
            for (const auto& w : layout_.winds) if (w.reference == r.reference) UnTriggerLight(winds_[r.reference], WindAsLight(w));
        }
    }
}

void Director::Advance(float seconds, const HarryState& harry) {
    if (!loaded_ || !std::isfinite(seconds) || seconds < 0) return;
    seconds = std::min(seconds, 1.0F);
    // Ramps and timers.
    for (auto& [reference, ramp] : lights_) dungeonb::Advance(ramp, seconds);
    for (auto& [reference, ramp] : winds_) dungeonb::Advance(ramp, seconds);
    for (auto& [reference, due] : growl_due_) {
        if (due < 0) continue;
        due -= seconds;
        if (due <= 0) { due = -1; requests_.sounds.push_back({reference, std::string(kGrowlSound)}); }
    }
    // Barons, sub-stepped so a long frame cannot skip a nav point or contact.
    float remaining = seconds;
    while (remaining > 0) {
        const float step = std::min(remaining, kMaximumStep);
        remaining -= step;
        for (auto& [reference, baron] : barons_) {
            const auto* info = layout_.FindBaron(reference);
            if (!info) continue;
            if (baron.phase == BaronPhase::stunned) {
                baron.stun_left -= step;
                if (baron.stun_left <= 0) { baron.stun_left = 0; baron.phase = BaronPhase::patrol; }
                continue;
            }
            if (baron.phase != BaronPhase::patrol || info->route_points.empty()) continue;
            if (baron.target >= info->route_points.size()) baron.target = 0;
            float travel = info->air_speed * step;
            for (int guard = 0; guard < 4 && travel > 0; ++guard) {
                const auto& goal = info->route_points[baron.target];
                const float dx = goal[0] - baron.location[0], dy = goal[1] - baron.location[1],
                            dz = goal[2] - baron.location[2];
                const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (distance < kNavPointRadius) {
                    // The last point loops to the first only when the route is closed.
                    if (baron.target + 1 < info->route_points.size()) ++baron.target;
                    else if (info->route_closed) baron.target = 0;
                    else { baron.phase = BaronPhase::idle; break; }
                    continue;
                }
                const float move = std::min(travel, distance);
                baron.location[0] += dx / distance * move;
                baron.location[1] += dy / distance * move;
                baron.location[2] += dz / distance * move;
                if (dx != 0 || dy != 0)
                    baron.yaw_units = static_cast<float>(std::atan2(dy, dx) * 32768.0 / std::numbers::pi);
                travel -= move;
            }
            // BloodyBaron patrol Tick: Harry within CollisionRadius (centre to
            // centre, 3D) takes nGhostDamage, then the Baron is stunned.
            if (harry.alive && !harry.in_cutscene && Distance(baron.location, harry.location) < info->radius) {
                requests_.damage += info->damage;
                float px = harry.location[0] - baron.location[0], py = harry.location[1] - baron.location[1];
                const float length = std::sqrt(px * px + py * py);
                if (length > 0.001F) { px /= length; py /= length; } else { px = 1; py = 0; }
                requests_.push_direction = {px, py, 0};
                baron.phase = BaronPhase::stunned;
                baron.stun_left = stun_seconds_;
            }
        }
        // Baron class-proximity triggers: enter -> Touch, leave -> UnTouch.
        for (const auto& t : layout_.proximity_triggers) {
            for (const auto& [reference, baron] : barons_) {
                const auto* info = layout_.FindBaron(reference);
                if (!info || t.proximity_class != "bloodybaron") continue;
                const bool active = baron.phase != BaronPhase::destroyed;
                const bool now = active && Overlap(baron.location, info->radius, info->height, t.location, t.radius, t.height);
                const auto key = std::make_pair(t.reference, reference);
                const bool before = inside_.contains(key);
                if (now && !before) { inside_.insert(key); requests_.touch_triggers.push_back(t.reference); }
                else if (!now && before) { inside_.erase(key); UnTouch(t); }
            }
        }
    }
    if (!harry.alive) return;
    // Ingredient pickups (HProps.Dittany / FlobberwormMucus Touch): set the
    // travel flag, squish, destroy -> Decoration.Destroyed fires Event.
    for (const auto& p : layout_.pickups) {
        if (destroyed_.contains(p.reference)) continue;
        if (!Overlap(harry.location, harry.radius, harry.height, p.location, p.radius, p.height)) continue;
        if (p.kind == Ingredient::dittany) travel_.has_dittany = true; else travel_.has_mucus = true;
        requests_.sounds.push_back({p.reference, std::string(kSquishSound)});
        requests_.pickups.push_back(p.reference);
        Destroy(p.reference);
        if (!p.event.empty()) requests_.signal_actors.push_back(p.reference);
    }
    // DestroyTrigger Touch by Harry (TT_PlayerProximity): destroy every actor
    // tagged Events[i], then itself.
    for (const auto& d : layout_.destroy_triggers) {
        if (destroyed_.contains(d.reference)) continue;
        if (!Overlap(harry.location, harry.radius, harry.height, d.location, d.radius, d.height)) continue;
        for (const auto victim : d.victims) Destroy(victim);
        destroyed_.insert(d.reference);
    }
    // bPainZone without a DamageType: Pawn.PainTimer uses 'ZonePain', which
    // Harry.TakeDamage turns into hit_InstantPitDeath. Once per zone entry.
    if (harry.zone != zone_) {
        zone_ = harry.zone;
        if (const auto* zone = layout_.FindPainZone(zone_); zone && zone->damage_per_second > 0) requests_.pit_death = true;
    }
}

DirectorRequests Director::Drain() {
    auto result = std::move(requests_);
    requests_ = {};
    return result;
}

std::vector<BaronPose> Director::Poses() const {
    std::vector<BaronPose> result;
    for (const auto& [reference, baron] : barons_) {
        BaronPose pose;
        pose.reference = reference;
        pose.location = baron.location;
        pose.yaw_units = baron.yaw_units;
        pose.visible = baron.phase != BaronPhase::destroyed;
        if (baron.phase == BaronPhase::stunned) { pose.clip = "Reaction2Harry"; pose.loop = false; }
        else pose.clip = baron.phase == BaronPhase::idle ? "float" : "Float";
        result.push_back(pose);
    }
    return result;
}

const Baron* Director::FindBaron(std::int32_t reference) const {
    const auto found = barons_.find(reference);
    return found == barons_.end() ? nullptr : &found->second;
}
float Director::LightLevel(std::int32_t reference) const {
    const auto found = lights_.find(reference);
    return found == lights_.end() ? 1.0F : found->second.level;
}
float Director::WindLevel(std::int32_t reference) const {
    const auto found = winds_.find(reference);
    return found == winds_.end() ? 0.0F : found->second.level;
}
bool Director::Emitting(std::int32_t reference) const {
    const auto found = emitting_.find(reference);
    return found != emitting_.end() && found->second && !destroyed_.contains(reference);
}
bool Director::GargoyleGreen(std::int32_t reference) const { return green_.contains(reference); }
bool Director::Destroyed(std::int32_t reference) const { return destroyed_.contains(reference); }
bool Director::InsideProximity(std::int32_t trigger) const {
    return std::ranges::any_of(inside_, [&](const auto& pair) { return pair.first == trigger; });
}

std::string Director::Serialize() const {
    if (!loaded_) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9);
    out << "DB1 " << layout_.fingerprint << ' ' << (travel_.has_dittany ? 1 : 0) << ' ' << (travel_.has_mucus ? 1 : 0)
        << ' ' << zone_ << ' ' << barons_.size();
    for (const auto& [reference, b] : barons_)
        out << ' ' << reference << ' ' << static_cast<unsigned>(b.phase) << ' ' << b.target << ' ' << b.location[0] << ' '
            << b.location[1] << ' ' << b.location[2] << ' ' << b.yaw_units << ' ' << b.stun_left;
    out << ' ' << lights_.size();
    for (const auto& [reference, r] : lights_) out << ' ' << reference << ' ' << r.level << ' ' << r.target;
    out << ' ' << winds_.size();
    for (const auto& [reference, r] : winds_) out << ' ' << reference << ' ' << r.level << ' ' << r.target;
    out << ' ' << emitting_.size();
    for (const auto& [reference, on] : emitting_) out << ' ' << reference << ' ' << (on ? 1 : 0);
    const auto set = [&](const std::set<std::int32_t>& values) {
        out << ' ' << values.size();
        for (const auto v : values) out << ' ' << v;
    };
    set(green_);
    set(destroyed_);
    set(given_points_);
    out << ' ' << inside_.size();
    for (const auto& [trigger, baron] : inside_) out << ' ' << trigger << ' ' << baron;
    auto result = out.str();
    return result.size() <= kMaximumSaveBytes ? result : std::string{};
}

bool Director::Restore(std::string_view state) {
    if (!loaded_ || state.empty() || state.size() > kMaximumSaveBytes) return false;
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    std::string magic;
    std::uint64_t fingerprint = 0;
    int dittany = 0, mucus = 0;
    std::int32_t zone = 0;
    std::size_t count = 0;
    if (!(in >> magic >> fingerprint >> dittany >> mucus >> zone >> count) || magic != "DB1" ||
        fingerprint != layout_.fingerprint || dittany < 0 || dittany > 1 || mucus < 0 || mucus > 1 ||
        count != barons_.size()) return false;
    Director next = *this;
    next.requests_ = {};
    next.travel_ = {dittany == 1, mucus == 1};
    next.zone_ = zone;
    const auto finite = [](float v) { return std::isfinite(v) && std::fabs(v) < 1.0e6F; };
    for (std::size_t i = 0; i < count; ++i) {
        std::int32_t reference = 0;
        unsigned phase = 0;
        std::size_t target = 0;
        Baron b;
        if (!(in >> reference >> phase >> target >> b.location[0] >> b.location[1] >> b.location[2] >> b.yaw_units >> b.stun_left))
            return false;
        const auto* info = layout_.FindBaron(reference);
        if (!info || phase > static_cast<unsigned>(BaronPhase::destroyed) ||
            (target >= info->route.size() && !(target == 0 && info->route.empty())) ||
            !finite(b.location[0]) || !finite(b.location[1]) || !finite(b.location[2]) || !finite(b.yaw_units) ||
            !std::isfinite(b.stun_left) || b.stun_left < 0 || b.stun_left > 30) return false;
        b.phase = static_cast<BaronPhase>(phase);
        b.target = target;
        next.barons_[reference] = b;
    }
    const auto ramps = [&](std::map<std::int32_t, LightRamp>& target) {
        std::size_t n = 0;
        if (!(in >> n) || n != target.size()) return false;
        for (std::size_t i = 0; i < n; ++i) {
            std::int32_t reference = 0;
            float level = 0, aim = 0;
            if (!(in >> reference >> level >> aim) || !target.contains(reference) || !std::isfinite(level) ||
                !std::isfinite(aim) || level < 0 || level > 1 || aim < 0 || aim > 1) return false;
            target[reference].level = level;
            target[reference].target = aim;
        }
        return true;
    };
    if (!ramps(next.lights_) || !ramps(next.winds_)) return false;
    std::size_t n = 0;
    if (!(in >> n) || n != next.emitting_.size()) return false;
    for (std::size_t i = 0; i < n; ++i) {
        std::int32_t reference = 0;
        int on = 0;
        if (!(in >> reference >> on) || !next.emitting_.contains(reference) || on < 0 || on > 1) return false;
        next.emitting_[reference] = on == 1;
    }
    const auto read_set = [&](std::set<std::int32_t>& target, auto&& valid) {
        std::size_t size = 0;
        if (!(in >> size) || size > kMaximumActors) return false;
        target.clear();
        for (std::size_t i = 0; i < size; ++i) {
            std::int32_t v = 0;
            if (!(in >> v) || !valid(v) || !target.insert(v).second) return false;
        }
        return true;
    };
    const auto is_gargoyle = [&](std::int32_t v) {
        return std::ranges::any_of(layout_.gargoyles, [&](const GargoyleInfo& g) { return g.reference == v; });
    };
    const auto is_points = [&](std::int32_t v) {
        return std::ranges::any_of(layout_.house_points, [&](const HousePointsInfo& h) { return h.reference == v; });
    };
    if (!read_set(next.green_, is_gargoyle) || !read_set(next.destroyed_, [](std::int32_t v) { return v > 0; }) ||
        !read_set(next.given_points_, is_points)) return false;
    std::size_t pairs = 0;
    if (!(in >> pairs) || pairs > layout_.proximity_triggers.size() * std::max<std::size_t>(1, barons_.size())) return false;
    next.inside_.clear();
    for (std::size_t i = 0; i < pairs; ++i) {
        std::int32_t trigger = 0, baron = 0;
        if (!(in >> trigger >> baron) || !next.barons_.contains(baron) ||
            std::ranges::none_of(layout_.proximity_triggers, [&](const ProximityTriggerInfo& t) { return t.reference == trigger; }) ||
            !next.inside_.insert({trigger, baron}).second) return false;
    }
    in >> std::ws;
    if (!in.eof()) return false;
    // A restored gargoyle has already growled.
    next.growl_due_.clear();
    for (const auto g : next.green_) next.growl_due_[g] = -1;
    *this = std::move(next);
    return true;
}

}  // namespace hpvr::quest::dungeonb
