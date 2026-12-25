// Host tests for the CPU side of the Quest ParticleFX renderer
// (texture atlas, blend selection, billboards, batching, budget/LOD).
// With the owned install root as argument it also resolves and decodes every
// particle texture used by the campaign maps.
#include "hpvr/quest_particle_render.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace q = hpvr::quest;
namespace pr = hpvr::quest::particle_render;
namespace fx = hpvr::quest::particle_fx;
namespace wand = hpvr::wand;

int checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Near(float a, float b, float eps = 1e-4F) { return std::fabs(a - b) <= eps; }

std::vector<std::uint8_t> Solid(std::uint32_t w, std::uint32_t h, std::uint8_t r, std::uint8_t g, std::uint8_t b,
                                std::uint8_t a = 255) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h * 4);
    for (std::size_t i = 0; i < out.size(); i += 4) { out[i] = r; out[i + 1] = g; out[i + 2] = b; out[i + 3] = a; }
    return out;
}

fx::Emitter Fountain(std::int32_t ref, std::array<float, 3> position, std::string texture, std::uint8_t style = 0,
                     bool style_serialized = false) {
    auto p = fx::EngineParticleParams();
    p.particles_per_sec = {40, 0};
    p.lifetime = {1, 0};
    p.texture = std::move(texture);
    p.style = style;
    p.style_serialized = style_serialized;
    fx::Frame frame;
    auto e = fx::MakeEmitter(p, frame, {0, 0, 0}, p.rotation, ref);
    e.position = position;
    return e;
}

pr::Atlas TestAtlas() {
    auto atlas = pr::MakeAtlas(64, 64, 10, 2, 4);
    const auto glow = Solid(8, 8, 255, 255, 255);
    const auto spark = Solid(16, 16, 255, 0, 0);
    const auto smoke = Solid(16, 16, 0, 0, 255, 0);
    Check(pr::AddTile(atlas, "#glow", 8, 8, glow) == 0, "glow tile 0");
    atlas.fallback_tile = 0;
    atlas.has_fallback = true;
    Check(pr::AddTile(atlas, "hp_fx.particles.spark", 16, 16, spark) == 1, "spark tile 1");
    Check(pr::AddTile(atlas, "hp_fx.particles.smoke#masked", 16, 16, smoke) == 2, "smoke tile 2");
    return atlas;
}

void Blends() {
    Check(pr::BlendForStyle(3) == pr::Blend::translucent, "STY_Translucent");
    Check(pr::BlendForStyle(4) == pr::Blend::modulated, "STY_Modulated");
    Check(pr::BlendForStyle(1) == pr::Blend::alpha && pr::BlendForStyle(2) == pr::Blend::alpha, "STY_Normal/Masked");
    Check(pr::BlendForStyle(0) == pr::Blend::translucent && pr::BlendForStyle(9) == pr::Blend::translucent, "fallback");
    auto p = fx::EngineParticleParams();
    Check(pr::BlendForParams(p) == pr::Blend::translucent, "unset style draws translucent");
    p.style = 1;
    Check(pr::BlendForParams(p) == pr::Blend::translucent, "unserialized STY_Normal default still translucent");
    p.style_serialized = true;
    Check(pr::BlendForParams(p) == pr::Blend::alpha, "explicit STY_Normal draws alpha");
    p.texture = "HP_FX.Particles.Smoke";
    Check(pr::TextureKey(p) == "hp_fx.particles.smoke#masked", "masked key");
    p.style = 4;
    Check(pr::TextureKey(p) == "hp_fx.particles.smoke", "plain key");
    p.texture.clear();
    Check(pr::TextureKey(p).empty(), "no texture no key");
}

void AtlasPacking() {
    auto atlas = pr::MakeAtlas(64, 32, 7, 2, 4);
    const auto red = Solid(4, 4, 255, 0, 0);
    for (int i = 0; i < 32; ++i)
        Check(pr::AddTile(atlas, "t" + std::to_string(i), 4, 4, red).value_or(999) == i, "tile index " + std::to_string(i));
    Check(!pr::AddTile(atlas, "overflow", 4, 4, red).has_value(), "atlas full after 2 layers x 16 tiles");
    Check(pr::AddTile(atlas, "t3", 4, 4, red) == 3, "duplicate key returns existing tile");
    Check(atlas.layer_count == 2 && atlas.rgba8.size() == 2U * 64 * 32 * 4, "two layers allocated");
    Check(atlas.tiles[0].layer == 7 && atlas.tiles[16].layer == 8, "absolute layer numbers");
    Check(!pr::AddTile(atlas, "bad", 4, 4, std::vector<std::uint8_t>(3)).has_value(), "short pixel buffer rejected");
    for (const auto& tile : atlas.tiles) {
        Check(tile.uv_rect[0] > 0 && tile.uv_rect[1] > 0, "inset origin");
        Check(tile.uv_rect[0] + tile.uv_rect[2] < 1.0F + 1e-6F && tile.uv_rect[1] + tile.uv_rect[3] < 1.0F + 1e-6F, "rect in layer");
    }
    // Tile 5 = column 1, row 1 of layer 0: pixel (16..31, 8..15).
    auto atlas2 = pr::MakeAtlas(64, 32, 0, 1, 4);
    for (int i = 0; i < 5; ++i) (void)pr::AddTile(atlas2, "a" + std::to_string(i), 2, 2, Solid(2, 2, 0, 0, 0));
    const auto green = Solid(2, 2, 0, 200, 0);
    Check(pr::AddTile(atlas2, "green", 2, 2, green) == 5, "tile 5");
    const auto px = [&](unsigned x, unsigned y) { return atlas2.rgba8[(static_cast<std::size_t>(y) * 64 + x) * 4 + 1]; };
    Check(px(16, 8) == 200 && px(31, 15) == 200 && px(15, 8) == 0 && px(32, 8) == 0 && px(16, 16) == 0, "tile 5 pixels");
    Check(Near(atlas2.tiles[5].uv_rect[0], 16.5F / 64) && Near(atlas2.tiles[5].uv_rect[1], 8.5F / 32), "tile 5 uv");
    Check(pr::TileFor(atlas2, "missing") == atlas2.fallback_tile, "missing texture uses fallback");
}

void Lod() {
    pr::Budget b;
    b.per_emitter = 40;
    b.full_detail_m = 5;
    b.cull_m = 25;
    b.minimum_lod = 0.25F;
    Check(pr::LodSlots(b, 0) == 40 && pr::LodSlots(b, 5) == 40, "full detail near");
    Check(pr::LodSlots(b, 15) == 25, "half way 62.5%");
    Check(pr::LodSlots(b, 25) == 10, "minimum lod at cull distance");
    Check(pr::LodSlots(b, 25.01F) == 0 && pr::LodSlots(b, NAN) == 0, "culled");
    for (float d = 5; d < 25; d += 0.5F) Check(pr::LodSlots(b, d) >= pr::LodSlots(b, d + 0.5F), "monotonic");
}

struct Frame {
    std::vector<pr::Vertex> vertices = std::vector<pr::Vertex>(8192);
    std::array<pr::Batch, 32> batches{};
    pr::FrameStats stats;
};

Frame Draw(const q::world_fx::World& world, const pr::Atlas& atlas, const pr::Camera& camera, const pr::Budget& budget = {}) {
    Frame f;
    f.stats = pr::BuildDrawList(world, atlas, camera, budget, f.vertices.data(), f.vertices.size(), f.batches.data(),
                                f.batches.size());
    return f;
}

// Looped textures: small frames share cells, large ones are resampled to one cell each.
void Flipbooks() {
    std::vector<std::uint8_t> frames;
    for (int f = 0; f < 10; ++f) { const auto image = Solid(8, 8, static_cast<std::uint8_t>(10 + f), 0, 0); frames.insert(frames.end(), image.begin(), image.end()); }
    auto atlas = pr::MakeAtlas(64, 64, 7, 2, 4);  // 16 px cells: four 8 px frames each
    Check(pr::AddTile(atlas, "still", 4, 4, Solid(4, 4, 200, 0, 0)) == 0, "still tile");
    Check(pr::AddFlipbook(atlas, "fire", 8, 8, 10, 30, frames) == 1, "first frame follows the still tile");
    Check(atlas.tiles.size() == 11 && atlas.cells == 4 && atlas.layer_count == 1, "ten frames in three cells");
    Check(pr::AddTile(atlas, "after", 4, 4, Solid(4, 4, 99, 0, 0)) == 11 && atlas.cells == 5, "next still tile starts a new cell");
    for (std::uint16_t t = 0; t < 12; ++t) {
        const auto& uv = atlas.tiles[t].uv_rect;
        const auto x = static_cast<std::size_t>(uv[0] * 64), y = static_cast<std::size_t>(uv[1] * 64);
        Check(atlas.rgba8[(y * 64 + x) * 4] == (t == 0 ? 200 : t == 11 ? 99 : 9 + t), "pixels of tile " + std::to_string(t));
        Check(Near(uv[2] * 64, t == 0 || t == 11 ? 15.0F : 7.0F), "frames keep their own size");
    }
    Check(pr::TileAt(atlas, 1, 0) == 1 && pr::TileAt(atlas, 1, 0.05) == 2 && pr::TileAt(atlas, 1, 9.5 / 30) == 10 &&
          pr::TileAt(atlas, 1, 10.5 / 30) == 1, "frames run and loop");
    Check(pr::TileAt(atlas, 0, 5) == 0 && pr::TileAt(atlas, 11, 5) == 11 && pr::TileAt(atlas, 1, NAN) == 1 && pr::TileAt(atlas, 1, -1) == 1, "still tiles stay");
    const auto before = atlas.tiles.size();
    std::vector<std::uint8_t> many(8 * 8 * 4 * 200);
    Check(!pr::AddFlipbook(atlas, "big", 8, 8, 200, 30, many) && atlas.tiles.size() == before && atlas.cells == 5, "no room: nothing is added");
    Check(!pr::AddFlipbook(atlas, "bad", 8, 8, 3, 0, many) && !pr::AddFlipbook(atlas, "short", 8, 8, 201, 30, many), "bad input refused");
    Check(pr::AddFlipbook(atlas, "wide", 32, 32, 2, 10, std::vector<std::uint8_t>(32 * 32 * 4 * 2, 5)) == 12 && atlas.cells == 7, "large frames use a cell each");
    // The drawn UVs follow the world clock.
    q::world_fx::World world;
    world.draw_enabled = true;
    world.emitters.push_back(Fountain(1, {0, 0, -3}, "fire"));
    pr::Camera camera;
    const auto inside = [&](double clock, std::uint16_t tile) {
        world.clock = clock;
        const auto frame = Draw(world, atlas, camera);
        const auto& uv = atlas.tiles[tile].uv_rect;
        Check(frame.stats.vertices > 0, "flipbook particles are drawn");
        for (std::size_t i = 0; i < frame.stats.vertices; ++i)
            Check(frame.vertices[i].texture_uv[0] >= uv[0] - 1e-5F && frame.vertices[i].texture_uv[0] <= uv[0] + uv[2] + 1e-5F &&
                  frame.vertices[i].texture_uv[1] >= uv[1] - 1e-5F && frame.vertices[i].texture_uv[1] <= uv[1] + uv[3] + 1e-5F, "frame uv");
    };
    inside(3.01, 1); inside(3.05, 2); inside(3.11, 4);
}

void DrawList() {
    const auto atlas = TestAtlas();
    q::world_fx::World world;
    world.clock = 3.0;
    world.emitters.push_back(Fountain(1, {0, 1, -2}, "hp_fx.particles.spark"));
    world.emitters.push_back(Fountain(2, {1, 1, -3}, "hp_fx.particles.smoke", 2, true));        // masked -> alpha
    world.emitters.push_back(Fountain(3, {-1, 1, -2}, "hp_fx.particles.spark", 4, true));      // modulated
    world.emitters.push_back(Fountain(4, {0, 1, -4}, "missing.texture"));                       // fallback tile
    world.emitters.push_back(Fountain(5, {0, 1, -2}, "hp_fx.particles.spark"));
    world.emitters.back().hidden = true;
    world.emitters.push_back(Fountain(6, {0, 1, -200}, "hp_fx.particles.spark"));             // culled
    pr::Camera camera;
    camera.head = {0, 1.6F, 0};

    Check(Draw(world, atlas, camera).stats.vertices == 0, "draw disabled writes nothing");
    world.draw_enabled = true;
    const auto f = Draw(world, atlas, camera);
    Check(f.stats.emitters_considered == 5 && f.stats.emitters_culled == 1, "hidden skipped, far culled");
    Check(f.stats.emitters_drawn == 4, "four emitters drawn");
    Check(f.stats.particles > 0 && f.stats.vertices == f.stats.particles * 6, "6 vertices per particle");
    // alpha (layer 10) -> modulated (10) -> translucent (10): three batches, ordered by pipeline.
    Check(f.stats.batches == 3, "three pipeline batches, got " + std::to_string(f.stats.batches));
    Check(f.batches[0].blend == pr::Blend::alpha && f.batches[1].blend == pr::Blend::modulated &&
              f.batches[2].blend == pr::Blend::translucent, "batch order alpha, modulated, translucent");
    std::uint32_t total = 0;
    for (std::size_t i = 0; i < f.stats.batches; ++i) {
        Check(f.batches[i].first_vertex == total && f.batches[i].layer == 10, "contiguous batches");
        total += f.batches[i].vertex_count;
    }
    Check(total == f.stats.vertices, "batches cover all vertices");
    // Billboards: every quad lies in the camera right/up plane (constant z here).
    for (std::size_t v = 0; v < f.stats.vertices; v += 6) {
        const auto& a = f.vertices[v];
        for (unsigned k = 1; k < 6; ++k) Check(Near(f.vertices[v + k].position[2], a.position[2]), "quad faces camera");
        const float w = f.vertices[v + 1].position[0] - f.vertices[v].position[0];
        const float h = f.vertices[v + 2].position[1] - f.vertices[v + 1].position[1];
        Check(w > 0 && Near(w, h, 1e-4F), "square sprite");
        Check(f.vertices[v].texture_uv[1] > f.vertices[v + 2].texture_uv[1], "v flipped: top of sprite is v=0");
    }
    // UVs stay inside the tile of their batch.
    const auto inside = [&](const pr::Batch& batch, std::uint16_t tile) {
        const auto& r = atlas.tiles[tile].uv_rect;
        for (std::uint32_t v = batch.first_vertex; v < batch.first_vertex + batch.vertex_count; ++v) {
            const auto& uv = f.vertices[v].texture_uv;
            if (uv[0] < r[0] - 1e-6F || uv[0] > r[0] + r[2] + 1e-6F || uv[1] < r[1] - 1e-6F || uv[1] > r[1] + r[3] + 1e-6F)
                return false;
        }
        return true;
    };
    Check(inside(f.batches[0], 2), "alpha batch samples the masked smoke tile");
    Check(inside(f.batches[1], 1), "modulated batch samples spark");
    // Same-eye determinism: a second build is identical.
    const auto g = Draw(world, atlas, camera);
    Check(g.stats.vertices == f.stats.vertices &&
              std::equal(f.vertices.begin(), f.vertices.begin() + static_cast<std::ptrdiff_t>(f.stats.vertices),
                         g.vertices.begin(), [](const pr::Vertex& a, const pr::Vertex& b) {
                             return std::memcmp(&a, &b, sizeof(a)) == 0;
                         }),
          "deterministic frame");
    // Rotated camera: quads follow camera axes.
    pr::Camera side = camera;
    side.right = {0, 0, 1};
    side.up = {0, 1, 0};
    const auto s = Draw(world, atlas, side);
    for (std::size_t v = 0; v < s.stats.vertices; v += 6)
        for (unsigned k = 1; k < 6; ++k) Check(Near(s.vertices[v + k].position[0], s.vertices[v].position[0]), "side quad");
    // Invalid inputs.
    pr::Camera bad = camera;
    bad.head[0] = NAN;
    Check(Draw(world, atlas, bad).stats.vertices == 0, "non-finite camera");
    Check(pr::BuildDrawList(world, pr::Atlas{}, camera, {}, nullptr, 0, nullptr, 0).vertices == 0, "null outputs");
}

void BudgetCaps() {
    const auto atlas = TestAtlas();
    q::world_fx::World world;
    world.draw_enabled = true;
    world.clock = 5;
    for (int i = 0; i < 40; ++i)
        world.emitters.push_back(Fountain(100 + i, {0, 1, -1.0F - static_cast<float>(i) * 0.5F}, "hp_fx.particles.spark"));
    pr::Camera camera;
    pr::Budget budget;
    budget.max_particles = 200;
    const auto f = Draw(world, atlas, camera, budget);
    Check(f.stats.particles <= 200, "global cap holds: " + std::to_string(f.stats.particles));
    Check(f.stats.emitters_over_budget > 0, "far emitters dropped first");
    // The nearest emitter keeps its full LOD.
    q::world_fx::World nearest;
    nearest.draw_enabled = true;
    nearest.clock = 5;
    nearest.emitters.push_back(world.emitters.front());
    const auto n = Draw(nearest, atlas, camera, budget);
    // Every one of the nearest emitter's particles is also in the capped frame (first batch, nearest first).
    Check(n.stats.particles > 0 && f.stats.particles >= n.stats.particles, "nearest emitter kept");
    Check(std::memcmp(n.vertices.data(), f.vertices.data(), n.stats.vertices * sizeof(pr::Vertex)) == 0,
          "nearest emitter drawn first and intact");
    // Vertex capacity is a hard cap too.
    std::vector<pr::Vertex> small(60);
    std::array<pr::Batch, 4> batches{};
    const auto t = pr::BuildDrawList(world, atlas, camera, {}, small.data(), small.size(), batches.data(), batches.size());
    Check(t.vertices <= 60 && t.particles <= 10, "vertex capacity cap");
    // Batch capacity: alternating textures across layers limited to max_batches.
    auto two = pr::MakeAtlas(64, 64, 0, 2, 1);
    (void)pr::AddTile(two, "#glow", 2, 2, Solid(2, 2, 255, 255, 255));
    (void)pr::AddTile(two, "b", 2, 2, Solid(2, 2, 255, 255, 255));
    two.has_fallback = true;
    q::world_fx::World mixed;
    mixed.draw_enabled = true;
    mixed.clock = 5;
    for (int i = 0; i < 6; ++i) mixed.emitters.push_back(Fountain(200 + i, {0, 1, -2.0F - i}, i % 2 ? "b" : "#none"));
    const auto m = Draw(mixed, two, camera);
    Check(m.stats.batches == 2, "sorted by layer: two batches for two layers");
}

void AlphaOrder() {
    const auto atlas = TestAtlas();
    q::world_fx::World world;
    world.draw_enabled = true;
    world.clock = 3;
    world.emitters.push_back(Fountain(1, {0, 1, -2}, "hp_fx.particles.smoke", 2, true));
    world.emitters.push_back(Fountain(2, {0, 1, -9}, "hp_fx.particles.smoke", 2, true));
    pr::Camera camera;
    const auto f = Draw(world, atlas, camera);
    Check(f.stats.batches == 1 && f.stats.particles > 2, "one alpha batch");
    // Back to front: the first quad belongs to the far emitter (z around -9).
    Check(f.vertices[0].position[2] < -5 && f.vertices[f.stats.vertices - 1].position[2] > -5, "alpha drawn back to front");
}

void Glows() {
    const auto atlas = TestAtlas();
    q::world_fx::World world;
    world.draw_enabled = true;
    q::trigger_light::Light on;
    on.alpha = 1;
    q::trigger_light::Light off;
    world.lights = {on, off};
    world.light_glows = {{1, {0, 2, -3}, {1, 0.5F, 0}, 0.6F, 0.35F}, {2, {0, 2, -4}, {1, 1, 1}, 0.6F, 0.35F}};
    pr::Camera camera;
    const auto f = Draw(world, atlas, camera);
    Check(f.stats.particles == 1 && f.stats.batches == 1 && f.batches[0].blend == pr::Blend::translucent, "one lit glow");
    Check(Near(f.vertices[0].color[3], 0.35F) && Near(f.vertices[0].color[1], 0.5F), "glow colour and strength");
    world.draw_light_glows = false;
    Check(Draw(world, atlas, camera).stats.particles == 0, "glows can be disabled");
}

void Bursts() {
    const auto atlas = TestAtlas();
    q::world_fx::World world;
    world.draw_enabled = true;
    auto p = fx::EngineParticleParams();
    p.particles_max = 12;
    p.particles_per_sec = {100, 0};
    p.lifetime = {0.5F, 0};
    p.texture = "hp_fx.particles.spark";
    world.bursts.push_back(fx::MakeBurst(p, {0, 1, -2}, 1.0, 7));
    world.clock = 1.1;
    pr::Camera camera;
    const auto f = Draw(world, atlas, camera);
    Check(f.stats.particles > 0 && f.stats.particles <= 12, "burst draws its ParticlesMax at most");
    world.clock = 10;
    Check(Draw(world, atlas, camera).stats.particles == 0, "burst ends");
}

std::array<float, 3> Edge(const pr::Vertex& a, const pr::Vertex& b) {
    return {b.position[0] - a.position[0], b.position[1] - a.position[1], b.position[2] - a.position[2]};
}
float Length(const std::array<float, 3>& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// SizeWidth x SizeLength quads; Line/Liquid primitives stretch SizeWidth along the
// view-plane velocity, Billboards keep the camera axes, Shard/TriTube fall back.
void Shapes() {
    const auto atlas = TestAtlas();
    pr::Camera camera;
    camera.head = {0, 1.6F, 0};
    const auto world_with = [](std::uint8_t primitive, float speed) {
        q::world_fx::World world;
        world.draw_enabled = true;
        world.clock = 3.0;
        auto e = Fountain(11, {0, 1, -2}, "hp_fx.particles.spark");
        e.params.render_primitive = primitive;
        e.params.size_width = {10, 0};  // soft_pfx on Lev2_HogFront: W 10, L 2
        e.params.size_length = {2, 0};
        e.params.speed = {speed, 0};
        e.params.angular_spread_width = {60, 0};
        e.params.angular_spread_height = {60, 0};
        world.emitters.push_back(e);
        return world;
    };
    // Billboard: SizeWidth along camera right, SizeLength along camera up.
    {
        const auto f = Draw(world_with(1, 50), atlas, camera);
        Check(f.stats.particles > 0 && f.stats.emitters_unsupported_primitive == 0, "billboard drawn");
        for (std::size_t v = 0; v < f.stats.vertices; v += 6) {
            const auto w = Edge(f.vertices[v], f.vertices[v + 1]), h = Edge(f.vertices[v + 1], f.vertices[v + 2]);
            Check(Near(w[0], 0.2F) && Near(w[1], 0) && Near(h[1], 0.04F) && Near(h[0], 0), "billboard 10 x 2 uu quad");
        }
    }
    // Liquid (2) and Line (0): width edge parallel to the projected velocity, in the view plane.
    for (const std::uint8_t primitive : {std::uint8_t{2}, std::uint8_t{0}}) {
        const auto world = world_with(primitive, 120);
        const auto f = Draw(world, atlas, camera);
        Check(f.stats.particles > 0, "liquid drawn");
        std::array<q::ambient::Particle, 64> particles{};
        std::array<fx::ParticleShape, 64> shapes{};
        const auto n = fx::BuildParticles(world.emitters, world.clock, camera.head, particles.data(), particles.size(),
                                          fx::kMaximumFxParticlesPerEmitter, shapes.data());
        Check(n == f.stats.particles, "same particles as the draw list");
        bool tilted = false;
        for (std::size_t i = 0; i < n; ++i) {
            const auto& v = f.vertices[i * 6];
            const auto w = Edge(v, f.vertices[i * 6 + 1]), h = Edge(f.vertices[i * 6 + 1], f.vertices[i * 6 + 2]);
            Check(Near(Length(w), 0.2F) && Near(Length(h), 0.04F), "liquid keeps 10 x 2 uu extents");
            Check(Near(w[2], 0) && Near(h[2], 0), "liquid quad lies in the view plane");
            Check(Near(w[0] * h[0] + w[1] * h[1], 0, 1e-5F), "liquid edges perpendicular");
            const auto& vel = shapes[i].velocity;
            const float vlen = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1]);
            Check(vlen > 0.1F, "moving particle");
            const float cross = (w[0] * vel[1] - w[1] * vel[0]) / (Length(w) * vlen);
            Check(std::fabs(cross) < 1e-3F, "width edge follows the velocity");
            tilted = tilted || std::fabs(w[0]) > 0.05F;
        }
        Check(tilted, "angular spread tilts some streaks off the camera axes");
        // Mostly upward launch (pitch 16464): streaks are vertical-ish, unlike the billboard.
        const auto w0 = Edge(f.vertices[0], f.vertices[1]);
        Check(std::fabs(w0[1]) > 0, "streak has a vertical component");
    }
    // Liquid without motion falls back to the camera axes.
    {
        const auto f = Draw(world_with(2, 0), atlas, camera);
        Check(f.stats.particles > 0, "still liquid drawn");
        for (std::size_t v = 0; v < f.stats.vertices; v += 6) {
            const auto w = Edge(f.vertices[v], f.vertices[v + 1]);
            Check(Near(w[0], 0.2F) && Near(w[1], 0), "zero velocity keeps the camera axes");
        }
    }
    // Shard: a velocity-aligned diamond (tips 10 uu apart along the
    // motion, waist 2 uu across), six vertices per particle.
    {
        const auto f = Draw(world_with(3, 120), atlas, camera);
        Check(f.stats.particles > 0 && f.stats.emitters_shard == 1 && f.stats.emitters_unsupported_primitive == 0, "shard drawn");
        Check(f.stats.vertices == f.stats.particles * 6, "shard: six vertices per particle");
        for (std::size_t v = 0; v < f.stats.vertices; v += 6) {
            const auto tips = Edge(f.vertices[v], f.vertices[v + 2]), waist = Edge(f.vertices[v + 1], f.vertices[v + 5]);
            Check(Near(Length(tips), 0.2F) && Near(Length(waist), 0.04F), "shard tip-to-tip 10 uu, waist 2 uu");
            Check(Near(tips[0] * waist[0] + tips[1] * waist[1] + tips[2] * waist[2], 0, 1e-5F), "shard axes perpendicular");
            Check(Near(f.vertices[v].position[0], f.vertices[v + 3].position[0]), "shard triangles share the tip");
        }
    }
    // TriTube: three ribbons (18 vertices) around the 3D velocity.
    {
        const auto f = Draw(world_with(4, 120), atlas, camera);
        Check(f.stats.particles > 0 && f.stats.emitters_tritube == 1 && f.stats.emitters_unsupported_primitive == 0, "tritube drawn");
        Check(f.stats.vertices == f.stats.particles * pr::kTriTubeVertices, "tritube: 18 vertices per particle");
        Check(f.stats.batches == 1 && f.batches[0].vertex_count == f.stats.vertices, "tritube batch covers its vertices");
        const auto tube = pr::TriTubeVertices({0, 0, 0}, {0, 0, 3}, {0, 1, 0}, 0.5F, 0.1F, {0, 0, 1, 1}, {1, 1, 1, 1});
        float zmin = 1, zmax = -1;
        for (const auto& v : tube) {
            zmin = std::min(zmin, v.position[2]);
            zmax = std::max(zmax, v.position[2]);
            Check(Near(std::hypot(v.position[0], v.position[1]), 0.1F, 1e-5F), "rim on the circumradius");
            Check(v.texture_uv[0] >= 0 && v.texture_uv[0] <= 1 && v.texture_uv[1] >= 0 && v.texture_uv[1] <= 1, "uv in tile");
        }
        Check(Near(zmin, -0.5F) && Near(zmax, 0.5F), "tube spans half_length along the velocity");
        const auto still = pr::TriTubeVertices({1, 2, 3}, {0, 0, 0}, {0, 1, 0}, 0.25F, 0.1F, {0, 0, 1, 1}, {1, 1, 1, 1});
        float ymin = 10, ymax = -10;
        for (const auto& v : still) { ymin = std::min(ymin, v.position[1]); ymax = std::max(ymax, v.position[1]); }
        Check(Near(ymin, 1.75F) && Near(ymax, 2.25F), "no velocity: tube along the fallback axis");
        // A buffer that fits fewer than 18 vertices draws no partial tube.
        std::array<pr::Vertex, 17> small{};
        std::array<pr::Batch, 4> b{};
        const auto s = pr::BuildDrawList(world_with(4, 120), atlas, camera, {}, small.data(), small.size(), b.data(), b.size());
        Check(s.vertices == 0, "no partial tritube");
    }
}

void Owned(const std::filesystem::path& root) {
    const auto particle = root / "System/HPParticle.u";
    Check(std::filesystem::exists(particle), "owned HPParticle.u");
    // Every campaign map that places particle effects.
    std::size_t maps = 0, emitters = 0, total_rejected = 0;
    std::set<std::string> all_keys;
    std::map<int, std::size_t> styles, primitives;
    std::map<std::string, std::size_t> aligned_by_map;
    for (const auto& entry : std::filesystem::directory_iterator(root / "Maps")) {
        if (entry.path().extension() != ".unr") continue;
        const auto census = wand::inspect_hp1_actor_visuals(entry.path());
        if (census.status != wand::Hp1ProfileStatus::ok) continue;
        q::world_fx::World world;
        const auto report = q::world_fx::Load(world, census, particle, {});
        if (world.emitters.empty() && world.spawners.empty()) continue;
        ++maps;
        emitters += world.emitters.size();
        for (const auto& e : world.emitters) ++styles[e.params.style_serialized ? e.params.style : -1];
        auto& aligned = aligned_by_map[entry.path().filename().string()];
        for (const auto& e : world.emitters) {
            ++primitives[e.params.render_primitive];
            aligned += e.params.render_primitive == 0 || e.params.render_primitive == 2;
        }
        const auto keys = pr::WorldTextures(world);
        all_keys.insert(keys.begin(), keys.end());
        auto atlas = pr::MakeAtlas(256, 256, 40, 4, 4);
        const auto atlas_report = pr::LoadAtlas(atlas, root, keys, particle);
        Check(atlas.has_fallback && atlas.fallback_tile == 0, "glow00 fallback decoded");
        Check(atlas_report.layers <= 4, "atlas within 4 layers");
        total_rejected += atlas_report.rejected;
        std::cout << "owned " << entry.path().filename().string() << ": emitters=" << world.emitters.size()
                  << " spawners=" << world.spawners.size() << " textures=" << atlas_report.requested
                  << " loaded=" << atlas_report.loaded << " layers=" << atlas_report.layers;
        for (const auto& path : atlas.rejected_paths) {
            std::cout << " REJECTED:" << path;
            const auto plain = path.substr(0, path.find('#'));
            if (const auto source = pr::ResolveTexture(root, plain, particle)) {
                const auto image = wand::load_hp1_p8_texture(source->package, source->reference);
                std::cout << " (" << source->package.filename().string() << '#' << source->reference << ' '
                          << image.object_name << " decode=" << image.error << ')';
            } else {
                std::cout << " (unresolved)";
            }
        }
        std::cout << '\n';
        // A frame at the player start draws something when emitters are near.
        world.draw_enabled = true;
        world.clock = 4;
        pr::Camera camera;
        camera.head = world.emitters.empty() ? std::array<float, 3>{} : world.emitters.front().position;
        camera.head[1] += 1;
        std::vector<pr::Vertex> vertices(pr::VertexCapacity({}));
        std::array<pr::Batch, 32> batches{};
        const auto stats = pr::BuildDrawList(world, atlas, camera, {}, vertices.data(), vertices.size(), batches.data(),
                                             batches.size());
        Check(stats.particles <= pr::Budget{}.max_particles, "owned frame within budget");
        if (!world.emitters.empty() && world.emitters.front().params.emit && !world.emitters.front().hidden)
            Check(stats.particles > 0, "owned frame draws near the first emitter: " + entry.path().filename().string());
        for (std::size_t b = 0; b < stats.batches; ++b)
            Check(batches[b].layer >= 40 && batches[b].layer < 40 + atlas.layer_count, "batch layer inside atlas");
    }
    std::cout << "owned particle maps=" << maps << " emitters=" << emitters << " distinct textures=" << all_keys.size()
              << " rejected=" << total_rejected << " styles:";
    for (const auto& [style, count] : styles) std::cout << ' ' << style << '=' << count;
    std::cout << " primitives:";
    for (const auto& [primitive, count] : primitives) std::cout << ' ' << primitive << '=' << count;
    std::cout << '\n';
    // Velocity-aligned Line/Liquid emitters exist (fountains, showers); Lev3_Lumos is
    // billboard-only, the first visual check for the camera-facing path.
    Check(primitives[2] >= 21, "owned placed Liquid emitters");
    if (aligned_by_map.contains("Lev3_Lumos.unr"))
        Check(aligned_by_map.at("Lev3_Lumos.unr") == 0, "owned Lev3_Lumos placed emitters are billboards");
    for (const auto& [map, count] : aligned_by_map)
        if (count) std::cout << "owned aligned (Line/Liquid) emitters " << map << '=' << count << '\n';
    Check(maps >= 5, "owned maps with particle effects");
    Check(total_rejected == 0, "every owned particle texture resolves and decodes");
    // The potion cauldrons' FireTextures (maps 17 and 18) load as flipbooks beside ten still tiles.
    {
        auto atlas = pr::MakeAtlas(256, 256, 40, 3, 4);
        for (int i = 0; i < 9; ++i) (void)pr::AddTile(atlas, "still" + std::to_string(i), 4, 4, Solid(4, 4, 0, 0, 0));
        const std::vector<std::string> keys{"hp_fx.particles.spin", "hp_fx.particles.sping", "hp_fx.particles.spino", "hp_fx.particles.spinv"};
        const auto report = pr::LoadAtlas(atlas, root, keys, particle);
        Check(report.loaded == 4 && report.rejected == 0 && atlas.flipbooks.size() == 4, "four cauldron flipbooks");
        Check(atlas.layer_count == 3 && atlas.tiles.size() == 10 + 4 * 32, "42 cells in three layers");
        for (const auto& book : atlas.flipbooks) Check(book.frames == 32 && (book.rate == 15 || book.rate == 30), "loop length and rate");
    }
    // Known references.
    Check(pr::ResolveTexture(root, "hp_fx.particles.les_sparkle_01").has_value(), "HP_FX.utx Les_Sparkle_01");
    Check(!pr::ResolveTexture(root, "nopackage.nothing").has_value(), "unknown package");
}

}  // namespace

int main(int argc, char** argv) {
    try {
        Blends();
        AtlasPacking();
        Flipbooks();
        Lod();
        DrawList();
        BudgetCaps();
        AlphaOrder();
        Glows();
        Bursts();
        Shapes();
        if (argc == 2) Owned(std::filesystem::path(argv[1]));
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << " (after " << checks << " checks)\n";
        return 1;
    }
    std::cout << "quest_particle_render_tests: " << checks << " checks passed\n";
    return 0;
}
