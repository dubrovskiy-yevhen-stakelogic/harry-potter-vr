// Compiles the Android adapter against the real scene
// types (HPVR_QUEST_CPU_ONLY) after the creature adapter, and checks the model matrix, mesh
// variants, bean arcs and the director tick.
#include "hpvr/quest_creature_director.h"
#include "hpvr/quest_mesh_swap.h"
#include "hpvr/quest_projectile_visuals.h"
#include "hpvr/quest_spawn_visuals.h"
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
namespace hpvr::quest {
namespace {
// quest_scene.cpp already includes quest_creatures_runtime.inl.
#include "../../../android/app/src/main/cpp/quest_projectile_visuals_runtime.inl"
}  // namespace
}  // namespace hpvr::quest

#include "quest_census_fixture.h"

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
namespace fx = hpvr::quest::fixture;

namespace {
unsigned checks = 0;
void Check(bool value, const char* why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}
bool Near3(const std::array<float, 3>& a, const std::array<float, 3>& b, float tolerance) {
    return std::abs(a[0] - b[0]) <= tolerance && std::abs(a[1] - b[1]) <= tolerance && std::abs(a[2] - b[2]) <= tolerance;
}
CharacterDraw Draw(std::int32_t ref, std::string object, bool enabled, std::initializer_list<const char*> clips) {
    CharacterDraw d;
    d.actor_reference = ref;
    d.object_name = std::move(object);
    d.class_name = "Hub2.SpikyBush";
    d.enabled = enabled;
    for (const auto* c : clips) d.clips[c].duration = 1.5F;
    d.active_clip = *clips.begin();
    return d;
}
}  // namespace

int main() {
    try {
        CreatureFrame frame;
        frame.start.position_m[0] = 1.5F;
        frame.start.position_m[1] = -.25F;
        frame.start.position_m[2] = 3.0F;
        frame.yaw = .7F;

        // Model matrix: package-axis vertex (0,0,-1) is UE +X (the mesh forward).
        projectile_visuals::ProjectileInstance in;
        in.position = {100, 50, 20};
        in.rotation = projectile_visuals::RotatorFromVector({0, 1, 0});  // facing UE +Y
        in.forward = projectile_visuals::Rotate({1, 0, 0}, in.rotation);
        in.up = projectile_visuals::Rotate({0, 0, 1}, in.rotation);
        const auto m = ProjectileModelMatrix(frame, in, 2.0F);
        const auto origin = frame.ToScene(in.position);
        Check(Near3({m[12], m[13], m[14]}, origin, 1e-4F), "translation is the scene position");
        const std::array<float, 3> forward_world{-m[8], -m[9], -m[10]};
        const auto expected = ScaleVector(ProjectileSceneDirection(frame, {0, 1, 0}), 2.0F);
        Check(Near3(forward_world, expected, 1e-4F), "mesh forward maps to the instance forward");
        const auto up_scene = frame.ToScene({100, 50, 21});
        Check(Near3({m[4] * .5F * kMetersPerUnrealUnit + origin[0], m[5] * .5F * kMetersPerUnrealUnit + origin[1],
                     m[6] * .5F * kMetersPerUnrealUnit + origin[2]},
                    up_scene, 1e-4F),
              "mesh up maps to UE +Z");

        // Mesh variants: bush 60 has a no-thorns draw.
        std::vector<CharacterDraw> draws{Draw(60, "skspikybushmesh", true, {"idle"}),
                                         Draw(MeshVariantReference(60, 0), "HPModels.skspikybushnothornsMesh", false, {"wither"})};
        draws[0].cutscene_offset = {.1F, .2F, .3F};
        draws[0].yaw = 1.25F;
        const auto index = BuildMeshVariantIndex(draws);
        Check(index.original.at(60) == 0 && index.variants.at(60).size() == 1 &&
                  index.variants.at(60)[0].mesh == "hpmodels.skspikybushnothornsmesh",
              "variant index");
        const auto census = fx::Census({fx::Actor(60, "Hub2.SpikyBush")});
        ProjectileVisualsRuntime runtime;
        Check(LoadProjectileVisuals(runtime, census, draws), "runtime loads");
        const auto change = runtime.meshes.Replace(60);
        Check(change && ApplyMeshChange(draws, runtime.variants, *change), "swap applies");
        Check(!draws[0].enabled && draws[1].enabled && draws[1].active_clip == "wither" && draws[1].animation_time == 0 &&
                  !draws[1].animation_loop && draws[1].collision_disabled && draws[0].collision_disabled,
              "no-thorns draw shows, withers once, no collision");
        Check(Near3(draws[1].cutscene_offset, {.1F, .2F, .3F}, 0) && draws[1].yaw == 1.25F, "variant keeps placement");
        // Restore on reset draws: wither finished.
        const auto saved = runtime.meshes.Serialize();
        draws[0].enabled = true;
        draws[1].enabled = false;
        draws[0].collision_disabled = false;
        Check(RestoreProjectileVisuals(runtime, saved, draws), "restore replays");
        Check(draws[1].enabled && draws[1].animation_time == 1.5F, "restored wither holds its last frame");
        // Missing variant: flags still apply.
        std::vector<CharacterDraw> lone{Draw(61, "skspikybushmesh", true, {"idle", "wither"})};
        ProjectileVisualsRuntime r2;
        Check(LoadProjectileVisuals(r2, fx::Census({fx::Actor(61, "Hub2.SpikyBush")}), lone), "lone loads");
        Check(!ApplyMeshChange(lone, r2.variants, *r2.meshes.Replace(61)), "missing mesh reported");
        Check(lone[0].enabled && lone[0].active_clip == "wither" && lone[0].collision_disabled, "fallback keeps gameplay flags");

        // Bean arc into a BeanDraw.
        spawn_visuals::Spawner s;
        s.kind = spawn_visuals::SpawnKind::bean;
        s.directional = true;
        s.location = {-846.6F, 6939.9F, 155.9F};
        const auto arc = spawn_visuals::BuildSpawnArc(s, 10, [&](const auto&) { return std::optional<float>(100.0F); });
        BeanDraw bean;
        bean.emission_time = 1;
        bean.source_actor = 11;  // spawned pickups follow their emission path
        const float seconds = ApplySpawnArc(frame, arc, bean);
        Check(seconds == arc.duration && bean.emission_points == 17 && bean.emission_time == 0, "arc applied");
        Check(Near3(bean.emission, frame.ToScene(s.location), 1e-4F) && Near3(bean.position, frame.ToScene(arc.path.back()), 1e-4F),
              "arc endpoints in scene space");
        Check(Near3(BeanWorldPosition(BeanDraw{bean}), bean.emission, 1e-4F), "BeanWorldPosition follows the arc");

        // Floor probe over one flat collision triangle 2 m below the start.
        CollisionTriangle floor_triangle{};
        floor_triangle.vertices = {std::array<float, 3>{-50, -2, -50}, {50, -2, -50}, {0, -2, 50}};
        floor_triangle.normal = {0, 1, 0};
        floor_triangle.minimum = {-50, -2, -50};
        floor_triangle.maximum = {50, -2, 50};
        const std::vector<CollisionTriangle> floor{floor_triangle};
        const auto probe = SceneFloorProbe(frame, floor);
        const auto above = frame.ToUnreal({0, 0, 0});
        const auto z = probe(above);
        Check(z && std::abs(*z - frame.ToUnreal({0, -2, 0})[2]) < .05F, "floor probe returns Unreal Z");

        // Director tick: a bush 150 uu from Harry volleys; spikes become instances.
        creature_sys::CreatureCensus cc;
        creature_sys::SpikyBushConfig bush;
        bush.actor = 70;
        cc.bushes.push_back(bush);
        cc.class_of[70] = "hub2.spikybush";
        creature_sys::CreatureDirector director;
        Check(director.Load(cc), "director loads one bush");
        creature_sys::Context ctx;
        ctx.harry = {150, 0, 40};
        std::vector<CharacterDraw> bush_draws{Draw(70, "skspikybushmesh", true, {"idle"}),
                                              Draw(MeshVariantReference(70, 0), "hpmodels.skspikybushnothornsmesh", false, {"wither"})};
        ProjectileVisualsRuntime r3;
        Check(LoadProjectileVisuals(r3, fx::Census({fx::Actor(70, "Hub2.SpikyBush")}), bush_draws), "r3 loads");
        std::size_t most = 0;
        double clock = 0;
        // Documented order: ApplyCreaturePoses, then TickProjectileVisuals.
        const auto tick = [&] {
            director.Advance(1.0F / 72, ctx);
            const auto effects = director.DrainEffects();
            clock += 1.0 / 72;
            (void)ApplyCreaturePoses(frame, director.Poses(), bush_draws);
            return TickProjectileVisuals(r3, frame, clock, director, bush_draws, effects);
        };
        for (int i = 0; i < 72 * 4; ++i) most = std::max(most, tick());
        Check(most >= 8 && most % 8 == 0, "8 spike instances per director volley");
        Check(std::ranges::any_of(r3.fx, [](const auto& f) { return f.kind == projectile_visuals::FxRequest::Kind::attach_trail; }),
              "trail requests reach the scene");
        Check(!SpikeTrailSprites(frame, r3.spikes).empty() || r3.spikes.instances().empty(), "trail sprites");
        // A bump (Harry inside the bush) kills it: the pose asks for 'wither'.
        ctx.harry = {0, 0, 40};
        for (int i = 0; i < 4; ++i) (void)tick();
        Check(!bush_draws[0].enabled && bush_draws[1].enabled && bush_draws[1].active_clip == "wither", "pose drives the swap");
        // Later poses must not bring the thorned bush back; they reach the variant.
        for (int i = 0; i < 72; ++i) {
            (void)tick();
            Check(!bush_draws[0].enabled && bush_draws[1].enabled, "original stays hidden after the swap");
        }
        Check(Near3(bush_draws[1].cutscene_offset, bush_draws[0].cutscene_offset, 1e-4F) &&
                  bush_draws[1].desired_yaw == bush_draws[0].desired_yaw &&
                  bush_draws[1].collision_disabled == bush_draws[0].collision_disabled,
              "pose redirected onto the variant");
        // A pose that hides the actor hides the variant, not the original.
        auto hidden = director.Poses();
        for (auto& pose : hidden) pose.visible = false;
        (void)ApplyCreaturePoses(frame, hidden, bush_draws);
        RedirectSwappedPoses(r3, frame, hidden, bush_draws);
        Check(!bush_draws[0].enabled && !bush_draws[1].enabled, "invisible pose hides the variant");

        // TriggerChangeActorMesh via actor_trigger.
        auto trigger = fx::Actor(5, "HPBase.TriggerChangeActorMesh");
        trigger.tag = "CrackTheEgg";
        trigger.event = "NorbertEgg";
        hpvr::wand::Hp1ClassDefaultProperty mesh;
        mesh.name = "NewMesh";
        mesh.object_path = {"HPModels", "skNorbertEggShakeCrackedMesh"};
        mesh.object_reference_serialized = true;
        trigger.serialized_properties.push_back(mesh);
        auto egg = fx::Actor(9, "HarryPotter.CutNorbertEggShake");
        egg.tag = "NorbertEgg";
        std::vector<CharacterDraw> egg_draws{Draw(9, "skNorbertEggMesh", true, {"breathe"}),
                                             Draw(MeshVariantReference(9, 1), "hpmodels.sknorberteggshakecrackedmesh", false,
                                                  {"breathe", "break"})};
        ProjectileVisualsRuntime r4;
        Check(LoadProjectileVisuals(r4, fx::Census({trigger, egg}), egg_draws), "r4 loads");
        Check(TriggerProjectileVisuals(r4, 5, 1.0, egg_draws), "trigger handled");
        Check(!egg_draws[0].enabled && egg_draws[1].enabled && egg_draws[1].active_clip == "breathe",
              "egg mesh swapped; AnimToPlay does not reach the target");
        Check(!TriggerProjectileVisuals(r4, 6, 1.0, egg_draws), "unknown actor not handled");
        const std::vector<std::array<float, 2>> pattern{{0, 0}, {1, 0}, {1, 1}};
        const auto placement = projectile_visuals::GestureShapePlacementFor({100, 0, 0}, 40, 20, {0, 0, 0});
        const auto sprites = GestureShapeSprites(frame, pattern, placement, 1.2F, 200, 1);
        Check(sprites.size() == 200, "gesture sprites convert");
        for (const auto& sp : sprites)
            Check(std::abs(sp.center[0] - frame.ToScene({90, 0, 0})[0]) < 1.0F, "gesture sprites sit on the target");
        Check(GestureShapeSprites(frame, pattern, placement, 1.2F, 0, 1).empty(), "ParticlesMax 0 draws nothing");
        std::cout << "PROJECTILE_VISUALS_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "PROJECTILE_VISUALS_SCENE_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
