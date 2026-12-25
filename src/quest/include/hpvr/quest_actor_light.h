#pragma once

// Per-actor lighting properties of UE1 (AmbientGlow, ScaleGlow, bSpecialLit, Opacity):
// a light reaches an actor or a mover face only when both carry the same bSpecialLit / PF_SpecialLit.
// Lev5_Snare: seven bDarkLight holes light the plain walls, while the snares, their roots and Ron are
// bSpecialLit and stay lit by the sixteen special lights.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_lighting.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace hpvr::quest::actor_light {

inline constexpr std::uint32_t kSpecialLitFace = 0x00100000U;  // PF_SpecialLit
// The scene shader multiplies light by 1.75; this packed light shows a texel at its own brightness,
// which is what AmbientGlow 255 (full bright) does in UE1.
inline constexpr float kFullBright = 1.0F / 1.75F;

struct ActorStyle {
    ActorGlow glow;
    float opacity = 1;
    bool operator==(const ActorStyle&) const = default;
};

namespace detail {
inline std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
}  // namespace detail

// Class defaults read from the owned HarryPotter/Hog2/HProps/Hub3-5 packages (every class that sets
// one of these four and has a mesh the port draws); instances override them.
[[nodiscard]] inline ActorStyle ClassStyle(std::string_view folded_class) {
    ActorStyle style;
    const auto glow = [&](unsigned value) { style.glow.ambient = static_cast<float>(value) / 255.0F * kFullBright; };
    if (folded_class.starts_with("harrypotter.gen_fem_") || folded_class.starts_with("harrypotter.gen_male_") ||
        folded_class == "harrypotter.savepoint" || folded_class == "hprops.padlock" || folded_class == "hub5.fluffy") glow(75);
    else if (folded_class == "harrypotter.nhnick") glow(50);
    else if (folded_class == "hog2.doxie1" || folded_class == "hub4.dummypotionbottle" || folded_class == "hprops.star" ||
             folded_class == "hub4.invisibilitycloak") glow(200);
    if (folded_class == "hub3.bloodybaron") style.opacity = 0.3F;
    return style;
}

[[nodiscard]] inline ActorStyle StyleOf(const wand::Hp1ActorVisual& actor) {
    auto style = ClassStyle(detail::Fold(actor.qualified_class_name));
    for (const auto& p : actor.serialized_properties) {
        const auto name = detail::Fold(p.name);
        if (name == "bspeciallit" && p.boolean_value_serialized) style.glow.special = p.boolean_value;
        else if (name == "ambientglow" && p.value.size() == 1)
            style.glow.ambient = static_cast<float>(p.value[0]) / 255.0F * kFullBright;
        else if ((name == "scaleglow" || name == "opacity") && p.value.size() == 4) {
            const float value = std::bit_cast<float>(std::uint32_t(p.value[0]) | (std::uint32_t(p.value[1]) << 8U) |
                (std::uint32_t(p.value[2]) << 16U) | (std::uint32_t(p.value[3]) << 24U));
            if (!std::isfinite(value)) continue;
            if (name == "scaleglow") style.glow.scale = std::clamp(value, 0.0F, 8.0F);
            else if (style.opacity < 1) style.opacity = std::clamp(value, 0.0F, 1.0F);  // classes drawn translucent only
        }
    }
    return style;
}

}  // namespace hpvr::quest::actor_light
