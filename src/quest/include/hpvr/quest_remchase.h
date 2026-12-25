#pragma once

// Map 9, Lev2_RemChase: the Remembrall chase on broomsticks. A model of the retail behaviour.
// Retail actors: BroomHarry (player), Hub2.BroomDraco (path follower and bludger dropper),
// Hub2.RemembrallReferee (chase state machine), Hub2.ThrownRemembrall (win cutscene throw),
// HPBase.CutScene tags Intro and Win. Everything here works in Unreal units with z up and has no
// renderer, audio or OpenXR dependency; the scene runtime maps the emitted events.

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
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::remchase {

// The campaign table (quest_maps.h) owns the id, stem and retail exit: the
// chase map is the row flagged kMapRemembrallChase.
constexpr unsigned RemChaseTableId(){
    for(const auto& map:kQuestMaps)if(map.flags&kMapRemembrallChase)return map.id;
    return ~0U;
}
inline constexpr unsigned kRemChaseMapId = RemChaseTableId();
static_assert(kRemChaseMapId==9 && FindQuestMap(kRemChaseMapId)->package_path=="Maps/Lev2_RemChase.unr",
    "Lev2_RemChase is campaign row 9");

using Point = interp::Point;

// Retail defaults. Hub2.BroomDraco and HarryPotter.BroomHarry have script
// bodies, so wand::inspect_hp1_class_visual_defaults cannot read them; these
// values come from the verified class-default tail scans and are overridden by
// any instance property serialized in the map (e.g. fNearSpeed=720).
struct Tuning {
    unsigned bumps_to_win = 5;
    float near_speed = 730, far_speed = 600, far_distance = 500, ahead_margin = 50;
    float taunt_distance = 2000, taunt_resume_distance = 675, taunt_speed = 10, resume_speed = 400;
    float intro_minimum_speed = 60;
    float bludger_outer = 1000, bludger_inner = 200, bludger_time_min = 5, bludger_time_max = 9;
    float mine_life_seconds = 20, mine_touch_distance = 90;
    // Hub2.Bludger defaultproperties Damage=4; the spawned mines carry no override.
    int bludger_damage = 4;
    int harry_health = 100;
    int wall_damage = 1;
    float wall_damage_cooldown = .5F;
    float harry_normal_speed = 400, harry_boost_speed = 800;
    float harry_ramp_seconds = 2.5F, harry_ramp_start_speed = 10;
    // fBumpProximity (150) is declared but unused in retail; the VR port uses it
    // as the passive-touch distance between Harry and Draco.
    float touch_distance = 150;
    float bump_window_seconds = 10, spin_out_seconds = 1.8F;
    // 0 keeps the retail behaviour: the final Action works at any distance.
    float bump_action_distance = 0;
    float pursue_near = 150, pursue_mid = 300;
    float wrong_way_interval = 1, wrong_way_threshold = -.2F;
    float lost_delay_seconds = .5F, dying_seconds = 2;
    float look_back_period = 1.5F;
};

struct Metadata {
    bool valid{};
    std::string error;
    std::int32_t player_reference{}, draco_reference{}, referee_reference{}, remembrall_reference{};
    std::int32_t intro_scene{}, win_scene{};
    Point player_location{}, draco_location{}, remembrall_location{};
    std::int32_t player_yaw_units{}, draco_yaw_units{};
    std::string draco_path_tag, draco_intro_tag, remembrall_path_tag;
    interp::Path draco_main, draco_intro, draco_route, remembrall_path;
    std::size_t intro_segments{};  // leading segments of draco_route that came from the intro path
    std::vector<Point> arrows;
    blockers::BlockerSet blockers;
    std::size_t level_infos{};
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
} // namespace detail

[[nodiscard]] inline Metadata ParseMetadata(const wand::Hp1ActorVisualCensus& census, Tuning tuning = {}) {
    using namespace detail;
    Metadata m;
    try {
        if (census.status != wand::Hp1ProfileStatus::ok) throw std::runtime_error(census.error);
        std::map<std::string, std::vector<interp::PathPoint>> paths;
        Properties draco, harry, remembrall;
        auto single = [](std::int32_t& into, const wand::Hp1ActorVisual& actor) {
            if (into != 0 || actor.actor_reference <= 0) throw std::runtime_error("Duplicate chase role: " + actor.object_name);
            into = actor.actor_reference;
        };
        for (const auto& actor : census.actors) {
            const auto cls = Fold(actor.qualified_class_name);
            if (cls == "harrypotter.broomharry") {
                single(m.player_reference, actor); harry = actor.serialized_properties;
                m.player_location = Location(actor); m.player_yaw_units = actor.rotation_units[1];
            } else if (cls == "hub2.broomdraco") {
                single(m.draco_reference, actor); draco = actor.serialized_properties;
                m.draco_location = Location(actor); m.draco_yaw_units = actor.rotation_units[1];
            } else if (cls == "hub2.remembrallreferee") {
                single(m.referee_reference, actor);
            } else if (cls == "hub2.thrownremembrall") {
                single(m.remembrall_reference, actor); remembrall = actor.serialized_properties;
                m.remembrall_location = Location(actor);
            } else if (cls == "hpbase.cutscene" && actor.tag_serialized) {
                const auto tag = Fold(actor.tag);
                if (tag == "intro") single(m.intro_scene, actor);
                else if (tag == "win") single(m.win_scene, actor);
            } else if (cls == "engine.interpolationpoint") {
                if (!actor.tag_serialized || !actor.location_serialized)
                    throw std::runtime_error("Interpolation point without tag or location");
                const auto& p = actor.serialized_properties;
                interp::PathPoint point;
                point.reference = actor.actor_reference;
                point.position = Number(p, "Position", 0);
                point.location = Location(actor);
                point.start_control = Vector(p, "StartControlPoint");
                point.end_control = Vector(p, "EndControlPoint");
                point.desired_speed = Number(p, "DesiredSpeed", 0);
                point.path_dist = Number(p, "PathDist", 0);
                point.end_of_path = broom::lesson_detail::Boolean(p, "bEndOfPath");
                paths[Fold(actor.tag)].push_back(point);
            } else if (cls == "hprops.rememberallchasearrow") {
                m.arrows.push_back(Location(actor));
            } else if (cls == "engine.levelinfo") {
                ++m.level_infos;
            }
        }
        if (!m.player_reference || !m.draco_reference || !m.referee_reference || !m.remembrall_reference ||
            !m.intro_scene || !m.win_scene)
            throw std::runtime_error("Incomplete Remembrall chase roles");
        m.draco_path_tag = Fold(Name(draco, "Path"));
        m.draco_intro_tag = Fold(Name(draco, "Path_Intro"));
        m.remembrall_path_tag = Fold(Name(remembrall, "Path"));
        auto build = [&](const std::string& tag) {
            const auto found = paths.find(tag);
            if (tag.empty() || found == paths.end()) throw std::runtime_error("Missing interpolation path: " + tag);
            auto path = interp::BuildPath(tag, found->second);
            if (!path.valid) throw std::runtime_error(path.error);
            return path;
        };
        m.draco_main = build(m.draco_path_tag);
        if (!m.draco_main.loop) throw std::runtime_error("Draco's chase path must loop");
        m.remembrall_path = build(m.remembrall_path_tag);
        if (!m.draco_intro_tag.empty()) {
            m.draco_intro = build(m.draco_intro_tag);
            m.draco_route = interp::SplicePaths(m.draco_intro, m.draco_main);
            if (!m.draco_route.valid) throw std::runtime_error(m.draco_route.error);
            m.intro_segments = m.draco_route.loop_segment;
        } else {
            m.draco_route = m.draco_main;
        }
        // Instance overrides of the retail defaults.
        tuning.bumps_to_win = static_cast<unsigned>(Number(draco, "BumpsToWin", float(tuning.bumps_to_win)));
        tuning.near_speed = Number(draco, "fNearSpeed", tuning.near_speed);
        tuning.far_speed = Number(draco, "fFarSpeed", tuning.far_speed);
        tuning.bludger_outer = Number(draco, "fBludgerLaunchOuterProximity", tuning.bludger_outer);
        tuning.bludger_inner = Number(draco, "fBludgerLaunchInnerProximity", tuning.bludger_inner);
        tuning.bludger_time_min = Number(draco, "fBludgerLaunchTimeMin", tuning.bludger_time_min);
        tuning.bludger_time_max = Number(draco, "fBludgerLaunchTimeMax", tuning.bludger_time_max);
        tuning.harry_normal_speed = Number(harry, "AirSpeedNormal", tuning.harry_normal_speed);
        tuning.harry_boost_speed = Number(harry, "AirSpeedBoost", tuning.harry_boost_speed);
        tuning.wall_damage = static_cast<int>(Number(harry, "WallDamage", float(tuning.wall_damage)));
        if (tuning.bumps_to_win < 2 || tuning.bumps_to_win > 50 || !(tuning.near_speed > 0) ||
            !(tuning.far_speed > 0) || !(tuning.bludger_inner >= 0) || tuning.bludger_outer < tuning.bludger_inner ||
            !(tuning.bludger_time_min > 0) || tuning.bludger_time_max < tuning.bludger_time_min ||
            !(tuning.harry_normal_speed > 0) || tuning.harry_boost_speed < tuning.harry_normal_speed)
            throw std::runtime_error("Invalid Remembrall chase tuning");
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

enum class Phase { Intro, Intro2, Play, Bump, Dying, Won, Lost };
enum class DracoPhase { Idle, Fly, Taunt, SpinOut, Cruise };

enum class EventKind {
    DracoTakesOff,     // GameIntro: Draco starts flying the spliced intro path
    PlayStarted,       // GameIntro2 -> GamePlay: Harry is released
    DracoBumped,       // passive bump; `value` = bump count, `line` = emote
    BumpPhaseStarted,  // show hit_malfoy_text, 10 s window
    BumpPhaseTimedOut, // window expired, bump count rolled back
    FinalBump,         // Action pressed: EmotiveDracoMalfoy11, Spin_Out
    DracoSpunOut,      // Spin_Out finished -> GameWon
    PlayWinScene,      // TriggerEvent('Win') (CutScene tag Win)
    BludgerDropped,    // `location`; Throw_Back + 125DracoMalfoy_Intro7 laugh
    BludgerExploded,   // `location`; MAL_candy_explodes + Bludger_Explo
    HarryHurt,         // `value` = damage
    HarryDied,         // BroomDying (VR: fade, no fall)
    RestartMap,        // GameLost -> Level.Game.RestartGame
    WrongWayShown,     // ingame_help_28
    WrongWayHidden,
    RemembrallThrown,  // ThrownRemembrall shown and flying IPRemembrall
    RemembrallArrived, // FinishedInterpolation -> Hide
    // BroomHarry.HitWall: HitSounds[Rand(3)] at VSize(Velocity)/AirSpeedNormal
    // (`amount`), played on every initial wall contact whether or not it hurts.
    HarryHitWall,
};

struct Event {
    EventKind kind{};
    int value{};
    Point location{};
    std::string_view line;
    float amount{};  // HarryHitWall volume
};

struct Mine {
    Point location{};
    float life{};
};

struct Draco {
    DracoPhase phase = DracoPhase::Idle;
    interp::Follower follower;
    Point location{}, forward{1, 0, 0};
    float speed = 0;
    std::string_view clip = "hover_idle";
    float clip_time = 0, choice_time = 0, launch_timer = 0, spin_time = 0;
    unsigned bumps = 0;
};

struct Input {
    Point harry_location{};
    Point harry_velocity{};  // Unreal units per second
    bool action_pressed{};   // rising edge of the VR "bump" button
    bool wall_hit{};         // collision this frame (ceiling contacts excluded)
    float wall_hit_speed{};  // speed at impact, UU/s
};

struct Chase {
    Phase phase = Phase::Intro;
    Draco draco;
    std::vector<Mine> mines;
    int health = 100;
    float phase_time = 0, wrong_way_timer = 0, wall_cooldown = 0, play_time = 0;
    unsigned referee_cues = 0, wall_hits = 0;  // wall_hits
    bool wrong_way = false, touching = false, bump_action_used = false;
    std::uint32_t random = 0x5f3759dfU;
    interp::Follower remembrall;
    bool remembrall_visible = false;
    Point remembrall_location{};
    std::vector<Event> events;
};

namespace runtime_detail {
using interp::path_detail::Dot;
using interp::path_detail::Length;
using interp::path_detail::Normalize;
using interp::path_detail::Sub;
inline float Random(Chase& c) {
    c.random ^= c.random << 13; c.random ^= c.random >> 17; c.random ^= c.random << 5;
    return float(c.random >> 8) * (1.0F / 16777216.0F);
}
inline float LaunchDelay(Chase& c, const Tuning& t) {
    return t.bludger_time_min + (t.bludger_time_max - t.bludger_time_min) * Random(c);
}
inline void Emit(Chase& c, EventKind kind, int value = 0, Point location = {}, std::string_view line = {}) {
    c.events.push_back({kind, value, location, line});
}
inline void Enter(Chase& c, Phase phase) {
    if (c.wrong_way && phase != Phase::Play) {
        c.wrong_way = false;
        Emit(c, EventKind::WrongWayHidden);
    }
    c.phase = phase;
    c.phase_time = 0;
}
inline void Hurt(Chase& c, const Tuning& t, int damage) {
    // BroomHarry.TakeDamage only applies damage in state PlayerWalking; GameBump
    // puts Harry in Pursue, so he cannot be hurt during the bump window.
    (void)t;
    if (damage <= 0 || c.health <= 0 || c.phase != Phase::Play) return;
    c.health = std::max(0, c.health - damage);
    Emit(c, EventKind::HarryHurt, damage);
    if (c.health == 0) {
        Emit(c, EventKind::HarryDied);
        Enter(c, Phase::Dying);
    }
}
} // namespace runtime_detail

[[nodiscard]] inline Chase StartChase(const Metadata& m, std::uint32_t seed = 0x5f3759dfU) {
    Chase c;
    c.health = m.tuning.harry_health;
    c.random = seed ? seed : 0x5f3759dfU;
    c.draco.location = m.draco_location;
    const float yaw = float(m.draco_yaw_units) * (6.283185307179586F / 65536.0F);
    c.draco.forward = {std::cos(yaw), std::sin(yaw), 0};
    c.draco.launch_timer = runtime_detail::LaunchDelay(c, m.tuning);
    c.remembrall_location = m.remembrall_location;
    return c;
}

// Fraction of Malfoy's health bar (BroomDraco.GetHealth).
[[nodiscard]] inline float DracoHealth(const Chase& c, const Metadata& m) {
    return std::clamp(1.0F - float(c.draco.bumps) / float(m.tuning.bumps_to_win), 0.0F, 1.0F);
}
[[nodiscard]] inline float HarryHealth(const Chase& c, const Metadata& m) {
    return m.tuning.harry_health > 0 ? std::clamp(float(c.health) / float(m.tuning.harry_health), 0.0F, 1.0F) : 0.0F;
}
// Harry's flying speed in UU/s: zero until released, then the GameIntro2 ramp
// from AirSpeed=10 toward AirSpeedNormal (boost keeps AirSpeedBoost).
[[nodiscard]] inline float HarrySpeed(const Chase& c, const Metadata& m, bool boost) {
    const auto& t = m.tuning;
    if (c.phase != Phase::Play && c.phase != Phase::Bump) return 0;
    const float target = boost ? t.harry_boost_speed : t.harry_normal_speed;
    if (c.play_time >= t.harry_ramp_seconds || t.harry_ramp_seconds <= 0) return target;
    const float f = c.play_time / t.harry_ramp_seconds;
    return t.harry_ramp_start_speed + (target - t.harry_ramp_start_speed) * f * f;
}
[[nodiscard]] inline bool HarryControllable(const Chase& c) { return c.phase == Phase::Play || c.phase == Phase::Bump; }
[[nodiscard]] inline bool BumpPromptVisible(const Chase& c) { return c.phase == Phase::Bump && !c.bump_action_used; }
[[nodiscard]] inline float DistanceToDraco(const Chase& c, const Point& harry) {
    return runtime_detail::Length(runtime_detail::Sub(c.draco.location, harry));
}
// BroomHarry.Pursue during GameBump: auto-steer toward Draco at 1.0x, 1.25x or
// 1.9x his speed. The scene may use it as steering assist (comfort setting).
[[nodiscard]] inline Point PursueVelocity(const Chase& c, const Metadata& m, const Point& harry) {
    using namespace runtime_detail;
    if (c.phase != Phase::Bump) return {};
    const auto to = Sub(c.draco.location, harry);
    const float d = Length(to);
    const float scale = d < m.tuning.pursue_near ? 1.0F : d < m.tuning.pursue_mid ? 1.25F : 1.9F;
    return interp::path_detail::Scale(Normalize(to), c.draco.speed * scale);
}

[[nodiscard]] inline std::vector<Event> TakeEvents(Chase& c) {
    std::vector<Event> out;
    out.swap(c.events);
    return out;
}

// Called for every cutscene `Trigger <tag>` while the map runs.
// Returns true when the chase consumed the event.
inline bool OnCutsceneTrigger(Chase& c, const Metadata& m, std::string_view raw_tag) {
    using namespace runtime_detail;
    const auto tag = detail::Fold(raw_tag);
    if (tag == "gamereferee") {
        ++c.referee_cues;
        if (c.phase == Phase::Intro) {
            c.draco.follower = interp::StartAt(m.draco_route, 0);
            c.draco.phase = DracoPhase::Fly;
            c.draco.clip = "fly_forward";
            c.draco.speed = m.tuning.near_speed;
            Enter(c, Phase::Intro2);
            Emit(c, EventKind::DracoTakesOff);
        } else if (c.phase == Phase::Intro2) {
            Enter(c, Phase::Play);
            c.play_time = 0;
            Emit(c, EventKind::PlayStarted);
        }
        return true;
    }
    if (tag == "remembrall") {
        c.remembrall = interp::StartAt(m.remembrall_path, 0);
        c.remembrall_visible = true;
        c.remembrall_location = interp::Evaluate(m.remembrall_path, c.remembrall).location;
        Emit(c, EventKind::RemembrallThrown, 0, c.remembrall_location);
        return true;
    }
    return false;
}

namespace runtime_detail {
inline void AdvanceDraco(Chase& c, const Metadata& m, const Input& in, float dt) {
    const auto& t = m.tuning;
    auto& d = c.draco;
    d.clip_time += dt;
    if (d.phase == DracoPhase::Idle || d.phase == DracoPhase::Cruise) {
        d.clip = "hover_idle";
        return;
    }
    const auto to_harry = Sub(in.harry_location, d.location);
    const float distance = Length(to_harry);
    if (d.phase == DracoPhase::SpinOut) {
        d.clip = "spin_out";
        d.spin_time += dt;
        d.speed = std::max(0.0F, d.speed - t.near_speed * dt);
        if (d.spin_time >= t.spin_out_seconds) {
            d.phase = DracoPhase::Idle;
            d.speed = 0;
            Emit(c, EventKind::DracoSpunOut);
            if (c.phase == Phase::Bump) {
                Enter(c, Phase::Won);
                Emit(c, EventKind::PlayWinScene);
            }
        }
    } else if (d.phase == DracoPhase::Taunt) {
        d.clip = "taunt";
        d.speed = t.taunt_speed;
        if (distance < t.taunt_resume_distance) {
            d.phase = DracoPhase::Fly;
            d.speed = t.resume_speed;
            d.clip = "fly_forward";
        }
    } else {
        const bool released = c.phase == Phase::Play || c.phase == Phase::Bump;
        const bool harry_ahead = distance > t.ahead_margin && Dot(d.forward, to_harry) > 0;
        if (released && distance > t.taunt_distance && !harry_ahead) {
            d.phase = DracoPhase::Taunt;
            d.speed = t.taunt_speed;
            d.clip = "taunt";
        } else {
            if (harry_ahead) d.speed = std::max(t.near_speed, Length(in.harry_velocity) + 50);
            else d.speed = distance > t.far_distance ? t.far_speed : t.near_speed;
            if (d.follower.segment < m.intro_segments) {
                const float desired = interp::Evaluate(m.draco_route, d.follower).desired_speed;
                d.speed = std::clamp(desired, t.intro_minimum_speed, d.speed);
            }
            if (d.clip_time >= t.look_back_period || (d.clip != "fly_forward" && d.clip != "look_back")) {
                d.clip = Random(c) < .7F ? "fly_forward" : "look_back";
                d.clip_time = 0;
            }
            if (released && c.phase == Phase::Play) {
                d.launch_timer -= dt;
                if (d.launch_timer <= 0) {
                    d.launch_timer = LaunchDelay(c, t);
                    if (distance > t.bludger_inner && distance <= t.bludger_outer && d.bumps + 1 < t.bumps_to_win) {
                        c.mines.push_back({d.location, t.mine_life_seconds});
                        d.clip = "throw_back";
                        d.clip_time = 0;
                        Emit(c, EventKind::BludgerDropped, 0, d.location, "125DracoMalfoy_Intro7");
                    }
                }
            }
        }
    }
    if (d.phase != DracoPhase::Idle) {
        (void)interp::Advance(m.draco_route, d.follower, d.speed * dt);
        const auto sample = interp::Evaluate(m.draco_route, d.follower);
        d.location = sample.location;
        d.forward = sample.forward;
    }
}

inline void AdvanceMines(Chase& c, const Metadata& m, const Input& in, float dt) {
    for (auto it = c.mines.begin(); it != c.mines.end();) {
        it->life -= dt;
        const bool touched = HarryControllable(c) &&
            Length(Sub(in.harry_location, it->location)) < m.tuning.mine_touch_distance;
        if (touched) {
            Emit(c, EventKind::BludgerExploded, 0, it->location);
            it = c.mines.erase(it);
            Hurt(c, m.tuning, m.tuning.bludger_damage);
            continue;
        }
        if (it->life <= 0) { it = c.mines.erase(it); continue; }
        ++it;
    }
}

inline void AdvanceTouch(Chase& c, const Metadata& m, const Input& in) {
    const auto& t = m.tuning;
    const float distance = Length(Sub(in.harry_location, c.draco.location));
    if (c.touching) {
        if (distance > t.touch_distance * 1.25F) c.touching = false;
        return;
    }
    if (distance >= t.touch_distance) return;
    c.touching = true;
    auto& d = c.draco;
    if (c.phase != Phase::Play || d.phase == DracoPhase::SpinOut || d.bumps + 1 >= t.bumps_to_win) return;
    ++d.bumps;
    d.clip = "bumped";
    d.clip_time = 0;
    static constexpr std::array<std::string_view, 3> kEmotes{
        "EmotiveDracoMalfoy12", "EmotiveDracoMalfoy13", "EmotiveDracoMalfoy14"};
    Emit(c, EventKind::DracoBumped, int(d.bumps), d.location, kEmotes[(d.bumps - 1) % kEmotes.size()]);
    if (d.bumps + 1 >= t.bumps_to_win) {
        Enter(c, Phase::Bump);
        c.bump_action_used = false;
        Emit(c, EventKind::BumpPhaseStarted, int(t.bump_window_seconds));
    }
}
} // namespace runtime_detail

// One gameplay tick. `paused` freezes everything (menus, recentering).
// Events from Advance and OnCutsceneTrigger accumulate in `c.events` until the
// caller drains them with TakeEvents.
inline void Advance(Chase& c, const Metadata& m, const Input& in, float dt, bool paused = false) {
    using namespace runtime_detail;
    if (!m.valid || paused || !std::isfinite(dt) || dt <= 0) return;
    dt = std::min(dt, .1F);
    const auto& t = m.tuning;
    c.phase_time += dt;
    c.wall_cooldown = std::max(0.0F, c.wall_cooldown - dt);
    if (HarryControllable(c)) c.play_time += dt;

    AdvanceDraco(c, m, in, dt);
    if (c.remembrall_visible) {
        // IPRemembrall serializes no DesiredSpeed in retail; fly at a constant
        // speed (the fastest authored one, else 400 UU/s) so the throw ends.
        float speed = 0;
        for (const auto& point : m.remembrall_path.points) speed = std::max(speed, point.desired_speed);
        if (speed <= 0) speed = 400;
        const bool arrived = interp::Advance(m.remembrall_path, c.remembrall, speed * dt);
        c.remembrall_location = interp::Evaluate(m.remembrall_path, c.remembrall).location;
        if (arrived || c.remembrall.finished) {
            c.remembrall_visible = false;
            Emit(c, EventKind::RemembrallArrived, 0, c.remembrall_location);
        }
    }

    switch (c.phase) {
    case Phase::Intro:
    case Phase::Intro2:
    case Phase::Won:
        break;
    case Phase::Play:
        AdvanceTouch(c, m, in);
        if (c.phase != Phase::Play) break;
        c.wrong_way_timer += dt;
        if (c.wrong_way_timer >= t.wrong_way_interval) {
            c.wrong_way_timer = 0;
            const bool wrong = Length(in.harry_velocity) > 1 &&
                interp::GoingWrongWay(m.draco_main, in.harry_location, in.harry_velocity, t.wrong_way_threshold);
            if (wrong != c.wrong_way) {
                c.wrong_way = wrong;
                Emit(c, wrong ? EventKind::WrongWayShown : EventKind::WrongWayHidden);
            }
        }
        break;
    case Phase::Bump:
        AdvanceTouch(c, m, in);
        if (in.action_pressed && !c.bump_action_used && c.draco.phase != DracoPhase::SpinOut &&
            (t.bump_action_distance <= 0 || DistanceToDraco(c, in.harry_location) <= t.bump_action_distance)) {
            c.bump_action_used = true;
            c.draco.bumps = t.bumps_to_win;
            c.draco.phase = DracoPhase::SpinOut;
            c.draco.spin_time = 0;
            c.draco.clip = "spin_out";
            Emit(c, EventKind::FinalBump, int(c.draco.bumps), c.draco.location, "EmotiveDracoMalfoy11");
        } else if (!c.bump_action_used && c.phase_time >= t.bump_window_seconds) {
            // GameBump.EndState: --Draco.Bumps, so one more touch re-arms the phase.
            if (c.draco.bumps > 0) --c.draco.bumps;
            Enter(c, Phase::Play);
            Emit(c, EventKind::BumpPhaseTimedOut, int(c.draco.bumps));
        }
        break;
    case Phase::Dying:
        if (c.phase_time >= t.dying_seconds) Enter(c, Phase::Lost);
        break;
    case Phase::Lost:
        if (c.phase_time >= t.lost_delay_seconds) {
            Emit(c, EventKind::RestartMap);
            c.phase_time = -1.0e9F;  // emit once; the scene reloads the map
        }
        break;
    }

    if (HarryControllable(c)) {
        AdvanceMines(c, m, in, dt);
        // BroomHarry.HitWall exists only in state PlayerWalking (not Pursue/GameBump).
        if (in.wall_hit && c.wall_cooldown <= 0 && c.phase == Phase::Play) {
            c.wall_cooldown = t.wall_damage_cooldown;
            const float volume = std::max(0.0F, in.wall_hit_speed) / t.harry_normal_speed;
            Emit(c, EventKind::HarryHitWall, int(++c.wall_hits), in.harry_location);
            c.events.back().amount = volume;
            const int damage = static_cast<int>(float(t.wall_damage) * volume);
            Hurt(c, t, damage);
        }
    } else {
        for (auto& mine : c.mines) mine.life -= dt;
        std::erase_if(c.mines, [](const Mine& mine) { return mine.life <= 0; });
    }
}

} // namespace hpvr::quest::remchase
