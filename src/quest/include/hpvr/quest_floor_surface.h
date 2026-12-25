#pragma once

// Texture.FootstepSound of the floor under Harry (BaseHarry.PlayFootStep HitTexture):
// Hub4 guards hear stone and wood steps at 192 uu, rug steps at 64 uu and nothing else. The level
// BSP is parsed at load anyway, so the surface needs no cooked byte.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_sneak_ai.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::sneak {

struct TextureSurface {
    std::string_view texture;
    Surface surface;
};
// Every retail texture whose FootstepSound differs from FOOTSTEP_Stone (the class default).
inline constexpr std::array<TextureSurface, 45> kTextureSurfaces{{
    {"3rdwood1_b", Surface::Wood}, {"barknrope", Surface::Wood}, {"bluebark", Surface::Wood},
    {"bluecarp_lev1", Surface::Rug}, {"brownbark", Surface::Wood}, {"brownbark00", Surface::Wood},
    {"brownbark01", Surface::Wood}, {"brownbarkinside", Surface::Wood}, {"brownbarktop", Surface::Wood},
    {"bubing_wood_3", Surface::Wood}, {"carp_d", Surface::Rug}, {"dirt1", Surface::Cave},
    {"dirttorock", Surface::Cave}, {"dirttowater", Surface::Wet}, {"forestgrass", Surface::Grass},
    {"greencarp_lev1", Surface::Rug}, {"hagridstairstop", Surface::Wood}, {"hallwaycarp_1", Surface::Rug},
    {"hallwaycarp_a_1", Surface::Rug}, {"hedges", Surface::Grass}, {"hedgestop", Surface::Grass},
    {"hhut_inside_floor", Surface::Wood}, {"hhut_inside_roofbeams", Surface::Wood},
    {"insidebark", Surface::Wood}, {"knobbybark", Surface::Wood}, {"mcenterfloor_b", Surface::Rug},
    {"quidtrees2", Surface::Grass}, {"redcarp_lev1", Surface::Rug}, {"rug2_b", Surface::Rug},
    {"rug2a_b", Surface::Rug}, {"rug_01_b", Surface::Rug}, {"rug_b", Surface::Rug},
    {"rugsquare_3", Surface::Rug}, {"tbwater1", Surface::Wet}, {"tbwater3", Surface::Wet},
    {"treeflipendosw", Surface::Wood}, {"waterfallstonewet", Surface::Wet}, {"wdflrdark_b", Surface::Wood},
    {"woodbeams_d", Surface::Wood}, {"woodbridge", Surface::Wood}, {"woodflr2_b", Surface::Wood},
    {"woodflr_01_b", Surface::Wood}, {"woodloginside", Surface::Wood}, {"woodpaneldoors", Surface::Wood},
    {"woodredfloor_3", Surface::Wood}
}};
constexpr Surface SurfaceOfTexture(std::string_view folded_name) {
    for (const auto& row : kTextureSurfaces) if (row.texture == folded_name) return row.surface;
    return Surface::Stone;
}

// World floor polygons in Unreal units.
class FloorSurfaces {
public:
    struct Floor {
        std::array<float, 4> plane{};
        float min_x{}, max_x{}, min_y{}, max_y{};
        std::vector<std::array<float, 2>> outline;
        Surface surface = Surface::Stone;
    };

    void Load(const wand::Hp1BspTopology& topology, const wand::Hp1PackageLinkTable& links) {
        floors_.clear();
        if (topology.status != wand::Hp1ProfileStatus::ok || links.status != wand::Hp1ProfileStatus::ok) return;
        std::map<std::int32_t, Surface> textures;
        const auto add = [&](const auto& entry) {
            if (entry.object_path.empty()) return;
            auto name = entry.object_path.back();
            for (auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            textures[entry.reference] = SurfaceOfTexture(name);
        };
        for (const auto& entry : links.imports) add(entry);
        for (const auto& entry : links.exports) if (entry.qualified_class_name.ends_with("Texture")) add(entry);
        for (const auto& node : topology.nodes) {
            if (node.plane[2] < 0.7F || node.vertex_count < 3 || node.surface_index < 0 || node.vertex_pool_index < 0 ||
                static_cast<std::size_t>(node.surface_index) >= topology.surfaces.size() ||
                static_cast<std::size_t>(node.vertex_pool_index) + node.vertex_count > topology.vertices.size()) continue;
            const auto& surface = topology.surfaces[static_cast<std::size_t>(node.surface_index)];
            if ((surface.polygon_flags & 0x9U) != 0) continue;  // PF_Invisible | PF_NotSolid
            Floor floor;
            floor.plane = node.plane;
            floor.min_x = floor.min_y = 1e9F;
            floor.max_x = floor.max_y = -1e9F;
            for (unsigned i = 0; i < node.vertex_count; ++i) {
                const auto point = topology.vertices[static_cast<std::size_t>(node.vertex_pool_index) + i].point_index;
                if (point < 0 || static_cast<std::size_t>(point) >= topology.points.size()) break;
                const auto& p = topology.points[static_cast<std::size_t>(point)];
                floor.outline.push_back({p.x, p.y});
                floor.min_x = std::min(floor.min_x, p.x); floor.max_x = std::max(floor.max_x, p.x);
                floor.min_y = std::min(floor.min_y, p.y); floor.max_y = std::max(floor.max_y, p.y);
            }
            if (floor.outline.size() != node.vertex_count) continue;
            if (const auto found = textures.find(surface.texture_reference); found != textures.end()) floor.surface = found->second;
            floors_.push_back(std::move(floor));
        }
    }

    // First floor within `reach` below `at`; Unknown when there is none (a mover, or nothing).
    [[nodiscard]] Surface Under(const std::array<float, 3>& at, float reach = 120) const {
        float best = reach;
        Surface result = Surface::Unknown;
        for (const auto& floor : floors_) {
            if (at[0] < floor.min_x || at[0] > floor.max_x || at[1] < floor.min_y || at[1] > floor.max_y) continue;
            const float height = (floor.plane[3] - floor.plane[0] * at[0] - floor.plane[1] * at[1]) / floor.plane[2];
            const float drop = at[2] - height;
            if (drop < -1 || drop >= best || !Contains(floor.outline, at[0], at[1])) continue;
            best = drop;
            result = floor.surface;
        }
        return result;
    }
    [[nodiscard]] std::size_t size() const { return floors_.size(); }
    [[nodiscard]] std::size_t Count(Surface surface) const {
        return static_cast<std::size_t>(std::ranges::count(floors_, surface, &Floor::surface));
    }
    [[nodiscard]] const std::vector<Floor>& floors() const { return floors_; }

private:
    static bool Contains(const std::vector<std::array<float, 2>>& outline, float x, float y) {
        bool inside = false;
        for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++)
            if ((outline[i][1] > y) != (outline[j][1] > y) &&
                x < (outline[j][0] - outline[i][0]) * (y - outline[i][1]) / (outline[j][1] - outline[i][1]) + outline[i][0]) inside = !inside;
        return inside;
    }
    std::vector<Floor> floors_;
};

} // namespace hpvr::quest::sneak
