// Quest 3 per-map budget at the worst point of the simulator route.
//
//   hpvr_quest_perf_budget <owned-root> <cook-dir> [first-map [last-map]]
//
// For each map (default 6-28): runs the campaign simulator plug-in from the
// owned census (carrying stars from map 0 the way the campaign does), turns
// PlayerStart plus every step target into a route sampled every 4 m, loads the
// private cook <cook-dir>/mapN/map-N.hpvc and evaluates, at each route point
// and 8 head yaws (Quest 3 field of view, 250 m far plane), what the renderer
// submits per eye: before (maps 0-5 path: whole world, every draw) and after
// the preview-row culling in quest_perf_budget.h. Particles are the world_fx
// billboards under the scene's particle budget plus torch and candle sprites;
// voices are the distinct ambient loops audible at the point (6 voices) and
// the 12 one-shot effect voices. Never writes into the installation.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_world_audio.h"
#include <iostream>

namespace {
using namespace hpvr::quest;
namespace fs = std::filesystem;
double Mib(std::uint64_t bytes) { return double(bytes) / (1024.0 * 1024.0); }
std::string Fixed(double value, int digits = 1) {
    std::ostringstream text; text << std::fixed << std::setprecision(digits) << value; return text.str();
}
perf::Vec3 ToScene(const hpvr::wand::Hp1BspVector& u, const hpvr_hp1_player_start_report& start, float yaw) {
    return RotateYaw({float(u.y) * kMetersPerUnrealUnit - start.position_m[0], float(u.z) * kMetersPerUnrealUnit - start.position_m[1],
                      -float(u.x) * kMetersPerUnrealUnit - start.position_m[2]}, yaw);
}

struct Frame { std::size_t draws{}, triangles{}, world_draws{}, torches{}, particles{}, voices{}; };
struct Worst { Frame before, after; perf::Vec3 point{}; std::size_t particles{}, voices{}, torches_in_range{}; };

int Map(const fs::path& root, const fs::path& cook_dir, unsigned id, std::uint32_t carried, std::uint32_t* stars_out) {
    const auto* row = FindQuestMap(id);
    const auto package = root / row->package_path;
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(package);
    if (census.status != hpvr::wand::Hp1ProfileStatus::ok) throw std::runtime_error("census " + std::to_string(id));
    playthrough::RunOptions options; options.necessity = false; options.carried_stars = carried; options.game_root = root;
    const auto result = playthrough::RunMap(id, census, playthrough::DefaultPlugins(), options);
    *stars_out = result.stars;
    hpvr_hp1_player_start_report start{};
    if (hpvr_hp1_load_player_start_utf8(package.string().c_str(), kMetersPerUnrealUnit, 0, &start) != HPVR_HP1_PROFILE_OK)
        throw std::runtime_error("player start " + std::to_string(id));
    const float yaw = float(start.rotation_units[1]) * kTau / 65536.0F;
    // Route: PlayerStart (scene origin), then every step target Harry walks to.
    std::map<std::string, const hpvr::wand::Hp1ActorVisual*> by_name;
    std::map<std::int32_t, const hpvr::wand::Hp1ActorVisual*> by_ref;
    for (const auto& a : census.actors) { by_name.emplace(AsciiFold(a.object_name), &a); by_ref.emplace(a.actor_reference, &a); }
    std::vector<perf::Vec3> route{{0, 0, 0}};
    for (const auto& t : result.trace) {
        using playthrough::StepKind;
        if (t.step.kind == StepKind::signal || t.step.kind == StepKind::dispatch || t.step.target.empty()) continue;
        const hpvr::wand::Hp1ActorVisual* actor = nullptr;
        if (t.step.target.starts_with('#')) { try { const auto f = by_ref.find(std::stoi(t.step.target.substr(1))); if (f != by_ref.end()) actor = f->second; } catch (...) {} }
        else if (const auto f = by_name.find(AsciiFold(t.step.target)); f != by_name.end()) actor = f->second;
        if (actor && actor->location_serialized) route.push_back(ToScene(actor->location_unreal, start, yaw));
    }
    const auto points = perf::SampleRoute(route, 4);
    // Cook.
    const auto path = cook_dir / ("map" + std::to_string(id)) / ("map-" + std::to_string(id) + ".hpvc");
    const auto fingerprint = cache::ComputeSourceFingerprint(root, id);
    cache::Reader reader(path, id, fingerprint);
    auto g = ReadPreparedGeometry(reader, 0);
    reader.Finish();
    std::string reason;
    if (!ValidatePreparedGeometry(g, &reason)) throw std::runtime_error("cook layout invalid: " + reason);
    // Culling set, as the scene builds it at load.
    const auto add_span = [&](perf::Bounds& b, std::uint64_t first, std::uint64_t count) {
        if (!count || first + count > g.vertices.size()) return;
        for (auto i = first; i < first + count; ++i) b.Add({g.vertices[i].position[0], g.vertices[i].position[1], g.vertices[i].position[2]});
    };
    const auto clusters = perf::BuildWorldClusters(std::span<const GpuVertex>(g.vertices), g.map_vertices);
    const auto& chunks = clusters.chunks;
    // Eye-relative sky (kMapGrounds rows): always clusters at the head of the index buffer.
    const auto sky_vertices = static_cast<std::uint32_t>(std::count_if(g.vertices.begin(), g.vertices.begin() + g.map_vertices,
        [](const GpuVertex& v) { return (v.polygon_flags & kBroomSkyFlag) != 0; }));
    std::uint32_t sky_indices = 0;
    for (const auto& c : chunks) if (c.always) sky_indices += c.count;
    if (HasGroundsRuntime(id) && sky_vertices != 36) throw std::runtime_error("grounds sky vertices " + std::to_string(id));
    if (sky_indices < sky_vertices) throw std::runtime_error("sky outside the always clusters " + std::to_string(id));
    std::vector<perf::Sphere> characters, doors, props, beans;
    std::uint64_t character_triangles = 0;
    std::vector<std::uint32_t> character_tris;
    for (const auto& d : g.characters) {
        perf::Bounds b;
        for (const auto& [name, clip] : d.clips) add_span(b, clip.first_vertex, std::uint64_t(clip.frame_count) * d.vertex_count);
        characters.push_back(perf::SphereOf(b)); character_tris.push_back(d.child_template ? 0 : d.vertex_count / 3);
        character_triangles += d.vertex_count / 3;
    }
    for (const auto& d : g.doors) { perf::Bounds b; add_span(b, d.first_vertex, d.vertex_count); doors.push_back(perf::SphereOf(b)); }
    for (const auto& p : g.challenge_props) {
        perf::Bounds b; add_span(b, p.first, p.count);
        if (p.animation_frames) add_span(b, p.animation_first, std::uint64_t(p.animation_frames) * p.count);
        if (p.settled_frames) add_span(b, p.settled_first, std::uint64_t(p.settled_frames) * p.count);
        add_span(b, p.broken_first, p.broken_count);
        props.push_back(perf::SphereOf(b));
    }
    for (const auto& b0 : g.beans) { perf::Bounds b; add_span(b, b0.first, std::uint64_t(b0.count) * b0.frames); beans.push_back(perf::SphereOf(b)); }
    std::vector<perf::Vec3> flame_positions; std::vector<float> flame_scales;
    std::size_t torches = 0;
    for (const auto& f : g.flames) { flame_positions.push_back(f.position); flame_scales.push_back(f.scale); torches += f.scale >= .5F; }
    // World effects under the scene's particle budget.
    world_fx::World fx;
    {
        particle_fx::Frame frame; frame.origin_m = {start.position_m[0], start.position_m[1], start.position_m[2]};
        frame.yaw = yaw; frame.meters_per_unit = kMetersPerUnrealUnit;
        auto particle_package = root / "System/HPParticle.u";
        if (!fs::exists(particle_package)) particle_package.clear();
        (void)world_fx::Load(fx, census, particle_package, frame);
        fx.draw_enabled = world_fx::DrawEnabledForMap(id);
        for (int i = 0; i < 60; ++i) world_fx::Advance(fx, 1.0F / 12);
    }
    auto atlas = particle_render::MakeAtlas(256, 256, 0, 2, 4);
    { const auto keys = particle_render::WorldTextures(fx); auto pkg = root / "System/HPParticle.u"; (void)particle_render::LoadAtlas(atlas, root, keys, pkg); }
    const particle_render::Budget particle_budget;
    std::vector<particle_render::Vertex> particle_vertices(particle_render::VertexCapacity(particle_budget));
    std::array<particle_render::Batch, 32> batches{};
    // Ambient loops.
    const auto sources = world_audio::CollectAmbientSources(census, hpvr::wand::inspect_hp1_package_link_table(package));
    Worst worst;
    std::vector<perf::DrawRange> ranges;
    std::vector<std::uint32_t> torch_keep;
    const ViewFov fov{-.87F, .87F, -.87F, .78F};
    for (const auto& base : points) {
        const perf::Vec3 eye{base[0], base[1] + .9F, base[2]};
        std::size_t audible = 0;
        {
            std::set<std::string> loops;
            for (const auto& s : sources) {
                const auto p = ToScene(hpvr::wand::Hp1BspVector{s.location_unreal[0], s.location_unreal[1], s.location_unreal[2]}, start, yaw);
                const float dx = p[0] - eye[0], dy = p[1] - eye[1], dz = p[2] - eye[2];
                if (dx * dx + dy * dy + dz * dz < s.radius_m * s.radius_m) loops.insert(s.sound.key());
            }
            audible = loops.size();
        }
        const auto dropped = perf::SelectTorchFlames(flame_positions, flame_scales, eye, perf::kQuest3Budget.torch_flames, perf::kTorchCullMeters, torch_keep);
        const auto in_range = torch_keep.size() + dropped;
        std::size_t candles = 0;
        for (const auto& f : g.flames) if (f.scale < .5F) {
            const float dx = f.position[0] - eye[0], dy = f.position[1] - eye[1], dz = f.position[2] - eye[2];
            candles += dx * dx + dy * dy + dz * dz <= 28 * 28;
        }
        for (int k = 0; k < 8; ++k) {
            const float head_yaw = float(k) * .785398F;
            ViewPose pose; pose.position = eye; pose.orientation = {0, std::sin(head_yaw * .5F), 0, std::cos(head_yaw * .5F)};
            Matrix4 vp{};
            if (!BuildViewProjection(pose, fov, 0, .05F, 250, &vp)) continue;
            const auto frustum = perf::FrustumFromMatrix(vp);
            particle_render::Camera camera; camera.head = eye;
            camera.right = {std::cos(head_yaw), 0, -std::sin(head_yaw)};
            const auto fx_stats = particle_render::BuildDrawList(fx, atlas, camera, particle_budget, particle_vertices.data(),
                particle_vertices.size(), batches.data(), batches.size());
            Frame before, after;
            before.world_draws = 1; before.triangles = g.map_vertices / 3;
            const auto stats = perf::VisibleWorldRanges(chunks, frustum, eye, ranges);
            after.world_draws = stats.ranges; after.triangles = stats.vertices / 3;
            std::uint64_t sky_drawn = 0;
            for (const auto& r : ranges) if (r.first < sky_indices) sky_drawn += std::min(r.first + r.count, sky_indices) - r.first;
            if (sky_drawn != sky_indices) throw std::runtime_error("eye-relative sky culled on map " + std::to_string(id));
            const auto rigid = [](const perf::Vec3& t) { return Matrix4{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, t[0], t[1], t[2], 1}; };
            const auto add = [&](const perf::Sphere& s, const Matrix4& m, std::size_t tris) {
                ++before.draws; before.triangles += tris;
                if (perf::Visible(frustum, perf::TransformSphere(m, s))) { ++after.draws; after.triangles += tris; }
            };
            for (std::size_t i = 0; i < g.challenge_props.size(); ++i) add(props[i], rigid({0, 0, 0}), g.challenge_props[i].count / 3);
            for (std::size_t i = 0; i < g.doors.size(); ++i) add(doors[i], rigid({0, 0, 0}), g.doors[i].vertex_count / 3);
            for (std::size_t i = 0; i < g.characters.size(); ++i) if (!g.characters[i].child_template) add(characters[i], rigid({0, 0, 0}), character_tris[i]);
            for (std::size_t i = 0; i < g.beans.size(); ++i) add(beans[i], rigid(BeanWorldPosition(g.beans[i])), g.beans[i].count / 3);
            for (const auto& k2 : g.knights) { ++before.draws; ++after.draws; before.triangles += k2.count / 3; after.triangles += k2.count / 3; }
            // Torches: 10 draws each before (no cull); batched into the candle draw after.
            before.draws += torches * perf::kTorchParticles * perf::kTorchQuadsPerParticle;
            before.torches = torches; after.torches = torch_keep.size();
            const bool sprites = candles || !torch_keep.empty();
            before.draws += candles ? 1 : 0; after.draws += sprites ? 1 : 0;
            before.draws += before.world_draws + fx_stats.batches + (g.glows.empty() ? 0 : 1);
            after.draws += after.world_draws + fx_stats.batches + (g.glows.empty() ? 0 : 1);
            const std::size_t particles = fx_stats.particles + torch_keep.size() * perf::kTorchParticles * perf::kTorchQuadsPerParticle + candles * 2;
            before.particles = fx_stats.particles + torches * perf::kTorchParticles * perf::kTorchQuadsPerParticle + candles * 2;
            after.particles = particles;
            before.voices = after.voices = audible;
            if (after.draws > worst.after.draws || (after.draws == worst.after.draws && after.triangles > worst.after.triangles)) {
                worst.after = after; worst.before = before; worst.point = eye;
            }
            worst.before.draws = std::max(worst.before.draws, before.draws);
            worst.before.triangles = std::max(worst.before.triangles, before.triangles);
            worst.particles = std::max(worst.particles, particles);
            worst.voices = std::max(worst.voices, audible);
            worst.torches_in_range = std::max(worst.torches_in_range, in_range);
        }
    }
    const auto& b = perf::kQuest3Budget;
    const double tex = Mib(g.textures.size()), lightmap = Mib(g.lightmaps.size()), vertex = Mib(g.vertices.size() * sizeof(GpuVertex)),
                 cook = Mib(fs::file_size(path));
    std::string over;
    const auto flag = [&](bool bad, const char* what) { if (bad) over += (over.empty() ? "" : ",") + std::string(what); };
    flag(worst.after.draws > b.draws_per_eye, "draws"); flag(worst.after.triangles > b.triangles_per_eye, "triangles");
    flag(tex > b.texture_mib, "textures"); flag(lightmap > b.lightmap_mib, "lightmap"); flag(vertex > b.vertex_mib, "vertex_buffer");
    flag(cook > b.cook_mib, "cook"); flag(torches > b.torch_flames, "torch_cap"); flag(worst.particles > b.particles, "particles"); flag(worst.voices > b.ambient_voices, "ambient_voices");
    std::cout << "PERF_BUDGET map=" << id << " stem=" << QuestLevelStem(row->package_path) << " route=" << result.mode
              << (result.passed ? "/PASS" : "/BLOCKED") << " points=" << points.size()
              << " worst=(" << Fixed(worst.point[0]) << "," << Fixed(worst.point[1]) << "," << Fixed(worst.point[2]) << ")"
              << " draws_before=" << worst.before.draws << " draws_after=" << worst.after.draws
              << " world_draws_after=" << worst.after.world_draws
              << " tris_before=" << worst.before.triangles << " tris_after=" << worst.after.triangles
              << " world_clusters=" << chunks.size() << " sky_vertices=" << sky_vertices << " torches=" << torches << " torches_in_range_max=" << worst.torches_in_range
              << " particles_max=" << worst.particles << " ambient_loops_max=" << worst.voices << "/" << b.ambient_voices
              << " effect_voices=" << effect_mix::kVoiceCount
              << " characters=" << g.characters.size() << " movers=" << g.doors.size() << " props=" << g.challenge_props.size()
              << " pickups=" << g.beans.size() << " texture_mib=" << Fixed(tex) << " lightmap_mib=" << Fixed(lightmap)
              << " vertex_mib=" << Fixed(vertex) << " cook_mib=" << Fixed(cook)
              << " status=" << (over.empty() ? "PASS" : "OVER:" + over) << '\n';
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.size() < 2 || args.size() > 4) {
            std::cerr << "usage: hpvr_quest_perf_budget <owned-root> <cook-dir> [first-map [last-map]]\n";
            return 2;
        }
        const fs::path root = fs::canonical(args[0]), cooks = fs::absolute(args[1]);
        const unsigned first = args.size() > 2 ? unsigned(std::stoul(args[2])) : 6;
        const unsigned last = args.size() > 3 ? unsigned(std::stoul(args[3])) : (args.size() > 2 ? first : 28);
        // Stars carry exactly as the campaign simulator carries them from map 0.
        std::uint32_t carried = 0;
        for (unsigned id = 0; id <= last && id < kQuestMaps.size(); ++id) {
            std::uint32_t stars = 0;
            if (id < first) {
                const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / FindQuestMap(id)->package_path);
                playthrough::RunOptions options; options.necessity = false; options.carried_stars = carried; options.game_root = root;
                stars = playthrough::RunMap(id, census, playthrough::DefaultPlugins(), options).stars;
            } else Map(root, cooks, id, carried, &stars);
            carried = (CarriesStarsIn(id) ? carried : 0) + stars;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "PERF_BUDGET=FAIL " << error.what() << '\n';
        return 1;
    }
}
