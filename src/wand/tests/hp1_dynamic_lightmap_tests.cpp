// Changing light map tiles: light types, saturating merge, and (with an owned data root)
// the steady merge of every prepared tile against the cooked atlas of the same map.
#include "hpvr/hp1_dynamic_lightmap.h"
#include "hpvr/hp1_package_linker.h"

#include <chrono>
#include <cstdlib>
#include <iostream>

using namespace hpvr::wand;
namespace {
int failures = 0;
void Check(bool ok, const char* text) { if (!ok) { ++failures; std::cerr << "FAIL " << text << '\n'; } }

Hp1DynamicLight Light(std::uint8_t type, std::uint8_t effect, bool dark = false) {
    Hp1DynamicLight light; light.type = type; light.effect = effect; light.dark = dark;
    light.color = {1, 1, 1}; light.retail = {0.5F, 0.5F, 0.5F};
    return light;
}
Hp1DynamicTile OneTexel(std::size_t lights) {
    Hp1DynamicTile tile; tile.width = tile.height = 1; tile.base = {{0.4F, 0.4F, 0.4F}};
    for (std::uint32_t i = 0; i < lights; ++i) tile.lights.push_back({i, {1.0F}, {1.0F}, {}});
    return tile;
}
std::uint8_t Merge(const Hp1DynamicTile& tile, const std::vector<Hp1DynamicLight>& lights, const std::vector<float>& levels) {
    std::array<std::uint8_t, 36> out{};
    dynamic_lightmap::MergeTile(tile, lights, levels, 0, 0, out.data());
    for (std::size_t i = 4; i < out.size(); ++i) Check(out[i] == out[i % 4], "gutter repeats the edge texel");
    Check(out[3] == 128, "range marker");
    return out[0];
}
}  // namespace

int main(int argc, char** argv) {
    using namespace dynamic_lightmap;
    float low = 9, high = -9;
    for (int i = 0; i < 400; ++i) { const float v = TypeLevel(Light(7, 0), i * 0.01, 0); low = std::min(low, v); high = std::max(high, v); }
    Check(std::abs(low - 0.81F) < 0.01F && std::abs(high - 0.99F) < 0.01F, "SubtlePulse runs 0.81..0.99");
    Check(std::abs(TypeLevel(Light(7, 0), 0.1, 0) - TypeLevel(Light(7, 0), 0.1 + 32.0 / 35.0, 0)) < 1e-4F, "LightPeriod 32 is 32/35 s");
    Check(TypeLevel(Light(1, 0), 3, 7) == 1.0F, "Steady is steady");
    for (std::uint32_t i = 0; i < 200; ++i) {
        const float fire = EffectLevel(Light(1, 2), 0, i, 0, i), water = EffectLevel(Light(1, 3), 0, i, 0, i), wave = EffectLevel(Light(1, 5), i * 0.1F, i, 1, i);
        Check(fire >= 0.8F && fire <= 1 && water >= 0.6F && water <= 1 && wave >= 0.4F - 1e-5F && wave <= 1.0F + 1e-5F, "effect ranges");
    }
    // A dark light that is off changes nothing; on, it darkens; a light after it still adds.
    const std::vector<Hp1DynamicLight> lights{Light(1, 0, true), Light(1, 0)};
    auto tile = OneTexel(1);
    tile.retail_positive = tile.retail_static = {{0.4F, 0.4F, 0.4F}};
    const auto off = Merge(tile, lights, {0, 0}), half = Merge(tile, lights, {0.5F, 0}), on = Merge(tile, lights, {1, 0});
    Check(off == EncodeSrgb(0.2F) && half < off && half > 0 && on == 0, "dark light saturates at black");
    auto two = OneTexel(2);
    two.retail_positive = two.retail_static = {{0.4F, 0.4F, 0.4F}};
    Check(Merge(two, lights, {1, 1}) > 0, "a positive light after a dark one is kept");

    if (argc > 1) {
        const std::filesystem::path root = argv[1];
        for (int i = 2; i < argc; ++i) {
            const auto map = root / "Maps" / (std::string(argv[i]) + ".unr");
            const auto scene = build_hp1_textured_bsp_scene(root, map, 0.02F, 200000);
            Check(scene.status == Hp1ProfileStatus::ok, "owned scene builds");
            const auto start = std::chrono::steady_clock::now();
            auto dynamic = prepare_hp1_dynamic_lightmaps(map, 200000, scene.lightmap_width, scene.lightmap_height);
            const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            Check(dynamic.status == Hp1ProfileStatus::ok, "owned dynamic tiles prepare");
            std::vector<float> levels; std::size_t triggers = 0, wavering = 0;
            for (auto& light : dynamic.lights) {
                if (light.effect <= 5 || light.effect == 16) light.effect = 0;  // the cook holds the full shade
                levels.push_back(light.trigger ? 0.0F : 1.0F); triggers += light.trigger;
            }
            std::vector<std::uint8_t> pixels; std::size_t bad = 0, worst = 0;
            for (const auto& t : dynamic.tiles) {
                wavering += t.wavering;
                const std::size_t pitch = (t.width + 2U) * 4U;
                pixels.assign(pitch * (t.height + 2U), 0);
                MergeTile(t, dynamic.lights, levels, 0, 0, pixels.data());
                for (std::size_t y = 0; y < t.height + 2U; ++y)
                    for (std::size_t x = 0; x < pitch; ++x) {
                        const auto cooked = scene.lightmap_rgba8[((t.y - 1U + y) * scene.lightmap_width + t.x - 1U) * 4U + x];
                        const auto d = static_cast<std::size_t>(std::abs(int(cooked) - int(pixels[y * pitch + x])));
                        worst = std::max(worst, d); bad += d > 2U;
                    }
            }
            std::cout << argv[i] << " lights=" << dynamic.lights.size() << " triggers=" << triggers << " tiles=" << dynamic.tiles.size()
                      << " wavering=" << wavering << " texels=" << dynamic.texels << " atlas=" << scene.lightmap_width << " worst=" << worst
                      << " bad=" << bad << " prepare_ms=" << ms << '\n';
            Check(bad == 0, "steady merge equals the cooked atlas");
        }
    }
    if (!failures) std::cout << "dynamic light map tests passed\n";
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
