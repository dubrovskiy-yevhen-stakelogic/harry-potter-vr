// Translucent / modulated BSP pass, zone panning, fire frames, brush materials restored from
// the authored Polys, and the bSpecialLit / AmbientGlow / ScaleGlow actor light.
#include "hpvr/hp1_authored_environment.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/hp1_package_linker.h"
#include "hpvr/quest_actor_light.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_surface_pass.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <vector>

namespace {
namespace wand = hpvr::wand;
namespace sp = hpvr::quest::surface_pass;
namespace al = hpvr::quest::actor_light;

int failures = 0;
void Check(bool ok, const char* what, int line) {
    if (!ok) { std::cerr << "FAIL line " << line << ": " << what << '\n'; ++failures; }
}
#define CHECK(x) Check((x), #x, __LINE__)
bool Near(float a, float b, float e = 1e-3F) { return std::abs(a - b) <= e; }

struct V { float x = 0; std::uint32_t polygon_flags = 0, has_lightmap = 0; };
struct D { bool collision_only = false; std::uint32_t first_vertex = 0, vertex_count = 0; };

void PortableChecks() {
    // Retail flags of real surfaces: Lev2_Fire2 waterfall and pond, Lev3_Troll case, LogShadow, UI bit noise.
    CHECK(sp::BlendOf(0x50cU) == sp::Blend::translucent && sp::BlendOf(0x24U) == sp::Blend::translucent);
    CHECK(sp::BlendOf(0x400148U) == sp::Blend::modulated && sp::BlendOf(0x40014cU) == sp::Blend::translucent);
    CHECK(sp::BlendOf(0x400U) == sp::Blend::opaque && sp::BlendOf(0x25U) == sp::Blend::opaque);
    CHECK(sp::StripRetailHighBits(0x450010cU, false) == 0x50010cU);  // PF_Portal pond is water, not a mirror
    CHECK(sp::StripRetailHighBits(0xC8400004U, false) == 0x400004U && sp::StripRetailHighBits(0x480000U, true) == 0x8480000U);
    CHECK(sp::StripRetailHighBits(0x3000000U, false) == 0x3000000U);  // the linker's own fire/wet marks survive

    // Mirror of Erised: Lev4_Sneak2 PF_Mirrored face, Lev5_Final invisible warp portals, plain faces.
    CHECK(sp::ErisedMirrorBit(0x8400004U) == sp::kMirror && sp::ErisedMirrorBit(0x4000129U) == sp::kMirror);
    CHECK(sp::ErisedMirrorBit(0x400020U) == 0U && sp::ErisedMirrorBit(0x4000108U) == 0U && sp::ErisedMirrorBit(0x129U) == 0U);
    CHECK(hpvr::quest::HasErisedMirror(23) && hpvr::quest::HasErisedMirror(28) && !hpvr::quest::HasErisedMirror(22) &&
          !hpvr::quest::HasErisedMirror(3) && !hpvr::quest::HasErisedMirror(4));

    // Pan: 35 texels per second and speed unit on a 256 texel layer, same as quest_texture_pan.h.
    const hpvr::quest::texture_pan::ZonePan zone{1, 2.5F, -0.1F};
    const auto packed = sp::PackPan(0x600U, zone);
    const auto offset = sp::PanOffset(packed, 1.0);
    CHECK(Near(offset[0], 35.0F * 2.5F / 256.0F) && Near(offset[1], -3.5F / 256.0F));
    CHECK(sp::PanOffset(sp::PackPan(0x400U, zone), 1.0)[0] == 0.0F && sp::PackPan(0x100U, zone) == 0U);
    const auto wrapped = sp::PanOffset(packed, sp::kClockPeriodSeconds + 1.0);
    CHECK(Near(wrapped[0], offset[0]) && Near(wrapped[1], offset[1]));

    CHECK(sp::GpuFlags(0x400000U, true, false, false) == (0x400000U | sp::kRawTexel));
    CHECK(sp::GpuFlags(0x0U, true, false, false) == sp::kRawTexel && sp::GpuFlags(0x0U, false, true, false) == 0U);
    CHECK(sp::GpuFlags(0x83000602U, false, false, false) == 0x2U);  // a mesh never pans or flips frames
    CHECK((sp::GpuFlags(0x700U, true, false, true) & sp::kAutoPan) == 0x600U);

    std::vector<V> v;
    const auto tri = [&](std::uint32_t flags, float id, std::uint32_t lit = 1) { for (unsigned i = 0; i < 3; ++i) v.push_back({id + float(i) * .1F, flags, lit}); };
    tri(0x0, 0); tri(0x4, 1); tri(0x10c, 2); tri(0x148, 3); tri(sp::kSky | 0x4, 4); tri(0x5, 5); tri(sp::kMirror | 0x4, 6);
    const auto world = std::uint32_t(v.size());
    tri(0x4, 7, 0); tri(0x0, 8, 0); tri(0x4, 9, 0);
    const std::vector<D> doors{{false, world, 6}, {true, world + 6, 3}};
    const auto pass = sp::Build(std::span<const V>(v), world, std::span<const D>(doors));
    CHECK(pass.modulated.count == 6 && pass.translucent.count == 9 && pass.sky.count == 3);  // two-sided faces twice
    CHECK(pass.doors.size() == 1 && pass.doors[0].door == 0 && pass.doors[0].translucent.count == 3 && pass.doors[0].modulated.count == 0);
    CHECK(Near(pass.vertices[pass.translucent.first].x, 1.0F) && Near(pass.vertices[pass.doors[0].translucent.first].x, 7.0F));
    const auto two_sided = pass.translucent.first + 3;
    CHECK(Near(pass.vertices[two_sided + 4].x, 2.2F) && Near(pass.vertices[two_sided + 5].x, 2.1F));  // reversed winding

    // Lights and actors pair by bSpecialLit; the dark hole of the walls does not blacken a special actor.
    std::vector<hpvr::quest::AuthoredLight> lights(2);
    lights[0].intensity = -1.0F; lights[0].radius = 10;
    lights[1].intensity = 0.4F; lights[1].radius = 10; lights[1].special = true;
    const std::array<float, 3> here{0, 1, 0};
    const auto plain = hpvr::quest::PackActorLighting(here, lights, {});
    const auto special = hpvr::quest::PackActorLighting(here, lights, {true, 0, 1});
    const auto glowing = hpvr::quest::PackActorLighting(here, lights, {true, 0.2F, 1.5F});
    CHECK((plain & 0xFFFFFFU) == 0U && (special & 0xFFU) > 120U && (glowing & 0xFFU) > (special & 0xFFU));
    CHECK(al::ClassStyle("hub3.bloodybaron").opacity == 0.3F && al::ClassStyle("hprops.star").glow.ambient > 0.4F);
    CHECK(wand::Hp1UsesAuthoredZoneAmbient("lev2_hogfront_2") && wand::Hp1UsesAuthoredZoneAmbient("Lev2_HogFront_3") &&
          !wand::Hp1UsesAuthoredZoneAmbient("Lev_Tut3b"));
}

std::string Fold(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

void OwnedChecks(const std::filesystem::path& root) {
    // The three fire textures of the BSP: palette and sparks only, so eight looped frames are simulated.
    const std::pair<const char*, const char*> fires[]{{"Textures/GreatFire.utx", "ancflame1"}, {"System/HPParticle.u", "furnace"}, {"Textures/HP_C.utx", "owlstand1"}};
    for (const auto& [file, name] : fires) {
        const auto table = wand::inspect_hp1_package_link_table(root / file);
        bool seen = false;
        for (const auto& e : table.exports) {
            if (e.qualified_class_name != "Fire.FireTexture" || e.object_path.empty() || Fold(e.object_path.back()) != name) continue;
            seen = true;
            const auto fire = wand::load_hp1_fire_texture(root / file, e.reference, wand::kHp1FireFrames);
            CHECK(fire.status == wand::Hp1ProfileStatus::ok && fire.frame_count == 8U);
            const auto frame = std::size_t(fire.width) * fire.height * 4U;
            CHECK(frame && fire.rgba8.size() == frame * 8U);
            if (fire.rgba8.size() != frame * 8U || !frame) continue;
            std::size_t bright = 0, moved = 0;
            for (std::size_t i = 0; i < frame; i += 4) {
                bright += fire.rgba8[i] > 96 ? 1U : 0U;
                moved += std::memcmp(&fire.rgba8[i], &fire.rgba8[frame * 4 + i], 4) != 0 ? 1U : 0U;
            }
            std::cout << "fire " << name << ' ' << fire.width << 'x' << fire.height << " bright=" << bright * 400 / frame << "% moved=" << moved * 400 / frame << "%\n";
            CHECK(bright > frame / 4 / 50 && moved > frame / 4 / 50);
        }
        CHECK(seen);
    }
    // Mover brushes whose BSP surfaces lost their texture.
    struct Brush { const char* map; const char* actor; std::size_t restored; };
    for (const auto& b : {Brush{"Maps/Lev2_HogFront_3.unr", "Mover13", 6}, Brush{"Maps/Lev2_HogFront_3.unr", "Mover14", 6},
                          Brush{"Maps/Lev4_Sneak2.unr", "Mover2", 1}, Brush{"Maps/Lev3_Troll.unr", "Mover11", 1}, Brush{"Maps/Lev5_Final.unr", "Mover8", 1}}) {
        for (const auto& a : wand::inspect_hp1_actor_visuals(root / b.map).actors) {
            if (a.object_name != b.actor) continue;
            std::int32_t brush = 0;
            for (const auto& p : a.serialized_properties) if (Fold(p.name) == "brush" && p.object_reference_serialized) brush = p.object_reference;
            auto bsp = wand::load_hp1_brush_topology(root / b.map, brush);
            const auto restored = wand::restore_hp1_brush_surface_materials(bsp, wand::load_hp1_brush_polygon_topology(root / b.map, brush));
            std::cout << b.map << ' ' << b.actor << " restored=" << restored << '\n';
            CHECK(restored == b.restored);
            const auto scene = wand::build_hp1_textured_bsp_scene(root, root / b.map, 0.02F, 4096, brush);
            CHECK(scene.status == wand::Hp1ProfileStatus::ok && scene.fallback_triangle_count == 0 && scene.decoded_texture_count > 0);
        }
    }
    // Lev5_Snare: the dark holes are ordinary lights, the snares and kids are special actors with a glow.
    unsigned dark = 0, special_dark = 0, special = 0, actors = 0;
    for (const auto& a : wand::inspect_hp1_actor_visuals(root / "Maps/Lev5_Snare.unr").actors) {
        const auto style = al::StyleOf(a);
        const auto cls = Fold(a.qualified_class_name);
        if (cls == "engine.light") {
            bool hole = false;
            for (const auto& p : a.serialized_properties) hole |= Fold(p.name) == "bdarklight" && p.boolean_value;
            dark += hole; special_dark += hole && style.glow.special; special += style.glow.special;
        } else if (cls == "hog2.devilssnarenew" || cls == "hprops.devilsnareplantbase" || cls == "hog2.sausagerollkidonastick") {
            ++actors; CHECK(style.glow.special && (style.glow.ambient > 0 || style.glow.scale > 1.4F));
        }
    }
    CHECK(dark == 7 && special_dark == 0 && special == 16 && actors == 14);
}
}  // namespace

int main(int argc, char** argv) {
    PortableChecks();
    if (argc > 1) OwnedChecks(argv[1]);
    std::cout << "quest_surface_pass_tests " << (argc > 1 ? "owned " : "") << (failures ? "FAIL" : "OK") << '\n';
    return failures ? 1 : 0;
}
