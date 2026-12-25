#pragma once
// The one mapping from the active gesture spell to the voice
// keyword that may cast it. Both enums are append-only and share their values
// (Flipendo 0, Alohomora 1, Wingardium 2, Incendio 3, Lumos 4); the mapping is
// explicit so a future gesture-only spell cannot silently arm a wrong keyword.

#include "hpvr/quest_gesture.h"
#include "hpvr/quest_voice_cast.h"

#include <optional>
#include <string_view>

namespace hpvr::quest {

[[nodiscard]] constexpr std::optional<VoiceSpell> VoiceSpellForGesture(GestureSpell spell) noexcept {
    switch (spell) {
    case GestureSpell::Flipendo: return VoiceSpell::Flipendo;
    case GestureSpell::Alohomora: return VoiceSpell::Alohomora;
    case GestureSpell::Wingardium: return VoiceSpell::Wingardium;
    case GestureSpell::Incendio: return VoiceSpell::Incendio;
    case GestureSpell::Lumos: return VoiceSpell::Lumos;
    }
    return std::nullopt;
}

// The words a player says, as shown in the aim prompt. "Wingardium" alone is not
// a complete keyword path, so the prompt asks for both words.
[[nodiscard]] constexpr std::string_view VoiceSpokenWords(VoiceSpell spell) noexcept {
    switch (spell) {
    case VoiceSpell::Flipendo: return "FLIPENDO";
    case VoiceSpell::Alohomora: return "ALOHOMORA";
    case VoiceSpell::Wingardium: return "WINGARDIUM LEVIOSA";
    case VoiceSpell::Incendio: return "INCENDIO";
    case VoiceSpell::Lumos: return "LUMOS";
    }
    return {};
}

// A gesture spell that has a voice keyword. Gameplay still decides whether
// voice input is allowed (map, lesson, cutscene, target lock).
[[nodiscard]] constexpr bool GestureSpellHasVoice(GestureSpell spell) noexcept {
    return VoiceSpellForGesture(spell).has_value();
}

}  // namespace hpvr::quest
