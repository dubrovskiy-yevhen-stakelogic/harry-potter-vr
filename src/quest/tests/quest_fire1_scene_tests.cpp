// Host build of the Lev2_fire1 scene glue (A/quest_fire1_scene.inl,
// included by quest_scene.cpp) against the CPU-only scene runtime, as the
// grounds scene tests do.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace hpvr::quest;
namespace {
unsigned checks = 0;
void Check(bool value, const char* why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}
CollisionTriangle Tri(std::array<float, 3> a, std::array<float, 3> b, std::array<float, 3> c) {
    CollisionTriangle t;
    t.vertices = {a, b, c};
    t.minimum = t.maximum = a;
    for (auto p : t.vertices) for (unsigned i = 0; i < 3; ++i) {
        t.minimum[i] = std::min(t.minimum[i], p[i]);
        t.maximum[i] = std::max(t.maximum[i], p[i]);
    }
    NormalizeVector(CrossVector(SubtractVector(b, a), SubtractVector(c, a)), &t.normal);
    return t;
}
hpvr::wand::Hp1ActorVisual Actor(std::int32_t ref, const char* name, const char* cls, std::array<float, 3> at,
                                 std::vector<hpvr::wand::Hp1ClassDefaultProperty> props = {}) {
    hpvr::wand::Hp1ActorVisual a;
    a.actor_reference = ref;
    a.object_name = name;
    a.qualified_class_name = cls;
    a.location_unreal = {at[0], at[1], at[2]};
    a.serialized_properties = std::move(props);
    return a;
}
hpvr::wand::Hp1ClassDefaultProperty Name(const char* name, const char* value) {
    hpvr::wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.text_value = value;
    p.text_value_serialized = true;
    return p;
}
}  // namespace

int main(int argc, char** argv) {
    try {
        Fire1SceneRuntime s;
        s.origin = {1.5F, -0.4F, 2.0F};
        s.yaw = 0.7F;
        for (const fire1::census::Vec3 u : {fire1::census::Vec3{0, 0, 0}, {5216, -4070, 144}, {-5511, -9110, 30}}) {
            const auto back = Fire1ToUnreal(s, Fire1ToScene(s, u));
            Check(fire1::census::Distance(back, u) < 0.05F, "scene <-> Unreal conversion round trips");
        }
        hpvr::wand::Hp1ActorVisualCensus census;
        census.status = hpvr::wand::Hp1ProfileStatus::ok;
        hpvr::wand::Hp1ClassDefaultProperty route;
        route.name = "aiData";
        route.station_route = hpvr::wand::Hp1StationRoute{};
        route.station_route->destination = "basestation0";
        route.station_route->behavior = 4;
        census.actors = {
            Actor(30, "boulder0", "HarryPotter.boulder", {0, 0, 60}, {Name("stationDestination", "baseStation1")}),
            Actor(31, "baseStation1", "HPBase.baseStation", {-400, 0, 60}, {route}),
            Actor(40, "FireCrab0", "Hog2.FireCrab", {0, 2000, 0}),
        };
        Check(LoadFire1Scene(s, census, {}, {0, 0, 0}, 0), "scene runtime loads");
        // Flat floor at scene y = 0 (Unreal z = 0 with this origin).
        const std::vector<CollisionTriangle> floor{Tri({-50, 0, -50}, {50, 0, 50}, {50, 0, -50}),
                                                   Tri({-50, 0, -50}, {-50, 0, 50}, {50, 0, 50})};
        zones::Query zones;
        const auto probes = Fire1Probes(s, floor, zones);
        const auto height = probes.ground({100, 100, 50});
        Check(height && std::abs(*height) < 0.01F, "ground probe returns the floor in Unreal z");
        Check(probes.ground({100, 100, 50}) == height && !s.floor_cache.empty(), "ground probe caches cells");
        Check(probes.line_of_sight({0, 0, 50}, {0, 300, 50}), "open floor has line of sight");
        Check(!probes.zone_at({0, 0, 0}), "no BSP zones without topology");

        CharacterDraw boulder;
        boulder.actor_reference = 30;
        boulder.class_name = "harrypotter.boulder";
        CharacterDraw crab;
        crab.actor_reference = 40;
        crab.class_name = "hog2.firecrab";
        crab.clips["breath"].duration = 1;
        crab.clips["attack"].duration = .5F;
        std::vector<CharacterDraw> actors{boulder, crab};
        MapEventGraph graph;
        Check(graph.Load(census), "graph loads");
        fire1::Frame frame;
        Check(Fire1Flipendo(s, 30, Fire1ToScene(s, {400, 0, 60}), &frame) && !frame.sounds.empty(), "boulder flipendo routed");
        Check(!Fire1Flipendo(s, 31, {0, 0, 0}, nullptr), "station is not a target");
        const auto harry = Fire1ToScene(s, {3000, -3000, 60});
        for (int i = 0; i < 45; ++i) (void)AdvanceFire1Scene(s, actors, graph, floor, zones, harry, 1 / 90.0F, false);
        const auto expected = SubtractVector(Fire1ToScene(s, s.level.boulders.Find(30)->position), Fire1ToScene(s, {0, 0, 60}));
        Check(std::abs(actors[0].cutscene_offset[0] - expected[0]) < .001F &&
              std::abs(actors[0].cutscene_offset[2] - expected[2]) < .001F && DotVector(expected, expected) > .5F,
              "boulder draw follows the authored roll");
        for (int i = 0; i < 180; ++i) (void)AdvanceFire1Scene(s, actors, graph, floor, zones, harry, 1 / 90.0F, false);
        Check(!actors[0].enabled && actors[0].collision_disabled, "BH_Die hides the boulder draw");
        // Harry walks up to the crab: it wakes and takes its attack clip.
        const auto near_crab = Fire1ToScene(s, {0, 1850, 60});
        bool attacked = false;
        for (int i = 0; i < 300 && !attacked; ++i) {
            (void)AdvanceFire1Scene(s, actors, graph, floor, zones, near_crab, 1 / 90.0F, false);
            attacked = actors[1].active_clip == "attack";
        }
        Check(attacked, "crab draw plays its authored attack clip");
        // FireSeeds and the plant fire are drawn as fire sprites.
        {
            Fire1SceneRuntime f;
            hpvr::wand::Hp1ActorVisualCensus plants;
            plants.status = hpvr::wand::Hp1ProfileStatus::ok;
            hpvr::wand::Hp1ClassDefaultProperty hits;
            hits.name = "iNumberHitsToWilt";
            hits.kind = 2;
            hits.value = {1, 0, 0, 0};
            plants.actors = {Actor(50, "FireSeedPlant8", "HPBase.FireSeedPlant", {0, 0, 40}, {hits})};
            Check(LoadFire1Scene(f, plants, {}, {0, 0, 0}, 0), "plant field loads");
            fire1::Frame hit;
            Check(Fire1Flipendo(f, 50, Fire1ToScene(f, {300, 0, 60}), &hit), "plant takes Flipendo");
            // Every seed carries its own id: its particles follow it, not its slot in the list.
            std::set<std::uint32_t> serials;
            for (const auto& seed : f.level.seeds.seeds()) serials.insert(seed.serial);
            Check(f.level.seeds.seeds().size() == 3 && serials.size() == 3 && !serials.contains(0), "three hot seeds with their own ids");
            std::vector<CharacterDraw> none;
            MapEventGraph empty;
            Check(empty.Load(plants), "empty graph loads");
            const auto far = Fire1ToScene(f, {3000, 3000, 60});
            for (int i = 0; i < 90 * 12; ++i) (void)AdvanceFire1Scene(f, none, empty, floor, zones, far, 1 / 90.0F, false);
            Check(f.level.seeds.seeds().size() == 3, "cooled seeds stay until picked up");
            for (const auto& seed : f.level.seeds.seeds()) Check(!seed.hot(f.level.seeds.tuning()), "a landed seed cools down");
            for (int walk = 0; walk < 6 && !f.level.seeds.seeds().empty(); ++walk) {
                const auto seed = f.level.seeds.seeds().front().position;
                const auto on_seed = Fire1ToScene(f, {seed[0], seed[1], seed[2] + 40});
                for (int i = 0; i < 90; ++i) (void)AdvanceFire1Scene(f, none, empty, floor, zones, on_seed, 1 / 90.0F, false);
            }
            Check(f.level.seeds.seed_count() == 3 && f.level.seeds.seeds().empty(), "picked-up seeds are no longer drawn");
        }
        // owned: Hagrid's EMOTE lines on row 12 are in the frontend voice bank.
        if (argc > 1) {
            FrontAssets assets;
            Check(LoadFrontAssets(argv[1], &assets, fire1::kMapId), "owned map-12 frontend loads");
            for (const char* line : {"hag_010", "hagrid_seeds_11", "124hagrid1", "hag_016", "hag_017"})
                Check(assets.dialogue_aliases.contains(line), "Hagrid EMOTE line is voiced on map 12");
            std::cout << "FIRE1_SCENE_OWNED emote_lines=5\n";
        }
        std::cout << "FIRE1_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FIRE1_SCENE_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
