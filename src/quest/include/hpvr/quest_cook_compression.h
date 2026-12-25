#pragma once
// Lossless compact encoding for large cooked-scene arrays.
//
// The cooked .hpvc scene stores baked vertex animation: every frame of every
// clip of every actor is a full copy of the mesh, so non-position attributes
// (UVs, layer, flags, light) repeat at the frame stride and positions are
// close to the same vertex one frame earlier. Texture layers are nearest
// upscales and the lightmap atlas is mostly empty, so pixels repeat at small
// distances. This codec exploits exactly that and nothing else:
//
//   copy run     element[i] = element[i - d]           (LZ77 at fixed distances)
//   literal run  element[i] = residual XOR element[i - d]  (or no predictor)
//
// Literal residuals are split into byte planes and each plane is stored raw,
// as a constant, or with a length-limited canonical Huffman code. Decoding is
// streaming (no temporary copy of the whole array) and writes into a strided
// destination, so GpuVertex positions and attributes decode in place.
//
// The decoded bytes are bit-identical to the input; nothing is quantised.
// Encoding is deterministic, so identical input gives identical blobs.
// Any inconsistency in a blob throws CompressionError before the caller
// publishes the decoded array.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <queue>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace hpvr::quest::cook_compression {

class CompressionError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline constexpr std::uint32_t kMagic = 0x315A5048U; // "HPZ1"
inline constexpr std::uint32_t kMaxDistances = 32;
inline constexpr std::uint32_t kMaxElementBytes = 64;
inline constexpr unsigned kMaxCodeLength = 12;
inline constexpr std::uint64_t kMaxRun = 1ULL << 40;
inline constexpr std::size_t kLiteralChunk = 1024;
inline constexpr std::uint8_t kCopyFlag = 0x80;

// Elements are element_bytes long and live at base + index * pitch + offset.
struct Layout {
    std::size_t element_bytes = 0;
    std::size_t pitch = 0;
    std::size_t offset = 0;
};

namespace detail {
inline void Require(bool ok, const char* message) {
    if (!ok) throw CompressionError(message);
}
inline void PutLE(std::vector<std::uint8_t>& out, std::uint64_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) { out.push_back(static_cast<std::uint8_t>(value & 255U)); value >>= 8U; }
}
inline void PutVarint(std::vector<std::uint8_t>& out, std::uint64_t value) {
    while (value >= 0x80U) { out.push_back(static_cast<std::uint8_t>((value & 0x7FU) | 0x80U)); value >>= 7U; }
    out.push_back(static_cast<std::uint8_t>(value));
}
class Cursor {
    const std::uint8_t* data_;
    std::size_t size_, position_ = 0;
public:
    Cursor(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    std::uint64_t LE(unsigned bytes) {
        Require(bytes <= size_ - position_ && position_ <= size_, "compact stream truncated");
        std::uint64_t value = 0;
        for (unsigned i = 0; i < bytes; ++i) value |= std::uint64_t(data_[position_ + i]) << (8U * i);
        position_ += bytes;
        return value;
    }
    std::uint64_t Varint() {
        std::uint64_t value = 0;
        for (unsigned shift = 0; shift < 64; shift += 7) {
            Require(position_ < size_, "compact varint truncated");
            const auto byte = data_[position_++];
            value |= std::uint64_t(byte & 0x7FU) << shift;
            if (!(byte & 0x80U)) return value;
        }
        throw CompressionError("compact varint overlong");
    }
    const std::uint8_t* Take(std::uint64_t bytes) {
        Require(bytes <= size_ - position_, "compact stream truncated");
        const auto* p = data_ + position_;
        position_ += static_cast<std::size_t>(bytes);
        return p;
    }
    [[nodiscard]] std::size_t Remaining() const { return size_ - position_; }
};

inline std::uint32_t Reverse(std::uint32_t code, unsigned length) {
    std::uint32_t result = 0;
    for (unsigned i = 0; i < length; ++i) { result = (result << 1U) | (code & 1U); code >>= 1U; }
    return result;
}
// Canonical codes from lengths, in (length, symbol) order.
inline std::array<std::uint32_t, 256> CanonicalCodes(const std::array<std::uint8_t, 256>& lengths) {
    std::array<std::uint32_t, kMaxCodeLength + 2> count{}, next{};
    for (auto l : lengths) ++count[l];
    count[0] = 0;
    std::uint32_t code = 0;
    for (unsigned bits = 1; bits <= kMaxCodeLength + 1; ++bits) { code = (code + count[bits - 1]) << 1U; next[bits] = code; }
    std::array<std::uint32_t, 256> codes{};
    for (unsigned s = 0; s < 256; ++s)
        if (lengths[s]) codes[s] = Reverse(next[lengths[s]]++, lengths[s]);
    return codes;
}
// Huffman lengths limited to kMaxCodeLength (miniz-style enforcement), for
// two or more used symbols. The resulting code is always complete.
inline std::array<std::uint8_t, 256> CodeLengths(const std::array<std::uint64_t, 256>& frequency) {
    struct Node { std::uint64_t weight; int left, right; };
    std::vector<Node> nodes;
    using Item = std::pair<std::uint64_t, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> queue;
    for (int s = 0; s < 256; ++s)
        if (frequency[s]) { nodes.push_back({frequency[s], -1 - s, 0}); queue.push({frequency[s], int(nodes.size()) - 1}); }
    Require(nodes.size() >= 2, "huffman needs two symbols");
    while (queue.size() > 1) {
        const auto a = queue.top(); queue.pop();
        const auto b = queue.top(); queue.pop();
        nodes.push_back({a.first + b.first, a.second, b.second});
        queue.push({a.first + b.first, int(nodes.size()) - 1});
    }
    std::array<unsigned, 256> depth{};
    std::vector<std::pair<int, unsigned>> stack{{queue.top().second, 0U}};
    while (!stack.empty()) {
        const auto [index, d] = stack.back(); stack.pop_back();
        const auto& node = nodes[static_cast<std::size_t>(index)];
        if (node.left < 0) { depth[static_cast<std::size_t>(-1 - node.left)] = std::max(1U, d); continue; }
        stack.push_back({node.left, d + 1}); stack.push_back({node.right, d + 1});
    }
    std::array<int, 64> per_length{};
    for (int s = 0; s < 256; ++s) if (frequency[s]) ++per_length[std::min(depth[s], 63U)];
    for (unsigned i = kMaxCodeLength + 1; i < per_length.size(); ++i) { per_length[kMaxCodeLength] += per_length[i]; per_length[i] = 0; }
    std::uint64_t total = 0;
    for (unsigned i = kMaxCodeLength; i > 0; --i) total += std::uint64_t(per_length[i]) << (kMaxCodeLength - i);
    while (total != (1ULL << kMaxCodeLength)) {
        --per_length[kMaxCodeLength];
        for (unsigned i = kMaxCodeLength - 1; i > 0; --i)
            if (per_length[i]) { --per_length[i]; per_length[i + 1] += 2; break; }
        --total;
    }
    std::vector<int> order;
    for (int s = 0; s < 256; ++s) if (frequency[s]) order.push_back(s);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return frequency[a] > frequency[b]; });
    std::array<std::uint8_t, 256> lengths{};
    std::size_t next = 0;
    for (unsigned l = 1; l <= kMaxCodeLength; ++l)
        for (int n = 0; n < per_length[l]; ++n) lengths[order[next++]] = static_cast<std::uint8_t>(l);
    return lengths;
}

enum class PlaneMode : std::uint8_t { raw = 0, constant = 1, huffman = 2 };

inline void EncodePlane(std::vector<std::uint8_t>& out, const std::vector<std::uint8_t>& plane) {
    std::array<std::uint64_t, 256> frequency{};
    for (auto b : plane) ++frequency[b];
    const auto used = std::count_if(frequency.begin(), frequency.end(), [](auto f) { return f != 0; });
    if (used <= 1) {
        out.push_back(static_cast<std::uint8_t>(PlaneMode::constant));
        out.push_back(plane.empty() ? 0 : plane.front());
        return;
    }
    const auto lengths = CodeLengths(frequency);
    std::uint64_t bits = 0;
    for (unsigned s = 0; s < 256; ++s) bits += frequency[s] * lengths[s];
    if ((bits + 7) / 8 + 128 + 8 >= plane.size()) {
        out.push_back(static_cast<std::uint8_t>(PlaneMode::raw));
        out.insert(out.end(), plane.begin(), plane.end());
        return;
    }
    out.push_back(static_cast<std::uint8_t>(PlaneMode::huffman));
    for (unsigned s = 0; s < 256; s += 2) out.push_back(static_cast<std::uint8_t>(lengths[s] | (lengths[s + 1] << 4U)));
    const auto codes = CanonicalCodes(lengths);
    const auto byte_count = (bits + 7) / 8;
    PutLE(out, byte_count, 8);
    const auto start = out.size();
    out.resize(start + static_cast<std::size_t>(byte_count), 0);
    std::uint64_t buffer = 0; unsigned filled = 0; std::size_t position = start;
    for (auto b : plane) {
        buffer |= std::uint64_t(codes[b]) << filled; filled += lengths[b];
        while (filled >= 8) { out[position++] = static_cast<std::uint8_t>(buffer & 255U); buffer >>= 8U; filled -= 8; }
    }
    if (filled) out[position++] = static_cast<std::uint8_t>(buffer & 255U);
    Require(position == out.size(), "huffman size mismatch");
}

// Streaming reader for one plane.
class PlaneReader {
    PlaneMode mode_ = PlaneMode::constant;
    std::uint8_t constant_ = 0;
    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0, position_ = 0;
    std::uint64_t buffer_ = 0;
    unsigned filled_ = 0;
    std::uint64_t consumed_bits_ = 0;
    std::vector<std::uint16_t> table_; // symbol | length << 8
public:
    void Open(Cursor& cursor, std::uint64_t symbols) {
        mode_ = static_cast<PlaneMode>(cursor.LE(1));
        if (mode_ == PlaneMode::constant) { constant_ = static_cast<std::uint8_t>(cursor.LE(1)); return; }
        if (mode_ == PlaneMode::raw) { data_ = cursor.Take(symbols); size_ = static_cast<std::size_t>(symbols); return; }
        Require(mode_ == PlaneMode::huffman, "unknown compact plane mode");
        std::array<std::uint8_t, 256> lengths{};
        const auto* packed = cursor.Take(128);
        for (unsigned s = 0; s < 256; s += 2) { lengths[s] = packed[s / 2] & 15U; lengths[s + 1] = packed[s / 2] >> 4U; }
        std::uint64_t kraft = 0; unsigned used = 0;
        for (auto l : lengths) {
            Require(l <= kMaxCodeLength, "huffman code too long");
            if (l) { kraft += 1ULL << (kMaxCodeLength - l); ++used; }
        }
        Require(used >= 2 && kraft == (1ULL << kMaxCodeLength), "huffman code incomplete");
        const auto codes = CanonicalCodes(lengths);
        table_.assign(1U << kMaxCodeLength, 0);
        for (unsigned s = 0; s < 256; ++s) {
            if (!lengths[s]) continue;
            for (std::uint32_t t = codes[s]; t < table_.size(); t += 1U << lengths[s])
                table_[t] = static_cast<std::uint16_t>(s | (unsigned(lengths[s]) << 8U));
        }
        const auto bytes = cursor.LE(8);
        Require(bytes <= cursor.Remaining() && bytes * 8 >= symbols, "huffman plane size invalid");
        data_ = cursor.Take(bytes); size_ = static_cast<std::size_t>(bytes);
    }
    std::uint8_t Next() {
        if (mode_ == PlaneMode::constant) return constant_;
        if (mode_ == PlaneMode::raw) { Require(position_ < size_, "raw plane exhausted"); return data_[position_++]; }
        while (filled_ <= 56) {
            buffer_ |= std::uint64_t(position_ < size_ ? data_[position_] : 0) << filled_;
            ++position_; filled_ += 8;
        }
        const auto entry = table_[buffer_ & ((1U << kMaxCodeLength) - 1U)];
        const unsigned length = entry >> 8U;
        buffer_ >>= length; filled_ -= length; consumed_bits_ += length;
        Require(consumed_bits_ <= std::uint64_t(size_) * 8, "huffman plane exhausted");
        return static_cast<std::uint8_t>(entry & 255U);
    }
    // Writes n symbols to dst, dst + stride, ... (mode dispatch hoisted out of the loop).
    void Fill(std::uint8_t* dst, std::size_t stride, std::uint64_t n) {
        if (mode_ == PlaneMode::constant) { for (std::uint64_t k = 0; k < n; ++k) dst[k * stride] = constant_; return; }
        if (mode_ == PlaneMode::raw) {
            Require(n <= size_ - position_, "raw plane exhausted");
            for (std::uint64_t k = 0; k < n; ++k) dst[k * stride] = data_[position_ + k];
            position_ += static_cast<std::size_t>(n);
            return;
        }
        constexpr std::uint64_t mask = (1U << kMaxCodeLength) - 1U;
        const auto* table = table_.data();
        std::uint64_t buffer = buffer_; unsigned filled = filled_; std::uint64_t consumed = 0;
        for (std::uint64_t k = 0; k < n; ++k) {
            if (filled < kMaxCodeLength) {
                while (filled <= 56) {
                    buffer |= std::uint64_t(position_ < size_ ? data_[position_] : 0) << filled;
                    ++position_; filled += 8;
                }
            }
            const auto entry = table[buffer & mask];
            const unsigned length = entry >> 8U;
            buffer >>= length; filled -= length; consumed += length;
            dst[k * stride] = static_cast<std::uint8_t>(entry & 255U);
        }
        buffer_ = buffer; filled_ = filled; consumed_bits_ += consumed;
        Require(consumed_bits_ <= std::uint64_t(size_) * 8, "huffman plane exhausted");
    }
    void Finish() const {
        if (mode_ == PlaneMode::raw) Require(position_ == size_, "raw plane has trailing bytes");
        if (mode_ == PlaneMode::huffman)
            Require((consumed_bits_ + 7) / 8 == size_, "huffman plane has trailing bytes");
    }
};
} // namespace detail

// Encodes count elements. distances are candidate repeat strides (in
// elements); invalid, duplicate and surplus entries are dropped.
inline std::vector<std::uint8_t> Encode(const std::uint8_t* base, std::uint64_t count, Layout layout,
                                        std::span<const std::uint32_t> candidate_distances) {
    using namespace detail;
    const auto eb = layout.element_bytes;
    Require(eb > 0 && eb <= kMaxElementBytes && layout.pitch >= eb && layout.offset + eb <= layout.pitch,
            "invalid compact layout");
    Require(count == 0 || base != nullptr, "null compact input");
    std::vector<std::uint32_t> distances;
    for (auto d : candidate_distances)
        if (d > 0 && d < count && std::find(distances.begin(), distances.end(), d) == distances.end() &&
            distances.size() < kMaxDistances) distances.push_back(d);
    const auto at = [&](std::uint64_t i) { return base + static_cast<std::size_t>(i) * layout.pitch + layout.offset; };
    const auto same = [&](std::uint64_t a, std::uint64_t b) { return std::memcmp(at(a), at(b), eb) == 0; };

    std::vector<std::uint8_t> ops;
    std::vector<std::vector<std::uint8_t>> planes(eb);
    std::uint64_t literal_total = 0, op_count = 0;
    const auto flush_literal = [&](std::uint64_t first, std::uint64_t end) {
        while (first < end) {
            const auto length = std::min<std::uint64_t>(end - first, kLiteralChunk);
            unsigned best_code = 0;
            std::uint64_t best_score = std::numeric_limits<std::uint64_t>::max();
            for (unsigned code = 0; code <= distances.size(); ++code) {
                const std::uint64_t d = code ? distances[code - 1] : 0;
                if (code && d > first) continue;
                std::uint64_t score = 0;
                for (std::uint64_t i = first; i < first + length && score < best_score; ++i) {
                    const auto* p = at(i);
                    const auto* q = code ? at(i - d) : nullptr;
                    for (std::size_t b = 0; b < eb; ++b) score += (p[b] ^ (q ? q[b] : 0)) != 0;
                }
                if (score < best_score) { best_score = score; best_code = code; }
            }
            PutVarint(ops, length); ops.push_back(static_cast<std::uint8_t>(best_code)); ++op_count;
            const std::uint64_t d = best_code ? distances[best_code - 1] : 0;
            for (std::uint64_t i = first; i < first + length; ++i) {
                const auto* p = at(i);
                const auto* q = best_code ? at(i - d) : nullptr;
                for (std::size_t b = 0; b < eb; ++b) planes[b].push_back(static_cast<std::uint8_t>(p[b] ^ (q ? q[b] : 0)));
            }
            literal_total += length; first += length;
        }
    };
    const std::uint64_t min_copy = std::max<std::uint64_t>(1, (16 + eb - 1) / eb);
    std::uint64_t literal_first = 0, i = 0;
    while (i < count) {
        std::uint64_t best_length = 0; unsigned best_index = 0;
        for (unsigned k = 0; k < distances.size(); ++k) {
            const auto d = distances[k];
            if (d > i) continue;
            std::uint64_t length = 0;
            while (i + length < count && length < kMaxRun && same(i + length, i + length - d)) ++length;
            if (length > best_length) { best_length = length; best_index = k; }
        }
        if (best_length >= min_copy) {
            flush_literal(literal_first, i);
            PutVarint(ops, best_length); ops.push_back(static_cast<std::uint8_t>(kCopyFlag | best_index)); ++op_count;
            i += best_length; literal_first = i;
        } else ++i;
    }
    flush_literal(literal_first, count);

    std::vector<std::uint8_t> out;
    PutLE(out, kMagic, 4); PutLE(out, eb, 4); PutLE(out, count, 8);
    PutLE(out, distances.size(), 4);
    for (auto d : distances) PutLE(out, d, 4);
    PutLE(out, op_count, 8); PutLE(out, ops.size(), 8);
    out.insert(out.end(), ops.begin(), ops.end());
    PutLE(out, literal_total, 8);
    for (const auto& plane : planes) EncodePlane(out, plane);
    return out;
}

// Header query so callers can bound allocation before decoding.
inline std::uint64_t EncodedCount(std::span<const std::uint8_t> blob, std::size_t element_bytes) {
    detail::Cursor cursor(blob.data(), blob.size());
    detail::Require(cursor.LE(4) == kMagic, "compact stream magic mismatch");
    detail::Require(cursor.LE(4) == element_bytes, "compact element size mismatch");
    return cursor.LE(8);
}

// Decodes exactly count elements into base (strided). Throws on any mismatch.
inline void Decode(std::span<const std::uint8_t> blob, std::uint8_t* base, std::uint64_t count, Layout layout) {
    using namespace detail;
    const auto eb = layout.element_bytes;
    Require(eb > 0 && eb <= kMaxElementBytes && layout.pitch >= eb && layout.offset + eb <= layout.pitch,
            "invalid compact layout");
    Require(count == 0 || base != nullptr, "null compact output");
    Cursor cursor(blob.data(), blob.size());
    Require(cursor.LE(4) == kMagic, "compact stream magic mismatch");
    Require(cursor.LE(4) == eb, "compact element size mismatch");
    Require(cursor.LE(8) == count, "compact element count mismatch");
    const auto distance_count = cursor.LE(4);
    Require(distance_count <= kMaxDistances, "too many compact distances");
    std::vector<std::uint64_t> distances(static_cast<std::size_t>(distance_count));
    for (auto& d : distances) { d = cursor.LE(4); Require(d > 0, "zero compact distance"); }
    const auto op_count = cursor.LE(8);
    const auto op_bytes = cursor.LE(8);
    Require(op_count <= op_bytes, "compact op count invalid");
    Cursor ops(cursor.Take(op_bytes), static_cast<std::size_t>(op_bytes));
    const auto literal_total = cursor.LE(8);
    Require(literal_total <= count, "compact literal count invalid");
    std::vector<PlaneReader> planes(eb);
    for (auto& plane : planes) plane.Open(cursor, literal_total);
    Require(cursor.Remaining() == 0, "compact stream has trailing bytes");

    const auto at = [&](std::uint64_t i) { return base + static_cast<std::size_t>(i) * layout.pitch + layout.offset; };
    std::uint64_t i = 0, literals = 0;
    for (std::uint64_t op = 0; op < op_count; ++op) {
        const auto length = ops.Varint();
        const auto code = static_cast<std::uint8_t>(ops.LE(1));
        Require(length > 0 && length <= count - i, "compact run exceeds element count");
        if (code & kCopyFlag) {
            const std::size_t index = code & 0x7FU;
            Require(index < distances.size(), "compact copy distance index invalid");
            const auto d = distances[index];
            Require(d <= i, "compact copy before start");
            if (layout.pitch == eb && d >= length) std::memcpy(at(i), at(i - d), static_cast<std::size_t>(length) * eb);
            else for (std::uint64_t k = 0; k < length; ++k) std::memcpy(at(i + k), at(i + k - d), eb);
        } else {
            Require(code <= distances.size(), "compact predictor index invalid");
            const std::uint64_t d = code ? distances[code - 1U] : 0;
            Require(d <= i, "compact predictor before start");
            Require(length <= literal_total - literals, "compact literal runs exceed literal count");
            // Plane-major residual fill, then the predictor pass in element
            // order (a predictor may read elements of this same run).
            for (std::size_t b = 0; b < eb; ++b) planes[b].Fill(at(i) + b, layout.pitch, length);
            if (code)
                for (std::uint64_t k = 0; k < length; ++k) {
                    auto* p = at(i + k);
                    const auto* q = at(i + k - d);
                    for (std::size_t b = 0; b < eb; ++b) p[b] = static_cast<std::uint8_t>(p[b] ^ q[b]);
                }
            literals += length;
        }
        i += length;
    }
    Require(ops.Remaining() == 0, "compact ops have trailing bytes");
    Require(i == count && literals == literal_total, "compact runs do not cover the array");
    for (const auto& plane : planes) plane.Finish();
}

// Convenience for a contiguous byte array of fixed-size elements.
inline std::vector<std::uint8_t> EncodeBytes(std::span<const std::uint8_t> data, std::size_t element_bytes,
                                             std::span<const std::uint32_t> distances) {
    detail::Require(element_bytes > 0 && data.size() % element_bytes == 0, "byte array not element aligned");
    return Encode(data.data(), data.size() / element_bytes, {element_bytes, element_bytes, 0}, distances);
}
inline void DecodeBytes(std::span<const std::uint8_t> blob, std::span<std::uint8_t> out, std::size_t element_bytes) {
    detail::Require(element_bytes > 0 && out.size() % element_bytes == 0, "byte array not element aligned");
    Decode(blob, out.data(), out.size() / element_bytes, {element_bytes, element_bytes, 0});
}

} // namespace hpvr::quest::cook_compression
