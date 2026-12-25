#pragma once

// The Lumos lesson in Lev3_Intro (SpellLearnTrigger0, Spell
// HPBase.spelllumas, teacher Tut1Quirrell0, DrawTime 12, Event CUTFLIPBEGIN).
// Metadata only: running it needs the generalised charms-lesson runtime (the
// map_id==3 gates in StartCharmsLesson/SubmitCharmsLesson), which is shared
// with the Incendio lesson and is not part of this feature.

#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_charms_lesson.h"
#include "hpvr/quest_lumos.h"

#include <filesystem>
#include <string>

namespace hpvr::quest::lumos {

inline constexpr std::string_view kLessonEvent = "cutflipbegin";  // copied from the Flipendo tutorial
inline constexpr std::string_view kTeacherAnimation = "Lumos";     // SpellLearnTrigger.TeacherDrawsSpell
inline constexpr unsigned kLessonSlot = campaign::kLumosLesson;
static_assert(kLessonSlot == 4 && kLessonSlot < 5, "Lumos lesson slot: under the <5 lesson-points cap");

inline charms::LessonMetadata LoadLesson(const std::filesystem::path& root,
                                         const wand::Hp1ActorVisualCensus& census) {
    charms::LessonMetadata result;
    try {
        using namespace charms::detail;
        if (census.status != wand::Hp1ProfileStatus::ok) throw std::runtime_error(census.error);
        const auto package = root / "system/HPBase.u";
        const auto table = wand::inspect_hp1_package_link_table(package);
        if (table.status != wand::Hp1ProfileStatus::ok) throw std::runtime_error(table.error);
        const auto defaults = Class(package, table, "SpellLearnTrigger");
        for (const auto& actor : census.actors) {
            if (Fold(actor.qualified_class_name) != "hpbase.spelllearntrigger") continue;
            const auto spell = ReferenceName(actor.serialized_properties, "Spell");
            if (Fold(spell) != kSpellClass) continue;
            if (result.actor_reference) throw std::runtime_error("Duplicate Lumos lesson");
            result = charms::ParseLesson(actor, defaults, Class(package, table, spell));
            if (!result.valid) throw std::runtime_error(result.error);
            if (!std::ranges::any_of(census.actors, [&](const auto& candidate) {
                    return candidate.actor_reference == result.teacher_reference;
                })) throw std::runtime_error("Lumos lesson teacher is not in the map");
        }
        if (!result.valid) throw std::runtime_error("Missing Lumos lesson");
    } catch (const std::exception& error) {
        result.valid = false;
        result.error = error.what();
    }
    return result;
}

}  // namespace hpvr::quest::lumos
