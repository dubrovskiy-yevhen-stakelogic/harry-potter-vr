#pragma once

// CPU side of the Quest Vulkan renderer for the generic
// Engine.ParticleFX / HPParticle.* emitters simulated by world_fx
// (quest_world_fx.h, quest_particle_fx.h).
//
//  * Textures: every emitter's authored Textures[0] ("hp_fx.particles.les_sparkle_01",
//    "particle_fx.potfire08", ...) is resolved in the owned packages
//    (System/<pkg>.u, Textures/<pkg>.utx, then the class package HPParticle.u)
//    and packed as a tile into a few extra texture-array layers (an atlas).
//  * Blending: Actor.Style picks one of three pipelines (UE1 render styles):
//    translucent  (STY_Translucent; ONE, ONE_MINUS_SRC_COLOR),
//    modulated    (STY_Modulated;   DST_COLOR, SRC_COLOR, i.e. 2x modulate),
//    alpha        (STY_Normal/STY_Masked; SRC_ALPHA, ONE_MINUS_SRC_ALPHA with
//                  palette-index-0 masking).
//  * Billboards: camera-facing quads built once per frame from the shared head
//    pose (both eyes consume the same vertex batch).
//  * Budget: emitters are ordered by distance, far emitters get fewer slots
//    (LOD), and a global particle cap drops the farthest ones first.
//
// No Vulkan here: the Android glue (android/app/src/main/cpp/quest_particle_render.inl)
// uploads Atlas::rgba8 as layers and draws the batches.

#include "hpvr/quest_particle_fx.h"
#include "hpvr/quest_world_fx.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::particle_render {

enum class Blend : std::uint8_t { translucent = 0, modulated = 1, alpha = 2 };
inline constexpr std::size_t kBlendCount = 3;

// UE1 ERenderStyle -> pipeline. STY_None (0) and unknown values draw translucent,
// which is what every retail HP1 ParticleFX billboard looks like.
[[nodiscard]] constexpr Blend BlendForStyle(std::uint8_t style) {
    switch (style) {
    case 1: case 2: return Blend::alpha;
    case 4: return Blend::modulated;
    default: return Blend::translucent;
    }
}
// Engine.ParticleFX does not serialize Style in the owned packages: an unset
// style (Actor default STY_Normal) still renders translucent, as retail does
// for its particle systems. Only an explicit Style changes the pipeline.
[[nodiscard]] constexpr Blend BlendForParams(const particle_fx::Params& params) {
    return params.style_serialized ? BlendForStyle(params.style) : Blend::translucent;
}

// ---- Texture atlas -------------------------------------------------------

struct Tile {
    std::uint32_t layer{};                    // absolute texture-array layer
    std::array<float, 4> uv_rect{0, 0, 1, 1};  // x, y, width, height (half-texel inset)
};

// A looped texture: `frames` tiles in a row from `first`, `rate` of them a second.
struct Flipbook {
    std::uint16_t first{}, frames{};
    float rate{};
};

struct Atlas {
    std::uint32_t layer_width{}, layer_height{};
    std::uint32_t first_layer{};
    std::uint32_t layer_count{};
    std::uint32_t tiles_per_side{4};
    std::uint32_t max_layers{2};
    std::vector<std::uint8_t> rgba8;  // layer_count tightly packed RGBA8 layers
    std::vector<Tile> tiles;
    std::vector<Flipbook> flipbooks;
    std::uint32_t cells{};            // layer cells in use; one per tile, a cell holds several small flipbook frames
    std::map<std::string, std::uint16_t, std::less<>> tile_by_texture;  // folded texture path
    std::uint16_t fallback_tile{};  // soft glow for unresolved textures and light glows
    bool has_fallback{};
    std::size_t rejected{};         // texture paths that did not resolve or decode
    std::vector<std::string> rejected_paths;
};

// Starts an empty atlas whose first layer will be `first_layer` in the scene's array.
[[nodiscard]] Atlas MakeAtlas(std::uint32_t layer_width, std::uint32_t layer_height, std::uint32_t first_layer,
                              std::uint32_t max_layers = 2, std::uint32_t tiles_per_side = 4);
// Adds one RGBA8 image (any size; resampled nearest into the tile). Returns the
// tile index, or nullopt when the atlas is full or the image is invalid. A key
// that is already present returns its existing tile.
std::optional<std::uint16_t> AddTile(Atlas& atlas, std::string_view key, std::uint32_t width,
                                     std::uint32_t height, std::span<const std::uint8_t> rgba8);
// Adds `frames` tightly packed RGBA8 images as one looped texture and returns its first
// tile. Small images keep their own size and share cells. Nullopt (nothing added) when they do not fit.
std::optional<std::uint16_t> AddFlipbook(Atlas& atlas, std::string_view key, std::uint32_t width, std::uint32_t height,
                                         std::uint32_t frames, float rate, std::span<const std::uint8_t> rgba8);
// The tile shown at `clock` seconds: the running frame of a flipbook, otherwise `tile` itself.
[[nodiscard]] std::uint16_t TileAt(const Atlas& atlas, std::uint16_t tile, double clock);
[[nodiscard]] std::uint16_t TileFor(const Atlas& atlas, std::string_view key);
// Atlas key of an emitter's texture: the folded path, plus "#masked" for the
// alpha pipeline (decoded with palette index 0 transparent).
[[nodiscard]] std::string TextureKey(const particle_fx::Params& params);
[[nodiscard]] std::uint16_t TileFor(const Atlas& atlas, const particle_fx::Params& params);

// A resolved owned texture: package file plus export reference.
struct TextureSource {
    std::filesystem::path package;
    std::int32_t reference{};
};
// Folded dotted path -> owned export. `owner_package` is the package that
// declared the reference (HPParticle.u for class defaults, the map for instances).
[[nodiscard]] std::optional<TextureSource> ResolveTexture(const std::filesystem::path& data_root,
                                                          std::string_view folded_path,
                                                          const std::filesystem::path& owner_package = {});

// Distinct atlas keys (TextureKey) used by the world's placed emitters and spawners.
[[nodiscard]] std::vector<std::string> WorldTextures(const world_fx::World& world);

struct AtlasReport {
    std::size_t requested{}, loaded{}, rejected{};
    std::uint32_t layers{};
};
// Decodes the keyed textures (P8; "#masked" keys with palette index 0
// transparent; wheel FireTextures as flipbooks) plus the HPParticle glow00 fallback and packs them. Never writes files.
AtlasReport LoadAtlas(Atlas& atlas, const std::filesystem::path& data_root, std::span<const std::string> keys,
                      const std::filesystem::path& particle_package);

// ---- Per-frame draw list -------------------------------------------------

// Matches the Android ParticleGpuVertex layout (36 bytes).
struct Vertex {
    float position[3];
    float texture_uv[2];
    float color[4];
};
static_assert(sizeof(Vertex) == 36);

struct Batch {
    Blend blend{};
    std::uint32_t layer{};
    std::uint32_t first_vertex{};
    std::uint32_t vertex_count{};
};

struct Budget {
    std::size_t max_particles{1536};  // whole-frame cap (both eyes share it)
    std::size_t per_emitter{particle_fx::kMaximumFxParticlesPerEmitter};
    float full_detail_m{6};           // emitters closer than this get every slot
    float cull_m{particle_fx::kFxCullDistanceMeters};
    float minimum_lod{0.25F};         // slot fraction at the cull distance
    std::size_t max_batches{32};
};

struct Camera {
    std::array<float, 3> head{};
    std::array<float, 3> right{1, 0, 0};
    std::array<float, 3> up{0, 1, 0};
};

struct FrameStats {
    std::size_t emitters_considered{}, emitters_drawn{}, emitters_culled{}, emitters_over_budget{};
    std::size_t particles{}, vertices{}, batches{};
    // Drawn emitters with an unknown RenderPrimitive (> 4), drawn as billboards.
    // Shard (3) and TriTube (4) have their own geometry.
    std::size_t emitters_unsupported_primitive{};
    std::size_t emitters_shard{}, emitters_tritube{};
};

// The chess selection square: four walls of two triangles.
inline constexpr std::size_t kSquareMarkerVertices = 24;
[[nodiscard]] std::array<Vertex, kSquareMarkerVertices> SquareMarkerVertices(const world_fx::SquareMarker& marker,
                                                                             const std::array<float, 4>& uv_rect);

// PPRIM_TriTube vertex count per particle (three two-triangle ribbons).
inline constexpr std::size_t kTriTubeVertices = 18;
// SizeWidth lies along the motion (as for Line/Liquid), so `half_length` is
// half the particle's size_m and `radius` half its SizeLength extent.
[[nodiscard]] std::array<Vertex, kTriTubeVertices> TriTubeVertices(
    const std::array<float, 3>& centre, const std::array<float, 3>& velocity, const std::array<float, 3>& fallback_axis,
    float half_length, float radius, const std::array<float, 4>& uv_rect, const std::array<float, 4>& color);

// Slot count for an emitter at `distance_m` under the budget's LOD curve.
[[nodiscard]] std::size_t LodSlots(const Budget& budget, float distance_m);

// Writes camera-facing quads (6 vertices per particle; 18 for TriTube) and (blend, layer)
// batches. Emitters, spawn bursts and lit TriggerLight glows are drawn; nothing
// is written while world.draw_enabled is false. No heap use.
FrameStats BuildDrawList(const world_fx::World& world, const Atlas& atlas, const Camera& camera,
                         const Budget& budget, Vertex* vertices, std::size_t vertex_capacity,
                         Batch* batches, std::size_t batch_capacity);

// Vertex-buffer size needed for a budget (6 vertices per particle).
[[nodiscard]] constexpr std::size_t VertexCapacity(const Budget& budget) { return budget.max_particles * 6; }

}  // namespace hpvr::quest::particle_render
