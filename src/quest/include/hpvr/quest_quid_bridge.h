#pragma once

// Portable bridge between the Quidditch Match (Unreal units/axes) and the
// Quest scene (meters, y up, player-start relative, yawed). The scene glue
// (android/.../quest_quidditch_runtime.inl) implements QuidSceneServices and
// calls ApplyMatchEvents / CollectActorPoses each frame; everything here is
// host-testable.

#include "hpvr/quest_maps.h"
#include "hpvr/quest_quid_match.h"

#include <cctype>
#include <cstddef>
#include <optional>
#include <string_view>

namespace hpvr::quest::quidditch {

// Campaign identity.
// The identity lives in the campaign table (quest_maps.h row 13);
// these constants are checked against it below.
inline constexpr unsigned kQuidditchOneMapId = 13;
static_assert(HasQuidditchMatch(kQuidditchOneMapId), "campaign row 13 runs the Quidditch match");
static_assert(FindQuestMap(kQuidditchOneMapId)->next_stem == "lev3_intro");
// Lev2_Quid1 holds 2 HPBase.CutScene actors: CutScene0 (intro, bLevelLoadStarts)
// and CutScene1 (Tag End, outro). LoadChallengeMetadata must see exactly this many.
inline constexpr unsigned kQuidditchOneCutscenes = FindQuestMap(kQuidditchOneMapId)->counts.challenge_scenes;
static_assert(kQuidditchOneCutscenes == 2);
// Which maps run the match runtime is the table's kMapQuidditch
// flag (Lev2_Quid1 = 13, Lev3_Quid2 = 21; the Quid_* league maps reuse it).
[[nodiscard]] constexpr bool IsQuidditchRuntimeMap(unsigned id) { return IsQuidditchMap(id); }
// Cutscene count LoadChallengeMetadata expects: the row's challenge_scenes,
// else Lev2_Quid1's two (row 13 sets its own counts).
[[nodiscard]] constexpr unsigned QuidditchCutsceneCount(unsigned id) {
    const auto* map = FindQuestMap(id);
    return map && map->counts.challenge_scenes ? map->counts.challenge_scenes : kQuidditchOneCutscenes;
}
// A Lev2_Quid1 cutscene `ChangeLevel <map>` line (CutScene1 'End',
// last Cast0 line `ChangeLevel lev3_intro`) is the map's only exit; the map's
// TriggerChangeLevel1/TriggerGotoStoryBook1 are dead loaders. Returns the stem
// the glue passes to RequestLevelTravel, or nothing when the line is not this
// map's retail exit. Lev3_Quid2 exits through quid2::Story instead.
[[nodiscard]] inline std::optional<std::string> QuidditchOneChangeLevel(unsigned map_id, std::string_view argument) {
    if (map_id != kQuidditchOneMapId) return std::nullopt;
    auto stem = ::hpvr::quest::QuestLevelStem(argument);
    if (stem != FindQuestMap(kQuidditchOneMapId)->next_stem) return std::nullopt;
    return stem;
}

struct SceneFrame {
    Vec3 start_m{};        // player start in package meters (y up)
    float start_yaw = 0;   // scene yaw applied after the offset
    float meters_per_uu = .02F;

    [[nodiscard]] static Vec3 Yaw(const Vec3& v, float yaw) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        return {c * v[0] + s * v[2], v[1], -s * v[0] + c * v[2]};
    }
    // Same mapping as ActorLocalPosition in quest_scene.cpp.
    [[nodiscard]] Vec3 ToScene(const Vec3& uu) const {
        const Vec3 package{uu[1] * meters_per_uu, uu[2] * meters_per_uu, -uu[0] * meters_per_uu};
        return Yaw(Sub(package, start_m), start_yaw);
    }
    [[nodiscard]] Vec3 FromScene(const Vec3& m) const {
        const Vec3 package = Add(Yaw(m, -start_yaw), start_m);
        return {-package[2] / meters_per_uu, package[0] / meters_per_uu, package[1] / meters_per_uu};
    }
    [[nodiscard]] Vec3 DirectionToScene(const Vec3& d) const { return Yaw({d[1], d[2], -d[0]}, start_yaw); }
    [[nodiscard]] Vec3 DirectionFromScene(const Vec3& d) const {
        const Vec3 package = Yaw(d, -start_yaw);
        return {-package[2], package[0], package[1]};
    }
    // CharacterDraw yaw of a pawn facing an Unreal direction, as base_yaw
    // (start_yaw + pi - Rotation.Yaw): the cooked meshes face +z at yaw 0.
    [[nodiscard]] float SceneYaw(const Vec3& d) const {
        const Vec3 s = DirectionToScene(d);
        return std::atan2(s[0], s[2]);
    }
};

class QuidSceneServices {
public:
    virtual ~QuidSceneServices() = default;
    virtual void PlaySound(std::string_view name, const std::optional<Vec3>& scene_position) = 0;
    virtual void PlayCommentary(std::string_view dialogue) = 0;
    virtual void DispatchMapEvent(std::string_view tag) = 0;
    virtual void SetProgress(int percent, bool visible) = 0;
    virtual void SetHealth(int life) = 0;
    virtual void ShowCatchPrompt(bool visible, int tries_left) = 0;
    virtual void Haptic(int level) = 0;
    virtual void SetActorAnimation(std::int32_t actor_reference, std::string_view animation) = 0;
    virtual void SnitchCaught() = 0;
    virtual void UnlockQuidditchLeague() = 0;
    virtual void RestartMap() = 0;
    virtual void FinishLeagueGame(int gryffindor, int opponent) = 0;
};

struct BridgeState {
    int progress = 0;
    bool bar_visible = false;
    int tries_left = 0;
    bool catch_prompt = false;
};

inline void ApplyMatchEvents(const std::vector<MatchEvent>& events, const Match& match, const SceneFrame& frame,
                             QuidSceneServices& services, BridgeState& state) {
    for (const auto& event : events) {
        switch (event.kind) {
            case MatchEventKind::Sound: {
                std::optional<Vec3> where;
                if (event.value == 1) where = frame.ToScene(match.snitch_render_position());
                if (event.value == 2 && !match.bludgers().empty()) {
                    // At the bludger that played it (aux); nearest to Harry only
                    // for an event without a valid source index.
                    const auto& bludgers = match.bludgers();
                    const auto* source = event.aux >= 0 && static_cast<std::size_t>(event.aux) < bludgers.size()
                        ? &bludgers[static_cast<std::size_t>(event.aux)] : nullptr;
                    if (source == nullptr) {
                        source = &bludgers.front();
                        for (const auto& pawn : bludgers)
                            if (Distance(pawn.position(), match.harry_position()) <
                                Distance(source->position(), match.harry_position()))
                                source = &pawn;
                    }
                    where = frame.ToScene(source->position());
                }
                if (event.value == 3 && event.aux >= 0 && static_cast<std::size_t>(event.aux) < match.players().size())
                    where = frame.ToScene(match.players()[static_cast<std::size_t>(event.aux)].position());
                services.PlaySound(event.name, where);
                break;
            }
            case MatchEventKind::Dialogue: services.PlayCommentary(event.name); break;
            case MatchEventKind::TriggerEvent: services.DispatchMapEvent(event.name); break;
            case MatchEventKind::HudProgress: state.progress = event.value; services.SetProgress(state.progress, state.bar_visible); break;
            case MatchEventKind::HudBar: state.bar_visible = event.value != 0; services.SetProgress(state.progress, state.bar_visible); break;
            case MatchEventKind::HudHealth: services.SetHealth(event.value); break;
            case MatchEventKind::CatchPopup:
                state.catch_prompt = event.value != 0;
                if (state.catch_prompt) state.tries_left = match.referee().config().catch_tries;
                services.ShowCatchPrompt(state.catch_prompt, state.tries_left);
                break;
            case MatchEventKind::CatchTry:
                state.tries_left = event.value;
                services.ShowCatchPrompt(state.catch_prompt, state.tries_left);
                break;
            case MatchEventKind::Haptic: services.Haptic(event.value); break;
            case MatchEventKind::PlayerAnimation:
                if (event.value >= 0 && static_cast<std::size_t>(event.value) < match.players().size())
                    services.SetActorAnimation(match.players()[static_cast<std::size_t>(event.value)].config().actor_reference,
                                               event.name);
                break;
            case MatchEventKind::HarryAnimation:
                // First-person VR: Harry's body animations are not shown; a
                // bump becomes the haptic already emitted by the match.
                break;
            case MatchEventKind::UnlockLeague: services.UnlockQuidditchLeague(); break;
            case MatchEventKind::RestartMatch: services.RestartMap(); break;
            case MatchEventKind::FinishLeagueGame: services.FinishLeagueGame(event.value, event.aux); break;
            case MatchEventKind::Caught: services.SnitchCaught(); break;
        }
    }
}

struct ActorPose {
    std::int32_t actor_reference = 0;
    Vec3 position_m{};
    float yaw = 0;
    bool visible = true;
};

[[nodiscard]] inline std::vector<ActorPose> CollectActorPoses(const Match& match, const SceneFrame& frame) {
    std::vector<ActorPose> poses;
    auto pawn = [&](const QuidPawn& p, const Vec3& position) {
        poses.push_back({p.config().actor_reference, frame.ToScene(position), frame.SceneYaw(p.forward()), !p.hidden()});
    };
    pawn(match.snitch(), match.snitch_render_position());
    for (const auto& b : match.bludgers()) pawn(b, b.position());
    for (const auto& q : match.quaffles()) pawn(q, q.position());
    for (const auto& player : match.players())
        poses.push_back({player.config().actor_reference, frame.ToScene(player.position()), frame.SceneYaw(player.forward()), true});
    return poses;
}

// Comfort vignette strength 0..1 from broom speed and turn rate. Below
// ~6 m/s and ~45 deg/s there is none; the scripted 1500 uu/s lift-off and a
// boosted hard turn reach the cap.
[[nodiscard]] inline float ComfortVignette(float speed_uu, float yaw_rate_radians, float cap = .65F) {
    const float speed = std::clamp((speed_uu - 300.0F) / 700.0F, 0.0F, 1.0F);
    const float turn = std::clamp((std::abs(yaw_rate_radians) - .785F) / 1.2F, 0.0F, 1.0F);
    return cap * std::max(speed, turn);
}

// retail-fidelity helpers for the Lev2_Quid1 glue.
// UE1 Actor.PlaySound with no Radius argument: 1600 uu (world_audio's
// kDefaultTransientSoundRadiusUnreal). The referee plays the hoop chimes on the
// snitch without a Radius (QuidditchReferee.uc:456 Snitch.PlaySound), so they use it.
inline constexpr float kQuidPlaySoundRadiusUu = 1600.0F;
// The retail Radius argument of each positional match sound: Bludger.uc:53 plays
// HitSounds (Q_Bludger_Hit*) with 2000, QuidditchPawn.uc:683 plays PursuitSound
// (bludger_loop) with 10000 ("heard far away"); everything else has no Radius.
[[nodiscard]] inline float QuidPlaySoundRadiusUu(std::string_view name) {
    const auto starts = [name](std::string_view prefix) {
        if (name.size() < prefix.size()) return false;
        for (std::size_t i = 0; i < prefix.size(); ++i)
            if (std::tolower(static_cast<unsigned char>(name[i])) != prefix[i]) return false;
        return true;
    };
    if (starts("bludger_loop") && name.size() == 12) return 10000.0F;
    if (starts("q_bludger_hit")) return 2000.0F;
    return kQuidPlaySoundRadiusUu;
}

// One drawn BroomHoop of the snitch's BroomHoopTrail: HoopNextToHit (target,
// full glow) or HoopDisappearing (standby pose, alpha = fade left / fade time).
// `id` is the pool slot, which seeds the ring particles like a map-2 hoop id.
struct HoopTrailDraw {
    Vec3 center_m{};
    Vec3 normal_m{};
    int stage = 1;       // CurrentStage 1-5 -> HPParticle.Ring1..Ring5
    bool target = false;
    float alpha = 1;
    std::uint32_t id = 0;
};

[[nodiscard]] inline std::vector<HoopTrailDraw> CollectHoopTrailDraws(const Match& match, const SceneFrame& frame,
                                                                    float fade_seconds) {
    std::vector<HoopTrailDraw> draws;
    const auto& hoops = match.hoop_trail();
    for (std::size_t i = 0; i < hoops.size(); ++i) {
        const auto& hoop = hoops[i];
        if (!hoop.visible) continue;
        const Vec3 direction = frame.DirectionToScene(hoop.forward);
        if (!(Length(direction) > 1e-4F)) continue;
        HoopTrailDraw draw;
        draw.center_m = frame.ToScene(hoop.position);
        draw.normal_m = Normalize(direction);
        draw.stage = std::clamp(hoop.stage, 1, 5);
        draw.target = !hoop.disappearing;
        draw.alpha = hoop.disappearing ? std::clamp(fade_seconds > 0 ? hoop.fade / fade_seconds : 0.0F, 0.0F, 1.0F) : 1.0F;
        draw.id = static_cast<std::uint32_t>(i);
        if (draw.alpha > 0) draws.push_back(draw);
    }
    return draws;
}

// Swept broom-capsule result for one match step against the scene BSP. The glue
// tests the move from `from_m` to the match's `to_m`; `blocked` says whether a
// scene-meter capsule centre is inside world geometry. The move slides along
// the unblocked axes (as ResolveBroomMovement does on Lev_Tut2). A start that is
// already inside geometry is not constrained, so a path that grazes a wall can
// never lock Harry in place.
struct SceneContact {
    Vec3 position_m{};
    bool contact = false;
    Vec3 normal_m{};  // away from the blocking surface (scene axes)
    bool ceiling_only = false;
};

template <typename Blocked>
[[nodiscard]] SceneContact SweepBroomCapsule(const Vec3& from_m, const Vec3& to_m, Blocked&& blocked, float step_m = .04F) {
    SceneContact result{to_m};
    if (blocked(from_m)) return result;
    const Vec3 move = Sub(to_m, from_m);
    const float length = Length(move);
    if (!(length > 0) || !std::isfinite(length) || length > 50) return result;
    const auto steps = static_cast<unsigned>(std::max(1.0F, std::ceil(length / step_m)));
    const Vec3 delta = Scale(move, 1.0F / static_cast<float>(steps));
    Vec3 position = from_m;
    std::array<bool, 3> axis_blocked{};
    for (unsigned s = 0; s < steps; ++s) {
        const Vec3 candidate = Add(position, delta);
        if (!blocked(candidate)) { position = candidate; continue; }
        result.contact = true;
        for (unsigned axis = 0; axis < 3; ++axis) {
            if (std::abs(delta[axis]) < 1e-6F) continue;
            Vec3 slide = position;
            slide[axis] += delta[axis];
            if (!blocked(slide)) position = slide;
            else axis_blocked[axis] = true;
        }
    }
    result.position_m = position;
    if (result.contact) {
        Vec3 normal{};
        for (unsigned axis = 0; axis < 3; ++axis)
            if (axis_blocked[axis]) normal[axis] = delta[axis] > 0 ? -1.0F : 1.0F;
        result.normal_m = Length(normal) > 0 ? Normalize(normal) : Normalize(Scale(delta, -1));
        // Scene y is up: a contact that only stops upward motion is a flat
        // ceiling, which BroomHarry.HitWall ignores (no damage).
        result.ceiling_only = axis_blocked[1] && delta[1] > 0 && !axis_blocked[0] && !axis_blocked[2];
    }
    return result;
}

} // namespace hpvr::quest::quidditch
