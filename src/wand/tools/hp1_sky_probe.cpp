// Sky census of one map: the SkyZoneInfo's zone, the BSP surfaces that
// lie in it (the sky "room" that UE1 renders through PF_FakeBackdrop windows), and
// the backdrop windows themselves. A backdrop window drawn as an ordinary textured
// wall shows each window's own UVs: the rectangular sky seams.
#include "hpvr/hp1_gesture.h"
#include "hpvr/hp1_gesture_c.h"
#include "hpvr/hp1_package_linker.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <string>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: hpvr_hp1_sky_probe <data-root> <map.unr>\n";
        return EXIT_FAILURE;
    }
    using namespace hpvr::wand;
    const std::filesystem::path root(argv[1]), map(argv[2]);
    const auto topology = load_hp1_bsp_topology(map);
    const auto actors = inspect_hp1_actor_visuals(map);
    const auto scene = build_hp1_textured_bsp_scene(root, map, 0.02F, HPVR_HP1_BSP_MAX_SLICE_TRIANGLES);
    if (topology.status != Hp1ProfileStatus::ok || actors.status != Hp1ProfileStatus::ok ||
        scene.status != Hp1ProfileStatus::ok) {
        std::cerr << "sky_probe_status=failed error=" << topology.error << actors.error << scene.error << '\n';
        return EXIT_FAILURE;
    }
    const auto fold = [](std::string s) {
        for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        return s;
    };
    std::set<std::size_t> sky_zones;
    std::size_t sky_actors = 0;
    for (const auto& actor : actors.actors) {
        if (fold(actor.qualified_class_name) != "engine.skyzoneinfo" || !actor.location_serialized) continue;
        ++sky_actors;
        const auto zone = std::ranges::find(topology.zone_actor_references, actor.actor_reference);
        if (zone != topology.zone_actor_references.end())
            sky_zones.insert(static_cast<std::size_t>(zone - topology.zone_actor_references.begin()));
    }
    std::size_t sky_vertices = 0, backdrop_vertices = 0, invisible_backdrop = 0;
    std::map<std::string, std::size_t> sky_layers, backdrop_layers;
    for (const auto& vertex : scene.vertices) {
        if (vertex.node_index >= topology.nodes.size()) return EXIT_FAILURE;
        const auto& node = topology.nodes[vertex.node_index];
        const auto name = vertex.texture_layer < scene.texture_layer_names.size()
            ? scene.texture_layer_names[vertex.texture_layer] : std::string("?");
        if (sky_zones.contains(node.zone_indices[1])) {
            ++sky_vertices;
            ++sky_layers[name];
        } else if ((vertex.polygon_flags & 128U) != 0) {
            ++backdrop_vertices;
            if ((vertex.polygon_flags & 1U) != 0) ++invisible_backdrop;
            ++backdrop_layers[name];
        }
    }
    std::cout << "map=" << map.stem().string() << " sky_zone_actors=" << sky_actors
              << " sky_zones=" << sky_zones.size() << " sky_vertices=" << sky_vertices
              << " sky_faces=" << sky_layers.size() << " backdrop_vertices=" << backdrop_vertices
              << " backdrop_invisible=" << invisible_backdrop << '\n';
    for (const auto& [name, count] : sky_layers) std::cout << "  sky_layer=" << name << " vertices=" << count << '\n';
    for (const auto& [name, count] : backdrop_layers) std::cout << "  backdrop_layer=" << name << " vertices=" << count << '\n';
    return EXIT_SUCCESS;
}
