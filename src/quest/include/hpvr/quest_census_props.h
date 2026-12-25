#pragma once

// Read-only helpers for serialized actor properties in an owned level census.
// hpvr::quest::census is shared by the map-7 (Lev2_Inc_B) controllers;
// hpvr::quest::census_props by the data-driven level scanners (merchant,
// patrol loop, PreDungeon). Values are never written back.

#include "hpvr/hp1_gesture.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

namespace hpvr::quest::census {

inline std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
inline const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor,
                                                    std::string_view name, std::int64_t index = -1) {
    const auto folded = Fold(name);
    for (const auto& p : actor.serialized_properties)
        if (p.array_index == index && Fold(p.name) == folded) return &p;
    return nullptr;
}
// UE1 writes element 0 of a static array without an index; later elements carry it.
inline const wand::Hp1ClassDefaultProperty* Element(const wand::Hp1ActorVisual& actor,
                                                   std::string_view name, std::int64_t index) {
    if (index == 0) {
        if (const auto* p = Property(actor, name, -1)) return p;
    }
    return Property(actor, name, index);
}
inline float Float(const wand::Hp1ClassDefaultProperty* p, float fallback) {
    if (!p || p->value.size() != 4) return fallback;
    float value = 0;
    std::memcpy(&value, p->value.data(), 4);
    return std::isfinite(value) ? value : fallback;
}
inline float Float(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback) {
    return Float(Property(actor, name), fallback);
}
inline std::int32_t Int(const wand::Hp1ActorVisual& actor, std::string_view name, std::int32_t fallback) {
    const auto* p = Property(actor, name);
    if (!p) return fallback;
    if (p->value.size() == 1) return p->value[0];
    if (p->value.size() != 4) return fallback;
    std::int32_t value = 0;
    std::memcpy(&value, p->value.data(), 4);
    return value;
}
inline bool Bool(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Property(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
// Name/string property, folded; "none" and absent both read as empty.
inline std::string Name(const wand::Hp1ClassDefaultProperty* p) {
    if (!p || !p->text_value_serialized) return {};
    auto value = Fold(p->text_value);
    return value == "none" ? std::string{} : value;
}
inline std::string Name(const wand::Hp1ActorVisual& actor, std::string_view name) {
    return Name(Property(actor, name));
}
inline std::string ObjectPath(const wand::Hp1ClassDefaultProperty* p) {
    std::string result;
    if (p) for (const auto& component : p->object_path) {
        if (!result.empty()) result += '.';
        result += component;
    }
    return Fold(result);
}
inline std::array<float, 3> Location(const wand::Hp1ActorVisual& actor) {
    return {static_cast<float>(actor.location_unreal.x), static_cast<float>(actor.location_unreal.y),
            static_cast<float>(actor.location_unreal.z)};
}
inline std::string Tag(const wand::Hp1ActorVisual& actor) {
    if (!actor.tag.empty()) {
        auto tag = Fold(actor.tag);
        return tag == "none" ? std::string{} : tag;
    }
    const auto cls = Fold(actor.qualified_class_name);
    return cls.substr(cls.find_last_of('.') + 1);
}

}  // namespace hpvr::quest::census

// Two independent namespaces: Lev3_PreDungeon's census_props helpers and map 7's census helpers.

// Read-only accessors for serialized actor properties in an owned map census.
// Shared by the data-driven level scanners (merchant, patrol loop, PreDungeon).

#include "hpvr/hp1_gesture.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace hpvr::quest::census_props {

inline std::string Fold(std::string_view text){
    std::string result(text);
    for(auto& c:result)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
    return result;
}
// Unreal serializes the first array element without an index (-1).
inline const wand::Hp1ClassDefaultProperty* Find(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=0){
    const auto key=Fold(name);
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==key&&(p.array_index<0?0:p.array_index)==index)return &p;
    return nullptr;
}
inline bool Bool(const wand::Hp1ActorVisual& actor,std::string_view name,bool fallback){
    const auto* p=Find(actor,name);
    return p&&p->boolean_value_serialized?p->boolean_value:fallback;
}
inline std::optional<std::int32_t> Int(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=0){
    const auto* p=Find(actor,name,index);
    if(!p)return std::nullopt;
    if(p->value.size()==1)return static_cast<std::int32_t>(p->value[0]);
    if(p->value.size()!=4)return std::nullopt;
    return static_cast<std::int32_t>(std::uint32_t(p->value[0])|(std::uint32_t(p->value[1])<<8U)|
        (std::uint32_t(p->value[2])<<16U)|(std::uint32_t(p->value[3])<<24U));
}
inline float Float(const wand::Hp1ActorVisual& actor,std::string_view name,float fallback,std::int64_t index=0){
    const auto* p=Find(actor,name,index);
    if(!p||p->value.size()!=4)return fallback;
    const auto bits=std::uint32_t(p->value[0])|(std::uint32_t(p->value[1])<<8U)|
        (std::uint32_t(p->value[2])<<16U)|(std::uint32_t(p->value[3])<<24U);
    const float value=std::bit_cast<float>(bits);
    return std::isfinite(value)?value:fallback;
}
// Name/string properties, folded. "None" reads as empty.
inline std::string Name(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=0){
    const auto* p=Find(actor,name,index);
    if(!p||!p->text_value_serialized)return {};
    auto value=Fold(p->text_value);
    return value=="none"?std::string{}:value;
}
// Last component of an object/class reference, folded ("HProps.WCWildsmith" -> "wcwildsmith").
inline std::string ObjectLeaf(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=0){
    const auto* p=Find(actor,name,index);
    return p&&!p->object_path.empty()?Fold(p->object_path.back()):std::string{};
}
inline std::string ClassName(const wand::Hp1ActorVisual& actor){return Fold(actor.qualified_class_name);}
inline std::string Tag(const wand::Hp1ActorVisual& actor){
    auto tag=Fold(actor.tag);return tag=="none"?std::string{}:tag;
}
inline std::string Event(const wand::Hp1ActorVisual& actor){
    auto event=Fold(actor.event);return event=="none"?std::string{}:event;
}
inline float DistanceUnreal(const wand::Hp1BspVector& a,const wand::Hp1BspVector& b){
    const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return std::sqrt(x*x+y*y+z*z);
}

} // namespace hpvr::quest::census_props
