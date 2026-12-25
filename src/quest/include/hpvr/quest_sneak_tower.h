#pragma once

// Lev4_Sneak (campaign map 22) pieces that sit next to the Filch AI (quest_sneak_ai.h) and the
// cloak (quest_cloak.h):
//   * the tower-top finale cast: Hub5.MirrorOuterCylObj puppets (two Percy
//     meshes standing in for Charlie's friends, Norbert, a broom rider) that
//     CutScene17 drives, and HarryPotter.QuidPlayer flying its Path ring;
//   * HarryPotter.QuidPlayer default state Fly: PostBeginPlay sets PHYS_Flying
//     and FlyOnPath(Path) places it on the first InterpolationPoint of that
//     Tag whose Position is 0 (AllActors order) and follows the Next links;
//   * HProps.FlipendoVase* waitforspell.Trigger: a Trigger on the vase's Tag
//     breaks it (CutScene16 'Trigger tower_rightvase', Peeves' smash). The break fires no Event;
//   * whispered incantations: baseWand calls PlayIncantateSound(bInSneak);
//     with bInSneak each spell picks its HPSounds.Har_inc QSpells*_q cue.
// No retail script text is reproduced. Coordinates are Unreal units with Z up. Host-testable, no
// renderer.

#include "hpvr/quest_flykeys.h"
#include "hpvr/quest_gesture.h"
#include "hpvr/quest_interp_path.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::sneak_tower {

inline constexpr std::string_view kPuppetClass="hub5.mirroroutercylobj";
inline constexpr std::string_view kFlyerClass="harrypotter.quidplayer";
// Cast on kMapSneak rows; only Lev4_Sneak places either class.
[[nodiscard]] constexpr bool IsTowerCastClass(std::string_view folded){return folded==kPuppetClass||folded==kFlyerClass;}
// QuidPlayer.PostBeginPlay: SetPhysics(PHYS_Flying), so it keeps its authored height.
[[nodiscard]] constexpr bool KeepsAuthoredHeight(std::string_view folded){return folded==kFlyerClass;}
// FlipendoVaseBronze (Green/Ming extend it): waitforspell.Trigger -> break.
[[nodiscard]] constexpr bool BreaksOnTrigger(std::string_view folded){return folded.starts_with("hprops.flipendovase");}

// ---- Whispered incantations (PlayIncantateSound(bSneaking=true)) ---------
inline constexpr std::array<std::string_view,3> kFlipendoWhispers{"QSpells10_b_q","QSpells10_c_q","QSpells10_q"};  // Rand(3)
inline constexpr std::array<std::string_view,1> kAlohomoraWhispers{"QSpells4_q"};
inline constexpr std::array<std::string_view,3> kIncendioWhispers{"QSpells9_a_q","QSpells9_b_q","QSpells9_c_q"};    // Rand(3)
inline constexpr std::array<std::string_view,2> kWingardiumWhispers{"QSpells7_1_q","QSpells7_3_q"};                 // Rand(2)
inline constexpr std::array<std::string_view,1> kLumosWhispers{"QSpells13_q"};
// Everything a sneak row appends to its gameplay audio (optional cues).
inline constexpr std::array<std::string_view,10> kWhisperSounds{
    "QSpells10_b_q","QSpells10_c_q","QSpells10_q","QSpells4_q","QSpells9_a_q","QSpells9_b_q","QSpells9_c_q",
    "QSpells7_1_q","QSpells7_3_q","QSpells13_q"};
[[nodiscard]] constexpr std::span<const std::string_view> Whispers(GestureSpell spell){
    switch(spell){
    case GestureSpell::Flipendo:return kFlipendoWhispers;
    case GestureSpell::Alohomora:return kAlohomoraWhispers;
    case GestureSpell::Incendio:return kIncendioWhispers;
    case GestureSpell::Wingardium:return kWingardiumWhispers;
    case GestureSpell::Lumos:return kLumosWhispers;
    }
    return {};
}
[[nodiscard]] constexpr std::string_view WhisperedIncantation(GestureSpell spell,std::uint64_t random){
    const auto list=Whispers(spell);
    return list.empty()?std::string_view{}:list[static_cast<std::size_t>(random%list.size())];
}

// ---- QuidPlayer ring flight -----------------------------------------------
struct Tuning {
    // A ring point without a serialized DesiredSpeed (InterpolationPoint4 of
    // RoundTheTower) would stall the follower; it takes this speed instead
    // (inferred: the native InterpolationManager rate was not decoded).
    float fallback_speed_uu=400;
};
using Vec=interp::Point;
struct Flyer {
    std::int32_t actor_reference{};
    std::string path_tag;
    Vec spawn{};
    float spawn_yaw=0;     // radians, Unreal yaw (CCW about +Z)
    interp::Path path;
    interp::Follower follower;
    Vec location{};
    float yaw=0;           // radians, Unreal yaw
};
[[nodiscard]] inline std::vector<Flyer> LoadFlyers(const wand::Hp1ActorVisualCensus& census,const Tuning& tuning={},std::string* error=nullptr){
    using namespace flykeys::detail;
    std::vector<Flyer> out;
    if(census.status!=wand::Hp1ProfileStatus::ok)return out;
    std::map<std::string,std::vector<RawPoint>> rings;
    std::map<std::int32_t,std::int32_t> prev_of;  // point -> its serialized Prev
    try{
        for(const auto& a:census.actors){
            if(Fold(a.qualified_class_name)!="engine.interpolationpoint"||!a.tag_serialized||!a.location_serialized)continue;
            const auto& p=a.serialized_properties;
            RawPoint raw;raw.point.reference=a.actor_reference;raw.point.position=Number(p,"Position",0);
            raw.point.location=Location(a);raw.point.start_control=Vector(p,"StartControlPoint");raw.point.end_control=Vector(p,"EndControlPoint");
            raw.point.desired_speed=Number(p,"DesiredSpeed",0);if(!(raw.point.desired_speed>0))raw.point.desired_speed=tuning.fallback_speed_uu;
            raw.point.path_dist=Number(p,"PathDist",0);raw.point.end_of_path=broom::lesson_detail::Boolean(p,"bEndOfPath");
            if(const auto* next=broom::lesson_detail::Property(p,"Next");next&&next->object_reference_serialized)raw.next=next->object_reference;
            rings[Fold(a.tag)].push_back(raw);
            if(const auto* prev=broom::lesson_detail::Property(p,"Prev");prev&&prev->object_reference_serialized&&prev->object_reference!=a.actor_reference)
                prev_of[a.actor_reference]=prev->object_reference;
        }
        // A point with no serialized Next (RoundTheTower's InterpolationPoint6) is closed by
        // the point whose Prev names it (InterpolationPoint0.Prev): inferred.
        for(auto& [tag,ring]:rings)for(auto& r:ring)if(!r.next)
            for(const auto& other:ring)if(const auto it=prev_of.find(other.point.reference);it!=prev_of.end()&&it->second==r.point.reference){r.next=other.point.reference;break;}
        for(const auto& a:census.actors){
            if(Fold(a.qualified_class_name)!=kFlyerClass||a.actor_reference<=0)continue;
            // InitialState defaults to Fly (QuidPlayer class default); other states are Quidditch roles.
            std::string state="fly";
            for(const auto& p:a.serialized_properties)if(Fold(p.name)=="initialstate"&&p.text_value_serialized)state=Fold(p.text_value);
            if(state!="fly")continue;
            Flyer f;f.actor_reference=a.actor_reference;f.path_tag=Fold(Name(a.serialized_properties,"Path"));
            f.spawn=Location(a);f.spawn_yaw=float(a.rotation_units[1])*6.28318530718F/65536.0F;f.location=f.spawn;f.yaw=f.spawn_yaw;
            const auto ring=rings.find(f.path_tag);
            if(f.path_tag.empty()||ring==rings.end()){if(error)*error="QuidPlayer without a path: "+a.object_name;continue;}
            f.path=flykeys::BuildRingPath(f.path_tag,ring->second);
            if(!f.path.valid){if(error)*error=f.path.error;continue;}
            f.follower=interp::StartAt(f.path,0);  // FlyOnPath(Path): StartPoint 0
            const auto s=interp::Evaluate(f.path,f.follower);f.location=s.location;f.yaw=std::atan2(s.forward[1],s.forward[0]);
            out.push_back(std::move(f));
        }
    }catch(const std::exception& e){if(error)*error=e.what();out.clear();}
    return out;
}
// Moves at the interpolated DesiredSpeed (uu/s) and faces the path tangent.
inline void Advance(Flyer& f,float seconds){
    if(!f.path.valid||!(seconds>0)||!std::isfinite(seconds))return;
    const float speed=interp::Evaluate(f.path,f.follower).desired_speed;
    (void)interp::Advance(f.path,f.follower,std::max(1.F,speed)*seconds);
    const auto s=interp::Evaluate(f.path,f.follower);
    f.location=s.location;
    if(std::abs(s.forward[0])+std::abs(s.forward[1])>1e-4F)f.yaw=std::atan2(s.forward[1],s.forward[0]);
}

} // namespace hpvr::quest::sneak_tower
