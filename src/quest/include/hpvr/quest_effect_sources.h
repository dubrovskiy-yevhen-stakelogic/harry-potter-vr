#pragma once

// Who plays a legacy gameplay one-shot, for the pooled effect mixer.
//
// The mixer pool applies the UE1 / Galaxy channel rules only to requests that name an actor: a
// non-None slot is one channel per (actor, slot), so a new line cuts the old one, and different
// actors never merge into one voice. The grounds walkers, the creature Director, the knights, the
// chest landing and the return-map owls pass the emitting actor and the slot the retail script
// uses.
//
// RetailSoundSlot is a table read from the shipped UnrealScript (System/*.u):
//   doxy_*  (critters2_sfx, Doxie)            PlaySound(.., SLOT_Talk, 3.2, ..)
//     except doxy_wing_loop                   PlaySound(snd,, 3.2, ..) -> SLOT_Misc
//   gnome_sfx fall/jump/laugh/dazed/spoth/taunt  SLOT_Talk
//     (Tut1Gnome waitforAttack plays spoth on SLOT_Misc: that caller records
//     the slot on its effect, creature_sys::PushSlotSound)
//   gnome_sfx hit/pant                         SLOT_Misc
//   firecrab_attack (FireCrab bolt)            SLOT_Interact
//   chest_landing, owl_hoot*, armor_head_move*, Armour_Clinks_*, spiky_bush_shootlots*,
//   big_boulder_roll/thump, DS_Hit_* / DS_grows* / DS_pod_hit* (bare playsound),
//   wizardcard_rotate, gargoyle_eyes_growl
//                                             PlaySound(snd) -> native default SLOT_Misc
//   snails, tentacula (vt_*), fire crabs (Fire_Crab_*), spiky_bush_wilt and the rest
//                                             SLOT_None (every call its own channel)
// DevilsSnareNew / SausageRollKidOnAStick also play DS_* with an explicit
// SLOT_None and RandRange volume; those effects carry the slot (the volume/pitch
// PushSound), so only the bare calls fall back to this table.
// Unknown names stay SLOT_None, which keeps the per-actor channel and nothing else.
//
// Chapter-one rows (maps 0-5, UsesChapterOneRules) keep the anonymous source, so
// their mix (merge by clip) and therefore their audible behaviour is unchanged.

#include "hpvr/quest_effect_mixer.h"
#include "hpvr/quest_maps.h"

#include <cstdint>
#include <string_view>

namespace hpvr::quest::effect_mix {

namespace detail {
constexpr bool StartsWithFolded(std::string_view text, std::string_view prefix) noexcept {
    if (text.size() < prefix.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        char c = text[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        if (c != prefix[i]) return false;
    }
    return true;
}
constexpr bool ContainsFolded(std::string_view text, std::string_view needle) noexcept {
    for (std::size_t i = 0; i + needle.size() <= text.size(); ++i)
        if (StartsWithFolded(text.substr(i), needle)) return true;
    return false;
}
}  // namespace detail

// `sound` is an object path ("HPSounds.gnome_sfx.laugh1") or a bare object name
// ("laugh1", the GameplayDialogueIndex key). Names that are ambiguous without
// their package (gnome "fall1", "hit2") are only classified with the package.
[[nodiscard]] constexpr Slot RetailSoundSlot(std::string_view sound) noexcept {
    const auto dot = sound.find_last_of('.');
    const auto name = dot == std::string_view::npos ? sound : sound.substr(dot + 1);
    const bool gnome = detail::ContainsFolded(sound, "gnome_sfx.");
    if (detail::StartsWithFolded(name, "doxy_wing_loop")) return Slot::misc;
    if (detail::StartsWithFolded(name, "doxy_")) return Slot::talk;
    if (detail::StartsWithFolded(name, "firecrab_attack")) return Slot::interact;
    if (detail::StartsWithFolded(name, "spoth") || detail::StartsWithFolded(name, "taunt")) return Slot::talk;
    if (gnome) {
        for (const auto talk : {"fall", "jump", "laugh", "dazed"})
            if (detail::StartsWithFolded(name, talk)) return Slot::talk;
        if (detail::StartsWithFolded(name, "hit") || detail::StartsWithFolded(name, "pant")) return Slot::misc;
    }
    for (const auto misc : {"chest_landing", "owl_hoot", "armor_head_move", "armour_clinks", "spiky_bush_shootlots",
                            "big_boulder_roll", "big_boulder_thump", "ds_hit_", "ds_grows", "ds_pod_hit",
                            "wizardcard_rotate", "gargoyle_eyes_growl"})
        if (detail::StartsWithFolded(name, misc)) return Slot::misc;
    return Slot::none;
}

// The slot a creature effect names (creature_sys::Effect::slot, UE1 ESoundSlot
// order), or the table's slot for its sound when it names none.
[[nodiscard]] constexpr Slot EffectSlot(std::int8_t recorded, std::string_view sound) noexcept {
    if (recorded >= 0 && recorded <= static_cast<std::int8_t>(Slot::interface)) return static_cast<Slot>(recorded);
    return RetailSoundSlot(sound);
}

// The source a legacy caller passes to QuestAudio::PlayWorldEffectFrom.
// Anonymous on chapter-one rows (unchanged shipped mix) and for actor < 0.
[[nodiscard]] constexpr EffectSource LegacyEffectSource(unsigned map_id, std::int32_t actor, Slot slot) noexcept {
    if (UsesChapterOneRules(map_id) || actor < 0) return {};
    return {actor, slot};
}
[[nodiscard]] constexpr EffectSource LegacyEffectSource(unsigned map_id, std::int32_t actor, std::string_view sound) noexcept {
    return LegacyEffectSource(map_id, actor, RetailSoundSlot(sound));
}

// Index-aligned actor list next to a (name, position) sound list: -1 when the
// lists disagree (a producer that did not record its actor), so the call stays
// anonymous instead of borrowing another actor's channel.
template <class Actors>
[[nodiscard]] constexpr std::int32_t SoundActorAt(const Actors& actors, std::size_t sounds, std::size_t index) noexcept {
    return actors.size() == sounds && index < actors.size() ? static_cast<std::int32_t>(actors[index]) : -1;
}

}  // namespace hpvr::quest::effect_mix
