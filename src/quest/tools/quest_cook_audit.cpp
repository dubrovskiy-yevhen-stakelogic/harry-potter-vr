// Quest 3 performance figures and lossless cook recoder. Reads only the user-owned installation
// and private cooked scenes; it never writes into the installation and never prints game content.
//
//   hpvr_quest_cook_audit census <owned-root>
//       Per declared campaign map (shipped or not): world BSP triangles,
//       texture layers, lightmap atlas, actors/lights/sound emitters and the
//       package bytes of its dependency graph (audio = .uax + embedded; the
//       shared AllDialog.uax bank is reported once, not charged to a map).
//   hpvr_quest_cook_audit cook <owned-root> <map> <scene.hpvc>
//       Breakdown of one cooked scene (either schema): bytes per section,
//       baked-animation vertices per class, draw-call estimate, the share
//       that is identical-mesh duplication across instances.
//   hpvr_quest_cook_audit recode <owned-root> <map> <in.hpvc> <out.hpvc>
//       Re-encode an existing cook with the compact schema-2 payload (no
//       re-preparation), read it back and require bit-identical geometry.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <fstream>
#include <iostream>

namespace {
using namespace hpvr::quest;
namespace fs = std::filesystem;

double Mb(std::uint64_t bytes) { return double(bytes) / (1024.0 * 1024.0); }
std::string Fixed(double value, int digits = 1) {
    std::ostringstream text; text << std::fixed << std::setprecision(digits) << value; return text.str();
}

PreparedGeometry LoadCook(const fs::path& root, unsigned map, const fs::path& path, std::uint32_t* schema) {
    const auto fingerprint = cache::ComputeSourceFingerprint(root, map);
    {
        cache::Reader peek(path, map, fingerprint);
        if (schema) *schema = peek.U32();
    }
    cache::Reader reader(path, map, fingerprint);
    auto geometry = ReadPreparedGeometry(reader, 0);
    reader.Finish();
    std::string reason;
    if (!ValidatePreparedGeometry(geometry, &reason)) throw std::runtime_error("cook layout invalid: " + reason);
    return geometry;
}

template<class T> bool SameBytes(const std::vector<T>& a, const std::vector<T>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

int Cook(const fs::path& root, unsigned map, const fs::path& path) {
    std::uint32_t schema = 0;
    const auto g = LoadCook(root, map, path, &schema);
    const auto file_bytes = fs::file_size(path);
    const std::uint64_t vertex_bytes = g.vertices.size() * sizeof(GpuVertex);
    std::uint64_t door_vertices = 0, clip_vertices = 0, resident_frame_vertices = 0, bean_vertices = 0;
    for (const auto& d : g.doors) door_vertices += d.vertex_count;
    // Instances that share a class and mesh size carry the same baked clips in
    // a different rigid placement; model-space sharing would keep one copy.
    std::map<std::string, std::pair<unsigned, std::uint64_t>> per_class;
    std::uint64_t shareable = 0;
    std::map<std::pair<std::string, std::uint32_t>, std::uint64_t> first_instance;
    for (const auto& a : g.characters) {
        std::uint64_t frames = 0;
        for (const auto& [name, clip] : a.clips) frames += clip.frame_count;
        const auto v = std::uint64_t(a.vertex_count) * frames;
        clip_vertices += v; resident_frame_vertices += a.vertex_count;
        auto& entry = per_class[a.class_name]; ++entry.first; entry.second += v;
        const auto key = std::make_pair(a.class_name, a.vertex_count);
        if (first_instance.contains(key)) shareable += v; else first_instance.emplace(key, v);
    }
    for (const auto& b : g.beans) bean_vertices += std::uint64_t(b.count) * b.frames;
    const std::uint64_t world = g.map_vertices, fixtures = g.fixture_vertices;
    const auto line = [&](const char* key, std::uint64_t vertices) {
        std::cout << "COOK_VERTICES map=" << map << " part=" << key << " vertices=" << vertices
                  << " mb=" << Fixed(Mb(vertices * sizeof(GpuVertex))) << '\n';
    };
    std::cout << "COOK_FILE map=" << map << " schema=" << schema << " bytes=" << file_bytes
              << " mb=" << Fixed(Mb(file_bytes)) << '\n';
    std::cout << "COOK_SECTIONS map=" << map << " vertices_mb=" << Fixed(Mb(vertex_bytes))
              << " textures_mb=" << Fixed(Mb(g.textures.size())) << " texture_layers=" << g.texture_layers
              << " lightmap=" << g.lightmap_width << "x" << g.lightmap_height
              << " lightmap_mb=" << Fixed(Mb(g.lightmaps.size()))
              << " collision_tris=" << g.collision.size() << " aim_tris=" << g.prop_aim.size()
              << " collision_mb=" << Fixed(Mb((g.collision.size() + g.prop_aim.size()) * sizeof(CollisionTriangle))) << '\n';
    line("world_bsp", world); line("fixtures", fixtures); line("movers", door_vertices);
    line("character_clips", clip_vertices); line("pickups", bean_vertices);
    std::cout << "COOK_WORLD map=" << map << " bsp_triangles=" << world / 3 << " fixture_triangles=" << fixtures / 3
              << " fixture_actors=" << g.fixture_actors << " lightmaps=" << g.decoded_lightmaps
              << " textures=" << g.decoded_textures << " fallback_materials=" << g.fallback_materials << '\n';
    // Triangles submitted per eye in a typical frame: world + fixtures + one
    // animation frame per actor/mover/pickup (all are drawn every frame).
    std::uint64_t pickups_frame = 0;
    for (const auto& b : g.beans) pickups_frame += b.count;
    std::uint64_t knights_frame = 0;
    for (const auto& k : g.knights) knights_frame += k.count;
    // Fixture draws stop at the first knight; each knight draws one frame.
    const std::uint64_t static_fixtures = g.knights.empty() ? fixtures : g.knights.front().first - g.map_vertices;
    const auto drawn = world + static_fixtures + knights_frame + door_vertices + resident_frame_vertices + pickups_frame;
    const auto draws = 2 + g.doors.size() + g.characters.size() + g.beans.size() + g.knights.size() +
                       g.flames.size() + (g.glows.empty() ? 0 : 1);
    std::cout << "COOK_FRAME map=" << map << " triangles_per_eye=" << drawn / 3 << " draw_calls_per_eye=" << draws
              << " movers=" << g.doors.size() << " characters=" << g.characters.size() << " pickups=" << g.beans.size()
              << " knights=" << g.knights.size() << " props=" << g.challenge_props.size()
              << " flames=" << g.flames.size() << " glows=" << g.glows.size() << '\n';
    std::cout << "COOK_SHAREABLE map=" << map << " duplicate_instance_vertices=" << shareable
              << " mb=" << Fixed(Mb(shareable * sizeof(GpuVertex))) << '\n';
    std::vector<std::pair<std::uint64_t, std::string>> ranked;
    for (const auto& [name, entry] : per_class) ranked.push_back({entry.second, name});
    std::ranges::sort(ranked, std::greater<>());
    for (const auto& [vertices, name] : ranked)
        std::cout << "COOK_CLASS map=" << map << " class=" << name << " instances=" << per_class[name].first
                  << " clip_vertices=" << vertices << " mb=" << Fixed(Mb(vertices * sizeof(GpuVertex))) << '\n';
    return 0;
}

int Recode(const fs::path& root, unsigned map, const fs::path& input, const fs::path& output) {
    std::uint32_t schema = 0;
    const auto began = std::chrono::steady_clock::now();
    const auto original = LoadCook(root, map, input, &schema);
    const auto fingerprint = cache::ComputeSourceFingerprint(root, map);
    {
        cache::Writer writer(output, map, fingerprint);
        WritePreparedGeometry(writer, original);
        writer.Finish();
    }
    const auto encoded = std::chrono::steady_clock::now();
    std::uint32_t recoded_schema = 0;
    const auto decoded = LoadCook(root, map, output, &recoded_schema);
    const auto read_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - encoded).count();
    const bool same = SameBytes(original.vertices, decoded.vertices) && SameBytes(original.textures, decoded.textures) &&
        SameBytes(original.lightmaps, decoded.lightmaps) && SameBytes(original.collision, decoded.collision) &&
        SameBytes(original.prop_aim, decoded.prop_aim) && original.doors.size() == decoded.doors.size() &&
        original.characters.size() == decoded.characters.size() && original.beans.size() == decoded.beans.size();
    if (!same || recoded_schema != prepared_codec::kCompactSchema) {
        std::cout << "COOK_RECODE=FAIL map=" << map << '\n';
        return 1;
    }
    const auto before = fs::file_size(input), after = fs::file_size(output);
    std::cout << "COOK_RECODE=PASS map=" << map << " from_schema=" << schema << " before_mb=" << Fixed(Mb(before))
              << " after_mb=" << Fixed(Mb(after)) << " ratio=" << Fixed(double(before) / double(after), 2)
              << " encode_seconds=" << Fixed(std::chrono::duration<double>(encoded - began).count(), 2)
              << " read_seconds=" << Fixed(read_seconds, 2) << " identical=YES\n";
    return 0;
}

int Census(const fs::path& root) {
    {
        std::error_code missing;
        const auto bank = fs::file_size(root / "Sounds" / "AllDialog.uax", missing);
        std::cout << "CENSUS_SHARED_DIALOGUE package=AllDialog.uax mb=" << (missing ? std::string("absent") : Fixed(Mb(bank)))
                  << " loaded_by=name_on_every_map counted_in_map_audio=NO\n";
    }
    for (const auto& map : kQuestMaps) {
        const auto package = root / map.package_path;
        std::cout << "CENSUS_MAP map=" << map.id << " stem=" << QuestLevelStem(map.package_path)
                  << " shipped=" << (map.shipped ? "YES" : "NO") << " package_mb=" << Fixed(Mb(fs::file_size(package))) << '\n';
        const auto scene = hpvr::wand::build_hp1_textured_bsp_scene(root, package, kMetersPerUnrealUnit, kMaximumTriangles);
        if (scene.status == hpvr::wand::Hp1ProfileStatus::ok)
            std::cout << "CENSUS_BSP map=" << map.id << " triangles=" << scene.available_triangle_count
                      << " selected=" << scene.selected_triangle_count << " omitted=" << scene.omitted_triangle_count
                      << " texture_layers=" << scene.texture_layer_count
                      << " texture_mb=" << Fixed(Mb(scene.texture_rgba8.size()))
                      << " lightmap=" << scene.lightmap_width << "x" << scene.lightmap_height
                      << " lightmaps=" << scene.decoded_lightmap_count << " lightmap_texels=" << scene.lightmap_texel_count
                      << " lightmap_used_pct=" << Fixed(scene.lightmap_width ? 100.0 * double(scene.lightmap_texel_count) /
                             (double(scene.lightmap_width) * scene.lightmap_height) : 0.0)
                      << " static_lights=" << scene.lightmap_light_count
                      << " fallback_materials=" << scene.fallback_material_count << '\n';
        else std::cout << "CENSUS_BSP map=" << map.id << " status=FAILED\n";
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(package);
        if (census.status == hpvr::wand::Hp1ProfileStatus::ok) {
            std::size_t meshes = 0, lights = 0, sounds = 0;
            std::map<std::string, std::size_t> classes;
            for (const auto& actor : census.actors) {
                meshes += actor.mesh_reference != 0;
                lights += actor.light_type != 0 && actor.light_brightness != 0;
                sounds += actor.ambient_sound_reference != 0;
                ++classes[actor.qualified_class_name];
            }
            std::cout << "CENSUS_ACTORS map=" << map.id << " actors=" << census.actors.size() << " classes=" << classes.size()
                      << " mesh_overrides=" << meshes << " lights=" << lights << " ambient_sounds=" << sounds << '\n';
        } else std::cout << "CENSUS_ACTORS map=" << map.id << " status=FAILED\n";
        const auto graph = hpvr::wand::resolve_hp1_package_graph(root, package);
        if (graph.status == hpvr::wand::Hp1PackageGraphStatus::ok) {
            // AllDialog.uax is the shared dialogue bank: every map reaches it by
            // name (DeliverDialog/FindDialog, and the port's per-line loader) and
            // only the referenced lines are decoded. A map that also imports one
            // AllDialog sound directly must not be charged the whole bank, so it
            // is reported once, apart from each map's own audio.
            std::uint64_t textures = 0, sounds = 0, music = 0, code = 0, other = 0;
            bool imports_dialogue_bank = false;
            for (const auto& p : graph.packages) {
                if (p.kind != hpvr::wand::Hp1ResolvedPackageKind::data_package) continue;
                const auto ext = AsciiFold(p.path.extension().string());
                if (ext == ".uax" && AsciiFold(p.path.stem().string()) == "alldialog") {
                    imports_dialogue_bank = true;
                    continue;
                }
                const auto size = fs::file_size(p.path);
                (ext == ".utx" ? textures : ext == ".uax" ? sounds : ext == ".umx" ? music : ext == ".u" ? code : other) += size;
            }
            std::uint64_t embedded_wave = 0;
            const auto embedded = hpvr::wand::inspect_hp1_sound_assets(package);
            if (embedded.status == hpvr::wand::Hp1ProfileStatus::ok)
                for (const auto& s : embedded.sounds) embedded_wave += s.wave_bytes;
            std::cout << "CENSUS_PACKAGES map=" << map.id << " packages=" << graph.packages.size()
                      << " textures_mb=" << Fixed(Mb(textures)) << " sounds_mb=" << Fixed(Mb(sounds))
                      << " music_mb=" << Fixed(Mb(music)) << " code_mb=" << Fixed(Mb(code))
                      << " maps_mb=" << Fixed(Mb(other)) << " embedded_sounds=" << embedded.sounds.size()
                      << " embedded_wave_mb=" << Fixed(Mb(embedded_wave))
                      << " imports_shared_dialogue=" << (imports_dialogue_bank ? "YES" : "NO") << '\n';
        } else std::cout << "CENSUS_PACKAGES map=" << map.id << " status=FAILED\n";
    }
    return 0;
}
} // namespace

// Every actor of the owned map package next to every object of the cooked scene, both in Unreal
// units. Runtime objects carrying an actor reference are matched to it and the distance is printed;
// reference-less ones (flames, glows, knights) list their nearest owned actor. Output stays on the
// player's machine.
int Actors(const fs::path& root, unsigned map, const fs::path& path) {
    const auto* descriptor = FindQuestMap(map);
    if (!descriptor) throw std::runtime_error("unknown map");
    const auto package = root / descriptor->package_path;
    hpvr_hp1_player_start_report start{};
    if (hpvr_hp1_load_player_start_utf8(package.string().c_str(), kMetersPerUnrealUnit, 0, &start) != HPVR_HP1_PROFILE_OK ||
        start.status != HPVR_HP1_PROFILE_OK)
        throw std::runtime_error("owned player start is invalid");
    const float yaw = static_cast<float>(start.rotation_units[1]) * kTau / 65536.0F;
    const auto g = LoadCook(root, map, path, nullptr);
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(package);
    if (census.status != hpvr::wand::Hp1ProfileStatus::ok) throw std::runtime_error("actor census failed");
    // Scene metres (player-start relative, yaw-rotated) back to Unreal units.
    const auto to_unreal = [&](const std::array<float, 3>& p) {
        const auto w = RotateYaw(p, -yaw);
        const float x = w[0] + start.position_m[0], y = w[1] + start.position_m[1], z = w[2] + start.position_m[2];
        return std::array<float, 3>{-z / kMetersPerUnrealUnit, x / kMetersPerUnrealUnit, y / kMetersPerUnrealUnit};
    };
    std::map<std::int32_t, const hpvr::wand::Hp1ActorVisual*> by_ref;
    for (const auto& a : census.actors) by_ref[a.actor_reference] = &a;
    std::map<std::int32_t, std::vector<std::string>> drawn;  // owned actor -> runtime kinds
    const auto fmt = [](const std::array<float, 3>& p) {
        std::ostringstream s; s << std::fixed << std::setprecision(0) << p[0] << ',' << p[1] << ',' << p[2]; return s.str();
    };
    const auto dist = [](const std::array<float, 3>& a, const hpvr::wand::Hp1BspVector& b) {
        const float dx = a[0] - b.x, dy = a[1] - b.y, dz = a[2] - b.z; return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    const auto nearest = [&](const std::array<float, 3>& p) {
        const hpvr::wand::Hp1ActorVisual* best = nullptr; float d = 1e30F;
        for (const auto& a : census.actors) {
            const auto cls = AsciiFold(a.qualified_class_name);
            if (!a.location_serialized || cls == "engine.brush" || cls.ends_with("pathnode") || cls.ends_with("patrolpoint")) continue;
            const float e = dist(p, a.location_unreal); if (e < d) { d = e; best = &a; }
        }
        std::ostringstream s;
        if (best) s << best->actor_reference << ' ' << best->qualified_class_name << ' ' << best->object_name << " d=" << std::lround(d);
        return s.str();
    };
    const auto runtime = [&](const char* kind, std::int32_t ref, const std::string& name, const std::array<float, 3>& scene, const std::string& extra) {
        const auto u = to_unreal(scene);
        std::cout << "RT\t" << kind << '\t' << ref << '\t' << name << '\t' << fmt(u);
        if (const auto it = by_ref.find(ref); ref && it != by_ref.end()) {
            std::cout << "\towned=" << it->second->qualified_class_name << ' ' << it->second->object_name
                      << " d=" << std::lround(dist(u, it->second->location_unreal));
            drawn[ref].push_back(kind);
        } else std::cout << "\tnearest=" << nearest(u);
        std::cout << '\t' << extra << '\n';
    };
    std::cout << "AUDIT\tmap=" << map << "\tpackage=" << descriptor->package_path << "\tactors=" << census.actors.size()
              << "\tprops=" << g.challenge_props.size() << "\tcharacters=" << g.characters.size() << "\tmovers=" << g.doors.size()
              << "\tpickups=" << g.beans.size() << "\tknights=" << g.knights.size() << "\ttargets=" << g.targets.size()
              << "\tflames=" << g.flames.size() << "\tglows=" << g.glows.size() << "\tfixture_actors=" << g.fixture_actors << '\n';
    for (const auto& p : g.challenge_props) {
        const std::array<float, 3> c{(p.minimum[0] + p.maximum[0]) / 2, p.minimum[1], (p.minimum[2] + p.maximum[2]) / 2};
        std::ostringstream e; e << "bottom_center size_m=" << std::setprecision(3) << p.maximum[0] - p.minimum[0] << 'x'
                                << p.maximum[1] - p.minimum[1] << 'x' << p.maximum[2] - p.minimum[2]
                                << (p.breakable ? " breakable" : "") << (p.spell_target ? " spell_target" : "")
                                << (p.cauldron ? " cauldron" : "") << (p.savebook ? " savebook" : "");
        runtime("prop", p.reference, p.name, c, e.str());
    }
    for (const auto& c : g.characters)
        runtime("character", c.actor_reference, c.object_name + "(" + c.class_name + ")", c.base_origin,
                std::string(c.player ? "player " : "") + (c.enabled ? "" : "disabled ") + (c.child_template ? "template " : "") +
                "clips=" + std::to_string(c.clips.size()));
    for (const auto& d : g.doors) runtime("mover", d.actor_reference, d.initial_state, d.pivot,
        std::string(d.challenge ? "challenge " : "") + (d.collision_only ? "collision_only " : "") + "verts=" + std::to_string(d.vertex_count));
    for (const auto& b : g.beans) runtime(b.kind == 0 ? "bean" : b.kind == 1 ? "frog" : "card", b.actor_reference, "", b.position,
        "source=" + std::to_string(b.source_actor));
    for (const auto& k : g.knights) runtime("knight", 0, "", k.origin, "");
    for (const auto& t : g.targets) runtime("target", t.actor_reference, "",
        {(t.bounds_min[0] + t.bounds_max[0]) / 2, t.bounds_min[1], (t.bounds_min[2] + t.bounds_max[2]) / 2}, t.enabled ? "" : "disabled");
    for (const auto& f : g.flames) runtime("flame", 0, "", f.position, "");
    for (const auto& gl : g.glows) runtime("glow", 0, "", gl.position, "");
    for (const auto& a : census.actors) {
        const auto cls = AsciiFold(a.qualified_class_name);
        if (cls == "engine.brush" || cls == "engine.light" || cls.ends_with("pathnode") || cls.ends_with("patrolpoint")) continue;
        std::cout << "OWNED\t" << a.actor_reference << '\t' << a.qualified_class_name << '\t' << a.object_name << '\t'
                  << (a.location_serialized ? fmt({a.location_unreal.x, a.location_unreal.y, a.location_unreal.z}) : std::string("-"))
                  << "\tscene_m=" << [&] { const auto s = ActorLocalPosition(a, start, yaw); std::ostringstream o;
                         o << std::fixed << std::setprecision(2) << s[0] << ',' << s[1] << ',' << s[2]; return o.str(); }()
                  << "\tyaw=" << a.rotation_units[1] << "\tscale=" << a.draw_scale
                  << "\tmesh=" << (a.mesh_serialized ? std::to_string(a.mesh_reference) : std::string("class"))
                  << "\tdrawtype=" << (a.draw_type_serialized ? std::to_string(a.draw_type) : std::string("class"))
                  << "\thidden=" << (a.hidden_serialized ? (a.hidden ? "1" : "0") : "class")
                  << "\ttag=" << a.tag << "\tevent=" << a.event << "\tstate=" << a.initial_state << "\tdrawn=";
        if (const auto it = drawn.find(a.actor_reference); it != drawn.end())
            for (std::size_t i = 0; i < it->second.size(); ++i) std::cout << (i ? "," : "") << it->second[i];
        else std::cout << '-';
        std::cout << '\n';
    }
    return 0;
}

#include "quest_surface_census.inl"

// Collision triangles of a cook near a point: which walls Harry
// (capsule radius kPlayerCapsuleRadiusMeters) meets at (x, z) between y and
// y + 1.6 m, attributed to the challenge prop whose bounds hold the triangle.
//   hpvr_quest_cook_audit collision <owned-root> <map> <scene.hpvc> <x> <y> <z> <radius>
int CollisionNear(const fs::path& root, unsigned map, const fs::path& path, float x, float y, float z, float radius) {
    const auto g = LoadCook(root, map, path, nullptr);
    std::map<std::string, unsigned> per_owner;
    unsigned walls = 0, floors = 0;
    for (const auto& t : g.collision) {
        if (t.maximum[1] < y + 0.05F || t.minimum[1] > y + 1.6F) continue;
        if (t.maximum[0] < x - radius || t.minimum[0] > x + radius || t.maximum[2] < z - radius || t.minimum[2] > z + radius) continue;
        const bool walkable = std::abs(t.normal[1]) >= kWalkableNormalY;
        (walkable ? floors : walls)++;
        std::string owner = "world";
        for (const auto& p : g.challenge_props) {
            bool inside = true;
            for (unsigned a = 0; a < 3; ++a)
                if (t.minimum[a] < p.minimum[a] - 0.01F || t.maximum[a] > p.maximum[a] + 0.01F) inside = false;
            if (inside) { owner = p.name + "#" + std::to_string(p.reference); break; }
        }
        if (!walkable) ++per_owner[owner];
        if (!walkable && per_owner[owner] <= 3)
            std::cout << "WALL	owner=" << owner << "	min=" << Fixed(t.minimum[0], 2) << ',' << Fixed(t.minimum[1], 2) << ',' << Fixed(t.minimum[2], 2)
                      << "	max=" << Fixed(t.maximum[0], 2) << ',' << Fixed(t.maximum[1], 2) << ',' << Fixed(t.maximum[2], 2) << '\n';
    }
    for (const auto& [owner, n] : per_owner) std::cout << "OWNER	" << owner << "	walls=" << n << '\n';
    std::cout << "COLLISION_NEAR walls=" << walls << " floors=" << floors << " total_triangles=" << g.collision.size() << '\n';
    return 0;
}

// Everything that crosses the vertical line at (x, z): collision
// triangles (height, normal y) and drawn map triangles (height, polygon flags).
//   hpvr_quest_cook_audit column <owned-root> <map> <scene.hpvc> <x> <z>
int Column(const fs::path& root, unsigned map, const fs::path& path, float x, float z) {
    const auto g = LoadCook(root, map, path, nullptr);
    float h = 0;
    for (const auto& t : g.collision)
        if (CollisionTriangleHeightAtXZ(t, x, z, &h))
            std::cout << "COLLISION\ty=" << Fixed(h, 3) << "\tny=" << Fixed(t.normal[1], 3) << '\n';
    for (std::size_t i = 0; i + 2 < g.vertices.size(); i += 3) {
        CollisionTriangle t{};
        for (unsigned k = 0; k < 3; ++k)
            for (unsigned a = 0; a < 3; ++a) t.vertices[k][a] = g.vertices[i + k].position[a];
        if (!CollisionTriangleHeightAtXZ(t, x, z, &h)) continue;
        std::cout << (i < g.map_vertices ? "MAP" : "PROP") << "\ty=" << Fixed(h, 3) << "\tflags=0x" << std::hex
                  << g.vertices[i].polygon_flags << std::dec << "\tlayer=" << g.vertices[i].texture_layer << "\tvertex=" << i << '\n';
    }
    return 0;
}

// Solid-space check for many points (lines "label x y z" in scene metres): the
// nearest drawn map surface below and above each point. A point with neither is outside the
// level's hull, i.e. in solid BSP, where retail Harry and his spells cannot reach.
//   hpvr_quest_cook_audit voidcheck <owned-root> <map> <scene.hpvc> <points.txt>
int VoidCheck(const fs::path& root, unsigned map, const fs::path& path, const fs::path& points) {
    const auto g = LoadCook(root, map, path, nullptr);
    std::ifstream in(points);
    std::string label; float x = 0, y = 0, z = 0;
    while (in >> label >> x >> y >> z) {
        float below = -1e9F, above = 1e9F, floor = -1e9F, h = 0;
        for (std::size_t i = 0; i + 2 < g.map_vertices; i += 3) {
            CollisionTriangle t{};
            for (unsigned k = 0; k < 3; ++k)
                for (unsigned a = 0; a < 3; ++a) t.vertices[k][a] = g.vertices[i + k].position[a];
            if (!CollisionTriangleHeightAtXZ(t, x, z, &h)) continue;
            if (h <= y + .25F) below = std::max(below, h); else above = std::min(above, h);
        }
        for (const auto& t : g.collision)
            if (std::abs(t.normal[1]) >= kWalkableNormalY && CollisionTriangleHeightAtXZ(t, x, z, &h) && h <= y + .25F) floor = std::max(floor, h);
        std::cout << "VOID\t" << label << "\t" << Fixed(x, 2) << ',' << Fixed(y, 2) << ',' << Fixed(z, 2)
                  << "\tmap_below=" << (below > -1e8F ? Fixed(below, 2) : std::string("none"))
                  << "\tmap_above=" << (above < 1e8F ? Fixed(above, 2) : std::string("none"))
                  << "\tfloor=" << (floor > -1e8F ? Fixed(floor, 2) : std::string("none"))
                  << "\tsolid_space=" << (below < -1e8F && above > 1e8F ? 1 : 0);
        if (const auto hash = label.rfind('#'); hash != std::string::npos)
            for (const auto& p : g.challenge_props)
                if (std::to_string(p.reference) == label.substr(hash + 1))
                    std::cout << "\tbox=" << Fixed(p.minimum[0], 2) << ',' << Fixed(p.minimum[1], 2) << ',' << Fixed(p.minimum[2], 2) << ".."
                              << Fixed(p.maximum[0], 2) << ',' << Fixed(p.maximum[1], 2) << ',' << Fixed(p.maximum[2], 2)
                              << "\tspell_target=" << p.spell_target;
        std::cout << '\n';
    }
    return 0;
}

// UModel::PointRegion on the retail world BSP for many points (lines
// "label x y z" in Unreal units): the leaf and zone that hold each point. leaf=-1 is
// solid space (outside every room), where retail Harry and his spells cannot reach.
//   hpvr_quest_cook_audit pointregion <owned-root> <map> <points-uu.txt>
int PointRegion(const fs::path& root, unsigned map, const fs::path& points) {
    const auto* descriptor = FindQuestMap(map);
    if (!descriptor) throw std::runtime_error("unknown map");
    const auto world = hpvr::wand::load_hp1_bsp_topology(root / descriptor->package_path);
    if (world.nodes.empty()) throw std::runtime_error("no world BSP");
    std::ifstream in(points);
    std::string label; float x = 0, y = 0, z = 0;
    while (in >> label >> x >> y >> z) {
        std::int32_t node = 0, parent = 0; bool front = false;
        while (node >= 0 && std::size_t(node) < world.nodes.size()) {
            parent = node; const auto& p = world.nodes[std::size_t(node)].plane;
            front = p[0] * x + p[1] * y + p[2] * z - p[3] >= 0;
            node = front ? world.nodes[std::size_t(node)].front_node_index : world.nodes[std::size_t(node)].back_node_index;
        }
        const auto& n = world.nodes[std::size_t(parent)];
        std::cout << "REGION\t" << label << "\tleaf=" << n.leaf_indices[front ? 1 : 0] << "\tzone=" << unsigned(n.zone_indices[front ? 1 : 0])
                  << "\tsolid=" << (n.leaf_indices[front ? 1 : 0] < 0 ? 1 : 0) << '\n';
    }
    return 0;
}

int main(int argc, char** argv) {
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.size() >= 3 && args[0] == "surfaces") return SurfaceCensus(fs::canonical(args[1]), unsigned(std::stoul(args[2])), args.size() > 3);
        if (args.size() == 2 && args[0] == "census") return Census(fs::canonical(args[1]));
        if (args.size() == 4 && args[0] == "actors") return Actors(fs::canonical(args[1]), unsigned(std::stoul(args[2])), args[3]);
        if (args.size() == 8 && args[0] == "collision")
            return CollisionNear(fs::canonical(args[1]), unsigned(std::stoul(args[2])), args[3], std::stof(args[4]), std::stof(args[5]), std::stof(args[6]), std::stof(args[7]));
        if (args.size() == 4 && args[0] == "pointregion")
            return PointRegion(fs::canonical(args[1]), unsigned(std::stoul(args[2])), args[3]);
        if (args.size() == 5 && args[0] == "voidcheck")
            return VoidCheck(fs::canonical(args[1]), unsigned(std::stoul(args[2])), args[3], args[4]);
        if (args.size() == 6 && args[0] == "column")
            return Column(fs::canonical(args[1]), unsigned(std::stoul(args[2])), args[3], std::stof(args[4]), std::stof(args[5]));
        if (args.size() == 4 && args[0] == "cook") return Cook(fs::canonical(args[1]), unsigned(std::stoul(args[2])), args[3]);
        if (args.size() == 5 && args[0] == "recode") {
            const fs::path root = fs::canonical(args[1]), output = fs::absolute(args[4]);
            const auto rel = output.lexically_relative(root);
            if (!rel.empty() && *rel.begin() != "..") throw std::runtime_error("output must be outside the installation");
            return Recode(root, unsigned(std::stoul(args[2])), args[3], output);
        }
        std::cerr << "usage: hpvr_quest_cook_audit census <root> | cook <root> <map> <scene> | recode <root> <map> <in> <out>\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "COOK_AUDIT=FAIL " << error.what() << '\n';
        return 1;
    }
}
