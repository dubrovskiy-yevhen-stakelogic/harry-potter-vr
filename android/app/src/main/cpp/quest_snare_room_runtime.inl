#pragma once  // quest_scene.cpp includes it; the scene tests include it again
// scene adapter for hpvr::quest::snare::SnareRoom (Lev5_Snare,
// campaign id 25). Include after quest_creatures_runtime.inl (CreatureFrame,
// ApplyCreaturePoses, TranslateCreatureEffects, CreatureClipsFor are reused:
// the room speaks the same Effect / Pose vocabulary). Pure helpers only: no
// audio, renderer or save access, so the host tests compile it as-is.
#include "hpvr/quest_snare_room.h"

// Owned clip durations for the room's two skeletal classes.
inline void LoadSnareRoomClips(snare::SnareRoom& room, const std::vector<CharacterDraw>& draws) {
    room.SetSnareClips(CreatureClipsFor(draws, "hog2.devilssnarenew"));
    room.SetKidClips(CreatureClipsFor(draws, "hog2.sausagerollkidonastick"));
}

// Poses -> draws, then pin each snare's visible frame to the controller's
// AnimFrame (the controller owns timing: random rates, mirrored retract
// starts, the frozen idle frame) and each kid to its Idle<stage> loop.
inline std::size_t ApplySnareRoomPoses(const CreatureFrame& frame, const snare::SnareRoom& room, std::vector<CharacterDraw>& draws) {
    const auto applied = ApplyCreaturePoses(frame, room.Poses(), draws);
    for (const auto& s : room.snares().snares()) {
        for (auto& draw : draws) {
            if (draw.actor_reference != s.config.actor) continue;
            const char* clip = s.state == creature_sys::SnareNewState::Receding ? "retract" : "grow";
            if (const auto it = draw.clips.find(clip); it != draw.clips.end()) {
                draw.active_clip = clip;
                const float f = s.state == creature_sys::SnareNewState::Idle ? 0.0F : s.frame;
                draw.animation_time = std::clamp(f, 0.0F, 0.9999F) * it->second.duration;
                draw.animation_loop = false;
            }
            break;
        }
    }
    return applied;
}

struct SnareSceneTarget {
    std::int32_t actor = 0;
    std::array<float, 3> position{};
    float radius_m = 0, height_m = 0;
    bool targetable = true;
};
// Spell targets in scene metres (snare heads at TENT_Bone25, kid heads).
inline std::vector<SnareSceneTarget> SnareRoomSceneTargets(const CreatureFrame& frame, const snare::SnareRoom& room) {
    std::vector<SnareSceneTarget> out;
    for (const auto& t : room.SpellTargets())
        out.push_back({t.actor, frame.ToScene(t.position), t.radius * kMetersPerUnrealUnit, t.height * kMetersPerUnrealUnit, t.targetable});
    return out;
}

// BossEncounterTrigger encounter mode for the scene: aim default (scene yaw,
// same convention as CharacterDraw::desired_yaw) and the target trace length.
struct SnareEncounterView {
    bool active = false, can_cast = true;
    float aim_yaw = 0;
    float target_range_m = 512 * kMetersPerUnrealUnit;
};
inline SnareEncounterView SnareRoomEncounterView(const CreatureFrame& frame, const snare::SnareRoom& room) {
    const auto& e = room.encounter();
    return {e.active, e.can_cast, frame.DrawYaw(e.face_yaw), e.target_range * kMetersPerUnrealUnit};
}

// Harry's body (scene metres, collision centre) against the pen walls.
inline bool ResolveSnarePen(const CreatureFrame& frame, const snare::SnareRoom& room, std::array<float, 3>& body) {
    auto u = frame.ToUnreal(body);
    if (!room.ResolvePlayer(u)) return false;
    body = frame.ToScene(u);
    return true;
}
// Comfort fade (0..1) while the player's head is physically outside the pen.
inline float SnareRoomPenFade(const CreatureFrame& frame, const snare::SnareRoom& room, const std::array<float, 3>& head) {
    return room.PenFade(frame.ToUnreal(head));
}
