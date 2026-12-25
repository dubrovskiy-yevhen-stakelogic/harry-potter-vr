// Compiles the Android Lev5_Snare adapter against the real scene
// types (HPVR_QUEST_CPU_ONLY) and checks the frame / pose / target plumbing.
#include "hpvr/quest_creature_director.h"
#include "hpvr/quest_snare_room.h"
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
namespace hpvr::quest {
namespace {
// quest_scene.cpp includes quest_creatures_runtime.inl (via quest_creature_scene.inl).
#include "../../../android/app/src/main/cpp/quest_snare_room_runtime.inl"
}  // namespace
}  // namespace hpvr::quest

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

int main() {
    try {
        unsigned checks = 0;
        const auto check = [&](bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); };
        CreatureFrame frame;
        frame.start.position_m[0] = .5F; frame.start.position_m[1] = -.2F; frame.start.position_m[2] = 1.0F;
        frame.yaw = .3F;

        snare::SnareRoomCensus census;
        creature_sys::SnareNewConfig s;
        s.actor = 11; s.position = {160, 320, -449}; s.yaw = kTau / 4; s.draw_scale = .55F;
        census.snares.push_back(s); census.class_of[11] = "hog2.devilssnarenew";
        creature_sys::SnareKidConfig k;
        k.actor = 21; k.position = {-17, 141, -392}; k.event = "endcutscene";
        census.kids.push_back(k); census.class_of[21] = "hog2.sausagerollkidonastick";
        snare::EncounterConfig e;
        e.actor = 31; e.tag = "snareencounter"; e.yaw = -kTau / 4; e.extended_targeting = true; e.can_cast = true;
        census.encounters.push_back(e); census.class_of[31] = "hpbase.bossencountertrigger";
        snare::SnareRoom room;
        check(room.Load(census, 3), "room loads");

        CharacterDraw snare_draw;
        snare_draw.actor_reference = 11; snare_draw.class_name = "Hog2.DevilsSnareNew";
        snare_draw.clips["grow"].duration = 2.0F; snare_draw.clips["retract"].duration = 1.0F;
        snare_draw.base_origin = frame.ToScene(s.position);
        CharacterDraw kid_draw;
        kid_draw.actor_reference = 21; kid_draw.class_name = "Hog2.SausageRollKidOnAStick";
        for (int i = 1; i <= 6; ++i) kid_draw.clips["idle" + std::to_string(i)].duration = 1.5F;
        kid_draw.base_origin = frame.ToScene(k.position);
        std::vector<CharacterDraw> draws{snare_draw, kid_draw};
        LoadSnareRoomClips(room, draws);

        creature_sys::Context ctx;
        ctx.harry = {160, 560, -434};
        check(room.TriggerActor(11, ctx), "snare toggles on");
        room.Advance(.5F, ctx);
        check(ApplySnareRoomPoses(frame, room, draws) == 2, "snare and kid poses reach their draws");
        const float f = room.snares().snares()[0].frame;
        check(draws[0].active_clip == "grow" && !draws[0].animation_loop &&
              std::abs(draws[0].animation_time - f * 2.0F) < 1e-4F, "snare draw frame follows the controller AnimFrame");
        check(draws[1].active_clip == "idle1", "kid loops idle1");
        check(std::abs(draws[0].cutscene_offset[0]) < 1e-4F && std::abs(draws[0].cutscene_offset[2]) < 1e-4F, "snare root stays put");

        const auto targets = SnareRoomSceneTargets(frame, room);
        check(targets.size() == 2 && std::abs(targets[1].radius_m - 110 * kMetersPerUnrealUnit) < 1e-5F, "kid head 110 uu target in metres");
        const auto head = frame.ToUnreal(targets[1].position);
        check(std::abs(head[2] - (k.position[2] + 178)) < .05F, "kid head target round-trips the frame");

        check(room.TriggerActor(31, ctx), "encounter starts");
        const auto view = SnareRoomEncounterView(frame, room);
        check(view.active && view.can_cast && std::abs(view.target_range_m - 1024 * kMetersPerUnrealUnit) < 1e-5F,
              "extended targeting doubles the trace to 1024 uu");
        check(std::abs(view.aim_yaw - frame.DrawYaw(-kTau / 4)) < 1e-6F, "aim default uses the trigger yaw");
        const auto actions = TranslateCreatureEffects(frame, room.DrainEffects());
        check(actions.boss_encounter == 1, "encounter start reaches the scene actions");
        {
            const auto levels = TranslateCreatureEffects(frame, {{creature_sys::EffectKind::Sound, 1, 0, "HPSounds.Hub5_sfx.DS_grows1", {}, .45F, .65F}});
            check(levels.sounds.size() == 1 && levels.sound_levels.size() == 1 && levels.sound_levels[0][0] == .45F &&
                      levels.sound_levels[0][1] == .65F,
                  "sound volume and pitch reach the scene actions");
        }
        check(SnareRoomPenFade(frame, room, frame.ToScene({0, 0, 0})) == 0, "no pen, no fade");
        // quest_snare_scene.inl: the scene-side runtime around the room.
        {
            SnareSceneRuntime runtime;
            runtime.frame = frame; runtime.room = room;
            check(SnarePenPush(runtime, frame.ToScene({192, 535, -434}))[0] == 0, "inactive runtime never pushes");
            runtime.active = true;
            check(DotVector(SnarePenPush(runtime, frame.ToScene({192, 560, -434})), SnarePenPush(runtime, frame.ToScene({192, 560, -434}))) == 0,
                  "no closed pen, no push");
            check(HasSnareRoom(snare::kSnareMapId) && !HasSnareRoom(6) && !HasCreatureRuntime(snare::kSnareMapId) &&
                      IsWalkingSpellMap(snare::kSnareMapId) && HasIncendioSpellProfile(snare::kSnareMapId) && UsesGenericCast(snare::kSnareMapId),
                  "row 25 runs the walking-spell runtime with the snare room, not the map-6 creature runtime");
        }
        std::cout << "SNARE_ROOM_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
