// hpvr_quest_playthrough_sim <HP install> [--maps 0-6] [--explore] [--dump <id>]
//                            [--report <file.md>] [--no-necessity] [--remchase-sweep]
// Drives each map's critical path on owned data and proves its exit.
// Reads the install only; writes nothing but the optional report.
#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_remchase.h"
#include "hpvr/quest_playthrough_sim.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace hpvr::quest;
using namespace hpvr::quest::playthrough;

namespace {
std::vector<unsigned> ParseMaps(const std::string& text) {
    std::vector<unsigned> ids;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto comma = text.find(',', start);
        const auto part = text.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if (const auto dash = part.find('-'); dash != std::string::npos) {
            const auto a = static_cast<unsigned>(std::stoul(part.substr(0, dash)));
            const auto b = static_cast<unsigned>(std::stoul(part.substr(dash + 1)));
            for (unsigned i = a; i <= b; ++i) ids.push_back(i);
        } else if (!part.empty()) ids.push_back(static_cast<unsigned>(std::stoul(part)));
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return ids;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: hpvr_quest_playthrough_sim <HP install> [--maps 0-6] [--explore] [--dump <id>] "
                     "[--report <file.md>] [--no-necessity]\n";
        return 2;
    }
    const std::filesystem::path root(argv[1]);
    std::vector<unsigned> maps{0, 1, 2, 3, 4, 5, 6};
    std::string report;
    bool explore = false, minimize = false, remchase_sweep = false;
    RunOptions options;
    options.game_root = root;  // runtimes and rooted proofs read class defaults from the install
    int dump = -1;
    bool classes = false, zones = false;
    std::string props;
    int skip = 0;
    try {
        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--maps" && i + 1 < argc) maps = ParseMaps(argv[++i]);
            else if (arg == "--report" && i + 1 < argc) report = argv[++i];
            else if (arg == "--dump" && i + 1 < argc) dump = std::stoi(argv[++i]);
            else if (arg == "--classes" && i + 1 < argc) { dump = std::stoi(argv[++i]); classes = true; }
            else if (arg == "--zones" && i + 1 < argc) { dump = std::stoi(argv[++i]); zones = true; }
            else if (arg == "--props" && i + 2 < argc) { dump = std::stoi(argv[++i]); props = argv[++i]; }
            else if (arg == "--explore") explore = true;
            else if (arg == "--minimize") minimize = true;
            else if (arg == "--no-necessity") options.necessity = false;
            else if (arg == "--skip" && i + 1 < argc) skip = std::stoi(argv[++i]);
            else if (arg == "--remchase-sweep") remchase_sweep = true;
            else { std::cerr << "unknown argument " << arg << '\n'; return 2; }
        }
    } catch (const std::exception&) { std::cerr << "bad map list\n"; return 2; }

    if (remchase_sweep) {
        // Map 9 chase controller over seeds, hesitation and a missed GameBump window.
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(FindQuestMap(9)->package_path));
        bool won = true;
        for (const bool skip_intro : {false, true})
            for (const bool miss : {false, true})
                for (const float hesitate : {0.0F, 5.0F, 20.0F, 60.0F})
                    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
                        RemChaseProofOptions o;
                        o.seed = seed * 7919U;
                        o.skip_intro = skip_intro;
                        o.miss_first_bump_window = miss;
                        o.hesitate_seconds = hesitate;
                        const auto r = ProveRemChase(census, o);
                        won &= r.proof.passed;
                        if (std::getenv("HPVR_REMCHASE_TIMELINE"))
                            for (const auto& line : r.timeline) std::cout << "  " << line << '\n';
                        std::cout << "REMCHASE skip_intro=" << skip_intro << " miss=" << miss << " hesitate=" << hesitate
                                  << " seed=" << o.seed << " result=" << (r.proof.passed ? "WON" : "FAIL") << " t=" << r.chase_seconds
                                  << " bumps=" << r.passive_bumps << " windows=" << r.bump_windows << " timeouts=" << r.bump_timeouts
                                  << " mines=" << r.mines_dropped << '/' << r.mines_hit << " walls=" << r.wall_hits
                                  << " taunts=" << r.taunts << " wrongway=" << r.wrong_way << " health=" << r.health
                                  << (r.proof.passed ? std::string{} : " error=" + r.proof.error) << '\n';
                    }
        std::cout << "REMCHASE_SWEEP=" << (won ? "PASS" : "FAIL") << '\n';
        return won ? 0 : 1;
    }
    if (dump >= 0) {
        const auto* row = FindQuestMap(static_cast<unsigned>(dump));
        if (!row) { std::cerr << "map " << dump << " is not in the campaign table\n"; return 2; }
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
        if (!props.empty()) {
            for (const auto& a : census.actors) {
                std::string lower = a.object_name, cls = a.qualified_class_name;
                for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                for (auto& c : cls) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (lower != props && cls.find(props) == std::string::npos) continue;
                std::cout << a.actor_reference << ' ' << a.object_name << ' ' << a.qualified_class_name << " tag=" << a.tag
                          << " event=" << a.event << " loc=" << a.location_unreal.x << ',' << a.location_unreal.y << ','
                          << a.location_unreal.z << '\n';
                for (const auto& p : a.serialized_properties) {
                    std::cout << "  " << p.name << '[' << p.array_index << "]";
                    if (p.text_value_serialized) std::cout << " text=" << p.text_value;
                    if (p.boolean_value_serialized) std::cout << " bool=" << p.boolean_value;
                    if (p.object_reference_serialized) {
                        std::cout << " obj=" << p.object_reference;
                        for (std::size_t k = 0; k < p.object_path.size(); ++k) std::cout << (k ? "." : " path=") << p.object_path[k];
                    }
                    if (!p.value.empty() && p.value.size() <= 4) {
                        std::cout << " bytes=";
                        for (const auto b : p.value) std::cout << static_cast<unsigned>(b) << ' ';
                    }
                    std::cout << '\n';
                }
            }
            return 0;
        }
        if (zones) {
            // BSP zone of each gameplay actor plus the zone adjacency (nodes
            // whose two sides are different non-solid zones). Movers are not
            // BSP, so a door shows as the zone pair its portal joins.
            const auto topology = hpvr::wand::load_hp1_bsp_topology(root / std::string(row->package_path));
            if (topology.status != hpvr::wand::Hp1ProfileStatus::ok) { std::cerr << "bsp: " << topology.error << '\n'; return 1; }
            const auto zone_at = [&](float x, float y, float z) -> int {
                std::int32_t index = 0;
                for (std::size_t step = 0; step < 4096; ++step) {
                    if (index < 0 || static_cast<std::size_t>(index) >= topology.nodes.size()) return -1;
                    const auto& node = topology.nodes[static_cast<std::size_t>(index)];
                    const double side = double(x) * node.plane[0] + double(y) * node.plane[1] + double(z) * node.plane[2] - node.plane[3];
                    const bool front = side >= 0;
                    index = front ? node.front_node_index : node.back_node_index;
                    if (index == -1) return node.zone_indices[front ? 1U : 0U];
                }
                return -1;
            };
            std::map<std::pair<int, int>, unsigned> edges;
            for (const auto& node : topology.nodes) {
                const int a = node.zone_indices[0], b = node.zone_indices[1];
                if (a != b && a != 0 && b != 0) {
                    ++edges[{std::min(a, b), std::max(a, b)}];
                    double cx = 0, cy = 0, cz = 0;
                    unsigned n = 0;
                    for (std::size_t v = 0; v < node.vertex_count; ++v) {
                        const auto pool = static_cast<std::size_t>(node.vertex_pool_index) + v;
                        if (node.vertex_pool_index < 0 || pool >= topology.vertices.size()) break;
                        const auto p = topology.vertices[pool].point_index;
                        if (p < 0 || static_cast<std::size_t>(p) >= topology.points.size()) break;
                        cx += topology.points[static_cast<std::size_t>(p)].x;
                        cy += topology.points[static_cast<std::size_t>(p)].y;
                        cz += topology.points[static_cast<std::size_t>(p)].z;
                        ++n;
                    }
                    if (n) std::cout << "portal " << std::min(a, b) << '-' << std::max(a, b) << " at " << int(cx / n) << ','
                                     << int(cy / n) << ',' << int(cz / n) << '\n';
                }
            }
            std::cout << "zones " << topology.zone_count << '\n';
            for (const auto& [pair, count] : edges) std::cout << "edge " << pair.first << '-' << pair.second << " nodes=" << count << '\n';
            for (const auto& a : census.actors) {
                std::string cls = a.qualified_class_name;
                for (auto& c : cls) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                static const char* kinds[] = {"trigger", "mover", "cutscene", "fireseed", "boulder", "basestation", "savepoint",
                                              "harrypotter.harry", "cutmark", "playerstart", "chest", "zoneinfo", "firecrab", "doxie"};
                if (std::none_of(std::begin(kinds), std::end(kinds), [&](const char* k) { return cls.find(k) != std::string::npos; })) continue;
                const auto& l = a.location_unreal;
                std::cout << "zone " << zone_at(l.x, l.y, l.z) << " below " << zone_at(l.x, l.y, l.z - 40) << ' ' << a.object_name << ' '
                          << a.qualified_class_name << " tag=" << a.tag << " event=" << a.event << " loc=" << l.x << ',' << l.y << ',' << l.z << '\n';
            }
            for (std::size_t z = 0; z < topology.zone_actor_references.size() && z < topology.zone_count; ++z)
                std::cout << "zoneinfo " << z << " ref=" << topology.zone_actor_references[z] << '\n';
            return 0;
        }
        if (classes) {
            std::map<std::string, unsigned> counts;
            for (const auto& a : census.actors) ++counts[a.qualified_class_name];
            for (const auto& [name, count] : counts) std::cout << count << ' ' << name << '\n';
            const auto nav = hpvr::wand::inspect_hp1_navigation(root / std::string(row->package_path));
            std::cout << "reachspecs " << nav.paths.size() << ' ' << nav.error << '\n';
            return 0;
        }
        Session session;
        std::string error;
        if (!session.Load(row->id, census, &error)) { std::cerr << "load failed: " << error << ' ' << census.error << '\n'; return 1; }
        std::cout << DescribeGraph(session);
        return 0;
    }

    const auto plugins = DefaultPlugins();
    std::vector<SimResult> results;
    std::uint32_t stars_so_far = 0;
    bool all = true;
    for (const auto id : maps) {
        const auto* row = FindQuestMap(id);
        if (!row) { std::cerr << "map " << id << " is not in the campaign table\n"; all = false; continue; }
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / std::string(row->package_path));
        options.carried_stars = stars_so_far;
        SimResult result;
        if (skip > 0 && plugins.Find(id) && !plugins.Find(id)->route.empty()) {
            auto plugin = *plugins.Find(id);
            plugin.route.erase(plugin.route.begin() + std::min<std::ptrdiff_t>(skip - 1, static_cast<std::ptrdiff_t>(plugin.route.size()) - 1));
            result = RunRoute(id, census, plugin, options);
        } else result = explore ? Explore(id, census, options, plugins.Find(id)) : RunMap(id, census, plugins, options);
        if (!result.loaded && result.error.empty()) result.error = census.error;
        stars_so_far = (CarriesStarsIn(id) ? stars_so_far : 0) + result.stars;
        std::cout << "PLAYTHROUGH map=" << id << " stem=" << result.map_stem << " mode=" << result.mode
                  << " exit=" << (result.exit.reached ? result.exit.stem : "NONE") << " via=" << result.exit.source
                  << " steps=" << result.trace.size() << " stars=" << result.stars
                  << " status=" << (result.passed ? "PASS" : "BLOCKED") << '\n';
        for (const auto& b : result.blockers) std::cout << "  BLOCKER " << b.exit << ": " << b.reason << '\n';
        if (minimize && result.passed && result.mode == "explore") {
            std::vector<Step> route;
            for (const auto& t : result.trace) route.push_back(t.step);
            MapPlugin settings;
            if (const auto* plugin = plugins.Find(id)) settings = *plugin;
            settings.auto_signal_actors = true;
            for (const auto& step : MinimizeRoute(id, census, route, settings, options))
                std::cout << "  MINIMAL kind=" << static_cast<int>(step.kind) << " target=" << step.target << " spell=" << step.spell << '\n';
        }
        all &= result.passed;
        results.push_back(std::move(result));
    }
    if (!report.empty()) {
        std::ofstream out(report, std::ios::binary);
        out << "# HPVR headless playthrough simulator\n\n"
            << "Generated by `hpvr_quest_playthrough_sim` from the owned install `" << root.string() << "` (read only).\n"
            << "Each map loads its MapEventGraph, CutScene scripts and triggers from the census, drives the critical path "
               "and must reach the retail exit named by the campaign table.\n\n";
        out << FormatReport(results);
        if (!out) { std::cerr << "could not write " << report << '\n'; return 1; }
    }
    std::cout << "PLAYTHROUGH_SIM=" << (all ? "PASS" : "BLOCKED") << " maps=" << results.size() << '\n';
    return all ? 0 : 1;
}
