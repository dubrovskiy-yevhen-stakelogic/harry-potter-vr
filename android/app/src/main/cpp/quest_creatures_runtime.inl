#pragma once  // quest_scene.cpp includes it; the scene tests include it again
// scene adapter for hpvr::quest::creature_sys (map 6-12 creature
// and hazard controllers). Include after quest_scene.cpp's helpers
// (ActorLocalPosition, RotateYaw, CharacterDraw). Pure helpers only: no audio, renderer or save
// access, so the host tests compile it as-is.
#include "hpvr/quest_creature_director.h"
#include "hpvr/quest_effect_sources.h"  // EffectSlot / RetailSoundSlot

// Scene metres (OpenXR axes relative to PlayerStart) <-> original Unreal
// units, the frame every creature controller runs in.
struct CreatureFrame {
    hpvr_hp1_player_start_report start{};
    float yaw = 0;
    std::map<std::int32_t, float> placed_z;  // the placed creatures' authored Location.Z
    [[nodiscard]] creature_sys::Vec3 ToUnreal(const std::array<float, 3>& scene) const {
        const auto package = RotateYaw(scene, -yaw);
        const std::array<float, 3> absolute{package[0] + start.position_m[0], package[1] + start.position_m[1],
                                            package[2] + start.position_m[2]};
        return {-absolute[2] / kMetersPerUnrealUnit, absolute[0] / kMetersPerUnrealUnit, absolute[1] / kMetersPerUnrealUnit};
    }
    [[nodiscard]] std::array<float, 3> ToScene(const creature_sys::Vec3& unreal) const {
        return RotateYaw({unreal[1] * kMetersPerUnrealUnit - start.position_m[0],
                          unreal[2] * kMetersPerUnrealUnit - start.position_m[1],
                          -unreal[0] * kMetersPerUnrealUnit - start.position_m[2]}, yaw);
    }
    // Vertical draw offset of a pose. The cook already put the draw at its rest height (on
    // the floor, or hung from Location), so only the controller's own rise or fall is added.
    [[nodiscard]] float Rise(std::int32_t actor, const creature_sys::Vec3& position, float base_height) const {
        const auto rest = placed_z.find(actor);
        return rest == placed_z.end() ? ToScene(position)[1] - base_height : (position[2] - rest->second) * kMetersPerUnrealUnit;
    }
    // Same convention as CharacterDraw::base_yaw for authored rotations.
    [[nodiscard]] float DrawYaw(float unreal_yaw) const { return yaw + kTau * .5F - unreal_yaw; }
};

// Harry's body centre (scene metres) -> controller context.
inline creature_sys::Context MakeCreatureContext(const CreatureFrame& frame, const std::array<float, 3>& harry_body,
                                              const std::array<float, 3>& camera, bool cutscene, std::uint32_t beans) {
    creature_sys::Context context;
    context.harry = frame.ToUnreal(harry_body);
    context.camera = frame.ToUnreal(camera);
    context.cutscene = cutscene;
    context.harry_beans = beans;
    return context;
}

// Applies controller poses to the matching skeletal draws. Positions become
// cutscene_offset deltas from the authored origin, as the gnome and grounds
// controllers already do.
inline std::size_t ApplyCreaturePoses(const CreatureFrame& frame, const std::vector<creature_sys::Pose>& poses,
                                      std::vector<CharacterDraw>& draws) {
    std::size_t applied = 0;
    for (const auto& pose : poses) {
        for (auto& draw : draws) {
            if (draw.actor_reference != pose.actor) continue;
            const auto scene = frame.ToScene(pose.position);
            draw.cutscene_offset = {scene[0] - draw.base_origin[0], frame.Rise(pose.actor, pose.position, draw.base_origin[1]),
                                    scene[2] - draw.base_origin[2]};
            draw.desired_yaw = frame.DrawYaw(pose.yaw);
            draw.enabled = pose.visible;
            draw.collision_disabled = !pose.collides;
            if (!pose.clip.empty()) {
                // Fold to the loaded clip names; keep the current clip when the
                // mesh lacks the requested sequence.
                const auto clip = AsciiFold(pose.clip);
                if (draw.clips.contains(clip) && draw.active_clip != clip) {
                    draw.active_clip = clip;
                    draw.animation_time = 0;
                }
                draw.animation_loop = pose.loop;
            }
            ++applied;
            break;
        }
    }
    return applied;
}

// Owned clip durations for one creature class, from its loaded draws.
inline creature_sys::ClipTable CreatureClipsFor(const std::vector<CharacterDraw>& draws, std::string_view folded_class) {
    creature_sys::ClipTable table;
    for (const auto& draw : draws) {
        if (AsciiFold(draw.class_name) != folded_class) continue;
        for (const auto& [name, clip] : draw.clips) table.seconds[name] = clip.duration;
        break;
    }
    return table;
}

// Effects reduced to what the scene must do this frame.
struct CreatureActions {
    float damage = 0;
    bool kill = false, stop_harry = false;
    bool pit_death = false;   // also sets kill: hide Harry, then BeginChallengeDeath
    int beans_stolen = 0;
    std::vector<std::string> events;                                  // dispatch through MapEventGraph
    std::vector<std::pair<std::string, std::array<float, 3>>> sounds;  // (sound name, scene position)
    std::vector<std::array<float, 2>> sound_levels;                    // (volume, pitch), parallel to sounds
    // emitting creature and its retail PlaySound slot, parallel to sounds.
    std::vector<effect_mix::EffectSource> sound_sources;
    std::vector<std::pair<int, std::array<float, 3>>> bean_drops;      // (count, scene position)
    std::vector<std::int32_t> defeated;
    int boss_encounter = -1;                                           // 1 start, 0 stop, -1 none
};
inline CreatureActions TranslateCreatureEffects(const CreatureFrame& frame, const std::vector<creature_sys::Effect>& effects) {
    CreatureActions actions;
    for (const auto& e : effects) {
        switch (e.kind) {
            case creature_sys::EffectKind::DamageHarry: actions.damage += e.amount; break;
            case creature_sys::EffectKind::KillHarry: actions.kill = true; break;
            case creature_sys::EffectKind::StopHarry: actions.stop_harry = true; break;
            case creature_sys::EffectKind::Sound: {
                // "HPSounds.critters_sfx.DS_Hit_01" -> "DS_Hit_01", the key
                // GameplayDialogueIndex resolves.
                const auto dot = e.name.find_last_of('.');
                actions.sounds.emplace_back(dot == std::string::npos ? e.name : e.name.substr(dot + 1), frame.ToScene(e.position));
                actions.sound_levels.push_back({e.volume, e.pitch});
                actions.sound_sources.push_back({e.actor, effect_mix::EffectSlot(e.slot, e.name)});  // recorded slot, else by full path (gnome_sfx.*)
                break;
            }
            case creature_sys::EffectKind::TriggerEvent: actions.events.push_back(e.name); break;
            case creature_sys::EffectKind::Defeated: actions.defeated.push_back(e.actor); break;
            case creature_sys::EffectKind::StealBeans: actions.beans_stolen += static_cast<int>(e.amount); break;
            case creature_sys::EffectKind::SpawnBeans: actions.bean_drops.emplace_back(static_cast<int>(e.amount), frame.ToScene(e.position)); break;
            case creature_sys::EffectKind::BossEncounter: actions.boss_encounter = e.amount > 0 ? 1 : 0; break;
            case creature_sys::EffectKind::PitDeath: actions.pit_death = actions.kill = true; break;
        }
    }
    return actions;
}

// ZoneInfo actor reference -> BSP zone index, for LoadCreatureCensus.
inline std::map<std::int32_t, std::uint8_t> CreatureZoneIndex(const wand::Hp1BspTopology& topology) {
    std::map<std::int32_t, std::uint8_t> zones;
    for (std::size_t i = 0; i < topology.zone_actor_references.size() && i < 256; ++i)
        zones[topology.zone_actor_references[i]] = static_cast<std::uint8_t>(i);
    return zones;
}
