#include "hpvr/quest_creature_director.h"

#include <cstring>
#include <sstream>

namespace hpvr::quest::creature_sys {
namespace {

std::string Fold(std::string_view value) {
    std::string out(value);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return out;
}

const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor, std::string_view name, std::int64_t index = 0) {
    for (const auto& p : actor.serialized_properties) {
        if (Fold(p.name) != name) continue;
        if (std::max<std::int64_t>(0, p.array_index) == index) return &p;
    }
    return nullptr;
}
float Float(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback, std::int64_t index = 0) {
    const auto* p = Property(actor, name, index);
    if (!p || p->value.size() != 4) return fallback;
    float value = 0;
    std::memcpy(&value, p->value.data(), 4);
    return std::isfinite(value) ? value : fallback;
}
int Int(const wand::Hp1ActorVisual& actor, std::string_view name, int fallback) {
    const auto* p = Property(actor, name);
    if (!p || p->value.size() != 4) return fallback;
    std::int32_t value = 0;
    std::memcpy(&value, p->value.data(), 4);
    return value;
}
int Byte(const wand::Hp1ActorVisual& actor, std::string_view name, int fallback) {
    const auto* p = Property(actor, name);
    return p && p->value.size() == 1 ? p->value[0] : fallback;
}
bool Bool(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Property(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
std::string Name(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    if (!p || !p->text_value_serialized) return {};
    auto value = Fold(p->text_value);
    return value == "none" ? std::string() : value;
}
Vec3 Location(const wand::Hp1ActorVisual& actor) {
    return {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
}
float Yaw(const wand::Hp1ActorVisual& actor) {
    return static_cast<float>(actor.rotation_units[1]) * kRotationUnitsToRadians;
}
std::string TagOf(const wand::Hp1ActorVisual& actor, std::string_view folded_class) {
    // Actor.Tag defaults to the class name, as MapEventGraph assumes.
    if (!actor.tag.empty()) { auto t = Fold(actor.tag); return t == "none" ? std::string() : t; }
    const auto dot = folded_class.find_last_of('.');
    return std::string(dot == std::string_view::npos ? folded_class : folded_class.substr(dot + 1));
}
bool Positive(float value, float maximum) { return std::isfinite(value) && value >= 0 && value <= maximum; }

}  // namespace

bool LoadCreatureCensus(const wand::Hp1ActorVisualCensus& census, CreatureCensus& output,
                        const std::map<std::int32_t, std::uint8_t>* zone_of_actor, std::string* error) {
    const auto fail = [&](std::string why) { if (error) *error = std::move(why); return false; };
    if (census.status != wand::Hp1ProfileStatus::ok) return fail("census not ok");
    CreatureCensus result;
    std::map<std::string, std::int32_t> by_name;
    std::map<std::string, Vec3> location_by_name;
    for (const auto& a : census.actors) {
        by_name.emplace(Fold(a.object_name), a.actor_reference);
        location_by_name.emplace(Fold(a.object_name), Location(a));
    }
    const auto named = [&](const std::string& name) {
        const auto it = by_name.find(name);
        return it == by_name.end() ? 0 : it->second;
    };
    for (const auto& a : census.actors) {
        const auto cls = Fold(a.qualified_class_name);
        const auto ref = a.actor_reference;
        const auto pos = Location(a);
        if (!Finite(pos)) continue;
        const auto keep = [&] { result.class_of[ref] = cls; };
        if (cls == "hog2.venomoustent2") {
            TentaculaHeadConfig h;
            h.actor = ref; h.position = pos; h.yaw = Yaw(a);
            h.draw_scale = a.draw_scale_serialized ? a.draw_scale : 1.0F;
            h.collision_radius = a.collision_radius_serialized ? a.collision_radius : 5.0F;
            h.tag = TagOf(a, cls); h.event = Fold(a.event); if (h.event == "none") h.event.clear();
            h.link = Name(a, "vt_1_2_linkname");
            h.type = Byte(a, "evttype", 0) == 1 ? TentaculaType::Large : TentaculaType::Small;
            h.start_delay = Float(a, "fstartdelay", 1);
            h.head_extend_time = Float(a, "fheadextendtime", 1.1F);
            h.attack_radius_from_mouth = Float(a, "fattackradiusfrommouth", 20);
            h.attack_distance_to_mouth = Float(a, "fattackdistancetomouth", 110);
            h.idle_attack_distance_to_mouth = Float(a, "fidleattackdistancetomouth", 15);
            h.idle_radius_from_mouth = Float(a, "fidleradiusfrommouth", 30);
            h.wilt_time = Float(a, "wilttime", 3); h.wilt_time_max = Float(a, "wilttimemax", 6);
            h.stun_time = Float(a, "stuntime", 3); h.stun_time_max = Float(a, "stuntimemax", 8);
            h.damage = static_cast<unsigned>(std::clamp(Int(a, "ivtdamageamount", 5), 0, 1000));
            h.rotate_range = static_cast<float>(std::clamp(Int(a, "degreerotaterange", 20), 0, 180)) * kTau / 360.0F;
            h.individually_targetable = Bool(a, "bindividuallytargetable", false);
            if (auto idle = Name(a, "idleanimname"); !idle.empty()) h.idle_clip = idle;
            for (const auto& p : a.serialized_properties) {
                if (Fold(p.name) != "timingdata" || p.value.size() != 8) continue;
                const auto index = std::max<std::int64_t>(0, p.array_index);
                if (index >= 6) return fail("timingData index");
                std::memcpy(h.timing[static_cast<std::size_t>(index)].data(), p.value.data(), 8);
            }
            for (const auto& t : h.timing) if (!Positive(t[0], 600) || !Positive(t[1], 20)) return fail("timingData value");
            if (!Positive(h.draw_scale, 20) || h.draw_scale == 0 || !Positive(h.start_delay, 600) ||
                !Positive(h.wilt_time, 100000) || !Positive(h.stun_time, 100000) ||
                !Positive(h.wilt_time_max, 100000) || !Positive(h.stun_time_max, 100000)) return fail("VT2 tuning");
            result.heads.push_back(std::move(h)); keep();
        } else if (cls == "hog2.venomoustent1") {
            TentaculaRootConfig r;
            r.actor = ref; r.position = pos;
            r.collision_radius = a.collision_radius_serialized ? a.collision_radius : 70.0F;
            r.collision_height = a.collision_height_serialized ? a.collision_height : 42.0F;
            r.tag = TagOf(a, cls);
            r.link = Name(a, "vt_1_2_linkname");
            r.type = Byte(a, "evttype", 0) == 1 ? TentaculaType::Large : TentaculaType::Small;
            r.affect_range = Float(a, "faffectvt2sinthisrange", 60);
            r.wilt_time = Float(a, "wilttime", 3); r.wilt_time_max = Float(a, "wilttimemax", 6);
            r.stun_time = Float(a, "stuntime", 3); r.stun_time_max = Float(a, "stuntimemax", 8);
            r.bump_damage = !(a.block_players_serialized && !a.block_players) && !(a.collide_actors_serialized && !a.collide_actors);
            if (auto idle = Name(a, "idleanimname"); !idle.empty()) r.idle_clip = idle;
            if (!Positive(r.affect_range, 100000) || !Positive(r.wilt_time, 100000) || !Positive(r.stun_time, 100000))
                return fail("VT1 tuning");
            result.roots.push_back(std::move(r)); keep();
        } else if (cls == "hog2.devilssnare") {
            DevilsSnareConfig s;
            s.actor = ref; s.position = pos;
            s.overall_speed = Float(a, "foverallsnarespeed", 0.75F);
            s.grow_speed = Float(a, "fgrowspeedmultiplier", 0.2F);
            s.recede_speed = Float(a, "frecedespeedmultiplier", 0.4F);
            s.wilted_time = Float(a, "fwiltedtime", 15);
            s.target_only_when_fully_grown = Bool(a, "btargetonlywhenfullygrown", false);
            if (a.collision_radius_serialized) s.collision_radius = a.collision_radius;
            if (a.collision_height_serialized) s.collision_height = a.collision_height;
            if (!Positive(s.collision_radius, 4096) || !Positive(s.collision_height, 4096)) return fail("snare collision");
            if (!Positive(s.overall_speed, 100) || s.overall_speed == 0 || !Positive(s.wilted_time, 1e6F)) return fail("snare tuning");
            result.snares.push_back(s); keep();
        } else if (cls == "hog2.devilssnareencounter") {
            DevilsSnareEncounterConfig e;
            e.actor = ref; e.position = pos; e.tag = TagOf(a, cls);
            e.defeated_event = Name(a, "trigeventwhendefeated");
            e.time_limit = Float(a, "ftimelimit", 30);
            e.slave = Bool(a, "bslavesnare", false);
            e.randomize_plants = Bool(a, "brandomizeplants", true);
            result.encounters.push_back(std::move(e)); keep();
        } else if (cls == "hub2.spikybush") {
            SpikyBushConfig b;
            b.actor = ref; b.position = pos; b.yaw = Yaw(a);
            b.draw_scale = a.draw_scale_serialized ? a.draw_scale : 2.4F;
            b.collision_radius = a.collision_radius_serialized ? a.collision_radius : 48.0F;
            b.collision_height = a.collision_height_serialized ? a.collision_height : 48.0F;
            result.bushes.push_back(b); keep();
        } else if (cls == "hog2.doxie1") {
            DoxieConfig d;
            d.actor = ref; d.position = pos; d.yaw = Yaw(a); d.tag = TagOf(a, cls);
            d.air_speed = Float(a, "airspeed", 200);
            d.start_strength = Float(a, "startstrength", 1);
            d.damage = Float(a, "ndoxiedamage", 5);
            d.attack_delay = Float(a, "nattackdelay", 0);
            d.attack_on_sight = Bool(a, "battackonsight", false);
            d.move_around = Bool(a, "bmovearound", true);
            d.follow_patrol_points = Bool(a, "bfollowpatrolpoints", false);
            d.first_patrol_point = named(Name(a, "firstpatrolpointobjectname"));
            d.nav_point_radius = Float(a, "fnavpointcolradius", 50);
            d.sight_radius = Float(a, "sightradius", 1000);
            if (a.collision_radius_serialized) d.collision_radius = a.collision_radius;
            if (a.collision_height_serialized) d.collision_height = a.collision_height;
            if (auto walk = Name(a, "walkanimname"); !walk.empty()) d.walk_clip = walk;
            if (auto idle = Name(a, "idleanimname"); !idle.empty()) d.idle_clip = idle;
            if (!Positive(d.air_speed, 5000) || d.air_speed == 0 || !Positive(d.damage, 1000) || !Positive(d.attack_delay, 600))
                return fail("doxie tuning");
            result.doxies.push_back(std::move(d)); keep();
        } else if (cls == "hog2.firecrab") {
            FireCrabConfig c;
            c.actor = ref; c.position = pos; c.tag = TagOf(a, cls);
            c.size = static_cast<CrabSize>(std::clamp(Byte(a, "ecrabsize", 1), 0, 2));
            for (std::size_t i = 0; i < 3; ++i) {
                c.ground_speed[i] = Float(a, "crabgroundspeed", c.ground_speed[i], static_cast<std::int64_t>(i));
                c.attack_delay[i] = Float(a, "delaybetweenattacks", c.attack_delay[i], static_cast<std::int64_t>(i));
            }
            c.attack_range = Float(a, "fattackrange", 400);
            c.wakeup_distance = Float(a, "fwakeupdistance", 200);
            c.time_on_back = Float(a, "ftimespentonback", 5);
            c.move_around = Bool(a, "bmovearound", true);
            c.start_asleep = Fold(a.initial_state) == "stateasleep";
            if (!Positive(c.time_on_back, 600) || !Positive(c.attack_range, 100000)) return fail("crab tuning");
            result.crabs.push_back(std::move(c)); keep();
        } else if (cls == "tut1.tut1gnome") {
            GnomeHideConfig g;
            g.actor = ref; g.position = pos; g.tag = TagOf(a, cls);
            g.event = Fold(a.event); if (g.event == "none") g.event.clear();
            if (const auto spot = Name(a, "safespot"); !spot.empty())
                if (const auto it = location_by_name.find(spot); it != location_by_name.end()) { g.has_safespot = true; g.safespot = it->second; }
            if (const auto spot = Name(a, "lookspot"); !spot.empty())
                if (const auto it = location_by_name.find(spot); it != location_by_name.end()) { g.has_lookspot = true; g.lookspot = it->second; }
            g.ground_speed = Float(a, "groundspeed", 150);
            g.attack_delay = Float(a, "fattackdelaytime", 0);
            g.serpentine = Float(a, "serpentinescale", 1);
            g.damage = static_cast<unsigned>(std::clamp(Int(a, "idamagecaused", 2), 0, 1000));
            if (a.collision_radius_serialized) g.collision_radius = a.collision_radius;
            if (a.collision_height_serialized) g.collision_height = a.collision_height;
            if (!Positive(g.ground_speed, 5000) || g.ground_speed == 0 || !Positive(g.attack_delay, 600)) return fail("gnome tuning");
            result.gnomes.push_back(std::move(g)); keep();
        } else if (cls == "engine.patrolpoint") {
            PatrolPoint p;
            p.actor = ref; p.position = pos;
            p.next = named(Name(a, "nextpatrol_objectname"));
            p.pause = Float(a, "pausetime", 0);
            p.patrol_clip = Name(a, "patrolanim");
            p.pause_clip = Name(a, "pauseanim");
            p.event_to_send = Name(a, "eventtosend");
            if (!Positive(p.pause, 3600)) return fail("patrol pause");
            result.patrol_points.push_back(std::move(p));
        } else if (cls == "hpbase.triggersetbasecharonpatrolpath") {
            PatrolTrigger t;
            t.actor = ref; t.tag = TagOf(a, cls); t.event = Fold(a.event);
            t.destination = named(Name(a, "destpatrolpoint_objectname"));
            if (!t.event.empty() && t.event != "none" && t.destination) { result.patrol_triggers.push_back(std::move(t)); keep(); }
        } else if (cls == "hpbase.reroutepatrolpointtrigger") {
            PatrolReroute r;
            r.actor = ref;
            r.source = named(Name(a, "sourcepatrolpoint_objectname"));
            r.destination = named(Name(a, "destpatrolpoint_objectname"));
            if (r.source && r.destination) { result.reroutes.push_back(r); keep(); }
        } else if (cls == "engine.zoneinfo" || cls == "engine.waterzone" || cls == "engine.lavazone" || cls == "engine.slimezone") {
            PainZoneConfig z;
            z.actor = ref; z.tag = TagOf(a, cls);
            z.pain = Bool(a, "bpainzone", false);
            z.neutral = Bool(a, "bneutralzone", false);
            z.damage_per_second = Int(a, "damagepersec", 0);
            z.damage_type = Name(a, "damagetype");
            if (z.damage_per_second == 0 || !zone_of_actor) continue;
            const auto it = zone_of_actor->find(ref);
            if (it == zone_of_actor->end()) continue;
            z.zone = it->second;
            result.pain_zones.push_back(std::move(z)); keep();
        } else if (cls == "engine.specialevent") {
            const auto state = Fold(a.initial_state);
            if (state != "damageinstigator" && state != "killinstigator") continue;
            SpecialDamageConfig s;
            s.actor = ref; s.tag = TagOf(a, cls);
            s.damage = Int(a, "damage", 0);
            s.damage_type = Name(a, "damagetype");
            s.kill = state == "killinstigator";
            result.special_damage.push_back(std::move(s)); keep();
        } else if (cls == "engine.blockplayer" || cls == "engine.blockall") {
            BlockerConfig b;
            b.actor = ref; b.tag = TagOf(a, cls); b.position = pos;
            b.rotation = {static_cast<float>(a.rotation_units[0]) * kRotationUnitsToRadians, Yaw(a),
                          static_cast<float>(a.rotation_units[2]) * kRotationUnitsToRadians};
            const int shape = Byte(a, "collidetype", 0);
            b.shape = shape == 1 ? BlockerShape::OrientedCylinder : shape == 2 ? BlockerShape::Box : BlockerShape::AlignedCylinder;
            if (a.collision_radius_serialized) b.radius = a.collision_radius;
            if (a.collision_height_serialized) b.height = a.collision_height;
            b.width = Float(a, "collisionwidth", b.radius);
            b.blocks_actors = cls == "engine.blockall";
            b.blocks_players = a.block_players_serialized ? a.block_players : true;
            b.collide = a.collide_actors_serialized ? a.collide_actors : true;
            if (!Positive(b.radius, 100000) || !Positive(b.height, 100000) || !Positive(b.width, 100000)) return fail("blocker size");
            result.blockers.push_back(std::move(b)); keep();
        }
    }
    for (const auto& p : result.patrol_points)
        if (p.next && !FindPatrolPoint(result.patrol_points, p.next)) return fail("patrol link");
    output = std::move(result);
    return true;
}

void CreatureDirector::Clear() {
    tentacula_.Clear(); snares_.Clear(); bushes_.Clear(); doxies_.Clear(); crabs_.Clear(); gnomes_.Clear();
    pain_.Clear(); special_.Clear(); blockers_.Clear();
    patrol_triggers_.clear(); reroutes_.clear(); points_.clear(); class_of_.clear(); effects_.clear();
    fingerprint_ = 0;
}

bool CreatureDirector::Load(const CreatureCensus& census, std::uint32_t seed) {
    Clear();
    for (const auto& h : census.heads) tentacula_.AddHead(h);
    for (const auto& r : census.roots) tentacula_.AddRoot(r);
    for (const auto& s : census.snares) snares_.AddPlant(s);
    for (const auto& e : census.encounters) snares_.AddEncounter(e);
    snares_.Begin(seed);
    for (const auto& b : census.bushes) bushes_.Add(b);
    points_ = census.patrol_points;
    doxies_.SetPatrolPoints(points_);
    for (const auto& d : census.doxies) doxies_.Add(d);
    for (const auto& c : census.crabs) crabs_.Add(c);
    for (const auto& g : census.gnomes) gnomes_.Add(g);
    for (const auto& z : census.pain_zones) pain_.Add(z);
    for (const auto& s : census.special_damage) special_.Add(s);
    for (const auto& b : census.blockers) blockers_.Add(b);
    patrol_triggers_ = census.patrol_triggers;
    reroutes_ = census.reroutes;
    class_of_ = census.class_of;
    fingerprint_ = 1469598103934665603ULL;
    for (const auto& [actor, cls] : class_of_) {
        for (const char c : std::to_string(actor) + cls) { fingerprint_ ^= static_cast<unsigned char>(c); fingerprint_ *= 1099511628211ULL; }
    }
    return true;
}

void CreatureDirector::SetClips(std::string_view c, const ClipTable& clips) {
    // A mesh-less class must not erase durations another class loaded.
    if (clips.seconds.empty()) return;
    if (c == "hog2.venomoustent1") tentacula_.SetRootClips(clips);
    else if (c == "hog2.venomoustent2") tentacula_.SetHeadClips(clips);
    else if (c == "hog2.devilssnare") snares_.SetPlantClips(clips);
    else if (c == "hog2.devilssnareencounter") snares_.SetEncounterClips(clips);
    else if (c == "hub2.spikybush") bushes_.SetClips(clips);
    else if (c == "hog2.doxie1") doxies_.SetClips(clips);
    else if (c == "hog2.firecrab") crabs_.SetClips(clips);
    else if (c == "tut1.tut1gnome") gnomes_.SetClips(clips);
}

bool CreatureDirector::Owns(std::int32_t actor) const { return class_of_.contains(actor); }

std::vector<SpellTargetInfo> CreatureDirector::SpellTargets() const {
    std::vector<SpellTargetInfo> out;
    std::vector<Pose> poses = Poses();
    for (const auto& pose : poses) {
        const auto it = class_of_.find(pose.actor);
        if (it == class_of_.end() || !pose.visible) continue;
        SpellTargetInfo t;
        t.actor = pose.actor;
        t.position = pose.position;
        t.targetable = pose.targetable;
        const auto& c = it->second;
        if (c == "hog2.venomoustent2") {
            t.vulnerable = Spell::Incendio;
            for (const auto& h : tentacula_.heads()) if (h.config.actor == pose.actor) {
                // The head reaches out along its facing: aim at the mouth.
                t.position = Plus(h.config.position, Scale(Vec3{std::cos(h.yaw), std::sin(h.yaw), 0},
                                                         h.config.attack_distance_to_mouth * h.config.draw_scale * 0.6F));
                t.radius = std::max(h.config.attack_radius_from_mouth, h.config.collision_radius) * h.config.draw_scale;
                t.height = t.radius;
            }
        } else if (c == "hog2.venomoustent1") {
            t.vulnerable = Spell::Incendio;
            for (const auto& r : tentacula_.roots()) if (r.config.actor == pose.actor) { t.radius = r.config.collision_radius; t.height = r.config.collision_height; }
        } else if (c == "hog2.devilssnare") {
            t.vulnerable = Spell::Incendio;
            for (const auto& p : snares_.plants()) if (p.config.actor == pose.actor) { t.radius = p.config.collision_radius; t.height = p.config.collision_height; }
        } else if (c == "hub2.spikybush") {
            t.vulnerable = Spell::Incendio;
            for (const auto& b : bushes_.bushes()) if (b.config.actor == pose.actor) { t.radius = b.config.collision_radius; t.height = b.config.collision_height; }
        } else if (c == "hog2.doxie1") {
            t.vulnerable = Spell::Flipendo; t.radius = 22; t.height = 22;
        } else if (c == "hog2.firecrab") {
            t.vulnerable = Spell::Flipendo; t.radius = 30; t.height = 20;
        } else if (c == "tut1.tut1gnome") {
            t.vulnerable = Spell::Flipendo; t.radius = 20; t.height = 20;
        } else {
            continue;
        }
        out.push_back(t);
    }
    return out;
}

bool CreatureDirector::ApplySpell(std::int32_t actor, Spell spell, const Context& context) {
    if (tentacula_.ApplySpell(actor, spell, effects_)) return true;
    if (snares_.ApplySpell(actor, spell, effects_)) return true;
    if (bushes_.ApplySpell(actor, spell, context, effects_)) return true;
    if (doxies_.ApplySpell(actor, spell, effects_)) return true;
    if (crabs_.ApplySpell(actor, spell, context, effects_)) return true;
    if (gnomes_.ApplySpell(actor, spell, effects_)) return true;
    return false;
}

bool CreatureDirector::TriggerActor(std::int32_t actor, const Context& context) {
    const auto it = class_of_.find(actor);
    if (it == class_of_.end()) return false;
    const auto& c = it->second;
    if (special_.TriggerActor(actor, context.cutscene, effects_)) return true;
    if (pain_.TriggerActor(actor)) return true;
    for (const auto& t : patrol_triggers_) {
        if (t.actor != actor) continue;
        (void)doxies_.SetOnPatrolPath(t.event, t.destination);
        return true;
    }
    for (const auto& r : reroutes_) {
        if (r.actor != actor) continue;
        for (auto& p : points_) if (p.actor == r.source) p.next = r.destination;
        doxies_.SetPatrolPoints(points_);
        return true;
    }
    if (c == "hog2.doxie1") return doxies_.TriggerActor(actor);
    if (c == "hog2.venomoustent2") {
        for (auto& h : tentacula_.mutable_heads()) if (h.config.actor == actor) h.goto_idle = true;
        return true;
    }
    if (c == "hog2.devilssnareencounter") {
        for (const auto& e : snares_.encounters())
            if (e.config.actor == actor) { (void)snares_.Trigger(e.config.tag, effects_); break; }
        return true;
    }
    if (c == "tut1.tut1gnome") return gnomes_.TriggerActor(actor, context);
    return false;
}

bool CreatureDirector::Trigger(std::string_view tag, const Context& context) {
    if (tag.empty()) return false;
    bool any = false;
    any |= special_.Trigger(tag, context.cutscene, effects_);
    any |= pain_.Trigger(tag);
    for (const auto& t : patrol_triggers_)
        if (t.tag == tag) { (void)doxies_.SetOnPatrolPath(t.event, t.destination); any = true; }
    any |= doxies_.Trigger(tag);
    any |= tentacula_.Trigger(tag);
    any |= snares_.Trigger(tag, effects_);
    any |= gnomes_.Trigger(tag, context);
    return any;
}

bool CreatureDirector::ActorZonePain(std::int32_t actor) { return crabs_.ZonePain(actor); }

void CreatureDirector::Advance(float seconds, const Context& context, const ZoneSample& harry_zones) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    tentacula_.Advance(seconds, context, effects_);
    snares_.Advance(seconds, effects_);
    bushes_.Advance(seconds, context, effects_);
    doxies_.Advance(seconds, context, effects_);
    crabs_.Advance(seconds, context, effects_);
    gnomes_.Advance(seconds, context, effects_);
    pain_.Advance(seconds, harry_zones, context.cutscene, effects_);
}

std::vector<Effect> CreatureDirector::DrainEffects() {
    std::vector<Effect> out;
    out.swap(effects_);
    return out;
}

std::vector<Pose> CreatureDirector::Poses() const {
    std::vector<Pose> out;
    tentacula_.Poses(out);
    snares_.Poses(out);
    bushes_.Poses(out);
    doxies_.Poses(out);
    crabs_.Poses(out);
    gnomes_.Poses(out);
    return out;
}

std::string CreatureDirector::Serialize() const {
    std::ostringstream body;
    std::size_t count = 0;
    const auto put = [&](char kind, std::int32_t actor) { body << ' ' << kind << actor; ++count; };
    if (snares_.defeated()) put('S', 0);
    for (const auto& b : bushes_.bushes()) if (!SpikyBushField::Armed(b)) put('B', b.config.actor);
    for (const auto& d : doxies_.doxies()) if (d.phase == DoxiePhase::Gone || d.phase == DoxiePhase::Kill) put('D', d.config.actor);
    for (const auto& c : crabs_.crabs()) if (c.phase == CrabPhase::Destroyed) put('C', c.config.actor);
    for (const auto& g : gnomes_.gnomes()) if (g.event_sent) put('G', g.config.actor);
    std::ostringstream out;
    out << "CR1 " << fingerprint_ << ' ' << count << body.str();
    return out.str();
}

bool CreatureDirector::Restore(std::string_view state) {
    if (state.size() > 65536) return false;
    std::istringstream in{std::string(state)};
    std::string magic;
    std::uint64_t fingerprint = 0;
    std::size_t count = 0;
    if (!(in >> magic >> fingerprint >> count) || magic != "CR1" || fingerprint != fingerprint_ || count > 4096) return false;
    std::vector<std::pair<char, std::int32_t>> items;
    for (std::size_t i = 0; i < count; ++i) {
        std::string token;
        if (!(in >> token) || token.size() < 2) return false;
        const char kind = token[0];
        std::int32_t actor = 0;
        try { actor = std::stoi(token.substr(1)); } catch (...) { return false; }
        if (kind != 'S' && !class_of_.contains(actor)) return false;
        items.emplace_back(kind, actor);
    }
    std::string extra;
    if (in >> extra) return false;
    for (const auto& [kind, actor] : items) {
        switch (kind) {
            case 'S': snares_.RestoreDefeated(); break;
            case 'B': (void)bushes_.RestoreWithered(actor); break;
            case 'D':
                for (auto& d : doxies_.mutable_doxies())
                    if (d.config.actor == actor) { d.phase = DoxiePhase::Gone; d.defeated_sent = true; }
                break;
            case 'C': (void)crabs_.ZonePain(actor); break;
            case 'G': (void)gnomes_.RestoreDefeated(actor); break;
            default: return false;
        }
    }
    return true;
}

}  // namespace hpvr::quest::creature_sys
