#pragma once

// Synthetic census builders shared by the quidditch metadata and match tests.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_quid_metadata.h"

#include <bit>
#include <cstring>
#include <stdexcept>
#include <string>

namespace quid_test {
using hpvr::wand::Hp1ActorVisual;
using hpvr::wand::Hp1ActorVisualCensus;
using hpvr::wand::Hp1ClassDefaultProperty;

inline void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

inline Hp1ClassDefaultProperty Float(std::string name, float value, int index = -1) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.kind = 4; p.array_index = index;
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
    return p;
}
inline Hp1ClassDefaultProperty Int(std::string name, std::int32_t value) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.kind = 2;
    const auto bits = static_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
    return p;
}
inline Hp1ClassDefaultProperty Byte(std::string name, std::uint8_t value) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.kind = 1; p.value = {value};
    return p;
}
inline Hp1ClassDefaultProperty Bool(std::string name, bool value) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.kind = 3; p.boolean_value = value; p.boolean_value_serialized = true;
    return p;
}
inline Hp1ClassDefaultProperty Name(std::string name, std::string text, int index = -1) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.kind = 6; p.array_index = index;
    p.text_value = std::move(text); p.text_value_serialized = true;
    return p;
}
inline Hp1ClassDefaultProperty Vector(std::string name, float x, float y, float z) {
    Hp1ClassDefaultProperty p;
    p.name = std::move(name); p.kind = 10; p.structure_name = "Vector";
    for (const float v : {x, y, z}) {
        const auto bits = std::bit_cast<std::uint32_t>(v);
        for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
    }
    return p;
}

struct CensusBuilder {
    Hp1ActorVisualCensus census;
    std::int32_t next = 1;
    CensusBuilder() {
        census.status = hpvr::wand::Hp1ProfileStatus::ok;
        census.actors.reserve(512); // keep references from Add() valid
    }
    Hp1ActorVisual& Add(const char* cls, const char* object, float x = 0, float y = 0, float z = 0) {
        Hp1ActorVisual a;
        a.actor_reference = next++;
        a.qualified_class_name = cls;
        a.object_name = object;
        a.location_unreal = {x, y, z};
        a.location_serialized = true;
        census.actors.push_back(a);
        return census.actors.back();
    }
    void Ip(const char* tag, int position, float x, float y, float z, float speed, bool end = false) {
        auto& a = Add("Engine.InterpolationPoint", "InterpolationPoint", x, y, z);
        a.tag = tag; a.tag_serialized = true;
        a.serialized_properties = {Int("Position", position), Float("DesiredSpeed", speed)};
        if (end) a.serialized_properties.push_back(Bool("bEndOfPath", true));
    }
};

// A miniature Lev2_Quid1: referee, snitch (2 paths), one bludger, one quaffle,
// a seeker with intro, Harry, Harry intro/win paths, a hoop disc, a crowd.
inline Hp1ActorVisualCensus MiniPitch() {
    CensusBuilder b;
    auto& referee = b.Add("Hub2.QuidditchReferee", "QuidditchReferee0", 3064, 8, -766);
    referee.tag = "GameReferee"; referee.tag_serialized = true;
    referee.serialized_properties = {Int("HoopsToHit", 5), Byte("Opponent", 3), Float("fSnitchMaxGainRate", 25),
                                     Float("fSnitchMaxLossRate", 5), Byte("PlayMode", 1)};
    auto& snitch = b.Add("Hub2.Snitch", "Snitch0", 0, 0, -400);
    snitch.serialized_properties = {Name("Path", "IPSnitch0"), Name("Path", "IPSnitchCut", 1), Name("Path", "IPSnitch0", 2),
                                    Bool("bSwitchPathsOnTrigger", true), Float("fLaunchSpeed", 300)};
    auto& bludger = b.Add("Hub2.Bludger", "Bludger1", 500, 500, -300);
    bludger.initial_state = "Cruising"; bludger.initial_state_serialized = true;
    bludger.serialized_properties = {Name("Path", "IPBludger1")};
    auto& quaffle = b.Add("Hub2.Quaffle", "Quaffle0");
    quaffle.serialized_properties = {Name("Path", "IPQuaffle0")};
    auto& seeker = b.Add("HarryPotter.QuidPlayer", "quidPlayer5", -1056, -144, 0);
    seeker.initial_state = "Seeker"; seeker.initial_state_serialized = true;
    seeker.serialized_properties = {Name("Path", "IPSCenter"), Name("Path_Intro", "IPSCenter_Intro")};
    auto& keeper = b.Add("HarryPotter.QuidPlayer", "quidPlayer1", 2000, 0, -500);
    keeper.initial_state = "Goalie"; keeper.initial_state_serialized = true;
    keeper.serialized_properties = {Name("Path", "IPGKeeper")};
    auto& harry = b.Add("HarryPotter.BroomHarry", "BroomHarry0", 6400, 4096, -997);
    harry.rotation_units = {0, 65472, 0};
    Hp1ClassDefaultProperty mesh;
    mesh.name = "Mesh"; mesh.kind = 5; mesh.object_reference = -106; mesh.object_path = {"HarryPotter", "skquidharryMesh"};
    mesh.object_reference_serialized = true;
    harry.serialized_properties = {mesh};
    auto& disc = b.Add("Engine.BlockPlayer", "BlockPlayer0", 2557, -4, -362);
    disc.rotation_units = {16288, 0, 0};
    disc.collision_radius = 88; disc.collision_radius_serialized = true;
    disc.collision_height = 5; disc.collision_height_serialized = true;
    disc.serialized_properties = {Byte("CollideType", 1)};
    auto& crowd = b.Add("Hub2.QuidditchCrowd", "QuidditchCrowd11", 2392, 1452, 193);
    crowd.serialized_properties = {Byte("CheerPitch", 62)};
    auto& intro = b.Add("HPBase.CutScene", "CutScene0");
    intro.tag = "CutScene"; intro.tag_serialized = true;
    auto& end = b.Add("HPBase.CutScene", "CutScene1");
    end.tag = "End"; end.tag_serialized = true;
    // Paths (snitch loop around the origin at z -400).
    b.Ip("IPSnitch0", 0, 0, 0, -400, 350);
    b.Ip("IPSnitch0", 1, 1500, 0, -400, 350);
    b.Ip("IPSnitch0", 2, 1500, 1500, -400, 350);
    b.Ip("IPSnitch0", 3, 0, 1500, -400, 350);
    b.Ip("IPSnitchCut", 0, 0, 0, -200, 700);
    b.Ip("IPSnitchCut", 1, 300, 0, -200, 700, true);
    b.Ip("IPBludger1", 0, 500, 500, -300, 300);
    b.Ip("IPBludger1", 1, -500, 500, -300, 300);
    b.Ip("IPBludger1", 2, -500, -500, -300, 300);
    b.Ip("IPQuaffle0", 0, 0, 0, -100, 300);
    b.Ip("IPQuaffle0", 1, 1000, 0, -100, 300);
    b.Ip("IPSCenter", 0, -1000, 0, 0, 400);
    b.Ip("IPSCenter", 1, 1000, 0, 0, 400);
    b.Ip("IPSCenter_Intro", 0, -1500, 0, -800, 400);
    b.Ip("IPSCenter_Intro", 10, -1200, 0, -400, 400, true);
    b.Ip("IPGKeeper", 0, 2300, 0, -500, 300);
    b.Ip("IPGKeeper", 1, 2300, 300, -500, 300);
    b.Ip("IPGHarry_Intro", 0, 6400, 4096, -997, 400);
    b.Ip("IPGHarry_Intro", 50, 6000, 3000, -500, 400, true);
    b.Ip("IPHarry_Win", 0, 0, 0, 0, 400);
    b.Ip("IPHarry_Win", 1, 2000, 0, 0, 400);
    b.Ip("IPHarry_Win", 2, 2000, 2000, 0, 400);
    return b.census;
}

} // namespace quid_test
