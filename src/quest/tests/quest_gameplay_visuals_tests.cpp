// gameplay_visuals: styles, presenter emitters on world_fx::World::gameplay,
// the GPU draw list, bean flights. With the owned install root as argument it
// also resolves every style class from HPParticle.u / Hub2.u, audits the
// owned Shard/TriTube primitives and the map censuses the scene feeds.
#include "hpvr/quest_gameplay_visuals.h"
#include "hpvr/quest_mesh_swap.h"
#include "hpvr/quest_particle_render.h"
#include "hpvr/quest_remchase.h"
#include "hpvr/quest_spawn_visuals.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace gv = hpvr::quest::gameplay_visuals;
namespace fx = hpvr::quest::particle_fx;
namespace pr = hpvr::quest::particle_render;
namespace wf = hpvr::quest::world_fx;
namespace wand = hpvr::wand;

int checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Near(float a, float b, float eps = 1e-4F) { return std::fabs(a - b) <= eps; }

gv::ClassTable FakeClasses() {
    gv::ClassTable table;
    for (const auto& name : gv::RequiredClasses()) {
        auto p = fx::EngineParticleParams();
        p.particles_per_sec = {40, 0};
        p.lifetime = {0.5F, 0};
        p.texture = "hp_fx.particles." + name.substr(name.find('.') + 1);
        table.params.emplace(name, p);
    }
    return table;
}

std::size_t Live(const wf::World& w) {
    return static_cast<std::size_t>(std::ranges::count_if(w.gameplay, [](const auto& e) { return e.expires_at < 0; }));
}

void StylesTable() {
    const auto& styles = gv::Styles();
    for (std::size_t k = 0; k < gv::kKindCount; ++k) Check(static_cast<std::size_t>(styles[k].kind) == k, "styles in kind order");
    const auto names = gv::RequiredClasses();
    const std::set<std::string> unique(names.begin(), names.end());
    Check(unique.size() == names.size(), "required classes unique");
    for (const auto& n : names) {
        Check(n.find('.') != std::string::npos, "qualified class " + n);
        Check(std::ranges::none_of(n, [](char c) { return c >= 'A' && c <= 'Z'; }), "folded class " + n);
    }
    for (const char* n : {"hpparticle.bludger_halo", "hpparticle.bludger_fx", "hpparticle.bludger_explo", "hpparticle.quaffle_fx",
                          "hub2.spikybushsmoke", "hpparticle.sb_flyingleaves", "hpparticle.crabfire", "hpparticle.smokeexplo_01",
                          "hpparticle.doxie_fx"})
        Check(unique.contains(n), std::string("required ") + n);
    Check(gv::StyleFor(gv::Kind::crab_blast).end == "hpparticle.smokeexplo_01", "crab blast ends in SmokeExplo_01");
    Check(gv::StyleFor(gv::Kind::bludger_mine).end == "hpparticle.bludger_explo", "mine explodes in Bludger_Explo");
    Check(gv::StyleFor(gv::Kind::spike).trail[1] == "hpparticle.sb_flyingleaves", "spike trail fallback");

    const auto core = gv::CoreParams({1, 0.5F, 0.25F, 0.8F}, 12);
    Check(core.texture.empty() && core.particles_max == 0 && core.speed.base == 0, "core: steady untextured glow");
    Check(Near(core.size_width.base, 12) && Near(core.alpha_start.base, 0.8F) && Near(core.color_end.base[1], 0.5F), "core colour/size");
    Check(Near(gv::CoreParams({1, 1, 1, 1}, NAN).size_width.base, 8), "core NaN size falls back");
    auto cls = fx::EngineParticleParams();
    cls.particles_per_sec = {50, 0};
    Check(gv::SegmentParams(cls, 0.1F).particles_max == 5, "segment: one interval of emission");
    cls.particles_per_sec = {5000, 0};
    Check(gv::SegmentParams(cls, 1).particles_max == static_cast<std::int32_t>(fx::kMaximumFxParticlesPerEmitter), "segment capped");
    cls.particles_per_sec = {NAN, 0};
    Check(gv::SegmentParams(cls, 0.1F).particles_max == 2, "segment NaN rate");

    const auto a = gv::LocationKey({1, 2, 3}), b = gv::LocationKey({1, 2, 3.0001F});
    Check(a == gv::LocationKey({1, 2, 3}) && a != b, "location key stable and distinct");
    Check(gv::LocationKey({0.0F, 1, 2}) == gv::LocationKey({-0.0F, 1, 2}), "signed zero folds");
}

void PresenterLifecycle() {
    wf::World world;
    gv::Presenter presenter;
    presenter.Update(world, {});
    Check(world.gameplay.empty(), "unloaded presenter does nothing");
    presenter.Load(FakeClasses(), world);
    Check(presenter.loaded(), "loaded");
    // follow + trail + end per kind (when named), plus the core glows.
    std::size_t expected = 0;
    for (const auto& s : gv::Styles()) expected += (s.follow[0].empty() ? 0 : 1) + (s.trail[0].empty() ? 0 : 1) + (s.end.empty() ? 0 : 1) + (s.core ? 1 : 0);
    Check(world.gameplay_classes.size() == expected, "every resolved class registered for the atlas");

    // A lying mine: halo + core follow it, Bludger_FX segments every 0.12 s.
    const gv::Vec3 mine{1, 2, 3};
    const gv::Sample sample{gv::Kind::bludger_mine, gv::LocationKey(mine), mine};
    presenter.Update(world, std::span(&sample, 1));
    Check(Live(world) == 2 && world.gameplay.size() == 3, "mine: halo, core and one trail segment");
    Check(presenter.tracked() == 1, "mine tracked");
    for (int i = 0; i < 10; ++i) {
        world.clock += 0.05;
        presenter.Update(world, std::span(&sample, 1));
    }
    Check(presenter.stats().segments == 4, "segments every trail_interval (0.12 s over 0.5 s)");
    // Explosion: halo/core released, Bludger_Explo burst at the mine.
    const gv::Ending boom{gv::Kind::bludger_mine, sample.key, mine, gv::End::burst};
    presenter.Update(world, {}, std::span(&boom, 1));
    Check(Live(world) == 0 && presenter.tracked() == 0 && presenter.stats().bursts == 1, "mine explodes");
    Check(std::ranges::any_of(world.gameplay, [](const auto& e) { return e.params.texture == "hp_fx.particles.bludger_explo"; }),
          "Bludger_Explo burst emitter");
    world.clock += 5;
    wf::Advance(world, 0.01F);
    Check(world.gameplay.empty(), "released and finite emitters prune");

    // A crab blast that moves: Crabfire follows; a vanished blast fades with no burst.
    gv::Sample shot{gv::Kind::crab_blast, 7, {0, 1, 0}};
    presenter.Update(world, std::span(&shot, 1));
    const auto fire = std::ranges::find_if(world.gameplay, [](const auto& e) { return e.expires_at < 0; });
    Check(fire != world.gameplay.end() && fire->params.texture == "hp_fx.particles.crabfire", "Crabfire follows the blast");
    shot.position = {0, 1, -2};
    world.clock += 0.1;
    presenter.Update(world, std::span(&shot, 1));
    Check(std::ranges::any_of(world.gameplay, [](const auto& e) { return e.expires_at < 0 && Near(e.position[2], -2); }), "follow moved");
    world.clock += 0.1;
    presenter.Update(world, {});
    Check(Live(world) == 0 && presenter.stats().bursts == 1, "missing blast fades without SmokeExplo_01");
    // Touch death of a shot that lived less than a frame still bursts.
    const gv::Ending touch{gv::Kind::crab_blast, 99, {0, 1, 0}, gv::End::burst};
    presenter.Update(world, {}, std::span(&touch, 1));
    Check(presenter.stats().bursts == 2, "untracked touch bursts");
    // Spike: no follow class, core + trail.
    const gv::Sample spike{gv::Kind::spike, 1, {0, 0, 0}};
    presenter.Update(world, std::span(&spike, 1));
    Check(Live(world) == 1, "spike: core glow only follows");
    // NaN samples are ignored.
    const gv::Sample bad{gv::Kind::doxie, 3, {NAN, 0, 0}};
    presenter.Update(world, std::span(&bad, 1));
    Check(presenter.tracked() == 0, "NaN sample ignored (and the spike faded)");

    // Bounds: many objects, emitters capped, live follows kept first.
    std::vector<gv::Sample> many;
    for (std::uint64_t i = 0; i < 400; ++i) many.push_back({gv::Kind::bludger_mine, 1000 + i, {float(i), 0, 0}});
    presenter.Update(world, many);
    Check(presenter.tracked() == gv::kMaximumTracked, "tracked objects capped");
    Check(world.gameplay.size() <= gv::kMaximumGameplayEmitters && presenter.stats().evicted > 0, "emitters capped");
    presenter.Clear(world);
    Check(world.gameplay.empty() && presenter.tracked() == 0, "clear");

    // Missing classes: core glow still draws (never invisible), nothing else.
    wf::World bare;
    gv::Presenter p2;
    p2.Load({}, bare);
    const gv::Sample r{gv::Kind::remembrall, 1, {0, 0, 0}};
    p2.Update(bare, std::span(&r, 1));
    Check(bare.gameplay.size() == 1 && bare.gameplay[0].params.texture.empty(), "unresolved classes: core only");
    const gv::Sample d{gv::Kind::doxie, 1, {0, 0, 0}};
    p2.Update(bare, std::span(&d, 1));
    Check(Live(bare) == 0, "doxie has no core: nothing without Doxie_fx (remembrall faded)");
}

void DrawsOnGpuPath() {
    wf::World world;
    world.draw_enabled = true;
    gv::Presenter presenter;
    presenter.Load(FakeClasses(), world);
    const auto keys = pr::WorldTextures(world);
    Check(std::ranges::find(keys, "hp_fx.particles.crabfire") != keys.end(), "atlas keys include gameplay classes");
    auto atlas = pr::MakeAtlas(64, 64, 10, 2, 4);
    std::vector<std::uint8_t> white(8 * 8 * 4, 255);
    Check(pr::AddTile(atlas, "#glow", 8, 8, white) == 0, "glow tile");
    atlas.fallback_tile = 0;
    atlas.has_fallback = true;
    const gv::Sample shot{gv::Kind::crab_blast, 1, {0, 1.5F, -2}};
    for (int i = 0; i < 20; ++i) {
        world.clock += 0.05;
        presenter.Update(world, std::span(&shot, 1));
    }
    pr::Camera camera;
    camera.head = {0, 1.6F, 0};
    std::vector<pr::Vertex> vertices(4096);
    std::array<pr::Batch, 32> batches{};
    const auto stats = pr::BuildDrawList(world, atlas, camera, {}, vertices.data(), vertices.size(), batches.data(), batches.size());
    Check(stats.particles > 0 && stats.emitters_drawn >= 1, "gameplay emitters draw on the GPU path");
    std::array<hpvr::quest::ambient::Particle, 256> sprites{};
    Check(wf::BuildParticles(world, camera.head, sprites.data(), sprites.size()) > 0, "sprite fallback sees gameplay emitters");
    world.draw_enabled = false;
    Check(pr::BuildDrawList(world, atlas, camera, {}, vertices.data(), vertices.size(), batches.data(), batches.size()).particles == 0,
          "draw gate still applies");
}

void BeanFlights() {
    gv::BeanFlight f;
    Check(!gv::BeanFlightPosition(f, 0), "empty path");
    f.path = {{0, 0, 0}, {1, 2, 0}, {2, 0, 0}};
    f.duration = 1;
    f.start = 10;
    f.rest_seconds = 2;
    Check(!gv::BeanFlightPosition(f, 9.9), "before start");
    Check(Near((*gv::BeanFlightPosition(f, 10.5))[1], 2) && Near((*gv::BeanFlightPosition(f, 10.25))[0], 0.5F), "interpolates the arc");
    Check(Near((*gv::BeanFlightPosition(f, 12))[0], 2), "rests at the landing");
    Check(!gv::BeanFlightPosition(f, 13.01), "fades after the rest");
    f.duration = NAN;
    Check(Near((*gv::BeanFlightPosition(f, 10))[0], 2), "NaN duration: at rest");
}

void MeshVariants() {
    static_assert(gv::MeshVariantReference(1500, 0) == 0x38000000 + 12000);
    static_assert(gv::MeshVariantActor(gv::MeshVariantReference(1500, 3)) == 1500);
    static_assert(gv::IsMeshVariantReference(gv::MeshVariantReference(1, 0)) && !gv::IsMeshVariantReference(0x10000001) &&
                  !gv::IsMeshVariantReference(1500));
    for (unsigned m = 0; m <= 5; ++m) Check(!gv::CooksMeshVariants(m), "shipped rows cook no variants");
    Check(gv::CooksMeshVariants(7) && !gv::CooksMeshVariants(6) && !gv::CooksMeshVariants(11), "Inc_B cooks the no-thorns variants");
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    wand::Hp1ActorVisual bush;
    bush.actor_reference = 42;
    bush.qualified_class_name = "Hub2.SpikyBush";
    census.actors.push_back(bush);
    bush.actor_reference = 43;
    bush.qualified_class_name = "Hub2.Doxie";
    census.actors.push_back(bush);
    const auto v = gv::MeshVariantsFor(census);
    Check(v.size() == 1 && v[0].actor == 42 && v[0].slot == 0 && v[0].mesh == "hpmodels.skspikybushnothornsmesh" && v[0].clip == "wither",
          "SpikyBush -> SpikyBushNoThorns variant");
    census.status = wand::Hp1ProfileStatus::invalid_profile;
    Check(gv::MeshVariantsFor(census).empty(), "rejected census: no variants");
}

// Gameplay object mesh pools (map 9 Bludger mines and Remembrall).
void GameplayMeshes() {
    for (unsigned m = 0; m <= 5; ++m) Check(!gv::CooksGameplayMeshes(m), "shipped rows cook no gameplay meshes");
    Check(gv::CooksGameplayMeshes(9) && !gv::CooksGameplayMeshes(7) && !gv::CooksGameplayMeshes(13), "only RemChase cooks the pools");
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    wand::Hp1ActorVisual a;
    a.actor_reference = 900;
    a.qualified_class_name = "Hub2.ThrownRemembrall";
    a.location_serialized = true;
    census.actors.push_back(a);
    const auto pools = gv::GameplayMeshesFor(9, census);
    Check(pools.size() == 7 && pools[0].mesh->kind == gv::Kind::remembrall && pools[0].reference == gv::MeshVariantReference(900, 0) &&
              pools[6].mesh->kind == gv::Kind::bludger_mine && pools[6].reference == gv::MeshVariantReference(900, 6) &&
              std::ranges::all_of(pools, [](const auto& p) { return p.anchor == 900 && gv::IsMeshVariantReference(p.reference); }),
          "RemChase: one Remembrall and six Bludger pool draws at the ThrownRemembrall");
    Check(gv::GameplayMeshesFor(7, census).empty(), "rows without pools get none");
    census.actors.push_back(a);
    Check(gv::GameplayMeshesFor(9, census).empty(), "an ambiguous anchor cooks no pool");

    std::vector<std::uint64_t> slots(3, 0);
    std::vector<std::uint64_t> alive{11, 12};
    auto got = gv::AssignPoolSlots(slots, alive);
    Check(got.size() == 2 && got[0] == 0U && got[1] == 1U, "pool: first free slots");
    alive = {12, 13, 14, 15};
    got = gv::AssignPoolSlots(slots, alive);
    Check(got[0] == 1U && got[1] == 0U && got[2] == 2U && !got[3], "pool: kept slot, reused slot, full pool");
    alive = {13, 13, 0};
    got = gv::AssignPoolSlots(slots, alive);
    Check(got[0] == 0U && !got[1] && !got[2] && slots == std::vector<std::uint64_t>{13, 0, 0}, "pool: duplicates and zero keys take no slot");

    // A meshed sample draws no core glow; its halo and trail stay.
    wf::World world;
    gv::Presenter presenter;
    presenter.Load(FakeClasses(), world);
    const gv::Sample mine{gv::Kind::bludger_mine, 5, {1, 2, 3}, true};
    presenter.Update(world, std::span(&mine, 1));
    Check(Live(world) == 1 && world.gameplay.size() == 2, "meshed mine: halo and one trail segment, no core");
    const gv::Sample ball{gv::Kind::remembrall, 1, {0, 0, 0}, true};
    presenter.Update(world, std::span(&ball, 1));
    Check(Live(world) == 0, "meshed Remembrall: trail only (the mine faded)");
}

void Owned(const std::filesystem::path& root) {
    const auto classes = gv::LoadClasses(root);
    for (const auto& name : gv::RequiredClasses()) {
        const auto* p = classes.Find(name);
        std::cout << "owned class " << name << ": " << (p ? "resolved" : "MISSING");
        if (p)
            std::cout << " primitive=" << int(p->render_primitive) << " rate=" << p->particles_per_sec.base
                      << " life=" << p->lifetime.base << " max=" << p->particles_max << " texture=" << p->texture;
        std::cout << '\n';
    }
    for (const char* n : {"hpparticle.bludger_halo", "hpparticle.bludger_fx", "hpparticle.bludger_explo", "hpparticle.quaffle_fx",
                          "hpparticle.crabfire", "hpparticle.smokeexplo_01", "hpparticle.doxie_fx", "hpparticle.sb_flyingleaves"})
        Check(classes.Find(n) != nullptr, std::string("owned class resolves: ") + n);
    // Every style that names a trail or follow class has one in the owned data.
    for (const auto& s : gv::Styles()) {
        Check(s.trail[0].empty() || classes.First(s.trail) != nullptr, std::string("owned trail for ") + std::string(s.label));
        Check(s.follow[0].empty() || classes.First(s.follow) != nullptr, std::string("owned follow for ") + std::string(s.label));
    }
    // Their textures resolve and decode into the particle atlas.
    const auto particle = root / "System/HPParticle.u";
    wf::World world;
    gv::Presenter presenter;
    presenter.Load(classes, world);
    auto atlas = pr::MakeAtlas(256, 256, 40, 4, 4);
    const auto keys = pr::WorldTextures(world);
    const auto report = pr::LoadAtlas(atlas, root, keys, particle);
    for (const auto& r : atlas.rejected_paths) std::cout << "owned gameplay texture REJECTED " << r << '\n';
    Check(report.requested >= 5 && report.rejected == 0, "owned gameplay textures decode");

    // Shard (3) / TriTube (4): which owned HPParticle classes use them; each draws its own geometry.
    const auto all = fx::LoadClassDefaults(particle);
    std::map<int, std::vector<std::string>> by_primitive;
    for (const auto& [name, layers] : all.classes) by_primitive[fx::ResolveParams(layers).render_primitive].push_back(name);
    for (const auto& [primitive, names] : by_primitive) {
        std::cout << "owned HPParticle primitive " << primitive << ": " << names.size();
        if (primitive >= 3) for (const auto& n : names) std::cout << ' ' << n;
        std::cout << '\n';
    }
    for (const int primitive : {3, 4}) {
        if (!by_primitive.contains(primitive)) continue;
        wf::World w;
        w.draw_enabled = true;
        w.clock = 2;
        const auto p = fx::ResolveParams(all.classes.at(by_primitive[primitive].front()));
        auto e = fx::MakeBurst(p, {0, 1.6F, -2}, 0, 1, 3);
        e.params.particles_max = 0;
        e.expires_at = -1;
        w.emitters.push_back(e);
        pr::Camera camera;
        camera.head = {0, 1.6F, 0};
        std::vector<pr::Vertex> vertices(pr::VertexCapacity({}));
        std::array<pr::Batch, 32> batches{};
        const auto s = pr::BuildDrawList(w, atlas, camera, {}, vertices.data(), vertices.size(), batches.data(), batches.size());
        Check(s.emitters_unsupported_primitive == 0, "owned primitive has geometry");
        if (s.particles) Check(primitive == 3 ? s.emitters_shard == 1 : s.emitters_tritube == 1, "owned primitive counted");
    }

    // Map 9: the chase the scene samples (mines appear at Draco, Remembrall path).
    const auto chase = wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_RemChase.unr");
    Check(chase.status == wand::Hp1ProfileStatus::ok, "owned Lev2_RemChase census");
    const auto m = hpvr::quest::remchase::ParseMetadata(chase);
    Check(m.valid && m.remembrall_path.points.size() >= 2 && m.arrows.size() == 5, "owned chase: Remembrall path and 5 arrow signs");
    // Map 9 pools: anchored at the one ThrownRemembrall; both retail meshes are
    // HProps.u SkeletalMesh exports with a sampleable animation (the cast cook needs one).
    const auto pools = gv::GameplayMeshesFor(9, chase);
    Check(pools.size() == 7 && pools[0].anchor == m.remembrall_reference, "owned RemChase pools anchor at the ThrownRemembrall");
    const auto props = wand::inspect_hp1_package_link_table(root / "System/HProps.u");
    Check(props.status == wand::Hp1ProfileStatus::ok, "owned HProps.u link table");
    for (const auto& g : gv::kGameplayMeshes) {
        const auto found = std::ranges::find_if(props.exports, [&](const auto& e) {
            std::string leaf = e.object_path.empty() ? std::string{} : e.object_path.back();
            for (auto& c : leaf) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return e.qualified_class_name == "Engine.SkeletalMesh" && leaf == g.mesh;
        });
        Check(found != props.exports.end(), "owned HProps.u export " + std::string(g.mesh));
        const auto skin = wand::load_hp1_skeletal_skin(root / "System/HProps.u", found->reference);
        Check(skin.status == wand::Hp1ProfileStatus::ok, "owned skin " + std::string(g.mesh) + ": " + skin.error);
        const auto anim = wand::load_hp1_animation(root / "System/HProps.u", skin.census.animation_reference);
        Check(anim.status == wand::Hp1ProfileStatus::ok && !anim.sequences.empty(), "owned animation of " + std::string(g.mesh));
        // One static frame, empty BoneIndices, one track per bone (the cast cook binds them in order).
        Check(anim.bones.size() == skin.bones.size() && !anim.moves.empty() && anim.moves[0].track_time > 0 &&
                  anim.moves[0].bone_indices.empty() && anim.moves[0].tracks.size() == skin.bones.size(),
              "owned " + std::string(g.mesh) + ": single static frame with one track per bone");
        std::cout << "owned gameplay mesh " << g.mesh << " ref=" << found->reference << " sequences=" << anim.sequences.size()
                  << " bones=" << skin.bones.size() << '\n';
    }
    // Map 11: the Forest Edge objects that shoot or trail.
    const auto fire2 = wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_Fire2.unr");
    Check(fire2.status == wand::Hp1ProfileStatus::ok, "owned Lev2_Fire2 census");
    std::map<std::string, unsigned> counts;
    for (const auto& a : fire2.actors) {
        std::string cls = a.qualified_class_name;
        for (auto& c : cls) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        ++counts[cls];
    }
    std::cout << "owned Lev2_Fire2 bushes=" << counts["hub2.spikybush"] << " doxies=" << counts["hog2.doxie1"]
              << " crabs=" << counts["hog2.firecrab"] << '\n';
    Check(counts["hub2.spikybush"] > 0 && counts["hog2.doxie1"] > 0 && counts["hog2.firecrab"] > 0, "owned Fire2 shooters and doxies");
    // Map 7: DragonBush bean spawners (bean arcs) and the no-thorns mesh the cook adds.
    const auto inc_b = wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_Inc_B.unr");
    Check(inc_b.status == wand::Hp1ProfileStatus::ok, "owned Lev2_Inc_B census");
    namespace sv = hpvr::quest::spawn_visuals;
    std::size_t beans = 0;
    for (const auto& s : sv::LoadSpawners(inc_b)) {
        if (s.kind != sv::SpawnKind::bean) continue;
        ++beans;
        const auto arc = sv::BuildSpawnArc(s, 17, [&](const sv::Vec3&) { return std::optional<float>(s.location[2] - 60); });
        gv::BeanFlight flight;
        flight.path.assign(arc.path.begin(), arc.path.end());
        flight.duration = arc.duration;
        Check(arc.duration > 0 && gv::BeanFlightPosition(flight, arc.duration * 0.5) && gv::BeanFlightPosition(flight, arc.duration + 1),
              "owned bean flight flies and rests");
    }
    Check(beans >= 3, "owned Inc_B bean spawners");
    hpvr::quest::mesh_swap::MeshSwapBoard board;
    Check(board.Load(inc_b) && board.RequiredMeshes() == std::vector<std::string>{"hpmodels.skspikybushnothornsmesh"},
          "owned Inc_B needs only the no-thorns mesh");
    const auto variants = gv::MeshVariantsFor(inc_b);
    std::size_t inc_b_bushes = 0;
    for (const auto& a : inc_b.actors) inc_b_bushes += a.qualified_class_name == "Hub2.SpikyBush";
    std::cout << "owned Inc_B variants=" << variants.size() << " bushes=" << inc_b_bushes << '\n';
    Check(!variants.empty() && variants.size() == inc_b_bushes, "owned Inc_B: one no-thorns variant per SpikyBush");
    const auto table = wand::inspect_hp1_package_link_table(root / "System/HPModels.u");
    Check(table.status == wand::Hp1ProfileStatus::ok, "owned HPModels.u link table");
    const auto mesh = std::ranges::find_if(table.exports, [](const auto& e) {
        std::string leaf = e.object_path.empty() ? std::string{} : e.object_path.back();
        for (auto& c : leaf) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return e.qualified_class_name == "Engine.SkeletalMesh" && leaf == "skspikybushnothornsmesh";
    });
    Check(mesh != table.exports.end(), "owned HPModels.u skspikybushnothornsMesh export");
    std::cout << "owned gameplay visuals: classes=" << classes.params.size() << " textures=" << report.requested << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    try {
        StylesTable();
        PresenterLifecycle();
        DrawsOnGpuPath();
        BeanFlights();
        MeshVariants();
        GameplayMeshes();
        if (argc == 2) Owned(std::filesystem::path(argv[1]));
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << " (after " << checks << " checks)\n";
        return 1;
    }
    std::cout << "quest_gameplay_visuals_tests: " << checks << " checks passed\n";
    return 0;
}
