#include "hpvr/quest_dungeon.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <locale>
#include <sstream>

namespace hpvr::quest::dungeon {
namespace {
using patrol::Fold;
using patrol::FindProperty;
using patrol::FloatProperty;
using patrol::BoolProperty;
using patrol::NameProperty;

constexpr std::size_t kMaximumSaveBytes = 32768;
// UE1 Engine.Trigger and Actor class defaults for unserialized extents.
constexpr float kTriggerDefaultRadius = 40.0F, kTriggerDefaultHeight = 40.0F;

int IntProperty(const wand::Hp1ActorVisual& actor, std::string_view name, int fallback) {
    const auto* p = FindProperty(actor, name);
    if (!p) return fallback;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() != 4) return fallback;
    std::int32_t value = 0;
    std::memcpy(&value, p->value.data(), 4);
    return value;
}
std::string ObjectClass(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = FindProperty(actor, name);
    if (!p || p->object_path.empty()) return {};
    return Fold(p->object_path.back());
}
float Extent(const wand::Hp1ActorVisual& actor, bool radius, float fallback) {
    if (radius) return actor.collision_radius_serialized ? actor.collision_radius : fallback;
    return actor.collision_height_serialized ? actor.collision_height : fallback;
}
Cylinder Shape(const wand::Hp1ActorVisual& actor, float radius, float height) {
    return {patrol::Location(actor), Extent(actor, true, radius), Extent(actor, false, height)};
}
std::string Trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first, last - first + 1));
}
CutsceneCommand ParseCommand(std::string_view text) {
    const auto trimmed = Trim(text);
    const auto split = trimmed.find_first_of(" \t");
    if (split == std::string::npos) return {Fold(trimmed), {}};
    return {Fold(trimmed.substr(0, split)), Trim(std::string_view(trimmed).substr(split + 1))};
}
// "(Talk) <snape_new_2>" -> "snape_new_2"
std::string DialogueKey(std::string_view line) {
    const auto a = line.find('<'), b = line.find('>');
    if (a == std::string_view::npos || b == std::string_view::npos || b <= a + 1) return {};
    return Fold(line.substr(a + 1, b - a - 1));
}
bool IsMoverClass(std::string_view folded) { return folded.starts_with("engine.") && folded.ends_with("mover"); }
bool ProximityOwned(std::string_view cls) {
    return cls == "baseprops" || cls == "gridmover" || cls == "gridmover2" || cls == "bloodybaron";
}
void Hash(std::uint64_t& hash, std::string_view text) {
    for (const auto c : text) { hash ^= static_cast<unsigned char>(c); hash *= 1099511628211ULL; }
    hash ^= 0xffU;
    hash *= 1099511628211ULL;
}
float Distance(const Vec3& a, const Vec3& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}
}  // namespace

std::optional<Ingredient> IngredientForClass(std::string_view qualified_class_name) {
    const auto cls = Fold(qualified_class_name);
    if (cls == "hprops.molly") return Ingredient::moly;
    if (cls == "hprops.wiggentreebark") return Ingredient::wiggentree_bark;
    if (cls == "hprops.dittany") return Ingredient::dittany;
    if (cls == "hprops.flobberwormmucus") return Ingredient::flobberworm_mucus;
    return std::nullopt;
}
std::string_view TravelFlagName(Ingredient ingredient) {
    switch (ingredient) {
    case Ingredient::moly: return "bHasMoly";
    case Ingredient::wiggentree_bark: return "bHasBark";
    case Ingredient::dittany: return "bHasDittany";
    case Ingredient::flobberworm_mucus: return "bHasMucus";
    }
    return {};
}

bool Touching(const Cylinder& a, const Cylinder& b) {
    return std::hypot(a.center[0] - b.center[0], a.center[1] - b.center[1]) <= a.radius + b.radius &&
        std::abs(a.center[2] - b.center[2]) <= a.height + b.height;
}

std::int32_t CutsceneScript::Resolve(std::string_view alias) const {
    const auto key = Fold(alias);
    if (const auto c = casts.find(key); c != casts.end() && c->second) return c->second;
    if (const auto l = locs.find(key); l != locs.end()) return l->second;
    return 0;
}
const CutsceneScript* Layout::Cutscene(std::int32_t actor) const {
    const auto found = std::ranges::find(cutscenes, actor, &CutsceneScript::actor);
    return found == cutscenes.end() ? nullptr : &*found;
}
const Character* Layout::FindCharacter(std::int32_t actor) const {
    const auto found = std::ranges::find(characters, actor, &Character::actor);
    return found == characters.end() ? nullptr : &*found;
}

bool LoadLayout(const wand::Hp1ActorVisualCensus& census, Layout& output) {
    if (census.status != wand::Hp1ProfileStatus::ok) return false;
    Layout result;
    if (!result.patrols.Load(census)) return false;
    std::map<std::int32_t, const wand::Hp1ActorVisual*> by_reference;
    std::multimap<std::string, std::int32_t, std::less<>> by_tag;
    std::set<std::string, std::less<>> mover_tags;
    for (const auto& a : census.actors) {
        if (a.actor_reference <= 0 || !by_reference.emplace(a.actor_reference, &a).second) return false;
        const auto cls = Fold(a.qualified_class_name);
        const auto tag = Fold(a.tag);
        if (!tag.empty() && tag != "none") by_tag.emplace(tag, a.actor_reference);
        if (IsMoverClass(cls) && !tag.empty()) {
            mover_tags.insert(tag);
            if (Fold(a.initial_state) == "triggercontrol") result.control_movers.emplace(tag, a.actor_reference);
        }
    }
    std::set<std::string> assign_tags;
    for (const auto& a : census.actors)
        if (Fold(a.qualified_class_name) == "hpbase.triggersetbasecharonpatrolpath" && !a.event.empty())
            assign_tags.insert(Fold(a.event));
    for (const auto& a : census.actors) {
        const auto cls = Fold(a.qualified_class_name);
        const auto tag = Fold(a.tag);
        if (cls == "harrypotter.harry") {
            if (result.harry) return false;
            result.harry = a.actor_reference;
        }
        if (const auto kind = IngredientForClass(cls)) {
            IngredientPickup pickup;
            pickup.actor = a.actor_reference;
            pickup.kind = *kind;
            pickup.event = Fold(a.event) == "none" ? std::string{} : Fold(a.event);
            pickup.shape = Shape(a, 22, 22);
            pickup.collectable = a.collide_actors_serialized ? a.collide_actors : true;
            result.ingredients.push_back(std::move(pickup));
        } else if (const auto card = DungeonCardId(cls)) {
            result.cards.push_back({a.actor_reference, card});
        } else if (cls == "hpbase.givehousepoints") {
            const auto points = IntProperty(a, "HousePoints", 0);
            if (std::abs(points) > 1000) return false;
            result.grants.push_back({a.actor_reference, tag, points});
        } else if (cls == "hpbase.triggersetbasecharonpatrolpath") {
            const auto destination = result.patrols.Find(NameProperty(a, "DestPatrolPoint_ObjectName"));
            if (!destination || a.event.empty()) return false;
            result.assigns.push_back({a.actor_reference, destination, tag, Fold(a.event)});
        } else if (cls == "engine.trigger" && IntProperty(a, "TriggerType", 0) == 2) {
            const auto proximity = ObjectClass(a, "ClassProximityType");
            if (!ProximityOwned(proximity)) continue;
            ProximityTrigger trigger;
            trigger.actor = a.actor_reference;
            trigger.tag = tag;
            trigger.event = Fold(a.event) == "none" ? std::string{} : Fold(a.event);
            trigger.proximity_class = proximity;
            trigger.shape = Shape(a, kTriggerDefaultRadius, kTriggerDefaultHeight);
            trigger.retrigger_delay = std::clamp(FloatProperty(a, "ReTriggerDelay", 0), 0.0F, 3600.0F);
            trigger.must_match_tag = BoolProperty(a, "bTT_CP_EventMustMatchTag", false);
            trigger.once = BoolProperty(a, "bTriggerOnceOnly", false);
            const auto [first, last] = by_tag.equal_range(trigger.event);
            for (auto i = first; i != last; ++i) {
                const auto [cf, cl] = result.control_movers.equal_range(trigger.event);
                const bool control = std::any_of(cf, cl, [&](const auto& m) { return m.second == i->second; });
                if (!control) trigger.dispatch_event = true;
            }
            result.proximity.push_back(std::move(trigger));
        } else if (cls == "engine.gridmover" || cls == "engine.gridmover2") {
            result.grid_blocks.push_back({a.actor_reference, cls, Fold(a.event) == "none" ? std::string{} : Fold(a.event),
                Shape(a, 48, 48)});
        } else if (cls == "hprops.wingardiumblock") {
            result.levitation_blocks.push_back({a.actor_reference, Shape(a, 32, 32)});
        } else if (cls == "engine.gridresettrigger") {
            result.grid_resets.push_back({a.actor_reference, Shape(a, kTriggerDefaultRadius, kTriggerDefaultHeight),
                std::clamp(FloatProperty(a, "ReTriggerDelay", 0), 0.0F, 3600.0F)});
        } else if (cls == "engine.zoneinfo" && BoolProperty(a, "bPainZone", false)) {
            PainZone zone{a.actor_reference, std::clamp(IntProperty(a, "DamagePerSec", 0), 0, 100000),
                BoolProperty(a, "bKillZone", false), NameProperty(a, "DamageType")};
            zone.lethal = zone.damage_per_second > 0 &&
                (zone.damage_type.empty() || zone.damage_type == "zonepain" || zone.damage_type == "pit");
            result.pain_zones.push_back(std::move(zone));
        } else if (cls == "engine.triggerwind") {
            WindGust wind;
            wind.actor = a.actor_reference;
            wind.tag = tag;
            wind.state = Fold(a.initial_state);
            wind.center = patrol::Location(a);
            // Wind.uc: WindRadius is a byte; world radius = WindRadius squared.
            const auto wind_radius = static_cast<float>(std::clamp(IntProperty(a, "WindRadius", 0), 0, 255));
            wind.radius = wind_radius * wind_radius;
            wind.speed = std::clamp(FloatProperty(a, "WindSpeed", 0), 0.0F, 10000.0F);
            wind.yaw = patrol::YawRadians(a.rotation_units[1]);
            wind.change_time = std::clamp(FloatProperty(a, "ChangeTime", 0), 0.0F, 60.0F);
            wind.initially_on = BoolProperty(a, "bInitiallyOn", false);
            result.winds.push_back(std::move(wind));
        } else if (cls == "engine.triggerlight") {
            result.lights.push_back({a.actor_reference, tag, Fold(a.initial_state),
                std::clamp(FloatProperty(a, "ChangeTime", 0), 0.0F, 60.0F), BoolProperty(a, "bInitiallyOn", true)});
        } else if (cls == "hpbase.cutscene") {
            CutsceneScript scene;
            scene.actor = a.actor_reference;
            scene.object_name = Fold(a.object_name);
            scene.tag = tag;
            std::array<std::map<std::int64_t, std::string>, 10> commands;
            for (const auto& p : a.serialized_properties) {
                const auto name = Fold(p.name);
                if ((name == "cast" || name == "locs") && p.text_value_serialized) {
                    auto& table = name == "cast" ? scene.casts : scene.locs;
                    const auto alias = Fold(p.text_value);
                    const auto ref = p.object_reference_serialized ? p.object_reference : 0;
                    if (!alias.empty() && !table.contains(alias)) table.emplace(alias, ref);
                    if (name == "cast" && p.array_index < 10) scene.cast_slots[static_cast<std::size_t>(std::max<std::int64_t>(0, p.array_index))] = ref;
                } else if (name.size() == 11 && name.starts_with("cast") && name.ends_with("script") &&
                           p.text_value_serialized && name[4] >= '0' && name[4] <= '9') {
                    commands[static_cast<std::size_t>(name[4] - '0')][std::max<std::int64_t>(0, p.array_index)] = p.text_value;
                }
            }
            for (std::size_t t = 0; t < commands.size(); ++t)
                for (const auto& [index, text] : commands[t]) {
                    auto command = ParseCommand(text);
                    if (!command.op.empty()) scene.tracks[t].push_back(std::move(command));
                }
            result.cutscenes.push_back(std::move(scene));
        }
        const bool patrols = FindProperty(a, "firstPatrolPointObjectName") != nullptr ||
            BoolProperty(a, "bFollowPatrolPoints", false) || assign_tags.contains(tag);
        if (patrols && cls != "engine.patrolpoint") {
            Character c;
            c.actor = a.actor_reference;
            c.class_name = cls;
            c.object_name = Fold(a.object_name);
            c.tag = tag;
            c.position = patrol::Location(a);
            c.yaw = patrol::YawRadians(a.rotation_units[1]);
            c.ghost = cls == "hub3.bloodybaron";
            c.follow_patrol = BoolProperty(a, "bFollowPatrolPoints", false);
            c.wait_for_trigger = BoolProperty(a, "bWaitForTrigger", false);
            const auto first = NameProperty(a, "firstPatrolPointObjectName");
            c.first_point = first.empty() ? 0 : result.patrols.Find(first);
            if (!first.empty() && !c.first_point) return false;
            c.speed = c.ghost ? FloatProperty(a, "AirSpeed", 90) : FloatProperty(a, "GroundSpeed", 146);
            if (!(c.speed > 0 && c.speed < 2000)) return false;
            c.radius = Extent(a, true, c.ghost ? 48.6F : 22);
            c.height = Extent(a, false, c.ghost ? 100.8F : 45);
            c.ghost_damage = c.ghost ? std::clamp(FloatProperty(a, "nGhostDamage", 10), 0.0F, 100.0F) : 0;
            c.walk_anim = Fold(NameProperty(a, "walkAnimName"));
            c.idle_anim = Fold(NameProperty(a, "idleAnimName"));
            if (c.walk_anim.empty()) c.walk_anim = c.ghost ? "float" : Fold(NameProperty(a, "CutWalkAnim"));
            if (c.walk_anim.empty()) c.walk_anim = "walk";
            if (c.idle_anim.empty()) c.idle_anim = c.ghost ? "float" : "breathe";
            if (c.idle_anim == "breath") c.idle_anim = "breathe";
            for (const auto& p : a.serialized_properties)
                if (Fold(p.name) == "bumplines" && p.text_value_serialized)
                    if (auto key = DialogueKey(p.text_value); !key.empty()) c.bump_lines.push_back(std::move(key));
            if (cls == "tut1.cutsnape") result.snape = c.actor;
            if (c.ghost) result.baron = c.actor;
            result.characters.push_back(std::move(c));
        }
    }
    if (!result.harry) return false;
    // Scene roles are recognised from their scripts, not from object names.
    for (const auto& scene : result.cutscenes) {
        const auto slot = std::ranges::find(scene.cast_slots, result.harry);
        const auto harry_track = static_cast<std::size_t>(slot - scene.cast_slots.begin());
        for (std::size_t t = 0; t < scene.tracks.size(); ++t) {
            for (const auto& command : scene.tracks[t]) {
                if (command.op == "changelevel" && !result.exit.cutscene) {
                    result.exit = {scene.actor, QuestLevelStem(command.argument)};
                }
                if (command.op != "trigger") continue;
                const auto target = Fold(command.argument);
                const auto grant = std::ranges::find(result.grants, target, &HousePointGrant::tag);
                if (grant != result.grants.end() && grant->points < 0 && !result.lesson.cutscene) {
                    result.lesson.cutscene = scene.actor;
                    result.lesson.house_tag = target;
                }
                if (std::ranges::find(result.assigns, target, &PatrolAssign::tag) != result.assigns.end() &&
                    result.lesson.cutscene == scene.actor) result.lesson.patrol_tag = target;
                if (mover_tags.contains(target) && t == harry_track) {
                    // A Harry-track Trigger of a mover tag followed by a Teleport
                    // is a scripted collapse: the cutscene carries the player away.
                    const auto& track = scene.tracks[t];
                    const auto self = std::ranges::find_if(track, [&](const CutsceneCommand& c) {
                        return c.op == "trigger" && Fold(c.argument) == target; });
                    const auto teleport = std::find_if(self, track.end(), [](const CutsceneCommand& c) {
                        return c.op == "teleport"; });
                    if (teleport == track.end() || result.bridge.cutscene) continue;
                    const auto landing = scene.Resolve(teleport->argument);
                    const auto found = by_reference.find(landing);
                    if (found == by_reference.end()) return false;
                    result.bridge.cutscene = scene.actor;
                    result.bridge.bridge_tag = target;
                    result.bridge.landing = patrol::Location(*found->second);
                    result.bridge.landing_yaw = patrol::YawRadians(found->second->rotation_units[1]);
                    const auto [first, last] = by_tag.equal_range(target);
                    for (auto i = first; i != last; ++i)
                        if (IsMoverClass(Fold(by_reference.at(i->second)->qualified_class_name)))
                            result.bridge.bridge_movers.push_back(i->second);
                    for (const auto& other : scene.tracks)
                        for (const auto& c : other) {
                            try {
                                if (c.op == "fadeout") result.bridge.fade_out = std::clamp(std::stof(c.argument), 0.05F, 10.0F);
                                if (c.op == "fadein") result.bridge.fade_in = std::clamp(std::stof(c.argument), 0.05F, 10.0F);
                            } catch (...) {}
                        }
                }
            }
        }
    }
    std::uint64_t hash = 14695981039346656037ULL;
    Hash(hash, "DG1");
    for (const auto value : {result.harry, result.snape, result.baron, result.bridge.cutscene,
                             result.lesson.cutscene, result.exit.cutscene}) Hash(hash, std::to_string(value));
    for (const auto& i : result.ingredients) Hash(hash, std::to_string(i.actor));
    for (const auto& c : result.characters) Hash(hash, std::to_string(c.actor) + c.class_name);
    for (const auto& t : result.proximity) Hash(hash, std::to_string(t.actor) + t.event);
    for (const auto& g : result.grid_resets) Hash(hash, std::to_string(g.actor));
    for (const auto& w : result.winds) Hash(hash, std::to_string(w.actor));
    for (const auto& l : result.lights) Hash(hash, std::to_string(l.actor));
    result.fingerprint = hash;
    output = std::move(result);
    return true;
}

bool Runtime::Load(const Layout& layout) {
    Runtime fresh;
    fresh.layout_ = layout;
    for (const auto& c : layout.characters) {
        WalkerState state;
        state.ghost = c.ghost;
        auto& w = state.walker;
        w.actor = c.actor;
        w.position = w.home = c.position;
        w.yaw = c.yaw;
        w.speed = c.speed;
        w.walk_anim = c.walk_anim;
        w.idle_anim = c.idle_anim;
        w.anim = c.idle_anim;
        if (c.follow_patrol && !c.wait_for_trigger && c.first_point) patrol::Start(w, c.first_point);
        fresh.walkers_.push_back(std::move(state));
    }
    for (const auto& t : layout.proximity) fresh.triggers_[t.actor] = {};
    for (const auto& r : layout.grid_resets) fresh.resets_[r.actor] = {};
    for (const auto& w : layout.winds) fresh.gusts_[w.actor] = {w.initially_on, w.initially_on ? 1.0F : 0.0F};
    for (const auto& l : layout.lights) fresh.lights_[l.actor] = {l.initially_on, l.initially_on ? 1.0F : 0.0F};
    fresh.loaded_ = true;
    *this = std::move(fresh);
    return true;
}

Runtime::WalkerState* Runtime::Walker(std::int32_t actor) {
    const auto found = std::ranges::find_if(walkers_, [&](const WalkerState& w) { return w.walker.actor == actor; });
    return found == walkers_.end() ? nullptr : &*found;
}
const Runtime::WalkerState* Runtime::Walker(std::int32_t actor) const {
    const auto found = std::ranges::find_if(walkers_, [&](const WalkerState& w) { return w.walker.actor == actor; });
    return found == walkers_.end() ? nullptr : &*found;
}

bool Runtime::OnEffect(const MapEventEffect& effect) {
    if (!loaded_ || effect.kind != MapEventKind::actor_trigger) return false;
    const auto ref = effect.actor_reference;
    if (const auto grant = std::ranges::find(layout_.grants, ref, &HousePointGrant::actor); grant != layout_.grants.end()) {
        pending_points_ += grant->points;
        applied_points_ += grant->points;
        if (layout_.lesson.cutscene && grant->tag == layout_.lesson.house_tag) errand_ = true;
        return true;
    }
    if (const auto assign = std::ranges::find(layout_.assigns, ref, &PatrolAssign::actor); assign != layout_.assigns.end()) {
        // baseChar.Tag == Event: send every matching character to the point.
        for (const auto& c : layout_.characters)
            if (c.tag == assign->character_tag)
                if (auto* w = Walker(c.actor)) patrol::Start(w->walker, assign->destination);
        return true;
    }
    if (const auto* c = layout_.FindCharacter(ref); c && c->wait_for_trigger) {
        if (auto* w = Walker(ref); w && !w->walker.active && c->first_point) patrol::Start(w->walker, c->first_point);
        return true;
    }
    if (const auto wind = std::ranges::find(layout_.winds, ref, &WindGust::actor); wind != layout_.winds.end()) {
        auto& gust = gusts_[ref];
        gust.on = wind->state == "triggerturnson" ? true : wind->state == "triggerturnsoff" ? false : !gust.on;
        if (wind->change_time <= 0) gust.strength = gust.on ? 1.0F : 0.0F;
        return true;
    }
    if (const auto light = std::ranges::find(layout_.lights, ref, &FlickerLight::actor); light != layout_.lights.end()) {
        auto& state = lights_[ref];
        state.on = light->state == "triggerturnson" ? true : light->state == "triggerturnsoff" ? false : !state.on;
        if (light->change_time <= 0) state.level = state.on ? 1.0F : 0.0F;
        return true;
    }
    return false;
}

bool Runtime::OwnsTrigger(std::int32_t actor) const { return triggers_.contains(actor); }

std::vector<std::int32_t> Runtime::TouchedIngredients(const Cylinder& harry) const {
    std::vector<std::int32_t> result;
    for (const auto& i : layout_.ingredients)
        if (i.collectable && !collected_.contains(i.actor) && Touching(harry, i.shape)) result.push_back(i.actor);
    return result;
}

std::optional<CollectResult> Runtime::Collect(std::int32_t actor) {
    const auto found = std::ranges::find(layout_.ingredients, actor, &IngredientPickup::actor);
    if (found == layout_.ingredients.end() || !found->collectable || collected_.contains(actor)) return std::nullopt;
    collected_.insert(actor);
    travel_.has[static_cast<std::size_t>(found->kind)] = true;
    return CollectResult{found->kind, found->event};
}

std::vector<Ingredient> Runtime::ErrandRemaining() const {
    std::vector<Ingredient> result;
    if (!errand_) return result;
    for (std::size_t i = 0; i < kIngredientCount; ++i)
        if (!travel_.has[i]) result.push_back(static_cast<Ingredient>(i));
    return result;
}

void Runtime::OnCutsceneStarted(std::int32_t cutscene) {
    (void)cutscene;
}

void Runtime::OnCutsceneCommand(std::int32_t cutscene, bool harry_track, std::string_view op, std::string_view argument) {
    const auto command = Fold(op);
    float seconds = 0;
    try { seconds = std::stof(std::string(argument)); } catch (...) { seconds = 0; }
    if (command == "fadeout" || command == "fadein") {
        // FadeOut/FadeIn were no-ops in the interpreter. Here they become a
        // head-locked black layer that also hides the long-range teleport.
        seconds = std::clamp(std::isfinite(seconds) ? seconds : 0.0F, 0.0F, 10.0F);
        fade_target_ = command == "fadeout" ? 1.0F : 0.0F;
        fade_rate_ = seconds > 0 ? 1.0F / seconds : 0;
        if (seconds == 0) fade_ = fade_target_;
        return;
    }
    if (command == "teleport" && harry_track && cutscene == layout_.bridge.cutscene && layout_.bridge.cutscene) {
        bridge_collapsed_ = true;
        relocation_ = layout_.bridge.landing;
        return;
    }
    if (command == "changelevel" && !argument.empty()) {
        travel_request_ = QuestLevelStem(argument);
        return;
    }
}

void Runtime::OnCutsceneFinished(std::int32_t cutscene) {
    if (cutscene == layout_.lesson.cutscene && layout_.lesson.cutscene) errand_ = true;
    if (cutscene == layout_.bridge.cutscene && layout_.bridge.cutscene) {
        // Skipped or interrupted collapse: never strand the player on the
        // fallen bridge or behind a black layer.
        if (!bridge_collapsed_) { bridge_collapsed_ = true; relocation_ = layout_.bridge.landing; }
        fade_target_ = 0;
        if (fade_rate_ <= 0) fade_ = 0;
    }
}

bool Runtime::CandidateTouches(const ProximityTrigger& trigger, const Inputs& inputs) const {
    const auto& cls = trigger.proximity_class;
    if (cls == "baseprops") {
        for (const auto& block : layout_.levitation_blocks) {
            auto shape = block.shape;
            if (const auto at = inputs.levitation_positions.find(block.actor); at != inputs.levitation_positions.end())
                shape.center = at->second;
            if (Touching(shape, trigger.shape)) return true;
        }
        return false;
    }
    if (cls == "gridmover" || cls == "gridmover2") {
        for (const auto& block : layout_.grid_blocks) {
            // ClassIsChildOf: GridMover2 is an (empty) GridMover subclass.
            if (cls == "gridmover2" && block.class_name != "engine.gridmover2") continue;
            if (trigger.must_match_tag && block.event != trigger.tag) continue;
            auto center = block.shape.center;
            if (const auto at = inputs.grid_positions.find(block.actor); at != inputs.grid_positions.end()) center = at->second;
            const bool xy = std::hypot(center[0] - trigger.shape.center[0], center[1] - trigger.shape.center[1]) <=
                block.shape.radius + trigger.shape.radius;
            const float above = center[2] - trigger.shape.center[2];
            if (xy && above >= -(block.shape.height + trigger.shape.height) && above <= kGridTriggerColumnReach) return true;
        }
        return false;
    }
    if (cls == "bloodybaron") {
        for (const auto& w : walkers_) {
            if (!w.ghost) continue;
            const auto* c = layout_.FindCharacter(w.walker.actor);
            if (c && Touching({w.walker.position, c->radius, c->height}, trigger.shape)) return true;
        }
    }
    return false;
}

void Runtime::Emit(Output& out, std::string_view event, bool open, bool dispatch) const {
    if (event.empty()) return;
    const auto [first, last] = layout_.control_movers.equal_range(event);
    for (auto i = first; i != last; ++i)
        out.mover_effects.push_back({MapEventKind::mover_trigger, i->second, std::string(event), {}, open});
    if (open && dispatch) out.dispatch.emplace_back(event);
}

Output Runtime::Advance(float seconds, const Inputs& inputs) {
    Output out;
    if (!loaded_ || !std::isfinite(seconds) || seconds < 0) return out;
    seconds = std::min(seconds, 0.25F);
    if (fade_ != fade_target_) {
        const float step = fade_rate_ > 0 ? fade_rate_ * seconds : 1.0F;
        fade_ = fade_ < fade_target_ ? std::min(fade_target_, fade_ + step) : std::max(fade_target_, fade_ - step);
    }
    for (auto& [ref, light] : lights_) {
        const auto def = std::ranges::find(layout_.lights, ref, &FlickerLight::actor);
        const float target = light.on ? 1.0F : 0.0F;
        const float step = def->change_time > 0 ? seconds / def->change_time : 1.0F;
        light.level = light.level < target ? std::min(target, light.level + step) : std::max(target, light.level - step);
    }
    for (const auto& wind : layout_.winds) {
        auto& gust = gusts_[wind.actor];
        const float target = gust.on ? 1.0F : 0.0F;
        const float step = wind.change_time > 0 ? seconds / wind.change_time : 1.0F;
        gust.strength = gust.strength < target ? std::min(target, gust.strength + step) : std::max(target, gust.strength - step);
    }
    for (auto& [ref, state] : triggers_) state.ready = std::max(0.0F, state.ready - seconds);
    for (auto& [ref, state] : resets_) state.ready = std::max(0.0F, state.ready - seconds);
    float damage = 0;
    for (auto& w : walkers_) {
        // baseChar keeps patrolling under a cutscene unless that cutscene casts it.
        if (inputs.captured.contains(w.walker.actor)) continue;
        if (w.stun > 0) {
            w.stun = std::max(0.0F, w.stun - seconds);
            if (w.stun == 0) w.walker.anim = w.walker.active ? w.walker.walk_anim : w.walker.idle_anim;
            continue;
        }
        const auto step = patrol::Advance(w.walker, layout_.patrols, seconds);
        if (!step.event.empty()) out.dispatch.push_back(step.event);
        if (inputs.cinematic || !w.ghost || !w.walker.active) continue;
        const auto* c = layout_.FindCharacter(w.walker.actor);
        // BloodyBaron Tick (distance under CollisionRadius) and bump both hurt and stun.
        const Cylinder body{w.walker.position, c->radius, c->height};
        if (Distance(inputs.harry.center, w.walker.position) < c->radius || Touching(inputs.harry, body)) {
            damage += c->ghost_damage;
            w.stun = kBaronStunSeconds;
            w.walker.anim = "reaction2harry";
        }
    }
    if (!inputs.cinematic) {
        // Pawn.FootZoneChange / PainTimer. Kill zones are already lethal through the BSP zone query.
        const auto foot = inputs.harry_foot_zone ? inputs.harry_foot_zone : inputs.harry_zone;
        const auto head = inputs.harry_head_zone ? inputs.harry_head_zone : inputs.harry_zone;
        const PainZone* pain = nullptr;
        for (const auto& zone : layout_.pain_zones)
            if (!zone.kill && foot && zone.zone_actor == foot) pain = &zone;
        if (!pain) {
            pain_timer_ = 0;
        } else if (pain->lethal) {
            out.pit_death = true;  // TakeDamage(..., 'ZonePain') -> hit_InstantPitDeath
            pain_timer_ = 0;
        } else {
            if (pain_timer_ <= 0) pain_timer_ = kPainTimerFirstTick;
            pain_timer_ -= seconds;
            float zone_damage = 0;
            while (pain_timer_ <= 0) {
                const auto in_pain = [&](std::int32_t zone) {
                    return std::ranges::any_of(layout_.pain_zones, [&](const auto& z) { return z.zone_actor == zone; });
                };
                const float depth = 0.4F + (in_pain(inputs.harry_zone) ? 0.4F : 0.0F) + (in_pain(head) ? 0.2F : 0.0F);
                zone_damage += std::floor(static_cast<float>(pain->damage_per_second) * depth);
                pain_timer_ += kPainTimerSeconds;
            }
            pain_timer_ = std::min(pain_timer_, kPainTimerSeconds);
            out.zone_damage = static_cast<unsigned>(std::clamp(zone_damage, 0.0F, 100000.0F));
        }
        out.damage = static_cast<unsigned>(std::clamp(damage, 0.0F, 1000.0F));
        for (const auto& reset : layout_.grid_resets) {
            auto& state = resets_[reset.actor];
            const bool inside = Touching(inputs.harry, reset.shape);
            if (inside && !state.inside && state.ready <= 0) {
                out.grid_reset = true;
                state.ready = reset.retrigger_delay;
            }
            state.inside = inside;
        }
    } else {
        pain_timer_ = 0;
    }
    // Scripted and physical actors still touch class-proximity triggers during cinematics.
    for (const auto& trigger : layout_.proximity) {
        auto& state = triggers_[trigger.actor];
        const bool inside = CandidateTouches(trigger, inputs);
        if (inside && !state.inside && !state.consumed && state.ready <= 0) {
            Emit(out, trigger.event, true, trigger.dispatch_event);
            if (trigger.once) state.consumed = true;
            state.ready = trigger.retrigger_delay;
        } else if (!inside && state.inside && !state.consumed) {
            // Trigger.UnTouch -> UnTrigger: TriggerControl movers close again.
            Emit(out, trigger.event, false, false);
        }
        state.inside = inside;
    }
    return out;
}

int Runtime::DrainHousePointDelta() {
    const auto delta = pending_points_;
    pending_points_ = 0;
    return delta;
}
std::optional<Vec3> Runtime::DrainRelocation() {
    auto result = relocation_;
    relocation_.reset();
    return result;
}
std::optional<std::string> Runtime::DrainTravel() {
    auto result = travel_request_;
    travel_request_.reset();
    return result;
}

std::vector<ActorPose> Runtime::Poses() const {
    std::vector<ActorPose> result;
    for (const auto& w : walkers_)
        result.push_back({w.walker.actor, w.walker.position, w.walker.yaw, w.walker.anim,
            w.walker.active && !w.walker.paused && w.stun <= 0});
    return result;
}
float Runtime::LightLevel(std::int32_t actor) const {
    const auto found = lights_.find(actor);
    return found == lights_.end() ? 1.0F : found->second.level;
}
bool Runtime::WindOn(std::int32_t actor) const {
    const auto found = gusts_.find(actor);
    return found != gusts_.end() && found->second.on;
}
float Runtime::WindStrength(std::int32_t actor) const {
    const auto found = gusts_.find(actor);
    return found == gusts_.end() ? 0.0F : found->second.strength;
}
void Runtime::SyncPosition(std::int32_t actor, const Vec3& unreal) {
    auto* w = Walker(actor);
    if (!w || !std::isfinite(unreal[0]) || !std::isfinite(unreal[1])) return;
    w->walker.position[0] = unreal[0];
    w->walker.position[1] = unreal[1];
}
bool Runtime::baron_active() const {
    const auto* w = Walker(layout_.baron);
    return w && w->walker.active;
}

std::string Runtime::Serialize() const {
    if (!loaded_) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "DG1 " << layout_.fingerprint << ' ' << (errand_ ? 1 : 0) << (bridge_collapsed_ ? 1 : 0) << ' ';
    for (const auto has : travel_.has) out << (has ? 1 : 0);
    out << ' ' << applied_points_ << ' ' << pending_points_ << ' ' << fade_ << ' ' << fade_target_ << ' ' << fade_rate_
        << ' ' << pain_timer_ << ' ' << collected_.size();
    for (const auto ref : collected_) out << ' ' << ref;
    out << ' ' << walkers_.size();
    for (const auto& w : walkers_) out << ' ' << std::quoted(patrol::Save(w.walker)) << ' ' << w.stun;
    for (const auto* table : {&triggers_, &resets_}) {
        out << ' ' << table->size();
        for (const auto& [ref, s] : *table) out << ' ' << ref << ' ' << (s.inside ? 1 : 0) << (s.consumed ? 1 : 0) << ' ' << s.ready;
    }
    out << ' ' << gusts_.size();
    for (const auto& [ref, g] : gusts_) out << ' ' << ref << ' ' << (g.on ? 1 : 0) << ' ' << g.strength;
    out << ' ' << lights_.size();
    for (const auto& [ref, l] : lights_) out << ' ' << ref << ' ' << (l.on ? 1 : 0) << ' ' << l.level;
    auto text = out.str();
    return text.size() <= kMaximumSaveBytes ? text : std::string{};
}

bool Runtime::Restore(std::string_view state) {
    if (!loaded_ || state.empty() || state.size() > kMaximumSaveBytes) return false;
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    Runtime next = *this;
    std::string magic, flags, travel;
    std::uint64_t fingerprint = 0;
    std::size_t count = 0;
    const auto bits = [](const std::string& text, std::size_t size) {
        return text.size() == size && std::ranges::all_of(text, [](char c) { return c == '0' || c == '1'; });
    };
    const auto unit = [](float v, float hi) { return std::isfinite(v) && v >= 0 && v <= hi; };
    if (!(in >> magic >> fingerprint >> flags >> travel >> next.applied_points_ >> next.pending_points_ >> next.fade_ >>
          next.fade_target_ >> next.fade_rate_ >> next.pain_timer_ >> count) ||
        magic != "DG1" || fingerprint != layout_.fingerprint || !bits(flags, 2) || !bits(travel, kIngredientCount) ||
        std::abs(next.applied_points_) > 100000 || std::abs(next.pending_points_) > 100000 || !unit(next.fade_, 1) ||
        !unit(next.fade_target_, 1) || !unit(next.fade_rate_, 1000) || !unit(next.pain_timer_, 1) ||
        count > layout_.ingredients.size()) return false;
    next.errand_ = flags[0] == '1';
    next.bridge_collapsed_ = flags[1] == '1';
    for (std::size_t i = 0; i < kIngredientCount; ++i) next.travel_.has[i] = travel[i] == '1';
    next.collected_.clear();
    for (std::size_t i = 0; i < count; ++i) {
        std::int32_t ref = 0;
        if (!(in >> ref) || std::ranges::find(layout_.ingredients, ref, &IngredientPickup::actor) == layout_.ingredients.end() ||
            !next.collected_.insert(ref).second) return false;
    }
    if (!(in >> count) || count != next.walkers_.size()) return false;
    for (auto& w : next.walkers_) {
        std::string saved;
        if (!(in >> std::quoted(saved) >> w.stun) || !unit(w.stun, 60) ||
            !patrol::Restore(w.walker, saved, layout_.patrols)) return false;
    }
    for (auto* table : {&next.triggers_, &next.resets_}) {
        if (!(in >> count) || count != table->size()) return false;
        for (std::size_t i = 0; i < count; ++i) {
            std::int32_t ref = 0;
            std::string f;
            float ready = 0;
            if (!(in >> ref >> f >> ready) || !table->contains(ref) || !bits(f, 2) || !unit(ready, 3600)) return false;
            (*table)[ref] = {f[0] == '1', f[1] == '1', ready};
        }
    }
    if (!(in >> count) || count != next.gusts_.size()) return false;
    for (std::size_t i = 0; i < count; ++i) {
        std::int32_t ref = 0;
        unsigned on = 0;
        float strength = 0;
        if (!(in >> ref >> on >> strength) || !next.gusts_.contains(ref) || on > 1 || !unit(strength, 1)) return false;
        next.gusts_[ref] = {on == 1, strength};
    }
    if (!(in >> count) || count != next.lights_.size()) return false;
    for (std::size_t i = 0; i < count; ++i) {
        std::int32_t ref = 0;
        unsigned on = 0;
        float level = 0;
        if (!(in >> ref >> on >> level) || !next.lights_.contains(ref) || on > 1 || !unit(level, 1)) return false;
        next.lights_[ref] = {on == 1, level};
    }
    in >> std::ws;
    if (!in.eof()) return false;
    next.relocation_.reset();
    next.travel_request_.reset();
    *this = std::move(next);
    return true;
}

}  // namespace hpvr::quest::dungeon
