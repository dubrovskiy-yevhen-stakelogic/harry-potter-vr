// Compiles the Android scene adapter against the real scene
// types (HPVR_QUEST_CPU_ONLY) and checks the Unreal <-> scene frame.
#include "hpvr/quest_creature_director.h"
#define HPVR_QUEST_CPU_ONLY
// quest_scene.cpp includes quest_creatures_runtime.inl itself (through quest_creature_scene.inl).
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

int main() {
    try {
        unsigned checks = 0;
        const auto check = [&](bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); };
        CreatureFrame frame;
        frame.start.position_m[0] = 1.5F; frame.start.position_m[1] = -.25F; frame.start.position_m[2] = 3.0F;
        frame.yaw = .7F;
        hpvr::wand::Hp1ActorVisual actor;
        actor.location_unreal = {-2250, -1600, -6};
        const auto scene = ActorLocalPosition(actor, frame.start, frame.yaw);
        const auto back = frame.ToUnreal(scene);
        check(std::abs(back[0] + 2250) < .05F && std::abs(back[1] + 1600) < .05F && std::abs(back[2] + 6) < .05F,
              "scene -> Unreal inverts ActorLocalPosition");
        const auto again = frame.ToScene(back);
        check(std::abs(again[0] - scene[0]) < 1e-3F && std::abs(again[2] - scene[2]) < 1e-3F, "Unreal -> scene matches ActorLocalPosition");
        check(std::abs(frame.DrawYaw(1.0F) - (frame.yaw + kTau * .5F - 1.0F)) < 1e-6F, "draw yaw uses the base_yaw convention");

        CharacterDraw draw;
        draw.actor_reference = 7;
        draw.base_origin = scene;
        draw.clips["hover"].duration = .8F;
        draw.clips["fly"].duration = .5F;
        std::vector<CharacterDraw> draws{draw};
        creature_sys::Pose pose;
        pose.actor = 7; pose.position = {-2250, -1500, -6}; pose.clip = "Fly"; pose.loop = true; pose.collides = false;
        check(ApplyCreaturePoses(frame, {pose}, draws) == 1, "pose reaches its draw");
        check(std::abs(std::hypot(draws[0].cutscene_offset[0], draws[0].cutscene_offset[2]) - 2.0F) < 1e-3F,
              "100 uu move becomes a 2 m cutscene offset");
        check(draws[0].active_clip == "fly" && draws[0].collision_disabled, "folded clip and collision flag applied");
        const auto clips = CreatureClipsFor(draws, "");
        check(clips.Get("hover") == .8F, "owned clip durations feed the controllers");

        std::vector<creature_sys::Effect> effects{
            {creature_sys::EffectKind::DamageHarry, 1, 5, "", {}},
            {creature_sys::EffectKind::DamageHarry, 2, 2, "", {}},
            {creature_sys::EffectKind::Sound, 3, 0, "HPSounds.critters_sfx.DS_Hit_01", {-2250, -1600, -6}},
            {creature_sys::EffectKind::TriggerEvent, 4, 0, "vinesdown", {}},
            {creature_sys::EffectKind::StealBeans, 5, 3, "", {}},
            {creature_sys::EffectKind::BossEncounter, 6, 1, "", {}}};
        const auto actions = TranslateCreatureEffects(frame, effects);
        check(actions.damage == 7 && actions.sounds.size() == 1 && actions.sounds[0].first == "DS_Hit_01", "effects reduce to scene actions");
        check(actions.events == std::vector<std::string>{"vinesdown"} && actions.beans_stolen == 3 && actions.boss_encounter == 1,
              "events, bean steal and encounter state");
        const auto pit = TranslateCreatureEffects(frame, {{creature_sys::EffectKind::PitDeath, 9, 80, "ZonePain", {}}});
        check(pit.pit_death && pit.kill && pit.damage == 0, "ZonePain pit death becomes a hidden-Harry challenge death, not damage");
        // SpikyBushNoThorns variant: a bush restored Withered
        // (checkpoint/continue) shows the variant at the end of 'wither'; the
        // thorned original (no 'wither' clip) hides; a live wilt starts the clip.
        {
            CreatureRuntime c; c.frame = frame;
            creature_sys::SpikyBushConfig bush; bush.actor = 41; bush.position = {-2250, -1600, -6};
            c.census.bushes.push_back(bush); c.census.class_of[41] = "hub2.spikybush";
            creature_sys::SpikyBushConfig live = bush; live.actor = 42; live.position = {-2000, -1600, -6};
            c.census.bushes.push_back(live); c.census.class_of[42] = "hub2.spikybush";
            c.clips["hub2.spikybush"].seconds["wither"] = 1.5F;
            check(c.director.Load(c.census, c.seed), "bush census loads");
            std::vector<CharacterDraw> bush_draws;
            for (const std::int32_t actor : {41, 42}) {
                CharacterDraw original; original.actor_reference = actor; original.base_origin = scene; original.enabled = true;
                original.clips["idle"].duration = 1.0F;  // thorned skspikybushMesh: no 'wither'
                CharacterDraw variant; variant.actor_reference = gameplay_visuals::MeshVariantReference(actor, 0);
                variant.base_origin = scene; variant.enabled = false;  // hidden by default
                variant.clips["wither"].duration = 1.5F;
                bush_draws.push_back(original); bush_draws.push_back(variant);
            }
            check(RestoreCreatures(c, {41}), "checkpoint restores bush 41 withered");
            PoseCreatures(c, bush_draws, {});
            const auto& restored = bush_draws[1];
            check(!bush_draws[0].enabled && restored.enabled && restored.collision_disabled,
                  "restored withered bush: original hidden, variant shown, no collision");
            check(restored.active_clip == "wither" && !restored.animation_loop && std::abs(restored.animation_time - 1.5F) < 1e-6F,
                  "restored variant rests on the last frame of 'wither'");
            check(bush_draws[2].enabled && !bush_draws[3].enabled, "armed bush keeps its thorned draw");
            PoseCreatures(c, bush_draws, {});
            check(!bush_draws[0].enabled && bush_draws[1].enabled && bush_draws[2].enabled && !bush_draws[3].enabled,
                  "second pose keeps the pair as it was");
            (void)c.director.ApplySpell(42, creature_sys::Spell::Incendio, MakeCreatureContext(frame, {}, {}, false, 0));
            PoseCreatures(c, bush_draws, {});
            check(!bush_draws[2].enabled && bush_draws[3].enabled && bush_draws[3].animation_time < .1F,
                  "a live wilt swaps to the variant at the start of 'wither'");
            PoseCreatures(c, bush_draws, {42});
            check(bush_draws[3].enabled && !bush_draws[2].enabled, "a scripted (cutscene-held) bush keeps its variant");
        }
        // Map 9 mesh pools (PresentGameplayMeshes): each lying mine
        // keeps its QuidditchBludgerMesh slot, the thrown Remembrall shows its
        // mesh, the rest of the pool stays hidden and never collides.
        {
            GameplayVisualsRuntime r;
            const auto& pools = gameplay_visuals::kGameplayMeshes;
            constexpr std::int32_t anchor = 77;
            std::vector<CharacterDraw> draws(1);
            draws[0].actor_reference = 5;  // Draco
            for (const auto& pool : pools)
                for (unsigned i = 0; i < pool.count; ++i) {
                    const auto ref = gameplay_visuals::MeshVariantReference(anchor, pool.first_slot + i);
                    r.mesh_draws.push_back({&pool, anchor, ref});
                    CharacterDraw d; d.actor_reference = ref; d.enabled = true;  // RestartRemChase re-enabled it
                    d.base_origin = {1, 2, 3}; d.visual_minimum = {.8F, 2, 2.8F}; d.visual_maximum = {1.2F, 2.4F, 3.2F};
                    draws.push_back(d);
                }
            r.mine_slots.assign(pools[1].count, 0);
            RemChaseRuntime rc; rc.frame.origin_m = {0, 0, 0}; rc.frame.yaw = 0;
            rc.chase.mines.push_back({{100, 200, 50}, 20});
            rc.chase.mines.push_back({{-300, 0, 25}, 20});
            bool remembrall = true;
            auto meshed = PresentGameplayMeshes(r, draws, rc, &remembrall);
            check(meshed.size() == 2 && meshed[0] && meshed[1] && !remembrall, "two mines get bludger meshes, no Remembrall yet");
            check(!draws[1].enabled && draws[2].enabled && draws[3].enabled && !draws[4].enabled && draws[0].enabled,
                  "Remembrall and unused bludger draws hidden, Draco untouched");
            const auto centre = [](const CharacterDraw& d) {
                std::array<float, 3> c{};
                for (unsigned a = 0; a < 3; ++a) c[a] = (d.visual_minimum[a] + d.visual_maximum[a]) * .5F + d.cutscene_offset[a];
                return c;
            };
            const auto first = rc.frame.ToScene(rc.chase.mines[0].location);
            check(std::abs(centre(draws[2])[0] - first[0]) < 1e-4F && std::abs(centre(draws[2])[1] - first[1]) < 1e-4F &&
                  std::abs(centre(draws[2])[2] - first[2]) < 1e-4F && draws[2].collision_disabled, "the mesh is centred on its mine");
            rc.chase.mines.erase(rc.chase.mines.begin());
            rc.chase.mines.push_back({{0, 0, 0}, 20});
            rc.chase.remembrall_visible = true; rc.chase.remembrall_location = {10, 10, 10};
            meshed = PresentGameplayMeshes(r, draws, rc, &remembrall);
            check(meshed[0] && meshed[1] && remembrall && draws[1].enabled, "Remembrall shown while it flies");
            const auto second = rc.frame.ToScene(rc.chase.mines[0].location);
            check(draws[3].enabled && std::abs(centre(draws[3])[0] - second[0]) < 1e-4F, "a surviving mine keeps its slot");
            check(draws[2].enabled && std::abs(centre(draws[2])[2] - rc.frame.ToScene(rc.chase.mines[1].location)[2]) < 1e-4F,
                  "a new mine reuses the freed slot");
            rc.chase.mines.clear(); rc.chase.remembrall_visible = false;
            meshed = PresentGameplayMeshes(r, draws, rc, &remembrall);
            check(meshed.empty() && !remembrall && std::ranges::none_of(draws.begin() + 1, draws.end(), [](const auto& d) { return d.enabled; }),
                  "every pool draw hides when nothing is left");
            draws.resize(1);  // an old cook without the pools: glow fallback
            rc.chase.mines.push_back({{0, 0, 0}, 20});
            meshed = PresentGameplayMeshes(r, draws, rc, &remembrall);
            check(meshed.size() == 1 && !meshed[0], "no cooked pool: the mine keeps the core glow");
        }
        std::cout << "CREATURE_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
