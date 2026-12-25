// Compiles the Android map-7 scene adapter against the real scene types
// (CPU-only build of quest_scene.cpp) and exercises it on a synthetic level.
#define HPVR_QUEST_CPU_ONLY
#include "hpvr/quest_inc_b.h"
#include "hpvr/quest_inc_b_spiky_bush.h"
#include "hpvr/quest_inc_b_tentacula.h"
#include "hpvr/quest_trigger_repeat.h"
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
namespace hpvr::quest {
namespace {
#include "../../../android/app/src/main/cpp/quest_inc_b_scene.inl"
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
}  // namespace

int main() {
    try {
        hpvr_hp1_player_start_report start{};
        start.position_m[0] = 1.5F; start.position_m[1] = 0.2F; start.position_m[2] = -3;
        const float yaw = 0.7F;
        const std::array<float, 3> u{-847.2F, 5945.4F, 74.1F};
        const auto local = IncBUnrealToLocal(u, start, yaw);
        auto actor = fx::Actor(1, "x", u);
        const auto reference = ActorLocalPosition(actor, start, yaw);
        Check(std::abs(local[0] - reference[0]) < 1e-4F && std::abs(local[2] - reference[2]) < 1e-4F, "matches ActorLocalPosition");
        const auto back = IncBLocalToUnreal(local, start, yaw);
        Check(std::abs(back[0] - u[0]) < 0.05F && std::abs(back[1] - u[1]) < 0.05F && std::abs(back[2] - u[2]) < 0.05F,
              "local <-> Unreal round trip");

        auto root = fx::Actor(10, "Hog2.VenomousTent1", {0, 0, 0});
        fx::Name(root, "VT_1_2_LinkName", "Sam");
        auto head = fx::Actor(11, "Hog2.VenomousTent2", {200, 0, 0});
        fx::Name(head, "VT_1_2_LinkName", "Sam");
        fx::Byte(head, "eVTType", 1);
        auto bush = fx::Actor(20, "Hub2.SpikyBush", {0, 1000, 0});
        auto relay = fx::Actor(30, "Engine.ParticleTrigger");
        relay.tag = "killspout1";
        fx::Name(relay, "OutEvents", "spout1off", -1);
        auto spout = fx::Actor(31, "Engine.ParticleFX");
        spout.tag = "spout1off";
        const auto census = fx::Census({root, head, bush, relay, spout});
        std::vector<CharacterDraw> cast(2);
        cast[0].actor_reference = 11; cast[0].base_yaw = 0.25F;
        for (const auto* clip : {"idle", "attack", "stun", "stunned", "wakeup"}) cast[0].clips[clip].duration = 0.4F;
        cast[1].actor_reference = 20;
        for (const auto* clip : {"idle", "wither"}) cast[1].clips[clip].duration = 0.6F;
        hpvr_hp1_player_start_report origin{};
        IncBRuntime s;
        Check(LoadIncBMetadata(census, origin, 0, cast, s), "adapter loads synthetic map");
        Check(s.plants.Find(11)->clips.stun == 0.4F && s.bushes.Find(20)->idle_duration == 0.6F, "clip durations from the cast");
        MapEventGraph graph;
        Check(graph.Load(census), "graph loads");
        const std::vector<CollisionTriangle> open;
        const auto far = IncBUnrealToLocal({0, -3000, 0}, origin, 0);
        IncBStep step;
        Check(!IncBSpellHit(s, 11, false, far, graph, step), "Flipendo does not affect a Tentacula");
        Check(IncBSpellHit(s, 10, true, far, graph, step) && s.plants.Find(11)->phase == tentacula::Phase::stun_down, "Incendio on the body stuns the head");
        for (unsigned i = 0; i < 9; ++i) (void)AdvanceIncB(s, cast, graph, open, far, 1 / 90.F, false, true);
        Check(cast[0].active_clip == "stun", "stun pose applied to the cast");
        Check(IncBSpellHit(s, 20, false, far, graph, step) && !s.bushes.Alive(20), "any spell withers a bush");
        Check(IncBBlockers(s).empty() && IncBBumpedBush(s, IncBUnrealToLocal({0, 1000, 0}, origin, 0)) == 0, "withered bush stops blocking");
        // The shared graph path toggles the ParticleFX itself; map 7 leaves that actor_trigger to
        // world_fx.
        Check(graph.Dispatch("killspout1"), "relay dispatch");
        const auto relayed = graph.DrainEffects();
        Check(relayed.size() == 1 && relayed[0].kind == MapEventKind::actor_trigger && relayed[0].actor_reference == 31 &&
              !relayed[0].enabled, "relay toggles the spout through the graph");
        for (const auto& e : relayed) Check(!IncBGraphEffect(s, e), "particle toggle left to world_fx");
        Check(!graph.Find(31)->active, "spout toggled off");
        (void)AdvanceIncB(s, cast, graph, open, far, 1 / 90.F, false, true);
        const auto bank = SaveIncB(s);
        IncBRuntime copy;
        Check(LoadIncBMetadata(census, origin, 0, cast, copy) && RestoreIncB(copy, bank) && SaveIncB(copy) == bank, "map-7 checkpoint round trip");
        Check(!RestoreIncB(copy, bank + " x") && SaveIncB(copy) == bank, "corrupt map-7 checkpoint rejected");
        // Bite: with no scenery, Harry on the large head's mouth sphere after it recovers is bitten.
        IncBRuntime bite;
        Check(LoadIncBMetadata(census, origin, 0, cast, bite), "reload");
        const auto mouth = IncBUnrealToLocal({200 + 110, 0, 25}, origin, 0);
        unsigned damage = 0;
        for (unsigned i = 0; i < 400; ++i) damage += AdvanceIncB(bite, cast, graph, open, mouth, 1 / 90.F, false, true).damage;
        Check(damage > 0, "bite reaches Harry through open space");
        unsigned during_cutscene = 0;
        IncBRuntime calm;
        Check(LoadIncBMetadata(census, origin, 0, cast, calm), "reload");
        for (unsigned i = 0; i < 400; ++i) during_cutscene += AdvanceIncB(calm, cast, graph, open, mouth, 1 / 90.F, true, true).damage;
        Check(during_cutscene == 0, "cutscenes freeze Tentacula attacks");
        // QuestScene::IsLoaded: rows past Hogwarts Grounds are
        // checked by their campaign row, not by the Lev_Tut1 layout.
        Check(GenericWalkingRowMap(6) && GenericWalkingRowMap(7) && !GenericWalkingRowMap(5) && !GenericWalkingRowMap(1) &&
              !GenericWalkingRowMap(0) && !GenericWalkingRowMap(9), "generic rows are the walking maps after map 5");
        Check(GenericWalkingRowLoaded(7, true, 9, 39) && GenericWalkingRowLoaded(6, true, 9, 8), "Inc_A and Inc_B stub layouts load");
        Check(!GenericWalkingRowLoaded(7, false, 9, 39) && !GenericWalkingRowLoaded(7, true, 8, 39) &&
              !GenericWalkingRowLoaded(7, true, 9, 0) && !GenericWalkingRowLoaded(6, true, 9, 39), "broken graph, scenes or plants rejected");
        Check(!GenericWalkingRowLoaded(5, true, 6, 28) && !GenericWalkingRowLoaded(0, true, 0, 0), "shipped maps keep their own checks");
        std::cout << "INC_B_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "INC_B_SCENE_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
