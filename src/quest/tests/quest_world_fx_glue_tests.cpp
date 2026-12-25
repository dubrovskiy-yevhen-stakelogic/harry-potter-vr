// Host compile + behaviour check of the Android scene glue
// (android/app/src/main/cpp/quest_world_fx.inl) with the scene's helpers stubbed,
// as quest_ambient_effects_tests.cpp does for quest_ambient_restore.inl.
#include "hpvr/hp1_gesture.h"
#include "hpvr/hp1_gesture_c.h"
#include "hpvr/quest_world_fx.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

#define HPVR_LOGI(...) std::printf(__VA_ARGS__), std::printf("\n")

namespace hpvr::quest {
namespace {
namespace wand = hpvr::wand;
constexpr float kMetersPerUnrealUnit = 0.02F;
#include "../../../android/app/src/main/cpp/quest_world_fx.inl"
}  // namespace
}  // namespace hpvr::quest

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
hpvr::wand::Hp1ClassDefaultProperty Text(const char* name, const char* value) {
    hpvr::wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.text_value = value;
    p.text_value_serialized = true;
    return p;
}
}  // namespace

int main(int argc, char** argv) {
    using namespace hpvr::quest;
    try {
        hpvr::wand::Hp1ActorVisualCensus census;
        census.status = hpvr::wand::Hp1ProfileStatus::ok;
        hpvr::wand::Hp1ActorVisual fx;
        fx.actor_reference = 10;
        fx.qualified_class_name = "Engine.ParticleFX";
        fx.tag = "Spout";
        fx.location_serialized = true;
        fx.location_unreal = {100, 200, 50};
        hpvr::wand::Hp1ActorVisual trigger;
        trigger.actor_reference = 11;
        trigger.qualified_class_name = "Engine.ParticleTrigger";
        trigger.tag = "SpoutOff";
        trigger.serialized_properties = {Text("OutEvents", "Spout")};
        census.actors = {fx, trigger};
        MapEventGraph graph;
        Check(graph.Load(census), "graph");
        hpvr_hp1_player_start_report start{};
        start.position_m[0] = 4.0F;  // UE y=200 -> 4 m
        world_fx::World world;
        const std::filesystem::path root = argc == 2 ? std::filesystem::path(argv[1]) : std::filesystem::path{};
        LoadSceneWorldFx(world, root, census, start, 0.0F);
        Check(world.emitters.size() == 1, "one emitter");
        Check(std::fabs(world.emitters[0].position[0]) < 1e-5F && std::fabs(world.emitters[0].position[1] - 1.0F) < 1e-5F &&
                  std::fabs(world.emitters[0].position[2] + 2.0F) < 1e-5F, "scene frame matches ActorLocalPosition");
        Check(graph.Dispatch("SpoutOff"), "toggle");
        (void)graph.DrainEffects();  // scene may miss the effect; the per-frame sync still follows the graph
        world_fx::Advance(world, 0.5F);
        SyncSceneWorldFx(world, graph);
        Check(!world.emitters[0].emitting && world.emitters[0].toggled_at == 0.5, "per-frame sync toggles with fade-out");
    } catch (const std::exception& e) {
        std::cerr << "WORLD_FX_GLUE=FAIL " << e.what() << '\n';
        return 1;
    }
    std::cout << "WORLD_FX_GLUE=PASS\n";
    return 0;
}
