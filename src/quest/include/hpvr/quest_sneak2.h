#pragma once

// Lev4_Sneak2 (campaign id 23) pieces that the shared sneak runtime (quest_sneak_session.h) does
// not model. Pure and host-testable.
//
//  * HPBase.ElevatorTrigger / Engine.ElevatorMover: the room-4 counterweights.
//    ElevatorTrigger.Trigger calls MoveKeyframe(GotoKeyframe, MoveTime) on every
//    ElevatorMover whose Tag is its Event. ElevatorMover.MoveKeyframe is ignored
//    while a move is under way (bMoveKey), and its ChangeFrame loop steps one key
//    at a time with InterpolateTo(KeyNum +/- 1, MoveTime): the mover's own
//    MoveTime per key, not the trigger's (the computed MoveTimeInterval is unused).
//  * CutScene FadeOut / FadeIn: the shared interpreter treats them as no-ops; this
//    is a head-locked black fade driven by the sneak maps' cutscene lines.
//
// No retail script text is reproduced. Coordinates are Unreal units.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::sneak2 {

inline std::string Fold(std::string_view text){
    std::string out(text);
    for(auto& c:out)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

inline constexpr std::string_view kElevatorTriggerClass="hpbase.elevatortrigger";
inline constexpr std::string_view kElevatorMoverClass="engine.elevatormover";

struct ElevatorTrigger {
    std::int32_t actor_reference{};
    std::string tag, event;      // folded; event names the ElevatorMover Tag
    std::uint32_t key{};         // GotoKeyframe
    float seconds{};             // ElevatorTrigger.MoveTime (unused by retail stepping)
};
struct ElevatorMover {
    std::int32_t actor_reference{};
    std::string tag;             // folded
    std::uint32_t key_count{};   // highest authored KeyPos/KeyRot index + 1 (at least 2)
};
struct ElevatorCensus {
    std::vector<ElevatorTrigger> triggers;
    std::vector<ElevatorMover> movers;
    [[nodiscard]] bool empty() const { return triggers.empty()&&movers.empty(); }
};

namespace detail {
inline const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& a,std::string_view name){
    for(const auto& p:a.serialized_properties)if(Fold(p.name)==Fold(name))return &p;
    return nullptr;
}
inline std::optional<std::int32_t> Int(const wand::Hp1ActorVisual& a,std::string_view name){
    const auto* p=Property(a,name);if(!p||p->value.size()!=4)return std::nullopt;
    std::int32_t v{};std::memcpy(&v,p->value.data(),4);return v;
}
inline std::optional<float> Float(const wand::Hp1ActorVisual& a,std::string_view name){
    const auto* p=Property(a,name);if(!p||p->value.size()!=4)return std::nullopt;
    float v{};std::memcpy(&v,p->value.data(),4);if(!std::isfinite(v))return std::nullopt;return v;
}
}  // namespace detail

// Every ElevatorTrigger with an Event and every ElevatorMover of the census.
// Triggers with an unset GotoKeyframe keep the class default 0.
[[nodiscard]] inline ElevatorCensus LoadElevators(const wand::Hp1ActorVisualCensus& census){
    ElevatorCensus out;
    if(census.status!=wand::Hp1ProfileStatus::ok)return out;
    for(const auto& a:census.actors){
        const auto cls=Fold(a.qualified_class_name);
        if(cls==kElevatorMoverClass){
            std::uint32_t keys=2;
            for(const auto& p:a.serialized_properties){const auto n=Fold(p.name);
                if((n=="keypos"||n=="keyrot")&&p.array_index>=0&&p.array_index<16)keys=std::max(keys,static_cast<std::uint32_t>(p.array_index)+1);}
            out.movers.push_back({a.actor_reference,Fold(a.tag),keys});continue;}
        if(cls!=kElevatorTriggerClass)continue;
        ElevatorTrigger t;t.actor_reference=a.actor_reference;t.tag=Fold(a.tag);t.event=Fold(a.event);
        if(t.event.empty()||t.event=="none")continue;  // retail: `if(Event!='')`
        t.key=static_cast<std::uint32_t>(std::max(0,detail::Int(a,"GotoKeyframe").value_or(0)));
        t.seconds=std::max(0.0F,detail::Float(a,"MoveTime").value_or(0.0F));
        out.triggers.push_back(std::move(t));
    }
    return out;
}

// ElevatorMover.MoveKeyframe on a mover whose key `current` is settled (or
// moving toward `target` when `moving`). Returns the new goal key, or nothing
// when retail ignores the call: a move in progress (bMoveKey=false), the same
// key, or a key beyond NumKeys.
[[nodiscard]] inline std::optional<std::uint32_t> AcceptMoveKeyframe(std::uint32_t current,bool busy,
    std::uint32_t key,std::uint32_t key_count){
    if(busy||key==current||key>=key_count)return std::nullopt;
    return key;
}
// The next single-key step of the ChangeFrame loop toward `goal`: +1, -1 or 0.
[[nodiscard]] constexpr int ElevatorStep(std::uint32_t current,std::uint32_t goal){
    return goal>current?1:goal<current?-1:0;
}


// Hub4.hub4Peeves (Lev4_Sneak2 hub4Peeves2, Tag Peeves): auto state
// waitforTrigger (look, turn toward Harry); Trigger -> patrol: fly from firstPath
// (HPath_A1) to the stationDestination baseStation (baseStation1), whose empty
// aiData leaves him idling there. CutScene5 sends `Trigger peeves`. AirSpeed is the
// hub4Peeves class default (500 uu/s).
inline constexpr float kHub4PeevesAirSpeed=500.0F;
inline constexpr std::string_view kHub4PeevesClass="hub4.hub4peeves";
using Vec3=std::array<float,3>;
struct PeevesRoute {
    std::int32_t actor_reference{};
    std::string tag;                 // folded Tag
    Vec3 start{};                    // Unreal units
    std::vector<Vec3> points;        // firstPath, then the station
};
// Every hub4Peeves whose firstPath / stationDestination resolve by object Name.
[[nodiscard]] inline std::vector<PeevesRoute> LoadPeevesRoutes(const wand::Hp1ActorVisualCensus& census){
    std::vector<PeevesRoute> out;
    if(census.status!=wand::Hp1ProfileStatus::ok)return out;
    const auto by_name=[&](std::string_view name)->const wand::Hp1ActorVisual*{
        if(name.empty()||Fold(name)=="none")return nullptr;
        for(const auto& a:census.actors)if(Fold(a.object_name)==Fold(name))return &a;
        return nullptr;
    };
    const auto text=[](const wand::Hp1ActorVisual& a,std::string_view name){
        const auto* p=detail::Property(a,name);return p&&p->text_value_serialized?p->text_value:std::string{};};
    for(const auto& a:census.actors){
        if(Fold(a.qualified_class_name)!=kHub4PeevesClass)continue;
        PeevesRoute r;r.actor_reference=a.actor_reference;r.tag=Fold(a.tag.empty()?"hub4peeves":a.tag);
        r.start={a.location_unreal.x,a.location_unreal.y,a.location_unreal.z};
        for(const auto* node:{by_name(text(a,"firstPath")),by_name(text(a,"stationDestination"))})
            if(node)r.points.push_back({node->location_unreal.x,node->location_unreal.y,node->location_unreal.z});
        out.push_back(std::move(r));
    }
    return out;
}
// Position along the route after `distance` uu of flight (clamped at the station).
[[nodiscard]] inline Vec3 PeevesRoutePoint(const PeevesRoute& r,float distance){
    Vec3 at=r.start;
    for(const auto& p:r.points){
        const Vec3 d{p[0]-at[0],p[1]-at[1],p[2]-at[2]};
        const float len=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
        if(distance<=len&&len>0){const float t=distance/len;return {at[0]+d[0]*t,at[1]+d[1]*t,at[2]+d[2]*t};}
        distance-=len;at=p;
    }
    return at;
}
[[nodiscard]] inline float PeevesRouteLength(const PeevesRoute& r){
    float total=0;Vec3 at=r.start;
    for(const auto& p:r.points){total+=std::hypot(p[0]-at[0],p[1]-at[1],p[2]-at[2]);at=p;}
    return total;
}

}  // namespace hpvr::quest::sneak2
