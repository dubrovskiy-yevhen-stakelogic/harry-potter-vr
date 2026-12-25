#pragma once

// Builds synthetic level-census actors for the map-7 controller tests.

#include "hpvr/hp1_gesture.h"

#include <cstring>
#include <initializer_list>
#include <string>

namespace hpvr::quest::fixture {

inline wand::Hp1ActorVisual Actor(std::int32_t reference, std::string cls, std::array<float, 3> location = {}) {
    wand::Hp1ActorVisual a;
    a.actor_reference = reference;
    a.qualified_class_name = std::move(cls);
    a.object_name = "actor" + std::to_string(reference);
    a.location_unreal = {location[0], location[1], location[2]};
    a.location_serialized = true;
    return a;
}
inline void Float(wand::Hp1ActorVisual& a, std::string name, float value, std::int64_t index = -1) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name);
    p.array_index = index;
    p.value.resize(4);
    std::memcpy(p.value.data(), &value, 4);
    a.serialized_properties.push_back(std::move(p));
}
inline void Int(wand::Hp1ActorVisual& a, std::string name, std::int32_t value, std::int64_t index = -1) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name);
    p.array_index = index;
    p.value.resize(4);
    std::memcpy(p.value.data(), &value, 4);
    a.serialized_properties.push_back(std::move(p));
}
inline void Byte(wand::Hp1ActorVisual& a, std::string name, std::uint8_t value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name);
    p.value = {value};
    a.serialized_properties.push_back(std::move(p));
}
inline void Bool(wand::Hp1ActorVisual& a, std::string name, bool value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name);
    p.boolean_value = value;
    p.boolean_value_serialized = true;
    a.serialized_properties.push_back(std::move(p));
}
inline void Name(wand::Hp1ActorVisual& a, std::string name, std::string value, std::int64_t index = -1) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name);
    p.array_index = index;
    p.text_value = std::move(value);
    p.text_value_serialized = true;
    a.serialized_properties.push_back(std::move(p));
}
inline void Pair(wand::Hp1ActorVisual& a, std::string name, std::int64_t index, float first, float second) {
    wand::Hp1ClassDefaultProperty p;
    p.name = std::move(name);
    p.array_index = index;
    p.value.resize(8);
    std::memcpy(p.value.data(), &first, 4);
    std::memcpy(p.value.data() + 4, &second, 4);
    a.serialized_properties.push_back(std::move(p));
}
inline wand::Hp1ActorVisualCensus Census(std::initializer_list<wand::Hp1ActorVisual> actors) {
    wand::Hp1ActorVisualCensus c;
    c.status = wand::Hp1ProfileStatus::ok;
    c.actors.assign(actors.begin(), actors.end());
    return c;
}

}  // namespace hpvr::quest::fixture
