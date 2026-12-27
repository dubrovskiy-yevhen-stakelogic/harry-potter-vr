// Scene adapter for the portable projectile, spawn and
// mesh-swap presentation (hpvr/quest_projectile_visuals.h,
// quest_spawn_visuals.h, quest_mesh_swap.h). Include inside quest_scene.cpp's
// anonymous namespace AFTER quest_creatures_runtime.inl (it uses
// CreatureFrame). The three headers below must also be included at the top
// of quest_scene.cpp (file scope), as quest_creature_director.h is for
// quest_creatures_runtime.inl; here they are include-guarded no-ops. Pure helpers: no Vulkan, audio or save access, so the host
// test compiles it as-is.
#include "hpvr/quest_mesh_swap.h"
#include "hpvr/quest_projectile_visuals.h"
#include "hpvr/quest_spawn_visuals.h"

// Unreal direction -> scene direction (no translation, no scale).
inline std::array<float, 3> ProjectileSceneDirection(const CreatureFrame& frame, const std::array<float, 3>& unreal) {
    return RotateYaw({unreal[1], unreal[2], -unreal[0]}, frame.yaw);
}

// Model matrix for a mesh whose vertices are package-axis metres (x = UE Y,
// y = UE Z, z = -UE X, the ActorLocalPosition convention) at DrawScale
// `scale`, posed by an instance's retail rotation.
inline Matrix4 ProjectileModelMatrix(const CreatureFrame& frame, const projectile_visuals::ProjectileInstance& instance,
                                     float scale) {
    const auto y_axis = projectile_visuals::Rotate({0, 1, 0}, instance.rotation);
    const auto c0 = ScaleVector(ProjectileSceneDirection(frame, y_axis), scale);
    const auto c1 = ScaleVector(ProjectileSceneDirection(frame, instance.up), scale);
    const auto c2 = ScaleVector(ProjectileSceneDirection(frame, {-instance.forward[0], -instance.forward[1], -instance.forward[2]}), scale);
    const auto p = frame.ToScene(instance.position);
    return {c0[0], c0[1], c0[2], 0, c1[0], c1[1], c1[2], 0, c2[0], c2[1], c2[2], 0, p[0], p[1], p[2], 1};
}

// FX request in scene metres, for the particle system (particle_fx::MakeBurst
// for bursts; an attached emitter keyed by `id` for trails).
struct SceneFxRequest {
    projectile_visuals::FxRequest::Kind kind{};
    std::uint32_t id{};
    std::string particle_class;
    std::array<float, 3> position{};
    double time{};
};
inline std::vector<SceneFxRequest> ToSceneFx(const CreatureFrame& frame, std::vector<projectile_visuals::FxRequest> requests) {
    std::vector<SceneFxRequest> out;
    out.reserve(requests.size());
    for (auto& r : requests) out.push_back({r.kind, r.id, std::move(r.particle_class), frame.ToScene(r.position), r.time});
    return out;
}

// ------------------------------------------------------------ mesh swaps --
// Each extra mesh of an actor is its own hidden CharacterDraw (cooked at the
// actor's origin like the original). Variant draws carry a synthetic
// actor_reference so per-actor loops always meet the original first.
inline constexpr std::int32_t kMeshVariantReferenceBase = 0x38000000;
inline std::int32_t MeshVariantReference(std::int32_t actor, unsigned variant) {
    return kMeshVariantReferenceBase + actor * 8 + static_cast<std::int32_t>(variant & 7U);
}
struct MeshVariantIndex {
    struct Entry {
        std::string mesh;       // folded mesh object path
        std::size_t draw = 0;   // index into character_draws
    };
    std::map<std::int32_t, std::size_t> original;           // actor -> original draw index
    std::map<std::int32_t, std::vector<Entry>> variants;    // actor -> extra meshes
};
// Registers the original draw of every actor in `actors` and the variant
// draws already appended (actor_reference == MeshVariantReference(actor, n),
// object_name == folded mesh).
inline MeshVariantIndex BuildMeshVariantIndex(const std::vector<CharacterDraw>& draws) {
    MeshVariantIndex index;
    for (std::size_t i = 0; i < draws.size(); ++i) {
        const auto ref = draws[i].actor_reference;
        if (ref >= kMeshVariantReferenceBase) {
            const auto actor = (ref - kMeshVariantReferenceBase) / 8;
            index.variants[actor].push_back({AsciiFold(draws[i].object_name), i});
        } else if (!index.original.contains(ref)) {
            index.original[ref] = i;
        }
    }
    return index;
}
// Applies a MeshChange. Returns false when the requested mesh has no loaded
// draw: flags (clip, loop, collision) still apply to the visible draw so the
// gameplay state stays right, and the caller can log MESH_MISSING.
inline bool ApplyMeshChange(std::vector<CharacterDraw>& draws, const MeshVariantIndex& index,
                            const mesh_swap::MeshChange& change) {
    const auto original = index.original.find(change.actor);
    if (original == index.original.end() || original->second >= draws.size()) return false;
    auto& base = draws[original->second];
    CharacterDraw* shown = &base;
    CharacterDraw* target = nullptr;
    if (const auto list = index.variants.find(change.actor); list != index.variants.end())
        for (const auto& entry : list->second) {
            if (entry.draw >= draws.size()) continue;
            if (draws[entry.draw].enabled) shown = &draws[entry.draw];
            if (!change.mesh.empty() && entry.mesh == change.mesh) target = &draws[entry.draw];
        }
    const bool loaded = change.mesh.empty() || target != nullptr;
    if (target && target != shown) {
        // Same actor, new mesh: keep its placement and animation state.
        target->cutscene_offset = shown->cutscene_offset;
        target->yaw = shown->yaw;
        target->desired_yaw = shown->desired_yaw;
        target->collision_disabled = shown->collision_disabled;
        if (target->clips.contains(shown->active_clip)) {
            target->active_clip = shown->active_clip;
            target->animation_time = shown->animation_time;
            target->animation_loop = shown->animation_loop;
        }
        target->enabled = shown->enabled;
        shown->enabled = false;
        shown = target;
    }
    if (!change.clip.empty()) {
        const auto clip = AsciiFold(change.clip);
        if (shown->clips.contains(clip)) {
            shown->active_clip = clip;
            shown->animation_time = change.restart_clip ? 0.0F : shown->clips.at(clip).duration;
        }
    }
    if (change.loop) shown->animation_loop = *change.loop;
    if (change.collides) {
        shown->collision_disabled = !*change.collides;
        base.collision_disabled = shown->collision_disabled;  // gameplay queries use the original draw
    }
    return loaded;
}
// Draw index of the variant that now shows `change.mesh` for its actor, if any.
inline std::optional<std::size_t> MeshVariantDraw(const MeshVariantIndex& index, const mesh_swap::MeshChange& change) {
    if (change.mesh.empty()) return std::nullopt;
    if (const auto list = index.variants.find(change.actor); list != index.variants.end())
        for (const auto& entry : list->second)
            if (entry.mesh == change.mesh) return entry.draw;
    return std::nullopt;
}

// --------------------------------------------------------------- spawns --
// Writes a retail SpawnThingy bean arc into the pickup's emission path.
// Returns the flight duration; advance bean.emission_time by
// step / duration (the stock reducer advances it over 1 s).
inline float ApplySpawnArc(const CreatureFrame& frame, const spawn_visuals::SpawnArc& arc, BeanDraw& bean) {
    if (!(arc.duration > 0)) return 0;
    static_assert(std::tuple_size_v<decltype(bean.emission_path)> == spawn_visuals::kArcPoints);
    for (std::size_t i = 0; i < spawn_visuals::kArcPoints; ++i) bean.emission_path[i] = frame.ToScene(arc.path[i]);
    bean.emission_points = static_cast<unsigned>(spawn_visuals::kArcPoints);
    bean.emission = bean.emission_path.front();
    bean.position = bean.emission_path.back();
    bean.emission_time = 0;
    return arc.duration;
}
// Floor probe over the scene's collision triangles, in Unreal units.
inline spawn_visuals::FloorProbe SceneFloorProbe(const CreatureFrame& frame, const std::vector<CollisionTriangle>& triangles) {
    return [&frame, &triangles](const spawn_visuals::Vec3& unreal) -> std::optional<float> {
        const auto scene = frame.ToScene(unreal);
        float best = -std::numeric_limits<float>::infinity();
        for (const auto& t : collision::NearPoint(triangles, scene[0], scene[2])) {
            if (std::abs(t.normal[1]) < kWalkableNormalY) continue;
            float height = 0;
            if (CollisionTriangleHeightAtXZ(t, scene[0], scene[2], &height) && height <= scene[1] + 1e-3F)
                best = std::max(best, height);
        }
        if (!std::isfinite(best)) return std::nullopt;
        // Back to Unreal Z: the frame keeps heights linear in metres.
        auto probe = scene;
        probe[1] = best;
        return frame.ToUnreal(probe)[2];
    };
}

// ------------------------------------------------------ sprite fallbacks --
// The scene's spell-particle pipeline draws OriginalSpellParticle billboards.
// Gesture FX (SpellShape_Incend): the spell's template pattern over the locked
// target (placement from GestureShapePlacementFor, maximum from
// GestureShapeSpawnFor), `elapsed` since DrawSpellFX.
inline std::vector<OriginalSpellParticle> GestureShapeSprites(const CreatureFrame& frame,
                                                              std::span<const std::array<float, 2>> pattern,
                                                              const projectile_visuals::GestureShapePlacement& placement,
                                                              float elapsed, unsigned maximum, std::uint64_t serial) {
    std::vector<OriginalSpellParticle> out;
    for (const auto& p : projectile_visuals::BuildGestureShapeParticles(pattern, placement, elapsed, maximum, serial))
        out.push_back({frame.ToScene(p.position), p.color, p.size * kMetersPerUnrealUnit, 0});
    return out;
}
inline std::vector<OriginalSpellParticle> FlashSprites(const CreatureFrame& frame, const spawn_visuals::Burst& burst, double time) {
    std::vector<OriginalSpellParticle> out;
    for (const auto& s : spawn_visuals::BuildFlashSprites(burst, time))
        out.push_back({frame.ToScene(s.position), s.color, s.size * kMetersPerUnrealUnit, 0});
    return out;
}
// SB_FlyingLeaves stand-in: a few leaf-coloured sprites along the spike's
// reconstructed path (retail texture SPIKYBUSH_leaf).
inline std::vector<OriginalSpellParticle> SpikeTrailSprites(const CreatureFrame& frame,
                                                            const projectile_visuals::ProjectileTracker& tracker) {
    std::vector<OriginalSpellParticle> out;
    for (const auto& in : tracker.instances()) {
        const auto points = tracker.TrailPoints(in, 6, 0.04F);
        for (std::size_t i = 0; i < points.size(); ++i) {
            const float fade = 1.0F - static_cast<float>(i) / 6.0F;
            out.push_back({frame.ToScene(points[i]), {0.35F, 0.55F, 0.2F, 0.8F * fade}, 0.05F * fade,
                           static_cast<float>(in.id * 7U + i)});
        }
    }
    return out;
}

// -------------------------------------------------------------- runtime --
struct ProjectileVisualsRuntime {
    projectile_visuals::ProjectileTracker spikes{projectile_visuals::SpikeClass()};
    projectile_visuals::ProjectileTracker crab_fire{projectile_visuals::CrabFireClass()};
    spawn_visuals::SpawnFlashBoard flashes;
    mesh_swap::MeshSwapBoard meshes;
    MeshVariantIndex variants;
    std::map<std::int32_t, std::size_t> swapped_draw;  // actor -> variant draw that now shows it
    std::map<std::int32_t, float> bean_arc_seconds;  // pickup actor -> flight duration
    std::vector<SceneFxRequest> fx;                  // drained by the particle side
    bool loaded = false;
};
inline bool LoadProjectileVisuals(ProjectileVisualsRuntime& r, const wand::Hp1ActorVisualCensus& census,
                                  const std::vector<CharacterDraw>& draws, float zone_gravity = projectile_visuals::kDefaultZoneGravity) {
    ProjectileVisualsRuntime fresh;
    fresh.spikes.SetClass(projectile_visuals::SpikeClass(zone_gravity));
    if (!fresh.meshes.Load(census)) return false;
    fresh.flashes.Load(spawn_visuals::LoadSpawners(census));
    fresh.variants = BuildMeshVariantIndex(draws);
    fresh.loaded = true;
    r = std::move(fresh);
    return true;
}
// Applies a change and remembers which draw now shows the actor.
inline void ApplyRuntimeMeshChange(ProjectileVisualsRuntime& r, std::vector<CharacterDraw>& draws,
                                   const mesh_swap::MeshChange& change) {
    if (!ApplyMeshChange(draws, r.variants, change)) return;
    if (const auto shown = MeshVariantDraw(r.variants, change)) r.swapped_draw[change.actor] = *shown;
    else if (!change.mesh.empty()) r.swapped_draw.erase(change.actor);
}
// ApplyCreaturePoses writes each pose onto the actor's ORIGINAL draw (first
// actor_reference match). For a swapped actor, move that pose onto the variant
// that shows it and keep the original hidden; collision stays on the original
// draw because gameplay queries use it.
inline void RedirectSwappedPoses(const ProjectileVisualsRuntime& r, const CreatureFrame& frame,
                                 const std::vector<creature_sys::Pose>& poses, std::vector<CharacterDraw>& draws) {
    for (const auto& pose : poses) {
        const auto swapped = r.swapped_draw.find(pose.actor);
        const auto original = r.variants.original.find(pose.actor);
        if (swapped == r.swapped_draw.end() || original == r.variants.original.end()) continue;
        if (swapped->second >= draws.size() || original->second >= draws.size()) continue;
        auto& base = draws[original->second];
        auto& shown = draws[swapped->second];
        const auto scene = frame.ToScene(pose.position);
        shown.cutscene_offset = {scene[0] - shown.base_origin[0], frame.Rise(pose.actor, pose.position, shown.base_origin[1]), scene[2] - shown.base_origin[2]};
        shown.desired_yaw = frame.DrawYaw(pose.yaw);
        shown.enabled = pose.visible;
        shown.collision_disabled = !pose.collides;
        if (!pose.clip.empty()) {
            const auto clip = AsciiFold(pose.clip);
            if (shown.clips.contains(clip) && shown.active_clip != clip) {
                shown.active_clip = clip;
                shown.animation_time = 0;
            }
            shown.animation_loop = pose.loop;
        }
        base.enabled = false;
        base.collision_disabled = shown.collision_disabled;
    }
}
// One tick after the creature director advanced AND after
// ApplyCreaturePoses(frame, director.Poses(), draws) ran (this tick redirects
// those poses onto swapped meshes). `effects` are the director effects
// drained this tick: DamageHarry from a crab shot marks a touch death
// (SmokeExplo_01); wall and LifeSpan deaths burst nothing. Returns the number
// of live projectile instances.
template <class Director>
std::size_t TickProjectileVisuals(ProjectileVisualsRuntime& r, const CreatureFrame& frame, double clock, Director& director,
                                  std::vector<CharacterDraw>& draws, std::span<const creature_sys::Effect> effects = {}) {
    if (!r.loaded) return 0;
    std::vector<projectile_visuals::ProjectileTouch> touches;
    for (const auto& e : effects)
        if (e.kind == creature_sys::EffectKind::DamageHarry) touches.push_back({e.actor, {e.position[0], e.position[1], e.position[2]}});
    r.spikes.Update(clock, projectile_visuals::Samples(director.bushes().spikes()));
    r.crab_fire.Update(clock, projectile_visuals::Samples(director.crabs().shots()), touches);
    for (auto& f : ToSceneFx(frame, r.spikes.DrainFx())) r.fx.push_back(std::move(f));
    for (auto& f : ToSceneFx(frame, r.crab_fire.DrainFx())) r.fx.push_back(std::move(f));
    for (const auto& b : r.flashes.Drain())
        r.fx.push_back({projectile_visuals::FxRequest::Kind::burst, b.serial, b.particle_class, frame.ToScene(b.position), b.start});
    r.flashes.Prune(clock, 3.0F);
    if (r.fx.size() > 1024) r.fx.erase(r.fx.begin(), r.fx.begin() + static_cast<std::ptrdiff_t>(r.fx.size() - 1024));
    // SpikyBush poses say 'wither' once KillMaimDestroy ran: swap in the no-thorns mesh.
    const auto& poses = director.Poses();
    for (const auto& pose : poses)
        if (const auto change = r.meshes.ReplaceForClip(pose.actor, pose.clip)) ApplyRuntimeMeshChange(r, draws, *change);
    RedirectSwappedPoses(r, frame, poses, draws);
    return r.spikes.instances().size() + r.crab_fire.instances().size();
}
// MapEventGraph actor_trigger: TriggerChangeActorMesh swaps and particle
// spawners. Returns true when the reference belonged to this runtime.
inline bool TriggerProjectileVisuals(ProjectileVisualsRuntime& r, std::int32_t actor, double clock,
                                     std::vector<CharacterDraw>& draws) {
    if (!r.loaded) return false;
    if (const auto change = r.meshes.Trigger(actor)) {
        ApplyRuntimeMeshChange(r, draws, *change);
        return true;
    }
    return !r.flashes.Trigger(actor, clock).empty();
}
// Checkpoint restore: replay the swaps on freshly reset draws.
inline bool RestoreProjectileVisuals(ProjectileVisualsRuntime& r, std::string_view saved, std::vector<CharacterDraw>& draws) {
    if (!r.loaded || !r.meshes.Restore(saved)) return false;
    r.swapped_draw.clear();
    for (const auto& change : r.meshes.CurrentChanges()) ApplyRuntimeMeshChange(r, draws, change);
    r.spikes.Clear();
    r.crab_fire.Clear();
    r.flashes.Clear();
    r.fx.clear();
    return true;
}
