#include "hpvr/quest_particle_render.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <system_error>

namespace hpvr::quest::particle_render {
namespace {

constexpr std::string_view kMaskedSuffix = "#masked";
constexpr std::string_view kFallbackKey = "#glow";
// HPParticle.u glow00 (also used by the scene's candle corona).
constexpr std::string_view kFallbackName = "glow00";
// Spawn bursts kept by world_fx (kMaximumBursts there) plus headroom.
constexpr std::size_t kMaximumBurstEntries = 32;
constexpr std::size_t kMaximumGlowEntries = 64;
// gameplay_visuals emitters (world.gameplay).
constexpr std::size_t kMaximumGameplayEntries = 96;
constexpr std::size_t kMaximumEntries = particle_fx::kMaximumFxEmitters + kMaximumBurstEntries + kMaximumGlowEntries +
    kMaximumGameplayEntries + world_fx::kMaximumMarkers;  // markers

std::string Fold(std::string_view text) {
    std::string out(text);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool Finite(float v) { return std::isfinite(v); }

std::vector<std::string> Split(std::string_view path) {
    std::vector<std::string> parts;
    std::size_t begin = 0;
    while (begin <= path.size()) {
        const auto end = path.find('.', begin);
        const auto part = path.substr(begin, end == std::string_view::npos ? std::string_view::npos : end - begin);
        if (!part.empty()) parts.emplace_back(Fold(part));
        if (end == std::string_view::npos) break;
        begin = end + 1;
    }
    return parts;
}

// Case-insensitive child lookup: the Quest data copy lives on a case-sensitive
// file system while package references are case-folded.
std::filesystem::path FindChild(const std::filesystem::path& directory, std::string_view folded_name) {
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) return {};
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        if (Fold(it->path().filename().string()) == folded_name) return it->path();
    }
    return {};
}

struct Resolver {
    std::filesystem::path data_root;
    std::map<std::filesystem::path, wand::Hp1PackageLinkTable> tables;

    const wand::Hp1PackageLinkTable* Table(const std::filesystem::path& package) {
        if (package.empty()) return nullptr;
        auto found = tables.find(package);
        if (found == tables.end()) found = tables.emplace(package, wand::inspect_hp1_package_link_table(package)).first;
        return found->second.status == wand::Hp1ProfileStatus::ok ? &found->second : nullptr;
    }

    // Export whose folded object path ends with `tail` (at least the name).
    std::optional<std::int32_t> FindExport(const std::filesystem::path& package, std::span<const std::string> tail) {
        const auto* table = Table(package);
        if (!table || tail.empty()) return std::nullopt;
        std::optional<std::int32_t> best;
        std::size_t best_match = 0;
        for (const auto& e : table->exports) {
            if (e.object_path.empty() || Fold(e.qualified_class_name).find("texture") == std::string::npos) continue;
            std::size_t match = 0;
            while (match < tail.size() && match < e.object_path.size() &&
                   Fold(e.object_path[e.object_path.size() - 1 - match]) == tail[tail.size() - 1 - match])
                ++match;
            if (match == 0) continue;
            if (match > best_match) { best_match = match; best = e.reference; }
        }
        return best;
    }

    std::optional<TextureSource> Resolve(std::string_view folded_path, const std::filesystem::path& owner) {
        const auto parts = Split(folded_path);
        if (parts.empty()) return std::nullopt;
        if (parts.size() >= 2) {
            const std::span<const std::string> rest(parts.data() + 1, parts.size() - 1);
            for (const auto& [directory, extension] : {std::pair{"system", ".u"}, std::pair{"textures", ".utx"}}) {
                const auto dir = FindChild(data_root, directory);
                if (dir.empty()) continue;
                const auto package = FindChild(dir, parts.front() + extension);
                if (package.empty()) continue;
                if (const auto reference = FindExport(package, rest)) return TextureSource{package, *reference};
            }
        }
        // Local export of the declaring package (e.g. a group inside HPParticle.u).
        if (!owner.empty())
            if (const auto reference = FindExport(owner, parts)) return TextureSource{owner, *reference};
        // Engine.ParticleFX's own #exec texture ("Particle") lives in Engine.u;
        // instances that keep the engine default reference it without a package.
        if (const auto system = FindChild(data_root, "system"); !system.empty())
            if (const auto engine = FindChild(system, "engine.u"); !engine.empty())
                if (const auto reference = FindExport(engine, parts)) return TextureSource{engine, *reference};
        return std::nullopt;
    }
};

std::size_t UpperSlots(const particle_fx::Params& p, std::size_t per_emitter) {
    if (p.sprite) return 1;
    const float rate = particle_fx::EmissionRate(p);
    if (rate <= 0) return 0;
    std::size_t slots = 0;
    if (p.particles_max > 0) {
        slots = static_cast<std::size_t>(p.particles_max);
    } else {
        const float life = Finite(p.lifetime.base) ? std::clamp(p.lifetime.base, 0.05F, 10.0F) : 1.0F;
        const float rand = Finite(p.lifetime.rand) ? std::clamp(p.lifetime.rand, 0.0F, 10.0F) : 0.0F;
        slots = static_cast<std::size_t>(std::ceil(rate * (life + rand * 0.5F)));
        if (p.particles_alive > 0) slots = std::min<std::size_t>(slots, static_cast<std::size_t>(p.particles_alive));
    }
    return std::clamp<std::size_t>(slots, 1, std::max<std::size_t>(1, per_emitter));
}

float Distance(const std::array<float, 3>& a, const std::array<float, 3>& b) {
    float sum = 0;
    for (unsigned i = 0; i < 3; ++i) sum += (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt(sum);
}

// Draw order of the pipelines: alpha-blended first, then modulated, then translucent.
constexpr unsigned BlendRank(Blend blend) {
    return blend == Blend::alpha ? 0U : blend == Blend::modulated ? 1U : 2U;
}

enum class Source : std::uint8_t { placed, burst, glow, gameplay, marker };  // gameplay; marker

struct Entry {
    Source source{};
    std::uint16_t index{};
    std::uint16_t tile{};
    Blend blend{};
    std::uint32_t layer{};
    float distance{};
    std::uint32_t slots{};
};

// Takes the next free layer cell (adding its layer when it is the first one there), or nothing when full.
struct Cell { std::uint32_t x{}, y{}, layer{}; };
std::optional<Cell> ReserveCell(Atlas& atlas) {
    const std::uint32_t per_side = atlas.tiles_per_side, index = atlas.cells;
    const std::uint32_t layer = index / (per_side * per_side), slot = index % (per_side * per_side);
    if (layer >= atlas.max_layers || atlas.tiles.size() >= 0xffffU) return std::nullopt;
    if (layer >= atlas.layer_count) {
        atlas.rgba8.resize(static_cast<std::size_t>(atlas.layer_width) * atlas.layer_height * 4 * (layer + 1), 0);
        atlas.layer_count = layer + 1;
    }
    ++atlas.cells;
    return Cell{slot % per_side * (atlas.layer_width / per_side), slot / per_side * (atlas.layer_height / per_side), layer};
}

// Writes one image (nearest) into w x h texels at x0, y0 and appends its tile.
void WriteTile(Atlas& atlas, std::uint32_t layer, std::uint32_t x0, std::uint32_t y0, std::uint32_t w, std::uint32_t h,
               std::uint32_t width, std::uint32_t height, const std::uint8_t* rgba8) {
    auto* out = atlas.rgba8.data() + static_cast<std::size_t>(atlas.layer_width) * atlas.layer_height * 4 * layer;
    for (std::uint32_t y = 0; y < h; ++y) {
        const std::uint32_t sy = static_cast<std::uint32_t>(static_cast<std::uint64_t>(y) * height / h);
        for (std::uint32_t x = 0; x < w; ++x) {
            const std::uint32_t sx = static_cast<std::uint32_t>(static_cast<std::uint64_t>(x) * width / w);
            std::memcpy(out + (static_cast<std::size_t>(y0 + y) * atlas.layer_width + x0 + x) * 4,
                        rgba8 + (static_cast<std::size_t>(sy) * width + sx) * 4, 4);
        }
    }
    Tile tile;
    tile.layer = atlas.first_layer + layer;
    // Half-texel inset keeps bilinear filtering inside the tile.
    const float u_texel = 1.0F / static_cast<float>(atlas.layer_width), v_texel = 1.0F / static_cast<float>(atlas.layer_height);
    tile.uv_rect = {static_cast<float>(x0) * u_texel + 0.5F * u_texel, static_cast<float>(y0) * v_texel + 0.5F * v_texel,
                    static_cast<float>(w - 1) * u_texel, static_cast<float>(h - 1) * v_texel};
    atlas.tiles.push_back(tile);
}

}  // namespace

Atlas MakeAtlas(std::uint32_t layer_width, std::uint32_t layer_height, std::uint32_t first_layer,
                std::uint32_t max_layers, std::uint32_t tiles_per_side) {
    Atlas atlas;
    atlas.layer_width = layer_width;
    atlas.layer_height = layer_height;
    atlas.first_layer = first_layer;
    atlas.max_layers = max_layers;
    atlas.tiles_per_side = std::clamp<std::uint32_t>(tiles_per_side, 1, 16);
    return atlas;
}

std::optional<std::uint16_t> AddTile(Atlas& atlas, std::string_view key, std::uint32_t width, std::uint32_t height,
                                     std::span<const std::uint8_t> rgba8) {
    if (const auto found = atlas.tile_by_texture.find(key); found != atlas.tile_by_texture.end()) return found->second;
    if (!width || !height || rgba8.size() < static_cast<std::size_t>(width) * height * 4) return std::nullopt;
    const std::uint32_t per_side = atlas.tiles_per_side;
    if (!atlas.layer_width || !atlas.layer_height || atlas.layer_width < per_side || atlas.layer_height < per_side)
        return std::nullopt;
    const auto cell = ReserveCell(atlas);
    if (!cell) return std::nullopt;
    const auto id = static_cast<std::uint16_t>(atlas.tiles.size());
    WriteTile(atlas, cell->layer, cell->x, cell->y, atlas.layer_width / per_side, atlas.layer_height / per_side, width, height, rgba8.data());
    atlas.tile_by_texture.emplace(std::string(key), id);
    return id;
}

std::optional<std::uint16_t> AddFlipbook(Atlas& atlas, std::string_view key, std::uint32_t width, std::uint32_t height,
                                         std::uint32_t frames, float rate, std::span<const std::uint8_t> rgba8) {
    if (const auto found = atlas.tile_by_texture.find(key); found != atlas.tile_by_texture.end()) return found->second;
    const std::size_t image = static_cast<std::size_t>(width) * height * 4;
    if (!image || !frames || !Finite(rate) || rate <= 0 || rgba8.size() < image * frames ||
        atlas.tiles.size() + frames > 0xffffU) return std::nullopt;
    const std::uint32_t per_side = atlas.tiles_per_side, tile_w = atlas.layer_width / per_side, tile_h = atlas.layer_height / per_side;
    if (!tile_w || !tile_h) return std::nullopt;
    const std::uint32_t split = std::max<std::uint32_t>(1, std::min(tile_w / width, tile_h / height));  // frames across a cell
    const std::uint32_t cells = (frames + split * split - 1) / (split * split);
    if (atlas.cells + cells > atlas.max_layers * per_side * per_side) return std::nullopt;
    const auto first = static_cast<std::uint16_t>(atlas.tiles.size());
    std::optional<Cell> cell;
    for (std::uint32_t f = 0; f < frames; ++f) {
        const std::uint32_t part = f % (split * split), w = tile_w / split, h = tile_h / split;
        if (part == 0) cell = ReserveCell(atlas);
        if (!cell) return std::nullopt;  // cannot happen: the room was checked above
        WriteTile(atlas, cell->layer, cell->x + part % split * w, cell->y + part / split * h, w, h, width, height, rgba8.data() + image * f);
    }
    atlas.flipbooks.push_back({first, static_cast<std::uint16_t>(frames), rate});
    atlas.tile_by_texture.emplace(std::string(key), first);
    return first;
}

std::uint16_t TileAt(const Atlas& atlas, std::uint16_t tile, double clock) {
    for (const auto& book : atlas.flipbooks)
        if (book.first == tile && std::isfinite(clock) && clock > 0)
            return static_cast<std::uint16_t>(tile + static_cast<std::uint64_t>(clock * book.rate) % book.frames);
    return tile;
}

std::uint16_t TileFor(const Atlas& atlas, std::string_view key) {
    const auto found = atlas.tile_by_texture.find(key);
    return found == atlas.tile_by_texture.end() ? atlas.fallback_tile : found->second;
}

std::string TextureKey(const particle_fx::Params& params) {
    if (params.texture.empty()) return {};
    std::string key = Fold(params.texture);
    if (BlendForParams(params) == Blend::alpha) key += kMaskedSuffix;
    return key;
}

std::uint16_t TileFor(const Atlas& atlas, const particle_fx::Params& params) {
    return TileFor(atlas, std::string_view(TextureKey(params)));
}

std::optional<TextureSource> ResolveTexture(const std::filesystem::path& data_root, std::string_view folded_path,
                                            const std::filesystem::path& owner_package) {
    Resolver resolver{data_root, {}};
    return resolver.Resolve(Fold(folded_path), owner_package);
}

std::vector<std::string> WorldTextures(const world_fx::World& world) {
    std::vector<std::string> keys;
    const auto add = [&](const particle_fx::Params& p) {
        auto key = TextureKey(p);
        if (!key.empty() && std::ranges::find(keys, key) == keys.end()) keys.push_back(std::move(key));
    };
    for (const auto& e : world.emitters) add(e.params);
    for (const auto& e : world.bursts) add(e.params);
    for (const auto& [reference, spawner] : world.spawners) add(spawner.params);
    for (const auto& p : world.gameplay_classes) add(p);
    for (const auto& [name, params] : world.runtime_classes) add(params);
    if (world.runtime_classes.contains("hpparticle.chesstrail"))  // the board's selection square
        keys.push_back(std::string(world_fx::kSquareMarkerTexture) + std::string(kMaskedSuffix));
    std::ranges::sort(keys);
    return keys;
}

AtlasReport LoadAtlas(Atlas& atlas, const std::filesystem::path& data_root, std::span<const std::string> keys,
                      const std::filesystem::path& particle_package) {
    AtlasReport report;
    Resolver resolver{data_root, {}};
    std::vector<std::pair<std::string, TextureSource>> fires;  // after the still images, which come first
    const auto load = [&](const TextureSource& source, bool masked, std::string_view key) -> bool {
        const auto image = wand::load_hp1_p8_texture(source.package, source.reference, masked);
        if (image.status != wand::Hp1ProfileStatus::ok || image.mips.empty()) return false;
        const auto& mip = image.mips.front();
        return AddTile(atlas, key, mip.width, mip.height, image.rgba8).has_value();
    };
    // Fallback first: tile 0 is always the soft glow when the package decodes.
    if (!particle_package.empty()) {
        const std::array<std::string, 1> name{std::string(kFallbackName)};
        if (const auto reference = resolver.FindExport(particle_package, name)) {
            if (load({particle_package, *reference}, false, kFallbackKey)) {
                atlas.fallback_tile = atlas.tile_by_texture.at(std::string(kFallbackKey));
                atlas.has_fallback = true;
            }
        }
    }
    for (const auto& key : keys) {
        if (key.empty() || atlas.tile_by_texture.contains(key)) continue;
        ++report.requested;
        const bool masked = key.ends_with(kMaskedSuffix);
        const std::string_view path = masked ? std::string_view(key).substr(0, key.size() - kMaskedSuffix.size())
                                             : std::string_view(key);
        const auto source = resolver.Resolve(path, particle_package);
        // Snitch_Halo and Bludger_Halo are Fire.IceTexture: the SourceTexture
        // (<name>_Base in both) stands in, without the panning glass distortion.
        const auto still = [&] {
            const auto base = resolver.Resolve(std::string(path) + "_base", particle_package);
            return base && load(*base, masked, key);
        };
        if ((source && load(*source, masked, key)) || still()) {
            ++report.loaded;
        } else if (source && !masked) {
            fires.emplace_back(key, *source);
        } else {
            ++report.rejected;
            ++atlas.rejected;
            atlas.rejected_paths.push_back(key);
        }
    }
    // FireTexture has no pixels in the package; the wheel sparks of the potion cauldrons grow them.
    for (const auto& [key, source] : fires) {
        const auto fire = wand::load_hp1_fire_wheel(source.package, source.reference);
        if (fire.status == wand::Hp1ProfileStatus::ok &&
            AddFlipbook(atlas, key, fire.width, fire.height, fire.frame_count, fire.frame_rate, fire.rgba8)) {
            ++report.loaded;
        } else {
            ++report.rejected;
            ++atlas.rejected;
            atlas.rejected_paths.push_back(key);
        }
    }
    report.layers = atlas.layer_count;
    return report;
}

std::size_t LodSlots(const Budget& budget, float distance_m) {
    const std::size_t full = std::clamp<std::size_t>(budget.per_emitter, 1, particle_fx::kMaximumFxParticlesPerEmitter);
    if (!Finite(distance_m) || distance_m > budget.cull_m) return 0;
    if (distance_m <= budget.full_detail_m || budget.cull_m <= budget.full_detail_m) return full;
    const float t = (distance_m - budget.full_detail_m) / (budget.cull_m - budget.full_detail_m);
    const float lod = std::clamp(1.0F - t * (1.0F - std::clamp(budget.minimum_lod, 0.0F, 1.0F)), 0.0F, 1.0F);
    return std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(static_cast<float>(full) * lod)));
}

// The four flared walls of ChessSelectFlaredSquareMesh, seen from both sides.
std::array<Vertex, kSquareMarkerVertices> SquareMarkerVertices(const world_fx::SquareMarker& marker,
                                                               const std::array<float, 4>& uv_rect) {
    std::array<Vertex, kSquareMarkerVertices> out{};
    static constexpr std::array<std::array<float, 2>, 4> kSquare{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
    static constexpr std::array<std::array<unsigned, 2>, 6> kWall{{{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}};  // along, up
    for (unsigned wall = 0; wall < 4; ++wall)
        for (unsigned i = 0; i < 6; ++i) {
            const auto [along, top] = kWall[i];
            const auto& corner = kSquare[(wall + along) % 4];
            const float half = marker.size_m * 0.5F * (top ? world_fx::kSquareMarkerFlare : 1.0F);
            auto& v = out[wall * 6 + i];
            for (unsigned axis = 0; axis < 3; ++axis)
                v.position[axis] = marker.position[axis] + (marker.side[axis] * corner[0] + marker.ahead[axis] * corner[1]) * half +
                    (axis == 1 && top ? marker.size_m * world_fx::kSquareMarkerHeight : 0.0F);
            v.texture_uv[0] = uv_rect[0] + static_cast<float>(along) * uv_rect[2];
            v.texture_uv[1] = uv_rect[1] + (top ? 0.0F : 1.0F) * uv_rect[3];
            v.color[0] = marker.color[0]; v.color[1] = marker.color[1]; v.color[2] = marker.color[2];
            v.color[3] = std::clamp(marker.strength, 0.0F, 1.0F);
        }
    return out;
}

// PPRIM_TriTube: three ribbons whose edges form an equilateral
// triangle of circumradius `radius` around the motion axis, `half_length`
// along it. Without a usable velocity the tube stands along `fallback_axis`.
std::array<Vertex, kTriTubeVertices> TriTubeVertices(const std::array<float, 3>& centre, const std::array<float, 3>& velocity,
                                                     const std::array<float, 3>& fallback_axis, float half_length,
                                                     float radius, const std::array<float, 4>& uv_rect,
                                                     const std::array<float, 4>& color) {
    const auto norm = [](const std::array<float, 3>& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); };
    std::array<float, 3> axis = velocity;
    float length = norm(axis);
    if (!Finite(length) || length < 1.0e-4F) { axis = fallback_axis; length = norm(axis); }
    if (!Finite(length) || length < 1.0e-6F) { axis = {0, 1, 0}; length = 1; }
    for (auto& a : axis) a /= length;
    // Any perpendicular: cross with the world axis least aligned with `axis`.
    const std::array<float, 3> helper = std::fabs(axis[1]) < 0.9F ? std::array<float, 3>{0, 1, 0} : std::array<float, 3>{1, 0, 0};
    std::array<float, 3> u{axis[1] * helper[2] - axis[2] * helper[1], axis[2] * helper[0] - axis[0] * helper[2],
                           axis[0] * helper[1] - axis[1] * helper[0]};
    const float un = norm(u);
    for (auto& c : u) c /= un;
    const std::array<float, 3> w{axis[1] * u[2] - axis[2] * u[1], axis[2] * u[0] - axis[0] * u[2], axis[0] * u[1] - axis[1] * u[0]};
    std::array<std::array<float, 3>, 3> rim{};
    for (unsigned k = 0; k < 3; ++k) {
        const float angle = 2.0943951F * static_cast<float>(k);
        for (unsigned i = 0; i < 3; ++i) rim[k][i] = centre[i] + radius * (std::cos(angle) * u[i] + std::sin(angle) * w[i]);
    }
    std::array<Vertex, kTriTubeVertices> out{};
    static constexpr std::array<std::array<float, 2>, 6> kQuad{{{0, -1}, {1, -1}, {1, 1}, {0, -1}, {1, 1}, {0, 1}}};
    for (unsigned k = 0; k < 3; ++k) {
        const auto& a = rim[k];
        const auto& b = rim[(k + 1) % 3];
        for (unsigned c = 0; c < 6; ++c) {
            auto& v = out[k * 6 + c];
            const float t = kQuad[c][0], s = kQuad[c][1];
            for (unsigned i = 0; i < 3; ++i) v.position[i] = a[i] + (b[i] - a[i]) * t + axis[i] * s * half_length;
            v.texture_uv[0] = uv_rect[0] + t * uv_rect[2];
            v.texture_uv[1] = uv_rect[1] + (0.5F - s * 0.5F) * uv_rect[3];
            std::copy(color.begin(), color.end(), v.color);
        }
    }
    return out;
}

FrameStats BuildDrawList(const world_fx::World& world, const Atlas& atlas, const Camera& camera, const Budget& budget,
                         Vertex* vertices, std::size_t vertex_capacity, Batch* batches, std::size_t batch_capacity) {
    FrameStats stats;
    if (!world.draw_enabled || !vertices || !batches || !vertex_capacity || !batch_capacity || atlas.tiles.empty())
        return stats;
    if (!std::ranges::all_of(camera.head, Finite) || !std::ranges::all_of(camera.right, Finite) ||
        !std::ranges::all_of(camera.up, Finite))
        return stats;

    std::array<Entry, kMaximumEntries> entries{};
    std::size_t entry_count = 0;
    const auto add_emitter = [&](Source source, std::size_t index, const particle_fx::Emitter& e) {
        if (entry_count >= entries.size() || index > 0xffffU) return;
        if (e.hidden || !std::ranges::all_of(e.position, Finite)) return;
        ++stats.emitters_considered;
        const float distance = Distance(e.position, camera.head);
        const auto lod = LodSlots(budget, distance);
        const auto upper = UpperSlots(e.params, lod);
        if (lod == 0 || upper == 0) { ++stats.emitters_culled; return; }
        Entry entry;
        entry.source = source;
        entry.index = static_cast<std::uint16_t>(index);
        entry.blend = BlendForParams(e.params);
        entry.tile = TileAt(atlas, TileFor(atlas, e.params), world.clock);
        if (entry.tile >= atlas.tiles.size()) { ++stats.emitters_culled; return; }
        entry.layer = atlas.tiles[entry.tile].layer;
        entry.distance = distance;
        entry.slots = static_cast<std::uint32_t>(upper);
        entries[entry_count++] = entry;
    };
    const std::size_t placed = std::min(world.emitters.size(), particle_fx::kMaximumFxEmitters);
    for (std::size_t i = 0; i < placed; ++i) add_emitter(Source::placed, i, world.emitters[i]);
    for (std::size_t i = 0; i < world.bursts.size() && i < kMaximumBurstEntries; ++i)
        add_emitter(Source::burst, i, world.bursts[i]);
    // newest gameplay emitters first: they are the ones in view.
    for (std::size_t n = 0, i = world.gameplay.size(); i-- > 0 && n < kMaximumGameplayEntries; ++n)
        add_emitter(Source::gameplay, i, world.gameplay[i]);
    if (world.draw_light_glows && atlas.has_fallback)
        for (std::size_t i = 0, glows = 0; i < world.light_glows.size() && i < world.lights.size() &&
             glows < kMaximumGlowEntries && entry_count < entries.size(); ++i) {
            if (trigger_light::Brightness(world.lights[i]) <= 0.01F) continue;
            const float distance = Distance(world.light_glows[i].position, camera.head);
            if (!Finite(distance) || distance > budget.cull_m) continue;
            Entry entry;
            entry.source = Source::glow;
            entry.index = static_cast<std::uint16_t>(i);
            entry.blend = Blend::translucent;
            entry.tile = atlas.fallback_tile;
            entry.layer = atlas.tiles[entry.tile].layer;
            entry.distance = distance;
            entry.slots = 1;
            entries[entry_count++] = entry;
            ++glows;
        }
    // Runtime marker glows (the chess ChessSelectFlaredSquare stand-in): drawn
    // whenever world fx draw, not gated on draw_light_glows. Alpha blended with the
    // retail skin, so a white square shows it as well as a black one.
    if (const auto skin = atlas.tile_by_texture.find(std::string(world_fx::kSquareMarkerTexture) + std::string(kMaskedSuffix));
        skin != atlas.tile_by_texture.end())
        for (std::size_t i = 0; i < world.markers.size() && i < world_fx::kMaximumMarkers && entry_count < entries.size(); ++i) {
            const auto& g = world.markers[i];
            const float distance = Distance(g.position, camera.head);
            if (!Finite(distance) || distance > budget.cull_m || g.strength <= 0) continue;
            Entry entry;
            entry.source = Source::marker;
            entry.index = static_cast<std::uint16_t>(i);
            entry.blend = Blend::alpha;
            entry.tile = skin->second;
            entry.layer = atlas.tiles[entry.tile].layer;
            entry.distance = distance;
            entry.slots = kSquareMarkerVertices / 6;
            entries[entry_count++] = entry;
        }

    // Budget: nearest first. The upper slot bound is conservative, so the
    // written particle count never exceeds the cap.
    const auto first = entries.begin(), last = entries.begin() + static_cast<std::ptrdiff_t>(entry_count);
    std::sort(first, last, [](const Entry& a, const Entry& b) { return a.distance < b.distance; });
    std::size_t remaining = std::min(budget.max_particles, vertex_capacity / 6);
    std::size_t kept = 0;
    for (std::size_t i = 0; i < entry_count; ++i) {
        auto entry = entries[i];
        if (remaining == 0) { if (entry.source < Source::glow) ++stats.emitters_over_budget; continue; }
        entry.slots = static_cast<std::uint32_t>(std::min<std::size_t>(entry.slots, remaining));
        remaining -= entry.slots;
        entries[kept++] = entry;
    }
    // Batch order: pipeline, then texture layer. Inside a batch the
    // order-independent blends go nearest first; alpha-blended sprites go back
    // to front (per emitter; particles of one emitter keep slot order).
    std::sort(entries.begin(), entries.begin() + static_cast<std::ptrdiff_t>(kept), [](const Entry& a, const Entry& b) {
        if (BlendRank(a.blend) != BlendRank(b.blend)) return BlendRank(a.blend) < BlendRank(b.blend);
        if (a.layer != b.layer) return a.layer < b.layer;
        if (a.distance != b.distance) return a.blend == Blend::alpha ? a.distance > b.distance : a.distance < b.distance;
        return a.index < b.index;
    });

    std::array<ambient::Particle, particle_fx::kMaximumFxParticlesPerEmitter> scratch{};
    std::array<particle_fx::ParticleShape, particle_fx::kMaximumFxParticlesPerEmitter> shapes{};
    std::size_t vertex_count = 0;
    const auto& right = camera.right;
    const auto& up = camera.up;
    // View axis (normal of the camera right/up plane).
    const std::array<float, 3> view{right[1] * up[2] - right[2] * up[1], right[2] * up[0] - right[0] * up[2],
                                    right[0] * up[1] - right[1] * up[0]};
    const auto dot = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    for (std::size_t i = 0; i < kept; ++i) {
        const auto& entry = entries[i];
        std::size_t count = 0;
        // EParticlePrimitive: PPRIM_Line (0) and PPRIM_Liquid (2) stretch along the
        // velocity; Billboard (1) faces the camera. Shard (3) is a
        // velocity-aligned diamond, TriTube (4) three ribbons around the velocity.
        bool aligned = false;
        std::uint8_t primitive = 1;
        const particle_fx::Emitter* ground = nullptr;  // floor decal
        if (entry.source == Source::glow) {
            const auto& g = world.light_glows[entry.index];
            const float brightness = trigger_light::Brightness(world.lights[entry.index]);
            scratch[0].position = g.position;
            scratch[0].size_m = g.size_m;
            scratch[0].color = {g.color[0], g.color[1], g.color[2], std::clamp(g.strength * brightness, 0.0F, 1.0F)};
            shapes[0] = {g.size_m, {}, 0};
            count = 1;
        } else if (entry.source == Source::marker) {  // no TriggerLight brightness
            count = 1;  // walls written below
        } else {
            const auto& e = entry.source == Source::placed ? world.emitters[entry.index] :
                entry.source == Source::gameplay ? world.gameplay[entry.index] : world.bursts[entry.index];
            count = particle_fx::BuildParticles(std::span<const particle_fx::Emitter>(&e, 1), world.clock, camera.head,
                                                scratch.data(), entry.slots, entry.slots, shapes.data());
            primitive = e.params.render_primitive;
            if (e.params.sprite && e.params.ground) ground = &e;
            aligned = primitive == 0 || primitive == 2 || primitive == 3;
            if (count) {
                ++stats.emitters_drawn;
                if (primitive == 3) ++stats.emitters_shard;
                else if (primitive == 4) ++stats.emitters_tritube;
                else if (primitive > 4) ++stats.emitters_unsupported_primitive;
            }
        }
        if (!count) continue;
        if (stats.batches == 0 || batches[stats.batches - 1].blend != entry.blend ||
            batches[stats.batches - 1].layer != entry.layer) {
            if (stats.batches >= std::min(batch_capacity, budget.max_batches)) break;
            batches[stats.batches++] = {entry.blend, entry.layer, static_cast<std::uint32_t>(vertex_count), 0};
        }
        const auto& rect = atlas.tiles[entry.tile].uv_rect;
        auto& batch = batches[stats.batches - 1];
        if (entry.source == Source::marker) {
            if (vertex_count + kSquareMarkerVertices > vertex_capacity) continue;
            const auto walls = SquareMarkerVertices(world.markers[entry.index], rect);
            std::copy(walls.begin(), walls.end(), vertices + vertex_count);
            vertex_count += walls.size();
            batch.vertex_count += static_cast<std::uint32_t>(walls.size());
            ++stats.particles;
            continue;
        }
        const std::size_t per_particle = primitive == 4 ? kTriTubeVertices : 6;
        for (std::size_t p = 0; p < count && vertex_count + per_particle <= vertex_capacity; ++p) {
            const auto& particle = scratch[p];
            const float half_width = particle.size_m * 0.5F;
            const float half_length = shapes[p].length_m * 0.5F;
            if (!Finite(half_width) || half_width <= 0 || !Finite(half_length) || half_length <= 0) continue;
            if (primitive == 4) {  // TriTube
                const auto tube = TriTubeVertices(particle.position, shapes[p].velocity, up, half_width, half_length,
                                                  rect, particle.color);
                std::copy(tube.begin(), tube.end(), vertices + vertex_count);
                vertex_count += tube.size();
                batch.vertex_count += static_cast<std::uint32_t>(tube.size());
                ++stats.particles;
                continue;
            }
            // SizeWidth runs along `across`, SizeLength along `along`. Billboards use
            // the camera right/up axes. Line/Liquid particles are stretched along
            // their motion: SizeWidth ("horizontal dimension, local space") lies on
            // the view-plane projection of the velocity, SizeLength across it. Every
            // owned Liquid emitter authors Width >= Length (fountain/shower water,
            // e.g. soft_pfx 10x2, Serpent_Fountain 12x3), so this draws streaks.
            std::array<float, 3> across = right, along = up;
            if (ground) { across = ground->right; along = ground->forward; }
            if (aligned) {
                const auto& velocity = shapes[p].velocity;
                const float into_view = dot(velocity, view);
                std::array<float, 3> projected{};
                for (unsigned axis = 0; axis < 3; ++axis) projected[axis] = velocity[axis] - view[axis] * into_view;
                const float norm = std::sqrt(dot(projected, projected));
                if (Finite(norm) && norm > 1.0e-4F) {
                    for (unsigned axis = 0; axis < 3; ++axis) across[axis] = projected[axis] / norm;
                    // along = view x across: unit, in the view plane, perpendicular to the motion.
                    along = {view[1] * across[2] - view[2] * across[1], view[2] * across[0] - view[0] * across[2],
                             view[0] * across[1] - view[1] * across[0]};
                }
                // Near-zero (or head-on) velocity keeps the camera axes.
            } else if (primitive == 1 && shapes[p].rotation != 0.0F) {  // SpinRate
                const float c = std::cos(shapes[p].rotation), s = std::sin(shapes[p].rotation);
                for (unsigned axis = 0; axis < 3; ++axis) {
                    across[axis] = right[axis] * c + up[axis] * s;
                    along[axis] = up[axis] * c - right[axis] * s;
                }
            }
            // Corners: (-1,-1) (1,-1) (1,1) (-1,-1) (1,1) (-1,1); v grows downwards.
            static constexpr std::array<std::array<float, 2>, 6> kCorners{{{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}}};
            // Shard: the same six vertices as a diamond (tips on the
            // motion axis, waist across it): (-1,0) (0,-1) (1,0) (-1,0) (1,0) (0,1).
            static constexpr std::array<std::array<float, 2>, 6> kShard{{{-1, 0}, {0, -1}, {1, 0}, {-1, 0}, {1, 0}, {0, 1}}};
            for (const auto& corner : primitive == 3 ? kShard : kCorners) {
                Vertex v{};
                for (unsigned axis = 0; axis < 3; ++axis)
                    v.position[axis] = particle.position[axis] + across[axis] * corner[0] * half_width +
                        along[axis] * corner[1] * half_length;
                v.texture_uv[0] = rect[0] + (corner[0] * 0.5F + 0.5F) * rect[2];
                v.texture_uv[1] = rect[1] + (0.5F - corner[1] * 0.5F) * rect[3];
                std::copy(particle.color.begin(), particle.color.end(), v.color);
                vertices[vertex_count++] = v;
            }
            batch.vertex_count += 6;
            ++stats.particles;
        }
    }
    // Drop a trailing empty batch (every particle of its emitter was degenerate).
    while (stats.batches && batches[stats.batches - 1].vertex_count == 0) --stats.batches;
    stats.vertices = vertex_count;
    return stats;
}

}  // namespace hpvr::quest::particle_render
