#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <iostream>
#include <set>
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
    RemChaseRuntime runtime;
    BroomRuntime broom;
    broom.lesson.normal_speed_unreal = 123;
    Check(!LoadRemChaseRuntime(census, start, 0, runtime, broom) && !runtime.loaded,
          "a map without chase roles is rejected");
    Check(broom.lesson.normal_speed_unreal == 123, "a rejected chase leaves the broom runtime untouched");
    Check(IsRemChaseMap(remchase::kRemChaseMapId) && !IsRemChaseMap(2), "only map 9 takes the chase branch");
    Check(!RemChaseCutsceneTrigger(runtime, "GameReferee"), "an unloaded chase consumes no cutscene triggers");
}

// Campaign row 9 is a developer preview wired through the table.
void CampaignRow() {
    const auto* row = FindQuestMap(9);
    Check(row && row->package_path == "Maps/Lev2_RemChase.unr" && QuestLevelStem(row->next_stem) == "lev2_hogfront_3" &&
              row->dobby_index == 13 && row->shipped == kShipFullCampaign, "row 9 is Lev2_RemChase, exits to Lev2_HogFront_3");
    Check(IsRemembrallChase(9) && IsDeveloperPreviewMap(9) == !kShipFullCampaign && HasDeveloperPreviewRules(9) && UsesSharedLevelExit(9) && AutosavesOnArrival(9),
          "row 9 flags: chase runtime, developer preview, shared exit, arrival autosave");
    Check(!IsBroomMap(9) && !IsWalkingSpellMap(9) && !HasCharmsScene(9) && !HasCreatureRuntime(9),
          "the chase does not fall into the map-2 broom lesson or walking runtimes");
    for (const auto& map : kQuestMaps) Check(IsRemembrallChase(map.id) == (map.id == 9), "only row 9 is the chase");
    Check(FindQuestMapByStem("lev2_remchase.unr") == row && !DeveloperQuestMapsEnabled() && IsReachableQuestMap(9) == kShipFullCampaign,
          "release flows do not reach map 9");
    SetDeveloperQuestMaps(true);
    bool listed = false;
    for (unsigned i = 0; i < ReachableQuestMapCount(); ++i) listed |= ReachableQuestMapAt(i)->id == 9;
    // Map 10 (Lev2_HogFront_3) is a developer preview in this group, so the chase exit resolves to a
    // reachable row 10 instead of the end notice.
    const auto* exit_row = FindQuestMapByStem(row->next_stem);
    Check(IsReachableQuestMap(9) && listed && exit_row && exit_row->id == 10 && IsReachableQuestMap(10) == (IsDeveloperPreviewMap(10) || kShipFullCampaign),
          "the developer switch lists map 9; its exit resolves to row 10, reachable as a developer preview");
    SetDeveloperQuestMaps(false);
    Check(cache::CookRevision(9) != cache::CookRevision(6), "map 9 has its own cook revision");
    // The chase exits through RequestLevelTravel.
    Check(remchase::kRemChaseMapId == 9, "chase id comes from the campaign table");
}

void Owned(const std::filesystem::path& root) {
    const auto package = root / "Maps/Lev2_RemChase.unr";
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(package);
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned RemChase census");
    const auto starts = hpvr::wand::inspect_hp1_player_starts(package);
    Check(starts.status == hpvr::wand::Hp1ProfileStatus::ok && starts.player_starts.size() == 1, "owned PlayerStart");
    hpvr_hp1_player_start_report start{};
    const auto& authored = starts.player_starts.front();
    // Package metres (y, z, -x), as the scene stores PlayerStart.
    start.position_m[0] = authored.location_unreal.y * kMetersPerUnrealUnit;
    start.position_m[1] = authored.location_unreal.z * kMetersPerUnrealUnit;
    start.position_m[2] = -authored.location_unreal.x * kMetersPerUnrealUnit;
    const float yaw = 1.0F;
    RemChaseRuntime runtime;
    BroomRuntime broom;
    Check(LoadRemChaseRuntime(census, start, yaw, runtime, broom) && runtime.loaded, "owned chase runtime loads");
    Check(broom.lesson.valid && broom.lesson.player_reference == runtime.metadata.player_reference &&
          broom.lesson.scenes_by_tag.at("intro") == runtime.metadata.intro_scene &&
          broom.lesson.scenes_by_tag.at("win") == runtime.metadata.win_scene,
          "the broom lesson view carries the chase roles and scene tags");
    Check(broom.lesson.normal_speed_unreal == 400 && broom.lesson.boost_speed_unreal == 800,
          "BroomHarry flight speeds feed the shared broom flight");
    // The frame must agree with the scene's own actor placement.
    for (const auto& actor : census.actors) {
        if (actor.actor_reference != runtime.metadata.draco_reference) continue;
        const auto scene = ActorLocalPosition(actor, start, yaw);
        const auto mine = runtime.frame.ToScene(runtime.metadata.draco_location);
        Check(std::abs(scene[0] - mine[0]) < 1e-3F && std::abs(scene[1] - mine[1]) < 1e-3F &&
              std::abs(scene[2] - mine[2]) < 1e-3F, "the chase frame matches ActorLocalPosition");
    }
    ChallengeRuntime challenge;
    Check(LoadChallengeMetadata(census, start, yaw, challenge, 2), "both chase cutscenes and the map events load");
    Check(challenge.scenes.contains(runtime.metadata.intro_scene) && challenge.scenes.contains(runtime.metadata.win_scene),
          "the Intro and Win cutscenes are playable through the challenge scene table");
    Check(RemChaseCutsceneTrigger(runtime, "GameReferee") && runtime.chase.phase == remchase::Phase::Intro2,
          "the intro's first GameReferee trigger reaches the chase");
    Check(!RemChaseCutsceneTrigger(runtime, "ChaseMusic"), "music triggers fall through to the map event graph");
    // The shared world pass feeds QuestScene::IsLoaded's common tail: the
    // map-9 branch exempts script triggers only because this map has none.
    WorldMetadata world;
    Check(LoadWorldMetadata(root, package, start, yaw, &world), "owned RemChase world metadata loads");
    Check(world.intro_cutscene.available, "the shared intro slot (CutScene0, Intro) is available");
    Check(!world.lights.empty(), "authored lights are present");
    Check(world.triggers.empty(), "Lev2_RemChase has no Event-bearing trigger volumes (IsLoaded exemption)");
    std::cout << "OWNED_REMCHASE_WORLD lights=" << world.lights.size() << " triggers=" << world.triggers.size()
              << " actors=" << world.actor_count << std::endl;
    // kMapAuthoredAmbientLoops: all five AmbientSounds (3x AMB_outside1, 2x AMB_cave_nl) are
    // positional emitters on two loops, not just the one nearest PlayerStart.
    Check(PlaysAuthoredAmbientLoops(9) && world.ambient_loop_emitters.size() == 5, "five authored ambient emitters");
    std::set<std::size_t> loops;
    for (const auto& e : world.ambient_loop_emitters) { loops.insert(e.loop); Check(e.radius > 0, "emitter radius"); }
    Check(loops.size() == 2 && !loops.contains(0) && world.ambient_loops.size() == 2 && world.ambient_loops.size() < 3 /*QuestAudio::kMaximumAmbientLoops*/,
          "MPEG-only outside + cave loops (extra slots 1, 2)");
    // ThrownRemembrall / Bludger meshes and their HPParticle effects.
    std::vector<GpuVertex> vertices(3);
    std::vector<std::uint8_t> pixels;
    std::uint32_t layers = 0;
    RemChaseVisual remembrall, bludger;
    Check(LoadRemChaseVisual(root, kRemembrallMeshName, vertices, pixels, layers, remembrall) && remembrall.first == 3 &&
              remembrall.count > 0, "HProps.RememberallMesh loads");
    Check(LoadRemChaseVisual(root, kBludgerMeshName, vertices, pixels, layers, bludger) &&
              bludger.first == remembrall.first + remembrall.count && bludger.first + bludger.count == vertices.size(),
          "HProps.QuidditchBludgerMesh loads after it");
    Check(layers > 0 && pixels.size() == std::size_t(layers) * 256 * 256 * 4, "mesh skins become texture layers");
    for (std::size_t i = 3; i < vertices.size(); ++i)
        Check(std::abs(vertices[i].position[0]) < 2 && std::abs(vertices[i].position[1]) < 2 &&
                  std::abs(vertices[i].position[2]) < 2, "ball meshes are under 2 m from their origin");
    world_fx::World fx;
    runtime.remembrall_mesh = remembrall; runtime.bludger_mesh = bludger;
    RegisterRemChaseFx(fx, root, runtime);
    Check(runtime.explosion_fx && runtime.trail_fx && fx.spawners.contains(kRemChaseExplosionFx) &&
              fx.emitter_by_reference.contains(kRemChaseTrailFx), "Bludger_Explo and Quaffle_FX register");
    Check(!fx.emitters[fx.emitter_by_reference.at(kRemChaseTrailFx)].emitting, "the trail starts off (ThrownRemembrall hidden)");
    Check(world_fx::SpawnBurstAt(fx, kRemChaseExplosionFx, {1, 2, 3}) && fx.bursts.size() == 1 && fx.bursts[0].position[2] == 3,
          "an exploding mine spawns one burst where it was");
    world_fx::SetEmitterEmission(fx, kRemChaseTrailFx, true);
    Check(fx.emitters[fx.emitter_by_reference.at(kRemChaseTrailFx)].emitting, "Trigger Remembrall enables the trail");
    const auto keys = particle_render::WorldTextures(fx);
    Check(!keys.empty(), "the runtime effects feed the particle atlas");
    RemChaseRuntime reloaded = runtime;
    BroomRuntime reloaded_broom;
    Check(LoadRemChaseRuntime(census, start, yaw, reloaded, reloaded_broom) && reloaded.remembrall_mesh.count == remembrall.count &&
              reloaded.bludger_mesh.first == bludger.first && reloaded.explosion_fx && reloaded.trail_fx,
          "LoadRemChaseRuntime keeps the presentation resources");
    // The QuidHud popups come from Pickup.int in VR wording.
    FrontAssets front;
    Check(LoadFrontAssets(root, &front, 9), "map 9 front assets load");
    Check(front.gameplay_popups.size() == 2 && front.gameplay_popups[0].first == "ingame_help_28" &&
              front.gameplay_popups[0].second == "WRONG WAY!" && front.gameplay_popups[1].first == "hit_malfoy_text" &&
              front.gameplay_popups[1].second == "PRESS TRIGGER TO BUMP MALFOY!", "wrong-way and bump popups");
    // BroomHarry.UpdateBroomSound loops are world-audio voices.
    WorldAudioRuntime world_audio_row9;
    Check(LoadWorldAudio(root, package, census, start, yaw, world_audio_row9, 9) && world_audio_row9.runtime_loops.contains("flying_broom_loop") &&
              world_audio_row9.runtime_loops.contains("broomlp_nl3") && world_audio_row9.static_emitters.size() == 5,
          "row 9: the broom pair and all five AmbientSounds are positional loops");
    AddBroomLoops(world_audio_row9, {0, 0, 0}, {8, 0, 0}, 400, 800);
    UpdateWorldAmbient(world_audio_row9, {}, {0, 0, 0});
    Check(std::ranges::any_of(world_audio_row9.voices, [&](const auto& v) {
        return v.sound == world_audio_row9.runtime_loops.at("flying_broom_loop") && std::abs(v.gain - .6F) < 1e-3F && std::abs(v.pitch - 1.7F) < 1e-3F; }),
          "400 UU/s: Flying_Broom_Loop at volume 0.6, pitch 1.7");
    QuestFrontEnd layout; layout.assets = front;
    Check(layout.PopupQuads(front.gameplay_popups[1].second).size() == 2 * 25, "popup bake: shadow + glyph per printable char");
    std::cout << "OWNED_REMCHASE_PRESENTATION remembrall_vertices=" << remembrall.count << " bludger_vertices=" << bludger.count
              << " layers=" << layers << " fx_textures=" << keys.size() << '\n';
    std::cout << "OWNED_REMCHASE_SCENE=PASS scenes=" << challenge.scenes.size() << '\n';
}
} // namespace

// A won chase saves "REMCHASE_WORLD 1 WON <next stem>"; a LOAD of it resumes at the exit, never the chase.
void WonSave() {
    Check(RemChaseWonStem("REMCHASE_WORLD 1 WON lev2_hogfront_3") == "lev2_hogfront_3", "the won save names the exit");
    Check(RemChaseWonStem("REMCHASE_WORLD 1").empty() && RemChaseWonStem("").empty(), "a map-start save is not a win");
    Check(RemChaseWonStem("REMCHASE_WORLD 1 WON ").empty() && RemChaseWonStem("REMCHASE_WORLD 1 WON ../x").empty() &&
              RemChaseWonStem("REMCHASE_WORLD 1 WON Lev2 x").empty(), "a damaged won save is rejected");
    Check(FindQuestMap(remchase::kRemChaseMapId) && FindQuestMap(remchase::kRemChaseMapId)->next_stem == "lev2_hogfront_3",
          "row 9 exits to Lev2_HogFront_3 (the Win cutscene ChangeLevel)");
}

int main(int argc, char** argv) {
    try {
        if (argc > 2) throw std::runtime_error("usage: hpvr_quest_remchase_scene_tests [owned-game-root]");
        Rejection();
        CampaignRow();
        WonSave();
        if (argc == 2) Owned(argv[1]);
        std::cout << "REMCHASE_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "REMCHASE_SCENE_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
