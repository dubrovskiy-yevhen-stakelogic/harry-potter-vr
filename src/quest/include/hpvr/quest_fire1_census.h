#pragma once

// Small read-only helpers over serialized actor properties, shared by the
// map 12 (Lev2_fire1) gameplay modules. Values are bounded and validated;
// nothing here constructs actors or interprets UnrealScript.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace hpvr::quest::fire1::census {

using Vec3 = std::array<float, 3>;

inline std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
inline bool Same(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const char c = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] + ('a' - 'A')) : a[i];
        const char d = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] + ('a' - 'A')) : b[i];
        if (c != d) return false;
    }
    return true;
}
inline const wand::Hp1ClassDefaultProperty* Find(const wand::Hp1ActorVisual& actor, std::string_view name,
                                                 std::int64_t index = -1) {
    for (const auto& p : actor.serialized_properties)
        if (Same(p.name, name) && p.array_index == index) return &p;
    return nullptr;
}
inline std::optional<std::uint32_t> Bits(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Find(actor, name);
    if (!p) return std::nullopt;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() != 4) return std::nullopt;
    return std::uint32_t(p->value[0]) | (std::uint32_t(p->value[1]) << 8U) |
        (std::uint32_t(p->value[2]) << 16U) | (std::uint32_t(p->value[3]) << 24U);
}
// UE1 property tag kinds (wand PropertyKind): 1 byte, 2 int, 4 float.
inline constexpr std::uint8_t kKindByte = 1, kKindInteger = 2, kKindFloat = 4;
inline std::uint32_t Integer(const wand::Hp1ActorVisual& actor, std::string_view name, std::uint32_t fallback,
                             std::uint32_t maximum) {
    const auto* p = Find(actor, name);
    const auto value = Bits(actor, name);
    if (!p || !value) return fallback;
    std::int64_t number = std::bit_cast<std::int32_t>(*value);
    if (p->kind == kKindByte || p->value.size() == 1) number = static_cast<std::int64_t>(*value & 0xffU);
    if (p->kind == kKindFloat) {
        const auto real = std::bit_cast<float>(*value);
        if (!std::isfinite(real)) return fallback;
        number = static_cast<std::int64_t>(std::clamp(real, -2.0e9F, 2.0e9F));
    }
    if (number < 0) return 0;
    return static_cast<std::uint64_t>(number) > maximum ? maximum : static_cast<std::uint32_t>(number);
}
// Float properties; an int or byte tag (e.g. ZoneInfo.DamagePerSec) converts.
inline float Number(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback,
                    float minimum, float maximum) {
    const auto* p = Find(actor, name);
    const auto bits = Bits(actor, name);
    if (!p || !bits) return fallback;
    float value = std::bit_cast<float>(*bits);
    if (p->kind == kKindInteger) value = static_cast<float>(std::bit_cast<std::int32_t>(*bits));
    else if (p->kind == kKindByte || p->value.size() == 1) value = static_cast<float>(*bits & 0xffU);
    if (!std::isfinite(value)) return fallback;
    return value < minimum ? minimum : value > maximum ? maximum : value;
}
inline bool Boolean(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Find(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
// Name and string properties. Returns folded text, "" for missing or None.
inline std::string Text(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Find(actor, name);
    if (!p || !p->text_value_serialized) return {};
    auto text = Fold(p->text_value);
    return text == "none" ? std::string{} : text;
}
// Object references as a folded dotted path (e.g. "hpmodels.sknorberteggshakemesh").
inline std::string Object(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Find(actor, name);
    std::string result;
    if (p) for (const auto& component : p->object_path) {
        if (!result.empty()) result += '.';
        result += Fold(component);
    }
    return result;
}
inline Vec3 Location(const wand::Hp1ActorVisual& actor) {
    return {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
}
inline bool Finite(const Vec3& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }
inline float Distance(const Vec3& a, const Vec3& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}
inline float DistanceXY(const Vec3& a, const Vec3& b) { return std::hypot(a[0] - b[0], a[1] - b[1]); }
inline std::string ActorTag(const wand::Hp1ActorVisual& actor) {
    const auto& qualified = actor.qualified_class_name;
    const auto suffix = qualified.substr(qualified.find_last_of('.') + 1);
    auto tag = Fold(actor.tag.empty() ? suffix : actor.tag);
    return tag == "none" ? std::string{} : tag;
}

// Deterministic generator so a checkpoint replays the same seed scatter.
struct Random {
    std::uint32_t state{0x9e3779b9U};
    std::uint32_t Next() {
        state ^= state << 13U; state ^= state >> 17U; state ^= state << 5U;
        return state;
    }
    // Uniform integer in [0, bound) like UnrealScript Rand(bound); bound 0 yields 0.
    std::uint32_t Below(std::uint32_t bound) { return bound == 0 ? 0 : Next() % bound; }
    float Unit() { return static_cast<float>(Next() >> 8U) / 16777216.0F; }
};

}  // namespace hpvr::quest::fire1::census
