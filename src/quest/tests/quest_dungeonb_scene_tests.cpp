// Compiles the Android scene adapter against the real scene
// types (HPVR_QUEST_CPU_ONLY) and checks the Unreal <-> scene frame, Baron
// pose application and request translation. The header is not included here:
// it must reach the .inl through quest_scene.cpp's own include block, as it
// will on Android.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
// quest_scene.cpp includes quest_dungeonb_scene.inl itself.

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

// Retail-fidelity checks against the owned Lev3_DungeonB.unr (read only).
static unsigned OwnedDungeonB(const std::filesystem::path& root) {
    unsigned checks = 0;
    const auto check = [&](bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); };
    const auto package = root / "Maps/Lev3_DungeonB.unr";
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(package);
    check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_DungeonB census");
    hpvr_hp1_player_start_report start{};
    check(hpvr_hp1_load_player_start_utf8(package.string().c_str(), kMetersPerUnrealUnit, 0, &start) == 0, "owned player start");
    const float yaw = start.rotation_units[1] * kTau / 65536;
    const auto layout = dungeonb::BuildLayout(census);
    check(layout.ok && layout.block_alls.size() == 2, "the Director layout lists BlockAll0/1");
    // BlockAll0/1: CT_Box 216 x 32 x 80 at X -2432, Y 244 / 461. They wall Snape's
    // aisle (Y 276..429, Mover18 and CutScene1 at Y ~350) and must not close it.
    std::vector<CollisionTriangle> walls;
    unsigned fences = 0, boxes = 0;
    check(AppendBlockAllFences(census, start, yaw, walls, &fences, &boxes) && fences == 2 && boxes == 2 &&
              walls.size() == 2 * kBlockAllBoxSides * 2, "two box walls, side faces only");
    const DungeonBFrame frame{start, yaw};
    bool aisle_open = true, placed = true;
    for (const auto& t : walls)
        for (const auto& v : t.vertices) {
            const auto u = frame.ToUnreal(v);
            if (u[1] > 280 && u[1] < 425) aisle_open = false;
            if (u[0] < -2650 || u[0] > -2214 || u[2] < 858 || u[2] > 1022) placed = false;
        }
    check(aisle_open, "the classroom aisle between the BlockAlls stays open");
    check(placed, "BlockAll walls sit at X -2648..-2216, Z 860..1020");
    // baseProps.PostBeginPlay: each potions cauldron spawns its attachedParticleClass
    // 48 uu above it; the master cauldron is blue by the time Harry arrives.
    particle_fx::Frame fx_frame;
    fx_frame.origin_m = {start.position_m[0], start.position_m[1], start.position_m[2]};
    fx_frame.yaw = yaw;
    fx_frame.meters_per_unit = kMetersPerUnrealUnit;
    const auto particles = root / "System/HPParticle.u";
    world_fx::World plain, cauldrons;
    (void)world_fx::Load(plain, census, particles, fx_frame);
    particle_fx::CensusOptions options;
    options.attached_particle_owners = {"hprops.potionsteachercauldron", "hprops.potionsmastercauldron"};
    (void)world_fx::Load(cauldrons, census, particles, fx_frame, options);
    check(cauldrons.emitters.size() == plain.emitters.size() + 5, "five cauldron emitters are added");
    std::map<std::string, unsigned> classes;
    for (const auto& e : cauldrons.emitters) if (e.class_name.starts_with("hpparticle.cauldron_")) ++classes[e.class_name];
    check(classes["hpparticle.cauldron_blue"] == 2 && classes["hpparticle.cauldron_green"] == 1 &&
              classes["hpparticle.cauldron_orange"] == 1 && classes["hpparticle.cauldron_violet"] == 1,
          "cauldron colours: teacher blue/green/orange/violet, master blue");
    for (const auto& actor : census.actors) {
        if (AsciiFold(actor.qualified_class_name) != "hprops.potionsmastercauldron") continue;
        const auto found = cauldrons.emitter_by_reference.find(actor.actor_reference);
        check(found != cauldrons.emitter_by_reference.end(), "the master cauldron owns an emitter");
        const auto u = frame.ToUnreal(cauldrons.emitters[found->second].position);
        check(std::abs(u[0] - actor.location_unreal.x) < .5F && std::abs(u[2] - actor.location_unreal.z - 48) < .5F,
              "emitter at Location + attachedParticleOffset (0,0,48)");
        check(cauldrons.emitters[found->second].class_name == "hpparticle.cauldron_blue", "master blueState");
    }
    // Dittany/FlobberwormMucus Touch plays troll_booger_squish; the cue must be loaded.
    FrontAssets front;
    check(LoadFrontAssets(root, &front, dungeonb::kLev3DungeonBMapId), "owned front assets of row 18");
    check(GameplayDialogueIndex(front, "troll_booger_squish").has_value(), "ingredient squish is a gameplay cue on row 18");
    check(GameplayDialogueIndex(front, std::string(lumos::kGargoyleGrowl)).has_value(), "gargoyle growl is loaded");
    return checks;
}

int main(int argc, char** argv) {
    try {
        unsigned checks = 0;
        const auto check = [&](bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); };
        DungeonBFrame frame;
        frame.start.position_m[0] = 1.5F; frame.start.position_m[1] = -.25F; frame.start.position_m[2] = 3.0F;
        frame.yaw = .7F;
        hpvr::wand::Hp1ActorVisual actor;
        actor.location_unreal = {-2088, 350, 912};  // CutScene1 (Snape2)
        const auto scene = ActorLocalPosition(actor, frame.start, frame.yaw);
        const auto back = frame.ToUnreal(scene);
        check(std::abs(back[0] + 2088) < .05F && std::abs(back[1] - 350) < .05F && std::abs(back[2] - 912) < .05F,
              "scene -> Unreal inverts ActorLocalPosition");
        const auto again = frame.ToScene(back);
        check(std::abs(again[0] - scene[0]) < 1e-3F && std::abs(again[2] - scene[2]) < 1e-3F, "Unreal -> scene matches ActorLocalPosition");

        // +X in Unreal is forward: the same as the scene offset of a 1 uu move.
        hpvr::wand::Hp1ActorVisual ahead = actor;
        ahead.location_unreal.x += 1;
        const auto ahead_scene = ActorLocalPosition(ahead, frame.start, frame.yaw);
        const auto direction = frame.DirectionToScene({1, 0, 0});
        check(std::abs((ahead_scene[0] - scene[0]) / kMetersPerUnrealUnit - direction[0]) < 1e-2F &&
              std::abs((ahead_scene[2] - scene[2]) / kMetersPerUnrealUnit - direction[2]) < 1e-2F, "direction mapping matches positions");

        CharacterDraw draw;
        draw.actor_reference = 7;
        draw.class_name = "Hub3.BloodyBaron";
        draw.base_origin = scene;
        draw.clips["float"].duration = 2.0F;
        draw.clips["reaction2harry"].duration = .9F;
        std::vector<CharacterDraw> draws{draw};
        check(std::abs(BaronStunSeconds(draws) - .9F) < 1e-6F, "stun length from the owned Reaction2Harry clip");
        dungeonb::BaronPose pose;
        pose.reference = 7;
        pose.location = {-2088 + 100, 350, 912};
        pose.clip = "Reaction2Harry";
        pose.loop = false;
        check(ApplyBaronPoses(frame, {pose}, draws) == 1, "pose applied to the Baron draw");
        check(draws[0].active_clip == "reaction2harry" && !draws[0].animation_loop && draws[0].collision_disabled,
              "stun clip plays once and the ghost never blocks");
        const auto offset_length = std::hypot(draws[0].cutscene_offset[0], draws[0].cutscene_offset[2]);
        check(std::abs(offset_length - 100 * kMetersPerUnrealUnit) < 1e-3F, "pose offset is the Unreal delta in metres");
        pose.visible = false;
        ApplyBaronPoses(frame, {pose}, draws);
        check(!draws[0].enabled, "destroyed Baron hidden");

        dungeonb::DirectorRequests requests;
        requests.damage = 10;
        requests.push_direction = {1, 0, 0};
        requests.house_points = -3;
        requests.pit_death = true;
        requests.hide_actors = {5};
        const auto actions = TranslateDungeonBRequests(frame, requests);
        check(actions.damage == 10 && actions.house_points == -3 && actions.pit_death && actions.hide.size() == 1, "requests translate");
        check(std::abs(std::hypot(actions.push[0], actions.push[2]) - kBaronPushMeters) < 1e-4F && actions.push[1] == 0,
              "comfort push is horizontal");
        check(DungeonBOwnsProximityClass("bloodybaron") && !DungeonBOwnsProximityClass("harry") &&
                  !DungeonBOwnsProximityClass("basechar"), "Director owns only Baron proximity zones");
        // UnTouch relights the drawn TriggerControl torch.
        {
            world_fx::World fx;
            trigger_light::Light torch;
            torch.actor_reference = 77; torch.mode = trigger_light::Mode::control; torch.initially_on = true;
            torch.alpha = 1; torch.direction = 1; torch.change_time = .5F;
            fx.lights.push_back(torch); fx.light_by_reference[77] = 0;
            trigger_light::Trigger(fx.lights[0]);
            for (int i = 0; i < 30; ++i) trigger_light::Tick(fx.lights[0], 1.0F / 30);
            check(fx.lights[0].alpha == 0, "Baron Touch blows the torch out");
            dungeonb::DirectorRequests off;
            off.untrigger_lights = {77, 999};
            const auto relight = TranslateDungeonBRequests(frame, off);
            check(UnTriggerDungeonBLights(fx, relight.untrigger_lights) == 1, "only known lights are UnTriggered");
            for (int i = 0; i < 30; ++i) trigger_light::Tick(fx.lights[0], 1.0F / 30);
            check(fx.lights[0].alpha == 1, "UnTouch relights the drawn TriggerControl torch");
        }
        // The Lumos scene plays the growl on gargoyle maps; the squish is the Director's.
        check(!DungeonBPlaysSound(dungeonb::kGrowlSound, true) && DungeonBPlaysSound(dungeonb::kGrowlSound, false) &&
                  DungeonBPlaysSound(dungeonb::kSquishSound, true), "one growl per reveal, squish always");
        if (argc > 1) checks += OwnedDungeonB(argv[1]);
        const auto harry = MakeDungeonBHarry(frame, scene, 42, false, true);
        check(std::abs(harry.location[0] + 2088) < .05F && harry.zone == 42, "Harry state in Unreal units");
        std::cout << "hpvr_quest_dungeonb_scene_tests: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
