#pragma once

// Map 26, Lev5_FlyKeys: the Winged Keys broom mini-game. A model of the retail behaviour; no
// UnrealScript was copied. Retail actors:
//   * HarryPotter.BroomHarry      the player;
//   * Hub5.FlyingKeyReferee       (extends QuidditchReferee) the state machine:
//                                 GameIntro3 -> GamePlay -> GameCatch -> GameWon,
//                                 GameLosing -> GameLost -> RestartGame;
//   * Hub5.FlyingKey              (extends Snitch) the key to catch, flying the
//                                 31-point IPFlyingKey loop at 550 uu/s;
//   * Hub5.AngryKey x5            (extends Bludger) hazard swarms on their own
//                                 loops: Seeking -> Pursue -> GetBackOnPath;
//   * HPBase.CutScene             tags Intro, Fail and Win; Win opens the
//                                 Exitdoors movers and changes level.
// Everything here works in Unreal units (z up) and has no renderer, audio or
// OpenXR dependency; the scene runtime maps the emitted events.
//
// FlyingKeyReferee only overrides radii, GameWon and GameLost of QuidditchReferee (quest_quid_match.h).

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_blockers.h"
#include "hpvr/quest_broom_lesson.h"
#include "hpvr/quest_interp_path.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::flykeys {

// The campaign table owns the id, package and exit. These names read that row; the static_asserts
// fail the build if the row moves or changes.
inline constexpr unsigned kFlyKeysMapId = 26;
static_assert(FindQuestMap(kFlyKeysMapId) && FindQuestMap(kFlyKeysMapId)->package_path == "Maps/Lev5_FlyKeys.unr",
              "campaign row 26 is Lev5_FlyKeys");
inline constexpr std::string_view kFlyKeysStem = "lev5_flykeys";
// CutScene4 says `ChangeLevel Lev5_chess`; the file is Maps/Lev5_Chess.unr, so
// the stem is always folded to lower case before travel. The row's next_stem.
inline constexpr std::string_view kFlyKeysNextStem = FindQuestMap(kFlyKeysMapId)->next_stem;
static_assert(kFlyKeysNextStem == "lev5_chess", "row 26 exits to lev5_chess");

using Point = interp::Point;

// Retail values. FlyingKeyReferee/FlyingKey/AngryKey/BroomHarry have script
// bodies, so wand::inspect_hp1_class_visual_defaults cannot read them; these
// come from the owned class-default data and are overridden by any instance property serialized in the map.
struct Tuning {
    // QuidditchReferee proximity model with the FlyingKeyReferee radii.
    float tracking_offset = 150;     // fSnitchTrackingOffset
    float gain_radius0 = 100;        // fSnitchMaxGainRadiusAt0
    float neutral_radius0 = 600;     // fSnitchNeutralRadiusAt0 (Quidditch 500)
    float neutral_radius100 = 200;   // fSnitchNeutralRadiusAt100 (Quidditch 150)
    float loss_radius0 = 1500;       // fSnitchMaxLossRadiusAt0 (Quidditch 1200)
    float gain_rate = 20;            // % per second at or inside the gain radius
    float loss_rate = 10;            // % per second at or beyond the loss radius
    unsigned chime_tiers = 15;       // Q_Through_Hoop01..15
    float trail_off_distance = 480;  // hoop trail hidden when Harry is this close
    float hoop_spacing_seconds = 1.5F;  // Snitch.PostBeginPlay forces fHoopSpacing 1.5
    unsigned hoop_trail_len = 2;        // ... and HoopTrailLen 2
    // GameCatch (baseQHudGame SetFlyingKeys).
    unsigned catch_tries = 3;        // SnitchMaxCatchTries
    float catch_watchdog_seconds = 10;
    float catch_reset_progress = 75;
    // baseQHudGame defaults: the bar is 0..255, iCatchPos 48, the icon starts at
    // iTargetPos = iAimPoint = 128 and moves 256 units/s toward its aim point.
    float catch_bar_width = 256, catch_zone = 48, catch_bar_speed = 256, catch_bar_start = 128;
    float catch_miss_feedback_seconds = .5F;  // fGrabTime: icon feedback only, never a lockout
    // VR catch: the key is presented in front of the head; inside the zone it is
    // within arm's reach, outside it darts away (so the odds follow retail).
    float present_near = 25;         // 0.5 m in front of the head
    float present_far = 75;          // 1.5 m
    float present_side = 30;         // lateral dart amplitude outside the zone
    float present_blend_rate = 4;    // 1/s blend between path and presentation
    float hand_reach = 15;           // 0.3 m between the open hand and the key
    float grab_attempt_radius = 60;  // a grip closing farther away is not a try
    bool hand_grab = true;           // false: button-only timing bar (accessibility)
    // GameWon / GameLost (FlyingKeyReferee overrides).
    float won_delay_seconds = 3;     // Sleep(3) -> TriggerEvent('Win')
    float lost_delay_seconds = 1.2F; // Sleep(1.2) -> TriggerEvent('Fail')
    float dying_seconds = 2.5F;      // VR replacement for the BroomDying fall
    float fail_scene_watchdog = 8;   // CutScene1 sleeps 6 s, then GameReferee
    float intro_watchdog = 120;      // if the Intro never triggers GameReferee
    // FlyingKey (Snitch / QuidditchPawn).
    float key_fallback_speed = 550;
    float speed_change_factor = .8F, speed_change_first = 240, speed_change_period = 60;
    unsigned max_speed_changes = 3;
    // AngryKey (Bludger / QuidditchPawn). IPAngryKey* carry no DesiredSpeed; the
    // native InterpolationManager default is unknown, 400 is an assumption.
    float angry_cruise_speed = 400;
    float launch_proximity = 1000, launch_speed = 350, velocity_compensation = .3F;  // pawn defaults
    // Pursue turns the pawn toward Harry at its RotationRate. The AngryKeys set
    // none; 50000 URU/s (~275 deg/s) is the RotationRate.Yaw of BroomHarry and
    // of every pawn in this map that sets one (assumption). 0 = instant turn.
    float angry_turn_rate_degrees = 50000.0F * 360.0F / 65536.0F;
    float pursuit_abort_distance = 1100, pursuit_time_limit = 4;
    float return_speed = 400;
    float angry_collision_radius = 50;  // Bludger CollisionRadius
    float harry_touch_radius = 30;      // BroomHarry capsule, approximate
    float view_cos = .5F;               // "Harry's camera can see it": 60 deg half-angle
    int bludger_damage = 4;
    float touch_cooldown = 1;
    // Flock members (visual swarm of the badkeys emitter).
    unsigned flock_size = 7;
    float flock_radius = 45, flock_max_accel = 2400, flock_separation = 22;
    // BroomHarry.
    int harry_health = 50;              // lifePotions
    int wall_damage = 1;
    float wall_damage_cooldown = .5F;
    float harry_normal_speed = 400, harry_boost_speed = 800;
    float harry_ramp_seconds = 2.5F, harry_ramp_start_speed = 10;  // GameIntro3 AirSpeed 10
    float pursue_near = 150, pursue_mid = 300;  // BroomHarry.Pursue x1.0/x1.25/x1.9
};

struct AngryKeyInfo {
    std::int32_t reference{};
    Point location{};
    std::string path_tag;
    interp::Path path;
    float launch_proximity{}, launch_speed{};
    // fLaunchVelocityCompensation: parsed for completeness, but retail uses it
    // only in QuidditchPawn.LaunchAtTarget (the projectile path), which the
    // Seeking state has commented out. Pursue never leads the target.
    float velocity_compensation{};
};

struct Metadata {
    bool valid{};
    std::string error;
    std::int32_t player_reference{}, referee_reference{}, key_reference{};
    std::int32_t intro_scene{}, fail_scene{}, win_scene{};
    bool intro_delays_fade_in{};  // Intro CutScene bDelayLevelFadeIn
    Point player_location{}, key_location{};
    std::int32_t player_yaw_units{};
    std::string key_path_tag;
    interp::Path key_path;
    std::vector<AngryKeyInfo> angry_keys;
    std::vector<std::int32_t> exit_doors;       // Mover tag Exitdoors
    std::int32_t camera_crane{};                // Mover tag CamMover
    std::vector<std::int32_t> crane_cameras;    // CutCameraPos tag rotateIt
    blockers::BlockerSet blockers;
    Tuning tuning;
};

namespace detail {
using Properties = std::vector<wand::Hp1ClassDefaultProperty>;
inline std::string Fold(std::string_view v) { return broom::lesson_detail::Fold(v); }
inline std::string Name(const Properties& p, std::string_view name) {
    const auto* value = broom::lesson_detail::Property(p, name);
    if (!value) return {};
    if (!value->text_value_serialized) throw std::runtime_error("Malformed name property: " + std::string(name));
    return value->text_value;
}
inline Point Vector(const Properties& p, std::string_view name) {
    const auto* value = broom::lesson_detail::Property(p, name);
    if (!value) return {};
    if (value->value.size() != 12 || (value->kind != 10 && value->kind != 11))
        throw std::runtime_error("Malformed vector property: " + std::string(name));
    Point out{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        std::uint32_t bits = 0;
        for (unsigned byte = 0; byte < 4; ++byte) bits |= std::uint32_t(value->value[axis * 4 + byte]) << (byte * 8);
        out[axis] = std::bit_cast<float>(bits);
    }
    return out;
}
inline float Number(const Properties& p, std::string_view name, float fallback) {
    return broom::lesson_detail::Number(p, name, fallback);
}
inline Point Location(const wand::Hp1ActorVisual& a) {
    return {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z};
}

struct RawPoint {
    interp::PathPoint point;
    std::int32_t next{};  // serialized Next object reference (0 when absent)
};
} // namespace detail

// Orders one Tag's points. Unique Positions sort as InterpolationPoint.BeginPlay
// relinks them. When every point shares a Position (IPAngryKey2/3/4), BeginPlay
// finds no higher Position and keeps the saved Next links, and FlyOnPath starts
// at the first Position-0 point in actor order: walk that ring and renumber it.
[[nodiscard]] inline interp::Path BuildRingPath(const std::string& tag, std::vector<detail::RawPoint> raw) {
    std::vector<interp::PathPoint> points;
    std::map<float, unsigned> positions;
    for (const auto& r : raw) ++positions[r.point.position];
    const bool unique = positions.size() == raw.size();
    if (unique || raw.size() < 2) {
        for (const auto& r : raw) points.push_back(r.point);
        return interp::BuildPath(tag, std::move(points));
    }
    if (positions.size() != 1) {
        interp::Path bad;
        bad.tag = tag;
        bad.error = "Interpolation path mixes duplicate and distinct Positions: " + tag;
        return bad;
    }
    std::size_t at = 0;
    std::vector<bool> seen(raw.size());
    for (std::size_t step = 0; step < raw.size(); ++step) {
        if (seen[at]) break;
        seen[at] = true;
        auto point = raw[at].point;
        point.position = float(step) * 10.0F;
        point.end_of_path = false;
        points.push_back(point);
        const auto next = std::ranges::find_if(raw, [&](const auto& r) { return r.point.reference == raw[at].next; });
        if (next == raw.end()) break;
        at = static_cast<std::size_t>(next - raw.begin());
    }
    if (points.size() != raw.size() || raw[at].point.reference != raw.front().point.reference) {
        interp::Path bad;
        bad.tag = tag;
        bad.error = "Interpolation path Next chain is not one closed ring: " + tag;
        return bad;
    }
    return interp::BuildPath(tag, std::move(points));
}

[[nodiscard]] inline Metadata ParseMetadata(const wand::Hp1ActorVisualCensus& census, Tuning tuning = {}) {
    using namespace detail;
    Metadata m;
    try {
        if (census.status != wand::Hp1ProfileStatus::ok) throw std::runtime_error(census.error);
        std::map<std::string, std::vector<RawPoint>> paths;
        Properties harry, key, referee;
        struct RawAngry { std::int32_t reference; Point location; Properties properties; };
        std::vector<RawAngry> angry;
        auto single = [](std::int32_t& into, const wand::Hp1ActorVisual& actor) {
            if (into != 0 || actor.actor_reference <= 0) throw std::runtime_error("Duplicate flying-keys role: " + actor.object_name);
            into = actor.actor_reference;
        };
        for (const auto& actor : census.actors) {
            const auto cls = Fold(actor.qualified_class_name);
            const auto tag = actor.tag_serialized ? Fold(actor.tag) : std::string{};
            if (cls == "harrypotter.broomharry") {
                single(m.player_reference, actor); harry = actor.serialized_properties;
                m.player_location = Location(actor); m.player_yaw_units = actor.rotation_units[1];
            } else if (cls == "hub5.flyingkeyreferee") {
                single(m.referee_reference, actor); referee = actor.serialized_properties;
            } else if (cls == "hub5.flyingkey") {
                single(m.key_reference, actor); key = actor.serialized_properties;
                m.key_location = Location(actor);
            } else if (cls == "hub5.angrykey") {
                if (actor.actor_reference <= 0) throw std::runtime_error("Invalid AngryKey reference");
                angry.push_back({actor.actor_reference, Location(actor), actor.serialized_properties});
            } else if (cls == "hpbase.cutscene" && !tag.empty()) {
                if (tag == "intro") {
                    single(m.intro_scene, actor);
                    m.intro_delays_fade_in = broom::lesson_detail::Boolean(actor.serialized_properties, "bDelayLevelFadeIn");
                }
                else if (tag == "fail") single(m.fail_scene, actor);
                else if (tag == "win") single(m.win_scene, actor);
            } else if (cls == "engine.mover" && tag == "exitdoors") {
                m.exit_doors.push_back(actor.actor_reference);
            } else if (cls == "engine.mover" && tag == "cammover") {
                single(m.camera_crane, actor);
            } else if (cls == "hpbase.cutcamerapos" && tag == "rotateit") {
                m.crane_cameras.push_back(actor.actor_reference);
            } else if (cls == "engine.interpolationpoint") {
                if (tag.empty() || !actor.location_serialized)
                    throw std::runtime_error("Interpolation point without tag or location");
                const auto& p = actor.serialized_properties;
                RawPoint raw;
                raw.point.reference = actor.actor_reference;
                raw.point.position = Number(p, "Position", 0);
                raw.point.location = Location(actor);
                raw.point.start_control = Vector(p, "StartControlPoint");
                raw.point.end_control = Vector(p, "EndControlPoint");
                raw.point.desired_speed = Number(p, "DesiredSpeed", 0);
                raw.point.path_dist = Number(p, "PathDist", 0);
                raw.point.end_of_path = broom::lesson_detail::Boolean(p, "bEndOfPath");
                if (const auto* next = broom::lesson_detail::Property(p, "Next"); next && next->object_reference_serialized)
                    raw.next = next->object_reference;
                paths[tag].push_back(raw);
            }
        }
        if (!m.player_reference || !m.referee_reference || !m.key_reference || !m.intro_scene || !m.fail_scene ||
            !m.win_scene)
            throw std::runtime_error("Incomplete flying-keys roles");
        if (angry.empty()) throw std::runtime_error("No AngryKey hazards");
        if (m.exit_doors.empty()) throw std::runtime_error("No Exitdoors movers");
        auto build = [&](const std::string& tag) {
            const auto found = paths.find(tag);
            if (tag.empty() || found == paths.end()) throw std::runtime_error("Missing interpolation path: " + tag);
            auto path = BuildRingPath(tag, found->second);
            if (!path.valid) throw std::runtime_error(path.error);
            return path;
        };
        m.key_path_tag = Fold(Name(key, "Path"));
        m.key_path = build(m.key_path_tag);
        if (!m.key_path.loop) throw std::runtime_error("The flying key's path must loop");
        // Referee instance overrides (none in retail; the class defaults apply).
        tuning.tracking_offset = Number(referee, "fSnitchTrackingOffset", tuning.tracking_offset);
        tuning.gain_radius0 = Number(referee, "fSnitchMaxGainRadiusAt0", tuning.gain_radius0);
        tuning.neutral_radius0 = Number(referee, "fSnitchNeutralRadiusAt0", tuning.neutral_radius0);
        tuning.neutral_radius100 = Number(referee, "fSnitchNeutralRadiusAt100", tuning.neutral_radius100);
        tuning.loss_radius0 = Number(referee, "fSnitchMaxLossRadiusAt0", tuning.loss_radius0);
        tuning.harry_normal_speed = Number(harry, "AirSpeedNormal", tuning.harry_normal_speed);
        tuning.harry_boost_speed = Number(harry, "AirSpeedBoost", tuning.harry_boost_speed);
        tuning.wall_damage = static_cast<int>(Number(harry, "WallDamage", float(tuning.wall_damage)));
        for (const auto& a : angry) {
            AngryKeyInfo info;
            info.reference = a.reference;
            info.location = a.location;
            info.path_tag = Fold(Name(a.properties, "Path"));
            info.path = build(info.path_tag);
            info.launch_proximity = Number(a.properties, "fLaunchProximity", tuning.launch_proximity);
            info.launch_speed = Number(a.properties, "fLaunchSpeed", tuning.launch_speed);
            info.velocity_compensation =
                Number(a.properties, "fLaunchVelocityCompensation", tuning.velocity_compensation);
            if (!(info.launch_proximity >= 0) || !(info.launch_speed > 0) || !std::isfinite(info.velocity_compensation))
                throw std::runtime_error("Invalid AngryKey tuning");
            m.angry_keys.push_back(std::move(info));
        }
        if (!(tuning.gain_radius0 > 0) || tuning.neutral_radius0 <= tuning.gain_radius0 ||
            tuning.loss_radius0 <= tuning.neutral_radius0 || !(tuning.neutral_radius100 > 0) ||
            tuning.neutral_radius100 > tuning.neutral_radius0 || !(tuning.harry_normal_speed > 0) ||
            tuning.harry_boost_speed < tuning.harry_normal_speed || !(tuning.tracking_offset >= 0))
            throw std::runtime_error("Invalid flying-keys tuning");
        m.tuning = tuning;
        m.blockers = blockers::LoadBlockers(census);
        if (!m.blockers.valid) throw std::runtime_error(m.blockers.error);
        m.valid = true;
    } catch (const std::exception& error) {
        m.valid = false;
        m.error = error.what();
    }
    return m;
}

// ---------------------------------------------------------------- runtime ---

enum class Phase { Intro, Play, Catch, Won, Dying, Lost, FailScene };
enum class AngryState { Cruise, Seeking, Pursue, GetBackOnPath };

enum class EventKind {
    PlayIntroScene,    // GameIntro3.BeginState: TriggerEvent('Intro')
    PlayStarted,       // GameReferee from the Intro: AirSpeed 10, GamePlay
    ProgressChime,     // `value` = tier 1..15 (Q_Through_Hoop01..15) at the key
    CatchStarted,      // 100 %: GameCatch, popup flying_key_text_02
    CatchMissed,       // `value` = tries left
    CatchFailed,       // tries or watchdog exhausted: back to GamePlay at 75 %
    KeyCaught,         // the key is in Harry's hand (attached, halo hidden)
    PlayWinScene,      // GameWon: Sleep(3), TriggerEvent('Win')
    DoorsUnlocked,     // `Trigger ExitDoors` (Win cutscene, or forced on skip)
    KeySpeedChanged,   // `value` = number of x0.8 drops so far
    AngryKeyLaunched,  // `value` = key index; Seeking -> Pursue
    AngryKeyHit,       // `value` = key index; Q_Bludger_Hit1/2, damage applied
    AngryKeyBrushed,   // `value` = key index; a Pursue touch: no damage, returns
    HarryHurt,         // `value` = damage
    HarryDied,         // BroomDying (VR: fade, no fall)
    PlayFailScene,     // GameLost: Sleep(1.2), TriggerEvent('Fail')
    RestartMap,        // GameLost.OnCutSceneEvent -> Level.Game.RestartGame
};

struct Event {
    EventKind kind{};
    int value{};
    Point location{};
};

struct FlockMember {
    Point location{}, velocity{};
    Point orbit_axis{0, 0, 1};
    float orbit_phase{}, orbit_rate{}, orbit_radius{};
    unsigned frame{};  // AngryKeys_A00..A05 flipbook frame
};

struct AngryKey {
    AngryState state = AngryState::Cruise;
    interp::Follower follower;
    Point location{}, velocity{};
    Point heading{1, 0, 0};  // Pursue: the pawn's Rotation (X axis)
    float state_time = 0, touch_cooldown = 0;
    bool touching = false;
    // GetBackOnPath: a cubic from the abort point back to a path point.
    std::array<Point, 4> return_curve{};
    float return_length = 0, return_distance = 0;
    std::size_t return_segment = 0;
    std::vector<FlockMember> flock;
};

struct Hoop {
    Point location{}, forward{1, 0, 0};
    float age = 0;
    unsigned stage = 1;  // BroomHoopTrail stage 1..5 (ring art)
};

struct Hand {
    Point location{};
    bool grab_pressed{};  // rising edge of the grip
    bool valid{};
};

struct Input {
    Point harry_location{};
    Point harry_velocity{};          // Unreal units per second
    Point head_location{};           // eye point, Unreal units
    Point head_forward{1, 0, 0};     // view direction (unit)
    std::array<Hand, 2> hands{};
    bool action_pressed{};           // rising edge: button catch (hand_grab=false)
    bool wall_hit{};                 // non-ceiling collision this frame
    float wall_hit_speed{};          // UU/s at impact
};

struct Game {
    Phase phase = Phase::Intro;
    float phase_time = 0, level_time = 0, play_time = 0, wall_cooldown = 0;
    float progress = 0;               // 0..100
    unsigned chime_tier = 0;
    int health = 50;
    // FlyingKey.
    interp::Follower key_follower;
    Point key_path_location{}, key_forward{1, 0, 0}, key_location{};
    float key_speed_factor = 1;
    unsigned speed_changes = 0;
    float present_weight = 0;
    bool key_in_hand = false;
    int key_hand = -1;
    // GameCatch.
    // baseQHudGame: catch_bar = iTargetPos, catch_aim = iAimPoint, catch_more =
    // bMore, catch_miss_time = fGrabTime (miss icon only).
    float catch_bar = 128, catch_aim = 128, catch_miss_time = 0;
    bool catch_more = false;
    unsigned catch_tries_left = 3;
    // Hoop trail.
    std::vector<Hoop> hoops;
    float hoop_timer = 0;
    bool trail_on = false;
    // AngryKeys.
    std::vector<AngryKey> angry;
    bool intro_requested = false, doors_unlocked = false, restart_emitted = false;
    std::uint32_t random = 0x2545f491U;
    std::vector<Event> events;
};

namespace runtime_detail {
using interp::path_detail::Add;
using interp::path_detail::Dot;
using interp::path_detail::Length;
using interp::path_detail::Normalize;
using interp::path_detail::Scale;
using interp::path_detail::Sub;
inline float Random(Game& g) {
    g.random ^= g.random << 13; g.random ^= g.random >> 17; g.random ^= g.random << 5;
    return float(g.random >> 8) * (1.0F / 16777216.0F);
}
inline void Emit(Game& g, EventKind kind, int value = 0, Point location = {}) {
    g.events.push_back({kind, value, location});
}
inline void Enter(Game& g, Phase phase) {
    g.phase = phase;
    g.phase_time = 0;
}
inline Point Cross(const Point& a, const Point& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline Point Lerp(const Point& a, const Point& b, float t) { return Add(a, Scale(Sub(b, a), t)); }
inline Point CubicPoint(const std::array<Point, 4>& c, float t) { return interp::path_detail::Bezier(c, t); }
inline float CubicLength(const std::array<Point, 4>& c) {
    float length = 0;
    Point previous = c[0];
    for (unsigned i = 1; i <= 24; ++i) {
        const auto p = CubicPoint(c, float(i) / 24.0F);
        length += Length(Sub(p, previous));
        previous = p;
    }
    return length;
}
} // namespace runtime_detail

[[nodiscard]] inline bool HarryControllable(const Game& g) { return g.phase == Phase::Play || g.phase == Phase::Catch; }
// Hazards and wall damage apply only in free flight (BroomHarry.TakeDamage is
// accepted in PlayerWalking only; GameCatch puts Harry in Pursue).
[[nodiscard]] inline bool HarryVulnerable(const Game& g) { return g.phase == Phase::Play; }
[[nodiscard]] inline float Progress01(const Game& g) { return std::clamp(g.progress / 100.0F, 0.0F, 1.0F); }
[[nodiscard]] inline float HarryHealth(const Game& g, const Metadata& m) {
    return m.tuning.harry_health > 0 ? std::clamp(float(g.health) / float(m.tuning.harry_health), 0.0F, 1.0F) : 0.0F;
}
// The key's current path speed (DesiredSpeed times the speed drops).
[[nodiscard]] inline float KeySpeed(const Game& g, const Metadata& m) {
    const float authored = interp::Evaluate(m.key_path, g.key_follower).desired_speed;
    return (authored > 0 ? authored : m.tuning.key_fallback_speed) * g.key_speed_factor;
}
// Harry's broom speed in UU/s: zero until the Intro releases him, then the
// AirSpeed=10 ramp toward AirSpeedNormal (boost keeps AirSpeedBoost).
[[nodiscard]] inline float HarrySpeed(const Game& g, const Metadata& m, bool boost) {
    const auto& t = m.tuning;
    if (!HarryControllable(g)) return 0;
    const float target = boost ? t.harry_boost_speed : t.harry_normal_speed;
    if (g.play_time >= t.harry_ramp_seconds || t.harry_ramp_seconds <= 0) return target;
    const float f = g.play_time / t.harry_ramp_seconds;
    return t.harry_ramp_start_speed + (target - t.harry_ramp_start_speed) * f * f;
}
// BroomHarry.Pursue during GameCatch: autopilot toward the key at 1.0x, 1.25x
// or 1.9x its speed. The scene applies it as a steering assist (comfort).
[[nodiscard]] inline Point PursueVelocity(const Game& g, const Metadata& m, const Point& harry) {
    using namespace runtime_detail;
    if (g.phase != Phase::Catch) return {};
    const auto to = Sub(g.key_path_location, harry);
    const float d = Length(to);
    const float scale = d < m.tuning.pursue_near ? 1.0F : d < m.tuning.pursue_mid ? 1.25F : 1.9F;
    return Scale(Normalize(to), KeySpeed(g, m) * scale);
}
[[nodiscard]] inline bool CatchZone(const Game& g, const Metadata& m) {
    // baseQHudGame.Grab: iTargetPos < iCatchPos (fGrabTime does not matter).
    return g.phase == Phase::Catch && g.catch_bar < m.tuning.catch_zone;
}
[[nodiscard]] inline bool CatchPromptVisible(const Game& g) { return g.phase == Phase::Catch; }
// BroomHoopTrail stage for the hoop art: int(5p/105)+1.
[[nodiscard]] inline unsigned TrailStage(float progress) {
    return static_cast<unsigned>(5.0F * std::clamp(progress, 0.0F, 100.0F) / 105.0F) + 1U;
}

// Proximity model of QuidditchReferee.GamePlay.Tick. Returns the progress rate
// in % per second for one Harry/key configuration.
[[nodiscard]] inline float ProgressRate(const Tuning& t, float progress, const Point& harry, const Point& harry_heading,
                                        const Point& key, bool key_visible = true) {
    using namespace runtime_detail;
    if (!key_visible) return -t.loss_rate;
    const float p = std::clamp(progress, 0.0F, 100.0F) / 100.0F;
    const auto heading = Normalize(harry_heading);
    const auto test = Sub(key, Scale(heading, t.tracking_offset * (1.0F - p)));
    const float d = Length(Sub(harry, test));
    const float scale = 1.0F - p * (t.neutral_radius0 - t.neutral_radius100) / t.neutral_radius0;
    const float gain = t.gain_radius0 * scale, neutral = t.neutral_radius0 * scale, loss = t.loss_radius0 * scale;
    if (d <= gain) return t.gain_rate;
    if (d < neutral) return t.gain_rate * (neutral - d) / (neutral - gain);
    if (d < loss) return -t.loss_rate * (d - neutral) / (loss - neutral);
    return -t.loss_rate;
}

[[nodiscard]] inline Game StartGame(const Metadata& m, std::uint32_t seed = 0x2545f491U) {
    using namespace runtime_detail;
    Game g;
    g.random = seed ? seed : 0x2545f491U;
    g.health = m.tuning.harry_health;
    g.catch_tries_left = m.tuning.catch_tries;
    g.key_follower = interp::StartAt(m.key_path, 0);
    const auto sample = interp::Evaluate(m.key_path, g.key_follower);
    g.key_path_location = g.key_location = sample.location;
    g.key_forward = sample.forward;
    for (const auto& info : m.angry_keys) {
        AngryKey a;
        // QuidditchPawn.FlyOnPath: start at the Position-0 point.
        a.follower = interp::StartAt(info.path, 0);
        a.location = interp::Evaluate(info.path, a.follower).location;
        for (unsigned i = 0; i < m.tuning.flock_size; ++i) {
            FlockMember f;
            f.orbit_axis = Normalize(Point{Random(g) - .5F, Random(g) - .5F, Random(g) + .2F});
            f.orbit_phase = Random(g) * 6.2831853F;
            f.orbit_rate = 3.0F + 4.0F * Random(g);
            f.orbit_radius = m.tuning.flock_radius * (.4F + .6F * Random(g));
            f.location = Add(a.location, Point{(Random(g) - .5F) * 20, (Random(g) - .5F) * 20, (Random(g) - .5F) * 20});
            f.frame = static_cast<unsigned>(Random(g) * 6) % 6;
            a.flock.push_back(f);
        }
        g.angry.push_back(std::move(a));
    }
    return g;
}

[[nodiscard]] inline std::vector<Event> TakeEvents(Game& g) {
    std::vector<Event> out;
    out.swap(g.events);
    return out;
}

namespace runtime_detail {
void StartReturn(AngryKey& a, const AngryKeyInfo& info);
// GamePlay.BeginState: every Bludger SeekTarget(Harry). Keys that are still
// flying back keep their return spline and seek once they rejoin the path.
inline void StartSeeking(Game& g) {
    for (auto& a : g.angry) if (a.state == AngryState::Cruise) a.state = AngryState::Seeking;
}
// GameCatch/GameLosing: bludgers stop. A pursuing key flies back to its path
// instead of snapping onto it.
inline void StopSeeking(Game& g, const Metadata& m) {
    for (std::size_t i = 0; i < g.angry.size(); ++i) {
        auto& a = g.angry[i];
        if (a.state == AngryState::Seeking) a.state = AngryState::Cruise;
        else if (a.state == AngryState::Pursue) StartReturn(a, m.angry_keys[i]);
    }
}
} // namespace runtime_detail

// Called for every cutscene `Trigger <tag>` while the map runs. Returns true
// when the game consumed the tag; ExitDoors is observed but returns false so the
// map-event graph still drives the movers.
inline bool OnCutsceneTrigger(Game& g, const Metadata& m, std::string_view raw_tag) {
    using namespace runtime_detail;
    (void)m;
    const auto tag = detail::Fold(raw_tag);
    if (tag == "gamereferee") {
        if (g.phase == Phase::Intro) {
            // GameIntro3.OnCutSceneEvent: AirSpeed 10, look at the key, progress 0.
            g.progress = 0;
            g.chime_tier = 0;
            g.play_time = 0;
            Enter(g, Phase::Play);
            StartSeeking(g);
            Emit(g, EventKind::PlayStarted);
        } else if (g.phase == Phase::FailScene || g.phase == Phase::Lost) {
            if (!g.restart_emitted) {
                g.restart_emitted = true;
                Emit(g, EventKind::RestartMap);
            }
        }
        return true;
    }
    if (tag == "exitdoors") {
        if (!g.doors_unlocked) {
            g.doors_unlocked = true;
            Emit(g, EventKind::DoorsUnlocked);
        }
        return false;
    }
    return false;
}

namespace runtime_detail {
inline void Hurt(Game& g, const Metadata& m, int damage) {
    if (damage <= 0 || g.health <= 0 || !HarryVulnerable(g)) return;
    g.health = std::max(0, g.health - damage);
    Emit(g, EventKind::HarryHurt, damage);
    if (g.health == 0) {
        Emit(g, EventKind::HarryDied);
        Enter(g, Phase::Dying);  // GameLosing: bludgers stop
        StopSeeking(g, m);
    }
}

inline void AdvanceKey(Game& g, const Metadata& m, const Input& in, float dt) {
    const auto& t = m.tuning;
    // Snitch speed changes run on level time (intro included).
    while (g.speed_changes < t.max_speed_changes &&
           g.level_time >= t.speed_change_first + t.speed_change_period * float(g.speed_changes)) {
        ++g.speed_changes;
        g.key_speed_factor *= t.speed_change_factor;
        Emit(g, EventKind::KeySpeedChanged, int(g.speed_changes));
    }
    if (g.key_in_hand) {
        if (g.key_hand >= 0 && in.hands[static_cast<std::size_t>(g.key_hand)].valid)
            g.key_location = in.hands[static_cast<std::size_t>(g.key_hand)].location;
        return;
    }
    (void)interp::Advance(m.key_path, g.key_follower, KeySpeed(g, m) * dt);
    const auto sample = interp::Evaluate(m.key_path, g.key_follower);
    g.key_path_location = sample.location;
    g.key_forward = sample.forward;
    // VR catch presentation: ease the key between its path and a spot in front
    // of the head chosen by the retail catch bar.
    const float target = g.phase == Phase::Catch ? 1.0F : 0.0F;
    const float step = t.present_blend_rate * dt;
    g.present_weight = g.present_weight < target ? std::min(target, g.present_weight + step)
                                                 : std::max(target, g.present_weight - step);
    if (g.present_weight <= 0) {
        g.key_location = g.key_path_location;
        return;
    }
    const auto forward = Length(in.head_forward) > 0 ? Normalize(in.head_forward) : Point{1, 0, 0};
    auto side = Normalize(Cross(forward, Point{0, 0, 1}));
    if (Length(side) == 0) side = {0, 1, 0};
    Point presented;
    if (CatchZone(g, m)) {
        presented = Add(in.head_location, Scale(forward, t.present_near));
    } else {
        const float u = std::clamp((g.catch_bar - t.catch_zone) / std::max(1.0F, t.catch_bar_width - t.catch_zone), 0.0F, 1.0F);
        const float swing = std::sin(g.phase_time * 5.0F) * t.present_side * u;
        presented = Add(Add(in.head_location, Scale(forward, t.present_near + (t.present_far - t.present_near) * u)),
                        Scale(side, swing));
        presented[2] += 8.0F * u;
    }
    const float w = g.present_weight * g.present_weight * (3 - 2 * g.present_weight);
    g.key_location = Lerp(g.key_path_location, presented, w);
}

inline void AdvanceTrail(Game& g, const Metadata& m, const Input& in, float dt) {
    const auto& t = m.tuning;
    for (auto& h : g.hoops) h.age += dt;
    // Snitch keeps a 2-hoop live window: only the newest laid hoops remain.
    std::erase_if(g.hoops, [&](const Hoop& h) { return h.age > t.hoop_spacing_seconds * float(t.hoop_trail_len); });
    g.trail_on = g.phase == Phase::Play && Length(Sub(in.harry_location, g.key_path_location)) > t.trail_off_distance;
    if (!g.trail_on) {
        g.hoop_timer = 0;
        return;
    }
    g.hoop_timer += dt;
    if (g.hoop_timer >= t.hoop_spacing_seconds) {
        g.hoop_timer = 0;
        g.hoops.push_back({g.key_path_location, g.key_forward, 0, TrailStage(g.progress)});
    }
}

inline void AdvanceProgress(Game& g, const Metadata& m, const Input& in, float dt) {
    const auto& t = m.tuning;
    auto heading = in.harry_velocity;
    if (Length(heading) < 1) heading = in.head_forward;
    const float rate = ProgressRate(t, g.progress, in.harry_location, heading, g.key_path_location);
    g.progress = std::clamp(g.progress + rate * dt, 0.0F, 100.0F);
    const unsigned tier = std::min(t.chime_tiers, static_cast<unsigned>(g.progress * float(t.chime_tiers) / 100.0F));
    if (tier > g.chime_tier) {
        for (unsigned next = g.chime_tier + 1; next <= tier; ++next)
            Emit(g, EventKind::ProgressChime, int(next), g.key_path_location);
    }
    g.chime_tier = tier;
    if (g.progress >= 100) {
        Enter(g, Phase::Catch);
        g.catch_tries_left = t.catch_tries;
        // A fresh HUD game: iTargetPos = iAimPoint = 128, bMore false.
        g.catch_bar = g.catch_aim = std::clamp(t.catch_bar_start, 0.0F, t.catch_bar_width - 1);
        g.catch_more = false;
        g.catch_miss_time = 0;
        StopSeeking(g, m);
        Emit(g, EventKind::CatchStarted);
    }
}

inline void EndCatch(Game& g, const Metadata& m) {
    g.progress = m.tuning.catch_reset_progress;
    g.chime_tier = std::min(m.tuning.chime_tiers,
                            static_cast<unsigned>(g.progress * float(m.tuning.chime_tiers) / 100.0F));
    Enter(g, Phase::Play);
    StartSeeking(g);
    Emit(g, EventKind::CatchFailed);
}

// baseQHudGame.Tick: on reaching its aim point the icon picks a new one; with
// chance 1/4 inside the catch zone (rand(iCatchPos)), otherwise alternately
// above (rand(256-pos)+pos) and below (rand(pos)) its position. Between aims it
// moves toward the aim at 256 units/s, clamped to 0..255. (Retail truncates
// fDeltaTime*256 to an int each frame; the port steps in float at 256/s.)
inline int RandInt(Game& g, float n) {
    const int count = static_cast<int>(n);
    return count > 0 ? std::min(count - 1, static_cast<int>(Random(g) * float(count))) : 0;
}
inline void AdvanceCatchBar(Game& g, const Tuning& t, float dt) {
    const float top = t.catch_bar_width - 1;
    if (g.catch_bar == g.catch_aim) {
        if (RandInt(g, 4) == 0) {
            g.catch_aim = float(RandInt(g, t.catch_zone));
            g.catch_more = true;
        } else {
            const float pos = std::floor(g.catch_bar);
            g.catch_aim = g.catch_more ? float(RandInt(g, t.catch_bar_width - pos)) + pos : float(RandInt(g, pos));
            g.catch_more = !g.catch_more;
        }
    } else {
        const float step = std::min(dt * t.catch_bar_speed, std::abs(g.catch_bar - g.catch_aim));
        g.catch_bar += g.catch_bar > g.catch_aim ? -step : step;
    }
    g.catch_bar = std::clamp(g.catch_bar, 0.0F, top);
}

inline void AdvanceCatch(Game& g, const Metadata& m, const Input& in, float dt) {
    const auto& t = m.tuning;
    AdvanceCatchBar(g, t, dt);
    g.catch_miss_time = std::max(0.0F, g.catch_miss_time - dt);
    {
        int grabbed = -1;
        bool attempt = false;
        if (t.hand_grab) {
            for (std::size_t i = 0; i < in.hands.size(); ++i) {
                const auto& h = in.hands[i];
                if (!h.valid || !h.grab_pressed) continue;
                const float d = Length(Sub(h.location, g.key_location));
                if (d > t.grab_attempt_radius) continue;
                attempt = true;
                if (d <= t.hand_reach && CatchZone(g, m)) { grabbed = int(i); break; }
            }
        } else if (in.action_pressed) {
            attempt = true;
            if (CatchZone(g, m)) grabbed = 0;
        }
        if (grabbed >= 0) {
            g.key_in_hand = true;
            g.key_hand = t.hand_grab ? grabbed : -1;
            g.progress = 100;
            Enter(g, Phase::Won);
            Emit(g, EventKind::KeyCaught, grabbed, g.key_location);
            return;
        }
        if (attempt) {
            g.catch_miss_time = t.catch_miss_feedback_seconds;
            if (g.catch_tries_left > 0) --g.catch_tries_left;
            Emit(g, EventKind::CatchMissed, int(g.catch_tries_left));
            if (g.catch_tries_left == 0) { EndCatch(g, m); return; }
        }
    }
    if (g.phase_time >= t.catch_watchdog_seconds) EndCatch(g, m);
}

inline void StartReturn(AngryKey& a, const AngryKeyInfo& info) {
    // GetBackOnPath: a dynamic spline from the current location and velocity to
    // the second-closest point ahead, joining the path tangentially.
    const auto& path = info.path;
    const auto nearest = interp::NearestPoint(path, a.location);
    const auto target = (nearest + 1) % path.points.size();
    std::size_t segment = 0;
    for (std::size_t i = 0; i < path.segments.size(); ++i) if (path.segments[i].from == target) segment = i;
    const auto& p = path.points[target];
    const auto end_tangent = interp::Evaluate(path, interp::Follower{segment, 0, false, 0}).forward;
    const float chord = Length(Sub(p.location, a.location));
    const auto v = Length(a.velocity) > 1 ? Normalize(a.velocity) : end_tangent;
    a.return_curve = {a.location, Add(a.location, Scale(v, chord / 3)), Sub(p.location, Scale(end_tangent, chord / 3)),
                      p.location};
    a.return_length = std::max(1.0F, CubicLength(a.return_curve));
    a.return_distance = 0;
    a.return_segment = segment;
    a.state = AngryState::GetBackOnPath;
    a.state_time = 0;
}

// Rotates unit `from` toward unit `to` by at most `max_degrees` (<= 0: snap).
inline Point TurnToward(const Point& from, const Point& to, float max_degrees) {
    if (Length(to) == 0) return from;
    if (max_degrees <= 0 || Length(from) == 0) return Normalize(to);
    const float c = std::clamp(Dot(from, to), -1.0F, 1.0F);
    const float angle = std::acos(c);
    const float max_angle = max_degrees * 3.14159265F / 180.0F;
    if (angle <= max_angle) return Normalize(to);
    auto axis = Cross(from, to);
    if (Length(axis) < 1e-6F) axis = Cross(from, std::abs(from[2]) < .9F ? Point{0, 0, 1} : Point{1, 0, 0});
    axis = Normalize(axis);
    // Rodrigues rotation of `from` about `axis` (axis is perpendicular to from).
    const auto ortho = Cross(axis, from);
    return Normalize(Add(Scale(from, std::cos(max_angle)), Scale(ortho, std::sin(max_angle))));
}

inline bool CanSee(const Input& in, const Point& target, float view_cos) {
    const auto to = Sub(target, in.head_location);
    const float d = Length(to);
    if (d < 1) return true;
    return Dot(Normalize(in.head_forward), Scale(to, 1.0F / d)) >= view_cos;
}

inline void AdvanceFlock(AngryKey& a, const Tuning& t, float dt, float time) {
    // Visual swarm: each member orbits the pawn on its own tilted circle, is
    // pulled toward its orbit slot (cohesion), pushed off close neighbours
    // (separation) and inherits the pawn's velocity (alignment).
    for (std::size_t i = 0; i < a.flock.size(); ++i) {
        auto& f = a.flock[i];
        const float angle = f.orbit_phase + f.orbit_rate * time;
        auto u = Normalize(Cross(f.orbit_axis, Point{1, 0, 0}));
        if (Length(u) == 0) u = {0, 1, 0};
        const auto w = Cross(f.orbit_axis, u);
        const auto slot = Add(a.location, Add(Scale(u, std::cos(angle) * f.orbit_radius), Scale(w, std::sin(angle) * f.orbit_radius)));
        Point accel = Scale(Sub(slot, f.location), 40.0F);
        accel = Add(accel, Scale(Sub(a.velocity, f.velocity), 4.0F));
        for (std::size_t j = 0; j < a.flock.size(); ++j) {
            if (j == i) continue;
            const auto away = Sub(f.location, a.flock[j].location);
            const float d = Length(away);
            if (d > 0 && d < t.flock_separation) accel = Add(accel, Scale(away, 600.0F * (t.flock_separation - d) / (d * t.flock_separation)));
        }
        const float magnitude = Length(accel);
        if (magnitude > t.flock_max_accel) accel = Scale(accel, t.flock_max_accel / magnitude);
        f.velocity = Add(f.velocity, Scale(accel, dt));
        const float max_speed = Length(a.velocity) + 400;
        if (Length(f.velocity) > max_speed) f.velocity = Scale(Normalize(f.velocity), max_speed);
        f.location = Add(f.location, Scale(f.velocity, dt));
        // Keep a straggler within reach of the swarm (e.g. after a long dt).
        const auto off = Sub(f.location, a.location);
        if (Length(off) > 3 * t.flock_radius) f.location = Add(a.location, Scale(Normalize(off), 3 * t.flock_radius));
        f.frame = static_cast<unsigned>(std::fmod(time * 12.0F + f.orbit_phase * 3.0F, 6.0F));
    }
}

inline void AdvanceAngry(Game& g, const Metadata& m, const Input& in, float dt) {
    const auto& t = m.tuning;
    for (std::size_t index = 0; index < g.angry.size(); ++index) {
        auto& a = g.angry[index];
        const auto& info = m.angry_keys[index];
        a.state_time += dt;
        a.touch_cooldown = std::max(0.0F, a.touch_cooldown - dt);
        const auto previous = a.location;
        const auto to_harry = Sub(in.harry_location, a.location);
        const float distance = Length(to_harry);
        if (a.state == AngryState::Pursue) {
            if (distance > t.pursuit_abort_distance || a.state_time >= t.pursuit_time_limit || !HarryVulnerable(g)) {
                StartReturn(a, info);
            } else {
                // QuidditchPawn.Pursue.Tick: DesiredRotation = Rotator(Target -
                // Location), no lead; the pawn turns at its RotationRate and
                // flies Velocity = fLaunchSpeed * X along its current Rotation.
                const auto desired = distance > 0 ? Scale(to_harry, 1.0F / distance) : a.heading;
                a.heading = TurnToward(a.heading, desired, t.angry_turn_rate_degrees * dt);
                a.location = Add(a.location, Scale(a.heading, info.launch_speed * dt));
            }
        }
        if (a.state == AngryState::GetBackOnPath) {
            a.return_distance += t.return_speed * dt;
            if (a.return_distance >= a.return_length) {
                a.follower = interp::Follower{a.return_segment, 0, false, a.follower.laps};
                a.location = a.return_curve[3];
                a.state = HarryVulnerable(g) ? AngryState::Seeking : AngryState::Cruise;
                a.state_time = 0;
            } else {
                a.location = CubicPoint(a.return_curve, a.return_distance / a.return_length);
            }
        } else if (a.state == AngryState::Cruise || a.state == AngryState::Seeking) {
            const float authored = interp::Evaluate(info.path, a.follower).desired_speed;
            (void)interp::Advance(info.path, a.follower, (authored > 0 ? authored : t.angry_cruise_speed) * dt);
            a.location = interp::Evaluate(info.path, a.follower).location;
            if (a.state == AngryState::Seeking && HarryVulnerable(g) && distance <= info.launch_proximity &&
                CanSee(in, a.location, t.view_cos)) {
                a.state = AngryState::Pursue;
                a.state_time = 0;
                // The pawn's Rotation follows its path: start turning from there.
                const auto moved = Sub(a.location, previous);
                a.heading = Length(moved) > 1e-4F ? Normalize(moved)
                          : Length(a.velocity) > 1 ? Normalize(a.velocity) : Normalize(to_harry);
                Emit(g, EventKind::AngryKeyLaunched, int(index), a.location);
            }
        }
        a.velocity = dt > 0 ? Scale(Sub(a.location, previous), 1.0F / dt) : Point{};
        // Touch: Bludger.Touch damages Harry, except in Pursue, whose own state
        // Touch only ends the pursuit.
        const float reach = t.angry_collision_radius + t.harry_touch_radius;
        const float now = Length(Sub(in.harry_location, a.location));
        if (a.touching) {
            if (now > reach * 1.25F) a.touching = false;
        } else if (now < reach && HarryVulnerable(g)) {
            a.touching = true;
            if (a.state == AngryState::Pursue) {
                Emit(g, EventKind::AngryKeyBrushed, int(index), a.location);
                StartReturn(a, info);
            } else if (a.touch_cooldown <= 0) {
                a.touch_cooldown = t.touch_cooldown;
                Emit(g, EventKind::AngryKeyHit, int(index), a.location);
                Hurt(g, m, t.bludger_damage);
            }
        }
        AdvanceFlock(a, t, dt, g.level_time + float(index) * 1.7F);
    }
}
} // namespace runtime_detail

// One gameplay tick. `paused` freezes everything (menus, recentering).
inline void Advance(Game& g, const Metadata& m, const Input& in, float dt, bool paused = false) {
    using namespace runtime_detail;
    if (!m.valid || paused || !std::isfinite(dt) || dt <= 0) return;
    dt = std::min(dt, .1F);
    const auto& t = m.tuning;
    g.phase_time += dt;
    g.level_time += dt;
    g.wall_cooldown = std::max(0.0F, g.wall_cooldown - dt);
    if (HarryControllable(g)) g.play_time += dt;
    if (!g.intro_requested) {
        g.intro_requested = true;
        Emit(g, EventKind::PlayIntroScene);
    }
    AdvanceKey(g, m, in, dt);
    AdvanceAngry(g, m, in, dt);
    switch (g.phase) {
    case Phase::Intro:
        // A missing or stalled Intro must not soft-lock the map.
        if (g.phase_time >= t.intro_watchdog) (void)OnCutsceneTrigger(g, m, "gamereferee");
        break;
    case Phase::Play:
        AdvanceProgress(g, m, in, dt);
        break;
    case Phase::Catch:
        AdvanceCatch(g, m, in, dt);
        break;
    case Phase::Won:
        // FlyingKeyReferee.GameWon replaces the parent (which would wait forever
        // for IPHarry_Win): Sleep(3), then TriggerEvent('Win').
        if (g.phase_time >= t.won_delay_seconds && g.phase_time - dt < t.won_delay_seconds)
            Emit(g, EventKind::PlayWinScene);
        break;
    case Phase::Dying:
        if (g.phase_time >= t.dying_seconds) Enter(g, Phase::Lost);
        break;
    case Phase::Lost:
        if (g.phase_time >= t.lost_delay_seconds) {
            Enter(g, Phase::FailScene);
            Emit(g, EventKind::PlayFailScene);
        }
        break;
    case Phase::FailScene:
        if (g.phase_time >= t.fail_scene_watchdog && !g.restart_emitted) {
            g.restart_emitted = true;
            Emit(g, EventKind::RestartMap);
        }
        break;
    }
    AdvanceTrail(g, m, in, dt);
    if (HarryVulnerable(g) && in.wall_hit && g.wall_cooldown <= 0) {
        g.wall_cooldown = t.wall_damage_cooldown;
        const int damage = static_cast<int>(float(t.wall_damage) * std::max(0.0F, in.wall_hit_speed) / t.harry_normal_speed);
        runtime_detail::Hurt(g, m, damage);
    }
}

// The Win cutscene opens the doors with `Trigger ExitDoors`. If it is skipped
// before that line, the scene calls this so the exit is never left locked.
// Returns true when the doors still had to be unlocked (dispatch the tag).
inline bool EnsureDoorsUnlocked(Game& g, const Metadata& m) {
    if (g.doors_unlocked || g.phase != Phase::Won) return false;
    (void)OnCutsceneTrigger(g, m, "ExitDoors");
    return true;
}

} // namespace hpvr::quest::flykeys
