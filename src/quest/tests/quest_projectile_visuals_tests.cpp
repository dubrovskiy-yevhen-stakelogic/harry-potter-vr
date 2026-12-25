// Projectile visuals tests: projectile tracking/orientation, Incendio cast visuals, SpawnThingy
// arcs and flashes, mesh swaps. Portable checks always run; pass the owned install root (e.g.
// "C:\Program Files\HP") as argv[1] for the level checks (Lev2_fire1, Lev2_Inc_A, Lev2_Inc_B).

#include "hpvr/quest_mesh_swap.h"
#include "hpvr/quest_projectile_visuals.h"
#include "hpvr/quest_spawn_visuals.h"
#include "hpvr/quest_spiky_bush.h"
#include "hpvr/quest_creature_fire_crab.h"
#include "hpvr/quest_inc_b_spiky_bush.h"

#include "quest_census_fixture.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

using namespace hpvr::quest;
namespace fx = hpvr::quest::fixture;
namespace pv = hpvr::quest::projectile_visuals;
namespace sv = hpvr::quest::spawn_visuals;
namespace ms = hpvr::quest::mesh_swap;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}
bool Near(float a, float b, float tolerance) { return std::abs(a - b) <= tolerance; }
std::int32_t PitchDelta(std::int32_t a, std::int32_t b) {
    std::int32_t d = (a - b) & 0xffff;
    return d > 32768 ? d - 65536 : d;
}
void ObjectProperty(hpvr::wand::Hp1ActorVisual& a, std::string name, std::vector<std::string> path) {
    hpvr::wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name);
    p.object_path = std::move(path);
    p.object_reference = 1;
    p.object_reference_serialized = true;
    a.serialized_properties.push_back(std::move(p));
}

void Rotations() {
    // Level aim: velocity (300,0,0). Spawn Rotation pitch = 3/4 turn.
    const auto spawn = pv::SpikeSpawnRotation({300, 0, 0});
    Check(spawn[0] == 49152 && spawn[1] == 0 && spawn[2] == 0, "spawn rotation adds 3/4 turn to the aim pitch");
    // Mesh +Z (the thorn axis) points along the flight at spawn.
    const auto tip = pv::Rotate({0, 0, 1}, spawn);
    Check(Near(tip[0], 1, 1e-3F) && Near(tip[2], 0, 1e-3F), "pitch -90 deg turns mesh Z onto the flight direction");
    // Aimed 10 deg up: Tick adds start_pitch again -> 2*aim - 90 deg.
    const float aim = 10.0F * pv::kTau / 360.0F;
    const pv::Vec3 up{300 * std::cos(aim), 0, 300 * std::sin(aim)};
    const auto start = pv::SpikeSpawnRotation(up);
    const auto flight = pv::SpikeFlightRotation(up, start[0]);
    Check(std::abs(PitchDelta(flight[0], (2 * 1820 + 49152) & 0xffff)) <= 2, "flight pitch keeps the start_pitch quirk");
    Check(pv::RotatorFromVector({0, 5, 0})[1] == 16384, "rotator yaw +Y is a quarter turn");
    Check(pv::RotatorFromVector({0, 0, 0}) == pv::Rotator{0, 0, 0}, "zero vector");
    const auto launch = pv::LaunchVelocity({1, {}, {10, 0, -55}, 0.1F}, -550);
    Check(Near(launch[2], 0, 1e-4F) && launch[0] == 10, "launch velocity removes gravity+lift");
}

void TrackerWithController() {
    // Real creature controller: a bush with Harry 150 uu away volleys 8 spikes.
    creature_sys::SpikyBushField field;
    creature_sys::SpikyBushConfig cfg;
    cfg.actor = 77;
    cfg.position = {0, 0, 0};
    field.Add(cfg);
    creature_sys::Context ctx;
    ctx.harry = {150, 0, 40};
    pv::ProjectileTracker tracker(pv::SpikeClass());
    std::vector<creature_sys::Effect> effects;
    std::map<std::uint32_t, unsigned> seen;
    std::set<std::uint32_t> attached, released;
    double clock = 0;
    const float step = 1.0F / 72.0F;
    bool volley = false;
    for (int frame = 0; frame < 72 * 4; ++frame) {
        field.Advance(step, ctx, effects);
        clock += step;
        const auto samples = pv::Samples(field.spikes());
        tracker.Update(clock, samples);
        Check(tracker.instances().size() == samples.size(), "one instance per live spike");
        for (const auto& in : tracker.instances()) {
            ++seen[in.id];
            Check(in.owner == 77 && in.kind == pv::ProjectileKind::spiky_bush_spike, "instance owner and kind");
            Check(std::abs(in.forward[0] * in.forward[0] + in.forward[1] * in.forward[1] + in.forward[2] * in.forward[2] - 1) < 1e-3F,
                  "unit mesh axis");
        }
        for (const auto& r : tracker.DrainFx()) {
            if (r.kind == pv::FxRequest::Kind::attach_trail) {
                Check(r.particle_class == "hub2.spikybushsmoke", "spike trail is SpikyBushSmoke");
                Check(attached.insert(r.id).second, "trail attached once");
            }
            if (r.kind == pv::FxRequest::Kind::release_trail) Check(released.insert(r.id).second, "trail released once");
            Check(r.kind != pv::FxRequest::Kind::burst, "spikes have no hit particle");
        }
        if (samples.size() == 8) volley = true;
    }
    Check(volley, "controller volleyed 8 spikes");
    Check(attached.size() >= 8 && attached.size() == seen.size(), "every spike got exactly one stable id");
    Check(std::ranges::all_of(seen, [](const auto& p) { return p.second > 3; }), "ids stay stable over frames");
    // Spikes expire (world hits or max age) and release their trails.
    for (int frame = 0; frame < 72 * 8; ++frame) {
        ctx.harry = {5000, 0, 0};
        field.Advance(step, ctx, effects);
        clock += step;
        tracker.Update(clock, pv::Samples(field.spikes()));
        for (const auto& r : tracker.DrainFx())
            if (r.kind == pv::FxRequest::Kind::release_trail) released.insert(r.id);
    }
    Check(tracker.instances().empty() && released == attached, "all trails released after the spikes die");

    // Orientation of a fresh spike follows the retail rule.
    pv::ProjectileTracker t2(pv::SpikeClass());
    const pv::ProjectileSample s0{5, {0, 0, 100}, {300, 0, 0}, 0};
    t2.Update(1.0, std::span(&s0, 1));
    Check(t2.instances()[0].rotation[0] == 49152, "spawn frame shows the ShootSpikes rotation");
    const pv::ProjectileSample s1{5, {5, 0, 100}, {300, 0, -550.0F / 60}, 1.0F / 60};
    t2.Update(1.0 + 1.0 / 60, std::span(&s1, 1));
    Check(t2.instances().size() == 1 && t2.instances()[0].id == 1, "continuity keeps the id");
    Check(std::abs(PitchDelta(t2.instances()[0].rotation[0], 49152)) < 400, "flight pitch near the spawn pitch early on");
    const auto trail = t2.TrailPoints(t2.instances()[0], 4, 0.01F);
    Check(trail.size() == 3 && Near(trail.back()[0], 0, 0.05F), "trail back-integration stops at the launch point");
    // A different owner at the same place is a different projectile.
    const pv::ProjectileSample other{6, {5, 0, 100}, {300, 0, 0}, 2.0F / 60};
    t2.Update(1.0 + 2.0 / 60, std::span(&other, 1));
    Check(t2.instances()[0].id == 2, "owner mismatch starts a new id");
    // Garbage is ignored.
    const pv::ProjectileSample bad{6, {NAN, 0, 0}, {0, 0, 0}, 0};
    t2.Update(2.0, std::span(&bad, 1));
    Check(t2.instances().empty(), "non-finite sample rejected");

    // map7 spiky::Field spikes share the field layout.
    std::vector<spiky::Spike> map7{{1, {0, 0, 0}, {300, 0, 0}, 0.2F}};
    Check(pv::Samples(map7).size() == 1, "map7 spikes adapt");
}

void CrabFire() {
    creature_sys::FireCrabField crabs;
    std::vector<creature_sys::CrabFire> shots{{9, {0, 0, 0}, {2000, 0, 425}, 0}};
    pv::ProjectileTracker t(pv::CrabFireClass());
    t.Update(0.0, pv::Samples(shots));
    shots[0] = {9, {33, 0, 7}, {1800, 0, 380}, 1.0F / 60};
    t.Update(1.0 / 60, pv::Samples(shots));
    Check(t.instances().size() == 1 && t.instances()[0].rotation[2] == 0, "crab fire tracked");
    Check(t.instances()[0].forward[0] > 0.9F, "crab fire faces its travel");
    // Touch death (ProcessTouch): HitLocation near the predicted position.
    const std::vector<pv::ProjectileTouch> touch{{9, {63, 0, 13}}};
    auto t2 = t;
    t.Update(2.0 / 60, {}, touch);
    bool burst = false, release = false;
    for (const auto& r : t.DrainFx()) {
        if (r.kind == pv::FxRequest::Kind::burst)
            burst = r.particle_class == "hpparticle.smokeexplo_01" && r.position == touch[0].position;
        if (r.kind == pv::FxRequest::Kind::release_trail) release = r.particle_class == "hpparticle.crabfire";
    }
    Check(burst && release, "touched crab fire releases Crabfire and bursts SmokeExplo_01 at HitLocation");
    // Wall hit / LifeSpan: no touch reported, or a touch by another owner / far away.
    for (const auto& touches : {std::vector<pv::ProjectileTouch>{}, std::vector<pv::ProjectileTouch>{{8, {63, 0, 13}}},
                                std::vector<pv::ProjectileTouch>{{9, {900, 0, 13}}}}) {
        auto t3 = t2;
        (void)t3.DrainFx();
        t3.Update(2.0 / 60, {}, touches);
        bool b = false, rel = false;
        for (const auto& r : t3.DrainFx()) {
            b = b || r.kind == pv::FxRequest::Kind::burst;
            rel = rel || r.kind == pv::FxRequest::Kind::release_trail;
        }
        Check(!b && rel, "wall or LifeSpan death: trail released, no SmokeExplo_01");
    }
    // Real director: a shot that expires bursts nothing.
    {
        std::vector<creature_sys::CrabFire> old{{9, {0, 0, 0}, {0, 0, 0}, 9.99F}};
        pv::ProjectileTracker t4(pv::CrabFireClass());
        t4.Update(0.0, pv::Samples(old));
        t4.Update(0.02, {});
        Check(std::ranges::none_of(t4.DrainFx(), [](const auto& r) { return r.kind == pv::FxRequest::Kind::burst; }),
              "LifeSpan expiry bursts nothing");
    }
    (void)crabs;
}

void Spells() {
    const auto light = pv::SpellProjectileLight("spellincendio");
    Check(light.enabled && Near(light.radius_units, 275, 1e-3F), "baseSpell light radius 25*(10+1)");
    Check(light.color[2] > light.color[0] && light.color[2] > light.color[1], "hue 165 is blue/violet");
    Check(!pv::SpellProjectileLight("spellnone").enabled, "unknown spell has no light");
    const auto white = pv::UnrealLightColor(0, 255, 255);
    Check(Near(white[0], 1, 1e-4F) && Near(white[1], 1, 1e-4F) && Near(white[2], 1, 1e-4F), "saturation 255 is white");
    // SpellShape_Incend: retail ParticlesMax overrides (HPBase target state).
    using M = pv::GestureShapeMoment;
    Check(pv::GestureShapeSpawnFor(M::target_lock, false, false).spawn &&
              pv::GestureShapeSpawnFor(M::target_lock, false, false).maximum == 0,
          "non-baseChar: drawn on lock with ParticlesMax 0");
    Check(pv::GestureShapeSpawnFor(M::target_lock, true, true).spawn && pv::GestureShapeSpawnFor(M::target_lock, true, true).maximum == 0,
          "bGestureOnTargeting: drawn on lock with ParticlesMax 0");
    Check(!pv::GestureShapeSpawnFor(M::target_lock, true, false).spawn, "baseChar: deferred to lock end");
    Check(pv::GestureShapeSpawnFor(M::lock_end, true, false).spawn && pv::GestureShapeSpawnFor(M::lock_end, true, false).maximum == 200,
          "lock end: baseChar gets ParticlesMax 200");
    Check(!pv::GestureShapeSpawnFor(M::lock_end, false, false, true).spawn && !pv::GestureShapeSpawnFor(M::lock_end, true, true, true).spawn,
          "lock end stops a lock-time FX");
    // SpellLoc = HitLocation - (TargetDepth/2,0,0) >> player Rotation; yaw 90 deg faces +Y.
    const auto place = pv::GestureShapePlacementFor({100, 200, 50}, 60, 40, {0, 16384, 0});
    Check(Near(place.location[0], 100, 1e-3F) && Near(place.location[1], 180, 1e-3F) && Near(place.location[2], 50, 1e-3F) &&
              place.draw_scale == 60,
          "SpellLoc and TargetSize");
    const std::vector<std::array<float, 2>> pattern{{0, 0}, {1, 0}, {1, 1}};
    Check(pv::BuildGestureShapeParticles(pattern, place, 0.5F, 200, 3).empty(), "SpellShape_Incend waits EmitDelay 0.792 s");
    const auto early = pv::BuildGestureShapeParticles(pattern, place, 0.85F, 200, 3);
    Check(early.size() == 58 || early.size() == 59, "1000/s after the delay");
    const auto full = pv::BuildGestureShapeParticles(pattern, place, 1.5F, 200, 3);
    Check(full.size() == 200, "script ParticlesMax 200 caps the live count");
    Check(pv::BuildGestureShapeParticles(pattern, place, 1.5F, 0, 3).empty(), "ParticlesMax 0 draws nothing");
    Check(full == pv::BuildGestureShapeParticles(pattern, place, 1.5F, 200, 3), "deterministic for both eyes");
    for (const auto& p : full) {
        // Player yaw 90 deg: template x runs along -X (right), y along +Z, centred on SpellLoc, 60 uu wide.
        Check(Near(p.position[1], 180, 1e-2F), "particles lie in the plane facing the player");
        Check(p.position[0] >= 70 - 1e-2F && p.position[0] <= 130 + 1e-2F && p.position[2] >= 20 - 1e-2F &&
                  p.position[2] <= 80 + 1e-2F,
              "particles stay on the template shape scaled by TargetSize");
        Check(p.size >= 0 && p.size <= 9 * 2 + 1e-3F && p.color[3] >= 0 && p.color[3] <= 1, "size and alpha bounds");
    }
    Check(pv::BuildGestureShapeParticles(pattern, place, NAN, 200, 1).empty() &&
              pv::BuildGestureShapeParticles({}, place, 1, 200, 1).empty() &&
              pv::BuildGestureShapeParticles(pattern, pv::GestureShapePlacement{}, 1, 200, 1).empty(),
          "invalid input yields nothing");
}

void Spawns() {
    auto bean = fx::Actor(10, "HPBase.SpawnThingy", {0, 0, 100});
    bean.tag = "Bushbean1";
    ObjectProperty(bean, "SpawnClass", {"HProps", "GreenJellyBean"});
    fx::Bool(bean, "bDirectional", true);
    auto flash = fx::Actor(11, "HPBase.SpawnThingy", {0, 0, 100});
    flash.tag = "bushdis1";
    ObjectProperty(flash, "SpawnClass", {"HPParticle", "Spawn_flash_1"});
    auto card = fx::Actor(12, "HPBase.SpawnThingy", {50, 0, 100});
    ObjectProperty(card, "SpawnClass", {"HProps", "WCScamander"});
    auto lock = fx::Actor(13, "HProps.PadLock", {7, 7, 7});
    const auto spawners = sv::LoadSpawners(fx::Census({bean, flash, card, lock, fx::Actor(14, "Engine.Light")}));
    Check(spawners.size() == 4, "3 spawners + padlock");
    Check(spawners[0].kind == sv::SpawnKind::bean && spawners[0].directional && spawners[0].velocity_modifier == 1 &&
              spawners[0].tag == "bushbean1",
          "bean spawner: class default fVelocityModifier 1");
    Check(spawners[1].kind == sv::SpawnKind::particle && spawners[1].spawn_class == "hpparticle.spawn_flash_1", "flash spawner");
    Check(spawners[2].kind == sv::SpawnKind::card, "card spawner");
    Check(spawners[3].spawn_class == "hpparticle.spawn_flash_4", "padlock flash class default");

    // Flat floor at z=0: launch (64+r, 0, 40), bean centre rests at 10.
    const sv::FloorProbe floor = [](const sv::Vec3&) { return std::optional<float>(0.0F); };
    const auto arc = sv::BuildSpawnArc(spawners[0], 32, floor);
    Check(Near(arc.launch_velocity[0], 96, 1e-3F) && Near(arc.launch_velocity[2], 40, 1e-3F), "retail launch velocity");
    Check(arc.path.front() == spawners[0].location, "arc starts at the spawner");
    Check(!arc.bounces.empty() && Near(arc.bounces.front().position[2], 10, 1e-3F), "first bounce at floor + radius");
    // Apex: z0 + vz^2/(2g) = 100 + 1600/1900.
    const float apex = std::ranges::max(arc.path, {}, [](const auto& p) { return p[2]; })[2];
    Check(apex >= 100 && apex <= 100.0F + 1600.0F / 1900.0F + 0.5F, "ballistic apex");
    Check(arc.duration > 0.4F && arc.duration < 3.01F, "arc duration");
    Check(arc.bounces.front().sound, "bean_bounce on a hard landing");
    for (std::size_t i = 1; i < arc.bounces.size(); ++i)
        Check(arc.bounces[i].vertical_speed < arc.bounces[i - 1].vertical_speed, "each bounce halves the speed");
    Check(Near(arc.At(arc.duration)[2], arc.path.back()[2], 1e-4F) && arc.At(0) == arc.path.front(), "At endpoints");
    Check(sv::SpawnArc::SpinYaw(0, 1.0F) == 30000 && sv::SpawnArc::SpinYaw(60000, 1.0F) == ((90000) & 0xffff), "beano spin");
    auto still = spawners[0];
    still.directional = false;
    const auto drop = sv::BuildSpawnArc(still, 0, floor);
    Check(drop.duration > 0 && drop.launch_velocity == sv::Vec3{} && Near(drop.path.back()[0], 0, 1e-3F) &&
              Near(drop.path.back()[2], 10, 1e-3F) && !drop.bounces.empty(),
          "non-directional bean drops from rest (PHYS_Falling)");
    const auto card_arc = sv::BuildSpawnArc(spawners[2], 0, floor);
    Check(card_arc.duration > 0 && card_arc.launch_velocity == sv::Vec3{} && Near(card_arc.path.back()[2], 30, 1e-3F) &&
              !card_arc.bounces.empty() && std::ranges::none_of(card_arc.bounces, [](const auto& b) { return b.sound; }),
          "card falls from rest and bounces silently on its 30 uu baseProps collision");
    Check(card_arc.spin_units_per_second == 50000 && sv::SpawnArc::SpinYaw(0, 1.0F, card_arc.spin_units_per_second) == (50000 & 0xffff),
          "card bouncing spin 50000 u/s");
    Check(card_arc.spawn_sounds.size() == 2 && card_arc.spawn_sounds[0] == "HPSounds.magic_sfx.pickup_wizardcard",
          "card spawn sounds");
    Check(sv::BuildSpawnArc(spawners[1], 0, floor).duration == 0, "particle spawner has no arc");
    // A wall 40 uu ahead (plane x = 40) turns the bean back; it never crosses.
    const sv::WallProbe wall = [](const sv::Vec3& from, const sv::Vec3& to) -> std::optional<sv::WallHit> {
        if (!(to[0] > 40.0F) || from[0] > 40.0F) return std::nullopt;
        return sv::WallHit{(40.0F - from[0]) / (to[0] - from[0]), {-1, 0, 0}};
    };
    const auto walled = sv::BuildSpawnArc(spawners[0], 32, floor, -950, 3.0F, 20.0F, &wall);
    Check(std::ranges::all_of(walled.path, [](const auto& p) { return p[0] <= 30.0F + 1e-3F; }) &&
              Near(walled.path.back()[2], 10, 1e-3F) && walled.path.back()[0] < 30.0F && !walled.bounces.empty() &&
              walled.bounces.front().position[0] > 29.0F,
          "a bean bounces off a wall one radius short of it and settles on the near side");
    const auto unwalled = sv::BuildSpawnArc(spawners[0], 32, floor, -950, 3.0F, 20.0F, nullptr);
    Check(unwalled.path == arc.path, "no wall probe: the floor-only flight is unchanged");
    const auto open_air = sv::BuildSpawnArc(spawners[0], 0, {}, -950, 1.0F);
    Check(Near(open_air.duration, 1.0F, 0.01F) && open_air.bounces.empty(), "no floor: bounded flight");

    sv::SpawnFlashBoard board;
    board.Load(spawners);
    Check(board.Trigger(10, 1.0).empty(), "bean spawner spawns no particle");
    const auto bursts = board.Trigger(11, 1.0);
    Check(bursts.size() == 1, "one flash per trigger");
    const auto* b = &bursts[0];
    Check(b->particle_class == "hpparticle.spawn_flash_1" && b->position == spawners[1].location, "flash burst");
    Check(board.Trigger(11, 1.5).at(0).serial != b->serial, "every trigger spawns a new flash");
    Check(board.Trigger(13, 2.0).at(0).particle_class == "hpparticle.spawn_flash_4", "padlock flash");
    const auto card_fx = board.Trigger(12, 2.0);
    Check(card_fx.size() == 2 && card_fx[0].particle_class == "hpparticle.wizcard_explo" &&
              card_fx[1].particle_class == "hpparticle.spawn_flash_1" && card_fx[0].position == spawners[2].location,
          "card spawn: WizCard_explo + Spawn_Flash_1 at the spawner");
    Check(board.Drain().size() == 5 && board.Drain().empty(), "drain once");
    Check(sv::BuildFlashSprites(*b, 1.25).size() == 5 && sv::BuildFlashSprites(*b, 2.5).empty(), "fallback sprites live 1 s");
    board.Prune(3.0, 1.0F);
    Check(board.active().size() == 3, "prune finished bursts");
}

hpvr::wand::Hp1ActorVisual MeshTrigger(std::int32_t ref, std::string tag, std::string event, std::string mesh,
                                       std::string anim = "Break") {
    auto a = fx::Actor(ref, "HPBase.TriggerChangeActorMesh");
    a.tag = std::move(tag);
    a.event = std::move(event);
    if (!mesh.empty()) ObjectProperty(a, "NewMesh", {"HPModels", mesh});
    ObjectProperty(a, "NewSkelAnim", {"HPModels", "skNorbertEggShakeAnims"});
    if (!anim.empty()) fx::Name(a, "AnimToPlay", anim);
    return a;
}

void MeshSwaps() {
    auto egg = fx::Actor(50, "HarryPotter.CutNorbertEggShake");
    egg.tag = "NorbertEgg";
    auto decoy = fx::Actor(51, "HarryPotter.CutNorbertEggShake");
    decoy.tag = "NorbertEgg";
    auto bush = fx::Actor(60, "Hub2.SpikyBush");
    const auto census = fx::Census({MeshTrigger(1, "AddFireseeds", "NorbertEgg", "skNorbertEggShakeMesh"),
                                    MeshTrigger(2, "CrackTheEgg", "NorbertEgg", "skNorbertEggShakeCrackedMesh"),
                                    MeshTrigger(3, "ChangeCutHarryAnims", "CutHarry", ""), egg, decoy, bush});
    ms::MeshSwapBoard board;
    Check(board.Load(census) && board.rules().size() == 3, "rules load");
    Check(board.rules()[0].target == 50, "first actor with the Event tag (AllActors order)");
    Check(board.rules()[2].target == 0, "dangling Event has no target");
    Check(!board.Trigger(3), "no target: nothing happens");
    const auto c = board.Trigger(1);
    Check(c && c->actor == 50 && c->mesh == "hpmodels.sknorberteggshakemesh" &&
              c->skel_anim == "hpmodels.sknorberteggshakeanims" && c->clip.empty(),
          "egg shakes; AnimToPlay stays on the trigger");
    Check(board.CurrentMesh(50) == "hpmodels.sknorberteggshakemesh", "current mesh");
    const auto saved = board.Serialize();
    Check(board.Trigger(2)->mesh == "hpmodels.sknorberteggshakecrackedmesh", "crack");
    Check(!board.Trigger(999), "unknown trigger");
    const auto r = board.Replace(60);
    Check(r && r->mesh == "hpmodels.skspikybushnothornsmesh" && r->clip == "wither" && r->restart_clip &&
              r->collides == false && r->targetable == false && r->loop == false &&
              r->replacement_class == "hub2.spikybushnothorns",
          "SpikyBush -> SpikyBushNoThorns");
    Check(!board.Replace(60) && !board.Replace(50), "replacement once, only for replaceable classes");
    Check(!board.ReplaceForClip(60, "wither"), "clip-driven replace is idempotent");
    const auto required = board.RequiredMeshes();
    Check(required.size() == 3 && std::ranges::count(required, "hpmodels.skspikybushnothornsmesh") == 1, "required meshes");
    const auto full = board.Serialize();
    ms::MeshSwapBoard restored;
    Check(restored.Load(census) && restored.Restore(full), "restore");
    Check(restored.Replaced(60) && restored.CurrentMesh(50) == "hpmodels.sknorberteggshakecrackedmesh", "restored state");
    const auto changes = restored.CurrentChanges();
    Check(changes.size() == 2 && std::ranges::any_of(changes, [](const auto& ch) { return ch.actor == 60 && !ch.restart_clip; }),
          "restore replays changes without restarting the wither");
    Check(restored.Restore(saved) && !restored.Replaced(60), "older save rewinds");
    Check(!restored.Restore("MSW1 1 0"), "foreign fingerprint rejected");
    Check(!restored.Restore(full + " junk") && !restored.Restore("MSW1 " + std::to_string(board.fingerprint()) + " 1 50 a b 7"),
          "corrupt text rejected");
    Check(restored.CurrentMesh(50) == "hpmodels.sknorberteggshakemesh", "failed restore keeps state");
    ms::MeshSwapBoard via_clip;
    Check(via_clip.Load(census) && !via_clip.ReplaceForClip(60, "idle") && via_clip.ReplaceForClip(60, "Wither"),
          "controller pose 'wither' drives the swap");
}

void Owned(const std::filesystem::path& root) {
    const auto fire1 = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps" / "Lev2_fire1.unr");
    Check(fire1.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev2_fire1 census");
    ms::MeshSwapBoard board;
    Check(board.Load(fire1) && board.rules().size() == 5, "fire1 has 5 TriggerChangeActorMesh");
    std::map<std::string, const ms::MeshSwapRule*> by_tag;
    for (const auto& r : board.rules()) by_tag[r.trigger_tag] = &r;
    Check(by_tag.contains("addfireseeds") && by_tag.contains("cracktheegg") && by_tag.contains("hatchtheegg"), "egg stage tags");
    const auto egg = by_tag.at("addfireseeds")->target;
    Check(egg != 0 && by_tag.at("cracktheegg")->target == egg && by_tag.at("hatchtheegg")->target == egg, "one egg target");
    Check(by_tag.at("addfireseeds")->mesh == "hpmodels.sknorberteggshakemesh" &&
              by_tag.at("cracktheegg")->mesh == "hpmodels.sknorberteggshakecrackedmesh" &&
              by_tag.at("hatchtheegg")->mesh == "hpmodels.sknorbertegghatchedmesh",
          "egg meshes");
    Check(by_tag.at("changecutharryanims")->target == 0, "CutHarry has no receiver");
    Check(by_tag.at("triggerchangeactormesh")->target != 0 &&
              by_tag.at("triggerchangeactormesh")->mesh == "hpmodels.skhagridnorbertmesh",
          "Hagrid's Norbert mesh rule");
    const auto stages = {by_tag.at("addfireseeds")->trigger, by_tag.at("cracktheegg")->trigger,
                         by_tag.at("hatchtheegg")->trigger};
    for (const auto trigger : stages) Check(board.Trigger(trigger).has_value(), "egg stage swaps");
    Check(board.CurrentMesh(egg) == "hpmodels.sknorbertegghatchedmesh", "egg ends hatched");

    const auto inc_b = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps" / "Lev2_Inc_B.unr");
    Check(inc_b.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev2_Inc_B census");
    const auto spawners = sv::LoadSpawners(inc_b);
    const auto beans = std::ranges::count_if(spawners, [](const auto& s) { return s.kind == sv::SpawnKind::bean && s.directional; });
    const auto flashes = std::ranges::count_if(spawners, [](const auto& s) {
        return s.kind == sv::SpawnKind::particle && s.spawn_class.starts_with("hpparticle.spawn_flash_");
    });
    Check(beans == 3, "Inc_B: 3 directional DragonBush bean spawners");
    Check(flashes == 2, "Inc_B: bushflash1/2 Spawn_flash spawners");
    ms::MeshSwapBoard bushes;
    Check(bushes.Load(inc_b) && bushes.RequiredMeshes() == std::vector<std::string>{"hpmodels.skspikybushnothornsmesh"},
          "Inc_B bushes need the no-thorns mesh");
    for (const auto& s : spawners)
        if (s.kind == sv::SpawnKind::bean && s.directional) {
            const auto arc = sv::BuildSpawnArc(s, 0, [&](const sv::Vec3& p) { return std::optional<float>(s.location[2] - 60); });
            Check(arc.duration > 0 && !arc.bounces.empty(), "owned bean arc lands");
        }

    const auto inc_a = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps" / "Lev2_Inc_A.unr");
    Check(inc_a.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev2_Inc_A census");
    const auto a_spawners = sv::LoadSpawners(inc_a);
    Check(std::ranges::count_if(a_spawners, [](const auto& s) { return s.kind == sv::SpawnKind::particle; }) >= 2,
          "Inc_A flash spawners");
    ms::MeshSwapBoard a_bushes;
    Check(a_bushes.Load(inc_a), "Inc_A mesh board");
    std::size_t bush_count = 0;
    for (const auto& a : inc_a.actors)
        if (a.qualified_class_name == "Hub2.SpikyBush" && a_bushes.Replace(a.actor_reference)) ++bush_count;
    Check(bush_count == 30, "Inc_A: 30 SpikyBush can wither");
}
}  // namespace

int main(int argc, char** argv) {
    try {
        Rotations();
        TrackerWithController();
        CrabFire();
        Spells();
        Spawns();
        MeshSwaps();
        if (argc == 2) Owned(argv[1]);
        std::cout << "PROJECTILE_VISUALS_TESTS=PASS checks=" << checks << " owned=" << (argc == 2 ? "YES" : "NO") << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "PROJECTILE_VISUALS_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
