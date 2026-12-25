// Lev5_Snare (campaign row 25): what the retail map places (Lev5_Snare.unr + Hog2/HPBase/Engine
// scripts) against what the runtime loads on this row: front assets (DS_* cues, the 7 cutscene
// lines, both MusicEvents), world audio (AMB_devils_snare, the falling Mover6 loop,
// SpecialEvent0), world fx (2 ParticleFX, ZoneInfo2 pan), the cutscene cast binding (Cut*Anim,
// retail baseChar CutMovingTo at GroundSpeed) and the CutScene FadeIn/FadeOut model. Portable
// checks always; owned checks with the install root as argv[1].
#include "hpvr/quest_creature_director.h"
#include "hpvr/quest_snare_room.h"
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
namespace hpvr::quest {
namespace {
#include "../../../android/app/src/main/cpp/quest_snare_room_runtime.inl"
}  // namespace
}  // namespace hpvr::quest

#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& why) { ++checks; if (!value) throw std::runtime_error(why); }
bool Near(float a, float b, float e = 1e-4F) { return std::abs(a - b) <= e; }

// Retail baseChar CutMovingTo (HPBase.u): horizontal Moveto at GroundSpeed,
// cue from the Sleep(0.1) poll, zone gravity on z. No AirSpeed path.
void MovetoTests() {
    CutsceneTrack t; t.move_speed_mps = 200 * kMetersPerUnrealUnit;
    Check(Near(SnareMovetoSeconds(t, {29 * kMetersPerUnrealUnit, -846 * kMetersPerUnrealUnit, 0}), .2F),
          "a 29 uu horizontal Moveto with an 846 uu drop cues at the 0.2 s poll; z is ignored");
    Check(Near(SnareMovetoSeconds(t, {4, 0, 0}), 1.0F), "200 uu at 200 uu/s is 1 s");
    Check(Near(SnareMovetoSeconds(t, {0, 5, 0}), .1F), "a pure vertical Moveto arrives at the first poll");
    float feet = 2; unsigned frames = 0;
    while (feet > 0 && frames < 1000) { feet = SnareCastFall(t, feet, 0, 1.0F / 90); ++frames; }
    Check(feet == 0 && t.fall_mps == 0 && frames > 30 && frames < 60, "an unsupported double falls 2 m under 950 uu/s^2 and lands");
    t.fall_mps = 1; Check(SnareCastFall(t, .1F, 0, 1.0F / 90) == 0 && t.fall_mps == 0, "within a 15 uu stair step it stands on the floor");
    t.fall_mps = 1e6F; (void)SnareCastFall(t, 100, 0, 1.0F / 90);
    Check(Near(t.fall_mps, kSnareTerminalMps), "the fall is capped at the zone terminal velocity");
}

// quest_scene.cpp has its own ClassDefaultFloat (quest_hogfront2_scene.inl).
float AuditClassDefaultFloat(const std::filesystem::path& package, std::string_view cls, std::string_view property, float fallback) {
    const auto table = hpvr::wand::inspect_hp1_package_link_table(package);
    Check(table.status == hpvr::wand::Hp1ProfileStatus::ok, "class table " + std::string(cls));
    const auto found = std::ranges::find_if(table.exports, [&](const auto& e) {
        return e.qualified_class_name == "Core.Class" && e.object_path.size() == 1 && AsciiFold(e.object_path[0]) == AsciiFold(std::string(cls)); });
    Check(found != table.exports.end(), "class exists: " + std::string(cls));
    const auto d = hpvr::wand::inspect_hp1_class_visual_defaults(package, found->reference);
    Check(d.status == hpvr::wand::Hp1ProfileStatus::ok, "class defaults: " + std::string(cls));
    for (const auto& p : d.serialized_properties)
        if (AsciiFold(p.name) == AsciiFold(std::string(property)) && p.value.size() == 4) { float f; std::memcpy(&f, p.value.data(), 4); return f; }
    return fallback;
}

void RowTests() {
    // World audio owns the mover cues, SpecialEvent0 and the AmbientSound loop
    // on this row: the legacy authored-sound paths must stay off so nothing
    // plays twice (and the s_fire_loop fallback is muted by SetupWorldAudio).
    Check(HasSnareRoom(25) && IsWalkingSpellMap(25) && !PlaysAuthoredMoverSounds(25) && !PlaysAuthoredAmbientLoops(25),
          "row 25 audio ownership");
    Check(world_fx::DrawEnabledForMap(25), "row 25 draws placed ParticleFX and zone pans");
}
}  // namespace

int main(int argc, char** argv) {
    try {
        MovetoTests();
        RowTests();
        if (argc < 2) { std::cout << "SNARE_AUDIT_TESTS=PASS checks=" << checks << " owned=SKIPPED\n"; return 0; }
        const std::filesystem::path root = argv[1];
        const auto* map = FindQuestMap(snare::kSnareMapId);
        Check(map != nullptr, "row 25");
        const auto package = root / map->package_path;
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(package);
        Check(census.status == hpvr::wand::Hp1ProfileStatus::ok, "census");
        hpvr_hp1_player_start_report start{};
        Check(hpvr_hp1_load_player_start_utf8(package.string().c_str(), kMetersPerUnrealUnit, 0, &start) == 0, "start");
        const float yaw = start.rotation_units[1] * kTau / 65536;

        // Front assets: every room cue, every reachable cutscene line, both songs.
        FrontAssets assets;
        Check(LoadFrontAssets(root, &assets, snare::kSnareMapId), "front assets");
        for (const auto* name : {"DS_Hit_01", "DS_Hit_02", "DS_Hit_03", "DS_Hit_04", "DS_Hit_05_Long", "DS_Hit_06", "DS_Hit_07",
                                 "DS_grows1", "DS_grows2", "DS_pod_hit1", "DS_pod_hit2"})
            Check(GameplayDialogueIndex(assets, name).has_value(), std::string("room cue decoded: ") + name);
        for (const auto* line : {"145herm_ronds3", "145herm_ronds12", "145herm_ronds5", "145herm_ronds4", "145herm_ronds7",
                                 "blankhermione7", "ron_new_16"}) {
            const auto alias = assets.dialogue_aliases.find(line);
            Check(alias != assets.dialogue_aliases.end() && GameplayDialogueIndex(assets, alias->second).has_value(),
                  std::string("cutscene line voiced: ") + line);
        }
        unsigned songs = 0;
        for (const auto& cue : assets.music_cues)
            songs += (AsciiFold(cue.tag) == "startmusic" || AsciiFold(cue.tag) == "endmusic") && cue.music_index >= 0 ? 1U : 0U;
        Check(songs == 2, "JS_Devils_Snare_mx / JS_Devils_Snare_end_mx cues");

        // World audio: AmbientSound0, Mover6 (falling scream loop + thud), SpecialEvent0.
        WorldAudioRuntime audio;
        Check(LoadWorldAudio(root, package, census, start, yaw, audio), "world audio");
        Check(audio.enabled && audio.ambient_active && audio.static_emitters.size() == 1, "AMB_devils_snare positional loop");
        Check(audio.mover_loops.size() == 1 &&
                  audio.event_clips.contains("emotiveharry2") && audio.event_clips.contains("ds_pod_hit1"),
              "Mover6 MoveAmbientSound loop, OpenedSound and the openingDSsound thud");
        Check(audio.special_events.size() == 1 && audio.music.size() == 2, "SpecialEvent0 and both MusicEvents");

        // World fx: ParticleFX0/1 Smoke1 columns and ZoneInfo2's panning.
        world_fx::World fx;
        LoadSceneWorldFx(fx, root, census, start, yaw);
        Check(fx.emitters.size() == 2 && std::ranges::all_of(fx.emitters, [](const auto& e) { return e.class_name == "engine.particlefx"; }),
              "2 ParticleFX smoke columns");
        Check(fx.zones.size() == 1 && Near(fx.zones[0].u_speed, -.5F) && Near(fx.zones[0].v_speed, -.1F), "ZoneInfo2 TexUPan -0.5 / TexVPan -0.1");

        // Cutscenes: the fades the room plays, and the cast binding.
        ChallengeRuntime challenge;
        Check(LoadChallengeMetadata(census, start, yaw, challenge, map->counts.challenge_scenes, false,
                                    UsesSharedLevelExit(map->id), UsesRetailDispatcherDelays(map->id)), "challenge metadata");
        bool fade_in = false, fade_out = false;
        for (const auto& [ref, scene] : challenge.scenes) for (const auto& track : scene.tracks) for (const auto& line : track.commands) {
            const auto folded = AsciiFold(line);
            fade_in |= scene.play_on_load && folded.starts_with("fadein");
            fade_out |= !scene.play_on_load && folded.starts_with("fadeout");
        }
        Check(fade_in && fade_out, "CutScene0 FadeIn and CutScene2 FadeOut are authored");
        const auto harry = campaign::CensusHarryActor(census);
        std::vector<CharacterDraw> draws;
        std::map<std::string, std::int32_t> by_name;
        for (const auto& a : census.actors) {
            const auto name = AsciiFold(a.object_name);
            if (name != "cutharry0" && name != "cutharry1" && name != "ron0" && name != "hermione0" && name != "harry0") continue;
            CharacterDraw d; d.actor_reference = a.actor_reference; d.object_name = a.object_name;
            for (const auto* c : {"breathe", "run", "fall", "talk2"}) d.clips[c].duration = 1;  // the cooked clip names
            draws.push_back(d); by_name[name] = a.actor_reference;
        }
        Check(by_name.size() == 5 && by_name["harry0"] == harry, "cast census");
        // The GroundSpeed a double without a placed value moves at: baseChar's
        // class default (Tut1.CutHarry adds none).
        const float base_speed = AuditClassDefaultFloat(root / "System/HPBase.u", "baseChar", "GroundSpeed", 0);
        Check(Near(base_speed, kSnareBaseCharGroundSpeed), "baseChar default GroundSpeed is 50");
        const float cut_speed = AuditClassDefaultFloat(root / "System/Tut1.u", "CutHarry", "GroundSpeed", base_speed);
        const auto bound = BindSnareCutsceneCast(challenge, census, draws, harry);
        Check(bound.tracks >= 4, "cast bound: 4 doubles");
        const auto placed = [&](std::int32_t ref, float fallback) {
            const auto a = std::ranges::find(census.actors, ref, &hpvr::wand::Hp1ActorVisual::actor_reference);
            const float v = SerializedFloat(*a, "groundspeed", 0, 0.0F); return v > 0 ? v : fallback; };
        // The collision the runtime grounds the cast on (state.collision_triangles).
        WorldMetadata world;
        Check(LoadWorldMetadata(root, package, start, yaw, &world), "world metadata");
        PreparedGeometry geometry;
        Check(PrepareGeometryFromOwnedData(root, snare::kSnareMapId, start, yaw, world, geometry) && !geometry.collision.empty(),
              "owned row 25 collision");
        const auto& collision = geometry.collision;
        unsigned seen = 0; float fall_moveto = -1, runtime_fall_s = -1, runtime_drop_uu = 0;
        for (const auto& [ref, scene] : challenge.scenes) for (const auto& t : scene.tracks) {
            if (t.camera) continue;
            if (t.actor_reference == harry) { Check(t.move_speed_mps == 0 && !t.retail_moveto && t.walk_clip.empty(), "Harry's track untouched"); continue; }
            Check(t.retail_moveto, "every double uses retail CutMovingTo");
            if (t.actor_reference == by_name["cutharry1"]) {
                Check(t.walk_clip == "fall" && t.idle_clip == "fall" && Near(t.move_speed_mps, placed(t.actor_reference, cut_speed) * kMetersPerUnrealUnit),
                      "CutHarry1 plays 'fall' and moves at GroundSpeed (AirSpeed and Physics are not read)"); ++seen;
                // FallingHarryDest0 -> FallingHarryDest1: horizontal only (~29 uu at
                // the placed GroundSpeed 20, cued at the 1.5 s poll); the 846 uu drop
                // is gravity's and lands before the Moveto cues HarryDown.
                const CutsceneLocation *d0 = nullptr, *d1 = nullptr;
                for (const auto& l : scene.locations) {
                    if (AsciiFold(l.alias) == "fallingharrydest0") d0 = &l;
                    if (AsciiFold(l.alias) == "fallingharrydest1") d1 = &l;
                }
                Check(d0 && d1, "FallingHarryDest0/1 locations");
                const auto d = SubtractVector(d1->position, d0->position);
                fall_moveto = SnareMovetoSeconds(t, d);
                const float horizontal_uu = std::hypot(d[0], d[2]) / kMetersPerUnrealUnit;
                Check(horizontal_uu > 20 && horizontal_uu < 40 && Near(fall_moveto, std::ceil(horizontal_uu / placed(t.actor_reference, cut_speed) / .1F - 1e-4F) * .1F),
                      "CutHarry1's Moveto lasts horizontal distance / GroundSpeed, cued at the 0.1 s poll: s=" + std::to_string(fall_moveto));
                Check(fall_moveto <= 2.0F, "CutHarry1's Moveto cues HarryDown within 2 s (not the 4.2 s AirSpeed path)");
                CutsceneTrack faller = t; faller.fall_mps = 0;
                float feet = d0->position[1], fallen_s = 0;
                while (feet > d1->position[1] && fallen_s < 10) { feet = SnareCastFall(faller, feet, d1->position[1], 1.0F / 90); fallen_s += 1.0F / 90; }
                Check(feet == d1->position[1] && fallen_s < fall_moveto,
                      "the 846 uu drop under zone gravity lands before HarryDown: fall_s=" + std::to_string(fallen_s));
                // The runtime path on the owned collision: Teleport FallingHarryDest0
                // (set_track_position -> SnareCastSupport), then per frame the gravity
                // block (SnareCastGravity) and the horizontal Moveto, both re-placed by
                // SnareCastSupport. The shared 3 m probe finds no floor up there.
                float probe = 0, pit = 0;
                Check(!FindPropGroundBelow(collision, d0->position, &probe), "nothing walkable within 3 m below FallingHarryDest0");
                Check(SnareCastFloorBelow(collision, d0->position, &pit) && pit < d0->position[1] - 700 * kMetersPerUnrealUnit,
                      "the unbounded search finds the pit floor below FallingHarryDest0");
                CutsceneTrack run = t; run.fall_mps = 0;
                run.position = SnareCastSupport(collision, d0->position);
                Check(run.position == d0->position, "CutHarry1 is airborne after the Teleport");
                run.move_start = run.position; run.move_target = d1->position; run.move_target[1] = run.move_start[1];
                run.move_duration_seconds = SnareMovetoSeconds(run, d); run.move_seconds = 0; run.moving = true;
                const float top = run.position[1];
                for (float clock = 0; run.moving && clock < 10; clock += 1.0F / 90) {
                    std::array<float, 3> fallen{};
                    if (SnareCastGravity(run, collision, 1.0F / 90, &fallen)) run.position = SnareCastSupport(collision, fallen);
                    run.move_start[1] = run.move_target[1] = run.position[1];
                    run.move_seconds = std::min(run.move_duration_seconds, run.move_seconds + 1.0F / 90);
                    const float phase = run.move_seconds / run.move_duration_seconds;
                    std::array<float, 3> p{};
                    for (std::size_t axis = 0; axis < 3; ++axis) p[axis] = run.move_start[axis] + (run.move_target[axis] - run.move_start[axis]) * phase;
                    run.position = SnareCastSupport(collision, p);
                    float under = 0;
                    if (runtime_fall_s < 0 && SnareCastFloorBelow(collision, run.position, &under) && run.position[1] == under)
                        runtime_fall_s = clock + 1.0F / 90;
                    run.moving = phase < 1;
                }
                runtime_drop_uu = (top - run.position[1]) / kMetersPerUnrealUnit;
                Check(runtime_fall_s > 0 && runtime_fall_s < fall_moveto && run.fall_mps == 0,
                      "on the owned collision CutHarry1 falls and lands before HarryDown: fall_s=" + std::to_string(runtime_fall_s));
                // The locations are pawn centres; the floor lies a collision half-height below Dest1.
                const float below_dest1_uu = (d1->position[1] - run.position[1]) / kMetersPerUnrealUnit;
                Check(runtime_drop_uu > 846 && below_dest1_uu >= 0 && below_dest1_uu < 100,
                      "he drops to the floor under FallingHarryDest1: drop_uu=" + std::to_string(runtime_drop_uu) +
                          " below_dest1_uu=" + std::to_string(below_dest1_uu));
                continue;
            }
            Check(t.walk_clip == "run" && t.idle_clip == "breathe" && Near(t.move_speed_mps, 200 * kMetersPerUnrealUnit),
                  "cutscene walkers run at GroundSpeed 200 and idle in breathe"); ++seen;
        }
        Check(seen == bound.tracks, "every bound track checked");
        std::cout << "SNARE_AUDIT_TESTS=PASS checks=" << checks << " cues=11 lines=7 songs=" << songs
                  << " ambient=" << audio.static_emitters.size() << " mover_loops=" << audio.mover_loops.size()
                  << " fx=" << fx.emitters.size() << " zones=" << fx.zones.size() << " cast=" << bound.tracks
                  << " class_speed=" << bound.class_speed << " cutharry1_moveto_s=" << fall_moveto
                  << " runtime_fall_s=" << runtime_fall_s << " runtime_drop_uu=" << runtime_drop_uu << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "SNARE_AUDIT_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
