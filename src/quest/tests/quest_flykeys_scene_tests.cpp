#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

namespace {
std::size_t checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}

void Rejection() {
    hpvr::wand::Hp1ActorVisualCensus census;
    census.status = hpvr::wand::Hp1ProfileStatus::ok;
    hpvr_hp1_player_start_report start{};
    FlyKeysRuntime runtime;
    BroomRuntime broom;
    broom.lesson.normal_speed_unreal = 123;
    Check(!LoadFlyKeysRuntime(census, start, 0, runtime, broom) && !runtime.loaded,
          "a map without flying-keys roles is rejected");
    Check(broom.lesson.normal_speed_unreal == 123, "a rejected map leaves the broom runtime untouched");
    Check(IsFlyKeysMap(flykeys::kFlyKeysMapId) && !IsFlyKeysMap(2) && !IsFlyKeysMap(remchase::kRemChaseMapId),
          "only map 26 takes the flying-keys branch");
    Check(!IsRemChaseMap(flykeys::kFlyKeysMapId), "the chase branch does not take map 26");
    Check(!FlyKeysCutsceneTrigger(runtime, "GameReferee"), "an unloaded map consumes no cutscene triggers");
}

// Retail presentation on owned data: the pawns' ParticleTrail emitters,
// the authored world audio (exit doors, torch_01), the KeyBar HUD art and the
// cutscene fades.
void OwnedPresentation(const std::filesystem::path& root, const std::filesystem::path& package,
                       const hpvr::wand::Hp1ActorVisualCensus& census, const hpvr_hp1_player_start_report& start,
                       float yaw, const FlyKeysRuntime& runtime, const ChallengeRuntime& challenge) {
    const auto& m = runtime.metadata;
    world_fx::World world;
    LoadSceneWorldFx(world, root, census, start, yaw);
    const auto placed = world.emitters.size();
    Check(AppendFlyKeysTrails(world, root, census, start, yaw) == m.angry_keys.size() + 1,
          "one ParticleTrail emitter per AngryKey plus the FlyingKey");
    Check(world.emitters.size() == placed + m.angry_keys.size() + 1, "trails join the world effects");
    Check(AppendFlyKeysTrails(world, root, census, start, yaw) == 0, "trails are appended once");
    std::size_t badkeys = 0;
    for (const auto& a : m.angry_keys) {
        const auto found = world.emitter_by_reference.find(a.reference);
        Check(found != world.emitter_by_reference.end(), "each AngryKey has its trail emitter");
        const auto& e = world.emitters[found->second];
        Check(e.class_name == "hpparticle.badkeys" && e.params.texture.find("angrykeys_a00") != std::string::npos,
              "AngryKey trail is the badkeys flipbook (AngryKeys_A00)");
        const auto scene = runtime.frame.ToScene(a.location);
        Check(std::abs(scene[0] - e.position[0]) < 1e-3F && std::abs(scene[1] - e.position[1]) < 1e-3F &&
                  std::abs(scene[2] - e.position[2]) < 1e-3F,
              "the world-fx frame matches the flying-keys frame (SetEmitterPosition is exact)");
        badkeys += e.params.emit;
    }
    Check(badkeys == m.angry_keys.size(), "badkeys emit from level start (QuidditchPawn.Show)");
    const auto key = world.emitter_by_reference.find(m.key_reference);
    Check(key != world.emitter_by_reference.end() && world.emitters[key->second].class_name == "hpparticle.snitch_fx",
          "the FlyingKey carries Snitch_FX");
    world.draw_enabled = world_fx::DrawEnabledForMap(flykeys::kFlyKeysMapId);
    Check(world.draw_enabled, "map 26 draws world effects");
    world_fx::Advance(world, 2);
    std::vector<ambient::Particle> particles(world_fx::ParticleCapacity(world));
    const auto& first = world.emitters[world.emitter_by_reference.at(m.angry_keys.front().reference)];
    const auto drawn = world_fx::BuildParticles(world, first.position, particles.data(), particles.size());
    std::size_t near = 0;
    for (std::size_t i = 0; i < drawn; ++i) {
        const auto& p = particles[i].position;
        near += std::hypot(p[0] - first.position[0], p[1] - first.position[1], p[2] - first.position[2]) < 4.0F;
    }
    Check(near > 0, "the badkeys swarm draws sprites around its AngryKey");
    WorldAudioRuntime audio;
    Check(LoadWorldAudio(root, package, census, start, yaw, audio) && audio.enabled, "owned world audio loads on map 26");
    std::size_t torches = 0;
    for (const auto& e : audio.static_emitters)
        for (const auto& a : census.actors)
            if (a.actor_reference == e.actor_reference && AsciiFold(a.qualified_class_name) == "hpparticle.torchfire02") ++torches;
    Check(torches == 8, "the 8 exit-corridor TorchFire02 play Hub1_sfx.torch_01");
    const auto banked = [&](std::string_view name) {
        return std::ranges::any_of(audio.event_clips, [&](const auto& c) { return c.first.find(name) != std::string::npos; });
    };
    Check(banked("stone_bridge_pivot"), "Exitdoors open/close sound stone_bridge_pivot is banked");
    Check(banked("door_locked_metal"), "Exitdoors opened sound door_locked_metal is banked");
    for (const auto ref : m.exit_doors) Check(audio.movers.Find(ref) != nullptr, "both exit doors are tracked movers");
    FrontAssets front;
    Check(LoadFrontAssets(root, &front, flykeys::kFlyKeysMapId) && front.has_key_bar, "owned KeyBar and TimerBarEmpty art");
    QuestFrontEnd layout;
    layout.assets = std::move(front);
    const auto empty = layout.KeyBarQuads(0), full = layout.KeyBarQuads(100), half = layout.KeyBarQuads(50);
    Check(empty.size() == 2 && full.size() == 1 && half.size() == 2, "KeyBar under the TimerBarEmpty overlay");
    Check(empty[0].texture == layout.assets.key_bar && empty[1].texture == layout.assets.key_bar_empty &&
              std::abs(empty[1].x - (8 + 97)) < 1e-3F && std::abs(half[1].x - (8 + 176.5F)) < 1e-3F &&
              std::abs(half[1].x + half[1].w - (8 + 256)) < 1e-3F,
          "the empty overlay starts at 97 + f*159 and ends at the bar's edge");
    // BroomHud.DrawHoopBar Oy = SizeY-156 (324 on 640x480), not the boss bars' SizeY-128-36 (316).
    Check(std::abs(empty[0].y - 324) < 1e-3F && std::abs(empty[1].y - 324) < 1e-3F && std::abs(full[0].y - 324) < 1e-3F,
          "DrawHoopBar sits at SizeY-156 (324)");
    FrontAssets other;
    Check(LoadFrontAssets(root, &other, 0) && !other.has_key_bar, "no other map loads the KeyBar art");
    // The fades the scene runs: CutScene0 `fadein 1.0`, CutScene4 `Fadeout 6.0`.
    const auto has = [&](std::int32_t scene, std::string_view op, std::string_view argument) {
        for (const auto& track : challenge.scenes.at(scene).tracks)
            for (const auto& line : track.commands) {
                const auto split = line.find(' ');
                if (AsciiFold(line.substr(0, split)) == op && split != std::string::npos &&
                    line.substr(split + 1).find(argument) != std::string::npos) return true;
            }
        return false;
    };
    Check(has(m.intro_scene, "fadein", "1.0"), "CutScene0 fades in over 1 s");
    Check(has(m.win_scene, "fadeout", "6.0"), "CutScene4 fades out over 6 s before ChangeLevel");
    std::cout << "OWNED_FLYKEYS_PRESENTATION=PASS trails=" << m.angry_keys.size() + 1 << " sprites=" << drawn
              << " torch_loops=" << torches << " event_clips=" << audio.event_clips.size() << '\n';
}

void Owned(const std::filesystem::path& root) {
    const auto package = root / "Maps/Lev5_FlyKeys.unr";
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(package);
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned FlyKeys census");
    const auto starts = hpvr::wand::inspect_hp1_player_starts(package);
    Check(starts.status == hpvr::wand::Hp1ProfileStatus::ok && starts.player_starts.size() == 1, "owned PlayerStart");
    hpvr_hp1_player_start_report start{};
    const auto& authored = starts.player_starts.front();
    start.position_m[0] = authored.location_unreal.y * kMetersPerUnrealUnit;
    start.position_m[1] = authored.location_unreal.z * kMetersPerUnrealUnit;
    start.position_m[2] = -authored.location_unreal.x * kMetersPerUnrealUnit;
    const float yaw = 1.0F;
    FlyKeysRuntime runtime;
    BroomRuntime broom;
    Check(LoadFlyKeysRuntime(census, start, yaw, runtime, broom) && runtime.loaded, "owned flying-keys runtime loads");
    const auto& m = runtime.metadata;
    Check(broom.lesson.valid && broom.lesson.player_reference == m.player_reference &&
              broom.lesson.scenes_by_tag.at("intro") == m.intro_scene &&
              broom.lesson.scenes_by_tag.at("fail") == m.fail_scene &&
              broom.lesson.scenes_by_tag.at("win") == m.win_scene,
          "the broom lesson view carries the roles and the three scene tags");
    Check(broom.lesson.normal_speed_unreal == 400 && broom.lesson.boost_speed_unreal == 800,
          "BroomHarry flight speeds feed the shared broom flight");
    for (const auto& actor : census.actors) {
        if (actor.actor_reference != m.key_reference) continue;
        const auto scene = ActorLocalPosition(actor, start, yaw);
        const auto mine = runtime.frame.ToScene(m.key_location);
        Check(std::abs(scene[0] - mine[0]) < 1e-3F && std::abs(scene[1] - mine[1]) < 1e-3F &&
                  std::abs(scene[2] - mine[2]) < 1e-3F,
              "the flying-keys frame matches ActorLocalPosition");
    }
    ChallengeRuntime challenge;
    Check(LoadChallengeMetadata(census, start, yaw, challenge, 3), "the three cutscenes and the map events load");
    Check(challenge.scenes.contains(m.intro_scene) && challenge.scenes.contains(m.fail_scene) &&
              challenge.scenes.contains(m.win_scene),
          "Intro, Fail and Win are playable through the challenge scene table");
    // The map-event graph must turn the cutscene triggers into mover and music effects.
    auto& graph = challenge.graph;
    Check(graph.healthy(), "owned map-event graph is healthy");
    Check(graph.Dispatch("exitdoors"), "ExitDoors dispatches");
    std::size_t door_effects = 0;
    for (unsigned pass = 0; pass < 4; ++pass) {
        (void)graph.Advance(.1F);
        for (const auto& effect : graph.DrainEffects())
            if (effect.kind == MapEventKind::mover_trigger &&
                std::ranges::find(m.exit_doors, effect.actor_reference) != m.exit_doors.end())
                ++door_effects;
    }
    Check(door_effects == 2, "Trigger ExitDoors toggles both exit door movers (door unlock)");
    Check(graph.Dispatch("cammover"), "CamMover dispatches");
    bool crane = false;
    for (unsigned pass = 0; pass < 4; ++pass) {
        (void)graph.Advance(.1F);
        for (const auto& effect : graph.DrainEffects())
            crane |= effect.kind == MapEventKind::mover_trigger && effect.actor_reference == m.camera_crane;
    }
    Check(crane, "Trigger CamMover starts the camera crane mover");
    Check(graph.Dispatch("startmusic"), "StartMusic dispatches");
    bool music = false;
    for (unsigned pass = 0; pass < 4; ++pass) {
        (void)graph.Advance(.1F);
        for (const auto& effect : graph.DrainEffects()) music |= effect.kind == MapEventKind::music && effect.enabled;
    }
    Check(music, "StartMusic selects the flying-key music");
    Check(FlyKeysCutsceneTrigger(runtime, "GameReferee") && runtime.game.phase == flykeys::Phase::Play,
          "the intro's GameReferee trigger starts GamePlay");
    Check(!FlyKeysCutsceneTrigger(runtime, "ExitDoors") && runtime.game.doors_unlocked,
          "ExitDoors is observed and falls through to the map-event graph");
    Check(!FlyKeysCutsceneTrigger(runtime, "StartMusic"), "music triggers fall through to the map-event graph");
    WorldMetadata world;
    Check(LoadWorldMetadata(root, package, start, yaw, &world), "owned FlyKeys world metadata loads");
    Check(world.intro_cutscene.available, "the shared intro slot (CutScene0, Intro) is available");
    Check(!world.lights.empty(), "authored lights are present");
    Check(world.triggers.empty(), "Lev5_FlyKeys has no Event-bearing trigger volumes (IsLoaded exemption)");
    std::cout << "OWNED_FLYKEYS_WORLD lights=" << world.lights.size() << " triggers=" << world.triggers.size()
              << " actors=" << world.actor_count << std::endl;
    OwnedPresentation(root, package, census, start, yaw, runtime, challenge);
    {   // SkyZoneInfo probe: does the broom-sky restore accept the tower?
        auto sky_scene = hpvr::wand::build_hp1_textured_bsp_scene(root, package, kMetersPerUnrealUnit, kMaximumTriangles);
        const bool sky = RestoreBroomSky(package, hpvr::wand::load_hp1_bsp_topology(package), census, sky_scene);
        std::size_t backdrop = 0;
        for (const auto& v : sky_scene.vertices) backdrop += (v.polygon_flags & 128U) != 0;
        Check(backdrop == 0 && !sky, "the tower has no PF_FakeBackdrop surface: the SkyZoneInfos never show, no sky restore");
        std::cout << "OWNED_FLYKEYS_SKY restore=" << sky << " backdrop_vertices=" << backdrop << '\n';
    }
    std::cout << "OWNED_FLYKEYS_SCENE=PASS scenes=" << challenge.scenes.size() << '\n';
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 2) throw std::runtime_error("usage: hpvr_quest_flykeys_scene_tests [owned-game-root]");
        Rejection();
        if (argc == 2) Owned(argv[1]);
        std::cout << "FLYKEYS_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FLYKEYS_SCENE_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
