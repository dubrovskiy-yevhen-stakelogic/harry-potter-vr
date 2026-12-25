#include "hpvr/quest_quid_metadata.h"

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_broom_lesson.h"

#include <bit>
#include <cmath>
#include <stdexcept>

namespace hpvr::quest::quidditch {
namespace {

using broom::lesson_detail::Boolean;
using broom::lesson_detail::Merge;
using broom::lesson_detail::Number;
using broom::lesson_detail::Property;

std::uint8_t Byte(const ClassProperties& values, std::string_view name, std::uint8_t fallback) {
    const auto* value = Property(values, name);
    if (!value) return fallback;
    if (value->kind != 1 || value->value.size() != 1)
        throw std::runtime_error("Malformed quidditch byte property: " + std::string(name));
    return value->value[0];
}

std::string NameText(const ClassProperties& values, std::string_view name, unsigned index = 0) {
    const auto* value = Property(values, name, index);
    if (!value) return {};
    if (!value->text_value_serialized) throw std::runtime_error("Malformed quidditch name property: " + std::string(name));
    return value->text_value == "None" ? std::string{} : value->text_value;
}

std::optional<Vec3> VectorProperty(const ClassProperties& values, std::string_view name) {
    const auto* value = Property(values, name);
    if (!value) return std::nullopt;
    if (value->kind != 10 || value->value.size() != 12)
        throw std::runtime_error("Malformed quidditch vector property: " + std::string(name));
    Vec3 result{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        std::uint32_t bits = 0;
        for (unsigned byte = 0; byte < 4; ++byte) bits |= std::uint32_t(value->value[axis * 4 + byte]) << (byte * 8);
        result[axis] = std::bit_cast<float>(bits);
    }
    if (!Finite(result)) throw std::runtime_error("Non-finite quidditch vector property: " + std::string(name));
    return result;
}

Vec3 Location(const wand::Hp1ActorVisual& actor) {
    return {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
}

House HouseFromByte(std::uint8_t value) {
    return value <= 4 ? static_cast<House>(value) : House::Neutral;
}

void ReadPawn(PawnConfig& config, const ClassProperties& properties, const wand::Hp1ActorVisual& actor) {
    config.actor_reference = actor.actor_reference;
    config.name = actor.object_name;
    config.location = Location(actor);
    for (unsigned i = 0; i < 8; ++i) config.paths[i] = Fold(NameText(properties, "Path", i));
    config.switch_paths_on_trigger = Boolean(properties, "bSwitchPathsOnTrigger");
    config.randomize_paths = Boolean(properties, "bRandomizePaths");
    config.hide_time = Number(properties, "fHideTime", config.hide_time);
    config.speed_change_factor = Number(properties, "fSpeedChangeFactor", config.speed_change_factor);
    config.speed_change_period = Number(properties, "fSpeedChangePeriod", config.speed_change_period);
    config.speed_change_first_time = Number(properties, "fSpeedChangeFirstTime", config.speed_change_first_time);
    config.max_speed_changes = static_cast<int>(Number(properties, "MaxSpeedChanges", static_cast<float>(config.max_speed_changes)));
    config.launch_proximity = Number(properties, "fLaunchProximity", config.launch_proximity);
    config.pursuit_abort_distance = Number(properties, "fPursuitAbortDistance", config.pursuit_abort_distance);
    config.pursuit_time_limit = Number(properties, "fPursuitTimeLimit", config.pursuit_time_limit);
    config.launch_speed = Number(properties, "fLaunchSpeed", config.launch_speed);
    config.launch_velocity_compensation = Number(properties, "fLaunchVelocityCompensation", config.launch_velocity_compensation);
    config.damage = Number(properties, "Damage", config.damage);
    config.collision_radius = Number(properties, "CollisionRadius", config.collision_radius);
    config.initial_cruising = Fold(actor.initial_state) == "cruising";
    if (std::ranges::all_of(config.paths, [](const auto& path) { return path.empty(); }))
        throw std::runtime_error("Quidditch pawn without paths: " + actor.object_name);
}

} // namespace

QuidMetadata ParseQuidMetadata(const wand::Hp1ActorVisualCensus& census, const QuidClassDefaults& defaults) {
    QuidMetadata result;
    try {
        if (census.status != wand::Hp1ProfileStatus::ok) throw std::runtime_error(census.error);
        std::vector<std::pair<std::string, InterpPoint>> points;
        ClassProperties broom_properties = defaults.broom;
        bool have_snitch = false;
        for (const auto& actor : census.actors) {
            const auto cls = Fold(actor.qualified_class_name);
            const auto& own = actor.serialized_properties;
            if (cls == "engine.interpolationpoint") {
                if (!actor.tag_serialized || !actor.location_serialized) continue;
                InterpPoint point;
                point.actor_reference = actor.actor_reference;
                point.position = static_cast<int>(Number(own, "Position", 0));
                point.location = Location(actor);
                point.start_control = VectorProperty(own, "StartControlPoint").value_or(Vec3{});
                point.end_control = VectorProperty(own, "EndControlPoint").value_or(Vec3{});
                point.speed_serialized = Property(own, "DesiredSpeed") != nullptr;
                point.desired_speed = Number(own, "DesiredSpeed", 0);
                point.end_of_path = Boolean(own, "bEndOfPath");
                if (const auto* next = Property(own, "Next"); next && next->object_reference_serialized)
                    point.next_reference = next->object_reference;
                points.emplace_back(actor.tag, point);
            } else if (cls == "hub2.quidditchreferee") {
                if (result.referee_reference) throw std::runtime_error("Duplicate QuidditchReferee");
                result.referee_reference = actor.actor_reference;
                auto properties = defaults.referee;
                Merge(properties, own);
                auto& r = result.referee;
                r.opponent = HouseFromByte(Byte(properties, "Opponent", static_cast<std::uint8_t>(House::Ravenclaw)));
                r.play_mode = static_cast<PlayMode>(std::min<std::uint8_t>(2, Byte(properties, "PlayMode", 0)));
                r.mechanic = static_cast<PlayMechanic>(std::min<std::uint8_t>(2, Byte(properties, "PlayMechanic", 2)));
                r.hoops_to_hit = static_cast<int>(Number(properties, "HoopsToHit", 3));
                r.tracking_offset = Number(properties, "fSnitchTrackingOffset", r.tracking_offset);
                r.gain_radius_at0 = Number(properties, "fSnitchMaxGainRadiusAt0", r.gain_radius_at0);
                r.neutral_radius_at0 = Number(properties, "fSnitchNeutralRadiusAt0", r.neutral_radius_at0);
                r.neutral_radius_at100 = Number(properties, "fSnitchNeutralRadiusAt100", r.neutral_radius_at100);
                r.loss_radius_at0 = Number(properties, "fSnitchMaxLossRadiusAt0", r.loss_radius_at0);
                r.gain_rate = Number(properties, "fSnitchMaxGainRate", r.gain_rate);
                r.loss_rate = Number(properties, "fSnitchMaxLossRate", r.loss_rate);
                r.catch_tries = static_cast<int>(Number(properties, "SnitchMaxCatchTries", static_cast<float>(r.catch_tries)));
                if (Property(properties, "bNeedsCommentator")) r.needs_commentator = Boolean(properties, "bNeedsCommentator");
                if (!(r.gain_radius_at0 < r.neutral_radius_at0 && r.neutral_radius_at0 < r.loss_radius_at0) ||
                    r.neutral_radius_at100 <= 0 || r.gain_rate <= 0 || r.loss_rate <= 0 || r.catch_tries <= 0)
                    throw std::runtime_error("Invalid quidditch referee values");
            } else if (cls == "hub2.snitch") {
                if (have_snitch) throw std::runtime_error("Duplicate Snitch");
                have_snitch = true;
                auto properties = defaults.pawn;
                Merge(properties, defaults.snitch);
                Merge(properties, own);
                result.snitch = SnitchDefaults();
                ReadPawn(result.snitch, properties, actor);
            } else if (cls == "hub2.bludger") {
                auto properties = defaults.pawn;
                Merge(properties, defaults.bludger);
                Merge(properties, own);
                auto config = BludgerDefaults();
                ReadPawn(config, properties, actor);
                result.bludgers.push_back(config);
            } else if (cls == "hub2.quaffle") {
                auto properties = defaults.pawn;
                Merge(properties, own);
                auto config = QuaffleDefaults();
                ReadPawn(config, properties, actor);
                result.quaffles.push_back(config);
            } else if (cls == "harrypotter.quidplayer") {
                PlayerConfig player;
                player.actor_reference = actor.actor_reference;
                player.name = actor.object_name;
                const auto role = ParsePlayerRole(actor.initial_state_serialized ? actor.initial_state : "");
                if (!role) throw std::runtime_error("Unknown QuidPlayer state " + actor.initial_state);
                player.role = *role;
                player.path = Fold(NameText(own, "Path"));
                player.damage = Number(own, "Damage", player.damage);
                player.intro_path = Fold(NameText(own, "Path_Intro"));
                player.mesh_reference = actor.mesh_reference;
                player.skins = actor.skin_references;
                player.location = Location(actor);
                if (player.path.empty()) throw std::runtime_error("QuidPlayer without Path: " + actor.object_name);
                if (player.role == PlayerRole::Seeker && !result.seeker_reference)
                    result.seeker_reference = actor.actor_reference;
                result.players.push_back(std::move(player));
            } else if (cls == "harrypotter.broomharry") {
                if (result.harry_reference) throw std::runtime_error("Duplicate BroomHarry");
                result.harry_reference = actor.actor_reference;
                result.harry_mesh_reference = actor.mesh_reference;
                if (const auto* mesh = Property(own, "Mesh"); mesh && !mesh->object_path.empty())
                    result.harry_mesh_name = mesh->object_path.back();
                result.harry_location = Location(actor);
                result.harry_yaw = RotationUnitsToRadians(static_cast<float>(actor.rotation_units[1]));
                Merge(broom_properties, own);
            } else if (cls == "engine.blockall" || cls == "engine.blockplayer") {
                if (!actor.collision_radius_serialized || !actor.collision_height_serialized) continue;
                CylinderBlocker blocker;
                blocker.actor_reference = actor.actor_reference;
                blocker.center = Location(actor);
                blocker.radius = actor.collision_radius;
                blocker.half_height = actor.collision_height;
                // CollideType 1 = CT_OrientedCylinder.
                const auto collide_type = Byte(own, "CollideType", 0);
                blocker.axis = collide_type == 1 ? OrientedAxis(actor.rotation_units) : Vec3{0, 0, 1};
                if (collide_type == 2) { // CT_Box (CollisionWidth = local Y half extent)
                    const auto axes = RotatorAxes(actor.rotation_units);
                    blocker.box = true;
                    blocker.box_x = axes[0];
                    blocker.box_y = axes[1];
                    blocker.axis = axes[2];
                    blocker.half_width = Number(own, "CollisionWidth", actor.collision_radius);
                    if (!std::isfinite(blocker.half_width) || blocker.half_width < 0)
                        throw std::runtime_error("Invalid quidditch box width: " + actor.object_name);
                }
                result.blockers.push_back(blocker);
            } else if (cls == "hub2.quidditchcrowd") {
                QuidCrowd crowd;
                crowd.actor_reference = actor.actor_reference;
                crowd.location = Location(actor);
                crowd.affiliation = HouseFromByte(Byte(own, "Affiliation", 4)); // class default HA_Neutral
                crowd.ambient_sound_reference = actor.ambient_sound_reference;
                crowd.sound_volume = actor.sound_volume;
                crowd.sound_pitch = actor.sound_pitch;
                crowd.sound_radius = actor.sound_radius;
                crowd.cheer_volume = Byte(own, "CheerVolume", 255);
                crowd.cheer_pitch = Byte(own, "CheerPitch", 64);
                crowd.cheer_radius = Byte(own, "CheerRadius", 200);
                result.crowds.push_back(crowd);
            } else if (cls == "hpmodels.quidgoal") {
                QuidGoalPost goal;
                goal.actor_reference = actor.actor_reference;
                goal.location = Location(actor);
                goal.draw_scale = actor.draw_scale;
                goal.on_pitch = goal.location[1] > -8000;
                result.goals.push_back(goal);
            } else if (cls == "hpbase.cutscene" && actor.tag_serialized) {
                if (!result.cutscenes_by_tag.emplace(Fold(actor.tag), actor.actor_reference).second)
                    throw std::runtime_error("Duplicate quidditch cutscene tag " + actor.tag);
            } else if (cls == "engine.musicevent" && actor.tag_serialized) {
                result.music_by_tag.emplace(Fold(actor.tag), actor.actor_reference);
            } else if (cls == "harrypotter.triggerchangelevel" || cls == "hpbase.triggerchangelevel") {
                if (const auto* map = Property(own, "NewMapName"); map && map->text_value_serialized)
                    result.change_level_map = map->text_value;
            }
        }
        std::string path_error;
        result.paths = BuildPaths(points, &path_error);
        if (!path_error.empty()) throw std::runtime_error(path_error);
        if (!result.referee_reference || !have_snitch || !result.harry_reference)
            throw std::runtime_error("Incomplete quidditch roles (referee, snitch, BroomHarry)");
        auto require = [&](const PawnConfig& pawn) {
            for (const auto& path : pawn.paths)
                if (!path.empty() && !result.paths.contains(path))
                    throw std::runtime_error("Missing quidditch path " + path + " for " + pawn.name);
        };
        require(result.snitch);
        for (const auto& pawn : result.bludgers) require(pawn);
        for (const auto& pawn : result.quaffles) require(pawn);
        for (const auto& player : result.players) {
            if (!result.paths.contains(player.path)) throw std::runtime_error("Missing player path " + player.path);
            if (!player.intro_path.empty() && !result.paths.contains(player.intro_path))
                throw std::runtime_error("Missing player intro path " + player.intro_path);
        }
        for (const auto* name : {"ipgharry_intro", "ipharry_win"})
            if (!result.paths.contains(name)) throw std::runtime_error(std::string("Missing Harry path ") + name);
        // Crowd chains by affiliation, as linked by the referee.
        for (const auto& crowd : result.crowds) {
            if (crowd.affiliation == House::Gryffindor) ++result.referee.crowd_counts[0];
            else if (crowd.affiliation == result.referee.opponent) ++result.referee.crowd_counts[1];
            else ++result.referee.crowd_counts[2];
        }
        result.broom.air_speed_normal = Number(broom_properties, "AirSpeedNormal", result.broom.air_speed_normal);
        result.broom.air_speed_boost = Number(broom_properties, "AirSpeedBoost", result.broom.air_speed_boost);
        result.broom.pitch_limit_up_degrees = Number(broom_properties, "PitchLimitUp", result.broom.pitch_limit_up_degrees);
        result.broom.pitch_limit_down_degrees = Number(broom_properties, "PitchLimitDown", result.broom.pitch_limit_down_degrees);
        result.broom.wall_damage = Number(broom_properties, "WallDamage", result.broom.wall_damage);
        if (!(result.broom.air_speed_normal > 0) || result.broom.air_speed_boost < result.broom.air_speed_normal)
            throw std::runtime_error("Invalid quidditch broom speeds");
        std::string comment_error;
        if (!DecodeCommentTable(defaults.commentator, result.comments, &comment_error))
            result.comments = FallbackCommentTable();
        result.valid = true;
    } catch (const std::exception& error) {
        result.error = error.what();
        result.valid = false;
    }
    return result;
}

QuidClassDefaults LoadQuidClassDefaults(const std::filesystem::path& root) {
    using broom::lesson_detail::Class;
    const auto hub2 = root / "system/Hub2.u", harry = root / "system/HarryPotter.u";
    const auto hub2_table = wand::inspect_hp1_package_link_table(hub2);
    const auto harry_table = wand::inspect_hp1_package_link_table(harry);
    if (hub2_table.status != wand::Hp1ProfileStatus::ok || harry_table.status != wand::Hp1ProfileStatus::ok)
        throw std::runtime_error("Quidditch class packages unavailable");
    QuidClassDefaults defaults;
    defaults.referee = Class(hub2, hub2_table, "QuidditchReferee");
    defaults.pawn = Class(hub2, hub2_table, "QuidditchPawn");
    defaults.snitch = Class(hub2, hub2_table, "Snitch");
    defaults.bludger = Class(hub2, hub2_table, "Bludger");
    defaults.broom = Class(harry, harry_table, "BroomHarry");
    // The commentator table is optional: the parser falls back to the
    // evidence table when it does not decode.
    try { defaults.commentator = Class(hub2, hub2_table, "QuidCommentator"); } catch (const std::exception&) {}
    return defaults;
}

QuidMetadata LoadQuidMetadata(const std::filesystem::path& root, const wand::Hp1ActorVisualCensus& census,
                              bool in_hub_flow) {
    try {
        auto result = ParseQuidMetadata(census, LoadQuidClassDefaults(root));
        result.referee.in_hub_flow = in_hub_flow;
        return result;
    } catch (const std::exception& error) {
        QuidMetadata result;
        result.error = error.what();
        return result;
    }
}

} // namespace hpvr::quest::quidditch
