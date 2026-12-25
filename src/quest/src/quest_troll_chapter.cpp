#include "hpvr/quest_troll_chapter.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace hpvr::quest::troll {
namespace {
std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor, std::string_view name,
                                              std::int64_t index = -1) {
    const auto folded = Fold(name);
    for (const auto& p : actor.serialized_properties)
        if (p.array_index == index && Fold(p.name) == folded) return &p;
    if (index == 0) return Property(actor, name, -1);
    return nullptr;
}
std::uint32_t Bits(const wand::Hp1ClassDefaultProperty* p, std::uint32_t fallback) {
    if (!p || p->value.empty()) return fallback;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() != 4) return fallback;
    return std::uint32_t(p->value[0]) | (std::uint32_t(p->value[1]) << 8U) | (std::uint32_t(p->value[2]) << 16U) |
           (std::uint32_t(p->value[3]) << 24U);
}
float Number(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback) {
    const auto* p = Property(actor, name);
    if (!p || p->value.size() != 4) return fallback;
    const float value = std::bit_cast<float>(Bits(p, 0));
    return std::isfinite(value) ? value : fallback;
}
bool Boolean(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Property(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
std::string Text(const wand::Hp1ActorVisual& actor, std::string_view name, std::int64_t index = -1) {
    const auto* p = Property(actor, name, index);
    if (!p || !p->text_value_serialized) return {};
    const auto folded = Fold(p->text_value);
    return folded == "none" ? std::string{} : folded;
}
std::string ObjectPath(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    std::string result;
    if (p) for (const auto& part : p->object_path) { if (!result.empty()) result += '.'; result += part; }
    if (result.empty() && p && p->text_value_serialized) result = p->text_value;
    return Fold(result);
}
Vec Location(const wand::Hp1ActorVisual& actor) {
    return {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
}
std::string ClassName(const wand::Hp1ActorVisual& actor) { return Fold(actor.qualified_class_name); }
bool Fail(std::string* error, std::string message) {
    if (error) *error = std::move(message);
    return false;
}
// The first `changelevel <map>` in any cast script of any CutScene.
std::string FindExit(const wand::Hp1ActorVisualCensus& census, std::string* scene = nullptr) {
    for (const auto& actor : census.actors) {
        if (ClassName(actor) != "hpbase.cutscene") continue;
        for (int cast = 0; cast < 7; ++cast)
            for (std::int64_t line = 0; line < 64; ++line) {
                const auto text = Text(actor, "Cast" + std::to_string(cast) + "Script", line);
                if (!text.starts_with("changelevel ")) continue;
                auto target = text.substr(12);
                while (!target.empty() && target.front() == ' ') target.erase(target.begin());
                // Only the first word names the map ("changelevel Lev3_Quid2 ...").
                if (const auto space = target.find_first_of(" \t"); space != std::string::npos) target.resize(space);
                const auto stem = QuestLevelStem(target);
                if (stem.empty() || stem == "none") continue;
                if (scene) *scene = Fold(actor.object_name);
                return stem;
            }
    }
    return {};
}
// Final pose of each cast member in the cutscene whose scripts issue
// `trigger <tag>`: the last moveto/teleport location and the last
// turnto/face target (resolved after all moves, so `turnto harry` faces
// Harry's final mark).
struct CastPose {
    std::int32_t actor_reference = 0;
    std::string alias;
    bool moved = false, turned = false;
    Vec location{}, facing{};
    std::string face_alias;
};
std::vector<CastPose> FinalCastPoses(const wand::Hp1ActorVisualCensus& census, std::string_view tag, std::string* scene_name) {
    const auto location_of = [&](std::int32_t reference, Vec& out) {
        for (const auto& a : census.actors)
            if (a.actor_reference == reference) { out = Location(a); return true; }
        return false;
    };
    const std::string wanted = "trigger " + std::string(tag);
    for (const auto& scene : census.actors) {
        if (ClassName(scene) != "hpbase.cutscene") continue;
        std::vector<CastPose> cast(10);
        std::vector<std::pair<std::string, std::int32_t>> locs;
        std::array<std::vector<std::pair<std::int64_t, std::string>>, 10> scripts;
        bool triggers = false;
        for (const auto& p : scene.serialized_properties) {
            const auto name = Fold(p.name);
            const auto index = p.array_index < 0 ? 0 : p.array_index;
            if (name == "cast" && p.object_reference_serialized && p.object_reference != 0 && index < 10) {
                cast[static_cast<std::size_t>(index)].actor_reference = p.object_reference;
                cast[static_cast<std::size_t>(index)].alias = Fold(p.text_value);
            } else if (name == "locs" && p.object_reference_serialized && p.object_reference != 0) {
                locs.emplace_back(Fold(p.text_value), p.object_reference);
            } else if (name.size() == 11 && name.starts_with("cast") && name.ends_with("script") && p.text_value_serialized &&
                       name[4] >= '0' && name[4] <= '9') {
                auto text = Fold(p.text_value);
                while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.pop_back();
                if (text == wanted) triggers = true;
                scripts[static_cast<std::size_t>(name[4] - '0')].emplace_back(index, std::move(text));
            }
        }
        if (!triggers) continue;
        // `moveto x` / `turnto x`: Locs alias, then a cast alias, then any actor by object name.
        const auto resolve = [&](const std::string& target, Vec& out, const std::vector<CastPose>* finals) {
            for (const auto& [alias, reference] : locs)
                if (alias == target && location_of(reference, out)) return true;
            for (std::size_t i = 0; i < cast.size(); ++i)
                if (cast[i].actor_reference != 0 && cast[i].alias == target) {
                    if (finals && (*finals)[i].moved) { out = (*finals)[i].location; return true; }
                    return location_of(cast[i].actor_reference, out);
                }
            for (const auto& a : census.actors)
                if (Fold(a.object_name) == target) { out = Location(a); return true; }
            return false;
        };
        for (std::size_t i = 0; i < cast.size(); ++i) {
            auto& lines = scripts[i];
            std::sort(lines.begin(), lines.end());
            for (const auto& [line, text] : lines) {
                const auto space = text.find(' ');
                if (space == std::string::npos) continue;
                const auto op = text.substr(0, space);
                auto argument = text.substr(space + 1);
                while (!argument.empty() && argument.front() == ' ') argument.erase(argument.begin());
                if (const auto more = argument.find(' '); more != std::string::npos) argument.resize(more);
                if (op == "moveto" || op == "teleport") {
                    Vec at{};
                    if (resolve(argument, at, nullptr)) { cast[i].location = at; cast[i].moved = true; }
                } else if (op == "turnto" || op == "face") {
                    cast[i].face_alias = argument;
                }
            }
        }
        for (auto& c : cast)
            if (!c.face_alias.empty() && resolve(c.face_alias, c.facing, &cast)) c.turned = true;
        if (scene_name) *scene_name = Fold(scene.object_name);
        return cast;
    }
    return {};
}
float YawUnitsToward(const Vec& from, const Vec& to) {
    float units = std::atan2(to[1] - from[1], to[0] - from[0]) * 65536.F / 6.28318530718F;
    if (units < 0) units += 65536.F;
    return units;
}
}  // namespace

bool LoadTrollMapLayout(const wand::Hp1ActorVisualCensus& census, TrollMapLayout& out, std::string* error) {
    if (census.status != wand::Hp1ProfileStatus::ok) return Fail(error, "census is not ok");
    TrollMapLayout layout;
    std::vector<PatrolPointData> points;
    const wand::Hp1ActorVisual* chase = nullptr;
    const wand::Hp1ActorVisual* club = nullptr;
    const wand::Hp1ActorVisual* ron = nullptr;
    const wand::Hp1ActorVisual* hermione = nullptr;
    std::vector<const wand::Hp1ActorVisual*> trolls;
    for (const auto& actor : census.actors) {
        const auto name = ClassName(actor);
        if (name == "engine.patrolpoint") {
            PatrolPointData p;
            p.object_name = Fold(actor.object_name);
            p.link_tag = Text(actor, "PatrolPointLinkTag");
            p.event_to_send = Text(actor, "EventToSend");
            p.location = Location(actor);
            p.start_of_chain = Boolean(actor, "bStartOfUnlinkedChain", false);
            p.jump = Text(actor, "PatrolAnim") == "jump";
            p.stop_encounter = Boolean(actor, "bStopBossEncounter", false);
            p.destroy_pawn = Boolean(actor, "bDestroyPawn", false);
            p.jump_horizontal = Number(actor, "fJumpHorizSpeed", 0);
            p.jump_vertical = Number(actor, "fJumpVertSpeed", 0);
            p.jump_anim_multiplier = Number(actor, "fJumpAnimMultiplier", 0);
            points.push_back(std::move(p));
        } else if (name == "hog2.bosstrollchase") {
            if (chase) return Fail(error, "more than one BossTrollChase");
            chase = &actor;
        } else if (name == "hub3.bathroomtroll") {
            trolls.push_back(&actor);
        } else if (name == "hub3.bathroomclub") {
            club = &actor;
        } else if (name == "hub3.bathroomron") {
            ron = &actor;
        } else if (name == "hub3.bathroomhermione") {
            hermione = &actor;
        } else if (name == "hprops.trollthrowsink") {
            layout.washroom.sinks.push_back(Location(actor));
            layout.sink_references.push_back(actor.actor_reference);
        } else if (name == "harrypotter.savepoint") {
            layout.savepoint = Location(actor);
        } else if (name == "engine.zoneinfo" && Boolean(actor, "bPainZone", false)) {
            // ZoneInfo.DamagePerSec is an int.
            layout.pain_zones.push_back({Location(actor), static_cast<float>(Bits(Property(actor, "DamagePerSec"), 0))});
        } else if (name == "harrypotter.harry") {
            layout.harry_ground_speed = Number(actor, "GroundSpeed", layout.harry_ground_speed);
        } else if (name == "engine.trigger") {
            const auto type = Bits(Property(actor, "TriggerType"), 0);
            const auto proximity = ObjectPath(actor, "ClassProximityType");
            if (type == 2 && proximity.ends_with("bosstrollchase")) {
                ProximityTrigger t;
                t.location = Location(actor);
                t.radius = actor.collision_radius_serialized ? actor.collision_radius : 40;
                t.height = actor.collision_height_serialized ? actor.collision_height : 40;
                t.event = Fold(actor.event);
                t.once = Boolean(actor, "bTriggerOnceOnly", false);
                t.reference = actor.actor_reference;
                if (!t.event.empty() && t.event != "none") layout.course.triggers.push_back(std::move(t));
            }
        }
    }
    if (!chase) return Fail(error, "no Hog2.BossTrollChase");
    if (!(layout.harry_ground_speed > 50 && layout.harry_ground_speed < 2000)) layout.harry_ground_speed = 300;
    layout.fences = LoadBlockerFences(census);
    for (const auto& f : layout.fences) layout.blockall_fences += f.block_all;
    layout.patrol_points_total = points.size();
    const auto first = Text(*chase, "firstPatrolPointObjectName");
    std::size_t head = points.size();
    for (std::size_t i = 0; i < points.size(); ++i)
        if (points[i].object_name == first) head = i;
    if (head == points.size() || !points[head].start_of_chain) return Fail(error, "chase start point is not a chain head");
    const auto order = LinkPatrolChain(points, head);
    if (order.size() < 2) return Fail(error, "chase chain did not link");
    for (const auto i : order) layout.course.chain.push_back(points[i]);
    for (std::size_t i = 0; i < layout.course.chain.size(); ++i) {
        const auto& p = layout.course.chain[i];
        if (p.jump) ++layout.jump_points;
        if (p.stop_encounter && layout.encounter_stop_point == 0) layout.encounter_stop_point = i;
        if (p.destroy_pawn && layout.destroy_point == 0) layout.destroy_point = i;
    }
    if (layout.encounter_stop_point == 0 || layout.destroy_point <= layout.encounter_stop_point)
        return Fail(error, "chase chain lacks the encounter stop before the destroy point");
    if (layout.course.triggers.empty()) return Fail(error, "no BossTrollChase class-proximity triggers");
    layout.chase_reference = chase->actor_reference;
    layout.chase_start = Location(*chase);
    // CutScene0 walks the troll TrollSwing -> TrollRoar (CutMark11) before the
    // camera's `trigger EricSezRUN`; patrol starts from there, not the spawn.
    // The pawn walks the floor, so only X/Y come from the mark.
    for (const auto& c : FinalCastPoses(census, "ericsezrun", &layout.chase_cutscene))
        if (c.actor_reference == chase->actor_reference && c.moved) {
            layout.chase_start[0] = c.location[0];
            layout.chase_start[1] = c.location[1];
            layout.chase_start_from_cutscene = true;
        }
    layout.chase.min_ground_speed = Number(*chase, "MinGroundSpeed", 150);
    layout.chase.draw_scale = chase->draw_scale_serialized ? chase->draw_scale : 1.3F;
    if (chase->collision_radius_serialized) layout.chase.collision_radius = chase->collision_radius;
    if (chase->collision_height_serialized) layout.chase.collision_height = chase->collision_height;
    if (!club || !ron || trolls.empty()) return Fail(error, "washroom troll, club or Ron missing");
    // BathroomRon.PostBeginPlay: ClubTarget is the BathroomTroll nearest the club.
    const wand::Hp1ActorVisual* target = nullptr;
    float best = 99999999.F;
    for (const auto* t : trolls) {
        const float d = Length(Sub(Location(*t), Location(*club)));
        if (d < best) { best = d; target = t; }
    }
    auto& w = layout.washroom;
    w.troll.center = Location(*target);
    w.troll.radius = target->collision_radius_serialized ? target->collision_radius : 60;
    w.troll.height = target->collision_height_serialized ? target->collision_height : 140;
    w.troll_yaw_units = static_cast<float>(target->rotation_units[1]);
    w.victory_event = Fold(target->event);
    w.club = Location(*club);
    w.levitating_speed = Number(*club, "LevitatingSpeed", 5);
    w.time_to_hit = Number(*club, "TimeToHit", 40);
    w.time_backwards = Number(*club, "TimeBackwards", 1);
    w.move_backwards_speed = Number(*club, "fMoveBackwardsSpeed", 100);
    w.bob_amount = Number(*club, "fBobAmount", 2);
    if (club->collision_height_serialized) w.club_height = club->collision_height;
    w.floor_z = w.troll.center[2] - w.troll.height;
    w.ron.center = Location(*ron);
    // Fight start pose: CutScene1 (the scene that triggers `bathroomron`)
    // walks the troll to cutmark16 and turns it toward Harry's final mark
    // cutmark19, and walks Ron to cutmark18. Pawns walk the floor, so only
    // X/Y come from the marks; Z stays the placed (grounded) actor height.
    for (const auto& c : FinalCastPoses(census, "bathroomron", &layout.fight_cutscene)) {
        if (c.actor_reference == 0) continue;
        if (c.actor_reference == target->actor_reference) {
            if (c.moved) {
                w.troll.center[0] = c.location[0];
                w.troll.center[1] = c.location[1];
                layout.troll_pose_from_cutscene = true;
            }
            if (c.turned && Length2d(Sub(c.facing, w.troll.center)) > 1) {
                w.troll_yaw_units = YawUnitsToward(w.troll.center, c.facing);
                layout.troll_yaw_from_cutscene = true;
            }
        } else if (c.actor_reference == ron->actor_reference && c.moved) {
            w.ron.center[0] = c.location[0];
            w.ron.center[1] = c.location[1];
            layout.ron_pose_from_cutscene = true;
        }
    }
    w.ron.height = ron->collision_height_serialized ? ron->collision_height : 40;
    if (hermione) w.hermione.center = Location(*hermione);
    if (w.victory_event.empty()) return Fail(error, "washroom troll has no victory Event");
    layout.boss_reference = target->actor_reference;
    layout.club_reference = club->actor_reference;
    layout.ron_reference = ron->actor_reference;
    layout.hermione_reference = hermione ? hermione->actor_reference : 0;
    layout.exit_stem = FindExit(census);
    // CutScene3 (Tag == BathroomTroll0.Event): touch-gated until victory.
    for (const auto& actor : census.actors)
        if (ClassName(actor) == "hpbase.cutscene" && Fold(actor.tag) == w.victory_event) {
            layout.victory_scene_reference = actor.actor_reference;
            break;
        }
    out = std::move(layout);
    return true;
}

std::vector<Fence> LoadBlockerFences(const wand::Hp1ActorVisualCensus& census) {
    std::vector<Fence> fences;
    const auto near = [](std::int32_t units, std::int32_t target) {
        const auto d = ((units - target) % 65536 + 65536) % 65536;
        return d < 64 || d > 65536 - 64;
    };
    for (const auto& actor : census.actors) {
        const auto name = ClassName(actor);
        if (name != "engine.blockplayer" && name != "engine.blockall") continue;
        Fence f;
        f.center = Location(actor);
        f.radius = actor.collision_radius_serialized ? actor.collision_radius : 22;
        f.width = Number(actor, "CollisionWidth", f.radius);
        f.height = actor.collision_height_serialized ? actor.collision_height : 22;
        f.yaw_units = static_cast<float>(actor.rotation_units[1]);
        f.tag = Fold(actor.tag);
        if (f.tag.empty()) f.tag = name == "engine.blockall" ? "blockall" : "blockplayer";
        f.blocking = actor.block_players_serialized ? actor.block_players : true;
        f.block_all = name == "engine.blockall";
        const auto type = Bits(Property(actor, "CollideType"), 0);
        const auto pitch = actor.rotation_units[0], roll = actor.rotation_units[2];
        if (type == 0 || (type == 1 && near(pitch, 0) && (near(roll, 0) || near(roll, 32768)))) {
            f.cylinder = true;  // CT_AlignedCylinder (or an upright oriented one)
        } else if (type == 2 && (near(pitch, 0) || near(pitch, 32768))) {
            // CT_Box: a quarter roll turns the local Y extent vertical.
            if (near(roll, 16384) || near(roll, 49152)) std::swap(f.width, f.height);
            else if (!near(roll, 0) && !near(roll, 32768)) continue;
        } else {
            continue;  // CT_Shape or a tilted primitive: not modelled
        }
        if (!(f.radius > 0) || !(f.height > 0) || (!f.cylinder && !(f.width > 0))) continue;
        fences.push_back(std::move(f));
    }
    return fences;
}

bool LoadPreTrollLayout(const wand::Hp1ActorVisualCensus& census, PreTrollLayout& out, std::string* error) {
    if (census.status != wand::Hp1ProfileStatus::ok) return Fail(error, "census is not ok");
    PreTrollLayout layout;
    std::vector<std::pair<int, std::string>> touch;
    for (const auto& actor : census.actors) {
        const auto name = ClassName(actor);
        if (name == "tut1.tut1ron") layout.ron_reference = actor.actor_reference;
        if (name != "hpbase.cutscene") continue;
        const auto object = Fold(actor.object_name);
        if (Boolean(actor, "bLevelLoadStarts", false)) { layout.intro_scene = object; continue; }
        if (!Boolean(actor, "bTouchStarts", true)) continue;
        int number = 0;
        for (const char c : object) if (c >= '0' && c <= '9') number = number * 10 + (c - '0');
        touch.emplace_back(number, object);
    }
    std::sort(touch.begin(), touch.end());
    for (auto& [n, name] : touch) layout.ron_steps.push_back(name);
    layout.exit_stem = FindExit(census, &layout.exit_scene);
    // Movers with no InitialState default to BumpOpenTimed, which has no
    // Trigger function: the events aimed at them are no-ops (Trigger22 → MainDoor1).
    for (const auto& actor : census.actors) {
        if (ClassName(actor) != "engine.mover" || actor.initial_state_serialized) continue;
        const auto tag = Fold(actor.tag);
        if (tag.empty() || tag == "mover") continue;
        for (const auto& trigger : census.actors)
            if (ClassName(trigger) == "engine.trigger" && Fold(trigger.event) == tag &&
                std::find(layout.inert_door_tags.begin(), layout.inert_door_tags.end(), tag) == layout.inert_door_tags.end())
                layout.inert_door_tags.push_back(tag);
    }
    if (layout.intro_scene.empty()) return Fail(error, "no level-load cutscene");
    if (layout.exit_stem.empty() || layout.ron_steps.empty() || layout.ron_steps.back() != layout.exit_scene)
        return Fail(error, "exit cutscene is not the last touch step");
    if (layout.ron_reference == 0) return Fail(error, "no Tut1Ron");
    layout.fences = LoadBlockerFences(census);
    // Placed Harry spawn and the triggers Harry (and Ron) fire.
    for (const auto& actor : census.actors) {
        const auto name = ClassName(actor);
        if (name == "harrypotter.harry" && !layout.harry_reference) {
            layout.harry_reference = actor.actor_reference;
            layout.harry_location = Location(actor);
            layout.harry_yaw_units = actor.rotation_units[1];
        }
        if (name != "engine.trigger" || !Boolean(actor, "bInitiallyActive", true)) continue;
        // ETriggerType: 0 Player, 1 Pawn, 2 Class, 3 Any, 4 Shoot.
        const auto type = Bits(Property(actor, "TriggerType"), 0);
        const auto proximity = ObjectPath(actor, "ClassProximityType");
        const bool harry = type == 0 || type == 1 || type == 3 || (type == 2 && proximity == "harrypotter.harry");
        if (harry) layout.harry_triggers.push_back({actor.actor_reference, type == 1 || type == 3});
    }
    if (layout.harry_reference == 0) return Fail(error, "no placed Harry");
    out = std::move(layout);
    return true;
}

bool PreTrollGate::CanStart(std::string_view scene) const {
    const auto folded = Fold(scene);
    const auto found = std::find(steps_.begin(), steps_.end(), folded);
    if (found == steps_.end()) return true;  // not a gated step
    return static_cast<std::size_t>(found - steps_.begin()) >= completed_;
}
std::vector<std::string> PreTrollGate::Skipped(std::string_view scene) const {
    const auto found = std::find(steps_.begin(), steps_.end(), Fold(scene));
    if (found == steps_.end()) return {};
    const auto index = static_cast<std::size_t>(found - steps_.begin());
    if (index <= completed_) return {};
    return {steps_.begin() + static_cast<std::ptrdiff_t>(completed_), found};
}
void PreTrollGate::Started(std::string_view scene) {
    const auto found = std::find(steps_.begin(), steps_.end(), Fold(scene));
    if (found == steps_.end() || !CanStart(scene)) return;
    completed_ = static_cast<std::size_t>(found - steps_.begin()) + 1;
}

bool TrollChapter::Load(const TrollMapLayout& layout, const BossConfig& boss, std::uint32_t seed) {
    TrollChapter next;
    next.layout_ = layout;
    if (!BeginChase(next.troll_, next.layout_.course, layout.chase_start, layout.chase, seed)) return false;
    if (!LoadFight(next.fight_, layout.washroom, boss, seed * 7919U + 3U)) return false;
    next.gaps_ = JumpGaps(next.layout_.course.chain, next.layout_.chase);
    next.loaded_ = true;
    *this = std::move(next);
    return true;
}

void TrollChapter::Absorb(const std::vector<ChaseEvent>& events, ChapterOutput& out) {
    for (const auto& e : events) {
        switch (e.kind) {
        case ChaseEventKind::send_event:
            out.dispatch.push_back(e.tag);
            if (e.tag == "starttrollbosscutscene") phase_ = ChapterPhase::washroom_cutscene;
            break;
        case ChaseEventKind::stop_encounter: encounter_ = false; break;
        case ChaseEventKind::freeze_harry: out.freeze_harry = true; break;
        case ChaseEventKind::club_kill:
        case ChaseEventKind::kill_harry:
            out.harry_killed = true; encounter_ = false; phase_ = ChapterPhase::failed;
            break;
        default: break;
        }
        out.chase.push_back(e);
    }
}
void TrollChapter::Absorb(const std::vector<BossEvent>& events, ChapterOutput& out) {
    for (const auto& e : events) {
        if (e.kind == BossEventKind::victory) {
            out.dispatch.push_back(e.tag);
            phase_ = ChapterPhase::victory;
            fast_flipendo_ = false;
        }
        out.boss.push_back(e);
    }
}

ChapterOutput TrollChapter::OnEvent(std::string_view raw, const FightPose* live) {
    ChapterOutput out;
    if (!loaded_) return out;
    const auto tag = Fold(raw);
    // BossEncounterTrigger0 (Tag EricSezRUN): StartBossEncounter with
    // bReverseInput, then Trigger on every boss tagged with its Event.
    if (tag == "ericsezrun" || tag == "trollbosstriggerevent") {
        if (phase_ == ChapterPhase::intro || phase_ == ChapterPhase::chase) {
            encounter_ = true;
            if (TriggerChase(troll_)) phase_ = ChapterPhase::chase;
        }
    } else if (tag == "bathroomron") {
        // BathroomRon.Trigger: starts the fight and calls Player.StopBossEncounter().
        encounter_ = false;
        Absorb(live ? StartFight(fight_, *live) : StartFight(fight_), out);
        if (phase_ != ChapterPhase::victory) phase_ = ChapterPhase::fight;
    } else if (tag == "btrollencountertrigger") {
        // BossEncounterTrigger1 (ForceSpellType 13) + TriggerChangeActorProps0
        // (BlockPlayerBRoomTroll bBlockPlayers = true).
        fast_flipendo_ = true;
        fence_ = true;
        for (auto& f : layout_.fences) if (f.tag == "blockplayerbroomtroll") f.blocking = true;
        out.dispatch.push_back("blockplayerbroomtroll");
    }
    return out;
}

ChapterOutput TrollChapter::Advance(float seconds, const Vec& harry, bool harry_dead) {
    ChapterOutput out;
    if (!loaded_) return out;
    if (troll_.state != ChaseState::destroyed)
        Absorb(AdvanceChase(troll_, layout_.course, layout_.chase, seconds, harry, harry_dead), out);
    if (fight_.started) Absorb(AdvanceFight(fight_, seconds, harry), out);
    if (phase_ == ChapterPhase::chase || phase_ == ChapterPhase::intro) {
        float dps = PitDamagePerSecond(layout_.course.chain, harry);
        if (dps > 0 && !layout_.pain_zones.empty()) dps = layout_.pain_zones.front().damage_per_second;
        out.pit_damage_per_second = dps;
    }
    return out;
}

ChapterOutput TrollChapter::Flipendo(const Vec& point, float radius) {
    ChapterOutput out;
    if (loaded_ && fight_.started) Absorb(FlipendoAt(fight_, point, radius), out);
    return out;
}

bool TrollChapter::OwnsTrigger(std::int32_t reference) const {
    if (!loaded_ || reference == 0) return false;
    return std::any_of(layout_.course.triggers.begin(), layout_.course.triggers.end(),
        [&](const ProximityTrigger& t) { return t.reference == reference; });
}
bool TrollChapter::BlocksTouchStart(std::int32_t reference) const {
    return loaded_ && reference != 0 && reference == layout_.victory_scene_reference && phase_ != ChapterPhase::victory;
}
bool TrollChapter::SinkDestroyed(std::int32_t reference) const {
    if (!loaded_ || reference == 0) return false;
    for (std::size_t i = 0; i < layout_.sink_references.size() && i < fight_.sinks_broken.size(); ++i)
        if (layout_.sink_references[i] == reference) return fight_.sinks_broken[i];
    return false;
}

ChapterSnapshot TrollChapter::Snapshot() const {
    ChapterSnapshot s;
    s.troll = troll_;
    for (const auto& t : layout_.course.triggers) s.fired.push_back(t.fired);
    s.phase = phase_;
    s.encounter = encounter_;
    return s;
}

bool TrollChapter::Restore(const ChapterSnapshot& s) {
    if (!loaded_ || s.fired.size() != layout_.course.triggers.size() || s.phase == ChapterPhase::fight ||
        s.phase == ChapterPhase::victory || s.troll.target >= layout_.course.chain.size()) return false;
    troll_ = s.troll;
    troll_.harry_killed = false;
    if (troll_.state == ChaseState::club_approach || troll_.state == ChaseState::stomp) troll_.state = ChaseState::patrol;
    for (std::size_t i = 0; i < s.fired.size(); ++i) layout_.course.triggers[i].fired = s.fired[i];
    phase_ = s.phase == ChapterPhase::failed ? ChapterPhase::chase : s.phase;
    encounter_ = s.encounter;
    return true;
}

// ChapterSnapshot text bank.
namespace {
// Every clip name ChaseTroll::animation takes (quest_troll_chase.h).
constexpr std::array<std::string_view, 9> kChaseClips{"breath", "breathe", "run", "swing", "walk",
                                                      "JumpLeftStart", "JumpRightStart", "JumpLeft", "JumpRight"};
}  // namespace
std::string SaveChapterSnapshot(const ChapterSnapshot& s) {
    const auto clip = std::ranges::find(kChaseClips, s.troll.animation);
    if (clip == kChaseClips.end()) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "TC1 " << static_cast<unsigned>(s.phase) << ' ' << s.encounter << ' ' << s.fired.size();
    for (const bool fired : s.fired) out << ' ' << fired;
    const auto& t = s.troll;
    out << ' ' << static_cast<unsigned>(t.state);
    for (const auto* v : {&t.position, &t.velocity, &t.leg_start, &t.approach_target})
        for (const float f : *v) out << ' ' << f;
    out << ' ' << t.target << ' ' << t.previous;
    for (const float f : {t.ground_speed, t.state_time, t.swing_time, t.jump_start_z, t.jump_floor_z, t.jump_anim_rate,
                          t.ambient_door_timer, t.ambient_attack_timer, t.anim_rate})
        out << ' ' << f;
    out << ' ' << static_cast<unsigned>(t.approach_phase);
    for (const bool b : {t.swinging, t.swing_checked, t.swing_sound, t.ignore_harry, t.harry_killed, t.landing, t.left_foot,
                         t.stomp_moving, t.death_allowed})
        out << ' ' << b;
    out << ' ' << (clip - kChaseClips.begin()) << ' ' << t.random.state;
    return out.str();
}
bool RestoreChapterSnapshot(std::string_view text, ChapterSnapshot& snapshot) {
    std::istringstream in{std::string(text)};
    in.imbue(std::locale::classic());
    std::string magic;
    unsigned phase = 0, state = 0, approach = 0;
    std::size_t fired = 0, clip = 0;
    ChapterSnapshot s;
    if (!(in >> magic >> phase >> s.encounter >> fired) || magic != "TC1" || phase > static_cast<unsigned>(ChapterPhase::failed) ||
        fired > 4096)
        return false;
    for (std::size_t i = 0; i < fired; ++i) {
        bool b = false;
        if (!(in >> b)) return false;
        s.fired.push_back(b);
    }
    auto& t = s.troll;
    in >> state;
    for (auto* v : {&t.position, &t.velocity, &t.leg_start, &t.approach_target})
        for (float& f : *v) in >> f;
    in >> t.target >> t.previous;
    for (float* f : {&t.ground_speed, &t.state_time, &t.swing_time, &t.jump_start_z, &t.jump_floor_z, &t.jump_anim_rate,
                     &t.ambient_door_timer, &t.ambient_attack_timer, &t.anim_rate})
        in >> *f;
    in >> approach;
    for (bool* b : {&t.swinging, &t.swing_checked, &t.swing_sound, &t.ignore_harry, &t.harry_killed, &t.landing, &t.left_foot,
                    &t.stomp_moving, &t.death_allowed})
        in >> *b;
    in >> clip >> t.random.state;
    if (!in || state > static_cast<unsigned>(ChaseState::destroyed) || approach > 255 || clip >= kChaseClips.size()) return false;
    in >> std::ws;
    if (!in.eof()) return false;
    const auto finite = [](const Vec& v) { return std::ranges::all_of(v, [](float f) { return std::isfinite(f); }); };
    if (!finite(t.position) || !finite(t.velocity) || !finite(t.leg_start) || !finite(t.approach_target)) return false;
    t.state = static_cast<ChaseState>(state);
    t.approach_phase = static_cast<std::uint8_t>(approach);
    t.animation = kChaseClips[clip];
    s.phase = static_cast<ChapterPhase>(phase);
    snapshot = std::move(s);
    return true;
}

}  // namespace hpvr::quest::troll
