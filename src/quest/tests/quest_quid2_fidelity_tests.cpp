// Lev3_Quid2 retail-fidelity census data (quest_quid2_fidelity.h):
// mover riders, actor opacity, ambient emitters, authored one-shots.
// Optional argv[1] = owned install root (runs the Lev3_Quid2.unr checks).

#include "quest_quid_test_support.h"
#include "hpvr/quest_quid2_fidelity.h"
#include "hpvr/quest_frontend.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>

using namespace hpvr::quest::quidditch::quid2;
namespace {

void Check(bool ok, const std::string& message) { quid_test::Check(ok, message.c_str()); }

void TestSynthetic() {
    quid_test::CensusBuilder b;
    auto& mover = b.Add("Engine.Mover", "Mover4");
    mover.tag = "HagridHutMover"; mover.tag_serialized = true;
    mover.serialized_properties.push_back(quid_test::Name("AttachTag", "HagridHutMoverNaV"));
    auto& camera = b.Add("HPBase.CutCameraPos", "CutCameraPos4");
    camera.tag = "hagridhutmovernav"; camera.tag_serialized = true;
    auto& prop = b.Add("HProps.GryfChair", "GryfChair0"); // same tag, not a cutscene mark
    prop.tag = "HagridHutMoverNaV"; prop.tag_serialized = true;
    auto& grate = b.Add("Engine.Mover", "Mover5");        // no AttachTag
    grate.tag = "FireGrate"; grate.tag_serialized = true;
    auto& none = b.Add("Engine.Mover", "Mover7");
    none.serialized_properties.push_back(quid_test::Name("AttachTag", "None"));
    const auto riders = CollectMoverRiders(b.census);
    Check(riders.size() == 1 && riders[0].mover_reference == mover.actor_reference &&
          riders[0].rider_reference == camera.actor_reference && riders[0].mover_tag == "hagridhutmover",
          "only cutscene marks tagged with a mover's AttachTag ride it (case-insensitive)");

    auto& invis = b.Add("Tut1.CutHarry", "CutHarry2");
    invis.serialized_properties.push_back(quid_test::Float("Opacity", .4F));
    auto& solid = b.Add("Tut1.CutHarry", "CutHarry0");
    solid.serialized_properties.push_back(quid_test::Float("Opacity", 1.0F));
    const auto opacity = CollectActorOpacity(b.census);
    Check(opacity.size() == 1 && opacity[0].actor_reference == invis.actor_reference && std::abs(opacity[0].opacity - .4F) < 1e-6F,
          "only translucent actors carry an opacity");

    Check(IsAmbientEmitterClass("Hub2.QuidditchCrowd") && IsAmbientEmitterClass("HPParticle.Fire01") &&
          IsAmbientEmitterClass("Engine.AmbientSound") && !IsAmbientEmitterClass("HarryPotter.QuidPlayer"),
          "crowds, fires and AmbientSounds are positional emitters; broom pawns are not");
    Check(HasRetailPresentation(21) && !HasRetailPresentation(13) && !HasRetailPresentation(5),
          "the presentation layer is Lev3_Quid2 only (shipped maps and map 13 unchanged)");

    const std::array<float, 3> body{1, 2, 3}, cam{40, 5, 6};
    Check(AmbientListener(21, true, &cam, body) == cam && AmbientListener(21, false, &cam, body) == body &&
          AmbientListener(21, true, nullptr, body) == body && AmbientListener(13, true, &cam, body) == body &&
          AmbientListener(5, true, &cam, body) == body,
          "row 21 cutscenes hear the ambient loops from the cinematic camera; other rows and gameplay keep the body");
    Check(AmbientEmitterGain(0, 100, .5F) == .5F && AmbientEmitterGain(100, 100, 1) == 0 &&
          std::abs(AmbientEmitterGain(50, 100, 1) - .25F) < 1e-6F && AmbientEmitterGain(1, 0, 1) == 0,
          "emitter gain is (1-d/r)^2 * volume");
}

void TestOwned(const std::filesystem::path& root) {
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Quid2.unr");
    Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_Quid2 census loads");
    const auto name_of = [&](std::int32_t ref) {
        const auto a = std::ranges::find(census.actors, ref, &hpvr::wand::Hp1ActorVisual::actor_reference);
        return a == census.actors.end() ? std::string() : a->object_name;
    };
    const auto riders = CollectMoverRiders(census);
    const auto rides = [&](std::string_view tag, std::string_view rider) {
        return std::ranges::any_of(riders, [&](const auto& r) { return r.mover_tag == tag && name_of(r.rider_reference) == rider; });
    };
    Check(riders.size() == 4 && rides("hagridhutmover", "CutCameraPos4") && rides("commonmover1", "CutCameraPos9") &&
          rides("posttrollcommonmover1", "CutMark8") && rides("posttrollcommonmover2", "CutCameraPos13"),
          "the four camera movers carry their AttachTag marks (" + std::to_string(riders.size()) + " riders)");
    const auto opacity = CollectActorOpacity(census);
    Check(opacity.size() == 1 && name_of(opacity[0].actor_reference) == "CutHarry2" && std::abs(opacity[0].opacity - .4F) < 1e-3F,
          "InvisHarry (CutHarry2) is the one translucent actor at Opacity 0.4");
    unsigned crowds = 0, fires = 0, ambient = 0;
    for (const auto& a : census.actors) {
        if (!a.ambient_sound_serialized || a.ambient_sound_reference == 0 || !IsAmbientEmitterClass(a.qualified_class_name)) continue;
        const auto cls = hpvr::quest::quidditch::quid2::fidelity_detail::Fold(a.qualified_class_name);
        crowds += cls == "hub2.quidditchcrowd"; fires += cls.starts_with("hpparticle."); ambient += cls == "engine.ambientsound";
    }
    Check(crowds == 13 && fires == 3 && ambient == 1,
          "positional emitters: 13 crowds, 3 fires, 1 AmbientSound (" + std::to_string(crowds) + "/" + std::to_string(fires) + "/" +
              std::to_string(ambient) + ")");
    // From the interior cutscene cameras the stadium crowd is out of range and a fire is audible;
    // from the pitch the crowd is loud.
    const auto actor_named = [&](std::string_view name) {
        return std::ranges::find(census.actors, name, &hpvr::wand::Hp1ActorVisual::object_name);
    };
    const auto loop_gain = [&](const hpvr::wand::Hp1ActorVisual& at, bool crowd) {
        float best = 0;
        for (const auto& a : census.actors) {
            if (!a.location_serialized || !a.ambient_sound_serialized || a.ambient_sound_reference == 0) continue;
            const auto cls = hpvr::quest::quidditch::quid2::fidelity_detail::Fold(a.qualified_class_name);
            if (crowd ? cls != "hub2.quidditchcrowd" : !cls.starts_with("hpparticle.")) continue;
            const float d = std::hypot(a.location_unreal.x - at.location_unreal.x, a.location_unreal.y - at.location_unreal.y,
                                       a.location_unreal.z - at.location_unreal.z);
            best = std::max(best, AmbientEmitterGain(d, (a.sound_radius_serialized ? a.sound_radius : 32.0F) * 25.0F,
                                                     float(a.sound_volume) / 255));
        }
        return best;
    };
    const auto start = std::ranges::find_if(census.actors, [](const auto& a) {
        return hpvr::quest::quidditch::quid2::fidelity_detail::Fold(a.qualified_class_name) == "engine.playerstart";
    });
    Check(start != census.actors.end() && loop_gain(*start, true) > 0, "the crowd is audible from the pitch PlayerStart");
    // Each interior's cutscene cameras (CutCameraPos by room bounds): the crowd is silent from every
    // one, and the room's fire is audible from at least one. CutCameraPos9 (start of the CommonMover1
    // dolly) and 13 (start of the PostTrollCommonMover2 orbit) are just outside the 400 uu fire
    // radius until their mover carries them in, so the check is per room.
    struct Room { const char* name; std::vector<const char*> cameras; };
    const std::vector<Room> rooms{{"post_troll", {"CutCameraPos11", "CutCameraPos12", "CutCameraPos13"}},
                                  {"hut", {"CutCameraPos4", "CutCameraPos5"}},
                                  {"christmas", {"CutCameraPos8", "CutCameraPos9", "CutCameraPos10"}}};
    std::string gains;
    for (const auto& room : rooms) {
        float room_fire = 0;
        for (const auto* name : room.cameras) {
            const auto cam = actor_named(name);
            Check(cam != census.actors.end() && cam->location_serialized, std::string(name) + " is in the census");
            const float crowd = loop_gain(*cam, true), fire = loop_gain(*cam, false);
            room_fire = std::max(room_fire, fire);
            gains += std::string(" ") + name + "=" + std::to_string(crowd).substr(0, 5) + "/" + std::to_string(fire).substr(0, 5);
            Check(crowd == 0, std::string(name) + ": the stadium crowd is out of range (crowd/fire" + gains + ")");
        }
        Check(room_fire > 0, std::string(room.name) + ": a fire is audible from the room's cutscene cameras (crowd/fire" + gains + ")");
    }
    const auto sounds = hpvr::quest::AuthoredMapSoundNames(census);
    Check(std::ranges::any_of(sounds, [](const auto& s) { return s == "HAR_invisible"; }),
          "SpecialEvent InvisSound's HAR_invisible is an authored one-shot");
    std::cout << "QUID2_FIDELITY_OWNED riders=" << riders.size() << " translucent=" << opacity.size() << " crowds=" << crowds
              << " fires=" << fires << " ambient=" << ambient << " sounds=" << sounds.size() << " cam_crowd/fire" << gains << '\n';
}

} // namespace

int main(int argc, char** argv) {
    try {
        TestSynthetic();
        if (argc >= 2) TestOwned(argv[1]);
        std::cout << "QUID2_FIDELITY_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID2_FIDELITY_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
