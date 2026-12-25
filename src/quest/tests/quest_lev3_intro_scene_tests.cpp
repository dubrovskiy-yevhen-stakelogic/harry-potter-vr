#define HPVR_QUEST_CPU_ONLY
#include "hpvr/quest_lev3_intro.h"
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
// quest_scene.cpp includes quest_lev3_intro_scene.inl itself.

#include <iostream>
#include <stdexcept>

namespace {
std::size_t checks = 0;
void Check(bool value, const char* label) { ++checks; if (!value) throw std::runtime_error(label); }
}

int main(int argc, char** argv) {
    using namespace hpvr::quest;
    try {
        for (const auto* op : {"capture", "talk3", "say", "camprox", "fadein", "changelevel", "animate", "waitfor"})
            Check(Lev3IntroInterpreterOp(op), "Lev3_Intro ops are interpreter ops");
        Check(!Lev3IntroInterpreterOp("explode") && !Lev3IntroInterpreterOp("talk7"), "unknown ops are reported");
        Lev3IntroScenes empty;
        Check(!LoadLev3IntroScenes({}, {}, 0, &empty) && !LoadLev3IntroScenes({}, {}, 0, nullptr), "invalid census rejected");
        // Runtime glue: campaign row, KeyNum re-base, lockout.
        {
            const auto* row = FindQuestMap(kLev3IntroMapId);
            Check(row && row->id == lev3_intro::kMapId && QuestLevelStem(row->package_path) == lev3_intro::kStem &&
                  row->next_stem == lev3_intro::kNextStem && row->dobby_index == lev3_intro::kDobbyIndex &&
                  row->objective_key == lev3_intro::kObjectiveKey /* menu_title is the level-select label (LUMOS LESSON) */ &&
                  row->shipped==kShipFullCampaign && row->harry_actor == 0, "row 14 carries the lev3_intro constants");
            Check(IsWalkingSpellMap(14) && HasWalkingSpellLesson(14) && HasCharmsScene(14) && HasLumosSpellProfile(14) &&
                  HasIncendioSpellProfile(14) && UsesSharedLevelExit(14) && HasDeveloperPreviewRules(14) && IsShippedQuestMap(14)==kShipFullCampaign,
                  "row 14 runs on the generic walking-lesson path");
            Check(lumos::HasLumosProfile(14) && !lumos::HasLumosProfile(6) && lumos::HasLumosProfile(15) &&
                  lev3_intro::kLumosLessonSlot == campaign::kLumosLesson, "Lumos profile and lesson slot");
            for (unsigned id = 15; id <= lumos::kLastCampaignMapId; ++id)
                Check(lumos::HasLumosProfile(id), "rows 15-29 keep the Lumos profile without kMapLumosSpell");
            SetDeveloperQuestMaps(false);
            Check(IsReachableQuestMap(14)==kShipFullCampaign, "release flows reach map 14 with the campaign");
            SetDeveloperQuestMaps(true);
            Check(IsReachableQuestMap(14), "the developer switch reaches map 14");
            SetDeveloperQuestMaps(false);
            DoorDraw door;
            door.motion.count = 2;
            door.motion.keys[1].offset_unreal = {0, 0, -128};
            Check(StartMoverAtKey(door, 1) && door.opening && door.motion.current == 1 &&
                  door.motion.pose.offset_unreal[2] == 0 && door.motion.keys[0].offset_unreal[2] == 128,
                  "a KeyNum 1 mover starts settled at key 1 with the cooked brush unmoved");
            Check(movers::Start(door.motion, false) && door.motion.target == 0, "the first toggle closes it");
            DoorDraw plain;
            Check(!StartMoverAtKey(plain, 0) && !StartMoverAtKey(plain, 5), "key 0 and out-of-range keys are refused");
            Lev3IntroRuntime idle;
            Check(AcceptLev3IntroTrigger(idle, "FireplaceFire"), "inactive runtime never filters");
            Lev3IntroRuntime runtime;
            runtime.active = true;
            runtime.fireplace.sequence_seconds = 2.5;
            runtime.map_seconds = 10;
            Check(AcceptLev3IntroTrigger(runtime, "FireplaceFire"), "first FireplaceFire passes");
            runtime.map_seconds = 11;
            Check(!AcceptLev3IntroTrigger(runtime, "fireplacefire") && AcceptLev3IntroTrigger(runtime, "DADA1"),
                  "a second FireplaceFire inside 2.5 s is dropped; other tags pass");
            runtime.map_seconds = 12.6;
            Check(AcceptLev3IntroTrigger(runtime, "FireplaceFire"), "after the sequence it fires again");
            ResetLev3IntroClock(runtime);
            Check(runtime.map_seconds == 0 && AcceptLev3IntroTrigger(runtime, "FireplaceFire"), "restore clears the lockout");
            // Fred0's sale is armed like maps 4/5: CutScene7 leaves Harry at
            // HPLOC about 2.25 m from FredLoc; no sale until the player has been more than 2.3 m away.
            bool armed = true;
            Check(!UpdateMerchantApproach(armed, true, 2.25F) && !armed, "a controlling cutscene disarms the sale");
            Check(!UpdateMerchantApproach(armed, false, 2.25F) && !UpdateMerchantApproach(armed, false, 1.5F),
                  "release at 2.25 m and a step closer do not buy");
            Check(!UpdateMerchantApproach(armed, false, 2.4F) && armed && UpdateMerchantApproach(armed, false, 1.5F),
                  "a fresh approach from beyond 2.3 m buys");
            // Budgeted scene layers: only map 14 has one.
            Check(SceneTextureLayerBudget(14) > 0 && SceneTextureLayerBudget(14) < kMaximumCombinedTextureLayers/*the scene alone; 512 with the frontend*/ &&
                  SceneTextureLayerBudget(5) == 0 && SceneTextureLayerBudget(6) == 0, "row 14 carries the texture-layer budget");
            // SpellLearnTrigger.TeacherDrawsSpell: Lumos and Incendio teachers demonstrate;
            // the shipped Lev_Tut3 charms teacher keeps its pose.
            Check(charms::TeacherDemonstrationClip("spellLumas") == "lumos" && charms::TeacherDemonstrationClip("SPELLINCENDIO") == "incendio" &&
                  charms::TeacherDemonstrationClip("spellAloho").empty() && charms::TeacherDemonstrationClip("spellLev").empty() &&
                  charms::TeacherDemonstrationClip("spellflip").empty(), "teacher demonstration clip by spell class");
        }
        if (argc == 2) {
            const std::filesystem::path root(argv[1]);
            const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / lev3_intro::kPackagePath);
            Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, census.error.c_str());
            Lev3IntroScenes scenes;
            Check(LoadLev3IntroScenes(census, {}, 0, &scenes), "all seven Lev3_Intro scenes load through the interpreter loader");
            Check(scenes.scenes.size() == 7 && scenes.unsupported_ops.empty(), "every authored op is an interpreter op");
            Check(std::ranges::none_of(scenes.scenes, [](const auto& s) { return s.second.playing; }), "flow decides when scenes play");
            Check(scenes.scenes.at("cutscene0").play_on_load && !scenes.scenes.at("cutscene4").play_on_load, "level-load flag");
            // CutScene5 casts PotCam0 twice ("Cam" and "Cam2"); both are camera tracks.
            const auto& snape = scenes.scenes.at("cutscene5");
            Check(std::ranges::count_if(snape.tracks, [](const auto& t) { return t.camera; }) == 2, "double camera cast");
            for (const auto* clip : {"wcardcast", "wcardreact", "look", "look_around", "limp", "talk_negative", "trot"})
                Check(scenes.clips.contains(clip), "cook must provide every scripted clip");
            // The runtime loader on the owned map, as quest_scene.cpp runs it.
            hpvr_hp1_player_start_report start{};
            Check(hpvr_hp1_load_player_start_utf8((root / lev3_intro::kPackagePath).string().c_str(), kMetersPerUnrealUnit, 0, &start) ==
                      HPVR_HP1_PROFILE_OK && UprightPlayerStart(start), "Lev3_Intro player start");
            const float yaw = start.rotation_units[1] * kTau / 65536;
            ChallengeRuntime challenge;
            Check(LoadChallengeMetadata(census, start, yaw, challenge, FindQuestMap(14)->counts.challenge_scenes, true, true, true),
                  "row 14 scene count and event graph load");
            const auto zones = challenge.spatial.size();
            std::vector<DoorDraw> doors(1);
            doors[0].motion.count = 2;
            Lev3IntroRuntime runtime;
            const auto census14 = lev3_intro::LoadCensus(census);
            doors[0].actor_reference = census14.door;
            Check(LoadLev3IntroRuntime(census, challenge, doors, &runtime) && runtime.active, "Lev3_Intro runtime loads");
            Check(census14.inert_triggers.size() == 4 && runtime.touch_suppressed.size() == 6 && zones - challenge.spatial.size() == 6,
                  "exit, sale and the four bCollideActors=False trigger volumes removed");
            for (const auto* name : {"trigger2", "trigger5", "trigger17", "trigger18"}) {
                const auto actor = std::ranges::find_if(census.actors, [&](const auto& a) { return AsciiFold(a.object_name) == name; });
                Check(actor != census.actors.end() && std::ranges::find(census14.inert_triggers, actor->actor_reference) != census14.inert_triggers.end(),
                      "Trigger2/5/17/18 are the inert triggers");
            }
            // CutScene5 releases Harry at AllPath0; the walk to CutScene50 passes Trigger17 (Event DADA1).
            const auto local = [&](const char* name) {
                // AllPath0 is a cutscene Locs alias; CutScene50 is an object name.
                std::int32_t ref = 0;
                for (const auto& a : census.actors)
                    for (const auto& p : a.serialized_properties)
                        if (AsciiFold(p.name) == "locs" && p.object_reference_serialized && p.text_value_serialized &&
                            AsciiFold(p.text_value) == name) ref = p.object_reference;
                const auto actor = std::ranges::find_if(census.actors, [&](const auto& a) {
                    return ref ? a.actor_reference == ref : AsciiFold(a.object_name) == name; });
                Check(actor != census.actors.end(), name);
                return ActorLocalPosition(*actor, start, yaw);
            };
            const auto from = local("allpath0"), to = local("cutscene50"), trigger17 = local("trigger17");
            float trigger17_m = 1e9F;
            for (int step = 0; step <= 64; ++step) {
                const float t = step / 64.0F;
                const std::array<float, 3> p{from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (to[2] - from[2]) * t};
                trigger17_m = std::min(trigger17_m, std::hypot(p[0] - trigger17[0], p[2] - trigger17[2]));
                for (const auto& zone : challenge.spatial) {
                    if (zone.event != "dada1") continue;
                    const float dx = p[0] - zone.position[0], dz = p[2] - zone.position[2];
                    Check(dx * dx + dz * dz > (zone.radius + kPlayerCapsuleRadiusMeters) * (zone.radius + kPlayerCapsuleRadiusMeters),
                          "the AllPath0 -> CutScene50 walk touches no DADA1 volume, so Mover58 stays open");
                }
            }
            Check(std::ranges::none_of(challenge.spatial, [](const auto& z) { return z.name == "engine.trigger" && z.event == "dada1"; }),
                  "no touchable trigger toggles the DADA door");
            Check(runtime.door_keyed && doors[0].opening && doors[0].motion.current == 1, "DADA1 door starts open at KeyNum 1");
            Check(runtime.price == 25 && !runtime.sale_tag.empty() && std::abs(runtime.fireplace.sequence_seconds - 2.5) < 1e-6,
                  "Fred0 sells for 25 beans; FireplaceFire sequence 2.5 s");
            const auto* exit = census14.Scene(census14.exit);
            Check(exit && challenge.scenes.contains(exit->actor_reference) &&
                  std::ranges::none_of(challenge.spatial, [&](const auto& z) { return z.reference == exit->actor_reference; }),
                  "CutScene4 stays a graph scene without a touch volume");
            // spawn: retail possesses harry0, which stands inside Trigger6 (Event MU1, the
            // arrival music) beside CutScene0's HPLoc; PlayerStart ordinal 0 is elsewhere.
            {
                const auto harry = std::ranges::find(census.actors, census14.harry, &hpvr::wand::Hp1ActorVisual::actor_reference);
                Check(harry != census.actors.end() && AsciiFold(harry->object_name) == "harry0", "census resolves harry0");
                std::vector<CharacterDraw> cast(1);
                cast[0].actor_reference = census14.harry;
                cast[0].base_origin = ActorLocalPosition(*harry, start, yaw);
                const auto spawn = Lev3IntroPlacedSpawn(census14, cast, yaw);
                Check(spawn.valid && spawn.feet == cast[0].base_origin, "map 14 spawns at the placed harry0");
                Check(!Lev3IntroPlacedSpawn(census14, {}, yaw).valid && !Lev3IntroPlacedSpawn({}, cast, yaw).valid,
                      "no harry draw or no census, no placed spawn");
                const float start_to_harry = std::hypot(spawn.feet[0], spawn.feet[2]);
                const auto music = std::ranges::find_if(challenge.spatial, [](const auto& z) { return z.event == "mu1" && z.name == "engine.trigger"; });
                Check(music != challenge.spatial.end(), "Trigger6 (MU1) keeps its touch volume");
                const float to_music = std::hypot(spawn.feet[0] - music->position[0], spawn.feet[2] - music->position[2]);
                Check(to_music < music->radius, "harry0 arrives inside Trigger6, so MU1 plays on arrival as in retail");
                Check(start_to_harry > 5.0F, "PlayerStart ordinal 0 is not the retail spawn");
                // harry0 Rotation.Yaw -16400: the player looks the way the placed pawn faces.
                const float expected = std::remainder(yaw + 16400.0F * kTau / 65536.0F, kTau);
                Check(std::abs(std::remainder(spawn.yaw - expected, kTau)) < 1e-4F, "spawn yaw follows harry0's Rotation.Yaw");
                std::cout << "OWNED_LEV3_INTRO_SPAWN=PASS player_start=" << start.object_name << " start_to_harry0_m=" << start_to_harry
                          << " harry0_to_trigger6_m=" << to_music << '\n';
            }
            std::cout << "OWNED_LEV3_INTRO_RUNTIME=PASS zones_removed=" << zones - challenge.spatial.size()
                      << " sale_tag=" << runtime.sale_tag << " door=" << census14.door
                      << " walk_to_dada_passes_trigger17_m=" << trigger17_m << '\n';
            std::cout << "OWNED_LEV3_INTRO_SCENES=PASS scenes=" << scenes.scenes.size() << " clips=";
            for (const auto& clip : scenes.clips) std::cout << clip << ',';
            std::cout << " camera_tracks=" << scenes.camera_tracks << '\n';
        }
        std::cout << "LEV3_INTRO_SCENES=PASS checks=" << checks << '\n';
    } catch (const std::exception& error) {
        std::cerr << "LEV3_INTRO_SCENES=FAIL " << error.what() << '\n';
        return 1;
    }
}
