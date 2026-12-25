// Lossless compact cook codec (quest_cook_compression.h).
#include "hpvr/quest_cook_compression.h"

#include <cstdio>
#include <iostream>
#include <random>
#include <vector>

namespace {
namespace cc = hpvr::quest::cook_compression;
unsigned checks = 0;
void Check(bool condition, const char* message) { ++checks; if (!condition) throw std::runtime_error(message); }
template<class F> bool Throws(F f) { try { f(); } catch (const cc::CompressionError&) { return true; } return false; }

struct Vertex { float position[3]; float uv[2]; float lightmap[2]; std::uint32_t layer, flags, has_lightmap, light; };
static_assert(sizeof(Vertex) == 44);

// A baked clip: every frame repeats the mesh with moved positions only.
std::vector<Vertex> BakedClip(unsigned mesh, unsigned frames, std::uint32_t seed) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> unit(-1.0F, 1.0F);
    std::vector<Vertex> base(mesh);
    for (unsigned i = 0; i < mesh; ++i)
        base[i] = {{unit(random) * 2, unit(random) * 2, unit(random) * 2}, {unit(random), unit(random)}, {0, 0},
                   i % 7U, 0x10U, 0, 0xFF8040U};
    std::vector<Vertex> out;
    for (unsigned f = 0; f < frames; ++f)
        for (unsigned i = 0; i < mesh; ++i) {
            auto v = base[i];
            for (auto& p : v.position) p += 0.01F * float(f) * unit(random);
            out.push_back(v);
        }
    return out;
}

std::vector<std::uint8_t> EncodeVertices(const std::vector<Vertex>& v, std::size_t offset, std::size_t bytes,
                                         const std::vector<std::uint32_t>& distances) {
    return cc::Encode(reinterpret_cast<const std::uint8_t*>(v.data()), v.size(), {bytes, sizeof(Vertex), offset}, distances);
}

bool SameVertices(const std::vector<Vertex>& a, const std::vector<Vertex>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(Vertex)) == 0);
}

void RoundTripBytes(const std::vector<std::uint8_t>& data, std::size_t element, const std::vector<std::uint32_t>& distances,
                    const char* message) {
    const auto blob = cc::EncodeBytes(data, element, distances);
    Check(blob == cc::EncodeBytes(data, element, distances), "encoding is deterministic");
    std::vector<std::uint8_t> out(data.size(), 0xCD);
    cc::DecodeBytes(blob, out, element);
    Check(out == data, message);
}
std::uint64_t LE(const std::vector<std::uint8_t>& blob, std::size_t at, unsigned bytes) {
    std::uint64_t value = 0;
    for (unsigned b = 0; b < bytes; ++b) value |= std::uint64_t(blob[at + b]) << (8 * b);
    return value;
}
} // namespace

int main() {
    try {
        RoundTripBytes({}, 4, {1}, "empty array round trip");
        {
            std::vector<std::uint8_t> random_bytes(100003 * 4);
            std::mt19937 random(7);
            for (auto& b : random_bytes) b = static_cast<std::uint8_t>(random());
            RoundTripBytes(random_bytes, 4, {1, 256}, "incompressible bytes round trip");
            const auto blob = cc::EncodeBytes(random_bytes, 4, std::vector<std::uint32_t>{1, 256});
            Check(blob.size() < random_bytes.size() + random_bytes.size() / 100, "incompressible data stays near raw size");
        }
        {
            std::vector<std::uint8_t> constant(256 * 256 * 4 * 3, 0x7F);
            RoundTripBytes(constant, 4, {1, 256, 65536}, "constant texture round trip");
            Check(cc::EncodeBytes(constant, 4, std::vector<std::uint32_t>{1}).size() < 256, "constant texture collapses");
        }
        {
            // Nearest-upscaled 64x64 texture into a 256x256 layer, like the cooked texture array.
            std::vector<std::uint8_t> layer(256 * 256 * 4);
            std::mt19937 random(11);
            std::vector<std::uint32_t> source(64 * 64);
            for (auto& p : source) p = random();
            for (unsigned y = 0; y < 256; ++y)
                for (unsigned x = 0; x < 256; ++x) std::memcpy(&layer[(y * 256 + x) * 4], &source[(y / 4) * 64 + x / 4], 4);
            RoundTripBytes(layer, 4, {1, 256, 65536}, "upscaled texture round trip");
            Check(cc::EncodeBytes(layer, 4, std::vector<std::uint32_t>{1, 256}).size() < layer.size() / 8,
                  "upscaled texture repeats compress");
        }
        {
            // Skewed (Fibonacci) frequencies force the 12-bit Huffman length limit.
            std::vector<std::uint8_t> skewed;
            std::uint64_t a = 1, b = 1;
            for (unsigned s = 0; s < 30; ++s) {
                for (std::uint64_t n = 0; n < a; ++n) skewed.push_back(std::uint8_t(s));
                const auto c = a + b; a = b; b = c;
            }
            RoundTripBytes(skewed, 1, {}, "length-limited huffman round trip");
            std::vector<std::uint8_t> all;
            for (unsigned r = 0; r < 64; ++r) for (unsigned s = 0; s < 256; ++s) all.push_back(std::uint8_t(s));
            RoundTripBytes(all, 1, {}, "all-symbol plane round trip");
        }
        {
            auto vertices = BakedClip(1230, 40, 3);
            const auto more = BakedClip(420, 30, 4);
            vertices.insert(vertices.end(), more.begin(), more.end());
            vertices.insert(vertices.end(), more.begin(), more.begin() + 420 * 5); // exact repeat (copied clip)
            const std::vector<std::uint32_t> distances{1230, 420, 3};
            const auto positions = EncodeVertices(vertices, 0, 12, distances);
            const auto attributes = EncodeVertices(vertices, 12, 32, distances);
            Check(positions == EncodeVertices(vertices, 0, 12, distances), "vertex encoding is deterministic");
            std::vector<Vertex> decoded(vertices.size());
            auto* base = reinterpret_cast<std::uint8_t*>(decoded.data());
            cc::Decode(positions, base, decoded.size(), {12, sizeof(Vertex), 0});
            cc::Decode(attributes, base, decoded.size(), {32, sizeof(Vertex), 12});
            Check(SameVertices(decoded, vertices), "strided baked vertices are bit-identical");
            const auto raw = vertices.size() * sizeof(Vertex);
            Check(attributes.size() * 20 < vertices.size() * 32, "repeated frame attributes collapse");
            Check((positions.size() + attributes.size()) * 3 < raw, "baked clip compresses below one third");
            Check(cc::EncodedCount(positions, 12) == vertices.size(), "encoded count header");

            // Decoding only the positions leaves the other bytes untouched.
            std::vector<Vertex> partial(vertices.size());
            std::memset(partial.data(), 0xAB, partial.size() * sizeof(Vertex));
            cc::Decode(positions, reinterpret_cast<std::uint8_t*>(partial.data()), partial.size(), {12, sizeof(Vertex), 0});
            const auto* p = reinterpret_cast<const std::uint8_t*>(partial.data());
            bool untouched = true;
            for (std::size_t i = 0; i < partial.size(); ++i)
                for (std::size_t b = 12; b < sizeof(Vertex); ++b) untouched &= p[i * sizeof(Vertex) + b] == 0xAB;
            Check(untouched, "strided decode writes only its own bytes");

            // Hostile blobs: every structural inconsistency is rejected.
            std::vector<Vertex> sink(vertices.size());
            auto* out = reinterpret_cast<std::uint8_t*>(sink.data());
            const auto decode = [&](const std::vector<std::uint8_t>& blob, std::uint64_t count = 0) {
                cc::Decode(blob, out, count ? count : sink.size(), {32, sizeof(Vertex), 12});
            };
            Check(Throws([&] { decode(attributes, sink.size() - 1); }), "wrong element count rejected");
            Check(Throws([&] { cc::Decode(attributes, out, sink.size(), {12, sizeof(Vertex), 0}); }), "wrong element size rejected");
            Check(Throws([&] { cc::Decode(attributes, out, sink.size(), {32, 40, 12}); }), "invalid layout rejected");
            for (std::size_t cut : {std::size_t(0), std::size_t(3), std::size_t(17), attributes.size() / 2, attributes.size() - 1}) {
                std::vector<std::uint8_t> truncated(attributes.begin(), attributes.begin() + std::ptrdiff_t(cut));
                Check(Throws([&] { decode(truncated); }), "truncated blob rejected");
            }
            auto trailing = attributes; trailing.push_back(0);
            Check(Throws([&] { decode(trailing); }), "trailing bytes rejected");
            auto magic = attributes; magic[0] ^= 1;
            Check(Throws([&] { decode(magic); }), "magic mismatch rejected");
            auto zero_distance = attributes; std::memset(&zero_distance[20], 0, 4);
            Check(Throws([&] { decode(zero_distance); }), "zero distance rejected");
            auto many = attributes; many[16] = 200;
            Check(Throws([&] { decode(many); }), "distance table overflow rejected");
            // Rewrite the first op as a copy at element 0 (before the array start).
            auto early = attributes;
            const std::size_t first_op = 20 + 3 * 4 + 16;
            early[first_op] = 1; early[first_op + 1] = cc::kCopyFlag;
            Check(Throws([&] { decode(early); }), "copy before array start rejected");
        }
        {
            std::vector<std::uint8_t> two;
            for (unsigned i = 0; i < 4000; ++i) two.push_back(i % 5 == 0 ? 9 : 1);
            const auto blob = cc::EncodeBytes(two, 1, std::vector<std::uint32_t>{});
            std::vector<std::uint8_t> out(two.size());
            cc::DecodeBytes(blob, out, 1);
            Check(out == two, "two-symbol huffman round trip");
            // magic, element size, count, distance count (20), op count + op bytes (16), ops, literal count (8).
            const std::size_t plane = 20 + 16 + std::size_t(LE(blob, 28, 8)) + 8;
            Check(blob[plane] == 2, "two-symbol plane uses huffman");
            auto broken = blob;
            broken[plane + 1 + 4] = 0; // drop symbol 9's code length
            Check(Throws([&] { cc::DecodeBytes(broken, out, 1); }), "incomplete huffman code rejected");
        }
        std::cout << "COOK_COMPRESSION=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "COOK_COMPRESSION=FAIL " << error.what() << '\n';
        return 1;
    }
}
