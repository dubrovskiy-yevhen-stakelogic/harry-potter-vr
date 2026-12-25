#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_gesture.h"
#include "hpvr/quest_maps.h"

namespace hpvr::quest {
// Engine.Actor.ESpellType values as maps serialize eVulnerableToSpell.
inline constexpr unsigned kSpellNone=0,kSpellAlohomora=1,kSpellIncendio=2,kSpellLumos=4,
    kSpellWingardium=7,kSpellFlipendo=13;

// spellTrigger.SelectSpell: the spell class a zone accepts (folded). Values
// without a runtime spell return an empty name; the caller keeps its default.
constexpr std::string_view SpellClassForVulnerability(unsigned type){
    switch(type){
    case kSpellAlohomora:return "spellaloho";
    case kSpellIncendio:return "spellincendio";
    case kSpellLumos:return "spelllumas";
    case kSpellWingardium:return "spelllev";
    case kSpellFlipendo:return "spellflip";
    default:return {};
    }
}
constexpr std::optional<GestureSpell> GestureSpellForClass(std::string_view folded){
    if(folded=="spellflip")return GestureSpell::Flipendo;
    if(folded=="spellaloho")return GestureSpell::Alohomora;
    if(folded=="spelllev")return GestureSpell::Wingardium;
    if(folded=="spellincendio")return GestureSpell::Incendio;
    if(folded=="spelllumas")return GestureSpell::Lumos;
    return std::nullopt;
}

// Retail class defaults of the creature/plant classes that react to a spell
// (Hog2.u / Hub2.u compiled defaults). bProjTarget decides whether the
// projectile locks onto the actor itself: a VenomousTent2 head is reached
// through its VenomousTent1 (or a VenTent2Head when individually targetable).
struct SpellReactiveClass {
    std::string_view folded_class;
    unsigned vulnerability;
    bool projectile_target;
};
inline constexpr std::array<SpellReactiveClass,6> kSpellReactiveClasses{{
    {"hog2.venomoustent1",kSpellIncendio,true},{"hog2.venomoustent2",kSpellIncendio,false},
    {"hog2.ventent2head",kSpellIncendio,true},{"hub2.spikybush",kSpellIncendio,true},
    {"hog2.devilssnare",kSpellIncendio,true},{"hog2.devilssnarenew",kSpellIncendio,true},
}};
constexpr const SpellReactiveClass* FindSpellReactiveClass(std::string_view folded){
    for(const auto& entry:kSpellReactiveClasses)if(entry.folded_class==folded)return &entry;
    return nullptr;
}
// An instance eVulnerableToSpell override wins over the class default.
constexpr unsigned ActorVulnerability(std::string_view folded_class,std::optional<unsigned> instance){
    if(instance)return *instance;
    const auto* entry=FindSpellReactiveClass(folded_class);
    return entry?entry->vulnerability:kSpellNone;
}
// The gesture spell an actor's eVulnerableToSpell selects (Target.LockOn /
// ChooseSpell); classes without a gesture spell select none.
constexpr std::optional<GestureSpell> GestureSpellForVulnerability(unsigned type){
    return GestureSpellForClass(SpellClassForVulnerability(type));
}
// baseChar.TakeSpellEffect routes spellIncendio to HandleIncendioSpell with
// no vulnerability test; targeting is the gate. Any actor whose own
// eVulnerableToSpell is Incendio locks on (Lev5_Snare's SausageRollKid
// instances), unless its class clears bProjTarget (Pawn default True).
constexpr bool IsIncendioCharacterTarget(std::string_view folded_class,unsigned vulnerability){
    const auto* entry=FindSpellReactiveClass(folded_class);
    return GestureSpellForVulnerability(vulnerability)==GestureSpell::Incendio&&(!entry||entry->projectile_target);
}
constexpr bool IsIncendioCharacterTarget(std::string_view folded_class){
    return IsIncendioCharacterTarget(folded_class,ActorVulnerability(folded_class,std::nullopt));
}

// Lesson slot whose best score unlocks the spell outside its lesson.
constexpr std::optional<unsigned> SpellLesson(GestureSpell spell){
    switch(spell){
    case GestureSpell::Flipendo:return campaign::kFlipendoLesson;
    case GestureSpell::Alohomora:return campaign::kAlohomoraLesson;
    case GestureSpell::Wingardium:return campaign::kWingardiumLesson;
    case GestureSpell::Incendio:return campaign::kIncendioLesson;
    case GestureSpell::Lumos:return campaign::kLumosLesson;
    }
    return std::nullopt;
}
// Incendio is castable on a map that loads its profile once the
// Lev2_Inc_A lesson recorded a score (level select seeds it for later maps).
constexpr bool IncendioCastable(unsigned map_id,const std::array<unsigned,8>& lesson_best){
    return HasIncendioSpellProfile(map_id)&&lesson_best[campaign::kIncendioLesson]>0;
}

// Projectile speed in Unreal units per second (class default Speed).
// spellAloho and SPELLLEV serialize no Speed: baseSpell's 170, and state Flying
// accelerates by 1000 uu/s^2 until the first 0.1 s seek Timer drops that to 25, so a
// locked cast cruises at 270.
constexpr float SpellProjectileSpeedUnits(GestureSpell spell){
    return spell==GestureSpell::Incendio?500.0F:spell==GestureSpell::Lumos?170.0F:
        spell==GestureSpell::Alohomora||spell==GestureSpell::Wingardium?270.0F:600.0F;  // spelllumas 170
}
// spellIncendio.PlayIncantateSound: Har_inc.Spells5 / Spells5_a / Spells5_b,
// chosen by Rand(3).
inline constexpr std::array<std::string_view,3> kIncendioIncantations{"Spells5","Spells5_a","Spells5_b"};
// spellFlip Rand(5), SPELLLEV Rand(7) with no case 4 (that cast is silent) and
// spellAloho Rand(3); all in HPSounds Har_inc. Lumos picks its own (quest_lumos.h).
inline constexpr std::array<std::string_view,5> kFlipendoIncantations{"Spells1_a_2edit","Spells1_b","Spells1_d","Spells1_e","Spells1_f"};
inline constexpr std::array<std::string_view,7> kWingardiumIncantations{"Spells2","Spells2_a","Spells2_b","Spells2_c","","Spells2_f","Spells2_g"};
inline constexpr std::array<std::string_view,3> kAlohomoraIncantations{"Spells3","Spells3_a","Spells3_e"};
constexpr std::string_view SpellIncantation(GestureSpell spell,std::uint64_t random){
    switch(spell){
    case GestureSpell::Flipendo:return kFlipendoIncantations[random%kFlipendoIncantations.size()];
    case GestureSpell::Wingardium:return kWingardiumIncantations[random%kWingardiumIncantations.size()];
    case GestureSpell::Alohomora:return kAlohomoraIncantations[random%kAlohomoraIncantations.size()];
    case GestureSpell::Incendio:return kIncendioIncantations[random%kIncendioIncantations.size()];
    case GestureSpell::Lumos:break;
    }
    return {};
}
// Owned HPSounds cues an Incendio map adds to its gameplay audio: the
// incantations and the Hog2/Hub2 reaction sounds of its targets.
inline constexpr std::array<std::string_view,10> kIncendioReactionSounds{
    "vt_small_ouch1","vt_small_ouch2","vt_small_wilt","vt_big_ouch1","vt_big_ouch2","vt_big_ouch3",
    "spiky_bush_wilt","DS_Hit_01","DS_Hit_02","DS_Hit_03"};
} // namespace hpvr::quest
