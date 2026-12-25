// Host compile of the Android Vulkan glue
// (android/app/src/main/cpp/quest_particle_render.inl) against the real Vulkan
// headers and the glslc-compiled particle_fx.frag, with the scene helpers
// stubbed. Runs the load-time atlas append (no Vulkan calls) and, when a
// Vulkan runtime is not needed, checks the GPU structs; nothing here creates a
// device. Built only when CMake finds the Vulkan SDK.
#include <vulkan/vulkan.h>

#include "hpvr/quest_particle_render.h"
#include "particle_fx_frag.spv.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#define HPVR_LOGI(...) (std::printf(__VA_ARGS__), std::printf("\n"))
#define HPVR_LOGE(...) (std::printf(__VA_ARGS__), std::printf("\n"))

namespace hpvr::quest {
namespace {
constexpr std::uint32_t kMaximumCombinedTextureLayers = 256;
// Same layouts as quest_scene.cpp (static_asserts there: 36 and 112 bytes).
struct ParticleGpuVertex {
    float position[3];
    float texture_uv[2];
    float color[4];
};
struct ParticlePushConstants {
    std::array<float, 16> model_view_projection;
    std::array<float, 4> tint;
    std::uint32_t texture_layer{};
    std::array<std::uint32_t, 3> padding{};
    std::array<float, 4> uv_rect{0, 0, 1, 1};
};
static_assert(sizeof(ParticleGpuVertex) == 36 && sizeof(ParticlePushConstants) == 112);
bool CheckVk(VkResult result, const char*) { return result == VK_SUCCESS; }
bool CreateBuffer(VkPhysicalDevice, VkDevice, VkDeviceSize, VkBufferUsageFlags, VkMemoryPropertyFlags, VkBuffer*,
                  VkDeviceMemory*) {
    return false;
}
VkShaderModule CreateShaderModule(VkDevice, const unsigned char*, std::size_t) { return VK_NULL_HANDLE; }
#include "../../../android/app/src/main/cpp/quest_particle_render.inl"
}  // namespace
}  // namespace hpvr::quest

namespace {
void Check(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}
}  // namespace

int main(int argc, char** argv) {
    using namespace hpvr::quest;
    try {
        // SPIR-V magic of the embedded fragment shader.
        Check(kParticleFxFragmentSpirvSize > 20 && kParticleFxFragmentSpirv[0] == 0x03 && kParticleFxFragmentSpirv[1] == 0x02 &&
                  kParticleFxFragmentSpirv[2] == 0x23 && kParticleFxFragmentSpirv[3] == 0x07,
              "particle_fx.frag compiled to SPIR-V");
        // The Vulkan entry points must compile and link against the real headers.
        (void)&CreateParticleFxGpu;
        (void)&DestroyParticleFxGpu;
        (void)&RecordParticleFx;
        ParticleFxGpu gpu;
        Check(!gpu.ready(), "empty gpu is not ready");
        Check(particle_render::VertexCapacity(gpu.budget) == 1536 * 6, "budget vertex capacity");
        // Drawing disabled (shipped maps): nothing appended, atlas cleared.
        world_fx::World world;
        {
            std::vector<std::uint8_t> same(64 * 64 * 4);
            std::uint32_t one = 1;
            gpu.atlas.tiles.resize(1);
            AppendParticleFxAtlas(gpu, world, {}, 64, 64, same, one);
            Check(one == 1 && same.size() == 64U * 64 * 4 && gpu.atlas.tiles.empty(), "draw disabled appends nothing");
        }
        // Wrong pixel count: skipped, nothing appended.
        world.draw_enabled = true;
        std::vector<std::uint8_t> pixels(64 * 64 * 4 * 3);
        std::uint32_t layers = 2;
        AppendParticleFxAtlas(gpu, world, {}, 64, 64, pixels, layers);
        Check(layers == 2 && pixels.size() == 64U * 64 * 4 * 3 && gpu.atlas.tiles.empty(), "mismatched layer bytes skipped");
        if (argc == 2) {
            const std::filesystem::path root(argv[1]);
            const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Lumos.unr");
            Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_Lumos census");
            (void)world_fx::Load(world, census, root / "System/HPParticle.u", {});
            world.draw_enabled = true;
            layers = 3;
            pixels.assign(std::size_t(128) * 128 * 4 * layers, 7);
            AppendParticleFxAtlas(gpu, world, root, 128, 128, pixels, layers);
            Check(layers == 4 && pixels.size() == std::size_t(128) * 128 * 4 * 4, "one atlas layer appended");
            Check(std::all_of(pixels.begin(), pixels.begin() + 128 * 128 * 4 * 3, [](auto v) { return v == 7; }),
                  "existing layers untouched");
            Check(gpu.atlas.first_layer == 3 && gpu.atlas.has_fallback && gpu.atlas.tiles.size() >= 3 &&
                      gpu.atlas.rgba8.empty() && gpu.atlas.rejected == 0,
                  "atlas tiles point at the appended layer");
            for (const auto& tile : gpu.atlas.tiles) Check(tile.layer == 3, "tile layer");
        }
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
    std::cout << "quest_particle_render_vk_tests passed\n";
    return 0;
}
