#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
using Visual = hpvr::wand::Hp1ActorVisual;
using Property = hpvr::wand::Hp1ClassDefaultProperty;
Property Text(std::string name, std::string value, std::int64_t index = -1) {
    Property p; p.name = std::move(name); p.text_value = std::move(value); p.text_value_serialized = true; p.array_index = index; return p;
}
Property Byte(std::string name, std::uint8_t value) { Property p; p.name = std::move(name); p.value = {value}; return p; }
Property Object(std::string name, std::vector<std::string> path) { Property p; p.name = std::move(name); p.object_path = std::move(path); return p; }
Property Ref(std::string name, std::int64_t index, std::int32_t actor, std::string alias) {
    Property p; p.name = std::move(name); p.array_index = index; p.object_reference = actor; p.object_reference_serialized = true;
    p.text_value = std::move(alias); p.text_value_serialized = true; return p;
}
Visual Actor(std::int32_t ref, std::string cls, std::string name, std::array<float, 3> at, std::string tag = {}, std::string event = {}) {
    Visual a; a.actor_reference = ref; a.qualified_class_name = std::move(cls); a.object_name = std::move(name);
    a.location_unreal = {at[0], at[1], at[2]}; a.location_serialized = true; a.tag = std::move(tag); a.event = std::move(event); return a;
}
bool Near(const std::array<float, 3>& a, const std::array<float, 3>& b, float t) {
    return std::abs(a[0] - b[0]) <= t && std::abs(a[1] - b[1]) <= t && std::abs(a[2] - b[2]) <= t;
}
}  // namespace
int main(int argc, char** argv) {
    try {
        unsigned checks = 0;
        auto check = [&](bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); };
        hpvr::wand::Hp1ActorVisualCensus census;
        census.status = hpvr::wand::Hp1ProfileStatus::ok;
        census.actors.push_back(Actor(1, "HarryPotter.Harry", "Harry1", {0, 0, 0}, "Harry"));
        auto p1 = Actor(10, "Engine.PatrolPoint", "PatrolPoint1", {400, 0, 0});
        p1.serialized_properties = {Text("NextPatrol_ObjectName", "PatrolPoint1")};
        census.actors.push_back(p1);
        auto ron = Actor(2, "Hog1.H202Ron", "H202Ron0", {0, 300, 0}, "H202Ron");
        ron.serialized_properties = {Text("firstPatrolPointObjectName", "PatrolPoint1")};
        ron.serialized_properties.push_back(Property{}); ron.serialized_properties.back().name = "bFollowPatrolPoints";
        ron.serialized_properties.back().boolean_value = ron.serialized_properties.back().boolean_value_serialized = true;
        {   // baseChar speech: Emotes[] (TalkNeg -> talk_neg), CutTalkAnim, BumpLines.
            Property neg = Text("Emotes", "TalkNeg"); neg.emote = hpvr::wand::Hp1EmoteEntry{"", "Talk_Neg", ""};
            ron.serialized_properties.push_back(neg);
            ron.serialized_properties.push_back(Text("CutTalkAnim", "talk2"));
            ron.serialized_properties.push_back(Text("BumpLines", "(talk) <Ron_A>"));
            ron.serialized_properties.push_back(Text("BumpLines", "(TalkNeg) <Ron_B>", 1));
        }
        census.actors.push_back(ron);
        auto plate = Actor(30, "Engine.Trigger", "Trigger16", {-500, 0, -10}, "Trigger", "wingcage2");
        plate.collision_height = 5; plate.collision_height_serialized = true;
        plate.serialized_properties = {Byte("TriggerType", 2), Object("ClassProximityType", {"HPBase", "baseProps"})};
        census.actors.push_back(plate);
        auto cage = Actor(31, "Engine.Mover", "Mover14", {-500, 0, 100}, "wingcage2"); cage.initial_state = "TriggerControl";
        census.actors.push_back(cage);
        auto block = Actor(32, "HProps.WingardiumBlock", "WingardiumBlock0", {-800, 0, 20});
        block.collision_radius = block.collision_height = 32; block.collision_radius_serialized = block.collision_height_serialized = true;
        census.actors.push_back(block);
        auto moly = Actor(70, "HProps.Molly", "Molly0", {100, 0, 0}, "Molly", "GotMolly");
        census.actors.push_back(moly);
        census.actors.push_back(Actor(72, "Engine.Mover", "Mover2", {-250, 300, 0}, "GotMolly"));
        auto bridge = Actor(22, "HPBase.CutScene", "CutScene1", {700, 0, 0}, "Bridge");
        census.actors.push_back(Actor(20, "Engine.Mover", "Mover0", {0, 0, 0}, "Bridge"));
        census.actors.push_back(Actor(21, "HPBase.CutMark", "CutMark9", {1500, -5000, -2000}, "CutMark"));
        bridge.serialized_properties = {Ref("cast", -1, 1, "Harry"), Ref("Locs", 7, 21, "HPAFLOC"),
            Text("Cast0Script", "Trigger Bridge", 10), Text("Cast0Script", "Teleport HPAFLOC", 17)};
        census.actors.push_back(bridge);
        auto lesson = Actor(23, "HPBase.CutScene", "CutScene5", {0, 0, 0}, "Lesson");
        lesson.serialized_properties = {Ref("cast", 0, 2, "Ron")};
        census.actors.push_back(lesson);
        {   // ZoneInfo1 (untyped, 'ZonePain') and a typed pain zone for the PainTimer cadence.
            Property dps; dps.name = "DamagePerSec"; dps.value = {200, 0, 0, 0};
            Property painful; painful.name = "bPainZone"; painful.boolean_value = painful.boolean_value_serialized = true;
            auto pit = Actor(50, "Engine.ZoneInfo", "ZoneInfo1", {});
            pit.serialized_properties = {dps, painful};
            census.actors.push_back(pit);
            auto burn = Actor(52, "Engine.ZoneInfo", "ZoneInfo9", {});
            burn.serialized_properties = {dps, painful, Text("DamageType", "Burned")};
            census.actors.push_back(burn);
        }

        hpvr_hp1_player_start_report start{};
        start.position_m[0] = 1; start.position_m[1] = 2; start.position_m[2] = 3;
        hpvr::wand::Hp1BspTopology topology;
        DungeonScene scene;
        check(LoadDungeonScene(census, topology, start, .7F, scene) && scene.active, "adapter loads");
        const std::array<float, 3> unreal{123, -456, 78};
        check(Near(DungeonToUnreal(scene, DungeonToLocal(scene, unreal)), unreal, .01F), "local/Unreal round trip");
        check(Near(DungeonToLocal(scene, {1500, -5000, -2000}), ActorLocalPosition(*std::ranges::find(census.actors, 21, &Visual::actor_reference), start, .7F), .001F),
              "inverse transform matches ActorLocalPosition");

        ChallengeRuntime c;
        check(c.graph.Load(census), "graph loads");
        std::vector<DoorDraw> doors;
        CharmsRuntime charms;
        CharmsBlock b; charms.blocks[32] = b;
        ProgressSave progress;
        // HProps.Molly is a ChallengeProp static mesh, not a character draw.
        ChallengeProp moly_prop; moly_prop.reference = 70; moly_prop.name = "hprops.molly"; moly_prop.first = 5; moly_prop.count = 3;
        c.props.push_back(moly_prop);
        const auto moly_range = [&] { return ChallengePropDrawRange(c.props[0], ChallengeActivated(progress, 70), 0); };
        std::vector<CharacterDraw> actors(1);
        actors[0].actor_reference = 2; actors[0].base_origin = DungeonToLocal(scene, {0, 300, 0}); actors[0].clips["walk"].duration = 1;
        const auto far = DungeonToLocal(scene, {-3000, -3000, 0});
        auto frame = AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .1F, false, 0);
        check(frame.damage == 0 && DungeonDrainQueued(scene).empty(), "idle frame");
        check(actors[0].active_clip == "walk" && std::hypot(actors[0].cutscene_offset[0], actors[0].cutscene_offset[2]) > .01F,
              "Ron's patrol drives the cast offset");
        {   // Heading matches the MOVETO convention (atan2 of the local walking direction).
            const auto dir = SubtractVector(DungeonToLocal(scene, {400, 0, 0}), actors[0].base_origin);
            check(std::abs(std::remainder(actors[0].desired_yaw - std::atan2(dir[0], dir[2]), kTau)) < .05F, "patrol heading");
        }
        // Levitated block onto the plate: local offset converts into Unreal.
        charms.blocks[32].offset = SubtractVector(DungeonToLocal(scene, {-500, 0, 27}), DungeonToLocal(scene, {-800, 0, 20}));
        (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .016F, false, 0);
        const auto queued = DungeonDrainQueued(scene);
        check(queued.size() == 1 && queued[0].actor_reference == 31 && queued[0].enabled, "plate request queued for the reducer");
        // Ingredient pickup hides the prop mesh.
        check(moly_range() == std::pair<std::uint32_t, std::uint32_t>{5, 3}, "Moly drawn before pickup");
        const auto bank_before = scene.runtime.Serialize();
        frame = AdvanceDungeonScene(scene, c, progress, doors, charms, actors, DungeonToLocal(scene, {100, 0, 0}), .016F, false, 0);
        check(frame.collected_actors == std::vector<std::int32_t>{70} && moly_range() == std::pair<std::uint32_t, std::uint32_t>{0, 0},
              "Moly collected and its prop hidden");
        {   // Checkpoint restore: the dungeon bank alone brings the hidden state back.
            const auto bank = scene.runtime.Serialize();
            ProgressSave fresh;
            std::swap(progress, fresh);
            check(scene.runtime.Restore(bank_before) && moly_range().second == 3, "prop shown again before the pickup");
            check(scene.runtime.Restore(bank), "dungeon bank restores");
            (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .016F, false, 0);
            check(moly_range() == std::pair<std::uint32_t, std::uint32_t>{0, 0} && scene.runtime.Collected(70), "restored pickup stays hidden");
            std::swap(progress, fresh);
        }
        bool door = false;
        for (const auto& e : c.graph.DrainEffects()) door = door || (e.kind == MapEventKind::mover_trigger && e.actor_reference == 72);
        check(door, "GotMolly reaches its door through the graph");
        // Bridge relocation lands at CutMark9 in local metres.
        DungeonCutsceneCommand(scene, 22, true, "teleport", "HPAFLOC");
        frame = AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .016F, true, 22);
        check(frame.relocation && Near(*frame.relocation, DungeonToLocal(scene, {1500, -5000, -2000}), .001F), "bridge relocation");
        {   // A cutscene that does not cast Ron leaves him patrolling.
            const auto before = actors[0].cutscene_offset;
            (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .1F, true, 22);
            check(!Near(actors[0].cutscene_offset, before, .001F), "uncast walker patrols during a cutscene");
        }
        {   // CutScene5 casts Ron and MOVETOs him; the patrol continues from there, no snap back.
            (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .016F, true, 23);
            const std::array<float, 3> moved_unreal{-1200, 900, 0};
            actors[0].cutscene_offset = SubtractVector(DungeonToLocal(scene, moved_unreal), actors[0].base_origin);
            const auto held = actors[0].cutscene_offset;
            (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .1F, true, 23);
            check(Near(actors[0].cutscene_offset, held, 1e-6F), "captured cast is left to the interpreter");
            actors[0].cutscene_offset = SubtractVector(DungeonToLocal(scene, {-1201, 901, 0}), actors[0].base_origin);  // last MOVETO step
            (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .016F, false, 0);
            const auto now = DungeonToUnreal(scene, AddVector(actors[0].base_origin, actors[0].cutscene_offset));
            check(std::hypot(now[0] + 1201, now[1] - 901) < 5, "patrol resumes from the cutscene position");
        }
        {   // Pain zones through the BSP zone query: x >= 1000 is ZoneInfo1 (y >= 0) or the typed zone (y < 0).
            hpvr::wand::Hp1BspTopology zones;
            zones.status = hpvr::wand::Hp1ProfileStatus::ok;
            zones.zone_count = 3;
            zones.zone_actor_references = {0, 50, 52};
            hpvr::wand::Hp1BspNode split; split.plane = {1, 0, 0, 1000}; split.front_node_index = 1; split.back_node_index = -1;
            split.zone_indices = {0, 0};
            hpvr::wand::Hp1BspNode side; side.plane = {0, 1, 0, 0}; side.front_node_index = side.back_node_index = -1;
            side.zone_indices = {2, 1};
            zones.nodes = {split, side};
            check(c.zones.Load(zones, census), "zone query loads");
            scene.zone_actors.assign(zones.zone_actor_references.begin(), zones.zone_actor_references.end());
            check(scene.layout.pain_zones.size() == 2 && scene.layout.pain_zones[0].lethal && !scene.layout.pain_zones[1].lethal,
                  "untyped pain zone is lethal");
            // ZoneInfo1: retail TakeDamage(..., 'ZonePain') -> hit_InstantPitDeath, whatever the hurt window.
            progress.health = 100; c.hurt_time = 1.2F;
            frame = AdvanceDungeonScene(scene, c, progress, doors, charms, actors, DungeonToLocal(scene, {1500, 500, 0}), 1.F / 90, false, 0);
            check(frame.pit_death && ApplyDungeonDamage(frame, c, progress, false) == DungeonHurt::pit_death, "ZoneInfo1 ends the run");
            check(ApplyDungeonDamage(frame, c, progress, true) == DungeonHurt::none, "no pit death while a cutscene holds Harry");
            (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, 1.F / 90, false, 0);
            // Typed zone for one second: PainTimer damage lands although the hurt window never opens.
            progress.health = 100;
            unsigned zone_damage = 0;
            auto hurt = DungeonHurt::none;
            for (int i = 0; i < 90 && hurt != DungeonHurt::dead; ++i) {
                c.hurt_time = 1.2F;
                frame = AdvanceDungeonScene(scene, c, progress, doors, charms, actors, DungeonToLocal(scene, {1500, -500, 0}), 1.F / 90, false, 0);
                zone_damage += frame.zone_damage;
                hurt = ApplyDungeonDamage(frame, c, progress, false);
            }
            check(zone_damage >= 100 && hurt == DungeonHurt::dead && progress.health == 0, "one second in a 200 dps pain zone kills Harry");
            // Baron contact inside the hurt window still waits for it.
            progress.health = 100; c.hurt_time = 1.2F;
            DungeonFrame contact; contact.damage = 10;
            check(ApplyDungeonDamage(contact, c, progress, false) == DungeonHurt::none && progress.health == 100, "contact waits for the hurt window");
            c.hurt_time = 0;
            check(ApplyDungeonDamage(contact, c, progress, false) == DungeonHurt::hurt && progress.health == 80 && c.hurt_time > 1, "contact hurts: 10 of 50 life potions");
        }
        {   // speech clips: Emotes[(TalkNeg)].LoopAnim, else CutTalkAnim.
            check(DungeonSpeechClip(scene, 2, "talkneg") == "talk_neg" && DungeonSpeechClip(scene, 2, "") == "talk2" &&
                  DungeonSpeechClip(scene, 2, "wave") == "talk2" && DungeonSpeechClip(scene, 1, "talk").empty(), "emote clip resolution");
            check(DungeonBumpClip(scene, 2, "ron_b") == "talk_neg" && DungeonBumpClip(scene, 2, "RON_A") == "talk2" &&
                  DungeonBumpClip(scene, 2, "nobody") == "talk2", "bump line clip by dialogue id");
            // baseChar Emoting: the bump speaker stops and keeps the bump pose; the patrol resumes afterwards.
            actors[0].active_clip = "talk2"; actors[0].desired_yaw = 1.25F;
            const auto before = actors[0].cutscene_offset;
            for (int i = 0; i < 10; ++i) (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .1F, false, 0, 2);
            check(Near(actors[0].cutscene_offset, before, 1e-6F) && actors[0].active_clip == "talk2" && actors[0].desired_yaw == 1.25F,
                  "bump speaker holds its pose");
            (void)AdvanceDungeonScene(scene, c, progress, doors, charms, actors, far, .1F, false, 0);
            check(!Near(actors[0].cutscene_offset, before, .001F) && actors[0].active_clip == "walk", "patrol resumes after the bump line");
        }
        if (argc > 1) {   // owned Lev3_Dungeon: speech clips and the potion-cauldron particles.
            const std::filesystem::path root = argv[1];
            const auto package = root / "Maps/Lev3_Dungeon.unr";
            const auto owned = hpvr::wand::inspect_hp1_actor_visuals(package);
            check(owned.status == hpvr::wand::Hp1ProfileStatus::ok, "owned Lev3_Dungeon census");
            hpvr_hp1_player_start_report owned_start{};
            check(hpvr_hp1_load_player_start_utf8(package.string().c_str(), kMetersPerUnrealUnit, 0, &owned_start) == 0, "owned player start");
            const float owned_yaw = owned_start.rotation_units[1] * kTau / 65536;
            DungeonScene dungeon;
            check(LoadDungeonScene(owned, hpvr::wand::load_hp1_bsp_topology(package), owned_start, owned_yaw, dungeon), "owned dungeon scene");
            const auto ref_of = [&](std::string_view name) {
                const auto a = std::ranges::find(owned.actors, name, &Visual::object_name);
                return a == owned.actors.end() ? 0 : a->actor_reference;
            };
            const auto snape = ref_of("CutSnape0");
            // CutSnape0: Emotes[TalkNeg]/[Talk] instance entries, CutTalkAnim talk_loop, four bump lines.
            const auto talk = DungeonBumpClip(dungeon, snape, "snape_new_2"), neg = DungeonBumpClip(dungeon, snape, "snape_new_3");
            std::cout << "OWNED_DUNGEON_SPEECH snape=" << snape << " talk=" << talk << " talkneg=" << neg
                      << " cut=" << DungeonSpeechClip(dungeon, snape, "") << '\n';
            check(snape && DungeonSpeechClip(dungeon, snape, "") == "talk_loop", "Snape CutTalkAnim");
            check(talk == "talk_loop" && neg == "talk_negative" && DungeonBumpClip(dungeon, snape, "snape_new_4") == neg &&
                  DungeonBumpClip(dungeon, snape, "snape_new_5") == neg, "Snape bump lines play Emotes[Talk/TalkNeg]");
            for (const auto* name : {"H202Ron0", "gen_fem_0", "gen_male_0", "gen_male_1", "gen_male_2"})
                check(dungeon.speakers.contains(ref_of(name)) && !dungeon.speakers.at(ref_of(name)).bump_emote.empty(), "student/Ron bump lines");
            // baseProps.attachedParticleClass: the five cauldrons, Location + attachedParticleOffset, opt-in only.
            world_fx::World plain, attached;
            LoadSceneWorldFx(plain, root, owned, owned_start, owned_yaw);
            LoadSceneWorldFx(attached, root, owned, owned_start, owned_yaw, true);
            unsigned cauldrons = 0, plain_cauldrons = 0;
            for (const auto& e : plain.emitters) plain_cauldrons += e.class_name.starts_with("hpparticle.cauldron_");
            for (const auto& e : attached.emitters) {
                if (!e.class_name.starts_with("hpparticle.cauldron_")) continue;
                const auto a = std::ranges::find(owned.actors, e.actor_reference, &Visual::actor_reference);
                check(a != owned.actors.end() && (AsciiFold(a->qualified_class_name) == "hprops.potionsmastercauldron"
                                                       ? e.class_name == "hpparticle.cauldron_blue"  // master blueState
                                                       : particle_fx::AttachedParticleClass(*a) == e.class_name), "cauldron emitter belongs to its prop");
                const auto expected = ActorLocalPosition(*a, owned_start, owned_yaw);
                std::array<float, 3> offset{};  // the authored Vector: (0,0,48) on the teacher cauldrons, Z 52 on the master
                for (const auto& p : a->serialized_properties)
                    if (p.name == "attachedParticleOffset" && p.value.size() == 12) std::memcpy(offset.data(), p.value.data(), 12);
                check(offset[0] == 0 && offset[1] == 0 && offset[2] >= 48, "authored cauldron offset");
                check(Near(e.position, AddVector(expected, {0, offset[2] * kMetersPerUnrealUnit, 0}), .01F), "emitter at Location + attachedParticleOffset");
                check(e.params.particles_per_sec.base > 0 && !e.params.texture.empty(), "cauldron class defaults decoded");
                ++cauldrons;
            }
            std::cout << "OWNED_DUNGEON_CAULDRONS emitters=" << cauldrons << " without_opt_in=" << plain_cauldrons
                      << " total=" << attached.emitters.size() << '/' << plain.emitters.size() << '\n';
            check(cauldrons == 5 && plain_cauldrons == 0 && attached.emitters.size() == plain.emitters.size() + 5, "five cauldron emitters");
        }
        std::cout << "DUNGEON_SCENE=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "DUNGEON_SCENE=FAIL " << e.what() << '\n';
        return 1;
    }
}
