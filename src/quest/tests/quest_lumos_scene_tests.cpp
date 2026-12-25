// scene-side Lumos runtime (A/quest_lumos_scene.inl) and its hooks.
// Synthetic checks always run. With an owned install (argv[1] or
// HPVR_TEST_HP1_DATA_ROOT) the real Lev3_Lumos event graph drives the reveals.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
CharacterDraw Gargoyle(std::int32_t ref) {
    CharacterDraw draw;
    draw.actor_reference = ref;
    draw.class_name = "HarryPotter.gargoyle";
    for (const auto* clip : {"red", "change2green", "green"}) draw.clips[clip] = CharacterClip{0, .8F, 8};
    draw.active_clip = "breathe";
    return draw;
}

void TestProjectile() {
    LumosScene scene;
    SpellProjectile projectile;
    projectile.terminal_distance_m = 10;
    projectile.flying = true;
    BeginLumosProjectile(scene, false, true);
    Check(std::abs(AdvanceLumosProjectile(scene, projectile, .1F, nullptr) - .1F * SpellSpeedMetersPerSecond(projectile.spell)) < 1e-5F,
          "non-Lumos casts keep their own spell speed");
    BeginLumosProjectile(scene, true, true);
    std::int32_t impact = 77;
    float distance = 0;
    for (unsigned i = 0; i < 400 && distance < projectile.terminal_distance_m; ++i)
        distance = projectile.distance_m = AdvanceLumosProjectile(scene, projectile, 1.0F / 60, &impact);
    Check(distance == 10 && impact == 77, "a locked Lumos reaches a 10 m target and keeps it");
    Check(scene.arrival_seconds > 1.5F && scene.arrival_seconds < 3.3F, "170 uu/s plus homing takes about 2 s for 10 m");
    projectile.distance_m = 0;
    projectile.terminal_distance_m = 23;
    BeginLumosProjectile(scene, true, true);
    for (unsigned i = 0; i < 400; ++i) projectile.distance_m = AdvanceLumosProjectile(scene, projectile, 1.0F / 60, &impact);
    Check(impact == 0 && projectile.terminal_distance_m < 21 && projectile.distance_m == projectile.terminal_distance_m,
          "a target beyond the 3.3 s LifeSpan is never hit");
    projectile.flying = true;
    const auto particles = LumosProjectileParticles(scene, projectile);
    Check(!particles.empty() && particles.size() <= lumos::kMaxSpellParticles, "Lumos particles fit the spell buffer");
}

void TestSyntheticReveal() {
    LumosScene scene;
    scene.active = true;
    scene.gargoyles.push_back({2, "reveal", {}, {}});
    lumos::TriggerLight light;light.actor_reference = 3;lumos::BeginLight(light);
    scene.lights.emplace_back("reveal", light);
    scene.flashes.push_back(4);
    scene.delays.push_back({5, 4.5F});
    lumos::ParticleSequence sequence;sequence.actor_reference = 7;sequence.outputs = {{"plat", 1.0F}};
    scene.sequences.emplace_back("reveal", sequence);
    lumos::PlatformParticles platform;platform.actor_reference = 6;platform.tag = "plat";platform.emitting = false;
    scene.platforms.push_back(platform);
    std::vector<CharacterDraw> draws{Gargoyle(2)};
    PoseLumosGargoyle(draws[0], gargoyle::Current({}));
    Check(draws[0].active_clip == "red", "gargoyles start with red eyes");
    MapEventGraph graph;
    Check(!HandleLumosTrigger(scene, 99, draws, graph), "unrelated actors fall through to generic handling");
    for (std::int32_t ref : {2, 3, 4, 7}) Check(HandleLumosTrigger(scene, ref, draws, graph), "reveal receiver handled");
    Check(draws[0].active_clip == "change2green" && !draws[0].animation_loop, "gargoyle plays change2green");
    Check(lumos::FlashTint(scene.flash)[3] > 0, "view flash started");
    Check(DeferLumosMover(scene, 5, true) && LumosMoverWaiting(scene, 5) && !DeferLumosMover(scene, 8, true),
          "only DelayTime movers wait");
    unsigned growls = 0, starts = 0;
    for (unsigned i = 0; i < 100; ++i) {
        const auto step = AdvanceLumosScene(scene, .05F, draws);
        growls += static_cast<unsigned>(step.growls.size());
        starts += static_cast<unsigned>(step.start_movers.size());
    }
    Check(growls == 1 && starts == 1 && !LumosMoverWaiting(scene, 5), "one growl, platform opens once after DelayTime");
    Check(draws[0].active_clip == "green" && draws[0].animation_loop, "gargoyle loops green");
    Check(scene.platforms[0].emitting, "ParticleTrigger switched the shimmer on");
    Check(lumos::LightIntensity(scene.lights[0].second) > .2F, "TriggerLight is lit");
    std::vector<ambient::Emitter> emitters;AppendLumosEmitters(scene, {}, emitters);
    std::vector<GlowEmitter> glows;AppendLumosGlows(scene, glows);
    Check(emitters.size() == 1 && emitters[0].enabled && glows.size() == 1, "render feeds");
    LumosScene inactive;
    std::vector<ambient::Emitter> none;AppendLumosEmitters(inactive, {}, none);
    Check(none.empty() && AdvanceLumosScene(inactive, 1, draws).start_movers.empty() &&
          !HandleLumosTrigger(inactive, 2, draws, graph), "maps without Lumos reveals are untouched");
}

std::int32_t Find(const hpvr::wand::Hp1ActorVisualCensus& census, std::string_view object) {
    for (const auto& a : census.actors) if (AsciiFold(a.object_name) == object) return a.actor_reference;
    return 0;
}

// Mirrors the actor_trigger / mover_trigger hooks in quest_challenge_runtime.inl.
// world_fx sees actor_trigger first and owns
// TriggerLight, TriggeredViewFlash and the ParticleTrigger -> ParticleFX toggles.
struct Driver {
    LumosScene& scene;
    MapEventGraph& graph;
    std::vector<CharacterDraw>& draws;
    world_fx::World* fx = nullptr;
    std::set<std::int32_t> deferred, started_immediately, scenes;
    unsigned handled = 0, fx_handled = 0;
    void Drain() {
        for (unsigned pass = 0; pass < 16; ++pass) {
            const auto effects = graph.DrainEffects();
            if (effects.empty()) return;
            for (const auto& e : effects) {
                if (e.kind == MapEventKind::actor_trigger) SyncLumosPlatform(scene, e.actor_reference, e.enabled);
                if (e.kind == MapEventKind::actor_trigger && fx && world_fx::HandleEffect(*fx, graph, e)) { ++fx_handled; continue; }
                if (e.kind == MapEventKind::actor_trigger && HandleLumosTrigger(scene, e.actor_reference, draws, graph)) ++handled;
                if (e.kind == MapEventKind::mover_trigger) {
                    if (DeferLumosMover(scene, e.actor_reference, true)) deferred.insert(e.actor_reference);
                    else started_immediately.insert(e.actor_reference);
                }
                if (e.kind == MapEventKind::cutscene_start) scenes.insert(e.actor_reference);
            }
        }
    }
    std::set<std::int32_t> Run(float seconds) {
        std::set<std::int32_t> started;
        for (float t = 0; t < seconds; t += .05F) {
            (void)graph.Advance(.05F);
            Drain();
            if (fx) { SyncSceneWorldFx(*fx, graph); world_fx::Advance(*fx, .05F); }
            for (const auto ref : AdvanceLumosScene(scene, .05F, draws).start_movers) started.insert(ref);
        }
        return started;
    }
};

void TestOwnedLumos(const std::filesystem::path& root) {
    const auto map = root / "Maps/Lev3_Lumos.unr";
    if (!std::filesystem::exists(map)) { std::cout << "owned Lev3_Lumos: skipped\n"; return; }
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(map);
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "census");
    ChallengeRuntime challenge;
    hpvr_hp1_player_start_report start{};
    const bool metadata = LoadChallengeMetadata(census, start, 0, challenge, 18);
    std::cout << "Lev3_Lumos challenge metadata scenes=" << challenge.scenes.size() << " ok=" << metadata << '\n';
    unsigned lumos_zones = 0;
    for (const auto& zone : challenge.spatial) lumos_zones += zone.spell && zone.spell_name == "spelllumas";
    Check(lumos_zones == 10, "eVulnerableToSpell=4 spellTriggers become spelllumas zones: " + std::to_string(lumos_zones));
    std::vector<DoorDraw> doors;
    std::vector<GpuVertex> vertices;
    LumosScene scene;
    Check(LoadLumosScene(census, start, 0, doors, vertices, scene) && scene.active, "Lumos scene loads");
    Check(scene.gargoyles.size() == 10 && scene.lights.size() == 10 && scene.flashes.size() == 11 &&
          scene.sequences.size() == 4 && scene.platforms.size() == 15 && scene.platform_movers.size() == 15,
          "reveal receivers and AttachTag movers");
    unsigned off = 0;
    for (const auto& p : scene.platforms) off += !p.emitting;
    std::cout << "platform shimmers initially off=" << off << " delayed movers=" << scene.delays.size() << '\n';
    Check(off >= 1, "some shimmers start with bEmit=False");
    for (const auto& [tag, light] : scene.lights)
        Check(light.change_time == 2 && light.brightness > .85F && light.hue >= 30 && light.hue <= 36 &&
              light.mode == lumos::LightMode::turns_on, "TriggerLight TriggerTurnsOn, ChangeTime 2, warm");
    const auto initial = scene;
    std::vector<CharacterDraw> draws;
    for (const auto& g : scene.gargoyles) draws.push_back(Gargoyle(g.actor_reference));
    auto& graph = challenge.graph;
    world_fx::World fx;
    LoadSceneWorldFx(fx, root, census, start, 0);
    fx.draw_enabled = true;  // Lev3_Lumos is past the shipped maps
    BindLumosPlatformsToWorldFx(scene, fx);
    Check(scene.platform_base.size() == 15, "every LumosPlatform is a world_fx emitter that follows its AttachTag mover");
    Driver driver{scene, graph, draws, &fx};

    // GargoylePlatforms3: spellTrigger5 -> gargoyle4, TL4, TVF2, Mover37 (DelayTime 5), CutScene8.
    const auto trigger5 = Find(census, "spelltrigger5"), mover37 = Find(census, "mover37"), gargoyle4 = Find(census, "gargoyle4");
    Check(trigger5 && mover37 && gargoyle4, "authored actors");
    Check(graph.Spell(trigger5), "Lumos hit fires the once-only spellTrigger");
    driver.Drain();
    Check(driver.handled >= 1 && driver.fx_handled >= 2 && driver.deferred.contains(mover37) && !driver.scenes.empty(),
          "gargoyle (Lumos), light and flash (world_fx), delayed platform and reveal cutscene");
    world_fx::Advance(fx, .05F);  // world_fx FlashFog approaches its target at 10/s
    Check(world_fx::FlashTint(fx)[3] > 0, "warm flash");
    auto started = driver.Run(4.9F);
    Check(!started.contains(mover37), "Mover37 waits its 5 s DelayTime");
    started = driver.Run(.2F);
    Check(started.contains(mover37), "Mover37 rises after 5 s");
    const auto garg = std::ranges::find_if(draws, [&](const auto& d) { return d.actor_reference == gargoyle4; });
    Check(garg != draws.end() && garg->active_clip == "green", "gargoyle4 turned green");
    Check(!graph.Spell(trigger5), "the spellTrigger is once-only");

    // GargoylePlatforms5: Dispatcher7 -> GargoyleLooper5 (0.25 s) -> ParticleTrigger3 -> LumosPlatform12 on.
    const auto trigger8 = Find(census, "spelltrigger8");
    const auto platform12_ref = Find(census, "lumosplatform12");
    const auto fx12 = fx.emitter_by_reference.find(platform12_ref);
    Check(trigger8 && platform12_ref && fx12 != fx.emitter_by_reference.end() && !fx.emitters[fx12->second].emitting,
          "LumosPlatform12 starts dark");
    Check(graph.Spell(trigger8), "GP5 trigger");
    driver.Drain();
    (void)driver.Run(3);
    Check(fx.emitters[fx12->second].emitting, "ParticleTrigger3 switched LumosPlatform12 on");
    // ParticleTrigger is the particle_trigger node: it toggles the LumosPlatform particle node, which
    // world_fx draws (SyncSceneWorldFx).
    const auto* shimmer = graph.Find(platform12_ref);
    Check(shimmer && shimmer->kind == MapEventNodeKind::particle && shimmer->active,
          "ParticleTrigger3 switched LumosPlatform12 on");

    // Save restore rebuilds the revealed state from the graph alone.
    LumosScene restored;
    std::vector<CharacterDraw> fresh;
    for (const auto& g : initial.gargoyles) fresh.push_back(Gargoyle(g.actor_reference));
    RestoreLumosScene(restored, initial, graph, challenge.spatial, fresh, doors);
    unsigned green = 0;
    for (const auto& g : restored.gargoyles) green += g.state.phase == gargoyle::Phase::green;
    world_fx::World restored_fx;
    LoadSceneWorldFx(restored_fx, root, census, start, 0);
    world_fx::SyncFromGraph(restored_fx, graph);
    const auto restored12 = restored_fx.emitter_by_reference.find(platform12_ref);
    Check(green == 2 && restored12 != restored_fx.emitter_by_reference.end() && restored_fx.emitters[restored12->second].emitting,
          "restore: two revealed gargoyles and the switched shimmer");
    unsigned lit = 0;
    for (const auto& [tag, light] : initial.lights) lit += world_fx::LightScale(restored_fx, light.actor_reference) > .99F;
    Check(lit == 2, "restore: two TriggerLights lit: " + std::to_string(lit));
    std::cout << "owned Lev3_Lumos reveal chains: PASS\n";
}

// The platform movers are PF_Invisible on Lev3_Lumos, so the
// world_fx LumosPlatform shimmer is the only visible part of a platform: it must ride
// its AttachTag mover (LoopMover0) instead of staying at its spawn point.
void TestOwnedShimmerFollowsMover(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Lumos.unr");
    LumosScene scene;std::vector<DoorDraw> doors;std::vector<GpuVertex> vertices;
    Check(LoadLumosScene(census, {}, 0, doors, vertices, scene), "Lumos scene for shimmer test");
    world_fx::World world;
    particle_fx::Frame frame;frame.meters_per_unit = kMetersPerUnrealUnit;
    (void)world_fx::Load(world, census, {}, frame);
    const auto loop0 = Find(census, "loopmover0");
    const auto attach = std::ranges::find_if(scene.platform_movers, [&](const auto& m) { return m.second == loop0; });
    Check(loop0 && attach != scene.platform_movers.end(), "LoopMover0 carries a LumosPlatform AttachTag");
    const auto platform = std::ranges::find_if(scene.platforms, [&](const auto& p) { return p.tag == attach->first; });
    Check(platform != scene.platforms.end(), "LoopMover0 shimmer");
    const auto emitter = world.emitter_by_reference.find(platform->actor_reference);
    Check(emitter != world.emitter_by_reference.end(), "world_fx owns the LumosPlatform emitter");
    auto& e = world.emitters[emitter->second];
    const auto spawn = e.position;
    Check(std::abs(spawn[0] - platform->origin[0]) < 1e-3F && std::abs(spawn[1] - platform->origin[1]) < 1e-3F &&
          std::abs(spawn[2] - platform->origin[2]) < 1e-3F, "world_fx and Lumos platform frames agree");
    DoorDraw d;d.challenge = true;d.actor_reference = loop0;d.pivot = platform->origin;
    d.placement.pivot_scene = d.pivot;d.placement.player_yaw = 0;d.placement.meters_per_unit = kMetersPerUnrealUnit;
    SyncLumosPlatformEmitters(world, scene, {d});
    Check(std::abs(e.position[0] - spawn[0]) + std::abs(e.position[1] - spawn[1]) + std::abs(e.position[2] - spawn[2]) < 1e-3F,
          "a resting LoopMover0 leaves the shimmer at its spawn point");
    d.motion.pose.offset_unreal = {0, 0, 200};  // 200 uu up = 4 m
    SyncLumosPlatformEmitters(world, scene, {d});
    const auto expected = SubtractVector(MoverPoint(d, d.pivot), d.pivot);
    Check(std::abs(e.position[1] - spawn[1] - expected[1]) < 1e-3F && std::abs(expected[1] - 4) < 1e-2F &&
          std::abs(e.position[0] - spawn[0]) < 1e-3F && std::abs(e.position[2] - spawn[2]) < 1e-3F,
          "the shimmer moves with LoopMover0");
    std::cout << "owned Lev3_Lumos shimmer follows LoopMover0: PASS\n";
}

// These ME2 strings were written by an old build for Lev2_Inc_A, whose graph already hashed the
// Event-less hog2.doxie1 nodes. Without the `name!="hog2.doxie1"` creature_receiver exclusion in
// quest_map_events.cpp the fingerprint changes and these saves stop restoring.
void TestOwnedEarlyMap6Save(const std::filesystem::path& root) {
    const auto map = root / "Maps/Lev2_Inc_A.unr";
    if (!std::filesystem::exists(map)) { std::cout << "owned Lev2_Inc_A: skipped\n"; return; }
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(map);
    MapEventGraph graph;
    Check(graph.Load(census, UsesRetailDispatcherDelays(6)), "Lev2_Inc_A graph");
    Check(graph.Restore("ME2 11676261585274433232 0 0 0 0"), "an early Lev2_Inc_A fresh save restores");
    Check(graph.Restore("ME2 11676261585274433232 0 1 1886 9 2 0 0 0 1 0 1886 1"),
          "an early Lev2_Inc_A save after Trigger1 restores");
    std::cout << "owned early Lev2_Inc_A event-graph saves: PASS\n";
}

// The strings version 0.1.4.1 wrote on the levels that have an event graph. Players who finished
// that version have a save on Lev_Tut3b, so all three must keep loading.
void TestOwnedRelease014Saves(const std::filesystem::path& root) {
    const struct { unsigned map; const char* state; } saves[]{
        {1, "ME2 10827117949530450544 0 0 1 2.9666666686534882 \"helpwithspellcastingb\" 0"},
        {3, "ME2 18242376190983379593 0 0 0 0"}, {4, "ME2 8416146496492030775 0 0 0 0"}};
    for (const auto& save : saves) {
        MapEventGraph graph;
        Check(graph.Load(hpvr::wand::inspect_hp1_actor_visuals(root / hpvr::quest::FindQuestMap(save.map)->package_path),
                         UsesRetailDispatcherDelays(save.map)), "release 0.1.4 level graph");
        Check(graph.Restore(save.state), "release 0.1.4 save restores");
        Check(!graph.Restore("ME2 1 0 0 0 0"), "a save of another level is refused");
    }
    std::cout << "owned release 0.1.4 event-graph saves: PASS\n";
}

// PEEVES_STUB: touching Trigger2 seals the Peeves arena
// (Dispatcher4 -> Pdoor1 lowers Mover41/42/43/48). Without the tut3Peeves fight only
// the stubbed Peevesdies reopens it; each arena door must toggle twice (shut, open).
void TestOwnedPeevesArena(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Lumos.unr");
    ChallengeRuntime challenge;
    hpvr_hp1_player_start_report start{};
    (void)LoadChallengeMetadata(census, start, 0, challenge, 18);
    std::vector<DoorDraw> doors;std::vector<GpuVertex> vertices;LumosScene scene;
    Check(LoadLumosScene(census, start, 0, doors, vertices, scene) && scene.active, "Lumos scene for Peeves arena");
    const auto initial = scene;
    const auto saved_graph = challenge.graph;
    auto& graph = challenge.graph;
    const auto trigger2 = Find(census, "trigger2"), peeves = Find(census, "tut3peeves2");
    const std::array<std::int32_t, 4> arena{Find(census, "mover41"), Find(census, "mover42"), Find(census, "mover43"), Find(census, "mover48")};
    Check(trigger2 && peeves && std::ranges::all_of(arena, [](auto r) { return r != 0; }), "Peeves arena actors");
    std::map<std::int32_t, unsigned> toggles;
    std::vector<CharacterDraw> draws;
    bool armed = false;
    auto run = [&](float seconds) {
        for (float t = 0; t < seconds; t += .05F) {
            (void)graph.Advance(.05F);
            for (unsigned pass = 0; pass < 16; ++pass) {
                const auto effects = graph.DrainEffects();
                if (effects.empty()) break;
                for (const auto& e : effects) {
                    if (e.kind == MapEventKind::actor_trigger && !HandleLumosTrigger(scene, e.actor_reference, draws, graph) &&
                        !HasReturnBattle(15) && e.enabled)
                        armed |= ArmPeevesStub(scene, graph, e.actor_reference);
                    if (e.kind == MapEventKind::mover_trigger) ++toggles[e.actor_reference];
                }
            }
            (void)AdvancePeevesStub(scene, .05F, graph);
        }
    };
    Check(graph.Touch(trigger2), "Trigger2 (Star10's spot) starts the Peeves encounter");
    run(1);
    Check(armed && scene.peeves_stub_actor == peeves && scene.peeves_stub_remaining > 0, "PeevesEncounter arms the stub");
    // A save taken mid-encounter re-arms the stub from the graph alone.
    {
        MapEventGraph restored = saved_graph;
        Check(restored.Restore(graph.Serialize()), "mid-encounter save restores");
        LumosScene again;std::vector<CharacterDraw> fresh;
        RestoreLumosScene(again, initial, restored, challenge.spatial, fresh, doors);
        Check(again.peeves_stub_actor == peeves && again.peeves_stub_remaining > 0, "restore re-arms PEEVES_STUB");
        LumosScene untouched;
        RestoreLumosScene(untouched, initial, saved_graph, challenge.spatial, fresh, doors);
        Check(untouched.peeves_stub_remaining < 0, "a save before Trigger2 leaves the stub idle");
    }
    run(8);
    for (const auto door : arena)
        Check(toggles[door] == 2, "arena door shut then reopened: ref=" + std::to_string(door) + " toggles=" + std::to_string(toggles[door]));
    const auto* node = graph.Find(peeves);
    Check(node && node->signaled && scene.peeves_stub_remaining < 0, "Peevesdies fired once");
    std::cout << "owned Lev3_Lumos Peeves arena reopens (PEEVES_STUB): PASS\n";
}

// The real arena fight. tut3peeves2 waitforTriggerLumos -> patrol on
// the map-4 peeves::Battle; four Flipendo hits -> dieing -> Peevesdies reopens Pdoor1.
void TestArenaPatrolStart() {
    peeves::Route route{{{0, 0, 0}, {1, 0, 0}}, {{0, 1, 0}}, {{{1, 0, 0}, {2, 0, 0}}}};
    peeves::Battle battle;
    Check(peeves::ActivatePatrol(battle, {0, 0, 0}, route) && battle.motion.phase == peeves::Phase::Patrol &&
          battle.motion.hits_left == peeves::kMaximumHits && !peeves::Vulnerable(battle.motion),
          "waitforTriggerLumos.Trigger goes straight to patrol (no grab)");
    Check(!peeves::ActivatePatrol(battle, {0, 0, 0}, route), "a running fight is not restarted");
    peeves::Timings timings;
    bool taunted = false, bar_on_entrance = false;
    for (unsigned i = 0; i < 400 && !taunted; ++i) {
        bar_on_entrance |= peeves::LumosBossTarget(battle);
        (void)peeves::Advance(battle, route, .05F, timings, {50, 0, 0}, .5F);
        taunted = battle.motion.phase == peeves::Phase::Taunt;
    }
    Check(taunted && battle.entrance_flown, "the entrance leg ends at the station, then Peeves taunts (attackHarry)");
    Check(!bar_on_entrance && peeves::LumosBossTarget(battle), "HPHud enemy bar only once attackHarry sets BossTarget");
    for (unsigned hit = 0; hit < 40 && peeves::Active(battle.motion); ++hit) {
        if (peeves::Vulnerable(battle.motion)) (void)peeves::Hit(battle);
        (void)peeves::Advance(battle, route, .05F, timings, {50, 0, 0}, .5F);
        if (peeves::Active(battle.motion)) Check(peeves::LumosBossTarget(battle), "BossTarget stays set between stations");
    }
}
// Both CHALLENGE_WORLD writers append the arena Peeves bank, then the walker bank, last;
// the reader takes both as optional trailing fields in the same order.
void TestArenaSaveOrder() {
    const auto dir = std::filesystem::path(__FILE__).parent_path() / ".." / ".." / ".." / "android" / "app" / "src" / "main" / "cpp";
    const auto read = [](const std::filesystem::path& path) { std::ifstream in(path, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); };
    const auto scene = read(dir / "quest_scene.cpp"), runtime = read(dir / "quest_challenge_runtime.inl");
    const auto in_order = [](const std::string& text, std::size_t from, const char* a, const char* b, const char* end) {
        const auto x = text.find(a, from), y = text.find(b, from), z = text.find(end, from);
        return x != std::string::npos && y != std::string::npos && z != std::string::npos && x < y && y < z;
    };
    Check(in_order(scene, scene.find("void QuestScene::SaveCheckpoint(bool authored)"), "SaveReturnBattle(state.lumos_peeves)",
                   "SavePreDungeon(state.lumos_patrol)", "saved.world_state=physical.str();"), "authored checkpoint: Peeves then walkers, last");
    Check(in_order(runtime, runtime.find("std::string InitialChallengeWorldSnapshot"), "SaveReturnBattle(dormant)",
                   "SavePreDungeon(walkers)", "return physical.str();"), "level-start snapshot: Peeves then walkers, last");
    Check(in_order(runtime, runtime.find("void QuestScene::RestoreTransferredProgress("), "RestoreReturnBattle(lumos_peeves,battle)",
                   "RestorePreDungeon(lumos_patrol,walkers)", "in>>std::ws;valid=valid&&in.eof();"), "restore reads both, in that order");
}
CharacterDraw ArenaPeevesDraw(const hpvr::wand::Hp1ActorVisualCensus& census, std::int32_t ref) {
    CharacterDraw draw;
    draw.actor_reference = ref;draw.class_name = "Tut3.tut3Peeves";draw.flying = true;draw.enabled = true;
    for (const auto& a : census.actors) if (a.actor_reference == ref) draw.base_origin = ActorLocalPosition(a, {}, 0);
    for (const auto* clip : {"breathe", "grab", "float", "attackfloat", "scheming", "look", "throwobject1", "throwobject2", "hit"})
        draw.clips[clip] = CharacterClip{0, .9F, 8};
    draw.collision_radius = .4F;draw.collision_min_y = draw.base_origin[1] - .5F;draw.collision_max_y = draw.base_origin[1] + .5F;
    return draw;
}
void TestOwnedArenaBattle(const std::filesystem::path& root) {
    const auto map = root / "Maps/Lev3_Lumos.unr";
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(map);
    const auto navigation = hpvr::wand::inspect_hp1_navigation(map);
    const auto peeves_ref = Find(census, "tut3peeves2"), trigger2 = Find(census, "trigger2");
    Check(HasLumosChallengeRules(kLev3LumosMapId) && !HasLumosChallengeRules(kHogwartsReturnMapId) && !HasReturnBattle(kLev3LumosMapId),
          "row 15 alone carries the Lumos challenge rules");
    ReturnMetadata metadata;
    Check(!LoadReturnMetadata(census, {}, 0, metadata), "the map-4 loader still requires the opening scene and Malfoy");
    Check(LoadReturnMetadata(census, {}, 0, metadata, true) && metadata.peeves_actor == peeves_ref &&
          AsciiFold(metadata.peeves_trigger) == "peevesencounter" && AsciiFold(metadata.peeves_defeated) == "peevesdies",
          "arena Peeves metadata: Tag PeevesEncounter, Event Peevesdies");
    Check(ResolveReturnRoutes(census, navigation, {}, 0, metadata), "HPath/baseStation flight legs resolve");
    std::vector<CharacterDraw> draws{ArenaPeevesDraw(census, peeves_ref)};
    ReturnRuntime runtime;
    Check(ConfigureReturnPeeves(runtime, metadata, draws) && !runtime.route.patrol.empty(), "arena peeves::Battle configured");
    std::cout << "owned Lev3_Lumos arena Peeves: patrol legs=" << runtime.route.patrol.size() << " entrance=" << runtime.route.entrance.size()
              << " departure=" << runtime.route.departure.size() << '\n';
    ChallengeRuntime challenge;
    (void)LoadChallengeMetadata(census, {}, 0, challenge, 18);
    std::vector<DoorDraw> doors;std::vector<GpuVertex> vertices;LumosScene scene;
    Check(LoadLumosScene(census, {}, 0, doors, vertices, scene), "Lumos scene");
    auto& graph = challenge.graph;
    const auto fresh_graph = graph;
    const std::array<std::int32_t, 4> arena{Find(census, "mover41"), Find(census, "mover42"), Find(census, "mover43"), Find(census, "mover48")};
    std::map<std::int32_t, unsigned> toggles;
    bool stub = false, started = false;
    std::vector<std::string> voices;
    unsigned spell_events = 0, swallowed = 0;
    const std::array<float, 3> harry = AddVector(draws[0].base_origin, {0, -8, 0});
    // Hits go through the runtime path: graph.Spell(peeves) -> actor_spell -> LumosArenaPeevesSpell.
    auto run = [&](float seconds, bool flipendo, GestureSpell spell = GestureSpell::Flipendo) {
        for (float t = 0; t < seconds; t += .05F) {
            (void)graph.Advance(.05F);
            for (unsigned pass = 0; pass < 16; ++pass) {
                const auto effects = graph.DrainEffects();
                if (effects.empty()) break;
                for (const auto& e : effects) {
                    if (e.kind == MapEventKind::actor_trigger && e.actor_reference == peeves_ref) {
                        if (e.enabled) started |= TriggerLumosArenaPeeves(runtime, draws);
                        continue;
                    }
                    if (e.kind == MapEventKind::actor_trigger && !HandleLumosTrigger(scene, e.actor_reference, draws, graph) && e.enabled)
                        stub |= ArmPeevesStub(scene, graph, e.actor_reference);
                    if (e.kind == MapEventKind::mover_trigger) ++toggles[e.actor_reference];
                    if (e.kind == MapEventKind::actor_spell && e.actor_reference == peeves_ref) {
                        ++spell_events;
                        const auto before = runtime.battle.motion.hits_left;
                        const bool hit = LumosArenaPeevesSpell(runtime, spell);
                        if (!hit && runtime.battle.motion.hits_left == before) ++swallowed;
                    }
                }
            }
            if (flipendo && peeves::Active(runtime.battle.motion)) (void)graph.Spell(peeves_ref);
            (void)AdvanceLumosArenaPeeves(runtime, draws, graph, .05F, harry);
            if (!runtime.voice.empty()) voices.push_back(runtime.voice);
        }
    };
    Check(graph.Touch(trigger2), "Trigger2 starts the encounter");
    run(3, false);
    Check(started && !stub && runtime.battle.motion.phase != peeves::Phase::Dormant && runtime.battle.motion.phase != peeves::Phase::Grab,
          "PeevesEncounter starts the real patrol, not the stub or the map-4 grab");
    for (const auto door : arena) Check(toggles[door] == 1, "Pdoor1 seals the arena");
    // Mid-fight save round trip.
    {
        auto copy = runtime;
        Check(RestoreReturnBattle(copy, SaveReturnBattle(runtime)) && copy.battle.motion.phase == runtime.battle.motion.phase &&
              copy.battle.next_patrol == runtime.battle.next_patrol, "mid-fight PEEVES bank round trip");
    }
    run(20, false);
    Check(!graph.Find(peeves_ref)->signaled, "without Flipendo hits the arena stays sealed");
    for (const auto other : {GestureSpell::Lumos, GestureSpell::Wingardium}) {
        const auto hits = runtime.battle.motion.hits_left;spell_events = swallowed = 0;
        run(15, true, other);
        Check(spell_events > 0 && swallowed == spell_events && runtime.battle.motion.hits_left == hits,
              "tut3Peeves.TakeSpellEffect: a non-Flipendo spell reaches Peeves but does not lower hitCount");
    }
    {
        auto patrol = runtime;patrol.battle.motion.phase = peeves::Phase::Patrol;
        const auto hits = patrol.battle.motion.hits_left;
        Check(!LumosArenaPeevesSpell(patrol, GestureSpell::Flipendo) && patrol.battle.motion.hits_left == hits,
              "no Flipendo hit lands while he flies a patrol leg");
    }
    spell_events = 0;
    run(60, true);
    Check(graph.Find(peeves_ref)->signaled && runtime.battle.motion.completion_sent && spell_events >= peeves::kMaximumHits,
          "four Flipendo hits (graph actor_spell) -> dieing -> Peevesdies");
    for (const auto door : arena) Check(toggles[door] == 2, "Dispatcher5 reopens Pdoor1 after the defeat");
    run(30, false);
    Check(runtime.battle.motion.phase == peeves::Phase::Complete && !draws[0].enabled, "Peeves leaves along the exit path");
    Check(std::ranges::find(voices, std::string("111Peeves7")) != voices.end() &&
          std::ranges::any_of(voices, [](const auto& v) { return v.starts_with("EmotivePeeves3"); }), "shot and dieing voices");
    // Restores: a signaled graph settles a dormant bank; a stub save resumes the real fight.
    {
        auto settled = runtime;settled.battle = {};
        LumosScene idle = scene;std::vector<CharacterDraw> d{ArenaPeevesDraw(census, peeves_ref)};
        ReconcileLumosArenaPeeves(settled, idle, graph, d);
        Check(settled.battle.motion.phase == peeves::Phase::Complete && !d[0].enabled, "a defeated Peeves stays gone after a restore");
        auto resumed = runtime;resumed.battle = {};
        LumosScene armed = scene;armed.peeves_stub_actor = peeves_ref;armed.peeves_stub_remaining = 2;
        ReconcileLumosArenaPeeves(resumed, armed, fresh_graph, d);
        Check(resumed.battle.motion.phase == peeves::Phase::Patrol && armed.peeves_stub_remaining < 0, "a PEEVES_STUB save resumes the fight");
    }
    std::cout << "owned Lev3_Lumos arena Peeves battle: PASS voices=" << voices.size() << '\n';
}
void TestOwnedPatrolWalkers(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Lumos.unr");
    const auto student = Find(census, "gen_male_0"), nick = Find(census, "nhnick0");
    std::vector<CharacterDraw> draws(2);
    draws[0].actor_reference = student;draws[1].actor_reference = nick;
    for (auto& d : draws) {
        d.enabled = true;d.clips["breathe"] = CharacterClip{0, 1, 8};d.clips["walk"] = CharacterClip{0, 1, 8};
        for (const auto& a : census.actors) if (a.actor_reference == d.actor_reference) d.base_origin = ActorLocalPosition(a, {}, 0);
    }
    PreDungeonRuntime walkers;
    Check(LoadPatrolWalkers(census, {}, 0, draws, walkers) && walkers.walkers.size() == 1 && walkers.walkers[0].actor == student &&
          walkers.route.points.size() == 6, "gen_male_0 follows PatrolPoint23 (NHNick0 has no bFollowPatrolPoints)");
    Check(patrol_loop::LoopLength(walkers.route, walkers.walkers[0].state.target) == 3, "PatrolPoint23 -> 24 -> 25 -> 23 loop");
    float moved = 0;
    for (unsigned i = 0; i < 200; ++i) {
        (void)AdvancePreDungeon(walkers, draws, {}, {0, -1000, 0}, 0, {}, .05F, false, 0);
        moved = std::max(moved, std::sqrt(DotVector(draws[0].cutscene_offset, draws[0].cutscene_offset)));
    }
    Check(moved > 1 && draws[1].cutscene_offset == std::array<float, 3>{}, "the student walks his loop, Nick stays put");
    {   // Row 15 is a charms scene: AdvanceChallenge (walker) then the AdvanceCharms student idle pass, same draws.
        auto pass = walkers;auto pass_draws = draws;bool walked = true, ran = false;float before = 0;
        for (unsigned i = 0; i < 200; ++i) {
            const auto prior = pass_draws[0].cutscene_offset;
            (void)AdvancePreDungeon(pass, pass_draws, {}, {0, -1000, 0}, 0, {}, .05F, false, 0);
            for (auto& d : pass_draws) CharmsStudentIdle(d, 0, pass);
            const auto delta = SubtractVector(pass_draws[0].cutscene_offset, prior);
            if (DotVector(delta, delta) > 1e-8F && !pass.walkers[0].state.paused) { ran = true;walked &= pass_draws[0].active_clip == "walk"; }
            before = std::max(before, pass_draws[0].animation_time);
            pass_draws[0].animation_time += .05F;
        }
        Check(ran && walked, "the charms idle pass leaves the walker on walk while he moves");
        Check(pass_draws[1].active_clip == "breathe" && PatrolOwnsActor(pass, student) && !PatrolOwnsActor(pass, nick),
              "Nick (not a walker) still gets the breathe idle");
        Check(before > .5F, "the walk clip advances instead of restarting every frame");
    }
    const auto frozen = draws[0].cutscene_offset;
    (void)AdvancePreDungeon(walkers, draws, {}, {0, -1000, 0}, 0, {}, 1, true, 0);
    Check(draws[0].cutscene_offset == frozen, "walkers hold during cutscenes");
    auto copy = walkers;
    Check(RestorePreDungeon(copy, SavePreDungeon(walkers)) && copy.walkers[0].state.target == walkers.walkers[0].state.target,
          "walker bank round trip");
    std::cout << "owned Lev3_Lumos patrol walkers: PASS moved=" << moved << "m\n";
}

// The later Lumos maps reuse the same receivers; every Lumos hit must turn a gargoyle.
void TestOwnedReuse(const std::filesystem::path& root) {
    // via_cutscene: reached only by a CutScene "Trigger <tag>" line (DungeonB MakeItSo -> CutScene2
    // 'Trigger GargoyleGlow'), which the cutscene interpreter runs, not the graph.
    struct Expected { const char* map; std::size_t gargoyles, platforms, flashes, triggers, via_cutscene; };
    for (const auto& e : {Expected{"Lev3_DungeonB.unr", 4, 8, 5, 4, 1}, Expected{"Lev4_Sneak.unr", 3, 16, 3, 3, 0}}) {
        const auto path = root / "Maps" / e.map;
        if (!std::filesystem::exists(path)) { std::cout << e.map << ": skipped\n"; continue; }
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(path);
        LumosScene scene;std::vector<DoorDraw> doors;std::vector<GpuVertex> vertices;
        Check(LoadLumosScene(census, {}, 0, doors, vertices, scene) && scene.active, std::string("Lumos scene ") + e.map);
        Check(scene.gargoyles.size() == e.gargoyles && scene.platforms.size() == e.platforms && scene.flashes.size() == e.flashes,
              std::string("reveal receivers ") + e.map + " gargoyles=" + std::to_string(scene.gargoyles.size()) +
              " platforms=" + std::to_string(scene.platforms.size()) + " flashes=" + std::to_string(scene.flashes.size()));
        MapEventGraph graph;
        Check(graph.Load(census), std::string("graph ") + e.map);
        std::vector<CharacterDraw> draws;
        for (const auto& g : scene.gargoyles) draws.push_back(Gargoyle(g.actor_reference));
        Driver driver{scene, graph, draws};
        unsigned triggers = 0;
        for (const auto& a : census.actors) {
            if (AsciiFold(a.qualified_class_name) != "hpbase.spelltrigger") continue;
            bool lumos_trigger = false;
            for (const auto& p : a.serialized_properties)
                lumos_trigger |= AsciiFold(p.name) == "evulnerabletospell" && p.value.size() == 1 && lumos::IsLumosVulnerability(p.value[0]);
            if (!lumos_trigger) continue;
            ++triggers;
            (void)graph.Spell(a.actor_reference);
            driver.Drain();
            (void)driver.Run(12);
        }
        unsigned green = 0;
        for (const auto& g : scene.gargoyles) green += g.state.phase == gargoyle::Phase::green;
        std::cout << e.map << ": Lumos triggers=" << triggers << " green gargoyles=" << green
                  << " delayed movers started=" << driver.deferred.size() << '\n';
        Check(triggers == e.triggers && green + e.via_cutscene == e.gargoyles, std::string("every directly wired gargoyle reacts in ") + e.map);
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestProjectile();
        TestSyntheticReveal();
        TestArenaPatrolStart();TestArenaSaveOrder();
        const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT");
        const std::filesystem::path root = argc >= 2 ? argv[1] : env ? env : "";
        if (!root.empty() && std::filesystem::exists(root / "Maps/Lev3_Lumos.unr")) { TestOwnedLumos(root); TestOwnedShimmerFollowsMover(root); TestOwnedEarlyMap6Save(root); TestOwnedRelease014Saves(root); TestOwnedPeevesArena(root); TestOwnedArenaBattle(root); TestOwnedPatrolWalkers(root); TestOwnedReuse(root); }
        else std::cout << "owned Lumos scene data: skipped\n";
        std::cout << "lumos scene: PASS (" << checks << " checks)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "lumos scene: FAIL: " << error.what() << '\n';
        return 1;
    }
}
