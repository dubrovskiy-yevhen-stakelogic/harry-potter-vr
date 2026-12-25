// BSP surface census of one owned map: every texture of the world and of the mover
// brushes with its resolved class, surface/texture PolyFlags, zone, area and a scene position to
// look at. Used to find translucent, modulated, mirrored, portal and procedural surfaces.
//   hpvr_quest_cook_audit surfaces <owned-root> <map> [all]
int SurfaceCensus(const fs::path& root, unsigned map, bool all) {
    namespace wand = hpvr::wand;
    const auto* descriptor = FindQuestMap(map);
    if (!descriptor) throw std::runtime_error("unknown map");
    const auto package = root / descriptor->package_path;
    hpvr_hp1_player_start_report start{};
    if (hpvr_hp1_load_player_start_utf8(package.string().c_str(), kMetersPerUnrealUnit, 0, &start) != HPVR_HP1_PROFILE_OK)
        throw std::runtime_error("owned player start is invalid");
    const float yaw = static_cast<float>(start.rotation_units[1]) * kTau / 65536.0F;
    const auto linked = wand::link_hp1_package_graph(root, package);
    if (linked.status != wand::Hp1PackageLinkStatus::ok) throw std::runtime_error("package link failed");
    const auto census = wand::inspect_hp1_actor_visuals(package);
    std::map<std::int32_t, const wand::Hp1ResolvedImport*> imports;
    const auto stem = AsciiFold(package.stem().string());
    for (const auto& i : linked.imports) if (AsciiFold(i.source_package) == stem) imports.emplace(i.source_reference, &i);
    std::map<std::string, fs::path> paths;
    for (const auto& p : linked.graph.packages) if (p.kind == wand::Hp1ResolvedPackageKind::data_package) paths.emplace(AsciiFold(p.package_name), p.path);
    std::map<std::int32_t, std::pair<std::string, std::uint32_t>> textures;
    const auto texture = [&](std::int32_t ref) -> const std::pair<std::string, std::uint32_t>& {
        if (const auto f = textures.find(ref); f != textures.end()) return f->second;
        std::string name = ref == 0 ? "null" : "local" + std::to_string(ref); std::uint32_t flags = 0;
        if (const auto i = imports.find(ref); i != imports.end()) {
            name = i->second->qualified_class_name + ":" + i->second->target_package;
            for (const auto& part : i->second->target_object_path) name += "." + part;
            if (const auto p = paths.find(AsciiFold(i->second->target_package)); p != paths.end()) {
                const auto t = wand::load_hp1_p8_texture(p->second, i->second->target_reference, false);
                if (t.status == wand::Hp1ProfileStatus::ok) flags = t.polygon_flags; else name += "(" + t.error + ")";
            }
        }
        return textures.emplace(ref, std::make_pair(name, flags)).first->second;
    };
    struct Group { unsigned triangles = 0, surfaces = 0; double area = 0; std::array<float, 3> lo{1e9F, 1e9F, 1e9F}, hi{-1e9F, -1e9F, -1e9F}, normal{}; };
    const auto dump = [&](const std::string& owner, const wand::Hp1BspTopology& t, bool world) {
        const auto mesh = wand::build_hp1_bsp_triangle_mesh(t, kMetersPerUnrealUnit);
        std::map<std::pair<unsigned, unsigned>, Group> groups;  // surface, zone
        for (const auto& tri : mesh.triangles) {
            const unsigned zone = world ? t.nodes[tri.node_index].zone_indices[1] : 0U;
            auto& g = groups[{tri.surface_index, zone}]; ++g.triangles;
            std::array<std::array<float, 3>, 3> p{};
            for (unsigned i = 0; i < 3; ++i) {
                const auto& q = tri.positions_m[i];
                p[i] = world ? RotateYaw({q.x - start.position_m[0], q.y - start.position_m[1], q.z - start.position_m[2]}, yaw)
                             : std::array<float, 3>{q.x, q.y, q.z};
                for (unsigned a = 0; a < 3; ++a) { g.lo[a] = std::min(g.lo[a], p[i][a]); g.hi[a] = std::max(g.hi[a], p[i][a]); }
            }
            const auto n = CrossVector(SubtractVector(p[1], p[0]), SubtractVector(p[2], p[0]));
            g.area += .5 * std::sqrt(DotVector(n, n));
            g.normal = world ? RotateYaw({tri.normal.x, tri.normal.y, tri.normal.z}, yaw) : std::array<float, 3>{tri.normal.x, tri.normal.y, tri.normal.z};
        }
        const auto axis = [&](std::int32_t index) {  // Unreal texture axis: which way the texels run
            if (index < 0 || std::size_t(index) >= t.vectors.size()) return std::string("-");
            const auto& v = t.vectors[std::size_t(index)]; std::ostringstream text;
            text << std::fixed << std::setprecision(2) << v.x << ',' << v.y << ',' << v.z; return text.str();
        };
        for (const auto& [key, g] : groups) {
            const auto& s = t.surfaces[key.first]; const auto& tex = texture(s.texture_reference);
            const bool odd = ((s.polygon_flags | tex.second) & 0x0C8006C5U) != 0 || tex.first.find("Fire.") == 0 || s.texture_reference == 0 ||
                (s.polygon_flags & 0x00400000U);
            if (!all && !odd) continue;
            std::cout << "SURF\t" << owner << "\ts" << key.first << "\tzone=" << key.second << "\tsurf=0x" << std::hex << s.polygon_flags
                      << "\ttex=0x" << tex.second << std::dec << '\t' << tex.first << "\ttris=" << g.triangles << std::fixed << std::setprecision(2)
                      << "\tarea=" << g.area << "\tlo=" << g.lo[0] << ',' << g.lo[1] << ',' << g.lo[2] << "\thi=" << g.hi[0] << ',' << g.hi[1] << ',' << g.hi[2]
                      << "\tn=" << g.normal[0] << ',' << g.normal[1] << ',' << g.normal[2] << "\ttu=" << axis(s.texture_u_vector_index) << "\ttv=" << axis(s.texture_v_vector_index) << "\tlm=" << s.light_map_index << '\n';
        }
    };
    const auto world = wand::load_hp1_bsp_topology(package);
    std::cout << "SURFACES\tmap=" << map << "\tpackage=" << descriptor->package_path << "\tzones=" << world.zone_count << '\n';
    for (std::size_t z = 0; z < world.zone_count && z < world.zone_actor_references.size(); ++z)
        for (const auto& a : census.actors) if (a.actor_reference == world.zone_actor_references[z]) {
            std::cout << "ZONE\t" << z << '\t' << a.qualified_class_name << '\t' << a.object_name;
            for (const auto& p : a.serialized_properties) {
                const auto n = AsciiFold(p.name);
                if (n == "region" || n == "level" || n == "location" || n == "rotation" || n == "tag") continue;
                std::cout << '\t' << p.name << '=';
                if (p.boolean_value_serialized) std::cout << p.boolean_value;
                else if (p.value.size() == 1) std::cout << unsigned(p.value[0]);
                else if (p.value.size() == 4) { float f = 0; std::memcpy(&f, p.value.data(), 4); std::cout << f; }
                else std::cout << p.value.size() << 'b';
            }
            std::cout << '\n';
        }
    dump("world", world, true);
    for (const auto& a : census.actors) {
        const auto cls = AsciiFold(a.qualified_class_name);
        if (cls.find("mover") == std::string::npos) continue;
        std::int32_t brush = 0;
        for (const auto& p : a.serialized_properties) if (AsciiFold(p.name) == "brush" && p.object_reference_serialized) brush = p.object_reference;
        if (brush <= 0) continue;
        const auto t = wand::load_hp1_brush_topology(package, brush);
        if (t.status == wand::Hp1ProfileStatus::ok) dump(a.object_name + "/" + a.tag, t, false);
    }
    return 0;
}
