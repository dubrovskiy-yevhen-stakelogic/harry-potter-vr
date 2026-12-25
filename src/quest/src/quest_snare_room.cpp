#include "hpvr/quest_snare_room.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace hpvr::quest::snare {
namespace {

using creature_sys::BlockerConfig;
using creature_sys::BlockerShape;
using creature_sys::kRotationUnitsToRadians;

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
float Float(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback) {
    const auto* p = Property(actor, name);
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
std::optional<Vec3> Vector(const wand::Hp1ActorVisual& actor, std::string_view name, std::int64_t index) {
    const auto* p = Property(actor, name, index);
    if (!p || p->value.size() != 12) return std::nullopt;
    Vec3 v{};
    std::memcpy(v.data(), p->value.data(), 12);
    if (!creature_sys::Finite(v)) return std::nullopt;
    return v;
}
Vec3 Location(const wand::Hp1ActorVisual& a) { return {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z}; }
float Yaw(const wand::Hp1ActorVisual& a) { return static_cast<float>(a.rotation_units[1]) * kRotationUnitsToRadians; }
std::string TagOf(const wand::Hp1ActorVisual& actor, std::string_view folded_class) {
    if (!actor.tag.empty()) { auto t = Fold(actor.tag); return t == "none" ? std::string() : t; }
    const auto dot = folded_class.find_last_of('.');
    return std::string(dot == std::string_view::npos ? folded_class : folded_class.substr(dot + 1));
}
std::string EventOf(const wand::Hp1ActorVisual& actor) {
    auto e = Fold(actor.event);
    return e == "none" ? std::string() : e;
}
bool InRange(float value, float low, float high) { return std::isfinite(value) && value >= low && value <= high; }
std::string Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return std::string(s);
}
bool IsCastScript(std::string_view folded) {
    // "cast<N>script"
    if (!folded.starts_with("cast") || !folded.ends_with("script") || folded.size() <= 10) return false;
    for (const char c : folded.substr(4, folded.size() - 10)) if (c < '0' || c > '9') return false;
    return true;
}

}  // namespace

// Owned scene set-up (see quest_snare_room.h).
namespace {
std::int32_t FindSkeletalMesh(const std::filesystem::path& package, std::string_view folded_name) {
    const auto table = wand::inspect_hp1_package_link_table(package);
    if (table.status != wand::Hp1ProfileStatus::ok) return 0;
    for (const auto& e : table.exports) {
        if (e.object_path.empty() || e.qualified_class_name.find("SkeletalMesh") == std::string::npos) continue;
        if (Fold(e.object_path.back()) == folded_name) return e.reference;
    }
    return 0;
}
}  // namespace

bool LoadOwnedSnareRoom(const std::filesystem::path& root, const wand::Hp1ActorVisualCensus& census, SnareRoom& room,
                        std::uint32_t seed, OwnedSnareRoomReport* report, std::string* error) {
    SnareRoomCensus c;
    if (!LoadSnareRoomCensus(census, c, error)) return false;
    OwnedSnareRoomReport r;
    const auto package = root / "System/HPModels.u";
    creature_sys::SnareRig rig = creature_sys::DefaultSnareRig();
    creature_sys::ClipTable snare_clips, kid_clips;
    if (const auto plant = FindSkeletalMesh(package, "skdevilplant2mesh")) {
        const auto skin = wand::load_hp1_skeletal_skin(package, plant);
        const auto anim = wand::load_hp1_animation(package, skin.census.animation_reference);
        creature_sys::SnareRig owned;
        if (BuildSnareRig(skin, anim, owned)) { rig = std::move(owned); r.owned_rig = true; }
        if (anim.status == wand::Hp1ProfileStatus::ok) snare_clips = ClipsFromAnimation(anim);
    }
    for (const bool ron : {true, false}) {
        const auto mesh = FindSkeletalMesh(package, ron ? "skdevilronmesh" : "skdevilhermionemesh");
        if (!mesh) continue;
        const auto skin = wand::load_hp1_skeletal_skin(package, mesh);
        const auto anim = wand::load_hp1_animation(package, skin.census.animation_reference);
        if (anim.status == wand::Hp1ProfileStatus::ok && kid_clips.seconds.empty()) kid_clips = ClipsFromAnimation(anim);
        if (const auto head = KidHeadOffset(skin, anim, ron ? "Ron" : "Hermione"))
            for (auto& kid : c.kids) if (kid.ron == ron) { kid.head_offset = *head; ++r.kid_heads; }
    }
    if (!room.Load(c, seed)) { if (error) *error = "room director rejected the census"; return false; }
    room.SetRig(rig);
    room.SetSnareClips(snare_clips);
    room.SetKidClips(kid_clips);
    r.snares = c.snares.size(); r.kids = c.kids.size(); r.blockers = c.blockers.size(); r.movers = c.movers.size();
    if (report) *report = r;
    return true;
}

std::string NormalizeLevelStem(std::string_view name) {
    auto stem = Fold(Trim(name));
    if (stem.ends_with(".unr")) stem.resize(stem.size() - 4);
    return stem;
}

bool LoadSnareRoomCensus(const wand::Hp1ActorVisualCensus& census, SnareRoomCensus& output, std::string* error) {
    const auto fail = [&](std::string why) { if (error) *error = std::move(why); return false; };
    if (census.status != wand::Hp1ProfileStatus::ok) return fail("census not ok");
    SnareRoomCensus result;
    std::string fallback_exit;
    for (const auto& a : census.actors) {
        const auto cls = Fold(a.qualified_class_name);
        const auto ref = a.actor_reference;
        const auto pos = Location(a);
        if (!creature_sys::Finite(pos)) continue;
        if (cls == "hog2.devilssnarenew") {
            creature_sys::SnareNewConfig s;
            s.actor = ref; s.tag = TagOf(a, cls); s.position = pos; s.yaw = Yaw(a);
            s.draw_scale = a.draw_scale_serialized ? a.draw_scale : 1.0F;
            s.overall_speed = Float(a, "foverallsnarespeed", 1.0F);
            s.slow_grow_speed = Float(a, "fslowgrowspeed", 0.5F);
            s.fast_grow_speed = Float(a, "ffastgrowspeed", 1.4F);
            s.recede_speed = Float(a, "frecedespeed", 0.6F);
            s.damage = Float(a, "fdamageharryamount", 5.0F);
            s.rotate_range = static_cast<float>(std::clamp(Int(a, "degreerotaterange", 30), 0, 180)) * creature_sys::kTau / 360.0F;
            s.use_head_target = Bool(a, "buseheadtarget", true);
            if (a.collision_radius_serialized) s.collision_radius = a.collision_radius;
            if (a.collision_height_serialized) s.collision_height = a.collision_height;
            if (!InRange(s.draw_scale, 0.01F, 20) || !InRange(s.overall_speed, 0.01F, 100) || !InRange(s.slow_grow_speed, 0.001F, 100) ||
                !InRange(s.fast_grow_speed, 0.001F, 100) || !InRange(s.recede_speed, 0.001F, 100) || !InRange(s.damage, 0, 1000))
                return fail("snare tuning");
            result.snares.push_back(std::move(s));
            result.class_of[ref] = cls;
        } else if (cls == "hog2.sausagerollkidonastick") {
            creature_sys::SnareKidConfig k;
            k.actor = ref; k.tag = TagOf(a, cls); k.event = EventOf(a); k.position = pos; k.yaw = Yaw(a);
            if (const auto* mesh = Property(a, "mesh"); mesh && !mesh->object_path.empty())
                k.ron = Fold(mesh->object_path.back()) == "skdevilronmesh";
            k.initial_frame = std::clamp(Float(a, "animframe", 0.0F), 0.0F, 1.0F);
            result.kids.push_back(std::move(k));
            result.class_of[ref] = cls;
        } else if (cls == "hpbase.bossencountertrigger") {
            EncounterConfig e;
            e.actor = ref; e.tag = TagOf(a, cls); e.event = EventOf(a); e.position = pos; e.yaw = Yaw(a);
            e.can_cast = Bool(a, "bcancast", false);
            e.fixed_face = Bool(a, "bfixedfacedirection", false);
            e.extended_targeting = Bool(a, "bextendedtargetting", false);
            e.dont_need_boss = Bool(a, "bdontneedaboss", false);
            e.lock_onto_boss = Bool(a, "bharryshouldlockontoboss", false);
            result.encounters.push_back(std::move(e));
            result.class_of[ref] = cls;
        } else if (cls == "hpbase.triggerchangeactorprops") {
            ActorPropsConfig t;
            t.actor = ref; t.tag = TagOf(a, cls); t.event = EventOf(a);
            t.collide = std::clamp(Int(a, "inewcolactors", 0), -1, 1);
            t.block_actors = std::clamp(Int(a, "inewblockactors", 0), -1, 1);
            t.block_players = std::clamp(Int(a, "inewblockplayers", 0), -1, 1);
            result.props.push_back(std::move(t));
            result.class_of[ref] = cls;
        } else if (cls == "engine.mover") {
            const auto attach = Name(a, "attachtag");
            if (attach.empty()) continue;
            AttachMoverConfig m;
            m.actor = ref; m.tag = TagOf(a, cls); m.attach_tag = attach;
            m.key1 = Vector(a, "keypos", 1).value_or(Vec3{});
            m.move_time = Float(a, "movetime", 1.0F);   // Engine.Mover default
            m.toggle = Fold(a.initial_state) == "triggertoggle";
            if (!InRange(m.move_time, 0, 3600) || creature_sys::Length(m.key1) > 100000) return fail("mover keys");
            result.movers.push_back(std::move(m));
            result.class_of[ref] = cls;
        } else if (cls == "engine.blockplayer" || cls == "engine.blockall") {
            BlockerConfig b;
            b.actor = ref; b.tag = TagOf(a, cls); b.position = pos;
            b.rotation = {static_cast<float>(a.rotation_units[0]) * kRotationUnitsToRadians, Yaw(a),
                          static_cast<float>(a.rotation_units[2]) * kRotationUnitsToRadians};
            const int shape = Property(a, "collidetype") && Property(a, "collidetype")->value.size() == 1 ? Property(a, "collidetype")->value[0] : 0;
            b.shape = shape == 1 ? BlockerShape::OrientedCylinder : shape == 2 ? BlockerShape::Box : BlockerShape::AlignedCylinder;
            if (a.collision_radius_serialized) b.radius = a.collision_radius;
            if (a.collision_height_serialized) b.height = a.collision_height;
            b.width = Float(a, "collisionwidth", b.radius);
            b.blocks_actors = cls == "engine.blockall";
            b.blocks_players = a.block_players_serialized ? a.block_players : true;
            b.collide = a.collide_actors_serialized ? a.collide_actors : true;
            if (!InRange(b.radius, 0, 100000) || !InRange(b.height, 0, 100000) || !InRange(b.width, 0, 100000)) return fail("blocker size");
            result.blockers.push_back(std::move(b));
            result.class_of[ref] = cls;
        } else if (cls == "hpbase.cutscene") {
            if (Bool(a, "blevelloadstarts", false) && result.intro_cutscene.empty()) result.intro_cutscene = Fold(a.object_name);
            for (const auto& p : a.serialized_properties) {
                if (!p.text_value_serialized || !IsCastScript(Fold(p.name))) continue;
                const auto line = Trim(p.text_value);
                const auto folded = Fold(line);
                if (!folded.starts_with("changelevel")) continue;
                const auto stem = QuestLevelStem(std::string_view(line).substr(11));
                if (stem.empty()) continue;
                if (Bool(a, "blevelloadstarts", false)) { if (fallback_exit.empty()) fallback_exit = stem; }
                else if (result.exit_stem.empty()) result.exit_stem = stem;
            }
        } else if (cls == "harrypotter.harry" && !result.player_actor) {
            result.player_actor = ref;
        }
    }
    if (result.exit_stem.empty()) result.exit_stem = fallback_exit;
    output = std::move(result);
    return true;
}

// ---------------------------------------------------------------------------
// Owned rig sampling.

namespace {

// Sampled mesh coordinates -> actor space (Unreal axes, before DrawScale and
// actor yaw). The owned skdevilplant2Mesh has MeshScale 1, Origin 0 and
// RotOrigin 0, and its fully grown TENT_Bone27 lies on the mesh +X axis
// (x ~516 uu, |y| ~5 uu), i.e. along the actor's facing, so this is the
// identity (checked by the owned test).
Vec3 MeshToActor(const wand::Hp1BspVector& p) { return {p.x, p.y, p.z}; }

// Bone-weighted centroid of each requested bone's points in one pose.
std::optional<std::vector<Vec3>> BoneCentroids(const wand::Hp1SkeletalSkin& skin, const wand::Hp1SkeletalPose& pose,
                                               const std::vector<std::size_t>& bones) {
    std::vector<Vec3> out;
    for (const auto bone : bones) {
        if (bone >= skin.bone_weight_spans.size()) return std::nullopt;
        const auto& span = skin.bone_weight_spans[bone];
        double sx = 0, sy = 0, sz = 0, sw = 0;
        for (std::size_t i = 0; i < span.weight_count; ++i) {
            const std::size_t w = static_cast<std::size_t>(span.weight_offset) + i;
            if (w >= skin.bone_weights.size()) return std::nullopt;
            const auto& weight = skin.bone_weights[w];
            if (weight.point_index >= pose.points.size()) return std::nullopt;
            const double f = static_cast<double>(weight.encoded_weight) / 65535.0;
            const auto p = MeshToActor(pose.points[weight.point_index]);
            sx += p[0] * f; sy += p[1] * f; sz += p[2] * f; sw += f;
        }
        if (sw <= 1e-6) return std::nullopt;
        out.push_back({static_cast<float>(sx / sw), static_cast<float>(sy / sw), static_cast<float>(sz / sw)});
    }
    return out;
}
std::optional<std::size_t> BoneIndex(const wand::Hp1SkeletalSkin& skin, std::string_view folded) {
    for (std::size_t i = 0; i < skin.bones.size(); ++i) if (Fold(skin.bones[i].name) == folded) return i;
    return std::nullopt;
}
std::optional<std::size_t> SequenceIndex(const wand::Hp1Animation& animation, std::string_view folded) {
    for (std::size_t i = 0; i < animation.sequences.size() && i < animation.moves.size(); ++i)
        if (Fold(animation.sequences[i].name) == folded) return i;
    return std::nullopt;
}


}  // namespace

bool BuildSnareRig(const wand::Hp1SkeletalSkin& skin, const wand::Hp1Animation& animation, creature_sys::SnareRig& rig,
                   std::string* error) {
    const auto fail = [&](std::string why) { if (error) *error = std::move(why); return false; };
    if (skin.status != wand::Hp1ProfileStatus::ok || animation.status != wand::Hp1ProfileStatus::ok) return fail("inputs");
    std::vector<std::size_t> bones;
    for (const auto name : creature_sys::kSnareBoneNames) {
        const auto index = BoneIndex(skin, name);
        if (!index) return fail("missing bone " + std::string(name));
        bones.push_back(*index);
    }
    creature_sys::SnareRig built;
    built.owned = true;
    for (const bool retract : {false, true}) {
        const auto sequence = SequenceIndex(animation, retract ? "retract" : "grow");
        if (!sequence) return fail(retract ? "missing retract" : "missing grow");
        const float length = animation.moves[*sequence].track_time;
        if (!InRange(length, 0.01F, 600)) return fail("clip length");
        auto& keys = retract ? built.retract : built.grow;
        constexpr int kKeys = 16;
        for (int k = 0; k <= kKeys; ++k) {
            const float f = static_cast<float>(k) / kKeys;
            // One-shot sample: the last key holds instead of wrapping to 0.
            const auto pose = wand::sample_hp1_skeletal_animation(skin, animation, *sequence, std::min(f, 0.9999F) * length, false);
            if (pose.status != wand::Hp1ProfileStatus::ok) return fail("sample " + pose.error);
            const auto centroids = BoneCentroids(skin, pose, bones);
            if (!centroids) return fail("bone weights");
            std::array<Vec3, 4> b{};
            for (std::size_t i = 0; i < 4; ++i) b[i] = (*centroids)[i];
            keys.frame.push_back(f);
            keys.bones.push_back(b);
        }
    }
    rig = std::move(built);
    return true;
}

std::optional<Vec3> KidHeadOffset(const wand::Hp1SkeletalSkin& skin, const wand::Hp1Animation& animation, std::string_view bone) {
    if (skin.status != wand::Hp1ProfileStatus::ok || animation.status != wand::Hp1ProfileStatus::ok) return std::nullopt;
    const auto index = BoneIndex(skin, Fold(bone));
    const auto sequence = SequenceIndex(animation, "idle1");
    if (!index || !sequence) return std::nullopt;
    const auto pose = wand::sample_hp1_skeletal_animation(skin, animation, *sequence, 0, false);
    if (pose.status != wand::Hp1ProfileStatus::ok) return std::nullopt;
    // BonePos returns the bone origin. 'Ron' / 'Hermione' are the biped root
    // bones and carry no skin points, so stand in with the nearest weighted
    // descendant (the pelvis), breadth first.
    std::vector<std::size_t> queue{*index};
    for (std::size_t q = 0; q < queue.size() && q < skin.bones.size(); ++q) {
        const auto b = queue[q];
        if (b < skin.bone_weight_spans.size() && skin.bone_weight_spans[b].weight_count > 0)
            if (const auto centroids = BoneCentroids(skin, pose, {b})) return centroids->front();
        for (std::size_t c = 0; c < skin.bones.size(); ++c)
            if (c != b && skin.bones[c].parent_index == static_cast<std::int32_t>(b)) queue.push_back(c);
    }
    return std::nullopt;
}

creature_sys::ClipTable ClipsFromAnimation(const wand::Hp1Animation& animation) {
    creature_sys::ClipTable table;
    for (std::size_t i = 0; i < animation.sequences.size() && i < animation.moves.size(); ++i)
        if (InRange(animation.moves[i].track_time, 0.01F, 600)) table.seconds[Fold(animation.sequences[i].name)] = animation.moves[i].track_time;
    return table;
}

// ---------------------------------------------------------------------------
// Room director.

void SnareRoom::Clear() {
    snares_.Clear(); kids_.Clear();
    encounters_.clear(); props_.clear(); movers_.clear(); blocker_configs_.clear(); blockers_.Clear();
    encounter_ = {}; class_of_.clear(); effects_.clear(); exit_stem_.clear();
    fingerprint_ = 0; win_sent_ = false;
}

bool SnareRoom::Load(const SnareRoomCensus& census, std::uint32_t seed) {
    Clear();
    rng_ = creature_sys::Rng(seed);
    for (const auto& s : census.snares) snares_.Add(s, rng_);
    for (const auto& k : census.kids) kids_.Add(k);
    encounters_ = census.encounters;
    props_ = census.props;
    for (const auto& m : census.movers) movers_.push_back({m});
    blocker_configs_ = census.blockers;
    RebuildBlockers();
    class_of_ = census.class_of;
    exit_stem_ = census.exit_stem;
    fingerprint_ = 1469598103934665603ULL;
    for (const auto& [actor, cls] : class_of_)
        for (const char c : std::to_string(actor) + cls) { fingerprint_ ^= static_cast<unsigned char>(c); fingerprint_ *= 1099511628211ULL; }
    return true;
}

void SnareRoom::RebuildBlockers() {
    // Keep the mover offsets across a collision change.
    std::map<std::int32_t, Vec3> offsets;
    for (const auto& b : blockers_.blockers()) offsets[b.config.actor] = b.offset;
    blockers_.Clear();
    for (const auto& c : blocker_configs_) {
        blockers_.Add(c);
        if (const auto it = offsets.find(c.actor); it != offsets.end()) (void)blockers_.SetOffset(c.actor, it->second);
    }
}

void SnareRoom::ApplyProps(const ActorPropsConfig& props) {
    if (props.event.empty()) return;
    bool changed = false;
    for (auto& c : blocker_configs_) {
        if (c.tag != props.event) continue;
        // Actor.SetCollision(NewColActors, NewBlockActors, NewBlockPlayers).
        if (props.collide) c.collide = props.collide > 0;
        if (props.block_actors) c.blocks_actors = props.block_actors > 0;
        if (props.block_players) c.blocks_players = props.block_players > 0;
        changed = true;
    }
    if (changed) RebuildBlockers();
}

void SnareRoom::StartEncounter(const EncounterConfig& config) {
    // ProcessTrigger: bDisabled first, so the Dispatcher re-trigger is ignored.
    if (encounter_.disabled) return;
    encounter_.disabled = true;
    encounter_.active = true;
    encounter_.face_yaw = config.yaw;
    encounter_.target_range = config.extended_targeting ? 1024.0F : 512.0F;
    encounter_.can_cast = config.can_cast;
    effects_.push_back({EffectKind::BossEncounter, config.actor, 1, config.extended_targeting ? "extended" : "", config.position});
}

void SnareRoom::ToggleMover(AttachMover& mover) {
    // TriggerToggle: reverse direction from wherever the mover is.
    mover.opening = !mover.opening;
    mover.moving = true;
}

bool SnareRoom::TriggerActor(std::int32_t actor, const Context& context) {
    (void)context;
    const auto it = class_of_.find(actor);
    if (it == class_of_.end()) return false;
    const auto& c = it->second;
    if (c == "hog2.devilssnarenew") return snares_.TriggerActor(actor, rng_, effects_);
    if (c == "hpbase.bossencountertrigger") {
        for (const auto& e : encounters_) if (e.actor == actor) { StartEncounter(e); break; }
        return true;
    }
    if (c == "hpbase.triggerchangeactorprops") {
        for (const auto& p : props_) if (p.actor == actor) { ApplyProps(p); break; }
        return true;
    }
    if (c == "engine.mover") {
        for (auto& m : movers_) if (m.config.actor == actor && m.config.toggle) ToggleMover(m);
        return true;
    }
    // Kids and blockers have no Trigger behaviour.
    return true;
}

bool SnareRoom::Trigger(std::string_view tag, const Context& context) {
    if (tag.empty()) return false;
    const auto folded = Fold(tag);
    bool any = false;
    std::vector<std::int32_t> targets;
    for (const auto& s : snares_.snares()) if (s.config.tag == folded) targets.push_back(s.config.actor);
    for (const auto& e : encounters_) if (e.tag == folded) targets.push_back(e.actor);
    for (const auto& p : props_) if (p.tag == folded) targets.push_back(p.actor);
    for (const auto& m : movers_) if (m.config.tag == folded) targets.push_back(m.config.actor);
    for (const auto actor : targets) any |= TriggerActor(actor, context);
    return any;
}

bool SnareRoom::ApplySpell(std::int32_t actor, Spell spell, const Context& context) {
    (void)context;
    if (snares_.ApplySpell(actor, spell, rng_, effects_)) return true;
    if (kids_.ApplySpell(actor, spell, rng_, effects_)) return true;
    return false;
}

void SnareRoom::Advance(float seconds, const Context& context) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    seconds = std::min(seconds, 0.25F);
    snares_.Advance(seconds, context, rng_, effects_);
    if (kids_.Advance(seconds, effects_)) win_sent_ = true;
    for (auto& m : movers_) {
        if (!m.moving) continue;
        const float step = m.config.move_time > 1e-4F ? seconds / m.config.move_time : 1.0F;
        m.alpha = std::clamp(m.alpha + (m.opening ? step : -step), 0.0F, 1.0F);
        if ((m.opening && m.alpha >= 1) || (!m.opening && m.alpha <= 0)) m.moving = false;
        // MoverGlideType 0 (MV_MoveByTime): linear.
        const Vec3 offset = creature_sys::Scale(m.config.key1, m.alpha);
        for (const auto& b : blocker_configs_) if (b.tag == m.config.attach_tag) (void)blockers_.SetOffset(b.actor, offset);
    }
}

std::vector<Effect> SnareRoom::DrainEffects() {
    std::vector<Effect> out;
    out.swap(effects_);
    return out;
}

std::vector<Pose> SnareRoom::Poses() const {
    std::vector<Pose> out;
    snares_.Poses(out);
    kids_.Poses(out);
    return out;
}

std::vector<SpellTarget> SnareRoom::SpellTargets() const {
    std::vector<SpellTarget> out;
    for (const auto& s : snares_.snares()) {
        SpellTarget t;
        t.actor = s.config.actor;
        if (s.config.use_head_target) {
            t.position = snares_.HeadPosition(s);
            t.radius = s.config.head_radius; t.height = s.config.head_height;
        } else {
            t.position = s.config.position;
            t.radius = s.config.collision_radius; t.height = s.config.collision_height;
        }
        t.targetable = s.targetable;
        out.push_back(t);
    }
    for (const auto& k : kids_.kids()) {
        if (!k.head_alive) continue;   // DevilKidHead destroyed at Idle6
        out.push_back({k.config.actor, kids_.HeadPosition(k), k.config.head_radius, k.config.head_height, true});
    }
    return out;
}

bool SnareRoom::PenClosed() const {
    std::size_t walls = 0, caps = 0;
    for (const auto& b : blockers_.blockers()) {
        if (b.config.shape != BlockerShape::Box) continue;
        if (!b.enabled || !b.config.blocks_players || creature_sys::Length(b.offset) > 1.0F) return false;
        (b.config.radius >= b.config.width ? walls : caps) += 1;
    }
    return walls >= 2 && caps >= 2;
}

float SnareRoom::PenFade(const Vec3& head) const {
    if (!PenClosed()) return 0;
    // Interior of the box walls (yaw-0 boxes: radius = X half, width = Y half).
    float x0 = -1e9F, x1 = 1e9F, y0 = -1e9F, y1 = 1e9F;
    float wall_y_low = 1e9F, wall_y_high = -1e9F, cap_x_low = 1e9F, cap_x_high = -1e9F;
    for (const auto& b : blockers_.blockers()) {
        if (b.config.shape != BlockerShape::Box) continue;
        const auto c = b.Centre();
        if (b.config.radius >= b.config.width) { wall_y_low = std::min(wall_y_low, c[1]); wall_y_high = std::max(wall_y_high, c[1]); }
        else { cap_x_low = std::min(cap_x_low, c[0]); cap_x_high = std::max(cap_x_high, c[0]); }
    }
    for (const auto& b : blockers_.blockers()) {
        if (b.config.shape != BlockerShape::Box) continue;
        const auto c = b.Centre();
        if (b.config.radius >= b.config.width) {
            if (c[1] == wall_y_low) y0 = std::max(y0, c[1] + b.config.width);
            if (c[1] == wall_y_high) y1 = std::min(y1, c[1] - b.config.width);
        } else {
            if (c[0] == cap_x_low) x0 = std::max(x0, c[0] + b.config.radius);
            if (c[0] == cap_x_high) x1 = std::min(x1, c[0] - b.config.radius);
        }
    }
    if (!(x1 > x0) || !(y1 > y0)) return 0;
    const float dx = std::max({x0 - head[0], 0.0F, head[0] - x1});
    const float dy = std::max({y0 - head[1], 0.0F, head[1] - y1});
    const float outside = std::hypot(dx, dy);
    return std::clamp((outside - 10.0F) / 30.0F, 0.0F, 1.0F);
}

std::string SnareRoom::Serialize() const {
    std::ostringstream out;
    out << "SN2 " << fingerprint_ << ' ' << (encounter_.disabled ? 1 : 0) << ' ' << (win_sent_ ? 1 : 0) << ' ' << kids_.kids().size();
    for (const auto& k : kids_.kids()) out << ' ' << k.config.actor << ':' << k.stage << ':' << (k.active ? 1 : 0);
    // SN2: DevilsSnareNew toggles (CutScene0 turns them on before the level-start
    // checkpoint; CutScene2's second toggle must still freeze them after a restore).
    out << ' ' << snares_.snares().size();
    for (const auto& s : snares_.snares())
        out << ' ' << s.config.actor << ':' << (s.active ? 1 : 0) << ':' << (s.freeze_when_done ? 1 : 0) << ':'
            << static_cast<int>(s.state) << ':' << static_cast<int>(std::lround(std::clamp(s.frame, 0.0F, 1.0F) * 10000.0F));
    std::size_t closed = 0;
    for (const auto& b : blocker_configs_) closed += b.collide && b.blocks_players ? 1 : 0;
    out << ' ' << closed;
    for (const auto& b : blocker_configs_) if (b.collide && b.blocks_players) out << ' ' << b.actor;
    return out.str();
}

bool SnareRoom::Restore(std::string_view state) {
    if (state.size() > 4096) return false;
    std::istringstream in{std::string(state)};
    std::string magic;
    std::uint64_t fingerprint = 0;
    int disabled = 0, won = 0;
    std::size_t count = 0;
    if (!(in >> magic >> fingerprint >> disabled >> won >> count) || magic != "SN2" || fingerprint != fingerprint_ ||
        count != kids_.kids().size() || (disabled != 0 && disabled != 1) || (won != 0 && won != 1)) return false;
    std::vector<std::tuple<std::int32_t, int, int>> kids;
    for (std::size_t i = 0; i < count; ++i) {
        std::string token;
        if (!(in >> token)) return false;
        std::int32_t actor = 0; int stage = 0, active = 0;
        char a = 0, b = 0;
        std::istringstream t(token);
        if (!(t >> actor >> a >> stage >> b >> active) || a != ':' || b != ':' || stage < 1 || stage > 6 || (active != 0 && active != 1) ||
            !kids_.Owns(actor)) return false;
        kids.emplace_back(actor, stage, active);
    }
    struct SavedSnare { std::int32_t actor; int active, freeze, state, frame; };
    std::size_t snare_count = 0;
    if (!(in >> snare_count) || snare_count != snares_.snares().size()) return false;
    std::vector<SavedSnare> snares;
    for (std::size_t i = 0; i < snare_count; ++i) {
        std::string token;
        if (!(in >> token)) return false;
        SavedSnare s{};
        char c1 = 0, c2 = 0, c3 = 0, c4 = 0;
        std::istringstream t(token);
        if (!(t >> s.actor >> c1 >> s.active >> c2 >> s.freeze >> c3 >> s.state >> c4 >> s.frame) ||
            c1 != ':' || c2 != ':' || c3 != ':' || c4 != ':' || (s.active != 0 && s.active != 1) || (s.freeze != 0 && s.freeze != 1) ||
            s.state < 0 || s.state > 2 || s.frame < 0 || s.frame > 10000 || !snares_.Owns(s.actor) ||
            std::ranges::any_of(snares, [&](const auto& o) { return o.actor == s.actor; })) return false;
        std::string rest;
        if (t >> rest) return false;
        snares.push_back(s);
    }
    std::size_t closed = 0;
    if (!(in >> closed) || closed > blocker_configs_.size()) return false;
    std::vector<std::int32_t> closed_actors;
    for (std::size_t i = 0; i < closed; ++i) {
        std::int32_t actor = 0;
        if (!(in >> actor) || std::ranges::none_of(blocker_configs_, [actor](const auto& c) { return c.actor == actor; })) return false;
        closed_actors.push_back(actor);
    }
    std::string extra;
    if (in >> extra) return false;
    for (const auto& [actor, stage, active] : kids)
        for (auto& k : kids_.mutable_kids()) if (k.config.actor == actor) {
            k.stage = stage; k.active = active != 0; k.head_alive = stage < 6; k.anim_time = 0; k.tween = 0;
        }
    for (const auto& s : snares)
        (void)snares_.RestoreSnare(s.actor, s.active != 0, s.freeze != 0, static_cast<creature_sys::SnareNewState>(s.state),
                                   static_cast<float>(s.frame) / 10000.0F, rng_);
    for (auto& c : blocker_configs_) {
        const bool on = std::ranges::find(closed_actors, c.actor) != closed_actors.end();
        c.collide = on; c.blocks_players = on;
    }
    RebuildBlockers();
    encounter_ = {};
    if (disabled != 0) {
        // StartBossEncounter is never undone in the original (StopBossEncounter
        // is not called), so a started encounter restores as active.
        for (const auto& e : encounters_) if (e.event.empty()) { StartEncounter(e); break; }
        encounter_.disabled = true;   // the BossEncounter effect re-applies the aim default
    }
    win_sent_ = won != 0;
    return true;
}

}  // namespace hpvr::quest::snare
